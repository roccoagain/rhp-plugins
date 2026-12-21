#pragma once
#include "../PluginProcessor.h"

struct AssistantView : juce::Component
{
    explicit AssistantView (MaxQProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    MaxQProcessor& p;
    juce::OwnedArray<juce::TextButton> mods;
    juce::ComboBox genre, strength;
    juce::Slider lufs, secs;
    juce::TextButton start;
};
