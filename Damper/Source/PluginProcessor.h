#pragma once
#include "Engine.h"
#include "Presets.h"

class DamperProcessor : public rhp::PresetProcessor,
                        private juce::AudioProcessorValueTreeState::Listener,
                        private juce::AsyncUpdater {
public:
    DamperProcessor();
    ~DamperProcessor() override;
    void prepareToPlay(double, int) override;
    void reset() override { engine.reset(); }
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    juce::AudioProcessorEditor *createEditor() override;
    double getTailLengthSeconds() const override { return 0.1; }

    const damper::Engine::View &view() const { return engine.view; }
    damper::Match &match() { return engine.match; }
    damper::Bands bands() const;
    static juce::String bandId(int band, const char *what) { return "b" + juce::String(band + 1) + what; }
    std::atomic<bool> sidechainConnected{false};
    // Hosts can hand over a connected sidechain that nothing plays into, so this is worth telling the user.
    std::atomic<float> sidechainQuietFor{0}; // seconds of this track playing without it

private:
    void parameterChanged(const juce::String &, float) override;
    void handleAsyncUpdate() override;

    damper::Engine engine;
    struct BandPointers {
        std::atomic<float> *on, *type, *hz, *db, *q, *focus;
    };
    std::array<BandPointers, damper::maxBands> pBands{};
    std::atomic<float> *pDepth, *pDetail, *pMode, *pMaxCut, *pAttack, *pRelease, *pDetailTilt, *pSpeedTilt, *pLink,
        *pMs, *pExternal, *pMix, *pTrim, *pDelta, *pLive, *pBypass;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DamperProcessor)
};
