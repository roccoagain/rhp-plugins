#pragma once
#include "PluginProcessor.h"
#include "UI/CurveView.h"

// The window: presets at the top, then left to right, draw and adjust.
class DeadTimeEditor : public ui::Window, private juce::Timer {
public:
    explicit DeadTimeEditor(DeadTimeProcessor &);
    ~DeadTimeEditor() override;
    void tick();
    CurveView &curveForTest(bool volume) { return volume ? volumeView : timeView; }
    Tools &toolsForTest() { return tools; }
    void loadForTest(int preset) { load(preset); }

private:
    void timerCallback() override { tick(); }
    void layout() override;
    void draw(juce::Graphics &) override;
    void setUpTop();
    void setUpTools();
    void load(int preset);
    void stepPreset(int by);
    void focus(CurveView &);
    CurveView &focused() { return volumeView.focused ? volumeView : timeView; }

    DeadTimeProcessor &p;
    Tools tools;
    ui::PresetBar presetBar;
    CurveView timeView, volumeView;
    juce::TextButton modes[3]{juce::TextButton{"Points"}, juce::TextButton{"Paint steps"}, juce::TextButton{"Select"}};
    juce::TextButton actions[6]{juce::TextButton{"Copy"}, juce::TextButton{"Paste"},  juce::TextButton{"Mirror"},
                                juce::TextButton{"Flip"}, juce::TextButton{"Repeat"}, juce::TextButton{"Clear"}};
    juce::ComboBox grid, timeLength, volumeLength, depth;
    ui::Switch timeOn, volumeOn, bypass;
    ui::Knob timeSmooth, lows, amount, volumeSmooth, mix, nudge;
    juce::String helpText;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DeadTimeEditor)
};
