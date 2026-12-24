# Damper
Called Balm until 0.1.1. The codes `Balm`/`Blm1` and the state name `BALM` stay, because saved projects need them.

Finds resonances that stick out and turns down only those, only while they happen (the same job as oeksound's soothe; own design and code).
- Keep everything in this folder: `Previews/`, `Renders/`, `build/tmp/`. Only an approved install goes elsewhere.
- `Source/Engine.h` is all the DSP. Each frame: spectrum -> band levels on a log grid -> how far each point rises above its two-octave surroundings -> cut in dB -> attack/release.
- Two ways to apply the same cuts: normal (overlap-add, linear phase, latency = one frame, 2048 at 48 kHz) and No latency (minimum-phase FIR).
- Band "sensitivity" scales Depth at that frequency. It never EQs the sound.
- Presets are in `Source/Presets.h`, named by the problem they fix or the technique. Anything a preset doesn't list goes back to its default, except Sidechain and No latency: a preset can switch those on while it is loaded, and the next one puts them back the way the user had them.
- `Source/Match.h` is Match volume: one press listens for four seconds of sound, before Mix and Wet trim, then sets Wet trim once. It never keeps moving the level, and it saves nothing new.
