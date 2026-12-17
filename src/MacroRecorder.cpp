#include "MacroRecorder.hpp"

#include "Analyzer.hpp"
#include "Import.hpp"
#include "MacroScan.hpp"

#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/utils/file.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <set>
#include <unordered_map>
#include <utility>

namespace fpc::macrorec {

    namespace {
        struct CheckpointState {
            uint32_t tick = 0;
            size_t inputs = 0;
            std::set<std::pair<int, bool>> held; // (button, player 1) held at the checkpoint
            PlayerExtra p1, p2;                  // practice fix: the full physics state
            bool hasP2 = false;
            RngState rng;                        // Fix Desyncs: randomness at the checkpoint
        };

        struct State {
            bool active = false;
            Recording rec;
            std::unordered_map<CheckpointObject*, CheckpointState> checkpoints;
            CheckpointObject* loaded = nullptr; // set while a respawn is going on
            int attempts = 0;
        };

        State& st() {
            static State s;
            return s;
        }

        std::set<std::pair<int, bool>> heldAt(std::vector<Input> const& inputs) {
            std::set<std::pair<int, bool>> held;
            for (auto const& in : inputs) {
                auto key = std::make_pair(in.button, in.p1);
                if (in.down) held.insert(key);
                else held.erase(key);
            }
            return held;
        }

        std::string safeName(std::string const& name) {
            std::string out;
            for (char c : name) {
                unsigned char u = static_cast<unsigned char>(c);
                if (std::isalnum(u) || c == ' ' || c == '-' || c == '_' || u >= 0x80) out += c;
            }
            while (!out.empty() && out.back() == ' ') out.pop_back();
            return out.empty() ? std::string("level") : out;
        }

        std::string timestamp() {
            auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
            std::tm tm{};
#ifdef GEODE_IS_WINDOWS
            localtime_s(&tm, &now);
#else
            localtime_r(&now, &tm);
#endif
            char buf[32];
            std::strftime(buf, sizeof(buf), "%Y-%m-%d %H-%M-%S", &tm);
            return buf;
        }

        MacroFormat chosenFormat() {
            auto f = settingString("recorder-format");
            if (f == "GDR") return MacroFormat::GdrBinary;
            if (f == "GDR JSON") return MacroFormat::GdrJson;
            if (f == "Silicate") return MacroFormat::Slc;
            return MacroFormat::Gdr2;
        }
    }

    bool active() {
        return st().active;
    }

    size_t inputCount() {
        return st().rec.inputs.size();
    }

    std::string statusText() {
        auto& s = st();
        if (!s.active) return "";
        return fmt::format("Recording a macro: {} inputs, tick {} (attempt {}). Finish the level to save it, "
                           "or use Stop & Save.", s.rec.inputs.size(), g().tick, s.attempts);
    }

    void start(PlayLayer* pl) {
        auto& s = st();
        if (!pl) return;
        s = {};
        s.active = true;
        // start from the top: old practice checkpoints would respawn mid-level
        if (pl->m_checkpointArray) pl->m_checkpointArray->removeAllObjects();
        g().pendingReset = true; // on the next frame
        log::info("Macro recording started");
    }

    void onInput(bool down, int button, bool isPlayer1) {
        auto& s = st();
        if (!s.active) return;
        s.rec.inputs.push_back(inputNow(down, button, isPlayer1));
    }

    void onCheckpointStored(PlayLayer* pl, CheckpointObject* cp) {
        auto& s = st();
        if (!s.active || !cp || !pl) return;
        CheckpointState c;
        c.tick = g().tick;
        // inputs that already happened (a press queued for the next step belongs after the checkpoint)
        c.inputs = static_cast<size_t>(std::count_if(s.rec.inputs.begin(), s.rec.inputs.end(),
            [&c](Input const& in) { return in.tick <= c.tick; }));
        std::vector<Input> before(s.rec.inputs.begin(), s.rec.inputs.begin() + static_cast<std::ptrdiff_t>(std::min(c.inputs, s.rec.inputs.size())));
        c.held = heldAt(before);
        if (pl->m_player1) c.p1.capture(pl->m_player1);
        if (pl->m_player2) {
            c.p2.capture(pl->m_player2);
            c.hasP2 = true;
        }
        if (fixDesyncs()) c.rng = captureRng(pl);
        s.checkpoints[cp] = std::move(c);
    }

    void onCheckpointLoaded(PlayLayer* pl, CheckpointObject* cp) {
        auto& s = st();
        if (!s.active || !pl) return;
        auto it = s.checkpoints.find(cp);
        if (it == s.checkpoints.end()) return;
        s.loaded = cp;
        // practice fix: put back what GD's own checkpoint doesn't
        if (pl->m_player1) it->second.p1.apply(pl->m_player1);
        if (it->second.hasP2 && pl->m_player2) it->second.p2.apply(pl->m_player2);
        if (it->second.rng.valid) applyRng(pl, it->second.rng);
    }

    void afterReset(PlayLayer* pl) {
        auto& s = st();
        if (!s.active) return;
        s.attempts++;
        auto it = s.loaded ? s.checkpoints.find(s.loaded) : s.checkpoints.end();
        s.loaded = nullptr;
        if (it == s.checkpoints.end()) {
            // a full restart: the macro starts over
            s.rec.inputs.clear();
            s.checkpoints.clear();
            return;
        }
        // respawned at a checkpoint: back to that point of the macro
        auto const& c = it->second;
        g().tick = c.tick;
        if (s.rec.inputs.size() > c.inputs) s.rec.inputs.resize(c.inputs);
        // buttons held at the checkpoint are let go on respawn: release them there
        for (auto const& [button, p1] : c.held) {
            Input in;
            in.tick = c.tick + 1;
            in.button = button;
            in.p1 = p1;
            in.down = false;
            s.rec.inputs.push_back(in);
        }
        (void)pl;
    }

    void stop(PlayLayer* pl, bool save, std::string const& why) {
        auto& s = st();
        if (!s.active) return;
        s.active = false;
        auto rec = std::move(s.rec);
        s.checkpoints.clear();
        if (!save || !pl) {
            log::info("Macro recording stopped{}", why.empty() ? "" : ": " + why);
            if (!why.empty()) Notification::create("Frame Perfect Counter: macro recording stopped, " + why, NotificationIcon::Info)->show();
            return;
        }
        if (rec.inputs.empty()) {
            Notification::create("Frame Perfect Counter: the macro has no inputs, nothing saved", NotificationIcon::Warning)->show();
            return;
        }
        std::stable_sort(rec.inputs.begin(), rec.inputs.end(), [](Input const& a, Input const& b) { return a.tick < b.tick; });
        rec.endTick = std::max<uint32_t>({g().tick, rec.inputs.back().tick + 1, 1});

        // it becomes this level's run: Count, Replay and Render use it
        saveRecording(levelKey(pl), rec);

        // and a macro file
        auto format = chosenFormat();
        auto macro = macroFromRun(rec, pl);
        macro.bot = "Frame Perfect Counter";
        auto bytes = exportMacro(macro, format);
        std::string level = pl->m_level ? std::string(pl->m_level->m_levelName) : std::string("level");
        if (!bytes) {
            Notification::create("Frame Perfect Counter: macro kept as this level's run, but the file couldn't be "
                "written: " + bytes.unwrapErr(), NotificationIcon::Warning, 4.f)->show();
            return;
        }
        auto dir = macrosFolder() / "recorded";
        (void)file::createDirectoryAll(dir);
        auto path = dir / (safeName(level) + " " + timestamp() + formatExtension(format));
        auto res = file::writeBinary(path, bytes.unwrap());
        if (!res) {
            Notification::create("Frame Perfect Counter: macro kept as this level's run, but the file couldn't be "
                "written: " + res.unwrapErr().toString(), NotificationIcon::Warning, 4.f)->show();
            return;
        }
        log::info("Macro saved: {} ({} inputs)", path.string(), rec.inputs.size());
        Notification::create(fmt::format("Frame Perfect Counter: macro saved ({} inputs, {}). It's this level's run now.",
            rec.inputs.size(), formatName(format)), NotificationIcon::Success, 4.f)->show();
    }

    void onComplete(PlayLayer* pl) {
        if (!st().active) return;
        stop(pl, true);
    }

    void onQuit(PlayLayer* pl) {
        if (!st().active) return;
        stop(pl, false, "you left the level (nothing saved)");
    }
}
