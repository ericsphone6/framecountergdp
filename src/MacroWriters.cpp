#include "MacroWriters.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace fpc {

    namespace {
        struct Action {
            uint64_t frame;
            int button;
            bool p2;
            bool down;
        };

        std::vector<Action> sortedActions(std::vector<RawInput> const& raw) {
            std::vector<Action> out;
            out.reserve(raw.size());
            for (auto const& r : raw) {
                double f = std::max(0.0, r.frame);
                out.push_back({static_cast<uint64_t>(std::llround(f)), std::clamp(r.button, 1, 3), r.p2, r.down});
            }
            std::stable_sort(out.begin(), out.end(), [](Action const& a, Action const& b) { return a.frame < b.frame; });
            return out;
        }

        void put(std::vector<uint8_t>& out, uint64_t v, size_t bytes) {
            for (size_t i = 0; i < bytes; i++) out.push_back(static_cast<uint8_t>(v >> (8 * i)));
        }

        void putF64(std::vector<uint8_t>& out, double d) {
            uint64_t bits;
            std::memcpy(&bits, &d, 8);
            put(out, bits, 8);
        }

        double duration(std::vector<Action> const& acts, double fps) {
            return acts.empty() || fps <= 0 ? 0.0 : static_cast<double>(acts.back().frame) / fps;
        }
    }

    // ------------------------------------------------------------ SLC3

    std::vector<uint8_t> writeSlc3(std::vector<RawInput> const& raw, double fps) {
        auto acts = sortedActions(raw);
        std::vector<uint8_t> out;
        out.insert(out.end(), {'S', 'L', 'C', '3', 'R', 'P', 'L', 'Y'});
        put(out, 64, 2); // metadata size
        size_t metaStart = out.size();
        putF64(out, fps > 0 ? fps : 240.0);
        put(out, 0, 8); // seed
        put(out, 2, 4); // metadata version
        put(out, 0, 4); // build
        put(out, 0, 4); // randomness algorithm
        out.resize(metaStart + 64, 0);

        // the action atom
        put(out, 1, 4);
        size_t sizePos = out.size();
        put(out, 0, 8);
        size_t bodyStart = out.size();
        put(out, acts.size(), 8);

        // states: bit 0 hold, bit 1 player 2, bits 2-3 button, bits 4+ frame delta
        std::vector<uint64_t> states;
        std::vector<int> sizeExp;
        uint64_t prev = 0;
        for (auto const& a : acts) {
            uint64_t st = ((a.frame - prev) << 4) | (static_cast<uint64_t>(a.button) << 2) | (a.p2 ? 2u : 0u) | (a.down ? 1u : 0u);
            prev = a.frame;
            states.push_back(st);
            sizeExp.push_back(st < 0x100 ? 0 : st < 0x10000 ? 1 : st < 0x100000000ull ? 2 : 3);
        }
        // input sections: runs of same-size words, 2^n of them at a time (at most 2^15)
        size_t i = 0;
        while (i < states.size()) {
            size_t run = 1;
            while (i + run < states.size() && sizeExp[i + run] == sizeExp[i] && run < 32768) run++;
            int countExp = 0;
            while ((size_t{2} << countExp) <= run && countExp < 15) countExp++;
            size_t count = size_t{1} << countExp;
            put(out, (static_cast<uint64_t>(sizeExp[i]) << 12) | (static_cast<uint64_t>(countExp) << 8), 2);
            for (size_t k = 0; k < count; k++) put(out, states[i + k], size_t{1} << sizeExp[i]);
            i += count;
        }

        uint64_t size = out.size() - bodyStart;
        for (size_t b = 0; b < 8; b++) out[sizePos + b] = static_cast<uint8_t>(size >> (8 * b));
        out.push_back(0xCC);
        return out;
    }

    // ------------------------------------------------------------ GDR 1 JSON

    static std::string jsonString(std::string const& s) {
        std::string out = "\"";
        for (char c : s) {
            unsigned char u = static_cast<unsigned char>(c);
            switch (c) {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (u < 0x20) {
                        char buf[8];
                        std::snprintf(buf, sizeof(buf), "\\u%04x", u);
                        out += buf;
                    } else {
                        out += c;
                    }
            }
        }
        return out + "\"";
    }

    static std::string jsonNumber(double d) {
        // shortest text that reads back as exactly the same number
        char buf[64];
        for (int precision = 10; precision <= 17; precision++) {
            std::snprintf(buf, sizeof(buf), "%.*g", precision, d);
            if (std::strtod(buf, nullptr) == d) break;
        }
        std::string s = buf;
        if (s.find_first_of(".eE") == std::string::npos) s += ".0";
        return s;
    }

    std::string writeGdrJson(std::vector<RawInput> const& raw, MacroMeta const& meta) {
        auto acts = sortedActions(raw);
        std::string out = "{";
        out += "\"gameVersion\":" + jsonNumber(meta.gameVersion);
        out += ",\"description\":\"\",\"version\":1.0";
        out += ",\"duration\":" + jsonNumber(duration(acts, meta.fps));
        out += ",\"bot\":{\"name\":" + jsonString(meta.botName) + ",\"version\":" + std::to_string(meta.botVersion) + "}";
        out += ",\"level\":{\"id\":" + std::to_string(meta.levelId) + ",\"name\":" + jsonString(meta.levelName) + "}";
        out += ",\"author\":\"\",\"seed\":0,\"coins\":0,\"ldm\":false";
        out += ",\"framerate\":" + jsonNumber(meta.fps);
        out += ",\"inputs\":[";
        for (size_t i = 0; i < acts.size(); i++) {
            auto const& a = acts[i];
            if (i) out += ",";
            out += "{\"frame\":" + std::to_string(a.frame) + ",\"btn\":" + std::to_string(a.button) +
                   ",\"2p\":" + (a.p2 ? "true" : "false") + ",\"down\":" + (a.down ? "true" : "false") + "}";
        }
        out += "]}";
        return out;
    }

    // ------------------------------------------------------------ GDR 1 MessagePack

    namespace {
        struct Pack {
            std::vector<uint8_t> out;

            void be(uint64_t v, size_t bytes) {
                for (size_t i = bytes; i-- > 0;) out.push_back(static_cast<uint8_t>(v >> (8 * i)));
            }
            void map(size_t n) {
                if (n < 16) out.push_back(static_cast<uint8_t>(0x80 | n));
                else { out.push_back(0xde); be(n, 2); }
            }
            void array(size_t n) {
                if (n < 16) out.push_back(static_cast<uint8_t>(0x90 | n));
                else if (n < 0x10000) { out.push_back(0xdc); be(n, 2); }
                else { out.push_back(0xdd); be(n, 4); }
            }
            void str(std::string const& s) {
                size_t n = s.size();
                if (n < 32) out.push_back(static_cast<uint8_t>(0xa0 | n));
                else if (n < 0x100) { out.push_back(0xd9); be(n, 1); }
                else if (n < 0x10000) { out.push_back(0xda); be(n, 2); }
                else { out.push_back(0xdb); be(n, 4); }
                out.insert(out.end(), s.begin(), s.end());
            }
            void uint(uint64_t v) {
                if (v < 0x80) out.push_back(static_cast<uint8_t>(v));
                else if (v < 0x100) { out.push_back(0xcc); be(v, 1); }
                else if (v < 0x10000) { out.push_back(0xcd); be(v, 2); }
                else if (v < 0x100000000ull) { out.push_back(0xce); be(v, 4); }
                else { out.push_back(0xcf); be(v, 8); }
            }
            void f64(double d) {
                uint64_t bits;
                std::memcpy(&bits, &d, 8);
                out.push_back(0xcb);
                be(bits, 8);
            }
            void boolean(bool b) { out.push_back(b ? 0xc3 : 0xc2); }
        };
    }

    std::vector<uint8_t> writeGdrMsgpack(std::vector<RawInput> const& raw, MacroMeta const& meta) {
        auto acts = sortedActions(raw);
        Pack p;
        p.map(12);
        p.str("gameVersion"); p.f64(meta.gameVersion);
        p.str("description"); p.str("");
        p.str("version"); p.f64(1.0);
        p.str("duration"); p.f64(duration(acts, meta.fps));
        p.str("bot"); p.map(2); p.str("name"); p.str(meta.botName); p.str("version"); p.uint(static_cast<uint64_t>(std::max(meta.botVersion, 0)));
        p.str("level"); p.map(2); p.str("id"); p.uint(meta.levelId); p.str("name"); p.str(meta.levelName);
        p.str("author"); p.str("");
        p.str("seed"); p.uint(0);
        p.str("coins"); p.uint(0);
        p.str("ldm"); p.boolean(false);
        p.str("framerate"); p.f64(meta.fps);
        p.str("inputs");
        p.array(acts.size());
        for (auto const& a : acts) {
            p.map(4);
            p.str("frame"); p.uint(a.frame);
            p.str("btn"); p.uint(static_cast<uint64_t>(a.button));
            p.str("2p"); p.boolean(a.p2);
            p.str("down"); p.boolean(a.down);
        }
        return std::move(p.out);
    }
}
