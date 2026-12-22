#pragma once
#include "PluginProcessor.h"
#include <Widgets.h>

// The window: a loudness dial, six numbers, left and right level.
class TelemetryEditor : public ui::Window, private juce::Timer {
public:
    explicit TelemetryEditor(TelemetryProcessor &);
    void tick();
    juce::TextButton restart{"Restart"};

private:
    void timerCallback() override { tick(); }
    void layout() override;
    void draw(juce::Graphics &) override;
    juce::String helpText() const;

    TelemetryProcessor &p;
    int seen = 0;
    float bars[2]{};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TelemetryEditor)
};
