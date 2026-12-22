#pragma once
#include "ViewData.h"
#include <Dial.h>

// Shapes and text shared by every screen of Max Q. The ones every plugin uses (box, panel, segments...) are in
// Common/UI/Look.h.
namespace draw {
inline const char *const bandNames[]{"Low", "Low-mid", "High-mid",
                                     "High"}; // the four bands, as every screen names them

void divider(juce::Graphics &, juce::Rectangle<float> plot, float x, juce::Colour);
void dividerHandle(juce::Graphics &, juce::Rectangle<float> plot,
                   float x); // the diamond that shows a divider can be dragged
void gainBar(juce::Graphics &, float left, float right, float y, float zero,
             float alpha); // a band's gain, filled from 0 dB
void readout(juce::Graphics &, juce::Rectangle<float> plot, float dB,
             const char *caption); // the boxed number in the corner of a graph

void bandKey(juce::Graphics &, juce::Rectangle<float>, float size);
void spectra(juce::Graphics &, juce::Rectangle<float> plot, const ViewData &);
void scopeGrid(juce::Graphics &, juce::Point<float> centre, float radius, std::initializer_list<float> rings);
juce::Point<float> scopePoint(juce::Point<float> leftRight); // mid is up, side is across, never outside the unit circle
void loudnessDial(juce::Graphics &, juce::Point<float> centre, float mid, float amp, const ViewData &);

juce::String secondsLeft(float);
juce::String hz(double);
juce::String freqLabel(double); // for an axis: 500, 1k
juce::String knobText(double, const juce::String &suffix);
juce::String sdb(double);       // signed, with unit
juce::String signedText(float); // one decimal, with a plus when above zero

} // namespace draw
