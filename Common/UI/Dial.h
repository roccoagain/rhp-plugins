#pragma once
#include "Look.h"

// The round loudness display.
namespace draw {
// One decimal, or -- when there is nothing to show.
inline juce::String levelText(float v) { return v <= -70 ? juce::String("--") : juce::String(v, 1); }
// Marks pointing inwards; one in "every" is long.
inline void ticks(juce::Graphics &g, juce::Point<float> c, float rad, int count, int every, float length,
                  float longLength) {
    juce::Path t;
    for (int i = 0; i < count; ++i) {
        const float a = juce::MathConstants<float>::twoPi * (float)i / (float)count;
        t.startNewSubPath(c.getPointOnCircumference(rad, a));
        t.lineTo(c.getPointOnCircumference(rad - (i % every ? length : longLength), a));
    }
    g.strokePath(t, juce::PathStrokeType(1));
}
inline void ring(juce::Graphics &g, juce::Point<float> c, float rad) {
    g.drawEllipse(c.x - rad, c.y - rad, 2 * rad, 2 * rad, 1);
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
// Fills a dial with a colour for each step, at full strength at the top (now) and darker anticlockwise.
template <typename F>
void fillDial(juce::Graphics &g, const juce::Path &shape, juce::Point<float> c, float rad, int n, F &&at) {
    // The fade needs little resolution, because the sharp edge comes from the outline.
    constexpr int S = 224;
    static const auto age = [] {
        std::vector<float> a((size_t)(S * S));
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x) {
                const float u = std::atan2((float)x + 0.5f - S / 2.f, S / 2.f - (float)y - 0.5f) /
                                juce::MathConstants<float>::twoPi;
                a[(size_t)(y * S + x)] = u > 0 ? 1 - u : -u;
            }
        return a;
    }();
    std::vector<juce::PixelARGB> shades((size_t)n);
    for (int i = 0; i < n; ++i)
        shades[(size_t)i] = at(i).withMultipliedBrightness(1 - 0.7f * (float)i / (float)n).getPixelARGB();
    juce::Image im(juce::Image::ARGB, S, S, false);
    {
        juce::Image::BitmapData b(im, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x)
                ((juce::PixelARGB *)b.getPixelPointer(x, y))
                    ->set(shades[(size_t)std::min(n - 1, (int)(age[(size_t)(y * S + x)] * (float)n))]);
    }
    const juce::Graphics::ScopedSaveState keep(g);
    if (!g.reduceClipRegion(shape))
        return;
    g.setOpacity(1);
    g.drawImageTransformed(im, juce::AffineTransform::scale(2 * rad / S).translated(c.x - rad, c.y - rad));
}
// Recent level round a dial, newest at the top: left is the outer wall, right the inner one. Each function takes how
// many steps ago, and levels are 0..1. Silence is a thin grey line.
template <typename L, typename R>
void levelDial(juce::Graphics &g, juce::Point<float> c, float mid, float amp, int n, L &&left, R &&right,
               juce::Colour k) {
    const auto shape = dialBand(
        c, n, [&](int i) { return mid + 0.8f + amp * left(i); }, [&](int i) { return mid - 0.8f - amp * right(i); });
    fillDial(g, shape, c, mid + amp + 3, n, [&](int i) { return std::max(left(i), right(i)) < 1e-4f ? col::rule : k; });
}
} // namespace draw
