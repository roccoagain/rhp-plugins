#pragma once
#include <bit>
#include <cstdint>

// Quick versions of exp, log, sine and cosine, for loops over many values. Unlike the standard ones they contain no
// calls or branches, so the compiler can work out several values at once. exp and log are accurate to about one part in
// five million.
namespace dsp {
// e to the power x, for x from -87 to 88.
inline float fastExp(float x) {
    const float t = x * 1.44269504f, down = t < 0 ? t - 0.5f : t + 0.5f;
    const int32_t n = (int32_t)down;
    // What is left after the whole powers of two, taken away in two steps so nothing is lost.
    const float r = (x - (float)n * 0.693145752f) - (float)n * 1.42860677e-6f;
    const float y =
        1 +
        r * (1 + r * (0.5f + r * (1.66666667e-1f + r * (4.16666667e-2f + r * (8.33333333e-3f + r * 1.38888889e-3f)))));
    return y * std::bit_cast<float>((n + 127) << 23);
}
// The natural logarithm of x, for normal numbers above 0.
inline float fastLog(float x) {
    // Split into a power of two and a number near 1, between 0.707 and 1.414.
    const int32_t bits = std::bit_cast<int32_t>(x), n = (bits - 0x3f3504f3) >> 23;
    const float m = std::bit_cast<float>(bits - n * (1 << 23)), s = (m - 1) / (m + 1), q = s * s;
    const float y = 2 * s * (1 + q * (3.33333333e-1f + q * (0.2f + q * (1.42857143e-1f + q * 1.11111111e-1f))));
    return y + (float)n * 0.693147181f;
}
// The sine and cosine of x, for x from about -1000 to 1000. Off by less than one part in a million.
inline void fastSinCos(float x, float &sine, float &cosine) {
    // Split into a whole number of quarter turns and what is left, at most an eighth of a turn either way.
    const float t = x * 0.636619772f;
    const int32_t n = (int32_t)(t < 0 ? t - 0.5f : t + 0.5f);
    const float r = ((x - (float)n * 1.5703125f) - (float)n * 4.83751297e-4f) - (float)n * 7.54978995e-8f, q = r * r;
    const float s = r * (1 + q * (-1.66666546e-1f + q * (8.33216087e-3f - q * 1.95152959e-4f)));
    const float c = 1 + q * (-0.5f + q * (4.16666418e-2f + q * (-1.38873163e-3f + q * 2.44331571e-5f)));
    // Each quarter turn swaps the two, and changes one sign.
    const float a = (n & 1) ? c : s, b = (n & 1) ? s : c;
    sine = (n & 2) ? -a : a;
    cosine = ((n + 1) & 2) ? -b : b;
}
} // namespace dsp
