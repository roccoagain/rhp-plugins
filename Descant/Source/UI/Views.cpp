#include "Views.h"
using J = juce::Justification;

// Middle C (60) is C3, as in Ableton Live.
juce::String noteName(int midi) {
    return keyNames()[midi - 12 * descant::floorDiv(midi, 12)] + juce::String(descant::floorDiv(midi, 12) - 2);
}
static float newest(const std::array<std::atomic<float>, descant::historySize> &line, int at) {
    return line[(size_t)((at + descant::historySize - 1) % descant::historySize)];
}

void RollView::refresh(int chosenVoice) {
    chosen = chosenVoice;
    const auto &v = p.view();
    const int at = v.at;
    float lo = 200, hi = 0;
    for (size_t i = 0; i < descant::historySize; ++i) {
        const auto from = ((size_t)at + i) % descant::historySize;
        auto take = [&](float n) {
            if (n > 0) {
                lo = std::min(lo, n);
                hi = std::max(hi, n);
            }
            return n;
        };
        lead[i] = take(v.lead[from]);
        for (size_t k = 0; k < descant::maxVoices; ++k)
            voice[k][i] = take(v.voice[k][from]);
    }
    if (hi > 0) { // follow the singing, never closer than 16 notes
        const float middle = (lo + hi) / 2, half = std::max(8.f, (hi - lo) / 2 + 2);
        low += (middle - half - low) * 0.15f;
        high += (middle + half - high) * 0.15f;
    }
    repaint();
}
void RollView::paint(juce::Graphics &g) {
    const float w = (float)getWidth(), h = (float)getHeight(), left = 36, row = h / (high - low);
    g.reduceClipRegion(getLocalBounds());
    const int key = juce::roundToInt(p.value("key")), scale = juce::roundToInt(p.value("scale"));
    const bool keyed = p.mode() == descant::InKey;
    for (int n = (int)low; n <= (int)high + 1; ++n) {
        const int pc = n - key - 12 * descant::floorDiv(n - key, 12);
        if (keyed && descant::inScale(n, key, scale)) {
            g.setColour(col::raised);
            g.fillRect(left, yOf((float)n + 0.42f), w - left, row * 0.84f);
        }
        const bool named = keyed ? pc == 0 : n % 12 == 0;
        if (named) {
            g.setColour(col::rule);
            g.fillRect(left, yOf((float)n), w - left, 1.f);
            draw::put(g, noteName(n), {0, yOf((float)n) - 8, left - 6, 16}, Look::figures(12), col::dim,
                      J::centredRight);
        }
    }
    auto line = [&](const std::array<float, descant::historySize> &notes, juce::Colour k, float width) {
        juce::Path path;
        float last = 0;
        for (size_t i = 0; i < notes.size(); ++i) {
            const float n = notes[i], x = left + (w - left) * (float)i / (float)(notes.size() - 1);
            if (n > 0) {
                if (last > 0)
                    path.lineTo(x, yOf(n));
                else
                    path.startNewSubPath(x, yOf(n));
            }
            last = n;
        }
        g.setColour(k);
        g.strokePath(path, juce::PathStrokeType(width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    for (int v = 0; v < descant::maxVoices; ++v)
        if (v != chosen)
            line(voice[(size_t)v], col::ion.withAlpha(0.5f), 1.6f);
    line(lead, col::sig, 2.4f);
    if (chosen >= 0)
        line(voice[(size_t)chosen], col::ion, 2.4f);
}

// Stage: quiet voices stand at the back (bottom), loud ones at the front (top).
static constexpr float quietest = -30, loudest = 6, square = 20;
juce::Point<float> StageView::spotOf(int v) const {
    const auto a = area();
    return {a.getCentreX() + a.getWidth() / 2 * p.value(p.voiceId(v, "pan")) / 100,
            a.getY() + a.getHeight() * (loudest - p.value(p.voiceId(v, "db"))) / (loudest - quietest)};
}
void StageView::paint(juce::Graphics &g) {
    const auto a = area();
    for (float db : {0.f, -12.f, -24.f}) {
        const float y = a.getY() + a.getHeight() * (loudest - db) / (loudest - quietest);
        g.setColour(col::raised);
        g.fillRect(a.getX(), y, a.getWidth(), 1.f);
        draw::put(g, juce::String((int)db) + (db == 0 ? " dB" : ""), {a.getX(), y - 15, 44, 14}, Look::figures(11),
                  col::dim, J::centredLeft);
    }
    g.setColour(col::rule);
    g.fillRect(a.getCentreX(), a.getY(), 1.f, a.getHeight());
    const juce::Rectangle<float> foot(a.getX(), a.getBottom() + 6, a.getWidth(), 18);
    draw::put(g, "Left", foot, Look::text(12), col::dim, J::centredLeft);
    draw::put(g, "Centre", foot, Look::text(12), col::dim);
    draw::put(g, "Right", foot, Look::text(12), col::dim, J::centredRight);
    auto one = [&](int v) {
        const auto r = juce::Rectangle<float>(square, square).withCentre(spotOf(v));
        const bool lit = v == chosen, singing = newest(p.view().voice[(size_t)v], p.view().at) > 0;
        g.setColour(lit ? col::ion : col::well);
        g.fillRect(r);
        g.setColour(lit || singing ? col::ion : col::line);
        g.drawRect(r, 1.5f);
        draw::put(g, juce::String(v + 1), r, Look::figures(13), lit ? col::ground : col::text);
    };
    for (int v = descant::maxVoices; --v >= 0;)
        if (p.inUse(v) && v != chosen)
            one(v);
    if (chosen >= 0 && p.inUse(chosen))
        one(chosen);
}
int StageView::hit(juce::Point<float> at) const {
    int best = -1;
    float near = 20;
    for (int v = 0; v < descant::maxVoices; ++v)
        if (p.inUse(v))
            if (const float d = spotOf(v).getDistanceFrom(at) - (v == chosen ? 4.f : 0.f); d < near) {
                near = d;
                best = v;
            }
    return best;
}
void StageView::mouseDown(const juce::MouseEvent &e) {
    held = hit(e.position);
    if (held < 0)
        return;
    choose(held);
    p.checkpoint();
    grab = spotOf(held) - e.position;
    for (auto *w : {"pan", "db"})
        p.state.getParameter(p.voiceId(held, w))->beginChangeGesture();
}
void StageView::mouseDrag(const juce::MouseEvent &e) {
    if (held < 0)
        return;
    const auto a = area();
    const auto at = e.position + grab;
    float pan = (at.x - a.getCentreX()) / (a.getWidth() / 2) * 100;
    if (std::abs(pan) < 4) // the centre is easy to find again
        pan = 0;
    const float db = loudest - (at.y - a.getY()) / a.getHeight() * (loudest - quietest);
    auto put = [&](const char *what, float v) {
        auto *q = p.state.getParameter(p.voiceId(held, what));
        q->setValueNotifyingHost(q->convertTo0to1(v));
    };
    put("pan", juce::jlimit(-100.f, 100.f, pan));
    put("db", juce::jlimit(quietest, loudest, db));
    repaint();
}
void StageView::mouseUp(const juce::MouseEvent &) {
    if (held >= 0)
        for (auto *w : {"pan", "db"})
            p.state.getParameter(p.voiceId(held, w))->endChangeGesture();
    held = -1;
}
void StageView::mouseDoubleClick(const juce::MouseEvent &e) {
    if (const int v = hit(e.position); v >= 0) {
        p.checkpoint();
        for (auto *w : {"pan", "db"})
            p.set(p.voiceId(v, w), w[0] == 'p' ? 0.f : -6.f);
    }
}

void VoiceTile::paint(juce::Graphics &g) {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    const bool on = p.inUse(index);
    g.setColour(chosen && on    ? col::ion.withAlpha(theme::onFill)
                : isMouseOver() ? col::ion.withAlpha(theme::overFill)
                                : col::well);
    g.fillPath(draw::box(r));
    g.setColour(hasKeyboardFocus(false) || (chosen && on) ? col::ion : on ? col::line : col::rule);
    g.strokePath(draw::box(r), juce::PathStrokeType(hasKeyboardFocus(false) ? theme::focusWidth : theme::lineWidth));
    draw::put(g, juce::String(index + 1), r.withWidth(26), Look::figures(16), on ? col::text : col::dim);
    auto words = r.withTrimmedLeft(28).withTrimmedRight(4);
    if (!on) {
        draw::put(g, "Add", words, Look::text(13), col::dim, J::centredLeft);
        return;
    }
    const auto mode = p.mode();
    juce::String what = "Your keys";
    if (mode == descant::InKey)
        what = stepNames()[juce::roundToInt(p.value(p.voiceId(index, "steps")))];
    else if (mode == descant::Exact) {
        const int n = juce::roundToInt(p.value(p.voiceId(index, "semis"))) - maxSemis;
        what = (n > 0 ? "+" : "") + juce::String(n) + " st";
    }
    draw::put(g, what, words.removeFromTop(words.getHeight() / 2).translated(0, 3), Look::text(13), col::text,
              J::centredLeft);
    const float n = newest(p.view().voice[(size_t)index], p.view().at);
    draw::put(g, n > 0 ? noteName(juce::roundToInt(n)) : juce::String("-"), words.translated(0, -2), Look::figures(13),
              n > 0 ? col::ion : col::dim, J::centredLeft);
}
