#include "Render.hpp"
#include "Playback.hpp"

#include <Geode/binding/FMODAudioEngine.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/LevelSettingsObject.hpp>
#include <Geode/binding/LevelTools.hpp>
#include <Geode/binding/MusicDownloadManager.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/utils/file.hpp>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#if defined(GEODE_IS_WINDOWS)
    #include <Windows.h>
    #define FPC_CAN_RENDER 1
#elif defined(GEODE_IS_MACOS)
    #include <cerrno>
    #include <fcntl.h>
    #include <spawn.h>
    #include <sys/wait.h>
    #include <unistd.h>
extern char** environ;
    #define FPC_CAN_RENDER 1
#else
    #define FPC_CAN_RENDER 0
#endif

namespace fpc::render {

    // ============================================================ child process

    class Process {
    public:
        Process() = default;
        Process(Process const&) = delete;
        Process& operator=(Process const&) = delete;
        ~Process() { this->wait(); }

        // args[0] = full path of the program. stdout and stderr go to logPath.
        bool start(std::vector<std::string> const& args, std::string const& logPath, bool withStdin, std::string& error);
        bool write(uint8_t const* data, size_t size);
        void closeInput();
        int wait(); // exit code (-1 if it never started)

    private:
#if defined(GEODE_IS_WINDOWS)
        HANDLE m_proc = nullptr;
        HANDLE m_in = nullptr;
#elif FPC_CAN_RENDER
        pid_t m_pid = -1;
        int m_in = -1;
#endif
    };

#if defined(GEODE_IS_WINDOWS)
    static std::wstring widen(std::string const& s) {
        if (s.empty()) return {};
        int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
        std::wstring out(static_cast<size_t>(n), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
        return out;
    }

    // Quote one argument the way CommandLineToArgvW / the C runtime read it back
    static std::wstring quoteArg(std::wstring const& arg) {
        if (!arg.empty() && arg.find_first_of(L" \t\"") == std::wstring::npos) return arg;
        std::wstring out = L"\"";
        size_t slashes = 0;
        for (wchar_t c : arg) {
            if (c == L'\\') {
                slashes++;
                continue;
            }
            if (c == L'"') {
                out.append(slashes * 2 + 1, L'\\');
            } else {
                out.append(slashes, L'\\');
            }
            slashes = 0;
            out += c;
        }
        out.append(slashes * 2, L'\\');
        out += L'"';
        return out;
    }

    bool Process::start(std::vector<std::string> const& args, std::string const& logPath, bool withStdin, std::string& error) {
        SECURITY_ATTRIBUTES sa{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        HANDLE readEnd = nullptr, writeEnd = nullptr;
        if (withStdin) {
            if (!CreatePipe(&readEnd, &writeEnd, &sa, 8 << 20)) {
                error = fmt::format("couldn't create a pipe for ffmpeg (error {})", GetLastError());
                return false;
            }
            SetHandleInformation(writeEnd, HANDLE_FLAG_INHERIT, 0);
        }
        HANDLE log = CreateFileW(widen(logPath).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = withStdin ? readEnd : nullptr;
        si.hStdOutput = log != INVALID_HANDLE_VALUE ? log : nullptr;
        si.hStdError = si.hStdOutput;

        std::wstring cmd;
        for (auto const& a : args) {
            if (!cmd.empty()) cmd += L' ';
            cmd += quoteArg(widen(a));
        }
        PROCESS_INFORMATION pi{};
        BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
        DWORD err = GetLastError();
        if (readEnd) CloseHandle(readEnd);
        if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
        if (!ok) {
            if (writeEnd) CloseHandle(writeEnd);
            error = fmt::format("couldn't start ffmpeg (Windows error {})", err);
            return false;
        }
        CloseHandle(pi.hThread);
        m_proc = pi.hProcess;
        m_in = writeEnd;
        return true;
    }

    bool Process::write(uint8_t const* data, size_t size) {
        if (!m_in) return false;
        while (size > 0) {
            DWORD chunk = static_cast<DWORD>(std::min<size_t>(size, 1u << 24));
            DWORD written = 0;
            if (!WriteFile(m_in, data, chunk, &written, nullptr) || written == 0) return false;
            data += written;
            size -= written;
        }
        return true;
    }

    void Process::closeInput() {
        if (m_in) CloseHandle(m_in);
        m_in = nullptr;
    }

    int Process::wait() {
        this->closeInput();
        if (!m_proc) return -1;
        WaitForSingleObject(m_proc, INFINITE);
        DWORD code = 1;
        GetExitCodeProcess(m_proc, &code);
        CloseHandle(m_proc);
        m_proc = nullptr;
        return static_cast<int>(code);
    }

#elif FPC_CAN_RENDER
    bool Process::start(std::vector<std::string> const& args, std::string const& logPath, bool withStdin, std::string& error) {
        int fds[2] = {-1, -1};
        if (withStdin && pipe(fds) != 0) {
            error = "couldn't create a pipe for ffmpeg";
            return false;
        }
        posix_spawn_file_actions_t fa;
        posix_spawn_file_actions_init(&fa);
        if (withStdin) {
            posix_spawn_file_actions_adddup2(&fa, fds[0], 0);
            posix_spawn_file_actions_addclose(&fa, fds[0]);
            posix_spawn_file_actions_addclose(&fa, fds[1]);
        } else {
            posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
        }
        posix_spawn_file_actions_addopen(&fa, 1, logPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        posix_spawn_file_actions_adddup2(&fa, 1, 2);

        std::vector<char*> argv;
        for (auto const& a : args) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        pid_t pid = -1;
        int rc = posix_spawn(&pid, args[0].c_str(), &fa, nullptr, argv.data(), environ);
        posix_spawn_file_actions_destroy(&fa);
        if (withStdin) close(fds[0]);
        if (rc != 0) {
            if (withStdin) close(fds[1]);
            error = fmt::format("couldn't start ffmpeg (error {})", rc);
            return false;
        }
        m_pid = pid;
        m_in = withStdin ? fds[1] : -1;
        if (m_in >= 0) {
            fcntl(m_in, F_SETFD, FD_CLOEXEC);
    #ifdef F_SETNOSIGPIPE
            fcntl(m_in, F_SETNOSIGPIPE, 1); // if ffmpeg quits, writing fails instead of killing the game
    #endif
        }
        return true;
    }

    bool Process::write(uint8_t const* data, size_t size) {
        if (m_in < 0) return false;
        while (size > 0) {
            ssize_t n = ::write(m_in, data, size);
            if (n < 0) {
                if (errno == EINTR) continue;
                return false;
            }
            data += n;
            size -= static_cast<size_t>(n);
        }
        return true;
    }

    void Process::closeInput() {
        if (m_in >= 0) close(m_in);
        m_in = -1;
    }

    int Process::wait() {
        this->closeInput();
        if (m_pid < 0) return -1;
        int status = 0;
        while (waitpid(m_pid, &status, 0) < 0 && errno == EINTR) {}
        m_pid = -1;
        return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    }
#else
    bool Process::start(std::vector<std::string> const&, std::string const&, bool, std::string& error) {
        error = "rendering isn't available on this platform";
        return false;
    }
    bool Process::write(uint8_t const*, size_t) { return false; }
    void Process::closeInput() {}
    int Process::wait() { return -1; }
#endif

    // ============================================================ helpers

    static std::string pathString(asp::fs::Path const& p) {
        return p.string();
    }

    static bool fileExists(std::string const& path) {
        return !path.empty() && asp::fs::Path(path).exists();
    }

    static std::filesystem::path stdPath(std::string const& utf8) {
        return std::filesystem::path(asp::fs::Path(utf8).native());
    }

    static void moveFile(std::string const& from, std::string const& to) {
        std::error_code ec;
        std::filesystem::remove(stdPath(to), ec);
        std::filesystem::rename(stdPath(from), stdPath(to), ec);
    }

    static void removeFile(std::string const& path) {
        std::error_code ec;
        std::filesystem::remove(stdPath(path), ec);
    }

    static std::string safeName(std::string const& name) {
        std::string out;
        for (char c : name) {
            unsigned char u = static_cast<unsigned char>(c);
            if (std::isalnum(u) || c == ' ' || c == '-' || c == '_' || u >= 0x80) out += c;
        }
        while (!out.empty() && out.back() == ' ') out.pop_back();
        return out.empty() ? std::string("level") : out;
    }

    static std::string timestamp() {
        auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        std::tm tm{};
#if defined(GEODE_IS_WINDOWS)
        localtime_s(&tm, &now);
#else
        localtime_r(&now, &tm);
#endif
        char buf[32];
        std::strftime(buf, sizeof(buf), "%Y-%m-%d %H-%M-%S", &tm);
        return buf;
    }

    asp::fs::Path rendersDir() {
        return Mod::get()->getSaveDir() / "renders";
    }

    bool supported() {
        return FPC_CAN_RENDER != 0;
    }

    std::string findFfmpeg() {
        std::vector<std::string> candidates;
        auto custom = settingString("ffmpeg-path");
        while (!custom.empty() && (custom.front() == '"' || custom.front() == ' ')) custom.erase(custom.begin());
        while (!custom.empty() && (custom.back() == '"' || custom.back() == ' ')) custom.pop_back();
        if (!custom.empty()) candidates.push_back(custom);
#if defined(GEODE_IS_WINDOWS)
        candidates.push_back(pathString(Mod::get()->getConfigDir() / "ffmpeg.exe"));
        candidates.push_back(pathString(dirs::getGameDir() / "ffmpeg.exe"));
        wchar_t found[MAX_PATH];
        if (SearchPathW(nullptr, L"ffmpeg.exe", nullptr, MAX_PATH, found, nullptr) > 0) {
            int n = WideCharToMultiByte(CP_UTF8, 0, found, -1, nullptr, 0, nullptr, nullptr);
            std::string s(static_cast<size_t>(std::max(n - 1, 0)), '\0');
            WideCharToMultiByte(CP_UTF8, 0, found, -1, s.data(), n, nullptr, nullptr);
            candidates.push_back(s);
        }
#elif defined(GEODE_IS_MACOS)
        candidates.push_back(pathString(Mod::get()->getConfigDir() / "ffmpeg"));
        candidates.push_back("/opt/homebrew/bin/ffmpeg");
        candidates.push_back("/usr/local/bin/ffmpeg");
        candidates.push_back("/opt/local/bin/ffmpeg");
        if (char const* env = std::getenv("PATH")) {
            std::string paths = env;
            size_t pos = 0;
            while (pos <= paths.size()) {
                size_t end = paths.find(':', pos);
                if (end == std::string::npos) end = paths.size();
                if (end > pos) candidates.push_back(paths.substr(pos, end - pos) + "/ffmpeg");
                pos = end + 1;
            }
        }
#endif
        for (auto const& c : candidates) {
            if (fileExists(c)) return c;
        }
        return {};
    }

    std::string missingFfmpegHelp() {
#if defined(GEODE_IS_WINDOWS)
        return fmt::format("Rendering needs ffmpeg. Download a Windows build of ffmpeg, then put ffmpeg.exe in\n{}\n"
            "or next to GeometryDash.exe, or set its full path in the mod settings (Render > ffmpeg Path).",
            pathString(Mod::get()->getConfigDir()));
#elif defined(GEODE_IS_MACOS)
        return "Rendering needs ffmpeg. Install it with Homebrew (brew install ffmpeg), or set its full path in the "
               "mod settings (Render > ffmpeg Path).";
#else
        return "Rendering works on Windows and macOS only.";
#endif
    }

    // ============================================================ renderer state

    struct Encoder {
        Process ffmpeg;
        std::thread writer;
        std::mutex mutex;
        std::condition_variable cv;
        std::deque<std::vector<uint8_t>> queue;
        bool closing = false;
        std::atomic<bool> failed{false};
    };

    struct SoundAt {
        uint64_t frame = 0;
        int kind = 0;      // 1 = bell, 2 = ding
        float pitch = 1.f; // 1 = normal
    };

    struct State {
        bool active = false;
        std::atomic<bool> busy{false};
        std::shared_ptr<Encoder> enc;
        CCRenderTexture* rt = nullptr;
        int width = 0, height = 0, fps = 60;
        uint64_t frames = 0;
        int64_t songStartFrame = -1;
        int64_t replayFrames = 0; // frames captured since the replay started
        int64_t tail = -1; // frames left to record after the replay ended
        bool sawReplay = false;
        std::vector<SoundAt> sounds;

        // editing
        int ending = 0;        // 0 = cut when the end is reached, 1 = keep the end animation, 2 = keep Level Complete
        int64_t holdFrames = 0; // extra frames after the ending point
        bool includeIntro = true;
        float fadeIn = 0.f, fadeOut = 0.f;
        int crf = 18;

        std::string ffmpegPath, videoPath, finalPath, logPath;
        std::string songPath, bellPath, dingPath;
        float songOffset = 0.f;
        bool audio = true;

        bool muted = false;
        float music = 1.f, sfx = 1.f;
    };

    static State& st() {
        static State s;
        return s;
    }

    bool active() {
        return st().active;
    }

    bool busy() {
        return st().active || st().busy;
    }

    float frameDelta() {
        return 1.f / static_cast<float>(std::max(st().fps, 1));
    }

    void soundEvent(int kind, float pitch) {
        auto& s = st();
        if (s.active) s.sounds.push_back(SoundAt{s.frames, kind, pitch});
    }

    std::string statusText() {
        auto& s = st();
        if (s.active) {
            uint64_t secs = s.frames / static_cast<uint64_t>(std::max(s.fps, 1));
            return fmt::format("Rendering: {} frames ({}:{:02})", s.frames, secs / 60, secs % 60);
        }
        if (s.busy) return "Finishing the video...";
        return "";
    }

    static void mute() {
        auto& s = st();
        auto* fmod = FMODAudioEngine::sharedEngine();
        if (s.muted || !fmod) return;
        s.music = fmod->m_musicVolume;
        s.sfx = fmod->m_sfxVolume;
        fmod->setBackgroundMusicVolume(0.f);
        fmod->setEffectsVolume(0.f);
        s.muted = true;
    }

    static void unmute() {
        auto& s = st();
        if (!s.muted) return;
        if (auto* fmod = FMODAudioEngine::sharedEngine()) {
            fmod->setBackgroundMusicVolume(s.music);
            fmod->setEffectsVolume(s.sfx);
        }
        s.muted = false;
    }

    static void parseResolution(std::string const& text, int& w, int& h) {
        w = 0;
        h = 0;
        auto x = text.find('x');
        if (x == std::string::npos) return;
        w = std::atoi(text.substr(0, x).c_str());
        h = std::atoi(text.substr(x + 1).c_str());
    }

    static std::string levelSongPath(PlayLayer* pl, float& offset) {
        offset = pl->m_levelSettings ? pl->m_levelSettings->m_songOffset : 0.f;
        auto* level = pl->m_level;
        if (!level) return {};
        std::string path;
        if (level->m_songID > 0) {
            path = MusicDownloadManager::sharedState()->pathForSong(level->m_songID);
        } else {
            std::string file = LevelTools::getAudioFileName(level->m_audioTrack);
            path = CCFileUtils::sharedFileUtils()->fullPathForFilename(file.c_str(), false);
        }
        return fileExists(path) ? path : std::string();
    }

    // ============================================================ start

    bool begin(PlayLayer* pl, std::string& error) {
        auto& s = st();
        if (!supported()) {
            error = missingFfmpegHelp();
            return false;
        }
        if (busy()) {
            error = "A render is still running or finishing.";
            return false;
        }
        s.ffmpegPath = findFfmpeg();
        if (s.ffmpegPath.empty()) {
            error = missingFfmpegHelp();
            return false;
        }

        auto px = CCDirector::get()->getWinSizeInPixels();
        s.width = static_cast<int>(px.width);
        s.height = static_cast<int>(px.height);
        if (s.width < 16 || s.height < 16) {
            error = "Couldn't read the game window size.";
            return false;
        }
        s.fps = static_cast<int>(std::clamp<int64_t>(settingInt("render-fps"), 15, 240));
        int crf = static_cast<int>(std::clamp<int64_t>(settingInt("render-quality"), 0, 51));
        s.audio = settingBool("render-audio");
        auto ending = settingString("render-ending");
        s.ending = ending == "Show Level Complete" ? 2 : ending == "Show End Animation" ? 1 : 0;
        s.holdFrames = static_cast<int64_t>(std::clamp(settingFloat("render-end-hold"), 0.0, 30.0) * s.fps);
        s.includeIntro = settingBool("render-include-intro");
        s.fadeIn = static_cast<float>(std::clamp(settingFloat("render-fade-in"), 0.0, 10.0));
        s.fadeOut = static_cast<float>(std::clamp(settingFloat("render-fade-out"), 0.0, 10.0));
        s.crf = crf;
        // fades are added in a second encode: record the first one a bit sharper so it doesn't lose quality
        if (s.fadeIn > 0.f || s.fadeOut > 0.f) crf = std::max(crf - 6, 0);

        auto dir = rendersDir();
        (void)file::createDirectoryAll(dir);
        std::string level = pl->m_level ? std::string(pl->m_level->m_levelName) : std::string();
        std::string base = fmt::format("{} {}", safeName(level), timestamp());
        s.finalPath = pathString(dir / (base + ".mp4"));
        s.videoPath = pathString(dir / (base + ".video.mp4"));
        s.logPath = pathString(dir / "ffmpeg-log.txt");

        s.songPath = s.audio ? levelSongPath(pl, s.songOffset) : std::string();
        s.bellPath = CCFileUtils::sharedFileUtils()->fullPathForFilename("bell.mp3"_spr, false);
        s.dingPath = CCFileUtils::sharedFileUtils()->fullPathForFilename("ding.mp3"_spr, false);

        // frames come in upside down (OpenGL), as raw RGBA at the window's size
        int outW = 0, outH = 0;
        parseResolution(settingString("render-resolution"), outW, outH);
        std::string filter = "vflip,";
        if (outW > 0 && outH > 0) {
            outW &= ~1;
            outH &= ~1;
            filter += fmt::format("scale={0}:{1}:force_original_aspect_ratio=decrease:flags=lanczos,"
                                  "pad={0}:{1}:(ow-iw)/2:(oh-ih)/2", outW, outH);
        } else {
            filter += "scale=trunc(iw/2)*2:trunc(ih/2)*2";
        }
        filter += ",format=yuv420p";

        std::vector<std::string> args = {
            s.ffmpegPath, "-hide_banner", "-loglevel", "error", "-y",
            "-f", "rawvideo", "-pix_fmt", "rgba", "-s", fmt::format("{}x{}", s.width, s.height),
            "-framerate", std::to_string(s.fps), "-i", "-",
            "-vf", filter,
            "-c:v", "libx264", "-preset", "veryfast", "-crf", std::to_string(crf),
            "-movflags", "+faststart", s.videoPath,
        };
        auto enc = std::make_shared<Encoder>();
        std::string startError;
        if (!enc->ffmpeg.start(args, s.logPath, true, startError)) {
            error = startError;
            return false;
        }
        enc->writer = std::thread([e = enc.get()] {
            while (true) {
                std::vector<uint8_t> frame;
                {
                    std::unique_lock lock(e->mutex);
                    e->cv.wait(lock, [e] { return !e->queue.empty() || e->closing; });
                    if (e->queue.empty()) break;
                    frame = std::move(e->queue.front());
                    e->queue.pop_front();
                }
                e->cv.notify_all();
                if (!e->failed && !e->ffmpeg.write(frame.data(), frame.size())) e->failed = true;
            }
        });

        s.rt = CCRenderTexture::create(s.width, s.height, kCCTexture2DPixelFormat_RGBA8888);
        if (s.rt) s.rt->retain();
        s.enc = enc;
        s.frames = 0;
        s.songStartFrame = -1;
        s.tail = -1;
        s.sawReplay = false;
        s.sounds.clear();
        s.active = true;
        mute();
        log::info("Render started: {}x{} at {} fps, ffmpeg at {}", s.width, s.height, s.fps, s.ffmpegPath);
        return true;
    }

    // ============================================================ frames

    // Draws the current frame once and sends it to ffmpeg `copies` times
    static void capture(int copies) {
        auto& s = st();
        auto* scene = CCDirector::get()->getRunningScene();
        if (!scene || !s.rt || !s.enc || copies <= 0) return;
        std::vector<uint8_t> pixels(static_cast<size_t>(s.width) * static_cast<size_t>(s.height) * 4);
        s.rt->beginWithClear(0.f, 0.f, 0.f, 1.f);
        scene->visit();
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, s.width, s.height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        s.rt->end();

        auto* e = s.enc.get();
        {
            std::unique_lock lock(e->mutex);
            // a few frames in flight at most: the game waits for the encoder instead of filling memory
            for (int i = 0; i < copies; i++) {
                e->cv.wait(lock, [e] { return e->queue.size() < 4 || e->failed; });
                if (e->failed) return;
                if (i + 1 < copies) e->queue.push_back(pixels);
                else e->queue.push_back(std::move(pixels));
                e->cv.notify_all();
            }
        }
        e->cv.notify_all();
    }

    void afterSchedulerUpdate() {
        auto& s = st();
        if (!s.active) return;
        if (!PlayLayer::get()) {
            stop("the level was closed");
            return;
        }
        if (s.enc && s.enc->failed) {
            stop("ffmpeg stopped early (see ffmpeg-log.txt in the renders folder)");
            return;
        }

        auto& pb = Playback::get();
        auto* pl = PlayLayer::get();
        if (!s.includeIntro && !pb.active() && !s.sawReplay) return; // leave the intro out of the video
        if (pb.active() && s.songStartFrame < 0) {
            s.songStartFrame = static_cast<int64_t>(s.frames); // this frame is where the level (and its song) starts
            s.replayFrames = 0;
        }

        bool atEnd = pl->m_levelEndAnimationStarted || pl->m_hasCompletedLevel;

        // where the video ends (decided before this frame is drawn, so a cut leaves it out)
        if (pb.active()) {
            s.sawReplay = true;
            if (s.tail < 0) {
                if (s.ending == 0 && (atEnd || pb.finished())) {
                    s.tail = s.holdFrames; // as soon as the player reaches the end
                } else if (s.ending == 1 && pb.finished()) {
                    s.tail = s.holdFrames; // after the end animation, before Level Complete shows
                } else if (s.ending == 2 && pb.finished()) {
                    s.tail = static_cast<int64_t>(3.0f * static_cast<float>(s.fps)) + s.holdFrames;
                } else if (pb.died()) {
                    s.tail = static_cast<int64_t>(1.2f * static_cast<float>(s.fps)) + s.holdFrames;
                }
            }
        } else if (!pb.pending() && s.tail < 0) {
            s.tail = 0; // the replay stopped (or never started)
        }
        if (s.tail == 0) {
            stop("");
            return;
        }

        // While the replay plays, frames follow the game's own physics clock (240 ticks a
        // second): frame k shows the level k/fps seconds in, however many updates that took.
        // Before it (intro) and after it (end of the level), one frame per update.
        bool locked = pb.active() && !pb.finished() && !pb.died() && !pb.resetting() && !atEnd;
        int copies = 1;
        if (locked) {
            auto want = static_cast<int64_t>(std::floor(static_cast<double>(g().tick) * s.fps / 240.0));
            copies = static_cast<int>(std::clamp<int64_t>(want - s.replayFrames, 0, 16));
        }
        capture(copies);
        s.frames += static_cast<uint64_t>(copies);
        if (pb.active()) s.replayFrames += copies;
        if (s.tail > 0) s.tail = std::max<int64_t>(s.tail - copies, 0);

        if (s.frames > static_cast<uint64_t>(s.fps) * 60 * 60) stop("the video reached one hour");
    }

    // ============================================================ finish

    struct MuxJob {
        std::string ffmpeg, video, final, log, song, bell, ding;
        float songOffset = 0.f;
        int64_t songStartFrame = -1;
        int64_t replayFrames = 0; // frames captured since the replay started
        uint64_t frames = 0;
        int fps = 60;
        int crf = 18;
        float fadeIn = 0.f, fadeOut = 0.f;
        std::vector<SoundAt> sounds;
    };

    static std::string finishVideo(MuxJob const& job) {
        auto ms = [&job](uint64_t frame) {
            return static_cast<long long>(frame * 1000 / static_cast<uint64_t>(std::max(job.fps, 1)));
        };
        std::vector<std::string> args = {job.ffmpeg, "-hide_banner", "-loglevel", "error", "-nostdin", "-y", "-i", job.video};
        std::string graph;
        std::vector<std::string> mixIn;
        int input = 1;

        if (!job.song.empty() && job.songStartFrame >= 0) {
            args.insert(args.end(), {"-ss", fmt::format("{:.3f}", std::max(job.songOffset, 0.f)), "-i", job.song});
            auto d = ms(static_cast<uint64_t>(job.songStartFrame));
            graph += fmt::format("[{}:a]aresample=48000,adelay={}|{}[song];", input, d, d);
            mixIn.push_back("[song]");
            input++;
        }

        // the bell first: it's the one that matters when there are too many sounds
        constexpr size_t kMaxSounds = 600;
        size_t budget = kMaxSounds;
        for (int kind : {1, 2}) {
            auto const& path = kind == 1 ? job.bell : job.ding;
            std::vector<SoundAt> at;
            for (auto const& snd : job.sounds) {
                if (snd.kind == kind && at.size() < budget) at.push_back(snd);
            }
            if (at.empty() || !fileExists(path)) continue;
            budget -= at.size();
            args.insert(args.end(), {"-i", path});
            std::string tag = kind == 1 ? "b" : "d";
            graph += fmt::format("[{}:a]aresample=48000,volume=0.6,asplit={}", input, at.size());
            for (size_t i = 0; i < at.size(); i++) graph += fmt::format("[{}{}]", tag, i);
            graph += ";";
            for (size_t i = 0; i < at.size(); i++) {
                auto d = ms(at[i].frame);
                // a lower ding: played slower (same as the game does it)
                std::string pitch = std::fabs(at[i].pitch - 1.f) > 0.001f
                    ? fmt::format("asetrate={},aresample=48000,", std::lround(48000.0 * at[i].pitch))
                    : std::string();
                graph += fmt::format("[{0}{1}]{3}adelay={2}|{2}[{0}{1}o];", tag, i, d, pitch);
                mixIn.push_back(fmt::format("[{}{}o]", tag, i));
            }
            input++;
        }

        double seconds = static_cast<double>(job.frames) / std::max(job.fps, 1);
        double fadeIn = std::min<double>(job.fadeIn, seconds / 2.0);
        double fadeOut = std::min<double>(job.fadeOut, seconds / 2.0);
        bool fades = fadeIn > 0.001 || fadeOut > 0.001;

        if (mixIn.empty() && !fades) {
            moveFile(job.video, job.final);
            return "";
        }

        // video: fade from / to black
        if (fades) {
            graph += "[0:v]";
            std::string chain;
            if (fadeIn > 0.001) chain += fmt::format("fade=t=in:st=0:d={:.3f}", fadeIn);
            if (fadeOut > 0.001) {
                if (!chain.empty()) chain += ",";
                chain += fmt::format("fade=t=out:st={:.3f}:d={:.3f}", seconds - fadeOut, fadeOut);
            }
            graph += chain + "[v];";
        }
        // audio: mix, then fade with the picture
        if (!mixIn.empty()) {
            for (auto const& in : mixIn) graph += in;
            if (mixIn.size() > 1) graph += fmt::format("amix=inputs={}:normalize=0:dropout_transition=0,", mixIn.size());
            graph += "alimiter=limit=0.95";
            if (fadeIn > 0.001) graph += fmt::format(",afade=t=in:st=0:d={:.3f}", fadeIn);
            if (fadeOut > 0.001) graph += fmt::format(",afade=t=out:st={:.3f}:d={:.3f}", seconds - fadeOut, fadeOut);
            graph += "[a]";
        } else if (!graph.empty() && graph.back() == ';') {
            graph.pop_back();
        }

        args.insert(args.end(), {"-filter_complex", graph, "-map", fades ? "[v]" : "0:v"});
        if (fades) {
            args.insert(args.end(), {"-c:v", "libx264", "-preset", "veryfast", "-crf", std::to_string(job.crf), "-pix_fmt", "yuv420p"});
        } else {
            args.insert(args.end(), {"-c:v", "copy"});
        }
        if (!mixIn.empty()) args.insert(args.end(), {"-map", "[a]", "-c:a", "aac", "-b:a", "192k"});
        args.insert(args.end(), {"-t", fmt::format("{:.3f}", seconds), "-movflags", "+faststart", job.final});
        Process mux;
        std::string error;
        int code = mux.start(args, job.log, false, error) ? mux.wait() : -1;
        if (code == 0 && fileExists(job.final)) {
            removeFile(job.video);
            return "";
        }
        moveFile(job.video, job.final);
        return error.empty() ? "the fades / audio couldn't be added (see ffmpeg-log.txt)" : error;
    }

    void stop(std::string const& why) {
        auto& s = st();
        if (!s.active) return;
        s.active = false;
        unmute();
        if (s.rt) {
            s.rt->release();
            s.rt = nullptr;
        }
        auto enc = std::move(s.enc);
        s.busy = true;

        MuxJob job;
        job.ffmpeg = s.ffmpegPath;
        job.video = s.videoPath;
        job.final = s.finalPath;
        job.log = s.logPath;
        job.song = s.songPath;
        job.bell = s.audio ? s.bellPath : std::string();
        job.ding = s.audio ? s.dingPath : std::string();
        job.songOffset = s.songOffset;
        job.songStartFrame = s.songStartFrame;
        job.frames = s.frames;
        job.fps = s.fps;
        job.crf = s.crf;
        job.fadeIn = s.fadeIn;
        job.fadeOut = s.fadeOut;
        if (s.audio) job.sounds = std::move(s.sounds);
        s.sounds.clear();

        if (!why.empty()) Notification::create("Frame Perfect Counter: render stopped, " + why, NotificationIcon::Info)->show();
        Notification::create("Frame Perfect Counter: finishing the video...", NotificationIcon::Loading)->show();
        log::info("Render stopped after {} frames ({} during the replay, replay at tick {} = {:.2f}s){}{}", job.frames,
            s.replayFrames, g().tick, g().tick / 240.0, why.empty() ? "" : ": ", why);

        // finishing can take a while: do it off the game thread
        std::thread([enc, job = std::move(job)] {
            {
                std::lock_guard lock(enc->mutex);
                enc->closing = true;
            }
            enc->cv.notify_all();
            if (enc->writer.joinable()) enc->writer.join();
            int code = enc->ffmpeg.wait();

            std::string message;
            bool ok = code == 0 && fileExists(job.video);
            if (ok) {
                std::string audioNote = finishVideo(job);
                message = audioNote.empty() ? "video saved" : "video saved, but " + audioNote;
            } else {
                message = fmt::format("ffmpeg failed (exit code {}), see ffmpeg-log.txt in the renders folder", code);
            }
            queueInMainThread([ok, message] {
                st().busy = false;
                Notification::create("Frame Perfect Counter: " + message,
                    ok ? NotificationIcon::Success : NotificationIcon::Error, 4.f)->show();
                if (ok && settingBool("render-open-folder")) (void)file::openFolder(rendersDir());
            });
        }).detach();
    }
}

// fixed time step while rendering, and one captured frame per step
class $modify(FPCRenderScheduler, cocos2d::CCScheduler) {
    void update(float dt) {
        // only the game's own scheduler: one captured frame per game frame
        if (!fpc::render::active() || this != CCDirector::get()->getScheduler()) {
            CCScheduler::update(dt);
            return;
        }
        CCScheduler::update(fpc::render::frameDelta());
        fpc::render::afterSchedulerUpdate();
    }
};
