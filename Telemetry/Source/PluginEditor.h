#pragma once
#include "PluginProcessor.h"
#include <Widgets.h>

// The window, in two tabs. Loudness: a dial, six numbers, left and right level. Key & BPM: the key inside a ring of the
// twelve notes, the tempo below it with the hits moving out from it.
class TelemetryEditor : public ui::Window, private juce::Timer {
public:
    explicit TelemetryEditor(TelemetryProcessor &);
    void tick();
    void show(int tab);
    static juce::String keyName(int key, bool minor);
    static juce::String camelot(int key, bool minor); // the DJ code: keys one step apart mix well
    juce::TextButton restart{"Restart"}, tabs[2]{juce::TextButton{"Loudness"}, juce::TextButton{"Key & BPM"}};

private:
    void timerCallback() override { tick(); }
    void layout() override;
    void draw(juce::Graphics &) override;
    void drawLoudness(juce::Graphics &) const;
    void drawKey(juce::Graphics &) const;

    TelemetryProcessor &p;
    int seen = 0;
    float bars[2]{};
    ui::Shown shown;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TelemetryEditor)
};
