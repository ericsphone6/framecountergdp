#include "Analyzer.hpp"
#include "MacroRecorder.hpp"

#include <Geode/binding/FMODAudioEngine.hpp>
#include <Geode/binding/LevelSettingsObject.hpp>
#include <Geode/ui/Notification.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <set>
#include <string>
#include <vector>

namespace fpc {

    // ============================================================ player extras

    void PlayerExtra::capture(PlayerObject* p) {
        yVelocity = p->m_yVelocity;
        fallSpeed = p->m_fallSpeed;
        yVelocityBeforeSlope = p->m_yVelocityBeforeSlope;
        dashX = p->m_dashX;
        dashY = p->m_dashY;
        dashAngle = p->m_dashAngle;
        dashStartTime = p->m_dashStartTime;
        slopeStartTime = p->m_slopeStartTime;
        groundYVelocity = p->m_groundYVelocity;
        lastJumpTime = p->m_lastJumpTime;
        lastLandTime = p->m_lastLandTime;
        lastFlipTime = p->m_lastFlipTime;
        lastSpiderFlipTime = p->m_lastSpiderFlipTime;
        totalTime = p->m_totalTime;
        platformerXVelocity = p->m_platformerXVelocity;
        currentSlopeYVelocity = p->m_currentSlopeYVelocity;
        slopeRotation = p->m_slopeRotation;
        slopeAngle = p->m_slopeAngle;
        slopeVelocity = p->m_slopeVelocity;
        gravityMod = p->m_gravityMod;
        rotation = p->getRotation();
        isOnGround = p->m_isOnGround;
        isOnSlope = p->m_isOnSlope;
        wasOnSlope = p->m_wasOnSlope;
        jumpBuffered = p->m_jumpBuffered;
        stateRingJump = p->m_stateRingJump;
        wasJumpBuffered = p->m_wasJumpBuffered;
        wasRobotJump = p->m_wasRobotJump;
        stateJumpBuffered = p->m_stateJumpBuffered;
        statePreJump = p->m_statePreJump;
        touchedRing = p->m_touchedRing;
        touchedCustomRing = p->m_touchedCustomRing;
        touchedGravityPortal = p->m_touchedGravityPortal;
        touchedPad = p->m_touchedPad;
        isRising = p->m_isRising;
        touchingGround = p->m_touchingGround;
        wasTouchingGround = p->m_wasTouchingGround;
        hasStartedFalling = p->m_hasStartedFalling;
        ringJumpedSincePress = p->m_ringJumpedSincePress;
        isDashing = p->m_isDashing;
        isAccelerating = p->m_isAccelerating;
        landedSinceFlip = p->m_landedSinceFlip;
        isCollidingWithSlope = p->m_isCollidingWithSlope;
        collidingBetweenSteps = p->m_collidingBetweenSteps;
        lastCollisionBottom = p->m_lastCollisionBottom;
        lastCollisionTop = p->m_lastCollisionTop;
        lastCollisionLeft = p->m_lastCollisionLeft;
        lastCollisionRight = p->m_lastCollisionRight;
        prevCollisionBottom = p->m_prevCollisionBottom;
        prevCollisionTop = p->m_prevCollisionTop;
        stateOnGround = p->m_stateOnGround;
        stateBoostY = p->m_stateBoostY;
        stateBoostX = p->m_stateBoostX;
        stateNoWallPush = p->m_stateNoWallPush;
        stateScale = p->m_stateScale;
        stateNoAutoJump = p->m_stateNoAutoJump;
        stateDartSlide = p->m_stateDartSlide;
        stateHitHead = p->m_stateHitHead;
        stateFlipGravity = p->m_stateFlipGravity;
        stateForce = p->m_stateForce;
        reverseCooldown = p->m_reverseCooldown;
        dashRing = p->m_dashRing;
        holdingButtons = p->m_holdingButtons;
        lastPosition = p->m_lastPosition;
        nodePosition = p->getPosition();
        physPosition = p->m_position;
        gravity = p->m_gravity;
        speedMultiplier = p->m_speedMultiplier;
    }

    void PlayerExtra::apply(PlayerObject* p) const {
        p->m_yVelocity = yVelocity;
        p->m_fallSpeed = fallSpeed;
        p->m_yVelocityBeforeSlope = yVelocityBeforeSlope;
        p->m_dashX = dashX;
        p->m_dashY = dashY;
        p->m_dashAngle = dashAngle;
        p->m_dashStartTime = dashStartTime;
        p->m_slopeStartTime = slopeStartTime;
        p->m_groundYVelocity = groundYVelocity;
        p->m_lastJumpTime = lastJumpTime;
        p->m_lastLandTime = lastLandTime;
        p->m_lastFlipTime = lastFlipTime;
        p->m_lastSpiderFlipTime = lastSpiderFlipTime;
        p->m_totalTime = totalTime;
        p->m_platformerXVelocity = platformerXVelocity;
        p->m_currentSlopeYVelocity = currentSlopeYVelocity;
        p->m_slopeRotation = slopeRotation;
        p->m_slopeAngle = slopeAngle;
        p->m_slopeVelocity = slopeVelocity;
        p->m_gravityMod = gravityMod;
        p->setRotation(rotation);
        p->m_isOnGround = isOnGround;
        p->m_isOnSlope = isOnSlope;
        p->m_wasOnSlope = wasOnSlope;
        p->m_jumpBuffered = jumpBuffered;
        p->m_stateRingJump = stateRingJump;
        p->m_wasJumpBuffered = wasJumpBuffered;
        p->m_wasRobotJump = wasRobotJump;
        p->m_stateJumpBuffered = stateJumpBuffered;
        p->m_statePreJump = statePreJump;
        p->m_touchedRing = touchedRing;
        p->m_touchedCustomRing = touchedCustomRing;
        p->m_touchedGravityPortal = touchedGravityPortal;
        p->m_touchedPad = touchedPad;
        p->m_isRising = isRising;
        p->m_touchingGround = touchingGround;
        p->m_wasTouchingGround = wasTouchingGround;
        p->m_hasStartedFalling = hasStartedFalling;
        p->m_ringJumpedSincePress = ringJumpedSincePress;
        p->m_isDashing = isDashing;
        p->m_isAccelerating = isAccelerating;
        p->m_landedSinceFlip = landedSinceFlip;
        p->m_isCollidingWithSlope = isCollidingWithSlope;
        p->m_collidingBetweenSteps = collidingBetweenSteps;
        p->m_lastCollisionBottom = lastCollisionBottom;
        p->m_lastCollisionTop = lastCollisionTop;
        p->m_lastCollisionLeft = lastCollisionLeft;
        p->m_lastCollisionRight = lastCollisionRight;
        p->m_prevCollisionBottom = prevCollisionBottom;
        p->m_prevCollisionTop = prevCollisionTop;
        p->m_stateOnGround = stateOnGround;
        p->m_stateBoostY = stateBoostY;
        p->m_stateBoostX = stateBoostX;
        p->m_stateNoWallPush = stateNoWallPush;
        p->m_stateScale = stateScale;
        p->m_stateNoAutoJump = stateNoAutoJump;
        p->m_stateDartSlide = stateDartSlide;
        p->m_stateHitHead = stateHitHead;
        p->m_stateFlipGravity = stateFlipGravity;
        p->m_stateForce = stateForce;
        p->m_reverseCooldown = reverseCooldown;
        p->m_dashRing = dashRing;
        p->m_holdingButtons = holdingButtons;
        p->m_gravity = gravity;
        p->m_speedMultiplier = speedMultiplier;
        p->setPosition(nodePosition);
        p->m_position = physPosition;
        p->m_lastPosition = lastPosition;
    }

    // ============================================================ basics

    Analyzer& Analyzer::get() {
        static Analyzer s_analyzer;
        return s_analyzer;
    }

    static bool twoPlayerLevel(PlayLayer* pl) {
        return pl && pl->m_levelSettings && pl->m_levelSettings->m_twoPlayerMode;
    }

    Snapshot Analyzer::takeSnapshot(PlayLayer* pl) {
        Snapshot s;
        s.cp = pl->createCheckpoint();
        s.tick = g().tick;
        if (pl->m_player1) s.p1.capture(pl->m_player1);
        if (pl->m_player2) {
            s.p2.capture(pl->m_player2);
            s.hasP2 = true;
        }
        if (m_fixDesyncs) s.rng = captureRng(pl);
        return s;
    }

    // GD's resetLevel resumes from the last entry of m_checkpointArray, practice mode
    // or not, so a rewind is: put our checkpoint there, reset, take it back out.
    void Analyzer::restore(PlayLayer* pl, Snapshot const& s) {
        auto& G = g();
        G.split = {};
        G.restoring = true;
        G.worldMuted = true;
        pl->m_checkpointArray->removeAllObjects();
        pl->m_checkpointArray->addObject(s.cp.data());
        pl->resetLevel();
        pl->m_checkpointArray->removeAllObjects();
        G.worldMuted = false;
        G.restoring = false;
        G.worldHash = this->hashAt(s.tick);

        if (pl->m_player1) s.p1.apply(pl->m_player1);
        if (s.hasP2 && pl->m_player2) s.p2.apply(pl->m_player2);
        if (s.rng.valid) applyRng(pl, s.rng); // random triggers continue exactly as they did
        G.tick = s.tick;
        G.inStep = false;
        this->settleAnticheatSpike(pl);

        m_died = false;
        m_deathTick = 0;
        m_ended = false;
        m_cursor = this->firstInputAfter(s.tick);
    }

    // Back to the very start, exactly like the capture began (moving objects included).
    void Analyzer::resetFromStart(PlayLayer* pl) {
        auto& G = g();
        G.split = {};
        G.worldMuted = true;
        pl->m_checkpointArray->removeAllObjects(); // platformer checkpoints would hijack the reset
        pl->resetLevel(); // from the start (or the start pos the run was recorded from)
        lockRandomSeed(pl);
        G.worldMuted = false;
        G.tick = 0;
        G.inStep = false;
        G.worldHash = 0;
        m_cursor = 0;
        m_died = false;
        m_deathTick = 0;
        m_ended = false;
    }

    uint64_t Analyzer::hashAt(uint32_t tick) const {
        return tick < m_hashPath.size() ? m_hashPath[tick] : 0;
    }

    // A reset outside practice mode re-arms GD's anticheat spike, and until GD has had it,
    // collision passes skip part of the player's post-collision step. The recording had it
    // settled long ago, so hand it over right away (it only sets a flag, it never kills).
    void Analyzer::settleAnticheatSpike(PlayLayer* pl) {
        if (!pl->m_anticheatSpike || pl->m_damageVerified) return;
        if (!pl->m_player1 || pl->m_player1->m_isDead) return;
        pl->destroyPlayer(pl->m_player1, pl->m_anticheatSpike);
    }

    PathSample Analyzer::sample(PlayLayer* pl) const {
        PathSample s;
        auto state = [](PlayerObject* p) -> uint16_t {
            uint16_t b = 0;
            int i = 0;
            for (bool f : {p->m_isUpsideDown, p->m_isShip, p->m_isBall, p->m_isBird, p->m_isDart, p->m_isRobot,
                     p->m_isSpider, p->m_isSwing, p->m_isOnGround, p->m_isSideways, p->m_isGoingLeft, p->m_isDashing}) {
                if (f) b |= static_cast<uint16_t>(1u << i);
                i++;
            }
            return b;
        };
        if (auto* p = pl->m_player1) {
            auto pos = p->getPosition();
            s.x1 = pos.x;
            s.y1 = pos.y;
            s.vy1 = static_cast<float>(p->m_yVelocity);
            s.vx1 = static_cast<float>(p->m_platformerXVelocity);
            s.speed1 = p->m_playerSpeed;
            s.size1 = p->m_vehicleSize;
            s.state1 = state(p);
        }
        s.dual = pl->m_gameState.m_isDualMode;
        if (s.dual && pl->m_player2) {
            auto* p = pl->m_player2;
            auto pos = p->getPosition();
            s.x2 = pos.x;
            s.y2 = pos.y;
            s.vy2 = static_cast<float>(p->m_yVelocity);
            s.vx2 = static_cast<float>(p->m_platformerXVelocity);
            s.speed2 = p->m_playerSpeed;
            s.size2 = p->m_vehicleSize;
            s.state2 = state(p);
        }
        s.valid = true;
        return s;
    }

    bool Analyzer::matches(PathSample const& a, PathSample const& b) const {
        // the same run in the same engine gives the same floats: keep this tight, so a
        // shifted run only counts as "back on the recorded run" when it really is
        constexpr float eps = 0.01f;
        auto same = [](float x, float y) { return std::fabs(x - y) <= eps; };
        if (!a.valid || !b.valid || a.dual != b.dual) return false;
        if (!same(a.x1, b.x1) || !same(a.y1, b.y1) || !same(a.vy1, b.vy1) || !same(a.vx1, b.vx1)) return false;
        if (a.state1 != b.state1 || !same(a.speed1, b.speed1) || !same(a.size1, b.size1)) return false;
        if (a.dual) {
            if (!same(a.x2, b.x2) || !same(a.y2, b.y2) || !same(a.vy2, b.vy2) || !same(a.vx2, b.vx2)) return false;
            if (a.state2 != b.state2 || !same(a.speed2, b.speed2) || !same(a.size2, b.size2)) return false;
        }
        return true;
    }

    // x of the player at a point in time. A press at tick t (frac 0) happens right after
    // tick t-1 ended, so time t maps to path[t-1].
    float Analyzer::pathX(double time, bool p2) const {
        if (m_path.empty()) return 0.f;
        double base = std::floor(time);
        double f = time - base;
        auto idx = [&](int64_t i) -> PathSample const& {
            i = std::clamp<int64_t>(i, 0, static_cast<int64_t>(m_path.size()) - 1);
            return m_path[static_cast<size_t>(i)];
        };
        auto const& a = idx(static_cast<int64_t>(base) - 1);
        auto const& b = idx(static_cast<int64_t>(base));
        float xa = p2 && a.dual ? a.x2 : a.x1;
        float xb = p2 && b.dual ? b.x2 : b.x1;
        return static_cast<float>(xa + (xb - xa) * f);
    }

    size_t Analyzer::firstInputAfter(uint32_t tick) const {
        auto it = std::upper_bound(m_inputs.begin(), m_inputs.end(), tick, [](uint32_t t, Input const& in) {
            return t < in.tick;
        });
        return static_cast<size_t>(it - m_inputs.begin());
    }

    void Analyzer::applyInput(PlayLayer* pl, Input const& in) {
        if (in.frac <= 1e-6f) injectButton(pl, in);
        else g().split.pending.push_back(in);
    }

    void Analyzer::injectDue(PlayLayer* pl, uint32_t tick) {
        size_t n = m_inputs.size();
        while (m_cursor < n && m_inputs[m_cursor].tick < tick) m_cursor++;
        while (m_cursor < n && m_inputs[m_cursor].tick == tick) {
            int c = static_cast<int>(m_cursor);
            if (c != m_ovIdx && c != m_ovRelIdx) this->applyInput(pl, m_inputs[m_cursor]);
            m_cursor++;
        }
        if (m_ovIdx >= 0 && m_ov.tick == tick) this->applyInput(pl, m_ov);
        if (m_ovRelIdx >= 0 && m_ovRel.tick == tick) this->applyInput(pl, m_ovRel);
    }

    // ============================================================ start / stop

    bool Analyzer::startFix(PlayLayer* pl, Recording const& rec, std::string& error, std::function<void()> then) {
        m_fixOnly = true;
        m_then = std::move(then);
        if (this->start(pl, rec, error)) return true;
        m_fixOnly = false;
        m_then = nullptr;
        return false;
    }

    bool Analyzer::start(PlayLayer* pl, Recording const& rec, std::string& error) {
        if (this->running()) {
            error = "Already counting.";
            return false;
        }
        if (!pl) {
            error = "Not in a level.";
            return false;
        }
        if (pl->m_isPracticeMode) {
            // the counter replays a normal-mode run: leave practice (runs recorded in practice still work)
            pl->togglePracticeMode(false);
            log::info("Left practice mode to replay the run");
        }
        if (!rec.valid()) {
            error = "No recorded run for this level yet. Play an attempt first (the further, the better), "
                    "then count it.";
            return false;
        }

        m_rec = rec;
        m_inputs = rec.inputs;
        std::stable_sort(m_inputs.begin(), m_inputs.end(), [](Input const& a, Input const& b) {
            return a.tick < b.tick;
        });
        m_key = levelKey(pl);
        g().attemptActive = false; // the paused attempt isn't a run anymore

        m_preset = settingString("count-accuracy");
        // A moved click survives if the player lives until their next input that counts
        // (where that input can make up for it), or gets back onto the recorded run first.
        // m_horizon caps how long a test may run (0 = no cap).
        if (m_preset == "Fast") {
            m_iterations = 4;
            m_horizon = 120;
            m_convNeed = 2;
        } else if (m_preset == "Normal") {
            m_iterations = 8;
            m_horizon = 600;
            m_convNeed = 2;
        } else {
            m_preset = "Absolute";
            m_iterations = 12;
            m_horizon = 0;
            m_convNeed = 3;
        }
        m_countReleases = settingBool("count-releases");
        m_everyInput = settingBool("count-every-input");
        m_maxShift = static_cast<int>(std::clamp<int64_t>(settingInt("max-shift"), 1, 64));
        m_cbfMaxWindow = static_cast<int>(std::clamp<int64_t>(settingInt("cbf-max-window"), 0, 64));
        auto rewind = settingString("rewind-mode");
        m_rewind = rewind == "Checkpoints Only" ? Rewind::Checkpoints
            : rewind == "Full Replay" ? Rewind::Full : Rewind::Auto;
        m_worldReliable = true;
        m_fullReplays = 0;
        auto speed = settingString("count-speed");
        m_budgetMs = speed == "Smooth" ? 8.0 : speed == "Max" ? 60.0 : 22.0;

        m_limit = rec.completed ? rec.endTick + 480 : rec.endTick + 2;
        m_path.clear();
        m_hashPath.clear();
        m_targets.clear();
        m_cur = 0;
        m_set = {};
        m_repairs = 0;
        m_desyncAt = 0;
        m_ignoreDesyncs = settingBool("ignore-desyncs");
        m_fixDesyncs = fixDesyncs() || m_fixOnly;
        this->loadFixConfig();
        m_histKeep = !m_fixDesyncs ? 1u
            : m_fix.unlimited ? 32u
            : static_cast<size_t>(std::clamp(m_fix.back + 2, 6, 32));
        m_exactRepair = false;
        m_fixedDeaths.clear();
        m_fixSpotSet = false;
        m_fixRound = 0;
        m_fixTested.clear();
        m_hasPartial = false;
        m_partialReach = 0;
        m_groupBackup.clear();
        m_lastFix.reset();
        g().forceSeedLock = rec.seedLocked; // replay it with the randomness it was recorded with
        g().seedValue = rec.seed;
        g().seedFree = rec.seedFree;
        m_rollHist.clear();
        m_rollIdx = -1;
        m_roll = {};
        m_snap = {};
        m_ovIdx = -1;
        m_ovRelIdx = -1;
        m_mode = Mode::Start;
        log::info("Counting {} ({} inputs, end tick {}, preset {})", m_key, m_inputs.size(), rec.endTick, m_preset);
        return true;
    }

    void Analyzer::saveStats(PlayLayer* pl) {
        m_stats = {};
        if (pl->m_level) {
            m_stats.attempts = pl->m_level->m_attempts;
            m_stats.jumps = pl->m_level->m_jumps;
            m_stats.clicks = pl->m_level->m_clicks;
            m_stats.attemptTime = pl->m_level->m_attemptTime;
        }
        m_stats.sessionAttempts = pl->m_attempts;
        m_stats.valid = true;
    }

    void Analyzer::applySavedStats(PlayLayer* pl) {
        if (!m_stats.valid || !pl) return;
        if (pl->m_level) {
            pl->m_level->m_attempts = m_stats.attempts;
            pl->m_level->m_jumps = m_stats.jumps;
            pl->m_level->m_clicks = m_stats.clicks;
            pl->m_level->m_attemptTime = m_stats.attemptTime;
        }
        pl->m_attempts = m_stats.sessionAttempts;
        m_stats.valid = false;
    }

    void Analyzer::mute() {
        if (m_muted) return;
        auto* fmod = FMODAudioEngine::sharedEngine();
        if (!fmod) return;
        // read the fields: getEffectsVolume() has no macOS binding in GD 2.2091
        m_stats.music = fmod->m_musicVolume;
        m_stats.sfx = fmod->m_sfxVolume;
        fmod->setBackgroundMusicVolume(0.f);
        fmod->setEffectsVolume(0.f);
        m_muted = true;
    }

    void Analyzer::unmute() {
        if (!m_muted) return;
        if (auto* fmod = FMODAudioEngine::sharedEngine()) {
            fmod->setBackgroundMusicVolume(m_stats.music);
            fmod->setEffectsVolume(m_stats.sfx);
        }
        m_muted = false;
    }

    void Analyzer::teardown(PlayLayer* pl) {
        this->revertGroup();
        m_lastFix.reset();
        m_importCheck = false;
        m_calibrating = false;
        m_calNote.clear();
        g().forceSeedLock = false;
        g().seedValue = 0x5EED5EEDull;
        g().seedFree = false;
        m_fixOnly = false;
        m_then = nullptr;
        m_rollHist.clear();
        m_roll = {};
        m_snap = {};
        m_ovIdx = -1;
        m_ovRelIdx = -1;
        g().split = {};
        if (pl) pl->m_checkpointArray->removeAllObjects();
        this->unmute();
        m_mode = Mode::Idle;
    }

    void Analyzer::cancel(PlayLayer* pl, std::string const& why, bool levelClosing) {
        if (!this->running()) return;
        log::info("Counting stopped: {}", why);
        this->teardown(pl);
        if (levelClosing) {
            this->applySavedStats(pl);
        } else {
            g().pendingReset = true;
        }
        Notification::create("Frame Perfect Counter: " + why, NotificationIcon::Warning)->show();
    }

    void Analyzer::finish(PlayLayer* pl) {
        m_set.captureEnd = m_captureEnd;
        m_set.completed = m_rec.completed && m_desyncAt == 0;
        m_set.preset = m_preset;
        saveResults(m_key, m_set);
        saveTrajectories(m_key, m_set);

        auto& G = g();
        G.shown = m_set;
        G.markersDirty = true;

        int fp = m_set.framePerfects();
        int cbf = m_set.cbfFramePerfects();
        int desync = static_cast<int>(m_set.results.size()) - m_set.measured();
        auto msg = fmt::format("Counted {} jumps: {} frame perfect{}, {} CBF frame perfect{}{}", m_set.results.size(), fp,
            fp == 1 ? "" : "s", cbf, cbf == 1 ? "" : "s",
            desync > 0 ? fmt::format(" ({} skipped)", desync) : std::string());
        if (m_desyncAt > 0) {
            size_t after = std::count_if(m_inputs.begin(), m_inputs.end(), [this](Input const& in) {
                return in.button == 1 && in.down && in.tick + 2 > m_captureEnd;
            });
            msg += fmt::format(". The replay desynced at tick {} ({:.0f}%), {} jump{} after it weren't counted", m_desyncAt,
                m_rec.endTick ? 100.f * m_desyncAt / m_rec.endTick : 0.f, after, after == 1 ? "" : "s");
        }
        if (m_repairs > 0 && m_fixDesyncs) {
            msg += fmt::format(". Fixed {} desync{} (the level's run was updated)", m_repairs, m_repairs == 1 ? "" : "s");
        }
        if (m_fullReplays > 0 && m_rewind != Rewind::Full) {
            log::info("{} jumps were re-simulated from the start (moving objects didn't rewind exactly)", m_fullReplays);
        }
        log::info("{}", msg);

        this->teardown(pl);
        G.pendingReset = true;
        Notification::create(msg, NotificationIcon::Success, 4.f)->show();
    }

    std::string Analyzer::progressText() const {
        switch (m_mode) {
            case Mode::Idle: return "";
            case Mode::Start: return "Frame Perfect Counter: starting...";
            case Mode::Capture: {
                int pct = m_limit ? static_cast<int>(100.0 * g().tick / std::max<uint32_t>(1, m_rec.endTick)) : 0;
                auto fixed = m_repairs > 0 ? fmt::format(" ({} fixed)", m_repairs) : std::string();
                if (m_fixOnly && m_importCheck && m_verifyPasses > 0) {
                    return fmt::format("Playing it through again to make sure... {}%{}", std::min(pct, 100), fixed);
                }
                if (m_fixOnly) return fmt::format("Checking the run for desyncs... {}%{}", std::min(pct, 100), fixed);
                return fmt::format("Capturing the replay... {}%{}", std::min(pct, 100), fixed);
            }
            case Mode::Repair:
                return fmt::format("Fixing a desync at tick {} ({}try {}/{}{})", m_repairDeath,
                    m_fixDesyncs && m_fix.unlimited ? fmt::format("round {}, ", m_fixRound + 1) : std::string(),
                    m_repairPos + 1, m_repairCands.size(), m_exactRepair ? ", exact" : "");
            case Mode::Calibrate: {
                uint32_t last = m_calBase.empty() ? 1 : std::max<uint32_t>(1, m_calBase.back().tick);
                int pct = static_cast<int>(std::min(100.0, 100.0 * g().tick / last));
                return fmt::format("Checking the imported macro... {}% (test {}{})", pct, m_calPos + 1, m_calVerifying ? ", again" : "");
            }
            case Mode::Walk:
            case Mode::Leg: {
                size_t total = m_targets.size();
                return fmt::format("Counting jump {}/{} ({}%)   FP {}   CBF FP {}{}", std::min(m_cur + 1, total), total,
                    total ? static_cast<int>(100.0 * m_cur / total) : 100, m_set.framePerfects(), m_set.cbfFramePerfects(),
                    m_mode == Mode::Leg && m_job.fullReplay ? "   (full replay)" : "");
            }
        }
        return "";
    }

    // ============================================================ events

    void Analyzer::onDeath(PlayLayer*) {
        if (!m_died) {
            m_died = true;
            m_deathTick = g().tick;
        }
    }

    void Analyzer::onLevelEnd(PlayLayer*) {
        if (!m_ended) {
            m_ended = true;
            m_endTick = g().tick;
        }
    }

    void Analyzer::onTickStart(PlayLayer* pl) {
        uint32_t c = g().tick;
        uint32_t t = c > 0 ? c - 1 : 0; // the tick whose end state we're looking at

        switch (m_mode) {
            case Mode::Capture: {
                if (!m_died && t < m_limit + 2) {
                    if (m_path.size() <= t) m_path.resize(static_cast<size_t>(t) + 1);
                    if (m_hashPath.size() <= t) m_hashPath.resize(static_cast<size_t>(t) + 1, 0);
                    m_path[t] = this->sample(pl);
                    m_hashPath[t] = g().worldHash;
                }
                break;
            }
            case Mode::Leg: {
                if (m_legDone) break;
                if (!m_died && m_legPath.size() < 600) {
                    auto const& tg = m_targets[m_cur];
                    uint32_t pressMin = std::min(tg.T, m_ov.tick);
                    if (t + 3 >= pressMin) {
                        auto* p = tg.p2 && pl->m_player2 ? pl->m_player2 : pl->m_player1;
                        if (p) m_legPath.push_back(p->getPosition());
                    }
                }
                if (m_ended && (!m_died || m_deathTick >= m_endTick)) {
                    m_legDone = true; // made it to the end of the level
                    m_legOk = true;
                    break;
                }
                if (m_died) {
                    m_legDone = true;
                    m_legOk = false;
                    break;
                }
                bool pathOk = t < m_path.size() && this->matches(this->sample(pl), m_path[t]);
                bool worldOk = !m_worldReliable || g().worldHash == this->hashAt(t);
                // the unshifted run must match the capture for the whole test, not just up to the
                // press: a rewind that drifts later would kill test runs for no reason
                if (m_legStrict && t >= m_legFrom && t <= m_legEnd && !(pathOk && worldOk)) {
                    if (pathOk && m_job.fullReplay) {
                        // Even a replay from the very start doesn't give the same fingerprint, so
                        // something in this level isn't tick-exact. Stop trusting the fingerprint.
                        m_worldReliable = false;
                        log::warn("Moving-object fingerprint isn't stable in this level (tick {}); using the player path only", t);
                    } else {
                        // The unshifted replay must match the capture tick for tick: the player,
                        // and (for moving objects) everything triggers did along the way.
                        m_legDone = true;
                        m_legOk = false;
                        break;
                    }
                }
                bool match = pathOk && (!m_worldReliable || g().worldHash == this->hashAt(t));
                if (t >= m_convFrom && !m_legStrict) {
                    if (match) {
                        if (++m_conv >= m_convNeed) {
                            m_legDone = true; // back on the recorded path: the rest plays out the same
                            m_legOk = true;
                            break;
                        }
                    } else {
                        m_conv = 0;
                    }
                }
                if (t >= m_legEnd) {
                    m_legDone = true; // alive at the player's next input: this timing works
                    m_legOk = true;
                }
                break;
            }
            default: break;
        }

        if (m_mode == Mode::Capture || m_mode == Mode::Repair || m_mode == Mode::Walk || m_mode == Mode::Leg ||
            m_mode == Mode::Calibrate) {
            this->injectDue(pl, c);
        }
    }

    void Analyzer::afterSteps(PlayLayer*) {
        if (m_mode == Mode::Leg && !m_legDone && (m_died || m_ended)) {
            m_legDone = true;
            m_legOk = m_ended && (!m_died || m_deathTick >= m_endTick);
        }
    }

    // ============================================================ driver

    static int clampSteps(int64_t v, int64_t hi) {
        return static_cast<int>(std::clamp<int64_t>(v, 1, hi));
    }

    int Analyzer::prepare(PlayLayer* pl) {
        auto& G = g();
        switch (m_mode) {
            case Mode::Idle: return -1;

            case Mode::Start: {
                this->saveStats(pl);
                this->mute();
                if (m_calibrating) {
                    this->beginCalibration(pl);
                    return 0;
                }
                this->resetFromStart(pl);
                m_ovIdx = -1;
        m_ovRelIdx = -1;
                m_path.assign(static_cast<size_t>(m_limit) + 2, PathSample{});
                m_hashPath.assign(static_cast<size_t>(m_limit) + 2, 0);
                m_mode = Mode::Capture;
                return 0;
            }

            case Mode::Capture: {
                if (m_ended && (!m_died || m_deathTick >= m_endTick)) {
                    m_captureEnd = m_endTick;
                    this->finishCapture(pl);
                    return 0;
                }
                if (m_died) {
                    this->onCaptureDeath(pl);
                    return 0;
                }
                if (G.tick >= m_limit) {
                    m_captureEnd = m_rec.completed ? G.tick : std::min<uint32_t>(G.tick, m_rec.endTick > 0 ? m_rec.endTick - 1 : 0);
                    this->finishCapture(pl);
                    return 0;
                }
                // keep a checkpoint right before every input, for the resync pass
                size_t ni = this->firstInputAfter(G.tick);
                int64_t until = static_cast<int64_t>(m_limit) - G.tick;
                if (ni < m_inputs.size()) {
                    uint32_t nt = m_inputs[ni].tick;
                    if (G.tick + 1 == nt) {
                        if (m_rollIdx != static_cast<int>(ni)) {
                            m_roll = this->takeSnapshot(pl);
                            m_rollIdx = static_cast<int>(ni);
                            // a few older ones too: Fix Desyncs can move earlier clicks
                            m_rollHist.emplace_back(m_rollIdx, m_roll);
                            while (m_rollHist.size() > m_histKeep) m_rollHist.pop_front();
                        }
                        return 1;
                    }
                    until = std::min<int64_t>(until, static_cast<int64_t>(nt) - 1 - G.tick);
                }
                return clampSteps(until, 32);
            }

            case Mode::Repair: {
                if (m_ended && (!m_died || m_deathTick >= m_endTick)) {
                    // made it to the end of the level: this works
                    auto cand = m_repairCands[m_repairPos];
                    this->acceptFix(pl, cand, cand.count > 1, false); // a group test already moved its clicks
                    return this->running() ? 0 : -1;
                }
                if (m_died) {
                    auto const& cand = m_repairCands[m_repairPos];
                    if (m_fixDesyncs && m_fix.stopWhenFixed && m_deathTick >= m_clearTick && m_deathTick > m_repairDeath + 10) {
                        // Stop When Fixed: this gets the run clearly past where it died, so that desync is
                        // fixed. The new death is a desync of its own and gets fixed next.
                        log::info("Desync at tick {} fixed: the run now gets to tick {}, past the next click", m_repairDeath,
                            m_deathTick);
                        auto c = cand;
                        this->acceptFix(pl, c, c.count > 1, false);
                        return this->running() ? 0 : -1;
                    }
                    // (Keep Partial Fixes: remember the exact test that got furthest)
                    if (m_fixDesyncs && m_exactRepair && m_deathTick > m_repairDeath &&
                        (!m_hasPartial || m_deathTick > m_partialReach)) {
                        m_partial = cand;
                        m_partialReach = m_deathTick;
                        m_hasPartial = true;
                    }
                    this->markTested(cand, m_exactRepair);
                    this->revertGroup();
                    m_ovIdx = -1;
                    m_repairPos++;
                    if (m_repairPos >= m_repairCands.size()) {
                        this->repairRoundFailed(pl);
                        return this->running() ? 0 : -1;
                    }
                    this->startRepairLeg(pl);
                    return 0;
                }
                if (G.tick >= m_legEnd) {
                    // this timing gets the run well past the death: keep it
                    auto cand = m_repairCands[m_repairPos];
                    this->acceptFix(pl, cand, cand.count > 1, true);
                    return this->running() ? 0 : -1;
                }
                // nothing can differ before the first moved click: run that part in big batches
                if (static_cast<int64_t>(G.tick) + 2 < static_cast<int64_t>(m_repairQuiet)) {
                    return clampSteps(static_cast<int64_t>(m_repairQuiet) - 2 - G.tick, 64);
                }
                return clampSteps(static_cast<int64_t>(m_legEnd) - G.tick, 12);
            }

            case Mode::Calibrate: {
                if (m_ended && (!m_died || m_deathTick >= m_endTick)) {
                    this->endCalVariant(pl, m_endTick, true); // finished the level
                    return this->running() ? 0 : -1;
                }
                if (m_died) {
                    this->endCalVariant(pl, m_deathTick, false);
                    return this->running() ? 0 : -1;
                }
                if (G.tick >= m_limit) {
                    this->endCalVariant(pl, G.tick, true); // still alive well after the last click
                    return this->running() ? 0 : -1;
                }
                return clampSteps(static_cast<int64_t>(m_limit) - G.tick, 32);
            }

            case Mode::Walk: {
                if (m_died) {
                    // the plain replay should never die before the capture did
                    for (size_t i = m_cur; i < m_targets.size(); i++) {
                        Result r;
                        r.tick = m_targets[i].T;
                        r.frac = m_targets[i].frac;
                        r.p2 = m_targets[i].p2;
                        r.desync = true;
                        m_set.results.push_back(r);
                        m_set.paths.push_back({});
                    }
                    log::warn("Replay died while walking at tick {}", m_deathTick);
                    this->finish(pl);
                    return -1;
                }
                auto& tg = m_targets[m_cur];
                if (G.tick + 1 >= tg.B) {
                    if (G.tick + 1 > tg.B) {
                        tg.B = G.tick + 1;
                        tg.limitL = std::max<int64_t>(tg.limitL, tg.B);
                    }
                    if (tg.B > tg.T) {
                        m_job = {};
                        m_job.desync = true;
                        m_job.stage = Job::Stage::Done;
                        this->finalizeTarget();
                        this->nextTarget(pl);
                        return 0;
                    }
                    m_snap = this->takeSnapshot(pl);
                    this->beginJob(pl);
                    return 0;
                }
                return clampSteps(static_cast<int64_t>(tg.B) - 1 - G.tick, 64);
            }

            case Mode::Leg: {
                if (m_legDone) {
                    this->jobAdvance(pl, m_legOk);
                    return 0;
                }
                // nothing can differ before either press: run that part in big batches
                int64_t quiet = static_cast<int64_t>(std::min(m_targets[m_cur].T, m_ov.tick)) - 2;
                if (static_cast<int64_t>(G.tick) < quiet) return clampSteps(quiet - G.tick, 64);
                return clampSteps(static_cast<int64_t>(m_legEnd) + 1 - G.tick, 12);
            }
        }
        return -1;
    }

    // ============================================================ capture

    void Analyzer::onCaptureDeath(PlayLayer* pl) {
        uint32_t d = m_deathTick;
        if (!m_rec.completed && d + 1 >= m_rec.endTick) {
            // the recorded attempt died here too: that's the end of the run
            m_captureEnd = d > 0 ? d - 1 : 0;
            this->finishCapture(pl);
            return;
        }
        if (m_fixDesyncs && m_lastFix) {
            // Undo Fixes That Don't Help: the run died right where the last fix was made
            auto fix = std::move(*m_lastFix);
            m_lastFix.reset();
            if (d <= fix.death + 10 && this->undoFix(fix)) {
                log::info("The fix for tick {} didn't get the run any further (died at tick {}): undid it", fix.death, d);
                this->restartCapture(pl);
                return;
            }
        }
        bool noSnapshot = m_rollIdx < 0 || !m_roll.valid();
        bool tooMany = !(m_fixDesyncs && m_fix.unlimited) && m_repairs >= (m_fixDesyncs ? 256 : 64);
        if ((noSnapshot && !m_fixDesyncs) || tooMany) {
            this->giveUpAt(pl, d, this->desyncMessage(d));
            return;
        }
        m_repairDeath = d;
        this->beginRepair(pl);
    }

    bool Analyzer::endAtDesync(PlayLayer* pl, uint32_t tick) {
        // Fix Macro keeps the fixes it made and says where it still desyncs
        if (!m_ignoreDesyncs && !m_fixOnly) {
            if (m_fixDesyncs && m_repairs > 0) this->saveFixedRun();
            return false;
        }
        // the run is what was captured before the desync: count those jumps, skip the rest
        m_desyncAt = tick;
        m_captureEnd = tick > 2 ? tick - 2 : 0;
        log::warn("Replay desynced at tick {}: counting the jumps before it (Ignore Desyncs)", tick);
        this->finishCapture(pl);
        return true;
    }

    std::string Analyzer::desyncMessage(uint32_t tick) const {
        if (!m_fixDesyncs) {
            return fmt::format("the replay desynced at tick {}. Turn off bots / TPS bypass / physics mods and record again.", tick);
        }
        float pct = m_rec.endTick ? 100.f * tick / m_rec.endTick : 0.f;
        return fmt::format("couldn't fix the desync at tick {} (~{:.0f}% of the run). Widen the search in the Fix Desyncs "
            "Search settings or turn on Unlimited Fix Retries, or record it again.", tick, pct);
    }

    void Analyzer::giveUpAt(PlayLayer* pl, uint32_t tick, std::string const& why) {
        if (this->endAtDesync(pl, tick)) return;
        this->cancel(pl, why, false);
    }

    void Analyzer::loadFixConfig() {
        auto& f = m_fix;
        f.unlimited = settingBool("fix-unlimited");
        f.attempts = static_cast<int>(std::clamp<int64_t>(settingInt("fix-attempts"), 1, 1000));
        f.smallestFirst = settingString("fix-order") != "Newest Click First";
        auto sub = settingString("fix-sub-steps");
        f.subSteps = sub == "1/4 Tick" ? 4 : sub == "1/8 Tick" ? 8 : sub == "1/32 Tick" ? 32 : sub == "1/64 Tick" ? 64 : 16;
        f.shiftTicks = static_cast<int>(std::clamp<int64_t>(settingInt("fix-shift-ticks"), 1, 240));
        f.back = static_cast<int>(std::clamp<int64_t>(settingInt("fix-clicks-back"), 0, 10000));
        f.next = static_cast<int>(std::clamp<int64_t>(settingInt("fix-next-clicks"), 0, 100));
        f.groups = settingBool("fix-group-shifts");
        f.groupSize = static_cast<int>(std::clamp<int64_t>(settingInt("fix-group-size"), 2, 1000));
        f.tails = settingBool("fix-tail-shifts");
        f.checkTicks = static_cast<uint32_t>(std::clamp<int64_t>(settingInt("fix-check-ticks"), 10, 24000));
        f.checkInputs = static_cast<int>(std::clamp<int64_t>(settingInt("fix-check-inputs"), 0, 100));
        f.quick = settingBool("fix-quick-tests");
        f.partial = settingBool("fix-partial");
        f.undoBad = settingBool("fix-undo");
        f.stopWhenFixed = settingBool("fix-stop-when-fixed");
    }

    std::tuple<int, int, int64_t> Analyzer::candKey(RepairCand const& c) {
        double v = c.count > 1 ? c.delta : c.time;
        return {c.idx, c.count, static_cast<int64_t>(std::llround(v * 4096.0))};
    }

    bool Analyzer::keyTested(RepairCand const& c, bool exact) const {
        if (!m_fixDesyncs) return false;
        auto [i, n, v] = candKey(c);
        return m_fixTested.count({exact, i, n, v}) > 0;
    }

    void Analyzer::markTested(RepairCand const& c, bool exact) {
        if (!m_fixDesyncs) return;
        auto [i, n, v] = candKey(c);
        m_fixTested.insert({exact, i, n, v});
    }

    static void placeAt(Input& in, double t) {
        double fl = std::floor(t);
        in.tick = static_cast<uint32_t>(std::max(0.0, fl));
        in.frac = static_cast<float>(t - fl);
        if (in.frac >= 1.f) {
            in.tick++;
            in.frac = 0.f;
        }
    }

    void Analyzer::applyCand(RepairCand const& c, std::vector<std::pair<size_t, Input>>& before,
        std::vector<std::pair<size_t, Input>>& after) {
        before.clear();
        after.clear();
        if (c.idx < 0) return;
        size_t first = static_cast<size_t>(c.idx);
        size_t last = c.count > 1 ? first + static_cast<size_t>(c.count) : first + 1;
        for (size_t i = first; i < last && i < m_inputs.size(); i++) {
            before.emplace_back(i, m_inputs[i]);
            placeAt(m_inputs[i], c.count > 1 ? m_inputs[i].time() + c.delta : c.time);
            m_inputs[i].hasPhys = false; // moved: its recorded position is for the old timing
            after.emplace_back(i, m_inputs[i]);
        }
    }

    void Analyzer::revertGroup() {
        for (auto const& [i, in] : m_groupBackup) {
            if (i < m_inputs.size()) m_inputs[i] = in;
        }
        m_groupBackup.clear();
    }

    bool Analyzer::undoFix(AppliedFix const& fix) {
        for (auto const& [i, in] : fix.after) {
            if (i >= m_inputs.size()) return false;
            auto const& cur = m_inputs[i];
            if (cur.tick != in.tick || cur.frac != in.frac || cur.down != in.down || cur.button != in.button || cur.p1 != in.p1) {
                return false;
            }
        }
        for (auto const& [i, in] : fix.before) m_inputs[i] = in;
        if (m_repairs > 0) m_repairs--;
        this->markTested(fix.cand, true); // don't make that same change again
        return true;
    }

    void Analyzer::acceptFix(PlayLayer* pl, RepairCand const& c, bool applied, bool alive) {
        AppliedFix fix;
        fix.death = m_repairDeath;
        fix.cand = c;
        if (applied) {
            fix.before = std::move(m_groupBackup);
            m_groupBackup.clear();
            for (auto const& [i, in] : fix.before) fix.after.emplace_back(i, m_inputs[i]);
        } else {
            this->applyCand(c, fix.before, fix.after);
        }
        if (c.count > 1) {
            log::info("Resynced inputs {}..{}: moved {:+.4f} ticks", c.idx, c.idx + c.count - 1, c.delta);
        } else if (!fix.before.empty()) {
            log::info("Resynced input {} from {:.4f} to {:.4f}", c.idx, fix.before.front().second.time(), c.time);
        }
        m_repairs++;
        m_ovIdx = -1;
        m_ovRelIdx = -1;
        if (m_fixDesyncs) {
            // Fix Desyncs: a fix only counts if the whole run plays through from the very start
            // with it, so capture again from the top
            m_fixedDeaths.push_back(m_repairDeath);
            if (m_fix.undoBad) m_lastFix = std::move(fix);
            else m_lastFix.reset();
            if (alive && m_exactRepair && m_fixOnly) {
                // that test replayed the whole run from the start with this fix and is still alive:
                // carry on checking from right here instead of replaying everything again
                m_roll = {};
                m_rollIdx = -1;
                m_rollHist.clear();
                m_cursor = this->firstInputAfter(g().tick);
                m_mode = Mode::Capture;
                log::info("Carrying on the check from tick {}", g().tick);
                return;
            }
            this->restartCapture(pl);
            return;
        }
        // carry on from the snapshot that test ran from; newer ones belong to the old timing
        auto hist = static_cast<size_t>(std::max(c.hist, 0));
        if (hist < m_rollHist.size()) {
            m_roll = m_rollHist[hist].second;
            m_rollIdx = m_rollHist[hist].first;
            m_rollHist.resize(hist + 1);
        }
        this->restore(pl, m_roll);
        m_mode = Mode::Capture;
    }

    int Analyzer::fixesHere() const {
        int here = 0;
        for (auto d : m_fixedDeaths) {
            if (d + 60 >= m_repairDeath && m_repairDeath + 60 >= d) here++;
        }
        return here;
    }

    // quick tests run from rewinds; after a fix at this spot didn't hold, only exact ones are trusted
    bool Analyzer::quickTestsOk() const {
        return m_fix.quick && m_rewind != Rewind::Full && m_rollIdx >= 0 && m_roll.valid() && this->fixesHere() == 0;
    }

    // The death is almost always caused by the newest input: try other timings for it (this is
    // also how Click Between Frames inputs get their real timing back), and with Fix Desyncs,
    // everything the Fix Desyncs Search settings allow.
    void Analyzer::beginRepair(PlayLayer* pl) {
        if (!m_fixDesyncs) {
            this->beginRepairWith(pl, false);
            return;
        }
        // a new spot (or the run got further than last time): a fresh search
        bool newSpot = !m_fixSpotSet || m_repairDeath > m_fixSpot + 10 || m_repairDeath + 60 < m_fixSpot;
        if (newSpot) {
            m_fixSpot = m_repairDeath;
            m_fixSpotSet = true;
            m_fixRound = 0;
            m_fixTested.clear();
            m_hasPartial = false;
            m_partialReach = 0;
        }
        int here = this->fixesHere();
        if (!m_fix.unlimited && here >= m_fix.attempts) {
            log::warn("Still desyncs at tick {} after {} fixes there", m_repairDeath, here);
            this->giveUpAt(pl, m_repairDeath, fmt::format("the replay keeps desyncing at tick {}, even after {} fixes. Raise "
                "Fixes per Spot or turn on Unlimited Fix Retries (Fix Desyncs Search settings), or record it again.",
                m_repairDeath, here));
            return;
        }
        this->beginRepairWith(pl, !this->quickTestsOk());
    }

    void Analyzer::beginRepairWith(PlayLayer* pl, bool exact) {
        m_exactRepair = exact;
        this->buildRepairCands(exact);
        log::info("Desync at tick {}: trying {} fixes ({}{})", m_repairDeath, m_repairCands.size(),
            exact ? "replayed from the start" : "from rewinds",
            m_fixDesyncs && m_fix.unlimited ? fmt::format(", round {}", m_fixRound + 1) : std::string());
        if (m_repairCands.empty()) {
            this->repairRoundFailed(pl);
            return;
        }
        m_repairPos = 0;
        this->startRepairLeg(pl);
    }

    void Analyzer::repairRoundFailed(PlayLayer* pl) {
        uint32_t tick = m_repairDeath;
        if (!m_fixDesyncs) {
            this->giveUpAt(pl, tick, this->desyncMessage(tick));
            return;
        }
        if (!m_exactRepair) {
            // the quick tests run from rewinds, which aren't always exact: the same search again,
            // every test replayed from the very start
            log::info("No quick fix at tick {}: trying exact replays from the start", tick);
            this->beginRepairWith(pl, true);
            return;
        }
        if (m_fix.partial && m_hasPartial && m_partialReach >= tick + 60) {
            // Keep Partial Fixes: nothing fully works, so keep what got furthest and go on from there
            log::info("No full fix at tick {}: keeping the change that got the run to tick {}", tick, m_partialReach);
            auto c = m_partial;
            m_hasPartial = false;
            this->acceptFix(pl, c, false, false);
            return;
        }
        if (m_fix.unlimited && m_fixRound < kMaxFixRounds) {
            // Unlimited Fix Retries: search again, wider
            m_fixRound++;
            log::info("No fix at tick {} yet: searching wider (round {})", tick, m_fixRound + 1);
            this->beginRepairWith(pl, !this->quickTestsOk());
            return;
        }
        this->giveUpAt(pl, tick, this->desyncMessage(tick));
    }

    // 0, 1/2, 1/4, 3/4, 1/8, 3/8 ... down to 1/steps: coarse timings first
    static std::vector<double> subTickSteps(int steps) {
        std::vector<double> out{0.0};
        for (int d = 2; d <= steps; d *= 2) {
            for (int k = 1; k < d; k += 2) out.push_back(static_cast<double>(k) / d);
        }
        return out;
    }

    static int buttonKey(Input const& in) {
        return (std::clamp(in.button, 1, 3) - 1) * 2 + (in.p1 ? 1 : 0);
    }

    void Analyzer::buildRepairCands(bool exact) {
        m_repairIdx = m_rollIdx;
        m_repairCands.clear();
        if (m_rollHist.empty() && m_roll.valid()) m_rollHist.emplace_back(m_rollIdx, m_roll);
        size_t const n = m_inputs.size();
        if (n == 0) return;

        // the newest snapshot taken at or before `tick`, that is before input `idx` happened
        auto snapshotFor = [this](int idx, uint32_t tick) -> int {
            for (size_t h = m_rollHist.size(); h-- > 0;) {
                auto const& [hIdx, snap] = m_rollHist[h];
                if (!snap.valid()) continue;
                if (hIdx <= idx && snap.tick + 1 <= tick) return static_cast<int>(h);
            }
            return -1;
        };
        std::set<std::tuple<int, int, int64_t>> listed;
        int64_t lastIdx[6] = {-1, -1, -1, -1, -1, -1}; // where each button / player appears last
        for (size_t i = 0; i < n; i++) lastIdx[buttonKey(m_inputs[i])] = static_cast<int64_t>(i);
        // the whole-tick shifts a click can make without passing the clicks next to it
        auto shiftRange = [&](size_t ui, int lim) -> std::pair<int, int> {
            auto t = static_cast<int64_t>(m_inputs[ui].tick);
            int64_t lo = ui > 0 ? static_cast<int64_t>(m_inputs[ui - 1].tick) - t : -lim;
            int64_t hi = ui + 1 < n ? static_cast<int64_t>(m_inputs[ui + 1].tick) - t : lim;
            return {static_cast<int>(std::max<int64_t>(lo, -lim)), static_cast<int>(std::min<int64_t>(hi, lim))};
        };
        auto push = [&](RepairCand const& c) {
            if (this->keyTested(c, exact)) return;
            if (!listed.insert(candKey(c)).second) return;
            m_repairCands.push_back(c);
        };

        // one click moved to time t
        auto add = [&](int idx, double t, double extraCost) {
            if (idx < 0 || static_cast<size_t>(idx) >= n) return;
            size_t ui = static_cast<size_t>(idx);
            auto const& in = m_inputs[ui];
            if (std::fabs(t - in.time()) < 1e-6 || t < 1.0) return;
            auto tick = static_cast<uint32_t>(std::floor(t));
            // keep the run in time order: between its neighbours...
            if (ui > 0 && tick < m_inputs[ui - 1].tick) return;
            if (ui + 1 < n && tick > m_inputs[ui + 1].tick) return;
            // ...and never past its own press / release
            for (size_t j = ui; j-- > 0;) {
                auto const& o = m_inputs[j];
                if (o.button == in.button && o.p1 == in.p1) {
                    if (t <= o.time() + 1e-3) return;
                    break;
                }
            }
            for (size_t j = ui + 1; j < n; j++) {
                auto const& o = m_inputs[j];
                if (o.button == in.button && o.p1 == in.p1) {
                    if (t >= o.time() - 1e-3) return;
                    break;
                }
            }
            int hist = snapshotFor(idx, tick);
            if (hist < 0 && !exact) return; // exact tests replay from the start: no snapshot needed
            RepairCand c;
            c.idx = idx;
            c.hist = hist;
            c.time = t;
            c.cost = std::fabs(t - in.time()) + extraCost;
            push(c);
        };

        // clicks first .. first+count-1 moved together by delta (keeping their spacing)
        auto addGroup = [&](int first, int count, double delta, double extraCost) {
            if (first < 0 || count < 2 || std::fabs(delta) < 1e-6) return;
            size_t a = static_cast<size_t>(first);
            size_t b = a + static_cast<size_t>(count);
            if (b > n) return;
            if (m_inputs[a].time() + delta < 1.0) return;
            auto newTick = [&](size_t i) { return static_cast<uint32_t>(std::floor(m_inputs[i].time() + delta)); };
            if (a > 0 && newTick(a) < m_inputs[a - 1].tick) return;
            if (b < n && newTick(b - 1) > m_inputs[b].tick) return;
            // every button keeps its presses and releases apart from the clicks around the group
            for (int k = 0; k < 6; k++) {
                if (lastIdx[k] < static_cast<int64_t>(a)) continue; // this button isn't in the group
                int64_t firstOf = -1, lastOf = -1;
                for (size_t i = a; i < b; i++) {
                    if (buttonKey(m_inputs[i]) == k) {
                        firstOf = static_cast<int64_t>(i);
                        break;
                    }
                }
                if (firstOf < 0) continue;
                if (b == n) {
                    lastOf = lastIdx[k];
                } else {
                    for (size_t i = b; i-- > static_cast<size_t>(firstOf);) {
                        if (buttonKey(m_inputs[i]) == k) {
                            lastOf = static_cast<int64_t>(i);
                            break;
                        }
                    }
                }
                double lo = m_inputs[static_cast<size_t>(firstOf)].time() + delta;
                double hi = m_inputs[static_cast<size_t>(lastOf)].time() + delta;
                for (size_t j = a; j-- > 0;) {
                    if (buttonKey(m_inputs[j]) != k) continue;
                    if (m_inputs[j].time() >= lo - 1e-3) return;
                    break;
                }
                for (size_t j = b; j < n; j++) {
                    if (buttonKey(m_inputs[j]) != k) continue;
                    if (m_inputs[j].time() <= hi + 1e-3) return;
                    break;
                }
            }
            int hist = snapshotFor(first, std::min(newTick(a), m_inputs[a].tick));
            if (hist < 0 && !exact) return;
            RepairCand c;
            c.idx = first;
            c.hist = hist;
            c.count = count;
            c.delta = delta;
            c.cost = std::fabs(delta) + extraCost;
            push(c);
        };

        int R = m_repairIdx;
        if (!m_fixDesyncs) {
            // the plain counter only gives the newest click its real sub-tick timing back
            if (R >= 0) {
                auto const& in = m_inputs[static_cast<size_t>(R)];
                static constexpr double fr[] = {0.5, 0.25, 0.75, 0.125, 0.375, 0.625, 0.875, 0.0625, 0.9375, 0.0};
                for (double f : fr) add(R, in.tick + f, 0.0);
                for (double f : {0.0, 0.5, 0.25, 0.75}) add(R, in.tick + 1 + f, 0.0);
            }
            return;
        }

        // Unlimited Fix Retries: every round doubles how far the search reaches
        int64_t mult = m_fix.unlimited ? (int64_t{1} << std::min(m_fixRound, kMaxFixRounds)) : 1;
        int sub = static_cast<int>(std::min<int64_t>(m_fix.subSteps * mult, 64));
        int shift = static_cast<int>(std::min<int64_t>(m_fix.shiftTicks * mult, 4096));
        int back = static_cast<int>(std::min<int64_t>(m_fix.back * mult, 1 << 20));
        int next = static_cast<int>(std::min<int64_t>(m_fix.next * mult, 512));
        int groupMax = static_cast<int>(std::min<int64_t>(m_fix.groupSize * mult, static_cast<int64_t>(n)));
        auto window = static_cast<uint32_t>(std::min<int64_t>(std::max<int64_t>(480, 80 * m_fix.back) * mult, 1 << 30));
        auto steps = subTickSteps(sub);
        auto coarse = subTickSteps(std::min(sub, 8));

        if (R >= 0) {
            auto const in = m_inputs[static_cast<size_t>(R)];
            // 1) the click before the death, re-timed inside its tick and the ticks next to it
            for (int dt : {0, 1, -1}) {
                for (double f : steps) add(R, static_cast<double>(static_cast<int64_t>(in.tick) + dt) + f, 0.0);
            }
            // 2) ...and whole ticks further away
            auto [lo, hi] = shiftRange(static_cast<size_t>(R), shift);
            for (int k = 2; k <= shift && (-k >= lo || k <= hi); k++) {
                for (int sgn : {-1, 1}) {
                    if (sgn * k < lo || sgn * k > hi) continue;
                    double base = static_cast<double>(static_cast<int64_t>(in.tick) + sgn * k);
                    add(R, base + in.frac, 0.0);
                    add(R, base, 0.0);
                    add(R, base + 0.5, 0.0);
                }
            }
        }
        // 3) the next clicks a bit earlier: the player may have died just before one
        int seenNext = 0;
        for (size_t j = static_cast<size_t>(std::max(R + 1, 0)); j < n && seenNext < next; j++) {
            auto const o = m_inputs[j];
            if (!o.down) continue;
            seenNext++;
            double extra = 0.25 * seenNext;
            for (int k = 0; k <= std::min(shift, 3 + m_fixRound); k++) {
                if (m_repairDeath > static_cast<uint32_t>(k)) add(static_cast<int>(j), static_cast<double>(m_repairDeath - k), extra);
            }
            int lo = shiftRange(j, shift).first;
            for (int k = 1; k <= shift && -k >= lo; k++) {
                add(static_cast<int>(j), static_cast<double>(static_cast<int64_t>(o.tick) - k) + o.frac, extra);
                add(static_cast<int>(j), static_cast<double>(static_cast<int64_t>(o.tick) - k), extra);
            }
        }
        // 4) the clicks before it (the real mistake is often a click or two earlier)
        int backN = 0;
        for (int idx = R - 1; idx >= 0 && backN < back; idx--) {
            auto const o = m_inputs[static_cast<size_t>(idx)];
            if (o.tick + window < m_repairDeath) break;
            backN++;
            double extra = 0.35 * backN;
            for (double f : coarse) add(idx, static_cast<double>(o.tick) + f, extra);
            auto [lo, hi] = shiftRange(static_cast<size_t>(idx), shift);
            for (int k = 1; k <= shift && (-k >= lo || k <= hi); k++) {
                for (int sgn : {1, -1}) {
                    if (sgn * k < lo || sgn * k > hi) continue;
                    double base = static_cast<double>(static_cast<int64_t>(o.tick) + sgn * k);
                    add(idx, base + o.frac, extra);
                    add(idx, base, extra);
                }
            }
        }
        // how far groups move
        std::vector<double> deltas{0.25, 0.5, 1.0};
        int64_t deltaMax = std::min<int64_t>(shift, 4 * mult);
        for (int64_t k = 2; k <= deltaMax; k = k < 4 ? k + 1 : k + k / 2) deltas.push_back(static_cast<double>(k));
        // 5) a few clicks in a row moved together: a section played a little off
        if (m_fix.groups && R >= 0) {
            for (int c = 2; c <= groupMax; c = c < 4 ? c + 1 : c + c / 2) {
                double extra = 0.3 + 0.15 * std::log2(static_cast<double>(c));
                for (double d : deltas) {
                    for (int sgn : {-1, 1}) {
                        addGroup(R - c + 1, c, sgn * d, extra);  // ending at the click before the death
                        addGroup(R, c, sgn * d, extra + 0.1);    // starting at it
                    }
                }
            }
        }
        // 6) everything from one click to the end moved together: a macro that slipped (lag)
        if (m_fix.tails) {
            int tails = 0;
            int maxTails = std::min(std::max(2, back / 2), 256);
            for (int idx = std::max(R, 0); idx >= 0 && tails <= maxTails; idx--) {
                if (m_inputs[static_cast<size_t>(idx)].tick + window < m_repairDeath) break;
                double extra = 0.6 + 0.35 * tails;
                tails++;
                for (double d : deltas) {
                    for (int sgn : {-1, 1}) addGroup(idx, static_cast<int>(n) - idx, sgn * d, extra);
                }
            }
        }
        // Smallest Change First: the run stays as close to what was played as possible
        if (m_fix.smallestFirst) {
            std::stable_sort(m_repairCands.begin(), m_repairCands.end(),
                [](RepairCand const& x, RepairCand const& y) { return x.cost < y.cost; });
        }
    }

    // Capture again from the very start (after a fix): the run must play through for real
    void Analyzer::restartCapture(PlayLayer* pl) {
        m_roll = {};
        m_rollIdx = -1;
        m_rollHist.clear();
        m_ovIdx = -1;
        m_ovRelIdx = -1;
        this->resetFromStart(pl);
        m_path.assign(static_cast<size_t>(m_limit) + 2, PathSample{});
        m_hashPath.assign(static_cast<size_t>(m_limit) + 2, 0);
        m_mode = Mode::Capture;
    }

    void Analyzer::startRepairLeg(PlayLayer* pl) {
        auto const& cand = m_repairCands[m_repairPos];
        this->revertGroup();
        m_ovIdx = -1;
        m_ovRelIdx = -1;
        if (cand.count > 1) {
            // a group test moves the clicks themselves (put back if it fails)
            std::vector<std::pair<size_t, Input>> after;
            this->applyCand(cand, m_groupBackup, after);
            uint32_t oldFirst = m_groupBackup.empty() ? 0 : m_groupBackup.front().second.tick;
            m_repairQuiet = std::min(oldFirst, m_inputs[static_cast<size_t>(cand.idx)].tick);
        }
        if (m_exactRepair || cand.hist < 0) {
            this->resetFromStart(pl); // exact: the whole run up to here, replayed from the start
        } else {
            auto hist = static_cast<size_t>(cand.hist);
            this->restore(pl, hist < m_rollHist.size() ? m_rollHist[hist].second : m_roll);
        }
        if (cand.count <= 1) {
            double t = cand.time;
            m_ovIdx = cand.idx;
            m_ov = m_inputs[static_cast<size_t>(cand.idx)];
            placeAt(m_ov, t);
            m_repairQuiet = std::min(m_ov.tick, m_inputs[static_cast<size_t>(cand.idx)].tick);
        }
        // a fix has to keep the run alive well past where it died: Check Distance, and through
        // the next few clicks (Check Clicks)
        uint32_t end = m_repairDeath + (m_fixDesyncs ? m_fix.checkTicks : 30);
        if (m_fixDesyncs && m_fix.checkInputs > 0) {
            int seen = 0;
            for (size_t j = this->firstInputAfter(m_repairDeath); j < m_inputs.size(); j++) {
                if (!m_inputs[j].down) continue;
                if (++seen >= m_fix.checkInputs) {
                    end = std::max(end, std::min(m_inputs[j].tick + 8, m_repairDeath + m_fix.checkTicks + 1200));
                    break;
                }
            }
        }
        if (!m_rec.completed && m_rec.endTick > 2) end = std::min<uint32_t>(end, m_rec.endTick - 2);
        end = std::min(end, m_limit);
        m_legEnd = std::max<uint32_t>(end, m_repairDeath + 1);
        // Stop When Fixed: a quarter second past the death and past the next click means that spot is fixed
        uint32_t clear = m_repairDeath + 60;
        for (size_t j = this->firstInputAfter(m_repairDeath); j < m_inputs.size(); j++) {
            if (!m_inputs[j].down) continue;
            clear = std::max(clear, m_inputs[j].tick + 4);
            break;
        }
        m_clearTick = std::min(clear, m_legEnd);
        m_mode = Mode::Repair;
    }

    void Analyzer::saveFixedRun() {
        Recording fixed = m_rec;
        fixed.inputs = m_inputs;
        std::stable_sort(fixed.inputs.begin(), fixed.inputs.end(), [](Input const& a, Input const& b) { return a.tick < b.tick; });
        saveRecording(m_key, fixed);
        log::info("Saved the fixed run for {} ({} fixes)", m_key, m_repairs);
    }

    // ============================================================ import check

    bool Analyzer::startImportCheck(PlayLayer* pl, Recording const& rec, ImportCheck const& opts, std::string& error,
        std::function<void()> then) {
        if (this->running()) {
            error = "Already counting.";
            return false;
        }
        m_importCheck = true;
        m_calibrating = true;
        m_cal = opts;
        m_calVerifying = false;
        m_verifyPasses = 0;
        m_verifyRepairs = 0;
        m_unrepeatable = false;
        if (this->startFix(pl, rec, error, std::move(then))) return true;
        m_importCheck = false;
        m_calibrating = false;
        return false;
    }

    bool Analyzer::shiftedInputs(double offset, std::vector<Input>& out) const {
        out = m_calBase;
        if (offset == 0.0) return true;
        for (auto& in : out) {
            double t = in.time() + offset;
            if (t < 1.0) return false; // the first click would land before the run starts
            placeAt(in, t);
        }
        return true;
    }

    void Analyzer::beginCalibration(PlayLayer* pl) {
        m_calBase = m_inputs;
        m_calQueue.assign(1, CalVariant{}); // first: exactly as imported
        m_calPos = 0;
        m_calStage = 0;
        m_calHasBest = false;
        m_calBestReach = 0;
        m_calBestThrough = false;
        m_calNote.clear();
        log::info("Checking the imported macro ({} inputs{})", m_calBase.size(), m_cal.hasSeed ? ", has its own seed" : "");
        this->startCalVariant(pl);
    }

    // runs the next test, or ends the check
    void Analyzer::startCalVariant(PlayLayer* pl) {
        for (;;) {
            if (m_calPos >= m_calQueue.size()) {
                if (m_calStage == 0) {
                    // other randomness: the seed the bot set at the start of the attempt, locked
                    // randomness, or the game's own (Fix Desyncs locks it, which a macro may not like)
                    m_calStage = 1;
                    bool lockedNow = !m_rec.seedFree && (fixDesyncs() || m_rec.seedLocked);
                    if (m_cal.hasSeed) m_calQueue.push_back({0.0, 1});
                    m_calQueue.push_back({0.0, lockedNow ? 3 : 2});
                    continue;
                }
                if (m_calStage == 1) {
                    // the whole macro a little earlier / later (with whichever randomness did better)
                    m_calStage = 2;
                    int seed = m_calHasBest ? m_calBest.seed : 0;
                    for (double off : {-1.0, 1.0, -2.0, 2.0, -0.5, 0.5, -3.0, 3.0}) m_calQueue.push_back({off, seed});
                    continue;
                }
                this->finishCalibration(pl);
                return;
            }
            std::vector<Input> shifted;
            if (this->shiftedInputs(m_calQueue[m_calPos].offset, shifted)) {
                m_inputs = std::move(shifted);
                break;
            }
            m_calPos++;
        }
        this->applyCalSeed(m_calQueue[m_calPos].seed);
        m_ovIdx = -1;
        m_ovRelIdx = -1;
        this->resetFromStart(pl);
        m_mode = Mode::Calibrate;
    }

    void Analyzer::applyCalSeed(int seed) {
        auto& G = g();
        switch (seed) {
            case 1: G.forceSeedLock = true; G.seedValue = m_cal.seed; G.seedFree = false; break;
            case 2: G.forceSeedLock = true; G.seedValue = 0x5EED5EEDull; G.seedFree = false; break;
            case 3: G.forceSeedLock = false; G.seedFree = true; break;
            default: G.forceSeedLock = m_rec.seedLocked; G.seedValue = m_rec.seed; G.seedFree = m_rec.seedFree; break;
        }
    }

    void Analyzer::endCalVariant(PlayLayer* pl, uint32_t reach, bool through) {
        auto v = m_calQueue[m_calPos];
        static constexpr char const* kSeedNames[] = {"", ", macro seed", ", locked randomness", ", game's randomness"};
        log::info("Import check: {:+.2f} ticks{}{}: {}", v.offset, kSeedNames[std::clamp(v.seed, 0, 3)],
            m_calVerifying ? " (second play-through)" : "",
            through ? std::string("plays through") : fmt::format("desyncs at tick {}", reach));
        if (m_calVerifying) {
            m_calVerifying = false;
            if (through) {
                this->finishCalibration(pl); // played through twice the same way
                return;
            }
            // it played through once but not twice: the level's randomness isn't the same every
            // time. Lock it, so the run is the same every time, and fix what that changes.
            m_calBest = v;
            m_calBest.seed = m_cal.hasSeed ? 1 : 2;
            m_calBestThrough = false;
            m_calBestReach = reach;
            m_unrepeatable = true;
            this->finishCalibration(pl);
            return;
        }
        // a change has to get clearly further (an eighth of a second) to beat what came before it
        bool better = !m_calHasBest || (through && !m_calBestThrough) ||
            (!m_calBestThrough && !through && reach >= m_calBestReach + 30);
        if (better) {
            m_calBest = v;
            m_calBestReach = reach;
            m_calBestThrough = through;
            m_calHasBest = true;
        }
        if (through) {
            // once more, exactly the same way: it has to play through every time
            m_calVerifying = true;
            this->startCalVariant(pl);
            return;
        }
        m_calPos++;
        this->startCalVariant(pl);
    }

    void Analyzer::endCheck(PlayLayer* pl, std::string const& msg, bool ok) {
        auto then = std::move(m_then);
        m_then = nullptr;
        log::info("{}", msg);
        this->teardown(pl);
        g().pendingReset = true;
        Notification::create(msg, ok ? NotificationIcon::Success : NotificationIcon::Warning, 4.f)->show();
        if (then && ok) queueInMainThread(std::move(then));
    }

    void Analyzer::finishCalibration(PlayLayer* pl) {
        m_calibrating = false;
        CalVariant best = m_calHasBest ? m_calBest : CalVariant{};
        std::vector<Input> chosen;
        if (!this->shiftedInputs(best.offset, chosen)) chosen = m_calBase;
        m_inputs = std::move(chosen);
        switch (best.seed) {
            case 1: m_rec.seedLocked = true; m_rec.seed = m_cal.seed; m_rec.seedFree = false; break;
            case 2: m_rec.seedLocked = true; m_rec.seed = 0x5EED5EEDull; m_rec.seedFree = false; break;
            case 3: m_rec.seedLocked = false; m_rec.seedFree = true; break;
            default: break;
        }
        std::vector<std::string> notes;
        if (best.offset != 0.0) {
            notes.push_back(fmt::format("moved {:+g} tick{}", best.offset, std::fabs(best.offset) == 1.0 ? "" : "s"));
        }
        if (best.seed == 1) notes.push_back("using its own random seed");
        if (best.seed == 2) notes.push_back(m_unrepeatable ? "locked its randomness, it wasn't the same every time" : "locked its randomness");
        if (best.seed == 3) notes.push_back("using the game's own randomness");
        m_calNote.clear();
        if (!notes.empty()) {
            m_calNote = "calibrated the macro (" + notes[0] + (notes.size() > 1 ? ", " + notes[1] : std::string()) + "), ";
            m_rec.inputs = m_inputs;
            saveRecording(m_key, m_rec);
        }
        Mod::get()->setSavedValue<std::string>("importcheck-" + m_key, "");
        g().forceSeedLock = m_rec.seedLocked;
        g().seedValue = m_rec.seed;
        g().seedFree = m_rec.seedFree;

        if (m_calBestThrough) {
            // plays through: Replay / Render don't need to check it again
            Mod::get()->setSavedValue<std::string>("checked-" + m_key, recordingHash(m_inputs));
            this->endCheck(pl, "Frame Perfect Counter: " + m_calNote + "the imported macro plays through (checked twice)", true);
            return;
        }
        if (m_cal.fixAfter) {
            // Fix Imported Macros: on to Fix Macro, from the start, with the calibrated timing
            log::info("Import check: still desyncs at tick {}: fixing it", m_calBestReach);
            this->restartCapture(pl);
            return;
        }
        float pct = m_rec.endTick ? 100.f * m_calBestReach / std::max<uint32_t>(1, m_calBase.empty() ? 1 : m_calBase.back().tick) : 0.f;
        this->endCheck(pl, fmt::format("Frame Perfect Counter: {}the imported macro desyncs at tick {} (~{:.0f}%). "
            "Use Fix Macro, or turn on Fix Imported Macros", m_calNote, m_calBestReach, std::min(pct, 100.f)), false);
    }

    void Analyzer::finishCapture(PlayLayer* pl) {
        m_lastFix.reset();
        m_roll = {};
        m_rollIdx = -1;
        m_rollHist.clear();
        // fixes can move a click past another button's: keep the run in time order
        std::stable_sort(m_inputs.begin(), m_inputs.end(), [](Input const& a, Input const& b) { return a.tick < b.tick; });
        if (m_repairs > 0 && m_fixDesyncs) this->saveFixedRun();
        if (m_fixDesyncs && m_desyncAt == 0) {
            // remember this run plays through, so Replay / Render don't check it again
            Mod::get()->setSavedValue<std::string>("checked-" + m_key, recordingHash(m_inputs));
        }
        if (m_fixOnly && m_importCheck && m_desyncAt == 0 && m_repairs > m_verifyRepairs && m_verifyPasses < 2) {
            // the import check fixed it: play it through once more from the start, to make sure the
            // fixes hold every time
            if (m_verifyPasses > 0 && !m_rec.seedLocked) {
                // the last play-through needed new fixes: the level's randomness isn't the same every
                // time, so lock it
                m_rec.seedLocked = true;
                m_rec.seedFree = false;
                m_rec.seed = m_cal.hasSeed ? m_cal.seed : 0x5EED5EEDull;
                g().forceSeedLock = true;
                g().seedFree = false;
                g().seedValue = m_rec.seed;
                m_calNote += "locked its randomness, ";
                this->saveFixedRun();
            }
            m_verifyPasses++;
            m_verifyRepairs = m_repairs;
            log::info("Import check: {} fixes so far, playing it through again to make sure they hold", m_repairs);
            this->restartCapture(pl);
            return;
        }
        if (m_fixDesyncs) macrorec::onRunChecked(m_key, m_repairs);
        if (m_fixOnly) {
            // Fix Macro: nothing to count, the run is checked (and fixed)
            auto then = std::move(m_then);
            m_then = nullptr;
            std::string msg = m_desyncAt > 0
                ? fmt::format("Frame Perfect Counter: fixed {} desync{}, but it still desyncs at tick {}", m_repairs,
                      m_repairs == 1 ? "" : "s", m_desyncAt)
                : m_repairs > 0 ? fmt::format("Frame Perfect Counter: fixed {} desync{}, the run plays through now", m_repairs,
                      m_repairs == 1 ? "" : "s")
                : std::string("Frame Perfect Counter: the run plays through, no desyncs");
            if (!m_calNote.empty()) msg.insert(std::strlen("Frame Perfect Counter: "), m_calNote);
            if (m_importCheck && m_desyncAt == 0 && m_verifyPasses > 0) {
                msg += m_repairs > m_verifyRepairs ? " (but it needed new fixes on every play-through: something in this level isn't the same every time)"
                    : " (checked twice)";
            }
            log::info("{}", msg);
            this->teardown(pl);
            g().pendingReset = true;
            Notification::create(msg, m_desyncAt > 0 ? NotificationIcon::Warning : NotificationIcon::Success, 4.f)->show();
            if (then && m_desyncAt == 0) queueInMainThread(std::move(then));
            return;
        }
        if (m_path.size() > static_cast<size_t>(m_captureEnd) + 2) m_path.resize(static_cast<size_t>(m_captureEnd) + 2);
        if (m_hashPath.size() > static_cast<size_t>(m_captureEnd) + 2) m_hashPath.resize(static_cast<size_t>(m_captureEnd) + 2);
        log::info("Capture done: end tick {}, {} resyncs", m_captureEnd, m_repairs);

        // Every click that has some run left after it: jump presses, and releases in modes
        // where holding changes the path (ship, wave, swing, robot).
        m_targets.clear();
        auto stateAt = [this](uint32_t t, bool p1) -> uint16_t {
            if (t >= m_path.size() || !m_path[t].valid) return 0;
            return p1 || !m_path[t].dual ? m_path[t].state1 : m_path[t].state2;
        };
        // PathSample state bits: 1 ship, 4 wave, 5 robot, 7 swing
        auto holdMatters = [&](uint32_t t, bool p1) {
            uint16_t st = stateAt(t, p1) | stateAt(t > 0 ? t - 1 : t, p1);
            return (st & ((1u << 1) | (1u << 4) | (1u << 5) | (1u << 7))) != 0;
        };
        auto sameKey = [](Input const& a, Input const& b) { return a.button == b.button && a.p1 == b.p1; };
        uint32_t lastB = 1;
        for (size_t i = 0; i < m_inputs.size(); i++) {
            auto const& in = m_inputs[i];
            bool holdIt = holdMatters(in.tick, in.p1);
            if (m_everyInput) {
                // Count Every Input: every press and release of every button
                if (in.tick + 1 > m_captureEnd) continue;
            } else {
                if (in.button != 1 || in.tick + 2 > m_captureEnd) continue;
                if (!in.down && (!holdIt || !m_countReleases)) continue; // a cube release changes nothing
            }

            // the neighbours of the same button and player
            int prevSame = -1, nextSame = -1, nextPress = -1;
            for (size_t j = i; j-- > 0;) {
                if (sameKey(m_inputs[j], in)) {
                    prevSame = static_cast<int>(j);
                    break;
                }
            }
            for (size_t j = i + 1; j < m_inputs.size(); j++) {
                if (!sameKey(m_inputs[j], in)) continue;
                if (nextSame < 0) nextSame = static_cast<int>(j);
                if (m_inputs[j].down) {
                    nextPress = static_cast<int>(j);
                    break;
                }
            }

            Target tg;
            tg.idx = i;
            tg.T = in.tick;
            tg.frac = in.frac;
            tg.P = in.time();
            tg.p2 = !in.p1 && twoPlayerLevel(pl);
            tg.release = !in.down;

            int64_t lo = prevSame >= 0 ? static_cast<int64_t>(m_inputs[static_cast<size_t>(prevSame)].tick) + 1 : 1;
            int64_t hi = INT64_MAX;
            if (in.down && !holdIt && nextSame >= 0 && !m_inputs[static_cast<size_t>(nextSame)].down) {
                // the whole click moves: its release can't pass the next press
                tg.relIdx = nextSame;
                tg.hold = m_inputs[static_cast<size_t>(nextSame)].time() - in.time();
                if (nextPress >= 0) {
                    hi = static_cast<int64_t>(m_inputs[static_cast<size_t>(nextPress)].tick) - 1 -
                         static_cast<int64_t>(std::ceil(tg.hold));
                }
            } else if (nextSame >= 0) {
                hi = static_cast<int64_t>(m_inputs[static_cast<size_t>(nextSame)].tick) - 1;
            }
            tg.limitL = std::max<int64_t>({lo, static_cast<int64_t>(in.tick) - m_maxShift, 1});
            tg.limitR = std::min<int64_t>({hi, static_cast<int64_t>(in.tick) + m_maxShift, static_cast<int64_t>(m_captureEnd) - 1});
            if (tg.limitR < static_cast<int64_t>(in.tick)) tg.limitR = in.tick;

            // the player's next input that counts (it can make up for this one)
            for (size_t j = i + 1; j < m_inputs.size(); j++) {
                auto const& o = m_inputs[j];
                if (o.p1 != in.p1 || static_cast<int>(j) == tg.relIdx) continue;
                if (!o.down && !holdMatters(o.tick, o.p1) && !m_everyInput) continue;
                tg.nextDecision = o.tick;
                break;
            }

            tg.limitLFree = tg.limitL;
            if (m_rewind == Rewind::Full) {
                tg.B = 1; // every test run starts from the top: no checkpoint limits
            } else {
                int64_t b = std::clamp<int64_t>(tg.limitL, 1, in.tick);
                tg.B = std::max<uint32_t>(static_cast<uint32_t>(b), lastB);
                tg.limitL = std::max<int64_t>(tg.limitL, tg.B);
                lastB = tg.B;
            }
            m_targets.push_back(tg);
        }

        if (m_targets.empty()) {
            this->finish(pl);
            return;
        }

        // back to the start and walk to the first jump
        this->resetFromStart(pl);
        m_ovIdx = -1;
        m_ovRelIdx = -1;
        m_cur = 0;
        if (m_rewind == Rewind::Full) {
            this->beginJob(pl);
            return;
        }
        m_mode = Mode::Walk;
    }

    // ============================================================ per-jump job

    void Analyzer::beginJob(PlayLayer* pl) {
        m_job = {};
        m_job.stage = Job::Stage::Verify;
        m_job.fullReplay = m_rewind == Rewind::Full;
        if (m_job.fullReplay) m_fullReplays++;
        this->startLeg(pl, m_targets[m_cur].P, true);
    }

    void Analyzer::startLeg(PlayLayer* pl, double time, bool strict) {
        auto const& tg = m_targets[m_cur];
        if (m_job.fullReplay) {
            this->resetFromStart(pl);
            m_legFrom = 0;
        } else {
            this->restore(pl, m_snap);
            m_legFrom = m_snap.tick;
        }
        m_ovIdx = static_cast<int>(tg.idx);
        m_ov = m_inputs[tg.idx];
        m_ov.tick = static_cast<uint32_t>(std::floor(time));
        m_ov.frac = static_cast<float>(time - std::floor(time));
        // where holding doesn't matter, the whole click moves (its release keeps the same hold)
        m_ovRelIdx = -1;
        if (tg.relIdx >= 0) {
            double rt = time + tg.hold;
            m_ovRelIdx = tg.relIdx;
            m_ovRel = m_inputs[static_cast<size_t>(tg.relIdx)];
            m_ovRel.tick = static_cast<uint32_t>(std::floor(rt));
            m_ovRel.frac = static_cast<float>(rt - std::floor(rt));
        }
        m_legTime = time;
        m_legStrict = strict;
        m_legPath.clear();
        uint32_t pressTick = std::max(tg.T, m_ov.tick);
        if (m_ovRelIdx >= 0) pressTick = std::max(pressTick, m_ovRel.tick);
        m_convFrom = pressTick + 1;
        // run until the player's next input that counts: from there that input can make up for
        // this one, so a death after it isn't this click's fault
        uint32_t end = tg.nextDecision > 0 ? std::max<uint32_t>(tg.nextDecision, pressTick + 1) : m_captureEnd;
        if (m_horizon > 0) end = std::min<uint32_t>(end, pressTick + m_horizon);
        m_legEnd = std::min<uint32_t>(m_captureEnd, std::max<uint32_t>(end, pressTick + 1));
        m_conv = 0;
        m_legDone = false;
        m_legOk = false;
        m_mode = Mode::Leg;
    }

    void Analyzer::jobAdvance(PlayLayer* pl, bool ok) {
        using Stage = Job::Stage;
        auto& tg = m_targets[m_cur];
        auto& j = m_job;

        // 1) take in the result of the leg that just ran
        switch (j.stage) {
            case Stage::Verify:
                if (!ok && !j.fullReplay && m_rewind == Rewind::Auto) {
                    // The checkpoint didn't bring the level back exactly (usually moving objects
                    // mid-move): simulate this jump's test runs from the start of the level.
                    log::info("Jump at tick {}: checkpoint rewind didn't match, using a full replay", tg.T);
                    j.fullReplay = true;
                    j.retryVerify = true;
                    tg.limitL = tg.limitLFree;
                    m_fullReplays++;
                } else if (!ok && !m_everyInput) {
                    j.desync = true;
                    j.stage = Stage::Done;
                } else {
                    // (Count Every Input: even a replay that doesn't match the capture exactly
                    // still gets measured instead of skipped)
                    if (!ok) log::info("Input at tick {} doesn't replay exactly; measuring it anyway", tg.T);
                    j.pathMain = m_legPath;
                    if (tg.frac <= 1e-6f) j.addSurvivor(tg.T);
                    j.stage = Stage::ScanL;
                    j.scan = tg.frac > 1e-6f ? static_cast<int64_t>(tg.T) : static_cast<int64_t>(tg.T) - 1;
                }
                break;
            case Stage::ScanL:
                if (ok) {
                    j.pathEarly = m_legPath;
                    j.addSurvivor(j.scan);
                    j.scan--;
                } else {
                    j.pathEarlyFail = m_legPath;
                    j.hasFailL = true;
                    j.failL = j.scan;
                    j.stage = Stage::ScanR;
                    j.scan = static_cast<int64_t>(tg.T) + 1;
                }
                break;
            case Stage::ScanR:
                if (ok) {
                    j.pathLate = m_legPath;
                    j.addSurvivor(j.scan);
                    j.scan++;
                } else {
                    j.pathLateFail = m_legPath;
                    j.hasFailR = true;
                    j.failR = j.scan;
                    j.stage = Stage::EdgeL;
                    j.iter = -1; // not set up yet
                }
                break;
            case Stage::EdgeL: {
                double mid = (j.lo + j.hi) / 2.0;
                if (ok) j.hi = mid;
                else j.lo = mid;
                j.iter++;
                break;
            }
            case Stage::EdgeR: {
                double mid = (j.lo + j.hi) / 2.0;
                if (ok) j.lo = mid;
                else j.hi = mid;
                j.iter++;
                break;
            }
            case Stage::Done: break;
        }

        // 2) pick the next leg, or finish the job
        while (true) {
            switch (j.stage) {
                case Stage::Verify:
                    if (j.retryVerify) {
                        j.retryVerify = false;
                        this->startLeg(pl, tg.P, true);
                    }
                    return;
                case Stage::ScanL:
                    if (j.scan < tg.limitL) {
                        j.clampL = true;
                        j.stage = Stage::ScanR;
                        j.scan = static_cast<int64_t>(tg.T) + 1;
                        continue;
                    }
                    this->startLeg(pl, static_cast<double>(j.scan), false);
                    return;
                case Stage::ScanR:
                    if (j.scan > tg.limitR) {
                        j.clampR = true;
                        j.stage = Stage::EdgeL;
                        j.iter = -1;
                        continue;
                    }
                    this->startLeg(pl, static_cast<double>(j.scan), false);
                    return;
                case Stage::EdgeL: {
                    if (j.iter < 0) {
                        int window = j.has ? static_cast<int>(j.high - j.low + 1) : 0;
                        bool want = m_iterations > 0 && window <= m_cbfMaxWindow && !j.clampL && !j.clampR && j.hasFailL &&
                            j.hasFailR;
                        if (!want) {
                            j.stage = Stage::Done;
                            continue;
                        }
                        j.lo = static_cast<double>(j.failL);
                        j.hi = j.has ? std::min<double>(tg.P, static_cast<double>(j.low)) : tg.P;
                        j.iter = 0;
                    }
                    if (j.iter >= m_iterations) {
                        j.edgeL = (j.lo + j.hi) / 2.0;
                        j.stage = Stage::EdgeR;
                        j.lo = j.has ? std::max<double>(tg.P, static_cast<double>(j.high)) : tg.P;
                        j.hi = static_cast<double>(j.failR);
                        j.iter = 0;
                        continue;
                    }
                    this->startLeg(pl, (j.lo + j.hi) / 2.0, false);
                    return;
                }
                case Stage::EdgeR:
                    if (j.iter >= m_iterations) {
                        j.edgeR = (j.lo + j.hi) / 2.0;
                        j.edgesDone = true;
                        j.stage = Stage::Done;
                        continue;
                    }
                    this->startLeg(pl, (j.lo + j.hi) / 2.0, false);
                    return;
                case Stage::Done:
                    this->finalizeTarget();
                    this->nextTarget(pl);
                    return;
            }
        }
    }

    void Analyzer::finalizeTarget() {
        auto const& tg = m_targets[m_cur];
        auto const& j = m_job;
        Result r;
        r.tick = tg.T;
        r.frac = tg.frac;
        r.p2 = tg.p2;
        r.desync = j.desync;
        if (!j.desync) {
            r.window = j.has ? static_cast<int>(j.high - j.low + 1) : 0;
            r.earlier = j.has ? static_cast<int>(std::max<int64_t>(0, static_cast<int64_t>(tg.T) - j.low)) : 0;
            r.later = j.has ? static_cast<int>(std::max<int64_t>(0, j.high - static_cast<int64_t>(tg.T))) : 0;
            r.clampL = j.clampL;
            r.clampR = j.clampR;
            r.cbf = j.edgesDone;
            if (j.edgesDone) r.cbfWidth = static_cast<float>(std::max(0.0, j.edgeR - j.edgeL));
        }

        r.x = this->pathX(tg.P, tg.p2);
        size_t at = static_cast<size_t>(std::clamp<int64_t>(static_cast<int64_t>(tg.T) - 1, 0,
            m_path.empty() ? 0 : static_cast<int64_t>(m_path.size()) - 1));
        if (!m_path.empty()) r.y = tg.p2 && m_path[at].dual ? m_path[at].y2 : m_path[at].y1;
        if (r.cbf) {
            r.xL = this->pathX(j.edgeL, tg.p2);
            r.xR = this->pathX(j.edgeR, tg.p2);
        } else if (j.has) {
            r.xL = this->pathX(static_cast<double>(j.low) - 0.5, tg.p2);
            r.xR = this->pathX(static_cast<double>(j.high) + 0.5, tg.p2);
        } else {
            r.xL = r.xR = r.x;
        }
        m_set.results.push_back(r);

        ResultPaths rp;
        if (!j.desync) {
            rp.early = j.pathEarly.empty() ? j.pathMain : j.pathEarly;
            rp.late = j.pathLate.empty() ? j.pathMain : j.pathLate;
            rp.earlyFail = j.pathEarlyFail;
            rp.lateFail = j.pathLateFail;
        }
        m_set.paths.push_back(std::move(rp));
    }

    void Analyzer::nextTarget(PlayLayer* pl) {
        while (true) {
            m_cur++;
            if (m_cur >= m_targets.size()) {
                this->finish(pl);
                return;
            }
            auto& tg = m_targets[m_cur];
            if (m_rewind == Rewind::Full) {
                this->beginJob(pl);
                return;
            }
            if (m_snap.valid() && tg.B <= m_snap.tick + 1) {
                // same checkpoint still works for this jump
                tg.B = m_snap.tick + 1;
                tg.limitL = std::max<int64_t>(tg.limitL, tg.B);
                if (tg.B > tg.T) {
                    m_job = {};
                    m_job.desync = true;
                    this->finalizeTarget();
                    continue;
                }
                this->beginJob(pl);
                return;
            }
            // replay forward from the last checkpoint to this jump's boundary
            if (m_snap.valid()) this->restore(pl, m_snap);
            m_ovIdx = -1;
        m_ovRelIdx = -1;
            m_mode = Mode::Walk;
            return;
        }
    }
}
