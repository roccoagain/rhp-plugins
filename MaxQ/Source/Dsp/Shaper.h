#pragma once
#include "Common.h"

namespace dsp {
// Level-independent transient/sustain shaper driven by differences between envelopes.
struct Shaper {
    double fast = 0, slow = 0, tail = 0, g = 0, cA, cR, cS, cT, cG;
    void setup(double fs, double attMs, double slowMs, double relMs) {
        cA = coefMs(attMs, fs);
        cS = coefMs(slowMs, fs);
        cR = coefMs(relMs, fs);
        cT = coefMs(relMs * 5, fs);
        cG = coefMs(attMs * 0.7, fs);
    }
    void reset() { fast = slow = tail = g = 0; }
    inline double gainDb(double level, double punch, double sustain) {
        level += 1e-5;
        fast += (level - fast) * (level > fast ? cA : cR);
        slow += (level - slow) * (level > slow ? cS : cR);
        tail += (level - tail) * (level > tail ? cA : cT);
        const double tr = std::max(0.0, linToDb(fast / (slow + 1e-12))),
                     su = std::max(0.0, linToDb(tail / (fast + 1e-12)));
        g += (juce::jlimit(-9.0, 9.0, tr * punch + std::min(su, 12.0) * 0.5 * sustain) - g) * cG;
        return g;
    }
};
} // namespace dsp
