# Telemetry
Shows the loudness, key and BPM of the track. Sound passes through untouched, and there are no settings. Two tabs: Loudness, and Key & BPM. Restart is only on the first, and only clears loudness.

- `Source/Meter.h` measures loudness, on the audio thread.
- Loudness also restarts when the host goes from stopped to playing within the first beat of the song. Resuming further in and looping keep the reading. The rule is `startedFromTop()` in `Source/PluginProcessor.cpp`.
- `Source/Analyser.h` finds the key and tempo (it came from Key Detector). The audio thread only calls `push()`; a background thread calls `work()`. Offline renders and tests call `work()` inside `processBlock`, so results repeat exactly.
- The bars beside the BPM are the hits the tempo is worked out from (`Analyser::hit`), over the last two seconds. They move outwards from the number.
- After changing the analyser, run `./run_tests.sh`, then check real music:
  - `TelemetryTests measure song.wav ...` prints BPM, key and certainty after 10, 20, 40 and 80 s and at the end.
  - `TelemetryTests score list.txt [2/5]` compares files with known answers. A line of the list is `key|bpm|path`, key 0-11 for C to B major, 12-23 for minor.
- Key and tempo are moving averages (`keyMemory`, `beatMemory`), so they follow the music without Restart. Shorter follows a change sooner but flickers more. `TelemetryTests follow list.txt [2/5] [seconds]` prints the readings every second, with the next file cutting in after each one, to measure both.
- Keep the low limit at 28 Hz. At 50 Hz, 808s were heard only as their overtones and the key came out a fifth too high.
