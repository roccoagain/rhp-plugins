#pragma once
#include "Meter.h"
#include <Processor.h>

// A loudness meter. The sound goes through untouched, with no delay.
class TelemetryProcessor : public rhp::Basic {
public:
    TelemetryProcessor();
    void prepareToPlay(double, int) override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    juce::AudioProcessorEditor *createEditor() override;

    Meter meter;

private:
    double preparedRate = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TelemetryProcessor)
};
