// What the display draws for each module. Display.cpp decides which of these to call.
#include "Display.h"
#include "Drawing.h"
using namespace draw;

void Display::grid (juce::Graphics& g)
{
    // Full lines only where they mean something (0 dB); the rest of the grid is reduced to crosses.
    const double major[] { 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
    g.setFont (Look::text (11.5f));
    for (double dec : { 10., 100., 1000., 10000. })
        for (int k = 1; k < 10; ++k)
        {
            const double f = dec * k;
            if (f < 20 || f > 20000)
                continue;
            const bool mj = std::find (std::begin (major), std::end (major), f) != std::end (major);
            g.setColour (mj ? col::dim : col::rule);
            g.fillRect (xOf (f), plot.getBottom() + 2, 1.f, mj ? 7.f : 4.f);
        }
    for (double f : major)
    {
        const float x = xOf (f);
        g.setColour (col::dim);
        g.drawText (freqLabel (f), (int) x - 20, (int) plot.getBottom() + 9, 40, 14, juce::Justification::centred);
        g.setColour (col::rule);
        for (int v : { -12, -6, 6, 12 })
        {
            const float y = yOf (v);
            g.fillRect (x - 3, y, 7.f, 1.f);
            g.fillRect (x, y - 3, 1.f, 7.f);
        }
    }
    for (int v = -18; v <= 18; v += 2)
    {
        const float y = yOf (v);
        const bool mj = v % 6 == 0;
        g.setColour (mj ? col::dim : col::rule);
        g.fillRect (plot.getX() - (mj ? 8.f : 5.f), y, mj ? 6.f : 3.f, 1.f);
        if (mj && std::abs (v) < 18)
            g.drawText (
                (v > 0 ? "+" : "") + juce::String (v), (int) plot.getX() - 36, (int) y - 7, 25, 14, juce::Justification::centredRight);
    }
    g.setColour (col::rule);
    g.fillRect (plot.getX(), yOf (0), plot.getWidth(), 1.f);
}
void Display::crosshair (juce::Graphics& g)
{
    if (! plot.contains (hover))
        return;
    g.setColour (col::dim.withAlpha (0.45f));
    g.fillRect (hover.x, plot.getY(), 1.f, plot.getHeight());
    g.fillRect (plot.getX(), hover.y, plot.getWidth(), 1.f);
    const juce::String s = hz (fOf (hover.x)) + "   " + sdb ((plot.getCentreY() - hover.y) / plot.getHeight() * 36);
    const bool left = hover.x > plot.getRight() - 150, up = hover.y > plot.getBottom() - 26;
    g.setColour (col::text);
    g.setFont (Look::figures (13));
    g.drawText (s, (int) hover.x + (left ? -146 : 8), (int) hover.y + (up ? -20 : 5), 138, 16,
        left ? juce::Justification::right : juce::Justification::left);
}
// The response of every band together. Dynamic EQ also shows its full range, dimmed, behind what it is doing now.
void Display::nodeCurves (juce::Graphics& g)
{
    const bool eq = module == P::EQ;
    const double fs = p.rate;
    std::vector<dsp::Coef> set, now;
    auto add = [&] (int b, double gain, std::vector<dsp::Coef>& to)
    {
        dsp::Coef c;
        const double f = p.value (fIdx (b)), q = p.value (qIdx (b));
        const int type = (int) p.value (typeIdx (b));
        if (eq && (type == P::LowCut || type == P::HighCut))
        {
            double a, h;
            dsp::cutQs (q, a, h);
            c.set (type, f, a, 0, fs);
            to.push_back (c);
            c.set (type, f, h, 0, fs);
            to.push_back (c);
        }
        else
        {
            c.set (type, f, q, gain, fs);
            to.push_back (c);
        }
    };
    for (int b = 0; b < nodeCount(); ++b)
        if (p.value (onIdx (b)) > 0.5f)
        {
            add (b, p.value (gIdx (b)), set);
            if (! eq)
                add (b, p.isOn (P::DynEQ) ? d.deq[(size_t) b] : 0, now);
        }
    auto curve = [&] (const std::vector<dsp::Coef>& s)
    {
        juce::Path t;
        bool begun = false;
        for (float x = plot.getX(); x <= plot.getRight(); x += 2)
        {
            double m = 1;
            const double f = fOf (x);
            for (auto& c : s)
                m *= c.mag (f, fs);
            const float y = juce::jlimit (plot.getY() - 5, plot.getBottom() + 5, yOf (dsp::linToDb (m)));
            if (begun)
                t.lineTo (x, y);
            else
                t.startNewSubPath (x, y);
            begun = true;
        }
        return t;
    };
    const juce::Graphics::ScopedSaveState keep (g);
    g.reduceClipRegion (plot.toNearestInt());
    if (! eq)
    {
        g.setColour (col::dim.withAlpha (0.7f));
        g.strokePath (curve (set), juce::PathStrokeType (1.2f));
    }
    glow (g, curve (eq ? set : now), col::hot, 2);
}
// Reticle, drop line and settings for the selected band.
void Display::nodeCallout (juce::Graphics& g, int b)
{
    const auto c = nodePos (b);
    g.setColour (col::dim.withAlpha (0.5f));
    for (float y = c.y + 18; y < plot.getBottom(); y += 6)
        g.fillRect (c.x, y, 1.f, 3.f);
    juce::Path reticle;
    for (int q = 0; q < 4; ++q)
        reticle.addCentredArc (c.x, c.y, 16, 16, (float) q * juce::MathConstants<float>::halfPi, 0.35f, 1.22f, true);
    g.setColour (col::ion);
    g.strokePath (reticle, juce::PathStrokeType (1.8f));
    // The callout sits up and to the right unless that would leave the plot.
    const bool flip = c.x > plot.getRight() - 170, low = c.y < plot.getY() + 64;
    const float sx = flip ? -1.f : 1.f, sy = low ? 1.f : -1.f;
    const juce::Point<float> e (c.x + sx * 34, c.y + sy * 34);
    juce::Path leader;
    leader.startNewSubPath (c.x + sx * 13, c.y + sy * 13);
    leader.lineTo (e);
    leader.lineTo (e.x + sx * 116, e.y);
    const juce::Rectangle<float> frame (flip ? e.x - 116 : e.x, low ? e.y + 2 : e.y - 34, 116, 32);
    g.setColour (col::well.withAlpha (0.82f));
    g.fillRect (frame);
    g.setColour (col::ion);
    g.strokePath (leader, juce::PathStrokeType (1));
    const auto side = flip ? juce::Justification::centredRight : juce::Justification::centredLeft;
    auto text = frame.reduced (3, 0);
    const auto gain = isCut (b) ? juce::String() : sdb (p.value (gIdx (b))) + "   ";
    put (g, hz (p.value (fIdx (b))), text.removeFromTop (17).toNearestInt().toFloat(), Look::figures (15), col::text, side);
    put (g, gain + "Q " + juce::String (p.value (qIdx (b)), 2), text.toNearestInt().toFloat(), Look::figures (12.5f), col::dim, side);
}
void Display::nodes (juce::Graphics& g)
{
    nodeCurves (g);
    for (int b = 0; b < nodeCount(); ++b)
    {
        const auto c = nodePos (b);
        const bool sel = b == band, on = p.value (onIdx (b)) > 0.5f;
        const float r = 10;
        const auto k = on ? col::text : col::dim;
        if (sel)
            nodeCallout (g, b);
        g.setColour (sel && on ? col::ion : col::well);
        g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
        g.setColour (sel ? col::ion : k);
        g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 1.4f);
        put (g, juce::String (b + 1), juce::Rectangle<float> (2 * r, 2 * r).withCentre (c), Look::figures (13), sel && on ? col::well : k);
    }
}
// The genre's target shape, dashed, with the correction being made now.
void Display::stabilizerView (juce::Graphics& g)
{
    juce::Path t, k;
    bool begun = false;
    const bool on = p.isOn (P::Stabilizer);
    const int gn = (int) p.value (P::stTarget);
    for (float x = plot.getX(); x <= plot.getRight(); x += 3)
    {
        const double f = fOf (x);
        const float y = yOf (P::targetDb (gn, f) * 0.6 + 6);
        if (begun)
            t.lineTo (x, y);
        else
            t.startNewSubPath (x, y);
        begun = true;
    }
    k.startNewSubPath (plot.getX(), yOf (on ? d.stab[0] : 0));
    for (int i = 0; i < 16; ++i)
        k.lineTo (xOf (dsp::StabMod::freq (i)), yOf (on ? d.stab[(size_t) i] : 0));
    k.lineTo (plot.getRight(), yOf (on ? d.stab[15] : 0));
    g.setColour (col::dim.withAlpha (0.7f));
    const float dash[] { 5, 5 };
    juce::Path td;
    juce::PathStrokeType (1.3f).createDashedStroke (td, t, dash, 2);
    g.fillPath (td);
    glow (g, k.createPathWithRoundedCorners (12), col::hot, 2);
    g.setFont (Look::text (12.5f));
    g.drawText ("Correction now", plot.reduced (8, 4).toNearestInt(), juce::Justification::topRight);
    g.setColour (col::dim);
    g.drawText (P::genres[gn] + " target shape", plot.reduced (8, 22).toNearestInt(), juce::Justification::topRight);
}
void Display::bands (juce::Graphics& g)
{
    const int cb = crossBase();
    const double fixed[] { 120, 1000, 6000 };
    float e[5] { plot.getX(), 0, 0, 0, plot.getRight() };
    for (int i = 0; i < 3; ++i)
        e[i + 1] = xOf (cb < 0 ? fixed[i] : p.value (cb + i));
    const bool on = p.isOn (module);
    for (int i = 0; i < 4; ++i)
    {
        juce::Rectangle<float> r (e[i], plot.getY(), std::max (0.f, e[i + 1] - e[i]), plot.getHeight());
        const bool sel = module == P::Dynamics && i == band;
        if (sel)
        {
            g.setColour (col::ion.withAlpha (0.07f));
            g.fillRect (r);
        }
        const bool amount = module == P::Saturator || module == P::Imager;
        float db = 0;
        if (amount)
            db = p.value ((module == P::Saturator ? P::exAmt : P::igWidth) + i) * 0.14f;
        else if (on)
            db = module == P::Dynamics ? d.dyn[(size_t) i] : d.impact[(size_t) i];
        gainBar (g, r.getX(), r.getRight(), yOf (db), yOf (0), on ? 1.f : 0.4f);
        if (module == P::Dynamics)
        {
            const float t = plot.getBottom() - plot.getHeight() * juce::jlimit (0.f, 1.f, (p.value (P::dy0 + i * P::dyStride) + 60) / 60);
            g.setColour (col::limit);
            for (float x = r.getX() + 3; x < r.getRight() - 5; x += 9)
                g.fillRect (x, t, 5.f, 1.5f);
        }
        g.setColour (sel ? col::ion : col::text);
        g.setFont (Look::text (13, true));
        g.drawFittedText (bandNames[i], r.withHeight (22).toNearestInt(), juce::Justification::centred, 1);
        g.setColour (col::dim);
        g.setFont (Look::figures (13));
        g.drawFittedText (amount ? juce::String (juce::roundToInt (db / 0.14f)) + "%" : sdb (db),
            r.withTrimmedTop (20).withHeight (18).toNearestInt(), juce::Justification::centred, 1);
        if (i < 3)
        {
            divider (g, plot, e[i + 1], cb < 0 ? col::rule : col::dim);
            if (cb >= 0)
                dividerHandle (g, plot, e[i + 1]);
        }
    }
}
void Display::grooveView (juce::Graphics& g)
{
    // The output drawn as a stereo groove: left wall up, right wall down. Gain change cuts in from the top.
    const int n = ViewData::hist;
    const float cy = plot.getCentreY() + 24, hh = plot.getHeight() * 0.5f - 34;
    const bool mx = module == P::Maximizer;
    for (int k = 1; k < 5; ++k)
    {
        g.setColour (col::rule.withAlpha (0.45f));
        g.drawHorizontalLine ((int) (cy - hh * k / 4), plot.getX(), plot.getRight());
        g.drawHorizontalLine ((int) (cy + hh * k / 4), plot.getX(), plot.getRight());
    }
    auto X = [&] (int i) { return plot.getX() + plot.getWidth() * i / (n - 1.f); };
    // Faint outer shape is peak level, bright core is RMS over the same slice of time.
    auto wall = [&] (const auto& l, const auto& r, float fill)
    {
        juce::Path t;
        for (int i = 0; i < n; ++i)
        {
            const float y = cy - hh * l[d.at (i)];
            i ? t.lineTo (X (i), y) : t.startNewSubPath (X (i), y);
        }
        for (int i = n; --i >= 0;)
            t.lineTo (X (i), cy + hh * r[d.at (i)]);
        t.closeSubPath();
        fillWave (g, t, X (0), X (n - 1), n, fill, [&] (int i) { return d.tint[d.at (i)]; });
    };
    wall (d.lvlL, d.lvlR, 0.5f);
    wall (d.rmsL, d.rmsR, 1.f);
    bandKey (g, { plot.getRight() - 250, plot.getBottom() - 20, 104, 16 }, 13);
    if (mx)
    {
        const float c = (float) dsp::dbToLin (p.value (P::mxCeil));
        g.setColour (col::limit);
        g.fillRect (plot.getX(), cy - hh * c, plot.getWidth(), 1.f);
        g.fillRect (plot.getX(), cy + hh * c, plot.getWidth(), 1.f);
    }
    auto& a = mx ? d.gr : d.low;
    const float top = plot.getY() + (mx ? 0.f : 36.f), sc = mx ? plot.getHeight() / 24 : 4.5f;
    juce::Path t;
    t.startNewSubPath (X (0), top);
    for (int i = 0; i < n; ++i)
        t.lineTo (X (i), top - a[d.at (i)] * sc);
    t.lineTo (X (n - 1), top);
    t.closeSubPath();
    g.setColour (col::hot.withAlpha (0.35f));
    g.fillPath (t);
    glow (g, t, col::hot, 1.2f);
    readout (g, plot, a[d.ago (0)], mx ? "Gain reduction" : "Low band gain");
    if (mx && p.value (P::mxMode) > 0.5f)
        for (int i = 0; i < 4; ++i)
        {
            const float x = plot.getX() + 14 + i * 22.f, h = juce::jlimit (0.f, 60.f, -d.lim[(size_t) i] * 5);
            g.setColour (col::raised);
            g.fillRect (x, plot.getBottom() - 72, 14.f, 60.f);
            g.setColour (col::hot);
            g.fillRect (x, plot.getBottom() - 72, 14.f, h);
        }
}
void Display::scope (juce::Graphics& g, juce::Rectangle<float> r)
{
    auto sq = r.removeFromTop (r.getHeight() - 40).reduced (8);
    const float s = std::min (sq.getWidth(), sq.getHeight()) / 2;
    const auto c = sq.getCentre();
    scopeGrid (g, c, s, { 1.f, 0.66f, 0.33f });
    ticks (g, c, s, 72, 9, 4, 9);
    g.setColour (col::dim);
    g.setFont (Look::text (12));
    g.drawText ("Mid", (int) c.x + 5, (int) (c.y - s) + 9, 40, 14, juce::Justification::left);
    g.drawText ("Side", (int) (c.x + s) - 44, (int) c.y + 3, 32, 14, juce::Justification::right);
    g.setColour (col::sig.withAlpha (0.75f));
    for (auto q : d.scope)
    {
        const auto u = scopePoint (q);
        g.fillRect (c.x + u.x * s - 0.8f, c.y + u.y * s - 0.8f, 1.6f, 1.6f);
    }
    auto b = r.reduced (14, 0).withHeight (6);
    segments (g, b, 0, col::ion);
    g.setColour (d.corr < 0 ? col::limit : col::ion);
    g.fillRect (b.getX() + b.getWidth() * (d.corr + 1) / 2 - 2, b.getY() - 4, 4.f, 14.f);
    g.setColour (col::dim);
    g.setFont (Look::text (12));
    g.drawText ("Correlation " + juce::String (d.corr, 2), r.translated (0, 12).toNearestInt(), juce::Justification::centredTop);
}
void Display::rumbleZone (juce::Graphics& g)
{
    // What the bass shakes: everything between the dividers, lit by how hard it is shaking now.
    const float a = xOf (p.value (P::rbBelow)), b = xOf (p.value (P::rbTop));
    const bool on = p.isOn (P::Rumble);
    g.setColour (col::hot.withAlpha (0.05f + 0.25f * (on ? d.rumble : 0.f)));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (a, plot.getY(), b, plot.getBottom()));
    for (float x : { a, b })
    {
        divider (g, plot, x, col::dim);
        dividerHandle (g, plot, x);
    }
    const bool side = p.value (P::rbSource) > 0.5f;
    auto label = [&] (const juce::String& s, float l, float r)
    {
        if (r - l < 30)
            return;
        g.drawFittedText (s, juce::Rectangle<float> (l, plot.getY(), r - l, 22).toNearestInt(), juce::Justification::centred, 1);
    };
    g.setFont (Look::text (13, true));
    g.setColour (col::text);
    label (side ? "Untouched" : "Bass", plot.getX(), a);
    label ("Shakes", a, b);
    label ("Untouched", b, plot.getRight());
}
void Display::rumbleRing (juce::Graphics& g, juce::Rectangle<float> r)
{
    // Whole cycles of the bass wrapped once round the circle (cyan), with the sound it is shaking drawn through it (white).
    auto foot = r.removeFromBottom (44);
    const auto c = r.getCentre();
    const float rad = std::min (r.getWidth(), r.getHeight()) / 2 - 6, mid = rad * 0.74f, amp = rad * 0.22f,
                tau = juce::MathConstants<float>::twoPi;
    const bool on = p.isOn (P::Rumble), side = p.value (P::rbSource) > 0.5f;
    g.setColour (col::rule);
    ring (g, c, mid - amp - 3);
    ring (g, c, mid + amp + 3);
    ticks (g, c, mid - amp - 3, 72, 9, 4, 8);
    juce::Path body, wave;
    for (int i = 0; i < ViewData::spokes; ++i)
    {
        const float a = tau * (float) i / ViewData::spokes, v = on ? juce::jlimit (-1.f, 1.f, d.body[(size_t) i] * d.zoom) : 0.f;
        body.startNewSubPath (c.getPointOnCircumference (mid - 0.5f + amp * std::min (0.f, v), a));
        body.lineTo (c.getPointOnCircumference (mid + 0.5f + amp * std::max (0.f, v), a));
        const auto w = c.getPointOnCircumference (mid + amp * (on ? d.car[(size_t) i] : 0.f), a);
        i ? wave.lineTo (w) : wave.startNewSubPath (w);
    }
    wave.closeSubPath();
    g.setColour (col::sig.withAlpha (0.8f));
    g.strokePath (body, juce::PathStrokeType (1.1f));
    glow (g, wave, col::ion.withAlpha (on ? 1.f : 0.4f), 1.6f);
    auto centred = [&] (float y, float h) { return juce::Rectangle<float> (130, h).withCentre ({ c.x, c.y + y }); };
    put (g, juce::String (juce::roundToInt (on ? d.rumble * 100 : 0.f)) + "%", centred (-6, 34), Look::figures (30), col::text);
    put (g, "Shake now", centred (17, 16), Look::text (12), col::dim);
    segments (g, foot.reduced (14, 0).withHeight (6), on ? d.rumble : 0.f, col::hot);
    g.setColour (side && ! p.sideConnected ? col::text : col::dim);
    g.setFont (Look::text (12.5f));
    g.drawText (
        side ? (p.sideConnected ? "Driven by the sidechain" : "Nothing routed to the sidechain") : "Driven by this track's own bass",
        foot.translated (0, 14).toNearestInt(), juce::Justification::centredTop);
}
void Display::clipView (juce::Graphics& g)
{
    // Level reaching the clipper, left up and right down. Red, green and blue (bass, mids, highs) is kept, cyan is what gets shaved off.
    constexpr int n = ViewData::hist;
    const float cy = plot.getCentreY(), hh = plot.getHeight() * 0.5f - 6;
    auto Y = [&] (float v) { return hh * std::pow (juce::jlimit (0.f, 1.f, v / 1.41f), 0.8f); };
    const bool on = p.isOn (P::Clipper);
    const float T = (float) dsp::dbToLin (p.value (P::cpThr));
    g.setFont (Look::text (11.5f));
    for (float v : { 0.f, -6.f, -12.f, -24.f })
    {
        const float y = Y ((float) dsp::dbToLin (v));
        g.setColour (col::rule.withAlpha (0.7f));
        g.fillRect (plot.getX() + 30, cy - y, plot.getWidth() - 30, 1.f);
        g.fillRect (plot.getX() + 30, cy + y, plot.getWidth() - 30, 1.f);
        g.setColour (col::dim);
        g.drawText (juce::String ((int) v), juce::Rectangle<float> (plot.getX(), cy - y - 7, 24, 14), juce::Justification::centredRight);
    }
    const float x0 = plot.getX() + 32, w = (plot.getRight() - x0) / (n - 1.f);
    auto lvl = [&] (const std::array<float, n>& a, int i) { return on ? a[d.at (i)] : 0.f; };
    juce::Path keep;
    for (int i = 0; i < n; ++i)
    {
        const float x = x0 + w * (float) i, y = cy - Y (std::min (lvl (d.clipL, i), T));
        i ? keep.lineTo (x, y) : keep.startNewSubPath (x, y);
    }
    for (int i = n; --i >= 0;)
        keep.lineTo (x0 + w * (float) i, cy + Y (std::min (lvl (d.clipR, i), T)));
    keep.closeSubPath();
    if (on)
        fillWave (g, keep, x0, plot.getRight(), n, 0.85f, [&] (int i) { return d.clipTint[d.at (i)]; });
    bandKey (g, { plot.getRight() - 250, plot.getBottom() - 20, 104, 16 }, 13);
    for (float sg : { -1.f, 1.f })
    {
        const auto& a = sg < 0 ? d.clipL : d.clipR;
        juce::Path cut;
        cut.startNewSubPath (x0, cy + sg * Y (T));
        for (int i = 0; i < n; ++i)
            cut.lineTo (x0 + w * (float) i, cy + sg * Y (std::max (lvl (a, i), T)));
        cut.lineTo (plot.getRight(), cy + sg * Y (T));
        cut.closeSubPath();
        g.setColour (col::hot.withAlpha (0.5f));
        g.fillPath (cut);
        g.setColour (col::hot);
        g.strokePath (cut, juce::PathStrokeType (1));
    }
    for (float s : { -1.f, 1.f })
    {
        juce::Path l;
        l.startNewSubPath (x0, cy + s * Y (T));
        l.lineTo (plot.getRight(), cy + s * Y (T));
        glow (g, l, col::limit, 1.2f);
    }
    float now = 0;
    for (int i = 0; i < 15; ++i)
        now = std::min (now, d.clip[d.ago (i)]);
    readout (g, plot, on ? now : 0.f, "Shaved off peaks");
}
void Display::ottView (juce::Graphics& g)
{
    // Net gain on each of the three bands right now: up is quiet detail being lifted, down is loud sound being squashed.
    const float e[] { plot.getX(), xOf (88.3), xOf (2500), plot.getRight() };
    const char* const nm[] { "Low", "Mid", "High" };
    const bool on = p.isOn (P::OTT);
    for (int i = 0; i < 3; ++i)
    {
        const float db = on ? juce::jlimit (-18.f, 18.f, d.ott[(size_t) i]) : 0.f;
        gainBar (g, e[i], e[i + 1], yOf (db), yOf (0), on ? 1.f : 0.4f);
        const juce::Rectangle<float> r (e[i], plot.getY(), e[i + 1] - e[i], 22);
        put (g, nm[i], r, Look::text (13, true), col::text);
        put (g, sdb (db), r.translated (0, 19), Look::figures (13), col::dim);
        if (i)
            divider (g, plot, e[i], col::rule);
    }
}
