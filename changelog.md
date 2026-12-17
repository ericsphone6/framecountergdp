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
