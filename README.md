# Right Half-Plane plugins

Audio plugins for macOS on Apple Silicon, built with [JUCE](https://juce.com).

## Damper

Finds harsh, ringing frequencies and turns down only those, only while they happen. Bands on the graph set where it works harder and where it holds back.

<img src="Screenshots/damper.png" width="800" alt="Damper: a spectrum with the cuts in pink above it, and a row of knobs starting with Depth">

## Clutch

Draw one curve to bend time and another to shape volume, looping in step with the song. Makes stutters, reverses, half-speed drops, scratches and gates.

<img src="Screenshots/clutch.png" width="800" alt="Clutch: a time curve and a volume curve drawn over the waveform, with a row of knobs below">

## Flint

A transient shaper: Attack sharpens or softens each hit, and Sustain raises or tightens what follows. It can react to only the lows, mids or highs, or to a sidechain.

<img src="Screenshots/flint.png" width="800" alt="Flint: the waveform with the added attack in pink, above large Attack and Sustain knobs">

## Telemetry

Shows a track's loudness, true peak, key and BPM without touching the sound. Key and tempo follow the music in real time.

<img src="Screenshots/telemetry-loudness.png" width="395" alt="Telemetry's Loudness tab: a round waveform display with the LUFS reading in the middle"> <img src="Screenshots/telemetry-key.png" width="395" alt="Telemetry's Key and BPM tab: a ring of the twelve notes with the key in the middle and the tempo below">
