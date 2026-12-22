#include "Kit.h"
#include "PluginEditor.h"
#include "Saved.h"
using namespace kit;
using pitched::Analyser, pitched::Analysis, pitched::Editor, pitched::Note, pitched::Renderer;

constexpr double fs = 48000;
static juce::String n1(double v) { return juce::String(v, 1); }
static juce::String n2(double v) { return juce::String(v, 2); }

// ============================================================ Helpers
static pitched::Audio audioOf(const Buf &b) {
    pitched::Audio a;
    for (int c = 0; c < b.getNumChannels(); ++c)
        a.emplace_back(b.getReadPointer(c), b.getReadPointer(c) + b.getNumSamples());
    return a;
}
static Buf flat(const pitched::Segments &s, int chans) {
    const int length = s.empty() ? 0 : (int)(s.back().at + s.back().length());
    Buf b(chans, length);
    b.clear();
    juce::int64 at = 0;
    for (auto &q : s) {
        check(q.at == at || q.length() == 0, "segments follow each other"); // only printed below if it fails
        at = q.at + q.length();
        for (int c = 0; c < chans; ++c)
            b.copyFrom(c, (int)q.at, (*q.audio)[(size_t)c].data(), (int)q.length());
    }
    return b;
}
// A recording with its analysis, to edit and listen to without the plugin.
struct Bench {
    Buf in;
    pitched::Audio audio;
    Analysis an;
    std::vector<Note> notes;
    Renderer renderer;
    double rate;
    explicit Bench(const Buf &b, double r = fs) : in(b), audio(audioOf(b)), an(Analyser::run(audio, r)), rate(r) {
        notes = an.notes;
    }
    Editor ed() { return {an, notes}; }
    Buf out() {
        std::cout.setstate(std::ios::failbit); // hides the "ok" lines of flat()
        auto b = flat(renderer.render(audio, an, notes), in.getNumChannels());
        std::cout.clear();
        return b;
    }
};
static std::vector<Note *> sung(std::vector<Note> &all) {
    std::vector<Note *> v;
    for (auto &n : all)
        if (n.pitched)
            v.push_back(&n);
    return v;
}
// Notes of a made-up singer with a silence before and after.
static Buf padded(const Buf &b, double sec = 0.3, double rate = fs) {
    const int pad = (int)(sec * rate);
    Buf o(b.getNumChannels(), b.getNumSamples() + 2 * pad);
    o.clear();
    for (int c = 0; c < b.getNumChannels(); ++c)
        o.copyFrom(c, pad, b, c, 0, b.getNumSamples());
    return o;
}
// Where a buffer jumps in a way the voice itself does not: the biggest second difference compared to the input's.
static double roughness(const Buf &b) {
    double m = 0;
    for (int i = 2; i < b.getNumSamples(); ++i)
        m = std::max(m, (double)std::abs(b.getSample(0, i) - 2 * b.getSample(0, i - 1) + b.getSample(0, i - 2)));
    return m;
}
static double pitchIn(const Buf &b, const Note &n, double rate = fs, double part = 0.5) {
    const int size = (int)(rate * 0.12), at = (int)((double)n.from + (double)(n.to - n.from) * part) - size / 2;
    return pitchAt(b, std::clamp(at, 0, b.getNumSamples() - size), size, rate);
}

// ============================================================ Finding notes
static void notesSection() {
    kit::section("Finding notes");
    const std::vector<double> tune{57, 59, 60, 64, 62, 67, 72, 69};
    for (double rate : {44100.0, 48000.0, 96000.0}) {
        Bench b(padded(voice(tune, 0.4, rate, true, 0.25), 0.3, rate), rate);
        const auto s = sung(b.notes);
        double worst = 0, late = 0;
        for (size_t i = 0; i < std::min(s.size(), tune.size()); ++i) {
            worst = std::max(worst, std::abs(s[i]->centre - tune[i]));
            late = std::max(late, std::abs((double)s[i]->voice / rate - (0.36 + 0.4 * (double)i)));
        }
        check(s.size() == tune.size() && worst < 0.12 && late < 0.03,
              juce::String(rate / 1000, 1) + "k: 8 sung notes give " + juce::String((int)s.size()) + ", off by " +
                  n2(worst) + " st and " + n1(late * 1000) + " ms at most");
    }
    { // no gaps or consonants: only the pitch tells the notes apart
        Bench b(padded(voice({60, 62, 64, 60}, 0.35, fs, false, 0.3)));
        const auto s = sung(b.notes);
        bool together = true;
        for (size_t i = 0; i + 1 < s.size(); ++i)
            together &= s[i]->b == s[i + 1]->a;
        check(s.size() == 4 && together, "legato: 4 notes that touch (" + juce::String((int)s.size()) + ")");
    }
    {
        Bench b(padded(voice({65}, 2.5, fs, false, 0.7)));
        check(sung(b.notes).size() == 1, "a long note with 1.4 semitones of vibrato stays one note (" +
                                             juce::String((int)sung(b.notes).size()) + ")");
    }
    for (double low : {41.0, 45.0, 79.0, 83.0}) {
        Bench b(padded(voice({low}, 0.6)));
        const auto s = sung(b.notes);
        check(s.size() == 1 && std::abs(s[0]->centre - low) < 0.1,
              "note " + juce::String(low, 0) + " is not taken for another octave");
    }
    {
        Bench quiet(silence(1)), hiss(noise(2, 0.05f)), tiny(silence(0.02));
        check(quiet.notes.empty() && tiny.notes.empty(), "silence has no notes");
        check(sung(hiss.notes).empty(), "noise has no sung notes");
    }
    {
        Bench b(padded(voice(tune, 0.4, fs, true, 0.25)));
        bool ordered = true;
        for (size_t i = 0; i < b.notes.size(); ++i)
            ordered &= b.notes[i].b > b.notes[i].a && (i == 0 || b.notes[i].a >= b.notes[i - 1].b);
        check(ordered, "notes are in order and do not overlap");
    }
}

// ============================================================ What edits sound like
static double formantShift(const Buf &a, const Buf &b, int from, int n) {
    auto cut = [&](const Buf &x) {
        Buf y(1, n);
        y.copyFrom(0, 0, x, 0, from, n);
        return spectrum(y, 4096);
    };
    // Tilt between the first resonances (600 to 1300 Hz) and the higher ones, and above them.
    const auto p = cut(a), q = cut(b);
    auto tilt = [&](const std::vector<double> &s) { return bandDb(s, fs, 2200, 3800) - bandDb(s, fs, 500, 1400); };
    return tilt(q) - tilt(p);
}
static void soundSection() {
    kit::section("Untouched");
    const auto song = padded(voice({57, 60, 64, 67, 62}, 0.45, fs, true, 0.3));
    {
        Bench b(song);
        check(difference(b.in, b.out()) == 0, "with no edits the sound is the recording, sample for sample");
        sung(b.notes)[2]->pitch += 2;
        const auto out = b.out();
        const auto s = sung(b.notes);
        const int a = (int)s[2]->a, z = (int)s[2]->b;
        double outside = 0;
        for (int i = 0; i < out.getNumSamples(); ++i)
            if (i < a - 100 || i > z + 100)
                outside = std::max(outside, (double)std::abs(out.getSample(0, i) - b.in.getSample(0, i)));
        check(outside == 0, "changing one note leaves the others alone");
    }
    kit::section("Pitch");
    for (float by : {-12.f, -5.f, -1.f, -0.3f, 0.3f, 1.f, 4.f, 7.f, 12.f}) {
        Bench b(song);
        for (auto *n : sung(b.notes))
            n->pitch += by;
        const auto out = b.out();
        double worst = 0, lo = 100, hi = -100;
        for (auto *n : sung(b.notes)) {
            for (double part : {0.45, 0.65})
                worst = std::max(worst, std::abs(pitchIn(out, *n, fs, part) - pitchIn(b.in, *n, fs, part) - by));
            const int at = (int)(n->voice + n->b) / 2 - 3000;
            const double lv = rmsDb(out, at, 6000) - rmsDb(b.in, at, 6000);
            lo = std::min(lo, lv);
            hi = std::max(hi, lv);
        }
        check(worst < 0.12 && lo > -2 && hi < 2,
              juce::String(by, 1) + " st: off by " + n2(worst) + " st, level " + n1(lo) + " to " + n1(hi) + " dB");
    }
    {
        Bench b(padded(voice({60}, 1.6, fs, false, 0.5)));
        auto swing = [&](const Buf &x) {
            double lo = 200, hi = 0;
            for (int at = 30000; at < 75000; at += 400) {
                const double q = pitchAt(x, at, 2400);
                lo = std::min(lo, q);
                hi = std::max(hi, q);
            }
            return hi - lo;
        };
        const double was = swing(b.out());
        sung(b.notes)[0]->vibrato = 0;
        const double none = swing(b.out());
        sung(b.notes)[0]->vibrato = 2;
        const double twice = swing(b.out());
        check(was > 0.75 && none < 0.12 && twice > 1.6 * was,
              "Vibrato: " + n2(was) + " st as sung, " + n2(none) + " at 0 %, " + n2(twice) + " at 200 %");
    }
    { // a note that sags by a semitone, with vibrato on top
        Bench b(padded(voice({60}, 0.1)));
        Buf x(1, (int)(fs * 2));
        double phase = 0;
        for (int i = 0; i < x.getNumSamples(); ++i) {
            const double t = i / fs, note = 60 + 0.5 - t * 0.5 + 0.25 * std::sin(tau * 5.5 * t);
            phase += dsp::hzOf(note) / fs;
            double v = 0;
            for (int h = 1; h < 12; ++h)
                v += std::sin(tau * h * phase) / h;
            x.setSample(0, i, (float)(0.15 * v * std::min({1.0, t / 0.02, (2 - t) / 0.02})));
        }
        Bench d(x);
        auto mean = [&](const Buf &q, int from) {
            double sum = 0;
            for (int i = 0; i < 10; ++i)
                sum += pitchAt(q, from + (int)(i * fs / 55), 2400) / 10; // one vibrato cycle
            return sum;
        };
        const double was = mean(d.out(), 14000) - mean(d.out(), 70000);
        const auto s = sung(d.notes);
        for (auto *n : s)
            n->drift = 0;
        const double is = mean(d.out(), 14000) - mean(d.out(), 70000);
        check(s.size() == 1 && was > 0.45 && std::abs(is) < 0.15,
              "Drift 0 % takes out a sag of " + n2(was) + " st (leaves " + n2(is) + ")");
    }
    kit::section("Voice");
    {
        Bench b(padded(voice({60}, 1.2)));
        const int at = 24000;
        sung(b.notes)[0]->pitch += 5;
        const double kept = formantShift(b.in, b.out(), at, 24000);
        sung(b.notes)[0]->pitch -= 5;
        sung(b.notes)[0]->formant = 5;
        const auto shifted = b.out();
        const double moved = pitchIn(shifted, *sung(b.notes)[0]) - 60;
        auto s = spectrum(
            [&] {
                Buf y(1, 24000);
                y.copyFrom(0, 0, shifted, 0, at, 24000);
                return y;
            }(),
            4096);
        auto o = spectrum(
            [&] {
                Buf y(1, 24000);
                y.copyFrom(0, 0, b.in, 0, at, 24000);
                return y;
            }(),
            4096);
        const double up = bandDb(s, fs, 3700, 5000) - bandDb(o, fs, 3700, 5000);
        check(std::abs(kept) < 4, "5 st up keeps the vowel (tilt moves " + n1(kept) + " dB)");
        check(std::abs(moved) < 0.1 && up > 6,
              "Formant +5 moves the vowel (" + n1(up) + " dB more above it), not the note (" + n2(moved) + ")");
    }
    kit::section("Time");
    for (double by : {0.6, 1.5, 2.5}) {
        Bench b(padded(voice({62}, 0.6, fs, true), 1.0));
        auto *n = sung(b.notes)[0];
        const auto length = n->to - n->from, consonant = n->voice - n->a;
        b.ed().setTo((int)(n - b.notes.data()), n->from + (juce::int64)((double)length * by));
        n = sung(b.notes)[0];
        const auto out = b.out();
        const double onset = b.ed().onset((int)(n - b.notes.data()));
        const double end = (double)(n->to - n->from) / (double)length;
        double same = 0;
        for (int i = (int)n->a + 200; i < (int)n->voice - 200; ++i)
            same = std::max(same, (double)std::abs(out.getSample(0, i) - b.in.getSample(0, i)));
        const int late = (int)n->to - 6000;
        check(std::abs(end - by) < 0.02 && std::abs(onset - (double)n->from - (double)consonant) < 2 && same == 0 &&
                  rmsDb(out, late, 3000) > -40 && std::abs(pitchIn(out, *n, fs, 0.6) - 62) < 0.1,
              n1(by) + "x: length " + n2(end) + "x, the consonant is untouched, pitch stays");
    }
    kit::section("Level and clicks");
    {
        Bench b(song);
        auto s = sung(b.notes);
        s[1]->gain = -6;
        s[3]->muted = true;
        const auto out = b.out();
        auto lv = [&](Note *n) {
            return rmsDb(out, (int)(n->voice + n->b) / 2, 4000) - rmsDb(b.in, (int)(n->voice + n->b) / 2, 4000);
        };
        check(std::abs(lv(s[1]) + 6) < 0.1 && lv(s[3]) < -60 && std::abs(lv(s[2])) < 0.01,
              "Level -6 dB and Mute do that, on their notes only");
        s[2]->esses = -20;
        const auto soft = b.out();
        const int at = (int)s[2]->a + 700;
        check(std::abs(rmsDb(soft, at, 1200) - rmsDb(b.in, at, 1200) + 20) < 0.5 &&
                  std::abs(rmsDb(soft, (int)(s[2]->voice + s[2]->b) / 2, 4000) -
                           rmsDb(b.in, (int)(s[2]->voice + s[2]->b) / 2, 4000)) < 0.1,
              "Esses turns down the consonant and leaves the vowel");
    }
    {
        double worst = 0;
        juce::Random r(9);
        for (int k = 0; k < 24; ++k) {
            Bench b(song);
            for (int i = 0; i < (int)b.notes.size(); ++i) {
                auto &n = b.notes[(size_t)i];
                n.pitch += r.nextFloat() * 10 - 5;
                n.vibrato = r.nextFloat() * 2;
                n.gain = r.nextFloat() * 6 - 6;
                b.ed().move((juce::int64)((r.nextFloat() - 0.5) * 6000), [i](int j) { return i == j; });
            }
            worst = std::max(worst, roughness(b.out()) / roughness(b.in));
        }
        check(worst < 2, "no clicks in 24 wild edits (sharpest corner is " + n2(worst) + "x the recording's)");
    }
    {
        Buf wide = song;
        wide.applyGain(1, 0, wide.getNumSamples(), 0.5f);
        Bench b(wide);
        for (auto *n : sung(b.notes))
            n->pitch += 3;
        const auto out = b.out();
        double e = 0;
        for (int i = 0; i < out.getNumSamples(); ++i)
            e = std::max(e, (double)std::abs(out.getSample(0, i) * 0.5f - out.getSample(1, i)));
        check(e < 1e-5, "both channels are changed in step");
    }
}

// ============================================================ Rules of editing
static bool sound(const Analysis &an, const std::vector<Note> &v) {
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i].to <= v[i].from || v[i].from < 0 || v[i].to > an.length)
            return false;
        if (i > 0 && (v[i].from < v[i - 1].to || (v[i].a == v[i - 1].b && v[i].from != v[i - 1].to)))
            return false;
    }
    return true;
}
static void editsSection() {
    kit::section("Editing");
    const auto song = padded(voice({57, 60, 64, 67, 62, 65}, 0.4, fs, true, 0.2));
    {
        Bench b(song);
        juce::Random r(4);
        bool fine = true;
        for (int k = 0; k < 4000; ++k) {
            const int i = r.nextInt((int)b.notes.size());
            const auto by = (juce::int64)r.nextInt(48000) - 24000;
            auto e = b.ed();
            switch (r.nextInt(6)) {
            case 0:
                e.move(by, [i](int j) { return i == j; });
                break;
            case 1:
                e.move(by, [i](int j) { return j >= i && j < i + 3; });
                break;
            case 2:
                e.setFrom(i, b.notes[(size_t)i].from + by);
                break;
            case 3:
                e.setTo(i, b.notes[(size_t)i].to + by);
                break;
            case 4:
                if (b.notes.size() < 30)
                    e.split(i, b.notes[(size_t)i].a + r.nextInt(20000));
                break;
            default:
                if (r.nextInt(3) == 0)
                    e.join(i);
                else
                    e.reset(i);
            }
            fine &= sound(b.an, b.notes);
        }
        check(fine, "4000 random moves, cuts and joins: notes stay in order, touching ones stay together");
        const auto out = b.out();
        check(out.getNumSamples() == b.in.getNumSamples(), "and the length of the recording never changes");
        for (int pass = 0; pass < 30; ++pass)
            for (int i = 0; i < (int)b.notes.size(); ++i)
                b.ed().reset(i);
        check(difference(b.in, b.out()) == 0, "Reset on every note brings the recording back exactly");
    }
    {
        Bench b(song);
        const int i = 2;
        const auto was = b.notes[2];
        b.notes[2].pitch += 2;
        const bool cut = b.ed().split(i, (was.voice + was.b) / 2);
        check(cut && b.notes[2].b == b.notes[3].a && std::abs(b.notes[3].pitch - b.notes[3].centre - 2) < 1e-4,
              "Split keeps the edit on both halves");
        check(b.ed().join(i) && b.notes[2].a == was.a && b.notes[2].b == was.b &&
                  std::abs(b.notes[2].centre - was.centre) < 1e-4,
              "Join undoes a Split");
        check(!b.ed().split(i, was.a + 10), "no cutting right at the edge");
    }
    {
        Bench b(song);
        const double step = fs * 0.25;
        b.ed().quantise(1, [](int) { return true; }, [&](double t) { return std::round(t / step) * step; });
        double worst = 0;
        for (int i = 0; i < (int)b.notes.size(); ++i)
            if (b.notes[(size_t)i].pitched)
                worst = std::max(worst, std::abs(b.ed().onset(i) / step - std::round(b.ed().onset(i) / step)) * step);
        check(worst < fs * 0.002, "timing: every vowel starts on the grid (within " + n1(worst / fs * 1000) + " ms)");
    }
    check(pitched::nearestInKey(61.2f, 0, 0) == 62 && pitched::nearestInKey(60.4f, 0, 0) == 60 &&
              pitched::nearestInKey(63.4f, 0, 1) == 63,
          "nearest note of the key");
}

// ============================================================ The plugin
using Rig = Host<PitchEditorProcessor>;
static juce::File scratch(const char *name) {
    const auto f = juce::File(KIT_PLUGIN_DIR).getChildFile("build/tmp").getChildFile(name);
    f.deleteRecursively();
    return f;
}
static void at(Rig &r, double sec) { r.head.ppq = sec * r.head.bpm / 60; }
// Plays b on the track from a moment in the song, with Capture on, then stops.
static void capture(Rig &r, const Buf &b, double from = 0, bool offline = true) {
    r.p.setNonRealtime(offline);
    r.p.startCapture();
    at(r, from);
    r.head.playing = true;
    Buf x(b);
    r.run(x);
    r.head.playing = false;
    Buf rest = silence(0.02, r.rate);
    r.run(rest);
    r.p.settle();
}
static Buf play(Rig &r, const Buf &b, double from = 0, int block = 0) {
    at(r, from);
    r.head.playing = true;
    auto out = r.process(b, block);
    r.head.playing = false;
    return out;
}
static Buf audioBack(const Clip &c) {
    Buf b(2, (int)c.take->audio[0].size());
    for (int i = 0; i < 2; ++i)
        b.copyFrom(i, 0, c.take->audio[std::min((size_t)i, c.take->audio.size() - 1)].data(), b.getNumSamples());
    return b;
}
static void pluginSection() {
    kit::section("Capture");
    const auto song = padded(voice({57, 60, 64, 67}, 0.45, fs, true, 0.3));
    const auto dir = scratch("takes");
    Rig r(fs);
    r.p.folder = dir;
    check(difference(song, play(r, song)) == 0, "before a capture the track plays untouched");
    capture(r, song, 3);
    check(r.p.doc.size() == 1 && r.p.capture() == PitchEditorProcessor::Capture::idle && r.p.doc[0].start == 144000,
          "Capture finds where in the song it is");
    int found = 0;
    r.p.forEachNote([&](Clip &c, int i) { found += c.notes[(size_t)i].pitched; });
    check(found == 4, "and its notes (" + juce::String(found) + ")");
    check(dir.getNumberOfChildFiles(juce::File::findFiles) == 1, "the recording is saved once");
    check(errDb(song, play(r, song, 3), 0, 0) < -120, "without edits it plays the same as before");
    const auto other = noise(1);
    check(difference(other, play(r, other, 20)) == 0, "elsewhere in the song the track passes through");

    kit::section("Playback");
    r.p.edit();
    r.p.forEachNote([](Clip &c, int i) { c.notes[(size_t)i].pitch += 3; });
    r.p.changed();
    const auto a = play(r, song, 3, 512), b = play(r, song, 3, 0);
    auto &clip = r.p.doc[0];
    double worst = 0;
    for (auto *n : sung(clip.notes))
        worst = std::max(worst, std::abs(pitchIn(a, *n) - pitchIn(song, *n) - 3));
    check(worst < 0.12, "edits are heard in the right place (off by " + n2(worst) + " st)");
    check(difference(a, b) < 1e-6, "block size does not matter");
    const auto silentTrack = play(r, silence(1.5), 3.2);
    check(rmsDb(silentTrack, 24000, 24000) > -40, "the captured voice plays even if the track has changed");
    r.set("bypass", 1);
    play(r, silence(0.1), 0);
    check(errDb(song, play(r, song, 3), 0, 960) < -120, "Original plays the track");
    r.set("bypass", 0);
    {
        r.head.playing = false;
        r.p.setNonRealtime(false);
        r.p.audition(3.7, 4.0);
        auto out = r.process(silence(0.8));
        check(rmsDb(out, 2000, 8000) > -40 && peakDb(out, 24000, 10000) < -100,
              "clicking a note plays it once while the DAW is stopped");
        r.p.setNonRealtime(true);
    }
    {
        // The notes change while they play: no click.
        at(r, 3);
        r.head.playing = true;
        Buf out(song);
        for (int i = 0; i + 512 <= out.getNumSamples(); i += 512) {
            if (i % 8192 == 0) {
                r.p.forEachNote([&](Clip &c, int k) { c.notes[(size_t)k].pitch += i % 16384 ? 1.f : -1.f; });
                r.p.changed();
            }
            r.run(out, i, 512, 512);
        }
        r.head.playing = false;
        check(roughness(out) < 2 * roughness(song),
              "changing notes during playback does not click (" + n2(roughness(out) / roughness(song)) + "x)");
    }

    kit::section("Saving");
    r.p.settle();
    const auto kept = play(r, song, 3);
    juce::MemoryBlock state;
    r.p.getStateInformation(state);
    check(state.getSize() < 20000,
          "a project grows by " + juce::String((int)state.getSize() / 1024) + " KB, not by the recording");
    {
        Rig q(fs);
        q.p.folder = dir;
        q.p.setNonRealtime(true);
        q.p.setStateInformation(state.getData(), (int)state.getSize());
        const auto again = play(q, song, 3); // straight away: a bounce waits until it is ready
        check(errDb(kept, again, 0, 0) < -100,
              "a reopened project sounds the same (" + n1(errDb(kept, again, 0, 0)) + " dB)");
        Rig w(44100);
        w.p.folder = dir;
        w.p.setNonRealtime(true);
        w.p.setStateInformation(state.getData(), (int)state.getSize());
        const auto slow = play(w, silence(song.getNumSamples() / fs, 44100), 3);
        double off = 0;
        for (auto *n : sung(clip.notes)) {
            const int size = 5292, from = (int)((double)(n->from + n->to) / 2 * 44100 / fs) - size / 2;
            off = std::max(off, std::abs(pitchAt(slow, from, size, 44100) - pitchIn(kept, *n)));
        }
        check(off < 0.05, "and at another sample rate (off by " + n2(off) + " st)");
        Rig lost(fs);
        lost.p.folder = scratch("nothing");
        lost.p.setStateInformation(state.getData(), (int)state.getSize());
        lost.p.settle();
        check(lost.p.doc[0].take->missing() && difference(song, play(lost, song, 3)) == 0,
              "a missing recording: the track plays, and the window can say so");
        lost.p.setStateInformation("rubbish", 7);
        check(lost.p.doc.size() == 1, "rubbish is ignored");
    }

    kit::section("Undo and captures on top");
    r.p.undo();
    r.p.settle();
    check(errDb(song, play(r, song, 3), 0, 0) < -120, "Undo goes back to how it was sung");
    r.p.redo();
    r.p.settle();
    check(errDb(kept, play(r, song, 3), 0, 0) < -100, "Redo brings the edit back");
    Buf patch = padded(voice({72}, 0.3), 0.1);
    capture(r, patch, 3.8);
    check(r.p.doc.size() == 2 && r.p.doc[0].keep.size() == 2, "a new capture in the middle replaces only that part");
    const auto both = play(r, silence(2.4), 3);
    check(std::abs(pitchAt(both, (int)(1.05 * fs) - 2400, 5760) - 72) < 0.1 &&
              errDb(kept, both, 0, (int)(1.35 * fs)) < -100,
          "and both are heard");
    r.p.undo();
    check(r.p.doc.size() == 1, "Undo takes the capture back too");
    capture(r, silence(1), 10);
    check(r.p.doc.size() == 1 && r.p.takeMessage().contains("silence"),
          "capturing silence says so and changes nothing");

    {
        Rig live(fs);
        live.p.folder = dir;
        capture(live, song, 1, false);
        check(live.p.doc.size() == 1 && errDb(song, audioBack(live.p.doc[0]), 0, 0) < -120,
              "capturing in real time loses nothing");
        live.p.startCapture();
        Buf x(song);
        live.head.playing = true;
        at(live, 5);
        live.run(x, 0, 48000, 512);
        at(live, 5); // the DAW loops
        live.run(x, 48000, 48000, 512);
        live.p.settle();
        check(live.p.doc.size() == 2 && live.p.doc[1].take->audio[0].size() == 48000, "a loop ends the capture");
        live.p.startCapture();
        live.p.stopCapture();
        check(live.p.capture() == PitchEditorProcessor::Capture::idle, "Cancel, before playing");
    }

    kit::section("Tune, time, key");
    Rig k(fs);
    k.p.folder = dir;
    capture(k, padded(voice({60.3, 62.2, 63.8, 64.7, 67.4, 69.2, 71.3, 72.1, 60.2, 67.3}, 0.35, fs, true, 0.2)));
    const auto key = k.p.detectKey();
    check(key == "C major" && k.p.value("scale") == 1, "Find key: " + key);
    k.set("tune", 100);
    k.p.tune();
    bool exact = true;
    k.p.forEachNote([&](Clip &c, int i) {
        const auto &n = c.notes[(size_t)i];
        exact &= !n.pitched || (n.pitch == std::round(n.pitch) && dsp::inScale((int)n.pitch, 0, 0));
    });
    check(exact, "Tune puts every note on the key");
    k.p.undo();
    k.p.doc[0].notes[1].selected = true;
    const auto was = k.p.doc[0].notes;
    k.p.tune();
    int moved = 0;
    for (size_t i = 0; i < was.size(); ++i)
        moved += was[i].pitch != k.p.doc[0].notes[i].pitch;
    check(moved == 1, "or only the selected one");
    dir.deleteRecursively();
}

// ============================================================ The window
static void windowSection() {
    kit::section("Window");
    const auto dir = scratch("window");
    Rig r(fs);
    r.p.folder = dir;
    std::unique_ptr<juce::AudioProcessorEditor> made(r.p.createEditor());
    auto &w = dynamic_cast<PitchEditorEditor &>(*made);
    w.tick();
    check(w.captureBtn.getButtonText() == "Capture", "starts with one thing to do");
    capture(r, padded(voice({57, 60, 64, 67}, 0.45, fs, true, 0.3)));
    w.tick();
    auto &v = w.notes;
    auto &c = r.p.doc[0];
    auto centre = [&](int i) { return v.boxOf(r.p.doc[0], i).getCentre(); };
    const float semi = v.boxOf(c, 1).getCentreY() - v.boxOf(c, 2).getCentreY();
    const float perNote = semi / (c.notes[2].pitch - c.notes[1].pitch);
    click(v, centre(1));
    check(r.p.selected() == 1 && c.notes[1].selected, "a click selects a note");
    drag(v, centre(1), centre(1).translated(1, -2 * perNote));
    check(std::abs(c.notes[1].pitch - 62) < 0.01,
          "dragging up two rows lands on the note there (" + n2(c.notes[1].pitch) + ")");
    check(c.notes[1].from == c.notes[1].a, "and does not move it in time");
    r.p.undo();
    check(std::abs(r.p.doc[0].notes[1].pitch - r.p.doc[0].notes[1].centre) < 1e-6, "one Undo takes a whole drag back");
    {
        const auto &n = r.p.doc[0].notes;
        const auto before = n[3].from;
        drag(v, centre(3), centre(3).translated(9, 1));
        check(n[3].from != before && n[3].pitch == n[3].centre, "dragging sideways moves it in time only");
        r.p.undo();
        auto b = v.boxOf(r.p.doc[0], 3);
        const auto to = r.p.doc[0].notes[3].to;
        drag(v, {b.getRight() - 2, b.getCentreY()}, {b.getRight() + 30, b.getCentreY()});
        check(r.p.doc[0].notes[3].to > to && r.p.doc[0].notes[3].from == before, "dragging its end makes it longer");
        r.p.undo();
    }
    click(v, centre(2), 1);
    v.mouseDoubleClick(mouse(v, centre(2), centre(2), 2));
    v.mouseUp(mouse(v, centre(2), centre(2), 2));
    check(r.p.doc[0].notes[2].pitch == 64, "a double-click goes to the nearest note");
    v.selectAll(false);
    const auto lo = v.boxOf(r.p.doc[0], 0), hi = v.boxOf(r.p.doc[0], 1);
    drag(v, {lo.getX() - 3, std::max(lo.getBottom(), hi.getBottom()) + 6}, {hi.getCentreX(), hi.getY() - 4});
    check(r.p.selected() == 2, "a box selects what it touches");
    v.selectAll(false);
    const auto count = r.p.doc[0].notes.size();
    v.setSplitting(true);
    click(v, centre(1));
    check(r.p.doc[0].notes.size() == count + 1 && !v.splitting(), "Split cuts the note where it is clicked");
    r.p.undo();
    v.selectAll(true);
    v.keyPressed(juce::KeyPress(juce::KeyPress::deleteKey));
    bool all = true;
    for (auto &n : r.p.doc[0].notes)
        all &= n.muted;
    check(all, "Delete mutes");
    r.p.undo();
    w.tick();
    const auto im = snapshot(w, 1);
    check(allPixels(im, im.getBounds(), onlyAccent(col::ion)), "only black, white, grey and the accent");
    check(countPixels(im, im.getBounds(), like(col::ion)) > 100, "selected notes are in the accent colour");
    w.setSize(w.getWidth() * 3 / 4, w.getHeight() * 3 / 4);
    check(snapshot(w, 1).getWidth() == w.getWidth(), "the window scales");
    made.reset();
    dir.deleteRecursively();
}

static void cpuSection() {
    kit::section("Speed");
    std::vector<double> tune;
    for (int i = 0; i < 100; ++i)
        tune.push_back(57 + (i * 5) % 12);
    const auto song = padded(voice(tune, 0.6, fs, true, 0.3));
    const double sec = song.getNumSamples() / fs;
    std::unique_ptr<Bench> b;
    const double found = ms([&] { b = std::make_unique<Bench>(song); });
    check(found < sec * 1000 / 15, "finding the notes in " + n1(sec) + " s takes " + n1(found) + " ms");
    for (auto *n : sung(b->notes))
        n->pitch += 2;
    const double all = ms([&] { b->renderer.render(b->audio, b->an, b->notes); });
    sung(b->notes)[50]->pitch += 1;
    const double one = ms([&] { b->renderer.render(b->audio, b->an, b->notes); });
    check(all < sec * 1000 / 10, "changing all of them takes " + n1(all) + " ms");
    check(one < 60, "changing one takes " + n1(one) + " ms");
    const auto dir = scratch("cpu");
    Rig r(fs);
    r.p.folder = dir;
    capture(r, song);
    Buf x = song;
    at(r, 0);
    r.head.playing = true;
    const double cpu = cpuPercent(sec, [&] { r.run(x, 128); });
    check(cpu < 1, "playing takes " + n2(cpu) + " % of a core");
    std::unique_ptr<juce::AudioProcessorEditor> w(r.p.createEditor());
    dynamic_cast<PitchEditorEditor &>(*w).tick();
    auto &v = dynamic_cast<PitchEditorEditor &>(*w).notes;
    juce::Image im(juce::Image::ARGB, v.getWidth(), v.getHeight(), true);
    auto draw = [&](juce::Rectangle<int> area) {
        return ms([&] {
                   for (int i = 0; i < 10; ++i) {
                       juce::Graphics g(im);
                       g.reduceClipRegion(area);
                       v.paint(g);
                   }
               }) /
               10;
    };
    draw(v.getLocalBounds());
    const double whole = draw(v.getLocalBounds()), strip = draw({500, 22, 8, 380});
    check(whole < 25 && strip < 4, "drawing 100 notes takes " + n1(whole) + " ms, moving the playhead " + n1(strip));
    w.reset();
    dir.deleteRecursively();
}

// ============================================================ Tools
// What the analysis makes of real recordings, and what a few edits do to them.
static void measure(const juce::StringArray &files) {
    for (auto &path : files) {
        double rate = 48000;
        const auto in = readAudio(juce::File(path), rate);
        if (in.getNumSamples() == 0)
            continue;
        Bench b(in, rate);
        const auto s = sung(b.notes);
        double voiced = 0, lengths = 0;
        int jumps = 0, tiny = 0;
        for (auto &v : b.an.voiced)
            voiced += (double)(v.b - v.a) / rate;
        for (int f = 1; f < b.an.frames(); ++f) {
            const float p = b.an.pitch[(size_t)f - 1], q = b.an.pitch[(size_t)f];
            jumps += p > 0 && q > 0 && std::abs(p - q) > 7;
        }
        std::vector<double> len;
        for (auto *n : s) {
            len.push_back((double)(n->b - n->a) / rate);
            tiny += len.back() < 0.09;
        }
        std::sort(len.begin(), len.end());
        lengths = len.empty() ? 0 : len[len.size() / 2];
        const bool same = difference(b.in, b.out()) == 0;
        std::cout << juce::File(path).getFileName() << "\n  " << n1(in.getNumSamples() / rate) << " s, sung "
                  << n1(voiced) << " s, " << s.size() << " notes, " << b.notes.size() - s.size() << " noises, median "
                  << n2(lengths) << " s, short " << tiny << ", big jumps " << jumps << ", untouched "
                  << (same ? "exact" : "DIFFERS") << "\n";
        for (float by : {0.5f, 3.f, -3.f}) {
            for (auto *n : s)
                n->pitch = n->centre + by;
            const auto out = b.out();
            const auto check2 = Analyser::run(audioOf(out), rate);
            std::vector<double> off;
            for (int f = 0; f < std::min(b.an.frames(), check2.frames()); ++f)
                if (b.an.pitch[(size_t)f] > 0 && check2.pitch[(size_t)f] > 0)
                    off.push_back(std::abs(check2.pitch[(size_t)f] - b.an.pitch[(size_t)f] - by));
            std::sort(off.begin(), off.end());
            if (off.empty())
                continue;
            std::cout << "  " << n1(by) << " st: median error " << n2(off[off.size() / 2]) << ", 95 % within "
                      << n2(off[off.size() * 95 / 100]) << " st, level " << n1(rmsDb(out) - rmsDb(b.in)) << " dB, peak "
                      << n1(peakDb(out) - peakDb(b.in)) << " dB, roughness " << n2(roughness(out) / roughness(b.in))
                      << "x\n";
        }
    }
}
static void snapshots(const juce::File &out, const juce::String &file) {
    const auto dir = scratch("snapshot");
    double rate = fs;
    auto in =
        file.isNotEmpty()
            ? readAudio(juce::File(file), rate)
            : padded(voice({57, 60.3, 62.2, 63.8, 62, 59.7, 57.4, 55.2, 57.2, 60, 64.3, 62.1}, 0.42, fs, true, 0.3));
    Rig r(rate);
    r.p.folder = dir;
    std::unique_ptr<juce::AudioProcessorEditor> made(r.p.createEditor());
    auto &w = dynamic_cast<PitchEditorEditor &>(*made);
    auto shot = [&](const char *name) {
        w.tick();
        std::cout << savePng(snapshot(w, 2), out.getChildFile("Pitch Editor - " + juce::String(name) + ".png"))
                         .getFullPathName()
                  << "\n";
    };
    shot("start");
    capture(r, in);
    r.p.detectKey();
    w.tick();
    r.p.tune();
    int k = 0;
    r.p.forEachNote([&](Clip &c, int i) {
        auto &n = c.notes[(size_t)i];
        n.selected = n.pitched && (++k == 4 || k == 5);
        if (n.selected)
            n.pitch += 2;
    });
    r.p.changed();
    r.p.settle();
    Buf x = silence(1.6, rate);
    at(r, 0);
    r.head.playing = true;
    r.run(x);
    shot("notes");
    made.reset();
    dir.deleteRecursively();
}

static Saved<PitchEditorProcessor> savedProjects() {
    using P = PitchEditorProcessor;
    Saved<P> s;
    s.examples["edited notes"] = [](P &p) {
        scramble(p);
        p.capturedBpm = 97.5;
        p.clock.bpm = 98;
        p.clock.beatAtZero = -2.25;
        p.clock.num = 6;
        p.clock.den = 8;
        juce::Random random(4);
        // The recordings do not exist: a project has to open without them.
        for (int k = 0; k < 2; ++k) {
            Clip c;
            c.take = std::make_shared<Take>();
            c.take->file = "Not a real take " + juce::String(k + 1) + ".flac";
            c.take->rate = k ? 44100 : 48000;
            c.start = 144000 + 400000 * k;
            c.keep = {{0, 90000}, {120000, 300000}};
            for (int i = 0; i < 3; ++i) {
                Note n;
                n.a = 20000 * i;
                n.b = n.a + 18000;
                n.voice = n.a + 900;
                n.from = n.a + 100 * i;
                n.to = n.b + 250;
                for (auto *v : {&n.centre, &n.pitch, &n.vibrato, &n.drift, &n.formant, &n.gain, &n.esses})
                    *v = random.nextFloat() * 8;
                n.pitched = i != 1;
                n.muted = i == 2;
                c.notes.push_back(n);
            }
            p.doc.push_back(c);
        }
    };
    s.more = [](P &p) {
        juce::StringArray lines{"bpm " + juce::String(p.capturedBpm, 3), "clock " + juce::String(p.clock.bpm.load(), 3),
                                "beatAtZero " + juce::String(p.clock.beatAtZero.load(), 3),
                                "metre " + juce::String(p.clock.num.load()) + "/" + juce::String(p.clock.den.load()),
                                "clips " + juce::String((int)p.doc.size())};
        for (size_t k = 0; k < p.doc.size(); ++k) {
            const auto &c = p.doc[k];
            const auto id = "clip" + juce::String((int)k);
            juce::String keep;
            for (auto &[a, b] : c.keep)
                keep << a << "-" << b << " ";
            lines.add(id + ".take " + c.take->file + " at " + juce::String(c.take->rate, 0));
            lines.add(id + ".start " + juce::String(c.start));
            lines.add(id + ".keep " + keep.trimEnd());
            for (size_t i = 0; i < c.notes.size(); ++i) {
                const auto &n = c.notes[i];
                juce::String text;
                for (auto v : {n.a, n.b, n.voice, n.from, n.to})
                    text << (juce::int64)v << " ";
                for (float v : {n.centre, n.pitch, n.vibrato, n.drift, n.formant, n.gain, n.esses})
                    text << juce::String(v, 5) << " ";
                lines.add(id + ".note" + juce::String((int)i) + " " + text + (n.pitched ? "sung" : "noise") +
                          (n.muted ? " muted" : ""));
            }
        }
        return lines;
    };
    return s;
}
static void savedSection() {
    savedProjects().test();
    // A project from a later version, whose notes hold 6 bytes more than this one knows about.
    const auto all = savedProjects();
    Rig a(fs), b(fs);
    all.examples.at("edited notes")(a.p);
    juce::MemoryBlock state;
    a.p.getStateInformation(state);
    auto root = juce::ValueTree::readFromData(state.getData(), state.getSize());
    for (auto t : root)
        if (auto *raw = t["notes"].getBinaryData()) {
            const int size = t["noteSize"];
            juce::MemoryOutputStream longer;
            for (size_t i = 0; i < raw->getSize(); i += (size_t)size) {
                longer.write(juce::addBytesToPointer(raw->getData(), i), (size_t)size);
                longer.write("future", 6);
            }
            t.setProperty("notes", longer.getMemoryBlock(), nullptr);
            t.setProperty("noteSize", size + 6, nullptr);
        }
    juce::MemoryOutputStream o;
    root.writeToStream(o);
    b.p.setStateInformation(o.getData(), (int)o.getDataSize());
    check(all.all(a.p) == all.all(b.p), "notes from a later version still open");
}

int main(int argc, char **argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::StringArray args(argv + 1, argc - 1);
    const auto what = args[0];
    if (what == "snapshot") {
        snapshots(juce::File(args[1]), args[2]);
        return 0;
    }
    if (what == "save") // save <version>: see Common/Kit/Saved.h
        return savedProjects().write(args[1]);
    if (what == "measure") {
        measure({args.begin() + 1, args.size() - 1});
        return 0;
    }
    const std::pair<const char *, void (*)()> all[]{
        {"notes", notesSection},   {"sound", soundSection},   {"edits", editsSection}, {"saved", savedSection},
        {"plugin", pluginSection}, {"window", windowSection}, {"cpu", cpuSection}};
    for (auto &[name, run] : all)
        if (what.isEmpty() || what == name)
            run();
    return summary();
}
