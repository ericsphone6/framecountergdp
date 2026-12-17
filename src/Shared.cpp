#include "Analyzer.hpp"

#include <algorithm>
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
            out += fmt::format("{},{:.6f},{},{},{};", in.tick, in.frac, in.down ? 1 : 0, in.button, in.p1 ? 1 : 0);
        }
        Mod::get()->setSavedValue<std::string>("rec-" + key, out);
    }

    bool loadRecording(std::string const& key, Recording& out) {
        out = {};
        auto data = Mod::get()->getSavedValue<std::string>("rec-" + key, "");
        if (data.empty()) return false;
        auto head = split(data, '|');
        if (head.size() < 3 || head[0] != "1") return false;
        out.endTick = static_cast<uint32_t>(std::strtoul(head[1].c_str(), nullptr, 10));
        out.completed = head[2] == "1";
        if (head.size() >= 4) {
            for (auto const& rec : split(head[3], ';')) {
                unsigned tick = 0;
                float frac = 0.f;
                int down = 0, button = 1, p1 = 1;
                if (std::sscanf(rec.c_str(), "%u,%f,%d,%d,%d", &tick, &frac, &down, &button, &p1) == 5) {
                    out.inputs.push_back(Input{tick, frac, down != 0, button, p1 != 0});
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

    int windowTier(Result const& r) {
        if (r.desync || r.window > kMaxCountedWindow) return -1;
        if (r.window >= 9) return 0;
        if (r.window >= 7) return 1;
        if (r.window >= 5) return 2;
        if (r.window == 4) return 3;
        if (r.window == 3) return 4;
        if (r.window == 2) return 5;
        return 6; // 0-1 frames
    }

    char const* tierName(int tier) {
        static constexpr char const* names[kTierCount] = {"9-12", "7-8", "5-6", "4", "3", "2", "1"};
        return tier >= 0 && tier < kTierCount ? names[tier] : "";
    }

    cocos2d::ccColor3B tierTextColor(int tier) {
        static constexpr cocos2d::ccColor3B colors[kTierCount] = {
            {122, 118, 250}, // 9-12 periwinkle
            {110, 195, 245}, // 7-8 sky blue
            {130, 230, 135}, // 5-6 green
            {245, 245, 245}, // 4 white
            {245, 240, 110}, // 3 yellow
            {245, 180, 65},  // 2 orange
            {245, 95, 75},   // 1 red
        };
        return tier >= 0 && tier < kTierCount ? colors[tier] : cocos2d::ccColor3B{160, 160, 160};
    }

    cocos2d::ccColor3B tierRingColor(int tier) {
        static constexpr cocos2d::ccColor3B colors[kTierCount] = {
            {30, 70, 255},   // 9-12 blue
            {0, 225, 250},   // 7-8 cyan
            {40, 240, 140},  // 5-6 green
            {240, 240, 240}, // 4 white
            {255, 235, 40},  // 3 yellow
            {255, 150, 30},  // 2 orange
            {255, 55, 55},   // 1 red
        };
        return tier >= 0 && tier < kTierCount ? colors[tier] : cocos2d::ccColor3B{150, 150, 150};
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

    // ------------------------------------------------------------ recorder

    void recorderBeginAttempt(PlayLayer* pl) {
        auto& G = g();
        G.attempt = {};
        G.attemptEnded = false;
        G.attemptActive = pl && !pl->m_isPracticeMode && !G.playbackActive && settingBool("record-attempts");
    }

    void recorderInput(bool down, int button, bool isPlayer1) {
        auto& G = g();
        if (!G.attemptActive || G.attemptEnded) return;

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
        G.attempt.inputs.push_back(in);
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
