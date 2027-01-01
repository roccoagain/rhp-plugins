#include "Kit.h"
#include "KitHooks.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include <juce_dsp/juce_dsp.h>
using namespace kit;

constexpr double fs = 48000;
using Rig = Host<DiopterProcessor>;
using Values = std::vector<std::pair<const char *, float>>;
static juce::String n1(double v) { return juce::String(v, 1); }
static bool finite(const Buf &b) {
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (!std::isfinite(b.getSample(c, i)))
                return false;
    return true;
}
static Buf blurred(const Values &v, const Buf &in, double rate = fs, int block = 512) {
    Rig r(rate);
    for (auto [id, a] : v)
        r.set(id, a);
    return r.process(in, block);
}
// n samples of b, starting at from.
static Buf part(const Buf &b, int from, int n) {
    Buf o(b.getNumChannels(), n);
    for (int c = 0; c < b.getNumChannels(); ++c)
        o.copyFrom(c, 0, b, c, from, n);
    return o;
}
// How peaky a sound is, in dB: high for drums, low for a wash.
static double crest(const Buf &b, int from, int n) { return peakDb(b, from, n) - rmsDb(b, from, n); }

static void engineChecks() {
    kit::section("Engine");
    {
        float worst = 0;
        for (int i = -200000; i <= 200000; ++i) {
            const float x = (float)i * 0.005f;
            float s, c;
            dsp::fastSinCos(x, s, c);
            worst =
                std::max({worst, std::abs(s - (float)std::sin((double)x)), std::abs(c - (float)std::cos((double)x))});
        }
        check(worst < 1e-6f, "quick sine and cosine: off by " + juce::String(worst, 8));
    }
    for (double rate : {44100.0, 48000.0, 88200.0, 96000.0, 192000.0}) {
        const auto in = music(rate, 3, 0.4f);
        Rig r(rate);
        const int lat = r.p.getLatencySamples();
        const auto sharp = r.process(in);
        const juce::String name = juce::String(rate / 1000, 1) + "k: ";
        check(errDb(in, sharp, lat, 0) < -190,
              name + "in focus it is the input to the last bit, " + juce::String(1000 * lat / rate, 0) + " ms late");
        // One copy takes a track out of focus, another on the bus brings it back.
        const auto far = blurred({{"depth", 100}}, in, rate), back = blurred({{"focus", 0}}, far, rate);
        const double e = errDb(in, back, 2 * lat, (int)rate / 2), away = errDb(in, far, lat, (int)rate / 2);
        check(away > -1 && e < -50, name + "a second copy brings it back (" + n1(away) + " dB, then " + n1(e) + ")");
    }
    const auto in = music(fs, 4, 0.4f);
    const int lat = diopter::Engine::latencyFor(fs);
    const Values half{{"focus", 40}, {"keeplows", 100}};
    const auto a = blurred(half, in);
    check(difference(a, blurred(half, in, fs, 0)) < 1e-6 && difference(a, blurred(half, in, fs, 1)) < 1e-6,
          "block size does not matter");
    check(errDb(in, blurred({{"focus", 0}, {"bypass", 1}}, in), lat, 4800) < -190, "bypass is the input, in time");
    check(errDb(in, blurred({{"focus", 0}, {"mix", 0}}, in), lat, 4800) < -190, "Mix 0 is the input");
    check(blurred({{"focus", 0}}, silence(2)).getMagnitude(0, 96000) == 0, "silence stays silent");
    {
        Rig r(fs);
        r.set("focus", 0);
        const auto once = r.process(in);
        r.p.reset();
        check(difference(once, r.process(in)) == 0, "after a reset it starts afresh");
    }
}

static void soundChecks() {
    kit::section("Sound");
    const int lat = diopter::Engine::latencyFor(fs), sec = (int)fs;
    const auto in = music(fs, 10, 0.3f);
    const auto far = blurred({{"focus", 0}}, in);
    {
        const auto was = spectrum(part(in, sec, 7 * sec)), is = spectrum(part(far, sec + lat, 7 * sec));
        double worst = 0;
        for (double hz = 60; hz < 16000; hz *= 2)
            worst = std::max(worst, std::abs(bandDb(is, fs, hz, hz * 2) - bandDb(was, fs, hz, hz * 2)));
        check(worst < 0.6, "the balance of highs and lows does not change (most: " + n1(worst) + " dB)");
        const auto drums = make(fs, 6, 2, [](double t, int) { return 0.8f * hits(t, 0.02, 900); });
        const double sharp = crest(drums, 2 * sec, 2 * sec),
                     soft = crest(blurred({{"focus", 0}}, drums), 3 * sec, 2 * sec);
        check(soft < sharp - 6, "hits melt: peaks " + n1(sharp) + " dB above the level, then " + n1(soft));
        const auto [corr, side] = stereo(part(in, sec, 7 * sec));
        const auto [corr2, side2] = stereo(part(far, sec + lat, 7 * sec));
        check(std::abs(corr - corr2) < 0.02 && std::abs(side - side2) < 0.4, "the stereo picture stays");
    }
    { // The blur grows with the knob
        const auto click = impulse(3, 1.5);
        juce::String list;
        double last = -1;
        bool grows = true;
        for (float f : {100.f, 75.f, 50.f, 25.f, 0.f}) {
            const auto y = blurred({{"focus", f}}, click);
            double e = 0, w = 0;
            for (int i = 0; i < y.getNumSamples(); ++i) {
                const double p = std::pow(y.getSample(0, i), 2), t = (i - lat) / fs - 1.5;
                e += p;
                w += p * t * t;
            }
            const double spread = 1000 * std::sqrt(w / e);
            grows &= spread > last;
            last = spread;
            list << juce::String(spread, 0) << " ";
        }
        check(grows && last > 100, "less Focus spreads a click further: " + list + "ms");
    }
    { // The drop. Focus jumps to 100 on one sample, and from there it is the original.
        const int drop = 5 * sec + 320;
        Rig r(fs);
        r.set("focus", 0);
        auto y = in;
        r.run(y, 0, drop, 512);
        r.set("focus", 100);
        r.run(y, drop, y.getNumSamples() - drop, 512);
        const double after = errDb(in, y, lat, drop),
                     before = errDb(part(in, 0, drop - 256), part(y, lat, drop - 256), 0, sec);
        check(after < -190, "sharp from the exact sample of the drop (" + n1(after) + " dB)");
        check(before > -1, "and still blurred right before it (" + n1(before) + " dB)");
        // Automation that starts partway through a block of odd size
        Rig q(fs);
        q.set("focus", 100);
        auto z = in;
        q.run(z, 0, drop, 333);
        q.set("focus", 0);
        q.run(z, drop, z.getNumSamples() - drop, 333);
        check(errDb(part(in, 0, drop - 256), part(z, lat, drop - 256), 0, 0) < -190, "blurring starts just as exactly");
        check(biggestStep(part(y, sec, 7 * sec)) < 1.5 * biggestStep(in), "no click at the drop");
    }
    { // Pulling focus slowly: the level holds
        const auto bed = noise(12, 0.2f);
        Rig r(fs);
        r.set("focus", 0);
        auto y = bed;
        for (int i = 0; i < y.getNumSamples(); i += 480) {
            r.set("focus", juce::jlimit(0.f, 100.f, (float)((i / fs - 3) / 5 * 100)));
            r.run(y, i, 480, 480);
        }
        double lo = 99, hi = -99;
        for (int at = 2 * sec; at < 11 * sec; at += 4800) {
            const double d = rmsDb(y, at, 9600) - rmsDb(bed, 0);
            lo = std::min(lo, d);
            hi = std::max(hi, d);
        }
        check(lo > -0.8 && hi < 0.8, "the level holds while focus moves (" + n1(lo) + " to " + n1(hi) + " dB)");
        check(errDb(bed, y, lat, 9 * sec) < -190, "and it ends up sharp");
        for (float mix : {25.f, 50.f, 75.f}) {
            const double d = rmsDb(blurred({{"focus", 0}, {"mix", mix}}, bed), 2 * sec) - rmsDb(bed);
            check(std::abs(d) < 0.7, "Mix " + n1(mix) + " keeps the level (" + n1(d) + " dB)");
        }
    }
    { // Keep lows
        const auto y = blurred({{"focus", 0}, {"keeplows", 200}}, in);
        auto low = [&](const Buf &b, int from) {
            Buf o = part(b, from, 6 * sec);
            juce::dsp::IIR::Filter<float> f[3];
            for (auto &x : f)
                x.coefficients = juce::dsp::IIR::Coefficients<float>::makeLowPass(fs, 60);
            for (int i = 0; i < o.getNumSamples(); ++i)
                for (auto &x : f)
                    o.setSample(0, i, x.processSample(o.getSample(0, i)));
            return part(o, 4800, 5 * sec);
        };
        auto mono = [](const Buf &b) {
            return Buf(const_cast<float **>(b.getArrayOfReadPointers()), 1, b.getNumSamples());
        };
        const auto was = low(in, sec), is = low(y, sec + lat), all = low(far, sec + lat);
        const double kept = errDb(mono(was), mono(is), 0, 0), lost = errDb(mono(was), mono(all), 0, 0);
        check(kept < -20 && lost > -6,
              "Keep lows leaves the bottom in time (" + n1(kept) + " dB, without it " + n1(lost) + ")");
    }
    { // Glide
        auto arrive = [&](float glide) {
            Rig r(fs);
            r.set("focus", 0);
            r.set("glide", glide);
            auto b = noise(1, 0.1f);
            r.run(b, 512);
            r.set("focus", 100);
            auto more = noise(6, 0.1f);
            for (int i = 0; i < more.getNumSamples(); i += 480) {
                r.run(more, i, 480, 480);
                if (r.p.view().focus > 0.98f)
                    return (i + 480 - lat) / fs;
            }
            return 99.0;
        };
        const double quick = arrive(0), slow = arrive(2000);
        check(quick < 0.02 && slow > 1.2 && slow < 2.4, "Glide 2 s takes about that (" + juce::String(slow, 2) + " s)");
    }
}

static void plugin() {
    kit::section("Plugin");
    Rig r(fs);
    r.set("focus", 31);
    r.set("depth", 62);
    r.set("glide", 750);
    r.set("keeplows", 180);
    juce::MemoryBlock mb;
    r.p.getStateInformation(mb);
    Rig q(fs);
    q.p.setStateInformation(mb.getData(), (int)mb.getSize());
    q.p.setStateInformation("junk", 4);
    check(std::abs(q.p.value("focus") - 31) < 0.1 && std::abs(q.p.value("depth") - 62) < 0.1 &&
              std::abs(q.p.value("glide") - 750) < 2 && std::abs(q.p.value("keeplows") - 180) < 1,
          "state comes back, and junk is ignored");
    auto same = [&](const char *id, const char *text, float want) {
        auto *a = r.p.state.getParameter(id);
        const float got = a->convertFrom0to1(a->getValueForText(text));
        check(std::abs(got - want) < 1.5f, juce::String(id) + " understands \"" + text + "\"");
    };
    same("glide", "1.5 s", 1500);
    same("glide", "300 ms", 300);
    same("keeplows", "0.2 kHz", 200);
    same("keeplows", "Off", 0);
    Rig m(fs, 4096, false);
    check(layout(m.p, juce::AudioChannelSet::mono()), "mono is allowed");
    m.prepare();
    m.set("focus", 20);
    auto x = tone(1000, 3, 0.3f, fs, 1);
    m.run(x);
    check(finite(x) && std::abs(rmsDb(x, 96000) - rmsDb(tone(1000, 3, 0.3f, fs, 1), 96000)) < 0.2, "mono works");
    { // Turning Focus by hand is heard long before the delay is over; automation keeps its place.
        auto heardAfter = [](bool byHand) {
            Rig h(fs);
            auto *f = h.p.state.getParameter("focus");
            auto b = noise(1, 0.1f);
            h.run(b, 512);
            if (byHand)
                f->beginChangeGesture();
            h.set("focus", 0);
            Rig still(fs);
            auto b2 = noise(1, 0.1f);
            still.run(b2, 512);
            auto x1 = noise(1, 0.1f, fs, 2), x2 = x1;
            h.run(x1, 512);
            still.run(x2, 512);
            if (byHand)
                f->endChangeGesture();
            for (int i = 0; i < x1.getNumSamples(); ++i)
                if (std::abs(x1.getSample(0, i) - x2.getSample(0, i)) > 0.01f)
                    return i;
            return x1.getNumSamples();
        };
        const int hand = heardAfter(true), host = heardAfter(false), lat = diopter::Engine::latencyFor(fs);
        check(hand < 4000 && std::abs(host - lat) < 200,
              "by hand it answers in " + n1(hand / 48.0) + " ms, automation stays in time");
    }
    const auto f = juce::File(KIT_PLUGIN_DIR).getChildFile("build/tmp/test.diopter");
    Rig v(fs);
    check(r.p.savePreset(f) && v.p.loadPreset(f) && std::abs(v.p.value("focus") - 31) < 0.1 && !v.p.edited(),
          "saves a preset and loads it back");
    f.deleteFile();
}

static void presetChecks() {
    kit::section("Presets");
    const auto in = music(fs, 5, 0.4f);
    for (auto &pr : factoryPresets()) {
        Rig r(fs);
        r.p.loadPreset(pr);
        bool ids = true;
        for (auto &[id, v] : pr.values)
            ids &= r.p.state.getParameter(id) != nullptr && std::abs(r.p.value(id) - v) < 0.02f * std::max(1.f, v);
        const auto out = r.process(in);
        const double e = errDb(in, out, r.p.getLatencySamples(), 48000), lv = rmsDb(out, 72000) - rmsDb(in, 48000);
        check(ids && finite(out) && !r.p.edited() && std::abs(lv) < 1.5,
              pr.name + ": level " + n1(lv) + " dB, difference " + n1(e) + " dB");
    }
}

static void window() {
    kit::section("Window");
    Rig r(fs);
    std::unique_ptr<juce::AudioProcessorEditor> own(r.p.createEditor());
    auto &ed = dynamic_cast<DiopterEditor &>(*own);
    auto &lens = ed.lensForTest();
    auto play = [&](double sec) {
        auto b = beat(sec);
        for (int i = 0; i + 1600 <= b.getNumSamples(); i += 1600) {
            r.run(b, i, 1600, 400);
            ed.tick();
        }
    };
    auto settle = [&] {
        for (int i = 0; i < 100; ++i)
            ed.tick();
    };
    // How much of the glass shines, and how much of it is black.
    auto glass = [&](auto test) {
        const auto c = lens.getBounds().getTopLeft().toFloat() + lens.centre();
        return countPixels(snapshot(ed, 1), juce::Rectangle<float>(200, 200).withCentre(c).toNearestInt(), test);
    };
    auto bright = [](juce::Colour c) { return c.getBrightness() > 0.75f; };
    auto black = [](juce::Colour c) { return c.getBrightness() < 0.09f; };
    settle();
    check(repaints(ed, 0.5) == 0, "it does not redraw while nothing changes");
    const int dark = glass(bright);
    play(2);
    const int sharpBright = glass(bright), sharpBlack = glass(black);
    r.set("focus", 0);
    play(2);
    const int softBright = glass(bright), softBlack = glass(black);
    check(sharpBright > dark + 100,
          "the lights follow the sound (" + juce::String(dark) + " to " + juce::String(sharpBright) + ")");
    check(softBright < sharpBright / 3 && softBlack < sharpBlack / 2, "out of focus they swell and soften (black " +
                                                                          juce::String(sharpBlack) + " to " +
                                                                          juce::String(softBlack) + ")");
    settle();
    const int still = glass(black);
    r.set("focus", 100);
    settle();
    const int clear = glass(black);
    check(clear > still + 5000, "it shows the controls while the song is stopped (" + juce::String(still) + " to " +
                                    juce::String(clear) + " black pixels)");
    const auto c = lens.centre();
    drag(lens, c, c + juce::Point<float>(0, 160));
    const float pulled = r.p.value("focus");
    r.p.undo();
    check(pulled > 30 && pulled < 70 && r.p.value("focus") > 99.9f,
          "dragging the lens pulls focus, and undo takes it back (" + n1(pulled) + " %)");
    r.p.loadPreset(factoryPresets()[0]);
    if (auto *bar = kit::find<ui::PresetBar>(ed)) {
        bar->next.onClick();
        ed.tick();
        check(bar->name.getButtonText() == factoryPresets()[1].name, "the arrow loads the next preset");
    } else
        check(false, "preset bar found");
    ed.setSize(1155, 792);
    check(snapshot(ed, 1).getWidth() == 1155, "it resizes");
    const double t = ms([&] {
                         for (int i = 0; i < 20; ++i)
                             snapshot(ed, 1);
                     }) /
                     20;
    check(t < 40, "drawing it takes " + n1(t) + " ms");
}

static void cpu() {
    kit::section("CPU");
    for (double rate : {48000.0, 96000.0}) {
        Rig r(rate);
        r.set("focus", 30);
        auto x = music(rate, 10, 0.4f);
        double worst = 0, all = 0;
        const int block = 128;
        std::vector<double> each;
        for (int i = 0; i + block <= x.getNumSamples(); i += block) {
            const double t = ms([&] { r.run(x, i, block, block); });
            each.push_back(100 * t / (1000 * block / rate));
            all += t;
        }
        std::sort(each.begin(), each.end());
        worst = each[each.size() * 99 / 100];
        // A rented computer on GitHub is slower than a real one, and shared.
        const double most = rate > 50000 ? 20 : 10;
        check(all / 100 < most && worst < 60,
              n1(rate / 1000) + "k: " + n1(all / 100) + " % of one core, busy blocks " + n1(worst) + " %");
    }
}

int main(int argc, char **argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::String what = argc > 1 ? argv[1] : "all";
    if (what == "snapshot") { // snapshot <folder> <preset>: the window with a demo beat playing
        const juce::File dir(argc > 2 ? juce::String(argv[2]) : juce::String(KIT_PLUGIN_DIR) + "/Previews");
        const juce::String name = argc > 3 ? argv[3] : "Start";
        Rig r(fs);
        if (!kit::hooks::loadPreset(r.p, name)) {
            std::cerr << "No preset " << name << "\n";
            return 1;
        }
        std::unique_ptr<juce::AudioProcessorEditor> ed(r.p.createEditor());
        auto b = beat(4.62);
        for (int i = 0; i + 1600 <= b.getNumSamples(); i += 1600) {
            r.run(b, i, 1600, 400);
            dynamic_cast<DiopterEditor &>(*ed).tick();
        }
        std::cout << savePng(snapshot(*ed), dir.getChildFile("Diopter - " + name + ".png")).getFullPathName() << "\n";
        return 0;
    }
    auto on = [&](const char *s) { return what == "all" || what == s; };
    if (on("engine"))
        engineChecks();
    if (on("sound"))
        soundChecks();
    if (on("plugin"))
        plugin();
    if (on("presets"))
        presetChecks();
    if (on("window"))
        window();
    if (on("cpu"))
        cpu();
    return summary();
}
