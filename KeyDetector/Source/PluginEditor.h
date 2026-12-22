#pragma once
#include "PluginProcessor.h"
#include <Widgets.h>

// The window: the key inside a ring of the twelve notes, the tempo below it.
class KeyDetectorEditor : public ui::Window, private juce::Timer {
public:
    explicit KeyDetectorEditor(KeyDetectorProcessor &);
    juce::TextButton restart{"Restart"};
    static juce::String keyName(int key, bool minor);
    static juce::String camelot(int key, bool minor); // the DJ code: keys one step apart mix well

private:
    void timerCallback() override { body.repaint(); }
    void layout() override;
    void draw(juce::Graphics &) override;
    juce::String helpText() const;

    KeyDetectorProcessor &p;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KeyDetectorEditor)
};
