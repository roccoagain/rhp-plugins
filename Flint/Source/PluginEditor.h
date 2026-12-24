#pragma once
#include "PluginProcessor.h"
#include <PresetMenu.h>

// The last few seconds: the sound on top, and the attack and sustain gain that shaped it underneath, on the same time
// axis.
struct View : juce::Component {
    explicit View(FlintProcessor &pr) : p(pr) {}
    void paint(juce::Graphics &) override;
    void push(const FlintProcessor::Slice &s) {
        history[(size_t)head] = s;
        head = (head + 1) % count;
    }
    static constexpr int count = 300;
    FlintProcessor &p;
    std::array<FlintProcessor::Slice, count> history{};
    int head = 0;
    float attack = 0, sustain = 0;
    bool clipping = false;
};

class FlintEditor : public ui::Window, private juce::Timer {
public:
    explicit FlintEditor(FlintProcessor &);
    ~FlintEditor() override;

private:
    void layout() override;
    void draw(juce::Graphics &) override;
    void timerCallback() override;
    FlintProcessor &p;
    ui::PresetBar presets;
    ui::Knob attack, sustain, mix, gain;
    ui::Choice emphasis;
    ui::Switch external, clip, bypass;
    juce::TextButton listen{"Listen"};
    View view;
    int clipHold = 0;
    juce::String notice; // at the top, only when something needs saying
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FlintEditor)
};
