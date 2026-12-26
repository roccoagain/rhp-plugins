#include "CurveView.h"

namespace {
constexpr float axis = 50, ribbon = 22, pad = 9;
struct Clip {
    std::vector<Point> points;
    double width = 0;
    bool volume = false;
} clip; // in quarter notes, so it fits any length

double ratio(double semitones) { return std::pow(2.0, semitones / 12.0); }
juce::String lengthName(double q, double barSize) {
    if (q >= barSize - 1.0e-6 && std::abs(q / barSize - std::round(q / barSize)) < 1.0e-6) {
        const int n = juce::roundToInt(q / barSize);
        return juce::String(n) + (n == 1 ? " bar" : " bars");
    }
    if (q < 1 - 1.0e-6) {
        const int s = juce::roundToInt(q * 4);
        return s == 1 ? "1/16" : s == 2 ? "1/8" : s == 3 ? "3/16" : juce::String(q, 2);
    }
    return juce::String(juce::roundToInt(q)) + (std::abs(q - 1) < 1.0e-6 ? " beat" : " beats");
}
} // namespace

CurveView::CurveView(ClutchProcessor &pr, Tools &t, bool v) : p(pr), tools(t), volume(v) { refresh(); }

juce::Rectangle<float> CurveView::plot() const {
    return getLocalBounds().toFloat().withTrimmedLeft(axis).withTrimmedTop(volume ? 0 : ribbon).reduced(pad);
}

void CurveView::refresh() {
    // A drag finishes on the pattern it started on, even if the DAW picks another one meanwhile.
    if (const int r = p.revision, n = p.slot(); !dragging && (r != revision || n != slot)) {
        revision = r;
        slot = n;
        pattern = p.pattern(n);
        hover = {};
    }
    const auto &v = p.view();
    if (v.playing)
        shown.add((volume ? v.volumeAt : v.timeAt).load());
    for (auto *levels : {volume ? v.before : v.in, volume ? v.after : v.in})
        for (int i = 0; i < clutch::columns; ++i)
            shown.add(levels[i].load(std::memory_order_relaxed));
    for (auto &h : {hover, drag}) {
        shown.add((int)h.what);
        shown.add(h.index);
    }
    for (auto *id : {"time", "volume", "bypass"})
        shown.add(p.state.getRawParameterValue(id)->load());
    if (shown.changed(v.playing.load(), v.barQuarters.load(), revision, slot, dragging, from, to, wantedDepth, focused,
                      (int)tools.mode, tools.grid))
        repaint();
}
void CurveView::change() {
    if (!saved) {
        p.checkpoint();
        saved = true;
    }
    pattern.edited = true;
    p.setPattern(pattern, slot);
    revision = p.revision;
    repaint();
}
void CurveView::setBars(double b) {
    saved = false;
    (volume ? pattern.volumeBars : pattern.timeBars) = b;
    change();
}

// Snapping
double CurveView::snapX(double x, bool free) const {
    if (free || tools.grid <= 0)
        return x;
    const double cells = quarters() / tools.grid;
    return std::min(1.0, std::round(x * cells) / cells);
}
double CurveView::snapY(double y, double x, int i, bool free) const {
    if (free)
        return y;
    if (volume)
        return std::round(y * 20) / 20;
    double best = y, far = 1.0e9;
    const double pixel = depth() / (double)plot().getHeight();
    auto offer = [&](double v, double bonus) {
        if (v < -1.0e-9 || v > depth() + 1.0e-9)
            return;
        const double d = std::abs(v - y) - bonus * pixel;
        if (d < far) {
            far = d;
            best = std::clamp(v, 0.0, (double)depth());
        }
    };
    if (tools.grid > 0) {
        const double cells = quarters() / tools.grid;
        offer(std::round(y * cells) / cells, 2);
    }
    offer(0, 5);
    if (i > 0) // the end of a line: speeds that mean something, and every semitone in between
        if (const auto &a = curve().points[(size_t)i - 1]; x - a.x > 1.0e-6) {
            for (double s : {-2.0, -1.0, 0.0, 0.25, 0.5, 1.0, 2.0})
                offer(a.y + (x - a.x) * (1 - s), 4);
            for (int n = -24; n <= 24; ++n)
                offer(a.y + (x - a.x) * (1 - ratio(n)), 0);
        }
    return best;
}

// Finding what the mouse is on
CurveView::Hit CurveView::whatIsAt(juce::Point<float> m) const {
    if (tools.mode != Tools::Points)
        return {};
    const auto &pts = curve().points;
    Hit best;
    float far = 10;
    for (int i = 0; i < (int)pts.size(); ++i)
        if (const float d = at(pts[(size_t)i].x, pts[(size_t)i].y).getDistanceFrom(m); d < far) {
            far = d;
            best = {Over::Dot, i};
        }
    if (best.index >= 0)
        return best;
    for (int i = 0; i + 1 < (int)pts.size(); ++i) {
        const auto &a = pts[(size_t)i], &b = pts[(size_t)i + 1];
        const float ya = toY(a.y), yb = toY(b.y);
        if (b.x - a.x < 1.0e-9) {
            if (std::abs(m.x - toX(a.x)) < 6 && m.y > std::min(ya, yb) && m.y < std::max(ya, yb))
                return {Over::Jump, i};
        } else if (m.x >= toX(a.x) && m.x <= toX(b.x)) {
            const double x = fromX(m.x);
            const float y = toY(curve().valueAt(x));
            const float slope = std::abs(toY(curve().valueAt(std::min(b.x, x + 0.002))) -
                                         toY(curve().valueAt(std::max(a.x, x - 0.002)))) /
                                (0.004f * plot().getWidth());
            if (std::abs(m.y - y) < 8 * std::sqrt(1 + slope * slope))
                return {Over::Line, i};
        }
    }
    return {};
}
juce::String CurveView::speedName(double s, double back) {
    auto near = [](double a, double b) { return std::abs(a - b) < 0.012; };
    if (near(s, 1))
        return back < 1.0e-6 ? "Live" : back < 0.24 ? "Late" : "Repeat";
    if (std::abs(s) < 0.02)
        return "Stopped";
    if (near(s, -1))
        return "Reverse";
    if (near(s, 0.5))
        return juce::String::fromUTF8("\xc2\xbd speed");
    if (near(s, 0.25))
        return juce::String::fromUTF8("\xc2\xbc speed");
    if (near(s, 2))
        return juce::String::fromUTF8("2\xc3\x97 speed");
    if (s > 0.24 && s < 4.1) {
        const double n = 12 * std::log2(s);
        if (std::abs(n - std::round(n)) < 0.06)
            return (n > 0 ? "+" : "") + juce::String(juce::roundToInt(n)) + " st";
    }
    return (s < 0 ? "Reverse " : "") + juce::String(std::abs(s), std::abs(s) < 10 ? 1 : 0) +
           juce::String::fromUTF8("\xc3\x97");
}
void CurveView::describe(Hit h) {
    const auto &pts = curve().points;
    juce::String s;
    if (tools.mode == Tools::Paint)
        s = volume ? "Drag to paint volume steps, one per grid square."
                   : "Drag to paint steps, one per grid square. Lower repeats older sound. The top is live.";
    else if (tools.mode == Tools::Select)
        s = "Drag across a part, then use Copy, Paste, Mirror, Flip, Repeat or Clear above.";
    else if (h.what == Over::Dot)
        s = juce::String("Drag to move. Double-click to delete. Hold ") + ui::commandKey +
            " to ignore the grid, Shift to move only up and down.";
    else if (h.what == Over::Jump)
        s = "A jump. Drag it left or right.";
    else if (h.what == Over::Line) {
        const auto &a = pts[(size_t)h.index], &b = pts[(size_t)h.index + 1];
        const bool flat = std::abs(a.y - b.y) < 1.0e-9;
        if (!volume) {
            const double avg = (b.y - a.y) / (b.x - a.x);
            auto name = [&](double u) { return speedName(1 - avg * shape::slopeAt(u, a.bend), a.y * quarters()); };
            s = a.bend == 0 ? name(0) + ". " : name(0) + " to " + name(1) + ". ";
        }
        s += flat ? "Drag up or down to move it. Click to add a point."
                  : "Drag up or down to bend it. Click to add a point.";
        if (!volume)
            s += " Right-click to choose a speed.";
    } else
        s = volume
                ? "Click to add a point. The top is full volume, the bottom is silent."
                : "Click to add a point. Flat plays normally, down is slower, steeply down is reverse, up is faster.";
    help(*this, s);
}
void CurveView::mouseMove(const juce::MouseEvent &e) {
    hover = whatIsAt(e.position);
    describe(hover);
    setMouseCursor(hover.what == Over::Jump   ? juce::MouseCursor::LeftRightResizeCursor
                   : hover.what == Over::Line ? juce::MouseCursor::UpDownResizeCursor
                   : hover.what == Over::Dot  ? juce::MouseCursor::PointingHandCursor
                                              : juce::MouseCursor::CrosshairCursor);
}
void CurveView::mouseExit(const juce::MouseEvent &) {
    if (!dragging)
        hover = {};
}

// Drawing on it
void CurveView::mouseDown(const juce::MouseEvent &e) {
    refresh();
    if (onFocus)
        onFocus();
    saved = moved = false;
    start = e.position;
    before = curve();
    drag = whatIsAt(e.position);
    if (e.mods.isPopupMenu()) {
        drag = {};
        showMenu(whatIsAt(e.position), e.position);
        return;
    }
    dragging = true;
    if (tools.mode == Tools::Select) {
        anchor = snapX(fromX(e.position.x), e.mods.isCommandDown());
        from = to = 0;
        return;
    }
    if (tools.mode == Tools::Paint) {
        lastPaint = -1;
        paintStep(e);
        return;
    }
    if (e.getNumberOfClicks() == 1)
        justAdded = false;
    if (drag.what == Over::Nothing && (int)curve().points.size() < shape::maxPoints && e.getNumberOfClicks() == 1) {
        const bool free = e.mods.isCommandDown();
        const double x = snapX(fromX(e.position.x), free);
        const int i = curve().segmentAt(x);
        if (i < 0 || x <= curve().points[(size_t)i].x || x >= curve().points[(size_t)i + 1].x) {
            dragging = false;
            return;
        }
        auto &pts = curve().points;
        pts[(size_t)i].bend = 0;
        pts.insert(pts.begin() + i + 1, Point{x, fromY(e.position.y), 0});
        pts[(size_t)i + 1].y = snapY(fromY(e.position.y), x, i + 1, free);
        drag = {Over::Dot, i + 1};
        before = curve();
        justAdded = true;
        change();
    }
}
void CurveView::mouseDrag(const juce::MouseEvent &e) {
    if (!dragging)
        return;
    const bool free = e.mods.isCommandDown();
    if (!moved && e.position.getDistanceFrom(start) < 3)
        return;
    moved = true;
    if (tools.mode == Tools::Select) {
        const double x = snapX(fromX(e.position.x), free);
        from = std::min(x, anchor);
        to = std::max(x, anchor);
        repaint();
        return;
    }
    if (tools.mode == Tools::Paint) {
        paintStep(e);
        return;
    }
    if (drag.what == Over::Nothing)
        return;

    auto &pts = curve().points;
    const auto i = (size_t)drag.index, last = pts.size() - 1;
    if (drag.what == Over::Dot) {
        if (i > 0 && i < last && !e.mods.isShiftDown())
            pts[i].x = std::clamp(snapX(fromX(e.position.x), free), pts[i - 1].x, pts[i + 1].x);
        pts[i].y = snapY(fromY(e.position.y), pts[i].x, (int)i, free);
    } else if (drag.what == Over::Jump) {
        const double lo = i > 0 ? pts[i - 1].x : 0, hi = i + 2 <= last ? pts[i + 2].x : 1;
        pts[i].x = pts[i + 1].x = std::clamp(snapX(fromX(e.position.x), free), lo, hi);
    } else if (const auto &a = before.points[i], &b = before.points[i + 1]; std::abs(a.y - b.y) < 1.0e-9) {
        const double y =
            snapY(std::clamp(a.y + fromY(e.position.y) - fromY(start.y), 0.0, (double)depth()), a.x, -1, free);
        pts[i].y = pts[i + 1].y = y;
    } else {
        const double up = (start.y - e.position.y) / 160.0, way = (b.y > a.y) == volume ? -1 : 1,
                     bend = std::clamp(a.bend + up * way, -1.0, 1.0);
        pts[i].bend = !free && std::abs(bend) < 0.02 ? 0 : bend;
    }
    change();
}
void CurveView::mouseUp(const juce::MouseEvent &e) {
    if (dragging && !moved && tools.mode == Tools::Points && drag.what == Over::Line && e.getNumberOfClicks() == 1 &&
        (int)curve().points.size() < shape::maxPoints) { // a click on the line adds a point without changing the sound
        const double x = snapX(fromX(e.position.x), e.mods.isCommandDown());
        const auto i = (size_t)drag.index;
        auto &c = curve();
        if (const auto a = c.points[i], b = c.points[i + 1]; x > a.x + 1.0e-6 && x < b.x - 1.0e-6) {
            const double u = (x - a.x) / (b.x - a.x), y = c.valueAt(x);
            c.points[i].bend = a.bend * u;
            c.points.insert(c.points.begin() + (long)i + 1, Point{x, y, a.bend * (1 - u)});
            justAdded = true;
            change();
        }
    }
    dragging = false;
    saved = false;
    hover = whatIsAt(e.position);
}
void CurveView::mouseDoubleClick(const juce::MouseEvent &e) {
    if (tools.mode != Tools::Points || justAdded)
        return; // the first click of the pair added this point: keep it
    const auto h = whatIsAt(e.position);
    auto &pts = curve().points;
    if (h.what != Over::Dot || h.index <= 0 || h.index >= (int)pts.size() - 1)
        return;
    saved = false;
    pts.erase(pts.begin() + h.index);
    change();
    dragging = false;
    hover = {};
}
void CurveView::paintStep(const juce::MouseEvent &e) {
    const double cells = quarters() / (tools.grid > 0 ? tools.grid : 0.25),
                 now = std::min(std::floor(fromX(e.position.x) * cells), std::ceil(cells) - 1),
                 y = snapY(fromY(e.position.y), 0, -1, e.mods.isCommandDown());
    const double a = lastPaint < 0 ? now : std::min(lastPaint, now),
                 b = lastPaint < 0 ? now : std::max(lastPaint, now); // fast drags skip squares
    for (double c = a; c <= b; ++c)
        if (c == now || c != lastPaint) {
            const double x0 = c / cells, x1 = std::min(1.0, (c + 1) / cells);
            curve().replace(x0, x1, {{x0, y, 0}, {x1, y, 0}});
        }
    lastPaint = now;
    change();
}

// Right-click
void CurveView::setSpeed(int i, double speed) {
    auto &pts = curve().points;
    const auto k = (size_t)i;
    auto a = pts[k];
    const auto b = pts[k + 1];
    const double w = b.x - a.x;
    a.y = std::clamp(std::max(a.y, w * (speed - 1)), 0.0, shape::maxBack); // faster than live needs a head start
    const double end = a.y + w * (1 - speed); // what follows stays where it was, so nothing after this part changes
    curve().replace(a.x, b.x, {{a.x, a.y, 0}, {b.x, std::clamp(end, 0.0, shape::maxBack), 0}});
    saved = false;
    change();
}
void CurveView::showMenu(Hit h, juce::Point<float> pos) {
    juce::PopupMenu m;
    const auto &pts = curve().points;
    const int i = h.what == Over::Line ? h.index : h.what == Over::Nothing ? curve().segmentAt(fromX(pos.x)) : -1;
    auto safe = juce::Component::SafePointer<CurveView>(this);
    // The DAW can pick another pattern while the menu is open, and then the choice is no longer about this one.
    auto edit = [safe, n = slot](std::function<void(Curve &)> f) {
        return [safe, n, f] {
            if (safe && safe->slot == n) {
                safe->saved = false;
                f(safe->curve());
                safe->change();
            }
        };
    };
    if (h.what == Over::Dot && h.index > 0 && h.index < (int)pts.size() - 1)
        m.addItem("Delete point", edit([n = h.index](Curve &c) {
                      if (n < (int)c.points.size())
                          c.points.erase(c.points.begin() + n);
                  }));
    if (i >= 0) {
        if (!volume) {
            m.addSectionHeader("Speed of this part");
            auto speed = [&](juce::PopupMenu &menu, const juce::String &name, double s) {
                menu.addItem(name, [safe, n = slot, i, s] {
                    if (safe && safe->slot == n && i + 1 < (int)safe->curve().points.size())
                        safe->setSpeed(i, s);
                });
            };
            for (auto [n, s] : std::initializer_list<std::pair<const char *, double>>{{"Normal", 1},
                                                                                      {"Half speed", 0.5},
                                                                                      {"Quarter speed", 0.25},
                                                                                      {"Double speed", 2},
                                                                                      {"Stopped", 0},
                                                                                      {"Reverse", -1},
                                                                                      {"Reverse, half speed", -0.5}})
                speed(m, n, s);
            juce::PopupMenu up, down;
            for (int n = 1; n <= 12; ++n) {
                speed(up, "+" + juce::String(n) + " semitones", ratio(n));
                speed(down, "-" + juce::String(n) + " semitones", ratio(-n));
            }
            m.addSubMenu("Pitch up", up);
            m.addSubMenu("Pitch down", down);
            m.addItem("Tape stop", edit([i](Curve &c) {
                          if (i + 1 >= (int)c.points.size())
                              return;
                          const auto a = c.points[(size_t)i], b = c.points[(size_t)i + 1];
                          c.replace(a.x, b.x,
                                    {{a.x, a.y, 0.3}, {b.x, std::min(shape::maxBack, a.y + (b.x - a.x) * 0.31674), 0}});
                      }));
        }
        m.addSectionHeader("Shape of this part");
        m.addItem("Straight", edit([i](Curve &c) {
                      if (i < (int)c.points.size())
                          c.points[(size_t)i].bend = 0;
                  }));
        m.addItem("Step", edit([i](Curve &c) {
                      if (i + 1 >= (int)c.points.size())
                          return;
                      const auto a = c.points[(size_t)i], b = c.points[(size_t)i + 1];
                      c.replace(a.x, b.x, {{a.x, a.y, 0}, {b.x, a.y, 0}});
                  }));
        m.addItem("S-curve", edit([i](Curve &c) {
                      if (i + 1 >= (int)c.points.size())
                          return;
                      const auto a = c.points[(size_t)i], b = c.points[(size_t)i + 1];
                      c.replace(a.x, b.x, {{a.x, a.y, 0.25}, {(a.x + b.x) / 2, (a.y + b.y) / 2, -0.25}, {b.x, b.y, 0}});
                  }));
    }
    m.setLookAndFeel(&getLookAndFeel());
    if (m.getNumItems() > 0)
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition());
}

// Toolbar
void CurveView::copy() {
    const double a = hasSelection() ? from : 0, b = hasSelection() ? to : 1, q = quarters();
    clip = {curve().slice(a, b), (b - a) * q, volume};
    for (auto &k : clip.points) {
        k.x = (k.x - a) * q;
        if (!volume)
            k.y *= q;
    }
}
void CurveView::paste() {
    if (clip.points.empty() || clip.volume != volume)
        return;
    const double at = hasSelection() ? from : 0, q = quarters(), end = std::min(1.0, at + clip.width / q);
    Curve c;
    for (auto k : clip.points) {
        k.x = at + k.x / q;
        if (!volume)
            k.y = std::min(shape::maxBack, k.y / q);
        c.points.push_back(k);
    }
    saved = false;
    curve().replace(at, end, c.slice(at, end));
    change();
    from = at;
    to = end;
}
void CurveView::mirror() {
    saved = false;
    curve().mirror(hasSelection() ? from : 0, hasSelection() ? to : 1);
    change();
}
void CurveView::flip() {
    saved = false;
    curve().flip(hasSelection() ? from : 0, hasSelection() ? to : 1, volume);
    change();
}
void CurveView::repeat() {
    saved = false;
    if (hasSelection())
        curve().repeatToEnd(from, to);
    else
        curve().twice(volume);
    change();
}
void CurveView::clear() {
    const double a = hasSelection() ? from : 0, b = hasSelection() ? to : 1, y = volume ? 1 : 0;
    saved = false;
    curve().replace(a, b, {{a, y, 0}, {b, y, 0}});
    change();
}

// Painting
std::vector<CurveView::Span> CurveView::spans() const {
    std::vector<Span> out;
    const auto &pts = curve().points;
    const double q = quarters();
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const auto &a = pts[i], &b = pts[i + 1];
        const double w = b.x - a.x;
        if (w < 1.0e-9)
            continue;
        const double avg = (b.y - a.y) / w, s0 = 1 - avg * shape::slopeAt(0, a.bend),
                     s1 = 1 - avg * shape::slopeAt(1, a.bend);
        const auto name = std::abs(a.bend) < 1.0e-5             ? speedName(s0, a.y * q)
                          : s1 < 0.06 && s1 > -0.06 && s0 > 0.8 ? juce::String("Tape stop")
                          : s1 < s0                             ? "Slowing"
                                                                : "Speeding up";
        const bool joined = !out.empty() && i > 0 && pts[i - 1].x < a.x;
        if (!out.empty() && out.back().text == name)
            out.back().x1 = b.x;
        else
            out.push_back({a.x, b.x, name, s0, s1, joined});
    }
    // Curves made of many short lines get one name for the whole movement.
    const auto font = Look::text(12);
    const double wide = plot().getWidth();
    auto fits = [&](const Span &s) {
        return (s.x1 - s.x0) * wide > juce::GlyphArrangement::getStringWidth(font, s.text) + 6;
    };
    std::vector<Span> merged;
    for (size_t i = 0; i < out.size();) {
        size_t j = i + 1;
        while (j < out.size() && out[j].joined && !fits(out[j]) && !fits(out[i]))
            ++j;
        if (j - i < 3) {
            merged.push_back(out[i++]);
            continue;
        }
        Span s = out[i];
        s.x1 = out[j - 1].x1;
        bool up = true, down = true, neg = false, pos = false;
        for (size_t k = i; k < j; ++k) {
            if (k > i) {
                up &= out[k].s0 >= out[k - 1].s0 - 1.0e-6;
                down &= out[k].s0 <= out[k - 1].s0 + 1.0e-6;
            }
            neg |= out[k].s0 < -0.01;
            pos |= out[k].s0 > 0.01;
        }
        s.text = neg && pos ? "Scratch" : neg ? "Rewind" : down ? "Slowing" : up ? "Speeding up" : "Drifting";
        merged.push_back(s);
        i = j;
    }
    return merged;
}
void CurveView::drawLabels(juce::Graphics &g) const {
    const auto r = plot();
    const float y = 3;
    g.setFont(Look::text(12));
    for (auto &s : spans()) {
        const auto b = juce::Rectangle<float>(toX(s.x0) + 1, y, toX(s.x1) - toX(s.x0) - 2, ribbon - 4);
        const bool quiet = s.text == "Live";
        g.setColour(quiet ? col::raised : col::ion.withAlpha(0.2f));
        g.fillRoundedRectangle(b, 3);
        if (b.getWidth() > juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), s.text) + 4) {
            g.setColour(quiet ? col::dim : col::text);
            g.drawText(s.text, b, juce::Justification::centred, false);
        }
    }
    juce::ignoreUnused(r);
}
void CurveView::drawGrid(juce::Graphics &g) const {
    const auto r = plot();
    const double q = quarters(), bar = p.view().barQuarters;
    if (tools.grid > 0 && q / tools.grid <= 128) {
        g.setColour(col::rule.withAlpha(0.35f));
        for (double x = tools.grid; x < q - 1.0e-6; x += tools.grid)
            g.fillRect(toX(x / q), r.getY(), 1.f, r.getHeight());
    }
    for (double x = 1; x < q - 1.0e-6; x += 1) { // no line at either end: it would box the graph in
        const bool strong = std::abs(std::remainder(x, bar)) < 1.0e-6;
        g.setColour(col::rule.withAlpha(strong ? 1.f : 0.75f));
        g.fillRect(toX(x / q), r.getY(), 1.f, r.getHeight());
    }
    g.setFont(Look::text(12));
    auto label = [&](double y, const juce::String &s) {
        g.setColour(col::rule.withAlpha(0.6f));
        g.fillRect(r.getX(), toY(y), r.getWidth(), 1.f);
        g.setColour(focused ? col::text : col::dim);
        g.drawText(s, juce::Rectangle<float>(0, toY(y) - 8, axis - 2, 16), juce::Justification::centredRight, false);
    };
    if (volume)
        for (int v : {0, 25, 50, 75, 100})
            label(v / 100.0, juce::String(v) + " %");
    else {
        const double total = q * depth(), step = total <= 1    ? 0.25
                                                 : total <= 2  ? 0.5
                                                 : total <= 4  ? 1
                                                 : total <= 8  ? 2
                                                 : total <= 16 ? 4
                                                               : 8;
        label(0, "Live");
        for (double b = step; b <= total + 1.0e-6; b += step)
            label(b / q, lengthName(b, bar));
    }
}
void CurveView::drawWave(juce::Graphics &g) const {
    const auto r = plot();
    const auto &v = p.view();
    const float w = r.getWidth() / clutch::columns;
    float top = 0.02f;
    for (auto &a : volume ? v.before : v.in)
        top = std::max(top, a.load(std::memory_order_relaxed));
    auto x = [&](int i) { return r.getX() + ((float)i + 0.5f) * w; };
    if (!volume) { // the same above and below the middle
        auto half = [&](int i) { return v.in[i] / top * r.getHeight() * 0.45f; };
        g.setColour(col::text.withAlpha(0.18f));
        g.fillPath(draw::band(
            clutch::columns, x, [&](int i) { return r.getCentreY() + half(i); },
            [&](int i) { return r.getCentreY() - half(i); }));
        return;
    }
    auto fill = [&](const std::atomic<float> *level, float alpha) {
        g.setColour(col::text.withAlpha(alpha));
        g.fillPath(draw::band(
            clutch::columns, x, [&](int) { return r.getBottom(); },
            [&](int i) { return r.getBottom() - level[i] / top * r.getHeight(); }));
    };
    fill(v.before, 0.15f);
    fill(v.after, 0.43f);
}
void CurveView::drawCurve(juce::Graphics &g) const {
    const auto r = plot();
    const auto &pts = curve().points;
    const float zero = toY(0);
    // The curve that Copy, Paste and the rest work on is at full strength, the other one softer.
    const auto pink = focused ? col::ion : col::ground.interpolatedWith(col::ion, 0.6f);
    juce::Path line, jumps, area;
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const auto &a = pts[i], &b = pts[i + 1];
        const auto pa = at(a.x, a.y);
        auto pb = at(b.x, b.y);
        if (std::abs(pa.y - pb.y) < 0.05f)
            pb.y = pa.y;
        if (b.x - a.x < 1.0e-9) {
            if (pa != pb) {
                jumps.startNewSubPath(pa);
                jumps.lineTo(pb);
            }
            continue;
        }
        line.startNewSubPath(pa);
        area.startNewSubPath(pa.x, zero);
        area.lineTo(pa);
        const int n = a.bend == 0 ? 1 : std::max(2, (int)((pb.x - pa.x) / 3));
        for (int k = 1; k <= n; ++k) {
            const double u = (double)k / n;
            const auto q = at(a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * shape::at(u, a.bend));
            line.lineTo(q);
            area.lineTo(q);
        }
        area.lineTo(pb.x, zero);
        area.closeSubPath();
    }
    g.setColour(col::ion.withAlpha(0.13f));
    g.fillPath(area);
    const float dash[]{3, 4};
    juce::Path dotted;
    juce::PathStrokeType(1.2f).createDashedStroke(dotted, jumps, dash, 2);
    g.setColour(pink.withAlpha(0.8f));
    g.fillPath(dotted);
    if (hover.what == Over::Jump && hover.index + 1 < (int)pts.size()) {
        const auto &a = pts[(size_t)hover.index], &b = pts[(size_t)hover.index + 1];
        g.drawLine({at(a.x, a.y), at(b.x, b.y)}, 2.5f);
    }
    for (auto [w, a] : {std::pair{6.f, 0.16f}, {2.f, 1.f}}) {
        g.setColour(pink.withAlpha(a));
        g.strokePath(line, juce::PathStrokeType(w, juce::PathStrokeType::curved));
    }
    if (hover.what == Over::Line && hover.index + 1 < (int)pts.size()) {
        const auto &a = pts[(size_t)hover.index], &b = pts[(size_t)hover.index + 1];
        juce::Path h;
        h.startNewSubPath(at(a.x, a.y));
        for (int k = 1; k <= 24; ++k)
            h.lineTo(at(a.x + (b.x - a.x) * k / 24, a.y + (b.y - a.y) * shape::at(k / 24.0, a.bend)));
        g.setColour(col::text);
        g.strokePath(h, juce::PathStrokeType(2.5f));
    }
    // Dense curves keep small dots so the line stays readable.
    const float size = tools.mode != Tools::Points ? 0.f : pts.size() > 60 ? 4.f : pts.size() > 30 ? 5.f : 7.f;
    for (int i = 0; i < (int)pts.size() && size > 0; ++i) {
        const bool on = (hover == Hit{Over::Dot, i}) || (dragging && drag == Hit{Over::Dot, i});
        const float d = on ? 11 : size;
        const auto b = juce::Rectangle<float>(d, d).withCentre(at(pts[(size_t)i].x, pts[(size_t)i].y));
        g.setColour(on ? col::ion : col::ground);
        g.fillRoundedRectangle(b, 2);
        g.setColour(focused ? col::text : col::dim);
        g.drawRoundedRectangle(b, 2, 1.3f);
    }
    juce::ignoreUnused(r);
}
void CurveView::paint(juce::Graphics &g) {
    const auto r = plot();
    const bool on = p.state.getRawParameterValue(volume ? "volume" : "time")->load() > 0.5f &&
                    p.state.getRawParameterValue("bypass")->load() < 0.5f;
    if (!volume)
        drawLabels(g);
    g.setColour(col::ground);
    g.fillRect(r.expanded(pad));
    if (hasSelection()) {
        const auto s = r.expanded(0, pad - 1).withLeft(toX(from)).withRight(toX(to));
        g.setColour(col::text.withAlpha(0.14f));
        g.fillRect(s);
        g.setColour(col::text);
        g.fillRect(s.withWidth(1.f));
        g.fillRect(s.withLeft(s.getRight() - 1));
    }
    drawGrid(g);
    drawWave(g);
    drawCurve(g);
    if (const auto &v = p.view(); v.playing) {
        const double x = volume ? v.volumeAt : v.timeAt;
        g.setColour(col::text);
        g.fillRect(toX(x) - 0.75f, r.getY() - pad + 1, 1.5f, r.getHeight() + 2 * pad - 2);
        if (on)
            g.fillEllipse(juce::Rectangle<float>(10, 10).withCentre(at(x, curve().valueAt(x))));
    }
    if (!on) {
        g.setColour(col::ground.withAlpha(0.6f));
        g.fillRect(r.expanded(pad - 1));
        g.setColour(col::text);
        g.setFont(Look::text(15, true));
        g.drawText(p.state.getRawParameterValue("bypass")->load() > 0.5f ? "Bypassed"
                   : volume                                              ? "Volume is off"
                                                                         : "Time is off",
                   r, juce::Justification::centred);
    }
}
