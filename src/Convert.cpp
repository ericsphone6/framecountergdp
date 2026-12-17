#include "Import.hpp"
#include "MacroScan.hpp"

#include <gdr/gdr.hpp>

#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

// Macro converter: any format the counter reads (GDR2, GDR, GDR JSON, Silicate) to any
// of GDR2, GDR (MessagePack), GDR JSON or Silicate SLC3.

namespace fpc {

    struct ExportReplay : gdr::Replay<ExportReplay, gdr::Input<>> {
        ExportReplay() : Replay("Frame Perfect Counter", 1) {}
    };

    char const* formatName(MacroFormat f) {
        switch (f) {
            case MacroFormat::Gdr2: return "GDR2";
            case MacroFormat::GdrBinary: return "GDR";
            case MacroFormat::GdrJson: return "GDR JSON";
            case MacroFormat::Slc: return "Silicate";
        }
        return "";
    }

    char const* formatExtension(MacroFormat f) {
        switch (f) {
            case MacroFormat::Gdr2: return ".gdr2";
            case MacroFormat::GdrBinary: return ".gdr";
            case MacroFormat::GdrJson: return ".gdr.json";
            case MacroFormat::Slc: return ".slc";
        }
        return "";
    }

    static MacroMeta metaOf(ImportedMacro const& m) {
        MacroMeta meta;
        meta.fps = m.rawFps > 0 ? m.rawFps : 240.0;
        meta.levelId = m.levelId;
        meta.levelName = m.levelName;
        return meta;
    }

    geode::Result<std::vector<uint8_t>, std::string> exportMacro(ImportedMacro const& m, MacroFormat f) {
        if (m.raw.empty()) return geode::Err(std::string("the macro has no inputs"));
        auto meta = metaOf(m);
        switch (f) {
            case MacroFormat::Gdr2: {
                ExportReplay r;
                r.framerate = meta.fps;
                r.gameVersion = 22091;
                r.levelInfo.id = meta.levelId;
                r.levelInfo.name = meta.levelName;
                double last = 0.0;
                for (auto const& in : m.raw) {
                    if (in.button != 1) r.platformer = true; // keeps left / right
                    double frame = std::max(0.0, in.frame);
                    last = std::max(last, frame);
                    r.inputs.push_back(gdr::Input<>(static_cast<uint64_t>(std::llround(frame)),
                        static_cast<uint8_t>(std::clamp(in.button, 1, 3)), in.p2, in.down));
                }
                r.duration = static_cast<float>(last / meta.fps);
                r.sortInputs();
                auto res = r.exportData();
                if (res.isErr()) return geode::Err("GDR2: " + res.unwrapErr());
                return geode::Ok(std::move(res).unwrap());
            }
            case MacroFormat::GdrBinary:
                return geode::Ok(writeGdrMsgpack(m.raw, meta));
            case MacroFormat::GdrJson: {
                auto text = writeGdrJson(m.raw, meta);
                return geode::Ok(std::vector<uint8_t>(text.begin(), text.end()));
            }
            case MacroFormat::Slc:
                return geode::Ok(writeSlc3(m.raw, meta.fps));
        }
        return geode::Err(std::string("unknown format"));
    }

    ImportedMacro macroFromRun(Recording const& rec, PlayLayer* pl) {
        ImportedMacro m;
        m.rec = rec;
        m.format = "this level's run";
        m.bot = "Frame Perfect Counter";
        m.fps = 240.0;
        m.rawFps = 240.0;
        for (auto const& in : rec.inputs) {
            // our ticks start at 1, macro frames at 0; sub-tick (CBF) timings round to the nearest frame
            m.raw.push_back({static_cast<double>(in.tick) - 1.0 + in.frac, in.button, !in.p1, in.down});
        }
        m.inputs = rec.inputs.size();
        if (pl && pl->m_level) {
            m.levelId = static_cast<uint32_t>(std::max(0, pl->m_level->m_levelID.value()));
            m.levelName = pl->m_level->m_levelName;
        }
        return m;
    }

    // ============================================================ popup

    static std::string lower(std::string s) {
        for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }

    // "Bloodbath.gdr.json" -> "Bloodbath"
    static std::string macroStem(std::string name) {
        for (char const* ext : {".gdr.json", ".gdr2", ".gdr", ".slc", ".json"}) {
            std::string e = ext;
            if (name.size() > e.size() && lower(name.substr(name.size() - e.size())) == e) {
                return name.substr(0, name.size() - e.size());
            }
        }
        return name;
    }

    static std::string safeFileName(std::string const& name) {
        std::string out;
        for (char c : name) {
            unsigned char u = static_cast<unsigned char>(c);
            if (std::isalnum(u) || c == ' ' || c == '-' || c == '_' || c == '.' || u >= 0x80) out += c;
        }
        while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
        return out.empty() ? std::string("macro") : out;
    }

    static asp::fs::Path convertedFolder() {
        auto dir = macrosFolder() / "converted";
        (void)file::createDirectoryAll(dir);
        return dir;
    }

    class ConverterPopup : public geode::Popup {
    public:
        static ConverterPopup* create() {
            auto* ret = new ConverterPopup();
            if (ret->initConverter()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

    protected:
        bool initConverter() {
            if (!Popup::init(420.f, 260.f)) return false;
            this->setID("macro-converter"_spr);
            this->setTitle("Macro Converter");

            m_info = CCLabelBMFont::create("", "chatFont.fnt", 390.f, kCCTextAlignmentCenter);
            m_info->setScale(0.8f);
            m_mainLayer->addChildAtPosition(m_info, Anchor::Center, {0.f, 58.f});

            m_sources = CCMenu::create();
            m_sources->setContentSize({400.f, 30.f});
            m_sources->setLayout(RowLayout::create()->setGap(8.f));
            m_mainLayer->addChildAtPosition(m_sources, Anchor::Center, {0.f, 18.f});

            auto* saveAs = CCLabelBMFont::create("Save as", "goldFont.fnt");
            saveAs->setScale(0.5f);
            m_mainLayer->addChildAtPosition(saveAs, Anchor::Center, {0.f, -14.f});

            m_formats = CCMenu::create();
            m_formats->setContentSize({400.f, 30.f});
            m_formats->setLayout(RowLayout::create()->setGap(6.f));
            m_mainLayer->addChildAtPosition(m_formats, Anchor::Center, {0.f, -38.f});

            m_bottom = CCMenu::create();
            m_bottom->setContentSize({400.f, 30.f});
            m_bottom->setLayout(RowLayout::create()->setGap(8.f));
            m_mainLayer->addChildAtPosition(m_bottom, Anchor::Bottom, {0.f, 24.f});

            this->refresh();
            return true;
        }

        void addButton(CCMenu* menu, char const* text, char const* bg, float scale, SEL_MenuHandler sel, int tag = 0) {
            auto* spr = ButtonSprite::create(text, "goldFont.fnt", bg, 0.8f);
            spr->setScale(scale);
            auto* btn = CCMenuItemSpriteExtra::create(spr, this, sel);
            btn->setTag(tag);
            menu->addChild(btn);
        }

        bool haveRun() const {
            Recording rec;
            auto* pl = PlayLayer::get();
            return pl && loadRecording(levelKey(pl), rec);
        }

        void refresh() {
            if (m_macro) {
                auto const& m = *m_macro;
                m_info->setString(fmt::format("{}\n{}, {} inputs at {:.0f} TPS{}", m_source, m.format, m.raw.size(), m.rawFps,
                    m.levelName.empty() ? std::string() : fmt::format(", level: {}", m.levelName)).c_str());
            } else {
                m_info->setString("Pick a macro (GDR2, GDR, GDR JSON or Silicate),\nchoose a format and save it.");
            }

            m_sources->removeAllChildren();
            this->addButton(m_sources, "Pick Macro File", "GJ_button_02.png", 0.6f, menu_selector(ConverterPopup::onPick));
            if (this->haveRun()) {
                this->addButton(m_sources, "This Level's Run", "GJ_button_02.png", 0.6f, menu_selector(ConverterPopup::onRun));
            }
            m_sources->updateLayout();

            m_formats->removeAllChildren();
            for (auto f : {MacroFormat::Gdr2, MacroFormat::GdrBinary, MacroFormat::GdrJson, MacroFormat::Slc}) {
                this->addButton(m_formats, formatName(f), f == m_out ? "GJ_button_01.png" : "GJ_button_04.png", 0.55f,
                    menu_selector(ConverterPopup::onFormat), static_cast<int>(f));
            }
            m_formats->updateLayout();

            m_bottom->removeAllChildren();
            this->addButton(m_bottom, "Convert & Save", m_macro ? "GJ_button_01.png" : "GJ_button_04.png", 0.65f,
                menu_selector(ConverterPopup::onConvert));
            this->addButton(m_bottom, "Converted Folder", "GJ_button_02.png", 0.55f, menu_selector(ConverterPopup::onOpenFolder));
            m_bottom->updateLayout();
        }

        void onPick(CCObject*) {
            file::FilePickOptions options;
            options.filters.push_back({"Bot macros", {"*.gdr2", "*.gdr", "*.json", "*.slc"}});
            Ref<ConverterPopup> self = this;
            async::spawn(file::pick(file::PickMode::OpenFile, std::move(options)), [self](file::PickResult result) {
                if (!self->getParent()) return;
                if (result.isErr()) {
                    Notification::create("Couldn't open the file picker: " + result.unwrapErr(), NotificationIcon::Error)->show();
                    return;
                }
                auto const& picked = result.unwrap();
                if (!picked) return;
                auto bytes = file::readBinary(*picked);
                if (!bytes) {
                    Notification::create("Couldn't read the macro: " + bytes.unwrapErr().toString(), NotificationIcon::Error)->show();
                    return;
                }
                auto macro = importMacro(bytes.unwrap());
                if (!macro) {
                    Notification::create("Can't read that macro: " + macro.unwrapErr(), NotificationIcon::Error, 4.f)->show();
                    return;
                }
                auto fileName = picked->filename() ? std::string(*picked->filename()) : std::string("macro");
                self->m_macro = std::move(macro).unwrap();
                self->m_source = fileName;
                self->m_name = macroStem(fileName);
                self->m_sourceExt = lower(fileName.substr(self->m_name.size()));
                auto parent = picked->parent();
                self->m_dir = parent ? std::optional<asp::fs::Path>(asp::fs::Path(*parent)) : std::nullopt;
                self->refresh();
            });
        }

        void onRun(CCObject*) {
            auto* pl = PlayLayer::get();
            Recording rec;
            if (!pl || !loadRecording(levelKey(pl), rec)) return;
            m_macro = macroFromRun(rec, pl);
            std::string level = pl->m_level ? std::string(pl->m_level->m_levelName) : std::string("level");
            m_source = "This level's run";
            m_name = level;
            m_sourceExt.clear();
            m_dir.reset();
            this->refresh();
        }

        void onFormat(CCObject* sender) {
            m_out = static_cast<MacroFormat>(static_cast<CCNode*>(sender)->getTag());
            this->refresh();
        }

        void onOpenFolder(CCObject*) {
            (void)file::openFolder(convertedFolder());
        }

        static void writeTo(asp::fs::Path const& path, std::vector<uint8_t> const& bytes) {
            auto res = file::writeBinary(path, bytes);
            if (!res) {
                Notification::create("Couldn't save: " + res.unwrapErr().toString(), NotificationIcon::Error, 4.f)->show();
                return;
            }
            auto name = path.filename() ? std::string(*path.filename()) : std::string("macro");
            Notification::create("Saved " + name, NotificationIcon::Success, 3.f)->show();
            log::info("Converted macro saved to {}", path.string());
        }

        void onConvert(CCObject*) {
            if (!m_macro) {
                Notification::create("Pick a macro first", NotificationIcon::Info)->show();
                return;
            }
            auto bytes = exportMacro(*m_macro, m_out);
            if (!bytes) {
                Notification::create("Convert failed: " + bytes.unwrapErr(), NotificationIcon::Error, 4.f)->show();
                return;
            }
            std::string ext = formatExtension(m_out);
            std::string fileName = safeFileName(m_name) + (ext == m_sourceExt ? " (converted)" : "") + ext;

#ifdef GEODE_IS_DESKTOP
            file::FilePickOptions options;
            options.defaultPath = (m_dir ? *m_dir : convertedFolder()) / fileName;
            options.filters.push_back({fmt::format("{} macro", formatName(m_out)), {"*" + ext}});
            auto data = std::make_shared<std::vector<uint8_t>>(std::move(bytes).unwrap());
            async::spawn(file::pick(file::PickMode::SaveFile, std::move(options)), [data](file::PickResult result) {
                if (result.isErr()) {
                    Notification::create("Couldn't open the save dialog: " + result.unwrapErr(), NotificationIcon::Error)->show();
                    return;
                }
                auto const& picked = result.unwrap();
                if (!picked) return; // cancelled
                writeTo(*picked, *data);
            });
#else
            auto path = convertedFolder() / fileName;
            for (int n = 2; path.exists() && n < 1000; n++) {
                path = convertedFolder() / (safeFileName(m_name) + fmt::format(" ({})", n) + ext);
            }
            writeTo(path, bytes.unwrap());
#endif
        }

        std::optional<ImportedMacro> m_macro;
        std::string m_source, m_name, m_sourceExt;
        std::optional<asp::fs::Path> m_dir;
        MacroFormat m_out = MacroFormat::Gdr2;
        CCLabelBMFont* m_info = nullptr;
        CCMenu* m_sources = nullptr;
        CCMenu* m_formats = nullptr;
        CCMenu* m_bottom = nullptr;
    };

    void openConverter() {
        auto* scene = CCDirector::get()->getRunningScene();
        if (scene && scene->getChildByID("macro-converter"_spr)) return;
        if (auto* popup = ConverterPopup::create()) popup->show();
    }
}
