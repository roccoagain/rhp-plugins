#pragma once
#include "../PluginProcessor.h"
#include <Widgets.h>

// What was sung (white) and what Descant sings with it (the accent), as notes scrolling by.
class RollView : public juce::Component {
public:
    explicit RollView(DescantProcessor &pr) : p(pr) {}
    void paint(juce::Graphics &) override;
    void refresh(int chosenVoice); // reads the last few seconds and repaints
    float yOf(float note) const { return (float)getHeight() * (high - note) / (high - low); }

private:
    DescantProcessor &p;
    int chosen = 0;
    float low = 52, high = 76;
    std::array<float, descant::historySize> lead{};
    std::array<std::array<float, descant::historySize>, descant::maxVoices> voice{};
};

// Where each voice stands: left to right is pan, up and down is level. Drag the numbered squares.
class StageView : public juce::Component {
public:
    explicit StageView(DescantProcessor &pr) : p(pr) {}
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseDoubleClick(const juce::MouseEvent &) override;
    juce::Point<float> spotOf(int voice) const;
    std::function<void(int)> choose;
    int chosen = 0;

private:
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced(16, 14).withTrimmedBottom(14); }
    int hit(juce::Point<float>) const;
    DescantProcessor &p;
    int held = -1;
    juce::Point<float> grab;
};

// One of the eight voices as a button: its number, its interval, and the note it is singing now.
class VoiceTile : public juce::Component {
public:
    VoiceTile(DescantProcessor &pr, int i) : p(pr), index(i) { setWantsKeyboardFocus(true); }
    void paint(juce::Graphics &) override;
    void mouseUp(const juce::MouseEvent &e) override {
        if (getLocalBounds().contains(e.getPosition()))
            choose(index);
    }
    bool keyPressed(const juce::KeyPress &k) override {
        if (k != juce::KeyPress::returnKey && k != juce::KeyPress::spaceKey)
            return false;
        choose(index);
        return true;
    }
    std::function<void(int)> choose;
    bool chosen = false;

private:
    DescantProcessor &p;
    int index;
};

juce::String noteName(int midi);
