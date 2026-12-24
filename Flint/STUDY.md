# Study: Ableton Live 13's Transient Shaper

Done 2026-12-17, while Live 13 was in public beta. The device is Suite-only.

## What is confirmed

From Ableton's [beta release notes](https://www.ableton.com/en/release-notes/live-13-beta/), the device
screenshot in them, and the demo video on the [Live page](https://www.ableton.com/en/live/):

| Control | Behaviour |
|---|---|
| Attack, -100 to +100 % | Amplifies or attenuates the transient |
| Sustain, -100 to +100 % | Changes the level of everything after the transient |
| Clip + LED | Keeps the processed signal from exceeding 0 dBFS. On in every shot, including an untouched instance, so probably the default. Flint starts with it off |
| Dry/Wet | How much of the shaping reaches the output |
| Sidechain: External, Source, Gain, Listen | Another track can drive the shaping |
| Emphasis: Off / Low / Mid / High | The detector hears one band only ("Mid for snares or Low with kicks"). The audio itself is not filtered |
| Att and Sus meters | Gain applied right now, +/-24 dB |

The knob end points are inferred: the video shows 49 % and Attack Magazine mentions 100 %.

Beta 13.0b26 fixed two things worth getting right from the start: weak attenuation of *short* transients,
and Sustain causing a brief boost on the attack.

## What was measured

The meters in the demo video were traced frame by frame (4K, 30 fps, 12.4 px per dB, 13.0-19.4 s).

| Setting | Reading |
|---|---|
| Attack 49 % | Jumps to about +7.6 dB on a hit, decays roughly exponentially, time constant 0.10-0.12 s |
| Attack 14 % | Peaks near +2.7 dB, so about linear: roughly 16 dB at 100 % |
| Sustain -7.9 % | Returns to 0 at a hit, then eases to -3.1 dB, time constant about 0.15 s |
| Sustain +14 % | Same shape, up to +5.9 dB: about 40 dB per 100 % |
| Sustain, high | Flat-tops at exactly +24 dB |
| Input silent | Both meters drop to 0 |

Limits: this is one drum loop seen through a 30 fps meter that may have its own smoothing.

## What is not known

Ableton has not published the algorithm, the Emphasis frequencies, the latency or the Sidechain Gain range.
Flint is an independent design that matches the controls and the measured gain curves. It has not been
compared by ear or null-tested against the real device.

## The design that follows from it

The classic approach (SPL Transient Designer) compares two envelopes, which needs no threshold. Here:

    env   = peak follower on the detector signal: instant attack, 18 ms hold, 40 ms release
    slow  = follows env upward with a time constant T, and is never above env
    attack  dB = Attack  * 16 * (1 - slow/env)    T = 110 ms
    sustain dB = Sustain * 40 * (slow/env)        T = 150 ms, limited to +/-24 dB

For a sudden hit, `1 - slow/env` is exactly `exp(-t/T)`, the measured attack curve, and `slow/env` is the
measured sustain curve. Because only ratios are used, quiet and loud hits are treated the same.

- Instant attack means no latency, short transients are caught, and Sustain lets go as the hit arrives.
- The hold spans half a cycle down to about 28 Hz, so bass notes are not distorted.
- Shaping fades out between -70 and -90 dBFS, so Sustain does not lift the noise floor.
- With External on, gain is smoothed over 1.5 ms, since the steps no longer hide under a hit in the audio.
- Emphasis bands (my choice): Low below 150 Hz, Mid 200 Hz-2.5 kHz, High above 4 kHz, 24 dB/octave.
