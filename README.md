<img src="Logo/logo.svg" width="96" alt="Right Half-Plane logo: a vertical axis with a pink half circle to its right, and two poles cut out of it">

# Right Half-Plane plugins

Audio plugins for macOS on Apple Silicon and for Windows, built with [JUCE](https://juce.com).

## Damper

Finds harsh, ringing frequencies and turns down only those, only while they happen. Bands on the graph set where it works harder and where it holds back.

<img src="Screenshots/damper.png" width="800" alt="Damper: a spectrum with the cuts in pink above it, and a row of knobs starting with Depth">

## Clutch

Draw one curve to bend time and another to shape volume, looping in step with the song. Makes stutters, reverses, half-speed drops, scratches and gates. Holds eight patterns, and you can automate which one plays.

<img src="Screenshots/clutch.png" width="800" alt="Clutch: a time curve and a volume curve drawn over the waveform, with a row of knobs below">

## Bellows

Pulls a sound in and out of focus, like a camera lens. Out of focus it melts into a soft wash without changing its tone or loudness. Blur a whole song and snap it sharp on the drop, or blur single tracks and bring them back with a second copy on the master.

<img src="Screenshots/bellows.png" width="620" alt="Bellows: points of light swelling into soft discs inside a big round Focus control, with four knobs beside it">

## Telemetry

Shows a track's loudness, true peak, key and BPM without touching the sound. Key and tempo follow the music in real time.

<img src="Screenshots/telemetry-loudness.png" width="395" alt="Telemetry's Loudness tab: a round waveform display with the LUFS reading in the middle"> <img src="Screenshots/telemetry-key.png" width="395" alt="Telemetry's Key and BPM tab: a ring of the twelve notes with the key in the middle and the tempo below">

## Installing on Windows

You need 64-bit Windows 10 or later and a DAW that takes VST3 plugins.

1. Download `RHP-Plugins-Windows` from [Releases](https://github.com/roccoagain/rhp-plugins/releases) and run it.
2. The installer isn't signed, so Windows may say it protected your PC. Choose **More info**, then **Run anyway**.
3. Restart your DAW and look under Right Half-Plane. If a plugin doesn't show up, rescan plugins in your DAW's settings.

To update, run the newer installer. To uninstall, use Windows' list of installed apps.

## Installing on a Mac

You need a Mac with Apple Silicon on macOS 15 or later, and a DAW that takes Audio Units or VST3 plugins.

1. Download `RHP-Plugins-macOS` from [Releases](https://github.com/roccoagain/rhp-plugins/releases) and open it.
2. The installer isn't signed, so macOS blocks it the first time. Go to **System Settings > Privacy & Security**, scroll down and choose **Open Anyway**.
3. Restart your DAW and look under Right Half-Plane. If a plugin doesn't show up, rescan plugins in your DAW's settings.

They install for your user only, each as an Audio Unit in `~/Library/Audio/Plug-Ins/Components` and a VST3 in `~/Library/Audio/Plug-Ins/VST3`. To update, run the newer installer. To uninstall a plugin, delete its file from both folders.

## Building on a Mac

This is for working on the plugins, or for getting changes before they are released.

You need the same Mac, with [Xcode](https://developer.apple.com/xcode/) and [Homebrew](https://brew.sh).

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

This installs only the Audio Units. They go in the same folder as the installer puts them, and replace what is there. Restart your DAW afterwards.

## License

[GNU AGPL v3](LICENSE). JUCE and the bundled Geist Mono font have their own licenses.
