#pragma once
#include "Macro.h"
#include "ViewData.h"

// The main screen: five steps, left to right. Everything else keeps working out of sight.
struct Home : juce::Component
{
    Home (MaxQProcessor&, ViewData&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh();

    MaxQProcessor& p;
    ViewData& d;
    juce::OwnedArray<Macro> macros;
    juce::TextButton listen { "Listen" }, original { "Original" }, master { "Master" }, same { "Same loudness" };
    juce::ComboBox bass;

private:
    // Where things are. The dial and its eight numbers, the graphs, then the steps, then the help line.
    static juce::Rectangle<float> ringBox() { return { 0, 0, 372, 416 }; }
    static juce::Rectangle<float> viewBox() { return { 384, 0, 704, 416 }; }
    static juce::Rectangle<float> helpBox() { return { 0, 612, 1088, 22 }; }
    static juce::Rectangle<float> stat (int i) { return { 12 + (float) (i % 4) * 87, i < 4 ? 334.f : 374.f, 87, 36 }; }
    static juce::Rectangle<float> step (int i)
    {
        const float w[] { 160, 304, 208, 208, 160 };
        float x = 0;
        for (int k = 0; k < i; ++k)
            x += w[k] + 12;
        return { x, 428, w[i], 178 };
    }
    static juce::Rectangle<float> live (int i)
    {
        return step (i).withHeight (30).withTrimmedTop (9).withTrimmedRight (12).withTrimmedLeft (118);
    } // the readout in a step's title row

    void paintStep (juce::Graphics&, int);
    void paintLevelDial (juce::Graphics&);
    void paintRing (juce::Graphics&);
    void paintStats (juce::Graphics&);
    void paintSpectrum (juce::Graphics&);
    void paintStereo (juce::Graphics&);
    void paintPeaks (juce::Graphics&);
    void paintLanes (juce::Graphics&);

    juce::String instruction (int step) const;
    juce::String activity (int step) const;
    juce::String helpUnderMouse() const;
    float takenOff (int ago) const { return d.gr[d.ago (ago)] + d.clip[d.ago (ago)]; } // dB lost to clipping and limiting

    std::unique_ptr<juce::ComboBoxParameterAttachment> bassAttach;
    std::unique_ptr<juce::ButtonParameterAttachment> sameAttach;
    juce::String help, shownHelp, words; // what is on screen, to redraw only when it changes
};
