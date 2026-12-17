#pragma once

// Macro writers with no game dependencies (so they can be tested on their own).

#include <cstdint>
#include <string>
#include <vector>

namespace fpc {

    // An input as the macro file has it: its own frame numbers at its own TPS
    struct RawInput {
        double frame = 0.0; // 0 = first frame
        int button = 1;      // 1 jump, 2 left, 3 right
        bool p2 = false;
        bool down = true;
    };

    struct MacroMeta {
        double fps = 240.0;
        uint32_t levelId = 0;
        std::string levelName;
        std::string botName = "Frame Perfect Counter";
        int botVersion = 1;
        double gameVersion = 2.2091;
    };

    // Silicate SLC3 (.slc)
    std::vector<uint8_t> writeSlc3(std::vector<RawInput> const& raw, double fps);
    // GDR 1 as JSON (.gdr.json) and as MessagePack (.gdr): the same object
    std::string writeGdrJson(std::vector<RawInput> const& raw, MacroMeta const& meta);
    std::vector<uint8_t> writeGdrMsgpack(std::vector<RawInput> const& raw, MacroMeta const& meta);
}
