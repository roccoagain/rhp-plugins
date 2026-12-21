#pragma once
#include "UI/GraphView.h"

// The window: presets at the top, the picture with its bands, then left to right: how much, how fast, lows against highs, stereo, output.
class BalmEditor : public ui::Window, private juce::Timer
{
public:
    explicit BalmEditor (BalmProcessor&);
    ~BalmEditor() override;
    void tick();
    GraphView& graphForTest() { return graph; }
    juce::Component& bodyForTest() { return body; }

private:
    void timerCallback() override { tick(); }
    void layout() override;
    void draw (juce::Graphics&) override;
    void showBand();                                // points the band strip at the selected band
    void setUpPresets(); void stepPreset (int by);

    BalmProcessor& p; GraphView graph; ui::PresetBar presets;
    ui::Knob depth, detail, maxCut, attack, release, detailTilt, speedTilt, link, mix, trim;
    ui::Choice mode;
    ui::Switch ms, external, delta, live, bypass;
    juce::ComboBox type; juce::TextButton removeBtn { "Remove" }; std::unique_ptr<ui::State::ComboBoxAttachment> typeLink;
    juce::Slider bandSliders[4]; std::unique_ptr<ui::State::SliderAttachment> bandLinks[4]; int shownBand = -2;
    juce::String helpText;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BalmEditor)
};
