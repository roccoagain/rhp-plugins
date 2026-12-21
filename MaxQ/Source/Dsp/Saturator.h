#pragma once
#include "Bands.h"
#include "Oversample.h"

namespace dsp {
struct SaturatorMod : Mod {
    // Each band is bent on its own, and only the new harmonics are added to the mix: the tone balance and timing stay
    // as they were.
    Over os;
    double bb[2][4]{}, db[2][4]{};
    Crossover xo;
    Smooth am[4], mix, dv;
    double hx[2]{}, hy[2]{}, ei = 0, eo = 0, mk = 1;
    void prepare(double sr) override {
        fs = sr;
        os.prepare(sr);
        xo.prepare(sr * os.times);
        reset();
    }
    void reset() override {
        os.reset();
        xo.reset();
        for (auto &a : am)
            a = {};
        mix = {};
        dv = {};
        ei = eo = 0;
        mk = 1;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 4; ++i)
                bb[c][i] = db[c][i] = 0;
        hx[0] = hx[1] = hy[0] = hy[1] = 0;
    }
    int latency() const override { return os.latency(); }
    static inline double shape(int mode, double x, double g) {
        switch (mode) {
        case 0:
            return std::tanh(x * g) / g; // Tape: smooth odd
        case 1: {
            const double u = x * g;
            return (u > 0 ? std::tanh(u) : std::tanh(0.6 * u) / 0.6) / g;
        } // Tube: odd + even
        case 2: {
            const double u = x * g;
            return (u + 0.35 * u * u / (1 + u * u)) / g;
        } // Warm: mostly even
        default: {
            const double u = x * g;
            return u / (1 + std::abs(u)) / g;
        } // Retro: dense odd
        }
    }
    void process(double *const *x, double *const *ref, int n, const float *p, Telemetry &) override {
        const double c = ctl(n), wet = mix.step(p[P::exMix] * 0.01, c);
        const int mode = (int)p[P::exMode];
        double g[4], on[4];
        for (int i = 0; i < 4; ++i) {
            const double a = am[i].step(p[P::exAmt + i] * 0.01, c);
            g[i] = 0.25 + 7.75 * a * a;
            on[i] = std::min(1.0, a * 10);
        }
        // Drive saturates the whole mix after the bands. Its level is matched to what went in, so more drive is not
        // just louder or quieter.
        const double da = dv.step(p[P::exDrive] * 0.01, c), dg = 0.25 + 7.75 * da * da, don = std::min(1.0, da * 10),
                     mk0 = mk;
        double si = 0, so = 0;
        if (don > 0 && ei > 1e-9 && eo > 1e-9)
            mk += (juce::jlimit(0.5, 2.0, std::sqrt(ei / eo)) - mk) * ctl(n, 50);
        else if (don <= 0) {
            mk = 1;
            ei = eo = 0;
        }
        auto up = os.up(x, n);
        xo.set(p[P::exX], p[P::exX + 1], p[P::exX + 2]);
        const double r = 1 - 2 * juce::MathConstants<double>::pi * 5 / (fs * os.times);
        const double kc = coefMs(50, fs * os.times);
        for (int ch = 0; ch < 2; ++ch) {
            auto *w = up.getChannelPointer((size_t)ch);
            auto &e = bb[ch];
            auto &q = db[ch];
            double cut[4]{}; // cut: how much of the original note each band's curve takes away, which is put back
            for (size_t s = 0; s < up.getNumSamples(); ++s) {
                double b[4];
                xo.split(ch, w[s], b);
                if (s % (size_t)os.times == 0)
                    for (int i = 0; i < 4; ++i)
                        cut[i] = e[i] > 1e-12 ? q[i] / e[i] : 0;
                double diff = 0;
                const double sum = w[s];
                for (int i = 0; i < 4; ++i) {
                    const double h = shape(mode, b[i], g[i]) - b[i];
                    e[i] += (b[i] * b[i] - e[i]) * kc;
                    q[i] += (h * b[i] - q[i]) * kc;
                    diff += (h - cut[i] * b[i]) * on[i];
                }
                if (don > 0) {
                    const double v = sum + diff, u = v + (shape(mode, v, dg) - v) * don,
                                 m = mk0 + (mk - mk0) * (double)s / (double)up.getNumSamples();
                    si += v * v;
                    so += u * u;
                    diff = u * (1 + (m - 1) * don) - sum;
                }
                const double y = diff - hx[ch] + r * hy[ch];
                hx[ch] = diff;
                hy[ch] = y; // DC blocker on harmonics only
                w[s] = y * wet;
            }
        }
        os.add(x, ref, n);
        if (don > 0) {
            const double k = ctl(n, 300), N = 2.0 * os.times * n;
            ei += (si / N - ei) * k;
            eo += (so / N - eo) * k;
        }
    }
};
} // namespace dsp
