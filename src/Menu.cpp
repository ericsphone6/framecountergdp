#include "Menu.hpp"

#include "Analyzer.hpp"
#include "Import.hpp"
#include "Playback.hpp"

#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>
#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/ui/Popup.hpp>

#include <algorithm>
#include <string>

namespace fpc {

    PauseLayer* findPauseLayer() {
        auto* scene = CCDirector::get()->getRunningScene();
        if (!scene) return nullptr;
        if (auto* pause = scene->getChildByType<PauseLayer>(0)) return pause;
        if (auto* pl = PlayLayer::get()) {
            if (auto* pause = pl->getChildByType<PauseLayer>(0)) return pause;
        }
        return nullptr;
    }

    FLAlertLayer* findCounterPopup() {
        auto* scene = CCDirector::get()->getRunningScene();
        return scene ? typeinfo_cast<FLAlertLayer*>(scene->getChildByID("counter-popup"_spr)) : nullptr;
    }

    void resumeLevel() {
        if (auto* pause = findPauseLayer()) {
            pause->onResume(nullptr);
        } else if (auto* pl = PlayLayer::get(); pl && pl->m_isPaused) {
            pl->resume();
        }
    }

    class CounterPopup : public geode::Popup {
    public:
        static CounterPopup* create() {
            auto* ret = new CounterPopup();
            if (ret->initPopup()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        void refresh() {
            auto* pl = PlayLayer::get();
            auto& an = Analyzer::get();
            auto& pb = Playback::get();
            std::string body;
            Recording rec;
            bool have = pl && loadRecording(levelKey(pl), rec);

            if (an.running()) {
                body = an.progressText();
            } else if (pb.active() || pb.pending()) {
                body = pb.statusText();
            } else {
                if (have) {
                    size_t jumps = std::count_if(rec.inputs.begin(), rec.inputs.end(), [](Input const& in) {
                        return in.down && in.button == 1;
                    });
                    body += fmt::format("Saved run: {} jumps, {}.\n", jumps,
                        rec.completed ? "completes the level" : fmt::format("ends at tick {}", rec.endTick));
                } else {
                    body += "No run for this level yet: play an attempt (practice off) or import a macro.\n";
                }
                auto const& shown = g().shown;
                if (!shown.results.empty()) {
                    body += fmt::format("Last count ({}): {} frame perfects, {} CBF frame perfects, {} jumps.\n",
                        shown.preset, shown.framePerfects(), shown.cbfFramePerfects(), shown.results.size());
                }
                body += "\nCount: tests every jump. Replay: plays the run with the HUD, rings and trajectories "
                        "(safe mode). Import: load a GDR macro (.gdr2 / .gdr / .gdr.json).";
            }
            m_info->setString(body.c_str());

            m_buttons->removeAllChildren();
            if (an.running()) {
                this->addButton("Stop Counting", menu_selector(CounterPopup::onStopCount), true);
            } else if (pb.active() || pb.pending()) {
                this->addButton("Stop Replay", menu_selector(CounterPopup::onStopReplay), true);
            } else {
                this->addButton("Count", menu_selector(CounterPopup::onCount), have);
                this->addButton("Replay", menu_selector(CounterPopup::onReplay), have);
                this->addButton("Import Macro", menu_selector(CounterPopup::onImport), true);
            }
            m_buttons->updateLayout();
        }

    protected:
        bool initPopup() {
            if (!Popup::init(400.f, 240.f)) return false;
            this->setID("counter-popup"_spr);
            this->setTitle("Frame Perfect Counter");

            m_info = CCLabelBMFont::create("", "chatFont.fnt", 470.f, kCCTextAlignmentCenter);
            m_info->setScale(0.75f);
            m_mainLayer->addChildAtPosition(m_info, Anchor::Center, {0.f, 12.f});

            m_buttons = CCMenu::create();
            m_buttons->setContentSize({380.f, 40.f});
            m_buttons->setLayout(RowLayout::create()->setGap(8.f));
            m_mainLayer->addChildAtPosition(m_buttons, Anchor::Bottom, {0.f, 32.f});

            this->refresh();
            return true;
        }

        void addButton(char const* text, SEL_MenuHandler sel, bool enabled) {
            auto* spr = ButtonSprite::create(text, "goldFont.fnt", enabled ? "GJ_button_01.png" : "GJ_button_04.png", 0.8f);
            spr->setScale(0.75f);
            auto* btn = CCMenuItemSpriteExtra::create(spr, this, sel);
            btn->setEnabled(enabled);
            m_buttons->addChild(btn);
        }

        bool startWith(bool replay) {
            auto* pl = PlayLayer::get();
            if (!pl) return false;
            Recording rec;
            loadRecording(levelKey(pl), rec);
            std::string error;
            bool ok = replay ? Playback::get().start(pl, rec, error) : Analyzer::get().start(pl, rec, error);
            if (!ok) {
                FLAlertLayer::create("Frame Perfect Counter", error, "OK")->show();
                return false;
            }
            this->onClose(nullptr);
            resumeLevel();
            return true;
        }

        void onCount(CCObject*) { this->startWith(false); }
        void onReplay(CCObject*) { this->startWith(true); }

        void onImport(CCObject*) {
            pickAndImportMacro([] {
                if (auto* popup = typeinfo_cast<CounterPopup*>(findCounterPopup())) popup->refresh();
            });
        }

        void onStopCount(CCObject*) {
            Analyzer::get().cancel(PlayLayer::get(), "counting cancelled", false);
            this->onClose(nullptr);
        }

        void onStopReplay(CCObject*) {
            Playback::get().stop(PlayLayer::get(), "replay stopped", true);
            this->onClose(nullptr);
            resumeLevel();
        }

        CCLabelBMFont* m_info = nullptr;
        CCMenu* m_buttons = nullptr;
    };

    void openCounterMenu() {
        if (!PlayLayer::get() || findCounterPopup()) return;
        if (auto* popup = CounterPopup::create()) popup->show();
    }

    bool onMenuKeybind() {
        auto* pl = PlayLayer::get();
        log::info("Open Counter Menu keybind pressed ({})", pl ? "in a level" : "not in a level");
        if (!pl) return false;
        if (auto* open = findCounterPopup()) {
            open->keyBackClicked(); // already open: close it
            return true;
        }
        if (pl->m_hasCompletedLevel || pl->m_levelEndAnimationStarted) return false;
        if (findPauseLayer()) {
            openCounterMenu();
            return true;
        }
        if (!pl->m_isPaused) pl->pauseGame(false);
        // GD can finish building the pause menu after this frame
        queueInMainThread([] {
            if (PlayLayer::get()) openCounterMenu();
        });
        return true;
    }
}
