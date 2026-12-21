#pragma once
#include "Bands.h"
#include "Module.h"

namespace dsp {
struct ImagerMod : Mod {
    Shelf sh[3];
    Smooth w[4], st;
    std::vector<double> dl;
    int pos = 0;
    Svf hp;
    Coef hk;
    void prepare(double sr) override {
        fs = sr;
        dl.assign((size_t)(sr * 0.0113), 0.0);
        hk.set(P::LowCut, 250, 0.7, 0, sr);
        reset();
    }
    void reset() override {
        for (auto &x : sh)
            x.reset();
        for (auto &x : w)
            x = {};
        st = {};
        std::fill(dl.begin(), dl.end(), 0.0);
        pos = 0;
        hp.reset();
    }
    void process(double *const *x, double *const *, int n, const float *p, Telemetry &) override {
        double g[4], edge[3];
        Crossover::order(p[P::igX], p[P::igX + 1], p[P::igX + 2], edge);
        const double c = ctl(n), sz = st.step(p[P::igStereoize] * 0.006, c);
        const double all = p[P::igAll] * 0.01, lean[]{0, 0.1, 0.4, 1}; // the one-knob width: widening leans on the top,
                                                                       // where it does not smear; narrowing is even
        for (int i = 0; i < 4; ++i)
            g[i] = std::max(0.0, 1 + w[i].step(p[P::igWidth + i] * 0.01 + all * (all > 0 ? lean[i] : 1), c));
        // Only the sides are shaped; the middle, and so the mono mix, is never touched.
        auto safe = [&](int i) { return std::max(g[i], 1e-3); };
        const double top = g[0] + g[1] + g[2] + g[3] < 1e-6 ? 0 : safe(3);
        for (int i = 0; i < 3; ++i) {
            const double ln = std::log(safe(i) / safe(i + 1));
            sh[i].corner(edge[i], fs);
            sh[i].gain(ln, ln < 0 ? 0 : 1);
        }
        for (int s = 0; s < n; ++s) {
            const double M = 0.5 * (x[0][s] + x[1][s]);
            double D = 0.5 * (x[0][s] - x[1][s]);
            for (auto &f : sh)
                D = f.tick(0, D);
            double S = hp.tick(hk, dl[(size_t)pos]) * sz;
            dl[(size_t)pos] = M;
            pos = (pos + 1) % (int)dl.size();
            S += D * top;
            x[0][s] = M + S;
            x[1][s] = M - S;
        }
    }
};
} // namespace dsp
