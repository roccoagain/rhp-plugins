# Key Detector
Shows the key and BPM of the track. Sound passes through untouched, and there are no settings.

- `Source/Analyser.h` does all the listening. The audio thread only calls `push()`; a background thread calls `work()`. Offline renders and tests call `work()` inside `processBlock`, so results repeat exactly.
- After changing it, run `./run_tests.sh`, then check real music:
  - `KeyDetectorTests measure song.wav ...` prints BPM, key and certainty after 10, 20, 40 and 80 s and at the end.
  - `KeyDetectorTests score list.txt [2/5]` compares files with known answers. A line of the list is `key|bpm|path`, key 0-11 for C to B major, 12-23 for minor.
- The readings are moving averages (`keyMemory`, `beatMemory`), so there is no Restart button and no countdown. Shorter follows a change sooner but flickers more. `KeyDetectorTests follow list.txt [2/5] [seconds]` prints the readings every second, with the next file cutting in after each one, to measure both.
- Keep the low limit at 28 Hz. At 50 Hz, 808s were heard only as their overtones and the key came out a fifth too high.
