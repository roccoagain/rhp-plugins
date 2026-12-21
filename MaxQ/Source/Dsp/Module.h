#pragma once
#include "Meters.h"

namespace dsp {
struct Mod {
    double fs = 48000;
    virtual ~Mod() = default;
    virtual void prepare(double sr) = 0;
    virtual void reset() = 0;
    virtual int latency() const { return 0; }
    // x: audio in place. ref: the untouched input, already lined up with this module's latency.
    virtual void process(double *const *x, double *const *ref, int n, const float *p, Telemetry &t) = 0;
    double ctl(int n, double ms = 20) const { return 1.0 - std::exp(-n / (ms * 0.001 * fs)); }
};
} // namespace dsp
