#include "Levels.h"
#include "Drawing.h"
using namespace draw;

void Levels::paint (juce::Graphics& g)
{
    // The last revolution of output level, left wall outward, right wall inward, newest at the stylus.
    auto r = getLocalBounds().toFloat();
    panel (g, r);
    auto& t = p.engine.tel;
    const juce::Point<float> c (r.getCentreX(), 100);
    const float mid = 69, amp = 16;
    g.setColour (col::rule.withAlpha (0.8f));
    ring (g, c, mid - amp - 3);
    ring (g, c, mid + amp + 3);
    loudnessDial (g, c, mid, amp, d);
    g.setColour (col::ion);
    g.fillRect (c.x - 1, c.y - mid - amp - 8, 2.f, 2 * amp + 12);
    juce::Path st;
    st.addTriangle (c.x - 5, c.y - mid - amp - 9, c.x + 5, c.y - mid - amp - 9, c.x, c.y - mid - amp - 2);
    g.fillPath (st);
    auto text = [&] (const juce::String& s, juce::Rectangle<float> b, juce::Font font, juce::Colour k)
    { put (g, s, b.toNearestInt().toFloat(), font, k); };
    text (levelText (t.outI), { c.x - 50, c.y - 23, 100, 34 }, Look::figures (33), col::text);
    text ("LUFS", { c.x - 40, c.y + 12, 80, 15 }, Look::text (12), col::dim);
    const float cw = (r.getWidth() - 16) / 3;
    const std::pair<const char*, float> rd[] { { "Short", t.outS }, { "Momentary", t.outM }, { "Peak", t.maxTP } };
    for (int i = 0; i < 3; ++i)
    {
        const juce::Rectangle<float> b (8 + i * cw, 197, cw, 20);
        text (levelText (rd[i].second), b, Look::figures (19), i == 2 && t.maxTP > 0 ? col::limit : col::text);
        text (rd[i].first, b.translated (0, 20).withHeight (14), Look::text (12), col::dim);
    }
    auto bar = [&] (float y, float pk)
    {
        const float db = (float) dsp::linToDb (pk);
        segments (g, { 38, y, r.getWidth() - 50, 5 }, juce::jlimit (0.f, 1.f, (db + 48) / 48), db > -0.05f ? col::limit : col::ion);
    };
    for (int i = 0; i < 2; ++i)
    {
        const float y = 246 + i * 19.f;
        g.setColour (col::dim);
        g.setFont (Look::text (12));
        g.drawText (i ? "Out" : "In", 12, (int) y - 1, 26, 14, juce::Justification::left);
        bar (y, i ? d.outPk[0] : d.inPk[0]);
        bar (y + 7, i ? d.outPk[1] : d.inPk[1]);
    }
}
