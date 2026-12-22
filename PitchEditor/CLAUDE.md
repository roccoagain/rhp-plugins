# Pitch Editor
Shows the notes of a sung line and lets you drag them (the same job as Melodyne's single-voice editing; own design and code).

- How it gets the sound: Capture records the track while the DAW plays, and from then on the plugin plays its own edited copy at that place in the song. Live 12 has no ARA (the interface that hands plugins the clips directly); Live 13 will. ARA would replace Capture, not the rest.
- `Source/Analysis.h`: pitch (YIN with the smoothest path), marks at every vibration of the voice, notes. `Source/Render.h`: sound from edited notes (PSOLA). `Source/Edit.h`: moving, splitting, quantising. All free of JUCE and offline.
- What must stay true: anything not edited is the recording, sample for sample. Notes never overlap or change order. Consonants are not stretched while there is vowel to stretch.
- Threads: the window changes `doc` between `edit()` and `changed()`; one worker analyses and renders; the audio thread only reads finished sound. An offline bounce waits for the worker.
- Recordings are saved in `~/Library/Application Support/Pitch Editor/Takes`, and the project stores only their names and the edits. Nothing deletes them, because another project or Undo may need them. Tests must set `folder` to somewhere in `build/tmp`.
- It needs one voice at a time. Chords are not separated.
- After changing the analysis or the sound, run `./run_tests.sh measure <vocal.wav> ...` on real takes: "untouched exact", no big jumps, median error under 0.1 st.
- `./snapshot.sh <vocal.wav>` pictures a real recording.
