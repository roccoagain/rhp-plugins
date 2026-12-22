#include "PluginEditor.h"

static const juce::Rectangle<float> viewBox{12, 48, 776, 258}, knobBox{12, 318, 776, 190};

using ::draw::glow;
using ::draw::panel;

void View::paint(juce::Graphics &g) {
    panel(g, getLocalBounds().toFloat());
    const float x0 = 88, w = (float)getWidth() - x0 - 88, step = w / count, cy = 80, hh = 64;
    auto at = [this](int i) -> const FlintProcessor::Slice & { return history[(size_t)((head + i) % count)]; };
    auto Y = [hh](float v) { return hh * std::pow(juce::jlimit(0.f, 1.f, v / 1.41f), 0.7f); };
    auto put = [&g](const juce::String &s, juce::Rectangle<float> r, juce::Font f, juce::Colour k,
                    juce::Justification j) {
        g.setColour(k);
        g.setFont(f);
        g.drawText(s, r, j);
    };

    // Left channel up, right channel down. White is the sound, the accent is what Flint added, grey is what it took
    // away.
    for (int v : {0, -12, -24}) {
        const float y = Y(juce::Decibels::decibelsToGain((float)v));
        g.setColour(col::rule.withAlpha(0.7f));
        g.fillRect(x0, cy - y, w, 1.f);
        g.fillRect(x0, cy + y, w, 1.f);
        put(juce::String(v), {x0 - 40, cy - y - 7, 32, 14}, Look::text(12), col::dim,
            juce::Justification::centredRight);
    }
    juce::RectangleList<float> keep, added, cut;
    for (int i = 0; i < count; ++i)
        for (int c = 0; c < 2; ++c) {
            const float a = Y(at(i).in[c]), b = Y(at(i).out[c]), lo = std::min(a, b), hi = std::max(a, b),
                        x = x0 + step * (float)i;
            auto bar = [&](juce::RectangleList<float> &to, float from, float upTo) {
                if (upTo - from > 0.3f)
                    to.addWithoutMerging({x, c ? cy + from : cy - upTo, step * 0.7f, upTo - from});
            };
            bar(keep, 0, lo);
            bar(b > a ? added : cut, lo, hi);
        }
    g.setColour(col::text.withAlpha(0.6f));
    g.fillRectList(keep);
    g.setColour(col::rule);
    g.fillRectList(cut);
    g.setColour(col::ion);
    g.fillRectList(added);
    if (*p.state.getRawParameterValue("clip") > 0.5f)
        for (float s : {-1.f, 1.f}) {
            juce::Path l;
            l.startNewSubPath(x0, cy + s * Y(1));
            l.lineTo(x0 + w, cy + s * Y(1));
            if (clipping)
                glow(g, l, col::text, 1.4f);
            else {
                g.setColour(col::dim);
                g.strokePath(l, juce::PathStrokeType(1));
            }
        }

    auto lane = [&](const char *name, float mid, float now, float FlintProcessor::Slice::*gain) {
        constexpr float half = 17;
        juce::RectangleList<float> bars;
        for (int i = 0; i < count; ++i)
            if (const float h = juce::jlimit(-1.f, 1.f, at(i).*gain / 24) * half; std::abs(h) > 0.3f)
                bars.addWithoutMerging({x0 + step * (float)i, mid - std::max(0.f, h), step * 0.7f, std::abs(h)});
        g.setColour(col::rule);
        g.fillRect(x0, mid - 0.5f, w, 1.f);
        for (float s : {-1.f, 1.f})
            for (float x : {x0, x0 + w - 6})
                g.fillRect(x, mid + s * half - 0.5f, 6.f, 1.f);
        g.setColour(col::ion);
        g.fillRectList(bars);
        put(name, {16, mid - 10, 60, 20}, Look::text(14), col::text, juce::Justification::centredLeft);
        put("+24", {x0 - 32, mid - half - 7, 26, 14}, Look::text(12), col::dim, juce::Justification::centredRight);
        put("-24", {x0 - 32, mid + half - 7, 26, 14}, Look::text(12), col::dim, juce::Justification::centredRight);
        put((now > 0.05f ? "+" : "") + juce::String(std::abs(now) < 0.05f ? 0.f : now, 1) + " dB",
            {x0 + w + 4, mid - 10, 70, 20}, Look::figures(16), std::abs(now) < 0.05f ? col::dim : col::ion,
            juce::Justification::centredRight);
    };
    lane("Attack", 176, attack, &FlintProcessor::Slice::attack);
    lane("Sustain", 229, sustain, &FlintProcessor::Slice::sustain);
}

static ui::Knob::Options mainKnob() {
    ui::Knob::Options o;
    o.kind = ui::Knob::Kind::main;
    o.valueWidth = 100;
    return o;
}

FlintEditor::FlintEditor(FlintProcessor &pr)
    : Window(pr, 800, 544), p(pr),
      attack(*pr.state.getParameter("attack"), "Attack", "Boosts or softens the initial hit.", mainKnob()),
      sustain(*pr.state.getParameter("sustain"), "Sustain", "Raises or tightens everything after the hit.", mainKnob()),
      mix(*pr.state.getParameter("mix"), "Dry/Wet", "How much of the shaping reaches the output.", mainKnob()),
      gain(*pr.state.getParameter("scgain"), "Gain", "Level of the signal Flint reacts to.", mainKnob()),
      emphasis(*pr.state.getParameter("emphasis"),
               {{"Off", "React to the full signal."},
                {"Low", "React below 150 Hz, for kicks."},
                {"Mid", "React from 200 Hz to 2.5 kHz, for snares."},
                {"High", "React above 4 kHz, for hats."}},
               2, 8, 8),
      external(pr.state, "external", "External", "React to the track you send to this plugin's sidechain input."),
      clip(pr.state, "clip", "Clip", "Keeps the output from going over 0 dBFS."), view(pr) {
    add({&view, &attack, &sustain, &mix, &gain, &emphasis, &external, &listen, &clip});
    listen.setClickingTogglesState(true);
    listen.onClick = [this] { p.listen = listen.getToggleState(); };
    help(listen, "Hear the signal Flint reacts to. Turns off when the window closes.");
    help(view,
         "The last few seconds. White is the sound, " ACCENT_NAME " is what Flint adds, grey is what it takes away.");
    clip.onStateChange = [this] { view.repaint(); };
    emphasis.onChange = [this] { body.repaint(knobBox.toNearestInt()); };
    p.readSlices([](const auto &) {}); // left over from before the window opened
    open();
    timerCallback();
    startTimerHz(60);
}
FlintEditor::~FlintEditor() {
    stopTimer();
    p.listen = false;
}

void FlintEditor::timerCallback() {
    // Rise at once, fall smoothly, so short hits stay readable.
    auto follow = [](float &shown, float now) {
        shown = std::abs(now) >= std::abs(shown) ? now : shown + (now - shown) * 0.35f;
        if (std::abs(shown) < 0.02f)
            shown = 0;
    };
    const float a = view.attack, s = view.sustain;
    follow(view.attack, p.attackDb.exchange(0));
    follow(view.sustain, p.sustainDb.exchange(0));
    bool changed = !juce::exactlyEqual(a, view.attack) || !juce::exactlyEqual(s, view.sustain);
    if (p.readSlices([this](const FlintProcessor::Slice &x) { view.push(x); }) > 0)
        changed = true;
    clipHold = p.clipped.exchange(false) ? 12 : std::max(0, clipHold - 1);
    if (view.clipping != (clipHold > 0)) {
        view.clipping = clipHold > 0;
        changed = true;
        body.repaint(0, 0, W, 48);
    }
    if (changed)
        view.repaint();
    if (const bool c = p.externalConnected; c != connected) {
        connected = c;
        body.repaint(knobBox.toNearestInt());
    }
    auto h = helpUnderMouse();
    if (h.isEmpty())
        h = "Turn Attack to shape the hit and Sustain to shape what follows. Point at anything to see what it does.";
    if (h != helpText) {
        helpText = h;
        body.repaint(0, H - 34, W, 34);
    }
}

void FlintEditor::draw(juce::Graphics &g) {
    panel(g, knobBox);
    auto put = [&g](const juce::String &s, juce::Rectangle<int> r, juce::Font f, juce::Colour k,
                    juce::Justification j) {
        g.setColour(k);
        g.setFont(f);
        g.drawText(s, r, j);
    };
    const auto left = juce::Justification::centredLeft;
    const auto heading = Look::text(theme::smallLabelText, true);
    put("Flint", {18, 8, 80, 32}, Look::figures(27), col::text, left);
    put("Transient shaper", {100, 10, 200, 30}, Look::text(14), col::dim, left);
    put("Emphasis", {376, 334, 176, 18}, heading, col::text, left);
    put("Sidechain", {572, 334, 100, 18}, heading, col::text, left);
    const char *const heard[]{"Reacts to everything", "Reacts below 150 Hz", "Reacts 200 Hz to 2.5 kHz",
                              "Reacts above 4 kHz"};
    put(heard[juce::jlimit(0, 3, emphasis.value())], {376, 456, 180, 18}, Look::text(13), col::dim, left);
    put(connected ? "Input connected" : "No input routed", {572, 456, 112, 18}, Look::text(13), col::dim, left);
    put("Clipping", {590, 10, 84, 30}, Look::text(14), clipHold > 0 ? col::text : col::rule,
        juce::Justification::centredRight);
    put(helpText, {14, 514, W - 40, 24}, Look::text(14), col::dim, left);
}
void FlintEditor::layout() {
    view.setBounds(viewBox.toNearestInt());
    clip.setBounds(688, 10, 100, 30);
    for (int i = 0; auto *k : {&attack, &sustain, &mix})
        k->setBounds(24 + 112 * i++, 334, 112, 156);
    emphasis.setBounds(376, 358, 172, 88);
    external.setBounds(572, 358, 100, 40);
    listen.setBounds(572, 406, 100, 40);
    gain.setBounds(674, 334, 112, 156);
}
