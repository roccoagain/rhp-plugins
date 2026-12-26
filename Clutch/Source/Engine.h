#pragma once
#include "Curve.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <numeric>

// The sound. Free of JUCE, no allocation after prepare().
//
// Everything that comes in is kept in a ring buffer, and the time curve decides how far back to read. Nothing is ever
// read from the future, so there is no latency. Jumps in a curve are known in advance: the new position fades in just
// BEFORE the jump, so a drum hit that lands on the jump keeps its full attack. Changes nobody can see coming (a new
// preset, a seek, an edit while playing) fade just after instead.
namespace clutch {
constexpr int columns = 512, slots = 8;

struct CompiledPattern {
    Track time, volume;
    double timeBars = 1, volumeBars = 1;
};

struct Transport {
    bool playing = false;
    double ppq = 0, bpm = 120, barStart = 0, barQuarters = 4;
};

struct Settings {
    bool timeOn = true, volumeOn = true, bypass = false;
    double timeFade = 0.005, volumeFade = 0.004, nudge = 0; // seconds
    float amount = 1, mix = 1, lowsHz = 0;                  // lowsHz 0 = off
};

// Windowed-sinc reading at any position. Reading faster than normal narrows the filter, so high sounds do not fold back
// down. The tables are worked out once and shared by every instance.
struct Sinc {
    static constexpr int half = 16, fine = 512, maxStretch = 8, mostTaps = 2 * half * maxStretch;
    using Weights = std::array<float, 2 * half>;
    std::array<float, half * fine + 2> sinc{}, window{};
    std::array<float, (half + 1) * fine + 2> both{}; // the two multiplied, with zeros after the end
    // The weights for 32 neighbouring samples, for every 512th of a sample. This covers normal speed and slower.
    std::array<Weights, fine + 1> ready{};

    static const Sinc &shared() {
        static const Sinc s;
        return s;
    }
    static double bessel(double x) {
        double s = 1, t = 1;
        for (int k = 1; k < 40; ++k) {
            t *= (x / (2 * k)) * (x / (2 * k));
            s += t;
        }
        return s;
    }
    Sinc() {
        const double pi = 3.14159265358979323846, beta = 8, whole = bessel(beta);
        for (size_t i = 0; i < sinc.size(); ++i) {
            const double x = pi * (double)i / fine, u = std::min(1.0, (double)i / (half * fine));
            sinc[i] = i == 0 ? 1.0f : i % fine == 0 ? 0.0f : (float)(std::sin(x) / x);
            window[i] = (float)(bessel(beta * std::sqrt(1 - u * u)) / whole);
            if (i < half * fine)
                both[i] = sinc[i] * window[i];
        }
        for (int p = 0; p <= fine; ++p) {
            auto &row = ready[(size_t)p];
            double total = 0;
            for (int k = 0; k < 2 * half; ++k) {
                row[(size_t)k] = both[(size_t)std::min(std::abs((k + 1 - half) * fine - p), half * fine)];
                total += row[(size_t)k];
            }
            for (auto &x : row)
                x = (float)(x / total);
        }
    }
    template <size_t N> static float look(const std::array<float, N> &t, double at) {
        const int i = std::min((int)at, (int)N - 2);
        const float f = (float)(at - i);
        return t[(size_t)i] + f * (t[(size_t)i + 1] - t[(size_t)i]);
    }
    // Weights that add up to 1 for the samples from 1 - width to width around a position f (0 to 1) after sample 0.
    // Returns how many there are, always a multiple of 16.
    int weigh(float *to, double f, int width, double stretch) const {
        int n = 2 * width;
        if (stretch <= 1 && width >= half) {
            const double at = f * fine;
            const int i = std::min((int)at, fine - 1);
            const float part = (float)(at - i);
            const auto &a = ready[(size_t)i], &b = ready[(size_t)i + 1];
            for (size_t k = 0; k < a.size(); ++k)
                to[k] = a[k] + part * (b[k] - a[k]);
            return n;
        }
        double total = 0;
        if (width >= half) {
            const float step = (float)(fine / stretch), start = (float)(width - 1 + f) * step;
            for (int k = 0; k < n; ++k) {
                const float at = std::abs(start - (float)k * step);
                const int i = (int)at;
                const float x = both[(size_t)i], y = both[(size_t)i + 1];
                to[k] = x + (at - (float)i) * (y - x);
            }
            total = std::accumulate(to, to + n, 0.0f);
        } else
            for (int k = 0; k < n; ++k) {
                const double d = std::abs(k + 1 - width - f), reach = std::min(half * stretch, (double)width);
                to[k] = d >= reach ? 0.0f : look(sinc, d * fine / stretch) * look(window, d * half * fine / reach);
                total += to[k];
            }
        const float scale = (float)(1 / total);
        for (int k = 0; k < n; ++k)
            to[k] *= scale;
        for (; n % 16 != 0; ++n)
            to[n] = 0;
        return n;
    }
    // Sixteen sums side by side, because the compiler may not reorder one. n is a multiple of 16.
    static float dot(const float *a, const float *b, int n) {
        float sums[16]{};
        for (int k = 0; k < n; k += 16)
            for (int j = 0; j < 16; ++j)
                sums[j] += a[k + j] * b[k + j];
        float all = 0;
        for (float s : sums)
            all += s;
        return all;
    }
};

// A 24 dB/octave split. Its low and high sides add up to a flat response. The shape (a state-variable filter, as Andrew
// Simper describes it) stays quiet while the frequency moves, where ordinary biquads crackle.
struct Split {
    static constexpr double k = 1.41421356237309505;
    double a1 = 1, a2 = 0, a3 = 0;
    void set(double hz, double rate) {
        const double g = std::tan(3.14159265358979323846 * std::min(hz, rate * 0.45) / rate);
        a1 = 1 / (1 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
};
struct Crossover // one side of a split
{
    double z[2][2]{};
    void reset() { *this = {}; }
    double operator()(const Split &s, bool high, double x) {
        for (auto &q : z) {
            const double v3 = x - q[1], v1 = s.a1 * q[0] + s.a2 * v3, v2 = q[1] + s.a2 * q[0] + s.a3 * v3;
            q[0] = 2 * v1 - q[0];
            q[1] = 2 * v2 - q[1];
            x = high ? x - Split::k * v1 - v2 : v2;
        }
        return x;
    }
};

struct Smooth // straight-line parameter smoothing that lands exactly on its target
{
    float now = 0, target = 0, step = 0;
    int left = 0;
    void jump(float v) {
        now = target = v;
        left = 0;
    }
    void to(float v, int samples) {
        if (v == target)
            return;
        target = v;
        left = std::max(1, samples);
        step = (v - now) / (float)left;
    }
    float next() {
        if (left > 0)
            now = --left == 0 ? target : now + step;
        return now;
    }
};

inline double ease(double u) {
    u = std::clamp(u, 0.0, 1.0);
    return u * u * (3 - 2 * u);
}

class Engine {
public:
    // For the editor. Written by the audio thread, read whenever.
    struct View {
        std::atomic<float> in[columns]{}, before[columns]{}, after[columns]{};
        std::atomic<double> timeAt{0}, volumeAt{0}, barQuarters{4}, bpm{120};
        std::atomic<bool> playing{false};
    } view;

    static double historySeconds() { return 40; } // 8 bars at 48 bpm

    void prepare(double sampleRate) {
        rate = sampleRate;
        stillRate = 1 - std::exp(-1 / (0.002 * rate));
        lowsGlide = 1 - std::exp(-16 / (0.01 * rate));
        int64_t size = 1;
        while ((double)size < rate * historySeconds())
            size <<= 1;
        for (auto &r : ring)
            r.assign((size_t)(size + overlap), 0.0f);
        mask = size - 1;
        reset();
    }
    void reset() {
        // The ring keeps its old sound: nothing from before validFrom is ever read, and clearing 16 MB takes too long
        // for the audio thread.
        w = -1;
        validFrom = 0;
        wasPlaying = false;
        first = firstSample = true;
        fade = {};
        head = {};
        edge = leading = false;
        still = headLevel = 1;
        gainNow = 1;
        gainLeft = 0;
        lastOut = {};
        lastHead = {};
        loopSamples = 0;
        for (auto &f : lows)
            f.reset();
        for (auto &f : highs)
            f.reset();
        for (auto &f : dryHighs)
            f.reset();
        lowsHz = 0;
        lowsMix.jump(0);
        clearView();
    }
    // Call these two from the audio thread. What is playing may be replaced or switched at any time.
    void setPattern(int slot, const CompiledPattern &p) {
        if (slot == playing)
            replaced(p);
        patterns[(size_t)slot] = p;
    }
    void play(int slot) {
        if (slot == playing)
            return;
        replaced(patterns[(size_t)slot]);
        playing = slot;
    }

    void process(float *const *io, int channels, int n, const Transport &t, const Settings &s) {
        if (n <= 0 || channels <= 0)
            return;
        channels = std::min(channels, 2);
        const double perSample = t.bpm / 60.0 / rate, host = t.ppq - s.nudge * t.bpm / 60.0;
        bool event = changed;
        changed = false;
        if (t.playing != wasPlaying) {
            if (t.playing)
                validFrom = w + 1; // what was heard before pressing play is not part of the song
            event = true;
        }
        // Hosts round their position a little differently each time. Small errors are spread out, real jumps are
        // followed.
        double drift = 0;
        if (!wasPlaying || std::abs(host - pos) > 0.003 * t.bpm / 60.0) {
            event |= t.playing;
            pos = host;
        } else
            drift = (host - pos) / n;
        wasPlaying = t.playing;

        if (s.timeOn != timeWasOn || s.volumeOn != volumeWasOn)
            event = true;
        timeWasOn = s.timeOn;
        volumeWasOn = s.volumeOn;
        const int glide = (int)(rate * 0.02);
        mix.to(s.bypass ? 0 : s.mix, glide);
        amount.to(s.amount, glide);
        setLows(s.bypass ? 0 : s.lowsHz, glide);
        if (first) {
            mix.jump(mix.target);
            amount.jump(amount.target);
            lowsMix.jump(lowsMix.target);
            first = false;
            event = true;
        }

        const double fadeT = std::max(0.0002, s.timeFade) * rate, fadeV = std::max(0.0002, s.volumeFade) * rate;

        auto loopOf = [&](double bars) { return std::max(0.01, bars * t.barQuarters); };
        const double hair =
            perSample * 1.0e-3; // rounding must not leave the last sample of a loop on the wrong side of the line
        auto phaseIn = [&](double quarters, double p) {
            return wrap(p + hair - (quarters <= t.barQuarters + 1.0e-9 ? t.barStart : 0.0), quarters) / quarters;
        };
        double timeLoop = 1, volumeLoop = 1, target = 1;
        auto loops = [&] {
            timeLoop = loopOf(cur().timeBars);
            volumeLoop = loopOf(cur().volumeBars);
            target = timeLoop / perSample;
        };
        loops();
        double perLoop = target, loopStep = 0;
        if (loopSamples > 0 && loopSamples != target && !event) {
            if (std::abs(target / loopSamples - 1) < 0.05) {
                perLoop = loopSamples;
                loopStep = (target - loopSamples) / n;
            } // a tempo ramp
            else
                event = true;
        }

        for (int i = 0; i < n; ++i, pos += perSample + drift) {
            float x[2];
            ++w;
            for (int c = 0; c < channels; ++c) {
                x[c] = std::isfinite(io[c][i]) ? io[c][i] : 0.0f;
                const auto at = (size_t)(w & mask);
                ring[c][at] = x[c];
                if (at < overlap)
                    ring[c][(size_t)mask + 1 + at] = x[c];
            }

            // Time: where to read, and where to read next if a jump is coming.
            Head a, b;
            double towards = 0;
            bool lastBefore = false;
            const double tp = phaseIn(timeLoop, pos), vp = phaseIn(volumeLoop, pos);
            if (t.playing && s.timeOn) {
                const auto l = cur().time.look(tp, timeHint);
                a = {std::clamp(l.y * perLoop, 0.0, maxBack()), 1 - l.slope};
                const double left = l.toJump * perLoop, room = std::min(fadeT, l.room * perLoop);
                if (left < room) {
                    towards = 1 - left / room;
                    b = before(l.nextY * perLoop, l.nextSlope, left);
                    lastBefore = left <= 1;
                }
            }
            if (event && !firstSample) {
                const double expected = head.back + 1 - head.speed;
                // A jump that was already fading in, or already should be, counts too: the position alone looks the
                // same.
                if (std::abs(a.back - expected) > 1.0 || towards > 0 || leading) {
                    startFade(fadeT, channels);
                    still = moving(a);
                    edge = false;
                }
            }

            leading = towards > 0;

            float out[2]{}, next[2]{};
            read(a, out, channels);
            const double want = moving(a), into = (double)(w - validFrom) - a.back;
            still = std::abs(want - still) < 1.0e-4 ? want : still + (want - still) * stillRate;
            double level = still;
            if (into < -0.01) {
                edge = true;
                level = 0;
            } // reading from before the song started: silence, then a short fade in when the audio begins
            else if (edge) {
                level *= std::min(1.0, into / (rate * 0.001));
                edge = into < rate * 0.001;
            }
            for (int c = 0; c < channels; ++c)
                out[c] *= (float)level;
            Head main = a;
            double mainLevel = level;
            if (towards > 0) {
                read(b, next, channels);
                const float g = (float)ease(towards), q = (float)moving(b);
                if (g > 0.5f) {
                    main = b;
                    mainLevel = q;
                }
                for (int c = 0; c < channels; ++c) {
                    lastHead[(size_t)c] = g > 0.5f ? next[c] * q : out[c];
                    out[c] += g * (next[c] * q - out[c]);
                }
                if (lastBefore) {
                    still = q;
                    edge = false;
                }
            } else
                for (int c = 0; c < channels; ++c)
                    lastHead[(size_t)c] = out[c];

            if (fade.left > 0) {
                fade.old.back = std::clamp(fade.old.back + 1 - fade.old.speed, 0.0, maxBack());
                float old[2]{};
                read(fade.old, old, channels);
                const float g = (float)ease((double)fade.left / fade.length);
                for (int c = 0; c < channels; ++c)
                    out[c] += g * (old[c] * fade.still + fade.rest[(size_t)c] - out[c]);
                if (g > 0.5f) {
                    main = fade.old;
                    mainLevel = fade.still;
                    for (int c = 0; c < channels; ++c)
                        lastHead[(size_t)c] = old[c] * fade.still;
                }
                --fade.left;
            }
            head = main;
            headLevel = mainLevel;
            for (int c = 0; c < channels; ++c)
                lastOut[(size_t)c] = out[c];

            // Volume.
            double v = 1;
            if (t.playing && s.volumeOn) {
                const auto l = cur().volume.look(vp, volumeHint);
                v = l.y;
                const double size = volumeLoop / perSample, left = l.toJump * size,
                             room = std::min(fadeV, l.room * size);
                if (left < room)
                    v += ease(1 - left / room) * (l.nextY - v);
            }
            if (event && !firstSample && std::abs(v - gainNow) > 0.002) {
                gainLeft = gainLength = (int)std::max(fadeV, rate * 0.003);
                gainRest = gainNow - v;
            }
            if (gainLeft > 0)
                v += gainRest * ease((double)gainLeft-- / gainLength);
            gainNow = v;
            event = false;
            firstSample = false;
            const float gain = 1 + amount.next() * ((float)v - 1), wet = mix.next(), keep = lowsMix.next();

            // The split follows its knob in small steps.
            if (lowsNow != lowsHz && lowsHz > 0 && w % 16 == 0) {
                lowsNow += (lowsHz - lowsNow) * lowsGlide;
                if (std::abs(lowsNow - lowsHz) < 0.01)
                    lowsNow = lowsHz;
                split.set(lowsNow, rate);
            }
            float peakIn = 0, peakBefore = 0, peakAfter = 0;
            for (int c = 0; c < channels; ++c) {
                float y = out[c], dry = x[c];
                if (keep > 0 || lowsHz > 0) {
                    const auto k = (size_t)c;
                    const double low = lows[k](split, false, x[c]);
                    y += keep * ((float)(low + highs[k](split, true, y)) - y);
                    dry += keep * ((float)(low + dryHighs[k](split, true, x[c])) - dry);
                }
                peakIn = std::max(peakIn, std::abs(x[c]));
                peakBefore = std::max(peakBefore, std::abs(y));
                y *= gain;
                peakAfter = std::max(peakAfter, std::abs(y));
                io[c][i] = wet >= 1 ? y : dry + wet * (y - dry);
            }
            if (t.playing)
                draw(tp, vp, peakIn, peakBefore, peakAfter);
            perLoop += loopStep;
            if (i == n - 1) {
                view.timeAt.store(tp, std::memory_order_relaxed);
                view.volumeAt.store(vp, std::memory_order_relaxed);
            }
        }
        loopSamples = target;
        view.playing = t.playing;
        view.barQuarters = t.barQuarters;
        view.bpm = t.bpm;
        if (lowsMix.left == 0 && lowsMix.target == 0)
            lowsHz = 0;
    }

private:
    struct Head {
        double back = 0, speed = 1;
    };
    struct Fade {
        int left = 0, length = 1;
        Head old;
        float still = 1;
        std::array<float, 2> rest{};
    };

    static double wrap(double x, double size) {
        const double r = x - size * std::floor(x / size);
        return r >= size ? 0 : r;
    }
    const CompiledPattern &cur() const { return patterns[(size_t)playing]; }
    void replaced(const CompiledPattern &by) {
        if (by.timeBars != cur().timeBars || by.volumeBars != cur().volumeBars)
            clearView();
        changed = true;
        timeHint = volumeHint = 0;
    }
    double maxBack() const { return (double)(mask - 600); }
    // Standing still means silence, as on a record, not one sample held forever.
    static double moving(const Head &h) { return std::min(1.0, std::abs(h.speed) / 0.08); }
    // A reading position run backwards from the jump it is heading for.
    Head before(double back, double slope, double samples) const {
        const double d = back - slope * samples;
        return d <= 0 ? Head{0, 1} : Head{std::min(d, maxBack()), 1 - slope};
    }
    void startFade(double samples, int channels) {
        fade.length = fade.left = (int)std::clamp(samples, rate * 0.002, rate * 0.02);
        fade.old = head;
        fade.still = (float)headLevel;
        for (int c = 0; c < channels; ++c)
            fade.rest[(size_t)c] = lastOut[(size_t)c] - lastHead[(size_t)c];
    }
    void setLows(float hz, int glide) {
        if (hz > 0 && hz != lowsHz) {
            const bool start = lowsHz == 0;
            lowsHz = hz;
            if (start) {
                split.set(lowsNow = hz, rate);
                for (size_t c = 0; c < 2; ++c) {
                    lows[c].reset();
                    highs[c].reset();
                    dryHighs[c].reset();
                }
            }
        }
        lowsMix.to(hz > 0 ? 1.0f : 0.0f, glide);
    }
    void read(const Head &h, float *out, int channels) const {
        const int64_t di = (int64_t)std::ceil(h.back), i = w - di;
        const double f = (double)di - h.back;
        if (di == 0 || (f == 0 && std::abs(h.speed) <= 1)) {
            for (int c = 0; c < channels; ++c)
                out[c] = i >= validFrom ? ring[c][(size_t)(i & mask)] : 0.0f;
            return;
        }
        // Near live there is little audio ahead of the reading position, so the filter shrinks to what exists.
        const double s = std::clamp(std::abs(h.speed), 1.0, (double)Sinc::maxStretch);
        const int full = (int)std::ceil(Sinc::half * s), width = (int)std::min<int64_t>(full, std::max<int64_t>(1, di));
        const double stretch = width == full ? s : std::clamp((double)width / Sinc::half, 1.0, s);
        alignas(64) float weights[Sinc::mostTaps + 16];
        const int n = sinc.weigh(weights, f, width, stretch);
        const int64_t from = i + 1 - width;
        for (int c = 0; c < channels; ++c) {
            if (from >= validFrom) {
                out[c] = Sinc::dot(weights, ring[c].data() + (from & mask), n);
                continue;
            }
            // Partly from before the start, which counts as silence.
            float sum = 0;
            for (int k = (int)std::min<int64_t>(n, validFrom - from); k < n; ++k)
                sum += weights[k] * ring[c][(size_t)((from + k) & mask)];
            out[c] = sum;
        }
    }
    void draw(double tp, double vp, float in, float before, float after) {
        auto put = [](std::atomic<float> &a, float v, bool fresh) {
            if (fresh || v > a.load(std::memory_order_relaxed))
                a.store(v, std::memory_order_relaxed);
        };
        const int t = std::min(columns - 1, (int)(tp * columns)), v = std::min(columns - 1, (int)(vp * columns));
        put(view.in[t], in, t != timeColumn);
        put(view.before[v], before, v != volumeColumn);
        put(view.after[v], after, v != volumeColumn);
        timeColumn = t;
        volumeColumn = v;
    }
    void clearView() {
        for (auto *a : {view.in, view.before, view.after})
            for (int i = 0; i < columns; ++i)
                a[i].store(0, std::memory_order_relaxed);
    }

    const Sinc &sinc = Sinc::shared();
    std::array<CompiledPattern, slots> patterns;
    int playing = 0;
    // The first samples are repeated after the end, so any stretch can be read in one piece.
    static constexpr size_t overlap = Sinc::mostTaps + 16;
    std::vector<float> ring[2];
    int64_t mask = 0, w = -1, validFrom = 0;
    double rate = 48000, stillRate = 0.01, pos = 0, loopSamples = 0, still = 1, headLevel = 1, gainNow = 1,
           gainRest = 0;
    int timeHint = 0, volumeHint = 0, gainLeft = 0, gainLength = 1, timeColumn = -1, volumeColumn = -1;
    bool wasPlaying = false, first = true, firstSample = true, changed = false, timeWasOn = true, volumeWasOn = true,
         edge = false, leading = false; // leading: the next jump is fading in
    Head head;
    Fade fade;
    std::array<float, 2> lastOut{}, lastHead{};
    Smooth mix, amount, lowsMix;
    float lowsHz = 0;                  // where the split is going, 0 = off
    double lowsNow = 0, lowsGlide = 1; // where it is
    Split split;
    std::array<Crossover, 2> lows, highs, dryHighs;
};
} // namespace clutch
