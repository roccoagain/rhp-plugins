#include "Chain.h"
#include "Drawing.h"
using namespace draw;

float Chain::activity (int m) const
{
    auto top = [] (const auto& a)
    {
        float v = 0;
        for (float x : a)
            v = std::max (v, std::abs (x));
        return v;
    };
    const auto last = d.ago (0);
    switch (m)
    {
        case P::DynEQ: return top (d.deq);
        case P::Stabilizer: return top (d.stab);
        case P::LowEnd: return std::abs (d.low[last]);
        case P::Impact: return top (d.impact);
        case P::Dynamics: return top (d.dyn);
        case P::OTT: return top (d.ott);
        case P::Rumble: return d.rumble * 9;
        case P::Clipper: return std::abs (d.clip[last]);
        case P::Maximizer: return std::abs (d.gr[last]);
        default: return -1;
    }
}
void Chain::paint (juce::Graphics& g)
{
    // The signal path: tiles joined in processing order, each with a live bar of how hard it is working.
    g.setColour (col::ion);
    for (int s = 0; s + 1 < P::NumModules; ++s)
    {
        const auto r = tile (s);
        const float x = r.getRight() + gap / 2, y = r.getCentreY();
        juce::Path v;
        v.startNewSubPath (x - 2, y - 4);
        v.lineTo (x + 2, y);
        v.lineTo (x - 2, y + 4);
        g.strokePath (v, juce::PathStrokeType (1.4f));
    }
    const bool dragging = dragSlot >= 0 && moved;
    for (int s = 0; s < P::NumModules; ++s)
        if (! (dragging && s == dragSlot))
            paintTile (g, moduleAt (s), tile (s), false);
    if (dragging) // last, so it passes over the others
        paintTile (g, moduleAt (dragSlot), tile (dragSlot).withX (dragX - tile (dragSlot).getWidth() / 2), true);
}
void Chain::paintTile (juce::Graphics& g, int m, juce::Rectangle<float> r, bool lifted)
{
    const bool on = p.isOn (m), sel = m == selected, delta = p.value (P::mDelta + m) > 0.5f;
    const auto o = box (r.reduced (0.5f));
    g.setColour (lifted ? col::raised : col::well);
    g.fillPath (o);
    if (sel)
    {
        g.setColour (col::ion.withAlpha (0.18f));
        g.fillPath (o);
    }
    g.setColour (sel ? col::ion : col::line);
    g.strokePath (o, juce::PathStrokeType (sel ? 1.6f : 1.f));
    // on/off square
    const juce::Rectangle<float> led (r.getX() + 11, r.getY() + 10, 9, 9);
    g.setColour (on ? col::ion : col::dim);
    if (on)
        g.fillRect (led);
    else
        g.drawRect (led, 1.2f);
    // delta triangle
    const juce::Point<float> t (r.getRight() - 17, r.getY() + 15);
    juce::Path tri;
    tri.addTriangle (t.x - 5, t.y + 4, t.x + 5, t.y + 4, t.x, t.y - 5);
    g.setColour (delta ? col::hot : col::dim);
    if (delta)
        g.fillPath (tri);
    g.strokePath (tri, juce::PathStrokeType (1.3f));
    put (g, P::moduleNames[m], juce::Rectangle<float> (r.getX() + 10, r.getY() + 25, r.getWidth() - 12, 18).toNearestInt().toFloat(),
        Look::text (13.f, sel), on || sel ? col::text : col::dim, juce::Justification::centredLeft);
    if (const float a = activity (m); a >= 0)
        segments (g, { r.getX() + 11, r.getBottom() - 11, r.getWidth() - 22, 4 }, on ? juce::jlimit (0.f, 1.f, a / 9) : 0, col::hot);
}
void Chain::mouseDown (const juce::MouseEvent& e)
{
    const int s = juce::jlimit (0, P::NumModules - 1, (int) (e.position.x * P::NumModules / getWidth())), m = moduleAt (s);
    const auto r = tile (s);
    dragSlot = -1;
    moved = false;
    auto flip = [&] (int i)
    {
        p.toggleParam (i);
        repaint();
    };
    if (e.position.y < 28 && e.position.x < r.getX() + 28)
    {
        flip (P::mOn + m);
        return;
    }
    if (e.position.y < 28 && e.position.x > r.getRight() - 28 && e.position.x < r.getRight())
    {
        flip (P::mDelta + m);
        return;
    }
    if (onSelect)
        onSelect (m);
    if (s < P::NumModules - 1)
        dragSlot = s;
}
void Chain::mouseDrag (const juce::MouseEvent& e)
{
    if (dragSlot < 0 || (! moved && std::abs (e.getDistanceFromDragStartX()) < 6))
        return;
    if (! moved)
        p.beginEdit ("Reorder modules");
    moved = true;
    dragX = e.position.x;
    const int to = juce::jlimit (0, P::NumModules - 2, (int) (dragX * P::NumModules / getWidth()));
    if (to != dragSlot)
    {
        auto o = p.getOrder();
        const int m = o[(size_t) dragSlot];
        if (to > dragSlot)
            for (int i = dragSlot; i < to; ++i)
                o[(size_t) i] = o[(size_t) i + 1];
        else
            for (int i = dragSlot; i > to; --i)
                o[(size_t) i] = o[(size_t) i - 1];
        o[(size_t) to] = m;
        dragSlot = to;
        p.setOrder (o);
    }
    repaint();
}
void Chain::mouseUp (const juce::MouseEvent&)
{
    if (moved)
        p.endEdit();
    dragSlot = -1;
    moved = false;
    repaint();
}
