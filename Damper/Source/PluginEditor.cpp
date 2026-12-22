#include "PluginEditor.h"
#include <PresetMenu.h>

static const juce::Rectangle<int> graphBox{16, 54, 1088, 354};
static const juce::Rectangle<int> row{16, 418, 1088, 164};
static const char *const bandWords[]{"hz", "db", "q", "focus"};

static ui::Knob::Options biggest() {
    ui::Knob::Options o;
    o.kind = ui::Knob::Kind::main;
    return o;
}

DamperEditor::DamperEditor(DamperProcessor &pr)
    : Window(pr, 1120, 598), p(pr), graph(pr),
      depth(*pr.state.getParameter("depth"), "Depth",
            "How hard it cuts. Turn it up until the harshness goes, then back a little.", biggest()),
      detail(pr.state, "detail", "Detail",
             "Low makes a few wide cuts. High makes many narrow ones, for single ringing tones."),
      maxCut(pr.state, "maxcut", "Max cut", "No frequency is ever turned down more than this."),
      attack(pr.state, "attack", "Attack", "How quickly a cut comes in. Longer lets the start of each hit through."),
      release(pr.state, "release", "Release", "How quickly a cut lets go. Longer is smoother."),
      link(pr.state, "link", "Link",
           "At 100 % both sides get the same cuts, so the image stays put. At 0 % each side is on its own."),
      mix(pr.state, "mix", "Mix", "Blends the original sound back in."),
      trim(pr.state, "trim", "Wet trim", "Level of the processed sound, to make up for what was cut."),
      mode(*pr.state.getParameter("mode"),
           {{"Soft", "Cuts whatever sticks out, however loud or quiet the sound is. The transparent choice."},
            {"Hard", "Cuts more when the sound is louder, like a compressor. For heavier control and effects."}},
           1, 0, 6),
      ms(pr.state, "ms", "Mid/Side", "Works on the middle and the sides instead of left and right."),
      external(pr.state, "external", "Sidechain",
               "Listens to the sidechain input and cuts this track where that one is strong. Choose the source in your "
               "DAW."),
      delta(pr.state, "delta", "Hear cuts",
            "Plays only what is being removed. If you hear the good part of the sound, turn Depth down."),
      live(pr.state, "live", "No latency", "For recording and playing live. Off sounds cleaner; on has no delay."),
      bypass(pr.state, "bypass", "Bypass", "Plays the original sound.") {
    add({&graph, &depth, &detail, &maxCut, &attack, &release, &link, &mix, &trim, &type, &removeBtn, &presets, &mode,
         &ms, &external, &delta, &live, &bypass});
    rhp::connect(presets, p, [this](const juce::String &s) { say(s); });
    help(
        graph,
        "Drag a square up to cut more there, down to cut less. Double-click to add or remove one. Scroll to change its "
        "width.");
    type.addItemList({"Bell", "Low cut", "High cut", "Low shelf", "High shelf", "Only here", "Tilt"}, 1);
    help(type,
         "Low cut and High cut leave everything past them alone. Only here works on one region and ignores the rest.");
    help(removeBtn, "Removes this band. Double-clicking its square does the same.");
    removeBtn.onClick = [this] { graph.remove(graph.selected()); };
    const char *names[]{"Frequency", "Sensitivity", "Width", "Focus"};
    const char *texts[]{"Where this band sits.", "Up: cut more here. Down: cut less here.",
                        "How narrow the band is. Higher Q is narrower.",
                        "Left: only the left channel (or the middle, in Mid/Side). Right: only the right channel (or "
                        "the sides). Turn Link down to hear a clear difference."};
    for (int i = 0; i < 4; ++i) {
        auto &s = bandSliders[i];
        s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 76, 24);
        s.setTitle(names[i]);
        help(s, texts[i]);
        body.addAndMakeVisible(s);
    }
    graph.onSelect = [this] { showBand(); };
    showBand();

    open();
    tick();
    startTimerHz(30);
}
DamperEditor::~DamperEditor() { stopTimer(); }

void DamperEditor::showBand() {
    const int b = graph.selected();
    if (b == shownBand)
        return;
    shownBand = b;
    typeLink.reset();
    for (auto &l : bandLinks)
        l.reset();
    type.setVisible(b >= 0);
    removeBtn.setVisible(b >= 0);
    for (auto &s : bandSliders)
        s.setVisible(b >= 0);
    if (b < 0)
        return;
    typeLink = std::make_unique<ui::State::ComboBoxAttachment>(p.state, p.bandId(b, "type"), type);
    for (int i = 0; i < 4; ++i)
        bandLinks[i] =
            std::make_unique<ui::State::SliderAttachment>(p.state, p.bandId(b, bandWords[i]), bandSliders[i]);
}

// Layout and painting
void DamperEditor::layout() {
    presets.setBounds(128, 12, 480, 30);
    graph.setBounds(graphBox.getX() + 4, 62, graphBox.getWidth() - 8, 284);
    type.setBounds(98, 368, 116, 28);
    removeBtn.setBounds(1020, 368, 74, 28);
    for (int i = 0; i < 4; ++i)
        bandSliders[i].setBounds(226 + i * 198, 370, 186, 28);
    // One row, evenly spaced, with Depth the biggest. Buttons stand beside the knobs they go with, two high, level with
    // the dials. The tilts are not here: they are rarely needed, and the DAW still lists them.
    const int kh = 126, kw = 82, bh = 30, ky = row.getCentreY() - kh / 2, by = ky + 63 - bh - 3;
    juce::Component sides; // stands for Mid/Side over Sidechain
    const std::pair<juce::Component *, int> items[]{{&depth, 124}, {&mode, 72},    {&detail, kw}, {&maxCut, kw},
                                                    {&attack, kw}, {&release, kw}, {&link, kw},   {&sides, 92},
                                                    {&mix, kw},    {&trim, kw}};
    int used = 0;
    for (auto &[c, w] : items)
        used += w;
    const float gap = (float)(row.getWidth() - used) / (float)(std::size(items) + 1);
    float x = (float)row.getX() + gap;
    for (auto &[c, w] : items) {
        if (c == &depth)
            c->setBounds(juce::roundToInt(x), row.getY() + 8, w, row.getHeight() - 16);
        else if (w == kw)
            c->setBounds(juce::roundToInt(x), ky, w, kh);
        else
            c->setBounds(juce::roundToInt(x), by, w, 2 * bh + 6);
        x += (float)w + gap;
    }
    ms.setBounds(sides.getBounds().removeFromTop(bh));
    external.setBounds(sides.getBounds().removeFromBottom(bh));
    // For the whole plugin, at the top.
    bypass.setBounds(W - 90, 12, 74, 30);
    live.setBounds(W - 192, 12, 96, 30);
    delta.setBounds(W - 288, 12, 90, 30);
}
void DamperEditor::draw(juce::Graphics &g) {
    using J = juce::Justification;
    auto text = [&](const juce::String &s, int x, int y, int w, int h, float size, juce::Colour k, bool bold = false,
                    J j = J::centredLeft) {
        g.setColour(k);
        g.setFont(Look::text(size, bold));
        g.drawText(s, x, y, w, h, j, true);
    };
    g.setColour(col::text);
    g.setFont(Look::figures(25));
    g.drawText("Damper", 18, 10, 106, 34, J::left);
    ::draw::panel(g, graphBox.toFloat());
    if (shownBand >= 0) {
        text("Band " + juce::String(shownBand + 1), 26, 368, 70, 28, 15, col::ion, true);
        int i = 0;
        for (auto *s : {"Frequency", "Sensitivity", "Width", "Focus"})
            text(s, 230 + 198 * i++, 352, 120, 18, 12, col::dim);
    }
    ::draw::panel(g, row.toFloat());
    g.setColour(col::dim);
    g.setFont(Look::text(13));
    g.drawFittedText(notice, {620, 8, 202, 38}, J::centredLeft, 2, 0.8f);
}
void DamperEditor::tick() {
    const auto bands = p.bands();
    if (const int b = graph.selected();
        b < 0 || !bands[(size_t)b].on) { // the band went away (preset, undo): pick another
        int next = -1;
        for (int i = 0; i < damper::maxBands; ++i)
            if (bands[(size_t)i].on) {
                next = i;
                if (bands[(size_t)i].type != damper::LowCut)
                    break;
            }
        if (next != b)
            graph.select(next);
    }
    graph.refresh();
    if (shownBand >= 0) {
        bandSliders[1].setEnabled(damper::hasGain(bands[(size_t)shownBand].type));
        bandSliders[2].setEnabled(damper::hasWidth(bands[(size_t)shownBand].type));
    }
    for (int i : {1, 2})
        bandSliders[i].setAlpha(bandSliders[i].isEnabled() ? 1.f : 0.35f);
    presets.show(p.presetName(), p.edited(), p.canUndo(), p.canRedo());

    notice = message();
    if (notice.isEmpty() && p.value("external") > 0.5f) {
        if (!p.sidechainConnected)
            notice = "No sidechain connected";
        else if (p.sidechainQuietFor > 3)
            notice = "The sidechain is silent";
    }
    body.repaint();
}
