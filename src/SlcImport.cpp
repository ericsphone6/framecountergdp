#include "Import.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Silicate macros (.slc). Written from the published layout of the format:
//
// SLC2: "SILL", f64 tps, u64 meta size + meta, u64 input count, u64 blob count,
//       blobs (u64 byte size, u64 start, u64 length), then every input as a
//       little-endian word of the blob's byte size: bit 0 hold, bit 1 player 2,
//       bits 2-4 type, bits 5+ frame delta. TPS inputs are followed by an f64. "EOM".
// SLC3: "SLC3RPLY", u16 meta size + meta (f64 tps first), then atoms (u32 id,
//       u64 size with flags in the top byte) and a 0xCC footer. The action atom
//       (id 1) holds a u64 action count and sections with a u16 header:
//       00 = inputs (2^n words: bit 0 hold, bit 1 player 2, bits 2-3 button,
//       0 = a press and release on the same frame, bits 4+ delta), 01 = the same
//       block repeated 2^r times, 10 = one special action (restart, full restart,
//       death + u64 seed; tps + f64; bugpoint).
//
// Action types: 1-3 jump/left/right, 4 restart, 5 full restart, 6 death, 7 tps, 8 bugpoint.

namespace fpc {

    namespace {
        struct Reader {
            std::span<uint8_t const> data;
            size_t pos = 0;
            bool ok = true;

            bool has(size_t n) const { return pos <= data.size() && data.size() - pos >= n; }

            uint64_t le(size_t n) {
                if (n > 8 || !has(n)) {
                    ok = false;
                    pos = data.size();
                    return 0;
                }
                uint64_t v = 0;
                for (size_t i = 0; i < n; i++) v |= static_cast<uint64_t>(data[pos + i]) << (8 * i);
                pos += n;
                return v;
            }

            double f64() {
                uint64_t bits = le(8);
                double v;
                std::memcpy(&v, &bits, 8);
                return v;
            }

            void skip(uint64_t n) {
                if (!has(static_cast<size_t>(std::min<uint64_t>(n, SIZE_MAX)))) {
                    ok = false;
                    pos = data.size();
                } else {
                    pos += static_cast<size_t>(n);
                }
            }
        };

        struct SlcAction {
            uint64_t frame = 0;
            int type = 0;
            bool down = false;
            bool p2 = false;
            double tps = 0.0;
        };

        constexpr size_t kMaxActions = 20'000'000;

        uint64_t lastFrame(std::vector<SlcAction> const& actions) {
            return actions.empty() ? 0 : actions.back().frame;
        }
    }

    // ------------------------------------------------------------ SLC 2

    static geode::Result<std::vector<SlcAction>, std::string> readSlc2(Reader& r, double& tps) {
        r.skip(4); // "SILL"
        tps = r.f64();
        r.skip(r.le(8)); // bot metadata
        uint64_t length = r.le(8);
        uint64_t blobCount = r.le(8);
        if (!r.ok || length > r.data.size() || blobCount > r.data.size() / 24 + 1) {
            return geode::Err(std::string("SLC2: damaged header"));
        }
        struct Blob {
            uint64_t size, start, len;
        };
        std::vector<Blob> blobs;
        for (uint64_t i = 0; i < blobCount; i++) blobs.push_back({r.le(8), r.le(8), r.le(8)});
        if (!r.ok) return geode::Err(std::string("SLC2: damaged blob table"));

        std::vector<SlcAction> out;
        out.reserve(static_cast<size_t>(length));
        uint64_t frame = 0;
        for (auto const& b : blobs) {
            if (b.size != 1 && b.size != 2 && b.size != 4 && b.size != 8) return geode::Err(std::string("SLC2: bad blob size"));
            if (b.len > length) return geode::Err(std::string("SLC2: bad blob length"));
            for (uint64_t i = 0; i < b.len; i++) {
                uint64_t state = r.le(static_cast<size_t>(b.size));
                SlcAction a;
                frame += state >> 5;
                a.frame = frame;
                a.type = static_cast<int>((state >> 2) & 0b111);
                a.down = (state & 1) != 0;
                a.p2 = (state & 2) != 0;
                if (a.type == 7) a.tps = r.f64();
                if (!r.ok) return geode::Err(std::string("SLC2: the file ends early"));
                out.push_back(a);
            }
        }
        // the type numbers of SLC2 match SLC3's (4 restart, 5 full restart, 6 death, 7 tps)
        return geode::Ok(std::move(out));
    }

    // ------------------------------------------------------------ SLC 3

    static void pushPlayer(std::vector<SlcAction>& actions, uint64_t state) {
        uint64_t frame = lastFrame(actions) + (state >> 4);
        int button = static_cast<int>((state >> 2) & 0b11);
        bool down = (state & 1) != 0;
        bool p2 = (state & 2) != 0;
        if (button == 0) {
            // a press and its release on the same frame
            actions.push_back({frame, 1, true, p2, 0.0});
            actions.push_back({frame, 1, false, p2, 0.0});
        } else {
            actions.push_back({frame, button, down, p2, 0.0});
        }
    }

    static bool readSection(Reader& r, std::vector<SlcAction>& actions, std::string& error) {
        uint64_t header = r.le(2);
        if (!r.ok) {
            error = "SLC3: the file ends early";
            return false;
        }
        switch (header >> 14) {
            case 0: { // inputs
                size_t size = size_t{1} << ((header >> 12) & 0b11);
                uint64_t count = uint64_t{1} << ((header >> 8) & 0b1111);
                for (uint64_t i = 0; i < count; i++) {
                    uint64_t state = r.le(size);
                    if (!r.ok) {
                        error = "SLC3: the file ends early";
                        return false;
                    }
                    pushPlayer(actions, state);
                }
                return true;
            }
            case 1: { // a block of inputs, repeated
                size_t size = size_t{1} << ((header >> 12) & 0b11);
                uint64_t count = uint64_t{1} << ((header >> 8) & 0b1111);
                uint64_t repeats = uint64_t{1} << ((header >> 3) & 0b11111);
                if (count * repeats * 2 + actions.size() > kMaxActions) {
                    error = "SLC3: too many actions";
                    return false;
                }
                std::vector<uint64_t> block;
                for (uint64_t i = 0; i < count; i++) block.push_back(r.le(size));
                if (!r.ok) {
                    error = "SLC3: the file ends early";
                    return false;
                }
                for (uint64_t k = 0; k < repeats; k++) {
                    for (auto state : block) pushPlayer(actions, state);
                }
                return true;
            }
            case 2: { // one special action
                size_t size = size_t{1} << ((header >> 8) & 0b11);
                int special = static_cast<int>((header >> 10) & 0b1111);
                SlcAction a;
                a.frame = lastFrame(actions) + r.le(size);
                switch (special) {
                    case 0: case 1: case 2: // restart, full restart, death (+ the seed to use)
                        r.le(8);
                        a.type = 4 + special;
                        break;
                    case 3: // tps
                        a.type = 7;
                        a.tps = r.f64();
                        break;
                    case 4: // bugpoint
                        a.type = 8;
                        break;
                    default:
                        error = "SLC3: unknown special action";
                        return false;
                }
                if (!r.ok) {
                    error = "SLC3: the file ends early";
                    return false;
                }
                actions.push_back(a);
                return true;
            }
            default:
                error = "SLC3: unknown section";
                return false;
        }
    }

    static geode::Result<std::vector<SlcAction>, std::string> readSlc3(Reader& r, double& tps) {
        r.skip(8); // "SLC3RPLY"
        uint64_t metaSize = r.le(2);
        size_t metaStart = r.pos;
        if (!r.ok || metaSize < 8) return geode::Err(std::string("SLC3: damaged header"));
        tps = r.f64();
        r.pos = metaStart;
        r.skip(metaSize);
        if (!r.ok || r.data.size() < r.pos + 1) return geode::Err(std::string("SLC3: damaged header"));

        size_t end = r.data.size() - 1; // 0xCC footer
        std::vector<SlcAction> actions;
        while (r.pos + 12 <= end) {
            uint64_t id = r.le(4);
            uint64_t size = r.le(8) & ~(0xFFull << 56);
            if (!r.ok || size > end - r.pos) return geode::Err(std::string("SLC3: damaged atom"));
            size_t atomEnd = r.pos + static_cast<size_t>(size);
            if (id == 1) { // actions
                uint64_t count = r.le(8);
                if (count > kMaxActions) return geode::Err(std::string("SLC3: too many actions"));
                size_t target = actions.size() + static_cast<size_t>(count);
                Reader section{r.data.subspan(0, atomEnd), r.pos};
                std::string error;
                while (actions.size() < target && section.pos < atomEnd) {
                    if (!readSection(section, actions, error)) return geode::Err(error);
                }
            }
            r.pos = atomEnd; // other atoms (markers, bot data) are skipped
        }
        return geode::Ok(std::move(actions));
    }

    // ------------------------------------------------------------ to a run

    geode::Result<ImportedMacro, std::string> importSlc(std::span<uint8_t const> data) {
        Reader r{data};
        double tps = 240.0;
        bool v3 = data.size() >= 8 && std::memcmp(data.data(), "SLC3RPLY", 8) == 0;
        auto read = v3 ? readSlc3(r, tps) : readSlc2(r, tps);
        if (read.isErr()) return geode::Err(read.unwrapErr());
        auto actions = std::move(read).unwrap();
        if (!(tps > 0.0 && tps < 100000.0)) tps = 240.0;

        // keep the run after the last restart
        size_t start = 0;
        for (size_t i = 0; i < actions.size(); i++) {
            if (actions[i].type == 4 || actions[i].type == 5) start = i + 1;
        }

        ImportedMacro m;
        m.format = v3 ? "Silicate (SLC3)" : "Silicate (SLC2)";
        m.bot = "Silicate";
        m.fps = tps;

        // the macro's own frames for converting: at its highest TPS, so nothing is lost
        double maxTps = tps;
        for (size_t i = start; i < actions.size(); i++) {
            if (actions[i].type == 7 && actions[i].tps > maxTps && actions[i].tps < 100000.0) maxTps = actions[i].tps;
        }
        m.rawFps = maxTps;

        // frames -> 240 TPS frames, through any TPS changes
        double curTps = tps;
        uint64_t segFrame = start > 0 ? actions[start - 1].frame : 0;
        double segAt240 = 0.0;
        for (size_t i = 0; i < actions.size(); i++) {
            auto const& a = actions[i];
            if (i < start) {
                if (a.type == 7 && a.tps > 0.0) curTps = a.tps;
                continue;
            }
            double at240 = segAt240 + static_cast<double>(a.frame - std::min(a.frame, segFrame)) * 240.0 / curTps;
            if (a.type == 7) {
                if (a.tps > 0.0) {
                    segAt240 = at240;
                    segFrame = a.frame;
                    curTps = a.tps;
                }
                continue;
            }
            if (a.type < 1 || a.type > 3) continue; // deaths, bugpoints
            m.rec.inputs.push_back(toInput(at240, 240.0, a.type, a.p2, a.down));
            m.raw.push_back({at240 * maxTps / 240.0, a.type, a.p2, a.down});
        }
        finishRecording(m);
        return geode::Ok(std::move(m));
    }
}
