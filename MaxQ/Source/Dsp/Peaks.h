#pragma once
#include "Common.h"
#include <Metering.h>

namespace dsp {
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
