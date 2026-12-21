#include "Look.h"
#include "UIFonts.h"
using namespace draw;

juce::Path draw::box(juce::Rectangle<float> r) {
    juce::Path t;
    const float k = std::min({theme::cornerSize, r.getWidth() / 2, r.getHeight() / 2});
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
void draw::panel(juce::Graphics &g, juce::Rectangle<float> r) {
    const auto t = box(r.reduced(theme::lineWidth / 2));
    g.setColour(col::well);
    g.fillPath(t);
    g.setColour(col::line);
    g.strokePath(t, juce::PathStrokeType(theme::lineWidth));
}
void draw::glow(juce::Graphics &g, const juce::Path &t, juce::Colour k, float w) {
    for (auto [m, a] : {std::pair{5.f, 0.10f}, {2.6f, 0.20f}, {1.f, 1.f}}) {
        g.setColour(k.withMultipliedAlpha(a));
        g.strokePath(t, juce::PathStrokeType(w * m, juce::PathStrokeType::curved));
    }
}
void draw::segments(juce::Graphics &g, juce::Rectangle<float> r, float amount, juce::Colour k, float step) {
    juce::RectangleList<float> a, b;
    for (float x = r.getX(); x + step - 1.5f <= r.getRight() + 0.1f; x += step)
        ((x - r.getX()) < r.getWidth() * amount ? a : b).addWithoutMerging({x, r.getY(), step - 1.5f, r.getHeight()});
    g.setColour(col::raised);
    g.fillRectList(b);
    g.setColour(k);
    g.fillRectList(a);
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
    const auto none = juce::Colours::transparentBlack;
    for (auto [id, k] :
         std::initializer_list<std::pair<int, juce::Colour>>{{juce::Slider::textBoxTextColourId, col::text},
                                                             {juce::Slider::textBoxOutlineColourId, none},
                                                             {juce::Slider::textBoxBackgroundColourId, none},
                                                             {juce::ComboBox::textColourId, col::text},
                                                             {juce::ComboBox::backgroundColourId, well},
                                                             {juce::ComboBox::outlineColourId, none},
                                                             {juce::ComboBox::arrowColourId, dim},
                                                             {juce::PopupMenu::backgroundColourId, well},
                                                             {juce::PopupMenu::textColourId, col::text},
                                                             {juce::PopupMenu::headerTextColourId, dim},
                                                             {juce::PopupMenu::highlightedBackgroundColourId, ion},
                                                             {juce::PopupMenu::highlightedTextColourId, well},
                                                             {juce::TextButton::buttonColourId, well},
                                                             {juce::TextButton::buttonOnColourId, ion},
                                                             {juce::TextButton::textColourOffId, dim},
                                                             {juce::TextButton::textColourOnId, col::text},
                                                             {juce::Label::textColourId, col::text},
                                                             {juce::TextEditor::backgroundColourId, well},
                                                             {juce::TextEditor::textColourId, col::text},
                                                             {juce::TextEditor::focusedOutlineColourId, ion},
                                                             {juce::TooltipWindow::backgroundColourId, well},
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
    const float z = s.getMinimum() < 0 && s.getMaximum() > 0 ? (float)s.valueToProportionOfLength(0)
                    : s.getMaximum() == 0                    ? 1.f
                                                             : 0.f;
    const bool live = s.isMouseOverOrDragging() || s.hasKeyboardFocus(true);
    juce::Path lit, unlit;
    using namespace theme;
    constexpr int ticks = knobTicks;
    for (int i = 0; i <= ticks; ++i) {
        const float u = (float)i / ticks, b = a0 + u * (a1 - a0);
        const bool on = u >= std::min(z, pos) - 0.005f && u <= std::max(z, pos) + 0.005f;
        auto &t = on ? lit : unlit;
        t.startNewSubPath(c.getPointOnCircumference(rad - 1 - (i % knobLongEvery ? knobTick : knobLongTick), b));
        t.lineTo(c.getPointOnCircumference(rad - 1, b));
    }
    g.setColour(col::rule);
    g.strokePath(unlit, juce::PathStrokeType(knobTickWidth));
    g.setColour(col::ion);
    g.strokePath(lit, juce::PathStrokeType(knobLitWidth));
    const float gap = juce::jlimit(8.f, 13.f, rad * 0.36f), k = rad - gap;
    if (knobCircle) {
        g.setColour(col::well);
        g.fillEllipse(c.x - k, c.y - k, 2 * k, 2 * k);
        g.setColour(live ? col::ion : col::rule);
        g.drawEllipse(c.x - k, c.y - k, 2 * k, 2 * k, live ? 1.6f : 1.f);
    }
    juce::Path n;
    n.startNewSubPath(c.getPointOnCircumference(k * 0.3f, a));
    n.lineTo(c.getPointOnCircumference(rad - gap + 4, a));
    g.setColour(col::text);
    g.strokePath(n, juce::PathStrokeType(knobPointerWidth));
    g.fillEllipse(c.x - 1.5f, c.y - 1.5f, 3, 3);
}
void Look::drawLinearSlider(juce::Graphics &g, int x, int y, int w, int h, float pos, float, float,
                            juce::Slider::SliderStyle, juce::Slider &s) {
    const float cy = y + h / 2.f;
    const juce::Rectangle<float> bar((float)x, cy - theme::sliderHeight / 2, (float)w, theme::sliderHeight);
    if (theme::sliderSegment > 0)
        segments(g, bar, (pos - x) / (float)std::max(1, w), col::ion, theme::sliderSegment);
    else {
        g.setColour(col::rule);
        g.fillRect(bar);
        g.setColour(col::ion);
        g.fillRect(bar.withRight(pos));
    }
    g.setColour(col::text);
    g.fillRect(pos - theme::sliderHandleWidth / 2, cy - theme::sliderHandle / 2, theme::sliderHandleWidth,
               theme::sliderHandle);
    if (s.hasKeyboardFocus(true))
        g.drawRect(x - 4.f, cy - 12, w + 8.f, 24.f, 1.f);
}
void Look::drawButtonBackground(juce::Graphics &g, juce::Button &b, const juce::Colour &, bool over, bool down) {
    const auto t = box(b.getLocalBounds().toFloat().reduced(0.5f));
    const bool on = b.getToggleState();
    const float al = b.isEnabled() ? 1.f : 0.5f;
    const auto k = b.findColour(juce::TextButton::buttonOnColourId);
    g.setColour(b.findColour(juce::TextButton::buttonColourId).withMultipliedAlpha(al));
    g.fillPath(t);
    if (on || over || down) {
        g.setColour(k.withAlpha(down ? theme::downFill : on ? theme::onFill : theme::overFill));
        g.fillPath(t);
    }
    const bool focus = b.hasKeyboardFocus(true);
    g.setColour((focus || on ? k : col::line).withMultipliedAlpha(al));
    g.strokePath(t, juce::PathStrokeType(focus ? theme::focusWidth : theme::lineWidth));
}
void Look::drawComboBox(juce::Graphics &g, int w, int h, bool, int, int, int, int, juce::ComboBox &b) {
    const auto t = box(juce::Rectangle<float>(0, 0, (float)w, (float)h).reduced(0.5f));
    g.setColour(b.findColour(juce::ComboBox::backgroundColourId));
    g.fillPath(t);
    const bool f = b.hasKeyboardFocus(true);
    g.setColour(f || b.isMouseOver(true) ? col::ion : col::line);
    g.strokePath(t, juce::PathStrokeType(f ? theme::focusWidth : theme::lineWidth));
    const float x = w - 17.f, y = h / 2.f;
    juce::Path v;
    v.startNewSubPath(x - 4, y - 2);
    v.lineTo(x, y + 2);
    v.lineTo(x + 4, y - 2);
    g.setColour(col::dim);
    g.strokePath(v, juce::PathStrokeType(1.5f));
}
