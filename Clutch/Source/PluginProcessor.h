#pragma once
#include "Pattern.h"

// What undo restores besides parameters.
struct ClutchDocument {
    Bank bank;
    rhp::Loans loans; // the knobs of the loaded preset
    int borrower = 0; // the pattern that preset is in
    bool operator==(const ClutchDocument &) const = default;
};

class ClutchProcessor : public rhp::WithUndo<ClutchDocument>, private juce::AudioProcessorValueTreeState::Listener {
public:
    ClutchProcessor();
    ~ClutchProcessor() override;
    void prepareToPlay(double, int) override;
    void reset() override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    juce::AudioProcessorEditor *createEditor() override;
    double getTailLengthSeconds() const override {
        return clutch::Engine::historySeconds();
    } // a curve can play old sound after the input ends

    const clutch::Engine::View &view() const { return engine.view; }

    // The patterns. Change them from the message thread only, and call checkpoint() first if undo should take it back.
    // The DAW can pick another one at any moment, so work that takes a while has to remember which one it is for.
    int slot() const { return juce::roundToInt(pPattern->load()); } // the one that plays, from 0
    void select(int slot);
    void aboutToSelect() { selecting = true; } // for a control that moves the parameter itself
    void setStateInformation(const void *, int) override;
    Pattern pattern(int slot) const;
    Pattern pattern() const { return pattern(slot()); }
    void setPattern(const Pattern &, int slot);
    void setPattern(const Pattern &q) { setPattern(q, slot()); }
    std::atomic<int> revision{0}; // goes up whenever a pattern changes

    // Presets the user saves hold the knobs and switches too. Built-in ones and those from before 0.1.3 are only
    // curves, and leave the knobs the way the user had them. A preset goes into the pattern that is picked, but the
    // knobs are shared, so they are only given back when the pattern that borrowed them gets another preset.
    static juce::File presetDir();
    void loadPreset(const Pattern &);
    bool savePreset(const juce::File &);
    bool loadPreset(const juce::File &);
    bool edited() const; // since the preset was loaded

protected:
    ClutchDocument document() const override;
    void setDocument(const ClutchDocument &) override;
    void saveMore(juce::ValueTree &) override;
    void loadMore(juce::ValueTree &, int version) override;

private:
    bool store(const Pattern &, int slot);
    void post(const Pattern &, int slot);
    void parameterChanged(const juce::String &, float) override { automated = !selecting.exchange(false); }
    void setLoans(const rhp::Loans &, int borrower);
    template <class F> void forEachInPreset(F) const;
    // valueOf gives a parameter's value in the preset from 0 to 1, or nothing if the preset does not have it.
    template <class F> void load(const Pattern &, bool hasKnobs, F valueOf);

    clutch::Engine engine;
    mutable juce::CriticalSection lock; // guards current, never taken by the audio thread
    ClutchDocument current;
    juce::SpinLock mailLock; // hands compiled patterns to the audio thread
    std::array<clutch::CompiledPattern, Bank::size> mail;
    std::array<bool, Bank::size> inMail{};
    std::atomic<bool> waiting{false};
    std::atomic<bool> selecting{false}, automated{false}; // automated: the DAW picked the pattern, not the user
    std::atomic<float> *pTime, *pVolume, *pTimeFade, *pVolumeFade, *pAmount, *pLows, *pMix, *pNudge, *pBypass,
        *pPattern;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ClutchProcessor)
};
