#pragma once
#include "Common.h"

namespace dsp {
struct Telemetry {
    std::array<std::atomic<float>, 4> deq{}, impact{}, dyn{}, lim{};
    std::array<std::atomic<float>, 16> stab{};
    std::atomic<float> clip{0}, rumble{0};
    std::array<std::atomic<float>, 2> clipIn{};
    std::array<std::atomic<float>, 3> ott{}; // dB shaved, depth of the shake 0..1, level reaching the clipper
    std::array<std::atomic<float>, 3> outBand{}, clipBand{}; // peak of bass, mids and highs in the output and in what
                                                             // reaches the clipper: they colour the waveforms
    std::atomic<float> low{0}, limGR{0};                     // limGR is peak-held until the UI collects it
    std::atomic<float> inM{-100}, inI{-100}, outM{-100}, outS{-100}, outI{-100}, outTP{-100}, maxTP{-100};
    std::array<std::atomic<float>, 2> inPk{}, outPk{};
    static constexpr int ring = 16384;
    std::array<std::atomic<float>, ring> l{}, r{}, in{}, car{},
        body{}; // car, body: the bass driving Rumble, and what it shakes
    std::atomic<int> pos{0};
    // Fine-grained history for the main screen, written by the audio thread every 5 ms so short gaps show however
    // slowly the screen redraws.
    enum Trace { trOtt, trRumble, trClip, trLimit, trBass, trDyn, trOut, trOutLow, trOutMid, trOutHigh, numTraces };
    static constexpr int traceLen = 1024, traceShown = 600;
    static constexpr double traceStep = 0.005;
    std::array<std::array<std::atomic<float>, traceLen>, numTraces> trace{};
    std::atomic<int> tracePos{0};
    float now[numTraces]{};
    double traceAcc = 0;
    void note(Trace k, float v) { now[k] = std::max(now[k], std::abs(v)); }
    void pushTrace(int n, double fs) {
        traceAcc += n / fs;
        if (traceAcc < traceStep)
            return;
        traceAcc -= traceStep;
        const int w = tracePos.load(std::memory_order_relaxed);
        for (size_t k = 0; k < numTraces; ++k) {
            trace[k][(size_t)w].store(now[k], std::memory_order_relaxed);
            now[k] = 0;
        }
        tracePos.store((w + 1) % traceLen, std::memory_order_release);
    }
    static void hold(std::atomic<float> &a, float v) {
        if (std::abs(v) > std::abs(a.load(std::memory_order_relaxed)))
            a.store(v, std::memory_order_relaxed);
    }
};
// Peak level of bass, mids and highs, for colouring waveforms. It only listens; the sound never passes through it.
struct BandPeaks {
    static constexpr double lowTop = 150, midTop = 2500;
    Coef lp, hp, mlo, mhi;
    std::array<std::array<Svf, 2>, 2> lo{}, hi{}, ma{}, mb{};
    std::array<float, 3> pk{};
    void prepare(double sr) {
        lp.set(P::HighCut, lowTop, 0.7071, 0, sr);
        hp.set(P::LowCut, midTop, 0.7071, 0, sr);
        mlo.set(P::LowCut, lowTop, 0.7071, 0, sr);
        mhi.set(P::HighCut, midTop, 0.7071, 0, sr);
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
