#pragma once
#include <Metering.h>
#include <atomic>

namespace damper {
// Finds the Wet trim that makes the output as loud as the original. It listens for a few seconds and never touches the
// sound itself. The window starts it and reads the answer; the audio thread feeds it.
class Match {
public:
    static constexpr int seconds = 4;

    // From the window.
    void start() {
        heard = 0;
        state = asked;
    }
    void cancel() { state = idle; }
    bool active() const { return state != idle; }
    bool done() const { return state == finished; }
    float progress() const { return (float)heard / blocks; } // stands still while nothing plays
    // Once done: the gain on the processed sound. The two sounds overlap, so Mix matters.
    float gain(float mix) const {
        const double m = mix > 0 ? mix : 1, a = m * m * wetWet, b = m * (1 - m) * dryWet, c = m * (2 - m) * dryDry;
        return a > 0 ? (float)((std::sqrt(b * b + a * c) - b) / a) : 1.f;
    }

    // From the audio thread.
    void prepare(double rate) {
        dryEar.prepare(rate);
        wetEar.prepare(rate);
        blockSize = dryEar.hop;
        if (int now = listening; state.compare_exchange_strong(now, asked))
            heard = 0;
    }
    bool wantsSound() {
        if (int now = asked; state.compare_exchange_strong(now, listening)) {
            dryEar.reset();
            wetEar.reset();
            dryDry = wetWet = dryWet = 0;
            block = {};
            at = 0;
            settling = true;
            heard = 0;
        }
        return state == listening;
    }
    // One moment of both sounds, in time with each other. Left and right or mid and side: the answer is the same.
    void tick(const float *dry, const float *wet, int channels) {
        for (int c = 0; c < channels; ++c) {
            const double d = weigh(dryEar, c, dry[c]), w = weigh(wetEar, c, wet[c]);
            block[0] += d * d;
            block[1] += w * w;
            block[2] += d * w;
        }
        if (++at < blockSize)
            return;
        // The first block only settles the filters. Silence says nothing about loudness, so it does not count.
        if (!settling && heard < blocks && dsp::Loudness::lufs(block[0] / blockSize) > -70) {
            dryDry += block[0];
            wetWet += block[1];
            dryWet += block[2];
            if (++heard == blocks) {
                int now = listening;
                state.compare_exchange_strong(now, finished);
            }
        }
        settling = false;
        block = {};
        at = 0;
    }

private:
    enum { idle, asked, listening, finished };
    static constexpr int blocks = seconds * 10; // of 0.1 seconds
    static double weigh(dsp::Loudness &ear, int c, double x) { return ear.rlb.tick(c, ear.pre.tick(c, x)); }

    std::atomic<int> state{idle}, heard{0};
    dsp::Loudness dryEar, wetEar; // only for their filters, which weigh sound as the ear does
    double dryDry = 0, wetWet = 0, dryWet = 0;
    std::array<double, 3> block{};
    int blockSize = 4800, at = 0;
    bool settling = true;
};
} // namespace damper
