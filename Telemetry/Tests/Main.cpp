#include "Listening.h"
using Rig = Host<TelemetryProcessor>;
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
    // The meter skips work where no new peak is possible. That must never miss one.
    dsp::TruePeak every, skipping;
    double most = 0, found = 0;
    bool same = true;
    auto rising = noise(3, 0.5f);
    rising.applyGainRamp(0, rising.getNumSamples(), 0.1f, 1);
    for (int i = 0; i < rising.getNumSamples(); ++i) {
        most = std::max(most, every.tick(rising.getSample(0, i)));
        found = std::max(found, skipping.tick(rising.getSample(0, i), found));
        same &= most == found;
    }
    check(same && most > 0.3, "skipping what cannot be a new peak gives the same reading");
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

// Louder or quieter than before, so the reading shows whether the old sound still counts.
static void songStart() {
    kit::section("Song start");
    const auto loud = tone(1000, 5, 0.1f), quiet = tone(1000, 5, 0.05f);
    // Plays the loud tone from the top, stops with the host still sending silence, then plays the quiet one from a
    // beat.
    auto again = [&](double beat, bool sendsWhileStopped = true) {
        Rig r;
        r.process(loud);
        r.head.playing = false;
        if (sendsWhileStopped)
            r.process(silence(1));
        else
            r.prepare();
        r.head.ppq = beat;
        r.head.playing = true;
        r.process(quiet);
        return std::pair{r.p.meter.integrated.load(), r.p.meter.peak.load()};
    };
    const auto fresh = [](auto m) { return near(m.first, -26, 0.1) && near(m.second, -26, 0.1); };
    const auto kept = [](auto m) { return m.first > -23.5f && near(m.second, -20, 0.1); };
    const auto say = [](auto m) { return n1(m.first) + ", peak " + n1(m.second); };
    for (double beat : {0.0, 0.02, -4.0}) {
        const auto m = again(beat);
        check(fresh(m), "playing from beat " + juce::String(beat, 2) + " starts over: " + say(m));
    }
    const auto unsent = again(0, false);
    check(fresh(unsent), "also when the host sends nothing while stopped: " + say(unsent));
    for (double beat : {1.0, 10.0}) {
        const auto m = again(beat);
        check(kept(m), "resuming at beat " + juce::String(beat, 0) + " keeps the reading: " + say(m));
    }

    Rig loop;
    loop.process(loud);
    loop.head.ppq = 0;
    loop.process(quiet);
    const std::pair looped{loop.p.meter.integrated.load(), loop.p.meter.peak.load()};
    check(kept(looped), "looping back to the top keeps the reading: " + say(looped));

    Rig stopped;
    stopped.process(loud);
    const float was = stopped.p.meter.integrated;
    stopped.head.playing = false;
    stopped.process(silence(1));
    stopped.head.ppq = 0;
    stopped.process(silence(1));
    check(near(stopped.p.meter.integrated, was, 0.3), "going back to the top without playing keeps the reading");

    Rig bare;
    bare.p.setPlayHead(nullptr);
    bare.process(loud);
    check(near(bare.p.meter.integrated, -20, 0.1), "works in a host with no transport");
}

static void play(TelemetryEditor &ed, Host<TelemetryProcessor> &r, Buf &b) {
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
    const juce::Rectangle<int> dial(40, 58, 324, 300), bars(38, 480, 348, 26);
    auto wave = [&] { return countPixels(snapshot(ed, 1), dial, like(col::ion)); };
    auto lit = [&] { return countPixels(snapshot(ed, 1), bars, like(col::ion)); };
    check(wave() == 0 && lit() == 0, "empty before any sound");
    auto sound = tone(60, 14, 0.7f);
    play(ed, r, sound);
    const int waves = wave(), lights = lit();
    check(waves > 1000 && lights > 400,
          "sound fills the ring (" + juce::String(waves) + "), bars light up (" + juce::String(lights) + ")");
    const juce::Rectangle<int> ring(70, 76, 264, 264), number(112, 380, 180, 50);
    auto noteBars = [&](TelemetryEditor &e) { return countPixels(snapshot(e, 1), ring, like(col::ion)); };
    auto tempo = [&](TelemetryEditor &e) { return countPixels(snapshot(e, 1), number, like(col::text)); };
    ed.restart.onClick();
    check(r.p.meter.integrated <= -70, "Restart button works");
    {
        Listener l;
        std::unique_ptr<juce::AudioProcessorEditor> other(l.p.createEditor());
        auto &e = dynamic_cast<TelemetryEditor &>(*other);
        e.tabs[1].onClick();
        check(!e.restart.isVisible() && e.tabs[1].getToggleState() && !e.tabs[0].getToggleState(),
              "the second tab opens, without Restart");
        check(noteBars(e) == 0 && tempo(e) == 0, "no key or tempo before any sound");
        l.process(chords(9, true, 16));
        const int lights2 = noteBars(e), digits = tempo(e);
        const auto after = snapshot(e, 1);
        const int left = countPixels(after, {18, 380, 110, 50}, like(col::ion)),
                  right = countPixels(after, {276, 380, 110, 50}, like(col::ion));
        check(left > 40 && right > 40,
              "hits show on both sides of it (" + juce::String(left) + ", " + juce::String(right) + ")");
        check(lights2 > 1000 && digits > 300,
              "notes light the ring (" + juce::String(lights2) + "), the tempo shows (" + juce::String(digits) + ")");
    }
    ed.show(1);
    own.reset();
    own.reset(r.p.createEditor());
    auto &again = dynamic_cast<TelemetryEditor &>(*own);
    check(again.tabs[1].getToggleState(), "the tab stays when the window is closed and opened");
    again.show(0);
    r.process(silence(15));
    for (int i = 0; i < 200; ++i)
        again.tick();
    check(repaints(again, 0.5) == 0, "it does not redraw during silence");
    r.process(tone(300, 0.2));
    check(repaints(again, 0.2) > 0, "it redraws when there is sound");
    again.setSize(808, 1040);
    ms([&] { snapshot(again, 1); });
    const double t = ms([&] { snapshot(again, 1); });
    check(t < 20, "repaint at double size: " + n1(t) + " ms");
}

static void cpu() {
    kit::section("CPU");
    for (double rate : {48000.0, 96000.0}) {
        Listener r(rate);
        auto x = music(rate, 10, 0.5f);
        const double c = cpuPercent(10, [&] { r.run(x, 128); });
        check(c < 5, juce::String(rate / 1000, 0) + "k, listening included: " + n1(c) + " % of one core");
    }
}

int main(int argc, char **argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::String what = argc > 1 ? argv[1] : "all";
    const auto file = [&] { return juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]); };
    if (what == "measure")
        return measure(argc - 2, argv + 2);
    if (what == "score" && argc > 2)
        return score(file(), Share::parse(argc > 3 ? argv[3] : "0/1"));
    if (what == "follow" && argc > 2)
        return follow(file(), Share::parse(argc > 3 ? argv[3] : "0/1"), argc > 4 ? std::max(1, atoi(argv[4])) : 30);
    if (what == "snapshot") { // snapshot <folder> [sound file]: the window with music playing
        const juce::File dir(argc > 2 ? juce::String(argv[2]) : juce::String(KIT_PLUGIN_DIR) + "/Previews");
        double rate = 48000;
        auto song = argc > 3 ? readAudio(juce::File::getCurrentWorkingDirectory().getChildFile(argv[3]), rate)
                             : music(rate, 15.1, 0.5f);
        if (song.getNumSamples() == 0 || song.getNumChannels() != 2) {
            std::cerr << "Cannot read that as a stereo file\n";
            return 1;
        }
        Listener r(rate);
        std::unique_ptr<juce::AudioProcessorEditor> ed(r.p.createEditor());
        play(dynamic_cast<TelemetryEditor &>(*ed), r, song);
        for (int tab : {0, 1}) {
            if (tab == 1 && argc <= 3) { // the made-up music is nearly all one note, so the ring needs real chords
                r.process(silence(5));
                r.process(chords(6, true, 20));
            }
            dynamic_cast<TelemetryEditor &>(*ed).show(tab);
            const auto name = tab ? "Telemetry key.png" : "Telemetry.png";
            std::cout << savePng(snapshot(*ed), dir.getChildFile(name)).getFullPathName() << "\n";
        }
        return 0;
    }
    for (auto [n, f] : {std::pair{"loudness", &loudnessChecks},
                        {"peak", peakChecks},
                        {"plugin", plugin},
                        {"start", songStart},
                        {"tempo", tempoChecks},
                        {"hits", hitChecks},
                        {"key", keyChecks},
                        {"follow", followChecks},
                        {"listening", listeningChecks},
                        {"window", window},
                        {"cpu", cpu}})
        if (what == "all" || what == n)
            f();
    return summary();
}
