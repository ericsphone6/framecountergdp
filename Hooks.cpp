#include "Analyzer.hpp"

#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>
#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/binding/LevelSettingsObject.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GameStatsManager.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/ui/Popup.hpp>

#include <algorithm>
#include <chrono>
#include <limits>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

using fpc::Analyzer;

using FPCIntVector = std::vector<int>;

// ================================================================ game layer

class $modify(FPCBaseLayer, GJBaseGameLayer) {
    // The frame driver. While counting, one drawn frame runs as many physics steps as
    // fit in the time budget, rewinding between test runs.
    void update(float dt) {
        if (!fpc::isMainLayer(this)) return GJBaseGameLayer::update(dt);

        auto& G = fpc::g();
        auto& an = Analyzer::get();
        auto* pl = PlayLayer::get();

        if (!an.running()) {
            if (G.pendingReset) {
                G.pendingReset = false;
                pl->resetLevel();
                an.applySavedStats(pl);
            }
            G.inStep = true;
            GJBaseGameLayer::update(dt);
            G.inStep = false;
            return;
        }

        using Clock = std::chrono::steady_clock;
        auto start = Clock::now();
        int stalls = 0;
        for (int guard = 0; guard < 200000 && an.running(); guard++) {
            double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
            if (guard > 0 && ms > an.budgetMs()) break;

            int steps = an.prepare(pl);
            if (!an.running() || steps < 0) break;
            if (steps == 0) continue;

            // GD turns this into exactly `steps` physics steps (time warp aside)
            float warp = pl->m_gameState.m_timeWarp;
            if (!(warp > 0.f)) warp = 1.f;
            float stepDt = std::min(1.f, warp) / 240.f;

            uint32_t before = G.tick;
            GJBaseGameLayer::update(stepDt * static_cast<float>(steps));
            an.afterSteps(pl);

            if (G.tick == before) {
                if (++stalls > 8) break; // GD is holding time back (resume timer etc.)
            } else {
                stalls = 0;
            }
        }
    }

    // GD calls this once per physics tick (plus half ticks, which aren't counted).
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (!fpc::isMainLayer(this)) return GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);

        auto& G = fpc::g();
        if (!isHalfTick && dt > 0.f) {
            G.tick++;
            G.split.p2Done = false;
            G.split.rot1 = false;
            G.split.rot2 = false;
            Analyzer::get().onTickStart(PlayLayer::get());
        }

        bool prevIn = G.inProcessCommands;
        bool prevHalf = G.halfTick;
        G.inProcessCommands = true;
        G.halfTick = isHalfTick;
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        G.inProcessCommands = prevIn;
        G.halfTick = prevHalf;
    }

    // ---- moving objects: everything that moves or changes the level goes into the
    // fingerprint the counter compares test runs against (only while counting)

    void spawnGroup(int group, bool ordered, double delay, FPCIntVector const& remapKeys, int triggerID, int controlID) {
        fpc::worldEvent(this, 1, group, static_cast<int64_t>(triggerID) * 1000003 + std::llround(delay * 10000.0));
        GJBaseGameLayer::spawnGroup(group, ordered, delay, remapKeys, triggerID, controlID);
    }

    void toggleGroup(int id, bool activate) {
        fpc::worldEvent(this, 2, id, activate ? 1 : 0);
        GJBaseGameLayer::toggleGroup(id, activate);
    }

    void triggerMoveCommand(EffectGameObject* object) {
        fpc::worldEvent(this, 3, object ? object->m_uniqueID : -1, 0);
        GJBaseGameLayer::triggerMoveCommand(object);
    }

    void playerTouchedTrigger(PlayerObject* player, EffectGameObject* object) {
        fpc::worldEvent(this, 4, object ? object->m_uniqueID : -1, player == m_player2 ? 1 : 0);
        GJBaseGameLayer::playerTouchedTrigger(player, object);
    }

    void pickupItem(EffectGameObject* object) {
        fpc::worldEvent(this, 5, object ? object->m_uniqueID : -1, 0);
        GJBaseGameLayer::pickupItem(object);
    }

    void activateEventTrigger(EventLinkTrigger* object, FPCIntVector const& remapKeys) {
        fpc::worldEvent(this, 6, object ? object->m_uniqueID : -1, 0);
        GJBaseGameLayer::activateEventTrigger(object, remapKeys);
    }

    void activateItemEditTrigger(ItemTriggerGameObject* object) {
        fpc::worldEvent(this, 7, object ? object->m_uniqueID : -1, 0);
        GJBaseGameLayer::activateItemEditTrigger(object);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        if (!fpc::isMainLayer(this)) return GJBaseGameLayer::handleButton(down, button, isPlayer1);

        auto& G = fpc::g();
        if (Analyzer::get().running()) {
            if (!G.injecting) return; // your own clicks don't count while the replay runs
        } else {
            fpc::recorderInput(down, button, isPlayer1);
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

// ================================================================ play layer

class $modify(FPCPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        fpcBeforeInit();
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        fpcAfterInit();
        return true;
    }

    static void fpcBeforeInit() {
        auto& G = fpc::g();
        G.tick = 0;
        G.split = {};
        G.pendingReset = false;
        G.worldHash = 0;
        G.worldMuted = false;
    }

    void fpcAfterInit() {
        auto& G = fpc::g();
        G.tick = 0;
        fpc::recorderBeginAttempt(this);
        fpc::loadResults(fpc::levelKey(this), G.shown);
        G.markersDirty = true;
        fpc::overlayAttach(this);
    }

    void resetLevel() {
        auto& G = fpc::g();
        if (G.restoring) return PlayLayer::resetLevel(); // counter rewind: it sets the tick itself

        bool counting = Analyzer::get().running();
        if (!counting) fpc::recorderEndAttempt(this, false); // a restart keeps the run up to here
        PlayLayer::resetLevel();
        G.tick = 0;
        G.split = {};
        if (!counting) fpc::recorderBeginAttempt(this);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (object && object == m_anticheatSpike) return PlayLayer::destroyPlayer(player, object);

        auto& an = Analyzer::get();
        if (an.running()) {
            an.onDeath(this); // test runs never really die, they just get marked
            return;
        }
        PlayLayer::destroyPlayer(player, object);
        if (m_playerDied) fpc::recorderEndAttempt(this, false);
    }

    void levelComplete() {
        auto& an = Analyzer::get();
        if (an.running()) {
            an.onLevelEnd(this);
            return;
        }
        fpc::recorderEndAttempt(this, true);
        PlayLayer::levelComplete();
    }

    void playEndAnimationToPos(cocos2d::CCPoint pos) {
        auto& an = Analyzer::get();
        if (an.running()) {
            an.onLevelEnd(this);
            return;
        }
        PlayLayer::playEndAnimationToPos(pos);
    }

    void playPlatformerEndAnimationToPos(cocos2d::CCPoint pos, bool instant) {
        auto& an = Analyzer::get();
        if (an.running()) {
            an.onLevelEnd(this);
            return;
        }
        PlayLayer::playPlatformerEndAnimationToPos(pos, instant);
    }

    void startMusic() {
        if (Analyzer::get().running()) return; // every rewind would restart the song
        PlayLayer::startMusic();
    }

    void onQuit() {
        auto& an = Analyzer::get();
        if (an.running()) an.cancel(this, "left the level, counting stopped", true);
        fpc::g().pendingReset = false;
        fpc::overlayDetach();
        PlayLayer::onQuit();
    }
};

// ================================================================ sub-tick (CBF) steps
// A press with a fractional time splits that physics step in two, the same way Click
// Between Frames does: move the player up to the press, collide, press, finish the step.

class $modify(FPCPlayer, PlayerObject) {
    void update(float dt) {
        auto& G = fpc::g();
        auto& sp = G.split;
        auto* pl = PlayLayer::get();
        if (sp.mid || !pl || !Analyzer::get().running()) return PlayerObject::update(dt);
        if (this == pl->m_player2 && sp.p2Done) return; // already stepped inside player 1's split
        if (sp.pending.empty() || this != pl->m_player1) return PlayerObject::update(dt);

        bool twoP = pl->m_levelSettings && pl->m_levelSettings->m_twoPlayerMode;
        bool dual = pl->m_gameState.m_isDualMode;
        PlayerObject* p2 = pl->m_player2;

        std::vector<fpc::Input> inputs = std::move(sp.pending);
        sp.pending.clear();
        std::stable_sort(inputs.begin(), inputs.end(), [](fpc::Input const& a, fpc::Input const& b) {
            return a.frac < b.frac;
        });

        bool anyClick = false, anyRelease = false, forP1 = false, forP2 = false;
        for (auto const& in : inputs) {
            if (in.down) anyClick = true;
            else anyRelease = true;
            if (twoP && !in.p1) forP2 = true;
            else forP1 = true;
        }
        auto canSplit = [&](PlayerObject* p, PlayerObject* other) {
            return p->m_isOnGround || p->m_isDashing || p->m_isDart || p->m_isBird || p->m_isShip || p->m_isSwing ||
                (p->m_isRobot && anyRelease) || (p->m_touchingRings->count() > 0 && anyClick) ||
                (dual && other && other->m_touchingRings->count() > 0 && anyClick);
        };
        bool s1 = (twoP ? forP1 : true) && canSplit(this, p2);
        bool s2 = dual && p2 && (twoP ? forP2 : true) && canSplit(p2, this);

        if (!s1 && !s2) {
            // mid-air with nothing to hit: the timing inside the step can't matter (CBF does the same)
            for (auto const& in : inputs) fpc::injectButton(pl, in);
            PlayerObject::update(dt);
            return;
        }

        constexpr float tiny = std::numeric_limits<float>::min();
        sp.mid = true;
        auto start1 = this->getPosition();
        auto start2 = p2 ? p2->getPosition() : cocos2d::CCPoint{0.f, 0.f};
        bool ground1 = m_isOnGround;
        bool ground2 = p2 ? p2->m_isOnGround : false;
        float elapsed = 0.f;
        bool first = true;

        for (auto const& in : inputs) {
            float f = std::clamp(in.frac, 0.f, 1.f);
            float sub = std::max(tiny, dt * (f - elapsed));
            if (s1) {
                PlayerObject::update(sub);
                if (first && ((m_yVelocity < 0) != m_isUpsideDown)) m_isOnGround = ground1;
                pl->checkCollisions(this, (!m_isOnSlope || m_isDart) ? 0.f : dt, true);
                PlayerObject::updateRotation(sub);
                fpc::resetCollisionLog(this);
            }
            if (s2) {
                p2->update(sub);
                if (first && ((p2->m_yVelocity < 0) != p2->m_isUpsideDown)) p2->m_isOnGround = ground2;
                pl->checkCollisions(p2, (!p2->m_isOnSlope || p2->m_isDart) ? 0.f : dt, true);
                p2->updateRotation(sub);
                fpc::resetCollisionLog(p2);
            }
            fpc::injectButton(pl, in);
            elapsed = f;
            first = false;
        }

        float rest = std::max(tiny, dt * (1.f - elapsed));
        PlayerObject::update(s1 ? rest : dt);
        if (s2) p2->update(rest);
        sp.mid = false;

        sp.p2Done = s2;
        sp.rot1 = s1;
        sp.rotDt1 = rest;
        sp.start1 = start1;
        sp.rot2 = s2;
        sp.rotDt2 = rest;
        sp.start2 = start2;
    }

    // GD calls this at the end of the step: finish the rotation of the last part of a
    // split step and fix the last position (move triggers and spider read it).
    void updateRotation(float t) {
        auto& sp = fpc::g().split;
        auto* pl = PlayLayer::get();
        if (pl && !sp.mid) {
            if (this == pl->m_player1 && sp.rot1) {
                sp.rot1 = false;
                PlayerObject::updateRotation(sp.rotDt1);
                m_lastPosition = sp.start1;
                return;
            }
            if (this == pl->m_player2 && sp.rot2) {
                sp.rot2 = false;
                PlayerObject::updateRotation(sp.rotDt2);
                m_lastPosition = sp.start2;
                return;
            }
        }
        PlayerObject::updateRotation(t);
    }
};

// ================================================================ stats

class $modify(FPCStats, GameStatsManager) {
    void incrementStat(char const* key, int amount) {
        if (Analyzer::get().running()) return; // replays don't add jumps/attempts to your stats
        GameStatsManager::incrementStat(key, amount);
    }
};

// ================================================================ pause menu

// The pause menu, wherever GD put it (normally straight under the scene)
static PauseLayer* findPauseLayer() {
    auto* scene = CCDirector::get()->getRunningScene();
    if (!scene) return nullptr;
    if (auto* pause = scene->getChildByType<PauseLayer>(0)) return pause;
    if (auto* pl = PlayLayer::get()) {
        if (auto* pause = pl->getChildByType<PauseLayer>(0)) return pause;
    }
    return nullptr;
}

static FLAlertLayer* findCounterPopup() {
    auto* scene = CCDirector::get()->getRunningScene();
    return scene ? typeinfo_cast<FLAlertLayer*>(scene->getChildByID("counter-popup"_spr)) : nullptr;
}

// Leave the pause menu after pressing Count (or just unpause if there's no pause menu)
static void resumeLevel() {
    if (auto* pause = findPauseLayer()) {
        pause->onResume(nullptr);
    } else if (auto* pl = PlayLayer::get(); pl && pl->m_isPaused) {
        pl->resume();
    }
}

static void openCounterMenu() {
    auto* pl = PlayLayer::get();
    if (!pl || findCounterPopup()) return;
    auto& an = Analyzer::get();

    if (an.running()) {
        auto* popup = geode::createQuickPopup("Frame Perfect Counter", an.progressText() + "\n\nStop counting?", "Keep going",
            "Stop", [](FLAlertLayer*, bool stop) {
                if (stop) Analyzer::get().cancel(PlayLayer::get(), "counting cancelled", false);
            });
        if (popup) popup->setID("counter-popup"_spr);
        return;
    }

    auto key = fpc::levelKey(pl);
    fpc::Recording rec;
    bool have = fpc::loadRecording(key, rec);
    auto const& shown = fpc::g().shown;

    std::string body;
    if (have) {
        size_t presses = std::count_if(rec.inputs.begin(), rec.inputs.end(), [](fpc::Input const& in) {
            return in.down && in.button == 1;
        });
        body += fmt::format("Saved run: <cy>{}</c> jumps, {}.\n", presses,
            rec.completed ? "<cg>completed</c>" : fmt::format("died at tick {}", rec.endTick));
    } else {
        body += "No run saved for this level yet. Play an attempt (practice mode off) and it gets recorded.\n";
    }
    if (!shown.results.empty()) {
        body += fmt::format("Last count ({}): <cr>{}</c> frame perfects, <cp>{}</c> CBF frame perfects over {} jumps.\n",
            shown.preset, shown.framePerfects(), shown.cbfFramePerfects(), shown.results.size());
    }
    body += "\n<cl>Count</c> replays the run in the engine and moves every jump earlier and later "
            "(whole frames, then sub-frame steps for CBF) until it stops surviving. "
            "The level fast-forwards and rewinds a lot while it works. Pause to stop it.";

    auto* popup = geode::createQuickPopup("Frame Perfect Counter", body, "Close", have ? "Count" : nullptr, 400.f,
        [rec](FLAlertLayer*, bool count) {
            if (!count) return;
            std::string error;
            if (!Analyzer::get().start(PlayLayer::get(), rec, error)) {
                FLAlertLayer::create("Frame Perfect Counter", error, "OK")->show();
                return;
            }
            resumeLevel();
        });
    if (popup) popup->setID("counter-popup"_spr);
}

// The customizable "Open Counter Menu" keybind (mod settings, or Geode's keybinds list).
// In a level it pauses the game and opens the menu; pressing it again closes the menu.
static bool onMenuKeybind() {
    auto* pl = PlayLayer::get();
    log::info("Open Counter Menu keybind pressed ({})", pl ? "in a level" : "not in a level");
    if (!pl) return false; // only does something inside a level

    if (auto* open = findCounterPopup()) {
        open->keyBackClicked(); // already open: close it
        return true;
    }
    if (pl->m_hasCompletedLevel || pl->m_levelEndAnimationStarted) {
        log::info("Level is ending, not opening the counter menu");
        return false;
    }
    if (findPauseLayer()) {
        openCounterMenu();
        return true;
    }

    if (!pl->m_isPaused) pl->pauseGame(false);
    // GD can finish building the pause menu after this frame, so open the menu on the next
    // one. If there's still no pause menu then, it opens on top of the level anyway.
    queueInMainThread([] {
        if (!PlayLayer::get()) return;
        log::info("Opening the counter menu (pause menu {})", findPauseLayer() ? "found" : "not found");
        openCounterMenu();
    });
    return true;
}

class $modify(FPCPause, PauseLayer) {
    // Run after Node IDs has named the pause menu's parts, or "right-button-menu" doesn't exist yet
    static void onModify(auto& self) {
        (void)self.setHookPriorityAfterPost("PauseLayer::customSetup", "geode.node-ids");
    }

    void customSetup() {
        PauseLayer::customSetup();

        auto* spr = ButtonSprite::create("FPC", "goldFont.fnt", "GJ_button_04.png", 0.8f);
        spr->setScale(0.65f);
        auto* btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(FPCPause::onFrameCounter));
        btn->setID("counter-button"_spr);

        CCNode* rightMenu = this->getChildByID("right-button-menu");
        if (!rightMenu) rightMenu = this->getChildByIDRecursive("right-button-menu");
        if (rightMenu) {
            rightMenu->addChild(btn);
            rightMenu->updateLayout();
        } else {
            // no Node IDs: put it in its own menu on the right edge
            auto win = CCDirector::get()->getWinSize();
            auto* ownMenu = CCMenu::create();
            ownMenu->setID("counter-menu"_spr);
            ownMenu->setPosition({win.width - 36.f, win.height / 2.f});
            ownMenu->addChild(btn);
            this->addChild(ownMenu, 10);
        }
    }

    void onFrameCounter(CCObject*) {
        openCounterMenu();
    }
};

// ================================================================ settings

$on_mod(Loaded) {
    listenForKeybindSettingPresses("menu-keybind", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return false;
        return onMenuKeybind(); // true: the key press doesn't also reach the game
    });

    auto dirty = +[](bool) { fpc::g().markersDirty = true; };
    listenForSettingChanges<bool>("show-markers", dirty);
    listenForSettingChanges<bool>("show-labels", dirty);
    listenForSettingChanges<int64_t>("marker-max-window", +[](int64_t) { fpc::g().markersDirty = true; });
    listenForSettingChanges<std::string>("hud-position", +[](std::string) { fpc::g().markersDirty = true; });
}
