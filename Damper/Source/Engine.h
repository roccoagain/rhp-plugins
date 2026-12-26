#pragma once
#include "Bands.h"
#include "Match.h"
#include <Accelerate/Accelerate.h>
#include <Fast.h>
#include <atomic>
#include <juce_dsp/juce_dsp.h>
#include <memory>
#include <vector>

namespace damper {
struct Settings {
    float depth = 0.5f, detail = 0.5f, maxCut = 18, attack = 0.005f,
          release = 0.06f;                                            // 0..1, 0..1, dB, seconds, seconds
    float detailTilt = 0, speedTilt = 0, link = 1, mix = 1, trim = 1; // -1..1, -1..1, 0..1, 0..1, gain
    bool hard = false, midSide = false, external = false, delta = false, live = false, bypass = false;
    Bands bands;
};

// Points evenly spaced in octaves from 20 Hz. All decisions are made here, then spread onto the FFT bins.
constexpr int perOctave = 48, gridSize = perOctave * 10;
inline float gridHz(int g) { return 20 * std::exp2((float)g / perOctave); }

class Engine {
public:
    struct View {
        std::array<std::atomic<float>, gridSize> level{}, cut{};
    }; // dB, for the window
    View view;
    Match match; // listens to the original and the processed sound, before Mix and Wet trim

    static int frameFor(double rate) { return rate > 140000 ? 8192 : rate > 70000 ? 4096 : 2048; }
    static int latencyFor(double rate, bool live) { return live ? 0 : frameFor(rate); }

    void prepare(double sampleRate) {
        rate = sampleRate;
        match.prepare(rate);
        N = frameFor(rate);
        half = N / 2;
        taps = half;
        fft = std::make_unique<juce::dsp::FFT>((int)std::log2(N));
        for (auto *set : {&main, &side})
            for (auto &v : *set)
                v.assign((size_t)N * 2, 0.f);
        for (auto &v : ola)
            v.assign((size_t)N, 0.f);
        for (auto *set : {&firOld, &firNew})
            for (auto &v : *set)
                v.assign((size_t)taps, 0.f);
        for (auto &v : spec)
            v.assign((size_t)N * 2, 0.f);
        work.assign((size_t)N * 2, 0.f);
        cum.assign((size_t)half + 2, 0.0);
        logGain.assign((size_t)half + 1, 0.f);
        gain.assign((size_t)half + 1, 1.f);
        wetA.assign((size_t)N, 0.f);
        wetB.assign((size_t)N, 0.f);
        const double tau = juce::MathConstants<double>::twoPi;
        // Normal: root-Hann both ways, so the frames add back up to the input.
        // Live: a long rise and a short fall, so the newest sound counts and it reacts sooner.
        sineWindow.resize((size_t)N);
        liveWindow.resize((size_t)N);
        const int fall = N / 8, climb = N - fall;
        for (int i = 0; i < N; ++i) {
            sineWindow[(size_t)i] = (float)std::sqrt(0.5 - 0.5 * std::cos(tau * i / N));
            liveWindow[(size_t)i] = (float)(i < climb ? 0.5 - 0.5 * std::cos(tau * i / (2 * climb))
                                                      : 0.5 + 0.5 * std::cos(tau * (i - climb) / (2 * fall)));
        }
        for (auto *w : {&sineWindow, &liveWindow}) {
            double energy = 0;
            for (float v : *w)
                energy += (double)v * v;
            windowNorm[w == &liveWindow] = 2.0 / (N * energy) * 2; // a full-scale sine sums to 0 dB
        }
        const float binHz = (float)(rate / N);
        slope.resize((size_t)half + 1);
        for (int k = 0; k <= half; ++k)
            slope[(size_t)k] = std::sqrt(k * binHz / 1000);
        slicesFor.fill(-1000); // the tables depend on the sample rate too
        speedFor.fill(-1000);
        binAt.resize((size_t)half + 1);
        for (int k = 0; k <= half; ++k)
            binAt[(size_t)k] = std::clamp(perOctave * std::log2(std::max(1.f, k * binHz) / 20), 0.f, gridSize - 1.001f);
        reset();
    }
    // From the host: the sound starts afresh, at full level, with whatever settings come next.
    void reset() {
        clear();
        ready = false;
        gate = 1;
        sinceReset = N;
    }

    // sc may be null. Any block size.
    void process(float *const *io, const float *const *sc, int channels, int n, const Settings &next) {
        const bool first = !ready;
        newBands |= first || next.bands != s.bands;
        const bool live = s.live, ms = s.midSide;
        s = next;
        ready = true;
        chans = std::min(channels, 2);
        if (!first) {
            s.live = live;
            s.midSide = ms;
            // Sums and differences are exact, so Mid/Side can switch in place. No latency cannot: its two filters may
            // differ, so it waits below until the sound has faded out, like changing No latency itself.
            if (ms != next.midSide && (chans < 2 || (!live && !next.live)))
                switchMidSide(next.midSide);
        }
        useSide = s.external && sc != nullptr;
        const float dryTo = s.bypass  ? 1
                            : s.delta ? 1
                                      : 1 - s.mix,
                    wetTo = s.bypass  ? 0
                            : s.delta ? -1
                                      : s.mix * s.trim;
        if (first) {
            dryGain = dryTo;
            wetGain = wetTo;
        }
        const float glide = 1 - (float)std::exp(-1 / (0.01 * rate));

        for (int at = 0; at < n;) {
            leaving = s.live != next.live || s.midSide != next.midSide;
            if (leaving && gate <= 0) {
                clear();
                s.live = next.live;
                s.midSide = next.midSide;
                leaving = false;
            }
            hop = s.live ? N / 16 : N / 8;
            const int k = std::min(n - at, hop - pos % hop);
            chunk(io, sc, at, k, dryTo, wetTo, glide);
            at += k;
            pos += k;
            if (pos % hop == 0) {
                if (pos == N)
                    pos = 0;
                frame();
            }
        }
    }

private:
    using Channels = std::array<std::vector<float>, 2>;
    double rate = 48000;
    int N = 2048, half = 1024, taps = 1024, hop = 256, pos = 0, chans = 2;
    juce::int64 sinceReset = 0;
    juce::int64 quietFor = 0; // samples since the last one that was not 0
    bool ready = false, useSide = false, leaving = false, newBands = true;
    bool resting = false; // silence all the way through, so there is nothing to work out
    std::array<bool, 2> flatOld{true, true}, flatNew{true, true}; // filters that change nothing
    Settings s;
    float dryGain = 0, wetGain = 1, gate = 0;
    std::unique_ptr<juce::dsp::FFT> fft;
    Channels main, side, ola, firOld, firNew,
        spec; // main and side hold the last N samples twice over, so any stretch can be read in one piece
    std::vector<float> work, logGain, gain, wetA, wetB, sineWindow, liveWindow, binAt;
    std::vector<double> cum, slope;
    std::array<std::array<float, gridSize>, 2> cut{}, weight{}, rise{}, level{};

    // Worked out again only when a setting they depend on changes.
    struct Edge {
        size_t bin;
        float part;
    };
    struct Slice {
        float wide, boost;
        double scale;
        Edge lo, hi;
    };
    std::array<Slice, gridSize> slices{};
    std::array<float, gridSize> up{}, down{};
    std::array<float, 2> slicesFor{};
    std::array<float, 4> speedFor{};
    double windowNorm[2]{}; // normal, live

    // Empties everything. Fades the sound in again once there is some: for switching modes while playing.
    void clear() {
        for (auto *set : {&main, &side, &ola})
            for (auto &v : *set)
                std::fill(v.begin(), v.end(), 0.f);
        for (auto *set : {&firOld, &firNew})
            for (auto &v : *set) {
                std::fill(v.begin(), v.end(), 0.f);
                if (!v.empty())
                    v[0] = 1;
            }
        for (auto &c : cut)
            c.fill(0);
        for (auto &v : view.cut)
            v = 0;
        for (auto &v : view.level)
            v = -120;
        flatOld = flatNew = {true, true};
        resting = false;
        pos = 0;
        sinceReset = 0;
        gate = 0;
    }

    void switchMidSide(bool on) {
        s.midSide = on;
        if (chans < 2)
            return;
        const float scale = on ? 0.5f : 1.f;
        for (auto *set : {&main, &side, &ola})
            for (size_t i = 0; i < (*set)[0].size(); ++i) {
                float &a = (*set)[0][i], &b = (*set)[1][i];
                const float sum = scale * (a + b);
                b = scale * (a - b);
                a = sum;
            }
        for (size_t g = 0; g < gridSize; ++g)
            cut[0][g] = cut[1][g] = 0.5f * (cut[0][g] + cut[1][g]);
    }

    void chunk(float *const *io, const float *const *sc, int at, int n, float dryTo, float wetTo, float glide) {
        const bool ms = s.midSide && chans == 2;
        float in[2], out[2];
        std::array<float *, 2> wet{wetA.data(), wetB.data()};
        std::array<std::array<float, 1024>, 2> dry;
        bool sound = false;
        for (int i = 0; i < n; ++i) {
            for (int c = 0; c < chans; ++c)
                in[c] = std::isfinite(io[c][at + i]) ? io[c][at + i] : 0.f;
            if (ms) {
                const float m = 0.5f * (in[0] + in[1]);
                in[1] = 0.5f * (in[0] - in[1]);
                in[0] = m;
            }
            for (int c = 0; c < chans; ++c) {
                auto &r = main[(size_t)c];
                const auto p = (size_t)(pos + i);
                dry[(size_t)c][(size_t)i] = s.live ? in[c] : r[p];
                r[p] = r[p + (size_t)N] = in[c];
                sound |= in[c] != 0;
            }
            for (int c = 0; c < chans; ++c)
                in[c] = useSide && std::isfinite(sc[c][at + i]) ? sc[c][at + i] : 0.f;
            if (ms) {
                const float m = 0.5f * (in[0] + in[1]);
                in[1] = 0.5f * (in[0] - in[1]);
                in[0] = m;
            }
            for (int c = 0; c < chans; ++c) {
                auto &r = side[(size_t)c];
                const auto p = (size_t)(pos + i);
                r[p] = r[p + (size_t)N] = in[c];
                sound |= in[c] != 0;
            }
        }
        quietFor = sound ? 0 : quietFor + n;
        for (int c = 0; c < chans; ++c) {
            if (s.live) { // Zero-latency filtering, gliding from the last filter to the new one over a hop.
                const float *x = main[(size_t)c].data() + N + pos - (taps - 1);
                float *w = wet[(size_t)c];
                float *fresh = work.data();
                auto filter = [&](const std::vector<float> &h, bool flat, float *to) {
                    if (flat)
                        std::copy_n(x + taps - 1, n, to);
                    else
                        vDSP_conv(x, 1, h.data() + taps - 1, -1, to, 1, (vDSP_Length)n, (vDSP_Length)taps);
                };
                filter(firOld[(size_t)c], flatOld[(size_t)c], w);
                if (flatOld[(size_t)c] && flatNew[(size_t)c])
                    continue;
                filter(firNew[(size_t)c], flatNew[(size_t)c], fresh);
                for (int i = 0; i < n; ++i)
                    w[i] += (fresh[i] - w[i]) * (float)(pos % hop + i + 1) / (float)hop;
            } else
                for (int i = 0; i < n; ++i) {
                    float &o = ola[(size_t)c][(size_t)(pos + i)];
                    wet[(size_t)c][i] = o;
                    o = 0;
                }
        }
        if (match.wantsSound())
            for (int i = 0; i < n; ++i) {
                const float d[2]{dry[0][(size_t)i], chans > 1 ? dry[1][(size_t)i] : 0.f}, w[2]{wet[0][i], wet[1][i]};
                match.tick(d, w, chans);
            }
        const auto quiet = (juce::int64)(s.live ? 0 : N);
        const float fadeStep = (float)(1 / (0.005 * rate));
        for (int i = 0; i < n; ++i, ++sinceReset) {
            dryGain += (dryTo - dryGain) * glide;
            wetGain += (wetTo - wetGain) * glide;
            gate = std::clamp(gate + (leaving || sinceReset < quiet ? -fadeStep : fadeStep), 0.f,
                              1.f); // no click around switching modes
            for (int c = 0; c < chans; ++c)
                out[c] = gate * (dryGain * dry[(size_t)c][(size_t)i] + wetGain * wet[(size_t)c][i]);
            if (ms) {
                const float l = out[0] + out[1];
                out[1] = out[0] - out[1];
                out[0] = l;
            }
            for (int c = 0; c < chans; ++c)
                io[c][at + i] = out[c];
        }
    }

    void transform(const std::vector<float> &ring, std::vector<float> &to) {
        const auto &w = s.live ? liveWindow : sineWindow;
        juce::FloatVectorOperations::multiply(to.data(), ring.data() + pos, w.data(), N); // pos is the oldest sample
        std::fill(to.begin() + N, to.end(), 0.f);
        fft->performRealOnlyForwardTransform(to.data(), true);
    }

    // Width of the slices being compared, in octaves.
    float widthAt(int g) const {
        const float oct = (float)g / perOctave - 5.64f; // from 1 kHz
        const float d = std::clamp(s.detail + s.detailTilt * oct * 0.15f, 0.f, 1.f);
        return 0.6f * std::exp2(-d * 3.4f); // 0.6 down to 1/18 octave
    }

    void tables() {
        if (newBands) {
            newBands = false;
            // Without Focus, both channels listen the same way.
            const bool focused =
                std::any_of(s.bands.begin(), s.bands.end(), [](auto &b) { return b.on && b.focus != 0; });
            for (int c = 0; c < (focused ? 2 : 1); ++c)
                for (int g = 0; g < gridSize; ++g)
                    weight[(size_t)c][(size_t)g] =
                        std::pow(10.f, sensitivityDb(s.bands, gridHz(g), chans == 1 ? -1 : c) / 20);
            if (!focused)
                weight[1] = weight[0];
        }
        if (const std::array now{s.detail, s.detailTilt}; now != slicesFor) {
            slicesFor = now;
            const float binHz = (float)(rate / N);
            auto edge = [&](float hz) {
                const float b = std::clamp(hz / binHz + 0.5f, 0.f, (float)half + 0.999f);
                return Edge{(size_t)b, b - std::floor(b)};
            };
            for (int g = 0; g < gridSize; ++g) {
                const float hz = gridHz(g), wide = widthAt(g), r = std::exp2(wide / 2);
                float lo = hz / r, hi = hz * r;
                double scale = 1;
                if (hi - lo < 2.5f * binHz) {
                    scale = (hi - lo) / (2.5 * binHz);
                    lo = hz - 1.25f * binHz;
                    hi = hz + 1.25f * binHz;
                } // no finer than the FFT can see
                const float most = 10 * std::log10(2 / wide); // the most a single tone can stand out at this width
                slices[(size_t)g] = {wide, std::pow(12 / most, 0.7f), scale, edge(lo), edge(hi)};
            }
        }
        if (const std::array now{s.attack, s.release, s.speedTilt, (float)hop}; now != speedFor) {
            speedFor = now;
            const float dt = (float)(hop / rate);
            for (int g = 0; g < gridSize; ++g) {
                const float slow = std::exp2(-s.speedTilt * ((float)g / perOctave - 5.64f) * 0.6f);
                up[(size_t)g] = 1 - std::exp(-dt / std::max(1e-4f, s.attack * slow));
                down[(size_t)g] = 1 - std::exp(-dt / std::max(1e-4f, s.release * slow));
            }
        }
    }

    // How far each point rises above its surroundings, and its level, both in dB.
    void detect(const std::vector<float> &x, int c) {
        const double norm = windowNorm[s.live];
        cum[0] = 0;
        for (int k = 0; k <= half; ++k) { // Tilted up 1.5 dB per octave, so typical music reads flat.
            const double re = x[(size_t)(2 * k)], im = x[(size_t)(2 * k + 1)];
            cum[(size_t)k + 1] = cum[(size_t)k] + (re * re + im * im) * norm * slope[(size_t)k];
        }
        auto upTo = [&](Edge e) { return cum[e.bin] + (cum[e.bin + 1] - cum[e.bin]) * e.part; };
        std::array<double, gridSize> band;
        std::array<double, gridSize + 1> sum;
        for (int g = 0; g < gridSize; ++g) {
            const auto &q = slices[(size_t)g];
            band[(size_t)g] = std::max(0.0, upTo(q.hi) - upTo(q.lo)) * q.scale + 1e-12;
        }
        // Surroundings: two passes of a two-octave average, made per octave so widths compare fairly.
        std::array<double, gridSize> around;
        for (int g = 0; g < gridSize; ++g)
            around[(size_t)g] = band[(size_t)g] / slices[(size_t)g].wide;
        for (int pass = 0; pass < 2; ++pass) {
            sum[0] = 0;
            for (int g = 0; g < gridSize; ++g)
                sum[(size_t)g + 1] = sum[(size_t)g] + around[(size_t)g];
            for (int g = 0; g < gridSize; ++g) {
                const int a = std::max(0, g - perOctave), b = std::min(gridSize, g + perOctave + 1);
                around[(size_t)g] = (sum[(size_t)b] - sum[(size_t)a]) / (b - a);
            }
        }
        // In steps of one simple kind each, which the compiler can do several at a time.
        constexpr float toDb = 4.34294482f;
        std::array<float, gridSize> power, ratio;
        for (size_t g = 0; g < gridSize; ++g) {
            power[g] = (float)band[g];
            ratio[g] = (float)(band[g] / (around[g] * slices[g].wide));
        }
        auto &l = level[(size_t)c], &r = rise[(size_t)c];
        for (size_t g = 0; g < gridSize; ++g)
            l[g] = toDb * dsp::fastLog(power[g]);
        for (size_t g = 0; g < gridSize; ++g)
            r[g] = toDb * dsp::fastLog(ratio[g]);
        for (size_t g = 0; g < gridSize; ++g)
            r[g] *= slices[g].boost;
    }

    void frame() {
        const bool silent = quietFor >= N;
        if (silent && resting)
            return;
        tables();
        for (int c = 0; c < chans; ++c) {
            if (silent)
                std::fill(spec[(size_t)c].begin(), spec[(size_t)c].end(), 0.f);
            if (useSide && !silent) {
                transform(side[(size_t)c], spec[(size_t)c]);
                detect(spec[(size_t)c], c);
            }
            if ((!useSide || !s.live) && !silent)
                transform(main[(size_t)c], spec[(size_t)c]);
            if (!useSide || silent)
                detect(spec[(size_t)c], c);
        }
        decide();
        bool flat = true;
        for (int c = 0; c < chans; ++c) {
            const auto &r = cut[(size_t)c];
            // Linked channels get the same cuts, so what was worked out for the first one also fits the second.
            const bool same = c == 1 && cut[0] == cut[1];
            const bool nothing = std::all_of(r.begin(), r.end(), [](float x) { return x == 0; });
            flat &= nothing;
            if (!same)
                for (int k = 0; k <= half; ++k) {
                    const float b = binAt[(size_t)k];
                    const auto i = (size_t)b;
                    logGain[(size_t)k] = -0.1151293f * (r[i] + (r[i + 1] - r[i]) * (b - (float)i));
                }
            if (s.live) {
                flat &= flatNew[(size_t)c];
                design(c, nothing, same);
            } else if (!silent) {
                if (!same)
                    for (int k = 0; k <= half; ++k)
                        gain[(size_t)k] = dsp::fastExp(logGain[(size_t)k]);
                resynth(c);
            }
        }
        // Once the cuts have let go as well, nothing changes until there is sound again.
        resting = silent && flat;
    }

    void decide() {
        for (size_t i = 0; i < gridSize; ++i) {
            float drive[2] = {}, top = -1000;
            for (int c = 0; c < chans;
                 ++c) { // Soft only looks at how far a point sticks out. Hard also follows level, like a compressor.
                const float d =
                    s.hard ? 0.8f * rise[(size_t)c][i] + 0.6f * std::clamp(level[(size_t)c][i] + 30, -60.f, 24.f)
                           : rise[(size_t)c][i];
                drive[c] = d - 24 * std::clamp((-75 - level[(size_t)c][i]) / 15, 0.f, 1.f); // leave near-silence alone
                top = std::max(top, drive[c]);
            }
            float shown = 0;
            for (int c = 0; c < chans; ++c) {
                const float d = s.link >= 1 ? top : drive[c] + (top - drive[c]) * s.link,
                            u = std::min(3.f, s.depth * weight[(size_t)c][i]);
                const float over = d - std::max(0.f, 6 - 4 * u), knee = over <= -3  ? 0
                                                                        : over >= 3 ? over
                                                                                    : (over + 3) * (over + 3) / 12;
                const float want =
                    s.maxCut * (1 - 2 / (dsp::fastExp(std::min(40.f, 4 * u * knee / s.maxCut)) + 1)); // tanh
                float &now = cut[(size_t)c][i];
                now += (want - now) * (want > now ? up[i] : down[i]);
                if (now < 1e-4f)
                    now = 0;
                shown = std::max(shown, now);
            }
            view.cut[i].store(shown, std::memory_order_relaxed);
            view.level[i].store(std::max(level[0][i], chans > 1 ? level[1][i] : -120.f), std::memory_order_relaxed);
        }
    }

    // Normal mode: scale the bins, transform back, overlap and add.
    void resynth(int c) {
        auto &x = spec[(size_t)c];
        for (int k = 0; k <= half; ++k) {
            const float g = gain[(size_t)k];
            x[(size_t)(2 * k)] *= g;
            x[(size_t)(2 * k + 1)] *= g;
        }
        fft->performRealOnlyInverseTransform(x.data());
        auto &o = ola[(size_t)c];
        for (int i = 0; i < N; ++i)
            o[(size_t)((pos + i) & (N - 1))] +=
                x[(size_t)i] * sineWindow[(size_t)i] * 0.25f; // eight overlapping Hanns sum to 4
    }

    // Live mode: the same curve as a minimum-phase filter, through the folded cepstrum.
    void design(int c, bool nothing, bool same) {
        auto &h = firNew[(size_t)c];
        std::swap(h, firOld[(size_t)c]);
        flatOld[(size_t)c] = flatNew[(size_t)c];
        flatNew[(size_t)c] = nothing;
        if (nothing)
            return;
        if (same) {
            h = firNew[0];
            return;
        }
        for (int k = 0; k <= half; ++k) {
            work[(size_t)(2 * k)] = logGain[(size_t)k];
            work[(size_t)(2 * k + 1)] = 0;
        }
        fft->performRealOnlyInverseTransform(work.data());
        for (int i = 1; i < half; ++i)
            work[(size_t)i] *= 2;
        std::fill(work.begin() + half + 1, work.end(), 0.f);
        fft->performRealOnlyForwardTransform(work.data(), true);
        for (int k = 0; k <= half; ++k) {
            const auto z = std::polar(std::exp(work[(size_t)(2 * k)]), work[(size_t)(2 * k + 1)]);
            work[(size_t)(2 * k)] = z.real();
            work[(size_t)(2 * k + 1)] = z.imag();
        }
        fft->performRealOnlyInverseTransform(work.data());
        const int fade = taps / 4;
        for (int i = 0; i < taps; ++i)
            h[(size_t)i] = work[(size_t)i] * (i < taps - fade ? 1.f : (float)(taps - i) / (float)fade);
    }
};
} // namespace damper
