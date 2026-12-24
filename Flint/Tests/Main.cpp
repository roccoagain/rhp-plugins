// Offline checks against the real processor. The window section leaves its pictures in build/tmp.
#include "Kit.h"
#include "PluginEditor.h"
#include "Saved.h"
using namespace kit;

struct Rig : Host<FlintProcessor> {
    explicit Rig(double r = 48000, std::initializer_list<std::pair<const char *, float>> v = {}, bool side = false,
                 bool mono = false)
        : Host(r, 512, false) {
        check(layout(p, mono ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo(),
                     side ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled()),
              "layout accepted");
        for (auto &[id, x] : v)
            set(id, x);
        prepare();
    }
};

static const Buf drum = make(48000, 2, 2, [](double t, int) { return 0.1f * hits(t); });

static void sound() {
    {
        section("Neutral");
        Rig r;
        auto o = r.process(drum);
        bool same = true;
        for (int i = 0; i < o.getNumSamples(); ++i)
            same &= juce::exactlyEqual(o.getSample(0, i), drum.getSample(0, i));
        check(same, "0 % / 0 % is bit-exact");
        check(r.p.getLatencySamples() == 0, "no latency");
    }
    for (double sr : {44100., 48000., 96000., 192000.}) {
        section("Curves at " + juce::String(sr) + " Hz, against the video measurements");
        const auto step = make(sr, 1.5, 2, [](double t, int) {
            return t < 0.5 ? 0.f : 0.1f * (float)std::cos(2 * juce::MathConstants<double>::pi * 1000 * (t - 0.5));
        });
        Rig a(sr, {{"attack", 49}});
        auto o = a.process(step);
        const double g0 = gainAt(step, o, sr, 0.5), g1 = gainAt(step, o, sr, 0.6);
        check(std::abs(g0 - 7.7f) < 0.4f && std::abs(g1 - 3.1f) < 0.5f, "Attack 49 %: " + juce::String(g0, 2) +
                                                                            " dB at the hit, " + juce::String(g1, 2) +
                                                                            " dB after 100 ms (video 7.6 / 3.2)");
        Rig s(sr, {{"sustain", 14}});
        o = s.process(step);
        const double s0 = gainAt(step, o, sr, 0.5, 0.002), s1 = gainAt(step, o, sr, 1.4);
        check(std::abs(s0) < 0.3f && std::abs(s1 - 5.6f) < 0.3f, "Sustain 14 %: " + juce::String(s0, 2) +
                                                                     " dB at the hit, settles at " +
                                                                     juce::String(s1, 2) + " dB (video 0 / 5.9)");
    }
    {
        section("Attack and sustain");
        Rig a(48000, {{"attack", -100}});
        auto o = a.process(drum);
        check(gainAt(drum, o, 48000, 1.0) < -15,
              "Attack -100 % cuts the hit by " + juce::String(gainAt(drum, o, 48000, 1.0), 1) + " dB");
        Rig b(48000, {{"sustain", 100}});
        o = b.process(drum);
        check(std::abs(o.getMagnitude(0, 48000, 10) / drum.getMagnitude(0, 48000, 10) - 1) < 0.15f,
              "Sustain +100 % leaves the start of a hit alone: " +
                  juce::String(gainAt(drum, o, 48000, 1.0, 0.0002), 2) + " dB");
        check(gainAt(drum, o, 48000, 1.3) > 23,
              "Sustain +100 % lifts the tail by " + juce::String(gainAt(drum, o, 48000, 1.3), 1) + " dB");
        Rig c(48000, {{"sustain", -100}});
        o = c.process(drum);
        check(gainAt(drum, o, 48000, 1.3) < -23,
              "Sustain -100 % drops the tail by " + juce::String(gainAt(drum, o, 48000, 1.3), 1) + " dB");
        const auto tick = make(48000, 1, 2, [](double t, int) { return t >= 0.5 && t < 0.501 ? 0.1f : 0.f; });
        Rig d(48000, {{"attack", -100}});
        o = d.process(tick);
        check(gainAt(tick, o, 48000, 0.5, 0.001) < -15,
              "a 1 ms tick is cut by " + juce::String(gainAt(tick, o, 48000, 0.5, 0.001), 1) + " dB");
    }
    {
        section("Level independence");
        auto quiet = drum;
        quiet.applyGain(0.05f);
        Rig a(48000, {{"attack", 80}, {"sustain", -40}}), b(48000, {{"attack", 80}, {"sustain", -40}});
        const auto x = a.process(drum), y = b.process(quiet);
        double worst = 0;
        for (double t = 1.0; t < 1.3; t += 0.01)
            worst = std::max(worst, std::abs(gainAt(drum, x, 48000, t) - gainAt(quiet, y, 48000, t)));
        check(worst < 0.1f,
              "26 dB quieter input gets the same shaping, worst difference " + juce::String(worst, 3) + " dB");
    }
    {
        section("Clean bass");
        for (double hz : {40., 55., 110.}) {
            const auto t = make(48000, 3, 2, [hz](double s, int) {
                return 0.02f * (float)std::sin(2 * juce::MathConstants<double>::pi * hz * s);
            });
            Rig r(48000, {{"attack", 100}, {"sustain", 50}});
            const auto o = r.process(t);
            const double d = distortionDb(t, o, 96000, 48000);
            check(d < -60, juce::String(hz) + " Hz tone, distortion " + juce::String(d, 1) + " dB");
        }
    }
    {
        section("Clip and Dry/Wet");
        auto loud = drum;
        loud.applyGain(9);
        Rig a(48000, {{"attack", 100}, {"sustain", 100}, {"clip", 1}});
        check(a.process(loud).getMagnitude(0, loud.getNumSamples()) <= 1.f && a.p.clipped,
              "Clip on: never over 0 dBFS, light on");
        Rig b(48000, {{"attack", 100}});
        check(b.process(loud).getMagnitude(0, loud.getNumSamples()) > 1.5f && !b.p.clipped,
              "Clip starts off: goes over");
        Rig c(48000, {{"attack", 100}, {"mix", 0}});
        const auto o = c.process(drum);
        check(juce::exactlyEqual(o.getSample(0, 48010), drum.getSample(0, 48010)), "0 % wet is the dry signal");
    }
    {
        section("Emphasis"); // kicks on the half second with a soft, click-free start; hats halfway between
        const auto mixd = make(48000, 2, 2, [](double t, int) {
            const double u = std::fmod(t, 0.5),
                         rise = u < 0.01 ? 0.5 - 0.5 * std::cos(juce::MathConstants<double>::pi * u / 0.01) : 1;
            return 0.1f * (float)rise * hits(t, 0.05, 60) + 0.1f * hits(t + 0.25, 0.02, 9000);
        });
        Rig lo(48000, {{"attack", 100}, {"emphasis", 1}}), hi(48000, {{"attack", 100}, {"emphasis", 3}});
        const auto l = lo.process(mixd), h = hi.process(mixd);
        const double lk = gainAt(mixd, l, 48000, 1.0, 0.02), lh = gainAt(mixd, l, 48000, 1.25),
                     hk = gainAt(mixd, h, 48000, 1.01, 0.02), hh = gainAt(mixd, h, 48000, 1.25);
        check(lk > lh + 6, "Low: kick " + juce::String(lk, 1) + " dB, hat " + juce::String(lh, 1) + " dB");
        check(hh > hk + 6, "High: hat " + juce::String(hh, 1) + " dB, kick " + juce::String(hk, 1) + " dB");
    }
    {
        section("External sidechain");
        const auto pad = make(48000, 2, 4, [](double t, int c) {
            return c < 2 ? 0.05f * (float)std::sin(2 * juce::MathConstants<double>::pi * 440 * t) : hits(t);
        });
        Rig a(48000, {{"attack", 100}, {"external", 1}}, true);
        auto o = a.process(pad);
        const double on = gainAt(pad, o, 48000, 1.005), off = gainAt(pad, o, 48000, 1.45);
        check(on > 12 && off < 2, "kicks pulse a steady pad: " + juce::String(on, 1) + " dB on the hit, " +
                                      juce::String(off, 1) + " dB between");
        check(a.p.externalConnected, "routing is reported");
        Rig b(48000, {{"attack", 100}, {"external", 0}}, true);
        o = b.process(pad);
        check(std::abs(gainAt(pad, o, 48000, 1.005)) < 1, "External off ignores it");
        a.p.listen = true;
        o = a.process(pad);
        check(std::abs(o.getSample(0, 48100) - pad.getSample(2, 48100)) < 1e-4f, "Listen plays the sidechain");
    }
    {
        section("Robustness");
        Rig a(48000, {{"attack", 70}, {"sustain", 50}}), b(48000, {{"attack", 70}, {"sustain", 50}});
        const auto x = a.process(drum, 512), y = b.process(drum, 0);
        float d = 0;
        for (int i = 0; i < x.getNumSamples(); ++i)
            d = std::max(d, std::abs(x.getSample(0, i) - y.getSample(0, i)));
        check(d < 1e-6f, "block size does not matter");
        Buf bad(2, 512);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 512; ++i)
                bad.setSample(c, i, i % 3 ? NAN : INFINITY);
        Rig n(48000, {{"attack", 70}, {"emphasis", 2}});
        n.process(bad);
        const auto o = n.process(drum);
        bool fine = true;
        for (int i = 0; i < o.getNumSamples(); ++i)
            fine &= std::isfinite(o.getSample(0, i));
        check(fine, "recovers from NaN and infinity");
        const auto hiss = make(
            48000, 1, 2, [](double, int) { return 2e-5f * (juce::Random::getSystemRandom().nextFloat() * 2 - 1); });
        Rig h(48000, {{"sustain", 100}});
        check(gainAt(hiss, h.process(hiss), 48000, 0.5, 0.2) < 0.1f, "hiss below -90 dBFS is not lifted");
        const auto m = make(48000, 1, 1, [](double t, int) { return 0.1f * hits(t); });
        Rig mono(48000, {{"attack", 50}}, false, true);
        check(gainAt(m, mono.process(m), 48000, 0.5) > 7, "mono works");
        juce::MemoryBlock mb;
        a.p.getStateInformation(mb);
        Rig c;
        c.p.setStateInformation(mb.getData(), (int)mb.getSize());
        check(std::abs(*c.p.state.getRawParameterValue("attack") - 70) < 0.01f, "state survives saving");
    }
    {
        section("Bypass");
        const auto steady = tone(200, 1, 0.1f);
        Rig r(48000, {{"sustain", 60}});
        // The switch lands on the top of the wave, where a jump would be biggest.
        const int at = 24000 + 60;
        Buf out(steady);
        r.run(out, 0, at, 480);
        r.set("bypass", 1);
        r.run(out, at, out.getNumSamples() - at, 480);
        auto steepest = [&](int from, int to) {
            float most = 0;
            for (int i = from; i < to; ++i)
                most = std::max(most, std::abs(out.getSample(0, i) - out.getSample(0, i - 1)));
            return most;
        };
        const double before = steepest(at - 4000, at), after = steepest(at, at + 2000);
        check(after < 1.1 * before,
              "switching it on does not click (" + juce::String(after / before, 2) + "x the tone's own slope)");
        bool same = true;
        for (int i = 26000; i < 48000; ++i)
            same &= juce::exactlyEqual(out.getSample(0, i), steady.getSample(0, i));
        check(same, "then the sound is untouched");
        r.p.readSlices([](const auto &) {});
        r.p.attackDb = r.p.sustainDb = 0;
        r.set("clip", 1);
        auto loud = tone(200, 0.5, 1.5f);
        r.run(loud, 480);
        bool asIs = true;
        const int seen = r.p.readSlices([&](const FlintProcessor::Slice &x) {
            asIs &= juce::exactlyEqual(x.in[0], x.out[0]) && juce::exactlyEqual(x.sustain, 0.f);
        });
        check(seen > 30 && asIs && juce::exactlyEqual(r.p.sustainDb.load(), 0.f) && !r.p.clipped,
              "the view keeps moving and shows the sound as it is");
    }
}

static void presetChecks() {
    {
        section("Undo");
        Rig r;
        check(!r.p.canUndo() && !r.p.edited() && r.p.presetName() == "Start", "a new one starts clean");
        r.p.set("attack", 40);
        r.p.set("bypass", 1);
        check(r.p.edited(), "an edit is noticed");
        r.p.undo();
        check(std::abs(r.p.value("attack")) < 0.01 && !r.p.edited() && r.p.value("bypass") > 0.5f,
              "undo takes back Attack and leaves Bypass alone");
        r.p.redo();
        check(std::abs(r.p.value("attack") - 40) < 0.01, "redo");
        r.p.loadFactoryPreset("Kick punch");
        r.p.undo();
        check(std::abs(r.p.value("attack") - 40) < 0.01 && r.p.value("emphasis") < 0.5f && r.p.presetName() == "Start",
              "choosing a preset is one step");
    }
    section("Presets");
    const auto in = beat(4);
    for (auto &pr : factoryPresets()) {
        Rig r(48000, {{"external", 1}, {"scgain", 6}, {"bypass", 1}});
        r.p.loadPreset(pr);
        const bool kept = r.p.value("external") > 0.5f && r.p.value("scgain") > 5.9f && r.p.value("bypass") > 0.5f;
        r.set("external", 0);
        r.set("bypass", 0);
        r.prepare();
        bool ids = true;
        for (auto &[id, v] : pr.values)
            ids &= r.p.state.getParameter(id) != nullptr && std::abs(r.p.value(id) - v) < 0.01f;
        const auto out = r.process(in);
        const double level = rmsDb(out) - rmsDb(in), change = errDb(in, out, 0, 0);
        check(ids && kept && !r.p.edited() && std::abs(level) < 9 && (change > -40) == !pr.values.empty(),
              pr.name + ": level " + juce::String(level, 1) + " dB, peak " + juce::String(peakDb(out) - peakDb(in), 1) +
                  " dB, difference " + juce::String(change, 1) + " dB");
    }
    {
        section("Your own presets");
        const auto f = juce::File(KIT_PLUGIN_DIR).getChildFile("build/tmp/test.flint");
        Rig a(48000, {{"attack", 33}, {"clip", 1}}), b;
        check(a.p.savePreset(f) && b.p.loadPreset(f) && std::abs(b.p.value("attack") - 33) < 0.01 &&
                  b.p.value("clip") > 0.5f && !b.p.edited() && b.p.presetName() == "test",
              "save and load");
        f.deleteFile();
    }
}

static void window() {
    section("Window");
    Rig r(48000, {{"attack", 46}, {"sustain", -27}});
    std::unique_ptr<juce::AudioProcessorEditor> e(r.p.createEditor());
    auto snap = [&] { return snapshot(*e); };
    auto save = [&](const juce::Image &img, const juce::String &tag) {
        const auto f = juce::File(KIT_PLUGIN_DIR).getChildFile("build/tmp/window.png");
        savePng(img, f.getSiblingFile(f.getFileNameWithoutExtension() + tag + ".png"));
    };
    auto count = [](const juce::Image &i, juce::Rectangle<int> a, auto test) { return countPixels(i, a, test); };
    auto accent = like(col::ion);
    const juce::Rectangle<int> wave(200, 98, 1200, 290), attackUp(212, 398, 1170, 38), sustainDown(212, 544, 1170, 38),
        said(1132, 24, 296, 60);
    pump(0.1);
    const auto idle = snap();
    save(idle, "-idle");
    check(count(idle, wave, accent) == 0, "nothing moving: no accent in the view");
    auto groove = make(48000, 3.7, 2, [](double t, int c) {
        return (c ? 0.27f : 0.33f) * hits(t, 0.07, 120) + (c ? 0.2f : 0.15f) * hits(t + 0.25, 0.04, 3000);
    });
    auto feed = [&](const Buf &in) {
        for (int i = 0; i < in.getNumSamples(); i += 24000) {
            Buf part(2, std::min(24000, in.getNumSamples() - i));
            for (int c = 0; c < 2; ++c)
                part.copyFrom(c, 0, in, c, i, part.getNumSamples());
            r.process(part);
            pump(0.04);
        }
    };
    feed(groove);
    const auto play = snap();
    save(play, "");
    check(count(play, wave, accent) > 200, "view shows what Attack added");
    check(count(play, attackUp, accent) > 100 && count(play, sustainDown, accent) > 100,
          "attack lane goes up, sustain lane goes down");
    check(allPixels(play, play.getBounds(), onlyAccent(col::ion)), "black, white and the accent only");
    auto white = like(col::text, 36);
    check(count(play, said, white) == 0, "Clipping is dark below 0 dBFS");
    groove.applyGain(2.8f);
    r.set("clip", 1);
    r.set("attack", 80);
    r.set("sustain", 10);
    r.set("emphasis", 2);
    feed(groove);
    const auto hot = snap();
    save(hot, "-clipping");
    check(count(hot, said, white) > 50, "Clipping lights up");
    {
        auto shown = [&] {
            pump(0.1);
            return count(snap(), said, [](juce::Colour c) { return c.getBrightness() > 0.4f; });
        };
        pump(0.4); // for Clipping to go
        const int before = shown();
        r.p.externalConnected = false;
        r.set("external", 1);
        const int warned = shown();
        save(snap(), "-sidechain");
        r.set("external", 0);
        check(before == 0 && warned > 50 && shown() == 0,
              "an unconnected sidechain is mentioned at the top, only then");
    }
    if (auto *em = kit::find<ui::Choice>(*e)) {
        em->buttons[3]->onClick();
        check(*r.p.state.getRawParameterValue("emphasis") > 2.5f && em->value() == 3 &&
                  em->buttons[3]->getToggleState() && !em->buttons[2]->getToggleState(),
              "Emphasis buttons set the parameter");
        r.set("emphasis", 1);
        check(em->value() == 1 && em->buttons[1]->getToggleState(), "and follow it");
    } else
        check(false, "Emphasis found");
    if (auto *bar = kit::find<ui::PresetBar>(*e)) {
        const float was = r.p.value("attack");
        bar->next.onClick();
        pump(0.1);
        check(r.p.presetName() == "Punchy drums" && bar->name.getButtonText() == "Punchy drums" &&
                  bar->undoBtn.isEnabled(),
              "the arrow picks the next preset");
        bar->undoBtn.onClick();
        pump(0.1);
        check(std::abs(r.p.value("attack") - was) < 0.01f && bar->redoBtn.isEnabled(), "the Undo button takes it back");
    } else
        check(false, "presets found");
    const double took = ms([&] { snap(); });
    check(took < 16, "full repaint at 2x: " + juce::String(took, 1) + " ms");
}

static void cpuChecks() {
    section("CPU");
    Rig cpu(48000, {{"attack", 70}, {"sustain", 50}, {"emphasis", 2}});
    const double pc = cpuPercent(60, [&] {
        for (int i = 0; i < 30; ++i)
            cpu.process(drum);
    });
    check(pc < 1, "CPU: " + juce::String(pc, 3) + " % of one core at 48 kHz");
}

static Saved<FlintProcessor> savedProjects() {
    Saved<FlintProcessor> s;
    s.examples["changed"] = [](FlintProcessor &p) { scramble(p); };
    s.examples["untouched"] = [](FlintProcessor &) {};
    s.examples["preset"] = [](FlintProcessor &p) { p.loadFactoryPreset("Kick punch"); };
    s.examples["edited preset"] = [](FlintProcessor &p) {
        p.loadFactoryPreset("Snare crack");
        p.set("attack", 72);
    };
    s.more = [](FlintProcessor &p) {
        return juce::StringArray{"preset " + p.presetName(), "edited " + juce::String((int)p.edited())};
    };
    return s;
}
static void saved() {
    savedProjects().test();
    juce::MemoryBlock old;
    Saved<FlintProcessor>::folder().getChildFile("0.1.1 untouched.state").loadFileAsData(old);
    Rig r;
    r.p.setStateInformation(old.getData(), (int)old.getSize());
    r.set("attack", 100);
    auto loud = drum;
    loud.applyGain(9);
    check(r.process(loud).getMagnitude(0, loud.getNumSamples()) <= 1.f,
          "Clip stays on where it used to be the default");
}

int main(int argc, char **argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::String what = argc > 1 ? argv[1] : "all";
    if (what == "save") // save <version>: see Common/Kit/Saved.h
        return savedProjects().write(argc > 2 ? argv[2] : "");
    if (argc > 2 && what == "snapshot") { // snapshot <folder>: a picture of the window with a demo groove playing
        Rig r;
        r.p.loadFactoryPreset("Punchy drums");
        std::unique_ptr<juce::AudioProcessorEditor> e(r.p.createEditor());
        pump(0.1);
        const auto groove = make(48000, 3.5, 2, [](double t, int c) {
            return (c ? 0.27f : 0.33f) * hits(t, 0.07, 120) + (c ? 0.2f : 0.15f) * hits(t + 0.25, 0.04, 3000);
        });
        for (int i = 0; i + 24000 <= groove.getNumSamples(); i += 24000) {
            Buf part(2, 24000);
            for (int c = 0; c < 2; ++c)
                part.copyFrom(c, 0, groove, c, i, 24000);
            r.process(part);
            pump(0.04);
        }
        std::cout
            << savePng(snapshot(*e), juce::File(juce::String(argv[2])).getChildFile("Flint.png")).getFullPathName()
            << "\n";
        return 0;
    }
    for (auto [n, f] : {std::pair{"sound", &sound},
                        {"presets", presetChecks},
                        {"saved", saved},
                        {"window", window},
                        {"cpu", cpuChecks}})
        if (what == "all" || what == n)
            f();
    return summary();
}
