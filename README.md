<img src="Logo/logo.svg" width="96" alt="Right Half-Plane logo: a vertical axis with a pink half circle to its right, and two poles cut out of it">

# Right Half-Plane plugins

Audio plugins for macOS on Apple Silicon, built with [JUCE](https://juce.com).

## Damper

Finds harsh, ringing frequencies and turns down only those, only while they happen. Bands on the graph set where it works harder and where it holds back.

<img src="Screenshots/damper.png" width="800" alt="Damper: a spectrum with the cuts in pink above it, and a row of knobs starting with Depth">

## Clutch

Draw one curve to bend time and another to shape volume, looping in step with the song. Makes stutters, reverses, half-speed drops, scratches and gates. Holds eight patterns, and you can automate which one plays.

<img src="Screenshots/clutch.png" width="800" alt="Clutch: a time curve and a volume curve drawn over the waveform, with a row of knobs below">

## Telemetry

Shows a track's loudness, true peak, key and BPM without touching the sound. Key and tempo follow the music in real time.

<img src="Screenshots/telemetry-loudness.png" width="395" alt="Telemetry's Loudness tab: a round waveform display with the LUFS reading in the middle"> <img src="Screenshots/telemetry-key.png" width="395" alt="Telemetry's Key and BPM tab: a ring of the twelve notes with the key in the middle and the tempo below">

## Building and installing

You need a Mac with Apple Silicon on macOS 26 or later, [Xcode](https://developer.apple.com/xcode/) and [Homebrew](https://brew.sh).

Set up once. This also installs CMake and Ninja if they are missing:

```bash
git clone https://github.com/roccoagain/rhp-plugins.git ~/rhp-plugins && ~/rhp-plugins/rhp setup
```

If you already have the code, run `./rhp setup` in its folder instead.

Then, from any folder, get the latest version and install every plugin:

```bash
rhp update
```

To install only one, without updating, run its own script from the code's folder, such as `Damper/install.sh`. The first time, run `git submodule update --init` before it to get JUCE.

They install for your user only, as Audio Units in `~/Library/Audio/Plug-Ins/Components`. Restart your DAW and look under Right Half-Plane. If one doesn't show up, rescan plugins in your DAW's settings.

To uninstall a plugin, delete its file from that folder.

## License

[GNU AGPL v3](LICENSE). JUCE and the bundled Geist Mono font have their own licenses.
