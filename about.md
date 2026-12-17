# Frame Perfect Counter

An auto frame-window counter for Geometry Dash, in the style of Antic's Counter and NaN GD's frame perfect counts. No bot or macro needed: the mod records your own attempts.

## How it works
1. **Play the level** in normal mode. Every attempt is recorded tick by tick. The mod keeps your furthest attempt, or your newest completed run.
2. **Pause → FPC → Count** (or press the menu keybind, Alt+F / Option+F by default). The mod replays that run in the real game engine. For every jump it rewinds and moves just that jump earlier and later, one frame (240 TPS tick) at a time, until the run stops surviving. Then it narrows down the exact edges in sub-frame steps, the way Click Between Frames would see them.
3. **Play again** to see the results:
   - a band over every jump showing where you can click, colored by window size (red = 1 frame, orange = 2, yellow = 3, green = 4-5)
   - a label like `1f 0.62`: a 1-frame window that is 0.62 frames wide with CBF
   - a counter of frame perfects passed and total, plus a ding when you pass one

## What counts
- **Frame perfect:** only one 240 TPS frame works for that jump (`1f`). `CBF` means no whole frame works and the jump is only possible between frames.
- **CBF frame perfect:** the window is still under one frame wide even with Click Between Frames.
- A `+` means the count hit a limit (the jump's own release, the click before it, or Max Shift), so the real window is at least that big.

## Moving objects
Test runs happen in the real game, so move triggers, rotating hazards, spawned groups and everything else move exactly like they do when you play. The counter also fingerprints every trigger, spawn, toggle and pickup along the way:
- a shifted jump only counts as "back on track" once the player **and** every moving object match your run again
- if a checkpoint rewind doesn't bring the moving objects back exactly, that jump gets re-simulated from the start of the level (the **Moving Objects** setting: Auto / Checkpoints Only / Full Replay)

## Tips
- Turn off noclip, replay bots, speedhack, TPS / physics bypass and other physics mods while recording and counting.
- Practice mode runs aren't recorded.
- If the replay desyncs, the mod first tries to resync the click it broke on (this also recovers CBF timing). If that fails it stops and tells you where.
- Levels with random triggers can desync. Jumps that don't replay cleanly are skipped, not guessed.
- **Accuracy** and **Max Shift** in the mod settings trade speed for detail.
