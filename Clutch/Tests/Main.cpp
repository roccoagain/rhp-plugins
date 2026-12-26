#include "../Source/PluginEditor.h"
#include "../Source/PluginProcessor.h"
#include <iostream>

#include "Kit.h"
#include "Saved.h"
using namespace kit;

static Share share; // "presets 1/4" checks every fourth preset, starting at the second
static bool mine(int i) { return share.mine(i); }
constexpr double fs = 48000;

struct Rig : Host<ClutchProcessor> {
    explicit Rig(double r = fs, double bpm = 120) : Host(r, 4096, false) {
        head.bpm = bpm;
        prepare();
    }
    void use(const Pattern &q) { p.setPattern(q); }
};
// How far a clean 0.5 tone may move per sample: as fast as the curve plays it, plus a 4 ms fade from one end of the
// wave to the other.
static double fastest(const Pattern &p) {
    double m = 1;
    for (size_t i = 0; i + 1 < p.time.points.size(); ++i) {
        const auto &a = p.time.points[i], &b = p.time.points[i + 1];
        if (b.x > a.x)
            for (double u : {0.0, 1.0})
                m = std::max(m, std::abs(1 - (b.y - a.y) / (b.x - a.x) * shape::slopeAt(u, a.bend)));
    }
    return m;
}
static double stepLimit(double hz, double speed) { return 0.5 * 2 * pi * hz / fs * speed + 1.5 / (0.004 * fs) * 0.75; }
static Pattern withTime(std::vector<Point> pts, double bars = 1) {
    Pattern p;
    p.name = "t";
    p.time.points = std::move(pts);
    p.timeBars = bars;
    return p;
}
static Pattern withVolume(std::vector<Point> pts, double bars = 1) {
    Pattern p;
    p.name = "v";
    p.volume.points = std::move(pts);
    p.volumeBars = bars;
    return p;
}
static const Pattern &preset(const juce::String &name) {
    for (auto &p : presets::all())
        if (p.pattern.name == name)
            return p.pattern;
    check(false, "no preset " + name);
    return presets::all()[0].pattern;
}

static void curves() {
    std::cout << "Curves\n";
    Curve c{{{0, 0, 0.3}, {0.5, 0.4, 0}, {0.5, 0.1, -0.2}, {1, 0.6, 0}}};
    auto same = [](const Curve &a, const Curve &b, double from = 0, double to = 1) {
        double m = 0;
        for (double x = from + 0.0013; x < to; x += 0.0017)
            m = std::max(m, std::abs(a.valueAt(x) - b.valueAt(x)));
        return m;
    };
    {
        Curve d = c;
        d.replace(0.2, 0.3, c.slice(0.2, 0.3));
        check(same(c, d) < 1e-9, "cutting a bent curve keeps its shape");
    }
    {
        Curve d = c;
        d.replace(0.2, 0.4, {{0.2, 1, 0}, {0.4, 1, 0}});
        check(same(c, d, 0, 0.2) < 1e-9 && same(c, d, 0.4, 1) < 1e-9 && d.valueAt(0.3) == 1,
              "replacing a part leaves the rest alone");
    }
    {
        Curve d = c;
        d.mirror(0, 1);
        d.mirror(0, 1);
        check(same(c, d) < 1e-9, "mirror twice = original");
    }
    {
        Curve d = c;
        d.flip(0, 1, true);
        d.flip(0, 1, true);
        check(same(c, d) < 1e-9, "flip twice = original");
    }
    {
        Curve d = c;
        d.mirror(0, 1);
        double m = 0;
        for (double x = 0.0013; x < 1; x += 0.0017)
            m = std::max(m, std::abs(d.valueAt(x) - c.valueAt(1 - x)));
        check(m < 1e-9, "mirror swaps left and right");
    }
    {
        Curve d = Curve::flat(0);
        d.replace(0, 0.25, {{0, 0, 0}, {0.25, 0.2, 0}});
        d.repeatToEnd(0, 0.25);
        double m = 0;
        for (double x = 0.0013; x < 1; x += 0.0017)
            m = std::max(m, std::abs(d.valueAt(x) - std::fmod(x, 0.25) * 0.8));
        check(m < 1e-9, "repeat fills the loop");
    }
    {
        Curve d = Curve::flat(0);
        d.replace(0, 0.3, {{0, 0, 0}, {0.3, 0.3, 0}});
        d.repeatToEnd(0, 0.3);
        double m = 0;
        for (double x = 0.0013; x < 1; x += 0.0017)
            m = std::max(m, std::abs(d.valueAt(x) - std::fmod(x, 0.3)));
        check(m < 1e-9, "repeat cuts the last copy when it does not fit");
    }
    {
        Curve d = c;
        d.twice(false);
        double m = 0;
        for (double x = 0.0013; x < 1; x += 0.0017)
            m = std::max(m, std::abs(d.valueAt(x) - c.valueAt(std::fmod(x * 2, 1.0)) / 2));
        check(m < 1e-9, "twice halves height too, so speeds stay");
    }
    {
        bool ok = true;
        juce::Random r(9);
        for (int k = 0; k < 3000; ++k) {
            Curve d = c;
            for (int j = 0; j < 12; ++j) {
                double a = r.nextInt(17) / 16.0, b = r.nextInt(17) / 16.0;
                if (a > b)
                    std::swap(a, b);
                if (a == b)
                    continue;
                switch (r.nextInt(5)) {
                case 0:
                    d.mirror(a, b);
                    break;
                case 1:
                    d.flip(a, b, false);
                    break;
                case 2:
                    d.repeatToEnd(a, b);
                    break;
                case 3:
                    d.twice(false);
                    break;
                default: {
                    const double y = r.nextDouble() * 2;
                    d.replace(a, b, {{a, y, 0}, {b, y, 0}});
                }
                }
            }
            ok &= d.points.size() >= 2 && (int)d.points.size() <= shape::maxPoints && d.points.front().x == 0 &&
                  d.points.back().x == 1;
            for (size_t i = 0; i < d.points.size(); ++i)
                ok &= std::isfinite(d.points[i].y) && d.points[i].y > -1e-9 && d.points[i].y < 2.0001 &&
                      (i == 0 || d.points[i].x >= d.points[i - 1].x);
        }
        check(ok, "3000 random edit chains stay valid");
    }
}

static void engine() {
    std::cout << "Sound\n";
    {
        auto a = beat(8), b = a;
        Rig r;
        r.run(b);
        check(difference(a, b) == 0, "flat pattern is bit-identical to the input, 0 samples latency");
        check(r.p.getLatencySamples() == 0, "reports no latency");
    }
    {
        auto a = beat(3), b = a;
        Rig r;
        r.use(preset("Glitch Bar A"));
        r.head.playing = false;
        r.run(b);
        check(difference(a, b) == 0, "stopped: sound passes through unchanged");
    }
    {
        auto a = beat(4), b = a;
        Rig r;
        r.use(preset("Glitch Bar A"));
        r.set("bypass", 1);
        r.run(b);
        check(difference(a, b) == 0, "bypass is bit-identical");
    }
    {
        auto a = beat(4), b = a;
        Rig r;
        r.use(preset("Glitch Bar A"));
        r.set("mix", 0);
        r.run(b);
        check(difference(a, b) == 0, "mix 0 % is bit-identical");
    }
    // Speeds, measured as pitch. A sine played at speed s must come out at s times its frequency.
    for (double s : {0.5, 0.25, 2.0, 1.5, std::pow(2.0, -5 / 12.0), std::pow(2.0, 7 / 12.0)}) {
        auto b = tone(1000, 6);
        Rig r;
        const double w = 1 - s;
        r.use(withTime(w > 0 ? std::vector<Point>{{0, 0, 0}, {1, w, 0}} : std::vector<Point>{{0, -w, 0}, {1, 0, 0}}));
        r.run(b);
        const double right = levelAt(b, 1000 * s, 98000, 90000), orig = levelAt(b, 1000, 98000, 90000);
        check(std::abs(right + 6.02) < 0.05 && orig < -80, "speed " + juce::String(s, 3) + ": 1 kHz comes out at " +
                                                               juce::String(1000 * s, 1) + " Hz, level off by " +
                                                               juce::String(right + 6.02, 3) + " dB, leftover " +
                                                               juce::String(orig, 0) + " dB");
    }
    {
        auto b = tone(15000, 6);
        Rig r;
        r.use(withTime({{0, 1, 0}, {1, 0, 0}}));
        r.run(b);
        check(levelAt(b, 18000, 98000, 90000) < -70, "15 kHz at double speed does not fold back down (" +
                                                         juce::String(levelAt(b, 18000, 98000, 90000), 0) + " dB)");
    }
    // Attack: a click exactly on a jump must survive at full level.
    {
        Buf b(2, (int)(fs * 8));
        b.clear();
        for (int i = 0; i < b.getNumSamples(); i += 24000)
            for (int k = 0; k < 40; ++k)
                for (int c = 0; c < 2; ++c)
                    b.setSample(c, i + k, k < 20 ? 0.8f : -0.8f);
        Rig r;
        r.use(preset("Stutter 1/16"));
        r.run(b);
        double least = 9;
        for (int i = 48000; i < b.getNumSamples() - 6000; i += 6000)
            least = std::min(least, (double)b.getMagnitude(0, i, 6));
        check(least > 0.79, "stuttered hits keep their full attack (" + juce::String(least, 3) + " of 0.8)");
    }
    {
        auto b = tone(60, 12), c = b;
        Rig r;
        r.use(withVolume({{0, 0, 0}, {0.5, 0, 0}, {0.5, 1, 0}, {1, 1, 0}}, 0.25));
        r.run(b);
        check(b.getMagnitude(0, 24000 * 4 + 100, 11500) < 1e-6 &&
                  std::abs(b.getMagnitude(0, 24000 * 4 + 12100, 11000) - 0.5) < 0.001,
              "volume curve: silent when down, untouched when up");
    }
    {
        auto a = beat(8), b = a;
        Rig r, q;
        r.use(preset("Glitch Bar A"));
        q.use(preset("Glitch Bar A"));
        r.run(a, 512);
        juce::Random rnd(4);
        for (int i = 0; i < b.getNumSamples();) {
            const int n = std::min(b.getNumSamples() - i, 1 + rnd.nextInt(1500));
            q.run(b, i, n, n);
            i += n;
        }
        check(difference(a, b) < 2e-4, "same result whatever the buffer size (" +
                                           juce::String(juce::Decibels::gainToDecibels(difference(a, b)), 0) + " dB)");
    }
    {
        auto a = beat(8), b = a;
        Rig r, q;
        r.use(preset("Reverse Last Beat"));
        q.use(preset("Reverse Last Beat"));
        r.run(a);
        auto warm = beat(3);
        q.run(warm);
        q.head.playing = false;
        Buf gap(2, 48000);
        gap.clear();
        q.run(gap);
        q.head.playing = true;
        q.head.ppq = 0;
        q.run(b);
        check(difference(a, b) < 1e-4, "playing again from the top gives the same result every time");
    }
    // Surprises while playing: no clicks allowed.
    double most = 1;
    for (auto &p : presets::all())
        most = std::max(most, fastest(p.pattern));
    auto clicks = [&](const juce::String &what, double limit, std::function<void(Rig &, int)> poke) {
        auto b = tone(60, 16);
        Rig r;
        r.use(preset("Half-Time 1 Bar"));
        int k = 0;
        for (int i = 0; i + 1000 <= b.getNumSamples(); i += 1000) {
            if (i % 17000 == 0)
                poke(r, k++);
            r.run(b, i, 1000, 250);
        }
        check(biggestStep(b) < limit, what + " does not click (biggest step " + juce::String(biggestStep(b), 4) +
                                          ", limit " + juce::String(limit, 4) + ")");
    };
    const double plain = stepLimit(60, 1), any = stepLimit(60, most);
    clicks("Jumping around the song", plain, [](Rig &r, int k) { r.head.ppq = (k * 7) % 29 + 0.37; });
    clicks("Stop and play", plain, [](Rig &r, int k) { r.head.playing = k % 2; });
    clicks("Loading presets while playing", any, [](Rig &r, int k) {
        const auto &all = presets::all();
        r.use(all[(size_t)(k * 37) % all.size()].pattern);
    });
    clicks("Drawing while it plays", plain,
           [](Rig &r, int k) { r.use(withTime({{0, (k % 5) * 0.2, 0}, {1, (k % 3) * 0.3, 0}})); });
    clicks("Turning curves on and off", plain,
           [](Rig &r, int k) { r.set(k % 4 < 2 ? "time" : "volume", (float)(k % 2)); });
    clicks("Tempo jumps", plain, [](Rig &r, int k) { r.head.bpm = 100 + (k * 13) % 60; });
    {
        auto b = tone(60, 12);
        Rig r;
        r.use(preset("Half-Time 1 Bar"));
        for (int i = 0; i + 256 <= b.getNumSamples(); i += 256) {
            r.head.bpm = 100 + i * 60.0 / b.getNumSamples();
            r.run(b, i, 256, 256);
        }
        check(biggestStep(b) < plain, "a tempo ramp does not click (" + juce::String(biggestStep(b), 4) + ")");
    }
    {
        auto b = tone(50, 8), c = b;
        Rig r;
        r.use(preset("Octave Up"));
        r.set("lows", 200);
        r.run(b);
        check(std::abs(levelAt(b, 50, 98000, 96000) + 6.02) < 0.1 && levelAt(b, 100, 98000, 96000) < -30,
              "Keep lows: a 50 Hz sub stays at 50 Hz (" + juce::String(levelAt(b, 50, 98000, 96000) + 6.02, 2) +
                  " dB)");
    }
    {
        auto b = tone(3000, 8);
        Rig r;
        r.use(preset("Octave Up"));
        r.set("lows", 200);
        r.run(b);
        check(levelAt(b, 6000, 98000, 96000) > -7, "Keep lows: highs still follow the curve");
    }
    {
        auto a = beat(6), b = a;
        Rig r;
        r.head.num = 3;
        r.use(preset("Half-Time 1 Bar"));
        r.run(a);
        bool ok = true;
        for (int i = 0; i < a.getNumSamples(); ++i)
            ok &= std::isfinite(a.getSample(0, i));
        int first = 0;
        check(ok, "3/4 time works");
        juce::ignoreUnused(first, b);
    }
    {
        auto b = beat(4);
        for (int i = 1000; i < 1010; ++i)
            b.setSample(0, i, std::numeric_limits<float>::quiet_NaN());
        Rig r;
        r.use(preset("Octave Up"));
        r.set("lows", 120);
        r.run(b);
        bool ok = true;
        for (int i = 2000; i < b.getNumSamples(); ++i)
            ok &= std::isfinite(b.getSample(0, i));
        check(ok, "a broken input sample does not stick");
    }
    for (double rate : {44100.0, 96000.0, 192000.0}) {
        auto b = tone(1000, 4, 0.5f, rate);
        Rig r(rate);
        r.use(preset("Half-Time 1 Bar"));
        r.run(b);
        check(b.getMagnitude(0, b.getNumSamples()) < 0.56 && b.getRMSLevel(0, (int)rate, (int)rate) > 0.3,
              juce::String(rate / 1000, 1) + " kHz works");
    }
    {
        Buf b(1, 48000);
        b.clear();
        ClutchProcessor p;
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add(juce::AudioChannelSet::mono());
        l.outputBuses.add(juce::AudioChannelSet::mono());
        check(p.setBusesLayout(l), "mono works");
        p.prepareToPlay(fs, 512);
        juce::MidiBuffer m;
        Buf piece(b.getArrayOfWritePointers(), 1, 512);
        p.processBlock(piece, m);
    }
}

static void position() {
    std::cout << "Position\n";
    // Position: with a slow ramp as input, each output sample says which moment it came from.
    {
        double worst = 0;
        juce::String name;
        int n = 0;
        for (auto &pr : presets::all()) {
            if (!mine(n++) || pr.pattern.time.isFlatAt(0))
                continue;
            Buf b(2, (int)(fs * 12));
            for (int i = 0; i < b.getNumSamples(); ++i)
                for (int c = 0; c < 2; ++c)
                    b.setSample(c, i, (float)(i * 1e-6));
            Pattern t = pr.pattern;
            t.volume = Curve::flat(1);
            Rig r;
            r.use(t);
            r.set("timefade", 0.5f);
            r.run(b);
            Track tr;
            tr.build(t.time, false);
            int hint = 0;
            const double loop = t.timeBars * 2 * fs;
            for (int i = (int)(fs * 8); i < b.getNumSamples(); i += 37) {
                const auto l = tr.look(std::fmod(i + 1e-3, loop) / loop, hint);
                if (l.toJump * loop < 60 || std::abs(1 - l.slope) < 0.1)
                    continue;
                bool stood = false;
                for (int ago : {10, 50, 100, 200, 400, 800, 1200}) {
                    int h2 = 0;
                    stood |= std::abs(1 - tr.look(std::fmod(i - ago + 1e-3, loop) / loop, h2).slope) < 0.1;
                }
                if (stood)
                    continue; // still fading back in after a standstill
                const double e = std::abs(b.getSample(0, i) * 1e6 - (i - l.y * loop));
                if (e > worst) {
                    worst = e;
                    name = pr.pattern.name;
                }
            }
        }
        check(worst < 2, "every time preset reads the exact moment it draws (worst " + juce::String(worst, 2) +
                             " samples, " + name + ")");
    }
}

static void keepLows() {
    std::cout << "Keep lows\n";
    // A steady low tone holds nothing up high, so whatever is there comes from moving the knob.
    auto t = tone(100, 3);
    Rig r;
    r.set("lows", 60);
    for (int i = 0; i + 512 <= t.getNumSamples(); i += 512) {
        r.set("lows", 230 - 170 * (float)std::cos(tau * i / 16000.0));
        r.run(t, i, 512, 512);
    }
    Buf late(2, 90000);
    for (int c = 0; c < 2; ++c)
        late.copyFrom(c, 0, t, c, 50000, 90000);
    const double dirt = bandDb(spectrum(late, 4096), fs, 3000, 20000);
    check(dirt < -88, "moving the knob adds no crackle (" + juce::String(dirt, 1) + " dB)");
}

static void restarts() {
    std::cout << "Starting again\n";
    Rig r;
    r.use(preset("Half-Time 1 Bar"));
    auto loud = tone(300, 4);
    r.run(loud);
    r.p.reset();
    r.head.ppq = 2;
    auto quiet = silence(4);
    r.run(quiet);
    check(quiet.getMagnitude(0, quiet.getNumSamples()) == 0, "nothing from before a reset is ever heard again");
}

static void slots() {
    section("Eight patterns");
    auto fill = [](ClutchProcessor &p) {
        p.setPattern(preset("Stutter 1/16"), 0);
        p.setPattern(preset("Half-Time 1 Bar"), 1);
        p.setPattern(preset("Glitch Bar A"), 7);
    };
    auto pick = [](Rig &r, int slot) { r.set("pattern", (float)slot); };
    {
        const auto song = beat(8);
        const int half = song.getNumSamples() / 2, settled = half + 4800;
        auto switched = song, alone = song;
        Rig r, q;
        fill(r.p);
        q.use(preset("Glitch Bar A"));
        q.run(alone, 500);
        r.run(switched, 0, half, 500);
        pick(r, 7);
        r.run(switched, half, song.getNumSamples() - half, 500);
        double most = 0;
        for (int i = settled; i < song.getNumSamples(); ++i)
            most = std::max(most, (double)std::abs(switched.getSample(0, i) - alone.getSample(0, i)));
        check(most < 1e-4,
              "after a switch it sounds as if that pattern had always played (" + juce::String(most, 6) + ")");
    }
    {
        const auto song = beat(4);
        auto b = song;
        Rig r;
        fill(r.p);
        pick(r, 3);
        r.run(b);
        check(difference(song, b) == 0, "an empty pattern is bit-identical to the input");
    }
    {
        auto b = tone(60, 16);
        Rig r;
        const char *names[]{"Stutter 1/16",     "Half-Time 1 Bar", "Octave Up",    "Reverse Last Beat",
                            "Scribble Scratch", "Seasick Tape",    "Glitch Bar A", "Flat"};
        double speed = 1;
        for (int i = 0; i < 7; ++i) {
            r.p.setPattern(preset(names[i]), i);
            speed = std::max(speed, fastest(preset(names[i])));
        }
        juce::Random random(3);
        for (int i = 0; i + 256 <= b.getNumSamples(); i += 256) {
            // Mostly now and then, sometimes several times within one fade.
            if (random.nextInt(i % 96000 < 9600 ? 2 : 30) == 0)
                pick(r, random.nextInt(8));
            r.run(b, i, 256, 256);
        }
        const double step = biggestStep(b), limit = stepLimit(60, speed);
        check(step < limit, "switching while it plays does not click (biggest step " + juce::String(step, 4) +
                                ", limit " + juce::String(limit, 4) + ")");
    }
    {
        Rig r;
        fill(r.p);
        pick(r, 6);
        const auto old = Saved<ClutchProcessor>::folder().getChildFile("0.1.1 preset.state");
        juce::MemoryBlock state;
        old.loadFileAsData(state);
        r.p.setStateInformation(state.getData(), (int)state.getSize());
        bool ok = r.p.slot() == 0 && r.p.pattern(0).name == "Broken CD";
        for (int i = 1; i < Bank::size; ++i)
            ok &= r.p.pattern(i) == Pattern();
        check(ok, "an older project opens on pattern 1, and the others are empty");
    }
    {
        // Versions before 0.2 read the first PATTERN they find.
        struct Peek : ClutchProcessor {
            using ClutchProcessor::saveMore;
        } p;
        fill(p);
        p.select(7);
        juce::ValueTree t("DEADTIME");
        p.saveMore(t);
        check(t.getNumChildren() == 3 && t.getChildWithName("PATTERN")["name"] == "Stutter 1/16",
              "only used patterns are saved, the first one first");
    }
    Rig r;
    std::unique_ptr<juce::AudioProcessorEditor> base(r.p.createEditor());
    auto &ed = dynamic_cast<ClutchEditor &>(*base);
    auto &t = ed.curveForTest(false);
    auto &buttons = ed.slotsForTest().buttons;
    ed.tick();
    click(t, t.at(0.5, 0.5));
    buttons[1]->onClick();
    ed.tick();
    check(r.p.slot() == 1 && r.p.pattern() == Pattern() && r.p.pattern(0).time.points.size() == 3,
          "a button picks its pattern and leaves the others alone");
    click(t, t.at(0.25, 0.5));
    check(r.p.pattern(1).time.points.size() == 3 && r.p.pattern(0).time.points[1].x == 0.5,
          "drawing changes the picked pattern only");
    buttons[0]->onClick();
    r.p.undo();
    check(r.p.slot() == 1 && r.p.pattern(1) == Pattern(), "undo shows the pattern it changed");
    r.p.redo();
    pick(r, 4); // as the DAW's automation does
    r.p.undo();
    check(r.p.slot() == 4 && r.p.pattern(1) == Pattern(), "but it does not fight automation");
    {
        const auto file = juce::File(KIT_PLUGIN_DIR).getChildFile("build/tmp/Slots.clutch");
        Rig a, b;
        a.use(preset("Boomerang"));
        a.set("mix", 30);
        a.p.savePreset(file);
        pick(b, 5);
        bool ok =
            b.p.loadPreset(file) && b.p.slot() == 5 && b.p.pattern(5).name == "Slots" && b.p.pattern(0) == Pattern();
        check(ok && std::abs(b.p.value("mix") - 30) < 0.6, "a preset goes into the picked pattern, and does not pick");
        pick(b, 2);
        b.p.loadPreset(preset("Broken CD"));
        check(std::abs(b.p.value("mix") - 30) < 0.6, "filling another pattern leaves the knobs of the first alone");
        juce::MemoryBlock state;
        b.p.getStateInformation(state);
        Rig c;
        c.p.setStateInformation(state.getData(), (int)state.getSize());
        pick(c, 5);
        ok = !c.p.edited();
        c.p.loadPreset(preset("Broken CD"));
        check(ok && std::abs(c.p.value("mix") - 100) < 0.6, "replacing the preset itself gives them back");
        file.deleteFile();
    }
    pick(r, 0);
    ed.tick();
    {
        const auto a = t.at(0.5, 0.5), b = t.at(0.5, 0.8);
        t.mouseDown(mouse(t, a, a));
        t.mouseDrag(mouse(t, a.translated(0, 10), a));
        pick(r, 2);
        ed.tick();
        t.mouseDrag(mouse(t, b, a));
        t.mouseUp(mouse(t, b, a));
        ed.tick();
        check(r.p.pattern(2) == Pattern() && std::abs(r.p.pattern(0).time.points[1].y - 0.8) < 0.05,
              "a drag finishes on the pattern it started on");
    }
}

static void presetChecks() {
    std::cout << "Presets\n";
    const auto &all = presets::all();
    juce::StringArray names;
    bool valid = true, unique = true, described = true;
    juce::String bad;
    for (auto &p : all) {
        unique &= !names.contains(p.pattern.name);
        names.add(p.pattern.name);
        described &= p.pattern.note.isNotEmpty();
        for (auto *c : {&p.pattern.time, &p.pattern.volume}) {
            bool ok = c->points.size() >= 2 && (int)c->points.size() <= shape::maxPoints && c->points.front().x == 0 &&
                      c->points.back().x == 1;
            const double top = c == &p.pattern.time ? 2 : 1;
            for (size_t i = 0; i < c->points.size(); ++i)
                ok &= c->points[i].y >= 0 && c->points[i].y <= top + 1e-9 && std::abs(c->points[i].bend) <= 1 &&
                      (i == 0 || c->points[i].x >= c->points[i - 1].x);
            if (!ok) {
                valid = false;
                bad << p.pattern.name << " ";
            }
        }
        if (!(Pattern::load(p.pattern.save()).time.points.size() == p.pattern.time.points.size())) {
            valid = false;
            bad << p.pattern.name << " (save) ";
        }
    }
    check(valid, juce::String(all.size()) + " presets in " + juce::String(presets::categories().size()) +
                     " groups are valid " + bad);
    check(unique, "every name is used once");
    check(described, "every preset has a description");
    for (auto &c : presets::categories()) {
        int n = 0;
        for (auto &p : all)
            n += p.category == c;
        check(n >= 6 && n <= 11, c + ": " + juce::String(n));
    }
}
static void presetSound() {
    std::cout << "Preset sound, part " << share.part + 1 << " of " << share.parts << "\n";
    // Play a real beat through each one. It must change the sound, stay audible, not get louder than the input, and not
    // click.
    const auto song = beat(9); // the longest preset loop lasts 4 seconds here: two full passes
    const float peak = song.getMagnitude(0, song.getNumSamples()), rms = song.getRMSLevel(0, 0, song.getNumSamples());
    juce::String quiet, loud, dead, clicky;
    double worst = 0;
    juce::String worstName;
    int count = 0;
    for (auto &p : presets::all()) {
        if (!mine(count++))
            continue;
        auto b = song;
        Rig r;
        r.use(p.pattern);
        r.run(b);
        const float m = b.getMagnitude(0, b.getNumSamples()), q = b.getRMSLevel(0, 192000, b.getNumSamples() - 192000);
        if (q < rms * 0.2f)
            quiet << p.pattern.name << " ";
        if (m > peak * 1.15f)
            loud << p.pattern.name << " (" << juce::String(m / peak, 2) << ") ";
        if (difference(song, b) < 0.01)
            dead << p.pattern.name << " ";
        auto t = tone(40, 9);
        Rig s;
        s.use(p.pattern);
        s.run(t);
        const double step = biggestStep(t) / stepLimit(40, fastest(p.pattern));
        if (step > worst) {
            worst = step;
            worstName = p.pattern.name;
        }
        if (step > 1)
            clicky << p.pattern.name << " (" << juce::String(step, 3) << ") ";
    }
    check(dead.isEmpty(), "each one changes the sound " + dead);
    check(quiet.isEmpty(), "each one stays audible " + quiet);
    check(loud.isEmpty(), "none gets louder than the input " + loud);
    check(clicky.isEmpty(), "none clicks " + clicky + "(closest: " + juce::String(worst * 100, 0) +
                                " % of the limit, " + worstName + ")");
}

static void plugin() {
    std::cout << "Plugin and window\n";
    {
        Rig a;
        a.use(preset("Seasick Tape"));
        a.set("nudge", 12);
        a.use(preset("Broken CD"));
        juce::MemoryBlock mb;
        a.p.getStateInformation(mb);
        Rig b;
        b.p.setStateInformation(mb.getData(), (int)mb.getSize());
        bool same = std::abs(b.p.state.getRawParameterValue("nudge")->load() - 12) < 0.11;
        const auto x = a.p.pattern(), y = b.p.pattern();
        same &= x.name == y.name && x.time.points.size() == y.time.points.size() && y.name == "Broken CD";
        for (double u = 0.01; u < 1; u += 0.01)
            same &= std::abs(x.time.valueAt(u) - y.time.valueAt(u)) < 1e-4 &&
                    std::abs(x.volume.valueAt(u) - y.volume.valueAt(u)) < 1e-4;
        check(same, "a saved project comes back the same");
        b.p.setStateInformation("garbage", 7);
        check(b.p.pattern() == y, "broken data is ignored");
        auto bad = Pattern().save();
        bad.setProperty("time", "0 nan;x;0.5 99 4;0.2 -3;1", nullptr);
        bad.setProperty("timeBars", "77", nullptr);
        const auto p = Pattern::load(bad);
        bool ok = p.timeBars == 4;
        for (size_t i = 0; i < p.time.points.size(); ++i)
            ok &= p.time.points[i].y >= 0 && p.time.points[i].y <= 2 &&
                  (i == 0 || p.time.points[i].x >= p.time.points[i - 1].x);
        check(ok, "a damaged pattern loads as something playable");
    }
    {
        const auto dir = juce::File(KIT_PLUGIN_DIR).getChildFile("build/tmp");
        dir.createDirectory();
        Rig a;
        a.use(preset("Boomerang"));
        const auto one = dir.getChildFile("One.clutch");
        bool ok = a.p.savePreset(one) && a.p.pattern().name == "One";
        Rig b;
        ok &= b.p.loadPreset(one) && b.p.pattern().name == "One" && b.p.pattern().time == preset("Boomerang").time;
        ok &= !b.p.loadPreset(juce::File(KIT_PLUGIN_DIR).getChildFile("CLAUDE.md"));
        check(ok, "your own presets save and load");

        a.set("mix", 30);
        a.set("time", 0);
        check(a.p.edited(), "turning a knob changes your preset");
        ok = a.p.savePreset(one) && !a.p.edited();
        Rig c;
        c.set("mix", 80);
        c.set("lows", 100);
        c.set("bypass", 1);
        ok &= c.p.loadPreset(one) && std::abs(c.p.value("mix") - 30) < 0.6 && c.p.value("time") < 0.5f &&
              c.p.value("lows") < 21 && c.p.value("bypass") > 0.5f && !c.p.edited();
        check(ok, "they keep the knobs and switches, but not Bypass");
        juce::MemoryBlock mb;
        c.p.getStateInformation(mb);
        Rig d;
        d.p.setStateInformation(mb.getData(), (int)mb.getSize());
        d.set("lows", 200);
        check(d.p.edited(), "a reopened project still knows the knobs of its preset");
        d.p.loadPreset(preset("Broken CD"));
        check(std::abs(d.p.value("mix") - 80) < 0.6 && d.p.value("time") > 0.5f &&
                  std::abs(d.p.value("lows") - 200) < 1.1f && !d.p.edited(),
              "the next preset gives your knobs back, except one you moved since");
        c.p.undo();
        check(c.p.pattern() == Pattern() && std::abs(c.p.value("mix") - 80) < 0.6, "undo takes back both");

        // The way 0.1.2 and earlier wrote them: curves only.
        auto old = preset("Boomerang");
        old.name = "Before the file was renamed";
        old.save().createXml()->writeTo(one);
        Rig e;
        e.set("mix", 80);
        ok = e.p.loadPreset(one) && std::abs(e.p.value("mix") - 80) < 0.6 && e.p.pattern().name == "One" &&
             e.p.pattern().time == preset("Boomerang").time && !e.p.edited();
        check(ok, "presets saved by older versions load, and leave the knobs alone");
        auto broken = old.save();
        broken.appendChild({"KNOBS", {{"mix", "nan"}, {"nudge", "x"}, {"lows", 1e9}}}, nullptr);
        broken.createXml()->writeTo(one);
        ok = e.p.loadPreset(one);
        for (auto *q : e.p.getParameters())
            ok &= q->getValue() >= 0 && q->getValue() <= 1;
        check(ok && std::abs(e.p.value("mix") - 80) < 0.6, "damaged knobs load as something playable");
        one.deleteFile();
    }
    {
        const auto dir = juce::File(KIT_PLUGIN_DIR).getChildFile("build/tmp/presets");
        dir.deleteRecursively();
        Rig a;
        a.set("mix", 30);
        const auto &all = presets::all();
        // Named like a built-in one, which must not confuse the arrows.
        bool ok = a.p.savePreset(dir.getChildFile(all[0].pattern.name + ".clutch"));
        dir.getChildFile("M damaged.clutch").replaceWithText("no preset");
        ok &= a.p.savePreset(dir.getChildFile("Z last.clutch"));
        a.p.loadPreset(all.back().pattern);
        std::unique_ptr<juce::AudioProcessorEditor> own(a.p.createEditor());
        auto &bar = *kit::find<ui::PresetBar>(*own);
        bar.folder = dir;
        auto after = [&](juce::TextButton &arrow) {
            arrow.onClick();
            return a.p.pattern();
        };
        ok &= after(bar.next).note == rhp::savedByUser && a.p.pattern().name == all[0].pattern.name;
        ok &= after(bar.next).name == "Z last";
        ok &= after(bar.next) == all[0].pattern;
        ok &= after(bar.prev).name == "Z last";
        ok &= after(bar.prev).note == rhp::savedByUser;
        ok &= after(bar.prev) == all.back().pattern;
        check(ok, "the arrows go through your own presets too, and skip a damaged one");
        dir.deleteRecursively();
    }
    Rig r;
    std::unique_ptr<juce::AudioProcessorEditor> base(r.p.createEditor());
    auto &ed = dynamic_cast<ClutchEditor &>(*base);
    auto &t = ed.curveForTest(false);
    auto &v = ed.curveForTest(true);
    ed.tick();
    {
        bool ok = true;
        auto &body = *t.getParentComponent();
        for (auto *c : body.getChildren()) {
            ok &= body.getLocalBounds().contains(c->getBounds()) && !c->getBounds().isEmpty();
            for (auto *d : body.getChildren())
                ok &= c == d || !c->getBounds().intersects(d->getBounds());
        }
        check(ok, "every control is inside the window, and none overlap");
    }
    repaints(ed, 0.2);
    check(repaints(ed, 0.5) == 0, "it does not redraw while nothing changes");
    {
        auto playing = beat(0.3);
        r.run(playing);
        check(repaints(ed, 0.2) > 0, "it redraws when something does");
        r.head.playing = false;
        r.run(playing);
        r.head.playing = true;
        r.head.ppq = 0;
        r.p.reset();
    }
    auto points = [&](bool vol) {
        const auto q = r.p.pattern();
        return vol ? q.volume.points : q.time.points;
    };
    auto dragTo = [&](CurveView &c, juce::Point<float> a, juce::Point<float> b) { drag(c, a, b); };
    click(t, t.at(0.51, 0.49));
    auto q = points(false);
    check(q.size() == 3 && std::abs(q[1].x - 0.5) < 1e-6 && std::abs(q[1].y - 0.5) < 1e-3,
          "click adds a point on the grid");
    dragTo(t, t.at(1, 0), t.at(1, 0.74));
    q = points(false);
    check(q.size() == 3 && std::abs(q[2].y - 0.75) < 0.002,
          "dragging the last point snaps to half speed (" + juce::String(1 - (q[2].y - q[1].y) / 0.5, 3) + "x)");
    dragTo(t, t.at(0.75, 0.625), t.at(0.75, 0.75));
    {
        const double mid = r.p.pattern().time.valueAt(0.75);
        check(mid > 0.65 && mid < 0.75, "dragging a line down bends it down (" + juce::String(mid, 3) + ", was 0.625)");
    }
    click(t, t.at(0.5, 0.5), 1);
    click(t, t.at(0.5, 0.5), 2);
    t.mouseDoubleClick(mouse(t, t.at(0.5, 0.5), t.at(0.5, 0.5), 2));
    check(points(false).size() == 2, "double-click deletes a point");
    int undone = 0;
    while (r.p.canUndo() && undone < 20) {
        r.p.undo();
        ++undone;
    }
    check(r.p.pattern() == Pattern(), "undo goes all the way back (" + juce::String(undone) + " steps)");
    r.p.redo();
    check(points(false).size() == 3, "redo brings the first point back");
    r.p.undo();
    ed.tick();
    r.p.set("mix", 40);
    r.p.checkpoint();
    r.p.setPattern(preset("Boomerang"));
    r.p.undo();
    check(r.p.pattern() == Pattern() && std::abs(r.p.value("mix") - 40) < 0.6,
          "undo takes back a preset, not the knob");
    r.p.undo();
    check(std::abs(r.p.value("mix") - 100) < 0.6, "and then the knob");
    ed.toolsForTest().mode = Tools::Paint;
    dragTo(v, v.at(0.03, 0.02), v.at(0.22, 0.02));
    check(std::abs(r.p.pattern().volume.valueAt(0.1)) < 1e-6 && r.p.pattern().volume.valueAt(0.3) == 1,
          "painting makes volume steps");
    ed.toolsForTest().mode = Tools::Select;
    dragTo(v, v.at(0, 0.5), v.at(0.5, 0.5));
    v.repeat();
    check(std::abs(r.p.pattern().volume.valueAt(0.6)) < 1e-6 && r.p.pattern().volume.valueAt(0.8) == 1,
          "select and repeat copies to the right");
    v.clear();
    v.clearSelection();
    v.clear();
    check(r.p.pattern().volume.isFlatAt(1), "clear makes it flat");
    ed.toolsForTest().mode = Tools::Points;
    ed.loadForTest(0);
    ed.tick();
    check(r.p.pattern().name == "Half-Time 1 Bar", "a preset loads");
    t.setBars(2);
    check(std::abs(r.p.pattern().time.points.back().y - 0.5) < 1e-9, "changing the length keeps the speed");
    juce::Random rnd(5);
    for (int i = 0; i < 4000; ++i) {
        auto &c = rnd.nextBool() ? t : v;
        ed.toolsForTest().mode = (Tools::Mode)rnd.nextInt(3);
        const auto a = c.at(rnd.nextDouble() * 1.1 - 0.05, rnd.nextDouble()),
                   b = c.at(rnd.nextDouble() * 1.1 - 0.05, rnd.nextDouble());
        switch (rnd.nextInt(10)) {
        case 0:
            click(c, a);
            break;
        case 1:
            c.mirror();
            break;
        case 2:
            c.flip();
            break;
        case 3:
            c.copy();
            break;
        case 4:
            c.paste();
            break;
        case 5:
            c.repeat();
            break;
        case 6:
            click(c, a, 2);
            c.mouseDoubleClick(mouse(c, a, a, 2));
            break;
        case 7:
            if (rnd.nextInt(9) == 0)
                c.clear();
            else
                r.p.undo();
            break;
        default:
            dragTo(c, a, b);
        }
        if (i % 50 == 0)
            ed.tick();
    }
    {
        bool ok = true;
        const auto s = r.p.pattern();
        for (auto *c : {&s.time, &s.volume}) {
            ok &= c->points.front().x == 0 && c->points.back().x == 1;
            for (size_t i = 0; i < c->points.size(); ++i)
                ok &= c->points[i].y >= -1e-9 && c->points[i].y <= 2.0001 &&
                      (i == 0 || c->points[i].x >= c->points[i - 1].x);
        }
        check(ok, "4000 random mouse actions leave valid curves");
    }
}

static void cpu() {
    std::cout << "CPU\n";
    for (auto *n : {"Half-Time 1 Bar", "Octave Up", "Scribble Scratch", "Stutter 1/32"}) {
        auto b = beat(20);
        Rig r;
        r.use(preset(n));
        r.set("lows", 120);
        const double pc = cpuPercent(20, [&] { r.run(b, 256); });
        check(pc < 5, juce::String(n) + ": " + juce::String(pc, 2) + " % of one core");
    }
}

static Saved<ClutchProcessor> savedProjects() {
    using P = ClutchProcessor;
    Saved<P> s;
    s.examples["changed"] = [](P &p) {
        scramble(p);
        auto drawn = preset("Seasick Tape");
        drawn.name = "Mine";
        drawn.edited = true;
        drawn.volume = preset("Glitch Bar A").volume;
        drawn.volumeBars = 0.5;
        p.setPattern(drawn);
    };
    s.examples["patterns"] = [](P &p) {
        p.setPattern(preset("Stutter 1/16"), 0);
        p.setPattern(preset("Seasick Tape"), 3);
        p.setPattern(preset("Glitch Bar A"), 7);
        p.select(3);
    };
    s.examples["own preset"] = [](P &p) {
        const auto f = juce::File(KIT_PLUGIN_DIR).getChildFile("build/tmp/Own.clutch");
        p.setPattern(preset("Boomerang"));
        p.set("mix", 30);
        p.set("time", 0);
        p.savePreset(f);
        f.deleteFile();
    };
    s.examples["preset"] = [](P &p) { p.setPattern(preset("Broken CD")); };
    s.more = [](P &p) {
        juce::StringArray lines;
        auto add = [&](const juce::String &name, const Pattern &q) {
            const auto t = q.save();
            for (int i = 0; i < t.getNumProperties(); ++i)
                lines.add(name + "." + t.getPropertyName(i) + " " + t.getProperty(t.getPropertyName(i)).toString());
        };
        add("pattern", p.pattern());
        for (int i = 0; i < Bank::size; ++i)
            add("pattern" + juce::String(i + 1), p.pattern(i));
        lines.add("edited " + juce::String((int)p.edited()));
        return lines;
    };
    return s;
}
static void saved() { savedProjects().test(); }

int main(int argc, char **argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::String what = argc > 1 ? argv[1] : "all";
    if (what == "save") // save <version>: see Common/Kit/Saved.h
        return savedProjects().write(argc > 2 ? argv[2] : "");
    if (what == "snapshot") { // snapshot <folder> <preset>: a picture of the window with the demo beat playing
        const juce::File dir(argc > 2 ? juce::String(argv[2]) : juce::String(KIT_PLUGIN_DIR) + "/Previews");
        const juce::String name = argc > 3 ? argv[3] : "Glitch Bar A";
        Rig r(fs, 140);
        r.use(preset(name));
        r.p.setPattern(preset("Stutter 1/16"), 1);
        r.p.setPattern(preset("Half-Time 1 Bar"), 2);
        std::unique_ptr<juce::AudioProcessorEditor> ed(r.p.createEditor());
        auto b = beat(12.2, 140);
        r.run(b, 400);
        dynamic_cast<ClutchEditor &>(*ed).tick();
        std::cout << savePng(snapshot(*ed), dir.getChildFile("Clutch - " + name.replaceCharacter('/', '-') + ".png"))
                         .getFullPathName()
                  << "\n";
        return fails;
    }
    if (argc > 2)
        share = Share::parse(argv[2]);
    for (auto [n, f] : {std::pair{"curves", &curves},
                        {"engine", engine},
                        {"slots", slots},
                        {"lows", keepLows},
                        {"restarts", restarts},
                        {"position", position},
                        {"presets", presetChecks},
                        {"sound", presetSound},
                        {"plugin", plugin},
                        {"saved", saved},
                        {"cpu", cpu}})
        if (what == "all" || what == n)
            f();
    return summary();
}
