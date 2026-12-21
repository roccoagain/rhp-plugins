#pragma once
#include "../PluginProcessor.h"
#include "ViewData.h"

struct Chain : juce::Component, juce::SettableTooltipClient
{
    Chain (MaxQProcessor& pr, ViewData& v) : p (pr), d (v) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    int moduleAt (int slot) const { return slot >= P::NumModules - 1 ? (int) P::Maximizer : p.getOrder()[(size_t) slot]; }
    juce::Rectangle<float> tile (int slot) const
    {
        const float w = (float) getWidth() / P::NumModules;
        return { slot * w, 0, w - gap, (float) getHeight() };
    }
    float activity (int module) const; // dB of change right now, or -1 if the module has no live reading
    void paintTile (juce::Graphics&, int module, juce::Rectangle<float>, bool lifted);
    static constexpr float gap = 8;
    MaxQProcessor& p;
    ViewData& d;
    int selected = 0, dragSlot = -1;
    float dragX = 0;
    bool moved = false;
    std::function<void (int)> onSelect;
};
