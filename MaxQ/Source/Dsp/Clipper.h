#pragma once
#include "Oversample.h"

namespace dsp {
// Shaves peaks above the threshold at 8x the host rate. Only the shaved-off part goes through the rate conversion, so
// everything under the knee is left exactly alone.
struct ClipMod : Mod {
    Over os;
    BandPeaks split;
    Smooth th, so, mix;
    void prepare(double sr) override {
        fs = sr;
        os.prepare(sr);
        split.prepare(sr);
        reset();
    }
    void reset() override {
        os.reset();
        split.reset();
        th = {};
        so = {};
        mix = {};
    }
    int latency() const override { return os.latency(); }
    void process(double *const *x, double *const *ref, int n, const float *p, Telemetry &t) override {
        const double c = ctl(n), T = dbToLin(th.step(p[P::cpThr], c)), soft = so.step(p[P::cpSoft] * 0.01, c),
                     wet = mix.step(p[P::cpMix] * 0.01, c), k = T * (1 - 0.8 * soft), room = T - k;
        for (size_t ch = 0; ch < 2; ++ch) {
            double m = 0;
            for (int s = 0; s < n; ++s) {
                m = std::max(m, std::abs(x[ch][s]));
                split.tick(ch, x[ch][s]);
            }
            Telemetry::hold(t.clipIn[ch], (float)m);
        }
        {
            const auto b = split.take();
            for (size_t k = 0; k < 3; ++k)
                Telemetry::hold(t.clipBand[k], b[k]);
        }
        double worst = 1;
        auto up = os.up(x, n);
        for (size_t ch = 0; ch < 2; ++ch) {
            auto *w = up.getChannelPointer(ch);
            for (size_t s = 0; s < up.getNumSamples(); ++s) {
                const double a = std::abs(w[s]), v = w[s];
                w[s] = 0;
                if (a <= k)
                    continue;
                const double y = room > 1e-6 ? k + room * std::tanh((a - k) / room) : T;
                worst = std::min(worst, 1 + (y / a - 1) * wet);
                w[s] = (std::copysign(y, v) - v) * wet;
            }
        }
        os.add(x, ref, n);
        Telemetry::hold(t.clip, (float)linToDb(worst));
        t.note(Telemetry::trClip, (float)linToDb(worst));
    }
};
} // namespace dsp
