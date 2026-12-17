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

    // GDR 2 (.gdr2), GDR 1 JSON (.gdr / .gdr.json) and GDR 1 binary (msgpack)
    geode::Result<ImportedMacro, std::string> importMacro(std::span<uint8_t const> data);

    geode::Result<ImportedMacro, std::string> importMacroFile(std::string const& pathUtf8);

    // Makes an imported macro this level's run, with a notification
    void useMacro(PlayLayer* pl, ImportedMacro const& m, std::string const& fileName, std::string const& prefix = "Imported");

    // Opens the system file picker; the picked macro becomes this level's run
    void pickAndImportMacro(geode::Function<void()> onDone);
}
