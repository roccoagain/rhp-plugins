#pragma once
#include "Bands.h"
#include "Module.h"

namespace dsp {
struct DynMod : Mod {
    Crossover xo;
    BandGain<4> out;
    double ms[4]{}, gr[4]{};
    Smooth ga[4], mix;
    void prepare(double sr) override {
        fs = sr;
        xo.prepare(sr);
        reset();
    }
    void reset() override {
        xo.reset();
        out.reset();
        for (int i = 0; i < 4; ++i) {
            ms[i] = gr[i] = 0;
            ga[i] = {};
        }
        mix = {};
    }
    void process(double *const *x, double *const *, int n, const float *p, Telemetry &t) override {
        xo.set(p[P::dyX], p[P::dyX + 1], p[P::dyX + 2]);
        out.corners(xo.last, fs);
        const bool rms = p[P::dyRms] > 0.5f;
        const double wet = mix.step(p[P::dyMix] * 0.01, ctl(n)), cm = coefMs(8, fs);
        double ca[4], cr[4], mk[4];
        const float *q[4];
        for (int i = 0; i < 4; ++i) {
            q[i] = p + P::dy0 + i * P::dyStride;
            ca[i] = coefMs(q[i][P::dyAtt], fs);
            cr[i] = coefMs(q[i][P::dyRel], fs);
            mk[i] = ga[i].step(q[i][P::dyGain], ctl(n));
        }
        for (int s = 0; s < n; ++s) {
            double b[2][4], ln[4];
            xo.split(0, x[0][s], b[0]);
            xo.split(1, x[1][s], b[1]);
            for (int i = 0; i < 4; ++i) {
                const double pk = std::max(std::abs(b[0][i]), std::abs(b[1][i]));
                ms[i] += (pk * pk - ms[i]) * cm;
                const double lv = rms ? 4.3429448 * std::log(2 * ms[i] + 1e-12) : linToDb(pk);
                const double ov = lv - q[i][P::dyThr], sl = 1 - 1 / q[i][P::dyRatio];
                const double want = ov <= -3 ? 0 : ov >= 3 ? ov * sl : sl * (ov + 3) * (ov + 3) / 12;
                gr[i] += (want - gr[i]) * (want > gr[i] ? ca[i] : cr[i]);
                ln[i] = std::log(1 - wet +
                                 wet * dbToLin(mk[i] - gr[i])); // the same as mixing the squashed band with the dry one
            }
            out.gains(ln);
            for (int c = 0; c < 2; ++c)
                x[c][s] = out.tick(c, x[c][s]);
        }
        for (size_t i = 0; i < 4; ++i) {
            Telemetry::hold(t.dyn[i], (float)-gr[i]);
            t.note(Telemetry::trDyn, (float)gr[i]);
        }
    }
};
} // namespace dsp
