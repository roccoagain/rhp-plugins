#include "Kit.h"
#include "KitHooks.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "Saved.h"
using namespace kit;

constexpr double fs = 48000;
using Rig = Host<DescantProcessor>;
static juce::String n1(double v) { return juce::String(v, 1); }
static juce::String n2(double v) { return juce::String(v, 2); }
static bool finite(const Buf &b) {
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (!std::isfinite(b.getSample(c, i)))
                return false;
    return true;
}
static void steps(Rig &r, int voice, int n) { r.set(r.p.voiceId(voice, "steps"), (float)(n + maxSteps)); }
static void semis(Rig &r, int voice, int n) { r.set(r.p.voiceId(voice, "semis"), (float)(n + maxSemis)); }
// Only voice 1, dead centre, with nothing random and the lead silent.
static void bare(Rig &r) {
    for (auto [id, v] : {std::pair{"lead", -60.f}, {"human", 0.f}, {"lowcut", 20.f}, {"glide", 0.f}, {"v1pan", 0.f}})
        r.set(id, v);
    r.set("v1db", 0);
}

static void engineChecks() {
    kit::section("Notes");
    using descant::harmonyNote;
    check(harmonyNote(60, 0, 0, 2) == 64 && harmonyNote(62, 0, 0, 2) == 65, "C major: a 3rd over C is E, over D is F");
    check(harmonyNote(60, 0, 0, -2) == 57 && harmonyNote(59, 0, 0, 4) == 65, "3rd below C is A, 5th over B is F");
    check(harmonyNote(61, 0, 0, 7) == 73 && harmonyNote(61, 0, 0, 0) == 61, "octave and unison follow any note");
    bool inside = true;
    for (int scale = 0; scale < 7; ++scale)
        for (int key = 0; key < 12; ++key)
            for (int note = 36; note < 90; ++note)
                for (int s = -13; s <= 13; ++s)
                    if (s % 7 != 0)
                        inside &= descant::inScale(harmonyNote(note, key, scale, s), key, scale);
    check(inside, "every harmony of every note is in the key, in all scales");

    kit::section("Dry path");
    const auto in = voice({60, 64, 67}, 0.6, fs, true);
    for (double rate : {44100.0, 48000.0, 96000.0, 192000.0}) {
        Rig r(rate);
        r.set("v1on", 0);
        const auto x = voice({60, 64}, 0.5, rate, true), y = r.process(x, 0);
        const double e = errDb(x, y, r.p.getLatencySamples(), 0);
        check(e < -120, juce::String(rate / 1000, 1) + "k: with no voices the sound is untouched (" + n1(e) + " dB)");
    }
    {
        Rig r(fs);
        r.set("bypass", 1);
        check(errDb(in, r.process(in), r.p.getLatencySamples(), 0) < -120, "bypass is the original, in time");
        Rig u(fs);
        u.set("v1on", 0);
        u.set("nodelay", 1);
        check(u.p.getLatencySamples() == 0 && errDb(in, u.process(in), 0, 0) < -120, "lead undelayed: no latency");
    }
    Rig a(fs), b(fs);
    for (auto *r : {&a, &b})
        kit::hooks::loadPreset(r->p, "Choir");
    const double d = difference(a.process(in, 512), b.process(in, 0));
    check(d < 1e-4, "block size does not change the sound (" + juce::String(d, 6) + ")");
}

// Middle of note i, in seconds of input, when every note lasts len.
static int spot(Rig &r, int i, double len) { return (int)((i + 0.4) * len * fs) + r.p.getLatencySamples(); }

static void sound() {
    kit::section("Pitch");
    const std::vector<double> tune{48, 52, 55, 60, 64, 67, 72, 77};
    const auto in = voice(tune, 0.5);
    for (int n : {-12, -5, 0, 4, 7, 12}) {
        Rig r(fs);
        bare(r);
        r.set("mode", 1);
        semis(r, 0, n);
        const auto out = r.process(in);
        double worst = 0, lo = 100, hi = -100;
        for (int i = 0; i < (int)tune.size(); ++i) {
            const double got = pitchAt(out, spot(r, i, 0.5), 9600);
            worst = std::max(worst, std::abs(got - tune[(size_t)i] - n));
            const double lv = rmsDb(out, spot(r, i, 0.5), 9600) - rmsDb(in, spot(r, i, 0.5), 9600);
            lo = std::min(lo, lv);
            hi = std::max(hi, lv);
        }
        check(worst < 0.1 && lo > -5 && hi < 2, juce::String(n) + " semitones, C3 to F5: off by " + n2(worst) +
                                                    " st at most, level " + n1(lo) + " to " + n1(hi) + " dB");
    }
    {
        Rig r(fs);
        bare(r);
        steps(r, 0, 2);
        const std::vector<double> song{60, 62, 64, 65, 67, 69, 71, 72}, want{64, 65, 67, 69, 71, 72, 74, 76};
        const auto out = r.process(voice(song, 0.4, fs, true, 0.3));
        double worst = 0;
        for (int i = 0; i < 8; ++i)
            worst = std::max(worst, std::abs(pitchAt(out, spot(r, i, 0.4), 8736) - want[(size_t)i]));
        check(worst < 0.2, "in key, with vibrato and consonants: right third on every note (off by " + n2(worst) + ")");
    }
    {
        double swing[2];
        for (int k : {0, 1}) {
            Rig r(fs);
            bare(r);
            r.set("tune", k * 100.f);
            const auto out = r.process(voice({60}, 2, fs, false, 0.4));
            double lo = 200, hi = 0;
            for (int at = 24000; at < 80000; at += 480) {
                const double q = pitchAt(out, at, 2400);
                lo = std::min(lo, q);
                hi = std::max(hi, q);
            }
            swing[k] = hi - lo;
        }
        check(swing[0] > 0.55 && swing[1] < 0.15,
              "Tune: vibrato kept at 0 % (" + n2(swing[0]) + " st), gone at 100 % (" + n2(swing[1]) + ")");
    }

    kit::section("Voice quality");
    // Which vowel resonance is strongest near 700 Hz: the centre of the energy from 450 to 1000 Hz.
    auto resonance = [](const Buf &b, int from) {
        Buf t(1, 48000);
        t.copyFrom(0, 0, b, 0, from, 48000);
        const auto s = spectrum(t);
        double a = 0, p = 0;
        for (size_t k = 0; k < s.size(); ++k) {
            const double hz = k * fs / 16384;
            if (hz < 450 || hz > 1000)
                continue;
            const double e = std::pow(10, s[k] / 10);
            a += e * hz;
            p += e;
        }
        return a / p;
    };
    const auto low = voice({45}, 2);
    auto shifted = [&](float formant, float chip) {
        Rig r(fs);
        bare(r);
        r.set("mode", 1);
        semis(r, 0, 5);
        r.set("formant", formant);
        r.set("chipmunk", chip);
        return resonance(r.process(low), 24000);
    };
    const double was = resonance(low, 24000), same = shifted(0, 0), up = shifted(3, 0), chip = shifted(0, 100);
    check(std::abs(same / was - 1) < 0.06,
          "five semitones up, the vowel stays: " + n1(was) + " to " + n1(same) + " Hz");
    check(up > was * 1.08 && chip > was * 1.08, "Formant and Chipmunk move it: " + n1(up) + ", " + n1(chip) + " Hz");
    {
        // In a steady note, energy between the harmonics is roughness.
        Rig r(fs);
        bare(r);
        r.set("mode", 1);
        semis(r, 0, 4);
        const auto out = r.process(voice({57}, 2));
        const double f = 440 * std::exp2((61 - 69) / 12.0);
        double tones = 0, between = 0;
        for (int k = 1; k <= 12; ++k) {
            tones += std::pow(amplitudeAt(out, f * k, 30000, 38400), 2);
            between += std::pow(amplitudeAt(out, f * (k + 0.5), 30000, 38400), 2);
        }
        const double clean = 10 * std::log10(between / tones);
        check(clean < -35, "clean between the harmonics (" + n1(clean) + " dB)");
    }
    {
        Rig r(fs);
        bare(r);
        r.set("esses", 100);
        const auto hiss = noise(1, 0.1f);
        const auto out = r.process(hiss);
        const double lv = rmsDb(out, 9600) - rmsDb(hiss, 9600);
        r.set("esses", 0);
        const double off = rmsDb(r.process(hiss), 9600);
        // The two noise channels become one mono voice, 3 dB quieter.
        check(std::abs(lv + 3) < 1 && off < -80, "Esses: consonants pass at 100 % (" + n1(lv) + " dB), gone at 0 %");
    }
    {
        Rig r(fs);
        bare(r);
        const auto x = voice({60, 67, 55, 72}, 0.4);
        const double a = biggestStep(x), b = biggestStep(r.process(x));
        check(b < a * 2, "no clicks at note changes (" + n2(b) + " vs " + n2(a) + " in the lead)");
        check(peakDb(r.process(silence(1)), 24000) < -100, "silence in, silence out");
    }
    kit::section("Timing");
    {
        Rig r(fs);
        bare(r);
        r.set("mode", 1);
        semis(r, 0, 0);
        r.set("tune", 0);
        // The voice starts from silence; its phase is its own, so time the start rather than line up the waves.
        auto x = silence(1.5);
        const auto sung = voice({60}, 0.5);
        for (int c = 0; c < 2; ++c)
            x.copyFrom(c, 24000, sung, c, 0, sung.getNumSamples());
        auto start = [](const Buf &q) {
            int i = 0;
            while (i < q.getNumSamples() - 1 && std::abs(q.getSample(0, i)) < 0.05f)
                ++i;
            return i;
        };
        auto lag = [&] { return (start(r.process(x)) - r.p.getLatencySamples() - start(x)) / fs * 1000; };
        const double none = lag();
        r.p.reset();
        r.set("v1delay", 100);
        const double later = lag();
        check(std::abs(none) < 8 && std::abs(later - 100) < 8,
              "a unison lands with the lead (" + n1(none) + " ms), Delay moves it (" + n1(later) + " ms)");
    }
}

static void plugin() {
    kit::section("Plugin");
    for (double rate : {44100.0, 96000.0, 192000.0}) {
        Rig r(rate);
        bare(r);
        r.set("mode", 1);
        semis(r, 0, 7);
        const double got = pitchAt(r.process(voice({57}, 1, rate)), (int)(rate * 0.5), (int)(rate * 0.2), rate);
        check(std::abs(got - 64) < 0.1, juce::String(rate / 1000, 1) + "k works (" + n2(got) + ")");
    }
    {
        Rig m(fs, 4096, false);
        check(kit::layout(m.p, juce::AudioChannelSet::mono()), "accepts mono");
        m.prepare();
        auto x = voice({60}, 1);
        Buf one(1, x.getNumSamples());
        one.copyFrom(0, 0, x, 0, 0, x.getNumSamples());
        m.run(one);
        check(finite(one) && one.getMagnitude(24000, 20000) > 0.05f, "mono works");
    }
    {
        Rig r(fs);
        r.set("mode", 2);
        bare(r);
        r.set("tune", 100);
        const auto x = voice({60, 62, 64, 65}, 0.5);
        check(peakDb(r.process(x), 9600) < -80, "MIDI: silent until a note is held");
        r.p.reset();
        r.midi.addEvent(juce::MidiMessage::noteOn(1, 69, 1.f), 0);
        Buf out(x);
        r.run(out, 0, 512, 512);
        r.midi.clear();
        r.run(out, 512, out.getNumSamples() - 512, 512);
        double worst = 0;
        for (int i = 0; i < 4; ++i)
            worst = std::max(worst, std::abs(pitchAt(out, spot(r, i, 0.5), 9600) - 69));
        check(worst < 0.1 && r.p.notesHeld == 1, "MIDI: sings the held note (off by " + n2(worst) + ")");
        r.midi.addEvent(juce::MidiMessage::noteOff(1, 69), 0);
        out = x;
        r.run(out, 0, 512, 512);
        r.midi.clear();
        r.run(out, 512, out.getNumSamples() - 512, 512);
        check(peakDb(out, 24000) < -80, "MIDI: stops when it is let go");
    }
    {
        Rig r(fs);
        r.p.startListening();
        r.process(voice({64, 66, 68, 69, 71, 69, 68, 66, 64, 71, 73, 75, 76, 71, 68, 64}, 0.6));
        check(r.p.finishListening() && r.p.value("key") == 4 && r.p.value("scale") == 0, "Find key: E major");
        r.p.undo();
        check(r.p.value("key") == 0, "undo takes the key back");
        r.p.startListening();
        r.process(voice({57, 60, 64, 62, 60, 59, 57, 64, 65, 64, 60, 57, 55, 57, 60, 57}, 0.6));
        check(r.p.finishListening() && r.p.value("key") == 9 && r.p.value("scale") == 1, "Find key: A minor");
        r.p.loadPreset(factoryPresets()[4]);
        check(r.p.value("key") == 9 && r.p.value("scale") == 1, "presets leave the key alone");
    }
    Rig u(fs);
    u.p.checkpoint();
    u.set("human", 90);
    check(u.p.edited(), "an edit is noticed");
    const auto f = juce::File(KIT_PLUGIN_DIR).getChildFile("build/tmp/test.descant");
    check(u.p.savePreset(f), "saves a preset");
    Rig v(fs);
    check(v.p.loadPreset(f) && std::abs(v.p.value("human") - 90) < 0.1 && !v.p.edited(), "loads it back");
    f.deleteFile();
    juce::MemoryBlock mb;
    u.set("key", 5);
    u.p.getStateInformation(mb);
    Rig w(fs);
    w.p.setStateInformation(mb.getData(), (int)mb.getSize());
    check(w.p.value("key") == 5 && std::abs(w.p.value("human") - 90) < 0.1, "a saved project comes back");
}

static void presetChecks() {
    kit::section("Presets");
    const auto in = voice({60, 62, 64, 67, 65, 64, 62, 60}, 0.5, fs, true, 0.2);
    for (auto &pr : factoryPresets()) {
        Rig r(fs);
        r.p.loadPreset(pr);
        bool ids = true;
        for (auto &[id, v] : pr.values) {
            auto *q = r.p.state.getParameter(id);
            ids &= q != nullptr && std::abs(r.p.value(id) - v) < 0.02f * std::max(1.f, std::abs(v));
        }
        for (int n : {60, 64, 67})
            r.midi.addEvent(juce::MidiMessage::noteOn(1, n, 1.f), 0);
        Buf out(in);
        r.run(out, 0, 512, 512);
        r.midi.clear();
        r.run(out, 512, out.getNumSamples() - 512, 512);
        const double lv = rmsDb(out, 9600) - rmsDb(in, 9600);
        check(ids && finite(out) && !r.p.edited() && lv < 5 && lv > -9,
              juce::String(pr.name) + ": level " + n1(lv) + " dB, correlation " + n2(stereo(out).first));
    }
}

static void window() {
    kit::section("Window");
    Rig r(fs);
    std::unique_ptr<juce::AudioProcessorEditor> own(r.p.createEditor());
    auto &ed = dynamic_cast<DescantEditor &>(*own);
    auto &st = ed.stageForTest();
    const auto a = st.spotOf(0);
    drag(st, a, a + juce::Point<float>(60, -20));
    check(r.p.value("v1pan") > 0 && r.p.value("v1db") > -5, "dragging a square moves the voice");
    r.p.undo();
    check(std::abs(r.p.value("v1db") + 6) < 0.1, "undo puts it back");
    click(ed.tileForTest(3), {10, 10});
    check(r.p.inUse(3) && ed.chosenVoice() == 3, "clicking an empty voice adds it");
    r.p.undo();
    ed.tick();
    check(!r.p.inUse(3) && ed.chosenVoice() == 0, "undo takes it away again");
    ed.findKeyForTest().onClick();
    check(r.p.isListening(), "Find key starts listening");
    ed.findKeyForTest().onClick();
    check(!r.p.isListening(), "and stops");
    for (int m : {1, 2, 0}) {
        r.set("mode", (float)m);
        ed.tick();
    }
    auto x = voice({60, 64}, 1);
    r.run(x);
    for (int i = 0; i < 30; ++i)
        ed.tick();
    const auto im = snapshot(ed, 1);
    const int mine = countPixels(im, {300, 90, 450, 240}, like(col::sig)),
              theirs = countPixels(im, {300, 90, 450, 240}, like(col::ion));
    check(mine > 200 && theirs > 200,
          "both lines show (" + juce::String(mine) + ", " + juce::String(theirs) + " pixels)");
    check(allPixels(im, im.getBounds(), onlyAccent(col::ion)), "nothing but the accent colour");
    if (auto *bar = kit::find<ui::PresetBar>(ed)) {
        bar->next.onClick();
        ed.tick();
        check(bar->name.getButtonText() == factoryPresets()[1].name, "the arrow loads the next preset");
    } else
        check(false, "preset bar found");
    if (auto *menu = kit::find<ui::Menu>(ed)) {
        r.p.set("human", 44);
        menu->box.setSelectedItemIndex(7, juce::sendNotificationSync);
        const bool set = juce::roundToInt(r.p.value("key")) == 7;
        r.p.undo();
        check(set && r.p.value("key") < 0.5f && std::abs(r.p.value("human") - 44) < 0.1,
              "the Key menu is an undo step by itself");
    } else
        check(false, "Key menu found");
    ed.setSize(1680, 1140);
    check(snapshot(ed, 1).getWidth() == 1680, "it resizes");
}

static void cpu() {
    kit::section("CPU");
    for (double rate : {48000.0, 96000.0}) {
        Rig r(rate);
        kit::hooks::loadPreset(r.p, "Choir");
        auto x = voice({60, 64, 67, 72}, 2.5, rate, true);
        const double c = cpuPercent(10, [&] { r.run(x, 128); });
        check(c < 12, juce::String(rate / 1000, 0) + "k, eight voices: " + n1(c) + " % of one core");
    }
}

// track <file>: how well a real recording is followed, and its key.
static int track(const juce::String &path) {
    double rate = fs;
    const auto in = readAudio(juce::File(path), rate);
    if (in.getNumSamples() == 0)
        return 1;
    descant::Tracker t;
    descant::History x;
    x.prepare((int)rate);
    t.prepare(rate);
    std::array<float, 12> sung{};
    int voiced = 0, jumps = 0, changes = 0;
    int last = 0;
    int64_t mark = 0;
    std::vector<double> pitches;
    double lastPitch = 0;
    for (int i = 0; i < in.getNumSamples(); ++i) {
        x[i] = 0.5f * (in.getSample(0, i) + in.getSample(in.getNumChannels() - 1, i));
        if (!t.push(x, i))
            continue;
        if (t.singing()) {
            ++voiced;
            sung[(size_t)(t.note() % 12)] += 0.0025f;
            if (last > 0 && last != t.note())
                ++changes;
            last = t.note();
        } else
            last = 0;
        for (; mark < t.newest(); ++mark) {
            const auto &m = t.mark(mark + 1);
            if (m.voiced) {
                pitches.push_back(m.pitch);
                jumps += lastPitch > 0 && std::abs(m.pitch - lastPitch) > 10;
            }
            lastPitch = m.voiced ? m.pitch : 0;
        }
    }
    const double sec = in.getNumSamples() / rate;
    std::sort(pitches.begin(), pitches.end());
    if (pitches.empty())
        return 1;
    auto at = [&](double q) { return pitches[(size_t)(q * (double)(pitches.size() - 1))]; };
    const auto [key, scale] = descant::findKey(sung);
    std::cout << "seconds " << sec << ", pitched " << voiced * 0.0025 << ", notes changed " << changes
              << ", octave-size jumps " << jumps << "\nrange (MIDI) 1% " << at(0.01) << "  50% " << at(0.5) << "  99% "
              << at(0.99) << "\nkey " << keyNames()[key] << " " << scaleNames()[scale] << "\n";
    for (int i = 0; i < 12; ++i)
        std::cout << keyNames()[i] << " " << n1(sung[(size_t)i]) << "  ";
    std::cout << "\n";
    return 0;
}

static Saved<DescantProcessor> savedProjects() {
    using P = DescantProcessor;
    Saved<P> s;
    s.examples["changed"] = [](P &p) { scramble(p); };
    s.examples["preset"] = [](P &p) { p.loadPreset(factoryPresets()[2]); };
    s.examples["edited preset"] = [](P &p) {
        p.loadPreset(factoryPresets()[3]);
        p.set("human", 71);
    };
    s.more = [](P &p) {
        return juce::StringArray{"presetName " + p.presetName(), "presetNote " + p.presetNote(),
                                 "edited " + juce::String((int)p.edited())};
    };
    return s;
}
static void saved() { savedProjects().test(); }

int main(int argc, char **argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::String what = argc > 1 ? argv[1] : "all";
    if (what == "save") // save <version>: see Common/Kit/Saved.h
        return savedProjects().write(argc > 2 ? argv[2] : "");
    if (what == "track")
        return track(argc > 2 ? argv[2] : "");
    if (what == "snapshot") { // snapshot <folder> <preset> [listen]: the window with a made-up singer
        const juce::File dir(argc > 2 ? juce::String(argv[2]) : juce::String(KIT_PLUGIN_DIR) + "/Previews");
        const juce::String name = argc > 3 ? argv[3] : "Third up";
        Rig r(fs);
        if (!kit::hooks::loadPreset(r.p, name)) {
            std::cerr << "No preset " << name << "\n";
            return 1;
        }
        const bool listen = argc > 4;
        if (listen)
            r.p.startListening();
        std::unique_ptr<juce::AudioProcessorEditor> ed(r.p.createEditor());
        auto b = voice({60, 62, 64, 67, 65, 64, 62, 64}, 0.75, fs, true, 0.25);
        for (int n : {60, 64, 67})
            r.midi.addEvent(juce::MidiMessage::noteOn(1, n, 1.f), 0);
        for (int i = 0; i + 1600 <= b.getNumSamples(); i += 1600) {
            r.run(b, i, 1600, 1600);
            r.midi.clear();
            dynamic_cast<DescantEditor &>(*ed).tick();
        }
        std::cout << savePng(snapshot(*ed),
                             dir.getChildFile("Descant - " + name + (listen ? " (listening)" : "") + ".png"))
                         .getFullPathName()
                  << "\n";
        return 0;
    }
    for (auto [n, f] : {std::pair{"engine", engineChecks},
                        {"sound", sound},
                        {"plugin", plugin},
                        {"saved", saved},
                        {"presets", presetChecks},
                        {"window", window},
                        {"cpu", cpu}})
        if (what == "all" || what == n)
            f();
    return summary();
}
