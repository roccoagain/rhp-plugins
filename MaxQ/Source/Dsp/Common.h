#pragma once
#include "../Params.h"
#include <atomic>
#include <complex>
#include <juce_dsp/juce_dsp.h>

namespace dsp {
constexpr int kChunk = 64;
inline double dbToLin(double d) { return std::exp(d * 0.11512925464970229); }
inline double linToDb(double g) { return 8.685889638065037 * std::log(std::max(g, 1e-9)); }
inline double coefMs(double ms, double fs) { return 1.0 - std::exp(-1.0 / (std::max(ms, 0.01) * 0.001 * fs)); }

struct Smooth // one-pole, stepped once per chunk
{
    double v = 0;
    bool primed = false;
    double step(double target, double c) {
        v = primed ? v + (target - v) * c : target;
        primed = true;
        return v;
    }
};

// Trapezoidal state-variable filter (A. Simper topology): safe under fast modulation.
struct Coef {
    double g = 0.1, k = 1, a1 = 1, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0;
    void set(int type, double f, double q, double db, double fs) {
        const double A = std::pow(10.0, db / 40.0);
        g = std::tan(juce::MathConstants<double>::pi * std::min(f, fs * 0.49) / fs);
        switch (type) {
        case P::Bell:
            k = 1 / (q * A);
            m0 = 1;
            m1 = k * (A * A - 1);
            m2 = 0;
            break;
        case P::LowShelf:
            g /= std::sqrt(A);
            k = 1 / q;
            m0 = 1;
            m1 = k * (A - 1);
            m2 = A * A - 1;
            break;
        case P::HighShelf:
            g *= std::sqrt(A);
            k = 1 / q;
            m0 = A * A;
            m1 = k * (1 - A) * A;
            m2 = 1 - A * A;
            break;
        case P::GentleCut:
        case P::LowCut:
            k = 1 / q;
            m0 = 1;
            m1 = -k;
            m2 = -1;
            break;
        case P::HighCut:
            k = 1 / q;
            m0 = 0;
            m1 = 0;
            m2 = 1;
            break;
        default:
            k = 1 / q;
            m0 = 0;
            m1 = k;
            m2 = 0;
            break; // unity-peak band-pass
        }
        if (type <= P::HighShelf)
            match(f, type == P::LowShelf ? f / std::sqrt(A) : type == P::HighShelf ? f * std::sqrt(A) : f, db, fs);
        a1 = 1 / (1 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    // The usual digital EQ squeezes boosts near the top of the range out of shape. This keeps the analog curve instead,
    // by matching its level at 0 Hz, at the centre and at the very top (M. Vicanek, "Matched Second Order Digital
    // Filters").
    void match(double f, double pole, double db, double fs) {
        if (std::abs(db) < 1e-9) {
            m0 = 1;
            m1 = m2 = 0;
            return;
        }
        const double pi = juce::MathConstants<double>::pi, w = std::min(2 * pi * pole / fs, 3.0), z = 0.5 * k,
                     d = std::exp(-z * w), fm = std::min(f, fs * 0.45), root = std::sqrt(std::abs(1 - z * z)) * w;
        auto analog = [&](double at) {
            const std::complex<double> s(0, at / pole);
            return std::abs(m0 + (m1 * s + m2) / (s * s + k * s + 1.0));
        };
        const double b1 = -2 * d * (z <= 1 ? std::cos(root) : std::cosh(root)), b2 = d * d, lo = 1 + b1 + b2,
                     hi = 1 - b1 + b2;
        const double H0 = std::abs(m0 + m2), H1 = analog(fs * 0.5), Hc = analog(fm),
                     p1 = std::pow(std::sin(pi * fm / fs), 2), p0 = 1 - p1, p2 = 4 * p0 * p1;
        const double B0 = H0 * H0 * lo * lo, B1 = H1 * H1 * hi * hi,
                     B2 = (Hc * Hc * (lo * lo * p0 + hi * hi * p1 - 4 * b2 * p2) - B0 * p0 - B1 * p1) / p2,
                     W = 0.5 * (std::sqrt(B0) + std::sqrt(B1));
        g = std::sqrt(lo / hi);
        k = (1 - b2) * 2 / (hi * g);
        m0 = H1;
        m1 = std::sqrt(std::max(0.0, W * W + B2)) * 2 / (hi * g) - k * m0;
        m2 = H0 - m0;
    }
    double mag(double f, double fs) const {
        const std::complex<double> s(0, std::tan(juce::MathConstants<double>::pi * std::min(f, fs * 0.499) / fs) / g);
        return std::abs(m0 + (m1 * s + m2) / (s * s + k * s + 1.0));
    }
};

constexpr int BandPass = 99;
struct Svf {
    double z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    inline double tick(const Coef &c, double x) {
        const double v3 = x - z2, v1 = c.a1 * z1 + c.a2 * v3, v2 = z2 + c.a2 * z1 + c.a3 * v3;
        z1 = 2 * v1 - z1;
        z2 = 2 * v2 - z2;
        return c.m0 * x + c.m1 * v1 + c.m2 * v2;
    }
};
// 24 dB/oct cuts are two cascaded sections; q scales the resonant one.
inline void cutQs(double q, double &qa, double &qb) {
    qa = 0.5412;
    qb = 1.3066 * q / 0.71;
}

struct Delay {
    std::vector<double> b[2];
    int w = 0, d = 0;
    void prepare(int delay) {
        d = delay;
        for (auto &x : b)
            x.assign((size_t)d + 1, 0.0);
        w = 0;
    }
    void reset() {
        for (auto &x : b)
            std::fill(x.begin(), x.end(), 0.0);
        w = 0;
    }
    inline void tick(double &l, double &r) {
        b[0][(size_t)w] = l;
        b[1][(size_t)w] = r;
        if (++w > d)
            w = 0;
        l = b[0][(size_t)w];
        r = b[1][(size_t)w];
    }
};
} // namespace dsp
