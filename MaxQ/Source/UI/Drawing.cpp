#include "Drawing.h"

namespace draw {
void bandKey(juce::Graphics &g, juce::Rectangle<float> r, float size) {
    const std::pair<const char *, juce::Colour> k[]{{"Bass", col::bass}, {"Mid", col::mids}, {"High", col::highs}};
    const float ch = r.getWidth() / 13;
    float x = r.getX();
    g.setFont(Look::text(size));
    for (auto &[s, c] : k) {
        const float w = ch * (float)juce::String(s).length();
        g.setColour(c);
        g.drawText(s, juce::Rectangle<float>(x, r.getY(), w + 2, r.getHeight()), juce::Justification::centredLeft,
                   false);
        x += w + ch;
    }
}
// Before and after as two solid shapes, in the same style as the Maximizer's waveform: the original is the brighter
// core, the master the outline around it.
void spectra(juce::Graphics &g, juce::Rectangle<float> plot, const ViewData &d) {
    auto shape = [&](const std::array<float, ViewData::bins> &a, float fill, float line, float width) {
        const float st = plot.getWidth() / (ViewData::bins - 1.f);
        auto pt = [&](int i) {
            return juce::Point<float>(plot.getX() + st * (float)i,
                                      plot.getBottom() -
                                          plot.getHeight() * juce::jlimit(0.f, 1.f, (a[(size_t)i] + 84) / 78));
        };
        juce::Path top;
        top.startNewSubPath(pt(0));
        for (int i = 1; i < ViewData::bins - 1; ++i)
            top.quadraticTo(pt(i), (pt(i) + pt(i + 1)) * 0.5f);
        top.lineTo(pt(ViewData::bins - 1));
        juce::Path body(top);
        body.lineTo(plot.getBottomRight());
        body.lineTo(plot.getBottomLeft());
        body.closeSubPath();
        g.setColour(col::sig.withAlpha(fill));
        g.fillPath(body);
        g.setColour(col::sig.withAlpha(line));
        g.strokePath(top, juce::PathStrokeType(width, juce::PathStrokeType::curved));
    };
    shape(d.in, 0.2f, 0.4f, 0.8f);
    shape(d.out, 0.15f, 0.9f, 1.3f);
}
juce::String secondsLeft(float s) { return juce::String((int)std::ceil(s)); }
juce::String hz(double f) {
    return f >= 1000 ? juce::String(f / 1000, 2) + " kHz" : juce::String(juce::roundToInt(f)) + " Hz";
}
juce::String knobText(double v, const juce::String &sfx) // every knob readout: 4 decimals
{
    if (std::abs(v) < 0.00005)
        v = 0; // never "-0.0000"
    return sfx == " Hz" && v >= 1000 ? juce::String(v / 1000, 4) + " kHz" : juce::String(v, 4) + sfx;
}
juce::String sdb(double v) { return (v > 0 ? "+" : "") + juce::String(v, 1) + " dB"; }
juce::String freqLabel(double f) { return f >= 1000 ? juce::String(f / 1000) + "k" : juce::String(f); }
juce::String signedText(float v) { return (v > 0 ? "+" : "") + juce::String(v, 1); }

void divider(juce::Graphics &g, juce::Rectangle<float> plot, float x, juce::Colour k) {
    g.setColour(k);
    g.fillRect(x - 0.5f, plot.getY(), 1.f, plot.getHeight());
}
void dividerHandle(juce::Graphics &g, juce::Rectangle<float> plot, float x) {
    const float y = plot.getBottom() - 11;
    juce::Path diamond;
    diamond.addQuadrilateral(x, y - 7, x + 7, y, x, y + 7, x - 7, y);
    g.setColour(col::ion);
    g.fillPath(diamond);
}
void gainBar(juce::Graphics &g, float left, float right, float y, float zero, float alpha) {
    g.setGradientFill({col::hot.withAlpha(0.45f * alpha), 0, y, col::hot.withAlpha(0.08f * alpha), 0, zero, false});
    g.fillRect(juce::Rectangle<float>::leftTopRightBottom(left, std::min(y, zero), right, std::max(y, zero)));
    juce::Path edge;
    edge.startNewSubPath(left + 3, y);
    edge.lineTo(std::max(left + 3, right - 3), y);
    glow(g, edge, col::hot.withAlpha(alpha), 2);
}
void readout(juce::Graphics &g, juce::Rectangle<float> plot, float dB, const char *caption) {
    const auto frame = box({plot.getRight() - 134, plot.getBottom() - 66, 132, 62});
    g.setColour(col::well.withAlpha(0.92f));
    g.fillPath(frame);
    g.setColour(col::line);
    g.strokePath(frame, juce::PathStrokeType(1));
    put(g, juce::String(dB, 1) + " dB", plot.reduced(12, 8).toNearestInt().toFloat(), Look::figures(26), col::text,
        juce::Justification::bottomRight);
    put(g, caption, plot.reduced(12, 36).toNearestInt().toFloat(), Look::text(13), col::dim,
        juce::Justification::bottomRight);
}
void scopeGrid(juce::Graphics &g, juce::Point<float> c, float rad, std::initializer_list<float> rings) {
    g.setColour(col::rule);
    for (float k : rings)
        ring(g, c, rad * k);
    g.fillRect(c.x, c.y - rad, 1.f, 2 * rad);
    g.fillRect(c.x - rad, c.y, 2 * rad, 1.f);
}
juce::Point<float> scopePoint(juce::Point<float> q) {
    const auto v = juce::Point<float>(q.x - q.y, -(q.x + q.y)) * 0.6f;
    const float m = v.getDistanceFromOrigin();
    return m > 1 ? v / m : v;
}
// The last 13 seconds of output round a dial, newest at the top. Left is the outer wall, right the inner one.
void loudnessDial(juce::Graphics &g, juce::Point<float> c, float mid, float amp, const ViewData &d) {
    levelDial(
        g, c, mid, amp, ViewData::hist, [&](int i) { return d.lvlL[d.ago(i)]; },
        [&](int i) { return d.lvlR[d.ago(i)]; }, [&](int i) { return d.tint[d.ago(i)]; });
}
} // namespace draw
