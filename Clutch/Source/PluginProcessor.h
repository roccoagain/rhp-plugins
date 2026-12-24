#pragma once
#include "Pattern.h"

// What undo restores besides parameters.
struct ClutchDocument {
    Pattern pattern;
    rhp::Loans loans;
    bool operator==(const ClutchDocument &) const = default;
};

class ClutchProcessor : public rhp::WithUndo<ClutchDocument> {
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

    // Presets the user saves hold the knobs and switches too. Built-in ones and those from before 0.1.3 are only
    // curves, and leave the knobs the way the user had them.
    static juce::File presetDir();
    void loadPreset(const Pattern &);
    bool savePreset(const juce::File &);
    bool loadPreset(const juce::File &);
    bool edited() const; // since the preset was loaded

protected:
    ClutchDocument document() const override { return {pattern(), currentLoans()}; }
    void setDocument(const ClutchDocument &d) override {
        setLoans(d.loans);
        setPattern(d.pattern);
    }
    void saveMore(juce::ValueTree &) override;
    void loadMore(juce::ValueTree &, int version) override;

private:
    bool store(const Pattern &);
    rhp::Loans currentLoans() const;
    void setLoans(const rhp::Loans &);
    template <class F> void forEachInPreset(F) const;
    // valueOf gives a parameter's value in the preset from 0 to 1, or nothing if the preset does not have it.
    template <class F> void load(const Pattern &, F valueOf);

    clutch::Engine engine;
    mutable juce::CriticalSection lock; // guards current and loans, never taken by the audio thread
    Pattern current;
    rhp::Loans loans;        // the knobs of the loaded preset
    juce::SpinLock mailLock; // hands the compiled pattern to the audio thread
    clutch::CompiledPattern mail;
    std::atomic<bool> waiting{false};
    std::atomic<float> *pTime, *pVolume, *pTimeFade, *pVolumeFade, *pAmount, *pLows, *pMix, *pNudge, *pBypass;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ClutchProcessor)
};
