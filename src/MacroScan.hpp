#pragma once

#include "Import.hpp"

#include <memory>

namespace fpc {

    // A macro found in a bot's folder that belongs to the open level
    struct FoundMacro {
        std::string path;     // UTF-8
        std::string file;     // file name
        std::string source;   // the bot or folder it came from
        int match = 0;        // 3 = same level ID, 2 = same level name, 1 = level name in the file name
        int64_t modified = 0; // newest first
        std::shared_ptr<ImportedMacro> macro;
    };

    struct MacroScan {
        std::vector<FoundMacro> found;
        size_t checked = 0; // macro files read
        size_t folders = 0; // folders searched
    };

    // Searches every mod's save and config folder (xdBot, Eclipse, GDMegaOverlay, Mega Hack,
    // GDH and other bots keep their macros there), GD's own replays/macros folders, this
    // mod's macros folder and the folders in the Macro Folders setting, on a background
    // thread. done() runs on the main thread.
    void findMacros(PlayLayer* pl, geode::Function<void(MacroScan)> done);

    // When a level without a saved run opens: load the newest macro recorded on it
    void autoDetectMacro(PlayLayer* pl);

    // Popup listing the macros found for the open level
    void openMacroFinder(geode::Function<void()> onUsed);

    // This mod's own folder for macros (created if needed)
    asp::fs::Path macrosFolder();
}
