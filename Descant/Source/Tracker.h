#pragma once
#include <Notes.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

// Follows one singer: what note is being sung, and where each vibration of the voice begins. Free of JUCE.
namespace descant {
using dsp::hzOf, dsp::noteOf;

// One vibration of the voice, or 5 ms of sound without a pitch (consonants, breath, silence).
struct Mark {
    double pos = 0;    // sample time of its peak
    double period = 1; // samples
    bool voiced = false;
    float pitch = 0; // exactly what is sung, as a MIDI note
    int note = 0;    // the note it belongs to
};

// The last stretch of a signal, readable at any time index.
struct History {
    std::vector<float> data;
    int64_t mask = 0;
    void prepare(int atLeast) {
        int n = 1;
        while (n < atLeast)
            n *= 2;
        data.assign((size_t)n, 0.f);
        mask = n - 1;
    }
    float &operator[](int64_t t) { return data[(size_t)(t & mask)]; }
    float operator[](int64_t t) const { return data[(size_t)(t & mask)]; }
};

class Tracker {
public:
    static constexpr double lowest = 70, highest = 1100; // Hz
    static constexpr double restSeconds = 0.005;         // spacing of marks where there is no pitch
    static constexpr int marksKept = 4096;

    void prepare(double sampleRate) {
        rate = sampleRate;
        step = std::max(1, (int)std::lround(rate / 24000));
        slowRate = rate / step;
        longest = (int)std::ceil(slowRate / lowest) + 1;
        shortest = std::max(2, (int)(slowRate / highest));
        hop = std::max(1, (int)std::lround(slowRate * 0.0025));
        hopSeconds = hop / slowRate;
        slow.assign((size_t)longest * 2 + 2, 0.f);
        window = slow;
        diff.assign((size_t)longest + 2, 0.f);
        const double w = std::tan(3.14159265358979 * 2500 / rate), k = 1 / (1 + w * 1.41421356 + w * w);
        b0 = w * w * k;
        a1 = 2 * (w * w - 1) * k;
        a2 = (1 - w * 1.41421356 + w * w) * k;
        reset();
    }
    void reset() {
        std::fill(slow.begin(), slow.end(), 0.f);
        z1 = z2 = 0;
        slowAt = sinceHop = sinceStep = 0;
        raw.fill({});
        rawCount = 0;
        wasVoiced = noteHeld = false;
        slide = 0;
        waiting = 0;
        count = 1;
        marks[0] = {};
        polarity = 1;
    }
    // Call after writing x[now]. Adds marks as soon as they are certain, about 20 ms behind now.
    // Returns true when a new pitch reading was made.
    bool push(const History &x, int64_t now) {
        const double in = x[now], y = b0 * in + z1;
        z1 = 2 * b0 * in - a1 * y + z2;
        z2 = b0 * in - a2 * y;
        if (++sinceStep < step)
            return false;
        sinceStep = 0;
        slow[(size_t)slowAt] = (float)y;
        slowAt = (slowAt + 1) % (int)slow.size();
        if (++sinceHop < hop)
            return false;
        sinceHop = 0;
        raw[(size_t)(rawCount++ % 5)] = analyse();
        settle();
        place(x, (double)now - (longest + 2.0 * hop) * step);
        return true;
    }
    int64_t newest() const { return count - 1; }
    int64_t oldest() const { return std::max<int64_t>(0, count - marksKept); }
    const Mark &mark(int64_t i) const { return marks[(size_t)(i % marksKept)]; }
    bool singing() const { return steady.hz > 0; }
    int note() const { return heldNote; }
    double secondsPerReading() const { return hopSeconds; }

private:
    struct Reading {
        double hz = 0; // 0 = no pitch
    };

    // YIN: the shortest delay at which the sound repeats itself.
    Reading analyse() {
        const int n = (int)slow.size();
        std::copy(slow.begin() + slowAt, slow.end(), window.begin());
        std::copy(slow.begin(), slow.begin() + slowAt, window.begin() + (n - slowAt));
        float energy = 0;
        for (float v : window)
            energy += v * v;
        if (energy / (float)n < 1.0e-6f) { // -60 dB
            wasVoiced = false;
            return {};
        }
        double sum = 0;
        diff[0] = 1;
        for (int lag = 1; lag <= longest; ++lag) {
            const float *a = window.data() + (longest - lag) / 2, *b = a + lag;
            float d[8]{};
            int i = 0;
            for (; i + 8 <= longest; i += 8)
                for (int k = 0; k < 8; ++k) {
                    const float e = a[i + k] - b[i + k];
                    d[k] += e * e;
                }
            float total = 0;
            for (float v : d)
                total += v;
            sum += total;
            diff[(size_t)lag] = sum > 0 ? (float)(total * lag / sum) : 1.f;
        }
        // Every multiple of the true period repeats about as well, and half of it nearly does. So: the shortest delay
        // that is almost as good as the best one, with more patience for the pitch it was already on.
        int best = shortest;
        for (int lag = shortest; lag < longest; ++lag)
            if (diff[(size_t)lag] < diff[(size_t)best])
                best = lag;
        const float bar = diff[(size_t)best];
        for (int lag = shortest; lag < best; ++lag) {
            const float d = diff[(size_t)lag];
            if (d > diff[(size_t)lag - 1] || d > diff[(size_t)lag + 1])
                continue;
            const bool near = wasVoiced && std::abs(lag - lastLag) < lastLag * 0.15;
            if (d < bar + (near ? 0.10f : 0.045f)) {
                best = lag;
                break;
            }
        }
        wasVoiced = diff[(size_t)best] < (wasVoiced ? 0.35f : 0.2f);
        if (!wasVoiced)
            return {};
        lastLag = best;
        const double a = diff[(size_t)best - 1], m = diff[(size_t)best], c = diff[(size_t)best + 1],
                     bend = a - 2 * m + c;
        const double at = best + (bend > 1e-9 ? std::clamp(0.5 * (a - c) / bend, -0.5, 0.5) : 0.0);
        return {slowRate / at};
    }

    // Middle of the last five readings, then which note that is. A note has to be left clearly, and for a moment,
    // before it changes, so vibrato and scoops don't make the harmonies jump.
    void settle() {
        std::array<double, 5> v{};
        int n = 0;
        for (auto &r : raw)
            if (r.hz > 0)
                v[(size_t)n++] = r.hz;
        if (n < 3) {
            steady = {};
            noteHeld = false;
            return;
        }
        std::sort(v.begin(), v.begin() + n);
        steady.hz = v[(size_t)n / 2];
        const double p = noteOf(steady.hz);
        if (!noteHeld) {
            slide = p;
            heldNote = (int)std::lround(p);
            noteHeld = true;
            waiting = 0;
            return;
        }
        slide += (p - slide) * (1 - std::exp(-hopSeconds / 0.02));
        waiting = std::abs(slide - heldNote) > 0.62 ? waiting + hopSeconds : 0;
        if (waiting > 0.012 || std::abs(p - heldNote) > 7) {
            heldNote = (int)std::lround(std::abs(p - heldNote) > 7 ? p : slide);
            waiting = 0;
        }
    }

    void add(const Mark &m) { marks[(size_t)(count++ % marksKept)] = m; }

    void place(const History &x, double upTo) {
        if (upTo < 0)
            return;
        const double rest = restSeconds * rate;
        if (steady.hz <= 0) {
            while (mark(newest()).pos + rest <= upTo)
                add({mark(newest()).pos + rest, rest, false, 0, 0});
            return;
        }
        const double period = rate / steady.hz;
        const float pitch = (float)noteOf(steady.hz);
        for (;;) {
            const Mark last = mark(newest());
            const bool carryOn = last.voiced && period < last.period * 1.3 && period > last.period * 0.75;
            const double next = last.pos + period;
            if (carryOn) {
                if (next > upTo)
                    return;
                add({match(x, last.pos, period), period, true, pitch, heldNote});
            } else {
                // Starting, or jumping to another note: begin at the strongest peak nearby.
                const double from = std::max(last.pos + period * 0.4, upTo - period);
                if (from + period > upTo + period * 0.5)
                    return;
                add({peak(x, from, period), period, true, pitch, heldNote});
            }
        }
    }
    double peak(const History &x, double from, double length) {
        int64_t best = (int64_t)from;
        float top = 0;
        for (int64_t t = (int64_t)from; t < (int64_t)(from + length); ++t) {
            const float v = x[t - 1] + 2 * x[t] + x[t + 1];
            if (std::abs(v) > std::abs(top)) {
                top = v;
                best = t;
            }
        }
        polarity = top < 0 ? -1.f : 1.f;
        return (double)best;
    }
    // Where, about one period later, the sound looks most like it did at the last mark. Slightly prefers peaks, so
    // marks don't wander off over a long note.
    double match(const History &x, double last, double period) {
        const int64_t from = (int64_t)std::llround(last);
        const int middle = (int)std::lround(period), reach = std::max(2, (int)std::ceil(period * 0.12)),
                  half = std::max(4, (int)(period * 0.5)), skip = std::max(1, step);
        float top = 1e-9f;
        for (int k = -reach; k <= reach; ++k)
            top = std::max(top, std::abs(x[from + middle + k]));
        auto score = [&](int lag) {
            float xy = 0, xx = 1e-12f, yy = 1e-12f;
            for (int i = -half; i <= half; i += skip) {
                const float a = x[from + i], b = x[from + lag + i];
                xy += a * b;
                xx += a * a;
                yy += b * b;
            }
            return xy / std::sqrt(xx * yy) + 0.05f * polarity * x[from + lag] / top;
        };
        int best = middle;
        float bestScore = -10;
        for (int k = -reach; k <= reach; k += skip)
            if (const float s = score(middle + k); s > bestScore) {
                bestScore = s;
                best = middle + k;
            }
        if (skip > 1)
            for (int centre = best, k = 1 - skip; k < skip; ++k)
                if (const float s = score(centre + k); s > bestScore) {
                    bestScore = s;
                    best = centre + k;
                }
        const float a = score(best - 1), c = score(best + 1), bend = a - 2 * bestScore + c;
        return last + best + (bend < -1e-9f ? std::clamp(0.5f * (a - c) / bend, -0.5f, 0.5f) : 0.f);
    }

    double rate = 48000, slowRate = 24000, hopSeconds = 0.0025;
    int step = 2, longest = 344, shortest = 21, hop = 60;
    std::vector<float> slow, window, diff;
    double b0 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    int slowAt = 0, sinceHop = 0, sinceStep = 0, lastLag = 1;
    std::array<Reading, 5> raw{};
    int64_t rawCount = 0;
    Reading steady;
    bool wasVoiced = false, noteHeld = false;
    double slide = 0, waiting = 0;
    int heldNote = 60;
    std::array<Mark, marksKept> marks{};
    int64_t count = 1;
    float polarity = 1;
};
} // namespace descant
