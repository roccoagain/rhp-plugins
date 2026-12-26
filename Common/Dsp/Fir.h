#pragma once
#include <algorithm>
#ifdef __APPLE__
#include <Accelerate/Accelerate.h>
#else
#include <juce_core/juce_core.h>
#endif

// Filters a stretch of sound with an FIR filter: to[i] is the sum of h[k] * x[i - k].
// x points at the first sample to filter, and the taps - 1 samples before it must be there too.
namespace dsp {
#ifdef __clang__
#define DSP_ALWAYS_INLINE __attribute__((always_inline)) inline
#else
#define DSP_ALWAYS_INLINE inline
#endif
// Works out side samples next to each other, so the compiler can use wide registers. Does as many whole groups as fit
// and returns how many samples that was.
template <int side> DSP_ALWAYS_INLINE int firGroups(const float *x, const float *h, int taps, float *to, int n) {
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
    return i;
}
// For any processor.
inline void firPlain(const float *x, const float *h, int taps, float *to, int n) {
    const int done = firGroups<16>(x, h, taps, to, n);
    firGroups<1>(x + done, h, taps, to + done, n - done);
}
// For Intel and AMD processors from about 2013 on, which can do twice as much at once.
#if defined(__clang__) && defined(__x86_64__)
#define DSP_FIR_WIDE 1
__attribute__((target("avx2,fma"))) inline void firWide(const float *x, const float *h, int taps, float *to, int n) {
    const int most = firGroups<64>(x, h, taps, to, n),
              done = most + firGroups<16>(x + most, h, taps, to + most, n - most);
    firGroups<1>(x + done, h, taps, to + done, n - done);
}
#endif
// The quickest one here.
inline void fir(const float *x, const float *h, int taps, float *to, int n) {
#ifdef __APPLE__
    vDSP_conv(x - (taps - 1), 1, h + taps - 1, -1, to, 1, (vDSP_Length)n, (vDSP_Length)taps);
#else
#ifdef DSP_FIR_WIDE
    static const bool wide = juce::SystemStats::hasAVX2() && juce::SystemStats::hasFMA3();
    if (wide)
        return firWide(x, h, taps, to, n);
#endif
    firPlain(x, h, taps, to, n);
#endif
}
} // namespace dsp
