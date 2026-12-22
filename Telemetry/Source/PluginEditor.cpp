#include "PluginEditor.h"
#include <Dial.h>

static const juce::Rectangle<float> frame{16, 54, 372, 474}, dial{16, 54, 372, 322}, levels{30, 474, 344, 42};
static juce::Rectangle<float> stat(int i) { return {28 + (float)(i % 3) * 116, i < 3 ? 380.f : 426.f, 116, 40}; }
static const char *const names[]{"Short", "Momentary", "Peak", "Max short", "Max momentary", "Punch"};
static const char *const tell[]{
    "Short: loudness of the last 3 seconds.",
    "Momentary: loudness of the last 0.4 seconds.",
    "Peak: the highest true peak so far, in dB. Above 0 it turns " ACCENT_NAME " and can distort on other systems.",
    "Max short: the loudest 3 seconds so far.",
    "Max momentary: the loudest 0.4 seconds so far.",
    "Punch: the gap between peak and loudness. Around 6 is dense and loud, above 12 is open and dynamic."};

TelemetryEditor::TelemetryEditor(TelemetryProcessor &pr) : Window(pr, 404, 584), p(pr) {
    help(restart, "Clears every number and starts measuring again. Press it before playing the song from the top.");
    restart.onClick = [this] {
        p.meter.restart();
        tick();
    };
    add({&restart});
    seen = p.meter.next;
    open();
    startTimerHz(30);
}
void TelemetryEditor::layout() { restart.setBounds(288, 12, 100, 30); }
void TelemetryEditor::tick() {
    // The bars take the highest of every step since the last frame, so no peak is missed.
    const int now = p.meter.next, fresh = std::min((now - seen + Meter::kept) % Meter::kept, 30);
    seen = now;
    for (int c = 0; c < 2; ++c) {
        bars[c] *= 0.9f;
        for (int i = 0; i < fresh; ++i)
            bars[c] = std::max(bars[c], p.meter.step(i, c));
    }
    body.repaint();
}
juce::String TelemetryEditor::helpText() const {
    if (const auto s = helpUnderMouse(); s.isNotEmpty())
        return s;
    if (isMouseOver(true)) {
        const auto m = body.getMouseXYRelative().toFloat();
        for (int i = 0; i < 6; ++i)
            if (stat(i).contains(m))
                return tell[i];
        if (dial.contains(m))
            return "Loudness of the whole song so far. The ring is the last 13 seconds: red is bass, green is mids, "
                   "blue is highs.";
        if (levels.contains(m))
            return "Peak level right now, left and right.";
    }
    return "Press Restart, then play the whole song to get its loudness. Point at anything to see what it means.";
}
void TelemetryEditor::draw(juce::Graphics &g) {
    using namespace ::draw;
    using J = juce::Justification;
    const auto &m = p.meter;
    const float whole = m.integrated, peak = m.peak;
    put(g, "Telemetry", {18, 10, 220, 34}, Look::figures(25), col::text, J::centredLeft);
    panel(g, frame);

    const juce::Point<float> c(dial.getCentreX(), dial.getY() + 166);
    const float mid = 118, amp = 28;
    g.setColour(col::rule);
    ring(g, c, mid - amp - 4);
    ring(g, c, mid + amp + 4);
    ticks(g, c, mid - amp - 4, 120, 10, 4, 9);
    levelDial(
        g, c, mid, amp, Meter::shown, [&](int i) { return std::min(1.f, m.step(i, 0)); },
        [&](int i) { return std::min(1.f, m.step(i, 1)); },
        [&](int i) { return std::array<float, 3>{m.step(i, 2), m.step(i, 3), m.step(i, 4)}; });
    g.setColour(col::ion);
    g.fillRect(c.x - 1, c.y - mid - amp - 4, 2.f, 2 * amp + 8);
    put(g, levelText(whole), {c.x - 80, c.y - 38, 160, 54}, Look::figures(54), col::text);
    put(g, "LUFS", {c.x - 40, c.y + 19, 80, 17}, Look::text(13), col::dim);

    const juce::String values[]{
        levelText(m.shortTerm),    levelText(m.momentary),
        levelText(peak),           levelText(m.maxShort),
        levelText(m.maxMomentary), whole > -70 && peak > -70 ? juce::String(peak - whole, 1) : juce::String("--")};
    g.setColour(col::rule);
    g.fillRect(30.f, 422.f, 344.f, 1.f);
    g.fillRect(30.f, 470.f, 344.f, 1.f);
    for (int i = 0; i < 6; ++i) {
        put(g, values[i], stat(i).withHeight(23), Look::figures(21), i == 2 && peak > 0 ? col::ion : col::text);
        put(g, names[i], stat(i).withTrimmedTop(23), Look::text(12.5f), col::dim);
    }
    for (int i = 0; i < 2; ++i) {
        const float y = levels.getY() + 6 + (float)i * 18;
        put(g, i ? "R" : "L", {levels.getX(), y - 3, 14, 14}, Look::text(12.5f), col::dim, J::centredLeft);
        segments(g, {levels.getX() + 20, y, levels.getWidth() - 20, 8},
                 juce::jlimit(0.f, 1.f, (juce::Decibels::gainToDecibels(bars[i]) + 48) / 48), col::ion);
    }
    g.setColour(col::dim);
    g.setFont(Look::text(13));
    g.drawFittedText(helpText(), {18, 534, 368, 46}, J::topLeft, 3, 1.f);
}
