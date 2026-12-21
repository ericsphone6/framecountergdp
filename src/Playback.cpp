#include "Playback.hpp"

#include <Geode/ui/Notification.hpp>

#include <algorithm>
#include <string>
#include <vector>

namespace fpc {

    Playback& Playback::get() {
        static Playback s_playback;
        return s_playback;
    }

    bool Playback::start(PlayLayer* pl, Recording const& rec, std::string& error) {
        if (!pl) {
            error = "Not in a level.";
            return false;
        }
        if (!rec.valid()) {
            error = "No run to replay for this level yet. Play an attempt or import a macro first.";
            return false;
        }
        if (pl->m_isPracticeMode) {
            pl->togglePracticeMode(false); // replays run in normal mode (safe mode keeps it from counting)
        }
        m_inputs = rec.inputs;
        m_seedLocked = rec.seedLocked;
        m_seed = rec.seed;
        m_seedFree = rec.seedFree;
        m_corrections = settingBool("physics-corrections");
        m_corrected = 0;
        std::stable_sort(m_inputs.begin(), m_inputs.end(), [](Input const& a, Input const& b) {
            return a.tick < b.tick;
        });
        m_lastInputTick = m_inputs.empty() ? 0 : m_inputs.back().tick;
        m_pending = true;
        return true;
    }

    void Playback::saveStats(PlayLayer* pl) {
        if (pl->m_level) {
            m_attempts = pl->m_level->m_attempts;
            m_jumps = pl->m_level->m_jumps;
            m_clicks = pl->m_level->m_clicks;
            m_attemptTime = pl->m_level->m_attemptTime;
        }
        m_sessionAttempts = pl->m_attempts;
        m_savedTestMode = pl->m_isTestMode;
        m_statsSaved = true;
    }

    void Playback::restoreStats(PlayLayer* pl) {
        if (!m_statsSaved || !pl) return;
        if (pl->m_level) {
            pl->m_level->m_attempts = m_attempts;
            pl->m_level->m_jumps = m_jumps;
            pl->m_level->m_clicks = m_clicks;
            pl->m_level->m_attemptTime = m_attemptTime;
        }
        pl->m_attempts = m_sessionAttempts;
        pl->m_isTestMode = m_savedTestMode;
        m_statsSaved = false;
    }

    void Playback::beginIfPending(PlayLayer* pl) {
        if (!m_pending || !pl) return;
        m_pending = false;

        auto& G = g();
        this->saveStats(pl);
        G.playbackActive = true;
        G.attemptActive = false; // the recorder stays off during replays
        m_active = true;
        m_finished = false;
        m_died = false;
        m_deathTick = 0;

        m_resetting = true;
        G.split = {};
        G.forceSeedLock = m_seedLocked; // same randomness as when it was recorded
        G.seedValue = m_seed;
        G.seedFree = m_seedFree;
        pl->m_checkpointArray->removeAllObjects();
        pl->resetLevel(); // from the start (or the start pos the run was recorded from)
        m_resetting = false;
        G.tick = 0;
        m_cursor = 0;
        G.markersDirty = true;

        // safe mode: a bot run must never count as your progress
        pl->m_isTestMode = true;
        log::info("Replay started: {} inputs", m_inputs.size());
    }

    void Playback::stop(PlayLayer* pl, std::string const& why, bool restart) {
        if (!m_active && !m_pending) return;
        bool wasActive = m_active;
        m_active = false;
        m_pending = false;
        auto& G = g();
        G.playbackActive = false;
        G.split = {};
        G.forceSeedLock = false;
        G.seedValue = 0x5EED5EEDull;
        G.seedFree = false;
        if (m_corrected > 0) log::info("Physics corrections applied at {} clicks", m_corrected);
        if (wasActive) {
            this->restoreStats(pl);
            if (restart) G.pendingReset = true;
        }
        if (!why.empty()) Notification::create("Frame Perfect Counter: " + why, NotificationIcon::Info)->show();
        log::info("Replay stopped{}{}", why.empty() ? "" : ": ", why);
    }

    void Playback::onTickStart(PlayLayer* pl) {
        if (!m_active || m_finished) return;
        uint32_t tick = g().tick;
        size_t n = m_inputs.size();
        while (m_cursor < n && m_inputs[m_cursor].tick < tick) m_cursor++;
        while (m_cursor < n && m_inputs[m_cursor].tick == tick) {
            auto const& in = m_inputs[m_cursor];
            if (m_corrections && in.hasPhys && correctPlayer(pl, in)) m_corrected++;
            if (in.frac <= 1e-6f) injectButton(pl, in);
            else g().split.pending.push_back(in);
            m_cursor++;
        }
    }

    void Playback::onDeath(PlayLayer*) {
        if (!m_active || m_died) return;
        m_died = true;
        m_deathTick = g().tick;
    }

    void Playback::onLevelReset(PlayLayer* pl) {
        if (!m_active || m_resetting) return;
        // GD reset the level by itself: the replay died, or it was restarted
        if (m_died) {
            this->stop(pl, fmt::format("the replay died at tick {}. It doesn't match this level (or a physics mod "
                "is on). Try Fix Macro in the counter menu (or turn on Fix Desyncs).", m_deathTick), false);
        } else {
            this->stop(pl, m_finished ? "" : "replay stopped", false);
        }
    }

    void Playback::onLevelComplete(PlayLayer*) {
        if (!m_active) return;
        m_finished = true; // keep safe mode on until the level resets or closes
    }

    void Playback::onQuit(PlayLayer* pl) {
        if (m_active) this->stop(pl, "", false);
        m_pending = false;
    }

    std::string Playback::statusText() const {
        if (m_pending) return "Replay starting...";
        if (!m_active) return "";
        if (m_finished) return "Replay finished";
        return fmt::format("Replaying: input {}/{}", std::min(m_cursor, m_inputs.size()), m_inputs.size());
    }
}
