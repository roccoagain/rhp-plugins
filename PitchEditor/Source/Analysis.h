#pragma once
#include <Notes.h>
#include <cstdint>
#include <memory>
#include <vector>

// Listens to a whole recording of one voice: its pitch, each vibration of the vocal cords, and the notes. Free of JUCE.
// Everything here is offline, so it can look at what comes later as well as what came before.
namespace pitched {
using Audio = std::vector<std::vector<float>>; // one vector per channel
constexpr double pi = 3.14159265358979323846;

// One vibration of the voice.
struct Mark {
    double pos;    // sample time of its peak
    double period; // samples
};
// A stretch where the voice has a pitch, from its first mark to its last.
struct Voiced {
    int64_t a, b;
    int first, last; // places in marks
};
// A piece of the recording that is edited as one thing. Notes never overlap; what lies between them is a gap.
struct Note {
    int64_t a = 0, b = 0;                           // where it is in the recording
    int64_t voice = 0;                              // where its vowel starts, after any consonant
    bool pitched = true;                            // false: a breath or a noise
    float centre = 0;                               // the note that was sung
    std::shared_ptr<const std::vector<float>> slow; // the slow part of its pitch curve, around centre, one per frame

    // Edits
    int64_t from = 0, to = 0;     // where it plays, from the start of the recording
    float pitch = 0;              // the note it plays
    float vibrato = 1, drift = 1; // how much of the fast and slow pitch movement is kept; 1 = as sung
    float formant = 0;            // semitones
    float gain = 0, esses = 0;    // dB; esses is for the parts without a pitch
    bool muted = false, selected = false;
};

struct Analysis {
    double rate = 48000;
    int64_t length = 0;
    int hop = 240;                   // samples between frames
    std::vector<float> pitch, level; // per frame: MIDI note, 0 = none; and RMS
    std::vector<Mark> marks;
    std::vector<Voiced> voiced;
    std::vector<Note> notes;
    float gate = 0;        // quieter than this is silence
    float loudest = 1e-6f; // the highest level

    int frames() const { return (int)pitch.size(); }
    int frameOf(int64_t t) const { return std::clamp((int)((t + hop / 2) / hop), 0, frames() - 1); }
    // The sung note at time t, or 0 if nothing nearby has a pitch.
    float pitchAt(double t) const {
        const double x = std::clamp(t / hop, 0.0, frames() - 1.0);
        const int i = (int)x, j = std::min(i + 1, frames() - 1);
        const float p = pitch[(size_t)i], q = pitch[(size_t)j], u = (float)(x - i);
        if (p > 0 && q > 0)
            return p + (q - p) * u;
        if (p > 0 || q > 0)
            return p > 0 ? p : q;
        for (int d = 1; d < 8; ++d)
            for (int k : {i - d, i + 1 + d})
                if (k >= 0 && k < frames() && pitch[(size_t)k] > 0)
                    return pitch[(size_t)k];
        return 0;
    }
};

// The note a stretch of singing is heard as. Loud, settled moments count most; scoops and tails hardly count.
inline float centreOf(const Analysis &an, int64_t a, int64_t b) {
    std::vector<std::pair<float, float>> v;
    float total = 0;
    for (int i = an.frameOf(a), end = an.frameOf(b); i <= end; ++i) {
        const float p = an.pitch[(size_t)i];
        if (p <= 0)
            continue;
        auto near = [&](int k) {
            const float q = k >= 0 && k < an.frames() ? an.pitch[(size_t)k] : 0.f;
            return q > 0 ? q : p;
        };
        const float slope = (near(i + 3) - near(i - 3)) / 0.6f; // 1 = 20 semitones a second
        const float w = an.level[(size_t)i] / (1 + slope * slope * 8) + 1e-9f;
        v.push_back({p, w});
        total += w;
    }
    if (v.empty())
        return 0;
    std::sort(v.begin(), v.end());
    float sum = 0;
    for (auto &[p, w] : v)
        if ((sum += w) >= total / 2)
            return p;
    return v.back().first;
}
// The slow wander of a note around its centre. What is left over is vibrato and other quick movement.
inline std::shared_ptr<const std::vector<float>> slowOf(const Analysis &an, const Note &n) {
    const int first = an.frameOf(n.a), count = an.frameOf(n.b) - first + 1, reach = 50;
    const double width = 0.1 * an.rate / an.hop;
    auto out = std::make_shared<std::vector<float>>((size_t)std::max(1, count), 0.f);
    for (int i = 0; i < count; ++i) {
        double sum = 0, weight = 0;
        for (int k = std::max(0, i - reach); k <= std::min(count - 1, i + reach); ++k)
            if (const float p = an.pitch[(size_t)(first + k)]; p > 0) {
                const double w = std::exp(-0.5 * (k - i) * (k - i) / (width * width));
                sum += w * (p - n.centre);
                weight += w;
            }
        (*out)[(size_t)i] = weight > 1e-6 ? (float)(sum / weight) : 0.f;
    }
    return out;
}
// Works out everything about a note that follows from where it starts and ends.
inline void measure(const Analysis &an, Note &n) {
    n.centre = centreOf(an, n.a, n.b);
    n.pitched = n.centre > 0;
    n.voice = n.a;
    for (auto &v : an.voiced)
        if (v.b > n.a && v.a < n.b) {
            n.voice = std::max(n.a, v.a);
            break;
        }
    n.slow = slowOf(an, n);
}

class Analyser {
public:
    static constexpr double lowest = 65, highest = 1100; // Hz

    static Analysis run(const Audio &audio, double rate) {
        Analyser a;
        a.an.rate = rate;
        a.an.length = audio.empty() ? 0 : (int64_t)audio[0].size();
        a.an.hop = std::max(1, (int)std::lround(rate * 0.005));
        a.x.assign((size_t)a.an.length, 0.f);
        for (auto &c : audio)
            for (size_t i = 0; i < c.size(); ++i)
                a.x[i] += c[i] / (float)audio.size();
        const int frames = (int)(a.an.length / a.an.hop) + 1;
        a.an.pitch.assign((size_t)frames, 0.f);
        a.an.level.assign((size_t)frames, 0.f);
        if (a.an.length < (int64_t)(rate * 0.05))
            return std::move(a.an);
        a.levels();
        a.follow();
        a.tidy();
        a.place();
        a.divide();
        return std::move(a.an);
    }

private:
    Analysis an;
    std::vector<float> x; // both channels together

    float at(int64_t t) const { return t >= 0 && t < an.length ? x[(size_t)t] : 0.f; }

    void levels() {
        const int half = an.hop;
        for (int f = 0; f < an.frames(); ++f) {
            double sum = 0;
            for (int i = -half; i < half; ++i) {
                const double v = at((int64_t)f * an.hop + i);
                sum += v * v;
            }
            an.level[(size_t)f] = (float)std::sqrt(sum / (2 * half));
        }
        auto sorted = an.level;
        std::sort(sorted.begin(), sorted.end());
        an.loudest = std::max(1e-6f, sorted.back());
        const float loud = sorted[(size_t)((double)(sorted.size() - 1) * 0.97)];
        an.gate = std::max(0.0008f, loud * 0.012f); // -62 dB, or 38 dB under the loud parts
    }

    // Pitch: YIN gives a few likely answers for every moment, then the smoothest path through them all wins. That is
    // what keeps a moment of doubt from turning into an octave jump.
    void follow() {
        const int step = std::max(1, (int)std::lround(an.rate / 24000));
        const double slowRate = an.rate / step;
        const int longest = (int)std::ceil(slowRate / lowest) + 1, shortest = std::max(2, (int)(slowRate / highest));
        // A copy without the highs, at about 24 kHz. The filter looks both ways, so nothing moves in time.
        const int taps = 24 * step;
        std::vector<float> fir((size_t)(2 * taps + 1));
        double sum = 0;
        for (int k = -taps; k <= taps; ++k) {
            const double u = 2 * 2500 / an.rate * k, w = 0.5 + 0.5 * std::cos(pi * k / (taps + 1));
            sum += fir[(size_t)(k + taps)] = (float)(w * (k == 0 ? 1 : std::sin(pi * u) / (pi * u)));
        }
        const int64_t n = an.length / step + 1, pad = longest * 2;
        std::vector<float> slow((size_t)(n + 2 * pad), 0.f);
        for (int64_t i = 0; i < n; ++i) {
            float v = 0;
            for (int k = -taps; k <= taps; ++k)
                v += fir[(size_t)(k + taps)] * at(i * step + k);
            slow[(size_t)(i + pad)] = v / (float)sum;
        }

        struct State {
            float note, cost;
            int from;
        };
        constexpr float noPitch = 0.3f, change = 0.12f; // cost of having no pitch, and of starting or stopping one
        std::vector<std::vector<State>> path((size_t)an.frames());
        std::vector<float> diff((size_t)longest + 2, 1.f);
        for (int f = 0; f < an.frames(); ++f) {
            auto &now = path[(size_t)f];
            const bool silent = an.level[(size_t)f] < an.gate;
            now.push_back({0, silent ? 0 : noPitch, 0});
            if (!silent) {
                const int64_t centre = std::min<int64_t>(n - 1, (int64_t)f * an.hop / step) + pad;
                double running = 0;
                for (int lag = 1; lag <= longest; ++lag) {
                    const float *a = slow.data() + centre - (longest + lag) / 2, *b = a + lag;
                    float d[8]{}, total = 0;
                    for (int i = 0; i + 8 <= longest; i += 8)
                        for (int k = 0; k < 8; ++k) {
                            const float e = a[i + k] - b[i + k];
                            d[k] += e * e;
                        }
                    for (float v : d)
                        total += v;
                    running += total;
                    diff[(size_t)lag] = running > 0 ? (float)(total * lag / running) : 1.f;
                }
                for (int lag = shortest; lag < longest; ++lag) {
                    const double a = diff[(size_t)lag - 1], m = diff[(size_t)lag], c = diff[(size_t)lag + 1];
                    if (m > 0.6 || m > a || m >= c)
                        continue;
                    const double at = lag + std::clamp(0.5 * (a - c) / (a - 2 * m + c + 1e-12), -0.5, 0.5);
                    // Twice the true period repeats just as well, so longer periods pay a little.
                    const float cost = (float)(m + 0.05 * std::log2(at / shortest));
                    now.push_back({(float)dsp::noteOf(slowRate / at), cost, 0});
                }
                if (now.size() > 8) {
                    std::sort(now.begin() + 1, now.end(), [](auto &a, auto &b) { return a.cost < b.cost; });
                    now.resize(8);
                }
            }
            if (f == 0)
                continue;
            const auto &before = path[(size_t)f - 1];
            for (auto &s : now) {
                float best = 1e30f;
                for (int k = 0; k < (int)before.size(); ++k) {
                    const auto &q = before[(size_t)k];
                    const bool was = q.note > 0, is = s.note > 0;
                    const float c = q.cost + (was != is ? change
                                              : is      ? std::min(0.6f, 0.05f * std::abs(s.note - q.note))
                                                        : 0.f);
                    if (c < best) {
                        best = c;
                        s.from = k;
                    }
                }
                s.cost += best;
            }
        }
        int k = 0;
        for (int i = 1; i < (int)path.back().size(); ++i)
            if (path.back()[(size_t)i].cost < path.back()[(size_t)k].cost)
                k = i;
        for (int f = an.frames(); --f >= 0;) {
            const auto &s = path[(size_t)f][(size_t)k];
            an.pitch[(size_t)f] = s.note;
            k = s.from;
        }
    }

    // fn (first, last) for every run of frames where test (frame) is true.
    template <class Test, class Fn> static void runs(int from, int to, Test test, Fn fn) {
        for (int i = from; i < to;) {
            if (!test(i)) {
                ++i;
                continue;
            }
            int e = i;
            while (e + 1 < to && test(e + 1))
                ++e;
            fn(i, e);
            i = e + 1;
        }
    }

    void tidy() {
        auto &p = an.pitch;
        const int n = an.frames();
        runs(
            0, n, [&](int i) { return p[(size_t)i] <= 0; },
            [&](int a, int b) { // a hole of a few frames in the middle of a note
                if (a == 0 || b == n - 1 || b - a >= 3)
                    return;
                const float l = p[(size_t)a - 1], r = p[(size_t)b + 1];
                if (std::abs(l - r) < 2)
                    for (int i = a; i <= b; ++i)
                        p[(size_t)i] = l + (r - l) * (float)(i - a + 1) / (float)(b - a + 2);
            });
        const auto raw = p;
        for (int i = 1; i + 1 < n; ++i) {
            const float a = raw[(size_t)i - 1], b = raw[(size_t)i], c = raw[(size_t)i + 1];
            if (a > 0 && b > 0 && c > 0)
                p[(size_t)i] = std::max(std::min(a, b), std::min(std::max(a, b), c));
        }
        runs(
            0, n, [&](int i) { return p[(size_t)i] > 0; }, [&](int a, int b) { // too short to be a note
                if (b - a < 5)
                    std::fill(p.begin() + a, p.begin() + b + 1, 0.f);
            });
    }

    // Marks: from the loudest vibration of each stretch outwards, each where the sound looks most like the last one.
    void place() {
        runs(
            0, an.frames(), [&](int i) { return an.pitch[(size_t)i] > 0; },
            [&](int f0, int f1) {
                const double a = (double)f0 * an.hop, b = std::min<double>((double)f1 * an.hop, (double)an.length - 1);
                int loud = f0;
                for (int f = f0; f <= f1; ++f)
                    if (an.level[(size_t)f] > an.level[(size_t)loud])
                        loud = f;
                auto period = [&](double t) { return an.rate / dsp::hzOf(an.pitchAt(std::clamp(t, a, b))); };
                const double centre = (double)loud * an.hop, p0 = period(centre);
                int64_t top = (int64_t)centre;
                for (auto t = (int64_t)(centre - p0 / 2); t < (int64_t)(centre + p0 / 2); ++t)
                    if (std::abs(at(t - 1) + 2 * at(t) + at(t + 1)) > std::abs(at(top - 1) + 2 * at(top) + at(top + 1)))
                        top = t;
                const float sign = at(top) < 0 ? -1.f : 1.f;
                std::vector<double> back, on{(double)top};
                for (double t = (double)top;;) {
                    t = match(t, -period(t), sign);
                    if (t < a || (!back.empty() && t >= back.back()))
                        break;
                    back.push_back(t);
                }
                for (double t = (double)top;;) {
                    t = match(t, period(t), sign);
                    if (t > b || t <= on.back())
                        break;
                    on.push_back(t);
                }
                on.insert(on.begin(), back.rbegin(), back.rend());
                if (on.size() < 4) {
                    for (int f = f0; f <= f1; ++f)
                        an.pitch[(size_t)f] = 0;
                    return;
                }
                const int first = (int)an.marks.size();
                // The ends are whole samples, so that the sound on either side can join on exactly.
                on.front() = std::round(on.front());
                on.back() = std::round(on.back());
                for (size_t i = 0; i < on.size(); ++i)
                    an.marks.push_back({on[i], period(on[i])});
                an.voiced.push_back({(int64_t)on.front(), (int64_t)on.back(), first, (int)an.marks.size() - 1});
            });
    }
    double match(double last, double lag, float sign) const {
        const auto from = (int64_t)std::llround(last);
        const double length = std::abs(lag);
        const int middle = (int)std::lround(lag), reach = std::max(2, (int)std::ceil(length * 0.12)),
                  half = std::max(4, (int)(length * 0.5)), skip = std::max(1, (int)std::lround(an.rate / 24000));
        float top = 1e-9f;
        for (int k = -reach; k <= reach; ++k)
            top = std::max(top, std::abs(at(from + middle + k)));
        auto score = [&](int d) {
            float xy = 0, xx = 1e-12f, yy = 1e-12f;
            for (int i = -half; i <= half; i += skip) {
                const float p = at(from + i), q = at(from + d + i);
                xy += p * q;
                xx += p * p;
                yy += q * q;
            }
            // Slightly prefers peaks, so the marks don't wander off over a long note.
            return xy / std::sqrt(xx * yy) + 0.05f * sign * at(from + d) / top;
        };
        int best = middle;
        float high = -10;
        for (int k = -reach; k <= reach; ++k)
            if (const float s = score(middle + k); s > high) {
                high = s;
                best = middle + k;
            }
        const float l = score(best - 1), r = score(best + 1), bend = l - 2 * high + r;
        return (double)from + best + (bend < -1e-9f ? std::clamp(0.5f * (l - r) / bend, -0.5f, 0.5f) : 0.f);
    }

    // ------------------------------------------------------------ Notes
    struct Part {
        int a, b; // frames, both inside
    };
    // The best staircase through a pitch curve. Every step costs, so vibrato and slides don't become notes.
    std::vector<Part> staircase(int f0, int f1) const {
        constexpr float grid = 0.25f, stepCost = 10; // 10 = being a semitone off for 50 ms
        float lo = 200, hi = 0;
        for (int f = f0; f <= f1; ++f) {
            lo = std::min(lo, an.pitch[(size_t)f]);
            hi = std::max(hi, an.pitch[(size_t)f]);
        }
        const int levels = (int)((hi - lo) / grid) + 2, n = f1 - f0 + 1;
        std::vector<float> cost((size_t)levels, 0.f);
        std::vector<int16_t> from((size_t)(levels * n));
        for (int i = 0; i < n; ++i) {
            const int best = (int)(std::min_element(cost.begin(), cost.end()) - cost.begin());
            const float jump = cost[(size_t)best] + stepCost;
            for (int s = 0; s < levels; ++s) {
                const bool stay = cost[(size_t)s] <= jump;
                from[(size_t)(i * levels + s)] = (int16_t)(stay ? s : best);
                cost[(size_t)s] = (stay ? cost[(size_t)s] : jump) +
                                  std::min(3.f, std::abs(an.pitch[(size_t)(f0 + i)] - lo - (float)s * grid));
            }
        }
        std::vector<Part> parts;
        int s = (int)(std::min_element(cost.begin(), cost.end()) - cost.begin()), end = n - 1;
        for (int i = n - 1; i >= 0; --i) {
            const int was = from[(size_t)(i * levels + s)];
            if (was != s && i > 0) {
                parts.insert(parts.begin(), {f0 + i, f0 + end});
                end = i - 1;
            }
            s = was;
        }
        parts.insert(parts.begin(), {f0, f0 + end});
        return parts;
    }
    float centre(const Part &p) const { return centreOf(an, (int64_t)p.a * an.hop, (int64_t)p.b * an.hop); }

    std::vector<Part> notesIn(int f0, int f1) const {
        auto parts = staircase(f0, f1);
        auto join = [&](size_t i) { // with the one after
            parts[i].b = parts[i + 1].b;
            parts.erase(parts.begin() + (std::ptrdiff_t)i + 1);
        };
        for (bool again = true; again && parts.size() > 1;) { // too short to be a note: part of the nearest neighbour
            again = false;
            for (size_t i = 0; i < parts.size() && parts.size() > 1; ++i)
                if (parts[i].b - parts[i].a < 14) {
                    const float c = centre(parts[i]);
                    const bool left = i > 0 && (i + 1 == parts.size() || std::abs(centre(parts[i - 1]) - c) <
                                                                             std::abs(centre(parts[i + 1]) - c));
                    join(left ? i - 1 : i);
                    again = true;
                    break;
                }
        }
        for (size_t i = 0; i + 1 < parts.size();)
            if (std::abs(centre(parts[i]) - centre(parts[i + 1])) < 0.6f)
                join(i);
            else
                ++i;
        // The same note sung twice without a break: the level dips in between.
        std::vector<Part> out;
        for (auto p : parts) {
            for (int f = p.a + 14; f <= p.b - 14; ++f) {
                auto smooth = [&](int k) {
                    return (an.level[(size_t)k - 1] + an.level[(size_t)k] + an.level[(size_t)k + 1]) / 3;
                };
                const float v = smooth(f);
                float l = 0, r = 0;
                bool bottom = true;
                for (int k = 1; k <= 24; ++k) {
                    if (f - k > p.a) {
                        l = std::max(l, smooth(f - k));
                        bottom &= k > 8 || smooth(f - k) >= v;
                    }
                    if (f + k < p.b) {
                        r = std::max(r, smooth(f + k));
                        bottom &= k > 8 || smooth(f + k) >= v;
                    }
                }
                if (bottom && v < 0.42f * std::min(l, r)) {
                    out.push_back({p.a, f - 1});
                    p.a = f;
                    f += 13;
                }
            }
            out.push_back(p);
        }
        return out;
    }

    // Cuts the recording into notes. A consonant belongs to the vowel after it; a breath is a note of its own.
    void divide() {
        const int near = 6, longConsonant = 60; // frames: 30 ms and 300 ms
        std::vector<Note> sung;
        auto add = [](std::vector<Note> &to, int64_t a, int64_t b) {
            Note n;
            n.a = a;
            n.b = b;
            to.push_back(n);
        };
        for (auto &v : an.voiced) {
            const auto parts = notesIn(an.frameOf(v.a), an.frameOf(v.b));
            for (size_t i = 0; i < parts.size(); ++i)
                add(sung, i == 0 ? v.a : (int64_t)parts[i].a * an.hop,
                    i + 1 == parts.size() ? v.b : (int64_t)parts[i + 1].a * an.hop);
        }
        std::vector<Note> noises;
        for (size_t i = 0; i <= sung.size(); ++i) {
            Note *left = i > 0 ? &sung[i - 1] : nullptr, *right = i < sung.size() ? &sung[i] : nullptr;
            const int64_t lo = left ? left->b : 0, hi = right ? right->a : an.length;
            if (hi <= lo)
                continue;
            const int f0 = (int)(lo / an.hop) + (left ? 1 : 0), f1 = right ? (int)(hi / an.hop) : an.frames();
            int64_t leftEnd = lo, rightStart = hi;
            std::vector<Part> found;
            runs(
                f0, f1, [&](int f) { return an.level[(size_t)f] >= an.gate; },
                [&](int a, int b) {
                    if (!found.empty() && a - found.back().b < 4)
                        found.back().b = b;
                    else
                        found.push_back({a, b});
                });
            for (auto &r : found) {
                const int64_t a = std::max(lo, (int64_t)r.a * an.hop - an.hop / 2),
                              b = std::min(hi, (int64_t)r.b * an.hop + an.hop / 2);
                const int size = r.b - r.a;
                const bool meetsRight = right && r.b >= f1 - near, meetsLeft = left && r.a <= f0 + near;
                if (meetsRight && size <= longConsonant)
                    rightStart = meetsLeft && a - lo < an.hop * near ? lo : a;
                else if (meetsLeft && size <= longConsonant)
                    leftEnd = b;
                else if (size >= 8)
                    add(noises, meetsLeft ? lo : a, meetsRight ? hi : b);
            }
            if (left)
                left->b = leftEnd;
            if (right)
                right->a = std::max(rightStart, leftEnd);
        }
        sung.insert(sung.end(), noises.begin(), noises.end());
        std::sort(sung.begin(), sung.end(), [](auto &a, auto &b) { return a.a < b.a; });
        // Where there is silence to spare, notes take a few milliseconds of it, so nothing is cut at its edge.
        const int64_t spare = 2 * an.hop;
        for (size_t i = 0; i < sung.size(); ++i) {
            const int64_t before = i > 0 ? sung[i - 1].b : 0, after = i + 1 < sung.size() ? sung[i + 1].a : an.length;
            if (sung[i].a - before > 3 * spare)
                sung[i].a -= spare;
            if (after - sung[i].b > 3 * spare)
                sung[i].b += spare;
        }
        for (auto &n : sung) {
            measure(an, n);
            n.pitch = n.centre;
            n.from = n.a;
            n.to = n.b;
        }
        an.notes = std::move(sung);
    }
};
} // namespace pitched
