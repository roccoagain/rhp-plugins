#include "GraphView.h"

static constexpr float sensRange = 26; // dB from the middle line to the edge

GraphView::GraphView(DamperProcessor &pr) : p(pr) { level.fill(-120); }
float GraphView::xOf(float hz) const {
    const auto r = plot();
    return r.getX() + r.getWidth() * std::log2(hz / 20) / 10;
}
float GraphView::hzOf(float x) const {
    const auto r = plot();
    return juce::jlimit(20.f, 20000.f, 20 * std::exp2(10 * (x - r.getX()) / r.getWidth()));
}
float GraphView::yOf(float s) const {
    const auto r = plot();
    return juce::jlimit(r.getY(), r.getBottom(), r.getCentreY() - s / sensRange * r.getHeight() / 2);
}
float GraphView::dbOf(float y) const {
    const auto r = plot();
    return juce::jlimit(-24.f, 24.f, (r.getCentreY() - y) / (r.getHeight() / 2) * sensRange);
}
juce::Point<float> GraphView::nodeAt(int i) const {
    const auto b = p.bands()[(size_t)i];
    return {xOf(b.hz), yOf(damper::hasGain(b.type) ? b.db : 0)};
}
int GraphView::hit(juce::Point<float> at) const {
    int best = -1;
    float near = 16;
    const auto bands = p.bands();
    for (int i = 0; i < damper::maxBands; ++i)
        if (bands[(size_t)i].on)
            if (const float d = nodeAt(i).getDistanceFrom(at); d < near) {
                near = d;
                best = i;
            }
    return best;
}
void GraphView::select(int i) {
    chosen = i;
    if (onSelect)
        onSelect();
    repaint();
}
void GraphView::remove(int i) {
    if (i < 0)
        return;
    p.set(p.bandId(i, "on"), 0);
    const auto bands = p.bands();
    int next = -1;
    for (int k = 0; k < damper::maxBands; ++k)
        if (bands[(size_t)k].on) {
            next = k;
            if (k > i)
                break;
        }
    select(next);
}
void GraphView::mouseMove(const juce::MouseEvent &e) {
    over = hit(e.position);
    setMouseCursor(over >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}
void GraphView::mouseDown(const juce::MouseEvent &e) {
    held = hit(e.position);
    if (held < 0)
        return;
    select(held);
    grab = nodeAt(held) - e.position;
    for (auto *w : {"hz", "db"})
        p.state.getParameter(p.bandId(held, w))->beginChangeGesture();
}
void GraphView::mouseDrag(const juce::MouseEvent &e) {
    if (held < 0 || e.getDistanceFromDragStart() < 2)
        return;
    const auto to = e.position + grab;
    auto put = [this](const char *w, float v) {
        auto *q = p.state.getParameter(p.bandId(held, w));
        q->setValueNotifyingHost(q->convertTo0to1(v));
    };
    put("hz", hzOf(to.x));
    if (damper::hasGain(p.bands()[(size_t)held].type)) {
        const float d = dbOf(to.y);
        put("db", std::abs(d) < 0.7f ? 0 : d);
    }
}
void GraphView::mouseUp(const juce::MouseEvent &) {
    if (held >= 0)
        for (auto *w : {"hz", "db"})
            p.state.getParameter(p.bandId(held, w))->endChangeGesture();
    held = -1;
}
void GraphView::mouseDoubleClick(const juce::MouseEvent &e) {
    if (const int i = hit(e.position); i >= 0) {
        remove(i);
        return;
    }
    if (!plot().contains(e.position))
        return;
    const auto bands = p.bands();
    for (int i = 0; i < damper::maxBands; ++i)
        if (!bands[(size_t)i].on) {
            const auto step = p.step();
            p.set(p.bandId(i, "type"), damper::Bell);
            p.set(p.bandId(i, "hz"), hzOf(e.position.x));
            p.set(p.bandId(i, "db"), dbOf(e.position.y));
            p.set(p.bandId(i, "q"), 1);
            p.set(p.bandId(i, "focus"), 0);
            p.set(p.bandId(i, "on"), 1);
            select(i);
            return;
        }
}
void GraphView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w) {
    int i = hit(e.position);
    if (i < 0)
        i = chosen;
    if (i < 0)
        return;
    const auto t = juce::Time::getMillisecondCounter();
    const auto step = p.step(t - lastWheel > 500);
    lastWheel = t;
    p.set(p.bandId(i, "q"), juce::jlimit(0.2f, 8.f, p.bands()[(size_t)i].q * std::exp2(w.deltaY * 2)));
}
void GraphView::refresh() {
    for (size_t g = 0; g < level.size(); ++g) {
        const float l = p.view().level[g], c = p.view().cut[g];
        level[g] = l > level[g] ? l : std::max(l, level[g] - 1.2f);
        cut[g] += (c - cut[g]) * 0.6f;
        peak[g] = std::max(cut[g], peak[g] - 0.15f);
        shown.add(juce::jlimit(-84.f, 0.f, level[g]), 0.05f);
        shown.add(cut[g], 0.02f);
        shown.add(peak[g], 0.02f);
    }
    for (auto &b : p.bands())
        for (float v : {(float)b.on, (float)b.type, b.hz, b.db, b.q, b.focus})
            shown.add(v);
    if (shown.changed(chosen, over, held, p.value("maxcut")))
        repaint();
}
void GraphView::paint(juce::Graphics &g) {
    using J = juce::Justification;
    const auto r = plot();
    g.setFont(Look::text(12));
    for (float hz : {20.f, 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f, 20000.f}) {
        const float x = xOf(hz);
        if (hz > 20 && hz < 20000) { // no line at either end: it would box the graph in
            g.setColour(col::raised);
            g.drawVerticalLine((int)x, r.getY(), r.getBottom());
        }
        g.setColour(col::dim);
        g.drawText(hz >= 1000 ? juce::String(hz / 1000, 0) + "k" : juce::String(hz, 0), (int)x - 24,
                   (int)r.getBottom() + 3, 48, 16, J::centred);
    }
    // For cuts, dB from the top to the bottom. Room for whatever Max cut allows.
    const float cutRange = std::max(24.f, p.value("maxcut") * 10 / 9);
    for (int d = 0; (float)d < cutRange - 3; d += 6) { // cuts, on the right
        const float y = r.getY() + (float)d / cutRange * r.getHeight();
        if (d > 0) {
            g.setColour(col::raised);
            g.drawHorizontalLine((int)y, r.getX(), r.getRight());
        }
        g.setColour(col::raised.interpolatedWith(col::ion, 0.75f));
        g.drawText(d == 0 ? "0" : "-" + juce::String(d), (int)r.getRight() + 4, (int)y - (d == 0 ? 2 : 8), 32, 16,
                   J::left);
    }
    for (int s : {24, 12, 0, -12, -24}) { // sensitivity, on the left
        g.setColour(col::dim);
        g.drawText((s > 0 ? "+" : "") + juce::String(s), 0, (int)yOf((float)s) - 8, 31, 16, J::right);
    }
    g.saveState();
    g.reduceClipRegion(r.toNearestInt());
    auto x = [&](size_t i) { return r.getX() + r.getWidth() * (float)i / damper::gridSize; };

    juce::Path sound, edge; // edge: only the top of it
    sound.startNewSubPath(r.getBottomLeft());
    for (size_t i = 0; i < level.size(); ++i) {
        const juce::Point<float> q(x(i),
                                   juce::jmap(juce::jlimit(-84.f, 0.f, level[i]), -84.f, 0.f, r.getBottom(), r.getY()));
        sound.lineTo(q);
        if (i == 0)
            edge.startNewSubPath(q);
        else
            edge.lineTo(q);
    }
    sound.lineTo(r.getBottomRight());
    sound.closeSubPath();
    g.setGradientFill(juce::ColourGradient::vertical(col::soundFill, r.getY() + r.getHeight() * 0.3f,
                                                     col::soundFill.withAlpha(0.25f), r.getBottom()));
    g.fillPath(sound);
    g.setColour(col::soundLine);
    g.strokePath(edge, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved));

    juce::Path taken, held2, now;
    bool drawing = false;
    taken.startNewSubPath(r.getTopLeft());
    auto cy = [&](float c) { return r.getY() + c / cutRange * r.getHeight(); };
    for (size_t i = 0; i < cut.size(); ++i) {
        taken.lineTo(x(i), cy(cut[i]));
        if (i == 0)
            held2.startNewSubPath(x(i), cy(peak[i]));
        else
            held2.lineTo(x(i), cy(peak[i]));
        // The line itself shows only where something is being cut, down one side and up the other.
        const bool cutting = cut[i] >= 0.1f;
        if (cutting && !drawing)
            now.startNewSubPath(x(i > 0 ? i - 1 : 0), cy(i > 0 ? cut[i - 1] : 0));
        if (cutting || drawing)
            now.lineTo(x(i), cy(cut[i]));
        drawing = cutting;
    }
    taken.lineTo(r.getTopRight());
    taken.closeSubPath();
    g.setColour(col::ion.withAlpha(0.35f));
    g.fillPath(taken);
    g.setColour(col::ion);
    g.strokePath(now, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved));
    g.setColour(col::ion.withAlpha(0.3f));
    g.strokePath(held2, juce::PathStrokeType(1));

    const auto bands = p.bands();
    juce::Path sens;
    for (float px = r.getX(); px <= r.getRight(); px += 2) {
        const float y = r.getCentreY() - damper::sensitivityDb(bands, hzOf(px), -1) / sensRange * r.getHeight() / 2;
        if (px <= r.getX())
            sens.startNewSubPath(px, y);
        else
            sens.lineTo(px, y);
    }
    g.setColour(col::text);
    g.strokePath(sens, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved));
    g.restoreState();

    for (int i = 0; i < damper::maxBands; ++i)
        if (bands[(size_t)i].on) {
            const auto c = nodeAt(i);
            const bool on = i == chosen;
            const float s = i == over || i == held ? 11.f : 9.f;
            draw::node(g, juce::Rectangle<float>(2 * s, 2 * s).withCentre(c), juce::String(i + 1), on);
        }
}
