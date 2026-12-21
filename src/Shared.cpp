#include "Analyzer.hpp"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <cstdio>
#include <cstring>
#include <functional>
#include <sstream>
#include <cstdlib>
#include <cstdint>
#include <string>
#include <vector>

namespace fpc {

    Globals& g() {
        static Globals s_globals;
        return s_globals;
    }

    // ------------------------------------------------------------ settings

    bool settingBool(char const* key) {
        return Mod::get()->getSettingValue<bool>(key);
    }

    int64_t settingInt(char const* key) {
        return Mod::get()->getSettingValue<int64_t>(key);
    }

    std::string settingString(char const* key) {
        return Mod::get()->getSettingValue<std::string>(key);
    }

    double settingFloat(char const* key) {
        return Mod::get()->getSettingValue<double>(key);
    }

    // ------------------------------------------------------------ result set

    int ResultSet::framePerfects() const {
        return static_cast<int>(std::count_if(results.begin(), results.end(), [](Result const& r) {
            return r.isFramePerfect();
        }));
    }

    int ResultSet::cbfFramePerfects() const {
        return static_cast<int>(std::count_if(results.begin(), results.end(), [](Result const& r) {
            return r.isCbfFramePerfect();
        }));
    }

    int ResultSet::measured() const {
        return static_cast<int>(std::count_if(results.begin(), results.end(), [](Result const& r) {
            return r.measured();
        }));
    }

    // ------------------------------------------------------------ storage
    // Plain text so nothing depends on the JSON API: fields are split by ',',
    // records by ';', the header by '|'.

    std::string levelKey(PlayLayer* pl) {
        if (!pl || !pl->m_level) return "none";
        int id = pl->m_level->m_levelID.value();
        if (id > 0) return fmt::format("lvl-{}", id);
        auto h = std::hash<std::string>{}(std::string(pl->m_level->m_levelName));
        return fmt::format("local-{:x}", h);
    }

    static std::vector<std::string> split(std::string const& s, char sep) {
        std::vector<std::string> out;
        std::string cur;
        for (char c : s) {
            if (c == sep) {
                out.push_back(cur);
                cur.clear();
            } else {
                cur.push_back(c);
            }
        }
        if (!cur.empty()) out.push_back(cur);
        return out;
    }

    void saveRecording(std::string const& key, Recording const& rec) {
        std::string out = fmt::format("1|{}|{}|", rec.endTick, rec.completed ? 1 : 0);
        out.reserve(out.size() + rec.inputs.size() * 18);
        for (auto const& in : rec.inputs) {
            out += fmt::format("{},{:.6f},{},{},{}", in.tick, in.frac, in.down ? 1 : 0, in.button, in.p1 ? 1 : 0);
            if (in.hasPhys) out += fmt::format(",{},{},{},{},{}", in.physX, in.physY, in.physRot, in.physVX, in.physVY);
            out += ';';
        }
        Mod::get()->setSavedValue<std::string>("rec-" + key, out);
        std::string flags = !rec.seedLocked ? std::string()
            : rec.seed == 0x5EED5EEDull ? std::string("seed") : fmt::format("seed:{}", rec.seed);
        if (rec.seedFree) flags += flags.empty() ? "free" : " free";
        Mod::get()->setSavedValue<std::string>("recflags-" + key, flags);
    }

    bool loadRecording(std::string const& key, Recording& out) {
        out = {};
        auto data = Mod::get()->getSavedValue<std::string>("rec-" + key, "");
        if (data.empty()) return false;
        auto head = split(data, '|');
        if (head.size() < 3 || head[0] != "1") return false;
        out.endTick = static_cast<uint32_t>(std::strtoul(head[1].c_str(), nullptr, 10));
        out.completed = head[2] == "1";
        auto flags = Mod::get()->getSavedValue<std::string>("recflags-" + key, "");
        out.seedLocked = flags.find("seed") != std::string::npos;
        out.seedFree = flags.find("free") != std::string::npos;
        if (auto at = flags.find("seed:"); at != std::string::npos) {
            out.seed = std::strtoull(flags.c_str() + at + 5, nullptr, 10);
        }
        if (head.size() >= 4) {
            for (auto const& rec : split(head[3], ';')) {
                unsigned tick = 0;
                float frac = 0.f;
                int down = 0, button = 1, p1 = 1;
                float px = 0.f, py = 0.f, prot = 0.f;
                double pvx = 0.0, pvy = 0.0;
                int got = std::sscanf(rec.c_str(), "%u,%f,%d,%d,%d,%f,%f,%f,%lf,%lf", &tick, &frac, &down, &button, &p1, &px, &py,
                    &prot, &pvx, &pvy);
                if (got >= 5) {
                    Input in{tick, frac, down != 0, button, p1 != 0};
                    if (got == 10) {
                        in.hasPhys = true;
                        in.physX = px;
                        in.physY = py;
                        in.physRot = prot;
                        in.physVX = pvx;
                        in.physVY = pvy;
                    }
                    out.inputs.push_back(in);
                }
            }
        }
        return out.valid();
    }

    void saveResults(std::string const& key, ResultSet const& set) {
        std::string out = fmt::format("1|{}|{}|{}|", set.captureEnd, set.completed ? 1 : 0, set.preset);
        for (auto const& r : set.results) {
            int flags = (r.p2 ? 1 : 0) | (r.clampL ? 2 : 0) | (r.clampR ? 4 : 0) | (r.cbf ? 8 : 0) | (r.desync ? 16 : 0);
            out += fmt::format(
                "{},{:.6f},{},{},{},{},{:.5f},{:.2f},{:.2f},{:.2f},{:.2f};",
                r.tick, r.frac, flags, r.window, r.earlier, r.later, r.cbfWidth, r.x, r.y, r.xL, r.xR
            );
        }
        Mod::get()->setSavedValue<std::string>("res-" + key, out);
    }

    bool loadResults(std::string const& key, ResultSet& out) {
        out = {};
        auto data = Mod::get()->getSavedValue<std::string>("res-" + key, "");
        if (data.empty()) return false;
        auto head = split(data, '|');
        if (head.size() < 4 || head[0] != "1") return false;
        out.captureEnd = static_cast<uint32_t>(std::strtoul(head[1].c_str(), nullptr, 10));
        out.completed = head[2] == "1";
        out.preset = head[3];
        if (head.size() >= 5) {
            for (auto const& rec : split(head[4], ';')) {
                Result r;
                unsigned tick = 0;
                int flags = 0;
                if (std::sscanf(
                        rec.c_str(), "%u,%f,%d,%d,%d,%d,%f,%f,%f,%f,%f", &tick, &r.frac, &flags, &r.window, &r.earlier,
                        &r.later, &r.cbfWidth, &r.x, &r.y, &r.xL, &r.xR
                    ) == 11) {
                    r.tick = tick;
                    r.p2 = flags & 1;
                    r.clampL = flags & 2;
                    r.clampR = flags & 4;
                    r.cbf = flags & 8;
                    r.desync = flags & 16;
                    out.results.push_back(r);
                }
            }
        }
        return !out.results.empty();
    }

    // ------------------------------------------------------------ trajectories (binary file per level)

    static asp::fs::Path trajectoryFile(std::string const& key) {
        return Mod::get()->getSaveDir() / fmt::format("traj-{}.bin", key);
    }

    void saveTrajectories(std::string const& key, ResultSet const& set) {
        std::vector<uint8_t> out;
        auto put32 = [&](uint32_t v) {
            for (int i = 0; i < 4; i++) out.push_back(static_cast<uint8_t>(v >> (8 * i)));
        };
        auto putF = [&](float f) {
            uint32_t v;
            std::memcpy(&v, &f, 4);
            put32(v);
        };
        put32(0x31505046); // "FPP1"
        put32(static_cast<uint32_t>(set.paths.size()));
        for (auto const& rp : set.paths) {
            for (auto const* path : {&rp.early, &rp.late, &rp.earlyFail, &rp.lateFail}) {
                put32(static_cast<uint32_t>(path->size()));
                for (auto const& pt : *path) {
                    putF(pt.x);
                    putF(pt.y);
                }
            }
        }
        auto res = file::writeBinary(trajectoryFile(key), out);
        if (!res) log::warn("Couldn't save trajectories: {}", res.unwrapErr());
    }

    void loadTrajectories(std::string const& key, ResultSet& set) {
        set.paths.clear();
        auto res = file::readBinary(trajectoryFile(key));
        if (!res) return;
        auto const& data = res.unwrap();
        size_t pos = 0;
        auto get32 = [&](uint32_t& v) {
            if (pos + 4 > data.size()) return false;
            v = 0;
            for (int i = 0; i < 4; i++) v |= static_cast<uint32_t>(data[pos + i]) << (8 * i);
            pos += 4;
            return true;
        };
        uint32_t magic = 0, count = 0;
        if (!get32(magic) || magic != 0x31505046 || !get32(count) || count != set.results.size()) return;
        std::vector<ResultPaths> paths(count);
        for (auto& rp : paths) {
            for (auto* path : {&rp.early, &rp.late, &rp.earlyFail, &rp.lateFail}) {
                uint32_t n = 0;
                if (!get32(n) || n > 100000) return;
                path->reserve(n);
                for (uint32_t i = 0; i < n; i++) {
                    uint32_t xv = 0, yv = 0;
                    if (!get32(xv) || !get32(yv)) return;
                    float x, y;
                    std::memcpy(&x, &xv, 4);
                    std::memcpy(&y, &yv, 4);
                    path->push_back({x, y});
                }
            }
        }
        set.paths = std::move(paths);
    }

    // ------------------------------------------------------------ display helpers

    // ------------------------------------------------------------ HUD bands

    static constexpr cocos2d::ccColor3B kPalette[] = {
        {122, 118, 250}, {110, 195, 245}, {130, 230, 135}, {245, 245, 245},
        {245, 240, 110}, {245, 180, 65}, {245, 95, 75}, {255, 64, 255},
    };

    static cocos2d::ccColor3B boost(cocos2d::ccColor3B c) {
        // push the color away from grey: the rings read better saturated
        float grey = (c.r + c.g + c.b) / 3.f;
        auto ch = [grey](GLubyte v) {
            return static_cast<GLubyte>(std::clamp(grey + (static_cast<float>(v) - grey) * 2.f, 0.f, 255.f));
        };
        return {ch(c.r), ch(c.g), ch(c.b)};
    }

    static std::string trim(std::string s) {
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
        return s;
    }

    std::vector<Band> parseBands(std::string const& text, bool cbf) {
        std::vector<Band> out;
        size_t pos = 0;
        while (pos <= text.size()) {
            size_t comma = text.find(',', pos);
            if (comma == std::string::npos) comma = text.size();
            std::string entry = text.substr(pos, comma - pos);
            pos = comma + 1;

            Band band;
            bool hasColor = false;
            // "#RRGGBB" anywhere in the entry
            if (auto hash = entry.find('#'); hash != std::string::npos && hash + 7 <= entry.size()) {
                std::string hex = entry.substr(hash + 1, 6);
                bool ok = std::all_of(hex.begin(), hex.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)); });
                if (ok) {
                    auto v = std::strtoul(hex.c_str(), nullptr, 16);
                    band.color = {static_cast<GLubyte>(v >> 16), static_cast<GLubyte>(v >> 8), static_cast<GLubyte>(v)};
                    hasColor = true;
                    entry.erase(hash, 7);
                }
            }
            std::string label;
            if (auto eq = entry.find('='); eq != std::string::npos) {
                label = trim(entry.substr(eq + 1));
                entry = entry.substr(0, eq);
            }
            std::string range = trim(entry);
            if (range.empty()) continue;

            char* endp = nullptr;
            double lo = std::strtod(range.c_str(), &endp);
            if (endp == range.c_str() || lo < 0.0) continue;
            std::string rest = trim(std::string(endp));
            double hi = lo;
            if (rest == "+") {
                hi = 1e9;
            } else if (!rest.empty() && rest.front() == '-') {
                std::string second = trim(rest.substr(1));
                char* end2 = nullptr;
                hi = std::strtod(second.c_str(), &end2);
                if (end2 == second.c_str() || !trim(std::string(end2)).empty() || hi < lo) continue;
            } else if (!rest.empty()) {
                continue;
            } else if (cbf) {
                continue; // a CBF band needs a range
            }
            band.lo = lo;
            band.hi = hi;
            band.label = label.empty() ? range : label;
            if (!hasColor) band.color = kPalette[out.size() % std::size(kPalette)];
            band.ring = boost(band.color);
            out.push_back(band);
            if (out.size() >= 16) break;
        }
        return out;
    }

    static constexpr char const* kDefaultFrameBands =
        "9-12 #7A76FA, 7-8 #6EC3F5, 5-6 #82E687, 4 #F5F5F5, 3 #F5F06E, 2 #F5B441, 0-1=1 #F55F4B";
    static constexpr char const* kDefaultCbfBands =
        "0-0.25=<0.25 #FF40FF, 0.25-0.5 #FF288C, 0.5-0.75 #F55F4B, 0.75-1 #F5B441, 1-1.5 #F5F06E, 1.5-2 #82E687, "
        "2+ #6EC3F5";

    char const* defaultBandText(bool cbf) {
        return cbf ? kDefaultCbfBands : kDefaultFrameBands;
    }

    struct BandCache {
        bool dirty = true;
        int version = 0;
        std::vector<Band> frames;
        std::vector<Band> cbf;
        int maxWindow = 12;
    };

    static BandCache& bandCache() {
        static BandCache cache;
        if (cache.dirty) {
            cache.dirty = false;
            cache.version++;
            cache.frames = parseBands(settingString("hud-bands"), false);
            if (cache.frames.empty()) cache.frames = parseBands(kDefaultFrameBands, false);
            cache.cbf = parseBands(settingString("cbf-bands"), true);
            if (cache.cbf.empty()) cache.cbf = parseBands(kDefaultCbfBands, true);
            double top = 0.0;
            for (auto const& b : cache.frames) top = std::max(top, b.hi);
            if (settingBool("count-every-input") && top < 1e8) {
                // nothing is skipped: one more row for windows wider than every band
                Band wider;
                wider.lo = std::floor(top) + 1.0;
                wider.hi = 1e9;
                wider.label = fmt::format("{}+", static_cast<int>(wider.lo));
                wider.color = {170, 170, 170};
                wider.ring = {200, 200, 200};
                cache.frames.push_back(wider);
                top = 1e9;
            }
            cache.maxWindow = static_cast<int>(std::min(top, 1000.0));
        }
        return cache;
    }

    std::vector<Band> const& frameBands() { return bandCache().frames; }
    std::vector<Band> const& cbfBands() { return bandCache().cbf; }
    void bandsChanged() { bandCache().dirty = true; }
    int bandsVersion() { return bandCache().version; }
    int tierCount() { return static_cast<int>(frameBands().size()); }
    int maxCountedWindow() { return bandCache().maxWindow; }

    int windowTier(Result const& r) {
        if (r.desync) return -1;
        auto const& bands = frameBands();
        double w = std::max(r.window, 0);
        for (size_t i = 0; i < bands.size(); i++) {
            if (w >= bands[i].lo && w <= bands[i].hi) return static_cast<int>(i);
        }
        return -1;
    }

    int cbfBandOf(Result const& r) {
        if (r.desync || !r.cbf) return -1;
        auto const& bands = cbfBands();
        double w = r.cbfWidth;
        for (size_t i = 0; i < bands.size(); i++) {
            if (w >= bands[i].lo && (w < bands[i].hi || bands[i].hi == bands[i].lo)) return static_cast<int>(i);
        }
        return -1;
    }

    std::string tierName(int tier) {
        auto const& bands = frameBands();
        return tier >= 0 && tier < static_cast<int>(bands.size()) ? bands[tier].label : std::string();
    }

    cocos2d::ccColor3B tierTextColor(int tier) {
        auto const& bands = frameBands();
        return tier >= 0 && tier < static_cast<int>(bands.size()) ? bands[tier].color : cocos2d::ccColor3B{160, 160, 160};
    }

    cocos2d::ccColor3B tierRingColor(int tier) {
        auto const& bands = frameBands();
        return tier >= 0 && tier < static_cast<int>(bands.size()) ? bands[tier].ring : cocos2d::ccColor3B{150, 150, 150};
    }

    cocos2d::ccColor4F windowColor(Result const& r) {
        auto c = tierRingColor(windowTier(r));
        return {c.r / 255.f, c.g / 255.f, c.b / 255.f, 1.f};
    }

    std::string windowLabel(Result const& r) {
        std::string s = r.window <= 0 ? std::string("CBF") : fmt::format("{}f", r.window);
        if (r.clampL || r.clampR) s += "+";
        if (r.cbf) s += fmt::format(" {:.2f}", r.cbfWidth);
        return s;
    }

    std::string ringLabel(Result const& r) {
        std::string s = std::to_string(std::max(r.window, 0));
        if (r.clampL || r.clampR) s += "+";
        else if (r.frac > 0.f) s += "~";
        return s;
    }

    double clickPrecision(Result const& r, bool withCbf) {
        if (windowTier(r) < 0) return 0.0;
        double width = withCbf && r.cbf ? std::max(static_cast<double>(r.cbfWidth), 0.25)
                                        : std::max(static_cast<double>(r.window), 0.5);
        return 4.0 / width;
    }

    int windowSound(Result const& r) {
        if (r.desync) return 0;
        int bellMax = static_cast<int>(settingInt("bell-max-window"));
        int dingMin = static_cast<int>(settingInt("ding-min-window"));
        bool tight = r.window <= bellMax || (r.cbf && r.cbfWidth <= static_cast<float>(bellMax));
        if (tight && !(r.clampL || r.clampR) && settingBool("play-bell")) return 1;
        if (windowTier(r) >= 0 && r.window >= dingMin && settingBool("play-ding")) return 2;
        return 0;
    }

    float dingPitch(Result const& r) {
        if (!settingBool("ding-pitch")) return 1.f;
        double w = r.cbf ? static_cast<double>(r.cbfWidth) : static_cast<double>(r.window);
        double top = std::max(3.0, static_cast<double>(settingInt("ding-pitch-top"))); // normal pitch from here up
        double drop = std::clamp(static_cast<double>(settingInt("ding-pitch-drop")), 0.0, 24.0); // semitones at 2 frames
        double t = std::clamp((w - 2.0) / (top - 2.0), 0.0, 1.0);
        return static_cast<float>(std::pow(2.0, -drop * (1.0 - t) / 12.0));
    }

    // ------------------------------------------------------------ recorder

    void recorderBeginAttempt(PlayLayer* pl) {
        auto& G = g();
        G.attempt = {};
        G.attemptEnded = false;
        G.attemptActive = pl && !pl->m_isPracticeMode && !G.playbackActive && settingBool("record-attempts");
        G.attempt.seedLocked = seedLockOn();
    }

    // ------------------------------------------------------------ Fix Desyncs: randomness

    bool fixDesyncs() {
        return settingBool("fix-desyncs");
    }

    std::string recordingHash(std::vector<Input> const& inputs) {
        uint64_t h = 1469598103934665603ull; // FNV-1a
        auto mix = [&h](uint64_t v) {
            for (int i = 0; i < 8; i++) {
                h ^= (v >> (8 * i)) & 0xff;
                h *= 1099511628211ull;
            }
        };
        for (auto const& in : inputs) {
            uint32_t frac;
            std::memcpy(&frac, &in.frac, 4);
            mix(in.tick);
            mix(frac);
            mix(static_cast<uint64_t>(in.button) | (in.down ? 0x100u : 0u) | (in.p1 ? 0x200u : 0u));
        }
        return fmt::format("{:016x}", h);
    }

    bool runChecked(std::string const& key, Recording const& rec) {
        return Mod::get()->getSavedValue<std::string>("checked-" + key, "") == recordingHash(rec.inputs);
    }

    RngState captureRng(GJBaseGameLayer* layer) {
        RngState s;
        if (!layer) return s;
        s.fast = GameToolbox::getfast_srand();
        s.seed = layer->m_randomSeed;
        s.valid = true;
        return s;
    }

    void applyRng(GJBaseGameLayer* layer, RngState const& s) {
        if (!layer || !s.valid) return;
        layer->m_randomSeed = s.seed;
#ifndef GEODE_IS_IOS
        // GD's iOS binding for this writes to the Windows address: never call it there
        GameToolbox::fast_srand(s.fast);
#endif
    }

    bool seedLockOn() {
        return !g().seedFree && (fixDesyncs() || g().forceSeedLock);
    }

    void lockRandomSeed(GJBaseGameLayer* layer) {
        if (!layer || !seedLockOn()) return;
        RngState s;
        s.fast = g().seedValue;
        s.seed = g().seedValue;
        s.valid = true;
        applyRng(layer, s);
    }

    Input inputNow(bool down, int button, bool isPlayer1) {
        auto& G = g();
        Input in;
        in.down = down;
        in.button = button;
        in.p1 = isPlayer1;
        if (G.inProcessCommands) {
            // vanilla: queued inputs are handled at the start of the step
            in.tick = std::max<uint32_t>(1, G.tick);
            in.frac = G.halfTick ? 0.5f : 0.f;
        } else if (G.inStep) {
            // handled in the middle of a step (Click Between Frames). The exact point
            // isn't known here; the counter's resync pass finds it if 0.5 desyncs.
            in.tick = std::max<uint32_t>(1, G.tick);
            in.frac = 0.5f;
        } else {
            // between steps: takes effect on the next one
            in.tick = G.tick + 1;
            in.frac = 0.f;
        }
        return in;
    }

    void recorderInput(bool down, int button, bool isPlayer1) {
        auto& G = g();
        if (!G.attemptActive || G.attemptEnded) return;
        G.attempt.inputs.push_back(inputNow(down, button, isPlayer1));
    }

    void recorderEndAttempt(PlayLayer* pl, bool completed) {
        auto& G = g();
        if (!G.attemptActive || G.attemptEnded || !pl) return;
        G.attemptEnded = true;
        if (pl->m_isPracticeMode) return;

        G.attempt.endTick = std::max<uint32_t>(1, G.tick);
        G.attempt.completed = completed;
        if (G.attempt.inputs.empty()) return;

        auto key = levelKey(pl);
        Recording best;
        bool haveBest = loadRecording(key, best);
        bool replace = !haveBest
            || (completed)                                   // a finished run always wins (newest one)
            || (!best.completed && G.attempt.endTick > best.endTick); // otherwise the furthest attempt
        if (replace) {
            saveRecording(key, G.attempt);
            log::info("Saved recording for {}: {} inputs, end tick {}{}", key, G.attempt.inputs.size(),
                G.attempt.endTick, completed ? " (completed)" : "");
        }
    }

    // ------------------------------------------------------------ moving objects

    static uint64_t mix64(uint64_t x) {
        x ^= x >> 30;
        x *= 0xbf58476d1ce4e5b9ULL;
        x ^= x >> 27;
        x *= 0x94d049bb133111ebULL;
        x ^= x >> 31;
        return x;
    }

    void worldEvent(GJBaseGameLayer* layer, uint32_t kind, int64_t a, int64_t b) {
        auto& G = g();
        if (G.worldMuted || !Analyzer::get().running() || !isMainLayer(layer)) return;
        uint64_t e = mix64(static_cast<uint64_t>(kind) * 0x9e3779b97f4a7c15ULL ^ mix64(static_cast<uint64_t>(a)) ^
            (mix64(static_cast<uint64_t>(b)) << 1) ^ (static_cast<uint64_t>(G.tick) << 32));
        G.worldHash = mix64(G.worldHash ^ e);
    }

    // ------------------------------------------------------------ helpers

    bool isMainLayer(GJBaseGameLayer* layer) {
        auto* pl = PlayLayer::get();
        return pl && layer && static_cast<GJBaseGameLayer*>(pl) == layer;
    }

    bool correctPlayer(PlayLayer* pl, Input const& in) {
        if (!pl || !in.hasPhys) return false;
        // a "player 2" click moves player 2 only in dual / 2-player levels; otherwise it's player 1's
        bool p2Exists = pl->m_gameState.m_isDualMode || (pl->m_levelSettings && pl->m_levelSettings->m_twoPlayerMode);
        PlayerObject* p = !in.p1 && p2Exists ? pl->m_player2 : pl->m_player1;
        if (!p) return false;
        CCPoint target(in.physX, in.physY);
        // more than 2 blocks away isn't drift, it's another run (or data for the other player)
        if (p->m_position.getDistance(target) > 60.f) return false;
        p->m_position = target;
        p->setPosition(target);
        p->setRotation(in.physRot);
        p->m_yVelocity = in.physVY;
        if (p->m_isPlatformer) p->m_platformerXVelocity = in.physVX;
        return true;
    }

    void injectButton(PlayLayer* pl, Input const& in) {
        auto& G = g();
        bool prev = G.injecting;
        G.injecting = true;
        pl->handleButton(in.down, in.button, in.p1);
        G.injecting = prev;
    }

    // PlayerObject::resetCollisionLog is inlined on Windows, so it's rewritten here (same as CBF)
    void resetCollisionLog(PlayerObject* p) {
        p->m_collisionLogTop->removeAllObjects();
        p->m_collisionLogBottom->removeAllObjects();
        p->m_collisionLogLeft->removeAllObjects();
        p->m_collisionLogRight->removeAllObjects();
        p->m_lastCollisionLeft = -1;
        p->m_lastCollisionRight = -1;
        p->m_lastCollisionBottom = -1;
        p->m_lastCollisionTop = -1;
    }
}
