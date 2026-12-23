#include "PluginEditor.h"
#include <Dial.h>
#include <Notes.h>

static const juce::Rectangle<float> dial{16, 54, 372, 316}, sure{18, 474, 368, 34};

juce::String KeyDetectorEditor::keyName(int key, bool minor) {
    return key < 0 ? juce::String("--") : juce::String(dsp::keyNames[(size_t)key]) + (minor ? " minor" : " major");
}
juce::String KeyDetectorEditor::camelot(int key, bool minor) {
    // Up a fifth is one step round the wheel. A minor is 8A and C major is 8B.
    const int fifths = ((minor ? key - 9 : key) * 7 % 12 + 12) % 12;
    return juce::String((7 + fifths) % 12 + 1) + (minor ? "A" : "B");
}

KeyDetectorEditor::KeyDetectorEditor(KeyDetectorProcessor &pr) : Window(pr, 404, 526), p(pr) {
    open();
    startTimerHz(20);
}
void KeyDetectorEditor::draw(juce::Graphics &g) {
    using namespace ::draw;
    using J = juce::Justification;
    const auto &l = p.analyser;
    const int key = l.key;
    const bool minor = l.minor;
    const float bpm = l.bpm, heard = l.heard;
    put(g, "Key Detector", {18, 10, 220, 34}, Look::figures(25), col::text, J::centredLeft);

    // The ring: a bar for each note, C at the top.
    const juce::Point<float> c(dial.getCentreX(), dial.getY() + 160);
    const float inner = 88, outer = 126;
    g.setColour(col::rule);
    ring(g, c, inner - 5);
    ring(g, c, outer + 5);
    constexpr int steps[2][7]{{0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}};
    for (int i = 0; i < 12; ++i) {
        const bool in = key >= 0 && std::ranges::find(steps[minor], (i - key + 12) % 12) != std::end(steps[minor]);
        const float turn = juce::MathConstants<float>::twoPi / 12, a = turn * (float)i, half = turn * 0.42f;
        auto wedge = [&](float to) {
            juce::Path w;
            w.addCentredArc(c.x, c.y, to, to, 0, a - half, a + half, true);
            w.addCentredArc(c.x, c.y, inner, inner, 0, a + half, a - half);
            w.closeSubPath();
            return w;
        };
        g.setColour(col::raised);
        g.fillPath(wedge(outer));
        g.setColour(in ? col::ion : col::line);
        g.fillPath(wedge(inner + (outer - inner) * l.notes[(size_t)i]));
        put(g, dsp::keyNames[(size_t)(i)],
            juce::Rectangle<float>(34, 18).withCentre(c.getPointOnCircumference(outer + 18, a)),
            Look::text(14, i == key),
            i == key ? col::ion
            : in     ? col::text
                     : col::dim);
    }

    if (heard < l.keyWait) {
        put(g, "--", {c.x - 80, c.y - 34, 160, 50}, Look::figures(50), col::dim);
        put(g, heard > 0 ? "listening" : "play the track", {c.x - 80, c.y + 20, 160, 18}, Look::text(13), col::dim);
    } else if (key < 0) {
        put(g, "--", {c.x - 80, c.y - 34, 160, 50}, Look::figures(50), col::dim);
        put(g, "no clear key", {c.x - 80, c.y + 20, 160, 18}, Look::text(13), col::dim);
    } else {
        put(g, dsp::keyNames[(size_t)key], {c.x - 80, c.y - 62, 160, 58}, Look::figures(58), col::text);
        put(g, minor ? "minor" : "major", {c.x - 80, c.y - 6, 160, 24}, Look::figures(20), col::text);
        put(g, camelot(key, minor), {c.x - 80, c.y + 20, 160, 18}, Look::text(14), col::dim);
        if (const int other = l.runnerUp; other >= 0)
            put(g, "or " + keyName(other % 12, other >= 12), {c.x - 80, c.y + 40, 160, 18}, Look::text(13), col::dim);
    }

    const juce::Rectangle<float> number(102, 380, 200, 56), under(102, 438, 200, 18);
    if (bpm > 0) {
        put(g, juce::String(bpm, 1), number, Look::figures(54), col::text);
        put(g, "BPM", under, Look::text(13), col::dim);
        auto side = [&](float x, float v, const char *name) {
            put(g, juce::String(v, 1), {x, 398, 80, 24}, Look::figures(19), col::dim);
            put(g, name, {x, 438, 80, 18}, Look::text(13), col::dim);
        };
        side(26, bpm / 2, "Half");
        side(298, bpm * 2, "Double");
    } else {
        put(g, "--", number, Look::figures(54), col::dim);
        put(g, heard < l.bpmWait ? "BPM" : "no steady beat", under, Look::text(13), col::dim);
    }
    for (int i = 0; i < 2; ++i) {
        const float y = sure.getY() + 6 + (float)i * 18;
        put(g, i ? "BPM certainty" : "Key certainty", {sure.getX(), y - 4, 112, 16}, Look::text(12.5f), col::dim,
            J::centredLeft);
        segments(g, {sure.getX() + 116, y, sure.getWidth() - 116, 8}, i ? l.bpmSure : l.keySure, col::ion);
    }
}
