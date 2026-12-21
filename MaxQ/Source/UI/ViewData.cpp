#include "ViewData.h"

static constexpr int N = ViewData::window, R = dsp::Telemetry::ring;

ViewData::ViewData()
{
    in.fill (-100);
    out.fill (-100);
    scope.resize (700);
    for (size_t i = 0; i < win.size(); ++i)
        win[i] = 0.5f - 0.5f * std::cos ((float) i * juce::MathConstants<float>::twoPi / N);
}
void ViewData::update (dsp::Telemetry& t, double rate, bool bassRing)
{
    const int pos = t.pos.load (std::memory_order_acquire);
    readSpectrum (t, pos, rate);
    readModules (t);
    readLevels (t, pos);
    if (bassRing)
        readBassRing (t, pos);
}
// Spectrum before and after, the stereo picture and the correlation, from the newest window of sound.
void ViewData::readSpectrum (const dsp::Telemetry& t, int pos, double rate)
{
    float lr = 0, ll = 1e-9f, rr = 1e-9f;
    std::fill (fa.begin(), fa.end(), 0.f);
    std::fill (fb.begin(), fb.end(), 0.f);
    for (int i = 0; i < N; ++i)
    {
        const auto q = (size_t) ((pos - N + i + R) % R);
        const float l = t.l[q], r = t.r[q];
        fa[(size_t) i] = t.in[q] * win[(size_t) i];
        fb[(size_t) i] = 0.5f * (l + r) * win[(size_t) i];
        lr += l * r;
        ll += l * l;
        rr += r * r;
        if (i >= N - 1400 && i % 2 == 0)
            scope[(size_t) (i - (N - 1400)) / 2] = { l, r };
    }
    fft.performFrequencyOnlyForwardTransform (fa.data(), true);
    fft.performFrequencyOnlyForwardTransform (fb.data(), true);
    corr += ((ll + rr < 1e-6f ? 1.f : lr / std::sqrt (ll * rr)) - corr) * 0.25f;
    const float bw = (float) rate / N;
    for (int i = 0; i < bins; ++i)
    {
        const float f = 20 * std::pow (1000.f, i / (bins - 1.f)), f2 = f * 1.032f;
        const float tilt = 4.5f * std::log2 (f / 1000);
        const float a = f / bw, b = std::max (a, f2 / bw);
        auto get = [&] (std::vector<float>& m)
        {
            float v = 0;
            const int i0 = (int) a;
            if (b - a < 1.5f)
            {
                const float u = a - i0;
                v = m[(size_t) std::min (i0, N / 2 - 1)] * (1 - u) + m[(size_t) std::min (i0 + 1, N / 2)] * u;
            }
            else
                for (int k = i0; k <= std::min ((int) b, N / 2); ++k)
                    v = std::max (v, m[(size_t) k]);
            return (float) dsp::linToDb (v * 4 / N) + tilt;
        };
        auto sm = [] (float& o, float v) { o += (v - o) * (v > o ? 0.5f : 0.14f); };
        sm (in[(size_t) i], get (fa));
        sm (out[(size_t) i], get (fb));
    }
}
void ViewData::readModules (dsp::Telemetry& t)
{
    auto fall = [] (float& o, float v) { o = std::abs (v) > std::abs (o) ? v : o + (v - o) * 0.25f; };
    for (size_t i = 0; i < 4; ++i)
    {
        deq[i] = t.deq[i];
        lim[i] = t.lim[i];
        fall (impact[i], t.impact[i].exchange (0));
        fall (dyn[i], t.dyn[i].exchange (0));
    }
    for (size_t i = 0; i < 16; ++i)
        stab[i] = t.stab[i];
    const float rb = t.rumble.exchange (0);
    rumble += (rb - rumble) * (rb > rumble ? 0.8f : 0.25f);
    for (size_t i = 0; i < 3; ++i)
        ott[i] += (t.ott[i] - ott[i]) * 0.5f;
}
// Adds one step to every history.
void ViewData::readLevels (dsp::Telemetry& t, int pos)
{
    float pk[2];
    for (size_t k = 0; k < 2; ++k)
    {
        pk[k] = t.outPk[k].exchange (0);
        outPk[k] = std::max (pk[k], outPk[k] * 0.9f);
        inPk[k] = std::max (t.inPk[k].exchange (0), inPk[k] * 0.9f);
    }
    const auto h = (size_t) hp;
    gr[h] = t.limGR.exchange (0);
    low[h] = t.low.exchange (0);
    clip[h] = t.clip.exchange (0);
    clipL[h] = t.clipIn[0].exchange (0);
    clipR[h] = t.clipIn[1].exchange (0);
    for (size_t b = 0; b < 3; ++b)
    {
        tint[h][b] = t.outBand[b].exchange (0);
        clipTint[h][b] = t.clipBand[b].exchange (0);
    }
    lvlL[h] = std::min (1.f, pk[0]);
    lvlR[h] = std::min (1.f, pk[1]);
    const int fresh = (pos - ringPos + R) % R;
    ringPos = pos;
    float sq[2] {};
    for (int i = 1; i <= fresh; ++i)
    {
        const auto q = (size_t) ((pos - i + R) % R);
        const float l = t.l[q], r = t.r[q];
        sq[0] += l * l;
        sq[1] += r * r;
    }
    const float per = 1.f / (float) std::max (1, fresh);
    rmsL[h] = std::min (lvlL[h], std::sqrt (sq[0] * per));
    rmsR[h] = std::min (lvlR[h], std::sqrt (sq[1] * per));
    hp = (hp + 1) % hist;
}
// One turn = whole bass cycles, from one upward zero crossing to another, so the picture closes and stands still.
void ViewData::readBassRing (const dsp::Telemetry& t, int pos)
{
    constexpr int L = 12000;
    int first = -1, last = -1, cross[8] {}, seen = 0;
    bool armed = false;
    for (int i = 0; i < L; ++i)
    {
        const float v = t.car[(size_t) ((pos - L + i + R) % R)].load (std::memory_order_relaxed);
        if (v < -0.2f)
            armed = true;
        else if (armed && v >= 0)
        {
            armed = false;
            cross[seen++ % 8] = i;
        }
    }
    if (seen > 1)
    {
        last = cross[(seen - 1) % 8];
        first = cross[(seen - 1 - std::min (seen - 1, 5)) % 8];
    }
    float top = 0;
    for (int i = 0; i < spokes; ++i)
    {
        const auto q = (size_t) i;
        if (last < 0)
        {
            car[q] *= 0.8f;
            body[q] *= 0.8f;
            continue;
        }
        const int k = first + (int) ((juce::int64) i * (last - first) / spokes);
        const auto at = (size_t) ((pos - L + k + R) % R);
        car[q] = t.car[at].load (std::memory_order_relaxed);
        body[q] = t.body[at].load (std::memory_order_relaxed);
        top = std::max (top, std::abs (body[q]));
    }
    if (top > 0.005f)
    {
        const float z = std::min (20.f, 0.95f / top);
        zoom += (z - zoom) * (z < zoom ? 0.7f : 0.1f);
    }
}
