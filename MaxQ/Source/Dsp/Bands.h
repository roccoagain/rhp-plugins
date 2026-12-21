#pragma once
#include "Common.h"

namespace dsp {
// Four-band LR4 split. Only for listening to each band: adding the bands back together delays the bass, so the music
// itself never goes through this.
struct Crossover {
    using F = juce::dsp::LinkwitzRileyFilter<double>;
    F s1, s2, s3, a2, a3, a3b;
    double last[3]{0, 0, 0};
    void prepare(double fs) {
        for (auto *f : {&s1, &s2, &s3, &a2, &a3, &a3b})
            f->prepare({fs, kChunk * 4, 2});
        last[0] = 0;
    }
    void reset() {
        for (auto *f : {&s1, &s2, &s3, &a2, &a3, &a3b})
            f->reset();
    }
    static void order(double x1, double x2, double x3, double *o) // keeps the dividers apart and in order
    {
        x2 = std::max(x2, x1 * 1.15);
        x3 = std::max(x3, x2 * 1.15);
        x3 = std::min(x3, 20000.0);
        x2 = std::min(x2, x3 / 1.1);
        o[0] = std::min(x1, x2 / 1.1);
        o[1] = x2;
        o[2] = x3;
    }
    void set(double x1, double x2, double x3) {
        double o[3];
        order(x1, x2, x3, o);
        x1 = o[0];
        x2 = o[1];
        x3 = o[2];
        if (x1 == last[0] && x2 == last[1] && x3 == last[2])
            return;
        last[0] = x1;
        last[1] = x2;
        last[2] = x3;
        s1.setCutoffFrequency(x1);
        for (auto *f : {&s2, &a2})
            f->setCutoffFrequency(x2);
        for (auto *f : {&s3, &a3, &a3b})
            f->setCutoffFrequency(x3);
    }
    static inline double ap(F &f, int ch, double x) {
        double l, h;
        f.processSample(ch, x, l, h);
        return l + h;
    }
    inline void split(int ch, double x, double *b) {
        double lo, hi, hi2;
        s1.processSample(ch, x, lo, hi);
        b[0] = ap(a3, ch, ap(a2, ch, lo));
        s2.processSample(ch, hi, b[1], hi2);
        b[1] = ap(a3b, ch, b[1]);
        s3.processSample(ch, hi2, b[2], b[3]);
    }
};

// 24 dB/oct shelf: everything below the corner is raised or lowered, everything above is left alone. At zero gain it is
// exactly a wire, with no delay or phase shift. hinge: 0.5 centres the slope on the corner, 0 keeps the corner where
// the cut or boost starts.
struct Shelf {
    double g0 = 0.1, z1[2][2]{}, z2[2][2]{}, a1[2]{1, 1}, a2[2]{}, a3[2]{}, m1[2]{}, m2 = 0;
    void reset() {
        for (auto *z : {&z1, &z2})
            for (auto &a : *z)
                a[0] = a[1] = 0;
    }
    void corner(double f, double fs) { g0 = std::tan(juce::MathConstants<double>::pi * std::min(f, fs * 0.45) / fs); }
    inline void gain(double ln, double hinge = 0.5) {
        static constexpr double K[]{1.8477590650225735, 0.7653668647301796};
        const double h = std::exp(0.125 * ln), r = h * h, g = hinge == 0.5 ? g0 / h : hinge == 0 ? g0 : g0 / r;
        m2 = r * r - 1;
        for (int i = 0; i < 2; ++i) {
            a1[i] = 1 / (1 + g * (g + K[i]));
            a2[i] = g * a1[i];
            a3[i] = g * a2[i];
            m1[i] = K[i] * (r - 1);
        }
    }
    inline double tick(int ch, double x) {
        for (int i = 0; i < 2; ++i) {
            const double v3 = x - z2[i][ch], v1 = a1[i] * z1[i][ch] + a2[i] * v3,
                         v2 = z2[i][ch] + a2[i] * z1[i][ch] + a3[i] * v3;
            z1[i][ch] = 2 * v1 - z1[i][ch];
            z2[i][ch] = 2 * v2 - z2[i][ch];
            x += m1[i] * v1 + m2 * v2;
        }
        return x;
    }
};

// Sets the level of N bands without splitting the music. Gains are natural logs, so 0 is untouched.
template <int N> struct BandGain {
    Shelf s[N - 1];
    double top = 1;
    void reset() {
        for (auto &x : s)
            x.reset();
        top = 1;
    }
    void corners(const double *f, double fs) {
        for (int i = 0; i < N - 1; ++i)
            s[i].corner(f[i], fs);
    }
    inline void gains(const double *ln, double hinge = 0.5) {
        for (int i = 0; i < N - 1; ++i)
            s[i].gain(ln[i] - ln[i + 1], hinge);
        top = std::exp(ln[N - 1]);
    }
    inline double tick(int ch, double x) {
        for (auto &f : s)
            x = f.tick(ch, x);
        return x * top;
    }
};
constexpr double kLn = 0.11512925464970229; // dB to natural log
} // namespace dsp
