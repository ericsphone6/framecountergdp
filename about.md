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

## What you see
- **Counter** (top-left): one row per window tier, 9-12 / 7-8 / 5-6 / 4 / 3 / 2 / 1 frames. The number glows every time one is passed.
- **Rings** on every counted click, in the tier's color, with the window in frames next to them. "+" = at least that many, "~" = the click was between frames.
- **(x.xx) w/ CBF** next to the counter after a click with a window of 3 frames or less: its measured sub-frame width.
- **Bottom-left**: percent and **raw precision** (4 / window for every counted click: 4 frames = 1.00, 2 frames = 2.00, 1 frame = 4.00). Precision is not difficulty.
- **Replay intro**: the level name, (Precision is not Difficulty) and the run's raw precision.

## Editing the bands
Counter menu > **Edit Bands**, or mod settings > **Band Editor**: change each row's color, label and range, reorder, add or remove rows.
Or as text in mod settings > **Frame Window Bands**: comma separated, top to bottom. Each band is a range (`9-12`, `4`, or `13+`), then optionally `=Label` and a `#RRGGBB` color:
`9-12 #7A76FA, 7-8 #6EC3F5, 5-6 #82E687, 4 #F5F5F5, 3 #F5F06E, 2 #F5B441, 0-1=1 #F55F4B`
Clear the text to get the default back. **CBF Bands** works the same way with sub-frame widths (`0.25-0.5`, `2+`).

## Rendering (Windows / macOS)
Needs the ffmpeg program. Windows: put **ffmpeg.exe** in this mod's config folder or next to GeometryDash.exe (or set **ffmpeg Path**). macOS: `brew install ffmpeg`. Then press **Render** in the counter menu. Videos are saved in the **Renders Folder**.

## Macros
**Record Macro** (counter menu) records your play like a bot, practice mode included. Beat the level and it's saved as the level's run and as a macro file in the mod's macros/recorded folder.
**Convert Macro** turns any supported macro into GDR2, GDR, GDR JSON or Silicate (.slc).
Macros recorded on the level you open are found automatically (Auto-Detect Macros). **Find Macros** in the counter menu lists them all. Supported: GDR2 (.gdr2), GDR (.gdr, .gdr.json) and Silicate (.slc). Drop macros in the mod's **macros** folder, or add your bot's folder in **Macro Folders**.

## Tips
- Turn off noclip, replay bots, speedhack, TPS / physics bypass and other physics mods while recording and counting.
- Practice mode runs aren't recorded.
- If the replay desyncs, the mod first tries to resync the click it broke on (this also recovers CBF timing). If that fails it stops and tells you where.
- Levels with random triggers can desync. Jumps that don't replay cleanly are skipped, not guessed.
- **Accuracy** and **Max Shift** in the mod settings trade speed for detail.
