#pragma once

#include "MacroWriters.hpp"
#include "Shared.hpp"

#include <functional>
#include <span>

namespace fpc {

    struct ImportedMacro {
        Recording rec;
        std::vector<RawInput> raw; // for converting to other formats without losing precision
        double rawFps = 240.0;
        std::string format;
        std::string bot;
        double fps = 240.0;
        size_t inputs = 0;
        uint32_t levelId = 0;  // the level the macro says it was recorded on (0 = unknown)
        std::string levelName;
        // how it was recorded (GDR): replaying under the same conditions prevents desyncs
        bool hasSeed = false;
        uint64_t seed = 0;     // random seed set at the start of the attempt
        int gameVersion = 0;   // 22074 = 2.2074 (0 = unknown)
        bool hasLdm = false;
        bool ldm = false;      // recorded in Low Detail Mode
        bool hasPlatformer = false;
        bool platformer = false;
        bool physics = false;  // GDR2 "Phys" data: the player's position at every click
    };

    // Things that make this macro likely to desync here (another level, physics bypass,
    // an older GD, Low Detail Mode, platformer mismatch, mods that change physics or clicks)
    std::vector<std::string> macroWarnings(PlayLayer* pl, ImportedMacro const& m);

    // ---- import check (Check Imported Macros) ----
    // the level's run is a macro that was imported but not played through yet
    bool importCheckPending(std::string const& key, Recording const& rec);
    // plays it through from the start (calibrating it, then fixing it if needed); `then` runs if it plays through
    bool startImportCheck(PlayLayer* pl, std::function<void()> then, std::string& error);

    // GDR 2 (.gdr2), GDR 1 JSON (.gdr / .gdr.json), GDR 1 binary (msgpack) and Silicate (.slc)
    geode::Result<ImportedMacro, std::string> importMacro(std::span<uint8_t const> data);

    // ---- for the format readers ----
    // frame (0 = first) at `fps` -> the tick (and sub-tick) the counter replays it on
    Input toInput(double frame, double fps, int button, bool player2, bool down);
    void finishRecording(ImportedMacro& m);
    geode::Result<ImportedMacro, std::string> importSlc(std::span<uint8_t const> data); // SlcImport.cpp

    geode::Result<ImportedMacro, std::string> importMacroFile(std::string const& pathUtf8);

    // ---- converter (Convert.cpp) ----
    enum class MacroFormat { Gdr2, GdrBinary, GdrJson, Slc };
    char const* formatName(MacroFormat f);
    char const* formatExtension(MacroFormat f); // with the dot
    geode::Result<std::vector<uint8_t>, std::string> exportMacro(ImportedMacro const& m, MacroFormat f);
    // this level's saved run as a macro (240 TPS)
    ImportedMacro macroFromRun(Recording const& rec, PlayLayer* pl);
    // Popup: pick a macro (or this level's run) and save it in another format.
    // Works anywhere, also outside levels (from the mod settings).
    void openConverter();

    // Makes an imported macro this level's run, with a notification
    // (explicitImport: picked by the player, so warnings show as a popup; else a notification)
    void useMacro(PlayLayer* pl, ImportedMacro const& m, std::string const& fileName, std::string const& prefix = "Imported",
        bool explicitImport = true);

    // Opens the system file picker; the picked macro becomes this level's run
    void pickAndImportMacro(geode::Function<void()> onDone);
}
