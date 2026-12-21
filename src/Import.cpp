#include "Import.hpp"
#include "Analyzer.hpp"

#include <gdr/gdr.hpp>

#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/loader/Loader.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>
#include <vector>

namespace fpc {

    // ------------------------------------------------------------ GDR 2 (.gdr2, binary)

    struct FPCReplay : gdr::Replay<FPCReplay, gdr::Input<>> {
        FPCReplay() : Replay("Frame Perfect Counter", 1) {}
    };

    // GDR2's "Phys" input data: where the player was at each click
    struct FPCPhysInput : gdr::Input<"Phys"> {
        float xPosition = 0.f;
        float yPosition = 0.f;
        float rotation = 0.f;
        double xVelocity = 0.0;
        double yVelocity = 0.0;

        void parseExtension(binary_reader& reader) override {
            reader >> xPosition >> yPosition >> rotation >> xVelocity >> yVelocity;
        }
        void saveExtension(binary_writer& writer) const override {
            writer << xPosition << yPosition << rotation << xVelocity << yVelocity;
        }
    };

    struct FPCPhysReplay : gdr::Replay<FPCPhysReplay, FPCPhysInput> {
        FPCPhysReplay() : Replay("Frame Perfect Counter", 1) {}
    };

    // the input data tag a GDR2 file says its inputs carry ("" = none)
    static std::string gdr2InputTag(std::span<uint8_t> data) {
        if (data.size() < 5) return "";
        binary_reader rd(data);
        std::array<char, 3> magic{};
        rd.read(magic);
        int version = 0;
        std::string tag;
        rd >> version >> tag;
        return tag;
    }

    // GDR frames start at 0 and count physics steps; our ticks start at 1. A replay
    // recorded at another rate (physics bypass) is mapped onto 240 TPS, with the
    // remainder kept as a sub-tick time.
    Input toInput(double frame, double fps, int button, bool player2, bool down) {
        double t = frame * 240.0 / (fps > 0 ? fps : 240.0) + 1.0;
        double whole = std::floor(t);
        Input in;
        in.tick = static_cast<uint32_t>(std::max(1.0, whole));
        in.frac = static_cast<float>(t - whole);
        if (in.frac < 1e-4f) in.frac = 0.f;
        in.button = button >= 1 && button <= 3 ? button : 1;
        in.p1 = !player2;
        in.down = down;
        return in;
    }

    void finishRecording(ImportedMacro& m) {
        std::stable_sort(m.rec.inputs.begin(), m.rec.inputs.end(), [](Input const& a, Input const& b) {
            return a.tick < b.tick;
        });
        // Macros don't say where the run ends: assume it finishes the level, and leave
        // room after the last input for the end of the level.
        uint32_t last = m.rec.inputs.empty() ? 0 : m.rec.inputs.back().tick;
        m.rec.endTick = last + 2400;
        m.rec.completed = true;
        m.inputs = m.rec.inputs.size();
    }

    template <class R>
    static geode::Result<ImportedMacro, std::string> fillGdr2(R const& rep, bool phys);

    static geode::Result<ImportedMacro, std::string> importGdr2(std::span<uint8_t const> data) {
        std::vector<uint8_t> copy(data.begin(), data.end());
        if (gdr2InputTag(std::span<uint8_t>(copy)) == "Phys") {
            auto res = FPCPhysReplay::importData(std::span<uint8_t>(copy));
            if (res.isErr()) return geode::Err("GDR2: " + res.unwrapErr());
            return fillGdr2(res.unwrap(), true);
        }
        auto res = FPCReplay::importData(std::span<uint8_t>(copy));
        if (res.isErr()) return geode::Err("GDR2: " + res.unwrapErr());
        return fillGdr2(res.unwrap(), false);
    }

    template <class R>
    static geode::Result<ImportedMacro, std::string> fillGdr2(R const& rep, bool phys) {
        ImportedMacro m;
        m.format = "GDR2";
        m.fps = rep.framerate;
        m.bot = rep.botInfo.name;
        m.levelId = rep.levelInfo.id;
        m.levelName = rep.levelInfo.name;
        m.rawFps = rep.framerate > 0 ? rep.framerate : 240.0;
        m.hasSeed = rep.seed != 0;
        m.seed = static_cast<uint32_t>(rep.seed);
        m.gameVersion = rep.gameVersion;
        m.hasLdm = true;
        m.ldm = rep.ldm;
        m.hasPlatformer = true;
        m.platformer = rep.platformer;
        for (auto const& in : rep.inputs) {
            auto out = toInput(static_cast<double>(in.frame), rep.framerate, in.button, in.player2, in.down);
            if constexpr (requires { in.xPosition; }) {
                if (phys) {
                    out.hasPhys = true;
                    out.physX = in.xPosition;
                    out.physY = in.yPosition;
                    out.physRot = in.rotation;
                    out.physVX = in.xVelocity;
                    out.physVY = in.yVelocity;
                }
            }
            m.rec.inputs.push_back(out);
            m.raw.push_back({static_cast<double>(in.frame), in.button >= 1 && in.button <= 3 ? in.button : 1, in.player2, in.down});
        }
        m.physics = phys;
        finishRecording(m);
        return geode::Ok(std::move(m));
    }

    // ------------------------------------------------------------ GDR 1 (.gdr / .gdr.json)

    static double num(matjson::Value const& v, double fallback = 0.0) {
        if (v.isNumber()) return v.asDouble().unwrapOr(fallback);
        if (v.isBool()) return v.asBool().unwrapOr(false) ? 1.0 : 0.0;
        return fallback;
    }

    static bool flag(matjson::Value const& v) {
        if (v.isBool()) return v.asBool().unwrapOr(false);
        if (v.isNumber()) return v.asDouble().unwrapOr(0.0) != 0.0;
        return false;
    }

    static geode::Result<ImportedMacro, std::string> importGdr1(matjson::Value const& root, std::string format) {
        if (!root.isObject() || !root.contains("inputs") || !root["inputs"].isArray()) {
            return geode::Err(std::string("not a GDR macro (no \"inputs\" list)"));
        }
        ImportedMacro m;
        m.format = std::move(format);
        m.fps = root.contains("framerate") ? num(root["framerate"], 240.0) : 240.0;
        if (root.contains("bot") && root["bot"].isObject() && root["bot"].contains("name") && root["bot"]["name"].isString()) {
            m.bot = root["bot"]["name"].asString().unwrapOr("");
        }
        if (root.contains("level") && root["level"].isObject()) {
            auto const& level = root["level"];
            if (level.contains("id")) m.levelId = static_cast<uint32_t>(std::max(0.0, num(level["id"])));
            if (level.contains("name") && level["name"].isString()) m.levelName = level["name"].asString().unwrapOr("");
        }
        if (root.contains("seed") && root["seed"].isNumber()) {
            double seed = num(root["seed"]);
            m.hasSeed = seed != 0.0;
            m.seed = static_cast<uint32_t>(static_cast<int64_t>(seed));
        }
        if (root.contains("gameVersion") && root["gameVersion"].isNumber()) {
            double v = num(root["gameVersion"]);
            m.gameVersion = static_cast<int>(v < 100.0 ? std::lround(v * 10000.0) : std::lround(v)); // 2.2074 or 22074
        }
        if (root.contains("ldm")) {
            m.hasLdm = true;
            m.ldm = flag(root["ldm"]);
        }
        if (root.contains("platformer")) {
            m.hasPlatformer = true;
            m.platformer = flag(root["platformer"]);
        }
        auto inputs = root["inputs"].asArray();
        if (inputs.isErr()) return geode::Err(std::string("bad \"inputs\" list"));
        for (auto const& in : inputs.unwrap()) {
            if (!in.isObject() || !in.contains("frame")) continue;
            int btn = in.contains("btn") ? static_cast<int>(num(in["btn"], 1)) : 1;
            bool p2 = in.contains("2p") && flag(in["2p"]);
            bool down = in.contains("down") && flag(in["down"]);
            m.rec.inputs.push_back(toInput(num(in["frame"]), m.fps, btn, p2, down));
            m.raw.push_back({num(in["frame"]), btn >= 1 && btn <= 3 ? btn : 1, p2, down});
        }
        m.rawFps = m.fps > 0 ? m.fps : 240.0;
        finishRecording(m);
        return geode::Ok(std::move(m));
    }

    // Minimal MessagePack reader (GDR 1 binary files are msgpack of the same JSON)
    class MsgPack {
    public:
        explicit MsgPack(std::span<uint8_t const> d) : m_data(d) {}

        geode::Result<matjson::Value, std::string> read(int depth = 0) {
            if (depth > 64) return geode::Err(std::string("msgpack: too deep"));
            uint8_t b;
            if (!this->byte(b)) return geode::Err(std::string("msgpack: unexpected end"));
            if (b <= 0x7f) return geode::Ok(matjson::Value(static_cast<double>(b)));
            if (b >= 0xe0) return geode::Ok(matjson::Value(static_cast<double>(static_cast<int8_t>(b))));
            if ((b & 0xf0) == 0x80) return this->map(b & 0x0f, depth);
            if ((b & 0xf0) == 0x90) return this->array(b & 0x0f, depth);
            if ((b & 0xe0) == 0xa0) return this->str(b & 0x1f);
            switch (b) {
                case 0xc0: return geode::Ok(matjson::Value(nullptr));
                case 0xc2: return geode::Ok(matjson::Value(false));
                case 0xc3: return geode::Ok(matjson::Value(true));
                case 0xc4: return this->skipSized(1, true);
                case 0xc5: return this->skipSized(2, true);
                case 0xc6: return this->skipSized(4, true);
                case 0xc7: return this->skipExt(1);
                case 0xc8: return this->skipExt(2);
                case 0xc9: return this->skipExt(4);
                case 0xca: {
                    uint64_t v;
                    if (!this->be(4, v)) break;
                    uint32_t u = static_cast<uint32_t>(v);
                    float f;
                    std::memcpy(&f, &u, 4);
                    return geode::Ok(matjson::Value(static_cast<double>(f)));
                }
                case 0xcb: {
                    uint64_t v;
                    if (!this->be(8, v)) break;
                    double d;
                    std::memcpy(&d, &v, 8);
                    return geode::Ok(matjson::Value(d));
                }
                case 0xcc: case 0xcd: case 0xce: case 0xcf: {
                    uint64_t v;
                    if (!this->be(1u << (b - 0xcc), v)) break;
                    return geode::Ok(matjson::Value(static_cast<double>(v)));
                }
                case 0xd0: case 0xd1: case 0xd2: case 0xd3: {
                    unsigned n = 1u << (b - 0xd0);
                    uint64_t v;
                    if (!this->be(n, v)) break;
                    int64_t s = n == 8 ? static_cast<int64_t>(v)
                        : static_cast<int64_t>(v << (64 - 8 * n)) >> (64 - 8 * n);
                    return geode::Ok(matjson::Value(static_cast<double>(s)));
                }
                case 0xd4: case 0xd5: case 0xd6: case 0xd7: case 0xd8: {
                    size_t n = 1u << (b - 0xd4);
                    if (m_pos + 1 + n > m_data.size()) break;
                    m_pos += 1 + n;
                    return geode::Ok(matjson::Value(nullptr));
                }
                case 0xd9: case 0xda: case 0xdb: {
                    uint64_t n;
                    if (!this->be(1u << (b - 0xd9), n)) break;
                    return this->str(static_cast<size_t>(n));
                }
                case 0xdc: case 0xdd: {
                    uint64_t n;
                    if (!this->be(b == 0xdc ? 2 : 4, n)) break;
                    return this->array(static_cast<size_t>(n), depth);
                }
                case 0xde: case 0xdf: {
                    uint64_t n;
                    if (!this->be(b == 0xde ? 2 : 4, n)) break;
                    return this->map(static_cast<size_t>(n), depth);
                }
                default: return geode::Err(fmt::format("msgpack: unknown type 0x{:02x}", b));
            }
            return geode::Err(std::string("msgpack: unexpected end"));
        }

    private:
        bool byte(uint8_t& out) {
            if (m_pos >= m_data.size()) return false;
            out = m_data[m_pos++];
            return true;
        }
        bool be(unsigned n, uint64_t& out) {
            if (m_pos + n > m_data.size()) return false;
            out = 0;
            for (unsigned i = 0; i < n; i++) out = (out << 8) | m_data[m_pos + i];
            m_pos += n;
            return true;
        }
        geode::Result<matjson::Value, std::string> str(size_t n) {
            if (m_pos + n > m_data.size()) return geode::Err(std::string("msgpack: string past the end"));
            std::string s(reinterpret_cast<char const*>(m_data.data() + m_pos), n);
            m_pos += n;
            return geode::Ok(matjson::Value(std::move(s)));
        }
        geode::Result<matjson::Value, std::string> skipSized(unsigned lenBytes, bool asString) {
            uint64_t n;
            if (!this->be(lenBytes, n) || m_pos + n > m_data.size()) return geode::Err(std::string("msgpack: data past the end"));
            m_pos += static_cast<size_t>(n);
            return geode::Ok(asString ? matjson::Value(std::string()) : matjson::Value(nullptr));
        }
        geode::Result<matjson::Value, std::string> skipExt(unsigned lenBytes) {
            uint64_t n;
            if (!this->be(lenBytes, n) || m_pos + 1 + n > m_data.size()) return geode::Err(std::string("msgpack: ext past the end"));
            m_pos += 1 + static_cast<size_t>(n);
            return geode::Ok(matjson::Value(nullptr));
        }
        geode::Result<matjson::Value, std::string> array(size_t n, int depth) {
            auto arr = matjson::Value::array();
            for (size_t i = 0; i < n; i++) {
                GEODE_UNWRAP_INTO(auto v, this->read(depth + 1));
                arr.push(std::move(v));
            }
            return geode::Ok(std::move(arr));
        }
        geode::Result<matjson::Value, std::string> map(size_t n, int depth) {
            auto obj = matjson::Value::object();
            for (size_t i = 0; i < n; i++) {
                GEODE_UNWRAP_INTO(auto key, this->read(depth + 1));
                GEODE_UNWRAP_INTO(auto val, this->read(depth + 1));
                std::string k = key.isString() ? key.asString().unwrapOr("") : key.dump();
                obj.set(k, std::move(val));
            }
            return geode::Ok(std::move(obj));
        }

        std::span<uint8_t const> m_data;
        size_t m_pos = 0;
    };

    // ------------------------------------------------------------ entry points

    geode::Result<ImportedMacro, std::string> importMacro(std::span<uint8_t const> data) {
        if ((data.size() >= 8 && std::memcmp(data.data(), "SLC3RPLY", 8) == 0) ||
            (data.size() >= 4 && std::memcmp(data.data(), "SILL", 4) == 0)) {
            return importSlc(data);
        }
        if (data.size() >= 3 && data[0] == 'G' && data[1] == 'D' && data[2] == 'R') {
            return importGdr2(data);
        }
        size_t i = 0;
        while (i < data.size() && (data[i] == ' ' || data[i] == '\n' || data[i] == '\r' || data[i] == '\t')) i++;
        if (i < data.size() && data[i] == '{') {
            std::string_view text(reinterpret_cast<char const*>(data.data()), data.size());
            auto json = matjson::parse(text);
            if (!json) return geode::Err(fmt::format("not valid JSON: {}", json.unwrapErr().message));
            return importGdr1(json.unwrap(), "GDR (JSON)");
        }
        if (!data.empty() && ((data[0] & 0xf0) == 0x80 || data[0] == 0xde || data[0] == 0xdf)) {
            MsgPack reader(data);
            auto root = reader.read();
            if (root.isErr()) return geode::Err(root.unwrapErr());
            return importGdr1(root.unwrap(), "GDR (binary)");
        }
        return geode::Err(std::string("unknown macro format. Supported: GDR (.gdr2, .gdr, .gdr.json) from xdBot, "
            "Eclipse, GDMegaOverlay, Mega Hack and other 2.2 bots, and Silicate (.slc)"));
    }

    geode::Result<ImportedMacro, std::string> importMacroFile(std::string const& pathUtf8) {
        auto bytes = file::readBinary(asp::fs::Path(pathUtf8));
        if (!bytes) return geode::Err("couldn't read the file: " + bytes.unwrapErr().toString());
        return importMacro(bytes.unwrap());
    }

    // Mods that change physics or how clicks are handled: a macro recorded without them
    // (or with different settings) desyncs while they're active
    static constexpr std::pair<char const*, char const*> kPhysicsMods[] = {
        {"syzzi.click_between_frames", "Click Between Frames"},
        {"solargd.input-buffer", "Input Buffer"},
        {"zilko.xdbot", "xdBot"},
        {"fig.zbot", "zBot"},
        {"adrian.pekobot", "PekoBot"},
        {"eclipse.eclipse-menu", "Eclipse Menu"},
        {"absolllute.megahack", "Mega Hack"},
        {"prevter.openhack", "OpenHack"},
        {"tobyadd.gdh", "GDH"},
        {"thesillydoggo.qolmod", "QOLMod"},
    };

    std::vector<std::string> macroWarnings(PlayLayer* pl, ImportedMacro const& m) {
        std::vector<std::string> out;
        auto* level = pl ? pl->m_level : nullptr;
        if (level && m.levelId != 0) {
            int here = level->m_levelID.value();
            if (here > 0 && static_cast<uint32_t>(here) != m.levelId) {
                out.push_back(fmt::format("It says it was recorded on another level{} (ID {}), this one is ID {}.",
                    m.levelName.empty() ? std::string() : " (\"" + m.levelName + "\")", m.levelId, here));
            }
        }
        if (std::fabs(m.fps - 240.0) > 0.01) {
            out.push_back(fmt::format("It was recorded at {:.0f} TPS (physics bypass). GD runs at 240 TPS, so the physics "
                "aren't the same: the clicks keep their timing, but it may still desync.", m.fps));
        }
        if (m.gameVersion > 0 && m.gameVersion < 22000) {
            out.push_back(fmt::format("It was recorded on GD {}.{} (before 2.2): the physics changed since then.",
                m.gameVersion / 10000, m.gameVersion % 10000));
        }
        if (level && m.hasLdm && level->m_lowDetailMode && m.ldm != level->m_lowDetailModeToggled) {
            out.push_back(fmt::format("It was recorded with Low Detail Mode {}, but it's {} here. Change it on the level's "
                "page (the toggle under the settings button), then open the level again.",
                m.ldm ? "on" : "off", m.ldm ? "off" : "on"));
        }
        if (pl && m.hasPlatformer && m.platformer != pl->m_isPlatformer) {
            out.push_back(fmt::format("It's a {} macro, but this is a {} level.", m.platformer ? "platformer" : "classic",
                pl->m_isPlatformer ? "platformer" : "classic"));
        }
        std::string mods;
        for (auto const& [id, name] : kPhysicsMods) {
            if (!Loader::get()->isModLoaded(id)) continue;
            if (!mods.empty()) mods += ", ";
            mods += name;
        }
        if (!mods.empty()) {
            out.push_back("These mods can change physics or clicks: " + mods + ". Turn off their TPS / physics bypass, "
                "speedhack, noclip, input changes and macro playback while checking, counting or replaying.");
        }
        return out;
    }

    // "importcheck-<level>" = "<inputs hash>|<macro seed>": the run is an import that wasn't checked yet
    bool importCheckPending(std::string const& key, Recording const& rec) {
        if (!settingBool("import-check")) return false;
        auto marker = Mod::get()->getSavedValue<std::string>("importcheck-" + key, "");
        if (marker.empty()) return false;
        return marker.substr(0, marker.find('|')) == recordingHash(rec.inputs);
    }

    bool startImportCheck(PlayLayer* pl, std::function<void()> then, std::string& error) {
        if (!pl) {
            error = "Not in a level.";
            return false;
        }
        auto key = levelKey(pl);
        Recording rec;
        if (!loadRecording(key, rec)) {
            error = "This level has no run to check.";
            return false;
        }
        Analyzer::ImportCheck opts;
        auto marker = Mod::get()->getSavedValue<std::string>("importcheck-" + key, "");
        if (auto bar = marker.find('|'); bar != std::string::npos && bar + 1 < marker.size()) {
            opts.seed = std::strtoull(marker.c_str() + bar + 1, nullptr, 10);
            opts.hasSeed = opts.seed != 0;
        }
        opts.fixAfter = settingBool("import-fix");
        return Analyzer::get().startImportCheck(pl, rec, opts, error, std::move(then));
    }

    void useMacro(PlayLayer* pl, ImportedMacro const& m, std::string const& fileName, std::string const& prefix,
        bool explicitImport) {
        if (!pl) return;
        if (m.rec.inputs.empty()) {
            Notification::create("That macro has no inputs", NotificationIcon::Warning)->show();
            return;
        }
        auto key = levelKey(pl);
        saveRecording(key, m.rec);
        // checked when it's first used (or right away, for macros picked by hand)
        Mod::get()->setSavedValue<std::string>("importcheck-" + key,
            fmt::format("{}|{}", recordingHash(m.rec.inputs), m.hasSeed ? std::to_string(m.seed) : std::string()));
        auto msg = fmt::format("{} {} ({}, {} inputs{}{})", prefix, fileName, m.format, m.inputs,
            std::fabs(m.fps - 240.0) > 0.01 ? fmt::format(", {:.0f} TPS mapped to 240", m.fps) : std::string(),
            m.bot.empty() ? std::string() : ", recorded with " + m.bot);
        if (m.physics) msg += ", with physics data: replays can't drift";
        log::info("{}", msg);
        Notification::create(msg, NotificationIcon::Success, 4.f)->show();

        auto warnings = macroWarnings(pl, m);
        for (auto const& w : warnings) log::warn("Macro warning: {}", w);
        if (warnings.empty() || !settingBool("import-warnings")) return;
        if (explicitImport) {
            std::string text = "This macro may desync here:";
            for (auto const& w : warnings) text += "\n- " + w;
            FLAlertLayer::create(nullptr, "Macro Warnings", text, "OK", nullptr, 420.f)->show();
        } else {
            Notification::create(fmt::format("Macro warning: {}{}", warnings.front(),
                warnings.size() > 1 ? fmt::format(" (+{} more in the log)", warnings.size() - 1) : std::string()),
                NotificationIcon::Warning, 5.f)->show();
        }
    }

    void pickAndImportMacro(geode::Function<void()> onDone) {
        file::FilePickOptions options;
        options.filters.push_back({"Bot macros (GDR, Silicate)", {"*.gdr2", "*.gdr", "*.json", "*.slc"}});
        async::spawn(file::pick(file::PickMode::OpenFile, std::move(options)),
            [onDone = std::move(onDone)](file::PickResult result) mutable {
                if (result.isErr()) {
                    Notification::create("Couldn't open the file picker: " + result.unwrapErr(), NotificationIcon::Error)->show();
                    return;
                }
                auto const& picked = result.unwrap();
                if (!picked) return; // cancelled
                auto* pl = PlayLayer::get();
                if (!pl) {
                    Notification::create("Open a level first, then import its macro", NotificationIcon::Warning)->show();
                    return;
                }
                auto bytes = file::readBinary(*picked);
                if (!bytes) {
                    Notification::create("Couldn't read the macro: " + bytes.unwrapErr().toString(), NotificationIcon::Error)->show();
                    return;
                }
                auto macro = importMacro(bytes.unwrap());
                if (!macro) {
                    Notification::create("Import failed: " + macro.unwrapErr(), NotificationIcon::Error, 4.f)->show();
                    return;
                }
                auto fileName = picked->filename() ? std::string(*picked->filename()) : std::string("macro");
                useMacro(pl, macro.unwrap(), fileName);
                if (onDone) onDone();
            });
    }
}
