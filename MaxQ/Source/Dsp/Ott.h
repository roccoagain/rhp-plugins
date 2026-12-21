#pragma once
#include "Bands.h"
#include "Module.h"

namespace dsp {
// Over-the-top: three bands squashed from above and lifted from below. Splits, thresholds, ratios, times and gains are
// those of Ableton's OTT preset. Each band is matched to its dry level, mostly on its own and partly with the whole
// mix: Mix then adds density and a little of OTT's brightness, instead of tipping a finished mix into harshness.
struct OttMod : Mod {
    using F = juce::dsp::LinkwitzRileyFilter<double>;
    F lo, hi;
    BandGain<3> out3;
    double ms[3]{}, gd[3]{}, wt[3]{}, sum[3]{}, mk[3]{1, 1, 1},
        loud = 0, usual = 0; // wt, sum: energy in and out, counting loud passages most, so a drop is matched at once
                             // after a quiet intro
    Smooth mix;
    void prepare(double sr) override {
        fs = sr;
        for (auto *f : {&lo, &hi})
            f->prepare({sr, kChunk, 2});
        const double x[]{88.3, 2500};
        lo.setCutoffFrequency(x[0]);
        hi.setCutoffFrequency(x[1]);
        out3.corners(x, sr);
        reset();
    }
    void reset() override {
        for (auto *f : {&lo, &hi})
            f->reset();
        out3.reset();
        for (int i = 0; i < 3; ++i) {
            ms[i] = gd[i] = wt[i] = sum[i] = 0;
            mk[i] = 1;
        }
        mix = {};
        loud = usual = 0;
    }
    static double knee(double over) { return over <= -3 ? 0 : over >= 3 ? over : (over + 3) * (over + 3) / 12; }
    void process(double *const *x, double *const *, int n, const float *p, Telemetry &t) override {
        static constexpr double above[]{-33.75, -30.25, -35.5}, below[]{-40.75, -41.75, -40.75},
            down[]{0.985, 0.985, 1.0}, out[]{10.3, 5.7, 10.3}, at[]{47.8, 22.4, 13.5}, rl[]{282, 282, 132};
        constexpr double in = 5.2, up = 0.76;
        const double time = p[P::otTime] * 0.01, au = p[P::otUp] * 0.01, ad = p[P::otDown] * 0.01,
                     wet = mix.step(p[P::otMix] * 0.01, ctl(n)), cm = coefMs(10, fs);
        double ca[3], cr[3], si[3]{}, so[3]{}, mk0[3], tw = 0, ts = 0;
        for (int i = 0; i < 3; ++i) {
            ca[i] = coefMs(at[i] * time, fs);
            cr[i] = coefMs(rl[i] * time, fs);
        }
        for (int i = 0; i < 3; ++i) {
            tw += wt[i];
            ts += sum[i];
            mk0[i] = mk[i];
        }
        const bool drop = loud > 6 * usual; // much louder than the last few seconds
        if (tw > 1e-13 && ts > 0)
            for (int i = 0; i < 3; ++i) {
                const double all = tw / ts, own = wt[i] > 1e-16 && sum[i] > 1e-18 ? wt[i] / sum[i] : all;
                mk[i] += (juce::jlimit(0.05, 12.0, std::sqrt(std::pow(own, 0.75) * std::pow(all, 0.25))) - mk[i]) *
                         ctl(n, 60);
            }
        for (int s = 0; s < n; ++s) {
            double b[2][3], ln[3];
            for (int c = 0; c < 2; ++c) {
                double r;
                lo.processSample(c, x[c][s], b[c][0], r);
                hi.processSample(c, r, b[c][1], b[c][2]);
            }
            for (int i = 0; i < 3; ++i) {
                const double e = std::max(b[0][i] * b[0][i], b[1][i] * b[1][i]);
                ms[i] += (e - ms[i]) * cm;
                const double lv = 4.3429448 * std::log(2 * ms[i] + 1e-12) + in;
                const double lift = std::min(24.0, up * knee(below[i] - lv)) *
                                    juce::jlimit(0.0, 1.0, (lv + 85) / 15); // noise floors are left alone
                const double want = au * lift - ad * down[i] * knee(lv - above[i]);
                gd[i] += (want - gd[i]) * (want < gd[i] ? ca[i] : cr[i]);
                const double g = dbToLin(gd[i] + in + out[i]), m = mk0[i] + (mk[i] - mk0[i]) * (s + 1.0) / n;
                const double pw = b[0][i] * b[0][i] + b[1][i] * b[1][i];
                si[i] += pw;
                const double fair = drop ? std::min(g, dbToLin(want + in + out[i] + 3)) : g;
                so[i] += pw * fair *
                         fair; // the first hit of a drop, still turned up from the quiet part, must not skew the match
                ln[i] = std::log(1 - wet + wet * g * m);
            }
            out3.gains(ln);
            for (int c = 0; c < 2; ++c)
                x[c][s] = out3.tick(c, x[c][s]);
        }
        const double now = (si[0] + si[1] + si[2]) / n;
        loud += (now - loud) * ctl(n, now > loud ? 20 : 400);
        usual += (loud - usual) * ctl(n, 3000);
        if (now > 1e-6) {
            const double k = ctl(n, 1500);
            for (int i = 0; i < 3; ++i) {
                wt[i] += (si[i] / n * loud - wt[i]) * k;
                sum[i] += (so[i] / n * loud - sum[i]) * k;
            }
        } // hold through silence
        for (size_t i = 0; i < 3; ++i)
            t.ott[i].store((float)linToDb(1 - wet + wet * dbToLin(gd[i] + in + out[i]) * mk[i]),
                           std::memory_order_relaxed);
        for (auto &o : t.ott)
            t.note(Telemetry::trOtt, o.load(std::memory_order_relaxed));
    }
};
} // namespace dsp
