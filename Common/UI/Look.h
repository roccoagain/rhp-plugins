#pragma once
#include "Theme.h"
#include <juce_audio_utils/juce_audio_utils.h>

// How standard controls are drawn. Everything adjustable is in Theme.h.
struct Look : juce::LookAndFeel_V4 {
    Look();
    static juce::Font text(float h, bool bold = false) { return face(h * theme::wordScale, bold); } // words
    static juce::Font figures(float h) { return face(h, true); } // numbers and titles
    static juce::Font face(float h, bool bold);
    void drawRotarySlider(juce::Graphics &, int, int, int, int, float, float, float, juce::Slider &) override;
    void drawLinearSlider(juce::Graphics &, int, int, int, int, float, float, float, juce::Slider::SliderStyle,
                          juce::Slider &) override;
    void drawButtonBackground(juce::Graphics &, juce::Button &, const juce::Colour &, bool, bool) override;
    void drawComboBox(juce::Graphics &, int, int, bool, int, int, int, int, juce::ComboBox &) override;
    juce::Font getTextButtonFont(juce::TextButton &, int) override { return text(theme::controlText); }
    juce::Font getComboBoxFont(juce::ComboBox &) override { return text(theme::controlText); }
    juce::Font getPopupMenuFont() override { return text(theme::controlText); }
    juce::Font getLabelFont(juce::Label &) override; // a slider with the property "big" gets a bigger number
};

// Shapes for custom drawing.
namespace draw {
juce::Path box(juce::Rectangle<float>);               // every box, with the theme's corners
void panel(juce::Graphics &, juce::Rectangle<float>); // a filled box with an outline
void glow(juce::Graphics &, const juce::Path &, juce::Colour, float width);
void segments(juce::Graphics &, juce::Rectangle<float>, float amount, juce::Colour,
              float step = 4); // a level or amount as small blocks
void countdown(juce::Graphics &, juce::Point<float> centre, float radius, float progress, const juce::String &big,
               const juce::String &small, bool bright); // time left, as a dial that fills while something listens
void put(juce::Graphics &, const juce::String &, juce::Rectangle<float>, juce::Font, juce::Colour,
         juce::Justification = juce::Justification::centred);
} // namespace draw
