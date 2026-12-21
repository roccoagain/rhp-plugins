#pragma once
#include <array>
#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

// Every parameter lives in one flat table. The engine, presets and Master Assistant
// all work on plain float arrays indexed by the constants below.
namespace P {
enum Module {
    EQ,
    DynEQ,
    Stabilizer,
    LowEnd,
    Impact,
    Dynamics,
    OTT,
    Rumble,
    Saturator,
    Imager,
    Clipper,
    Maximizer,
    NumModules
};
inline const char *const moduleNames[]{"Equalizer", "Dynamic EQ", "Stabilizer", "Low End", "Impact",  "Dynamics",
                                       "OTT",       "Rumble",     "Saturator",  "Imager",  "Clipper", "Maximizer"};
// Number used in each module's parameter IDs and in saved module orders. Never renumber these: saved sessions depend on
// them.
inline constexpr int moduleId[]{0, 1, 2, 3, 4, 5, 11, 6, 7, 8, 9, 10};
enum EqType {
    Bell,
    LowShelf,
    HighShelf,
    LowCut,
    HighCut,
    GentleCut
}; // append only. LowCut and HighCut fall 24 dB/oct, GentleCut is a 12 dB/oct low cut that delays the bass less

constexpr int eqBands = 8, deqBands = 4;
enum { gIn, gOut, gMatch, gBypass, gDither, mOn, mDelta = mOn + NumModules, eq0 = mDelta + NumModules };
enum { eqOn, eqType, eqFreq, eqGain, eqQ, eqChan, eqStride };
constexpr int deq0 = eq0 + eqBands * eqStride;
enum { dqOn, dqType, dqFreq, dqQ, dqThr, dqRange, dqAtt, dqRel, dqStride };
constexpr int st0 = deq0 + deqBands * dqStride;
enum {
    stAmount = st0,
    stSpeed,
    stRange,
    stTarget,
    leFreq,
    leBalance,
    lePunch,
    leSustain,
    lePeak,
    imAmt,
    imSpeed = imAmt + 4,
    dyX,
    dyRms = dyX + 3,
    dyMix,
    dy0
};
enum { dyThr, dyRatio, dyAtt, dyRel, dyGain, dyStride };
constexpr int exX = dy0 + 4 * dyStride;
enum {
    exMode = exX + 3,
    exMix,
    exDrive,
    exAmt,
    igX = exAmt + 4,
    igWidth = igX + 3,
    igStereoize = igWidth + 4,
    igAll,
    otMix,
    otTime,
    otUp,
    otDown,
    rbSource,
    rbAmount,
    rbBelow,
    rbTop,
    rbThr,
    rbGrit,
    rbRel, // rbBelow and rbTop stay adjacent: the display drags them as dividers
    cpThr,
    cpSoft,
    cpMix,
    mxThr,
    mxCeil,
    mxChar,
    mxTrans,
    mxMode,
    mxTP,
    mxIndep,
    Count
};

struct Def {
    juce::String id, name, suffix;
    float lo = 0, hi = 1, def = 0, mid = 0; // mid != 0 : skew centre
    juce::StringArray choices;              // non-empty : choice
    bool toggle = false;
};

inline const juce::StringArray genres{"Hyperpop", "Dubstep", "Electronic Indie", "Electronic",
                                      "Pop",      "Hip-Hop", "Balanced"}; // append only: saved sessions store the index

inline const std::vector<Def> &defs() {
    static const std::vector<Def> table = [] {
        std::vector<Def> d;
        auto num = [&](juce::String id, juce::String name, float lo, float hi, float def, juce::String sfx = {},
                       float mid = 0) { d.push_back({id, name, sfx, lo, hi, def, mid, {}, false}); };
        auto tog = [&](juce::String id, juce::String name, bool def) {
            d.push_back({id, name, {}, 0, 1, def ? 1.f : 0.f, 0, {}, true});
        };
        auto cho = [&](juce::String id, juce::String name, juce::StringArray c, int def) {
            d.push_back({id, name, {}, 0, (float)c.size() - 1, (float)def, 0, c, false});
        };

        num("in", "Input Gain", -24, 24, 0, " dB");
        num("out", "Output Gain", -24, 24, 0, " dB");
        tog("match", "Gain Match", false);
        tog("bypass", "Bypass", false);
        cho("dither", "Dither", {"Off", "24-bit", "16-bit"}, 0);
        for (int m = 0; m < NumModules; ++m)
            tog("on" + juce::String(moduleId[m]), juce::String(moduleNames[m]) + " On", m == EQ);
        for (int m = 0; m < NumModules; ++m)
            tog("delta" + juce::String(moduleId[m]), juce::String(moduleNames[m]) + " Delta", false);

        const float ef[]{25, 90, 200, 450, 1100, 2800, 6000, 12000};
        for (int b = 0; b < eqBands; ++b) {
            auto i = "eq" + juce::String(b);
            auto n = "EQ " + juce::String(b + 1) + " ";
            tog(i + "on", n + "On", b != 0);
            cho(i + "type", n + "Type", {"Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Soft Cut"},
                b == 0   ? LowCut
                : b == 1 ? LowShelf
                : b == 7 ? HighShelf
                         : Bell);
            num(i + "freq", n + "Freq", 20, 20000, ef[b], " Hz", 640);
            num(i + "gain", n + "Gain", -15, 15, 0, " dB");
            num(i + "q", n + "Q", 0.2f, 12, b == 0 || b == 1 || b == 7 ? 0.71f : 1.f, {}, 1.2f);
            cho(i + "chan", n + "Channel", {"Stereo", "Mid", "Side"}, 0);
        }
        const float df[]{120, 500, 3200, 8000};
        for (int b = 0; b < deqBands; ++b) {
            auto i = "deq" + juce::String(b);
            auto n = "DynEQ " + juce::String(b + 1) + " ";
            tog(i + "on", n + "On", true);
            cho(i + "type", n + "Type", {"Bell", "Low Shelf", "High Shelf"}, 0);
            num(i + "freq", n + "Freq", 20, 20000, df[b], " Hz", 640);
            num(i + "q", n + "Q", 0.2f, 12, 1.4f, {}, 1.2f);
            num(i + "thr", n + "Threshold", -60, 0, -24, " dB");
            num(i + "range", n + "Range", -15, 15, 0, " dB");
            num(i + "att", n + "Attack", 0.5f, 200, 15, " ms", 20);
            num(i + "rel", n + "Release", 10, 1000, 150, " ms", 150);
        }
        num("stamt", "Stabilizer Amount", 0, 100, 35, " %");
        num("stspd", "Stabilizer Speed", 0.2f, 10, 3, " s", 2);
        num("strng", "Stabilizer Range", 1, 12, 5, " dB");
        cho("sttgt", "Stabilizer Target", genres, 0);

        num("lefreq", "Low End Crossover", 50, 300, 120, " Hz");
        num("lebal", "Low End Balance", -6, 6, 0, " dB");
        num("lepunch", "Low End Punch", -100, 100, 0, " %");
        num("lesus", "Low End Sustain", -100, 100, 0, " %");
        num("lepeak", "Low End Peak Control", 0, 100, 0, " %");

        const char *const bn[]{"Low", "Low-Mid", "High-Mid", "High"};
        for (int b = 0; b < 4; ++b)
            num("im" + juce::String(b), "Impact " + juce::String(bn[b]), -100, 100, 0, " %");
        num("imspd", "Impact Envelope", 0.3f, 3, 1, " x", 1);

        const float xf[]{120, 900, 5000};
        auto cross = [&](juce::String id, juce::String name) {
            for (int x = 0; x < 3; ++x)
                num(id + juce::String(x), name + " Crossover " + juce::String(x + 1), 30, 16000, xf[x], " Hz", 800);
        };

        cross("dyx", "Dynamics");
        cho("dyrms", "Dynamics Detector", {"Peak", "RMS"}, 1);
        num("dymix", "Dynamics Mix", 0, 100, 100, " %");
        for (int b = 0; b < 4; ++b) {
            auto i = "dy" + juce::String(b);
            auto n = "Dynamics " + juce::String(bn[b]) + " ";
            num(i + "thr", n + "Threshold", -60, 0, -18, " dB");
            num(i + "ratio", n + "Ratio", 1, 20, 2, ":1", 3);
            const float a[]{40, 25, 12, 6}, r[]{220, 160, 120, 80};
            num(i + "att", n + "Attack", 0.1f, 200, a[b], " ms", 20);
            num(i + "rel", n + "Release", 10, 1000, r[b], " ms", 150);
            num(i + "gain", n + "Gain", -12, 12, 0, " dB");
        }
        cross("exx", "Saturator");
        cho("exmode", "Saturator Mode", {"Tape", "Tube", "Warm", "Retro"}, 0);
        num("exmix", "Saturator Mix", 0, 100, 100, " %");
        num("exdrive", "Saturator Drive", 0, 100, 0, " %");
        for (int b = 0; b < 4; ++b)
            num("exa" + juce::String(b), "Saturator " + juce::String(bn[b]), 0, 100, 0, " %");

        cross("igx", "Imager");
        for (int b = 0; b < 4; ++b)
            num("igw" + juce::String(b), "Width " + juce::String(bn[b]), -100, 100, 0, " %");
        num("igst", "Stereoize", 0, 100, 0, " %");
        num("igall", "Width", -100, 100, 0, " %");

        num("otmix", "OTT Mix", 0, 100, 30, " %");
        num("ottime", "OTT Time", 10, 400, 100, " %", 100);
        num("otup", "OTT Upward", 0, 100, 100, " %");
        num("otdown", "OTT Downward", 0, 100, 100, " %");

        cho("rbsrc", "Rumble Source", {"This track", "Sidechain"}, 0);
        num("rbamt", "Rumble Amount", 0, 100, 50, " %");
        num("rbbelow", "Rumble Bass Below", 50, 250, 110, " Hz");
        num("rbtop", "Rumble Shake Up To", 1000, 20000, 9000, " Hz", 5000);
        num("rbthr", "Rumble Trigger", -60, 0, -26, " dB");
        num("rbgrit", "Rumble Grit", 0, 100, 0, " %");
        num("rbrel", "Rumble Release", 40, 600, 120, " ms", 150);

        num("cpthr", "Clipper Threshold", -18, 0, 0, " dB");
        num("cpsoft", "Clipper Softness", 0, 100, 20, " %");
        num("cpmix", "Clipper Mix", 0, 100, 100, " %");

        num("mxthr", "Maximizer Threshold", -24, 0, 0, " dB");
        num("mxceil", "Maximizer Ceiling", -12, 0, -1, " dB");
        num("mxchar", "Maximizer Character", 0, 10, 4);
        num("mxtrans", "Transient Emphasis", 0, 100, 0, " %");
        cho("mxmode", "Maximizer Mode", {"Wideband", "4-Band"}, 0);
        tog("mxtp", "True Peak", true);
        num("mxind", "Stereo Independence", 0, 100, 0, " %");
        jassert((int)d.size() == Count);
        return d;
    }();
    return table;
}

using Values = std::array<float, Count>;
inline Values defaults() {
    Values v;
    for (int i = 0; i < Count; ++i)
        v[(size_t)i] = defs()[(size_t)i].def;
    return v;
}

// Tonal targets: level of constant-Q bands in dB (pink noise = flat), at eight anchor frequencies.
// These are our own hand-drawn approximations, not measured from any commercial product.
inline float targetDb(int genre, double f) {
    static const double af[]{40, 80, 160, 400, 1000, 3000, 8000, 16000};
    static const float t[][8]{{4, 6, 1, -4, -4, -4, -6, -10},   // Hyperpop
                              {5, 7, 2, -4, -5, -5, -8, -13},   // Dubstep
                              {1, 4, 2, -2, -4, -7, -10, -15},  // Electronic Indie
                              {4, 6, 1, -4, -5, -7, -9, -14},   // Electronic
                              {1, 4, 1, -2, -3, -6, -9, -14},   // Pop
                              {5, 6, 2, -3, -5, -7, -11, -16},  // Hip-Hop
                              {0, 3, 1, -2, -4, -7, -11, -17}}; // Balanced
    static_assert(std::size(t) == 7);
    jassert(genres.size() == (int)std::size(t));
    const auto *g = t[juce::jlimit(0, (int)std::size(t) - 1, genre)];
    if (f <= af[0])
        return g[0];
    for (int i = 1; i < 8; ++i)
        if (f <= af[i])
            return g[i - 1] + (g[i] - g[i - 1]) * (float)(std::log(f / af[i - 1]) / std::log(af[i] / af[i - 1]));
    return g[7];
}
} // namespace P
