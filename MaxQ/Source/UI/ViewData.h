#pragma once
#include "../Dsp.h"

// Everything the screens draw, refreshed once per frame from the engine's telemetry.
struct ViewData {
    ViewData();
    void update(dsp::Telemetry &, double rate,
                bool bassRing); // bassRing: also work out the Rumble ring, which only one screen shows

    // Before and after, in dB, on a log scale from 20 Hz to 20 kHz
    static constexpr int bins = 220;
    std::array<float, bins> in{}, out{};

    // Histories, one step per frame. hp is where the next step goes, so it is also the oldest.
    static constexpr int hist = 400;
    size_t at(int i) const { return (size_t)((hp + i) % hist); }                 // i steps after the oldest
    size_t ago(int i) const { return (size_t)((hp - 1 - i + 2 * hist) % hist); } // i steps before the newest
    std::array<float, hist> gr{}, lvlL{}, lvlR{}, rmsL{}, rmsR{}, low{}, clip{}, clipL{}, clipR{};
    std::array<std::array<float, 3>, hist> tint{}, clipTint{}; // bass, mids, highs at each step
    int hp = 0;

    // What each module is doing now, in dB per band
    std::array<float, 4> deq{}, impact{}, dyn{}, lim{};
    std::array<float, 16> stab{};
    std::array<float, 3> ott{};
    float rumble = 0;

    // One turn of the Rumble ring
    static constexpr int spokes = 360;
    std::array<float, spokes> car{}, body{};
    float zoom = 1;

    std::vector<juce::Point<float>> scope; // x left, y right
    float corr = 1, inPk[2]{}, outPk[2]{};

    static constexpr int window = 4096; // samples in each spectrum
private:
    void readSpectrum(const dsp::Telemetry &, int pos, double rate);
    void readModules(dsp::Telemetry &);
    void readLevels(dsp::Telemetry &, int pos);
    void readBassRing(const dsp::Telemetry &, int pos);
    juce::dsp::FFT fft{12};
    std::vector<float> win = std::vector<float>(window), fa = std::vector<float>(2 * window),
                       fb = std::vector<float>(2 * window);
    int ringPos = 0; // telemetry read so far
};
