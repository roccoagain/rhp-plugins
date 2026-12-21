#include "Display.h"
#include "Drawing.h"
using namespace draw;

juce::Point<float> Display::nodePos (int b) const { return { xOf (p.value (fIdx (b))), isCut (b) ? yOf (0) : yOf (p.value (gIdx (b))) }; }
int Display::nodeAt (juce::Point<float> m) const
{
    int best = -1;
    float bd = 16;
    for (int b = 0; b < nodeCount(); ++b)
        if (const float q = nodePos (b).getDistanceFrom (m); q < bd)
        {
            bd = q;
            best = b;
        }
    return best;
}
int Display::crossBase() const
{
    switch (module)
    {
        case P::Dynamics: return P::dyX;
        case P::Saturator: return P::exX;
        case P::Imager: return P::igX;
        case P::Rumble: return P::rbBelow;
        default: return -1;
    }
}
int Display::crossAt (float x) const
{
    const int b = crossBase();
    if (b < 0)
        return -1;
    for (int i = 0; i < crossCount(); ++i)
        if (std::abs (xOf (p.value (b + i)) - x) < 8)
            return i;
    return -1;
}
void Display::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    panel (g, r);
    plot = r.withTrimmedLeft (44).withTrimmedRight (14).withTrimmedTop (14).withTrimmedBottom (28);
    if (module == P::Imager || module == P::Rumble)
    {
        auto s = r.removeFromRight (290);
        plot.setRight (s.getX() - 4);
        if (module == P::Imager)
            scope (g, s.reduced (4, 10));
        else
            rumbleRing (g, s.reduced (4, 10));
    }
    if (module == P::Clipper)
    {
        plot = getLocalBounds().toFloat().reduced (14);
        clipView (g);
        return;
    }
    if (module == P::Maximizer || module == P::LowEnd)
    {
        plot = getLocalBounds().toFloat().reduced (14);
        grooveView (g);
        return;
    }
    grid (g);
    spectra (g, plot, d);
    if (hasNodes())
        nodes (g);
    else if (module == P::Stabilizer)
        stabilizerView (g);
    else if (module == P::Rumble)
        rumbleZone (g);
    else if (module == P::OTT)
        ottView (g);
    else
        bands (g);
    if (drag < 0 && dragX < 0)
        crosshair (g);
}
void Display::mouseMove (const juce::MouseEvent& e)
{
    hover = e.position;
    auto cursor = juce::MouseCursor::NormalCursor;
    if (hasNodes())
    {
        if (nodeAt (e.position) >= 0)
            cursor = juce::MouseCursor::DraggingHandCursor;
    }
    else if (crossAt (e.position.x) >= 0)
        cursor = juce::MouseCursor::LeftRightResizeCursor;
    setMouseCursor (cursor);
}
void Display::mouseDown (const juce::MouseEvent& e)
{
    drag = dragX = -1;
    if (hasNodes())
    {
        if ((drag = nodeAt (e.position)) >= 0)
        {
            if (onBand)
                onBand (drag);
            p.param (fIdx (drag))->beginChangeGesture();
            p.param (gIdx (drag))->beginChangeGesture();
        }
    }
    else if (crossBase() >= 0 && plot.contains (e.position))
    {
        if ((dragX = crossAt (e.position.x)) >= 0)
            p.param (crossBase() + dragX)->beginChangeGesture();
        else if (module == P::Dynamics && onBand)
        {
            int b = 0;
            const double f = fOf (e.position.x);
            for (int i = 0; i < 3; ++i)
                if (f > p.value (P::dyX + i))
                    b = i + 1;
            onBand (b);
        }
    }
}
void Display::mouseDrag (const juce::MouseEvent& e)
{
    if (drag >= 0)
    {
        p.setParam (fIdx (drag), (float) fOf (e.position.x));
        if (! isCut (drag))
            p.setParam (gIdx (drag), juce::jlimit (-15.f, 15.f, (plot.getCentreY() - e.position.y) / plot.getHeight() * 36));
    }
    else if (dragX >= 0)
    {
        const int b = crossBase();
        // Dividers keep a fifth of their own frequency away from each other.
        const double lo = dragX ? p.value (b + dragX - 1) * 1.2 : 30;
        const double hi = dragX < crossCount() - 1 ? p.value (b + dragX + 1) / 1.2 : module == P::Rumble ? 20000 : 16000;
        p.setParam (b + dragX, (float) std::max (lo, std::min (hi, fOf (e.position.x))));
    }
}
void Display::mouseUp (const juce::MouseEvent&)
{
    if (drag >= 0)
    {
        p.param (fIdx (drag))->endChangeGesture();
        p.param (gIdx (drag))->endChangeGesture();
    }
    if (dragX >= 0)
        p.param (crossBase() + dragX)->endChangeGesture();
    drag = dragX = -1;
}
void Display::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! hasNodes())
        return;
    if (const int b = nodeAt (e.position); b >= 0)
        p.toggleParam (onIdx (b));
}
void Display::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (! hasNodes())
        return;
    if (const int b = nodeAt (e.position); b >= 0)
        p.editParam (qIdx (b), juce::jlimit (0.2f, 12.f, p.value (qIdx (b)) * std::exp (w.deltaY)));
}
