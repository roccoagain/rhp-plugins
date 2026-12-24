#pragma once
#include "Dsp.h"
#include "Presets.h"

class FlintProcessor : public rhp::PresetProcessor {
public:
    FlintProcessor();
    void prepareToPlay(double, int) override;
    void reset() override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    juce::AudioProcessorEditor *createEditor() override;

    // Monitoring only, so it is not a parameter: never automated, never saved, off when the window closes.
    std::atomic<bool> listen{false};

    // Written by the audio thread, collected by the editor. Gains hold the largest value since the last read.
    std::atomic<float> attackDb{0}, sustainDb{0};
    std::atomic<bool> clipped{false}, externalConnected{false};

    // 12 ms of peaks, left and right, for the editor's live view. One writer (audio), one reader (the editor); dropped
    // when nobody reads.
    struct Slice {
        float in[2]{}, out[2]{}, attack = 0, sustain = 0;
    };
    static constexpr double sliceTime = 0.012;
    template <typename F> int readSlices(F &&use) {
        const auto r = sliceFifo.read(sliceFifo.getNumReady());
        r.forEach([&](int i) { use(slices[(size_t)i]); });
        return r.blockSize1 + r.blockSize2;
    }

private:
    static constexpr int sliceCount = 256;
    juce::AbstractFifo sliceFifo{sliceCount};
    std::array<Slice, sliceCount> slices{};
    Slice slice;
    int sliceFill = 0, sliceLength = 576;
    flint::Shaper shaper;
    flint::BandFilter filter[2];
    juce::SmoothedValue<float> attack, sustain, mix, engaged; // engaged: 0 = bypassed
    std::atomic<float> *pAttack, *pSustain, *pMix, *pClip, *pExternal, *pGain, *pEmphasis, *pBypass;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FlintProcessor)
};
