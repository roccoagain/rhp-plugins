#pragma once
#include "Module.h"

namespace dsp {
// Raises the rate 8x (4x when the host already runs at 88.2 kHz or more) for effects that bend the waveform, so the
// extra harmonics do not fold back as false tones. The effect leaves only its change in the raised signal; add() puts
// that back onto the untouched input.
struct Over {
    using O = juce::dsp::Oversampling<double>;
    std::unique_ptr<O> o;
    int times = 8;
    void prepare(double fs) {
        const int steps = fs < 80000 ? 3 : 2;
        times = 1 << steps;
        o = std::make_unique<O>(2, (size_t)steps, O::filterHalfBandFIREquiripple, true, true);
        o->initProcessing(kChunk);
    }
    void reset() {
        if (o)
            o->reset();
    }
    int latency() const { return juce::roundToInt(o->getLatencyInSamples()); }
    juce::dsp::AudioBlock<double> up(double *const *x, int n) {
        const double *in[]{x[0], x[1]};
        return o->processSamplesUp(juce::dsp::AudioBlock<const double>(in, 2, (size_t)n));
    }
    void add(double *const *x, double *const *dry, int n) {
        juce::dsp::AudioBlock<double> b(x, 2, (size_t)n);
        o->processSamplesDown(b);
        for (int c = 0; c < 2; ++c)
            for (int s = 0; s < n; ++s)
                x[c][s] += dry[c][s];
    }
};
} // namespace dsp
