#pragma once

#include "Shared.hpp"

namespace fpc {

    // NaN-style replay: plays a recorded or imported run like a bot showcase, with the
    // frame window HUD, click rings, trajectories, hitborders and sounds on top.
    // Runs in safe mode (test mode), so nothing from it gets saved to your progress.
    class Playback {
    public:
        static Playback& get();

        bool active() const { return m_active; }
        bool pending() const { return m_pending; }
        bool resetting() const { return m_resetting; }
        bool finished() const { return m_finished; } // reached the end of the level
        bool died() const { return m_died; }

        // Called from the menu (paused): the replay starts on the next unpaused frame
        bool start(PlayLayer* pl, Recording const& rec, std::string& error);
        void beginIfPending(PlayLayer* pl);
        // why: notification text, empty for none. restart: reset the level afterwards
        void stop(PlayLayer* pl, std::string const& why, bool restart);

        void onTickStart(PlayLayer* pl);
        void onDeath(PlayLayer* pl);
        void onLevelReset(PlayLayer* pl);
        void onLevelComplete(PlayLayer* pl);
        void onQuit(PlayLayer* pl);

        std::string statusText() const;

    private:
        void saveStats(PlayLayer* pl);
        void restoreStats(PlayLayer* pl);

        std::vector<Input> m_inputs;
        bool m_seedLocked = false; // the run was recorded with the locked random seed
        uint64_t m_seed = 0x5EED5EEDull;
        bool m_seedFree = false;
        bool m_corrections = true; // Physics Corrections
        int m_corrected = 0;
        size_t m_cursor = 0;
        uint32_t m_lastInputTick = 0;
        bool m_active = false;
        bool m_pending = false;
        bool m_resetting = false;
        bool m_finished = false;
        bool m_died = false;
        uint32_t m_deathTick = 0;

        bool m_savedTestMode = false;
        bool m_statsSaved = false;
        geode::SeedValueRSV m_attempts, m_jumps, m_clicks, m_attemptTime;
        int m_sessionAttempts = 0;
    };
}
