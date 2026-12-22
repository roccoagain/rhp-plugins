#pragma once
#include "Common.h"
#include <Metering.h>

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
} // namespace dsp
