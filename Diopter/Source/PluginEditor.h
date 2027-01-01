#pragma once
#include "UI/Lens.h"

// The window: presets at the top, the lens on the left, everything else beside it.
class DiopterEditor : public ui::Window, private juce::Timer {
public:
    explicit DiopterEditor(DiopterProcessor &);
    ~DiopterEditor() override { stopTimer(); }
    void tick();
    Lens &lensForTest() { return lens; }

private:
    void timerCallback() override { tick(); }
    void layout() override;
    void draw(juce::Graphics &) override;

    DiopterProcessor &p;
    Lens lens;
    ui::PresetBar presets;
    ui::Knob depth, glide, keepLows, mix;
    ui::Switch bypass;
    ui::Shown shown;
    juce::String notice; // at the top, only when something needs saying
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DiopterEditor)
};
