// Plays a sound file through the plugin, writes the result, and reports what changed, with a picture.
// Built for each plugin as <Plugin>Render by plugin_kit() in ../PluginKit.cmake. Run it through the plugin's render.sh.
// An optional Tests/KitHooks.h in the plugin lets it list and load built-in presets (see ../../CLAUDE.md).
#include "Kit.h"
#if __has_include("KitHooks.h")
#include "KitHooks.h"
#define KIT_HAS_PRESETS 1
#endif

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter();

using kit::Buf;
static const char *usage = R"(Usage (through the plugin's render.sh):
  render.sh <in> [options]        play a file through the plugin; writes the result, a report and a picture
  render.sh sweep <in> [options]  the same for every built-in preset, plus a table
  render.sh compare <a> <b>       report and picture for two files you already have (e.g. your master vs a reference)
  render.sh presets               list built-in presets
  render.sh params                list parameters: ID, range, default
<in> is a WAV, AIFF or FLAC file, or demo:music / demo:beat / demo:sweep / demo:noise / demo:voice.
Options:
  --preset NAME      a built-in preset
  --set ID=VALUE     a parameter in its own units (dB, %, Hz) or as text for choices; repeat for more
  --state FILE       load a saved plugin state first
  --bpm N            tempo the plugin sees (120)
  --block N          block size (512)
  --tail SEC         silence played after the input, so tails ring out (1)
  --seconds N        length of a demo input (16)
  --out FILE         where to write (default: <plugin>/Renders/<input> - <preset>.wav)
  --float            32-bit float WAV instead of 24-bit, keeps anything over 0 dBFS
  --no-picture       skip the PNG
)";

struct Options {
    juce::String preset, out;
    juce::StringArray sets;
    juce::File state;
    double bpm = 120, tail = 1, seconds = 16;
    int block = 512;
    bool floatOut = false, picture = true;
};

static juce::File pluginDir() { return juce::File(KIT_PLUGIN_DIR); }

static Buf load(const juce::String &what, double &rate, double seconds) {
    rate = 48000;
    if (what == "demo:music")
        return kit::music(rate, seconds, 0.5f);
    if (what == "demo:beat")
        return kit::beat(seconds);
    if (what == "demo:sweep")
        return kit::sweep(20, 20000, seconds, 0.5f);
    if (what == "demo:noise")
        return kit::noise(seconds, 0.25f);
    if (what == "demo:voice")
        return kit::voice({60, 62, 64, 67, 65, 64, 62, 60}, seconds / 8, rate, true, 0.2);
    const auto f = juce::File::getCurrentWorkingDirectory().getChildFile(what);
    auto b = kit::readAudio(f, rate);
    if (b.getNumSamples() == 0) {
        std::cerr << "Cannot read " << f.getFullPathName() << "\n";
        return b;
    }
    if (b.getNumChannels() == 1) {
        Buf s(2, b.getNumSamples());
        s.copyFrom(0, 0, b, 0, 0, b.getNumSamples());
        s.copyFrom(1, 0, b, 0, 0, b.getNumSamples());
        return s;
    }
    if (b.getNumChannels() > 2)
        b.setSize(2, b.getNumSamples(), true);
    return b;
}
static juce::String nameOf(const juce::String &what) {
    return what.startsWith("demo:")
               ? "Demo " + what.fromFirstOccurrenceOf(":", false, false)
               : juce::File::getCurrentWorkingDirectory().getChildFile(what).getFileNameWithoutExtension();
}

// ------------------------------------------------------------ report
struct Stats {
    kit::Loudness lufs;
    double truePeak = 0, peak = 0, rms = 0, corr = 1, side = -100;
    std::vector<double> spec, bands;
    static constexpr double edges[] = {20, 60, 250, 800, 2500, 6000, 20000};
    static inline const char *bandNames[] = {"Sub 20-60",     "Bass 60-250",     "Low mids 250-800",
                                             "Mids 800-2.5k", "Presence 2.5-6k", "Air 6k-20k"};
};
static Stats measure(const Buf &b, double rate) {
    Stats s;
    s.lufs = kit::loudness(b, rate);
    s.truePeak = kit::truePeakDb(b);
    s.peak = kit::peakDb(b);
    double sq = 0;
    for (int c = 0; c < b.getNumChannels(); ++c)
        sq += std::pow(b.getRMSLevel(c, 0, b.getNumSamples()), 2);
    s.rms = kit::db(std::sqrt(sq / b.getNumChannels()));
    std::tie(s.corr, s.side) = kit::stereo(b);
    s.spec = kit::spectrum(b);
    double total = 0;
    for (int i = 0; i < 6; ++i) {
        s.bands.push_back(kit::bandDb(s.spec, rate, Stats::edges[i], Stats::edges[i + 1]));
        total += std::pow(10.0, s.bands.back() / 10);
    }
    for (auto &v : s.bands)
        v -= 10 * std::log10(total + 1e-30); // balance: each band against the whole
    return s;
}
static juce::String num(double v, int places = 1) {
    return v <= -99 ? juce::String("-inf") : places == 0 ? juce::String(juce::roundToInt(v)) : juce::String(v, places);
}
static juce::String report(const Stats &a, const Stats *b, const juce::String &left, const juce::String &right) {
    juce::String r;
    auto line = [&](const juce::String &what, double x, double y, int places = 1) {
        r << what.paddedRight(' ', 26) << num(x, places).paddedLeft(' ', 9);
        if (b) {
            r << num(y, places).paddedLeft(' ', 10);
            const double d = y - x;
            r << ((d >= 0 ? "+" : "") + num(d, places)).paddedLeft(' ', 10);
        }
        r << "\n";
    };
    r << juce::String().paddedRight(' ', 26) << left.substring(0, 9).paddedLeft(' ', 9);
    if (b)
        r << right.substring(0, 10).paddedLeft(' ', 10) << juce::String("change").paddedLeft(' ', 10);
    r << "\n";
    line("Loudness (LUFS)", a.lufs.integrated, b ? b->lufs.integrated : 0);
    line("Short-term max (LUFS)", a.lufs.shortTermMax, b ? b->lufs.shortTermMax : 0);
    line("True peak (dBTP)", a.truePeak, b ? b->truePeak : 0, 2);
    line("Peak (dBFS)", a.peak, b ? b->peak : 0, 2);
    line("Peak to loudness (PLR)", a.truePeak - a.lufs.integrated, b ? b->truePeak - b->lufs.integrated : 0);
    line("Crest, peak to RMS (dB)", a.peak - a.rms, b ? b->peak - b->rms : 0);
    line("Stereo correlation", a.corr, b ? b->corr : 0, 2);
    line("Side vs mid (dB)", a.side, b ? b->side : 0);
    r << "Balance, each band against the whole (dB):\n";
    for (int i = 0; i < 6; ++i)
        line(juce::String("  ") + Stats::bandNames[i], a.bands[(size_t)i], b ? b->bands[(size_t)i] : 0);
    return r;
}

// ------------------------------------------------------------ picture: spectrum on top, waveform below. Grey = before,
// cyan = after.
static juce::Image picture(const Buf &a, const Stats &sa, const Buf *b, const Stats *sb, double rate,
                           const juce::String &title, const juce::String &text) {
    const int W = 1600, H = 1150;
    juce::Image im(juce::Image::RGB, W, H, true);
    juce::Graphics g(im);
    g.fillAll(juce::Colours::black);
    const auto grey = juce::Colour(0xff8a8a8a), cyan = juce::Colour(0xff00e5ff), dim = juce::Colour(0xff262626);
    auto font = [](float h) {
        return juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), h, juce::Font::plain);
    };
    g.setColour(juce::Colours::white);
    g.setFont(font(20));
    g.drawText(title, 30, 16, W - 60, 28, juce::Justification::left);
    g.setFont(font(13));
    g.setColour(grey);
    g.drawText("grey = before", W - 330, 20, 140, 20, juce::Justification::right);
    if (b) {
        g.setColour(cyan);
        g.drawText("cyan = after", W - 180, 20, 150, 20, juce::Justification::right);
    }

    // Spectrum, 1/6-octave smoothing, 20 Hz to 20 kHz.
    const juce::Rectangle<float> sp(70, 60, W - 100, 420);
    const double binHz = rate / ((double)(sa.spec.size() - 1) * 2);
    auto smooth = [&](const std::vector<double> &s,
                      double f) // where bins are wider than the band, interpolate between them instead
    {
        double p = 0;
        int n = 0;
        for (size_t k = (size_t)std::max(1.0, std::ceil(f * 0.944 / binHz));
             k < s.size() && (double)k * binHz <= f * 1.059; ++k, ++n)
            p += std::pow(10.0, s[k] / 10);
        if (n >= 3)
            return 10 * std::log10(p / n + 1e-30);
        const double at = juce::jlimit(1.0, (double)s.size() - 2, f / binHz);
        const size_t k = (size_t)at;
        const double u = at - (double)k;
        return s[k] * (1 - u) + s[k + 1] * u;
    };
    std::vector<double> ca, cb;
    double top = -200;
    for (int x = 0; x < (int)sp.getWidth(); ++x) {
        const double f = 20 * std::pow(1000.0, x / (double)sp.getWidth());
        ca.push_back(smooth(sa.spec, f));
        top = std::max(top, ca.back());
        if (b) {
            cb.push_back(smooth(sb->spec, f));
            top = std::max(top, cb.back());
        }
    }
    top = std::ceil((top + 3) / 6) * 6;
    const double range = 78;
    auto yOf = [&](double d) { return sp.getY() + (float)juce::jlimit(0.0, 1.0, (top - d) / range) * sp.getHeight(); };
    g.setFont(font(12));
    for (double f : {20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0}) {
        const float x = sp.getX() + (float)(std::log(f / 20) / std::log(1000.0)) * sp.getWidth();
        g.setColour(dim);
        g.drawVerticalLine((int)x, sp.getY(), sp.getBottom());
        g.setColour(grey);
        g.drawText(f >= 1000 ? juce::String(f / 1000, 0) + "k" : juce::String(f, 0), (int)x - 30,
                   (int)sp.getBottom() + 4, 60, 16, juce::Justification::centred);
    }
    for (double d = top; d >= top - range; d -= 12) {
        const float y = yOf(d);
        g.setColour(dim);
        g.drawHorizontalLine((int)y, sp.getX(), sp.getRight());
        g.setColour(grey);
        g.drawText(juce::String(d, 0), 10, (int)y - 8, 52, 16, juce::Justification::right);
    }
    auto curve = [&](const std::vector<double> &c, juce::Colour col, float w) {
        juce::Path p;
        for (size_t x = 0; x < c.size(); ++x) {
            const float px = sp.getX() + (float)x, py = yOf(c[x]);
            if (x == 0)
                p.startNewSubPath(px, py);
            else
                p.lineTo(px, py);
        }
        g.setColour(col);
        g.strokePath(p, juce::PathStrokeType(w));
    };
    curve(ca, grey, 1.6f);
    if (b)
        curve(cb, cyan, 1.6f);
    g.setColour(grey);
    g.drawText("dB", 10, (int)sp.getY() - 22, 52, 16, juce::Justification::right);

    // Waveform: peak per column, both channels, with the same scale for both.
    const juce::Rectangle<float> wv(70, 530, W - 100, 260);
    const int len = std::max(a.getNumSamples(), b ? b->getNumSamples() : 0);
    g.setColour(dim);
    g.drawHorizontalLine((int)wv.getCentreY(), wv.getX(), wv.getRight());
    for (double d : {-6.0, -12.0}) {
        const float h = (float)std::pow(10.0, d / 20) * wv.getHeight() / 2;
        g.drawHorizontalLine((int)(wv.getCentreY() - h), wv.getX(), wv.getRight());
        g.drawHorizontalLine((int)(wv.getCentreY() + h), wv.getX(), wv.getRight());
    }
    g.setColour(grey);
    g.drawText("0 dBFS", 0, (int)wv.getY() - 8, 64, 16, juce::Justification::right);
    g.drawText("-6", 0, (int)(wv.getCentreY() - 0.5f * wv.getHeight() / 2) - 8, 64, 16, juce::Justification::right);
    auto wave = [&](const Buf &x, juce::Colour col) {
        g.setColour(col);
        for (int px = 0; px < (int)wv.getWidth(); ++px) {
            const int s0 = (int)((double)px / wv.getWidth() * len),
                      s1 = std::min(x.getNumSamples(), (int)((double)(px + 1) / wv.getWidth() * len));
            if (s1 <= s0)
                continue;
            float lo = 0, hi = 0;
            for (int c = 0; c < x.getNumChannels(); ++c) {
                const auto r = x.findMinMax(c, s0, s1 - s0);
                lo = std::min(lo, r.getStart());
                hi = std::max(hi, r.getEnd());
            }
            g.drawVerticalLine((int)wv.getX() + px, wv.getCentreY() - juce::jmin(1.f, hi) * wv.getHeight() / 2,
                               wv.getCentreY() - juce::jmax(-1.f, lo) * wv.getHeight() / 2 + 1);
        }
    };
    wave(a, grey.withAlpha(0.9f));
    if (b)
        wave(*b, cyan.withAlpha(0.55f));
    g.setColour(grey);
    for (int s = 0; s <= (int)(len / rate); s += std::max(1, (int)(len / rate / 10))) {
        const float x = wv.getX() + (float)(s * rate / len) * wv.getWidth();
        g.drawText(juce::String(s) + " s", (int)x - 30, (int)wv.getBottom() + 4, 60, 16, juce::Justification::centred);
    }

    g.setColour(juce::Colours::white);
    g.setFont(font(14));
    int y = 830;
    for (auto &l : juce::StringArray::fromLines(text)) {
        g.drawText(l, 70, y, W - 100, 18, juce::Justification::left);
        y += 18;
    }
    return im;
}

// ------------------------------------------------------------ rendering
[[maybe_unused]] static int presetIndex(const juce::String &name) {
#if KIT_HAS_PRESETS
    const auto all = kit::hooks::presets();
    for (int i = 0; i < all.size(); ++i)
        if (all[i].equalsIgnoreCase(name))
            return i;
#endif
    juce::ignoreUnused(name);
    return -1;
}
static bool render(const Buf &in, double rate, const Options &o, Buf &out, int &latency, juce::String &error) {
    kit::Host<juce::AudioProcessor> h(std::unique_ptr<juce::AudioProcessor>(createPluginFilter()), rate, o.block,
                                      false);
    h.head.bpm = o.bpm;
    kit::layout(h.p, juce::AudioChannelSet::stereo());
    if (o.state != juce::File()) {
        juce::MemoryBlock mb;
        if (!o.state.loadFileAsData(mb)) {
            error = "Cannot read state " + o.state.getFullPathName();
            return false;
        }
        h.p.setStateInformation(mb.getData(), (int)mb.getSize());
    }
    if (o.preset.isNotEmpty()) {
#if KIT_HAS_PRESETS
        if (presetIndex(o.preset) < 0 || !kit::hooks::loadPreset(h.p, kit::hooks::presets()[presetIndex(o.preset)])) {
            error = "No preset \"" + o.preset + "\". Try: render.sh presets";
            return false;
        }
#else
        error = "This plugin has no Tests/KitHooks.h, so render cannot load presets";
        return false;
#endif
    }
    for (auto &s : o.sets) {
        const auto id = s.upToFirstOccurrenceOf("=", false, false).trim(),
                   v = s.fromFirstOccurrenceOf("=", false, false).trim();
        auto *q = kit::param(h.p, id);
        if (q == nullptr) {
            error = "No parameter \"" + id + "\". Try: render.sh params";
            return false;
        }
        const bool numeric = v.containsOnly("0123456789.-+eE") && v.isNotEmpty();
        q->setValueNotifyingHost(numeric ? q->convertTo0to1(v.getFloatValue()) : q->getValueForText(v));
    }
    h.prepare();
    latency = h.p.getLatencySamples();
    const int len = in.getNumSamples() + (int)(o.tail * rate);
    Buf work(2, len + latency);
    work.clear();
    for (int c = 0; c < 2; ++c)
        work.copyFrom(c, 0, in, c, 0, in.getNumSamples());
    h.run(work, o.block);
    out.setSize(2, len);
    for (int c = 0; c < 2; ++c)
        out.copyFrom(c, 0, work, c, latency, len);
    bool finite = true;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < len; ++i)
            finite &= std::isfinite(out.getSample(c, i));
    if (!finite) {
        error = "The plugin produced NaN or infinity";
        return false;
    }
    return true;
}
static juce::String describe(const Options &o) {
    juce::String s;
    if (o.preset.isNotEmpty())
        s << o.preset;
    for (auto &x : o.sets)
        s << (s.isEmpty() ? "" : ", ") << x;
    return s.isEmpty() ? juce::String("defaults") : s;
}

int main(int argc, char **argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add(argv[i]);
    if (args.isEmpty() || args[0] == "-h" || args[0] == "--help") {
        std::cout << usage;
        return args.isEmpty() ? 1 : 0;
    }
    std::unique_ptr<juce::AudioProcessor> probe(createPluginFilter());
    const juce::String plugin = probe->getName();

    if (args[0] == "params") {
        for (auto *q : probe->getParameters())
            if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q)) {
                const auto &rg = r->getNormalisableRange();
                std::cout << r->getParameterID().paddedRight(' ', 16) << r->getName(40).paddedRight(' ', 22)
                          << juce::String(rg.start, 2) << " to " << juce::String(rg.end, 2) << " " << r->getLabel()
                          << ", default " << r->getText(r->getDefaultValue(), 20)
                          << (r->getNumSteps() < 30 && r->getNumSteps() > 1
                                  ? "  (choices: " + r->getAllValueStrings().joinIntoString(", ") + ")"
                                  : juce::String())
                          << "\n";
            }
        return 0;
    }
    if (args[0] == "presets") {
#if KIT_HAS_PRESETS
        for (auto &n : kit::hooks::presets())
            std::cout << n << "\n";
        return 0;
#else
        std::cout << plugin << " has no Tests/KitHooks.h, so no presets are listed.\n";
        return 1;
#endif
    }
    if (args[0] == "compare") {
        if (args.size() < 3) {
            std::cout << usage;
            return 1;
        }
        double ra = 0, rb = 0;
        const auto fa = juce::File::getCurrentWorkingDirectory().getChildFile(args[1]),
                   fb = juce::File::getCurrentWorkingDirectory().getChildFile(args[2]);
        auto a = load(args[1], ra, 16), b = load(args[2], rb, 16);
        if (a.getNumSamples() == 0 || b.getNumSamples() == 0)
            return 1;
        if (!juce::exactlyEqual(ra, rb))
            std::cout << "Note: sample rates differ (" << ra << " vs " << rb
                      << "); spectra are each in Hz, so they still line up.\n";
        const auto sa = measure(a, ra), sb = measure(b, rb);
        const auto text = report(sa, &sb, "A", "B");
        std::cout << "A = " << fa.getFileName() << "\nB = " << fb.getFileName() << "\n" << text;
        const auto png = pluginDir().getChildFile("Renders").getChildFile(fa.getFileNameWithoutExtension() + " vs " +
                                                                          fb.getFileNameWithoutExtension() + ".png");
        kit::savePng(picture(a, sa, &b, &sb, ra,
                             "A: " + fa.getFileName() + "   B: " + fb.getFileName() + "   (grey A, cyan B)", text),
                     png);
        std::cout << png.getFullPathName() << "\n";
        return 0;
    }
    const bool sweep = args[0] == "sweep";
    if (sweep)
        args.remove(0);
    if (args.isEmpty()) {
        std::cout << usage;
        return 1;
    }
    Options o;
    const juce::String input = args[0];
    for (int i = 1; i < args.size(); ++i) {
        const auto &a = args[i];
        auto next = [&] { return i + 1 < args.size() ? args[++i] : juce::String(); };
        if (a == "--preset")
            o.preset = next();
        else if (a == "--set")
            o.sets.add(next());
        else if (a == "--state")
            o.state = juce::File::getCurrentWorkingDirectory().getChildFile(next());
        else if (a == "--bpm")
            o.bpm = next().getDoubleValue();
        else if (a == "--block")
            o.block = juce::jmax(1, next().getIntValue());
        else if (a == "--tail")
            o.tail = next().getDoubleValue();
        else if (a == "--seconds")
            o.seconds = next().getDoubleValue();
        else if (a == "--out")
            o.out = next();
        else if (a == "--float")
            o.floatOut = true;
        else if (a == "--no-picture")
            o.picture = false;
        else {
            std::cout << "Unknown option " << a << "\n" << usage;
            return 1;
        }
    }
    double rate = 0;
    const auto in = load(input, rate, o.seconds);
    if (in.getNumSamples() == 0)
        return 1;
    const auto inStats = measure(in, rate);
    const auto base = nameOf(input);

    if (!sweep) {
        Buf out;
        int lat = 0;
        juce::String err;
        if (!render(in, rate, o, out, lat, err)) {
            std::cout << err << "\n";
            return 1;
        }
        const auto f = o.out.isNotEmpty() ? juce::File::getCurrentWorkingDirectory().getChildFile(o.out)
                                          : pluginDir().getChildFile("Renders").getChildFile(
                                                juce::File::createLegalFileName(base + " - " + describe(o)) + ".wav");
        if (!kit::writeWav(out, rate, f, o.floatOut ? 32 : 24)) {
            std::cout << "Cannot write " << f.getFullPathName() << "\n";
            return 1;
        }
        Buf trimmed(2, in.getNumSamples());
        for (int c = 0; c < 2; ++c)
            trimmed.copyFrom(c, 0, out, c, 0, in.getNumSamples()); // judge the same stretch of music as the input
        const auto outStats = measure(trimmed, rate);
        const auto text = report(inStats, &outStats, "input", "output");
        std::cout << plugin << ", " << describe(o) << " (" << juce::String(rate / 1000, 1) << " kHz, latency " << lat
                  << " samples, compensated)\n"
                  << text << f.getFullPathName() << "\n";
        if (!o.floatOut && outStats.peak > 0)
            std::cout << "Note: output goes over 0 dBFS and was clipped in the 24-bit file. Use --float to keep it.\n";
        if (o.picture)
            std::cout << kit::savePng(picture(in, inStats, &out, &outStats, rate,
                                              plugin + ": " + base + ", " + describe(o), text),
                                      f.withFileExtension("png"))
                             .getFullPathName()
                      << "\n";
        return 0;
    }
#if KIT_HAS_PRESETS
    const auto dir = pluginDir().getChildFile("Renders").getChildFile(
        juce::File::createLegalFileName(base + " through every preset"));
    dir.createDirectory();
    juce::String table;
    table << juce::String("Preset").paddedRight(' ', 28)
          << "  LUFS   dBTP    PLR   Corr   Side   Biggest balance change\n";
    table << juce::String("(input)").paddedRight(' ', 28) << num(inStats.lufs.integrated).paddedLeft(' ', 6)
          << num(inStats.truePeak).paddedLeft(' ', 7)
          << num(inStats.truePeak - inStats.lufs.integrated).paddedLeft(' ', 7)
          << num(inStats.corr, 2).paddedLeft(' ', 7) << num(inStats.side, 0).paddedLeft(' ', 7) << "\n";
    for (auto &name : kit::hooks::presets()) {
        auto po = o;
        po.preset = name;
        Buf out;
        int lat = 0;
        juce::String err;
        if (!render(in, rate, po, out, lat, err)) {
            table << name << ": " << err << "\n";
            continue;
        }
        const auto f = dir.getChildFile(juce::File::createLegalFileName(name) + ".wav");
        kit::writeWav(out, rate, f, o.floatOut ? 32 : 24);
        Buf trimmed(2, in.getNumSamples());
        for (int c = 0; c < 2; ++c)
            trimmed.copyFrom(c, 0, out, c, 0, in.getNumSamples());
        const auto s = measure(trimmed, rate);
        int most = 0;
        for (int i = 1; i < 6; ++i)
            if (std::abs(s.bands[(size_t)i] - inStats.bands[(size_t)i]) >
                std::abs(s.bands[(size_t)most] - inStats.bands[(size_t)most]))
                most = i;
        const double d = s.bands[(size_t)most] - inStats.bands[(size_t)most];
        table << name.substring(0, 28).paddedRight(' ', 28) << num(s.lufs.integrated).paddedLeft(' ', 6)
              << num(s.truePeak).paddedLeft(' ', 7) << num(s.truePeak - s.lufs.integrated).paddedLeft(' ', 7)
              << num(s.corr, 2).paddedLeft(' ', 7) << num(s.side, 0).paddedLeft(' ', 7) << "   "
              << Stats::bandNames[most] << " " << (d >= 0 ? "+" : "") << num(d) << " dB\n";
        if (o.picture)
            kit::savePng(picture(in, inStats, &out, &s, rate, plugin + ": " + base + ", " + name,
                                 report(inStats, &s, "input", "output")),
                         f.withFileExtension("png"));
        std::cout << "." << std::flush;
    }
    dir.getChildFile("Summary.txt").replaceWithText(table);
    std::cout << "\n" << table << dir.getFullPathName() << "\n";
    return 0;
#else
    std::cout << plugin << " has no Tests/KitHooks.h, so it has no presets to sweep.\n";
    return 1;
#endif
}
