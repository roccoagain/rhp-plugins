#pragma once
#include "Common.h"

namespace dsp {
// 8x inter-sample peak estimator (64 taps/phase). Output refers to the input 32 samples ago.
struct TruePeak {
    static constexpr int T = 64, D = 32;
    float hist[2 * T]{};
    int w = 0;
    static const std::array<std::array<float, T>, 7> &taps() {
        static const auto t = [] {
            std::array<std::array<float, T>, 7> a{};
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
    void reset() {
        std::fill(std::begin(hist), std::end(hist), 0.f);
        w = 0;
    }
    inline double tick(double x, bool inter) {
        w = (w + T - 1) % T;
        hist[w] = hist[w + T] = (float)x;
        const float *h = hist + w;
        float m = std::abs(h[D]);
        if (inter)
            for (auto &t : taps()) {
                float s = 0;
                for (int k = 0; k < T; ++k)
                    s += t[(size_t)k] * h[k];
                m = std::max(m, std::abs(s));
            }
        return m;
    }
};

// Look-ahead gain computer. Sliding minimum -> program-dependent release -> box smoothing:
// the gain applied to any sample can never exceed what that sample needs.
struct GainHold {
    int W = 1, H = 3;
    std::vector<double> val, box;
    std::vector<long long> idx;
    int head = 0, count = 0, bw = 0;
    long long n = 0;
    double env = 1, slow = 1, sum = 0;
    void prepare(int w) {
        W = w;
        H = w + 2;
        val.resize((size_t)H + 1);
        idx.resize((size_t)H + 1);
        box.resize((size_t)W);
        reset();
    }
    void reset() {
        head = count = bw = 0;
        n = 0;
        env = slow = 1;
        std::fill(box.begin(), box.end(), 1.0);
        sum = W;
    }
    inline double tick(double need, double cRel, double cSlow) {
        const int cap = H + 1;
        while (count && val[(size_t)((head + count - 1) % cap)] >= need)
            --count;
        const auto t = (size_t)((head + count) % cap);
        val[t] = need;
        idx[t] = n;
        ++count;
        while (idx[(size_t)head] <= n - H) {
            head = (head + 1) % cap;
            --count;
        }
        ++n;
        const double held = val[(size_t)head];
        slow += (held - slow) * cSlow;
        const double to = 0.5 * held + 0.5 * std::min(held, slow);
        env = held < env ? held : std::min(held, env + (to - env) * cRel);
        sum += env - box[(size_t)bw];
        box[(size_t)bw] = env;
        if (++bw == W)
            bw = 0;
        return std::min(1.0, sum / W);
    }
};
} // namespace dsp
