#include "../Source/PluginEditor.h"
#include "../Source/PluginProcessor.h"
#include "Kit.h"
#if __has_include("../../Lacquer/Source/Dsp.h") // the original, to prove the copied modules still sound the same
namespace lacquer {
#include "../../Lacquer/Source/Dsp.h"
}
#define HAVE_LACQUER 1
#endif

// Shared helpers, Common/Kit/Kit.h
using kit::Buf;
using kit::check;
using kit::errDb;
using kit::fails;
using kit::music;
using kit::truePeakDb;

static dsp::Engine &fresh(double fs) {
    static std::unique_ptr<dsp::Engine> e;
    e = std::make_unique<dsp::Engine>();
    e->prepare(fs);
    return *e;
}

static void go(dsp::Engine &e, Buf &b, const P::Values &v, int block = 512) {
    for (int i = 0; i < b.getNumSamples(); i += block)
        e.process(b.getWritePointer(0, i), b.getWritePointer(1, i), std::min(block, b.getNumSamples() - i), v,
                  dsp::defaultOrder());
}
static double toneGainDb(dsp::Engine &e, const P::Values &v, double f, double fs, float amp = 0.1f) {
    Buf b(2, (int)fs);
    for (int i = 0; i < b.getNumSamples(); ++i)
        for (int c = 0; c < 2; ++c)
            b.setSample(c, i, amp * (float)std::sin(2 * juce::MathConstants<double>::pi * f * i / fs));
    go(e, b, v);
    return 20 * std::log10(b.getRMSLevel(0, (int)fs / 2, (int)fs / 2) / (amp * std::sqrt(0.5)));
}

static juce::File tempFile(const juce::String &ext) {
    const auto d = juce::File(MAXQ_DIR).getChildFile("build/tmp");
    d.createDirectory();
    return d.getNonexistentChildFile("test", ext, false);
}
int main(int argc, char **argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const double fs = 48000;
    // usage: Max Q Tests [section|all] [screenshot dir]
    const juce::String sec = argc > 1 ? argv[1] : "all";
    auto want = [&](const juce::String &s) { return sec == "all" || sec == s; };
    auto allOn = [] {
        auto v = P::defaults();
        for (int m = 0; m < P::NumModules; ++m)
            v[(size_t)(P::mOn + m)] = 1;
        return v;
    };
    auto off = [] {
        auto v = P::defaults();
        v[P::mOn] = 0;
        return v;
    };
    if (sec == "snapshot") { // snapshot <folder> [preset|all] [page|all]: pictures of the window with demo music
                             // playing, no DAW needed. Page: main, assistant or a module name.
        const juce::File dir(argc > 2 ? juce::String(argv[2]) : juce::String("/tmp"));
        const juce::String wantPreset = argc > 3 ? argv[3] : "Everything", wantPage = argc > 4 ? argv[4] : "main";
        dir.createDirectory();
        auto song = music(fs, 8, 0.6f);
        juce::MidiBuffer mb;
        int made = 0;
        for (auto &name : MaxQProcessor::factoryNames())
            if (wantPreset == "all" || name.equalsIgnoreCase(wantPreset)) {
                MaxQProcessor p;
                p.setRateAndBufferSizeDetails(fs, 1600);
                p.prepareToPlay(fs, 1600);
                p.loadFactory(MaxQProcessor::factoryNames().indexOf(name));
                std::unique_ptr<juce::AudioProcessorEditor> base(p.createEditor());
                auto *ed = dynamic_cast<MaxQEditor *>(base.get());
                auto roll = [&](int from, int to) {
                    for (int k = from; k < to; ++k) {
                        Buf s(2, 1600);
                        for (int c = 0; c < 2; ++c)
                            s.copyFrom(c, 0, song, c, (k * 1600) % (song.getNumSamples() - 1600), 1600);
                        p.processBlock(s, mb);
                        ed->tick();
                    }
                };
                roll(0, 440);
                for (int m = -2; m < P::NumModules; ++m) {
                    const juce::String page = m == -2 ? "main" : m == -1 ? "assistant" : P::moduleNames[m];
                    if (wantPage != "all" && !page.equalsIgnoreCase(wantPage))
                        continue;
                    ed->showForTest(m);
                    roll(440, 452);
                    auto im = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.f);
                    const auto f = kit::savePng(im, dir.getChildFile("Max Q - " + name + " - " + page + ".png"));
                    std::cout << f.getFullPathName() << "\n";
                    ++made;
                }
            }
        if (!made)
            std::cout << "No preset or page by that name\n";
        return made ? 0 : 1;
    }
    if (want("transparency")) {
        std::cout << "Transparency\n";
        {
            auto src = music(fs, 4, 0.5f), b = src;
            auto &e = fresh(fs);
            go(e, b, off());
            const double d = errDb(src, b, e.total, 0);
            check(d < -140, "all modules off = delayed input (" + juce::String(d, 1) + " dB, latency " +
                                juce::String(e.total) + ")");
        }
        {
            auto src = music(fs, 4, 0.5f), b = src;
            auto v = allOn();
            v[P::gBypass] = 1;
            auto &e = fresh(fs);
            go(e, b, v);
            check(errDb(src, b, e.total, 0) < -140, "global bypass is bit-transparent");
        }
        for (int m = 0; m < P::NumModules; ++m) {
            auto v = off();
            v[(size_t)(P::mOn + m)] = 1;
            if (m == P::Stabilizer)
                v[P::stAmount] = 0;
            if (m == P::Maximizer)
                v[P::mxCeil] = 0;
            if (m == P::Rumble)
                v[P::rbAmount] = 0;
            if (m == P::OTT)
                v[P::otMix] = 0;
            if (m == P::Dynamics)
                for (int b = 0; b < 4; ++b)
                    v[(size_t)(P::dy0 + b * P::dyStride + P::dyRatio)] = 1;
            double worst = 0;
            for (double f : {40.0, 120.0, 900.0, 5000.0, 12000.0, 18000.0})
                worst = std::max(worst, std::abs(toneGainDb(fresh(fs), v, f, fs)));
            auto b = music(fs, 3, 0.3f);
            v[(size_t)(P::mDelta + m)] = 1;
            go(fresh(fs), b, v);
            const double d = 20 * std::log10(b.getRMSLevel(0, 48000, 96000) + 1e-12);
            check(worst < 0.15 && d < -90, juce::String(P::moduleNames[m]) + " neutral: response error " +
                                               juce::String(worst, 3) + " dB, delta " + juce::String(d, 0) + " dBFS");
        }
    }
    if (want("processing")) {
        std::cout << "Processing\n";
        {
            auto v = P::defaults();
            v[P::eq0 + 4 * P::eqStride + P::eqGain] = 6;
            const double g = toneGainDb(fresh(fs), v, 1100, fs);
            check(std::abs(g - 6) < 0.1, "EQ bell +6 dB measures " + juce::String(g, 2));
        }
        {
            auto v = P::defaults();
            v[P::eq0 + P::eqOn] = 1;
            v[P::eq0 + P::eqFreq] = 100;
            const double g = toneGainDb(fresh(fs), v, 50, fs);
            check(g < -22 && g > -27, "EQ low cut one octave down " + juce::String(g, 1) + " dB");
        }
        {
            auto v = off();
            v[P::mOn + P::DynEQ] = 1;
            v[P::deq0 + P::dqStride + P::dqRange] = -6;
            const double lo = toneGainDb(fresh(fs), v, 500, fs, 0.01f), hi = toneGainDb(fresh(fs), v, 500, fs, 0.7f);
            check(std::abs(lo) < 0.1 && std::abs(hi + 6) < 0.3,
                  "Dynamic EQ cuts only when loud (" + juce::String(lo, 2) + " / " + juce::String(hi, 2) + " dB)");
        }
        {
            auto v = off();
            v[P::mOn + P::Dynamics] = 1;
            v[P::dyX] = 30;
            v[P::dyX + 1] = 4000;
            v[P::dyX + 2] = 12000;
            const double g = toneGainDb(fresh(fs), v, 400, fs, 0.5012f);
            check(std::abs(g + 6) < 0.2, "Dynamics 2:1, 12 dB over gives " + juce::String(g, 2) + " dB");
        }
        {
            auto v = off();
            v[P::mOn + P::Imager] = 1;
            for (int b = 0; b < 4; ++b)
                v[(size_t)(P::igWidth + b)] = -100;
            auto b = music(fs, 2, 0.3f);
            go(fresh(fs), b, v);
            double d = 0;
            for (int i = 48000; i < 96000; ++i)
                d = std::max(d, (double)std::abs(b.getSample(0, i) - b.getSample(1, i)));
            check(d < 1e-5, "Imager -100% is mono");
        }
        for (int md = 0; md < 4; ++md) { // aliasing + harmonics: 9 kHz tone; harmonics above 24k must not fold back
            auto v = off();
            v[P::mOn + P::Saturator] = 1;
            v[P::exMode] = (float)md;
            for (int b = 0; b < 4; ++b)
                v[(size_t)(P::exAmt + b)] = 60;
            auto meas = [&](double f, std::initializer_list<double> at) {
                Buf b(2, 96000);
                for (int i = 0; i < 96000; ++i)
                    for (int c = 0; c < 2; ++c)
                        b.setSample(c, i, 0.4f * (float)std::sin(2 * juce::MathConstants<double>::pi * f * i / fs));
                go(fresh(fs), b, v);
                double w = 0;
                for (double q : at) {
                    std::complex<double> s = 0;
                    for (int i = 48000; i < 96000; ++i)
                        s += (double)b.getSample(0, i) *
                             std::polar(1.0, -2 * juce::MathConstants<double>::pi * q * i / fs);
                    w = std::max(w, std::abs(s) / 24000);
                }
                return 20 * std::log10(w / 0.4 + 1e-12);
            };
            const double al = meas(9000, {21000, 3000, 12000}), h = meas(1000, {2000, 3000});
            check(al < -55 && h > -50, "Saturator " + P::defs()[P::exMode].choices[md] + ": harmonics " +
                                           juce::String(h, 0) + " dBc, aliasing " + juce::String(al, 0) + " dBc");
        }
    }
    if (want("same")) {
#if HAVE_LACQUER
        std::cout << "Same sound as Lacquer\n";
        namespace lp = lacquer::P;
        MaxQProcessor pr;
        auto mq = pr.factory(MaxQProcessor::factoryNames().indexOf("Lacquer Hyperpop"));
        auto lv = lp::defaults();
        int found = 0;
        const int map[]{P::EQ,       P::DynEQ,     P::Stabilizer, P::LowEnd,   P::Impact,
                        P::Dynamics, P::Saturator, P::Imager,     P::Maximizer}; // Lacquer's module order
        for (int i = 0; i < lp::Count; ++i) {
            int at = -1;
            if (i >= lp::mOn && i < lp::mOn + lp::NumModules)
                at = P::mOn + map[i - lp::mOn];
            else if (i >= lp::mDelta && i < lp::mDelta + lp::NumModules)
                at = P::mDelta + map[i - lp::mDelta];
            else
                for (int k = 0; k < P::Count; ++k)
                    if (P::defs()[(size_t)k].id == lp::defs()[(size_t)i].id)
                        at = k;
            if (at >= 0) {
                lv[(size_t)i] = mq[(size_t)at];
                ++found;
            }
        }
        lv[lp::stTarget] = (float)lp::genres.indexOf("Hyperpop");
        auto a = music(fs, 8, 0.5f), b = a;
        auto &e = fresh(fs);
        go(e, a, mq);
        auto o = std::make_unique<lacquer::dsp::Engine>();
        o->prepare(fs);
        for (int i = 0; i < b.getNumSamples(); i += 512)
            o->process(b.getWritePointer(0, i), b.getWritePointer(1, i), std::min(512, b.getNumSamples() - i), lv,
                       lacquer::dsp::defaultOrder());
        const int shift = e.total - o->total;
        float worst = 0, start = 0;
        int last = 0; // the transient detector settles for a moment after power-up, and here it does so during 61
                      // samples of silence
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i + shift < a.getNumSamples(); ++i) {
                const float q = std::abs(a.getSample(c, i + shift) - b.getSample(c, i));
                (i < 48000 ? start : worst) = std::max(i < 48000 ? start : worst, q);
                if (q > 1e-5f)
                    last = std::max(last, i);
            }
        check(found == lp::Count && 20 * std::log10(worst + 1e-12) < -100,
              "Hyperpop matches Lacquer's: largest difference " + juce::String(20 * std::log10(worst + 1e-12), 0) +
                  " dBFS, " + juce::String(shift) +
                  " samples later (while starting up: " + juce::String(20 * std::log10(start + 1e-12), 0) +
                  " dBFS, gone after " + juce::String(last / 48.0, 0) + " ms)");
#else
        std::cout << "  skip Lacquer's source is not next to this folder\n";
#endif
    }
    if (want("new")) {
        std::cout << "Rumble\n";
        const double tau = 2 * juce::MathConstants<double>::pi;
        auto amp = [&](const Buf &b, double f, int from, int n) {
            std::complex<double> s = 0;
            for (int i = 0; i < n; ++i)
                s +=
                    (double)b.getSample(0, from + i) * (1 - std::cos(tau * i / n)) * std::polar(1.0, -tau * f * i / fs);
            return 2 * std::abs(s) / n;
        };
        auto dbr = [](double x) { return 20 * std::log10(x + 1e-12); };
        for (int side = 0; side < 2; ++side)
            for (int late = 0; late < 2; ++late) { // a 1 kHz tone throughout, bass only in the second half
                auto v = off();
                v[P::mOn + P::Rumble] = 1;
                v[P::rbSource] = (float)side;
                v[P::rbAmount] = 50;
                auto o = dsp::defaultOrder();
                if (late)
                    std::swap(o[P::Rumble], o[P::Clipper]);
                Buf b(2, 192000), k(1, 192000);
                for (int i = 0; i < 192000; ++i) {
                    const float bass = i >= 96000 ? 0.4f * (float)std::sin(tau * 50 * i / fs) : 0;
                    k.setSample(0, i, bass);
                    for (int c = 0; c < 2; ++c)
                        b.setSample(c, i, 0.1f * (float)std::sin(tau * 1000 * i / fs) + (side ? 0 : bass));
                }
                auto &e = fresh(fs);
                for (int i = 0; i < 192000; i += 500)
                    e.process(b.getWritePointer(0, i), b.getWritePointer(1, i), 500, v, o,
                              side ? k.getReadPointer(0, i) : nullptr);
                const double before = dbr(amp(b, 1000, 40000, 48000) / 0.1),
                             sb = dbr(amp(b, 1050, 130000, 48000) / amp(b, 1000, 130000, 48000)),
                             low = dbr(amp(b, 50, 130000, 48000) / 0.4);
                check(std::abs(before) < 0.05 && sb > -7.5 && sb < -4.5 && (side || std::abs(low) < 0.2),
                      juce::String(side ? "sidechain" : "own bass") + (late ? ", last in chain" : "") +
                          ": untouched without bass (" + juce::String(before, 2) + " dB), sidebands " +
                          juce::String(sb, 1) + " dB with it" +
                          (side ? "" : ", bass itself " + juce::String(low, 2) + " dB"));
            }
        { // sidechain timing: a click of bass must shake the same moment of the track wherever Rumble sits
            auto when = [&](bool late) {
                Buf out[2];
                int lat = 0;
                for (int pass = 0; pass < 2; ++pass) {
                    auto v = off();
                    v[P::mOn + P::Rumble] = 1;
                    v[P::rbSource] = 1;
                    v[P::rbAmount] = pass ? 100.f : 0.f;
                    auto o = dsp::defaultOrder();
                    if (late) {
                        const int m = o[P::Rumble];
                        for (size_t i = P::Rumble; i + 1 < o.size(); ++i)
                            o[i] = o[i + 1];
                        o.back() = m;
                    }
                    Buf b(2, 48000), k(1, 48000);
                    k.clear();
                    for (int i = 0; i < 48000; ++i) {
                        if (i >= 24000)
                            k.setSample(0, i, 0.5f);
                        for (int c = 0; c < 2; ++c)
                            b.setSample(c, i, 0.1f * (float)std::sin(tau * 3000 * i / fs));
                    }
                    auto &e = fresh(fs);
                    for (int i = 0; i < 48000; i += 480)
                        e.process(b.getWritePointer(0, i), b.getWritePointer(1, i), 480, v, o, k.getReadPointer(0, i));
                    out[pass] = b;
                    lat = e.total;
                }
                for (int i = 12000; i < 48000; ++i)
                    if (std::abs(out[1].getSample(0, i) - out[0].getSample(0, i)) > 0.02f)
                        return i - 24000 - lat;
                return -99999;
            };
            const int a = when(false), b = when(true);
            check(std::abs(a - b) <= 2 && a > 0 && a < 480, "sidechain stays in time: effect starts " +
                                                                juce::String(a / 48.0, 1) +
                                                                " ms after the bass, early or late in the chain");
        }
        for (int style :
             {0, 1}) { // how long the shake outlasts a short, sharp bass note, using the styles' own Rumble settings
            MaxQProcessor pr;
            const auto f = pr.factory(style);
            Buf out[2];
            int lat = 0;
            for (int pass = 0; pass < 2; ++pass) {
                auto v = off();
                v[P::mOn + P::Rumble] = 1;
                for (int i = P::rbSource; i <= P::rbRel; ++i)
                    v[(size_t)i] = f[(size_t)i];
                v[P::rbSource] = 1;
                if (!pass)
                    v[P::rbAmount] = 0;
                Buf b(2, 72000), k(1, 72000);
                k.clear();
                for (int i = 0; i < 72000; ++i) {
                    if (i >= 24000 && i < 31200)
                        k.setSample(0, i, 0.5f * (float)std::sin(tau * 50 * (i - 24000) / fs));
                    for (int c = 0; c < 2; ++c)
                        b.setSample(c, i, 0.1f * (float)std::sin(tau * 1000 * i / fs));
                }
                auto &e = fresh(fs);
                lat = e.total;
                for (int i = 0; i < 72000; i += 480)
                    e.process(b.getWritePointer(0, i), b.getWritePointer(1, i), 480, v, dsp::defaultOrder(),
                              k.getReadPointer(0, i));
                out[pass] = b;
            }
            int last = 0;
            for (int i = 31200; i < 72000; ++i)
                if (std::abs(out[1].getSample(0, i) - out[0].getSample(0, i)) > 0.01f)
                    last = i;
            const double ms = (last - 31200 - lat) / 48.0;
            check(ms < 110, pr.factoryNames()[style] + ": shake ends " + juce::String(ms, 0) +
                                " ms after a sharp bass note stops");
        }
        { // the Dynamics and Output lanes follow the sound
            auto b = music(fs, 3, 0.6f);
            auto v = allOn();
            for (int k = 0; k < 4; ++k) {
                v[(size_t)(P::dy0 + k * P::dyStride + P::dyRatio)] = 4;
                v[(size_t)(P::dy0 + k * P::dyStride + P::dyThr)] = -40;
            }
            auto &e = fresh(fs);
            go(e, b, v);
            float dyn = 0, out = 0;
            for (auto &q : e.tel.trace[dsp::Telemetry::trDyn])
                dyn = std::max(dyn, q.load());
            for (auto &q : e.tel.trace[dsp::Telemetry::trOut])
                out = std::max(out, q.load());
            check(dyn > 1 && out > 0.1f && out <= 1.001f, "Dynamics and Output lanes: up to " + juce::String(dyn, 1) +
                                                              " dB, peak " + juce::String(dsp::linToDb(out), 1) +
                                                              " dB");
        }
        { // a 60 ms break in the bass has to be plain to see in the main screen's traces
            MaxQProcessor pr;
            const auto f = pr.factory(0);
            auto v = off();
            v[P::mOn + P::Rumble] = 1;
            for (int i = P::rbSource; i <= P::rbRel; ++i)
                v[(size_t)i] = f[(size_t)i];
            v[P::rbSource] = 1;
            Buf b(2, 96000), k(1, 96000);
            for (int i = 0; i < 96000; ++i) {
                const bool gap = i >= 48000 && i < 50880;
                k.setSample(0, i, gap ? 0.f : 0.5f * (float)std::sin(tau * 50 * i / fs));
                for (int c = 0; c < 2; ++c)
                    b.setSample(c, i, 0.1f * (float)std::sin(tau * 1000 * i / fs));
            }
            auto &e = fresh(fs);
            const int p0 = e.tel.tracePos;
            for (int i = 0; i < 96000; i += 480)
                e.process(b.getWritePointer(0, i), b.getWritePointer(1, i), 480, v, dsp::defaultOrder(),
                          k.getReadPointer(0, i));
            using T = dsp::Telemetry;
            const int pos = e.tel.tracePos, steps = (pos - p0 + T::traceLen) % T::traceLen;
            auto at = [&](int tr, int i) { return e.tel.trace[(size_t)tr][(size_t)((p0 + i) % T::traceLen)].load(); };
            float low = 9, bass = 9;
            for (int i = 200; i < 216; ++i) {
                low = std::min(low, at(T::trRumble, i));
                bass = std::min(bass, at(T::trBass, i));
            }
            const float held = at(T::trRumble, 190), after = at(T::trRumble, 235);
            check(std::abs(steps - 400) <= 1 && bass < 0.02f && low < held * 0.4f && after > held * 0.9f,
                  "a 60 ms break in the bass shows: shake " + juce::String(held * 100, 0) + " % -> " +
                      juce::String(low * 100, 0) + " % -> " + juce::String(after * 100, 0) + " %, " +
                      juce::String(steps) + " steps in 2 s");
        }
        std::cout << "OTT\n";
        { // loud and quiet tones in the mid band, all wet: the 24 dB between them should nearly close
            auto lvl = [&](double mixPc, float quietDb, bool loudOnly) {
                auto v = off();
                v[P::mOn + P::OTT] = 1;
                v[P::otMix] = (float)mixPc;
                Buf b(2, 480000);
                for (int i = 0; i < 480000; ++i) {
                    const bool q = (i / 48000) % 2;
                    const float a = (float)dsp::dbToLin(q ? quietDb : -12.f);
                    for (int c = 0; c < 2; ++c)
                        b.setSample(c, i, a * (float)std::sin(tau * 700 * i / fs));
                }
                go(fresh(fs), b, v);
                return dbr(b.getRMSLevel(0, loudOnly ? 408000 : 456000, 20000) * std::sqrt(2));
            };
            const double wetGap = lvl(100, -50, true) - lvl(100, -50, false),
                         mixGap = lvl(30, -50, true) - lvl(30, -50, false);
            check(wetGap < 22 && mixGap > wetGap && mixGap < 34, "38 dB gap between loud and quiet becomes " +
                                                                     juce::String(wetGap, 1) + " dB fully wet, " +
                                                                     juce::String(mixGap, 1) + " dB at 30 %");
            for (float m : {30.f, 100.f}) {
                auto v = off();
                v[P::mOn + P::OTT] = 1;
                v[P::otMix] = m;
                auto a = music(fs, 10, 0.5f), b = a;
                auto &e = fresh(fs);
                go(e, b, v);
                dsp::Loudness l;
                l.prepare(fs);
                for (int i = 0; i < a.getNumSamples(); ++i)
                    l.tick(a.getSample(0, i), a.getSample(1, i));
                check(std::abs(e.lout.I - l.I) < (m > 50 ? 4.0 : 1.5), "music at " + juce::String(m, 0) +
                                                                           " % mix: loudness changes by " +
                                                                           juce::String(e.lout.I - l.I, 2) + " LU");
            }
            {
                auto v = off();
                v[P::mOn + P::OTT] = 1;
                v[P::otMix] = 0;
                auto a = music(fs, 10, 0.5f), b = a;
                go(fresh(fs), a, v);
                v[P::otMix] = 30;
                go(fresh(fs), b, v);
                juce::String s;
                bool ok = true;
                for (double f : {60.0, 700.0, 8000.0}) {
                    dsp::Coef c;
                    c.set(dsp::BandPass, f, 0.7, 0, fs);
                    dsp::Svf x, y;
                    double ea = 0, eb = 0;
                    for (int i = 0; i < a.getNumSamples(); ++i) {
                        const double p1 = x.tick(c, a.getSample(0, i)), p2 = y.tick(c, b.getSample(0, i));
                        if (i > 192000) {
                            ea += p1 * p1;
                            eb += p2 * p2;
                        }
                    }
                    const double ch = 10 * std::log10(eb / ea);
                    ok = ok && std::abs(ch) < 2.5;
                    s << "  " << juce::String(f, 0) << " Hz " << juce::String(ch, 1) << " dB";
                }
                check(ok, "30 % keeps the tone balance:" + s);
            }
            auto v = off();
            v[P::mOn + P::OTT] = 1;
            v[P::otMix] = 100;
            Buf s(2, 96000);
            s.clear();
            for (int i = 0; i < 96000; ++i)
                s.setSample(0, i, 1e-5f * (float)std::sin(i * 0.7));
            go(fresh(fs), s, v);
            check(s.getMagnitude(0, 96000) < 1e-4f,
                  "does not pull up a -100 dB noise floor: " + juce::String(dbr(s.getMagnitude(0, 96000)), 0) + " dB");
        }
        std::cout << "Width\n";
        {
            auto side = [&](float all, double f) {
                auto v = off();
                v[P::mOn + P::Imager] = 1;
                v[P::igX] = 250;
                v[P::igX + 1] = 2000;
                v[P::igX + 2] = 7000;
                v[P::igAll] = all;
                Buf b(2, 96000);
                for (int i = 0; i < 96000; ++i) {
                    const float x = 0.1f * (float)std::sin(tau * f * i / fs);
                    b.setSample(0, i, x);
                    b.setSample(1, i, -x);
                }
                go(fresh(fs), b, v);
                return dbr(b.getRMSLevel(0, 48000, 48000) / 0.0707);
            };
            const double top = side(100, 12000), mid = side(100, 700), bass = side(100, 100), shut = side(-100, 700);
            check(std::abs(top - 6) < 0.3 && mid < 1.5 && std::abs(bass) < 0.2 && shut < -60,
                  "+100 %: sides " + juce::String(top, 1) + " dB at 12 kHz, " + juce::String(mid, 1) + " at 700 Hz, " +
                      juce::String(bass, 1) + " at 100 Hz; -100 % is mono");
        }
        std::cout << "Clipper\n";
        for (float soft : {0.f, 60.f}) {
            auto v = off();
            v[P::mOn + P::Clipper] = 1;
            v[P::cpThr] = -6;
            v[P::cpSoft] = soft;
            const double quiet = toneGainDb(fresh(fs), v, 300, fs, 0.15f);
            Buf b(2, 96000);
            for (int i = 0; i < 96000; ++i)
                for (int c = 0; c < 2; ++c)
                    b.setSample(c, i, 0.9f * (float)std::sin(tau * 300 * i / fs));
            go(fresh(fs), b, v);
            const double pk = dbr(b.getMagnitude(0, 48000, 48000));
            check(std::abs(quiet) < 0.01 && pk < -5.0 && pk > -8,
                  "softness " + juce::String(soft, 0) + ": quiet sound untouched (" + juce::String(quiet, 3) +
                      " dB), -1 dB tone held at " + juce::String(pk, 2) + " dB");
        }
        {
            auto v = off();
            v[P::mOn + P::Clipper] = 1;
            v[P::cpThr] = -6;
            v[P::cpSoft] = 0;
            Buf b(2, 96000);
            for (int i = 0; i < 96000; ++i)
                for (int c = 0; c < 2; ++c)
                    b.setSample(c, i, 0.9f * (float)std::sin(tau * 5300 * i / fs));
            go(fresh(fs), b, v);
            double w = 0;
            for (int f = 100; f <= 20000; f += 100)
                if (f % 5300)
                    w = std::max(w, amp(b, f, 48000, 48000));
            check(dbr(w / 0.9) < -45,
                  "hard clipping 5.3 kHz by 5 dB: worst false tone " + juce::String(dbr(w / 0.9), 0) + " dB");
        }
        std::cout << "Saturator drive\n";
        for (int md = 0; md < 4; ++md) {
            auto v = off();
            v[P::mOn + P::Saturator] = 1;
            v[P::exMode] = (float)md;
            auto a = music(fs, 8, 0.5f), b = a;
            go(fresh(fs), a, v);
            v[P::exDrive] = 60;
            go(fresh(fs), b, v);
            const double lv = dbr(b.getRMSLevel(0, 192000, 190000) / a.getRMSLevel(0, 192000, 190000)),
                         ch = errDb(a, b, 0, 192000);
            check(std::abs(lv) < 0.5 && ch > -35 && ch < -3, P::defs()[P::exMode].choices[md] + " at 60 %: level " +
                                                                 juce::String(lv, 2) + " dB, added content " +
                                                                 juce::String(ch, 0) + " dB");
        }
    }
    if (want("quality")) {
        std::cout << "Quality\n";
        const double tp = 2 * juce::MathConstants<double>::pi;
        const auto names = MaxQProcessor::factoryNames();
        MaxQProcessor proc;
        const auto every = proc.factory(names.indexOf("Everything"));
        auto solo = [&](int m) {
            auto v = every;
            for (int i = 0; i < P::NumModules; ++i)
                v[(size_t)(P::mOn + i)] = i == m;
            return v;
        };
        auto level = [&](const Buf &b, double f) {
            const int n = (int)fs, a = b.getNumSamples() - n;
            std::complex<double> z;
            for (int i = 0; i < n; ++i)
                z += (double)b.getSample(0, a + i) * (0.5 - 0.5 * std::cos(tp * i / n)) *
                     std::polar(1.0, -tp * f * i / fs);
            return 4 * std::abs(z) / n;
        };
        auto tone = [&](double f, float amp, double sec) {
            Buf b(2, (int)(fs * sec));
            for (int i = 0; i < b.getNumSamples(); ++i)
                for (int c = 0; c < 2; ++c)
                    b.setSample(c, i, amp * (float)std::sin(tp * f * i / fs));
            return b;
        };
        { // bands must never be split and re-joined in the signal path: that made the bass up to 34 ms late
            double worst = 0;
            juce::String who;
            for (auto &name : names) {
                auto v = proc.factory(names.indexOf(name));
                v[P::stAmount] = v[P::mxThr] = v[P::mxTrans] = v[P::otMix] = v[P::dyMix] = v[P::rbAmount] =
                    v[P::exDrive] = v[P::lePunch] = v[P::lePeak] = 0;
                for (int b = 0; b < 4; ++b)
                    v[(size_t)(P::exAmt + b)] = v[(size_t)(P::imAmt + b)] = 0;
                for (int b = 0; b < P::eqBands; ++b)
                    v[(size_t)(P::eq0 + b * P::eqStride + P::eqOn)] = 0;
                Buf b(2, 1 << 15);
                b.clear();
                b.setSample(0, 0, 0.01f);
                b.setSample(1, 0, 0.01f);
                auto &e = fresh(fs);
                go(e, b, v);
                for (double f : {40.0, 60.0, 100.0, 300.0, 5000.0}) {
                    std::complex<double> x, y;
                    for (int i = 0; i < b.getNumSamples(); ++i) {
                        const auto z = (double)b.getSample(0, i) * std::polar(1.0, -tp * f * i / fs);
                        x += z;
                        y += z * (double)i;
                    }
                    const double d = std::abs((y / x).real() - e.total) * 1000 / fs;
                    if (d > worst) {
                        worst = d;
                        who = name;
                    }
                }
            }
            check(worst < 0.1, "every preset keeps bass and treble together: at most " + juce::String(worst, 3) +
                                   " ms apart (" + who + ")");
        }
        { // the same with the presets' own EQ, whose low cut delays the deepest bass a little
            double d40 = 0, d60 = 0;
            for (auto &name : names)
                if (name != "Lacquer Hyperpop") {
                    const auto f0 = proc.factory(names.indexOf(name));
                    auto v = off();
                    v[P::mOn + P::EQ] = f0[P::mOn + P::EQ];
                    for (int i = 0; i < P::eqBands * P::eqStride; ++i)
                        v[(size_t)(P::eq0 + i)] = f0[(size_t)(P::eq0 + i)];
                    Buf b(2, 1 << 16);
                    b.clear();
                    b.setSample(0, 0, 0.5f);
                    auto &e = fresh(fs);
                    go(e, b, v);
                    auto late = [&](double f) {
                        std::complex<double> x, y;
                        for (int i = 0; i < b.getNumSamples(); ++i) {
                            const auto z = (double)b.getSample(0, i) * std::polar(1.0, -tp * f * i / fs);
                            x += z;
                            y += z * (double)i;
                        }
                        return ((y / x).real() - e.total) * 1000 / fs;
                    };
                    d40 = std::max(d40, late(40));
                    d60 = std::max(d60, late(60));
                }
            check(d40 < 4 && d60 < 2, "with the EQ on, presets hold back 40 Hz by at most " + juce::String(d40, 1) +
                                          " ms and 60 Hz by " + juce::String(d60, 1) + " ms");
        }
        for (auto [m, limit] : {std::pair{(int)P::Clipper, -72.0}, {(int)P::Saturator, -80.0}}) {
            double worst = -200;
            for (double f : {5003.0, 7309.0, 9001.0}) {
                auto b = tone(f, 0.9f, 2);
                go(fresh(fs), b, solo(m));
                const double own = level(b, f);
                for (int h = 3; h < 42; ++h) {
                    if (f * h < fs / 2)
                        continue;
                    double al = std::fmod(f * h, fs);
                    if (al > fs / 2)
                        al = fs - al;
                    if (al > 20 && al < 20000)
                        worst = std::max(worst, 20 * std::log10(level(b, al) / own + 1e-12));
                }
            }
            check(worst < limit,
                  juce::String(P::moduleNames[m]) + ": false tones at most " + juce::String(worst, 1) + " dB");
        }
        for (int m : {(int)P::LowEnd, (int)P::Impact, (int)P::Dynamics, (int)P::OTT, (int)P::Maximizer}) {
            auto b = tone(50, 0.4f, 6);
            go(fresh(fs), b, solo(m));
            const double own = level(b, 50);
            double sum = 0;
            for (int h = 2; h < 20; ++h)
                sum += std::pow(level(b, 50 * h), 2);
            const double pc = 100 * std::sqrt(sum) / own;
            check(pc < 0.5, juce::String(P::moduleNames[m]) + ": a steady 50 Hz bass note gains " +
                                juce::String(pc, 2) + " % distortion");
        }
        { // the EQ against the same filter at 192 kHz
            double worst = 0;
            for (int type : {(int)P::Bell, (int)P::LowShelf, (int)P::HighShelf})
                for (double f : {60.0, 1000.0, 8000.0, 12000.0})
                    for (double g : {-6.0, 3.0}) {
                        dsp::Coef a, b;
                        a.set(type, f, 1, g, fs);
                        b.set(type, f, 1, g, fs * 8);
                        for (double q = 30; q < 20000; q *= 1.1)
                            worst =
                                std::max(worst, std::abs(dsp::linToDb(a.mag(q, fs)) - dsp::linToDb(b.mag(q, fs * 8))));
                    }
            check(worst < 0.8, "EQ curves follow the analog shape to 20 kHz within " + juce::String(worst, 2) + " dB");
        }
        { // quiet intro, then a drop
            auto b = music(fs, 24, 0.5f);
            for (int c = 0; c < 2; ++c)
                b.applyGain(c, 0, (int)fs * 10, 0.063f);
            auto &e = fresh(fs);
            go(e, b, solo(P::OTT));
            auto rms = [&](double t) { return 20 * std::log10(b.getRMSLevel(0, (int)(t * fs) + e.total, (int)fs)); };
            const double d = rms(10) - rms(22);
            check(std::abs(d) < 1,
                  "OTT: the first second of a drop is within " + juce::String(d, 2) + " dB of where it settles");
        }
        {
            auto a = music(fs, 6, 0.5f), b = a;
            go(fresh(fs), a, every, 512);
            go(fresh(fs), b, every, 441);
            const double d = errDb(a, b, 0, (int)fs);
            check(d < -60, "the same sound at any buffer size (" + juce::String(d, 1) + " dB)");
        }
    }
    if (want("presets")) {
        std::cout << "Presets\n";
        MaxQProcessor pr;
        for (int i = 0; i < MaxQProcessor::factoryNames().size(); ++i) {
            if (MaxQProcessor::factoryNames()[i] == "Start Flat")
                continue;
            auto b = music(fs, 6, 0.5f);
            auto &e = fresh(fs);
            go(e, b, pr.factory(i));
            const double tp = truePeakDb(b, 48000);
            check(tp <= -0.95 && e.lout.I > -19 && e.lout.I < -4, MaxQProcessor::factoryNames()[i] + ": " +
                                                                      juce::String(e.lout.I, 1) + " LUFS, " +
                                                                      juce::String(tp, 2) + " dBTP");
        }
        { // each technique preset has to be plainly doing its one thing
            auto play = [&](const char *n) -> dsp::Telemetry & {
                auto b = music(fs, 6, 0.5f);
                auto &e = fresh(fs);
                go(e, b, pr.factory(pr.factoryNames().indexOf(n)));
                return e.tel;
            };
            const float rb = play("Ring Mod Rumble").rumble;
            const float hc = play("Hard Clip").clip;
            auto &ot = play("OTT Smash");
            const float o =
                std::max({std::abs(ot.ott[0].load()), std::abs(ot.ott[1].load()), std::abs(ot.ott[2].load())});
            const auto h = pr.factory(pr.factoryNames().indexOf("Hard Clip"));
            int used = 0;
            for (int m = 0; m < P::NumModules; ++m)
                used += h[(size_t)(P::mOn + m)] > 0.5f;
            check(rb > 0.7f && hc < -1 && o > 2 && h[P::cpSoft] == 0 && used == 3,
                  "techniques are at work: shake " + juce::String(rb * 100, 0) + " %, hard clip " +
                      juce::String(hc, 1) + " dB, OTT " + juce::String(o, 1) +
                      " dB; Hard Clip is only low cut, clipper, limiter");
        }
    }
    if (want("meter")) {
        std::cout << "Loudness meter\n";
        for (double r : {44100.0, 192000.0})
            for (int want3 = 0; want3 < 3;
                 ++want3) { // waveform colours: a tone in each band must read loudest in that band
                const double f = std::array{50.0, 600.0, 8000.0}[(size_t)want3];
                dsp::BandPeaks b;
                b.prepare(r);
                for (int i = 0; i < (int)r; ++i) {
                    if (i == (int)r / 2)
                        b.take();
                    const double x = 0.5 * std::sin(2 * juce::MathConstants<double>::pi * f * i / r);
                    b.tick(0, x);
                    b.tick(1, x);
                }
                const auto k = b.take();
                bool ok = k[(size_t)want3] > 0.4f;
                for (int o = 0; o < 3; ++o)
                    ok = ok && (o == want3 || k[(size_t)o] < 0.5f * k[(size_t)want3]);
                check(ok, "waveform bands at " + juce::String(r / 1000, 1) + "k: " + juce::String(f, 0) +
                              " Hz reads bass " + juce::String(k[0], 2) + ", mids " + juce::String(k[1], 2) +
                              ", highs " + juce::String(k[2], 2));
            }
        {
            dsp::Loudness l;
            l.prepare(fs);
            const double a = std::pow(10, -23 / 20.0);
            for (int i = 0; i < 48000 * 10; ++i) {
                const double x = a * std::sin(2 * juce::MathConstants<double>::pi * 1000 * i / fs);
                l.tick(x, x);
            }
            check(std::abs(l.I + 23) < 0.1 && std::abs(l.S + 23) < 0.1,
                  "EBU reference tone (-23 LUFS) reads " + juce::String(l.I, 2));
        }
        {
            dsp::Loudness l;
            l.prepare(44100);
            for (double db : {-36.0, -23.0, -36.0}) {
                const double a = std::pow(10, db / 20);
                const int n = (int)(44100 * (db < -30 ? 10 : 60));
                for (int i = 0; i < n; ++i) {
                    const double x = a * std::sin(2 * juce::MathConstants<double>::pi * 1000 * i / 44100.0);
                    l.tick(x, x);
                }
            }
            check(std::abs(l.I + 23) < 0.1, "EBU gating test at 44.1k reads " + juce::String(l.I, 2));
        }
    }
    for (double r : {44100.0, 48000.0, 96000.0})
        if (want("limiter" + juce::String((int)(r / 1000)))) {
            std::cout << "Limiter ceiling (-1 dB, independent 16x true-peak measurement)\n";
            for (int md = 0; md < 2; ++md)
                for (float ind : {0.f, 100.f}) {
                    auto v = off();
                    v[P::mOn + P::Maximizer] = 1;
                    v[P::mxThr] = -14;
                    v[P::mxMode] = (float)md;
                    v[P::mxIndep] = ind;
                    v[P::mxChar] = 0;
                    v[P::mxTrans] = 60;
                    auto b = music(r, 5, 0.7f);
                    go(fresh(r), b, v, 333);
                    const double tp = truePeakDb(b, (int)r);
                    check(tp <= -0.95, juce::String(r / 1000, 1) + "k " + (md ? "4-band  " : "wideband") +
                                           (ind > 0 ? " indep " : " linked") + ": " + juce::String(tp, 2) + " dBTP");
                }
        }
    for (double r : {44100.0, 48000.0, 96000.0, 192000.0})
        if (want("robust" + juce::String((int)(r / 1000)))) {
            std::cout << "Robustness\n";
            {
                auto &e = fresh(r);
                juce::Random rnd(7);
                bool good = true;
                float mx = 0;
                for (int t = 0; t < 400; ++t) {
                    P::Values v;
                    for (size_t i = 0; i < v.size(); ++i) {
                        auto &d = P::defs()[i];
                        v[i] = d.lo + (d.hi - d.lo) * rnd.nextFloat();
                        if (d.toggle || !d.choices.isEmpty())
                            v[i] = std::round(v[i]);
                    }
                    auto o = dsp::defaultOrder();
                    for (size_t i = o.size() - 1; i > 0; --i)
                        std::swap(o[i], o[(size_t)rnd.nextInt((int)i + 1)]);
                    v[P::gOut] = 0;
                    v[P::gMatch] = 0;
                    v[P::gBypass] = 0;
                    v[P::mOn + P::Maximizer] = 1;
                    v[P::mDelta + P::Maximizer] = 0;
                    v[P::mxCeil] = 0;
                    const int n = 1 + rnd.nextInt(1500);
                    Buf b(2, n);
                    for (int c = 0; c < 2; ++c)
                        for (int i = 0; i < n; ++i)
                            b.setSample(c, i, rnd.nextFloat() * 2 - 1);
                    if (t % 50 == 9)
                        b.setSample(0, 0, NAN);
                    e.process(b.getWritePointer(0), b.getWritePointer(1), n, v, o,
                              t % 3 ? b.getReadPointer(1) : nullptr);
                    for (int c = 0; c < 2; ++c)
                        for (int i = 0; i < n; ++i) {
                            if (!std::isfinite(b.getSample(c, i)))
                                good = false;
                            mx = std::max(mx, std::abs(b.getSample(c, i)));
                        }
                }
                check(good && mx <= 1.001f, "random settings/blocks/order at " + juce::String(r / 1000, 1) +
                                                "k stay finite, max " + juce::String(mx, 3));
            }
        }
    if (want("cpu")) {
        for (double r : {48000.0, 96000.0}) {
            auto v = allOn();
            for (int b = 0; b < 4; ++b)
                v[(size_t)(P::deq0 + b * P::dqStride + P::dqRange)] = -3;
            auto b = music(r, 10, 0.5f);
            auto &e = fresh(r);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            go(e, b, v, 128);
            const double pc = (juce::Time::getMillisecondCounterHiRes() - t0) / 100;
            check(pc < 25,
                  "CPU, everything on at " + juce::String(r / 1000) + "k: " + juce::String(pc, 1) + "% of one core");
        }
        { // the slowest single block decides whether playback crackles. Three passes, keeping each block's best time,
          // so interruptions by the rest of the Mac don't count.
            auto v = allOn();
            for (int b = 0; b < 4; ++b)
                v[(size_t)(P::deq0 + b * P::dqStride + P::dqRange)] = -3;
            const auto src = music(fs, 10, 0.5f);
            const int block = 128, n = src.getNumSamples() / block;
            std::vector<double> best((size_t)n, 1e9);
            for (int pass = 0; pass < 3; ++pass) {
                auto b = src;
                auto &e = fresh(fs);
                for (int i = 0; i < n; ++i) {
                    const auto t0 = juce::Time::getMillisecondCounterHiRes();
                    e.process(b.getWritePointer(0, i * block), b.getWritePointer(1, i * block), block, v,
                              dsp::defaultOrder());
                    best[(size_t)i] = std::min(best[(size_t)i], juce::Time::getMillisecondCounterHiRes() - t0);
                }
            }
            const double pc = *std::max_element(best.begin(), best.end()) / (1000.0 * block / fs) * 100;
            check(pc < 50, "slowest single 128-sample block uses " + juce::String(pc, 1) + "% of its time limit");
        }
    }
    for (int g : {0, 1, 2})
        if (want("assistant" + juce::String(g))) {
            std::cout << "Master Assistant\n";
            for (float in : {0.08f, 0.35f})
                for (float target : {-14.f, -9.f}) {
                    auto b = music(fs, 10, in);
                    std::vector<float> L(b.getReadPointer(0), b.getReadPointer(0) + b.getNumSamples()),
                        R(b.getReadPointer(1), b.getReadPointer(1) + b.getNumSamples());
                    assistant::Options o;
                    o.use.fill(true);
                    o.lufs = target;
                    o.genre = g;
                    o.intensity = g == 2 ? 1 : 2;
                    std::atomic<bool> c{false};
                    const auto r = assistant::run(L, R, fs, o, P::defaults(), c);
                    auto out = b;
                    auto &e = fresh(fs);
                    go(e, out, r.v);
                    check(r.ok && std::abs(e.lout.I - target) < 0.6,
                          P::genres[g] + ", target " + juce::String(target, 0) + ": " + r.notes[0] + " -> " +
                              juce::String(e.lout.I, 2) + " LUFS, " + juce::String(e.tel.maxTP.load(), 2) + " dBTP");
                    if (in > 0.3f && target < -10 && g == 2)
                        std::cout << "    " << r.notes.joinIntoString("\n    ") << "\n";
                }
        }
    if (want("plugin")) {
        std::cout << "Plugin\n";
        for (int ch : {1, 2}) { // through the real buses: sidechain routed, mono and stereo tracks
            MaxQProcessor r;
            auto l = r.getBusesLayout();
            const auto set = ch == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
            l.inputBuses.getReference(0) = set;
            l.outputBuses.getReference(0) = set;
            l.inputBuses.getReference(1) = juce::AudioChannelSet::stereo();
            const bool ok = r.setBusesLayout(l);
            r.loadFactory(r.factoryNames().indexOf("Start Flat"));
            r.setParam(P::mOn + P::Rumble, 1);
            r.setParam(P::rbSource, 1);
            r.setRateAndBufferSizeDetails(fs, 512);
            r.prepareToPlay(fs, 512);
            juce::MidiBuffer m;
            float lo = 9, hi = 0;
            for (int k = 0; k < 120; ++k) {
                Buf x(ch + 2, 512);
                for (int i = 0; i < 512; ++i) {
                    const double t = (k * 512 + i) / fs;
                    for (int c = 0; c < ch + 2; ++c)
                        x.setSample(c, i, (float)(c < ch ? 0.1 * std::sin(6283.185 * t) : 0.4 * std::sin(314.159 * t)));
                }
                r.processBlock(x, m);
                if (k > 60)
                    for (int i = 0; i + 64 <= 512; i += 64) {
                        const float q = x.getMagnitude(0, i, 64);
                        lo = std::min(lo, q);
                        hi = std::max(hi, q);
                    }
            }
            check(ok && r.sideConnected && lo < 0.03f && hi > 0.14f && hi < 0.2f,
                  juce::String(ch == 1 ? "mono" : "stereo") + " track with sidechain: level swings " +
                      juce::String(lo, 3) + " to " + juce::String(hi, 3) + " with the bass, and no bass leaks in");
        }
        {
            MaxQProcessor p;
            p.prepareToPlay(fs, 512);
            auto b = music(fs, 12, 0.3f);
            juce::MidiBuffer mb;
            auto play = [&] {
                for (int i = 0; i + 512 <= b.getNumSamples(); i += 512) {
                    Buf s(2, 512);
                    for (int c = 0; c < 2; ++c)
                        s.copyFrom(c, 0, b, c, i, 512);
                    p.processBlock(s, mb);
                }
            };
            p.loadFactory(2);
            dsp::Order o = p.getOrder();
            std::swap(o[0], o[4]);
            p.setOrder(o);
            p.setParam(P::stAmount, 77);
            juce::MemoryBlock st;
            p.getStateInformation(st);
            MaxQProcessor q;
            q.setStateInformation(st.getData(), (int)st.getSize());
            bool same = q.getOrder() == o;
            for (int i = 0; i < P::Count; ++i)
                same = same && std::abs(p.value(i) - q.value(i)) < 0.01f;
            check(same, "state and module order survive save/restore");
            { // A session saved by the first Max Q: no OTT, no Width, and the old way of storing the order
                MaxQProcessor a;
                a.loadFactory(a.factoryNames().indexOf("Everything"));
                juce::MemoryBlock m;
                a.getStateInformation(m);
                auto x = juce::AudioProcessor::getXmlFromBinary(m.getData(), (int)m.getSize());
                auto t = juce::ValueTree::fromXml(*x);
                for (int i = t.getNumChildren(); --i >= 0;) {
                    const auto id = t.getChild(i)["id"].toString();
                    if (id == "on11" || id == "delta11" || id == "igall" || id.startsWith("ot"))
                        t.removeChild(i, nullptr);
                }
                t.removeProperty("chain", nullptr);
                for (auto *k : {"preset", "style", "presetBase", "presetOrder"})
                    t.removeProperty(k, nullptr);
                t.setProperty("order", "9786543201", nullptr);
                auto y = t.createXml();
                juce::MemoryBlock old;
                juce::AudioProcessor::copyXmlToBinary(*y, old); // old IDs, first in chain is 1 then 0
                MaxQProcessor n;
                n.setStateInformation(old.getData(), (int)old.getSize());
                const auto o = n.getOrder();
                bool rest = true;
                for (int i = 0; i < P::Count; ++i)
                    if (i != P::mOn + P::OTT && i != P::igAll)
                        rest = rest && std::abs(n.value(i) - a.value(i)) < 0.01f;
                check(n.value(P::mOn + P::OTT) < 0.5f && n.value(P::igAll) == 0 && rest && o[0] == P::DynEQ &&
                          o[1] == P::EQ && o[5] == P::Dynamics && o[6] == P::OTT && o[7] == P::Rumble &&
                          o[8] == P::Imager && o[9] == P::Saturator,
                      "sessions from the first Max Q open unchanged, with OTT off");
            }
            { // Which preset is loaded, and has it been changed
                MaxQProcessor h;
                auto is = [&](const char *n, int style, bool ed) {
                    const auto l = h.loadedPreset();
                    return l.name == n && l.style == style && h.edited(l) == ed;
                };
                auto turn = [&](int i, float v) {
                    h.param(i)->beginChangeGesture();
                    h.setParam(i, v);
                    h.param(i)->endChangeGesture();
                };
                const bool a = is("Everything", 0, false);
                h.loadFactory(1);
                const bool b = is("Ring Mod Rumble", 1, false);
                turn(P::exDrive, 70);
                const bool c = is("Ring Mod Rumble", 1, true);
                juce::MemoryBlock m;
                h.getStateInformation(m);
                h.undo();
                const bool d = is("Ring Mod Rumble", 1, false);
                h.undo();
                const bool e = is("Everything", 0, false);
                turn(P::gIn, 3);
                const bool f = is("Everything", 0, false);
                check(a && b && c && d && e && f,
                      "shows the loaded style, marks edits, follows undo, ignores input level");
                h.loadFactory(h.factoryNames().indexOf("Warm Tape"));
                check(is("Warm Tape", h.factoryNames().indexOf("Warm Tape"), false),
                      "every built-in preset shows its name");
                MaxQProcessor s;
                s.setStateInformation(m.getData(), (int)m.getSize());
                const auto l = s.loadedPreset();
                s.setParam(P::exDrive, 0);
                check(l.name == "Ring Mod Rumble" && l.style == 1 && !s.edited(l),
                      "a reopened project remembers its preset and what was changed");
                auto file = tempFile(".maxq");
                h.savePreset(file);
                const bool g = h.loadedPreset().name == file.getFileNameWithoutExtension();
                h.loadFactory(0);
                h.loadPreset(file);
                check(g && h.loadedPreset().name == file.getFileNameWithoutExtension() &&
                          h.loadedPreset().style == -1 && !h.edited(h.loadedPreset()),
                      "saved presets show their own name");
                file.deleteFile();
            }
            { // Main screen knobs
                MaxQProcessor h;
                h.prepareToPlay(fs, 512);
                h.loadFactory(h.factoryNames().indexOf("Start Flat"));
                Macro k(h, P::cpThr, P::Clipper, "Clip", 0, 18, -1, " dB", "");
                k.slider.onDragStart();
                k.slider.setValue(5, juce::sendNotificationSync);
                k.slider.onDragEnd();
                const bool knob = std::abs(h.value(P::cpThr) + 5) < 0.01f && h.value(P::mOn + P::Clipper) > 0.5f;
                h.undo();
                check(knob && h.value(P::cpThr) == 0 && h.value(P::mOn + P::Clipper) < 0.5f,
                      "turning a knob switches its module on, and one undo takes both back");
                // Step 1: counts down in heard time, ignores silence, then sets the level, and presets leave it alone
                auto q = music(fs, 12, 0.1f);
                auto feed = [&](Buf &src, double sec) {
                    for (int i = 0; i + 512 <= std::min(src.getNumSamples(), (int)(sec * fs)); i += 512) {
                        Buf s(2, 512);
                        for (int c = 0; c < 2; ++c)
                            s.copyFrom(c, 0, src, c, i, 512);
                        h.processBlock(s, mb);
                        h.pollLevel();
                    }
                };
                Buf quiet(2, 480000);
                quiet.clear();
                dsp::Loudness l;
                l.prepare(fs);
                for (int i = 0; i < 480000; ++i)
                    l.tick(q.getSample(0, i), q.getSample(1, i));
                h.startLevel();
                feed(quiet, 3);
                const float p0 = h.levelProgress();
                feed(q, 4);
                const float p1 = h.levelProgress();
                feed(quiet, 3);
                const float p2 = h.levelProgress();
                const bool still = h.levelListening() && !h.levelSet;
                feed(q, 7);
                check(p0 == 0 && std::abs(p1 - 0.4f) < 0.01f && std::abs(p2 - p1) < 0.001f && still &&
                          !h.levelListening() && h.levelSet,
                      "level countdown runs only while there is sound, and finishes after 10 s of it");
                const float set = h.value(P::gIn);
                bool kept = true;
                for (int i = 0; i < h.factoryNames().size(); ++i) {
                    h.loadFactory(i);
                    kept = kept && h.value(P::gIn) == set;
                }
                auto file = tempFile(".maxq");
                h.savePreset(file);
                h.setParam(P::gIn, 2);
                h.loadPreset(file);
                kept = kept && std::abs(h.value(P::gIn) - 2) < 0.01f;
                file.deleteFile();
                check(std::abs(set - (-16 - (float)l.I)) < 1.0f && kept, "sets " + juce::String(set, 1) + " dB for a " +
                                                                             juce::String(l.I, 1) +
                                                                             " LUFS mix, and no preset changes it");
                h.startLevel();
                feed(q, 2);
                h.cancelLevel();
                const float g0 = h.value(P::gIn);
                feed(q, 11);
                check(!h.levelListening() && h.value(P::gIn) == g0, "cancelling leaves the level alone");
            }
            { // Undo
                MaxQProcessor u;
                u.prepareToPlay(fs, 512);
                const int thr = P::mxThr, gain = P::eq0 + 2 * P::eqStride + P::eqGain;
                auto edit = [&](int i, std::initializer_list<float> vs) {
                    u.param(i)->beginChangeGesture();
                    for (float x : vs)
                        u.setParam(i, x);
                    u.param(i)->endChangeGesture();
                };
                auto is = [&](int i, float x) { return std::abs(u.value(i) - x) < 0.01f; };
                auto same = [&](const P::Values &a, const P::Values &b) {
                    for (size_t i = 0; i < a.size(); ++i)
                        if (std::abs(a[i] - b[i]) > 0.01f * std::max(1.f, std::abs(a[i])))
                            return false;
                    return true;
                };
                check(u.undoName().isEmpty() && std::abs(u.value(P::mxThr) + 10) < 0.01f &&
                          u.value(P::mOn + P::OTT) > 0.5f,
                      "new plugin opens on Everything with nothing to undo");
                u.loadFactory(u.factoryNames().indexOf("Start Flat"));
                juce::MemoryBlock z;
                u.getStateInformation(z);
                u.setStateInformation(z.getData(), (int)z.getSize());
                edit(gain, {1, 2, 3});
                edit(thr, {-5});
                u.undo();
                const bool one = is(thr, 0) && is(gain, 3);
                u.undo();
                const bool two = is(gain, 0) && u.undoName().isEmpty();
                u.redo();
                u.redo();
                check(one && two && is(gain, 3) && is(thr, -5) && u.redoName().isEmpty(),
                      "undo and redo step through single edits; a drag is one step");
                const auto before = u.values();
                u.loadFactory(MaxQProcessor::factoryNames().indexOf("Lacquer Hyperpop"));
                const auto loaded = u.values();
                check(u.undoName() == "Load Lacquer Hyperpop", "preset load is named in the history");
                u.undo();
                const bool back = same(u.values(), before);
                u.redo();
                check(back && !same(before, loaded) && same(u.values(), loaded),
                      "a preset load undoes and redoes in one step");
                u.undo();
                u.setParam(P::gOut, 4);
                u.undo();
                check(is(P::gOut, 4) && is(thr, 0), "host automation stays out of the history");
                const auto nm = u.undoName();
                edit(P::gBypass, {1});
                edit(P::mDelta + 2, {1});
                check(u.undoName() == nm, "bypass and delta are not undo steps");
                edit(thr, {-1});
                check(u.redoName().isEmpty(), "a new edit clears redo");
                edit(thr, {-2});
                edit(thr, {-3});
                u.undo();
                check(is(thr, 0), "one scroll gesture undoes together");
                auto o = u.getOrder();
                const auto o0 = o;
                std::swap(o[1], o[3]);
                u.beginEdit("Reorder modules");
                u.setOrder(o);
                u.endEdit();
                u.undo();
                const bool ob = u.getOrder() == o0;
                u.redo();
                check(ob && u.getOrder() == o, "module reorder undoes and redoes");
                auto file = tempFile(".maxq");
                u.savePreset(file);
                const auto saved = u.values();
                edit(thr, {-9});
                u.loadPreset(file);
                const bool ld = same(u.values(), saved);
                u.undo();
                check(ld && is(thr, -9), "loading your own preset undoes in one step");
                file.deleteFile();
                juce::MemoryBlock mb2;
                u.getStateInformation(mb2);
                u.setStateInformation(mb2.getData(), (int)mb2.getSize());
                u.undo();
                check(is(thr, -9) && u.undoName().isEmpty(), "opening a project clears the history");
            }
            { // Hyperpop factory preset: right target, louder than the source, ceiling holds
                MaxQProcessor h;
                h.prepareToPlay(fs, 512);
                h.loadFactory(MaxQProcessor::factoryNames().indexOf("Lacquer Hyperpop"));
                auto hb = music(fs, 10, 0.5f);
                dsp::Loudness in;
                in.prepare(fs);
                for (int i = 0; i < hb.getNumSamples(); ++i)
                    in.tick(hb.getSample(0, i), hb.getSample(1, i));
                go(h.engine, hb, h.values());
                const double lu = h.engine.lout.I, tp = truePeakDb(hb, (int)fs);
                const int mud = P::eq0 + 2 * P::eqStride, harsh = P::deq0 + 2 * P::dqStride;
                auto near = [&](int i, float x) {
                    return std::abs(h.value(i) - x) < 0.01f * std::max(1.f, std::abs(x));
                };
                check(h.value(P::mOn + P::EQ) > 0.5f && h.value(P::mOn + P::DynEQ) > 0.5f &&
                          h.value(P::eq0 + P::eqOn) > 0.5f && near(mud + P::eqFreq, 300) && near(mud + P::eqGain, -1) &&
                          near(mud + P::eqQ, 0.8f) && near(harsh + P::dqFreq, 3200) &&
                          near(harsh + P::dqRange, -2.5f) && near(harsh + P::dqThr, -24),
                      "Hyperpop preset EQ and Dynamic EQ settings load");
                check(P::genres[(int)h.value(P::stTarget)] == "Hyperpop" && h.value(P::mOn + P::Stabilizer) > 0.5f &&
                          lu > in.I + 3 && tp <= -0.95,
                      "Hyperpop preset: " + juce::String(in.I, 1) + " -> " + juce::String(lu, 1) + " LUFS, " +
                          juce::String(tp, 2) + " dBTP");
            }
            assistant::Options op;
            op.use.fill(true);
            p.startAssistant(op, 10);
            play();
            p.pollAssistant();
            while (p.assistState() == MaxQProcessor::Assist::thinking) {
                juce::Thread::sleep(20);
                p.pollAssistant();
            }
            check(p.assistState() == MaxQProcessor::Assist::done && p.result.ok &&
                      p.value(P::mOn + P::Maximizer) > 0.5f,
                  "assistant runs end to end in the plugin");
            check(p.undoName() == "Master Assistant", "assistant run is one undo step");
            if (argc > 2) {
                std::unique_ptr<MaxQEditor> ed(dynamic_cast<MaxQEditor *>(p.createEditor()));
                juce::File dir(argv[2]);
                dir.createDirectory();
                p.loadFactory(MaxQProcessor::factoryNames().indexOf("Everything"));
                for (int m = -2; m < P::NumModules; ++m) {
                    ed->showForTest(m);
                    for (int k = 0; k < 12; ++k) {
                        Buf s(2, 4096);
                        for (int c = 0; c < 2; ++c)
                            s.copyFrom(c, 0, b, c, 48000 + k * 4096, 4096);
                        p.processBlock(s, mb);
                        ed->tick();
                    }
                    auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.5f);
                    const auto f = kit::savePng(img, dir.getChildFile(m == -2 ? "home.png"
                                                                      : m < 0 ? "assistant.png"
                                                                              : "m" + juce::String(m) + ".png"));
                }
                { // the cost of an open window, and the Snapshot button's file
                    ed->showForTest(-2);
                    // One second of the main screen as it really runs: every tick, plus drawing the parts that tick
                    // marks for redrawing.
                    const auto t2 = juce::Time::getMillisecondCounterHiRes();
                    for (int i = 0; i < 60; ++i) {
                        ed->tick();
                        ed->createComponentSnapshot({16, 54, 1088, 416}, true, 2.f);
                    }
                    const double busy = (juce::Time::getMillisecondCounterHiRes() - t2) / 2000 * 100;
                    check(busy < 25, "open window uses about " + juce::String(busy, 0) + "% of one core");
                    auto tmp = tempFile("");
                    const auto f = ed->snapshot(tmp), f2 = ed->snapshot(tmp);
                    const auto im = juce::ImageFileFormat::loadFrom(f);
                    check(f2.existsAsFile() && f != f2 && im.getWidth() == ed->getWidth() * 2 &&
                              im.getHeight() == ed->getHeight() * 2,
                          "snapshot saves a picture at twice the size, and never overwrites one");
                    tmp.deleteRecursively();
                }
                // Hover crosshair, and how long a full repaint takes.
                {
                    p.setParam(P::cpThr, -14);
                    ed->showForTest(P::Clipper);
                    float cut = 0;
                    for (int k = 0; k < 400; ++k) {
                        Buf s(2, 1024);
                        for (int c = 0; c < 2; ++c)
                            s.copyFrom(c, 0, b, c, 48000 + k * 1024, 1024);
                        s.applyGain(1.6f);
                        p.processBlock(s, mb);
                        cut = std::min(cut, p.engine.tel.clip.load());
                        ed->tick();
                    }
                    check(cut < -1, "clipper display shows shaving, " + juce::String(cut, 1) + " dB");
                    auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.5f);
                    const auto f = kit::savePng(img, dir.getChildFile("clipping.png"));
                }
                {
                    p.loadFactory(0);
                    ed->showForTest(-2);
                    for (int k = 0; k < 420; ++k) {
                        Buf s(2, 1600);
                        for (int c = 0; c < 2; ++c)
                            s.copyFrom(c, 0, b, c, (k * 1600) % 570000, 1600);
                        s.applyGain(1.6f);
                        p.processBlock(s, mb);
                        ed->tick();
                    }
                    const auto t1 = juce::Time::getMillisecondCounterHiRes();
                    auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.5f);
                    check(juce::Time::getMillisecondCounterHiRes() - t1 < 33, "main screen draws in time");
                    auto save = [&](const char *name) {
                        auto im = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.5f);
                        const auto f2 = kit::savePng(im, dir.getChildFile(name));
                    };
                    auto roll = [&](double sec) {
                        for (int k = 0; k < (int)(sec * 30); ++k) {
                            Buf s(2, 1600);
                            for (int c = 0; c < 2; ++c)
                                s.copyFrom(c, 0, b, c, (k * 1600) % 570000, 1600);
                            p.processBlock(s, mb);
                            ed->tick();
                        }
                    };
                    auto &hm = ed->homeForTest();
                    hm.listen.onClick();
                    roll(6.2);
                    save("home-listening.png");
                    roll(5);
                    p.setParam(P::rbSource, 1);
                    p.setParam(P::gMatch, 1);
                    ed->tick();
                    save("home-done.png");
                    check(p.levelSet && hm.listen.getButtonText() == "Listen again",
                          "main screen finishes its countdown");
                    p.setParam(P::rbSource, 0);
                    p.setParam(P::gMatch, 0);
                    ed->showForTest(-1);
                    ed->assistForTest().start.onClick();
                    roll(4);
                    save("assistant-listening.png");
                    p.cancelAssistant();
                    ed->showForTest(-2);
                    const auto f = kit::savePng(img, dir.getChildFile("home.png"));
                }
                {
                    bool clean = true;
                    for (int m : {-2, (int)P::OTT, (int)P::Rumble, (int)P::Maximizer}) {
                        ed->showForTest(m);
                        const auto im = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.f);
                        for (int y = 0; y < im.getHeight(); ++y)
                            for (int x = 0; x < im.getWidth(); ++x) {
                                const auto q = im.getPixelAt(x, y);
                                const bool grey = kit::onlyAccent(col::ion)(q);
                                const bool wave = m == -2
                                                      ? juce::Rectangle<int>(16, 54, 372, 320).contains(x, y) ||
                                                            juce::Rectangle<int>(400, 400, 704, 50).contains(x, y)
                                                      : juce::Rectangle<int>(908, 124, 196, 200).contains(x, y) ||
                                                            (m == P::Maximizer &&
                                                             juce::Rectangle<int>(16, 124, 880, 368).contains(x, y));
                                clean &= grey || wave;
                            }
                        clean &= im.getPixelAt(4, 4) == col::ground;
                    }
                    check(clean, "plain background, only white and the accent in front, apart from the waveforms");
                }
                if (auto *bar = kit::find<ui::PresetBar>(*ed)) {
                    const auto names = MaxQProcessor::factoryNames();
                    p.loadFactory(0);
                    ed->tick();
                    check(bar->name.getButtonText() == names[0], "preset bar shows the preset");
                    bar->next.onClick();
                    ed->tick();
                    check(p.loadedPreset().style == 1 && bar->name.getButtonText() == names[1],
                          "the arrow loads the next one");
                    bar->undoBtn.onClick();
                    ed->tick();
                    check(p.loadedPreset().style == 0 && bar->redoBtn.isEnabled(), "Undo goes back");
                    bar->prev.onClick();
                    ed->tick();
                    check(p.loadedPreset().style == names.size() - 1, "the other arrow wraps round to the last");
                    p.loadFactory(0);
                    ed->tick();
                } else
                    check(false, "preset bar found");
                ed->showForTest(P::EQ);
                Display *disp = nullptr;
                for (auto *ch : ed->getChildren())
                    for (auto *k : ch->getChildren())
                        if (auto *q = dynamic_cast<Display *>(k))
                            disp = q;
                check(disp != nullptr, "display found");
                if (disp) {
                    const auto now = juce::Time::getCurrentTime();
                    disp->mouseMove(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), {640.f, 90.f},
                                                     {}, 0.f, 0.f, 0.f, 0.f, 0.f, disp, disp, now, {640.f, 90.f}, now,
                                                     0, false));
                }
                juce::Image img;
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                for (int k = 0; k < 20; ++k)
                    img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.f);
                const double ms = (juce::Time::getMillisecondCounterHiRes() - t0) / 20;
                check(ms < 33, "full repaint at 2x: " + juce::String(ms, 1) + " ms");
                const auto f = kit::savePng(img, dir.getChildFile("hover.png"));
            }
        }
    }
    return kit::summary();
}
