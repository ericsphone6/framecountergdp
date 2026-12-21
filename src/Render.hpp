#pragma once

#include "Shared.hpp"

namespace fpc::render {

    // Video renderer. Records a replay (intro card included) to an .mp4 with the regular
    // ffmpeg program, on Windows and macOS. While rendering, every frame advances the game
    // by exactly 1/fps, is drawn into a texture and piped to ffmpeg, so the video is smooth
    // whatever your real frame rate is. Afterwards the level's song and the bell/ding sounds
    // are mixed in by a second ffmpeg pass.

    bool supported();
    bool active();   // capturing frames
    bool busy();     // capturing, or still encoding / mixing the audio

    // full path of the ffmpeg program, or empty if it can't be found
    std::string findFfmpeg();
    std::string missingFfmpegHelp();

    // Called right after a replay was started from the menu
    bool begin(PlayLayer* pl, std::string& error);
    // Stop capturing now and save what was recorded
    void stop(std::string const& why);

    float frameDelta();
    void afterSchedulerUpdate();
    // 1 = bell, 2 = ding: mixed into the video at the current frame
    void soundEvent(int kind, float pitch = 1.f); // pitch: 1 = normal (the ding gets lower for tighter windows)

    asp::fs::Path rendersDir();
    std::string statusText();
}
