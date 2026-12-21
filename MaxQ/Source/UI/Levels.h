#pragma once
#include "../PluginProcessor.h"
#include "ViewData.h"

struct Levels : juce::Component, juce::SettableTooltipClient
{
    Levels (MaxQProcessor& pr, ViewData& v) : p (pr), d (v) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { p.engine.resetMeters = true; }
    MaxQProcessor& p;
    ViewData& d;
};
