#pragma once
#include "Analyser.h"
#include "Meter.h"
#include <Processor.h>

// Shows the loudness, key and tempo of the track. The sound goes through untouched, with no delay.
class TelemetryProcessor : public rhp::Basic, private juce::Thread {
public:
    TelemetryProcessor();
    ~TelemetryProcessor() override { stopThread(2000); }
    void prepareToPlay(double, int) override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    juce::AudioProcessorEditor *createEditor() override;

    Meter meter;
    Analyser analyser;
    int tab = 0; // which tab the window shows, kept here so it stays when the window is closed and opened

private:
    void run() override;
    bool startedFromTop();
    bool wasPlaying = false;
    double preparedRate = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TelemetryProcessor)
};
