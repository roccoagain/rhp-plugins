#pragma once
// Shared helpers for testing, measuring and picturing any plugin in this folder, with no DAW.
// Everything is in namespace kit. In order: reporting, signals, measurements, the host, windows, files.
#include <complex>
#include <functional>
#include <iostream>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace kit {
using Buf = juce::AudioBuffer<float>;
constexpr double pi = juce::MathConstants<double>::pi, tau = 2 * pi;

// ============================================================ Reporting
inline int fails = 0, checks = 0;
inline bool check(bool ok, const juce::String &what) {
    std::cout << (ok ? "  ok   " : "  FAIL ") << what << "\n";
    ++checks;
    if (!ok)
        ++fails;
    return ok;
}
inline void section(const juce::String &name) { std::cout << name << "\n"; }
// A run with no checks fails: most likely the section name was mistyped.
inline int summary() {
    if (checks == 0) {
        std::cout << "FAILED: nothing was tested. Is that the name of a section?\n";
        return 1;
    }
    std::cout << (fails ? juce::String(fails) + " FAILED\n" : juce::String("All passed\n"));
    return fails ? 1 : 0;
}

// Splits a slow section across processes: "2/5" means this process takes every fifth item, starting at the third.
struct Share {
    int part = 0, parts = 1;
    bool mine(int i) const { return i % parts == part; }
    static Share parse(const juce::String &s) {
        return {s.upToFirstOccurrenceOf("/", false, false).getIntValue(),
                juce::jmax(1, s.fromFirstOccurrenceOf("/", false, false).getIntValue())};
    }
};

// ============================================================ Test signals (stereo unless said otherwise)
// Any signal: f (seconds, channel) gives the sample.
template <typename F> Buf make(double rate, double sec, int ch, F f) {
    Buf b(ch, (int)(rate * sec));
    for (int c = 0; c < ch; ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample(c, i, f(i / rate, c));
    return b;
}

inline Buf tone(double hz, double sec, float amp = 0.5f, double rate = 48000, int ch = 2) {
    Buf b(ch, (int)(rate * sec));
    for (int i = 0; i < b.getNumSamples(); ++i)
        for (int c = 0; c < ch; ++c)
            b.setSample(c, i, amp * (float)std::sin(2 * pi * hz * i / rate));
    return b;
}

inline Buf silence(double sec, double rate = 48000, int ch = 2) {
    Buf b(ch, (int)(rate * sec));
    b.clear();
    return b;
}

// White noise, the same every time for one seed. Channels are independent.
inline Buf noise(double sec, float amp = 0.1f, double rate = 48000, int seed = 1, int ch = 2) {
    Buf b(ch, (int)(rate * sec));
    juce::Random r(seed);
    for (int c = 0; c < ch; ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample(c, i, amp * (r.nextFloat() * 2 - 1));
    return b;
}

// A sine gliding from f0 to f1 at an even speed in octaves.
inline Buf sweep(double f0, double f1, double sec, float amp = 0.5f, double rate = 48000) {
    Buf b(2, (int)(rate * sec));
    const double k = std::log(f1 / f0) / sec;
    for (int i = 0; i < b.getNumSamples(); ++i) {
        const double t = i / rate;
        const float x = amp * (float)std::sin(tau * f0 * (std::exp(k * t) - 1) / k);
        b.setSample(0, i, x);
        b.setSample(1, i, x);
    }
    return b;
}

// One full-scale sample at a time, silence elsewhere.
inline Buf impulse(double sec, double at = 0, float amp = 1, double rate = 48000) {
    auto b = silence(sec, rate);
    for (int c = 0; c < 2; ++c)
        b.setSample(c, (int)(at * rate), amp);
    return b;
}

// Hits every half second: a decaying tone starting at its peak. Sample it at t seconds.
inline float hits(double t, double decay = 0.12, double hz = 200) {
    const double u = std::fmod(t, 0.5);
    return (float)(std::exp(-u / decay) * std::cos(2 * pi * hz * u));
}

// A beat: kick, snare, hats, bass and a held chord. Slightly narrower on the right.
inline Buf beat(double sec, double bpm = 120, double rate = 48000) {
    Buf b(2, (int)(rate * sec));
    juce::Random r(3);
    double ph = 0, lp = 0;
    const double q = 60 / bpm;
    for (int i = 0; i < b.getNumSamples(); ++i) {
        const double t = i / rate, k = std::fmod(t, 2 * q), s = std::fmod(t + q, 2 * q), h = std::fmod(t, q / 2),
                     w = r.nextDouble() * 2 - 1;
        lp += (w - lp) * 0.5;
        ph += 2 * pi * (48 + 160 * std::exp(-k * 38)) / rate;
        double chord = 0;
        for (double f : {220.0, 277.2, 329.6})
            chord += std::sin(2 * pi * f * t);
        const double m = 0.6 * std::sin(ph) * std::exp(-k * 8) + 0.35 * w * std::exp(-s * 18) +
                         0.12 * (w - lp) * std::exp(-h * 45) + 0.05 * chord;
        b.setSample(0, i, (float)m);
        b.setSample(1, i, (float)(m * 0.96));
    }
    return b;
}

// Fuller made-up music at 120 bpm: kick, bass, snare, noisy hats, a wide chord. Good for mastering-type processing.
inline Buf music(double rate, double sec, float gain) {
    Buf b(2, (int)(rate * sec));
    juce::Random r(3);
    const double tp = 2 * pi;
    double lp = 0, ph = 0;
    for (int i = 0; i < b.getNumSamples(); ++i) {
        const double t = i / rate, bt = std::fmod(t, 0.5), hat = std::fmod(t, 0.125), bar = std::fmod(t, 2.0);
        ph += tp * (50 + 150 * std::exp(-bt * 40)) / rate;
        const double kick = std::sin(ph) * std::exp(-bt * 9), w = r.nextDouble() * 2 - 1;
        lp += (w - lp) * 0.5;
        const double sn = std::fmod(t + 0.5, 1.0) < 0.2 ? w * std::exp(-std::fmod(t + 0.5, 1.0) * 22) : 0,
                     h = (w - lp) * std::exp(-hat * 50);
        const double bs = std::sin(tp * 55 * t) * 0.5 + 0.2 * std::sin(tp * 110 * t);
        double cl = 0, cr = 0;
        for (double f : {220.0, 277.2, 329.6, 440.0, 880.0}) {
            cl += std::sin(tp * f * t);
            cr += std::sin(tp * f * 1.003 * t + 1);
        }
        const double m = 0.8 * kick + 0.35 * bs + 0.35 * sn;
        b.setSample(0, i, gain * (float)(m + 0.07 * cl * (1 - bar * 0.3) + 0.12 * h));
        b.setSample(1, i, gain * (float)(m + 0.07 * cr * (1 - bar * 0.3) + 0.10 * h));
    }
    return b;
}

// A made-up singer: one MIDI note after another, each noteSec long, on an "ah" vowel with fixed formants. consonants
// puts 60 ms of "s" noise at the start of every note; vibrato is in semitones; amp is the peak.
inline Buf voice(const std::vector<double> &notes, double noteSec, double rate = 48000, bool consonants = false,
                 double vibrato = 0, float amp = 0.3f) {
    Buf b(2, (int)(rate * noteSec * (double)notes.size()));
    const double formants[4][3]{{700, 90, 1}, {1150, 110, 0.6}, {2600, 160, 0.35}, {3400, 220, 0.2}};
    double z[4][2]{}, phase = 0, last = 0;
    juce::Random r(5);
    for (int i = 0; i < b.getNumSamples(); ++i) {
        const double t = i / rate, u = std::fmod(t, noteSec);
        const double note =
            notes[std::min(notes.size() - 1, (size_t)(t / noteSec))] + vibrato * std::sin(tau * 5.5 * t);
        phase += 440 * std::exp2((note - 69) / 12) / rate;
        phase -= std::floor(phase);
        // Glottal flow: opens slowly, closes fast. Its slope excites the formants.
        const double flow = phase < 0.6    ? 0.5 - 0.5 * std::cos(pi * phase / 0.6)
                            : phase < 0.75 ? std::cos(pi / 2 * (phase - 0.6) / 0.15)
                                           : 0;
        const double push = (flow - last) * rate / 48000;
        last = flow;
        double y = 0;
        for (int k = 0; k < 4; ++k) {
            const double q = std::exp(-pi * formants[k][1] / rate), w = tau * formants[k][0] / rate;
            const double v = push + 2 * q * std::cos(w) * z[k][0] - q * q * z[k][1];
            z[k][1] = z[k][0];
            z[k][0] = v;
            y += formants[k][2] * v * std::sin(w) * (1 - q) * 20;
        }
        const double s = consonants && u < 0.06 ? 1 : 0;
        const double out = s > 0 ? 0.03 * (r.nextDouble() * 2 - 1) : y * std::min(1.0, u / 0.01);
        b.setSample(0, i, (float)out);
        b.setSample(1, i, (float)out);
    }
    b.applyGain(amp / std::max(1e-6f, b.getMagnitude(0, b.getNumSamples())));
    return b;
}

// ============================================================ Measurements
inline double db(double x) { return 20 * std::log10(std::max(x, 1e-9)); }
inline double peakDb(const Buf &b, int from = 0, int n = -1) {
    if (n < 0)
        n = b.getNumSamples() - from;
    return db(b.getMagnitude(from, n));
}
inline double rmsDb(const Buf &b, int from = 0, int n = -1, int ch = 0) {
    if (n < 0)
        n = b.getNumSamples() - from;
    return db(b.getRMSLevel(ch, from, n));
}

// Amplitude of one frequency in a Hann window: 1 = a full-scale sine. Exact for any n, no FFT size limits.
inline double amplitudeAt(const Buf &b, double hz, int from, int n, double rate = 48000, int ch = 0) {
    double re = 0, im = 0, win = 0;
    for (int i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2 * pi * i / n), x = b.getSample(ch, from + i) * w;
        re += x * std::cos(2 * pi * hz * i / rate);
        im += x * std::sin(2 * pi * hz * i / rate);
        win += w;
    }
    return 2 * std::sqrt(re * re + im * im) / win;
}
// The same in dB: 0 = a full-scale sine.
inline double levelAt(const Buf &b, double hz, int from, int n, double rate = 48000, int ch = 0) {
    return 20 * std::log10(amplitudeAt(b, hz, from, n, rate, ch) + 1e-12);
}

// Pitch of one voice or instrument as a MIDI note (69 = A at 440 Hz), by autocorrelation. 0 if there is no clear pitch.
inline double pitchAt(const Buf &b, int from, int n, double rate = 48000, int ch = 0, double lo = 50,
                      double hi = 1500) {
    const int top = (int)(rate / lo) + 2, bottom = std::max(2, (int)(rate / hi));
    std::vector<double> r((size_t)top + 1, 0.0);
    auto *x = b.getReadPointer(ch) + from;
    double best = 0;
    for (int lag = bottom - 1; lag <= top; ++lag) {
        double xy = 0, xx = 1e-12, yy = 1e-12;
        for (int i = 0; i < n - top; ++i) {
            xy += (double)x[i] * x[i + lag];
            xx += (double)x[i] * x[i];
            yy += (double)x[i + lag] * x[i + lag];
        }
        r[(size_t)lag] = xy / std::sqrt(xx * yy);
        if (lag >= bottom)
            best = std::max(best, r[(size_t)lag]);
    }
    if (best < 0.5)
        return 0;
    for (int lag = bottom; lag < top; ++lag) { // the shortest lag that is nearly as good as the best
        const double a = r[(size_t)lag - 1], m = r[(size_t)lag], c = r[(size_t)lag + 1];
        if (m > best * 0.93 && m >= a && m >= c)
            return 69 + 12 * std::log2(rate / (lag + 0.5 * (a - c) / (a - 2 * m + c - 1e-15)) / 440);
    }
    return 0;
}

// Gain the processing applied around time t, from peaks: out vs in, in dB.
inline double gainAt(const Buf &in, const Buf &out, double rate, double t, double len = 0.005) {
    const int a = (int)(t * rate), n = (int)(len * rate);
    return db(out.getMagnitude(0, a, n)) - db(in.getMagnitude(0, a, n));
}

// True peak in dBTP: 16x windowed sinc, checked around the loudest samples only.
inline double truePeakDb(const Buf &b, int from = 0) {
    double pk = 0;
    for (int c = 0; c < b.getNumChannels(); ++c) {
        auto *x = b.getReadPointer(c);
        const float mag = b.getMagnitude(c, from, b.getNumSamples() - from);
        for (int i = from + 64; i < b.getNumSamples() - 65; ++i) {
            pk = std::max(pk, (double)std::abs(x[i]));
            if (std::max(std::abs(x[i]), std::abs(x[i + 1])) < mag * 0.75f)
                continue;
            for (int p = 1; p < 16; ++p) {
                double s = 0;
                for (int k = -63; k <= 64; ++k) {
                    const double u = p / 16.0 - k;
                    s += x[i + k] * std::sin(pi * u) / (pi * u) * (0.5 + 0.5 * std::cos(pi * u / 65));
                }
                pk = std::max(pk, std::abs(s));
            }
        }
    }
    return 20 * std::log10(pk);
}

// How far b (delayed by lat samples) is from a, in dB below a. A null test: -100 means identical in practice.
inline double errDb(const Buf &a, const Buf &b, int lat, int from) {
    double e = 0, s = 0;
    for (int c = 0; c < std::min(a.getNumChannels(), b.getNumChannels()); ++c)
        for (int i = from; i < a.getNumSamples() - lat; ++i) {
            const double d = b.getSample(c, i + lat) - a.getSample(c, i);
            e += d * d;
            s += a.getSample(c, i) * a.getSample(c, i);
        }
    return 10 * std::log10(e / s + 1e-20);
}
// Largest sample difference between two buffers, both channels.
inline double difference(const Buf &a, const Buf &b) {
    double m = 0;
    for (int i = 0; i < a.getNumSamples(); ++i)
        for (int c = 0; c < std::min(a.getNumChannels(), b.getNumChannels()); ++c)
            m = std::max(m, (double)std::abs(a.getSample(c, i) - b.getSample(c, i)));
    return m;
}
// Largest jump between neighbouring samples on channel 0: clicks show up here.
inline double biggestStep(const Buf &b, int from = 1) {
    double m = 0;
    for (int i = std::max(1, from); i < b.getNumSamples(); ++i)
        m = std::max(m, (double)std::abs(b.getSample(0, i) - b.getSample(0, i - 1)));
    return m;
}

// Everything in out that is not a scaled copy of in, in dB (channel 0). For a sine in, this is distortion + noise.
inline double distortionDb(const Buf &in, const Buf &out, int from, int n) {
    double xy = 0, xx = 0, err = 0;
    for (int i = from; i < from + n; ++i) {
        xy += (double)in.getSample(0, i) * out.getSample(0, i);
        xx += std::pow(in.getSample(0, i), 2);
    }
    const double k = xy / xx;
    for (int i = from; i < from + n; ++i)
        err += std::pow(out.getSample(0, i) - k * in.getSample(0, i), 2);
    return 10 * std::log10(err / (k * k * xx) + 1e-20);
}

// How many samples later b is than a (channel 0), by cross-correlation, searching up to maxLag.
inline int delaySamples(const Buf &a, const Buf &b, int maxLag = 4800) {
    int best = 0;
    double top = -1;
    const int n = std::min(a.getNumSamples(), b.getNumSamples()) - maxLag;
    for (int lag = 0; lag <= maxLag; ++lag) {
        double s = 0;
        for (int i = 0; i < n; i += 2)
            s += (double)a.getSample(0, i) * b.getSample(0, i + lag);
        if (s > top) {
            top = s;
            best = lag;
        }
    }
    return best;
}

// Loudness by ITU-R BS.1770-4 / EBU R128, in LUFS. Channels 0 and 1 weigh 1, as for stereo.
struct Loudness {
    double integrated = -100, shortTermMax = -100, momentaryMax = -100;
};
inline Loudness loudness(const Buf &b, double rate) {
    struct Biquad {
        double b0, b1, b2, a1, a2, z1 = 0, z2 = 0;
        double run(double x) {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };
    auto shelf = [&] {
        const double K = std::tan(pi * 1681.974450955533 / rate), Q = 0.7071752369554196,
                     Vh = std::pow(10.0, 3.999843853973347 / 20), Vb = std::pow(Vh, 0.4996667741545416),
                     a0 = 1 + K / Q + K * K;
        return Biquad{(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0,
                      2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0};
    };
    auto high = [&] {
        const double K = std::tan(pi * 38.13547087602444 / rate), Q = 0.5003270373238773, a0 = 1 + K / Q + K * K;
        return Biquad{1, -2, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0};
    };
    const int chans = std::min(2, b.getNumChannels()), n = b.getNumSamples(), step = (int)std::round(rate * 0.1);
    std::vector<double> sq((size_t)n, 0.0); // K-weighted power, summed over channels
    for (int c = 0; c < chans; ++c) {
        auto s = shelf();
        auto h = high();
        for (int i = 0; i < n; ++i) {
            const double y = h.run(s.run(b.getSample(c, i)));
            sq[(size_t)i] += y * y;
        }
    }
    std::vector<double> cum((size_t)n + 1, 0.0);
    for (int i = 0; i < n; ++i)
        cum[(size_t)i + 1] = cum[(size_t)i] + sq[(size_t)i];
    auto lufs = [](double ms) { return ms > 0 ? -0.691 + 10 * std::log10(ms) : -100.0; };
    auto windows = [&](double sec) {
        std::vector<double> v;
        const int w = (int)std::round(rate * sec);
        for (int a = 0; a + w <= n; a += step)
            v.push_back((cum[(size_t)(a + w)] - cum[(size_t)a]) / w);
        return v;
    };
    Loudness L;
    const auto blocks = windows(0.4);
    for (double m : blocks)
        L.momentaryMax = std::max(L.momentaryMax, lufs(m));
    for (double m : windows(3.0))
        L.shortTermMax = std::max(L.shortTermMax, lufs(m));
    double sum = 0;
    int count = 0;
    for (double m : blocks)
        if (lufs(m) > -70) {
            sum += m;
            ++count;
        }
    if (count == 0)
        return L;
    const double gate = lufs(sum / count) - 10;
    sum = 0;
    count = 0;
    for (double m : blocks)
        if (lufs(m) > -70 && lufs(m) > gate) {
            sum += m;
            ++count;
        }
    if (count > 0)
        L.integrated = lufs(sum / count);
    return L;
}

// Average power spectrum of the mid channel (L+R)/2, in dB per bin, 0 dB = a full-scale sine. size must be a power of
// two.
inline std::vector<double> spectrum(const Buf &b, int size = 16384) {
    std::vector<double> acc((size_t)size / 2 + 1, 0.0), win((size_t)size);
    double ws = 0;
    for (int i = 0; i < size; ++i) {
        win[(size_t)i] = 0.5 - 0.5 * std::cos(tau * i / size);
        ws += win[(size_t)i];
    }
    std::vector<std::complex<double>> x((size_t)size);
    int frames = 0;
    for (int at = 0; at + size <= b.getNumSamples(); at += size / 2, ++frames) {
        for (int i = 0; i < size; ++i) {
            double m = b.getSample(0, at + i);
            if (b.getNumChannels() > 1)
                m = 0.5 * (m + b.getSample(1, at + i));
            x[(size_t)i] = m * win[(size_t)i];
        }
        for (int i = 1, j = 0; i < size; ++i) {
            int bit = size >> 1;
            for (; j & bit; bit >>= 1)
                j ^= bit;
            j ^= bit;
            if (i < j)
                std::swap(x[(size_t)i], x[(size_t)j]);
        }
        for (int len = 2; len <= size; len <<= 1) {
            const auto w = std::polar(1.0, -tau / len);
            for (int i = 0; i < size; i += len) {
                std::complex<double> u(1);
                for (int k = 0; k < len / 2; ++k, u *= w) {
                    const auto a = x[(size_t)(i + k)], c = x[(size_t)(i + k + len / 2)] * u;
                    x[(size_t)(i + k)] = a + c;
                    x[(size_t)(i + k + len / 2)] = a - c;
                }
            }
        }
        for (size_t k = 0; k < acc.size(); ++k)
            acc[k] += std::norm(x[k]);
    }
    for (auto &v : acc)
        v = 10 * std::log10(std::max(1e-30, v / std::max(1, frames)) * 4 / (ws * ws));
    return acc;
}

// Level of a band, lo to hi Hz, from a spectrum() result: the power sum, in dB.
inline double bandDb(const std::vector<double> &spec, double rate, double lo, double hi) {
    const double binHz = rate / ((double)(spec.size() - 1) * 2);
    double p = 0;
    for (size_t k = 1; k < spec.size(); ++k)
        if ((double)k * binHz >= lo && (double)k * binHz < hi)
            p += std::pow(10.0, spec[k] / 10);
    return 10 * std::log10(p / 1.5 + 1e-30); // Hann spreads a sine over 1.5 bins of power
}

// Stereo: correlation (+1 mono, 0 unrelated, -1 out of phase) and side level relative to mid, in dB.
inline std::pair<double, double> stereo(const Buf &b) {
    if (b.getNumChannels() < 2)
        return {1, -100};
    double lr = 0, ll = 0, rr = 0, m = 0, s = 0;
    for (int i = 0; i < b.getNumSamples(); ++i) {
        const double l = b.getSample(0, i), r = b.getSample(1, i);
        lr += l * r;
        ll += l * l;
        rr += r * r;
        m += (l + r) * (l + r);
        s += (l - r) * (l - r);
    }
    return {lr / std::sqrt(ll * rr + 1e-30), 10 * std::log10((s + 1e-30) / (m + 1e-30))};
}

// Percent of one core used to process audioSeconds of audio inside f.
inline double cpuPercent(double audioSeconds, const std::function<void()> &f) {
    const auto t = juce::Time::getMillisecondCounterHiRes();
    f();
    return (juce::Time::getMillisecondCounterHiRes() - t) / (audioSeconds * 1000) * 100;
}
// Milliseconds f takes.
inline double ms(const std::function<void()> &f) {
    const auto t = juce::Time::getMillisecondCounterHiRes();
    f();
    return juce::Time::getMillisecondCounterHiRes() - t;
}

// ============================================================ A host with no DAW
// A transport the plugin can read. Host::run moves it forward while playing.
struct Playhead : juce::AudioPlayHead {
    bool playing = true;
    double ppq = 0, bpm = 120;
    int num = 4, den = 4;
    double rate = 0; // set by Host::prepare: the position is then also given in samples, as if the tempo never changed
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo i;
        i.setIsPlaying(playing);
        i.setBpm(bpm);
        i.setPpqPosition(ppq);
        if (rate > 0)
            i.setTimeInSamples((juce::int64)std::llround(ppq * 60 / bpm * rate));
        i.setTimeSignature(TimeSignature{num, den});
        const double bar = num * 4.0 / den;
        i.setPpqPositionOfLastBarStart(bar * std::floor(ppq / bar + 1.0e-9));
        return i;
    }
};

// A parameter by its ID, or nullptr.
inline juce::RangedAudioParameter *param(juce::AudioProcessor &p, const juce::String &id) {
    for (auto *q : p.getParameters())
        if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q))
            if (r->getParameterID() == id)
                return r;
    return nullptr;
}
// Sets a parameter in its own units (dB, %, Hz, choice index), as a host would.
inline void set(juce::AudioProcessor &p, const juce::String &id, float v) {
    if (auto *q = param(p, id))
        q->setValueNotifyingHost(q->convertTo0to1(v));
    else
        check(false, "no parameter " + id);
}
// Main input and output both mono or stereo; optionally a sidechain bus.
inline bool layout(juce::AudioProcessor &p, const juce::AudioChannelSet &main,
                   const juce::AudioChannelSet &side = juce::AudioChannelSet::disabled()) {
    auto l = p.getBusesLayout();
    if (l.inputBuses.isEmpty() || l.outputBuses.isEmpty())
        return false;
    l.inputBuses.getReference(0) = main;
    l.outputBuses.getReference(0) = main;
    if (l.inputBuses.size() > 1)
        l.inputBuses.getReference(1) = side;
    return p.setBusesLayout(l);
}

// Owns a processor and plays audio through it in blocks, like a DAW. Host<MyProcessor> r; r.set ("mix", 50); r.run
// (buffer); Host<juce::AudioProcessor> r (std::unique_ptr<juce::AudioProcessor> (createPluginFilter()), rate) works for
// any plugin.
template <class P> struct Host {
    std::unique_ptr<P> owner;
    P &p;
    Playhead head;
    juce::MidiBuffer midi;
    double rate;
    int maxBlock;
    // start = false: change the layout or anything else first, then call prepare().
    explicit Host(double r = 48000, int maxBlockSize = 4096, bool start = true)
        : Host(std::make_unique<P>(), r, maxBlockSize, start) {}
    Host(std::unique_ptr<P> made, double r, int maxBlockSize = 4096, bool start = true)
        : owner(std::move(made)), p(*owner), rate(r), maxBlock(maxBlockSize) {
        if (start)
            prepare();
    }
    void prepare() {
        head.rate = rate;
        p.setPlayHead(&head);
        p.setRateAndBufferSizeDetails(rate, maxBlock);
        p.prepareToPlay(rate, maxBlock);
    }
    void set(const juce::String &id, float v) { kit::set(p, id, v); }

    // Processes n samples of b in place starting at from, in blocks of the given size.
    void run(Buf &b, int from, int n, int block) {
        for (int i = from; i < from + n;) {
            const int k = std::min(block, from + n - i);
            Buf piece(b.getArrayOfWritePointers(), b.getNumChannels(), i, k);
            p.processBlock(piece, midi);
            if (head.playing)
                head.ppq += k * head.bpm / 60 / p.getSampleRate();
            i += k;
        }
    }
    void run(Buf &b, int block = 512) { run(b, 0, b.getNumSamples(), block); }
    // A processed copy. block <= 0 uses random sizes from 1 to 512, the same sequence every call.
    Buf process(const Buf &in, int block = 512) {
        Buf out(in);
        juce::Random rnd(3);
        for (int i = 0; i < in.getNumSamples();) {
            const int n = std::min(in.getNumSamples() - i, block > 0 ? block : 1 + rnd.nextInt(512));
            run(out, i, n, n);
            i += n;
        }
        return out;
    }
};

// ============================================================ Windows and pictures
// Lets timers and async updates run, as they would in a DAW.
#if JUCE_MAC
// (CoreFoundation is declared by hand: its headers define a global Point that clashes with plugin code.)
namespace detail {
extern "C++" int32_t cfRunLoop(const void *mode, double seconds,
                               unsigned char returnAfterSource) __asm__("_CFRunLoopRunInMode");
extern "C++" const void *const cfDefaultMode __asm__("_kCFRunLoopDefaultMode");
} // namespace detail
inline void pump(double sec) { detail::cfRunLoop(detail::cfDefaultMode, sec, false); }
#else
} // namespace kit
// JUCE has this on every other system, but only declares it in its own source files.
namespace juce::detail {
bool dispatchNextMessageOnSystemQueue(bool returnIfNoPendingMessages);
}
namespace kit {
inline void pump(double sec) {
    const auto end = juce::Time::getMillisecondCounterHiRes() + sec * 1000;
    while (juce::Time::getMillisecondCounterHiRes() < end)
        if (!juce::detail::dispatchNextMessageOnSystemQueue(true))
            juce::Thread::sleep(1);
}
#endif
inline juce::Image snapshot(juce::Component &c, float scale = 2) {
    return c.createComponentSnapshot(c.getLocalBounds(), true, scale);
}
// How often a window asks to be redrawn while its timers run for sec seconds. It should be 0 when nothing is happening.
inline int repaints(juce::Component &c, double sec) {
    struct Counter : juce::CachedComponentImage {
        int &n;
        explicit Counter(int &count) : n(count) {}
        void paint(juce::Graphics &) override {}
        bool invalidateAll() override { return ++n; }
        bool invalidate(const juce::Rectangle<int> &) override { return ++n; }
        void releaseResources() override {}
    };
    int n = 0;
    c.setVisible(true); // a hidden one never asks
    c.setCachedComponentImage(new Counter(n));
    n = 0; // attaching the counter asks once
    pump(sec);
    c.setCachedComponentImage(nullptr);
    return n;
}
inline juce::File savePng(const juce::Image &im, const juce::File &f) {
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    juce::FileOutputStream o(f);
    juce::PNGImageFormat().writeImageToStream(im, o);
    return f;
}
// How many pixels in area pass test (juce::Colour -> bool).
template <typename F> int countPixels(const juce::Image &i, juce::Rectangle<int> area, F test) {
    int n = 0;
    area = area.getIntersection(i.getBounds());
    for (int y = area.getY(); y < area.getBottom(); ++y)
        for (int x = area.getX(); x < area.getRight(); ++x)
            n += test(i.getPixelAt(x, y)) ? 1 : 0;
    return n;
}
// True if every pixel in area passes test.
template <typename F> bool allPixels(const juce::Image &i, juce::Rectangle<int> area, F test) {
    area = area.getIntersection(i.getBounds());
    return countPixels(i, area, test) == area.getWidth() * area.getHeight();
}

// Colour tests that follow the theme. like (col::ion): close to that colour. onlyAccent (col::ion): black, white, grey,
// that accent, or a mix of them.
inline auto like(juce::Colour k, int slack = 75) {
    return [=](juce::Colour c) {
        return std::abs(c.getRed() - k.getRed()) < slack && std::abs(c.getGreen() - k.getGreen()) < slack &&
               std::abs(c.getBlue() - k.getBlue()) < slack;
    };
}
inline auto onlyAccent(juce::Colour k, float slack = 26) { // slack: the theme's greys are a little blue
    return [=](juce::Colour c) {
        for (float t = 0; t <= 1.001f; t += 0.02f) { // take out some of the accent: is what is left grey?
            const float r = c.getRed() - t * k.getRed(), g = c.getGreen() - t * k.getGreen(),
                        b = c.getBlue() - t * k.getBlue();
            const float least = std::min({r, g, b}), most = std::max({r, g, b});
            if (least > -slack / 2 && most - least < slack)
                return true;
        }
        return false;
    };
}

// The first component of type T anywhere inside c, or nullptr. For reaching a plugin's private controls in a test.
template <class T> T *find(juce::Component &c) {
    for (auto *k : c.getChildren()) {
        if (auto *t = dynamic_cast<T *>(k))
            return t;
        if (auto *t = find<T>(*k))
            return t;
    }
    return nullptr;
}

// A mouse event at pos on c, as if the button went down at down.
inline juce::MouseEvent mouse(juce::Component &c, juce::Point<float> pos, juce::Point<float> down, int clicks = 1,
                              bool dragged = false, int mods = juce::ModifierKeys::leftButtonModifier) {
    const auto t = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(),
            pos,
            juce::ModifierKeys(mods),
            0.f,
            0.f,
            0.f,
            0.f,
            0.f,
            &c,
            &c,
            t,
            down,
            t,
            clicks,
            dragged};
}
inline void click(juce::Component &c, juce::Point<float> a, int n = 1) {
    c.mouseDown(mouse(c, a, a, n));
    c.mouseUp(mouse(c, a, a, n));
}
inline void drag(juce::Component &c, juce::Point<float> a, juce::Point<float> b, int steps = 5) {
    c.mouseDown(mouse(c, a, a));
    for (int i = 1; i <= steps; ++i)
        c.mouseDrag(mouse(c, a + (b - a) * ((float)i / (float)steps), a, 1, true));
    c.mouseUp(mouse(c, b, a, 1, true));
}
inline void hover(juce::Component &c, juce::Point<float> a) { c.mouseMove(mouse(c, a, a, 0, false, 0)); }

// ============================================================ Files
// Reads WAV, AIFF or FLAC. Empty buffer if it cannot.
inline Buf readAudio(const juce::File &f, double &rate) {
    juce::AudioFormatManager m;
    m.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r(m.createReaderFor(f));
    if (r == nullptr)
        return {};
    Buf b((int)r->numChannels, (int)r->lengthInSamples);
    r->read(&b, 0, (int)r->lengthInSamples, 0, true, true);
    rate = r->sampleRate;
    return b;
}
// 24-bit WAV by default; bits = 32 writes floating point, which keeps anything over 0 dBFS.
inline bool writeWav(const Buf &b, double rate, const juce::File &f, int bits = 24) {
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream>(f);
    using O = juce::AudioFormatWriterOptions;
    auto opt = O().withSampleRate(rate)
                   .withNumChannels(b.getNumChannels())
                   .withBitsPerSample(bits)
                   .withSampleFormat(bits == 32 ? O::SampleFormat::floatingPoint : O::SampleFormat::integral);
    auto w = juce::WavAudioFormat().createWriterFor(os, opt);
    return w != nullptr && w->writeFromAudioSampleBuffer(b, 0, b.getNumSamples());
}
} // namespace kit
