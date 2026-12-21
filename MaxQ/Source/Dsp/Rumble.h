#pragma once
#include "Bands.h"
#include "Module.h"

namespace dsp {
// Ring modulation keyed by the bass: while the bass sounds, everything between two dividers is multiplied by it.
// The bass itself and the top end pass through untouched.
struct RumbleMod : Mod {
    using F = juce::dsp::LinkwitzRileyFilter<double>;
    F lo, hi, kf;
    BandGain<3> fade;
    Smooth f1, f2, am;
    double pk = 0, e = 0;
    const double *key = nullptr; // key: latency-aligned sidechain, or null when none is routed
    void prepare(double sr) override {
        fs = sr;
        for (auto *f : {&lo, &hi, &kf})
            f->prepare({sr, kChunk, 2});
        reset();
    }
    void reset() override {
        for (auto *f : {&lo, &hi, &kf})
            f->reset();
        fade.reset();
        f1 = {};
        f2 = {};
        am = {};
        pk = e = 0;
    }
    void process(double *const *x, double *const *, int n, const float *p, Telemetry &t) override {
        const double c = ctl(n), a = f1.step(p[P::rbBelow], c), b = std::min(f2.step(p[P::rbTop], c), fs * 0.45),
                     amt = am.step(p[P::rbAmount] * 0.01, c);
        lo.setCutoffFrequency(a);
        kf.setCutoffFrequency(a);
        hi.setCutoffFrequency(b);
        const double edge[]{a, b};
        fade.corners(edge, fs);
        const bool side = p[P::rbSource] > 0.5f;
        const double thr = p[P::rbThr], grit = p[P::rbGrit] * 0.01, g = 1 + 9 * grit * grit, gn = 1 / std::tanh(g);
        const double ca = coefMs(2, fs), cr = coefMs(p[P::rbRel], fs), ce = coefMs(4, fs);
        const int w = t.pos.load(std::memory_order_relaxed);
        double top = 0, loud = 0;
        for (int s = 0; s < n; ++s) {
            double l[2], m[2], h;
            for (int ch = 0; ch < 2; ++ch) {
                double r;
                lo.processSample(ch, x[ch][s], l[ch], r);
                hi.processSample(ch, r, m[ch], h);
            }
            double kl, kh;
            kf.processSample(0, key ? key[s] : 0.0, kl, kh);
            const double bass = side ? kl : 0.5 * (l[0] + l[1]), lv = std::abs(bass);
            loud = std::max(loud, lv);
            pk += (lv - pk) * (lv > pk ? ca : cr);
            e += (juce::jlimit(0.0, 1.0, (linToDb(pk) - thr) / 6) - e) * ce;
            double car = juce::jlimit(-1.0, 1.0, bass / std::max(pk, 1e-6));
            car += (std::tanh(car * g) * gn - car) * std::min(1.0, grit * 10);
            // Below half depth this is a tremble; above it the original fades and only the ring products are left.
            // Loudness stays put.
            const double d = amt * e, norm = 1 / std::sqrt((1 - d) * (1 - d) + d * d * (0.5 + 0.35 * grit)),
                         ring = d * car * norm, k = (1 - d) * norm + ring;
            top = std::max(top, d);
            // The original is faded in place and the ring products are added on top, so the track is untouched whenever
            // the bass is silent.
            const double ln[]{0, std::log(std::max(0.03, (1 - d) * norm)), 0};
            fade.gains(ln, 0);
            for (int ch = 0; ch < 2; ++ch)
                x[ch][s] = fade.tick(ch, x[ch][s]) + m[ch] * ring;
            const auto q = (size_t)((w + s) % Telemetry::ring);
            t.car[q].store((float)(car * e), std::memory_order_relaxed);
            t.body[q].store((float)(0.5 * (m[0] + m[1]) * k), std::memory_order_relaxed);
        }
        Telemetry::hold(t.rumble, (float)top);
        t.note(Telemetry::trRumble, (float)top);
        t.note(Telemetry::trBass, (float)loud);
    }
};
} // namespace dsp
