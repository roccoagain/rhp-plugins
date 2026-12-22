#pragma once
#include "Look.h"

// The round loudness display, and the coloured waveforms that go with it.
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
// Waveform colour, as DJ software does it: red where bass makes the level, green for mids, blue for highs.
// Mids and highs count for more than their level because music always carries less of them. The steep power gives each
// step its strongest band's full colour, so nothing washes out.
inline juce::Colour bandColour(float low, float mid, float high) {
    mid *= 1.2f;
    high *= 1.8f;
    const float top = std::max({low, mid, high});
    if (top < 1e-4f)
        return col::rule;
    const float a = std::pow(low / top, 16.f), b = std::pow(mid / top, 16.f), c = std::pow(high / top, 16.f),
                sum = a + b + c;
    auto mix = [&](float x, float y, float z) { return (a * x + b * y + c * z) / sum; };
    return juce::Colour::fromFloatRGBA(
        mix(col::bass.getFloatRed(), col::mids.getFloatRed(), col::highs.getFloatRed()),
        mix(col::bass.getFloatGreen(), col::mids.getFloatGreen(), col::highs.getFloatGreen()),
        mix(col::bass.getFloatBlue(), col::mids.getFloatBlue(), col::highs.getFloatBlue()), 1.f);
}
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
// Recent level round a dial, newest at the top: left is the outer wall, right the inner one. Each function takes how
// many steps ago; levels are 0..1, the tint is the peak of bass, mids and highs.
template <typename L, typename R, typename T>
void levelDial(juce::Graphics &g, juce::Point<float> c, float mid, float amp, int n, L &&left, R &&right, T &&tint) {
    const auto shape = dialBand(
        c, n, [&](int i) { return mid + 0.8f + amp * left(i); }, [&](int i) { return mid - 0.8f - amp * right(i); });
    fillDial(g, shape, c, mid + amp + 3, n, tint);
}
} // namespace draw
