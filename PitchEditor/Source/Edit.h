#pragma once
#include "Render.h"

// What can be done to the notes of one recording. Free of JUCE. All times are in samples from its start.
// Notes stay in order and never overlap: a note that moves pushes or stretches what it is sung together with.
namespace pitched {
struct Editor {
    const Analysis &an;
    std::vector<Note> &notes;

    int count() const { return (int)notes.size(); }
    bool joined(int i) const { return i >= 0 && i + 1 < count() && notes[(size_t)i].b == notes[(size_t)i + 1].a; }
    int64_t shortest(int i) const {
        const auto &n = notes[(size_t)i];
        return std::min(n.b - n.a, std::max((int64_t)(an.rate * 0.02), (n.b - n.a) * 3 / 10));
    }
    // The least silence to leave between note i and the next.
    int64_t spacing(int i) const {
        return joined(i) ? 0 : std::min(notes[(size_t)i + 1].a - notes[(size_t)i].b, (int64_t)(an.rate * 0.005));
    }
    // The earliest note i can start and the latest it can end, if its neighbours give way as far as they can.
    int64_t earliest(int i) const {
        if (i == 0)
            return 0;
        const auto &l = notes[(size_t)i - 1];
        return joined(i - 1) ? l.from + shortest(i - 1) : l.to + spacing(i - 1);
    }
    int64_t latest(int i) const {
        if (i + 1 == count())
            return an.length;
        const auto &r = notes[(size_t)i + 1];
        return joined(i) ? r.to - shortest(i + 1) : r.from - spacing(i);
    }
    void setFrom(int i, int64_t t) {
        auto &n = notes[(size_t)i];
        n.from = std::clamp(t, std::min(earliest(i), n.from), n.to - shortest(i));
        if (joined(i - 1))
            notes[(size_t)i - 1].to = n.from;
    }
    void setTo(int i, int64_t t) {
        auto &n = notes[(size_t)i];
        n.to = std::clamp(t, n.from + shortest(i), std::max(latest(i), n.to));
        if (joined(i))
            notes[(size_t)i + 1].from = n.to;
    }
    // Moves every note that chosen (i) picks, together, as far as there is room. Returns how far that was.
    template <class F> int64_t move(int64_t by, F chosen) {
        int64_t lo = -an.length, hi = an.length;
        for (int i = 0; i < count(); ++i) {
            if (!chosen(i))
                continue;
            const auto &n = notes[(size_t)i];
            if (i == 0 || !chosen(i - 1))
                lo = std::max(lo, std::min<int64_t>(0, earliest(i) - n.from));
            if (i + 1 == count() || !chosen(i + 1))
                hi = std::min(hi, std::max<int64_t>(0, latest(i) - n.to));
        }
        by = std::clamp(by, lo, hi);
        for (int i = 0; i < count(); ++i)
            if (chosen(i)) {
                notes[(size_t)i].from += by;
                notes[(size_t)i].to += by;
            }
        for (int i = 0; i + 1 < count(); ++i)
            if (joined(i) && chosen(i) != chosen(i + 1)) {
                if (chosen(i))
                    notes[(size_t)i + 1].from = notes[(size_t)i].to;
                else
                    notes[(size_t)i].to = notes[(size_t)i + 1].from;
            }
        return by;
    }
    double onset(int i) const { return whereIs(an, notes[(size_t)i], notes[(size_t)i].voice); }

    // Moves the start of every chosen vowel towards the nearest line. line (t) gives that line for a time.
    template <class F, class Line> void quantise(double strength, F chosen, Line line) {
        std::vector<double> want((size_t)count(), 0.0);
        for (int i = 0; i < count(); ++i)
            want[(size_t)i] = onset(i) + strength * (line(onset(i)) - onset(i));
        for (int pass = 0; pass < 3; ++pass) // a note may have to wait for the next one to make room
            for (int i = 0; i < count(); ++i)
                if (chosen(i) && notes[(size_t)i].pitched)
                    move(std::llround(want[(size_t)i] - onset(i)), [i](int k) { return k == i; });
    }

    // Cuts note i at time t of the recording. False if a piece would be too short.
    bool split(int i, int64_t t) {
        const int64_t least = (int64_t)(an.rate * 0.03);
        auto l = notes[(size_t)i];
        if (t < l.a + least || t > l.b - least)
            return false;
        const auto at = (int64_t)std::llround(whereIs(an, l, t));
        const float moved = l.pitch - l.centre;
        auto r = l;
        l.b = r.a = t;
        l.to = r.from = at;
        for (auto *n : {&l, &r}) {
            measure(an, *n);
            n->pitch = n->centre + (n->pitched ? moved : 0);
        }
        notes[(size_t)i] = l;
        notes.insert(notes.begin() + i + 1, r);
        return true;
    }
    // Makes one note of i and the next, if they are sung together.
    bool join(int i) {
        if (!joined(i))
            return false;
        auto &l = notes[(size_t)i];
        const auto r = notes[(size_t)i + 1];
        const auto &longer = l.b - l.a >= r.b - r.a ? l : r;
        const float moved = longer.pitch - longer.centre;
        auto n = longer;
        n.a = l.a;
        n.b = r.b;
        n.from = l.from;
        n.to = r.to;
        n.selected = l.selected || r.selected;
        measure(an, n);
        n.pitch = n.centre + (n.pitched ? moved : 0);
        l = n;
        notes.erase(notes.begin() + i + 1);
        return true;
    }
    void reset(int i) {
        auto &n = notes[(size_t)i];
        Note clean;
        clean.a = n.a;
        clean.b = n.b;
        clean.voice = n.voice;
        clean.pitched = n.pitched;
        clean.centre = clean.pitch = n.centre;
        clean.slow = n.slow;
        clean.from = n.from;
        clean.to = n.to;
        clean.selected = n.selected;
        n = clean;
        // Back to its own place, as far as its neighbours allow.
        for (int pass = 0; pass < 2; ++pass) {
            setFrom(i, n.a);
            setTo(i, n.b);
        }
    }
};

// The nearest note that is in the key.
inline float nearestInKey(float pitch, int key, int scale) {
    int best = (int)std::lround(pitch);
    float away = 100;
    for (int n = (int)std::floor(pitch) - 2; n <= (int)std::ceil(pitch) + 2; ++n)
        if (dsp::inScale(n, key, scale) && std::abs((float)n - pitch) < away) {
            away = std::abs((float)n - pitch);
            best = n;
        }
    return (float)best;
}
} // namespace pitched
