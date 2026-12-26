#include "PluginEditor.h"
#include <Dial.h>
#include <Notes.h>

// Both tabs have the same shape: a circle, numbers under it, two thin bars along the bottom.
static const juce::Point<float> centre{202, 208};
static const juce::Rectangle<float> strips{18, 482, 368, 22};
constexpr int hitsShown = 200; // two seconds

// A thin bar with its label to the left.
static void strip(juce::Graphics &g, int row, const char *name, float labelWidth, float amount, juce::Colour k) {
    const auto r = strips.withHeight(6).translated(0, (float)row * 16);
    ::draw::put(g, name, r.withWidth(labelWidth).expanded(0, 6), Look::text(12.5f), col::dim,
                juce::Justification::centredLeft);
    ::draw::segments(g, r.withTrimmedLeft(labelWidth), amount, k, 4);
}

juce::String TelemetryEditor::keyName(int key, bool minor) {
    return key < 0 ? juce::String("--") : juce::String(dsp::keyNames[(size_t)key]) + (minor ? " minor" : " major");
}
juce::String TelemetryEditor::camelot(int key, bool minor) {
    // Up a fifth is one step round the wheel. A minor is 8A and C major is 8B.
    const int fifths = ((minor ? key - 9 : key) * 7 % 12 + 12) % 12;
    return juce::String((7 + fifths) % 12 + 1) + (minor ? "A" : "B");
}

TelemetryEditor::TelemetryEditor(TelemetryProcessor &pr) : Window(pr, 404, 520), p(pr) {
    help(restart,
         "Clears the loudness readings and starts measuring again. Playing the song from the top does this by itself.");
    restart.onClick = [this] {
        p.meter.restart();
        tick();
    };
    add({&restart});
    help(tabs[0], "Loudness, peaks and the level right now.");
    help(tabs[1], "The key and tempo. They follow the music by themselves.");
    for (int i = 0; i < 2; ++i) {
        body.addAndMakeVisible(tabs[i]);
        tabs[i].onClick = [this, i] { show(i); };
    }
    show(p.tab);
    seen = p.meter.next;
    open();
    startTimerHz(30);
}
void TelemetryEditor::layout() {
    tabs[0].setBounds(W - 184, 12, 78, 30);
    tabs[1].setBounds(W - 102, 12, 86, 30);
    // Inside the dial, under the reading it clears.
    restart.setBounds((int)centre.x - 32, (int)centre.y + 38, 64, 22);
}
void TelemetryEditor::show(int tab) {
    p.tab = tab;
    for (int i = 0; i < 2; ++i)
        tabs[i].setToggleState(i == tab, juce::dontSendNotification);
    restart.setVisible(tab == 0); // key and tempo need no restart
    body.repaint();
}
void TelemetryEditor::tick() {
    // The bars take the highest of every step since the last frame, so no peak is missed.
    const int now = p.meter.next, fresh = std::min((now - seen + Meter::kept) % Meter::kept, 30);
    seen = now;
    for (int c = 0; c < 2; ++c) {
        bars[c] *= 0.9f;
        for (int i = 0; i < fresh; ++i)
            bars[c] = std::max(bars[c], p.meter.step(i, c));
    }
    if (p.tab == 0) {
        const auto &m = p.meter;
        for (int i = 0; i < Meter::shown; ++i)
            for (int k = 0; k < 2; ++k)
                shown.add(m.step(i, k), 1e-4f);
        for (auto *v : {&m.integrated, &m.shortTerm, &m.momentary, &m.maxShort, &m.maxMomentary, &m.peak})
            shown.add(*v, 0.01f);
        for (float b : bars)
            shown.add(juce::Decibels::gainToDecibels(b), 0.1f);
    } else {
        const auto &l = p.analyser;
        for (auto &n : l.notes)
            shown.add(n, 0.002f);
        for (int i = 0; i < hitsShown; ++i)
            shown.add(l.hit(i), 0.01f);
        for (auto *v : {&l.bpm, &l.keySure, &l.bpmSure})
            shown.add(*v, 0.005f);
        for (bool b : {l.minor.load(), l.heard >= l.keyWait, l.heard >= l.bpmWait})
            shown.add(b);
        shown.add(l.key);
        shown.add(l.runnerUp);
    }
    if (shown.changed(p.tab))
        body.repaint();
}
void TelemetryEditor::draw(juce::Graphics &g) {
    ::draw::title(g, "Telemetry");
    if (p.tab == 0)
        drawLoudness(g);
    else
        drawKey(g);
}
void TelemetryEditor::drawLoudness(juce::Graphics &g) const {
    using namespace ::draw;
    const auto &m = p.meter;
    const float whole = m.integrated, peak = m.peak;
    const auto c = centre;
    const float mid = 118, amp = 28;
    g.setColour(col::rule);
    ticks(g, c, mid - amp - 4, 120, 10, 4, 9);
    // Quieter levels are drawn thicker than they are, so the ring has some body. Silence and full level stay the same.
    auto thick = [&](int i, int side) { return std::pow(std::min(1.f, m.step(i, side)), 0.6f); };
    levelDial(
        g, c, mid, amp, Meter::shown, [&](int i) { return thick(i, 0); }, [&](int i) { return thick(i, 1); }, col::ion);
    g.setColour(col::text);
    g.fillRoundedRectangle(c.x - 1, c.y - mid - amp - 4, 2.f, 2 * amp + 8, 1);
    put(g, levelText(whole), {c.x - 80, c.y - 46, 160, 54}, Look::figures(54), col::text);
    put(g, "LUFS", {c.x - 40, c.y + 11, 80, 17}, Look::text(13), col::dim);

    // Now on top and bigger, the whole song so far underneath.
    const juce::String values[]{
        levelText(m.shortTerm),    levelText(m.momentary),
        levelText(peak),           levelText(m.maxShort),
        levelText(m.maxMomentary), whole > -70 && peak > -70 ? juce::String(peak - whole, 1) : juce::String("--")};
    static const char *const names[]{"Short", "Momentary", "Peak", "Max short", "Max momentary", "Punch"};
    for (int i = 0; i < 6; ++i) {
        const bool top = i < 3;
        const juce::Rectangle<float> r(18 + (float)(i % 3) * 124, top ? 372.f : 426.f, 120, top ? 28.f : 22.f);
        put(g, values[i], r, Look::figures(top ? 26 : 18), i == 2 && peak > 0 ? col::ion : col::text);
        put(g, names[i], {r.getX(), r.getBottom(), r.getWidth(), 16}, Look::text(12.5f), col::dim);
    }
    for (int i = 0; i < 2; ++i)
        strip(g, i, i ? "R" : "L", 20, juce::jlimit(0.f, 1.f, (juce::Decibels::gainToDecibels(bars[i]) + 48) / 48),
              col::ion);
}
void TelemetryEditor::drawKey(juce::Graphics &g) const {
    using namespace ::draw;
    const auto &l = p.analyser;
    const int key = l.key;
    const bool minor = l.minor;
    const float bpm = l.bpm, heard = l.heard;
    const auto c = centre;
    // The ring: a bar for each note, a fifth apart, so the seven notes of a key sit side by side.
    const float inner = 88, outer = 128, round = 3;
    constexpr int steps[2][7]{{0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}};
    for (int i = 0; i < 12; ++i) {
        const int note = i * 7 % 12;
        const bool in = key >= 0 && std::ranges::find(steps[minor], (note - key + 12) % 12) != std::end(steps[minor]);
        const float turn = juce::MathConstants<float>::twoPi / 12, a = turn * (float)i;
        // Filled and then outlined in the same colour, which rounds the corners.
        auto wedge = [&](float to, juce::Colour k) {
            const float low = inner + round, high = std::max(low + 0.5f, to - round);
            const float wide = turn / 2 - (2 + round) / high, narrow = turn / 2 - (2 + round) / low;
            juce::Path w;
            w.addCentredArc(c.x, c.y, high, high, 0, a - wide, a + wide, true);
            w.addCentredArc(c.x, c.y, low, low, 0, a + narrow, a - narrow);
            w.closeSubPath();
            g.setColour(k);
            g.fillPath(w);
            g.strokePath(w, juce::PathStrokeType(2 * round, juce::PathStrokeType::curved));
        };
        wedge(outer, col::raised);
        if (const float level = l.notes[(size_t)note]; level > 0.03f)
            wedge(inner + (outer - inner) * level, note == key ? col::ion
                                                   : in        ? col::raised.interpolatedWith(col::ion, 0.7f)
                                                               : col::rule);
        put(g, dsp::keyNames[(size_t)note],
            juce::Rectangle<float>(34, 18).withCentre(c.getPointOnCircumference(outer + 15, a)),
            Look::text(14, note == key),
            note == key ? col::ion
            : in        ? col::text
                        : col::dim);
    }

    if (heard < l.keyWait || key < 0) {
        put(g, "--", {c.x - 80, c.y - 27, 160, 54}, Look::figures(54), col::dim);
        if (heard >= l.keyWait)
            put(g, "no clear key", {c.x - 80, c.y + 26, 160, 18}, Look::text(13), col::dim);
    } else {
        put(g, dsp::keyNames[(size_t)key], {c.x - 80, c.y - 62, 160, 58}, Look::figures(58), col::text);
        put(g, minor ? "minor" : "major", {c.x - 80, c.y - 6, 160, 24}, Look::figures(20), col::text);
        put(g, camelot(key, minor), {c.x - 80, c.y + 24, 160, 16}, Look::text(13), col::dim);
        if (const int other = l.runnerUp; other >= 0)
            put(g, "or " + keyName(other % 12, other >= 12), {c.x - 80, c.y + 41, 160, 16}, Look::text(13), col::dim);
    }

    const bool none = bpm <= 0;
    put(g, none ? juce::String("--") : juce::String(bpm, 1), {c.x - 90, 377, 180, 54}, Look::figures(54),
        none ? col::dim : col::text);
    put(g, none && heard >= l.bpmWait ? "no steady beat" : "BPM", {c.x - 90, 436, 180, 16}, Look::text(12.5f),
        col::dim);
    // Every hit starts at the tempo and moves outwards, fading, so a steady beat is evenly spaced.
    for (int i = 0; i < hitsShown; ++i)
        if (const float hit = l.hit(i); hit > 0) {
            const float age = (float)i / hitsShown, away = 76 + 108 * age, high = 6 + 34 * hit;
            g.setColour(col::ion.withAlpha(1 - age));
            for (float side : {-1.f, 1.f})
                g.fillRoundedRectangle(juce::Rectangle<float>(4, high).withCentre({c.x + side * (away - 2), 404.5f}),
                                       2);
        }
    // Grey, because they say how far to trust the readings and are not readings themselves.
    strip(g, 0, "Key certainty", 112, l.keySure, col::dim);
    strip(g, 1, "BPM certainty", 112, l.bpmSure, col::dim);
}
