#include "PluginEditor.h"
#include "PluginProcessor.h"

#include "Kit.h"
using namespace kit;
using Rig = Host<TelemetryProcessor>;
static juce::String n1(double v) { return juce::String(v, 2); }
static bool near(double a, double b, double slack) { return std::abs(a - b) <= slack; }

static void loudnessChecks() {
    kit::section("Loudness");
    for (double rate : {44100.0, 48000.0, 96000.0, 192000.0}) {
        Rig r(rate);
        r.process(tone(1000, 10, (float)std::pow(10, -23 / 20.0), rate), 512);
        const auto &m = r.p.meter;
        check(near(m.integrated, -23, 0.1) && near(m.shortTerm, -23, 0.1) && near(m.momentary, -23, 0.1),
              juce::String(rate / 1000, 1) + "k: a -23 dB tone reads " + n1(m.integrated) + " LUFS");
    }
    { // EBU Tech 3341 case 3: the quiet ends fall below the gate
        auto b = make(48000, 80, 2, [](double t, int) {
            const double db = t < 10 || t >= 70 ? -36 : -23;
            return (float)(std::pow(10, db / 20) * std::sin(tau * 1000 * t));
        });
        Rig r;
        r.run(b);
        check(near(r.p.meter.integrated, -23, 0.1), "quiet parts are gated out: " + n1(r.p.meter.integrated));
    }
    for (int block : {0, 64, 1024}) {
        auto b = music(48000, 20, 0.4f);
        b.applyGain(480000, 480000, 0.4f);
        const auto want = loudness(b, 48000);
        Rig r;
        r.process(b, block);
        const auto &m = r.p.meter;
        check(near(m.integrated, want.integrated, 0.1) && near(m.maxShort, want.shortTermMax, 0.1) &&
                  near(m.maxMomentary, want.momentaryMax, 0.1),
              "music agrees with the reference: " + n1(m.integrated) + " / " + n1(m.maxShort) + " / " +
                  n1(m.maxMomentary) + ", wanted " + n1(want.integrated) + " / " + n1(want.shortTermMax) + " / " +
                  n1(want.momentaryMax));
    }
}

static void peakChecks() {
    kit::section("Peak");
    // A quarter-rate tone sampled either side of its crest: samples say -3 dB, the real peak is 0.
    auto b = make(48000, 1, 2, [](double t, int) { return (float)std::sin(tau * 12000 * t + pi / 4); });
    // Faded in, because a tone that starts suddenly really does overshoot
    b.applyGainRamp(0, 24000, 0, 1);
    Rig r;
    r.run(b);
    check(near(peakDb(b), -3.01, 0.05) && near(r.p.meter.peak, 0, 0.1),
          "sees between samples: " + n1(r.p.meter.peak) + " (samples " + n1(peakDb(b)) + ")");
    auto m = music(48000, 4, 0.8f);
    Rig q;
    q.run(m);
    check(near(q.p.meter.peak, truePeakDb(m), 0.15), "music: " + n1(q.p.meter.peak) + ", wanted " + n1(truePeakDb(m)));
    auto loud = tone(997, 1, 2);
    Rig o;
    o.run(loud);
    check(near(o.p.meter.peak, 6.02, 0.2), "reads above 0: " + n1(o.p.meter.peak));
}

static void plugin() {
    kit::section("Plugin");
    const auto in = music(48000, 4, 0.5f);
    Rig r;
    check(difference(in, r.process(in, 0)) == 0 && r.p.getLatencySamples() == 0, "sound is untouched, no delay");
    const float was = r.p.meter.integrated;
    r.p.reset();
    r.prepare();
    check(was > -70 && juce::exactlyEqual(was, r.p.meter.integrated.load()), "stopping and starting keeps the reading");
    r.process(silence(5));
    // The few blocks holding both music and silence still count, so it may shift slightly
    const float after = r.p.meter.integrated;
    r.process(silence(20));
    check(near(was, after, 0.3) && juce::exactlyEqual(after, r.p.meter.integrated.load()) && r.p.meter.momentary <= -70,
          "silence does not pull it down: " + n1(was) + ", then " + n1(after));
    r.p.meter.restart();
    check(r.p.meter.integrated <= -70 && r.p.meter.peak <= -70, "Restart clears at once, with nothing playing");
    r.process(tone(1000, 5, 0.1f));
    check(near(r.p.meter.integrated, -20, 0.1) && near(r.p.meter.peak, -20, 0.1),
          "and nothing from before is left: " + n1(r.p.meter.integrated) + ", peak " + n1(r.p.meter.peak));

    Rig mono(48000, 4096, false);
    check(kit::layout(mono.p, juce::AudioChannelSet::mono()), "mono is accepted");
    mono.prepare();
    mono.process(tone(1000, 5, 0.1f, 48000, 1));
    check(near(mono.p.meter.integrated, -23, 0.1), "mono counts once: " + n1(mono.p.meter.integrated));

    auto bad = tone(1000, 1, 0.1f);
    bad.setSample(0, 100, std::numeric_limits<float>::quiet_NaN());
    bad.setSample(1, 200, std::numeric_limits<float>::infinity());
    Rig b;
    b.run(bad);
    check(near(b.p.meter.momentary, -20, 0.2), "broken samples do not break it: " + n1(b.p.meter.momentary));
}

static void play(TelemetryEditor &ed, Rig &r, Buf &b) {
    const int frame = (int)(r.rate / 30);
    for (int i = 0; i + frame <= b.getNumSamples(); i += frame) {
        r.run(b, i, frame, 512);
        ed.tick();
    }
}
static void window() {
    kit::section("Window");
    Rig r;
    std::unique_ptr<juce::AudioProcessorEditor> own(r.p.createEditor());
    auto &ed = dynamic_cast<TelemetryEditor &>(*own);
    const juce::Rectangle<int> dial(40, 70, 324, 300), bars(50, 478, 324, 34);
    auto red = [&] { return countPixels(snapshot(ed, 1), dial, like(col::bass)); };
    auto lit = [&] { return countPixels(snapshot(ed, 1), bars, like(col::ion)); };
    check(red() == 0 && lit() == 0, "empty before any sound");
    auto bass = tone(60, 14, 0.7f);
    play(ed, r, bass);
    const int reds = red(), lights = lit();
    check(reds > 1000 && lights > 1000,
          "bass fills the ring red (" + juce::String(reds) + "), bars light up (" + juce::String(lights) + ")");
    ed.restart.onClick();
    check(r.p.meter.integrated <= -70, "Restart button works");
    ed.setSize(808, 1168);
    ms([&] { snapshot(ed, 1); });
    const double t = ms([&] { snapshot(ed, 1); });
    check(t < 20, "repaint at double size: " + n1(t) + " ms");
}

static void cpu() {
    kit::section("CPU");
    for (double rate : {48000.0, 96000.0}) {
        Rig r(rate);
        auto x = music(rate, 10, 0.5f);
        const double c = cpuPercent(10, [&] { r.run(x, 128); });
        check(c < 5, juce::String(rate / 1000, 0) + "k: " + n1(c) + " % of one core");
    }
}

int main(int argc, char **argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::String what = argc > 1 ? argv[1] : "all";
    if (what == "snapshot") { // snapshot <folder> [sound file]: the window with music playing
        const juce::File dir(argc > 2 ? juce::String(argv[2]) : juce::String(KIT_PLUGIN_DIR) + "/Previews");
        double rate = 48000;
        auto song = argc > 3 ? readAudio(juce::File::getCurrentWorkingDirectory().getChildFile(argv[3]), rate)
                             : music(rate, 15.1, 0.5f);
        if (song.getNumSamples() == 0 || song.getNumChannels() != 2) {
            std::cerr << "Cannot read that as a stereo file\n";
            return 1;
        }
        Rig r(rate);
        std::unique_ptr<juce::AudioProcessorEditor> ed(r.p.createEditor());
        play(dynamic_cast<TelemetryEditor &>(*ed), r, song);
        std::cout << savePng(snapshot(*ed), dir.getChildFile("Telemetry.png")).getFullPathName() << "\n";
        return 0;
    }
    for (auto [n, f] : {std::pair{"loudness", loudnessChecks},
                        {"peak", peakChecks},
                        {"plugin", plugin},
                        {"window", window},
                        {"cpu", cpu}})
        if (what == "all" || what == n)
            f();
    return summary();
}
