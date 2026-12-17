# Frame Perfect Counter (solargd.frame-perfect-counter)

Geode mod for Geometry Dash 2.2091 (Geode 6.1.0): Windows, macOS (Intel + Apple Silicon), iOS and Android.

An Antic's-Counter-style auto frame-window counter. It records your attempts, replays the run in the real engine, moves every jump earlier and later until the run stops surviving, and measures the sub-frame (CBF) width of tight windows. Results show as bands and labels in the level, a counter, and dings.

See `about.md` for how to use it.

## Building with GitHub Actions
1. Make a new GitHub repo and push this folder to it (keep the `.github` folder).
2. The **Build Geode Mod** workflow (`.github/workflows/multi-platform.yml`, Geode's official one) runs on every push, or start it from the Actions tab. The GD and Geode versions come from `mod.json`; a build for any other GD version stops with a clear compile error.
3. Download the **Build Output** artifact. It contains `solargd.frame-perfect-counter.geode`.
4. In GD: Geode → settings (bottom left) → Install From File → pick the `.geode` file, then restart.

## How the counter works (src/Analyzer.cpp)
- **Ticks.** Each full physics step (`GJBaseGameLayer::processCommands` with `dt > 0` and not a half tick) is one tick. Inputs are recorded per tick from `handleButton`. Inputs that arrive mid-step (CBF) get a sub-tick time.
- **Capture.** The run is replayed from the start with the recorded inputs and the player's path is stored tick by tick. A checkpoint sits before every input. If the replay dies early, the newest input is retried at other sub-tick times (resync).
- **Rewinding.** `PlayLayer::createCheckpoint()` plus extra player fields. A restore puts the checkpoint in `m_checkpointArray`, calls `resetLevel()`, then writes the player fields back and hands GD its anticheat spike.
- **Each jump.** Verify the unshifted replay matches the capture tick for tick. Then scan whole ticks left and right until a shifted run dies. A shifted run counts as surviving once it is back on the recorded path for 2 ticks, or it lasts the whole look-ahead. Windows of 1-2 ticks get both edges binary-searched with split steps (the same split CBF does).
- **Moving objects.** Hooks on group spawns/toggles, move triggers, touch/event/item triggers and pickups keep a running fingerprint of the level. The capture stores it per tick; a test run only re-converges when the player path and the fingerprint both match, and the unshifted verify must match both. If a checkpoint rewind fails that check, the jump is redone with full replays from the level start (setting `rewind-mode`). If even a full replay can't reproduce the fingerprint, the level isn't tick-exact there and the counter falls back to the player path only.
- **Safety.** Deaths are swallowed (noclip) only while counting. Music and SFX are muted, stats are blocked, and level attempts/jumps/clicks are put back afterwards.

## Notes
- Results and recordings live in the mod's saved values (`rec-<level>` and `res-<level>`).
- Bots, noclip, speedhack and TPS bypass mods change the physics and will break counts.
