#pragma once
#include "Analyser.h"
#include <Processor.h>

// Shows the key and tempo of the track. The sound goes through untouched, with no delay.
class KeyDetectorProcessor : public rhp::Basic, private juce::Thread {
public:
    KeyDetectorProcessor();
    ~KeyDetectorProcessor() override { stopThread(2000); }
    void prepareToPlay(double, int) override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    juce::AudioProcessorEditor *createEditor() override;

    Analyser analyser;

private:
    void run() override;
    double preparedRate = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KeyDetectorProcessor)
};
