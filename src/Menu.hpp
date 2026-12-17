#pragma once

#include "Shared.hpp"

namespace fpc {
    PauseLayer* findPauseLayer();
    FLAlertLayer* findCounterPopup();
    // Leave the pause menu (or just unpause if there's no pause menu)
    void resumeLevel();
    void openCounterMenu();
    // The "Open Counter Menu" keybind; true = handled (the key doesn't reach the game)
    bool onMenuKeybind();
}
