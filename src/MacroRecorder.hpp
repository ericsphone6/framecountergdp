#pragma once

#include "Shared.hpp"

// Macro recorder: records your play like a bot does. Start it from the counter menu;
// practice mode works (checkpoints rewind the macro, and the player's full physics state
// is saved with every checkpoint so the macro still plays back from the start). When you
// finish the level (or press Stop & Save) the macro becomes this level's run and is
// saved as a file in the format from the settings.
namespace fpc::macrorec {
    bool active();
    void start(PlayLayer* pl);
    void stop(PlayLayer* pl, bool save, std::string const& why = "");

    void onInput(bool down, int button, bool isPlayer1);
    void onCheckpointStored(PlayLayer* pl, CheckpointObject* cp);
    void onCheckpointLoaded(PlayLayer* pl, CheckpointObject* cp);
    void afterReset(PlayLayer* pl); // after resetLevel: a restart or a checkpoint respawn
    void onComplete(PlayLayer* pl);
    void onQuit(PlayLayer* pl);

    // After saving, the macro is checked for desyncs (and fixed) by replaying it:
    // right away after Stop & Save, or when you restart after beating the level.
    bool checkPending(PlayLayer* pl);
    void startCheck(PlayLayer* pl);
    void onLevelRestart(PlayLayer* pl);
    // a check of this level's run finished: write the (fixed) macro file again
    void onRunChecked(std::string const& key, int fixes);

    size_t inputCount();
    std::string statusText();
}
