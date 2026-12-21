# 1.18.0
- Lower Ding for Tighter Windows (on by default): the ding gets lower the closer a window is to 2 frames (8 semitones lower at 2 frames, normal pitch from 12 frames up; both adjustable). Renders get the same dings. (iOS keeps the normal ding)

# 1.17.0
- Imported macros have to play through twice the same way before the import check is happy. If one only plays through sometimes, its randomness gets locked so it's the same every time
- The import check also tries locked randomness and the game's own randomness (Fix Desyncs locks it, which some macros don't like), not just the macro's own seed
- After Fix Imported Macros fixes a macro, it plays it through once more from the start to make sure the fixes hold
- Physics Corrections: GDR2 macros that saved the player's position at every click (physics data) get the player put back exactly there during Replay and Render, so those replays can't drift off. Runs keep that data when saved

# 1.16.0
- Stop When Fixed (Fix Desyncs Search, on by default): as soon as a test gets the run clearly past the spot where it died (a quarter second further and past the next click), that desync counts as fixed and the fixer moves on. Before, a run that died again a bit later made it keep trying hundreds or thousands of other timings
- Fix Macro (and the checks before Replay / Render and after importing) carries on from the fix instead of replaying the whole run from the start again, when the fix was tested from the start

# 1.15.0
- Desyncs are prevented when macros are loaded (Check Imported Macros, on by default): an imported macro gets played through once from the start, fast and muted, before it's used. If it doesn't play through, the counter tries the macro's own random seed and the whole macro a tick or two (or half a tick) earlier / later, since bots disagree on which tick a click belongs to, and keeps whatever plays furthest
- Fix Imported Macros: if it still desyncs after that, it gets fixed like Fix Macro does
- Macros you pick are checked right away; macros found automatically are checked the first time you Count, Replay or Render
- Import Warnings: warns when a macro was recorded on another level, with physics bypass, on GD 2.1 or older, with Low Detail Mode set differently, for the wrong level type (platformer / classic), or when mods that change physics or clicks are loaded (Click Between Frames, Input Buffer, bot and hack menus)
- GDR macros keep their random seed, Low Detail Mode, platformer and game version info; runs remember which random seed they replay with

# 1.14.0
- Unlimited Fix Retries: Fix Desyncs / Fix Macro never give up on a desync. When the search finds nothing, it searches again twice as wide (bigger shifts, more clicks back, finer timings, bigger groups), round after round
- The fix search is customizable (new Fix Desyncs Search settings): search order, sub-tick precision (down to 1/64 tick), max tick shift, earlier / later clicks to try, group moves and their size, moving the rest of the run, check distance, check clicks, quick tests, fixes per spot
- More accurate fixes: Smallest Change First (your macro stays as close to what you played as possible), a fix has to hold for 1 second and through the next 2 clicks (was half a second), fixes that don't help get undone, and the fixer now also tries moving groups of clicks and the rest of the run (a macro that slipped by a tick)
- Keep Partial Fixes: when nothing fully works, keeps the change that gets the run furthest and fixes on from there
- Fix tests near the end of a level count reaching the end as a pass; exact tests skip ahead faster

# 1.13.0
- Count Every Input (Counting settings): nothing is skipped. Every press and release of every button (jump, left, right, both players) gets a window and a ring in every game mode, right up to the end of the run; inputs whose test replay doesn't match exactly are measured anyway; the counter gets an extra row for windows wider than your bands
- The counter's glow pulse really glows now: a soft halo plus faint copies of the number around it, added together. No more overlapping squares (GD draws "dots" as squares, so nothing round uses them anymore)
- Rings are drawn as one clean strip (no square bits inside or at the joints), the path and trajectory lines are solid so their joints don't show

# 1.12.0
- Counting fixed for quick clicks: a click whose release came right after the press could only be tested earlier, never later, so a 3-frame click came out as a 1 or 2. Now:
  - In cube, ball, UFO and spider (holding doesn't matter) the whole click moves, press and release together with the same hold length
  - In ship, wave, swing and robot (holding matters) releases get their own window and ring (Count Releases setting)
- A moved click now works if the player stays alive until their next input that counts (which can make up for it), or gets back onto the recorded run first. Before, Absolute ran every test to the end of the level, so any later death was blamed on the click
- The unshifted test from a rewind is now checked against the real replay for the whole test (not just up to the click); if the rewind drifts, that click is tested with replays from the start
- Path matching back to float-noise tolerance (0.01)

# 1.11.0
- Fix Macro, reworked:
  - Works in practice mode (it leaves practice by itself), so macros recorded in practice can be checked right away
  - Many more fixes tried: the click before the death up to 4 frames either way and at sub-frame timings, the next clicks a little earlier, and up to 6 clicks back
  - After every fix the run is replayed from the very start: a fix only stays if the whole run plays through
  - If quick tests (from rewinds) find nothing, or a fix doesn't hold, every test is replayed from the start instead (exact)
  - When it can't fix everything it keeps the fixes it made and says where it still desyncs
  - Fixes never put clicks out of order
- Macro recorder, more accurate:
  - Same randomness every attempt while recording (random triggers), and replays / checks use it too
  - Random state saved and restored with every practice checkpoint
  - After a respawn the macro holds exactly the buttons you're really holding
  - Check Recorded Macros (on by default): the saved macro is replayed and fixed right after Stop & Save, or when you restart after beating the level, and the file is written again
- Replay and Render leave practice mode by themselves

# 1.10.0
- Fix Desyncs (experimental, off by default, in Counting settings):
  - Same randomness every attempt from the start, and rewinds / practice checkpoints restore it, so random triggers play out the same
  - When a replay dies early, the clicks around the death are re-timed (sub-frame, up to 3 frames either way, up to 4 clicks back) until the run survives at least 0.5 s past it; the fixed run is saved
  - Replay and Render check (and fix) the run before playing it, once per run
- Fix Macro button in the counter menu: check a run for desyncs and fix it, without counting

# 1.9.0
- Macro Recorder: Record Macro in the counter menu records your play like a bot (REC shows in the corner). Practice mode works: checkpoints rewind the macro and save the player's full physics state, so it still plays back from the start. Beat the level (or Stop & Save) and it becomes the level's run and a macro file (GDR2 by default, Recorded Macro Format setting)
- More accurate counting:
  - New default Accuracy: Absolute. A shifted jump only counts as surviving if its run gets back onto the recorded run or reaches the end, with every later click played as recorded (before, staying alive 0.75 s was enough)
  - "Back on the recorded run" now also checks gravity, game mode, ground, size, speed and horizontal speed, at 0.001 precision, for 4 ticks in a row
  - CBF edges found to 1/4096 of a frame
  - Normal now waits 2.5 s and the player's next two clicks; Fast 0.5 s
- Macro Converter: convert any macro the counter reads (GDR2, GDR, GDR JSON, Silicate SLC2/SLC3) to GDR2, GDR, GDR JSON or Silicate (.slc). Also exports this level's recorded run. Open it from the counter menu (Convert Macro) or the mod settings, also outside levels
- Ignore Desyncs (Counting settings): if the replay desyncs, count every jump before the desync instead of stopping

# 1.8.0
- Silicate macros (.slc, both SLC2 and SLC3): import them, and they're found automatically in Silicate's folder. Silicate macros don't store the level, so auto-detect loads one named exactly like the level; Find Macros also lists ones with the level name in the file name
- Supports TPS changes partway through a macro, and macros that start with a restart

# 1.7.0
- Render editing (mod settings > Render Editing):
  - Video Ends: Cut at the End (default, no end animation or Level Complete), Show End Animation, or Show Level Complete
  - Extra Seconds at the End
  - Fade In / Fade Out (picture from/to black, sound from/to silence)
  - Intro Card in Video on/off

# 1.6.1
- Render: fix videos playing in slow motion. Frames now follow the game's physics clock (frame k = k/fps seconds into the level), and only the game's own scheduler captures frames

# 1.6.0
- Macro auto-detection: when a level without a saved run opens, the mod searches your bots' folders (every mod's save and config folder, so xdBot, Eclipse, GDMegaOverlay, Mega Hack, GDH and others, plus GD's replays/macros folders and this mod's macros folder) and loads the newest macro recorded on that level (matched by level ID, then level name)
- Find Macros: list every macro found for the open level and pick one
- Band Editor: edit the counter's rows one by one (color picker, label, from/to), reorder, add, delete, reset. Open it from the counter menu (Edit Bands) or the mod settings (Band Editor)
- Nothing marks a click before it happens anymore: trajectory projections are off by default, the ring only appears when you pass the click
- New settings: Auto-Detect Macros, Macro Folders

# 1.5.0
- Render: record a replay (intro card included) to an .mp4 with ffmpeg, on Windows and macOS. Every frame steps the game exactly 1/fps, so the video is smooth. The level's song and the bell/ding sounds are mixed in. Settings: resolution, frame rate, quality, audio, ffmpeg path.
- Editable HUD bands: set the counter's rows yourself (frame ranges, labels and colors), and the CBF bands too. Windows that fit no band aren't counted.
- Menu: Render, Stop Render, Renders Folder and Edit Bands buttons

# 1.4.0
- New look, matching frame window counter videos:
  - Counter rows per window tier (9-12, 7-8, 5-6, 4, 3, 2, 1 frames), each in its own color, counting up as you pass them
  - Glow pulse: a row's number flashes white with a soft glow every time one is passed
  - Click rings stay where each click happened, with the window number on their left ("+" = at least, "~" = between frames)
  - (x.xx) w/ CBF popup after tight clicks
  - Percent and raw precision in the bottom-left (with the CBF value at the end of the level)
  - Thin player path line
- Replay intro card: level name, (Precision is not Difficulty) and the run's raw precision
- Windows up to 12 frames are measured by default (Max Shift 12)
- New settings: Counter Size, Glow Pulse, CBF Popup, Percent and Raw Precision, Player Path, Intro Card, Intro Length
- Window bands are now off by default

# 1.3.0
- NaN-style replays: play your run or an imported macro with the HUD, click rings and trajectories (safe mode)
- Macro import: GDR (.gdr2, .gdr, .gdr.json) from xdBot, Eclipse, GDMegaOverlay, Mega Hack and other 2.2 bots
- Frame window HUD: color-coded rows for 1/2/3-frame windows or CBF bands, counted as you pass them
- Click markers: animated rings on the player at every tight jump
- Trajectory projections from the counter's test runs
- Hitborders (GD's accurate hitboxes) and Hide Decoration
- Bell sound on tight windows, ding on loose ones
- Every visual can be turned off in the settings

# 1.2.2
- Fix the macOS build (it linked against a volume function GD doesn't export on Mac)
- Fix builds when the source files are at the top of the repo instead of in src

# 1.2.1
- Keybind: the menu now opens even when the pause menu appears a frame late (or not at all)
- Keybind presses are written to the Geode log, to help find problems

# 1.2.0
- New customizable keybind to open the counter menu in a level (default Alt+F, Option+F on Mac). Press it again to close the menu.

# 1.1.1
- Fix the FPC pause menu button not showing (the hook now runs after Node IDs)

# 1.1.0
- Moving objects: test runs are compared against your run's triggers, spawns, toggles and pickups, not just the player
- Jumps whose moving objects don't rewind exactly are re-simulated from the level start (new Moving Objects setting)
- GD 2.2091 / Geode 6.1.0 only; the build now fails with a clear message if mod.json points at another version
- Project set up like Geode's official template: standard CMakeLists, workflow, .gitignore; iOS build added

# 1.0.0
- First release: attempt recorder, Antic-style auto counter (tick + CBF windows), window markers, counter, dings.
