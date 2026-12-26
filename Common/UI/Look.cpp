#include "Look.h"
#include "UIFonts.h"
using namespace draw;

static void shade(juce::Graphics &g, juce::Rectangle<float> r, juce::Colour top, juce::Colour end) {
    g.setGradientFill(juce::ColourGradient::vertical(top, r.getY(), end, r.getBottom()));
}
// Where a control's lit part starts: at zero if it goes both ways, otherwise at the bottom of its range.
static float zeroOf(juce::Slider &s) {
    return s.getMinimum() < 0 && s.getMaximum() > 0 ? (float)s.valueToProportionOfLength(0)
           : s.getMaximum() == 0                    ? 1.f
                                                    : 0.f;
}
juce::Path draw::box(juce::Rectangle<float> r, float corner) {
    juce::Path t;
    const float k = std::min({corner, r.getWidth() / 2, r.getHeight() / 2});
    if constexpr (theme::corners == theme::Corners::round)
        t.addRoundedRectangle(r, k);
    else if constexpr (theme::corners == theme::Corners::cut) {
        t.startNewSubPath(r.getTopLeft());
        for (auto q : {juce::Point<float>(r.getRight() - k, r.getY()),
                       {r.getRight(), r.getY() + k},
                       r.getBottomRight(),
                       {r.getX() + k, r.getBottom()},
                       {r.getX(), r.getBottom() - k}})
            t.lineTo(q);
        t.closeSubPath();
    } else
        t.addRectangle(r);
    return t;
}
void draw::key(juce::Graphics &g, juce::Rectangle<float> r, const Key &k) {
    r = r.reduced(0.5f);
    const auto t = box(r);
    const float al = k.enabled ? 1.f : 0.45f;
    const bool solid = !k.solid.isTransparent();
    if (solid) {
        const auto c = k.down ? k.solid.darker(0.2f) : k.over ? k.solid.brighter(0.25f) : k.solid;
        shade(g, r, c.withMultipliedAlpha(al), c.darker(0.35f).withMultipliedAlpha(al));
    } else if (k.down) // pressed in: the light falls the other way
        shade(g, r, col::keyEnd.withMultipliedAlpha(al), col::keyTop.withMultipliedAlpha(al));
    else
        shade(g, r, col::keyTop.withMultipliedAlpha(al), col::keyEnd.withMultipliedAlpha(al));
    g.fillPath(t);
    if (!solid && (k.on || k.over || k.down)) {
        const float a = k.down ? theme::downFill : k.on ? theme::onFill : theme::overFill;
        shade(g, r, k.light.withAlpha(a * 0.6f), k.light.withAlpha(a * 1.3f)); // the light sits at the bottom
        g.fillPath(t);
    }
    if (k.focus || (k.on && !solid))
        g.setColour(k.light.withMultipliedAlpha(al));
    else if (solid)
        g.setColour(k.solid.brighter(0.5f).withMultipliedAlpha(al));
    else
        shade(g, r, col::keyLight.withMultipliedAlpha(al), col::keyShade.withMultipliedAlpha(al));
    g.strokePath(t, juce::PathStrokeType(k.focus ? theme::focusWidth : theme::lineWidth));
}
void draw::well(juce::Graphics &g, juce::Rectangle<float> r, bool over, bool focus) {
    r = r.reduced(0.5f);
    const auto t = box(r);
    g.setColour(col::well);
    g.fillPath(t);
    if (over || focus)
        g.setColour(col::ion);
    else // darkest at the top, where the edge would throw a shadow
        shade(g, r, col::edgeEnd, col::edgeTop.brighter(0.25f));
    g.strokePath(t, juce::PathStrokeType(focus ? theme::focusWidth : theme::lineWidth));
}
void draw::node(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &s, bool on, juce::Colour edge) {
    const auto t = box(r, 4);
    if (on) {
        g.setColour(col::ion.withAlpha(theme::halo * 0.4f));
        for (float w = 1; w <= 6; ++w)
            g.fillPath(box(r.expanded(w), 4 + w * 0.6f));
    }
    g.setColour(on ? col::ion : col::well);
    g.fillPath(t);
    g.setColour(on ? col::ion : edge);
    g.strokePath(t, juce::PathStrokeType(1.4f));
    put(g, s, r, Look::figures(13), on ? col::well : col::text);
}
void draw::glow(juce::Graphics &g, const juce::Path &t, juce::Colour k, float w) {
    for (auto [m, a] : {std::pair{5.f, 0.10f}, {2.6f, 0.20f}, {1.f, 1.f}}) {
        g.setColour(k.withMultipliedAlpha(a));
        g.strokePath(t, juce::PathStrokeType(w * m, juce::PathStrokeType::curved));
    }
}
// The lit part gets brighter towards the value, so a long bar does not shout.
void draw::segments(juce::Graphics &g, juce::Rectangle<float> r, float amount, juce::Colour k, float step, float from) {
    const int count = (int)((r.getWidth() + 1.6f) / step);
    const float lo = from > 0 ? std::min(from, amount) : 0, hi = from > 0 ? std::max(from, amount) : amount;
    for (int i = 0; i < count; ++i) {
        const float u = ((float)i + 0.5f) * step / r.getWidth();
        const bool on = u > lo && u < hi;
        const float near = !on ? 0 : amount >= from ? (u - lo) / (hi - lo) : (hi - u) / (hi - lo);
        g.setColour(on ? col::raised.interpolatedWith(k, theme::litFrom + (1 - theme::litFrom) * near * near)
                       : col::raised);
        g.fillRect(r.getX() + (float)i * step, r.getY(), step - 1.5f, r.getHeight());
    }
}
// Time left, as a dial that fills while something listens.
void draw::countdown(juce::Graphics &g, juce::Point<float> c, float rad, float progress, const juce::String &big,
                     const juce::String &small, bool bright) {
    juce::Path lit, unlit;
    constexpr int n = 60;
    for (int i = 0; i < n; ++i) {
        const float a = juce::MathConstants<float>::twoPi * (float)i / n;
        auto &t = (float)i < progress * n ? lit : unlit;
        t.startNewSubPath(c.getPointOnCircumference(rad - (i % 15 ? 7.f : 10.f), a));
        t.lineTo(c.getPointOnCircumference(rad, a));
    }
    g.setColour(col::rule);
    g.strokePath(unlit, juce::PathStrokeType(1.3f));
    g.setColour(col::ion);
    g.strokePath(lit, juce::PathStrokeType(2.2f));
    g.setColour(bright ? col::text : col::dim);
    g.setFont(Look::figures(rad * 0.62f));
    g.drawText(big, juce::Rectangle<float>(rad * 1.7f, rad * 0.7f).withCentre(c.translated(0, -rad * 0.1f)),
               juce::Justification::centred);
    g.setColour(col::dim);
    g.setFont(Look::text(juce::jlimit(11.5f, 15.f, rad * 0.22f)));
    g.drawText(small, juce::Rectangle<float>(rad * 1.6f, 16).withCentre(c.translated(0, rad * 0.42f)),
               juce::Justification::centred);
}
void draw::put(juce::Graphics &g, const juce::String &s, juce::Rectangle<float> r, juce::Font f, juce::Colour k,
               juce::Justification j) {
    g.setColour(k);
    g.setFont(f);
    g.drawText(s, r, j);
}
juce::Font Look::getLabelFont(juce::Label &l) {
    auto *parent = dynamic_cast<juce::Slider *>(l.getParentComponent());
    return figures(parent != nullptr && parent->getProperties().contains("big") ? theme::bigValueText
                                                                                : theme::valueText);
}

juce::Font Look::face(float h, bool bold) {
    static const auto medium = juce::Typeface::createSystemTypefaceFor(fonts::GeistMonoMedium_otf,
                                                                       fonts::GeistMonoMedium_otfSize),
                      semi = juce::Typeface::createSystemTypefaceFor(fonts::GeistMonoSemiBold_otf,
                                                                     fonts::GeistMonoSemiBold_otfSize);
    return juce::Font(juce::FontOptions(bold ? semi : medium).withHeight(h));
}
Look::Look() {
    using namespace col;
    const auto none = juce::Colours::transparentBlack; // for menus: their window is see-through, so it can be round
    for (auto [id, k] :
         std::initializer_list<std::pair<int, juce::Colour>>{{juce::Slider::textBoxTextColourId, col::text},
                                                             {juce::Slider::textBoxOutlineColourId, none},
                                                             {juce::Slider::textBoxBackgroundColourId, none},
                                                             {juce::ComboBox::textColourId, col::text},
                                                             {juce::ComboBox::backgroundColourId, col::well},
                                                             {juce::ComboBox::outlineColourId, none},
                                                             {juce::ComboBox::arrowColourId, dim},
                                                             {juce::PopupMenu::backgroundColourId, none},
                                                             {juce::PopupMenu::textColourId, col::text},
                                                             {juce::PopupMenu::headerTextColourId, dim},
                                                             {juce::PopupMenu::highlightedBackgroundColourId, none},
                                                             {juce::PopupMenu::highlightedTextColourId, col::well},
                                                             {juce::TextButton::buttonColourId, col::well},
                                                             {juce::TextButton::buttonOnColourId, ion},
                                                             {juce::TextButton::textColourOffId, keyText},
                                                             {juce::TextButton::textColourOnId, col::text},
                                                             {juce::Label::textColourId, col::text},
                                                             {juce::TextEditor::backgroundColourId, col::well},
                                                             {juce::TextEditor::textColourId, col::text},
                                                             {juce::TextEditor::focusedOutlineColourId, ion},
                                                             {juce::TooltipWindow::backgroundColourId, col::well},
                                                             {juce::TooltipWindow::textColourId, col::text},
                                                             {juce::TooltipWindow::outlineColourId, line}})
        setColour(id, k);
}
void Look::drawRotarySlider(juce::Graphics &g, int x, int y, int w, int h, float pos, float a0, float a1,
                            juce::Slider &s) {
    auto r = juce::Rectangle<int>(x, y, w, h).toFloat().reduced(4);
    const float d = std::min(r.getWidth(), r.getHeight());
    r = r.withSizeKeepingCentre(d, d);
    const auto c = r.getCentre();
    const float rad = d / 2, a = a0 + pos * (a1 - a0);
    const float z = zeroOf(s);
    const bool live = s.isMouseOverOrDragging() || s.hasKeyboardFocus(true);
    juce::Path unlit;
    using namespace theme;
    constexpr int ticks = knobTicks;
    for (int i = 0; i <= ticks; ++i) {
        const float u = (float)i / ticks, b = a0 + u * (a1 - a0);
        const bool on = u >= std::min(z, pos) - 0.005f && u <= std::max(z, pos) + 0.005f;
        const auto in = c.getPointOnCircumference(rad - 1 - (i % knobLongEvery ? knobTick : knobLongTick), b),
                   out = c.getPointOnCircumference(rad - 1, b);
        if (!on) {
            unlit.startNewSubPath(in);
            unlit.lineTo(out);
            continue;
        }
        // Brighter towards the pointer, like the straight bars.
        const float reach = std::abs(pos - z), near = reach < 0.01f ? 1 : juce::jmin(1.f, std::abs(u - z) / reach),
                    bright = litFrom + (1 - litFrom) * near * near;
        g.setColour(col::ion.withAlpha(halo * bright));
        g.drawLine({in, out}, knobLitWidth + 4);
        g.setColour(col::raised.interpolatedWith(col::ion, bright));
        g.drawLine({in, out}, knobLitWidth);
    }
    g.setColour(col::rule);
    g.strokePath(unlit, juce::PathStrokeType(knobTickWidth));
    const float gap = juce::jlimit(8.f, 13.f, rad * 0.36f), k = rad - gap;
    auto disc = [c](float q) { return juce::Rectangle<float>(2 * q, 2 * q).withCentre(c); };
    if (knobCircle) { // a cap lit from above, with a slightly hollow top
        shade(g, disc(k), col::keyTop.brighter(0.12f), col::keyEnd);
        g.fillEllipse(disc(k));
        shade(g, disc(k * 0.8f), col::keyEnd, col::keyTop);
        g.fillEllipse(disc(k * 0.8f));
        if (live)
            g.setColour(col::ion);
        else
            shade(g, disc(k), col::keyLight, col::keyShade);
        g.drawEllipse(disc(k), live ? 1.6f : 1.f);
    }
    juce::Path n;
    n.startNewSubPath(c.getPointOnCircumference(k * 0.38f, a));
    n.lineTo(c.getPointOnCircumference(rad - gap + 3, a));
    g.setColour(col::text);
    g.strokePath(
        n, juce::PathStrokeType(knobPointerWidth + 0.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
void Look::drawLinearSlider(juce::Graphics &g, int x, int y, int w, int h, float pos, float, float,
                            juce::Slider::SliderStyle, juce::Slider &s) {
    const float cy = y + h / 2.f;
    const juce::Rectangle<float> bar((float)x, cy - theme::sliderHeight / 2, (float)w, theme::sliderHeight);
    const float at = (pos - x) / (float)std::max(1, w), mid = zeroOf(s),
                zero = mid > 0.3f && mid < 0.7f ? mid : 0.f; // a level fills from the left; pan and tuning from zero
    if (theme::sliderSegment > 0)
        segments(g, bar, at, col::ion, theme::sliderSegment, zero);
    else {
        g.setColour(col::rule);
        g.fillRect(bar);
        g.setColour(col::ion);
        g.fillRect(bar.withLeft(x + w * std::min(at, zero)).withRight(x + w * std::max(at, zero)));
    }
    const auto handle = juce::Rectangle<float>(theme::sliderHandleWidth, theme::sliderHandle).withCentre({pos, cy});
    g.setColour(col::ground); // a gap, so the handle stands clear of the blocks
    g.fillRect(handle.expanded(2, 0));
    g.setColour(s.isMouseOverOrDragging() ? col::ion : col::text);
    g.fillRoundedRectangle(handle, 1);
    if (s.hasKeyboardFocus(true))
        g.drawRect(x - 4.f, cy - 12, w + 8.f, 24.f, 1.f);
}
void Look::drawButtonBackground(juce::Graphics &g, juce::Button &b, const juce::Colour &, bool over, bool down) {
    const auto c = b.findColour(juce::TextButton::buttonColourId);
    key(g, b.getLocalBounds().toFloat(),
        {b.getToggleState(), over, down, b.hasKeyboardFocus(true), b.isEnabled(),
         b.findColour(juce::TextButton::buttonOnColourId), c == col::well ? juce::Colours::transparentBlack : c});
}
static void chevron(juce::Graphics &g, juce::Point<float> c, float turn, juce::Colour k) { // 0 points right
    juce::Path v;
    v.startNewSubPath(-2.2f, -4.4f);
    v.lineTo(2.2f, 0);
    v.lineTo(-2.2f, 4.4f);
    g.setColour(k);
    g.strokePath(v, juce::PathStrokeType(1.7f), juce::AffineTransform::rotation(turn).translated(c));
}
void Look::drawButtonText(juce::Graphics &g, juce::TextButton &b, bool over, bool down) {
    const auto s = b.getButtonText();
    if (s != "<" && s != ">")
        return LookAndFeel_V4::drawButtonText(g, b, over, down);
    chevron(g, b.getLocalBounds().toFloat().getCentre(), s == "<" ? juce::MathConstants<float>::pi : 0.f,
            b.findColour(juce::TextButton::textColourOffId).withMultipliedAlpha(b.isEnabled() ? 1.f : 0.5f));
}
void Look::drawLabel(juce::Graphics &g, juce::Label &l) {
    auto *s = dynamic_cast<juce::Slider *>(l.getParentComponent());
    if (s == nullptr)
        return LookAndFeel_V4::drawLabel(g, l);
    if (!s->isRotary()) // the number beside a straight slider sits in its own box
        well(g, l.getLocalBounds().toFloat(), l.isMouseOver(true), l.isBeingEdited());
    if (l.isBeingEdited())
        return;
    g.setColour(l.findColour(juce::Label::textColourId).withMultipliedAlpha(l.isEnabled() ? 1.f : 0.5f));
    g.setFont(getLabelFont(l));
    g.drawFittedText(l.getText(), l.getLocalBounds(), juce::Justification::centred, 1, 0.8f);
}
void Look::drawPopupMenuBackground(juce::Graphics &g, int w, int h) {
    const auto r = juce::Rectangle<int>(w, h).toFloat().reduced(theme::lineWidth / 2);
    const auto t = box(r);
    shade(g, r, col::faceTop, col::faceEnd);
    g.fillPath(t);
    g.setColour(col::keyLight);
    g.strokePath(t, juce::PathStrokeType(theme::lineWidth));
}
void Look::drawPopupMenuItem(juce::Graphics &g, const juce::Rectangle<int> &area, bool separator, bool active,
                             bool highlighted, bool ticked, bool sub, const juce::String &words,
                             const juce::String &shortcut, const juce::Drawable *icon, const juce::Colour *colour) {
    if (highlighted && active && !separator) {
        g.setColour(col::ion);
        g.fillPath(box(area.toFloat().reduced(1), 4));
    }
    LookAndFeel_V4::drawPopupMenuItem(g, area, separator, active, highlighted, ticked, sub, words, shortcut, icon,
                                      colour);
}
void Look::drawCornerResizer(juce::Graphics &g, int w, int h, bool over, bool dragging) {
    g.setColour(over || dragging ? col::ion : col::keyLight);
    for (int row = 0; row < 3; ++row) // a triangle of dots
        for (int i = 0; i <= row; ++i)
            g.fillRect((float)w - 5 - 4 * (float)i, (float)h - 13 + 4 * (float)row, 2.f, 2.f);
}
void Look::drawComboBox(juce::Graphics &g, int w, int h, bool, int, int, int, int, juce::ComboBox &b) {
    const bool over = b.isMouseOver(true);
    well(g, juce::Rectangle<int>(w, h).toFloat(), over, b.hasKeyboardFocus(true));
    chevron(g, {(float)w - 17, (float)h / 2}, juce::MathConstants<float>::halfPi, over ? col::ion : col::keyText);
}

void draw::logo(juce::Graphics &g, juce::Rectangle<float> r) {
    // Drawn 56 wide and 88 high, then scaled to fit.
    const auto fit = juce::RectanglePlacement(juce::RectanglePlacement::centred).getTransformToFit({0, 0, 56, 88}, r);
    juce::Path axis, half, edge, lines, poles;
    axis.addRoundedRectangle(0.f, 0.f, 7.f, 88.f, 3.5f);
    half.startNewSubPath(15, 6);
    half.addCentredArc(15, 44, 38, 38, 0, 0, juce::MathConstants<float>::pi);
    half.closeSubPath();
    juce::PathStrokeType(5, juce::PathStrokeType::curved).createStrokedPath(edge, half);
    for (const float y : {28.5f, 59.5f}) {
        lines.startNewSubPath(24, y - 7);
        lines.lineTo(38, y + 7);
        lines.startNewSubPath(38, y - 7);
        lines.lineTo(24, y + 7);
    }
    // Outlined before scaling, so the crosses get thinner along with the rest.
    juce::PathStrokeType(8, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)
        .createStrokedPath(poles, lines);
    g.setColour(col::line);
    g.fillPath(axis, fit);
    g.setColour(col::ion);
    g.fillPath(half, fit);
    g.fillPath(edge, fit);
    g.setColour(col::ground);
    g.fillPath(poles, fit);
}
void draw::title(juce::Graphics &g, const juce::String &name) {
    logo(g, {18, 15, 15, 24});
    put(g, name, {42, 10, 170, 34}, Look::figures(25), col::text, juce::Justification::centredLeft);
}
