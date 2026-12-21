#pragma once
#include "ViewData.h"
#include <Look.h>

// Shapes and text shared by every screen of Max Q. The ones every plugin uses (box, panel, segments...) are in
// Common/UI/Look.h.
namespace draw {
inline const char *const bandNames[]{"Low", "Low-mid", "High-mid",
                                     "High"}; // the four bands, as every screen names them

void ticks(juce::Graphics &, juce::Point<float> centre, float radius, int count, int every, float length,
           float longLength); // marks pointing inwards; one in "every" is long
void ring(juce::Graphics &, juce::Point<float> centre, float radius);
void divider(juce::Graphics &, juce::Rectangle<float> plot, float x, juce::Colour);
void dividerHandle(juce::Graphics &, juce::Rectangle<float> plot,
                   float x); // the diamond that shows a divider can be dragged
void gainBar(juce::Graphics &, float left, float right, float y, float zero,
             float alpha); // a band's gain, filled from 0 dB
void readout(juce::Graphics &, juce::Rectangle<float> plot, float dB,
             const char *caption); // the boxed number in the corner of a graph

juce::Colour bandColour(float low, float mid, float high);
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
juce::String levelText(float);  // one decimal, or -- when there is nothing to show

// One colour per step. The band levels are averaged over neighbouring steps before a colour is picked, so a colour
// holds for a whole note instead of flickering into stripes.
template <typename F, typename B> std::vector<juce::PixelARGB> colours(int n, F &&at, B &&bright) {
    std::vector<std::array<float, 3>> k((size_t)n);
    for (int i = 0; i < n; ++i)
        k[(size_t)i] = at(i);
    std::vector<juce::PixelARGB> o((size_t)n);
    for (int i = 0; i < n; ++i) {
        std::array<float, 3> m{};
        constexpr float w[]{1, 2, 3, 2, 1};
        for (int j = -2; j <= 2; ++j)
            for (size_t b = 0; b < 3; ++b)
                m[b] += w[j + 2] / 9 * k[(size_t)juce::jlimit(0, n - 1, i + j)][b];
        o[(size_t)i] = bandColour(m[0], m[1], m[2]).withMultipliedBrightness(bright(i)).getPixelARGB();
    }
    return o;
}
template <typename F>
void fillWave(juce::Graphics &g, const juce::Path &shape, float x0, float x1, int n, float bright, F &&at) {
    const auto k = colours(n, at, [&](int) { return bright; });
    juce::Image im(juce::Image::ARGB, n, 2, false);
    {
        juce::Image::BitmapData b(im, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < 2; ++y)
            for (int x = 0; x < n; ++x)
                ((juce::PixelARGB *)b.getPixelPointer(x, y))->set(k[(size_t)x]);
    }
    const juce::Graphics::ScopedSaveState keep(g);
    const auto r = shape.getBounds();
    if (r.isEmpty() || !g.reduceClipRegion(shape))
        return;
    g.setOpacity(1);
    g.drawImageTransformed(im, juce::AffineTransform::scale((x1 - x0) / (float)(n - 1), r.getHeight() / 2 + 4)
                                   .translated(x0 - (x1 - x0) / (float)(n - 1) * 0.5f, r.getY() - 4));
}
// A closed band round a dial: step 0 is at the top and is the newest, older steps run anticlockwise. outer and inner
// give the radius at each step.
template <typename A, typename B> juce::Path dialBand(juce::Point<float> c, int n, A &&outer, B &&inner) {
    juce::Path t;
    t.setUsingNonZeroWinding(false);
    auto ring = [&](auto &rad) {
        for (int i = 0; i < n; ++i) {
            const auto q = c.getPointOnCircumference(rad(i), -juce::MathConstants<float>::twoPi * (float)i / (float)n);
            i ? t.lineTo(q) : t.startNewSubPath(q);
        }
        t.closeSubPath();
    };
    ring(outer);
    ring(inner);
    return t;
}
template <typename F>
void fillDial(juce::Graphics &g, const juce::Path &shape, juce::Point<float> c, float rad, int n,
              F &&at) { // the colours need little resolution, because the sharp edge comes from the outline
    constexpr int S = 224;
    static const auto turn = [] {
        std::vector<float> a((size_t)(S * S));
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x) {
                const float u = std::atan2((float)x + 0.5f - S / 2.f, S / 2.f - (float)y - 0.5f) /
                                juce::MathConstants<float>::twoPi;
                a[(size_t)(y * S + x)] = u > 0 ? 1 - u : -u;
            }
        return a;
    }();
    const auto k = colours(n, at, [&](int i) { return 1 - 0.7f * (float)i / (float)n; });
    juce::Image im(juce::Image::ARGB, S, S, false);
    {
        juce::Image::BitmapData b(im, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x)
                ((juce::PixelARGB *)b.getPixelPointer(x, y))
                    ->set(k[(size_t)std::min(n - 1, (int)(turn[(size_t)(y * S + x)] * (float)n))]);
    }
    const juce::Graphics::ScopedSaveState keep(g);
    if (!g.reduceClipRegion(shape))
        return;
    g.setOpacity(1);
    g.drawImageTransformed(im, juce::AffineTransform::scale(2 * rad / S).translated(c.x - rad, c.y - rad));
}
} // namespace draw
