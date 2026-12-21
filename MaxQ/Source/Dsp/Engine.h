#pragma once
#include "Clipper.h"
#include "DynamicEq.h"
#include "Dynamics.h"
#include "Equalizer.h"
#include "Imager.h"
#include "Impact.h"
#include "LowEnd.h"
#include "Maximizer.h"
#include "Ott.h"
#include "Rumble.h"
#include "Saturator.h"
#include "Stabilizer.h"

namespace dsp {
using Order = std::array<int, P::NumModules - 1>;
inline Order defaultOrder() {
    Order o;
    for (int i = 0; i < (int)o.size(); ++i)
        o[(size_t)i] = i;
    return o;
}

struct Engine {
    EqMod eq;
    DynEqMod deq;
    StabMod stab;
    LowEndMod low;
    ImpactMod imp;
    DynMod dyn;
    OttMod ott;
    RumbleMod rum;
    SaturatorMod sat;
    ImagerMod img;
    ClipMod clip;
    MaxMod mx;
    Mod *mods[P::NumModules]{&eq, &deq, &stab, &low, &imp, &dyn, &ott, &rum, &sat, &img, &clip, &mx};
    Delay dry[P::NumModules], master;
    double mixv[P::NumModules]{};
    bool live[P::NumModules]{};
    Telemetry tel;
    BandPeaks split;
    Loudness lin, lout;
    TruePeak tpm[2];
    double fs = 48000, match = 0, byp = 0, duck = 1;
    int total = 0;
    Smooth gi, go;
    Order cur = defaultOrder();
    juce::Random rng{1};
    std::vector<double> side;
    int sw = 0;
    std::atomic<bool> resetMeters{false};

    void prepare(double sr) {
        fs = sr;
        total = 0;
        for (int m = 0; m < P::NumModules; ++m) {
            mods[m]->prepare(sr);
            dry[m].prepare(mods[m]->latency());
            total += mods[m]->latency();
        }
        master.prepare(total);
        side.assign((size_t)(total + kChunk), 0.0);
        lin.prepare(sr);
        lout.prepare(sr);
        split.prepare(sr);
        reset();
    }
    void reset() {
        for (int m = 0; m < P::NumModules; ++m) {
            mods[m]->reset();
            dry[m].reset();
            mixv[m] = 0;
            live[m] = false;
        }
        master.reset();
        std::fill(side.begin(), side.end(), 0.0);
        sw = 0;
        lin.reset();
        lout.reset();
        split.reset();
        for (auto &t : tpm)
            t.reset();
        gi = {};
        go = {};
        match = 0;
        byp = 0;
        duck = 1;
        first = true;
        tel.maxTP = -100;
    }
    bool first = true;

    void process(float *L, float *R, int n, const P::Values &v, const Order &order, const float *sc0 = nullptr,
                 const float *sc1 = nullptr) // sc: sidechain, may be null
    {
        for (int i = 0; i < n; i += kChunk)
            chunk(L + i, R + i, std::min(kChunk, n - i), v, order, sc0 ? sc0 + i : nullptr, sc1 ? sc1 + i : nullptr);
    }
    void chunk(float *L, float *R, int n, const P::Values &v, const Order &order, const float *sc0, const float *sc1) {
        alignas(16) double a[2][kChunk], rf[2][kChunk], raw[2][kChunk];
        double *x[2]{a[0], a[1]};
        double *ref[2]{rf[0], rf[1]};
        const float *p = v.data();
        const double c = 1 - std::exp(-n / (0.02 * fs)), fade = 1.0 / (0.01 * fs);
        const double ig = dbToLin(gi.step(p[P::gIn], c));
        if (resetMeters.exchange(false)) {
            lin.resetI();
            lout.resetI();
            tel.maxTP = -100;
        }
        float ip[2]{};
        for (int s = 0; s < n; ++s) {
            raw[0][s] = std::isfinite(L[s]) ? L[s] : 0;
            raw[1][s] = std::isfinite(R[s]) ? R[s] : 0;
            a[0][s] = raw[0][s] * ig;
            a[1][s] = raw[1][s] * ig;
            lin.tick(raw[0][s], raw[1][s]);
            ip[0] = std::max(ip[0], (float)std::abs(a[0][s]));
            ip[1] = std::max(ip[1], (float)std::abs(a[1][s]));
            master.tick(raw[0][s], raw[1][s]);
        }
        for (size_t k = 0; k < 2; ++k)
            Telemetry::hold(tel.inPk[k], ip[k]);
        int w = tel.pos.load(std::memory_order_relaxed);
        for (int s = 0; s < n; ++s)
            tel.in[(size_t)((w + s) % Telemetry::ring)].store((float)(0.5 * (a[0][s] + a[1][s])),
                                                              std::memory_order_relaxed);
        for (int s = 0; s < n; ++s) {
            const auto q = (size_t)((w + s) % Telemetry::ring);
            tel.car[q].store(0, std::memory_order_relaxed);
            tel.body[q].store(0, std::memory_order_relaxed);
        }

        // Reordering ducks the output for a few ms to avoid a click.
        if (order != cur && (duck <= 0 || first))
            cur = order;
        // The sidechain arrives undelayed, so hold it back by the latency of whatever sits before Rumble in the chain.
        int before = 0;
        for (int m : cur) {
            if (m == P::Rumble)
                break;
            before += mods[m]->latency();
        }
        double key[kChunk];
        const int len = (int)side.size();
        for (int s = 0; s < n; ++s) {
            const double k = sc0 ? 0.5 * (sc0[s] + (sc1 ? sc1 : sc0)[s]) : 0.0;
            side[(size_t)sw] = std::isfinite(k) ? k : 0.0;
            key[s] = side[(size_t)((sw - before + len) % len)];
            sw = (sw + 1) % len;
        }
        rum.key = sc0 ? key : nullptr;
        for (size_t i = 0; i < cur.size(); ++i)
            run(cur[i], x, ref, n, p, fade);
        run(P::Maximizer, x, ref, n, p, fade);

        const double og = dbToLin(go.step(p[P::gOut], c)), want = p[P::gMatch] > 0.5f && lin.S > -60 && lout.S > -60
                                                                      ? juce::jlimit(-24.0, 24.0, lin.S - lout.S)
                                                                      : 0.0;
        match += (want - match) * (1 - std::exp(-n / (0.3 * fs)));
        const double mg = dbToLin(match), bt = p[P::gBypass] > 0.5f ? 1 : 0;
        if (first)
            byp = bt;
        const int bits = (int)p[P::gDither];
        const double lsb = bits == 1 ? 1.0 / 8388608 : 1.0 / 32768;
        float op[2]{};
        double tpk = 0;
        for (int s = 0; s < n; ++s) {
            byp += juce::jlimit(-fade, fade, bt - byp);
            duck += order != cur ? -fade : fade;
            duck = juce::jlimit(0.0, 1.0, duck);
            double y[2]{a[0][s] * og * duck, a[1][s] * og * duck};
            lout.tick(y[0], y[1]);
            for (int ch = 0; ch < 2; ++ch) {
                double o = y[ch] * mg;
                if (bits)
                    o = std::round(o / lsb + rng.nextDouble() - rng.nextDouble()) * lsb;
                o = byp <= 0 ? o : byp >= 1 ? raw[ch][s] : o + (raw[ch][s] - o) * byp;
                (ch ? R : L)[s] = (float)o;
                split.tick((size_t)ch, o);
                op[ch] = std::max(op[ch], (float)std::abs(o));
                tpk = std::max(tpk, tpm[ch].tick(o, true));
            }
            const auto q = (size_t)((w + s) % Telemetry::ring);
            tel.l[q].store(L[s], std::memory_order_relaxed);
            tel.r[q].store(R[s], std::memory_order_relaxed);
        }
        tel.pos.store((w + n) % Telemetry::ring, std::memory_order_release);
        first = false;
        tel.note(Telemetry::trOut, std::max(op[0], op[1]));
        {
            const auto b = split.take();
            for (size_t k = 0; k < 3; ++k) {
                Telemetry::hold(tel.outBand[k], b[k]);
                tel.note((Telemetry::Trace)(Telemetry::trOutLow + (int)k), b[k]);
            }
        }
        tel.pushTrace(n, fs);
        for (size_t k = 0; k < 2; ++k)
            Telemetry::hold(tel.outPk[k], op[k]);
        const auto td = (float)linToDb(tpk);
        tel.outTP = td;
        if (td > tel.maxTP)
            tel.maxTP = td;
        tel.inM = (float)lin.M;
        tel.inI = (float)lin.I;
        tel.outM = (float)lout.M;
        tel.outS = (float)lout.S;
        tel.outI = (float)lout.I;
    }
    void run(int m, double **x, double **ref, int n, const float *p, double fade) {
        double d[2][kChunk];
        for (int s = 0; s < n; ++s) {
            d[0][s] = x[0][s];
            d[1][s] = x[1][s];
            dry[m].tick(d[0][s], d[1][s]);
        }
        const double to = p[P::mOn + m] > 0.5f ? 1 : 0;
        if (first)
            mixv[m] = to;
        if (to == 0 && mixv[m] <= 0) {
            if (live[m]) {
                mods[m]->reset();
                live[m] = false;
            }
            for (int c = 0; c < 2; ++c)
                std::copy(d[c], d[c] + n, x[c]);
            return;
        }
        live[m] = true;
        for (int c = 0; c < 2; ++c)
            std::copy(d[c], d[c] + n, ref[c]);
        mods[m]->process(x, ref, n, p, tel);
        const bool delta = p[P::mDelta + m] > 0.5f;
        for (int s = 0; s < n; ++s) {
            mixv[m] += juce::jlimit(-fade, fade, to - mixv[m]);
            for (int c = 0; c < 2; ++c) {
                const double w = delta ? x[c][s] - ref[c][s] : x[c][s];
                x[c][s] = mixv[m] >= 1 ? w : d[c][s] + (w - d[c][s]) * mixv[m];
            }
        }
    }
};
} // namespace dsp
