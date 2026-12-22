# Plugins

Audio plugins built with JUCE (`JUCE/`, shared by all of them), each in its own folder: `Balm/`, `DeadTime/`, `Descant/`, `Flint/`, `KeyDetector/`, `PitchEditor/`, `Telemetry/`.
This folder is one git repo. JUCE is a submodule pinned to a release: after cloning, run `git submodule update --init`, and don't edit it.
Each plugin may have its own CLAUDE.md with more rules. AU on Apple Silicon is enough unless a plugin says otherwise.

## Shared tools: `Common/`
Use these instead of writing new hosts, signals, meters or picture code inside a plugin. If something is missing and another plugin could use it, add it to `Common/Kit/Kit.h`, not to one plugin's tests.

- `Common/Kit/Kit.h`: header-only, `namespace kit`. Tests do `#include "Kit.h"`.
  - Reporting: `check (ok, "what")`, `section ("Name")`, `return summary();` at the end of main. `Share::parse ("2/5")` splits a slow section across processes.
  - Host with no DAW: `Host<MyProcessor> r;` then `r.set ("id", value)` in the parameter's own units, `r.run (buf, block)` in place, `r.process (buf, block)` for a copy (block <= 0: random sizes). `r.head` is a playhead with tempo, position (beats and samples), play/stop and time signature, and it moves forward while playing. To change the bus layout or parameters before prepareToPlay, construct with `start = false`, then call `layout (r.p, stereo, sidechain)` and `r.prepare()`.
  - Signals: `tone`, `sweep`, `noise`, `impulse`, `silence`, `make (rate, sec, ch, f(t, c))`, `voice (notes, noteSec)` (a made-up singer: MIDI notes on an "ah", with optional consonants and vibrato), `hits (t)` (decaying drum hits), `beat (sec, bpm)` (kick, snare, hats, chord), `music (rate, sec, gain)` (fuller mix for mastering).
  - Measurements: `levelAt` / `amplitudeAt` (one frequency), `pitchAt` (which MIDI note is sounding), `gainAt`, `peakDb`, `rmsDb`, `truePeakDb`, `loudness` (BS.1770 LUFS: integrated, short-term and momentary max), `spectrum` + `bandDb`, `stereo` (correlation, side vs mid), `errDb` (null test with latency), `difference`, `biggestStep` (clicks), `distortionDb`, `delaySamples`, `cpuPercent`, `ms`.
  - Windows: `snapshot (editor)`, `savePng`, `pump (sec)` (lets timers run), `countPixels` / `allPixels` (colour checks), `mouse` / `click` / `drag` / `hover`, `find<ui::PresetBar> (editor)` (reach a control by type).
  - Files: `readAudio` (WAV, AIFF, FLAC), `writeWav` (24-bit, or 32 for float).
- `Common/PluginKit.cmake`: `include(../Common/PluginKit.cmake)` then `plugin_ui(MyPlugin)` and `plugin_kit(MyPlugin)` after `juce_add_plugin`. It adds `MyPluginTests` (from `Tests/Main.cpp`) and `MyPluginRender`.
- `Common/scripts/`: `install.sh`, `run_tests.sh`, `snapshot.sh`, `render.sh`. Each plugin has one-line wrappers with the same names, so run those from the plugin folder. For every plugin at once: `test_all.sh`, `preview_all.sh`, `install_all.sh`.
- `Common/Kit/Render.cpp`: the render tool. Through a plugin's `./render.sh`:
  - `./render.sh song.wav --preset "Hard Clip" --set mix=50`: plays the file through the plugin. It writes `Renders/<song> - <settings>.wav` and a PNG (spectrum and waveform, grey before, cyan after), and prints loudness, true peak, PLR, crest, stereo and per-band balance before and after. Latency is compensated.
  - `./render.sh sweep song.wav`: the same for every preset, with `Summary.txt`.
  - `./render.sh compare mine.wav reference.wav`: the same report and picture for two existing files.
  - `./render.sh params` / `presets`: what you can set. Inputs can also be `demo:music`, `demo:beat`, `demo:sweep`, `demo:noise` or `demo:voice`.
  - Presets need `Tests/KitHooks.h` in the plugin, defining `kit::hooks::presets()` and `kit::hooks::loadPreset (proc, name)`. See `DeadTime/Tests/KitHooks.h`.

## Shared look: `Common/UI/`
Every plugin draws itself with this, so one edit changes them all. Don't copy it into a plugin, and don't write colours, font names or shared line widths in a plugin: use `col::`, `theme::` and `Look::`.

- `Theme.h`: everything to tweak: colours (`col::ion` is the accent), text sizes, corner style (`square`, `round`, `cut`), panel and button shading, the glow, line widths, knob ticks, sliders. Fonts are in `Fonts/`.
- `Look.h`: draws standard JUCE knobs, sliders, buttons and menus. `Look::text (size, bold)` for words, `Look::figures (size)` for numbers and titles. `draw::` has `panel` (holds a group), `key` (raised: something to press, lit when on), `well` (sunken: holds a value), `node` (a numbered square to drag), `box` (the bare shape), `glow`, `segments`, `countdown`, `put`.
- `Dial.h`: the round loudness display (`draw::levelDial`), its ticks and rings, and bass/mid/high waveform colours (`bandColour`, `fillWave`). Used by Telemetry.
- `Widgets.h`: ready-made parts. `ui::Window` (design-size window that scales: put children in with `add`, override `layout()` and `draw()`, call `open()` last), `ui::Knob` (kinds: normal, main, quiet; can show part of a range or flip it, and run code around a drag), `ui::Switch`, `ui::Menu`, `ui::Choice` (a choice as buttons), `ui::Control` (picks one of those to suit the parameter), `ui::PresetBar` (`addButton` for extras), and `help (component, "text")` with `helpUnderMouse()` for the help line. `Balm/Source/PluginEditor.cpp` is the example to copy.
- In CMake: `plugin_ui(MyPlugin)` just before `plugin_kit(MyPlugin)`.
- After a change here: `Common/scripts/preview_all.sh` rebuilds every plugin and pictures them all in `Common/Previews/`. To get it into the DAW, `Common/scripts/install_all.sh` (only when the user approves).
- If something should look different in one plugin only, draw it in that plugin. If two plugins want it, move it here.
- In window tests, check colours with `like (col::ion)` and `onlyAccent (col::ion)`, not fixed values, so they survive a new theme.

## Shared meters: `Common/Dsp/Metering.h`
Header-only, `namespace dsp`, for use inside plugins: `Loudness` (BS.1770 momentary, short-term, integrated), `TruePeak` (8x), `BandPeaks` (bass, mids, highs, to colour waveforms). `plugin_ui` puts it on the include path: `#include <Metering.h>`.

## Shared notes and keys: `Common/Dsp/Notes.h`
`namespace dsp`, free of JUCE: `hzOf`, `noteOf`, key names, `scales`, `inScale`, and `findKey` (from how long each note was sung). Used by Descant and Pitch Editor.

## How to work here
- You can't listen. To judge sound, render the user's own files (or demo signals), then read the numbers and look at the PNG. When tuning toward a reference, use `compare`. Ask the user for mixes and references rather than guessing from made-up music.
- To see the UI, use `./snapshot.sh`, which shows the window with audio playing, then look at the PNG. Don't ask the user to open a DAW to check layout.
- Tests: `./run_tests.sh` runs everything (slow sections run side by side); `./run_tests.sh <section> [args]` runs one. Run them after every change to DSP or UI, and keep them passing. After a change in `Common/`, run `Common/scripts/test_all.sh`, which tests every plugin (about a minute once built).
- Before changing a plugin a lot, make sure its current state is committed. `Backup/` folders are old copies from before git: ignored by it, and not added to any more.
- Format C++ with `clang-format -i` on the files you changed. The root `.clang-format` (LLVM, 4 spaces, 120 columns) covers everything except `JUCE/`. Put comments above a line of code, not after several statements on one line.
- `./install.sh` copies the plugin into `~/Library/Audio/Plug-Ins`. Only run it when the user approves. After changing a plugin's name, company or buses, raise `VERSION` in its `CMakeLists.txt` first: macOS keeps showing the old details until the version changes. Check with `auval -a`.
- Keep output inside the plugin folder: `Previews/` for UI pictures, `Renders/` for render output, `build/tmp/` for scratch. Git ignores all of these.

## Starting a new plugin
1. Copy `CMakeLists.txt` from the closest existing plugin and change the names and codes. Every plugin is by Right Half-Plane, the user's company: `COMPANY_NAME "Right Half-Plane"`, `BUNDLE_ID com.righthalfplane.<name>`, `PLUGIN_MANUFACTURER_CODE Rhpl`, and a new `PLUGIN_CODE` (taken: Bktk, Blst, Dplr, Dscn, Tlmy, Kydt, Ptch). Balm, Dead Time and Flint keep their older manufacturer codes, because saved projects find them by those. Keep the `plugin_ui(...)` and `plugin_kit(...)` lines. Build the window from `ui::Window` and the other parts in `Common/UI/Widgets.h`.
2. Copy the four wrapper scripts (`install.sh`, `run_tests.sh`, `snapshot.sh`, `render.sh`) and change the folder's target name in each.
3. In `Tests/Main.cpp`, start with `#include "PluginProcessor.h"`, `#include "Kit.h"`, `using namespace kit;`, a `Host<YourProcessor>`, and a `snapshot` command that saves the window with audio playing. Add `Tests/KitHooks.h` once there are presets.
