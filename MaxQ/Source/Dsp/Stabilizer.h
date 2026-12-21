#pragma once
#include "Module.h"

namespace dsp {
// Adaptive EQ: measures 16 constant-Q bands and steers them toward a genre curve.
struct StabMod : Mod {
    static constexpr int N = 16;
    static double freq(int i) { return 40.0 * std::pow(1.5, i); }
    Coef det[N];
    Svf ds[N][2], fs_[N][2];
    double pw[N]{}, gain[N]{}, B[N][N]{};
    bool primed = false;
    void prepare(double sr) override {
        fs = sr;
        for (int j = 0; j < N; ++j)
            det[j].set(BandPass, freq(j), 2.0, 0, fs);
        for (int j = 0; j < N; ++j) {
            Coef c;
            c.set(P::Bell, freq(j), 2.0, 1, fs);
            for (int i = 0; i < N; ++i)
                B[i][j] = linToDb(c.mag(freq(i), fs));
        }
        reset();
    }
    void reset() override {
        for (int i = 0; i < N; ++i) {
            for (int c = 0; c < 2; ++c) {
                ds[i][c].reset();
                fs_[i][c].reset();
            }
            pw[i] = gain[i] = 0;
        }
        primed = false;
    }
    void process(double *const *x, double *const *, int n, const float *p, Telemetry &t) override {
        double e[N]{};
        for (int i = 0; i < N; ++i)
            for (int c = 0; c < 2; ++c)
                for (int s = 0; s < n; ++s) {
                    const double v = ds[i][c].tick(det[i], x[c][s]);
                    e[i] += v * v;
                }
        double tot = 0;
        for (double v : e)
            tot += v / n;
        if (tot > 1e-6) // hold correction through silence
        {
            const double c = primed ? ctl(n, 1000.0 * p[P::stSpeed] * 0.5) : 1.0;
            primed = true;
            for (int i = 0; i < N; ++i)
                pw[i] += (e[i] / n - pw[i]) * c;
        }
        double want[N], mean = 0, wsum = 0;
        const int genre = (int)p[P::stTarget];
        for (int i = 0; i < N; ++i) {
            const double w = freq(i) < 60 || freq(i) > 12000 ? 0.4 : 1.0;
            want[i] = primed ? P::targetDb(genre, freq(i)) - 10 * std::log10(pw[i] + 1e-10) : 0;
            mean += want[i] * w;
            wsum += w;
        }
        const double amt = p[P::stAmount] * 0.01, rng = p[P::stRange], cg = ctl(n, 120);
        for (int i = 0; i < N; ++i)
            want[i] = primed ? juce::jlimit(-rng, rng, (want[i] - mean / wsum) * amt) : 0;
        double sol[N];
        std::copy(want, want + N, sol);
        for (int it = 0; it < 3; ++it) // undo overlap between neighbouring filters
        {
            double r[N];
            for (int i = 0; i < N; ++i) {
                r[i] = want[i];
                for (int j = std::max(0, i - 4); j < std::min(N, i + 5); ++j)
                    r[i] -= B[i][j] * sol[j];
            }
            for (int i = 0; i < N; ++i)
                sol[i] = juce::jlimit(-rng, rng, sol[i] + 0.6 * r[i]);
        }
        for (int i = 0; i < N; ++i) {
            gain[i] += (sol[i] - gain[i]) * cg;
            t.stab[(size_t)i].store((float)gain[i], std::memory_order_relaxed);
            Coef k;
            k.set(P::Bell, freq(i), 2.0, gain[i], fs);
            for (int c = 0; c < 2; ++c)
                for (int s = 0; s < n; ++s)
                    x[c][s] = fs_[i][c].tick(k, x[c][s]);
        }
    }
};
} // namespace dsp
