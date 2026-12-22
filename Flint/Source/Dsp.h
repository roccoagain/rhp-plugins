#pragma once
#include <algorithm>
#include <cmath>

// The transient shaper itself, free of JUCE. STUDY.md explains where the numbers come from.
namespace flint {
enum Emphasis { Off, Low, Mid, High };

constexpr double attackTime = 0.110, sustainTime = 0.150, holdTime = 0.018, releaseTime = 0.040,
                 externalSmooth = 0.0015;
constexpr float attackRange = 16.0f, sustainRange = 40.0f, maxGain = 24.0f;
constexpr float gateClosed = 3.162e-5f, gateOpen = 3.162e-4f; // -90 and -70 dBFS

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    void set(bool highpass, double hz, double q, double rate) {
        const double w = 2.0 * 3.14159265358979323846 * std::min(hz, rate * 0.45) / rate, c = std::cos(w),
                     al = std::sin(w) / (2.0 * q), n = 1.0 / (1.0 + al);
        const double k = highpass ? 1.0 + c : 1.0 - c;
        b0 = b2 = (float)(k * 0.5 * n);
        b1 = (float)((highpass ? -k : k) * n);
        a1 = (float)(-2.0 * c * n);
        a2 = (float)((1.0 - al) * n);
    }
    float operator()(float x) {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// Limits what the detector hears to one band, 24 dB/octave: the shaper ignores level, so even faint leakage
// from other bands would trigger it. The audio path never goes through this.
struct BandFilter {
    Biquad lowpass[2], highpass[2];
    int type = Off;
    double rate = 48000;
    void prepare(double r) {
        rate = r;
        set(type);
    }
    void reset() {
        for (int i = 0; i < 2; ++i) {
            lowpass[i].reset();
            highpass[i].reset();
        }
    }
    void set(int t) {
        type = t;
        reset();
        const double q[]{0.541196, 1.306563}; // 4th-order Butterworth
        for (int i = 0; i < 2; ++i) {
            lowpass[i].set(false, t == Low ? 150.0 : 2500.0, q[i], rate);
            highpass[i].set(true, t == High ? 4000.0 : 200.0, q[i], rate);
        }
    }
    float operator()(float x) {
        if (type == Low || type == Mid)
            x = lowpass[1](lowpass[0](x));
        if (type == Mid || type == High)
            x = highpass[1](highpass[0](x));
        return x;
    }
};

struct Shaper {
    struct Gain {
        float attack, sustain, total;
    }; // dB

    void prepare(double rate) {
        auto k = [rate](double t) { return (float)(1.0 - std::exp(-1.0 / (t * rate))); };
        kAttack = k(attackTime);
        kSustain = k(sustainTime);
        kRelease = 1.0f - k(releaseTime);
        kSmooth = k(externalSmooth);
        holdSamples = (int)(holdTime * rate);
        reset();
    }
    void reset() {
        env = slowA = slowS = smoothed = 0;
        hold = 0;
    }

    // level: linked absolute peak of the detector signal. attack, sustain: -1 to 1.
    Gain next(float level, float attack, float sustain, bool external) {
        if (level >= env) {
            env = level;
            hold = holdSamples;
        } else if (hold > 0)
            --hold;
        else
            env = std::max(level, env * kRelease);
        if (env < 1.0e-9f)
            env = 0;

        slowA = std::min(env, slowA + (env - slowA) * kAttack);
        slowS = std::min(env, slowS + (env - slowS) * kSustain);

        Gain g{0, 0, 0};
        if (env > gateClosed) {
            const float gate = std::min(1.0f, (env - gateClosed) / (gateOpen - gateClosed)), inv = 1.0f / env;
            g.attack = gate * attack * attackRange * (1.0f - slowA * inv);
            g.sustain = gate * std::clamp(sustain * sustainRange * slowS * inv, -maxGain, maxGain);
        }
        const float sum = g.attack + g.sustain;
        smoothed = external ? smoothed + (sum - smoothed) * kSmooth : sum;
        if (std::abs(smoothed) < 1.0e-6f)
            smoothed = 0;
        g.total = smoothed;
        return g;
    }

private:
    float kAttack = 0, kSustain = 0, kRelease = 0, kSmooth = 1, env = 0, slowA = 0, slowS = 0, smoothed = 0;
    int hold = 0, holdSamples = 0;
};
} // namespace flint
