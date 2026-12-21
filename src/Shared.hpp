#pragma once

// Frame Perfect Counter by solargd
// An auto frame-window counter in the style of Antic's Counter: it records your run,
// replays it in the real game engine, and moves every jump earlier and later (in whole
// ticks and in sub-tick CBF steps) until the run stops surviving.

#include <Geode/Geode.hpp>

// This mod is written against GD 2.2091 (Geode 6). A build for any other GD version
// would load the wrong game addresses, so stop here with a clear message instead.
#if GEODE_COMP_GD_VERSION != 22091
#error "Frame Perfect Counter targets GD 2.2091: set \"geode\": \"6.1.0\" and every \"gd\" entry to \"2.2091\" in mod.json"
#endif

#include <cstdint>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace fpc {

    // One handleButton call, timed by physics step.
    // tick: the step it lands on (1 = first step of the attempt)
    // frac: 0 = at the start of that step, (0, 1) = inside the step (Click Between Frames)
    struct Input {
        uint32_t tick = 0;
        float frac = 0.f;
        bool down = true;
        int button = 1; // 1 = jump, 2 = left, 3 = right
        bool p1 = true; // isPlayer1 argument of handleButton
        // where the player was when this click happened (macros with GDR2 physics data):
        // replays put the player back here, so they can't drift off (Physics Corrections)
        bool hasPhys = false;
        float physX = 0.f, physY = 0.f, physRot = 0.f;
        double physVX = 0.0, physVY = 0.0;

        double time() const { return static_cast<double>(tick) + frac; }
    };

    struct Recording {
        std::vector<Input> inputs;
        uint32_t endTick = 0;   // death tick, or the tick the end animation started
        bool completed = false; // reached the end of the level
        bool seedLocked = false; // recorded with the locked random seed: replay it with the same seed
        uint64_t seed = 0x5EED5EEDull; // the seed it's locked to (a macro's own seed, or the counter's)
        bool seedFree = false; // keep the game's own randomness, even with Fix Desyncs on
        bool valid() const { return !inputs.empty() && endTick > 0; }
    };

    // The measured window of one jump press.
    struct Result {
        uint32_t tick = 0;
        float frac = 0.f;
        bool p2 = false;
        int window = 0;      // tick-aligned positions that survive (frames at 240 TPS)
        int earlier = 0;     // surviving ticks before the recorded one
        int later = 0;       // surviving ticks after it
        bool clampL = false; // left side hit a limit (previous release / max shift)
        bool clampR = false; // right side hit a limit (its own release / max shift)
        bool cbf = false;    // sub-tick edges were measured
        float cbfWidth = 0.f; // continuous window in frames (1.0 = one 240 TPS tick)
        bool desync = false;  // the unshifted replay didn't match the recording here
        float x = 0.f, y = 0.f;   // where the click happened (object-layer space)
        float xL = 0.f, xR = 0.f; // band edges

        bool measured() const { return !desync; }
        // Only one 240 TPS tick works (0 = only works with CBF)
        bool isFramePerfect() const { return !desync && window <= 1 && !clampL && !clampR; }
        // Still tighter than one tick even with Click Between Frames
        bool isCbfFramePerfect() const { return !desync && cbf && cbfWidth < 1.f; }
    };

    // Paths the player takes when a jump is moved to the edges of its window
    // (shown as trajectory projections): earliest/latest click that survives, and the
    // first click too early / too late (those end where the player dies).
    struct ResultPaths {
        std::vector<cocos2d::CCPoint> early, late, earlyFail, lateFail;
        bool empty() const { return early.empty() && late.empty() && earlyFail.empty() && lateFail.empty(); }
    };

    struct ResultSet {
        std::vector<Result> results;
        std::vector<ResultPaths> paths; // same order as results (may be empty)
        uint32_t captureEnd = 0;
        bool completed = false;
        std::string preset;

        int framePerfects() const;
        int cbfFramePerfects() const;
        int measured() const;
    };

    // Pending sub-tick input, executed inside PlayerObject::update the way CBF does it.
    struct SplitState {
        std::vector<Input> pending;
        bool mid = false;     // inside our own split (pass straight through)
        bool p2Done = false;  // player 2 was already stepped this tick
        bool rot1 = false, rot2 = false;
        float rotDt1 = 0.f, rotDt2 = 0.f;
        cocos2d::CCPoint start1, start2;
    };

    struct Globals {
        uint32_t tick = 0;            // full physics steps since the attempt started
        bool inProcessCommands = false;
        bool halfTick = false;
        bool inStep = false;          // between processCommands and the end-of-step rotation
        bool injecting = false;       // handleButton call made by the counter
        bool restoring = false;       // our own checkpoint restore is running resetLevel
        bool pendingReset = false;    // reset the level on the next unpaused frame
        bool playbackActive = false;  // a NaN-style replay is playing
        bool forceSeedLock = false;   // the run being recorded / replayed / checked uses the locked seed
        uint64_t seedValue = 0x5EED5EEDull; // ...this seed
        bool seedFree = false;        // the run uses the game's own randomness (overrides the lock)
        SplitState split;

        // moving objects: a running fingerprint of everything that moves or changes the
        // level (group spawns/toggles, move triggers, orbs, touch/event/item triggers)
        uint64_t worldHash = 0;
        bool worldMuted = false; // GD's own reset/restore work isn't part of the run

        // recorder
        Recording attempt;
        bool attemptActive = false;
        bool attemptEnded = false;

        // results shown for the current level
        ResultSet shown;
        bool markersDirty = true;
    };

    Globals& g();

    // ---- settings ----
    bool settingBool(char const* key);
    int64_t settingInt(char const* key);
    std::string settingString(char const* key);
    double settingFloat(char const* key);

    // ---- storage (Geode saved values, per level) ----
    std::string levelKey(PlayLayer* pl);
    bool loadRecording(std::string const& key, Recording& out);
    void saveRecording(std::string const& key, Recording const& rec);
    bool loadResults(std::string const& key, ResultSet& out);
    void saveResults(std::string const& key, ResultSet const& set);
    void loadTrajectories(std::string const& key, ResultSet& set);
    void saveTrajectories(std::string const& key, ResultSet const& set);

    // ---- display helpers (shared by the HUD, markers and click rings) ----
    // HUD bands, top to bottom as the HUD shows them. Both lists are edited in the mod
    // settings as text: comma separated, each band a range ("9-12", "4", or "13+" for
    // 13 and up), then optionally "=Label" and a "#RRGGBB" color, e.g.
    //   9-12 #7A76FA, 7-8 #6EC3F5, 5-6 #82E687, 4 #F5F5F5, 3 #F5F06E, 2 #F5B441, 0-1=1 #F55F4B
    // Frame bands hold whole frames (both ends included); CBF bands hold sub-frame widths
    // (lo <= width < hi). Windows that fit no frame band aren't counted (tier -1).
    struct Band {
        double lo = 0.0;
        double hi = 0.0;
        std::string label;
        cocos2d::ccColor3B color{255, 255, 255}; // HUD row
        cocos2d::ccColor3B ring{255, 255, 255};  // rings and ring numbers (a stronger version)
    };
    std::vector<Band> parseBands(std::string const& text, bool cbf);
    char const* defaultBandText(bool cbf);
    void openBandEditor(bool cbf); // BandEditor.cpp
    std::vector<Band> const& frameBands();
    std::vector<Band> const& cbfBands();
    void bandsChanged();     // a band setting was edited: parse again
    int bandsVersion();      // goes up every time the bands are parsed again
    int tierCount();
    int maxCountedWindow();  // the widest window any frame band holds
    int windowTier(Result const& r);
    int cbfBandOf(Result const& r);
    std::string tierName(int tier);
    cocos2d::ccColor3B tierTextColor(int tier);  // HUD row color
    cocos2d::ccColor3B tierRingColor(int tier);  // ring + ring number color
    cocos2d::ccColor4F windowColor(Result const& r);
    std::string windowLabel(Result const& r); // detailed: "2f+ 1.35"
    // Number next to a ring: the window in frames, "+" = at least that many (another
    // input or the shift limit stopped the search), "~" = the click landed between frames
    std::string ringLabel(Result const& r);
    // How tight one counted click was: 4 / window in frames, so a 4-frame (~60 Hz)
    // window = 1.00, a 2-frame = 2.00, a 1-frame = 4.00, an 8-frame = 0.50.
    // withCbf: use the measured sub-frame width where there is one.
    double clickPrecision(Result const& r, bool withCbf);
    // 0 = no sound, 1 = bell (tight window), 2 = ding (loose window)
    int windowSound(Result const& r);
    // Lower Ding for Tighter Windows: the ding's pitch (1 = normal), lower the closer the window is to 2 frames
    float dingPitch(Result const& r);

    // ---- Fix Desyncs: randomness ----
    // GD's random number state (random triggers, random spawns) and the level's seed.
    struct RngState {
        uint64_t fast = 0;
        uint64_t seed = 0;
        bool valid = false;
    };
    bool fixDesyncs(); // the Fix Desyncs setting
    // fingerprint of a run's inputs (to know a run was already checked for desyncs)
    std::string recordingHash(std::vector<Input> const& inputs);
    bool runChecked(std::string const& key, Recording const& rec);
    RngState captureRng(GJBaseGameLayer* layer);
    void applyRng(GJBaseGameLayer* layer, RngState const& s);
    // every attempt from the start gets the same randomness, so a replay plays out
    // exactly like the run it was recorded from (with Fix Desyncs on, while the macro
    // recorder records, and when replaying / checking a run that was recorded that way)
    bool seedLockOn();
    void lockRandomSeed(GJBaseGameLayer* layer);

    // ---- recorder ----
    // a handleButton call happening right now, as an input (tick + sub-tick)
    Input inputNow(bool down, int button, bool isPlayer1);
    void recorderBeginAttempt(PlayLayer* pl);
    void recorderInput(bool down, int button, bool isPlayer1);
    void recorderEndAttempt(PlayLayer* pl, bool completed);

    // ---- moving objects ----
    void worldEvent(GJBaseGameLayer* layer, uint32_t kind, int64_t a, int64_t b);

    // ---- helpers ----
    bool isMainLayer(GJBaseGameLayer* layer);
    void injectButton(PlayLayer* pl, Input const& in);
    // Physics Corrections: puts the click's player where the macro recorded it (if that's close
    // enough to be the same run). True if it moved the player.
    bool correctPlayer(PlayLayer* pl, Input const& in);
    void resetCollisionLog(PlayerObject* p);
    void markersRebuild(PlayLayer* pl);
    void overlayAttach(PlayLayer* pl);
    void overlayDetach();
}
