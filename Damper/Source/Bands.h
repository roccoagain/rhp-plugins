#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Bands shape where Damper listens. They scale the depth at each frequency and never EQ the sound.
namespace damper {
constexpr int maxBands = 8;
enum BandType { Bell, LowCut, HighCut, LowShelf, HighShelf, OnlyHere, Tilt };
struct Band {
    bool on = false;
    int type = Bell;
    float hz = 1000, db = 0, q = 1, focus = 0; // focus: -1 = left or mid only, 0 = both, 1 = right or side only
    bool operator==(const Band &) const = default;
};
using Bands = std::array<Band, maxBands>;
inline bool hasGain(int type) { return type != LowCut && type != HighCut && type != OnlyHere; }
inline bool hasWidth(int type) { return type != Tilt; }

inline float bandDb(const Band &b, float hz) {
    const float oct = std::log2(hz / b.hz);
    auto cut = [](float octavesOut, float order) {
        return -10 * std::log10(1 + std::exp2(std::min(60.f, 2 * order * octavesOut)));
    };
    switch (b.type) {
    case LowCut:
        return cut(-oct, 2 + 2 * b.q);
    case HighCut:
        return cut(oct, 2 + 2 * b.q);
    case LowShelf:
        return b.db / (1 + std::exp(4 * b.q * oct));
    case HighShelf:
        return b.db / (1 + std::exp(-4 * b.q * oct));
    case OnlyHere: {
        const float half = 0.7f / b.q;
        return cut(oct - half, 6) + cut(-oct - half, 6);
    }
    case Tilt:
        return b.db * std::clamp(oct / 4, -1.f, 1.f);
    default: {
        const float u = oct * b.q * 1.4f;
        return b.db * std::exp(-u * u);
    }
    }
}
// Every band together, for channel 0 (left or mid) or 1 (right or side). ch < 0 ignores focus, for drawing.
// Several "Only here" bands open several regions: at each frequency the one that lets the most through counts. One that
// is focused away from this channel counts for less, down to nothing.
inline float sensitivityDb(const Bands &bands, float hz, int ch) {
    auto shareOf = [ch](const Band &b) {
        return ch < 0 ? 1.f : std::clamp(ch == 0 ? 1 - b.focus : 1 + b.focus, 0.f, 1.f);
    };
    float sum = 0, most = 0, open = -1000;
    for (auto &b : bands)
        if (b.on && b.type == OnlyHere)
            most = std::max(most, shareOf(b));
    for (auto &b : bands)
        if (const float share = b.on ? shareOf(b) : 0; share > 0) {
            if (b.type == OnlyHere)
                open = std::max(open, bandDb(b, hz) + 20 * std::log10(share / most));
            else
                sum += share * bandDb(b, hz);
        }
    if (most > 0)
        sum += most * open;
    return std::clamp(sum, -100.f, 36.f);
}
} // namespace damper
