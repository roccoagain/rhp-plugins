#pragma once
#include "Pattern.h"

class ClutchProcessor : public rhp::WithUndo<Pattern> {
public:
    ClutchProcessor();
    void prepareToPlay(double, int) override;
    void reset() override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    juce::AudioProcessorEditor *createEditor() override;
    double getTailLengthSeconds() const override {
        return clutch::Engine::historySeconds();
    } // a curve can play old sound after the input ends

    const clutch::Engine::View &view() const { return engine.view; }

    // The pattern that plays. Change it from the message thread only.
    Pattern pattern() const;
    void setPattern(const Pattern &); // call checkpoint() first if undo should take it back
    std::atomic<int> revision{0};     // goes up whenever the pattern changes

    static juce::File presetDir();
    bool savePreset(const juce::File &);
    bool loadPreset(const juce::File &);

protected:
    Pattern document() const override { return pattern(); }
    void setDocument(const Pattern &p) override { setPattern(p); }
    void saveMore(juce::ValueTree &) override;
    void loadMore(juce::ValueTree &, int version) override;

private:
    bool store(const Pattern &);

    clutch::Engine engine;
    mutable juce::CriticalSection lock; // guards current, never taken by the audio thread
    Pattern current;
    juce::SpinLock mailLock; // hands the compiled pattern to the audio thread
    clutch::CompiledPattern mail;
    std::atomic<bool> waiting{false};
    std::atomic<float> *pTime, *pVolume, *pTimeFade, *pVolumeFade, *pAmount, *pLows, *pMix, *pNudge, *pBypass;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ClutchProcessor)
};
