#include "Analyzer.hpp"

#include <algorithm>
#include <cstdio>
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

    // ------------------------------------------------------------ recorder

    void recorderBeginAttempt(PlayLayer* pl) {
        auto& G = g();
        G.attempt = {};
        G.attemptEnded = false;
        G.attemptActive = pl && !pl->m_isPracticeMode && settingBool("record-attempts");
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
