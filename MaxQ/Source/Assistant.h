#pragma once
#include "Dsp.h"

// Rule-based mastering assistant: measures a captured passage, derives settings, then
// renders the passage through a private engine until the loudness target is met.
namespace assistant {
struct Options {
    std::array<bool, P::NumModules> use{};
    int genre = 0;
    float lufs = -11;
    int intensity = 1;
};
struct Result {
    P::Values v;
    juce::StringArray notes;
    bool ok = false;
};

struct Analysis {
    double band[16]{}, rms4[4]{}, crest4[4]{}, width4[4]{}, lufs = -100;
};

inline Analysis analyse(const std::vector<float> &L, const std::vector<float> &R, double fs) {
    Analysis a;
    dsp::Coef k[16];
    dsp::Svf f[16][2];
    dsp::Crossover xm;
    dsp::Loudness ln;
    ln.prepare(fs);
    xm.prepare(fs);
    xm.set(120, 900, 5000);
    for (int i = 0; i < 16; ++i)
        k[i].set(dsp::BandPass, dsp::StabMod::freq(i), 2.0, 0, fs);
    double mm[4]{}, ss[4]{}, pk[4]{}, ms[4]{};
    const size_t n = L.size();
    const double cp = dsp::coefMs(300, fs);
    double crest[4]{};
    long long used = 0;
    for (size_t s = 0; s < n; ++s) {
        const double l = L[s], r = R[s];
        ln.tick(l, r);
        for (int i = 0; i < 16; ++i) {
            const double x = f[i][0].tick(k[i], l), y = f[i][1].tick(k[i], r);
            a.band[i] += x * x + y * y;
        }
        double bl[4], br[4];
        xm.split(0, l, bl);
        xm.split(1, r, br);
        for (int b = 0; b < 4; ++b) {
            const double m = 0.5 * (bl[b] + br[b]), d = 0.5 * (bl[b] - br[b]),
                         v = std::max(bl[b] * bl[b], br[b] * br[b]);
            mm[b] += m * m;
            ss[b] += d * d;
            ms[b] += v;
            pk[b] = std::max(v, pk[b] * (1 - cp));
            crest[b] += pk[b];
        }
        ++used;
    }
    const double N = (double)std::max(1LL, used);
    for (auto &b : a.band)
        b /= N;
    for (int b = 0; b < 4; ++b) {
        a.rms4[b] = 10 * std::log10(2 * ms[b] / N + 1e-12);
        a.crest4[b] = 10 * std::log10((crest[b] + 1e-12) / (ms[b] + 1e-12));
        a.width4[b] = 10 * std::log10((ss[b] + 1e-12) / (mm[b] + 1e-12));
    }
    a.lufs = ln.I;
    return a;
}

inline double render(const P::Values &v, const std::vector<float> &L, const std::vector<float> &R, double fs,
                     double *peak, const std::atomic<bool> &cancel) {
    auto e = std::make_unique<dsp::Engine>();
    e->prepare(fs);
    float l[256], r[256];
    const auto o = dsp::defaultOrder();
    for (size_t i = 0; i < L.size() && !cancel; i += 256) {
        const size_t n = std::min<size_t>(256, L.size() - i);
        std::copy_n(L.begin() + (long)i, n, l);
        std::copy_n(R.begin() + (long)i, n, r);
        e->process(l, r, (int)n, v, o);
    }
    if (peak)
        *peak = e->tel.maxTP;
    return e->lout.I;
}

inline Result run(const std::vector<float> &L, const std::vector<float> &R, double fs, const Options &o,
                  const P::Values &base, const std::atomic<bool> &cancel) {
    Result res;
    auto &v = res.v;
    v = P::defaults();
    v[P::gMatch] = base[P::gMatch];
    v[P::gDither] = base[P::gDither];
    for (int i = P::rbSource; i <= P::rbRel; ++i)
        v[(size_t)i] = base[(size_t)i]; // Rumble is a creative choice: left exactly as it was
    auto a = analyse(L, R, fs);
    if (a.lufs < -60) {
        res.notes.add("The passage was too quiet to analyse. Play a louder section and try again.");
        return res;
    }
    const double k = o.intensity == 0 ? 0.35 : o.intensity == 1 ? 0.55 : 0.75;
    auto db1 = [](double x) { return juce::String(x, 1); };
    auto sgn = [&](double x) { return (x > 0 ? "+" : "") + db1(x); };
    for (int m = 0; m < P::NumModules; ++m)
        v[(size_t)(P::mOn + m)] = m == P::Rumble ? base[P::mOn + P::Rumble] : 0;
    auto on = [&](int m) {
        const bool u = o.use[(size_t)m];
        if (u)
            v[(size_t)(P::mOn + m)] = 1;
        return u;
    };
    res.notes.add("Input " + db1(a.lufs) + " LUFS");
    if (a.lufs < -18) // bring quiet mixes up to working level, so thresholds keep their range
    {
        const double g = std::min(24.0, -18 - a.lufs);
        v[P::gIn] = (float)g;
        a.lufs += g;
        for (auto &b : a.band)
            b *= std::pow(10.0, g / 10);
        for (auto &r : a.rms4)
            r += g;
        res.notes.add("Input gain: " + sgn(g) + " dB to reach working level");
    }

    double dev[16], mean = 0;
    for (int i = 0; i < 16; ++i) {
        dev[i] = P::targetDb(o.genre, dsp::StabMod::freq(i)) - 10 * std::log10(a.band[i] + 1e-12);
        mean += dev[i] / 16;
    }
    for (auto &d : dev)
        d = juce::jlimit(-12.0, 12.0, d - mean);

    if (on(P::EQ)) {
        double B[7][16], g[7]{}, r[16];
        std::copy(dev, dev + 16, r);
        auto at = [&](int b, int f) -> float & { return v[(size_t)(P::eq0 + b * P::eqStride + f)]; };
        for (int b = 0; b < 7; ++b) {
            dsp::Coef c;
            c.set((int)at(b + 1, P::eqType), at(b + 1, P::eqFreq), at(b + 1, P::eqQ), 1, fs);
            for (int i = 0; i < 16; ++i)
                B[b][i] = dsp::linToDb(c.mag(dsp::StabMod::freq(i), fs));
        }
        for (int it = 0; it < 60; ++it)
            for (int b = 0; b < 7; ++b) {
                double num = 0, den = 0.6;
                for (int i = 0; i < 16; ++i) {
                    num += B[b][i] * (r[i] + B[b][i] * g[b]);
                    den += B[b][i] * B[b][i];
                }
                const double ng = juce::jlimit(-8.0, 8.0, num / den);
                for (int i = 0; i < 16; ++i)
                    r[i] -= B[b][i] * (ng - g[b]);
                g[b] = ng;
            }
        int big = 0;
        for (int b = 0; b < 7; ++b) {
            g[b] = juce::jlimit(-4.5, 4.5, g[b] * k);
            at(b + 1, P::eqGain) = (float)g[b];
            if (std::abs(g[b]) > std::abs(g[big]))
                big = b;
        }
        at(0, P::eqOn) = 1;
        res.notes.add("Equalizer: largest move " + sgn(g[big]) + " dB at " + juce::String((int)at(big + 1, P::eqFreq)) +
                      " Hz");
    }
    if (on(P::DynEQ)) {
        auto setB = [&](int b, int idx) {
            auto *q = &v[(size_t)(P::deq0 + b * P::dqStride)];
            const double f = dsp::StabMod::freq(idx);
            q[P::dqFreq] = (float)f;
            q[P::dqThr] = (float)juce::jlimit(-60.0, 0.0, 10 * std::log10(a.band[idx] + 1e-12) + 4);
            q[P::dqRange] = (float)(-5 * k);
        };
        setB(1, 5);
        setB(2, 11);
        res.notes.add("Dynamic EQ: controlling build-up near 300 Hz and 3.5 kHz");
    }
    if (on(P::Stabilizer)) {
        v[P::stTarget] = (float)o.genre;
        v[P::stAmount] = (float)(k * 60);
        v[P::stRange] = 4;
        res.notes.add("Stabilizer: " + P::genres[o.genre] + " target at " + juce::String((int)v[P::stAmount]) + "%");
    }
    if (on(P::LowEnd)) {
        v[P::lePeak] = (float)juce::jlimit(10.0, 70.0, (a.crest4[0] - 3) * 12 * k);
        v[P::lePunch] = (float)(20 * k);
        res.notes.add("Low End: peak control " + juce::String((int)v[P::lePeak]) + "%");
    }
    if (on(P::Impact)) {
        for (int b = 0; b < 4; ++b)
            v[(size_t)(P::imAmt + b)] = (float)(juce::jlimit(0.0, 1.0, (9 - a.crest4[b]) / 6) * 45 * k);
        res.notes.add("Impact: up to " + juce::String((int)*std::max_element(&v[P::imAmt], &v[P::imAmt] + 4)) +
                      "% punch");
    }
    if (on(P::Dynamics)) {
        for (int b = 0; b < 4; ++b) {
            auto *q = &v[(size_t)(P::dy0 + b * P::dyStride)];
            q[P::dyThr] = (float)juce::jlimit(-60.0, 0.0, a.rms4[b] + 2);
            q[P::dyRatio] = (float)(1.2 + k);
            q[P::dyGain] = (float)k;
        }
        res.notes.add("Dynamics: " + db1(1.2 + k) + ":1 around each band's average level");
    }
    if (on(P::OTT)) {
        v[P::otMix] = 30;
        res.notes.add("OTT: 30% mix");
    }
    if (on(P::Saturator)) {
        const float am[]{8, 16, 24, 30};
        for (int b = 0; b < 4; ++b)
            v[(size_t)(P::exAmt + b)] = am[b] * (float)k;
        v[P::exMode] = P::genres[o.genre] == "Electronic Indie" ? 2.f : 0.f;
        res.notes.add("Saturator: light harmonics, strongest above 5 kHz");
    }
    if (on(P::Imager)) {
        v[P::igWidth] = -70;
        for (int b = 1; b < 4; ++b)
            v[(size_t)(P::igWidth + b)] =
                (float)juce::jlimit(-15.0, 45.0, (-9 - a.width4[b]) * 5 * k * (b == 1 ? 0.4 : 1));
        res.notes.add("Imager: lows narrowed, highs " + juce::String(v[P::igWidth + 3] >= 0 ? "+" : "") +
                      juce::String((int)v[P::igWidth + 3]) + "%");
    }
    const bool clip = on(P::Clipper); // set from the limiter's threshold, so it only meets the peaks the limiter would
                                      // otherwise work hardest on
    auto place = [&] {
        if (clip)
            v[P::cpThr] = (float)juce::jlimit(-18.0, 0.0, v[P::mxThr] + 6.0 - 1.5 * o.intensity);
    };
    const bool max = on(P::Maximizer);
    double peak = 0, out = 0;
    if (max) {
        v[P::mxMode] = o.intensity == 2 ? 1.f : 0.f;
        v[P::mxTrans] = (float)(30 * k);
        v[P::mxThr] = (float)juce::jlimit(-24.0, 0.0, a.lufs - o.lufs);
        for (int it = 0; it < 7 && !cancel; ++it) {
            place();
            out = render(v, L, R, fs, &peak, cancel);
            const double e = o.lufs - out;
            if (std::abs(e) < 0.15)
                break;
            const float t = (float)juce::jlimit(-24.0, 0.0, v[P::mxThr] - e * 1.15);
            if (t == v[P::mxThr])
                break;
            v[P::mxThr] = t;
        }
        if (out > o.lufs + 0.3) {
            v[P::gOut] = (float)std::max(-24.0, o.lufs - out);
            out += v[P::gOut];
            peak += v[P::gOut];
        }
        res.notes.add("Maximizer: threshold " + db1(v[P::mxThr]) + " dB, ceiling " + db1(v[P::mxCeil]) + " dBTP");
    } else {
        if (clip)
            v[P::cpThr] = -1;
        out = render(v, L, R, fs, &peak, cancel);
        const double g = juce::jlimit(-24.0, 24.0, std::min(o.lufs - out, -1.0 - peak));
        v[P::gOut] = (float)g;
        out += g;
        peak += g;
        res.notes.add("No Maximizer: output gain " + sgn(g) + " dB, capped so peaks stay below -1 dBTP");
    }
    if (clip)
        res.notes.add("Clipper: shaving peaks above " + db1(v[P::cpThr]) + " dB");
    res.notes.add("Result " + db1(out) + " LUFS, peak " + db1(peak) + " dBTP" +
                  (std::abs(out - o.lufs) > 0.6 ? "  (target " + db1(o.lufs) + " not reached)" : ""));
    res.ok = !cancel;
    return res;
}
} // namespace assistant
