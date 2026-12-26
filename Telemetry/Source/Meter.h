#pragma once
#include <Metering.h>
#include <atomic>

// Everything Telemetry measures. The audio thread feeds it; the window reads the numbers.
struct Meter {
    // The readings, in LUFS and dBTP. -100 = nothing yet.
    std::atomic<float> integrated{-100}, shortTerm{-100}, momentary{-100}, maxShort{-100}, maxMomentary{-100},
        peak{-100};

    // Recent level for the dial, a step every 1/30 s: peak of left, right, bass, mids, highs.
    static constexpr int kept = 512, shown = 400;
    static constexpr double stepsPerSecond = 30;
    std::array<std::array<std::atomic<float>, 5>, kept> steps{};
    std::atomic<int> next{0};
    float step(int ago, int what) const {
        return steps[(size_t)((next.load(std::memory_order_acquire) - 1 - ago + 2 * kept) % kept)][(size_t)what];
    }

    // Start the readings again. Any thread. The numbers clear at once, even if the host has stopped sending sound.
    void restart() {
        wanted = true;
        clearNumbers();
    }
    void prepare(double sr) {
        dsp::TruePeak::most(); // built here, not on the audio thread
        loud.prepare(sr);
        split.prepare(sr);
        for (auto &t : tp)
            t.reset();
        hop = juce::roundToInt(sr / stepsPerSecond);
        count = 0;
        now = {};
        for (auto &s : steps)
            for (auto &v : s)
                v = 0;
        wanted = false;
        clearNumbers();
    }
    // right is null for mono, which then counts once, as BS.1770 says.
    void process(const float *left, const float *right, int n) {
        if (wanted.exchange(false)) {
            loud.reset();
            for (auto &t : tp)
                t.reset();
            clearNumbers();
        }
        // Only a peak above the highest so far changes the reading.
        const double highest = juce::Decibels::decibelsToGain((double)peak);
        double top = 0;
        for (int i = 0; i < n; ++i) {
            const double l = clean(left[i]), r = right ? clean(right[i]) : 0;
            loud.tick(l, r);
            top = std::max(top, tp[0].tick(l, std::max(top, highest)));
            split.tick(0, l);
            if (right) {
                top = std::max(top, tp[1].tick(r, std::max(top, highest)));
                split.tick(1, r);
            }
            now[0] = std::max(now[0], (float)std::abs(l));
            now[1] = std::max(now[1], (float)std::abs(right ? r : l));
            if (++count >= hop)
                push();
            if (loud.cnt == 0) { // a new 0.1 s reading is ready
                raise(maxMomentary, loud.M);
                // The short window only counts once it is full, or the first hit would hold the maximum.
                if (loud.hops >= 30)
                    raise(maxShort, loud.S);
            }
        }
        raise(peak, top > 0 ? 20 * std::log10(top) : -100);
        momentary = (float)loud.M;
        shortTerm = (float)loud.S;
        integrated = (float)loud.I;
    }

private:
    static double clean(float x) { return std::isfinite(x) ? juce::jlimit(-1000.f, 1000.f, x) : 0; }
    static void raise(std::atomic<float> &a, double v) {
        if ((float)v > a)
            a = (float)v;
    }
    void clearNumbers() {
        for (auto *a : {&integrated, &shortTerm, &momentary, &maxShort, &maxMomentary, &peak})
            *a = -100;
    }
    void push() {
        const auto b = split.take();
        const int w = next.load(std::memory_order_relaxed);
        auto &s = steps[(size_t)w];
        s[0] = now[0];
        s[1] = now[1];
        for (size_t k = 0; k < 3; ++k)
            s[k + 2] = b[k];
        next.store((w + 1) % kept, std::memory_order_release);
        now = {};
        count = 0;
    }
    dsp::Loudness loud;
    dsp::TruePeak tp[2];
    dsp::BandPeaks split;
    std::array<float, 2> now{};
    int hop = 1600, count = 0;
    std::atomic<bool> wanted{false};
};
