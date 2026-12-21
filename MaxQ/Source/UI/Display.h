#pragma once
#include "../PluginProcessor.h"
#include "ViewData.h"

// The large graph on the details screen. What it draws and what can be dragged depends on the module.
struct Display : juce::Component
{
    Display (MaxQProcessor& pr, ViewData& v) : p (pr), d (v) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = { -1, -1 }; }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    MaxQProcessor& p;
    ViewData& d;
    int module = 0, band = 0;
    std::function<void (int)> onBand;

private:
    float xOf (double f) const { return plot.getX() + plot.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); }
    double fOf (float x) const { return 20.0 * std::pow (1000.0, juce::jlimit (0.f, 1.f, (x - plot.getX()) / plot.getWidth())); }
    float yOf (double db) const { return plot.getCentreY() - (float) (db / 18.0) * plot.getHeight() * 0.5f; }

    // Whole views, in DisplayViews.cpp
    void grid (juce::Graphics&);
    void crosshair (juce::Graphics&);
    void nodes (juce::Graphics&);
    void nodeCurves (juce::Graphics&);
    void nodeCallout (juce::Graphics&, int b);
    void stabilizerView (juce::Graphics&);
    void bands (juce::Graphics&);
    void ottView (juce::Graphics&);
    void rumbleZone (juce::Graphics&);
    void rumbleRing (juce::Graphics&, juce::Rectangle<float>);
    void scope (juce::Graphics&, juce::Rectangle<float>);
    void grooveView (juce::Graphics&);
    void clipView (juce::Graphics&);

    // Equalizer and Dynamic EQ: numbered points. The parameter index of each band's settings:
    bool hasNodes() const { return module == P::EQ || module == P::DynEQ; }
    int nodeCount() const { return module == P::EQ ? P::eqBands : P::deqBands; }
    int onIdx (int b) const { return module == P::EQ ? P::eq0 + b * P::eqStride : P::deq0 + b * P::dqStride; }
    int typeIdx (int b) const { return onIdx (b) + (module == P::EQ ? (int) P::eqType : (int) P::dqType); }
    int fIdx (int b) const { return onIdx (b) + (module == P::EQ ? (int) P::eqFreq : (int) P::dqFreq); }
    int gIdx (int b) const { return onIdx (b) + (module == P::EQ ? (int) P::eqGain : (int) P::dqRange); }
    int qIdx (int b) const { return onIdx (b) + (module == P::EQ ? (int) P::eqQ : (int) P::dqQ); }
    bool isCut (int b) const { return module == P::EQ && p.value (typeIdx (b)) >= P::LowCut; } // cuts have no gain to drag
    juce::Point<float> nodePos (int) const;
    int nodeAt (juce::Point<float>) const;

    // Other modules: dividers between bands. First parameter index, or -1 if there are none to drag.
    int crossBase() const;
    int crossCount() const { return module == P::Rumble ? 2 : 3; }
    int crossAt (float x) const;

    juce::Rectangle<float> plot;
    juce::Point<float> hover { -1, -1 };
    int drag = -1, dragX = -1; // the point or divider being dragged
};
