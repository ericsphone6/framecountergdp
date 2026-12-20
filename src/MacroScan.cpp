#include "MacroScan.hpp"

#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/utils/file.hpp>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace fpc {

    namespace fs = std::filesystem;

    // ============================================================ helpers

    static std::string utf8(fs::path const& p) {
        auto s = p.u8string();
        return std::string(reinterpret_cast<char const*>(s.data()), s.size());
    }

    static fs::path toFs(asp::fs::Path const& p) {
        return fs::path(p.native());
    }

    static std::string lower(std::string s) {
        for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }

    // lower case letters and digits only, so "Bloodbath v2" matches "bloodbath_v2"
    static std::string squash(std::string const& s) {
        std::string out;
        for (char c : s) {
            unsigned char u = static_cast<unsigned char>(c);
            if (std::isalnum(u)) out += static_cast<char>(std::tolower(u));
            else if (u >= 0x80) out += c;
        }
        return out;
    }

    static std::string sourceName(std::string const& folder) {
        static std::map<std::string, std::string> const known = {
            {"eclipse.eclipse-menu", "Eclipse"},
            {"zilko.xdbot", "xdBot"},
            {"thesillydoggo.gdmegaoverlay", "GDMegaOverlay"},
            {"absolllute.megahack", "Mega Hack"},
            {"tobyadd.gdh", "GDH"},
            {"syzzi.click_between_frames", "Click Between Frames"},
            {"solargd.frame-perfect-counter", "Frame Perfect Counter"},
            {"peony.silicate", "Silicate"},
        };
        auto it = known.find(lower(folder));
        return it != known.end() ? it->second : folder;
    }

    asp::fs::Path macrosFolder() {
        auto dir = Mod::get()->getConfigDir() / "macros";
        (void)file::createDirectoryAll(dir);
        return dir;
    }

    struct Root {
        fs::path path;
        int depth = 4;
        bool perMod = false; // first folder level is a mod ID: use it as the source name
        std::string source;
    };

    struct Candidate {
        fs::path path;
        std::string source;
        int64_t modified = 0;
        bool nameHit = false;
    };

    static bool isMacroFile(fs::path const& p) {
        auto name = lower(utf8(p.filename()));
        auto ends = [&name](std::string const& ext) {
            return name.size() >= ext.size() && name.compare(name.size() - ext.size(), ext.size(), ext) == 0;
        };
        if (ends(".gdr2") || ends(".gdr") || ends(".slc")) return true;
        if (!ends(".json")) return false;
        if (ends(".gdr.json")) return true;
        // plain .json only inside a macros / replays folder
        auto parent = lower(utf8(p.parent_path()));
        return parent.find("macro") != std::string::npos || parent.find("replay") != std::string::npos;
    }

    // ============================================================ scanning

    static std::atomic<bool> s_scanning{false};

    void findMacros(PlayLayer* pl, geode::Function<void(MacroScan)> done) {
        uint32_t levelId = 0;
        std::string levelName;
        if (pl && pl->m_level) {
            levelId = static_cast<uint32_t>(std::max(0, pl->m_level->m_levelID.value()));
            levelName = pl->m_level->m_levelName;
        }

        std::vector<Root> roots;
        roots.push_back({toFs(dirs::getModsSaveDir()), 4, true, ""});
        roots.push_back({toFs(dirs::getModConfigDir()), 4, true, ""});
        roots.push_back({toFs(macrosFolder()), 3, false, "Macros folder"});
        for (auto const& base : {dirs::getSaveDir(), dirs::getGameDir()}) {
            for (char const* sub : {"replays", "macros", "Replays", "Macros"}) {
                roots.push_back({toFs(base / sub), 2, false, sub});
            }
        }
        std::string extra = settingString("macro-folders");
        size_t pos = 0;
        while (pos <= extra.size()) {
            size_t end = extra.find_first_of(";\n", pos);
            if (end == std::string::npos) end = extra.size();
            std::string folder = extra.substr(pos, end - pos);
            while (!folder.empty() && (folder.front() == ' ' || folder.front() == '"')) folder.erase(folder.begin());
            while (!folder.empty() && (folder.back() == ' ' || folder.back() == '"')) folder.pop_back();
            if (!folder.empty()) roots.push_back({toFs(asp::fs::Path(folder)), 5, false, "Your folder"});
            pos = end + 1;
        }

        std::thread([roots = std::move(roots), levelId, levelName, done = std::move(done)]() mutable {
            MacroScan scan;
            std::string wantName = squash(levelName);
            std::vector<Candidate> candidates;
            std::set<std::string> seen;
            size_t visited = 0;
            constexpr size_t kMaxVisited = 30000;
            constexpr uintmax_t kMaxSize = 64ull << 20;

            for (auto const& root : roots) {
                std::error_code ec;
                if (!fs::is_directory(root.path, ec)) continue;
                scan.folders++;
                fs::recursive_directory_iterator it(root.path, fs::directory_options::skip_permission_denied, ec), end;
                for (; !ec && it != end && visited < kMaxVisited; it.increment(ec)) {
                    visited++;
                    if (it.depth() >= root.depth) it.disable_recursion_pending();
                    std::error_code fec;
                    if (!it->is_regular_file(fec) || !isMacroFile(it->path())) continue;
                    if (it->file_size(fec) > kMaxSize || fec) continue;
                    auto key = utf8(fs::weakly_canonical(it->path(), fec));
                    if (!seen.insert(key.empty() ? utf8(it->path()) : key).second) continue;

                    Candidate c;
                    c.path = it->path();
                    if (root.perMod) {
                        auto rel = it->path().lexically_relative(root.path);
                        c.source = sourceName(rel.empty() ? std::string() : utf8(*rel.begin()));
                    } else {
                        c.source = root.source;
                    }
                    auto t = it->last_write_time(fec);
                    c.modified = fec ? 0 : static_cast<int64_t>(t.time_since_epoch().count());
                    c.nameHit = wantName.size() >= 3 && squash(utf8(it->path().stem())).find(wantName) != std::string::npos;
                    candidates.push_back(std::move(c));
                }
            }

            // read the newest macros (and every one named after the level) to see which level they're for
            std::stable_sort(candidates.begin(), candidates.end(), [](Candidate const& a, Candidate const& b) {
                if (a.nameHit != b.nameHit) return a.nameHit;
                return a.modified > b.modified;
            });
            constexpr size_t kMaxRead = 200;
            size_t read = 0;
            for (auto const& c : candidates) {
                if (read >= kMaxRead && !c.nameHit) break;
                read++;
                std::ifstream in(c.path, std::ios::binary);
                if (!in) continue;
                std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                auto res = importMacro(bytes);
                scan.checked++;
                if (res.isErr()) continue;
                auto m = std::make_shared<ImportedMacro>(std::move(res).unwrap());
                if (m->rec.inputs.empty()) continue;

                int match = 0;
                bool knowsLevel = m->levelId != 0 || !m->levelName.empty();
                if (levelId != 0 && m->levelId == levelId) match = 3;
                else if (!wantName.empty() && squash(m->levelName) == wantName) match = 2;
                // formats that don't store the level (Silicate): a file named exactly after it counts
                else if (!knowsLevel && !wantName.empty() && squash(utf8(c.path.stem())) == wantName) match = 2;
                else if (c.nameHit) match = 1;
                if (match == 0) continue;

                FoundMacro f;
                f.path = utf8(c.path);
                f.file = utf8(c.path.filename());
                f.source = c.source.empty() ? m->bot : c.source;
                f.match = match;
                f.modified = c.modified;
                f.macro = std::move(m);
                scan.found.push_back(std::move(f));
            }
            std::stable_sort(scan.found.begin(), scan.found.end(), [](FoundMacro const& a, FoundMacro const& b) {
                if (a.match != b.match) return a.match > b.match;
                return a.modified > b.modified;
            });
            log::info("Macro search: {} folders, {} macros read, {} for this level", scan.folders, scan.checked, scan.found.size());

            queueInMainThread([scan = std::move(scan), done = std::move(done)]() mutable {
                if (done) done(std::move(scan));
            });
        }).detach();
    }

    // ============================================================ auto detection

    void autoDetectMacro(PlayLayer* pl) {
        if (!pl || !settingBool("auto-detect-macros") || s_scanning) return;
        Recording existing;
        auto key = levelKey(pl);
        if (loadRecording(key, existing)) return; // this level already has a run
        s_scanning = true;
        findMacros(pl, [key](MacroScan scan) {
            s_scanning = false;
            auto* now = PlayLayer::get();
            if (!now || levelKey(now) != key) return; // left the level meanwhile
            Recording rec;
            if (loadRecording(key, rec)) return;   // got a run meanwhile
            for (auto const& f : scan.found) {
                if (f.match < 2 || !f.macro) continue; // only macros that say they're for this level
                useMacro(now, *f.macro, f.file, fmt::format("Found a macro for this level ({}):", f.source), false);
                return;
            }
        });
    }

    // ============================================================ finder popup

    static std::string matchText(int match) {
        switch (match) {
            case 3: return "same level ID";
            case 2: return "same level name";
            default: return "level name in the file name";
        }
    }

    class MacroFinderPopup : public geode::Popup {
    public:
        static MacroFinderPopup* create(geode::Function<void()> onUsed) {
            auto* ret = new MacroFinderPopup();
            ret->m_onUsed = std::move(onUsed);
            if (ret->initFinder()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

    protected:
        bool initFinder() {
            if (!Popup::init(440.f, 270.f)) return false;
            this->setID("macro-finder"_spr);
            this->setTitle("Find Macros");

            m_status = CCLabelBMFont::create("Searching your bots' macro folders...", "chatFont.fnt", 400.f, kCCTextAlignmentCenter);
            m_status->setScale(0.8f);
            m_mainLayer->addChildAtPosition(m_status, Anchor::Center, {0.f, 10.f});

            m_list = ScrollLayer::create({400.f, 170.f});
            m_list->m_contentLayer->setLayout(ScrollLayer::createDefaultListLayout(4.f));
            m_list->setVisible(false);
            m_mainLayer->addChildAtPosition(m_list, Anchor::Center, {-200.f, -92.f});

            auto* menu = CCMenu::create();
            menu->setContentSize({420.f, 30.f});
            menu->setLayout(RowLayout::create()->setGap(8.f));
            m_mainLayer->addChildAtPosition(menu, Anchor::Bottom, {0.f, 24.f});
            auto addButton = [this, menu](char const* text, SEL_MenuHandler sel) {
                auto* spr = ButtonSprite::create(text, "goldFont.fnt", "GJ_button_02.png", 0.8f);
                spr->setScale(0.55f);
                menu->addChild(CCMenuItemSpriteExtra::create(spr, this, sel));
            };
            addButton("Open Macros Folder", menu_selector(MacroFinderPopup::onOpenFolder));
            addButton("Search Again", menu_selector(MacroFinderPopup::onSearch));
            menu->updateLayout();

            this->search();
            return true;
        }

        void search() {
            m_status->setString("Searching your bots' macro folders...");
            m_status->setVisible(true);
            m_list->setVisible(false);
            Ref<MacroFinderPopup> self = this;
            findMacros(PlayLayer::get(), [self](MacroScan scan) {
                if (!self->getParent()) return; // closed meanwhile
                self->showResults(std::move(scan));
            });
        }

        void showResults(MacroScan scan) {
            m_found = std::move(scan.found);
            auto* content = m_list->m_contentLayer;
            content->removeAllChildren();
            if (m_found.empty()) {
                m_status->setString(fmt::format("No macros for this level in {} folders ({} macros checked).\n"
                    "Put .gdr2 / .gdr / .gdr.json / .slc files in the macros folder,\nor add your bot's folder in the "
                    "Macro Folders setting.", scan.folders, scan.checked).c_str());
                return;
            }
            m_status->setVisible(false);
            m_list->setVisible(true);
            for (size_t i = 0; i < m_found.size() && i < 60; i++) content->addChild(this->makeRow(i));
            content->setContentHeight(std::max(content->getContentHeight(), 170.f));
            content->updateLayout();
            m_list->scrollToTop();
        }

        CCNode* makeRow(size_t i) {
            auto const& f = m_found[i];
            auto* row = CCNode::create();
            row->setContentSize({400.f, 40.f});
            row->setAnchorPoint({0.f, 0.f});
            auto* bg = CCLayerColor::create({0, 0, 0, static_cast<GLubyte>(i % 2 ? 70 : 40)}, 400.f, 40.f);
            row->addChild(bg);

            auto* name = CCLabelBMFont::create(f.file.c_str(), "bigFont.fnt");
            name->setAnchorPoint({0.f, 0.5f});
            name->setScale(0.38f);
            if (name->getScaledContentSize().width > 300.f) name->setScale(0.38f * 300.f / name->getScaledContentSize().width);
            name->setPosition({8.f, 27.f});
            row->addChild(name);

            auto info = fmt::format("{}  -  {} inputs  -  {}", f.source.empty() ? std::string("unknown bot") : f.source,
                f.macro ? f.macro->inputs : 0, matchText(f.match));
            auto* sub = CCLabelBMFont::create(info.c_str(), "chatFont.fnt");
            sub->setAnchorPoint({0.f, 0.5f});
            sub->setScale(0.6f);
            sub->setColor(f.match >= 2 ? ccColor3B{130, 230, 135} : ccColor3B{200, 200, 200});
            sub->setPosition({8.f, 11.f});
            row->addChild(sub);

            auto* menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            menu->setContentSize({400.f, 40.f});
            row->addChild(menu);
            auto* spr = ButtonSprite::create("Use", "goldFont.fnt", "GJ_button_01.png", 0.8f);
            spr->setScale(0.6f);
            auto* btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(MacroFinderPopup::onUse));
            btn->setTag(static_cast<int>(i));
            btn->setPosition({365.f, 20.f});
            menu->addChild(btn);
            return row;
        }

        void onUse(CCObject* sender) {
            auto i = static_cast<size_t>(static_cast<CCNode*>(sender)->getTag());
            auto* pl = PlayLayer::get();
            if (!pl || i >= m_found.size() || !m_found[i].macro) return;
            useMacro(pl, *m_found[i].macro, m_found[i].file);
            auto onUsed = std::move(m_onUsed);
            this->onClose(nullptr);
            if (onUsed) onUsed();
        }

        void onOpenFolder(CCObject*) {
            (void)file::openFolder(macrosFolder());
        }

        void onSearch(CCObject*) {
            this->search();
        }

        geode::Function<void()> m_onUsed;
        CCLabelBMFont* m_status = nullptr;
        ScrollLayer* m_list = nullptr;
        std::vector<FoundMacro> m_found;
    };

    void openMacroFinder(geode::Function<void()> onUsed) {
        if (!PlayLayer::get()) return;
        if (auto* popup = MacroFinderPopup::create(std::move(onUsed))) popup->show();
    }
}
