#pragma once

#include "Shared.hpp"

#include <Geode/binding/CheckpointObject.hpp>

#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <tuple>

namespace fpc {

    // Player fields GD's own checkpoints don't bring back exactly. Captured from the
    // live player when a snapshot is taken and written back after the restore, so a
    // rewound run plays out exactly like the recording did.
    struct PlayerExtra {
        double yVelocity = 0, fallSpeed = 0, yVelocityBeforeSlope = 0;
        double dashX = 0, dashY = 0, dashAngle = 0, dashStartTime = 0;
        double slopeStartTime = 0, groundYVelocity = 0;
        double lastJumpTime = 0, lastLandTime = 0, lastFlipTime = 0, lastSpiderFlipTime = 0;
        double totalTime = 0, platformerXVelocity = 0, currentSlopeYVelocity = 0, slopeRotation = 0;
        float slopeAngle = 0, slopeVelocity = 0, gravityMod = 0, rotation = 0;
        bool isOnGround = false, isOnSlope = false, wasOnSlope = false;
        bool jumpBuffered = false, stateRingJump = false, wasJumpBuffered = false, wasRobotJump = false;
        bool stateJumpBuffered = false, statePreJump = false;
        bool touchedRing = false, touchedCustomRing = false, touchedGravityPortal = false, touchedPad = false;
        bool isRising = false, touchingGround = false, wasTouchingGround = false, hasStartedFalling = false;
        bool ringJumpedSincePress = false, isDashing = false, isAccelerating = false, landedSinceFlip = false;
        bool isCollidingWithSlope = false, collidingBetweenSteps = false;
        int lastCollisionBottom = -1, lastCollisionTop = -1, lastCollisionLeft = -1, lastCollisionRight = -1;
        int prevCollisionBottom = -1, prevCollisionTop = -1;
        int stateOnGround = 0, stateBoostY = 0, stateBoostX = 0, stateNoWallPush = 0, stateScale = 0;
        int stateNoAutoJump = 0, stateDartSlide = 0, stateHitHead = 0, stateFlipGravity = 0, stateForce = 0;
        int reverseCooldown = 0;
        DashRingObject* dashRing = nullptr;
        std::map<int, bool> holdingButtons;
        cocos2d::CCPoint lastPosition, nodePosition, physPosition;
        double gravity = 0, speedMultiplier = 0;

        void capture(PlayerObject* p);
        void apply(PlayerObject* p) const;
    };

    struct Snapshot {
        geode::Ref<CheckpointObject> cp;
        uint32_t tick = 0; // ticks completed when it was taken
        PlayerExtra p1, p2;
        bool hasP2 = false;
        RngState rng; // Fix Desyncs: randomness at that point
        bool valid() const { return cp.data() != nullptr; }
    };

    // Player state at the end of a tick, from the clean replay (the "capture").
    struct PathSample {
        float x1 = 0, y1 = 0, vy1 = 0;
        float x2 = 0, y2 = 0, vy2 = 0;
        // the rest of the player state a shifted run must also be back to before it
        // counts as the recorded run again: gravity, game mode, ground, size, speed
        float vx1 = 0, vx2 = 0, speed1 = 0, speed2 = 0, size1 = 0, size2 = 0;
        uint16_t state1 = 0, state2 = 0;
        bool dual = false;
        bool valid = false;
    };

    struct SavedStats {
        bool valid = false;
        geode::SeedValueRSV attempts, jumps, clicks, attemptTime;
        int sessionAttempts = 0;
        float music = 1.f, sfx = 1.f;
    };

    class Analyzer {
    public:
        enum class Mode { Idle, Start, Capture, Repair, Walk, Leg, Calibrate };
        // How a test run gets back to the moment before a jump:
        // Auto: GD checkpoints, but a jump whose moving objects don't come back exactly
        //       is re-simulated from the start of the level instead
        // Checkpoints: checkpoints only (fastest, such jumps are skipped)
        // Full: every test run is simulated from the start (exact, slowest)
        enum class Rewind { Auto, Checkpoints, Full };

        static Analyzer& get();

        bool running() const { return m_mode != Mode::Idle; }
        bool start(PlayLayer* pl, Recording const& rec, std::string& error);
        // Fix Macro: only play the run through, fixing desyncs, and save it (no counting).
        // then() runs afterwards (on the main thread) if it worked.
        bool startFix(PlayLayer* pl, Recording const& rec, std::string& error, std::function<void()> then);
        // Check Imported Macros: plays a freshly imported macro from the start. If it doesn't play
        // through, tries the macro's own random seed and the whole macro a little earlier / later
        // (bots disagree on which tick a click belongs to), keeps what plays furthest, then
        // (fixAfter) fixes the rest like Fix Macro. `then` runs if it ends up playing through.
        struct ImportCheck {
            bool hasSeed = false;
            uint64_t seed = 0;
            bool fixAfter = true;
        };
        bool startImportCheck(PlayLayer* pl, Recording const& rec, ImportCheck const& opts, std::string& error,
            std::function<void()> then);
        bool fixing() const { return m_fixOnly && this->running(); }
        void cancel(PlayLayer* pl, std::string const& why, bool levelClosing);

        // Frame driver: >0 run that many steps, 0 state changed (ask again), <0 stop this frame
        int prepare(PlayLayer* pl);
        void afterSteps(PlayLayer* pl);
        // Start of every full physics tick (inside processCommands, before GD's commands)
        void onTickStart(PlayLayer* pl);
        void onDeath(PlayLayer* pl);
        void onLevelEnd(PlayLayer* pl);

        double budgetMs() const { return m_budgetMs; }
        std::string progressText() const;
        ResultSet const& liveResults() const { return m_set; }

        // after the reset that follows a finished/cancelled count
        void applySavedStats(PlayLayer* pl);

    private:
        struct Target {
            size_t idx = 0;
            uint32_t T = 0;
            float frac = 0.f;
            double P = 0;
            int64_t limitL = 0, limitR = 0;
            int64_t limitLFree = 0; // left limit without the checkpoint clamp
            uint32_t B = 1;
            bool p2 = false;
            bool release = false; // a release in a mode where holding matters (ship, wave, swing, robot)
            int relIdx = -1;      // press shifted together with this release (modes where holding doesn't matter)
            double hold = 0.0;    // its hold length
            uint32_t nextDecision = 0; // the player's next input that counts: the test runs until then (0 = run end)
        };

        struct Job {
            enum class Stage { Verify, ScanL, ScanR, EdgeL, EdgeR, Done } stage = Stage::Verify;
            int64_t scan = 0;
            bool has = false;
            int64_t low = 0, high = 0;
            bool hasFailL = false, hasFailR = false;
            int64_t failL = 0, failR = 0;
            bool clampL = false, clampR = false;
            double lo = 0, hi = 0;
            int iter = 0;
            bool edgesDone = false;
            double edgeL = 0, edgeR = 0;
            bool desync = false;
            bool fullReplay = false;  // simulated from the start of the level
            bool retryVerify = false;
            // player paths for the trajectory projections
            std::vector<cocos2d::CCPoint> pathMain, pathEarly, pathLate, pathEarlyFail, pathLateFail;
            void addSurvivor(int64_t t) {
                if (!has) { low = high = t; has = true; }
                else { low = std::min(low, t); high = std::max(high, t); }
            }
        };

        Snapshot takeSnapshot(PlayLayer* pl);
        void restore(PlayLayer* pl, Snapshot const& s);
        void resetFromStart(PlayLayer* pl);
        uint64_t hashAt(uint32_t tick) const;
        void settleAnticheatSpike(PlayLayer* pl);
        PathSample sample(PlayLayer* pl) const;
        bool matches(PathSample const& a, PathSample const& b) const;
        float pathX(double time, bool p2) const;
        size_t firstInputAfter(uint32_t tick) const;
        void injectDue(PlayLayer* pl, uint32_t tick);
        void applyInput(PlayLayer* pl, Input const& in);

        void finishCapture(PlayLayer* pl);
        void onCaptureDeath(PlayLayer* pl);
        void beginRepair(PlayLayer* pl);
        // Ignore Desyncs: count the jumps before `tick` instead of stopping
        bool endAtDesync(PlayLayer* pl, uint32_t tick);
        void startRepairLeg(PlayLayer* pl);

        void beginJob(PlayLayer* pl);
        void startLeg(PlayLayer* pl, double time, bool strict);
        void jobAdvance(PlayLayer* pl, bool ok);
        void finalizeTarget();
        void nextTarget(PlayLayer* pl);
        void finish(PlayLayer* pl);
        void teardown(PlayLayer* pl);

        void saveStats(PlayLayer* pl);
        void mute();
        void unmute();

        Mode m_mode = Mode::Idle;
        Recording m_rec;
        std::vector<Input> m_inputs;
        std::string m_key;

        // capture
        std::vector<PathSample> m_path;
        std::vector<uint64_t> m_hashPath; // moving-object fingerprint at the end of each tick
        bool m_worldReliable = true;
        int m_fullReplays = 0;
        uint32_t m_limit = 0;
        uint32_t m_captureEnd = 0;
        Snapshot m_roll;
        int m_rollIdx = -1;

        // repair
        int m_repairIdx = -1;
        uint32_t m_repairDeath = 0;
        uint32_t m_desyncAt = 0;      // Ignore Desyncs: where the run desynced (0 = it didn't)
        bool m_ignoreDesyncs = false;
        struct RepairCand {
            int idx = -1;     // input to move (the first one, for a group)
            int hist = -1;    // snapshot (in m_rollHist) to replay from
            double time = 0;  // one click: where to move it
            int count = 1;    // more than 1: inputs idx .. idx+count-1 move together...
            double delta = 0; // ...by this many ticks
            double cost = 0;  // how big a change it is (Smallest Change First)
        };
        std::vector<RepairCand> m_repairCands;
        std::deque<std::pair<int, Snapshot>> m_rollHist; // (input index, snapshot taken right before it)
        size_t m_histKeep = 1;
        bool m_fixDesyncs = false;
        bool m_fixOnly = false;
        bool m_exactRepair = false;            // test fixes with replays from the start (exact, slower)
        std::vector<uint32_t> m_fixedDeaths;   // where fixes were made (a repeat there = the fix didn't hold)
        void beginRepairWith(PlayLayer* pl, bool exact);
        void restartCapture(PlayLayer* pl);
        std::function<void()> m_then;
        void saveFixedRun();
        size_t m_repairPos = 0;
        int m_repairs = 0;

        // Fix Desyncs search (its settings)
        struct FixConfig {
            bool unlimited = false;
            int attempts = 4;
            bool smallestFirst = true;
            int subSteps = 16;
            int shiftTicks = 4;
            int back = 6;
            int next = 2;
            bool groups = true;
            int groupSize = 4;
            bool tails = true;
            uint32_t checkTicks = 240;
            int checkInputs = 2;
            bool quick = true;
            bool partial = true;
            bool undoBad = true;
            bool stopWhenFixed = true;
        };
        static constexpr int kMaxFixRounds = 10;
        FixConfig m_fix;
        int m_fixRound = 0;          // Unlimited Fix Retries: every round searches wider
        uint32_t m_fixSpot = 0;      // the death the current search is about
        bool m_fixSpotSet = false;
        std::set<std::tuple<bool, int, int, int64_t>> m_fixTested; // (exact, idx, count, time or shift) already tried here
        bool m_hasPartial = false;   // the exact test that got furthest past the death
        RepairCand m_partial;
        uint32_t m_partialReach = 0;
        std::vector<std::pair<size_t, Input>> m_groupBackup; // clicks a group test moved (put back after it)
        struct AppliedFix {
            std::vector<std::pair<size_t, Input>> before, after;
            RepairCand cand;
            uint32_t death = 0;
        };
        std::optional<AppliedFix> m_lastFix;
        uint32_t m_repairQuiet = 0;  // nothing can differ before this tick in a repair test
        uint32_t m_clearTick = 0;    // a test that lives to here got past the death (Stop When Fixed)

        // import check
        struct CalVariant {
            double offset = 0; // every click moved by this many ticks
            int seed = 0;      // 0 as imported, 1 the macro's own seed, 2 locked, 3 the game's own randomness
        };
        bool m_calVerifying = false; // playing the best one through a second time
        int m_verifyPasses = 0;      // after fixing: extra play-throughs to make sure the fixes hold
        int m_verifyRepairs = 0;
        bool m_unrepeatable = false; // it needed new fixes on a later play-through
        void applyCalSeed(int seed);
        bool m_importCheck = false;
        bool m_calibrating = false;
        ImportCheck m_cal;
        std::vector<Input> m_calBase; // the clicks as imported
        std::vector<CalVariant> m_calQueue;
        size_t m_calPos = 0;
        int m_calStage = 0;
        bool m_calHasBest = false;
        CalVariant m_calBest;
        uint32_t m_calBestReach = 0;
        bool m_calBestThrough = false;
        std::string m_calNote;
        void beginCalibration(PlayLayer* pl);
        void startCalVariant(PlayLayer* pl);
        void endCalVariant(PlayLayer* pl, uint32_t reach, bool through);
        void finishCalibration(PlayLayer* pl);
        bool shiftedInputs(double offset, std::vector<Input>& out) const;
        void endCheck(PlayLayer* pl, std::string const& msg, bool ok);
        void loadFixConfig();
        static std::tuple<int, int, int64_t> candKey(RepairCand const& c);
        bool keyTested(RepairCand const& c, bool exact) const;
        void markTested(RepairCand const& c, bool exact);
        void applyCand(RepairCand const& c, std::vector<std::pair<size_t, Input>>& before,
            std::vector<std::pair<size_t, Input>>& after);
        void revertGroup();
        bool undoFix(AppliedFix const& fix);
        void acceptFix(PlayLayer* pl, RepairCand const& c, bool applied, bool alive);
        void buildRepairCands(bool exact);
        void repairRoundFailed(PlayLayer* pl);
        int fixesHere() const;
        bool quickTestsOk() const;
        std::string desyncMessage(uint32_t tick) const;
        void giveUpAt(PlayLayer* pl, uint32_t tick, std::string const& why);

        // analysis
        std::vector<Target> m_targets;
        size_t m_cur = 0;
        Snapshot m_snap;
        Job m_job;
        ResultSet m_set;

        // current leg
        double m_legTime = 0;
        bool m_legStrict = false;
        uint32_t m_legFrom = 0; // the tick the test run starts from
        uint32_t m_legEnd = 0;
        uint32_t m_convFrom = 0;
        int m_conv = 0;
        bool m_legDone = false;
        bool m_legOk = false;
        std::vector<cocos2d::CCPoint> m_legPath; // the tested player's path in this test run

        // input stream
        size_t m_cursor = 0;
        int m_ovIdx = -1;
        Input m_ov;
        int m_ovRelIdx = -1; // the click's release, moved with its press (same hold length)
        Input m_ovRel;

        // events
        bool m_died = false;
        uint32_t m_deathTick = 0;
        bool m_ended = false;
        uint32_t m_endTick = 0;

        // settings for this run
        int m_iterations = 6;
        uint32_t m_horizon = 180;   // a shifted run that lives this long counts as surviving (0 = run it out)
        int m_convNeed = 2;         // ticks in a row back on the recorded path to count as converged
        bool m_countReleases = true;
        bool m_everyInput = false; // Count Every Input: nothing is skipped
        int m_maxShift = 12;
        int m_cbfMaxWindow = 2;
        Rewind m_rewind = Rewind::Auto;
        double m_budgetMs = 16.0;
        std::string m_preset;

        SavedStats m_stats;
        bool m_muted = false;
    };
}
