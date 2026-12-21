#pragma once
#include "Bands.h"
#include "Module.h"
#include "Shaper.h"

namespace dsp {
struct ImpactMod : Mod {
    Crossover xo;
    BandGain<4> out;
    Shaper sh[4];
    double spd = 0;
    void prepare(double sr) override {
        fs = sr;
        xo.prepare(sr);
        xo.set(120, 1000, 6000);
        out.corners(xo.last, sr);
        spd = 0;
        reset();
    }
    void reset() override {
        xo.reset();
        out.reset();
        for (auto &s : sh)
            s.reset();
    }
    void process(double *const *x, double *const *, int n, const float *p, Telemetry &t) override {
        if (spd != p[P::imSpeed]) {
            spd = p[P::imSpeed];
            const double a[]{5, 2, 1, 0.5}, s[]{50, 35, 25, 18}, r[]{90, 70, 50, 40};
            for (int b = 0; b < 4; ++b)
                sh[b].setup(fs, a[b], s[b] * spd, r[b] * spd);
        }
        double g[4]{};
        for (int s = 0; s < n; ++s) {
            double b[2][4];
            xo.split(0, x[0][s], b[0]);
            xo.split(1, x[1][s], b[1]);
            double ln[4];
            for (int i = 0; i < 4; ++i) {
                g[i] = sh[i].gainDb(std::max(std::abs(b[0][i]), std::abs(b[1][i])), p[P::imAmt + i] * 0.01, 0);
                ln[i] = g[i] * kLn;
            }
            out.gains(ln);
            for (int c = 0; c < 2; ++c)
                x[c][s] = out.tick(c, x[c][s]);
        }
        for (size_t i = 0; i < 4; ++i)
            Telemetry::hold(t.impact[i], (float)g[i]);
    }
};
} // namespace dsp
