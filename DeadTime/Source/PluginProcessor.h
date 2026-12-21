#pragma once
#include "Pattern.h"

class DeadTimeProcessor : public juce::AudioProcessor
{
public:
    DeadTimeProcessor();
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Dead Time"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return dsp::Engine::historySeconds(); } // a curve can play old sound after the input ends
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return state.getParameter ("bypass"); }

    juce::AudioProcessorValueTreeState state;
    const dsp::Engine::View& view() const { return engine.view; }

    // The pattern that plays. Change it from the message thread only.
    Pattern pattern() const;
    void checkpoint();                              // call before a change that undo should take back
    void setPattern (const Pattern&);
    void undo(); void redo();
    bool canUndo() const { return ! undos.empty(); }
    bool canRedo() const { return ! redos.empty(); }
    std::atomic<int> revision { 0 };                // goes up whenever the pattern changes

    static juce::File presetDir();
    bool savePreset (const juce::File&);
    bool loadPreset (const juce::File&);

private:
    bool store (const Pattern&);
    void travel (std::vector<Pattern>& from, std::vector<Pattern>& to);

    dsp::Engine engine;
    mutable juce::CriticalSection lock;             // guards current, never taken by the audio thread
    Pattern current;
    juce::SpinLock mailLock;                        // hands the compiled pattern to the audio thread
    dsp::CompiledPattern mail;
    std::atomic<bool> waiting { false };
    std::vector<Pattern> undos, redos;
    std::atomic<float>*pTime, *pVolume, *pTimeFade, *pVolumeFade, *pAmount, *pLows, *pMix, *pNudge, *pBypass;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DeadTimeProcessor)
};
