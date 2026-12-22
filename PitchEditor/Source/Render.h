#pragma once
#include "Analysis.h"
#include <map>
#include <string>

// Turns a recording and its edited notes back into sound. Free of JUCE.
// Whatever is not edited is copied from the recording sample for sample. Where the pitch, the vowel or the length of
// singing changes, the single vibrations of the voice are laid out again, closer together or further apart (PSOLA), so
// it still sounds like the same person. Consonants are never stretched while there is vowel to stretch instead.
namespace pitched {
struct Segment {
    int64_t at = 0; // samples from the start of the recording
    std::shared_ptr<const Audio> audio;
    int64_t length() const { return audio->empty() ? 0 : (int64_t)(*audio)[0].size(); }
};
using Segments = std::vector<Segment>; // in order, without holes

inline bool pitchTouched(const Note &n) {
    return n.pitched && (n.pitch != n.centre || n.vibrato != 1 || n.drift != 1 || n.formant != 0);
}
inline bool touched(const Note &n) {
    return pitchTouched(n) || n.from != n.a || n.to != n.b || n.gain != 0 || n.esses != 0 || n.muted;
}

// The pitch note n plays at time t of the recording. Outside the note, its curve carries on.
inline float playedBy(const Analysis &an, const Note &n, double t) {
    const float sung = an.pitchAt(t);
    if (!n.slow || n.slow->empty() || !pitchTouched(n))
        return sung + n.pitch - n.centre;
    const double x = std::clamp(t / an.hop - an.frameOf(n.a), 0.0, (double)n.slow->size() - 1);
    const size_t i = (size_t)x, j = std::min(i + 1, n.slow->size() - 1);
    const float slow = (*n.slow)[i] + ((*n.slow)[j] - (*n.slow)[i]) * (float)(x - (double)i);
    return n.pitch + n.drift * slow + n.vibrato * (sung - n.centre - slow);
}

// A stretch of the recording and where it goes.
struct Piece {
    int64_t s0, s1, d0, d1;
    bool voiced;
    int note;
    bool stretched() const { return s1 - s0 != d1 - d0; }
};
// How the inside of a note is laid out: vowels take the stretching, consonants keep their length if they can.
inline void layOut(const Analysis &an, const Note &n, int index, std::vector<Piece> &out) {
    const size_t start = out.size();
    int64_t at = n.a, vowels = 0;
    for (auto &v : an.voiced) {
        const int64_t a = std::max(v.a, n.a), b = std::min(v.b, n.b);
        if (b <= a)
            continue;
        if (a > at)
            out.push_back({at, a, 0, 0, false, index});
        out.push_back({a, b, 0, 0, true, index});
        vowels += b - a;
        at = b;
    }
    if (n.b > at)
        out.push_back({at, n.b, 0, 0, false, index});
    const double length = (double)(n.to - n.from), whole = (double)(n.b - n.a), rest = whole - (double)vowels;
    double vowelRate = vowels > 0 ? (length - rest) / (double)vowels : 0, restRate = 1;
    if (vowelRate < 0.35)
        vowelRate = restRate = length / whole;
    double d = (double)n.from;
    for (size_t i = start; i < out.size(); ++i) {
        auto &p = out[i];
        p.d0 = std::llround(d);
        d += (double)(p.s1 - p.s0) * (p.voiced ? vowelRate : restRate);
        p.d1 = i + 1 == out.size() ? n.to : std::llround(d);
    }
}
// Where time s of the recording plays.
inline double whereIs(const Analysis &an, const Note &n, int64_t s) {
    std::vector<Piece> pieces;
    layOut(an, n, 0, pieces);
    for (auto &p : pieces)
        if (s <= p.s1)
            return (double)p.d0 +
                   (double)(s - p.s0) * (double)(p.d1 - p.d0) / (double)std::max<int64_t>(1, p.s1 - p.s0);
    return (double)n.to;
}

// Reads between samples.
class Reader {
public:
    static constexpr int taps = 32, phases = 512;
    Reader() {
        for (int p = 0; p <= phases; ++p) {
            double sum = 0;
            for (int k = 0; k < taps; ++k) {
                const double u = k - (taps / 2 - 1) - (double)p / phases, w = u / (taps / 2);
                const double v = std::abs(w) >= 1     ? 0
                                 : std::abs(u) < 1e-9 ? 1
                                                      : std::sin(pi * u) / (pi * u) * (0.5 + 0.5 * std::cos(pi * w));
                table[(size_t)p][(size_t)k] = (float)v;
                sum += v;
            }
            for (auto &v : table[(size_t)p])
                v = (float)(v / sum);
        }
    }
    static const Reader &get() {
        static const Reader r;
        return r;
    }
    // get (index) gives a sample.
    template <class Get> float at(double t, Get get) const {
        const double whole = std::floor(t), part = (t - whole) * phases;
        const auto row = (size_t)part;
        const float u = (float)(part - (double)row);
        const int64_t from = (int64_t)whole - (taps / 2 - 1);
        float y = 0;
        for (size_t i = 0; i < taps; ++i)
            y += (table[row][i] + (table[std::min(row + 1, (size_t)phases)][i] - table[row][i]) * u) *
                 get(from + (int64_t)i);
        return y;
    }

private:
    std::array<std::array<float, taps>, phases + 1> table{};
};

class Renderer {
public:
    // Only notes that changed since last time are worked out again.
    Segments render(const Audio &audio, const Analysis &an, const std::vector<Note> &notes) {
        Segments out;
        std::map<std::string, std::shared_ptr<const Audio>> used;
        auto add = [&](int64_t at, const std::string &key, auto make) {
            auto &slot = used[key];
            if (!slot) {
                const auto old = cache.find(key);
                slot = old != cache.end() ? old->second : std::make_shared<const Audio>(make());
            }
            out.push_back({at, slot});
        };
        int64_t s = 0, d = 0;
        auto gap = [&](int64_t s1, int64_t d1) {
            if (d1 <= d)
                return;
            std::string key = "gap";
            for (int64_t v : {s, s1, d1 - d})
                key += ' ' + std::to_string(v);
            add(d, key, [&] {
                Audio b(audio.size(), std::vector<float>((size_t)(d1 - d), 0.f));
                loose(audio, {s, s1, 0, d1 - d, false, 0}, b);
                return b;
            });
        };
        // A note is worked out together with its neighbours only if they share a vowel.
        auto shares = [&](int64_t t) {
            return std::any_of(an.voiced.begin(), an.voiced.end(), [t](auto &v) { return v.a < t && t < v.b; });
        };
        // The gain on one side of time t, where notes i and i + 1 touch.
        auto gainAt = [&](const Note &n, int64_t t, bool left) {
            return gainOf(n, std::any_of(an.voiced.begin(), an.voiced.end(),
                                         [&](auto &v) { return left ? v.a < t && t <= v.b : v.a <= t && t < v.b; }));
        };
        for (size_t i = 0; i < notes.size();) {
            size_t e = i;
            while (e + 1 < notes.size() && notes[e + 1].a == notes[e].b && shares(notes[e].b))
                ++e;
            gap(notes[i].a, notes[i].from);
            const float before = i > 0 && notes[i - 1].b == notes[i].a ? gainAt(notes[i - 1], notes[i].a, true) : 1.f,
                        after = e + 1 < notes.size() && notes[e + 1].a == notes[e].b
                                    ? gainAt(notes[e + 1], notes[e].b, false)
                                    : 1.f;
            const std::vector<Note> group(notes.begin() + (std::ptrdiff_t)i, notes.begin() + (std::ptrdiff_t)e + 1);
            if (group.back().to > group.front().from)
                add(group.front().from, keyOf(group, before, after),
                    [&] { return sing(audio, an, group, before, after); });
            s = group.back().b;
            d = group.back().to;
            i = e + 1;
        }
        gap(an.length, an.length);
        cache = std::move(used);
        return out;
    }

private:
    std::map<std::string, std::shared_ptr<const Audio>> cache;
    struct Grain {
        double d, s;   // where its middle plays, and where it comes from
        double period; // of the recording there
        double speed;  // above 1 = a smaller throat
        bool end;      // the first and last: exactly the recording, to join on to it
    };

    static float gainOf(const Note &n, bool voiced) {
        return n.muted ? 0.f : std::pow(10.f, (n.gain + (voiced ? 0 : n.esses)) / 20);
    }
    static std::string keyOf(const std::vector<Note> &group, float before, float after) {
        std::string key;
        auto put = [&key](auto v) { key.append(reinterpret_cast<const char *>(&v), sizeof v); };
        for (auto &n : group) {
            for (int64_t v : {n.a, n.b, n.from - group.front().from, n.to - group.front().from})
                put(v);
            for (float v : {n.centre, n.pitch, n.vibrato, n.drift, n.formant, n.gain, n.esses, n.muted ? 1.f : 0.f})
                put(v);
        }
        put(before);
        put(after);
        return key;
    }
    static float sample(const std::vector<float> &x, int64_t t) {
        return t >= 0 && t < (int64_t)x.size() ? x[(size_t)t] : 0.f;
    }

    // Sound without a pitch. At its own length it is a plain copy; otherwise short overlapping snippets.
    static void loose(const Audio &audio, const Piece &p, Audio &out) {
        const int64_t length = p.d1 - p.d0;
        if (!p.stretched()) {
            for (size_t c = 0; c < audio.size(); ++c)
                for (int64_t i = 0; i < length; ++i)
                    out[c][(size_t)(p.d0 + i)] = sample(audio[c], p.s0 + i);
            return;
        }
        const int count = std::max(1, (int)std::lround((double)length / 700));
        uint32_t seed = 7;
        double lastD = 0, lastS = (double)p.s0;
        for (int k = 1; k <= count; ++k) {
            const double u = (double)k / count, d = u * (double)length;
            double s = (double)p.s0 + u * (double)(p.s1 - p.s0);
            if (k < count) { // a little chance, or a repeated snippet would hum
                seed = seed * 1664525u + 1013904223u;
                const double room = std::min({300.0, s - (double)p.s0, (double)p.s1 - s});
                s = std::round(s + room * ((seed >> 8) / 8388608.0 - 1));
            }
            for (auto i = (int64_t)std::ceil(lastD); (double)i < d; ++i) {
                const double w = pi / 2 * ((double)i - lastD) / (d - lastD);
                const auto down = (float)std::cos(w), up = (float)std::sin(w);
                const auto s0 = (int64_t)std::llround(lastS + (double)i - lastD),
                           s1 = (int64_t)std::llround(s + (double)i - d);
                for (size_t c = 0; c < audio.size(); ++c)
                    out[c][(size_t)(p.d0 + i)] = down * sample(audio[c], s0) + up * sample(audio[c], s1);
            }
            lastD = d;
            lastS = s;
        }
    }

    static Audio sing(const Audio &audio, const Analysis &an, const std::vector<Note> &group, float before,
                      float after) {
        const int64_t origin = group.front().from, length = group.back().to - origin;
        Audio out(audio.size(), std::vector<float>((size_t)length, 0.f));
        std::vector<Piece> pieces;
        for (int i = 0; i < (int)group.size(); ++i)
            layOut(an, group[(size_t)i], i, pieces);
        for (auto &p : pieces) {
            p.d0 -= origin;
            p.d1 -= origin;
        }
        for (size_t i = 0; i < pieces.size();) {
            size_t e = i;
            bool plain = true;
            if (pieces[i].voiced) {
                while (e + 1 < pieces.size() && pieces[e + 1].voiced)
                    ++e;
                for (size_t k = i; k <= e; ++k)
                    plain &= !pieces[k].stretched() && !pitchTouched(group[(size_t)pieces[k].note]);
            }
            if (!pieces[i].voiced || plain)
                for (size_t k = i; k <= e; ++k)
                    loose(audio, pieces[k], out);
            else
                vowel(audio, an, group, {pieces.begin() + (std::ptrdiff_t)i, pieces.begin() + (std::ptrdiff_t)e + 1},
                      out);
            i = e + 1;
        }
        level(an, group, pieces, before, after, out);
        return out;
    }

    static void level(const Analysis &an, const std::vector<Note> &group, const std::vector<Piece> &pieces,
                      float before, float after, Audio &out) {
        if (before == 1 && after == 1 && std::none_of(group.begin(), group.end(), [](const Note &n) {
                return n.muted || n.gain != 0 || n.esses != 0;
            }))
            return;
        const int64_t length = (int64_t)out[0].size(), half = std::max(1, (int)(an.rate * 0.004));
        std::vector<float> want((size_t)length, 1.f);
        for (auto &p : pieces) {
            std::fill(want.begin() + p.d0, want.begin() + p.d1, gainOf(group[(size_t)p.note], p.voiced));
        }
        auto at = [&](int64_t i) { return (double)(i < 0 ? before : i < length ? want[(size_t)i] : after); };
        double sum = 0;
        for (int64_t i = -half; i < half; ++i)
            sum += at(i);
        for (int64_t i = 0; i < length; ++i) {
            for (auto &c : out)
                c[(size_t)i] *= (float)(sum / (double)(2 * half));
            sum += at(i + half) - at(i - half);
        }
    }

    static void vowel(const Audio &audio, const Analysis &an, const std::vector<Note> &group,
                      const std::vector<Piece> &pieces, Audio &out) {
        const double start = (double)pieces.front().d0, end = (double)pieces.back().d1;
        // The edit in force at a moment. Two notes sung in one breath slide into each other over 50 ms.
        auto blend = [&](size_t k, double s, auto of) {
            const auto &p = pieces[k];
            const double here = of(group[(size_t)p.note]);
            for (int side : {-1, 1}) {
                if ((side < 0 && k == 0) || (side > 0 && k + 1 == pieces.size()))
                    continue;
                const auto &q = pieces[k + (size_t)side];
                const double edge = (double)(side < 0 ? p.s0 : p.s1), away = std::abs(s - edge),
                             reach = std::min({an.rate * 0.025, (double)(p.s1 - p.s0) / 2, (double)(q.s1 - q.s0) / 2});
                if (away < reach) {
                    const double u = 0.5 + 0.5 * away / reach, w = u * u * (3 - 2 * u);
                    return here * w + of(group[(size_t)q.note]) * (1 - w);
                }
            }
            return here;
        };

        std::vector<Grain> grains;
        size_t k = 0;
        int mark = 0;
        for (auto &v : an.voiced)
            if (v.a <= pieces.front().s0 && v.b >= pieces.front().s1)
                mark = v.first;
        const int firstMark = mark;
        int lastMark = mark;
        while (lastMark + 1 < (int)an.marks.size() && an.marks[(size_t)lastMark + 1].pos <= (double)pieces.back().s1)
            ++lastMark;
        grains.push_back({start, (double)pieces.front().s0, an.marks[(size_t)firstMark].period, 1, true});
        double d = start, spacing = 0;
        for (;;) {
            while (k + 1 < pieces.size() && d >= (double)pieces[k].d1)
                ++k;
            const auto &p = pieces[k];
            const double s =
                (double)p.s0 + (d - (double)p.d0) * (double)(p.s1 - p.s0) / (double)std::max<int64_t>(1, p.d1 - p.d0);
            const double note = blend(k, s, [&](const Note &n) { return (double)playedBy(an, n, s); });
            spacing = an.rate / std::clamp(dsp::hzOf(note), 30.0, 3000.0);
            if (d > start) {
                while (mark < lastMark &&
                       std::abs(an.marks[(size_t)mark + 1].pos - s) <= std::abs(an.marks[(size_t)mark].pos - s))
                    ++mark;
                const double formant = blend(k, s, [](const Note &n) { return (double)n.formant; });
                const auto &m = an.marks[(size_t)mark];
                grains.push_back({d, m.pos, m.period, std::exp2(formant / 12), false});
            }
            if (d + spacing * 1.5 > end)
                break;
            d += spacing;
        }
        // The last vibration has to land on the end. Most of the difference is spread so thinly over the whole vowel
        // that nobody hears it (5 cents); what is left goes into the last few vibrations.
        const double miss = end - (d + spacing), most = 0.003 * (d - start), thin = std::clamp(miss, -most, most);
        const int count = (int)grains.size(), over = std::min(count - 1, 4);
        for (int i = 1; i < count; ++i) {
            auto &g = grains[(size_t)i];
            g.d += thin * (g.d - start) / std::max(1.0, d - start) +
                   (miss - thin) * std::max(0, i - (count - 1 - over)) / (double)(over + 1);
        }
        grains.push_back({end, (double)pieces.back().s1, an.marks[(size_t)lastMark].period, 1, true});

        const auto &reader = Reader::get();
        Audio grain(audio.size());
        std::vector<float> mono;
        double gain = 1;
        for (size_t i = 0; i < grains.size(); ++i) {
            const auto &g = grains[i];
            const double half = g.period / g.speed, left = std::min(half, g.d - start),
                         right = std::min(half, end - g.d);
            const auto first = std::max((int64_t)std::ceil(g.d - left), (int64_t)start),
                       last = std::min((int64_t)std::floor(g.d + right), (int64_t)end - 1);
            const auto size = (size_t)std::max<int64_t>(0, last - first + 1);
            mono.assign(size, 0.f);
            for (size_t c = 0; c < audio.size(); ++c) {
                grain[c].assign(size, 0.f);
                for (size_t n = 0; n < size; ++n) {
                    const double u = (double)(first + (int64_t)n) - g.d, side = u < 0 ? left : right;
                    const auto w = (float)(0.5 + 0.5 * std::cos(pi * u / std::max(side, 1e-9)));
                    const float v = w * reader.at(g.s + u * g.speed, [&](int64_t t) { return sample(audio[c], t); });
                    grain[c][n] = v;
                    mono[n] += v;
                }
            }
            if (!g.end) {
                const double gapL = g.d - grains[i - 1].d, gapR = grains[i + 1].d - g.d;
                gain += (evenGain(audio, g, mono, 0.5 * (gapL + gapR)) - gain) * 0.4;
            }
            const auto by = (float)(g.end ? 1 : gain);
            for (size_t c = 0; c < audio.size(); ++c)
                for (size_t n = 0; n < size; ++n)
                    out[c][(size_t)(first + (int64_t)n)] += by * grain[c][n];
        }
    }

    // The gain that makes this vibration, repeated every spacing samples, as loud as the recording is there.
    static double evenGain(const Audio &audio, const Grain &g, const std::vector<float> &x, double spacing) {
        const int n = std::max(1, (int)g.period), length = (int)x.size();
        double sung = 0;
        for (int i = 0; i < n; ++i) {
            double v = 0;
            for (auto &c : audio)
                v += sample(c, (int64_t)g.s - n / 2 + i);
            sung += v * v;
        }
        sung /= n;
        auto overlap = [&](int lag) {
            double sum = 0;
            for (int i = 0; i + lag < length; ++i)
                sum += x[(size_t)i] * x[(size_t)(i + lag)];
            return sum;
        };
        double power = overlap(0);
        for (int k = 1; k * spacing < length; ++k) {
            const int lag = (int)(k * spacing);
            const double part = k * spacing - lag;
            power += 2 * (overlap(lag) * (1 - part) + overlap(lag + 1) * part);
        }
        return std::clamp(std::sqrt((sung + 1e-12) / (std::max(power, 0.0) / spacing + 1e-12)), 0.25, 4.0);
    }
};
} // namespace pitched
