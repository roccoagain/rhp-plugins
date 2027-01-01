#pragma once
#include "Engine.h"
#include "Presets.h"

class DiopterProcessor : public rhp::PresetProcessor {
public:
    DiopterProcessor();
    ~DiopterProcessor() override;
    void prepareToPlay(double, int) override;
    void reset() override { engine.reset(); }
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    juce::AudioProcessorEditor *createEditor() override;
    double getTailLengthSeconds() const override { return diopter::Scatter::most + 0.1; }

    const diopter::Engine::View &view() const { return engine.view; }

private:
    // Knows whether a control is held by hand. A host playing automation never says so.
    struct Held : juce::AudioProcessorParameter::Listener {
        std::atomic<bool> now{false};
        void parameterValueChanged(int, float) override {}
        void parameterGestureChanged(int, bool starting) override { now = starting; }
    };
    diopter::Engine engine;
    Held focusHeld, depthHeld;
    std::atomic<float> *pFocus, *pDepth, *pGlide, *pLows, *pMix, *pBypass;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DiopterProcessor)
};
