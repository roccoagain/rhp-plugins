#include "Home.h"
#include "Drawing.h"
using namespace draw;

Home::Home(MaxQProcessor &pr, ViewData &v) : p(pr), d(v) {
    auto add = [&](int index, int module, const char *n, float lo, float hi, float sg, const char *s, const char *tip) {
        addAndMakeVisible(macros.add(new Macro(p, index, module, n, lo, hi, sg, s, tip)));
    };
    add(P::otMix, P::OTT, "OTT", 0, 100, 1, " %",
        "OTT: lifts quiet detail and squashes loud sound, so everything feels closer. 30% is a good place to start.");
    add(P::exDrive, P::Saturator, "Drive", 0, 100, 1, " %",
        "Drive: adds warmth and grit to the whole mix without making it louder.");
    add(P::igAll, P::Imager, "Width", -100, 100, 1, " %",
        "Width: spreads the top end wider. The bass always stays in the middle. Below zero narrows everything.");
    add(P::rbAmount, P::Rumble, "Amount", 0, 100, 1, " %",
        "Amount: how hard the bass shakes everything above it. 0% is off.");
    add(P::rbRel, P::Rumble, "Length", 40, 600, 1, " ms",
        "Length: how long the shake hangs on after the bass stops. All the way down, it stops with the bass.");
    add(P::cpThr, P::Clipper, "Clip", 0, 18, -1, " dB",
        "Clip: shaves the tallest peaks to make room for loudness. Turn up until you just hear it crunch, then back "
        "off.");
    add(P::mxThr, P::Maximizer, "Push", 0, 24, -1, " dB",
        "Push: how hard the mix is driven into the limiter. Higher is louder and flatter. Peaks never pass the "
        "ceiling.");
    listen.setTooltip("Measures 10 seconds of your song, then sets the input level so every step after this one "
                      "behaves as intended. Do it once per song.");
    listen.onClick = [this] {
        if (p.levelListening())
            p.cancelLevel();
        else
            p.startLevel();
        refresh();
    };
    original.setTooltip("Original: your mix with Max Q bypassed.");
    master.setTooltip("Master: your mix with everything on.");
    auto hear = [this](float bypass) {
        p.editParam(P::gBypass, bypass);
        refresh();
    };
    original.onClick = [hear] { hear(1); };
    master.onClick = [hear] { hear(0); };
    same.setTooltip("Same loudness: turns the master down to match your mix, so you judge the sound and not the "
                    "volume. Turn it off before you export.");
    same.setClickingTogglesState(true);
    sameAttach = std::make_unique<juce::ButtonParameterAttachment>(*p.param(P::gMatch), same);
    bass.addItemList({"Bass in this mix", "Sidechain input"}, 1);
    bass.setTitle("Rumble follows");
    bass.setTooltip("What sets off the rumble. Bass in this mix: anything low, kicks included. Sidechain input: only "
                    "the track you send in from your DAW.");
    bassAttach = std::make_unique<juce::ComboBoxParameterAttachment>(*p.param(P::rbSource), bass);
    for (auto *c : std::initializer_list<juce::Component *>{&listen, &original, &master, &same, &bass})
        addAndMakeVisible(c);
}
void Home::resized() {
    auto row = [&](int s, std::initializer_list<int> k) {
        const auto b = step(s);
        const float w = (b.getWidth() - 12) / (float)k.size();
        float x = b.getX() + 6;
        for (int i : k) {
            macros[i]->setBounds(juce::Rectangle<float>(x, b.getY() + 80, w, 92).toNearestInt());
            x += w;
        }
    };
    row(1, {0, 1, 2});
    row(2, {3, 4});
    row(3, {5, 6});
    auto in = [&](int s, float y, float h) {
        return step(s).withTrimmedTop(y).withHeight(h).reduced(12, 0).toNearestInt();
    };
    listen.setBounds(in(0, 142, 28));
    bass.setBounds(in(2, 50, 27));
    original.setBounds(in(4, 82, 26));
    master.setBounds(in(4, 112, 26));
    same.setBounds(in(4, 146, 26));
}
// Only what needs attention right now; a step with nothing to say stays empty.
juce::String Home::instruction(int s) const {
    switch (s) {
    case 0:
        if (p.levelListening())
            return p.hearing() ? "Listening. Keep the loud part playing."
                               : "Waiting for sound. Press play in your DAW.";
        if (p.levelNote.isNotEmpty())
            return p.levelNote;
        return {};
    case 2:
        return p.value(P::rbSource) > 0.5f && !p.sideConnected ? "No sidechain is coming in yet" : "";
    case 4:
        return p.value(P::gMatch) > 0.5f ? "Turn off Same loudness before you export." : "";
    default:
        return {};
    }
}
juce::String Home::helpUnderMouse() const {
    auto *c = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    if (c == nullptr || !(c == this || isParentOf(c)))
        return {};
    if (const auto s = ui::helpUnderMouse(*this); s.isNotEmpty())
        return s;
    const auto m = getMouseXYRelative().toFloat();
    for (int i = 0; i < 8; ++i)
        if (stat(i).contains(m)) {
            const char *const tell[]{
                "Your mix: its loudness before Max Q, in LUFS.",
                "Added: how much louder the master is than your mix.",
                "Short: loudness of the last 3 seconds.",
                "Momentary: loudness of the last 0.4 seconds.",
                "Peak: the highest the master has reached, in dB. Above 0 can distort on other systems.",
                "Punch: the gap between peak and loudness. Around 6 is dense and loud, above 12 is open and dynamic.",
                "Taken off: the most that clipping and limiting removed in the last 3 seconds, in dB.",
                "Mix peak: the highest level coming in right now, in dB."};
            return tell[i];
        }
    for (int i = 1; i < 5; ++i)
        if (live(i).contains(m)) {
            const char *const tell[]{"How much OTT is raising (+) or lowering (-) the lows, mids and highs right now.",
                                     "How hard the bass is shaking the track right now.",
                                     "How much clipping and limiting are taking off right now.",
                                     "How much louder the master is than your mix right now."};
            return tell[i - 1];
        }
    if (ringBox().contains(m))
        return "Loudness of your master so far. Red is bass, green is mids, blue is highs. In " ACCENT_NAME
               ": what clipping and limiting took off. Click to start the reading again.";
    if (viewBox().contains(m))
        return m.y >= 170 ? "How much each process is doing, over the last 3 seconds. In Rumble, the white line is the "
                            "bass: the shake should start and stop with it."
               : m.x < viewBox().getX() + 470
                   ? "Your master (outer shape) over your original mix (brighter core). The " ACCENT_NAME
                     " area lights up when the bass is shaking it."
               : m.x < viewBox().getX() + 612
                   ? "Stereo picture. A tall thin shape is narrow, a round one is wide. Keep Mono match above 0 %, or "
                     "parts vanish on mono speakers."
                   : "Peak level coming in from your mix (white) and going out of Max Q (" ACCENT_NAME
                     "), left and right.";
    return {};
}
void Home::refresh() {
    for (auto *m : macros)
        m->refresh();
    const bool by = p.value(P::gBypass) > 0.5f;
    original.setToggleState(by, juce::dontSendNotification);
    master.setToggleState(!by, juce::dontSendNotification);
    listen.setButtonText(p.levelListening() ? "Cancel" : p.levelSet ? "Listen again" : "Listen");
    const bool first = !p.levelSet && !p.levelListening();
    listen.setColour(juce::TextButton::buttonColourId, first ? col::ion : col::well);
    listen.setColour(juce::TextButton::textColourOffId, first ? col::well : col::dim);
    help = helpUnderMouse();
    if (help.isEmpty())
        help = "Choose a preset at the top, then work through the steps from left to right. Point at anything to see "
               "what it does.";
    // Only the dial and the graphs move all the time. The steps and the help line are redrawn when their words change.
    repaint(ringBox().getSmallestIntegerContainer());
    repaint(viewBox().getSmallestIntegerContainer());
    for (int i = 1; i < 5; ++i)
        repaint(live(i).getSmallestIntegerContainer());
    if (p.levelListening())
        repaint(step(0).getSmallestIntegerContainer());
    juce::String now(p.value(P::gIn), 2);
    for (int i = 0; i < 5; ++i)
        now << instruction(i);
    now << (int)p.levelSet << (int)p.levelListening();
    if (now != words) {
        words = now;
        repaint(0, 424, getWidth(), 186);
    }
    if (help != shownHelp) {
        shownHelp = help;
        repaint(helpBox().getSmallestIntegerContainer());
    }
}
void Home::mouseDown(const juce::MouseEvent &e) {
    if (ringBox().contains(e.position))
        p.engine.resetMeters = true;
}
void Home::paint(juce::Graphics &g) {
    const auto clip = g.getClipBounds().toFloat();
    for (int i = 0; i < 5; ++i)
        if (clip.intersects(step(i)))
            paintStep(g, i);
    paintLevelDial(g);
    put(g, help, helpBox(), Look::text(13.5f), col::dim, juce::Justification::centredLeft);
    if (clip.intersects(ringBox())) {
        panel(g, ringBox());
        paintRing(g);
        paintStats(g);
    }
    if (clip.intersects(viewBox())) {
        panel(g, viewBox());
        paintSpectrum(g);
        paintStereo(g);
        paintPeaks(g);
        paintLanes(g);
    }
}
void Home::paintStep(juce::Graphics &g, int i) {
    const char *const titles[]{"Set level", "Shape", "Rumble", "Loudness", "Compare"};
    const auto b = step(i);
    const bool next = i == 0 && (!p.levelSet || p.levelListening()), done = i == 0 && !next;
    panel(g, b);
    g.setColour(col::ion);
    if (next)
        g.strokePath(box(b.reduced(0.5f)), juce::PathStrokeType(1.6f));
    if (i < 4) // arrow to the next step
    {
        const float x = b.getRight() + 6, y = b.getCentreY();
        juce::Path v;
        v.startNewSubPath(x - 2, y - 5);
        v.lineTo(x + 3, y);
        v.lineTo(x - 2, y + 5);
        g.strokePath(v, juce::PathStrokeType(1.6f));
    }
    // number, or a tick once it is done
    const juce::Rectangle<float> badge(b.getX() + 12, b.getY() + 10, 20, 20);
    if (next || done)
        g.fillEllipse(badge);
    else
        g.drawEllipse(badge.reduced(0.7f), 1.4f);
    if (done) {
        juce::Path t;
        t.startNewSubPath(badge.getX() + 5.5f, badge.getCentreY());
        t.lineTo(badge.getX() + 9, badge.getCentreY() + 3.5f);
        t.lineTo(badge.getX() + 15, badge.getCentreY() - 4);
        g.setColour(col::well);
        g.strokePath(t, juce::PathStrokeType(2));
    } else
        put(g, juce::String(i + 1), badge, Look::figures(13), next ? col::well : col::ion);
    put(g, titles[i], {badge.getRight() + 8, b.getY() + 9, b.getWidth() - 48, 22}, Look::text(16, true), col::text,
        juce::Justification::centredLeft);
    if (const auto now = activity(i); now.isNotEmpty())
        put(g, now, live(i), Look::figures(13), col::ion, juce::Justification::centredRight);
    const bool oneLine = i == 2; // the menu sits right below it
    g.setColour(col::text);
    g.setFont(Look::text(12.5f));
    g.drawFittedText(
        instruction(i),
        juce::Rectangle<float>(b.getX() + 12, b.getY() + 33, b.getWidth() - 20, oneLine ? 16.f : 46.f).toNearestInt(),
        juce::Justification::topLeft, oneLine ? 1 : 3, 1.f);
}
// What a step is doing to the sound right now, for its title row.
juce::String Home::activity(int i) const {
    auto &t = p.engine.tel;
    if (i == 1 && p.isOn(P::OTT)) {
        const char *const names[]{"Lo ", "Mid ", "Hi "};
        juce::String s;
        for (int k = 0; k < 3; ++k) {
            const float v = d.ott[(size_t)k];
            s << (k ? "  " : "") << names[k] << (v > 0.05f ? "+" : "")
              << juce::String(std::abs(v) < 0.05f ? 0.f : v, 1);
        }
        return s;
    }
    if (i == 2 && p.isOn(P::Rumble))
        return juce::String(juce::roundToInt(d.rumble * 100)) + " %";
    if (i == 3)
        return juce::String(std::min(0.f, takenOff(0)), 1) + " dB";
    if (i == 4 && t.inM > -70 && t.outM > -70)
        return signedText(t.outM - t.inM);
    return {};
}
void Home::paintLevelDial(juce::Graphics &g) {
    const auto b = step(0);
    const juce::Point<float> c(b.getCentreX(), b.getY() + 108);
    const float gain = p.value(P::gIn);
    if (p.levelListening())
        countdown(g, c, 30, p.levelProgress(), secondsLeft((1 - p.levelProgress()) * MaxQProcessor::levelSeconds),
                  "sec", p.hearing());
    else if (p.levelSet)
        countdown(g, c, 30, 1, signedText(gain), "dB set", true);
    else
        countdown(g, c, 30, 0, juce::String(MaxQProcessor::levelSeconds), "sec", false);
}
// Last 13 seconds of output round the dial, newest at the top. Colour is level (red bass, green mids, blue highs), cyan
// is what the limiter and clipper took off it.
void Home::paintRing(juce::Graphics &g) {
    const juce::Point<float> c(ringBox().getCentreX(), 166);
    const float mid = 118, amp = 28, edge = mid + amp + 5;
    g.setColour(col::rule);
    ring(g, c, mid - amp - 4);
    ring(g, c, mid + amp + 4);
    ticks(g, c, mid - amp - 4, 120, 10, 4, 9);
    loudnessDial(g, c, mid, amp, d);
    g.setColour(col::ion);
    g.fillPath(dialBand(
        c, ViewData::hist, [&](int i) { return edge + std::min(14.f, -takenOff(i) * 1.4f); },
        [&](int) { return edge; }));
    g.fillRect(c.x - 1, c.y - mid - amp - 4, 2.f, 2 * amp + 8);
    put(g, levelText(p.engine.tel.outI), {c.x - 80, c.y - 38, 160, 54}, Look::figures(54), col::text);
    put(g, "LUFS", {c.x - 40, c.y + 19, 80, 17}, Look::text(13), col::dim);
}
void Home::paintStats(juce::Graphics &g) {
    auto &t = p.engine.tel;
    const float mix = t.inI, out = t.outI, peak = t.maxTP;
    float most = 0;
    for (int i = 0; i < 90; ++i) // 3 seconds
        most = std::min(most, takenOff(i));
    const std::pair<const char *, juce::String> stats[]{
        {"Your mix", levelText(mix)},
        {"Added", mix > -70 && out > -70 ? signedText(out - mix) : "--"},
        {"Short", levelText(t.outS)},
        {"Momentary", levelText(t.outM)},
        {"Peak", levelText(peak)},
        {"Punch", out > -70 && peak > -70 ? juce::String(peak - out, 1) : "--"},
        {"Taken off", juce::String(-most, 1)},
        {"Mix peak", levelText((float)dsp::linToDb(std::max(d.inPk[0], d.inPk[1])))},
    };
    g.setColour(col::rule);
    g.fillRect(14.f, 371.f, ringBox().getWidth() - 28, 1.f);
    for (int i = 0; i < 8; ++i) {
        put(g, stats[i].second, stat(i).withHeight(21), Look::figures(19), col::text);
        put(g, stats[i].first, stat(i).withTrimmedTop(20), Look::text(11.5f), col::dim);
    }
}
// Before and after, lit where the bass is shaking it.
void Home::paintSpectrum(juce::Graphics &g) {
    const auto r = viewBox();
    const juce::Rectangle<float> plot(r.getX() + 42, r.getY() + 14, 418, 126);
    auto X = [&](double f) { return plot.getX() + plot.getWidth() * (float)(std::log(f / 20) / std::log(1000.0)); };
    if (p.isOn(P::Rumble)) {
        const float a = X(p.value(P::rbBelow)), b = X(p.value(P::rbTop));
        g.setColour(col::hot.withAlpha(0.35f * d.rumble));
        g.fillRect(a, plot.getY(), b - a, plot.getHeight());
    }
    g.setFont(Look::text(11.5f));
    for (double f : {50., 100., 200., 500., 1000., 2000., 5000., 10000.}) {
        const float x = X(f);
        g.setColour(col::dim);
        g.fillRect(x, plot.getBottom() + 3, 1.f, 6.f);
        g.drawText(freqLabel(f), juce::Rectangle<float>(40, 14).withCentre({x, plot.getBottom() + 17}),
                   juce::Justification::centred);
        g.setColour(col::rule.withAlpha(0.5f));
        g.fillRect(x, plot.getY(), 1.f, plot.getHeight());
    }
    for (int q = 20; q <= 80; q += 20) {
        const float y = plot.getBottom() - plot.getHeight() * (84.f - (float)q) / 78;
        g.setColour(col::rule.withAlpha(0.5f));
        g.fillRect(plot.getX(), y, plot.getWidth(), 1.f);
        put(g, juce::String(-q), {r.getX() + 8, y - 7, 28, 14}, Look::text(11), col::dim,
            juce::Justification::centredRight);
    }
    spectra(g, plot, d);
}
void Home::paintStereo(juce::Graphics &g) {
    const juce::Point<float> c(viewBox().getX() + 540, viewBox().getY() + 75);
    const float rad = 60;
    scopeGrid(g, c, rad, {1.f, 0.5f});
    juce::RectangleList<float> dots;
    for (size_t i = 0; i < d.scope.size(); i += 2) {
        const auto u = scopePoint(d.scope[i]);
        dots.addWithoutMerging({c.x + u.x * rad - 0.8f, c.y + u.y * rad - 0.8f, 1.6f, 1.6f});
    }
    g.setColour(col::sig.withAlpha(0.75f));
    g.fillRectList(dots);
    put(g, "Mono match " + juce::String(juce::roundToInt(d.corr * 100)) + " %", {c.x - 70, c.y + rad + 6, 140, 14},
        Look::text(11.5f), col::dim);
}
// Peak level in and out, left and right.
void Home::paintPeaks(juce::Graphics &g) {
    const float top = viewBox().getY() + 14, h = 108;
    auto pair = [&](float x0, const float (&level)[2], const char *name, juce::Colour k) {
        for (int ch = 0; ch < 2; ++ch) {
            const float db = (float)dsp::linToDb(level[ch]), x = x0 + (float)ch * 10;
            juce::RectangleList<float> lit, unlit;
            for (int i = 0; i < 27; ++i)
                (db > -54 + (float)i * 2 ? lit : unlit).addWithoutMerging({x, top + h - (float)(i + 1) * 4, 8, 2.5f});
            g.setColour(col::raised);
            g.fillRectList(unlit);
            g.setColour(k);
            g.fillRectList(lit);
        }
        const float peak = (float)dsp::linToDb(std::max(level[0], level[1]));
        put(g, peak < -54 ? juce::String("--") : juce::String(peak, 1), {x0 - 8, top + h + 3, 34, 15},
            Look::figures(12.5f), col::text);
        put(g, name, {x0 - 8, top + h + 18, 34, 14}, Look::text(11.5f), col::dim);
    };
    pair(viewBox().getX() + 626, d.inPk, "In", col::sig);
    pair(viewBox().getX() + 660, d.outPk, "Out", col::ion);
}
// What the processing is doing, close up: 3 seconds in 5 ms steps, with the bass drawn over the shake it causes.
namespace {
using T = dsp::Telemetry;
struct Lane {
    const char *name;
    int module, row; // module -1 is the output itself
    float full;      // the value that fills the lane
};
const Lane lanes[]{{"OTT", P::OTT, T::trOtt, 9},
                   {"Dynamics", P::Dynamics, T::trDyn, 9},
                   {"Rumble", P::Rumble, T::trRumble, 1},
                   {"Clip", P::Clipper, T::trClip, 9},
                   {"Limiter", P::Maximizer, T::trLimit, 12},
                   {"Output", -1, T::trOut, 1}};
// A steady view of the trace while the audio thread keeps adding to it.
struct Trace {
    const T &t;
    const int head = t.tracePos.load(std::memory_order_acquire);
    float operator()(int row, int i) const {
        return t.trace[(size_t)row][(size_t)((head - T::traceShown + i + T::traceLen) % T::traceLen)].load(
            std::memory_order_relaxed);
    }
};
juce::String laneText(const Lane &l, float v) {
    if (l.module == P::Rumble)
        return juce::String(juce::roundToInt(v * 100)) + " %";
    if (l.module >= 0)
        return juce::String(v, 1);
    return v < 0.001f ? juce::String("--") : juce::String(dsp::linToDb(v), 1);
}
} // namespace
void Home::paintLanes(juce::Graphics &g) {
    constexpr int shown = T::traceShown;
    const auto r = viewBox();
    const Trace at{p.engine.tel};
    const float y0 = r.getY() + 170, lh = 37, hh = lh - 6, x0 = r.getX() + 92, w = r.getRight() - 112 - x0,
                dx = w / (shown - 1);
    for (int i = 0; i <= 12; ++i) {
        g.setColour(col::rule.withAlpha(i % 4 ? 0.4f : 1.f));
        g.fillRect(x0 + w * (float)i / 12 - 0.5f, y0 + 2, 1.f, 6 * lh - 2);
    }
    float base = y0;
    for (auto &lane : lanes) {
        base += lh;
        const bool output = lane.module < 0, rumble = lane.module == P::Rumble, on = output || p.isOn(lane.module);
        const float mid = base - hh / 2 - 11;
        float now = 0, most = 0;
        if (on) {
            juce::Path v;
            v.startNewSubPath(x0, base);
            for (int i = 0; i < shown; ++i) {
                const float q = at(lane.row, i);
                v.lineTo(x0 + dx * (float)i, base - hh * std::min(1.f, q / lane.full));
                most = std::max(most, q);
                if (i >= shown - 50)
                    now = std::max(now, q);
            }
            v.lineTo(x0 + w, base);
            v.closeSubPath();
            if (output)
                fillWave(g, v, x0, x0 + w, shown, 0.9f, [&](int i) {
                    return std::array<float, 3>{at(T::trOutLow, i), at(T::trOutMid, i), at(T::trOutHigh, i)};
                });
            else {
                g.setColour(col::hot.withAlpha(0.5f));
                g.fillPath(v);
                g.setColour(col::hot);
                g.strokePath(v, juce::PathStrokeType(1));
            }
        }
        if (on && rumble) { // loudest of 20 ms, so one slow bass wave reads as one note and not as a row of bumps
            juce::Path wave;
            for (int i = 0; i < shown; ++i) {
                float q = 0;
                for (int j = std::max(0, i - 2); j <= std::min(shown - 1, i + 1); ++j)
                    q = std::max(q, at(T::trBass, j));
                const float y = base - hh * juce::jlimit(0.f, 1.f, 1 + (float)dsp::linToDb(q) / 36),
                            x = x0 + dx * (float)i;
                i ? wave.lineTo(x, y) : wave.startNewSubPath(x, y);
            }
            g.setColour(col::sig);
            g.strokePath(wave, juce::PathStrokeType(1.2f));
        }
        g.setColour(col::dim.withAlpha(0.5f));
        g.fillRect(x0, base, w, 1.f);
        const auto k = on ? col::text : col::dim;
        const juce::Rectangle<float> name(r.getX() + 18, mid, 72, 20), under(r.getX() + 18, mid + 8, 72, 14);
        put(g, lane.name, name.translated(0, rumble || output ? -6.f : 0.f), Look::text(13), k,
            juce::Justification::centredLeft);
        if (output)
            bandKey(g, under, 10.5f);
        if (rumble)
            put(g, "White: bass", under, Look::text(10.5f), col::dim, juce::Justification::centredLeft);
        put(g, on ? laneText(lane, now) : juce::String("Off"), {x0 + w + 2, mid, 48, 20}, Look::figures(14), k,
            juce::Justification::centredRight);
        if (on)
            put(g, laneText(lane, most), {x0 + w + 52, mid, 48, 20}, Look::figures(14), col::dim,
                juce::Justification::centredRight);
    }
    const float ty = y0 + 6 * lh + 3;
    for (int i = 0; i < 4; ++i)
        put(g, juce::String(i - 3) + " s", juce::Rectangle<float>(50, 14).withCentre({x0 + w * (float)i / 3, ty + 8}),
            Look::text(11.5f), col::dim);
    put(g, "Now", {x0 + w + 2, ty + 1, 48, 14}, Look::text(11.5f), col::dim, juce::Justification::centredRight);
    put(g, "Most", {x0 + w + 52, ty + 1, 48, 14}, Look::text(11.5f), col::dim, juce::Justification::centredRight);
}
