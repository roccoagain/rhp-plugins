#include "PluginEditor.h"

static const juce::Rectangle<float> viewBox{2, 42, 796, 256};

using ::draw::glow;

void View::paint(juce::Graphics &g) {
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
                g.setColour(col::dim.withAlpha(0.6f));
                g.strokePath(l, juce::PathStrokeType(1));
            }
        }

    auto lane = [&](const char *name, float mid, float now, float FlintProcessor::Slice::*gain) {
        constexpr float half = 17; // px for 24 dB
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
        put(name, {16, mid - 10, 60, 20}, Look::text(13), col::dim, juce::Justification::centredLeft);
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
    : Window(pr, 800, 468), p(pr),
      attack(*pr.state.getParameter("attack"), "Attack", "Boosts or softens the initial hit.", mainKnob()),
      sustain(*pr.state.getParameter("sustain"), "Sustain", "Raises or tightens everything after the hit.", mainKnob()),
      mix(*pr.state.getParameter("mix"), "Dry/Wet", "How much of the shaping reaches the output.", ui::Knob::Options{}),
      gain(*pr.state.getParameter("scgain"), "Sidechain gain", "Level of the signal Flint reacts to.",
           ui::Knob::Options{}),
      emphasis(*pr.state.getParameter("emphasis"),
               {{"Off", "React to the full signal."},
                {"Low", "React below 150 Hz, for kicks."},
                {"Mid", "React from 200 Hz to 2.5 kHz, for snares."},
                {"High", "React above 4 kHz, for hats."}},
               2, 6, 6),
      external(pr.state, "external", "Sidechain", "React to the track you send to this plugin's sidechain input."),
      clip(pr.state, "clip", "Clip", "Keeps the output from going over 0 dBFS."), view(pr) {
    add({&view, &attack, &sustain, &mix, &gain, &emphasis, &external, &listen, &clip});
    listen.setClickingTogglesState(true);
    listen.onClick = [this] { p.listen = listen.getToggleState(); };
    help(listen, "Hear the signal Flint reacts to. Turns off when the window closes.");
    help(view,
         "The last few seconds. White is the sound, " ACCENT_NAME " is what Flint adds, grey is what it takes away.");
    clip.onStateChange = [this] { view.repaint(); };
    external.onStateChange = [this] { body.repaint(0, 0, W, 48); };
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
        body.repaint(0, 0, W, 48);
    }
}

void FlintEditor::draw(juce::Graphics &g) {
    using J = juce::Justification;
    ::draw::put(g, "Flint", {18, 10, 90, 34}, Look::figures(25), col::text, J::centredLeft);
    ::draw::put(g, "Emphasis", emphasis.getBounds().toFloat().withHeight(18).translated(0, -30),
                Look::text(theme::labelText), col::dim, J::centred);
    // Only when something needs saying.
    if (external.getToggleState() && !connected)
        ::draw::put(g, "No sidechain connected", {120, 12, 300, 30}, Look::text(13), col::dim, J::centredLeft);
    if (clipHold > 0)
        ::draw::put(g, "Clipping", {598, 12, 100, 30}, Look::text(13), col::text, J::centredRight);
}
void FlintEditor::layout() {
    view.setBounds(viewBox.toNearestInt());
    clip.setBounds(W - 90, 12, 74, 30);
    // One row, evenly spaced: the two that matter most first and bigger, then what Flint listens to, then the mix.
    const int top = 306, tall = 148, kh = 126, bh = 30, middle = top + 18 + (tall - 38) / 2;
    juce::Component side; // stands for Sidechain over Listen
    const std::pair<juce::Component *, int> items[]{{&attack, 124}, {&sustain, 124}, {&emphasis, 132},
                                                    {&side, 92},    {&gain, 112},    {&mix, 96}};
    int used = 0;
    for (auto &[c, w] : items)
        used += w;
    const float gap = (float)(W - 32 - used) / (float)(std::size(items) - 1);
    float x = 16;
    for (auto &[c, w] : items) {
        const int at = juce::roundToInt(x);
        if (c == &attack || c == &sustain)
            c->setBounds(at, top, w, tall);
        else if (c == &gain || c == &mix)
            c->setBounds(at, middle - 20 - (kh - 40) / 2, w, kh);
        else
            c->setBounds(at, middle - bh - 3, w, 2 * bh + 6);
        x += (float)w + gap;
    }
    external.setBounds(side.getBounds().removeFromTop(bh));
    listen.setBounds(side.getBounds().removeFromBottom(bh));
}
