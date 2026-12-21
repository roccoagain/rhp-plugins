#include "FactoryPresets.h"
using namespace P;

namespace
{
// Starts from the defaults. v[] is any setting; the helpers below cover what several presets need.
struct Builder
{
    Values v = defaults();
    void on (std::initializer_list<int> modules)
    {
        for (int m : modules)
            v[(size_t) (mOn + m)] = 1;
    }
    float& q (int band, int field) { return v[(size_t) (eq0 + band * eqStride + field)]; }
    void four (int first, float a, float b, float c, float d) // one value for each of the four bands
    {
        v[(size_t) first] = a;
        v[(size_t) first + 1] = b;
        v[(size_t) first + 2] = c;
        v[(size_t) first + 3] = d;
    }
    void harsh (float freq, float range) // dynamic cut on harshness
    {
        auto* h = &v[(size_t) (deq0 + 2 * dqStride)];
        h[dqFreq] = freq;
        h[dqQ] = 1.4f;
        h[dqThr] = -24;
        h[dqRange] = range;
    }
    void rumbleCut (float freq)
    {
        q (0, eqOn) = 1;
        q (0, eqFreq) = freq;
        q (0, eqQ) = 0.71f;
    }
    void base (float push) // clear the sub-rumble first so clipping and limiting stay clean
    {
        rumbleCut (20);
        q (0, eqType) = GentleCut;
        v[mOn + Maximizer] = 1;
        v[mxThr] = push;
        v[mxChar] = 2.5f;
    }
};

void everything (Builder& p)
{
    // From published interviews: Luca Pretolesi keeps everything below 250-300 Hz mono, clears out 30 Hz and below so clipping stays clean,
    // and clips for loudness up to just before it crunches; Skrillex widens above about 7 kHz and otherwise describes a maximizer, a little EQ and harmonic excitement.
    for (int m = 0; m < NumModules; ++m)
        p.v[(size_t) (mOn + m)] = 1;
    p.base (-10);
    p.v[mxMode] = 1;
    p.v[mxTrans] = 30;
    p.q (3, eqFreq) = 400;
    p.q (3, eqGain) = -1;
    p.q (3, eqQ) = 0.8f;
    p.harsh (3200, -2.5f);
    p.v[stTarget] = 0;
    p.v[stAmount] = 30;
    p.v[lePunch] = 25;
    p.v[lePeak] = 40;
    p.four (imAmt, 15, 25, 20, 10);
    for (int b = 0; b < 4; ++b)
    {
        auto* d = &p.v[(size_t) (dy0 + b * dyStride)];
        d[dyThr] = -24;
        d[dyRatio] = 3;
        d[dyGain] = 3;
    }
    p.v[dyMix] = 30;
    p.v[otMix] = 30;
    p.v[rbRel] = 40;
    p.v[rbThr] = -18;
    p.v[rbAmount] = 45;
    p.v[rbGrit] = 15; // the shake stops with the bass
    p.v[exMode] = 3;
    p.v[exDrive] = 15;
    p.four (exAmt, 5, 12, 20, 28);
    p.v[igX] = 250;
    p.v[igX + 1] = 2000;
    p.v[igX + 2] = 7000;
    p.four (igWidth, -100, 0, 8, 20);
    p.v[igAll] = 20;
    p.v[cpThr] = -6;
    p.v[cpSoft] = 20;
}
void ringModRumble (Builder& p)
{
    p.base (-10);
    p.on ({ Rumble, LowEnd });
    p.v[rbAmount] = 80;
    p.v[rbGrit] = 35;
    p.v[rbBelow] = 100;
    p.v[rbRel] = 40;
    p.v[rbThr] = -22;
    p.v[lePeak] = 40;
}
void hardClip (Builder& p)
{
    p.base (-9);
    p.on ({ Clipper });
    p.v[cpThr] = -9;
    p.v[cpSoft] = 0;
}
void ottSmash (Builder& p)
{
    p.base (-10);
    p.on ({ OTT, Clipper });
    p.v[otMix] = 70;
    p.v[cpThr] = -8;
    p.v[cpSoft] = 20;
}
void distortion (Builder& p)
{
    p.base (-12);
    p.on ({ Saturator, Clipper });
    p.v[exMode] = 3;
    p.v[exDrive] = 65;
    p.four (exAmt, 20, 50, 55, 35);
    p.v[cpThr] = -11;
    p.v[cpSoft] = 0;
}
void punch (Builder& p)
{
    p.base (-7);
    p.on ({ LowEnd, Impact, Clipper });
    p.v[lePunch] = 40;
    p.v[lePeak] = 40;
    p.four (imAmt, 30, 40, 35, 20);
    p.v[cpThr] = -6;
    p.v[cpSoft] = 20;
    p.v[mxMode] = 1;
    p.v[mxTrans] = 40;
}
void warmTape (Builder& p)
{
    p.on ({ Dynamics, Saturator, Maximizer });
    p.v[exMode] = 0;
    p.v[exDrive] = 20;
    p.four (exAmt, 35, 40, 30, 20);
    p.q (1, eqGain) = 1.5f;
    p.q (7, eqGain) = -1.5f;
    p.v[mxThr] = -4;
    p.v[mxChar] = 6;
}
void wideAiry (Builder& p)
{
    p.on ({ Imager, Saturator, Maximizer });
    p.four (igWidth, -80, 10, 30, 45);
    p.four (exAmt, 0, 0, 20, 40);
    p.q (7, eqGain) = 2;
    p.v[mxThr] = -3;
}
void clean (Builder& p)
{
    p.base (-4);
    p.v[mxChar] = 5;
    p.on ({ Dynamics });
    for (int b = 0; b < 4; ++b)
        p.v[(size_t) (dy0 + b * dyStride + dyRatio)] = 1.5f;
}
void startFlat (Builder&) {}
// The same settings as Lacquer's Hyperpop preset.
void lacquerHyperpop (Builder& p)
{
    p.on ({ DynEQ, Stabilizer, LowEnd, Impact, Dynamics, Saturator, Imager, Maximizer });
    p.rumbleCut (25);
    p.q (2, eqFreq) = 300;
    p.q (2, eqGain) = -1;
    p.q (2, eqQ) = 0.8f;
    p.harsh (3200, -2.5f);
    p.v[stTarget] = (float) genres.indexOf ("Hyperpop");
    p.v[stAmount] = 35;
    p.v[lePunch] = 25;
    p.v[lePeak] = 40;
    p.four (imAmt, 15, 25, 20, 10);
    p.v[exMode] = 3;
    p.four (exAmt, 10, 15, 25, 30);
    p.four (igWidth, -80, 10, 30, 45);
    p.v[mxThr] = -10;
    p.v[mxMode] = 1;
    p.v[mxTrans] = 30;
    p.v[mxChar] = 2.5f;
}

// Each preset is one technique. The first runs the whole chain, the next nine lean on a single idea, the last is the sound Max Q grew out of.
struct Entry
{
    const char *name, *note;
    void (*build) (Builder&);
};
const Entry table[] {
    { "Everything", "the whole chain, a bit of each", everything },
    { "Ring Mod Rumble", "bass shakes the whole track", ringModRumble },
    { "Hard Clip", "only a hard clipper into the limiter", hardClip },
    { "OTT Smash", "dense, bright and in your face", ottSmash },
    { "Distortion", "heavy drive and grit", distortion },
    { "Punch", "sharper drums, tighter low end", punch },
    { "Warm Tape", "soft, thick and rounded", warmTape },
    { "Wide & Airy", "open top end, solid centre", wideAiry },
    { "Clean", "light touch, close to your mix", clean },
    { "Start Flat", "nothing on, build your own", startFlat },
    { "Lacquer Hyperpop", "your original Lacquer sound", lacquerHyperpop },
};
}

namespace presets
{
juce::StringArray names()
{
    juce::StringArray a;
    for (auto& e : table)
        a.add (e.name);
    return a;
}
juce::String note (int n) { return table[n].note; }
Values values (int n)
{
    Builder b;
    table[n].build (b);
    return b.v;
}
}
