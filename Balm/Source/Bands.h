#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Bands shape where Balm listens. They scale the depth at each frequency and never EQ the sound.
namespace balm {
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
inline float sensitivityDb(const Bands &bands, float hz, int ch) {
    float sum = 0;
    for (auto &b : bands)
        if (b.on) {
            const float share = ch < 0 ? 1 : std::clamp(ch == 0 ? 1 - b.focus : 1 + b.focus, 0.f, 1.f);
            sum += share * bandDb(b, hz);
        }
    return std::clamp(sum, -100.f, 36.f);
}
} // namespace balm
