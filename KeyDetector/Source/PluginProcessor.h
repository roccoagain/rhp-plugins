#pragma once
#include "Analyser.h"
#include <juce_audio_utils/juce_audio_utils.h>

// Shows the key and tempo of the track. The sound goes through untouched, with no delay.
class KeyDetectorProcessor : public juce::AudioProcessor, private juce::Thread {
public:
    KeyDetectorProcessor();
    ~KeyDetectorProcessor() override { stopThread(2000); }
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout &) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Key Detector"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String &) override {}
    void getStateInformation(juce::MemoryBlock &) override {} // nothing to save: there are no settings
    void setStateInformation(const void *, int) override {}

    Analyser analyser;

private:
    void run() override;
    double preparedRate = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KeyDetectorProcessor)
};
