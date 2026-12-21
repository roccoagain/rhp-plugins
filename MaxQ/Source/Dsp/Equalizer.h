#pragma once
#include "Module.h"

namespace dsp {
struct EqMod : Mod {
    struct Band {
        Svf f[2][2];
        Smooth fr, ga, q;
    } b[P::eqBands];
    void prepare(double sr) override {
        fs = sr;
        reset();
    }
    void reset() override {
        for (auto &x : b)
            x = {};
    }
    void process(double *const *x, double *const *, int n, const float *p, Telemetry &) override {
        const double c = ctl(n);
        for (int i = 0; i < P::eqBands; ++i) {
            const float *q = p + P::eq0 + i * P::eqStride;
            auto &bd = b[i];
            if (q[P::eqOn] < 0.5f) {
                bd = {};
                continue;
            }
            const int type = (int)q[P::eqType], chan = (int)q[P::eqChan];
            const double f = std::exp(bd.fr.step(std::log(q[P::eqFreq]), c)), g = bd.ga.step(q[P::eqGain], c),
                         Q = bd.q.step(q[P::eqQ], c);
            const bool cut = type == P::LowCut || type == P::HighCut;
            Coef k[2];
            if (cut) {
                double qa, qb;
                cutQs(Q, qa, qb);
                k[0].set(type, f, qa, 0, fs);
                k[1].set(type, f, qb, 0, fs);
            } else
                k[0].set(type, f, Q, g, fs);
            auto run = [&](int ch, double v) {
                v = bd.f[ch][0].tick(k[0], v);
                return cut ? bd.f[ch][1].tick(k[1], v) : v;
            };
            if (chan == 0) {
                for (int ch = 0; ch < 2; ++ch)
                    for (int s = 0; s < n; ++s)
                        x[ch][s] = run(ch, x[ch][s]);
            } else
                for (int s = 0; s < n; ++s) {
                    double m = 0.5 * (x[0][s] + x[1][s]), d = 0.5 * (x[0][s] - x[1][s]);
                    if (chan == 1)
                        m = run(0, m);
                    else
                        d = run(1, d);
                    x[0][s] = m + d;
                    x[1][s] = m - d;
                }
        }
    }
};
} // namespace dsp
