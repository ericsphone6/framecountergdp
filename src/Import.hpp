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
    };

    // GDR 2 (.gdr2), GDR 1 JSON (.gdr / .gdr.json) and GDR 1 binary (msgpack)
    geode::Result<ImportedMacro, std::string> importMacro(std::span<uint8_t const> data);

    // Opens the system file picker; the picked macro becomes this level's run
    void pickAndImportMacro(geode::Function<void()> onDone);
}
