#pragma once
#include "UI/Views.h"

// The window: presets at the top. Then the key, what is being sung, and where the voices stand; the eight voices; and
// how human, what tone, how loud.
class DescantEditor : public ui::Window, private juce::Timer {
public:
    explicit DescantEditor(DescantProcessor &);
    ~DescantEditor() override { stopTimer(); }
    void tick();
    void choose(int voice); // shows a voice's settings, switching it on if it was off
    int chosenVoice() const { return chosen; }
    StageView &stageForTest() { return stage; }
    juce::TextButton &findKeyForTest() { return findKey; }
    VoiceTile &tileForTest(int i) { return *tiles[i]; }

private:
    void timerCallback() override { tick(); }
    void layout() override;
    void draw(juce::Graphics &) override;
    void showVoice();
    void setUpPresets();
    void stepPreset(int by);

    DescantProcessor &p;
    RollView roll;
    StageView stage;
    juce::OwnedArray<VoiceTile> tiles;
    ui::PresetBar presets;
    ui::Choice mode;
    ui::Menu key, scale;
    juce::TextButton findKey{"Find key"}, removeBtn{"Remove"};
    ui::Knob human, tune, glide, formant, chipmunk, esses, lowCut, highCut, lead, harmony, width;
    ui::Switch noDelay, bypass;
    juce::ComboBox interval;
    std::unique_ptr<ui::State::ComboBoxAttachment> intervalLink;
    juce::Slider sliders[5];
    std::unique_ptr<ui::State::SliderAttachment> links[5];
    int chosen = 0, shown = -2, shownMode = -1;
    juce::String helpText;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DescantEditor)
};
