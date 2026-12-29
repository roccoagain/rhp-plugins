#pragma once
#include <Fast.h>
#include <ManyFft.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

// Blurs a sound the way a lens blurs a picture, and can take the blur away again.
//
// Every frequency is moved a little earlier or later in time, each by its own amount, and nothing else is changed. The
// amounts are the same in every copy of the plugin and are scaled by one number, the blur. So two blurs in a row add
// up, and a blur followed by its opposite gives back the original, even when other sounds were mixed in between. That
// is what lets one copy on a bus bring one track into focus.
namespace bellows {
struct Settings {
    float focus = 1, depth = 1; // where the lens is set and where the sound is, 1 = closest: sharp when equal
    float glide = 0;            // seconds the focus takes to arrive
    float keepLows = 0;         // Hz below which nothing is blurred; 0 = blur everything
    float mix = 1;
    bool bypass = false;
    // Being turned by hand right now, so it should be heard at once.
    bool turningFocus = false, turningDepth = false;
};

// How far each frequency moves at full blur, as a phase curve.
class Scatter {
public:
    static constexpr double most = 0.36;   // seconds a frequency can move, either way
    static constexpr double cellHz = 15;   // neighbouring frequencies this close move together
    static constexpr double curveHz = 5.5; // rounds the corners between cells, which would ring for long

    // The phase at full blur, in radians. The same at every sample rate.
    static double at(double hz) {
        // The average of the straight-line version over a short stretch.
        double sum = 0;
        for (int i = -7; i <= 7; ++i)
            sum += straight(hz + curveHz * i / 8) * (1 + std::cos(juce::MathConstants<double>::pi * i / 8)) / 16;
        return sum;
    }

private:
    // Cells come in pairs that move opposite ways by the same amount, so the phase returns to zero after each pair.
    // It stays small that way, and turning the blur slowly never cancels anything out.
    static double straight(double hz) {
        if (hz <= 0)
            return hz < 0 ? -straight(-hz) : 0;
        const auto pair = (uint32_t)(hz / (2 * cellHz));
        const double u = hz / cellHz - 2.0 * pair, tent = u < 1 ? u : 2 - u;
        return shift(pair) * most * 2 * juce::MathConstants<double>::pi * cellHz * tent;
    }
    static double shift(uint32_t pair) { // -1 to 1, scattered but always the same
        uint32_t h = pair * 2654435761u + 12345u;
        h = (h ^ (h >> 16)) * 0x45d9f3bu;
        h = (h ^ (h >> 16)) * 0x45d9f3bu;
        h ^= h >> 16;
        return h / 2147483648.0 - 1;
    }
};

class Engine {
public:
    // Filled in for the window.
    struct View {
        std::atomic<float> blur{0}, focus{1};         // what is heard right now; blur is -1 to 1
        std::array<std::atomic<float>, 8192> sound{}; // the last of what came out, left and right together
        std::atomic<juce::uint32> soundAt{0};         // where the next sample goes, always counting up
        std::atomic<float> rate{0};
    } view;

    static int hopFor(double rate) { return 1024 << std::max(0, (int)std::lround(std::log2(rate / 48000))); }
    static int reachFor(double rate) { // how far into the future a blurred sound looks, in samples
        const int hop = hopFor(rate);
        return (int)std::ceil(0.5 * rate / hop) * hop;
    }
    static int latencyFor(double rate) { return reachFor(rate) + 3 * hopFor(rate); }

    void prepare(double newRate) {
        if (rate == newRate)
            return reset();
        rate = newRate;
        view.rate = (float)rate;
        hop = hopFor(rate);
        reach = reachFor(rate);
        latency = latencyFor(rate);
        step = hop / stepsPerHop;
        int order = 1;
        while ((1 << order) < 2 * (reach + 2 * hop))
            ++order;
        size = 1 << order;
        // One big transform is done as many small ones, so the work can be spread evenly over time.
        columns = 1 << (order / 2);
        rows = size / columns;
        rowFft.prepare(columns);
        columnFft.prepare(rows);
        for (auto *v : {&re, &im, &turnRe, &turnIm, &phase, &hz})
            v->assign((size_t)size, 0.f);
        std::vector<float> curve((size_t)size / 2 + 1);
        for (int k = 0; k <= size / 2; ++k)
            curve[(size_t)k] = (float)Scatter::at(k * rate / size);
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < columns; ++c) {
                const double a = -2 * juce::MathConstants<double>::pi * r * c / size;
                const auto i = index(r, c);
                turnRe[i] = (float)std::cos(a);
                turnIm[i] = (float)std::sin(a);
                const int k = r + rows * c, up = k <= size / 2 ? k : size - k;
                phase[i] = k == size / 2 ? 0 : k < size / 2 ? curve[(size_t)up] : -curve[(size_t)up];
                hz[i] = (float)(up * rate / size);
            }
        // How alike a sound is before and after a blur of a given size.
        for (int i = 0; i < (int)alike.size(); ++i) {
            double sum = 0;
            for (int k = 0; k < size / 2; k += 7)
                sum += std::cos(curve[(size_t)k] * 2.0 * i / (double)(alike.size() - 1));
            alike[(size_t)i] = (float)(sum / std::ceil(size / 2 / 7.0));
        }
        for (auto &h : heard)
            h.assign((size_t)size * 2, 0.f);
        for (auto &f : frames)
            for (auto &o : f.out)
                o.assign((size_t)hop * 2, 0.f);
        plans.assign(1024, {});
        lineRe.assign((size_t)rows * lanes, 0.f);
        lineIm = lineRe;
        reset();
    }

    void reset() {
        for (auto &h : heard)
            std::fill(h.begin(), h.end(), 0.f);
        for (auto &f : frames) {
            for (auto &o : f.out)
                std::fill(o.begin(), o.end(), 0.f);
            f.plan = {};
        }
        now = 0;
        fresh = true;
        unitsDone = units();
    }

    void process(float *const *io, int channels, int n, const Settings &s) {
        channels = std::min(channels, 2);
        for (int i = 0; i < n;) {
            const int into = (int)(now % step), count = std::min(n - i, step - into);
            if (into == 0) {
                follow(s);
                if (now % hop == 0)
                    beginHop();
            }
            for (int c = 0; c < 2; ++c) {
                const float *from = io[std::min(c, channels - 1)] + i;
                for (int j = 0; j < count; ++j)
                    heard[(size_t)c][wrap(now + j)] = from[j];
            }
            play(io, channels, i, count, s.bypass);
            now += count;
            i += count;
            workUntil((int)((now - 1) % hop) + 1);
        }
    }

private:
    static constexpr int stepsPerHop = 32;
    static constexpr int lanes = dsp::ManyFft::lanes;
    struct Plan { // what the settings ask for at one moment
        float focus = 1, depth = 1, lows = 0, mix = 1;
        float blur() const { return juce::jlimit(-1.f, 1.f, depth - focus); }
    };
    struct Frame { // two hops of sound with one blur
        Plan plan;
        std::array<std::vector<float>, 2> out;
    };
    // Eight rows lie side by side, so they can be worked on together.
    size_t index(int row, int column) const {
        return (size_t)(row / lanes * columns + column) * lanes + (size_t)(row % lanes);
    }
    size_t wrap(int64_t t) const { return (size_t)(t & (2 * (int64_t)size - 1)); }
    Plan &planAt(int64_t t) { return plans[(size_t)((t / step) & (int64_t)(plans.size() - 1))]; }
    float likeness(float blur) const {
        const float x = std::min(1.f, std::abs(blur) / 2) * (float)(alike.size() - 1);
        const auto i = std::min((size_t)x, alike.size() - 2);
        return alike[i] + (x - (float)i) * (alike[i + 1] - alike[i]);
    }
    // Two versions of a sound mixed together lose level where they differ. This makes up for it.
    static float evenOut(float a, float b, float like) {
        return 1 / std::sqrt(std::max(0.05f, a * a + b * b + 2 * a * b * like));
    }

    // Writes down what the settings ask for now. It is heard one latency later, together with the sound that came in at
    // the same time, so automation lands exactly where it was drawn.
    void follow(const Settings &s) {
        if (fresh)
            place = {s.focus, 0};
        if (s.glide < 0.002f) {
            place = {s.focus, 0};
        } else {
            // A spring that arrives without swinging past, and is there after about the glide time.
            const float dt = (float)step / (float)rate, w = 5 / s.glide, e = std::exp(-w * dt), x = place[0] - s.focus,
                        v = place[1], k = (v + w * x) * dt;
            place = {s.focus + (x + k) * e, (v - w * k) * e};
            if (std::abs(place[0] - s.focus) < 1e-4f && std::abs(place[1]) < 1e-3f)
                place = {s.focus, 0};
        }
        const Plan p{place[0], s.depth, s.keepLows, s.mix};
        planAt(now) = p;
        // Whatever is still on its way is planned again.
        if (fresh || s.turningFocus || s.turningDepth)
            for (int64_t t = now - latency - hop; t < now; t += step) {
                auto &old = planAt(t + (int64_t)plans.size() * step);
                if (fresh)
                    old = p;
                if (s.turningFocus)
                    old.focus = p.focus;
                if (s.turningDepth)
                    old.depth = p.depth;
            }
        if (fresh) {
            for (auto &f : frames)
                f.plan = p;
            shown = p;
        }
        fresh = false;
    }

    // Called every hop. The frame that was being worked on is done, and the next one starts.
    void beginHop() {
        std::swap(frames[0], frames[1]);
        std::swap(frames[1], frames[2]); // 0 fades into 1 now, and 2 is worked on
        frameAt = now - hop - reach;
        auto &f = frames[2];
        f.plan = planAt(frameAt + (int64_t)plans.size() * step);
        available = now;
        unitsDone = 0;
        if (f.plan.blur() == 0) { // nothing to do, and this way it is the original to the last bit
            for (size_t c = 0; c < 2; ++c)
                for (int i = 0; i < 2 * hop; ++i)
                    f.out[c][(size_t)i] = past(c, frameAt - hop + i);
            unitsDone = units();
        }
        findSnap();
    }
    float past(size_t channel, int64_t t) const { return t < 0 || t >= available ? 0.f : heard[channel][wrap(t)]; }

    // A sudden change of blur, as on a drop, has to be heard on the exact sample and not faded over the whole hop.
    void findSnap() {
        const int64_t from = now - latency;
        const float all = std::abs(frames[1].plan.blur() - frames[0].plan.blur());
        snapAt = -1;
        if (all < 0.02f)
            return;
        float most = 0;
        const auto ahead = (int64_t)plans.size() * step;
        for (int i = 0; i < stepsPerHop; ++i) {
            const float jump =
                std::abs(planAt(from + ahead + (i + 1) * step).blur() - planAt(from + ahead + i * step).blur());
            if (jump > most) {
                most = jump;
                snapAt = (i + 1) * step;
            }
        }
        if (most < 0.6f * all)
            snapAt = -1;
    }

    void play(float *const *io, int channels, int at, int count, bool bypass) {
        const int into = (int)(now % hop), ramp = std::max(1, snapAt >= 0 ? std::min(snapAt, 4 * step) : hop);
        const int start = snapAt >= 0 ? snapAt - ramp : 0;
        const auto &a = frames[0], &b = frames[1];
        const float like = likeness(b.plan.blur() - a.plan.blur());
        const bool same = a.plan.blur() == b.plan.blur() && a.plan.lows == b.plan.lows;
        const auto next = planAt(now - latency + (int64_t)plans.size() * step);
        const float slide = 1 / (float)step, off = 1 / (0.01f * (float)rate);
        const float likeDry = likeness(b.plan.blur());
        for (int j = 0; j < count; ++j) {
            const auto i = (size_t)(into + j);
            const float w = same ? 1.f : juce::jlimit(0.f, 1.f, (float)((int)i - start + 1) / (float)ramp),
                        g = same || w == 0 || w == 1 ? 1.f : evenOut(1 - w, w, like);
            shown.mix += juce::jlimit(-slide, slide, next.mix - shown.mix);
            const float m = shown.mix, dryness = 1 - m, gm = m == 1 || m == 0 ? 1.f : evenOut(dryness, m, likeDry);
            bypassed = juce::jlimit(0.f, 1.f, bypassed + (bypass ? off : -off));
            for (int c = 0; c < channels; ++c) {
                const float dry = now + j < latency ? 0.f : heard[(size_t)c][wrap(now + j - latency)];
                float wet = b.out[(size_t)c][i];
                if (w != 1)
                    wet = g * ((1 - w) * a.out[(size_t)c][i + (size_t)hop] + w * wet);
                if (m != 1)
                    wet = gm * (m * wet + dryness * dry);
                io[c][at + j] = bypassed == 0 ? wet : bypassed == 1 ? dry : wet + bypassed * (dry - wet);
            }
        }
        for (int j = 0; j < count; ++j) {
            const auto k = view.soundAt.load(std::memory_order_relaxed);
            const float x = channels > 1 ? 0.5f * (io[0][at + j] + io[1][at + j]) : io[0][at + j];
            view.sound[k % view.sound.size()].store(x, std::memory_order_relaxed);
            view.soundAt.store(k + 1, std::memory_order_release);
        }
        view.blur = next.blur();
        view.focus = next.focus;
    }

    // The work on a frame, in small pieces: columns there, rows there and back, columns back. Measured, the three take
    // 8, 12 and 5 parts of the time, so each gets that share of the hop.
    int units() const { return (2 * columns + rows) / lanes; }
    void workUntil(int into) {
        const int there = columns / lanes, across = rows / lanes;
        const auto due = [&](int count, int before, int share) {
            const auto parts = 25 * (int64_t)into - before * (int64_t)hop;
            return (int)juce::jlimit<int64_t>(0, count, parts * count / (share * (int64_t)hop));
        };
        const int until = due(there, 0, 8) + due(across, 8, 12) + due(there, 20, 5);
        for (; unitsDone < until; ++unitsDone) {
            if (unitsDone < there)
                columnsThere(unitsDone * lanes);
            else if (unitsDone < there + across)
                rowsThereAndBack(unitsDone - there);
            else
                columnsBack((unitsDone - there - across) * lanes);
        }
    }
    // Swaps the rows and columns of a small square.
    static void turnOver(const float *__restrict from, float *__restrict to) {
        for (int i = 0; i < lanes; ++i)
            for (int k = 0; k < lanes; ++k)
                to[k * lanes + i] = from[i * lanes + k];
    }
    // Left and right travel as one complex sound. The blur treats both alike, so they come out apart again.
    void columnsThere(int c) {
        for (int r = 0; r < rows; ++r) {
            const int64_t t = frameAt - size / 2 + (int64_t)r * columns + c;
            float *x = lineRe.data() + r * lanes, *y = lineIm.data() + r * lanes;
            if (const auto a = wrap(t); t >= 0 && t + lanes <= available && a + lanes <= heard[0].size()) {
                std::copy_n(heard[0].data() + a, lanes, x);
                std::copy_n(heard[1].data() + a, lanes, y);
            } else {
                for (int k = 0; k < lanes; ++k) {
                    x[k] = past(0, t + k);
                    y[k] = past(1, t + k);
                }
            }
        }
        columnFft.run(lineRe.data(), lineIm.data());
        for (int r = 0; r < rows; r += lanes) {
            turnOver(lineRe.data() + r * lanes, re.data() + index(r, c));
            turnOver(lineIm.data() + r * lanes, im.data() + index(r, c));
        }
    }
    void rowsThereAndBack(int group) {
        const auto at = (size_t)(group * columns * lanes);
        const int n = columns * lanes;
        float *__restrict x = re.data() + at, *__restrict y = im.data() + at;
        const float *__restrict tr = turnRe.data() + at, *__restrict ti = turnIm.data() + at,
                                *__restrict p = phase.data() + at, *__restrict f = hz.data() + at;
        const float blur = frames[2].plan.blur(), lows = frames[2].plan.lows, slope = 1 / std::max(60.f, lows),
                    scale = 1 / (float)size;
        for (int i = 0; i < n; ++i) {
            const float a = x[i] * tr[i] - y[i] * ti[i], b = x[i] * ti[i] + y[i] * tr[i];
            x[i] = a;
            y[i] = b;
        }
        rowFft.run(x, y);
        for (int i = 0; i < n; ++i) {
            const float up = std::min(1.f, std::max(0.f, (f[i] - lows) * slope)),
                        much = lows > 0 ? up * up * (3 - 2 * up) : 1.f;
            float s, c;
            dsp::fastSinCos(blur * p[i] * much, s, c);
            const float a = x[i] * c - y[i] * s, b = x[i] * s + y[i] * c;
            x[i] = a * scale;
            y[i] = b * scale;
        }
        rowFft.run(y, x);
        for (int i = 0; i < n; ++i) {
            const float a = x[i] * tr[i] + y[i] * ti[i], b = y[i] * tr[i] - x[i] * ti[i];
            x[i] = a;
            y[i] = b;
        }
    }
    void columnsBack(int c) {
        for (int r = 0; r < rows; r += lanes) {
            turnOver(re.data() + index(r, c), lineRe.data() + r * lanes);
            turnOver(im.data() + index(r, c), lineIm.data() + r * lanes);
        }
        columnFft.run(lineIm.data(), lineRe.data());
        // Only the middle is free of the edges.
        const int first = size / 2 - hop;
        for (int r = first / columns; r <= (first + 2 * hop - 1) / columns; ++r)
            for (int k = 0; k < lanes; ++k)
                if (const int i = r * columns + c + k - first; i >= 0 && i < 2 * hop) {
                    frames[2].out[0][(size_t)i] = lineRe[(size_t)(r * lanes + k)];
                    frames[2].out[1][(size_t)i] = lineIm[(size_t)(r * lanes + k)];
                }
    }

    double rate = 0;
    int hop = 0, reach = 0, latency = 0, step = 1, size = 0, rows = 0, columns = 0;
    dsp::ManyFft rowFft, columnFft;
    std::vector<float> re, im, turnRe, turnIm, phase, hz, lineRe, lineIm;
    std::array<float, 513> alike{};
    std::array<std::vector<float>, 2> heard;
    std::vector<Plan> plans;
    std::array<Frame, 3> frames;
    std::array<float, 2> place{1, 0}; // where the focus is on its way, and how fast it moves
    Plan shown;
    int64_t now = 0, frameAt = 0, available = 0;
    int unitsDone = 0, snapAt = -1;
    float bypassed = 0;
    bool fresh = true;
};
} // namespace bellows
