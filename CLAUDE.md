# Plugins

Audio plugins by Right Half-Plane, the user's company, built with JUCE. One folder each: `Clutch/` (time and volume curves), `Damper/` (resonance suppressor), `Telemetry/` (loudness, key and BPM). A plugin's own CLAUDE.md adds to this one.

- Everything shared is in `Common/`. Look there before writing a host, signal, meter, control or colour. If two plugins could use something, it belongs there.
- `JUCE/` is a submodule pinned to a release. Never edit it. After cloning, run `git submodule update --init`.
- On the Mac, plugins are AU and VST3, on Apple Silicon only. On Windows they are VST3. `./install.sh` installs only the AU.
- Shared code has to build on both. Put Apple-only calls behind `#ifdef __APPLE__` with a version for everything else, and test both on the Mac (`Common/Dsp/Fir.h`).

## Working on a plugin
Run these from the plugin's folder:

| Command | What it does |
| --- | --- |
| `./run_tests.sh [section] [args]` | Builds and runs all tests, or one section |
| `./snapshot.sh` | Pictures the window with audio playing, into `Previews/` |
| `./render.sh song.wav` | Plays a file through the plugin and measures what changed |
| `./install.sh` | Installs into the user's DAW. **Only when they approve** |

`Common/scripts/` has the same for every plugin at once: `test_all.sh`, `preview_all.sh` (into `Common/Previews/`), `install_all.sh`.

`rhp update` is the user's own command, from any folder: it switches the clone to `main`, pulls, and runs `install_all.sh`. `./rhp setup` links it once per Mac.

1. Before a big change, make sure the current state is committed.
2. After any change to sound or window, run the tests. After a change in `Common/`, run `test_all.sh`.
3. After a change to a window, look at the picture yourself, then show it to the user in the chat before committing or installing. Don't open it in Preview: that interrupts them. Don't ask them to check layout in a DAW.
4. Run `clang-format -i` on the C++ files you changed. Comments go on the line above, not after several statements.

**Judging sound:** you can't listen, so measure. Render the user's own files, read the numbers and look at the picture. Ask for mixes and references instead of tuning on made-up music.

**Saved projects must keep opening.** Never change a plugin's `CODE`, `MAKER`, state tag or parameter IDs, even when it is renamed. `Tests/Saved/` holds states written by real releases: if one fails, teach the plugin to read it, and never edit or replace the file. When a release saves something new, add its states with `./run_tests.sh save <version>`.

**Installing:** after changing a plugin's name, company or buses, raise `VERSION` in its `CMakeLists.txt` first, or macOS keeps showing the old details. Check with `auval -a`.

**Files:** pictures go in `Previews/`, renders in `Renders/`, scratch in `build/tmp/`, all inside the plugin's folder and ignored by git. `Screenshots/` is for the README and is committed: when a window changes, copy its new picture there. `Backup/` holds copies from before git: don't add to it.

**Windows:** nobody here has a Windows PC, so GitHub does it. `.github/workflows/windows.yml` builds, runs the tests, takes a picture of each window, makes the installer from `Installer/windows.iss`, installs it and checks the plugins in a host. Pictures and installer are under Artifacts on the run's page. A new plugin has to be added to both files.

**Mac installer:** `.github/workflows/macos.yml` does the same on a Mac, with `Installer/macos.sh`, and tries the installer on the oldest macOS the plugins support as well as the newest. It runs only for a release or when started by hand (`gh workflow run macos.yml`), because GitHub is often short of Macs: run `test_all.sh` on the Mac before merging, and start it by hand before tagging a release. That oldest version is `PLUGIN_MACOS` in `Common/PluginKit.cmake`: change it in the workflow, `rhp` and the README too. It installs for the current user, in the same place as `./install.sh`. It isn't signed by Apple, so people have to allow it in System Settings. A new plugin has to be added to both files.

**Releasing:** pushing a `v*` tag runs `release.yml`, which puts both installers on one draft release. The user publishes it.

## How the user likes a window
Settled with them in December 2026. Every plugin follows it. Copy `Damper/Source/PluginEditor.cpp` for a window with knobs and presets, Telemetry's for a display.

**No explaining**
- The window should be clear by itself: no hint lines, help line, section titles, preset descriptions or small extra readouts. The user has had to repeat this one: never add or reword such text, and take it out if you find it.
- Names on controls, values and graph scales stay. If a control is unclear, give it a fuller name ("Time smooth"), the same one the DAW shows.
- Messages appear only when something needs saying ("No sidechain connected"), briefly, in the empty part of the top strip. Anything that listens for a set time shows a countdown.

**Layout**
- No outlines or boxes around graphs, knobs or groups, and no divider lines. Things sit straight on the window, separated by space.
- Compact: the same margin on all sides, no empty strips, graphs only as tall as they need.
- Logo and title at the top left (`draw::title`), presets next to it, buttons for the whole plugin (Bypass) at the top right. Presets are chosen nowhere else.
- Knobs in one evenly spaced row along the bottom, related ones next to each other. If one or two matter most, they are bigger and come first (Depth in Damper). The rest are all the same size.
- Other buttons go beside what they act on, never under only some of the knobs. Restart in Telemetry sits under the reading it clears.
- Two separate jobs in one plugin go in tabs, not side by side.
- Rarely used controls can leave the window but stay as parameters, so songs and automation keep working (the tilts in Damper).

**Look**
- Dark grey background, not black. Pink accent. All corners rounded.
- Names and scales are grey, values are white and bigger. Numbers beside each other share a baseline.
- Pink is for what is switched on, being changed, or happening in the sound. The most important item is at full strength and the rest softer: in Clutch, the curve being edited is brighter than the other.
- Bars are thin. Bars and knob rings get brighter towards the value.
- A lit button can be both the name and the on/off switch (Time and Volume in Clutch). Its colour is enough: no extra bar or lamp.

**Plugin names:** one short, real word that hints at the job, preferably a mechanical part (Damper, Clutch), or a plain name for a utility. Search for other plugins with that name first.

## What is in `Common/`
This is only the map: the headers are short and commented, so read one before using it.

**`UI/`: the look.** One edit changes every plugin, so a plugin never contains its own colour, font name or shared line width.
- `Theme.h`: every colour (`col::`), size and line width (`theme::`). `col::ion` is the accent.
- `Look.h`: draws standard JUCE controls. `Look::text` is for words, `Look::figures` for numbers and titles. `draw::` has shapes for custom drawing, such as `segments` (bars), `node`, `glow`, `countdown`, `put` (text), `logo` and `title`.
- `Widgets.h`: `ui::Window` (scales from a design size: `add` children, override `layout()` and `draw()`, call `open()` last), `ui::Knob`, `ui::Switch`, `ui::Menu`, `ui::Choice`, `ui::PresetBar`. Give every control a `help (component, "text")`: it isn't shown, but screen readers use it.
- `ui::Shown` (in `Widgets.h`): tells whether anything on screen changed. Every timer that redraws asks it first, so a window with nothing happening costs nothing. When `paint` starts using something new, add it there too, or it will not show.
- `Dial.h`: the round loudness display.

**`Plugin/`: processors**, `namespace rhp`. Derive from the first one that is enough:
- `Basic`: saves nothing (Telemetry).
- `Processor`: parameters, plus `saveMore` / `loadMore` for anything else.
- `WithUndo<Document>`: undo over the parameters and one more thing, such as a drawn curve (Clutch).
- `PresetProcessor`: presets that are parameter values (Damper). `rhp::connect` in `PresetMenu.h` sets up the preset strip.

Controls make undo steps by themselves. In code, hold `const auto both = p.step();` while setting several parameters, and call `checkpoint()` before changing the document.

**`Dsp/`: for use inside plugins**, `namespace dsp`. `Metering.h` has loudness and true peak; `Notes.h` has notes, keys and scales, `Fast.h` has quick `exp` and `log` for long loops, `Fir.h` filters with an FIR. A plugin's own DSP goes in a namespace named after the plugin.

**`Kit/`: for tests**, `namespace kit`.
- `Kit.h`: `check` / `section` / `summary`, a `Host` that runs a processor with no DAW, test signals, measurements, and window tools (`snapshot`, `click`, `drag`, `countPixels`, `repaints`). `Host::set` takes the parameter's own units. To change the buses before the plugin starts, construct the host with `start = false`, then call `layout` and `prepare`.
- In window tests, compare colours with `like (col::ion)` and `onlyAccent (col::ion)`, not fixed values, so they survive a new theme.
- `Saved.h`: checks the states in `Tests/Saved/`.
- `Render.cpp`: the tool behind `./render.sh`. Run that with no arguments for every option. The most useful:
  - `./render.sh song.wav --preset "Hard Clip" --set mix=50`
  - `./render.sh sweep song.wav`: every preset, with a table.
  - `./render.sh compare mine.wav reference.wav`: for tuning towards a reference.
  - `./render.sh params` or `presets`: what can be set. `demo:music`, `demo:beat` and `demo:voice` work as inputs too.

**`PluginKit.cmake`**: `rhp_plugin(...)` is a plugin's whole build, tests and render tool included.

## Starting a new plugin
1. Copy `CMakeLists.txt` and the four scripts from the closest plugin, and change the names. Leave out `MAKER`, which only the older plugins need.
2. Pick a new `CODE`. Taken, including by plugins that are gone: Bktk, Blm1, Blst, Dplr, Dscn, Dtm1, Flt1, Kydt, Ptch, Tlmy.
3. Derive the processor from `Common/Plugin/` and the window from `ui::Window`.
4. In `Tests/Main.cpp`, include `Kit.h` and add the usual sections, plus a `snapshot` command that saves the window with audio playing. With presets, add `Tests/KitHooks.h` (Damper's is two includes; Clutch's shows how to do it by hand). Once anything is saved, add a `saved` section.
