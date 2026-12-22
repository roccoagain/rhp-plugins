# Descant
Sings up to eight harmonies with one voice (the same job as Waves Harmony or Antares Harmony Engine; own design and code).
- Keep everything in this folder: `Previews/`, `Renders/`, `build/tmp/`. Only an approved install goes elsewhere.
- `Source/Tracker.h` finds the sung note (YIN) and marks each vibration of the voice. `Source/Engine.h` replays those vibrations closer together or further apart (PSOLA), so the note changes and the vowel stays. Both are free of JUCE.
- Sound without a pitch (consonants, breath) is passed through unshifted at the Esses level.
- Latency is 30 ms, fixed. "Lead has no delay" reports 0 and lets the harmonies come 30 ms late.
- It needs one voice at a time. A full mix or a stack of voices cannot be followed.
- It is a music effect (`aumf`), so that hosts can send it MIDI. Never change that or the codes once projects use it.
- Presets (`Source/Presets.h`) never touch Key and Scale.
- After changing the tracker, run `./run_tests.sh track <vocal.wav>` on real takes: octave-size jumps should stay rare.
