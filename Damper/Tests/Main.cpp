#include "Kit.h"
#include "KitHooks.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "Saved.h"
using namespace kit;

constexpr double fs = 48000;
using Rig = Host<DamperProcessor>;
static juce::String n1(double v) { return juce::String(v, 1); }
static void flat(Rig &r) {
    for (int i = 0; i < 8; ++i)
        r.set(DamperProcessor::bandId(i, "on"), 0);
}
static Buf mixOf(const Buf &a, const Buf &b) {
    Buf o(a);
    for (int c = 0; c < 2; ++c)
        o.addFrom(c, 0, b, c, 0, o.getNumSamples());
    return o;
}
// Pink-ish noise with a ringing tone on top: the job Damper exists for.
static Buf pink(double sec, float amp, double rate = fs, int seed = 1) {
    auto b = noise(sec, amp, rate, seed);
    for (int c = 0; c < 2; ++c) {
        double p[3]{};
        for (int i = 0; i < b.getNumSamples(); ++i) {
            const double w = b.getSample(c, i);
            p[0] = 0.99765 * p[0] + w * 0.099;
            p[1] = 0.963 * p[1] + w * 0.2965;
            p[2] = 0.57 * p[2] + w * 1.0527;
            b.setSample(c, i, (float)((p[0] + p[1] + p[2] + w * 0.1848) * 0.3));
        }
    }
    return b;
}
// Change in level of a band, out vs in, skipping the start.
static double change(const Buf &in, const Buf &out, double lo, double hi, double rate = fs) {
    auto tail = [rate](const Buf &b) {
        const int a = (int)rate;
        Buf t(2, b.getNumSamples() - a);
        for (int c = 0; c < 2; ++c)
            t.copyFrom(c, 0, b, c, a, t.getNumSamples());
        return spectrum(t);
    };
    return bandDb(tail(out), rate, lo, hi) - bandDb(tail(in), rate, lo, hi);
}
static bool finite(const Buf &b) {
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (!std::isfinite(b.getSample(c, i)))
                return false;
    return true;
}

static void engineChecks() {
    kit::section("Engine");
    { // Macs use Apple's filter and everything else uses ours, so they have to agree.
        juce::Random random(1);
        std::vector<float> x(3000), h(1024), a(300), b(300);
        for (auto *v : {&x, &h})
            for (auto &s : *v)
                s = random.nextFloat() * 2 - 1;
        float worst = 0;
        for (int n : {1, 15, 16, 47, 256, 300}) {
            dsp::fir(x.data() + 1500, h.data(), 1024, a.data(), n);
            dsp::firPlain(x.data() + 1500, h.data(), 1024, b.data(), n);
            for (size_t i = 0; i < (size_t)n; ++i) {
                double exact = 0;
                for (size_t k = 0; k < h.size(); ++k)
                    exact += (double)h[k] * x[1500 + i - k];
                worst = std::max({worst, (float)std::abs(a[i] - exact), (float)std::abs(b[i] - exact)});
            }
        }
        check(worst < 1e-3f, "both filters match the exact answer: off by " + juce::String(worst, 6));
    }
    const auto in = music(fs, 4, 0.5f);
    for (double rate : {44100.0, 48000.0, 96000.0, 192000.0})
        for (int live : {0, 1}) {
            Rig r(rate);
            r.set("live", (float)live);
            r.set("depth", 0);
            const auto x = music(rate, 2, 0.5f);
            const auto y = r.process(x, 0);
            const int lat = r.p.getLatencySamples();
            const double e = errDb(x, y, lat, (int)(rate * 0.1));
            check(e < -100, juce::String(rate / 1000, 1) + "k " + (live ? "no latency" : "normal") +
                                ": Depth 0 returns the input, " + juce::String(lat) + " samples late (" + n1(e) +
                                " dB)");
        }
    for (int live : {0, 1}) {
        const juce::String m = live ? "No latency: " : "Normal: ";
        auto go = [&](std::initializer_list<std::pair<const char *, float>> v, const Buf &x, int block = 512) {
            Rig r(fs);
            r.set("live", (float)live);
            r.set("depth", 80);
            for (auto [id, a] : v)
                r.set(id, a);
            return r.process(x, block);
        };
        const auto a = go({}, in), b = go({}, in, 0), c = go({}, in, 1);
        check(difference(a, b) < 1e-5 && difference(a, c) < 1e-5, m + "block size does not matter");
        const int lat = live ? 0 : 2048;
        const auto d = go({{"delta", 1}}, in);
        Buf sum(a);
        for (int ch = 0; ch < 2; ++ch)
            sum.addFrom(ch, 0, d, ch, 0, d.getNumSamples());
        check(errDb(in, sum, lat, 9600) < -90, m + "output plus Hear cuts is the input");
        check(rmsDb(d, 9600) > -70, m + "Hear cuts is not silent");
        check(errDb(in, go({{"bypass", 1}}, in), lat, 9600) < -100, m + "bypass is the input, in time");
        check(errDb(in, go({{"mix", 0}}, in), lat, 9600) < -100, m + "Mix 0 is the input");
        const auto msOut = go({{"ms", 1}, {"depth", 0}}, in);
        check(errDb(in, msOut, lat, 9600) < -100, m + "Mid/Side with no cuts is the input");
        auto bad = in;
        bad.setSample(0, 20000, std::numeric_limits<float>::quiet_NaN());
        bad.setSample(1, 21000, std::numeric_limits<float>::infinity());
        check(finite(go({}, bad)), m + "recovers from bad samples");
        check(go({{"depth", 100}, {"mode", 1}}, silence(1)).getMagnitude(0, 48000) < 1e-9, m + "silence stays silent");
    }
    // Nothing is worked out during silence. What comes after it must sound as it does on a fresh start.
    for (int live : {0, 1}) {
        const auto burst = make(fs, 0.512, 2, [](double t, int c) { return 0.4f * hits(t, 0.2, c ? 900 : 700); });
        Buf twice(2, 5 * 24576);
        twice.clear();
        for (int c = 0; c < 2; ++c)
            for (int at : {0, 3 * 24576})
                twice.copyFrom(c, at, burst, c, 0, 24576);
        Rig r(fs);
        r.set("live", (float)live);
        r.set("depth", 90);
        const auto out = r.process(twice);
        float apart = 0;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 2 * 24576; ++i)
                apart = std::max(apart, std::abs(out.getSample(c, i) - out.getSample(c, i + 3 * 24576)));
        const juce::String m = live ? "No latency: " : "Normal: ";
        check(apart < 1e-6f, m + "sound after a silence is treated like the first (" + juce::String(apart, 9) + ")");
        check(out.getMagnitude(2 * 24576, 24576) == 0, m + "a long silence is exactly silent");
    }
    {
        double e = 0, l = 0;
        for (double x = -80; x < 80; x += 0.0137)
            e = std::max(e, std::abs(dsp::fastExp((float)x) / std::exp((double)(float)x) - 1));
        for (double x = 1e-13; x < 1e13; x *= 1.00137)
            l = std::max(l, std::abs(dsp::fastLog((float)x) - std::log((double)(float)x)));
        check(e < 3e-7 && l < 3e-6, "fast exp and log agree with the exact ones (" + juce::String(e * 1e7, 1) +
                                        "e-7, " + juce::String(l * 1e7, 1) + "e-7)");
    }
    // The first beat of a song must not be faded in, at the start or after the host resets.
    for (int live : {0, 1}) {
        Rig r(fs);
        r.set("live", (float)live);
        r.set("depth", 0);
        const auto hit = make(fs, 0.5, 2, [](double t, int) { return 0.5f * (float)std::cos(tau * 1000 * t); });
        const auto fresh = r.process(hit);
        r.p.reset();
        const auto again = r.process(hit);
        const int lat = r.p.getLatencySamples();
        check(errDb(hit, fresh, lat, 0) < -100 && errDb(hit, again, lat, 0) < -100,
              juce::String(live ? "No latency" : "Normal") +
                  ": the first samples play at full level, also after a reset");
    }
    // Mid/Side switches in place: nothing drops out, whatever is being cut.
    {
        Rig still(fs), moved(fs);
        for (auto *q : {&still, &moved})
            q->set("depth", 0);
        auto p = in, q = in;
        still.run(p, 512);
        for (int i = 0; i + 4800 <= q.getNumSamples(); i += 4800) {
            moved.set("ms", (float)((i / 4800) % 2));
            moved.run(q, i, 4800, 480);
        }
        check(difference(p, q) < 1e-5, "Normal: switching Mid/Side leaves no gap");
        Rig cutting(fs);
        flat(cutting);
        cutting.set("depth", 100);
        cutting.set("link", 0);
        auto t = make(fs, 2, 2, [](double s, int c) { return c == 0 ? 0.4f * (float)std::sin(tau * 300 * s) : 0.f; });
        for (int i = 0; i < 96000; i += 4800) {
            cutting.set("ms", (float)((i / 4800) % 2));
            cutting.run(t, i, 4800, 480);
        }
        check(biggestStep(t, 9600) < 0.03, "Normal: switching Mid/Side while cutting does not click (" +
                                               juce::String(biggestStep(t, 9600), 3) + ")");
    }
    Rig r(fs);
    auto x = tone(300, 3, 0.4f);
    r.run(x, 0, 48000, 512);
    r.set("live", 1);
    r.run(x, 48000, 48000, 512);
    r.set("ms", 1);
    r.run(x, 96000, 48000, 512);
    check(biggestStep(x, 9600) < 0.06,
          "switching No latency and Mid/Side does not click (" + juce::String(biggestStep(x, 9600), 3) + ")");
    Rig q(fs);
    flat(q);
    auto z = tone(300, 2, 0.4f);
    for (int i = 0; i < 96000; i += 480) {
        q.set("depth", (float)((i / 480) % 100));
        q.set("mix", (float)((i / 240) % 100));
        q.run(z, i, 480, 480);
    }
    check(biggestStep(z, 9600) < 0.03,
          "moving Depth and Mix does not click (" + juce::String(biggestStep(z, 9600), 3) + ")");
}

static void sound() {
    kit::section("Sound");
    const auto bed = pink(5, 0.08f), ring = tone(3000, 5, 0.12f), in = mixOf(bed, ring);
    for (int live : {0, 1}) {
        const juce::String m = live ? "No latency: " : "Normal: ";
        auto go = [&](std::initializer_list<std::pair<const char *, float>> v, const Buf &x) {
            Rig r(fs);
            r.set("live", (float)live);
            flat(r);
            for (auto [id, a] : v)
                r.set(id, a);
            return r.process(x);
        };
        auto cutAt = [&](std::initializer_list<std::pair<const char *, float>> v, float gain = 1) {
            auto x = in;
            x.applyGain(gain);
            return change(x, go(v, x), 2950, 3050);
        };
        const auto out = go({}, in);
        const double at = change(in, out, 2950, 3050), lo = change(in, out, 300, 1200),
                     hi = change(in, out, 7000, 14000);
        check(at < -5, m + "a ringing tone is cut " + n1(at) + " dB");
        check(lo > -1.2 && hi > -1.2, m + "the rest is left alone (" + n1(lo) + ", " + n1(hi) + " dB)");
        const double plain = change(bed, go({}, bed), 100, 15000);
        check(plain > -1, m + "smooth noise is left alone (" + n1(plain) + " dB)");
        double last = 1;
        bool falls = true;
        juce::String list;
        for (float d : {0.f, 25.f, 50.f, 75.f, 100.f}) {
            const double c = cutAt({{"depth", d}});
            falls &= c < last;
            last = c;
            list << n1(c) << " ";
        }
        check(falls, m + "more Depth cuts more: " + list);
        const double s1 = cutAt({}), s2 = cutAt({}, 0.1f), h1 = cutAt({{"mode", 1}}), h2 = cutAt({{"mode", 1}}, 0.1f);
        check(std::abs(s1 - s2) < 0.7,
              m + "Soft does not care about level (" + n1(s1) + ", 20 dB quieter " + n1(s2) + ")");
        check(h2 - h1 > 4, m + "Hard does (" + n1(h1) + ", 20 dB quieter " + n1(h2) + ")");
        const double c6 = cutAt({{"depth", 100}, {"maxcut", 6}});
        check(c6 > -6.1 && c6 < -4.5, m + "Max cut 6 dB holds (" + n1(c6) + ")");
        const double up = cutAt({{"b2on", 1}, {"b2db", 6}}), dn = cutAt({{"b2on", 1}, {"b2db", -24}}),
                     away = cutAt({{"b1on", 1}, {"b1hz", 9000}});
        check(up < at - 1 && dn > -1 && away > -0.5, m + "a band up cuts more (" + n1(up) + "), down less (" + n1(dn) +
                                                         "), Low cut above it none (" + n1(away) + ")");
        // Two "Only here" bands work in both places, and nowhere else
        const double
            both = cutAt(
                {{"depth", 80}, {"b1on", 1}, {"b1type", 5}, {"b1hz", 3000}, {"b2on", 1}, {"b2type", 5}, {"b2hz", 300}}),
            neither = cutAt(
                {{"depth", 80}, {"b1on", 1}, {"b1type", 5}, {"b1hz", 9000}, {"b2on", 1}, {"b2type", 5}, {"b2hz", 300}});
        check(both < -5 && neither > -0.5,
              m + "two Only here bands open two regions (" + n1(both) + ", outside them " + n1(neither) + ")");
        // Detail: how much of the neighbourhood goes with the tone
        const double wide = change(in, go({{"detail", 5}, {"depth", 90}}, in), 3300, 3500),
                     narrow = change(in, go({{"detail", 95}, {"depth", 90}}, in), 3300, 3500);
        check(narrow > wide + 2, m + "high Detail spares the neighbours (" + n1(narrow) + " vs " + n1(wide) + ")");
        // Sidechain: a tone only the key input has
        Rig k(fs, 4096, false);
        layout(k.p, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
        k.prepare();
        flat(k);
        k.set("live", (float)live);
        k.set("external", 1);
        k.set("depth", 80);
        Buf four(4, bed.getNumSamples());
        for (int c = 0; c < 4; ++c)
            four.copyFrom(c, 0, c < 2 ? bed : ring, c % 2, 0, bed.getNumSamples());
        k.run(four);
        Buf main(2, bed.getNumSamples());
        for (int c = 0; c < 2; ++c)
            main.copyFrom(c, 0, four, c, 0, main.getNumSamples());
        const double ducked = change(bed, main, 2950, 3050), other = change(bed, main, 300, 1200);
        check(ducked < -6 && other > -1,
              m + "Sidechain cuts where the key is (" + n1(ducked) + ", elsewhere " + n1(other) + ")");
        // Link: a tone only on the left
        auto left = bed;
        left.addFrom(0, 0, ring, 0, 0, ring.getNumSamples());
        auto rightCut = [&](float l) {
            auto y = go({{"link", l}, {"depth", 80}}, left);
            auto a = left;
            a.copyFrom(0, 0, a, 1, 0, a.getNumSamples());
            y.copyFrom(0, 0, y, 1, 0, y.getNumSamples());
            return change(a, y, 2950, 3050);
        };
        const double linked = rightCut(100), apart = rightCut(0);
        check(linked < -5 && apart > -2,
              m + "Link 100 cuts both sides (" + n1(linked) + "), 0 only the one (" + n1(apart) + ")");
    }
    // Attack: with a slow one the start of a burst gets through
    auto burst = make(fs, 2, 2, [](double t, int) { return t > 1 ? (float)(0.2 * std::sin(tau * 3000 * t)) : 0.f; });
    for (int live : {0, 1}) {
        auto run = [&](float a) {
            Rig r(fs);
            flat(r);
            r.set("live", (float)live);
            r.set("depth", 90);
            r.set("attack", a);
            return r.process(burst);
        };
        const int at = 48000 + (live ? 0 : 2048) + 1900;
        const double quick = rmsDb(run(0.5f), at, 960), slow = rmsDb(run(200), at, 960);
        check(slow > quick + 3, juce::String(live ? "No latency" : "Normal") +
                                    ": slow Attack lets the start through (" + n1(slow) + " vs " + n1(quick) + " dB)");
    }
    // The same cut at every sample rate
    juce::String list;
    double least = 0, most = -100;
    for (double rate : {44100.0, 48000.0, 96000.0, 192000.0}) {
        const auto x = mixOf(pink(4, 0.08f * (float)std::sqrt(rate / fs), rate), tone(3000, 4, 0.12f, rate));
        Rig r(rate);
        const double c = change(x, r.process(x), 2950, 3050, rate);
        least = std::min(least, c);
        most = std::max(most, c);
        list << n1(c) << " ";
    }
    check(most - least < 2, "about the same cut at 44.1, 48, 96 and 192 kHz: " + list);
}

static void matchChecks() {
    kit::section("Match volume");
    const auto in = mixOf(music(fs, 9, 0.3f), tone(3000, 9, 0.1f));
    // The whole route: press, listen, set Wet trim. How much louder than Bypass is it before and after?
    auto matched = [&](std::initializer_list<std::pair<const char *, float>> v, const juce::String &what) {
        Rig r(fs);
        for (auto [id, a] : v)
            r.set(id, a);
        const double plain = loudness(in, fs).integrated, before = loudness(r.process(in), fs).integrated - plain;
        r.p.match().start();
        r.process(in);
        const bool done = r.p.match().done();
        const float db = juce::Decibels::gainToDecibels(r.p.match().gain(r.p.value("mix") * 0.01f));
        r.set("trim", db);
        const double after = loudness(r.process(in), fs).integrated - plain;
        check(done && before < -0.5 && std::abs(after) < 0.2,
              what + ": " + juce::String(before, 2) + " dB becomes " + juce::String(after, 2) + " with trim " + n1(db));
    };
    matched({{"depth", 80}}, "normal");
    matched({{"depth", 80}, {"live", 1}}, "No latency");
    matched({{"depth", 80}, {"ms", 1}, {"link", 0}}, "Mid/Side");
    matched({{"depth", 100}, {"mode", 1}, {"mix", 50}}, "Mix 50 %");
    matched({{"depth", 80}, {"trim", 9}, {"b2db", 12}, {"mode", 1}, {"trim", -6}}, "whatever the trim was");
    for (const char *way : {"bypass", "delta"}) {
        Rig a(fs), b(fs);
        for (auto *r : {&a, &b}) {
            r->set("depth", 80);
            r->p.match().start();
        }
        b.set(way, 1);
        a.process(in);
        b.process(in);
        check(a.p.match().done() && b.p.match().done() &&
                  std::abs(a.p.match().gain(1) / b.p.match().gain(1) - 1) < 1e-4f,
              juce::String("the same answer with ") + way + " on");
    }
    {
        Rig a(fs), b(fs);
        b.p.match().start();
        check(difference(a.process(in), b.process(in)) == 0, "listening does not touch the sound");
    }
    {
        Rig r(fs);
        r.p.match().start();
        r.process(silence(6));
        check(r.p.match().active() && r.p.match().progress() == 0, "silence does not count");
        r.process(in);
        check(r.p.match().done(), "it carries on once something plays");
    }
    {
        Rig r(fs, 4096, false);
        layout(r.p, juce::AudioChannelSet::mono());
        r.prepare();
        r.set("depth", 0);
        r.p.match().start();
        auto x = tone(1000, 5, 0.3f, fs, 1);
        r.run(x);
        check(r.p.match().done() && std::abs(r.p.match().gain(1) - 1) < 1e-3f, "mono, nothing cut: no change");
    }
}

static void bandChecks() {
    kit::section("Bands");
    damper::Bands one{}, two{};
    one[0] = {true, damper::OnlyHere, 3000, 0, 1, -1};
    check(std::abs(damper::sensitivityDb(one, 300, 0) - damper::bandDb(one[0], 300)) < 0.01 &&
              damper::sensitivityDb(one, 300, 1) == 0,
          "Only here with Focus left limits the left and leaves the right alone");
    two = one;
    two[1] = {true, damper::OnlyHere, 300, 0, 1, 1};
    check(damper::sensitivityDb(two, 300, 0) < -40 && damper::sensitivityDb(two, 300, 1) > -1 &&
              damper::sensitivityDb(two, 3000, 1) < -40 && damper::sensitivityDb(two, 3000, 0) > -1,
          "one focused left and one right each limit their own side");
    float most = 0, last = 0;
    for (int i = 0; i <= 2000; ++i) { // turning Focus never makes it jump
        two[1].focus = (float)i / 1000 - 1;
        const float now = std::pow(10.f, damper::sensitivityDb(two, 300, 0) / 20);
        most = i > 0 ? std::max(most, std::abs(now - last)) : 0;
        last = now;
    }
    check(most < 0.01f, "turning Focus moves it gradually");
}

static void plugin() {
    kit::section("Plugin");
    Rig r(fs);
    r.set("depth", 71);
    r.set("b4on", 1);
    r.set("b4hz", 1234);
    r.set("live", 1);
    juce::MemoryBlock mb;
    r.p.getStateInformation(mb);
    Rig q(fs);
    q.p.setStateInformation(mb.getData(), (int)mb.getSize());
    check(std::abs(q.p.value("depth") - 71) < 0.1 && std::abs(q.p.value("b4hz") - 1234) < 1 && q.p.bands()[3].on,
          "state comes back");
    check(q.p.getLatencySamples() == 0, "latency follows the state");
    q.p.setStateInformation("junk", 4);
    check(std::abs(q.p.value("depth") - 71) < 0.1, "junk state is ignored");
    Rig m(fs, 4096, false);
    check(layout(m.p, juce::AudioChannelSet::mono()), "mono is allowed");
    m.prepare();
    auto x = tone(1000, 1, 0.3f, fs, 1);
    m.run(x);
    check(finite(x) && x.getMagnitude(24000, 20000) > 0.01f, "mono works");
    Rig u(fs);
    u.p.checkpoint();
    u.set("depth", 90);
    check(u.p.edited(), "an edit is noticed");
    u.p.undo();
    check(std::abs(u.p.value("depth") - 50) < 0.1 && !u.p.edited(), "undo");
    u.p.redo();
    check(std::abs(u.p.value("depth") - 90) < 0.1, "redo");
    Rig k(fs, 4096, false);
    layout(k.p, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
    k.prepare();
    Buf four(4, 48000);
    four.clear();
    for (int c = 0; c < 2; ++c)
        four.copyFrom(c, 0, tone(1000, 1, 0.3f), c, 0, 48000);
    k.run(four, 512);
    const float waited = k.p.sidechainQuietFor;
    four.clear();
    k.run(four, 512);
    check(waited > 0.9f && k.p.sidechainQuietFor == 0, "notices a silent sidechain, but only while the track plays");
    const auto f = juce::File(KIT_PLUGIN_DIR).getChildFile("build/tmp/test.damper");
    check(u.p.savePreset(f), "saves a preset");
    Rig v(fs);
    check(v.p.loadPreset(f) && std::abs(v.p.value("depth") - 90) < 0.1 && !v.p.edited(), "loads it back");

    // Sidechain and No latency belong to the song, so presets only borrow them.
    auto both = [](Rig &x, float external, float live) {
        return x.p.value("external") == external && x.p.value("live") == live;
    };
    auto use = [](Rig &x, const char *name) { x.p.loadFactoryPreset(name); };
    Rig s(fs);
    s.set("external", 1);
    s.set("live", 1);
    bool ok = true;
    for (auto &pr : factoryPresets()) {
        s.p.loadPreset(pr);
        ok &= both(s, 1, 1) && !s.p.edited();
    }
    check(ok && s.p.loadPreset(f) && both(s, 1, 1), "no preset switches off your sidechain or No latency");
    Rig t(fs);
    use(t, "Sidechain unmask");
    ok = both(t, 1, 0);
    use(t, "Boom");
    ok &= both(t, 0, 1);
    juce::MemoryBlock state;
    t.p.getStateInformation(state);
    Rig w(fs);
    w.p.setStateInformation(state.getData(), (int)state.getSize());
    use(w, "Mud");
    check(ok && both(w, 0, 0), "one that needs them switches them on, and the next one off again");
    w.p.set("external", 1);
    use(w, "Sidechain unmask");
    use(w, "Mud");
    ok = both(w, 1, 0);
    w.p.undo();
    w.p.undo();
    ok &= both(w, 1, 0) && w.p.presetName() == "Mud";
    w.p.undo();
    check(ok && both(w, 0, 0), "undo keeps track of whose they are");
    f.deleteFile();
}

static void presetChecks() {
    kit::section("Presets");
    const auto in = music(fs, 4, 0.4f);
    for (auto &pr : factoryPresets()) {
        Rig r(fs);
        r.p.loadPreset(pr);
        bool ids = true;
        for (auto &[id, v] : pr.values) {
            auto *q = r.p.state.getParameter(id);
            ids &= q != nullptr && std::abs(r.p.value(id) - v) < 0.02f * std::max(1.f, std::abs(v));
        }
        const auto out = r.process(in);
        const int lat = r.p.getLatencySamples();
        const double e = errDb(in, out, lat, 9600), lv = rmsDb(out, 9600) - rmsDb(in, 9600);
        check(ids && finite(out) && !r.p.edited() && lv < 0.3 && lv > -14,
              juce::String(pr.name) + ": level " + n1(lv) + " dB, difference " + n1(e) + " dB");
    }
}

static void window() {
    kit::section("Window");
    Rig r(fs);
    std::unique_ptr<juce::AudioProcessorEditor> own(r.p.createEditor());
    auto &ed = dynamic_cast<DamperEditor &>(*own);
    auto &g = ed.graphForTest();
    const auto a = g.nodeAt(1);
    auto nothing = silence(1);
    r.run(nothing, 512);
    // Long enough for the drawn peaks to fall back.
    for (int i = 0; i < 300; ++i)
        ed.tick();
    check(repaints(ed, 0.5) == 0, "it does not redraw while nothing changes");
    r.set("maxcut", 30);
    check(repaints(ed, 0.2) > 0, "it redraws when something does");
    r.set("maxcut", 18);
    drag(g, a, a + juce::Point<float>(60, -50));
    check(r.p.value("b2hz") > 3300 && r.p.value("b2db") > 3, "dragging a square moves the band");
    r.p.undo();
    check(std::abs(r.p.value("b2db")) < 0.1, "undo puts it back");
    click(g, a);
    check(r.p.canRedo() && !r.p.canUndo(), "only clicking a square is not a step, and keeps Redo");
    drag(g, a, a + juce::Point<float>(30, 0));
    check(r.p.canUndo() && !r.p.canRedo(), "moving it is one");
    r.p.undo();
    const juce::Point<float> spot(g.xOf(500), a.y + 60);
    g.mouseDoubleClick(mouse(g, spot, spot, 2));
    check(r.p.bands()[3].on && std::abs(r.p.value("b4hz") - 500) < 10 && g.selected() == 3, "double-click adds a band");
    const auto n = g.nodeAt(3);
    g.mouseDoubleClick(mouse(g, n, n, 2));
    check(!r.p.bands()[3].on && g.selected() >= 0, "double-click removes it");
    for (int i = 0; i < 8; ++i)
        g.remove(g.selected());
    ed.tick();
    check(g.selected() == -1, "all bands can go");
    r.p.loadPreset(factoryPresets()[0]);
    ed.tick();
    check(g.selected() >= 0, "a preset brings them back");
    auto x = mixOf(pink(2, 0.08f), tone(3000, 2, 0.12f));
    r.run(x);
    for (int i = 0; i < 10; ++i)
        ed.tick();
    const auto im = snapshot(ed, 1);
    auto accent = [](juce::Colour c) {
        return like(col::ion.withMultipliedBrightness(0.45f), 60)(c) || like(col::ion)(c);
    };
    const int cx = 20 + (int)g.xOf(3000);
    const int hot = countPixels(im, {cx - 10, g.getY() + 6, 20, 60}, accent),
              cold = countPixels(im, {20 + (int)g.xOf(700), g.getY() + 26, 20, 40}, accent);
    check(hot > 300 && cold < hot / 4,
          "the cut shows at 3 kHz (" + juce::String(hot) + " vs " + juce::String(cold) + ")");
    const int whites = countPixels(im, {20 + (int)g.xOf(1000), g.getY() + (int)a.y - 6, 60, 12}, like(col::text));
    check(whites > 50, "the sensitivity line shows (" + juce::String(whites) + ")");
    if (auto *mode = kit::find<ui::Choice>(ed)) {
        mode->buttons[1]->onClick();
        const bool hard =
            r.p.value("mode") > 0.5f && mode->buttons[1]->getToggleState() && !mode->buttons[0]->getToggleState();
        r.p.undo();
        check(hard && r.p.value("mode") < 0.5f && mode->value() == 0, "Soft / Hard switches, and undo takes it back");
    } else
        check(false, "Soft / Hard found");
    if (auto *bar = kit::find<ui::PresetBar>(ed)) {
        bar->next.onClick();
        ed.tick();
        check(bar->name.getButtonText() == factoryPresets()[1].name, "the arrow loads the next preset");
        const auto dir = juce::File(KIT_PLUGIN_DIR).getChildFile("build/tmp/presets");
        dir.deleteRecursively();
        bar->folder = dir;
        bool ok = r.p.savePreset(dir.getChildFile("Mine.damper"));
        r.p.loadPreset(factoryPresets().back());
        bar->next.onClick();
        ok &= r.p.presetName() == "Mine" && r.p.factoryIndex() == -1;
        bar->next.onClick();
        ok &= r.p.factoryIndex() == 0;
        bar->prev.onClick();
        check(ok && r.p.presetName() == "Mine", "the arrows go through your own presets too");
        dir.deleteRecursively();
    } else
        check(false, "preset bar found");
    auto press = [&](const juce::String &text) {
        for (auto *c : ed.getChildComponent(0)->getChildren())
            if (auto *b = dynamic_cast<juce::Button *>(c); b && b->getButtonText() == text)
                b->triggerClick();
        pump(0.05);
    };
    r.p.set("depth", 33);
    press("Mid/Side");
    const bool on = r.p.value("ms") > 0.5f;
    r.p.undo();
    check(on && r.p.value("ms") < 0.5f && std::abs(r.p.value("depth") - 33) < 0.1,
          "a switch is an undo step by itself");
    press("Bypass");
    r.p.undo();
    check(r.p.value("bypass") > 0.5f && std::abs(r.p.value("depth") - 33) > 1, "undo leaves Bypass alone");
    r.p.set("bypass", 0);
    const auto was = r.p.value("b2hz");
    {
        const auto both = r.p.step();
        r.p.set("b2hz", 5000);
        r.p.set("b2db", 9);
    }
    r.p.undo();
    check(std::abs(r.p.value("b2hz") - was) < 1 && r.p.value("b2db") < 8, "changes made together are one step");
    auto widthWorks = [&] {
        ed.tick();
        for (auto *c : ed.bodyForTest().getChildren())
            if (auto *s = dynamic_cast<juce::Slider *>(c); s && s->getTitle() == "Width")
                return s->isEnabled();
        return false;
    };
    g.select(1);
    r.p.set("b2on", 1);
    r.p.set("b2type", damper::Bell);
    const bool bell = widthWorks();
    r.p.set("b2type", damper::Tilt);
    check(bell && !widthWorks(), "Width is greyed out for Tilt, which has none");
    const juce::Rectangle<int> top{620, 8, 202, 38};
    auto notices = [&] {
        ed.tick();
        return countPixels(snapshot(ed, 1), top, [](juce::Colour c) { return c.getBrightness() > 0.4f; });
    };
    const int quiet = notices();
    r.p.set("external", 1);
    r.p.sidechainConnected = false;
    const int warned = notices();
    savePng(snapshot(ed), juce::File(KIT_PLUGIN_DIR).getChildFile("build/tmp/notice.png"));
    r.p.set("external", 0);
    check(quiet == 0 && warned > 50 && notices() == 0, "an unconnected sidechain is mentioned at the top, only then");
    auto *match = [&]() -> juce::TextButton * {
        for (auto *c : ed.bodyForTest().getChildren())
            if (auto *b = dynamic_cast<juce::TextButton *>(c); b && b->getButtonText() == "Match volume")
                return b;
        return nullptr;
    }();
    if (check(match != nullptr, "Match volume found")) {
        const auto loop = mixOf(music(fs, 2, 0.3f), tone(3000, 2, 0.1f));
        auto play = [&](int times) {
            for (int i = 0; i < times; ++i) {
                auto y = loop;
                r.run(y);
                ed.tick();
            }
        };
        r.p.loadPreset(factoryPresets()[0]);
        r.p.set("depth", 90);
        match->onClick();
        const auto first = match->getButtonText();
        play(1);
        check(first == "4 s" && match->getButtonText() == "3 s" && match->getToggleState(),
              "pressing it counts down (" + first + ", " + match->getButtonText() + ")");
        savePng(snapshot(ed), juce::File(KIT_PLUGIN_DIR).getChildFile("build/tmp/match.png"));
        play(2);
        const float set = r.p.value("trim");
        check(set > 0.4f && match->getButtonText() == "Match volume" && !match->getToggleState(),
              "then sets Wet trim (" + n1(set) + " dB)");
        r.p.undo();
        check(std::abs(r.p.value("trim")) < 0.05f && std::abs(r.p.value("depth") - 90) < 0.1, "one undo takes it back");
        match->onClick();
        match->onClick();
        play(3);
        check(std::abs(r.p.value("trim")) < 0.05f && !r.p.match().active(), "pressing again stops it");
        match->onClick();
        play(1);
        r.p.loadPreset(factoryPresets()[2]);
        play(3);
        check(std::abs(r.p.value("trim")) < 0.05f && !r.p.edited(), "another preset stops it, and is left as it was");
        // Hard squash cuts more than Wet trim can make up for.
        r.p.loadFactoryPreset("Hard squash");
        r.p.set("mix", 30);
        match->onClick();
        play(3);
        check(r.p.value("trim") <= 12, "it stays within Wet trim (" + n1(r.p.value("trim")) + " dB)");
        r.p.loadPreset(factoryPresets()[0]);
    }
    ed.setSize(1680, 858);
    check(snapshot(ed, 1).getWidth() == 1680, "it resizes");
}

static void cpu() {
    kit::section("CPU");
#if JUCE_MAC
    const double limit = 10;
#else
    const double limit = 20; // GitHub's shared computers are several times slower than a Mac
#endif
    for (double rate : {48000.0, 96000.0})
        for (int live : {0, 1}) {
            Rig r(rate);
            r.set("live", (float)live);
            auto x = music(rate, 10, 0.5f);
            const double c = cpuPercent(10, [&] { r.run(x, 128); });
            check(c < limit, juce::String(rate / 1000, 0) + "k " + (live ? "no latency" : "normal") + ": " + n1(c) +
                                 " % of one core");
        }
}

static Saved<DamperProcessor> savedProjects() {
    using P = DamperProcessor;
    Saved<P> s;
    s.examples["changed"] = [](P &p) { scramble(p); };
    s.examples["preset"] = [](P &p) { p.loadPreset(factoryPresets()[2]); };
    s.examples["borrowed switches"] = [](P &p) {
        p.set("live", 1);
        p.loadFactoryPreset("Sidechain unmask");
    };
    s.examples["edited preset"] = [](P &p) {
        p.loadPreset(factoryPresets()[3]);
        p.set("depth", 71);
    };
    s.more = [](P &p) {
        return juce::StringArray{"presetName " + p.presetName(), "presetNote " + p.presetNote(),
                                 "edited " + juce::String((int)p.edited()),
                                 "yours " + p.state.state["yours"].toString()};
    };
    return s;
}
static void saved() { savedProjects().test(); }

int main(int argc, char **argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::String what = argc > 1 ? argv[1] : "all";
    if (what == "save") // save <version>: see Common/Kit/Saved.h
        return savedProjects().write(argc > 2 ? argv[2] : "");
    if (what == "snapshot") { // snapshot <folder> <preset>: the window with a demo beat playing
        const juce::File dir(argc > 2 ? juce::String(argv[2]) : juce::String(KIT_PLUGIN_DIR) + "/Previews");
        const juce::String name = argc > 3 ? argv[3] : "Start";
        Rig r(fs);
        if (!kit::hooks::loadPreset(r.p, name)) {
            std::cerr << "No preset " << name << "\n";
            return 1;
        }
        std::unique_ptr<juce::AudioProcessorEditor> ed(r.p.createEditor());
        auto b = mixOf(beat(4.02), pink(4.02, 0.03f));
        auto ring = tone(3100, 4.02, 0.05f);
        b = mixOf(b, ring);
        for (int i = 0; i + 1600 <= b.getNumSamples(); i += 1600) {
            r.run(b, i, 1600, 400);
            dynamic_cast<DamperEditor &>(*ed).tick();
        }
        std::cout << savePng(snapshot(*ed), dir.getChildFile("Damper - " + name + ".png")).getFullPathName() << "\n";
        return 0;
    }
    for (auto [n, f] : {std::pair{"engine", &engineChecks},
                        {"bands", bandChecks},
                        {"sound", sound},
                        {"match", matchChecks},
                        {"plugin", plugin},
                        {"saved", saved},
                        {"presets", presetChecks},
                        {"window", window},
                        {"cpu", cpu}})
        if (what == "all" || what == n)
            f();
    return summary();
}
