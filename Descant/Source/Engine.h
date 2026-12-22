#pragma once
#include "Tracker.h"
#include <atomic>

// Turns one sung line into up to eight more. Free of JUCE.
// Each voice is built from single vibrations of the singer's own voice (Tracker's marks), replayed closer together or
// further apart. That changes the note but keeps the vowel, so the harmony still sounds like the same person.
namespace descant {
constexpr int maxVoices = 8, historySize = 600; // history: 10 ms a step, for the picture

using dsp::findKey, dsp::floorDiv, dsp::inScale, dsp::scales;
// The note that many scale steps from a sung note: 2 = a 3rd up, -7 = an octave down. The answer is always in the key,
// even if the sung note is not (it then counts as the scale note just below). Unisons and octaves follow exactly.
inline int harmonyNote(int sung, int key, int scale, int steps) {
    if (steps % 7 == 0)
        return sung + 12 * (steps / 7);
    const auto &s = scales[(size_t)scale].notes;
    const int octave = floorDiv(sung - key, 12), pc = sung - key - 12 * octave;
    int degree = 0;
    while (degree < 6 && s[(size_t)degree + 1] <= pc)
        ++degree;
    const int to = degree + steps, up = floorDiv(to, 7);
    return key + 12 * (octave + up) + s[(size_t)(to - 7 * up)];
}

enum Mode { InKey, Exact, Midi };
struct VoiceSettings {
    bool on = false;
    int steps = 0, semis = 0;                                   // which note: scale steps (In key), semitones (Exact)
    float gain = 1, pan = 0, formant = 0, cents = 0, delay = 0; // pan -1 to 1, formant in semitones, delay in seconds
};
struct Settings {
    int mode = InKey, key = 0, scale = 0;
    std::array<VoiceSettings, maxVoices> voices{};
    float human = 0.3f, tune = 0.3f, glide = 0.02f;
    float formant = 0, chipmunk = 0, esses = 0.5f, lowCut = 100, highCut = 20000;
    float lead = 1, harmony = 1, width = 1;
    bool noDelay = false, bypass = false;
};

class Engine {
public:
    struct View { // read by the window
        std::array<std::atomic<float>, historySize> lead{};
        std::array<std::array<std::atomic<float>, historySize>, maxVoices> voice{}; // MIDI notes, 0 = silent
        std::atomic<int> at{0};
    } view;
    // For finding the key: seconds sung on each of the twelve notes while listening.
    std::array<std::atomic<float>, 12> heard{};
    std::atomic<float> toHear{0}; // seconds of singing still wanted

    static int latencyFor(double rate) { return (int)std::lround(rate * 0.030); }

    void prepare(double sampleRate) {
        rate = sampleRate;
        latency = latencyFor(rate);
        in.prepare((int)(rate * 0.6));
        for (auto &d : dry)
            d.prepare(latency + 8);
        for (auto &w : wet)
            w.prepare((int)(rate * 0.2));
        tracker.prepare(rate);
        grain.assign((size_t)(rate / Tracker::lowest * 5) + 64, 0.f);
        for (int p = 0; p <= phases; ++p) {
            double sum = 0;
            for (int k = 0; k < taps; ++k) {
                const double u = k - (taps / 2 - 1) - (double)p / phases, w = u / (taps / 2);
                const double s = std::abs(u) < 1e-9 ? 1 : std::sin(pi * u) / (pi * u);
                const double v = std::abs(w) >= 1 ? 0 : s * (0.5 + 0.5 * std::cos(pi * w));
                sinc[(size_t)p][(size_t)k] = (float)v;
                sum += v;
            }
            for (auto &v : sinc[(size_t)p])
                v = (float)(v / sum);
        }
        reset();
    }
    void reset() {
        now = -1;
        std::fill(in.data.begin(), in.data.end(), 0.f);
        for (auto *set : {&dry, &wet})
            for (auto &h : *set)
                std::fill(h.data.begin(), h.data.end(), 0.f);
        tracker.reset();
        for (auto &v : voices)
            v = {};
        for (auto &f : filters)
            f = {};
        leadGain = harmonyGain = early = -1;
        allNotesOff();
        historyCount = 0;
        for (auto &v : view.lead)
            v = 0;
        for (auto &line : view.voice)
            for (auto &v : line)
                v = 0;
    }

    void noteOn(int note, const Settings &s) {
        int pick = -1;
        for (int i = 0; i < maxVoices; ++i) // a free voice, or else the one that has held its note longest
            if (s.voices[(size_t)i].on) {
                auto better = [&] {
                    const auto &a = voices[(size_t)i], &b = voices[(size_t)pick];
                    return a.held != b.held ? !a.held : a.held && a.since < b.since;
                };
                if (pick < 0 || better())
                    pick = i;
            }
        if (pick < 0)
            return;
        auto &v = voices[(size_t)pick];
        v.held = true;
        v.midiNote = note;
        v.since = ++noteCounter;
    }
    void noteOff(int note) {
        for (auto &v : voices)
            if (v.held && v.midiNote == note)
                v.held = false;
    }
    void allNotesOff() {
        for (auto &v : voices)
            v.held = false;
    }
    int notesHeld() const {
        return (int)std::count_if(voices.begin(), voices.end(), [](const Voice &v) { return v.held; });
    }

    void process(float *const *ch, int chans, int n, const Settings &s) {
        const float smooth = 1 - std::exp(-1.f / (float)(rate * 0.01));
        const float leadTo = s.bypass ? 1.f : s.lead, harmonyTo = s.bypass ? 0.f : s.harmony,
                    earlyTo = s.noDelay ? 1.f : 0.f;
        if (leadGain < 0) {
            leadGain = leadTo;
            harmonyGain = harmonyTo;
            early = earlyTo;
        }
        const float hp = (float)std::tan(pi * std::min<double>(s.lowCut, rate * 0.4) / rate),
                    lp = (float)std::tan(pi * std::min<double>(s.highCut, rate * 0.45) / rate);
        const bool doHp = s.lowCut > 21, doLp = s.highCut < 19900;
        for (int i = 0; i < n; ++i) {
            ++now;
            float mono = 0;
            for (int c = 0; c < chans; ++c) {
                const float x = std::isfinite(ch[c][i]) ? ch[c][i] : 0.f;
                dry[(size_t)c][now] = x;
                mono += x;
            }
            in[now] = mono / (float)chans;
            if (tracker.push(in, now))
                hear();
            const int64_t out = now - latency; // the moment being played, on the input's clock
            for (int v = 0; v < maxVoices; ++v)
                run(v, out, s);
            leadGain += (leadTo - leadGain) * smooth;
            harmonyGain += (harmonyTo - harmonyGain) * smooth;
            early += (earlyTo - early) * smooth;
            float w[2]{wet[0][out], wet[1][out]};
            wet[0][out] = wet[1][out] = 0;
            for (int c = 0; c < 2; ++c) {
                if (doHp)
                    w[c] = filters[(size_t)c].run(w[c], hp, true);
                if (doLp)
                    w[c] = filters[(size_t)c + 2].run(w[c], lp, false);
            }
            if (chans == 1)
                w[0] = 0.5f * (w[0] + w[1]);
            for (int c = 0; c < chans; ++c) {
                const float late = dry[(size_t)c][out];
                ch[c][i] = leadGain * (late + early * (dry[(size_t)c][now] - late)) + harmonyGain * w[c];
            }
            if (now % std::max(1, (int)(rate / 100)) == 0)
                record(out);
        }
    }

private:
    static constexpr double pi = 3.14159265358979323846;
    static constexpr int taps = 16, phases = 256;

    struct Voice {
        double next = 0;  // when its next vibration is due
        double half = 0;  // how long the last one took to fade in
        double pitch = 0; // the note it is on right now
        double lastVoiced = -1e9, lastMatch = -1e9;
        double hush = 1;  // level of sound without a pitch
        double match = 1; // gain that keeps it as loud as the lead
        float level = 0;  // fades in and out when switched or played
        bool held = false;
        int midiNote = 60;
        int64_t since = 0;
    };
    struct Filter { // two poles
        float a = 0, b = 0;
        float run(float x, float g, bool high) {
            const float k = 1.41421356f, h = (x - (k + g) * a - b) / (1 + g * (g + k));
            const float band = g * h + a, low = g * band + b;
            a = g * h + band;
            b = g * band + low;
            return high ? h : low;
        }
    };

    float read(double t) const {
        const double whole = std::floor(t);
        const auto &k = sinc[(size_t)((t - whole) * phases + 0.5)];
        const int64_t from = (int64_t)whole - (taps / 2 - 1);
        float y = 0;
        for (int i = 0; i < taps; ++i)
            y += k[(size_t)i] * in[from + i];
        return y;
    }
    // The mark nearest to time t whose whole vibration has already arrived.
    const Mark &nearest(double t) const {
        int64_t i = tracker.newest();
        while (i > tracker.oldest() && tracker.mark(i).pos + tracker.mark(i).period + taps > (double)now)
            --i;
        while (i > tracker.oldest() && std::abs(tracker.mark(i - 1).pos - t) <= std::abs(tracker.mark(i).pos - t))
            --i;
        return tracker.mark(i);
    }
    // Slow, smooth, never quite repeating, different for every voice: -1 to 1.
    double wander(int voice, int what) const {
        const double t = (double)now / rate, k = voice * 2.399 + what * 1.271;
        return 0.6 * std::sin(2 * pi * (0.31 + 0.043 * voice + 0.07 * what) * t + k) +
               0.4 * std::sin(2 * pi * (0.83 - 0.037 * voice + 0.05 * what) * t + 2.7 * k);
    }

    // The gain that makes the vibration in grain, repeated every spacing samples, as loud as the voice was at the mark.
    // Without it a high harmony whose overtones miss the vowel's resonances would nearly vanish.
    double matchingGain(const Mark &m, int length, double spacing) const {
        const int n = (int)m.period;
        double sung = 0;
        for (int i = 0; i < n; ++i) {
            const double x = in[(int64_t)m.pos - n / 2 + i];
            sung += x * x;
        }
        sung /= std::max(1, n);
        auto overlap = [&](int lag) { // the grain against a copy of itself lag samples later
            float sum = 0;
            for (int i = 0; i + lag < length; ++i)
                sum += grain[(size_t)i] * grain[(size_t)(i + lag)];
            return (double)sum;
        };
        double power = overlap(0);
        for (int k = 1; k * spacing < length; ++k) {
            const int lag = (int)(k * spacing);
            const double part = k * spacing - lag;
            power += 2 * (overlap(lag) * (1 - part) + overlap(lag + 1) * part);
        }
        power /= spacing;
        return std::clamp(std::sqrt((sung + 1e-12) / (std::max(power, 0.0) + 1e-12)), 0.25, 4.0);
    }

    void run(int index, int64_t out, const Settings &s) {
        auto &v = voices[(size_t)index];
        const auto &set = s.voices[(size_t)index];
        const bool wanted = set.on && (s.mode != Midi || v.held);
        if (!wanted && v.level < 1e-4f) {
            v.level = 0;
            v.next = (double)out;
            return;
        }
        // Wait until the start of the next vibration is about to be played. The margin covers a falling pitch.
        if (out < 0 || v.next - std::max(v.half * 1.15, rate * 0.006) > (double)out)
            return;
        v.next = std::max(v.next, (double)out);

        const double delay = rate * (set.delay + s.human * 0.011 * (1 + wander(index, 1)));
        const Mark &m = nearest(v.next - delay);
        const double sideways = std::clamp((double)(set.pan * s.width), -1.0, 1.0), angle = (sideways + 1) * pi / 4;
        const float loud = set.gain * (float)std::pow(10.0, s.human * 1.5 * wander(index, 2) / 20) * 1.41421356f;
        double spacing, half, centre, speed, gain;
        if (m.voiced) {
            const double bend = m.pitch - m.note, keep = 1 - s.tune;
            double to = m.note + set.semis + bend * keep;
            if (s.mode == InKey)
                to = harmonyNote(m.note, s.key, s.scale, set.steps) + bend * keep;
            else if (s.mode == Midi)
                to = v.midiNote + std::clamp(bend, -0.6, 0.6) * keep;
            to += set.cents * 0.01 + s.human * (0.16 * wander(index, 0) + (index % 2 ? 0.04 : -0.04));
            const double gap = (v.next - v.lastVoiced) / rate;
            v.pitch = gap > 0.06 || s.glide < 0.001f ? to : v.pitch + (to - v.pitch) * (1 - std::exp(-gap / s.glide));
            v.lastVoiced = v.next;
            v.hush = 1;
            spacing = rate / std::clamp(hzOf(v.pitch), 30.0, 2500.0);
            speed = std::clamp(std::exp2((set.formant + s.formant + s.chipmunk * (v.pitch - m.pitch)) / 12), 0.4, 2.5);
            half = m.period / speed;
            centre = m.pos;
            gain = 0; // worked out below, from how loud this is going to be
        } else {      // no pitch to change: play it as it is
            spacing = half = Tracker::restSeconds * rate;
            speed = std::clamp(std::exp2((double)(set.formant + s.formant) / 12), 0.5, 2.0);
            centre = std::min(v.next - delay, (double)now - half * speed - taps);
            // Ease down to the consonant level, so a breathy moment inside a note is not a hole in the harmony.
            const bool fresh = v.next - v.lastVoiced > rate * 0.1;
            v.hush = fresh ? s.esses : v.hush + (s.esses - v.hush) * 0.35;
            gain = v.hush;
        }
        const float to = wanted ? 1.f : 0.f;
        v.level += (to - v.level) * (1 - std::exp(-(float)(spacing / rate) / (to > v.level ? 0.008f : 0.05f)));
        if (v.next - half < (double)out)
            v.next = (double)out + half;
        v.half = half;
        const auto first = (int64_t)std::ceil(v.next - half), last = (int64_t)std::floor(v.next + half);
        const int length = std::min((int)(last - first + 1), (int)grain.size());
        // cos (angle) for each sample in turn, by rotation.
        const double turn = pi / half, c1 = std::cos(turn), s1 = std::sin(turn);
        double c = std::cos(turn * ((double)first - v.next)), q = std::sin(turn * ((double)first - v.next));
        for (int i = 0; i < length; ++i) {
            grain[(size_t)i] = read(centre + ((double)(first + i) - v.next) * speed) * (float)(0.5 + 0.5 * c);
            const double nc = c * c1 - q * s1;
            q = q * c1 + c * s1;
            c = nc;
        }
        if (m.voiced) {
            const double even = matchingGain(m, length, spacing);
            v.match = v.lastMatch < v.next - rate * 0.06 ? even : v.match + (even - v.match) * 0.4;
            v.lastMatch = v.next;
            gain = v.match;
        }
        const float left = loud * v.level * (float)(gain * std::cos(angle)),
                    right = loud * v.level * (float)(gain * std::sin(angle));
        for (int i = 0; i < length; ++i) {
            wet[0][first + i] += grain[(size_t)i] * left;
            wet[1][first + i] += grain[(size_t)i] * right;
        }
        v.next += spacing;
    }

    void hear() {
        const float left = toHear.load();
        if (left <= 0 || !tracker.singing())
            return;
        const float dt = (float)tracker.secondsPerReading();
        const int pc = tracker.note() % 12;
        heard[(size_t)pc] = heard[(size_t)pc] + dt;
        toHear = std::max(0.f, left - dt);
    }
    void record(int64_t out) {
        const auto i = (size_t)(historyCount++ % historySize);
        const Mark &m = nearest((double)out);
        view.lead[i] = m.voiced ? m.pitch : 0.f;
        for (size_t v = 0; v < maxVoices; ++v) {
            const bool sounding = voices[v].level > 0.05f && (double)out - voices[v].lastVoiced < rate * 0.02;
            view.voice[v][i] = sounding ? (float)voices[v].pitch : 0.f;
        }
        view.at = (int)(historyCount % historySize);
    }

    double rate = 48000;
    int latency = 1440;
    int64_t now = -1, noteCounter = 0, historyCount = 0;
    History in;
    std::array<History, 2> dry, wet;
    Tracker tracker;
    std::array<Voice, maxVoices> voices{};
    std::array<Filter, 4> filters{};
    std::array<std::array<float, taps>, phases + 1> sinc{};
    std::vector<float> grain;
    float leadGain = -1, harmonyGain = -1, early = -1;
};
} // namespace descant
