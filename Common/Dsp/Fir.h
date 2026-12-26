#pragma once
#include <algorithm>
#ifdef __APPLE__
#include <Accelerate/Accelerate.h>
#endif

// Filters a stretch of sound with an FIR filter: to[i] is the sum of h[k] * x[i - k].
// x points at the first sample to filter, and the taps - 1 samples before it must be there too.
namespace dsp {
// The version for every system. Works out 16 samples side by side, so the compiler can use the wide registers.
inline void firPlain(const float *x, const float *h, int taps, float *to, int n) {
    constexpr int side = 16;
    int i = 0;
    for (; i + side <= n; i += side) {
        float sum[side]{};
        for (int k = 0; k < taps; ++k) {
            const float *from = x + i - k;
            for (int j = 0; j < side; ++j)
                sum[j] += h[k] * from[j];
        }
        std::copy_n(sum, side, to + i);
    }
    for (; i < n; ++i) {
        float sum = 0;
        for (int k = 0; k < taps; ++k)
            sum += h[k] * x[i - k];
        to[i] = sum;
    }
}
inline void fir(const float *x, const float *h, int taps, float *to, int n) {
#ifdef __APPLE__
    vDSP_conv(x - (taps - 1), 1, h + taps - 1, -1, to, 1, (vDSP_Length)n, (vDSP_Length)taps);
#else
    firPlain(x, h, taps, to, n);
#endif
}
} // namespace dsp
