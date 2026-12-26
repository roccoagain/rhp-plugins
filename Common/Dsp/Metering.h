#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <juce_core/juce_core.h>

// Meters any plugin can use. They only listen: feed them samples with tick(), then read the numbers.
namespace dsp {
// Multiplies two lists and adds it all up. The compiler may not reorder a plain sum of floats, so it would do them one
// at a time. Sixteen separate sums let it use the vector unit. N is a multiple of 16.
template <int N> inline float dot(const float *a, const float *b) {
    static_assert(N % 16 == 0);
    float sums[16]{};
    for (int k = 0; k < N; k += 16)
        for (int j = 0; j < 16; ++j)
            sums[j] += a[k + j] * b[k + j];
    float all = 0;
    for (float s : sums)
        all += s;
    return all;
}

// 8x inter-sample peak estimator (64 taps/phase). Output refers to the input 32 samples ago.
struct TruePeak {
    static constexpr int T = 64, D = 32;
    using Taps = std::array<std::array<float, T>, 7>;
    float hist[2 * T]{};
    int w = 0, age = 0;
    float held = 0; // at least as high as every sample in hist
    static const Taps &taps() {
        static const auto t = [] {
            Taps a{};
            const double pi = juce::MathConstants<double>::pi;
            for (int p = 0; p < 7; ++p)
                for (int k = 0; k < T; ++k) {
                    const double u = k - D + (p + 1) * 0.125;
                    const double win = std::abs(u) < D ? std::cos(pi * u / T) : 0;
                    a[(size_t)p][(size_t)k] = (float)(std::sin(pi * u) / (pi * u) * win);
                }
            return a;
        }();
        return t;
    }
    // The most the peak between samples can be above the samples around it.
    static float most() {
        static const float m = [] {
            float top = 1;
            for (auto &t : taps()) {
                float sum = 0;
                for (float x : t)
                    sum += std::abs(x);
                top = std::max(top, sum);
            }
            return top * 1.001f;
        }();
        return m;
    }
    void reset() {
        std::fill(std::begin(hist), std::end(hist), 0.f);
        w = age = 0;
        held = 0;
    }
    // known: a peak already found. Where the sound cannot get above it, only the sample itself is looked at.
    inline double tick(double x, double known = 0) {
        w = (w + T - 1) % T;
        hist[w] = hist[w + T] = (float)x;
        const float *h = hist + w, now = std::abs((float)x);
        if (now >= held) {
            held = now;
            age = 0;
        } else if (++age >= T) {
            held = 0;
            for (int k = 0; k < T; ++k)
                held = std::max(held, std::abs(h[k]));
            age = 0;
        }
        float m = std::abs(h[D]);
        if (held * most() > known)
            for (auto &t : taps())
                m = std::max(m, std::abs(dot<T>(t.data(), h)));
        return m;
    }
};

// Peak level of bass, mids and highs, for colouring waveforms. It only listens; the sound never passes through it.
struct BandPeaks {
    static constexpr double lowTop = 150, midTop = 2500;
    struct Cut { // 12 dB/oct, trapezoidal state-variable (A. Simper topology)
        double a1 = 1, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0;
        void set(bool keepHighs, double f, double sr) {
            const double g = std::tan(juce::MathConstants<double>::pi * std::min(f, sr * 0.49) / sr), k = 1 / 0.7071;
            m0 = keepHighs ? 1 : 0;
            m1 = keepHighs ? -k : 0;
            m2 = keepHighs ? -1 : 1;
            a1 = 1 / (1 + g * (g + k));
            a2 = g * a1;
            a3 = g * a2;
        }
    };
    struct State {
        double z1 = 0, z2 = 0;
        inline double tick(const Cut &c, double x) {
            const double v3 = x - z2, v1 = c.a1 * z1 + c.a2 * v3, v2 = z2 + c.a2 * z1 + c.a3 * v3;
            z1 = 2 * v1 - z1;
            z2 = 2 * v2 - z2;
            return c.m0 * x + c.m1 * v1 + c.m2 * v2;
        }
    };
    Cut lp, hp, mlo, mhi;
    std::array<std::array<State, 2>, 2> lo{}, hi{}, ma{}, mb{};
    std::array<float, 3> pk{};
    void prepare(double sr) {
        lp.set(false, lowTop, sr);
        hp.set(true, midTop, sr);
        mlo.set(true, lowTop, sr);
        mhi.set(false, midTop, sr);
        reset();
    }
    void reset() {
        lo = {};
        hi = {};
        ma = {};
        mb = {};
        pk = {};
    }
    void tick(size_t ch, double x) {
        const double l = lo[ch][1].tick(lp, lo[ch][0].tick(lp, x)), h = hi[ch][1].tick(hp, hi[ch][0].tick(hp, x)),
                     m = mb[ch][1].tick(
                         mhi, mb[ch][0].tick(
                                  mhi, ma[ch][1].tick(mlo, ma[ch][0].tick(mlo, x)))); // filtered, not x - l - h: phase
                                                                                      // shift would leak bass into it
        pk[0] = std::max(pk[0], (float)std::abs(l));
        pk[1] = std::max(pk[1], (float)std::abs(m));
        pk[2] = std::max(pk[2], (float)std::abs(h));
    }
    std::array<float, 3> take() {
        const auto r = pk;
        pk = {};
        return r;
    }
};

// ITU-R BS.1770 / EBU R128 loudness
struct Loudness {
    struct Bq {
        double b0, b1, b2, a1, a2, z1[2]{}, z2[2]{};
        inline double tick(int c, double x) {
            const double y = b0 * x + z1[c];
            z1[c] = b1 * x - a1 * y + z2[c];
            z2[c] = b2 * x - a2 * y;
            return y;
        }
    } pre{}, rlb{};
    double fs = 48000, acc = 0;
    int hop = 4800, cnt = 0;
    std::array<double, 30> h{};
    int hi = 0;
    long long hops = 0;
    std::array<double, 900> binE{};
    std::array<long long, 900> binN{};
    double M = -100, S = -100, I = -100;
    void prepare(double sr) {
        fs = sr;
        hop = juce::roundToInt(sr * 0.1);
        const double pi = juce::MathConstants<double>::pi;
        {
            const double K = std::tan(pi * 1681.974450955533 / fs), Q = 0.7071752369554196,
                         Vh = std::pow(10.0, 3.999843853973347 / 20), Vb = std::pow(Vh, 0.4996667741545416),
                         a0 = 1 + K / Q + K * K;
            pre.b0 = (Vh + Vb * K / Q + K * K) / a0;
            pre.b1 = 2 * (K * K - Vh) / a0;
            pre.b2 = (Vh - Vb * K / Q + K * K) / a0;
            pre.a1 = 2 * (K * K - 1) / a0;
            pre.a2 = (1 - K / Q + K * K) / a0;
        }
        {
            const double K = std::tan(pi * 38.13547087602444 / fs), Q = 0.5003270373238773, a0 = 1 + K / Q + K * K;
            rlb.b0 = 1;
            rlb.b1 = -2;
            rlb.b2 = 1;
            rlb.a1 = 2 * (K * K - 1) / a0;
            rlb.a2 = (1 - K / Q + K * K) / a0;
        }
        reset();
    }
    void reset() {
        for (auto *f : {&pre, &rlb}) {
            f->z1[0] = f->z1[1] = f->z2[0] = f->z2[1] = 0;
        }
        acc = 0;
        cnt = 0;
        h.fill(0);
        hops = 0;
        hi = 0;
        M = S = -100;
        resetI();
    }
    void resetI() {
        binE.fill(0);
        binN.fill(0);
        I = -100;
    }
    static double lufs(double e) { return e > 1e-12 ? -0.691 + 10 * std::log10(e) : -100; }
    inline void tick(double l, double r) {
        const double a = rlb.tick(0, pre.tick(0, l)), b = rlb.tick(1, pre.tick(1, r));
        acc += a * a + b * b;
        if (++cnt < hop)
            return;
        h[(size_t)hi] = acc / hop;
        hi = (hi + 1) % 30;
        acc = 0;
        cnt = 0;
        ++hops;
        auto mean = [&](int n) {
            double s = 0;
            for (int i = 1; i <= n; ++i)
                s += h[(size_t)((hi + 30 - i) % 30)];
            return s / n;
        };
        const double e = mean(4);
        M = lufs(e);
        S = lufs(mean((int)juce::jlimit(4LL, 30LL, hops)));
        if (hops < 4 || M <= -70)
            return;
        const auto bin = (size_t)juce::jlimit(0, 899, (int)((M + 70) * 10));
        binE[bin] += e;
        ++binN[bin];
        auto gated = [&](size_t from) {
            double s = 0;
            long long n = 0;
            for (size_t i = from; i < 900; ++i) {
                s += binE[i];
                n += binN[i];
            }
            return n ? lufs(s / (double)n) : -100.0;
        };
        I = gated((size_t)juce::jlimit(0, 899, (int)((gated(0) - 10 + 70) * 10)));
    }
};
} // namespace dsp
