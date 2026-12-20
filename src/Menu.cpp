#include "Menu.hpp"

#include "Analyzer.hpp"
#include "Import.hpp"
#include "MacroRecorder.hpp"
#include "MacroScan.hpp"
#include "Playback.hpp"
#include "Render.hpp"

#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>
#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/utils/file.hpp>

#include <algorithm>
#include <cmath>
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

    // ============================================================ replay intro
    // Shown over the paused level before a replay starts: the level name, the
    // "precision is not difficulty" note and the run's raw precision. Click, tap or
    // press Esc to skip. When it ends the level resumes and the replay starts while
    // the card fades away.

    class IntroCard : public CCLayerColor {
    public:
        static IntroCard* create(PlayLayer* pl) {
            auto* ret = new IntroCard();
            if (ret->initCard(pl)) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        bool initCard(PlayLayer* pl) {
            if (!CCLayerColor::initWithColor({0, 0, 0, 255})) return false;
            this->setID("intro"_spr);
            auto win = CCDirector::get()->getWinSize();
            m_duration = static_cast<float>(std::clamp(settingFloat("intro-seconds"), 1.0, 15.0));

            std::string name = pl && pl->m_level ? std::string(pl->m_level->m_levelName) : std::string();
            if (name.empty()) name = "Unnamed Level";
            m_name = CCLabelBMFont::create(name.c_str(), "bigFont.fnt");
            m_name->setAnchorPoint({0.f, 0.5f});
            m_name->setColor({200, 200, 200});
            m_name->setScale(1.1f);
            float maxW = win.width * 0.86f;
            if (m_name->getScaledContentSize().width > maxW) {
                m_name->setScale(1.1f * maxW / m_name->getScaledContentSize().width);
            }
            m_name->setPosition({win.width * 0.06f, win.height * 0.56f});
            this->addChild(m_name);

            m_note = CCLabelBMFont::create("(Precision is not Difficulty)", "bigFont.fnt");
            m_note->setAnchorPoint({0.f, 0.f});
            m_note->setColor({150, 150, 150});
            m_note->setScale(0.42f);
            m_note->setPosition({8.f, 30.f});
            this->addChild(m_note);

            m_precision = CCLabelBMFont::create(precisionText().c_str(), "bigFont.fnt");
            m_precision->setAnchorPoint({0.f, 0.f});
            m_precision->setColor({215, 215, 215});
            m_precision->setScale(0.42f);
            if (m_precision->getScaledContentSize().width > win.width - 16.f) {
                m_precision->setScale(0.42f * (win.width - 16.f) / m_precision->getScaledContentSize().width);
            }
            m_precision->setPosition({8.f, 8.f});
            this->addChild(m_precision);

            this->setTouchEnabled(true);
            this->setKeypadEnabled(true);
            this->update(0.f);
            this->scheduleUpdate();
            return true;
        }

        static std::string precisionText() {
            auto const& rs = g().shown.results;
            if (rs.empty()) return "Raw Precision: count the run to see it";
            double raw = 0.0, cbf = 0.0;
            for (auto const& r : rs) {
                raw += clickPrecision(r, false);
                cbf += clickPrecision(r, true);
            }
            std::string text = fmt::format("Raw Precision: {:.2f}", raw);
            if (std::abs(cbf - raw) > 0.005) text += fmt::format(" ({:.2f} w/ CBF)", cbf);
            return text;
        }

        void registerWithTouchDispatcher() override {
            CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, -600, true);
        }

        bool ccTouchBegan(CCTouch*, CCEvent*) override {
            this->skip();
            return true;
        }

        void keyBackClicked() override { this->skip(); }

        void skip() {
            if (m_time < m_duration) m_time = m_duration;
        }

        void update(float dt) override {
            constexpr float textIn = 0.35f, fadeOut = 0.45f;
            m_time += dt;

            if (m_time >= m_duration && !m_resumed) {
                // the level resumes underneath and the replay starts while this fades
                m_resumed = true;
                this->setTouchEnabled(false);
                this->setKeypadEnabled(false);
                resumeLevel();
            }

            float text = std::min(m_time / textIn, 1.f);
            float card = 1.f;
            if (m_time > m_duration) {
                card = std::max(0.f, 1.f - (m_time - m_duration) / fadeOut);
                text = std::min(text, card);
            }
            this->setOpacity(static_cast<GLubyte>(255.f * card));
            for (auto* lbl : {m_name, m_note, m_precision}) lbl->setOpacity(static_cast<GLubyte>(255.f * text));

            if (m_time >= m_duration + fadeOut) {
                this->unscheduleUpdate();
                this->removeFromParentAndCleanup(true);
            }
        }

    private:
        CCLabelBMFont* m_name = nullptr;
        CCLabelBMFont* m_note = nullptr;
        CCLabelBMFont* m_precision = nullptr;
        float m_time = 0.f;
        float m_duration = 3.5f;
        bool m_resumed = false;
    };

    static CCNode* findIntro() {
        auto* scene = CCDirector::get()->getRunningScene();
        return scene ? scene->getChildByID("intro"_spr) : nullptr;
    }

    // Resume now, or after the intro when starting a replay
    static void resumeAfterIntro(bool replay) {
        auto* scene = CCDirector::get()->getRunningScene();
        auto* pl = PlayLayer::get();
        if (replay && scene && pl && settingBool("show-intro") && !findIntro()) {
            if (auto* card = IntroCard::create(pl)) {
                scene->addChild(card, 1000);
                return;
            }
        }
        resumeLevel();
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
            } else if (macrorec::active()) {
                body = macrorec::statusText();
            } else if (render::active()) {
                body = render::statusText() + "\n" + pb.statusText();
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
                        "(safe mode). Render: records the replay to an .mp4 with ffmpeg (Windows / macOS). "
                        "Record Macro: record your play like a bot. "
                        "Import / Find Macros: load a GDR or Silicate macro.";
                if (render::busy()) body += "\n\n" + render::statusText();
            }
            m_info->setString(body.c_str());

            m_buttons->removeAllChildren();
            if (an.running()) {
                this->addButton(an.fixing() ? "Stop Checking" : "Stop Counting", menu_selector(CounterPopup::onStopCount), true);
            } else if (macrorec::active()) {
                this->addButton("Stop & Save", menu_selector(CounterPopup::onStopRecordSave), true);
                this->addButton("Discard", menu_selector(CounterPopup::onStopRecordDiscard), true);
            } else if (render::active()) {
                this->addButton("Stop Render", menu_selector(CounterPopup::onStopRender), true);
            } else if (pb.active() || pb.pending()) {
                this->addButton("Stop Replay", menu_selector(CounterPopup::onStopReplay), true);
            } else {
                this->addButton("Count", menu_selector(CounterPopup::onCount), have);
                this->addButton("Replay", menu_selector(CounterPopup::onReplay), have);
                this->addButton("Render", menu_selector(CounterPopup::onRender), have && render::supported() && !render::busy());
                this->addButton("Import Macro", menu_selector(CounterPopup::onImport), true);
                this->addButton("Record Macro", menu_selector(CounterPopup::onRecord), !render::busy());
            }
            m_buttons->updateLayout();

            m_extra->removeAllChildren();
            this->addButton("Find Macros", menu_selector(CounterPopup::onFindMacros), true, m_extra, 0.55f, "GJ_button_02.png");
            if (!an.running() && !pb.active() && !pb.pending() && !macrorec::active() && !render::busy()) {
                Recording run;
                bool haveRun = pl && loadRecording(levelKey(pl), run);
                this->addButton("Fix Macro", menu_selector(CounterPopup::onFixMacro), haveRun, m_extra, 0.55f, "GJ_button_02.png");
            }
            this->addButton("Convert Macro", menu_selector(CounterPopup::onConvert), true, m_extra, 0.55f, "GJ_button_02.png");
            this->addButton("Edit Bands", menu_selector(CounterPopup::onEditBands), true, m_extra, 0.55f, "GJ_button_02.png");
            if (render::supported()) {
                this->addButton("Renders Folder", menu_selector(CounterPopup::onOpenRenders), true, m_extra, 0.55f, "GJ_button_02.png");
            }
            m_extra->updateLayout();
        }

    protected:
        bool initPopup() {
            if (!Popup::init(440.f, 250.f)) return false;
            this->setID("counter-popup"_spr);
            this->setTitle("Frame Perfect Counter");

            m_info = CCLabelBMFont::create("", "chatFont.fnt", 470.f, kCCTextAlignmentCenter);
            m_info->setScale(0.75f);
            m_mainLayer->addChildAtPosition(m_info, Anchor::Center, {0.f, 22.f});

            m_extra = CCMenu::create();
            m_extra->setContentSize({420.f, 30.f});
            m_extra->setLayout(RowLayout::create()->setGap(8.f));
            m_mainLayer->addChildAtPosition(m_extra, Anchor::Bottom, {0.f, 66.f});

            m_buttons = CCMenu::create();
            m_buttons->setContentSize({420.f, 40.f});
            m_buttons->setLayout(RowLayout::create()->setGap(8.f));
            m_mainLayer->addChildAtPosition(m_buttons, Anchor::Bottom, {0.f, 32.f});

            this->refresh();
            return true;
        }

        void addButton(char const* text, SEL_MenuHandler sel, bool enabled, CCMenu* menu = nullptr, float scale = 0.75f,
            char const* bg = "GJ_button_01.png") {
            auto* spr = ButtonSprite::create(text, "goldFont.fnt", enabled ? bg : "GJ_button_04.png", 0.8f);
            spr->setScale(scale);
            auto* btn = CCMenuItemSpriteExtra::create(spr, this, sel);
            btn->setEnabled(enabled);
            (menu ? menu : m_buttons)->addChild(btn);
        }

        void onRecord(CCObject*) {
            auto* pl = PlayLayer::get();
            if (!pl) return;
            macrorec::start(pl);
            Notification::create("Frame Perfect Counter: recording a macro. Beat the level (practice works) to save it.",
                NotificationIcon::Info, 3.f)->show();
            this->onClose(nullptr);
            resumeLevel();
        }

        void onStopRecordSave(CCObject*) {
            auto* pl = PlayLayer::get();
            macrorec::stop(pl, true);
            if (macrorec::checkPending(pl)) {
                // check it for desyncs right away (and fix it)
                this->onClose(nullptr);
                macrorec::startCheck(pl);
                resumeLevel();
                return;
            }
            this->refresh();
        }

        void onStopRecordDiscard(CCObject*) {
            macrorec::stop(PlayLayer::get(), false, "discarded");
            this->refresh();
        }

        void onConvert(CCObject*) {
            openConverter();
        }

        void onEditBands(CCObject*) {
            openBandEditor(false);
        }

        void onFindMacros(CCObject*) {
            openMacroFinder([] { CounterPopup::checkAfterImport(); });
        }

        // Check Imported Macros: a macro picked by hand gets played through right away
        static void checkAfterImport() {
            auto* pl = PlayLayer::get();
            auto* popup = typeinfo_cast<CounterPopup*>(findCounterPopup());
            Recording rec;
            auto key = pl ? levelKey(pl) : std::string();
            if (!pl || !loadRecording(key, rec) || !importCheckPending(key, rec) || Analyzer::get().running() ||
                Playback::get().active()) {
                if (popup) popup->refresh();
                return;
            }
            std::string error;
            if (!startImportCheck(pl, nullptr, error)) {
                log::warn("Couldn't check the imported macro: {}", error);
                if (popup) popup->refresh();
                return;
            }
            Notification::create("Frame Perfect Counter: checking the imported macro...", NotificationIcon::Loading, 2.f)->show();
            if (popup) popup->onClose(nullptr);
            resumeLevel();
        }

        // after the import check: count it like from the menu
        static void startCountAfterCheck() {
            auto* pl = PlayLayer::get();
            if (!pl) return;
            Recording rec;
            if (!loadRecording(levelKey(pl), rec)) return;
            std::string error;
            if (!Analyzer::get().start(pl, rec, error)) FLAlertLayer::create("Frame Perfect Counter", error, "OK")->show();
        }

        enum class Start { Count, Replay, Render };

        bool startWith(Start mode) {
            auto* pl = PlayLayer::get();
            if (!pl) return false;
            Recording rec;
            loadRecording(levelKey(pl), rec);
            std::string error;
            bool ok = false;
            if (importCheckPending(levelKey(pl), rec)) {
                // an imported macro that wasn't played through yet: check (and calibrate / fix) it first
                std::function<void()> then;
                if (mode == Start::Count) {
                    then = [] { startCountAfterCheck(); };
                } else {
                    bool render = mode == Start::Render;
                    then = [render] { startReplayAfterFix(render); };
                }
                if (startImportCheck(pl, std::move(then), error)) {
                    Notification::create("Frame Perfect Counter: checking the imported macro first...",
                        NotificationIcon::Loading, 2.f)->show();
                    this->onClose(nullptr);
                    resumeLevel();
                    return true;
                }
                FLAlertLayer::create("Frame Perfect Counter", error, "OK")->show();
                return false;
            }
            if (mode == Start::Count) {
                ok = Analyzer::get().start(pl, rec, error);
            } else if (fixDesyncs() && !runChecked(levelKey(pl), rec)) {
                // Fix Desyncs: play the run through first and fix it, then start the replay
                bool render = mode == Start::Render;
                ok = Analyzer::get().startFix(pl, rec, error, [render] { startReplayAfterFix(render); });
                if (ok) {
                    Notification::create("Frame Perfect Counter: checking the run for desyncs first...",
                        NotificationIcon::Loading, 2.f)->show();
                    this->onClose(nullptr);
                    resumeLevel();
                    return true;
                }
            } else {
                ok = startReplay(pl, rec, mode == Start::Render, error);
            }
            if (!ok) {
                FLAlertLayer::create("Frame Perfect Counter", error, "OK")->show();
                return false;
            }
            this->onClose(nullptr);
            resumeAfterIntro(mode != Start::Count);
            return true;
        }

        static bool startReplay(PlayLayer* pl, Recording const& rec, bool render, std::string& error) {
            if (!Playback::get().start(pl, rec, error)) return false;
            if (render && !render::begin(pl, error)) {
                Playback::get().stop(pl, "", false);
                return false;
            }
            return true;
        }

        // after Fix Desyncs checked the run: pause, then replay it (with the intro) like from the menu
        static void startReplayAfterFix(bool render) {
            auto* pl = PlayLayer::get();
            if (!pl) return;
            Recording rec;
            if (!loadRecording(levelKey(pl), rec)) return;
            std::string error;
            if (!pl->m_isPaused) pl->pauseGame(false);
            if (!startReplay(pl, rec, render, error)) {
                FLAlertLayer::create("Frame Perfect Counter", error, "OK")->show();
                return;
            }
            queueInMainThread([] { resumeAfterIntro(true); }); // the pause menu builds this frame
        }

        void onFixMacro(CCObject*) {
            auto* pl = PlayLayer::get();
            Recording rec;
            if (!pl || !loadRecording(levelKey(pl), rec)) return;
            std::string error;
            if (!Analyzer::get().startFix(pl, rec, error, nullptr)) {
                FLAlertLayer::create("Frame Perfect Counter", error, "OK")->show();
                return;
            }
            this->onClose(nullptr);
            resumeLevel();
        }

        void onCount(CCObject*) { this->startWith(Start::Count); }
        void onReplay(CCObject*) { this->startWith(Start::Replay); }
        void onRender(CCObject*) { this->startWith(Start::Render); }

        void onOpenRenders(CCObject*) {
            auto dir = render::rendersDir();
            (void)file::createDirectoryAll(dir);
            (void)file::openFolder(dir);
        }

        void onStopRender(CCObject*) {
            render::stop("");
            Playback::get().stop(PlayLayer::get(), "", true);
            this->onClose(nullptr);
            resumeLevel();
        }

        void onImport(CCObject*) {
            pickAndImportMacro([] { CounterPopup::checkAfterImport(); });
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
        CCMenu* m_extra = nullptr;
    };

    void openCounterMenu() {
        if (!PlayLayer::get() || findCounterPopup()) return;
        if (auto* popup = CounterPopup::create()) popup->show();
    }

    bool onMenuKeybind() {
        auto* pl = PlayLayer::get();
        log::info("Open Counter Menu keybind pressed ({})", pl ? "in a level" : "not in a level");
        if (!pl) return false;
        if (auto* intro = typeinfo_cast<IntroCard*>(findIntro())) {
            intro->skip(); // the keybind skips the replay intro
            return true;
        }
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
