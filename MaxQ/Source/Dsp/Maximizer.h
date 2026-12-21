#pragma once
#include "Bands.h"
#include "Module.h"
#include "Peaks.h"
#include "Shaper.h"

namespace dsp {
struct MaxMod : Mod {
    Crossover xo;
    GainHold band[4], lim[2];
    Delay pre, post, rd;
    BandGain<4> out;
    Smooth split;
    int W = 144;
    TruePeak tp[2];
    Shaper sh;
    Smooth drive, ceil;
    void prepare(double sr) override {
        fs = sr;
        W = juce::roundToInt(sr * 0.003);
        xo.prepare(sr);
        xo.set(150, 1200, 6000);
        out.corners(xo.last, sr);
        for (auto &g : band)
            g.prepare(W);
        for (auto &g : lim)
            g.prepare(W);
        pre.prepare(W);
        rd.prepare(TruePeak::D + W);
        post.prepare(TruePeak::D + W);
        sh.setup(sr, 1, 30, 60);
        reset();
    }
    void reset() override {
        xo.reset();
        for (auto &g : band)
            g.reset();
        for (auto &g : lim)
            g.reset();
        pre.reset();
        post.reset();
        rd.reset();
        out.reset();
        split = {};
        for (auto &t : tp)
            t.reset();
        sh.reset();
        drive = {};
        ceil = {};
    }
    int latency() const override { return W + TruePeak::D + W; }
    void process(double *const *x, double *const *ref, int n, const float *p, Telemetry &t) override {
        const double c = ctl(n), ce = dbToLin(ceil.step(p[P::mxCeil], c)),
                     dr = dbToLin(drive.step(-p[P::mxThr], c)) * ce;
        const bool multi = p[P::mxMode] > 0.5f, inter = p[P::mxTP] > 0.5f;
        const double det = ce * (inter ? 0.975 : 1.0); // 0.22 dB margin for the interpolator's own error
        const double rel = 15.0 * std::pow(2.0, p[P::mxChar] * 0.6), cr = coefMs(rel, fs), cs = coefMs(rel * 8, fs),
                     ind = p[P::mxIndep] * 0.01, te = p[P::mxTrans] * 0.008, mb = split.step(multi ? 1 : 0, c);
        const double slower[]{4, 2, 1, 1};
        double br[4], bs[4];
        for (int i = 0; i < 4; ++i) {
            br[i] = coefMs(rel * slower[i], fs);
            bs[i] = coefMs(rel * 8 * slower[i], fs);
        } // the lower bands let go more slowly, so deep bass is not distorted
        double worst = 1, bg[4]{1, 1, 1, 1};
        for (int s = 0; s < n; ++s) {
            double y[2]{x[0][s] * dr, x[1][s] * dr};
            double sp[2][4];
            xo.split(0, y[0], sp[0]);
            xo.split(1, y[1], sp[1]);
            double clean[2]{y[0], y[1]};
            pre.tick(clean[0], clean[1]);
            double ln[4];
            for (int i = 0; i < 4; ++i) {
                const double pk = std::max(std::abs(sp[0][i]), std::abs(sp[1][i])), th = ce * 0.63;
                const double g = band[i].tick(pk > th ? th / pk : 1.0, br[i], bs[i]);
                bg[i] = std::min(bg[i], g);
                ln[i] = std::log(1 + (g - 1) * mb); // in wideband mode the bands stay at zero gain
            }
            out.gains(ln);
            double rf[2]{clean[0], clean[1]}, v[2]{out.tick(0, clean[0]), out.tick(1, clean[1])};
            rd.tick(rf[0], rf[1]);
            ref[0][s] = rf[0];
            ref[1][s] = rf[1];
            const double em = dbToLin(sh.gainDb(std::max(std::abs(v[0]), std::abs(v[1])), te, 0));
            v[0] *= em;
            v[1] *= em;
            double need[2];
            for (int ch = 0; ch < 2; ++ch) {
                const double pk = tp[ch].tick(v[ch], inter);
                need[ch] = pk > det ? det / pk : 1.0;
            }
            const double link = std::min(need[0], need[1]);
            post.tick(v[0], v[1]);
            for (int ch = 0; ch < 2; ++ch) {
                const double g = lim[ch].tick(link + (need[ch] - link) * ind, cr, cs);
                worst = std::min(worst, g);
                x[ch][s] = juce::jlimit(-ce, ce, v[ch] * g);
            }
        }
        Telemetry::hold(t.limGR, (float)linToDb(worst));
        t.note(Telemetry::trLimit, (float)linToDb(worst));
        for (size_t i = 0; i < 4; ++i)
            t.lim[i] = multi ? (float)linToDb(bg[i]) : 0.f;
    }
};
} // namespace dsp
