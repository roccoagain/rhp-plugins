#pragma once
#include "Bands.h"
#include "Module.h"
#include "Shaper.h"

namespace dsp {
struct LowEndMod : Mod {
    juce::dsp::LinkwitzRileyFilter<double> xo;
    BandGain<2> out;
    Shaper sh;
    double pk = 0, rms = 0, gr = 0;
    Smooth bal, f;
    void prepare(double sr) override {
        fs = sr;
        xo.prepare({sr, kChunk, 2});
        sh.setup(sr, 6, 60, 90);
        reset();
    }
    void reset() override {
        xo.reset();
        out.reset();
        sh.reset();
        pk = rms = gr = 0;
        bal = {};
        f = {};
    }
    void process(double *const *x, double *const *, int n, const float *p, Telemetry &t) override {
        const double fc = f.step(p[P::leFreq], ctl(n));
        xo.setCutoffFrequency(fc);
        out.corners(&fc, fs);
        const double b = bal.step(p[P::leBalance], ctl(n)), pu = p[P::lePunch] * 0.012, su = p[P::leSustain] * 0.012,
                     pc = p[P::lePeak] * 0.01;
        const double cp = coefMs(2, fs), cr = coefMs(90, fs), cm = coefMs(400, fs);
        double g = 0;
        for (int s = 0; s < n; ++s) {
            double lo[2], hi;
            for (int c = 0; c < 2; ++c)
                xo.processSample(c, x[c][s], lo[c], hi);
            const double lv = std::max(std::abs(lo[0]), std::abs(lo[1]));
            pk += (lv - pk) * (lv > pk ? cp : cr);
            rms += (lv * lv - rms) * cm;
            const double over = linToDb(pk) - (4.343 * std::log(rms + 1e-9) + 9.0 - 6.0 * pc);
            gr += ((rms > 1e-8 ? std::min(9.0, std::max(0.0, over) * pc) : 0) - gr) * cp;
            g = b + sh.gainDb(lv, pu, su) - gr;
            const double ln[]{g * kLn, 0};
            out.gains(ln);
            for (int c = 0; c < 2; ++c)
                x[c][s] = out.tick(c, x[c][s]);
        }
        Telemetry::hold(t.low, (float)(g));
    }
};
} // namespace dsp
