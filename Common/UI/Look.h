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
    void drawButtonText(juce::Graphics &, juce::TextButton &, bool, bool) override; // "<" and ">" become arrows
    void drawLabel(juce::Graphics &, juce::Label &) override;
    void drawPopupMenuBackground(juce::Graphics &, int, int) override;
    void drawPopupMenuItem(juce::Graphics &, const juce::Rectangle<int> &, bool, bool, bool, bool, bool,
                           const juce::String &, const juce::String &, const juce::Drawable *,
                           const juce::Colour *) override;
    int getPopupMenuBorderSize() override { return 5; } // keeps the first and last item clear of the corners
    void drawCornerResizer(juce::Graphics &, int, int, bool, bool) override;
    void drawComboBox(juce::Graphics &, int, int, bool, int, int, int, int, juce::ComboBox &) override;
    juce::Font getTextButtonFont(juce::TextButton &, int) override { return text(theme::controlText); }
    juce::Font getComboBoxFont(juce::ComboBox &) override { return text(theme::controlText); }
    juce::Font getPopupMenuFont() override { return text(theme::controlText); }
    juce::Font getLabelFont(juce::Label &) override; // a slider with the property "big" gets a bigger number
};

// Shapes for custom drawing.
namespace draw {
juce::Path box(juce::Rectangle<float>, float corner = theme::cornerSize); // every box, with the theme's corners
// Something to press: raised, and lit when on. A solid colour makes it the main button.
struct Key {
    bool on = false, over = false, down = false, focus = false, enabled = true;
    juce::Colour light = col::ion, solid = juce::Colours::transparentBlack;
};
void key(juce::Graphics &, juce::Rectangle<float>, const Key &);
void well(juce::Graphics &, juce::Rectangle<float>, bool over = false, bool focus = false); // holds a value: sunken
void node(juce::Graphics &, juce::Rectangle<float>, const juce::String &, bool on,
          juce::Colour edge = col::text); // a numbered square to drag
void glow(juce::Graphics &, const juce::Path &, juce::Colour, float width);
void segments(juce::Graphics &, juce::Rectangle<float>, float amount, juce::Colour, float step = 4,
              float from = 0); // a level or amount as small blocks
// A waveform or a level over time, as one continuous shape between two edges. Each function takes a step, 0 to n - 1.
template <typename X, typename A, typename B> juce::Path band(int n, X &&x, A &&from, B &&to) {
    juce::Path t;
    t.preallocateSpace(6 * n + 8);
    for (int i = 0; i < n; ++i)
        i ? t.lineTo(x(i), to(i)) : t.startNewSubPath(x(i), to(i));
    for (int i = n; --i >= 0;)
        t.lineTo(x(i), from(i));
    t.closeSubPath();
    return t;
}
void countdown(juce::Graphics &, juce::Point<float> centre, float radius, float progress, const juce::String &big,
               const juce::String &small, bool bright); // time left, as a dial that fills while something listens
void put(juce::Graphics &, const juce::String &, juce::Rectangle<float>, juce::Font, juce::Colour,
         juce::Justification = juce::Justification::centred);
// The company's logo: the imaginary axis, and two poles in the right half of the plane. Logo/logo.svg is the same
// shape.
void logo(juce::Graphics &, juce::Rectangle<float>);
void title(juce::Graphics &, const juce::String &name); // the logo and the plugin's name, at the top left of a window
} // namespace draw
