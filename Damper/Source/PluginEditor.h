#pragma once
#include "UI/GraphView.h"

// The window: presets at the top, the picture with its bands, then one row, left to right: how much, how fast,
// stereo, output.
class DamperEditor : public ui::Window, private juce::Timer {
public:
    explicit DamperEditor(DamperProcessor &);
    ~DamperEditor() override;
    void tick();
    GraphView &graphForTest() { return graph; }
    juce::Component &bodyForTest() { return body; }

private:
    void timerCallback() override { tick(); }
    void layout() override;
    void draw(juce::Graphics &) override;
    void followMatch(); // shows the countdown, then sets Wet trim
    void showBand();    // points the band strip at the selected band

    DamperProcessor &p;
    GraphView graph;
    ui::PresetBar presets;
    ui::Knob depth, detail, maxCut, attack, release, link, mix, trim;
    ui::Choice mode;
    ui::Switch ms, external, delta, live, bypass;
    juce::ComboBox type;
    juce::TextButton removeBtn{"Remove"}, matchBtn{"Match volume"};
    juce::String matchFor;       // the preset it was started on
    juce::uint32 matchMoved = 0; // when it last heard something
    float matchSeen = 0;
    std::unique_ptr<ui::State::ComboBoxAttachment> typeLink;
    juce::Slider bandSliders[4];
    std::unique_ptr<ui::State::SliderAttachment> bandLinks[4];
    int shownBand = -2;
    ui::Shown shown;
    juce::String notice; // at the top, only when something needs saying
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DamperEditor)
};
