#pragma once

#include "Shared.hpp"

#include <span>

namespace fpc {

    struct ImportedMacro {
        Recording rec;
        std::string format;
        std::string bot;
        double fps = 240.0;
        size_t inputs = 0;
        uint32_t levelId = 0;  // the level the macro says it was recorded on (0 = unknown)
        std::string levelName;
    };

    // GDR 2 (.gdr2), GDR 1 JSON (.gdr / .gdr.json), GDR 1 binary (msgpack) and Silicate (.slc)
    geode::Result<ImportedMacro, std::string> importMacro(std::span<uint8_t const> data);

    // ---- for the format readers ----
    // frame (0 = first) at `fps` -> the tick (and sub-tick) the counter replays it on
    Input toInput(double frame, double fps, int button, bool player2, bool down);
    void finishRecording(ImportedMacro& m);
    geode::Result<ImportedMacro, std::string> importSlc(std::span<uint8_t const> data); // SlcImport.cpp

    geode::Result<ImportedMacro, std::string> importMacroFile(std::string const& pathUtf8);

    // Makes an imported macro this level's run, with a notification
    void useMacro(PlayLayer* pl, ImportedMacro const& m, std::string const& fileName, std::string const& prefix = "Imported");

    // Opens the system file picker; the picked macro becomes this level's run
    void pickAndImportMacro(geode::Function<void()> onDone);
}
