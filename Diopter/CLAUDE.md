# Diopter
Called Bellows, then Bokeh, while it was being made. No release had those names, so nothing uses them.

Blurs a sound the way a lens blurs a picture, and can undo it. Every frequency is moved up to 0.36 s earlier or later, each by its own fixed amount, and nothing else changes.
- `Source/Engine.h` is all the DSP. `Scatter` holds the amounts. **Never change them once a version is out:** every copy has to use the same ones, or a copy on the master can't undo the blur of one on a track, and old songs would sound different.
- Blur is 1 - Depth - Focus, from -1 to 1. Blurs add up along the way to the master, and 0 returns the input to the last bit. So a track with Depth 40 is sharp when the master's Focus is at 60. Keep lows has to be the same on both.
- The amounts come in opposite pairs so the phase never drifts far. With a drifting one, the level dips while Focus moves.
- The latency is long because the blur looks ahead. Settings wait just as long inside, so automation lands on the exact sample, and a sudden jump is heard as one (`findSnap`). Only while Focus or Depth is held by hand do they skip the wait.
- The big FFT is split into many small ones, spread evenly over each hop. `workUntil` does the part that is due.
- `Source/UI/Lens.*` is the Focus control. Each light is a small range of frequencies in the sound that comes out.
