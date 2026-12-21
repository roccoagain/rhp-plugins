#pragma once
#include "Module.h"

namespace dsp {
struct DynEqMod : Mod {
    struct Band {
        Svf det[2], f[2];
        double env = 0;
        Coef k;
    } b[P::deqBands];
    int ph = 0;
    void prepare(double sr) override {
        fs = sr;
        reset();
    }
    void reset() override {
        for (auto &x : b)
            x = {};
        ph = 0;
    }
    void process(double *const *x, double *const *, int n, const float *p, Telemetry &t) override {
        for (int i = 0; i < P::deqBands; ++i) {
            const float *q = p + P::deq0 + i * P::dqStride;
            auto &bd = b[i];
            const double range = q[P::dqRange];
            if (q[P::dqOn] < 0.5f || std::abs(range) < 0.01) {
                bd = {};
                t.deq[(size_t)i] = 0;
                continue;
            }
            Coef d;
            d.set(BandPass, q[P::dqFreq], std::min(q[P::dqQ], 4.f), 0, fs);
            const double ca = coefMs(q[P::dqAtt], fs), cr = coefMs(q[P::dqRel], fs);
            double g = 0;
            for (int s = 0; s < n; ++s) {
                const double lv = std::max(std::abs(bd.det[0].tick(d, x[0][s])), std::abs(bd.det[1].tick(d, x[1][s])));
                bd.env += (lv - bd.env) * (lv > bd.env ? ca : cr);
                if (s % 16 == 0) {
                    g = std::copysign(std::min(std::abs(range), 0.7 * std::max(0.0, linToDb(bd.env) - q[P::dqThr])),
                                      range);
                    bd.k.set((int)q[P::dqType], q[P::dqFreq], q[P::dqQ], g, fs);
                }
                for (int ch = 0; ch < 2; ++ch)
                    x[ch][s] = bd.f[ch].tick(bd.k, x[ch][s]);
            }
            t.deq[(size_t)i] = (float)g;
        }
    }
};
} // namespace dsp
