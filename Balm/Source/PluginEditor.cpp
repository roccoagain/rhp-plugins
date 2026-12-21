#include "PluginEditor.h"

static const juce::Rectangle<int> graphBox{16, 54, 1088, 446};
static const struct {
    const char *title;
    int x, w;
} panels[]{{"How much", 16, 312},
           {"How fast", 338, 206},
           {"Lows vs highs", 554, 206},
           {"Stereo", 770, 122},
           {"Output", 902, 202}};
static constexpr int panelY = 510, panelH = 212;
static const char *const bandWords[]{"hz", "db", "q", "focus"};

BalmEditor::BalmEditor(BalmProcessor &pr)
    : Window(pr, 1120, 760), p(pr), graph(pr),
      depth(pr.state, "depth", "Depth", "How hard it cuts. Turn it up until the harshness goes, then back a little.",
            [&pr] { pr.checkpoint(); }),
      detail(pr.state, "detail", "Detail",
             "Low makes a few wide cuts. High makes many narrow ones, for single ringing tones.",
             [&pr] { pr.checkpoint(); }),
      maxCut(pr.state, "maxcut", "Max cut", "No frequency is ever turned down more than this.",
             [&pr] { pr.checkpoint(); }),
      attack(pr.state, "attack", "Attack", "How quickly a cut comes in. Longer lets the start of each hit through.",
             [&pr] { pr.checkpoint(); }),
      release(pr.state, "release", "Release", "How quickly a cut lets go. Longer is smoother.",
              [&pr] { pr.checkpoint(); }),
      detailTilt(pr.state, "detailtilt", "Detail",
                 "Right: narrower cuts in the highs, wider in the lows. Left: the opposite.",
                 [&pr] { pr.checkpoint(); }),
      speedTilt(pr.state, "speedtilt", "Speed", "Right: faster in the highs, slower in the lows. Left: the opposite.",
                [&pr] { pr.checkpoint(); }),
      link(pr.state, "link", "Link",
           "At 100 % both sides get the same cuts, so the image stays put. At 0 % each side is on its own.",
           [&pr] { pr.checkpoint(); }),
      mix(pr.state, "mix", "Mix", "Blends the original sound back in.", [&pr] { pr.checkpoint(); }),
      trim(pr.state, "trim", "Wet trim", "Level of the processed sound, to make up for what was cut.",
           [&pr] { pr.checkpoint(); }),
      mode(*pr.state.getParameter("mode"),
           {{"Soft", "Cuts whatever sticks out, however loud or quiet the sound is. The transparent choice."},
            {"Hard", "Cuts more when the sound is louder, like a compressor. For heavier control and effects."}},
           2, 6, 0, [&pr] { pr.checkpoint(); }),
      ms(pr.state, "ms", "Mid/Side", "Works on the middle and the sides instead of left and right."),
      external(pr.state, "external", "Sidechain",
               "Listens to the sidechain input and cuts this track where that one is strong. Choose the source in your "
               "DAW."),
      delta(pr.state, "delta", "Hear cuts",
            "Plays only what is being removed. If you hear the good part of the sound, turn Depth down."),
      live(pr.state, "live", "No latency", "For recording and playing live. Off sounds cleaner; on has no delay."),
      bypass(pr.state, "bypass", "Bypass", "Plays the original sound.") {
    add({&graph, &depth, &detail,    &maxCut,  &attack, &release, &detailTilt, &speedTilt, &link, &mix,
         &trim,  &type,  &removeBtn, &presets, &mode,   &ms,      &external,   &delta,     &live, &bypass});
    setUpPresets();
    help(graph, "Drag a square up to cut more there, down to cut less. Scroll to change its width. It changes where "
                "Balm works, not the tone.");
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
        s.onDragStart = [this] { p.checkpoint(); };
        help(s, texts[i]);
        body.addAndMakeVisible(s);
    }
    graph.onSelect = [this] { showBand(); };
    showBand();

    open();
    tick();
    startTimerHz(30);
}
BalmEditor::~BalmEditor() { stopTimer(); }

void BalmEditor::showBand() {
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

// Presets
void BalmEditor::stepPreset(int by) {
    const auto &all = factoryPresets();
    int at = by > 0 ? -1 : 0;
    for (int i = 0; i < (int)all.size(); ++i)
        if (p.presetName() == all[(size_t)i].name)
            at = i;
    p.loadPreset(all[(size_t)((at + by + (int)all.size()) % (int)all.size())]);
}
void BalmEditor::setUpPresets() {
    presets.folder = BalmProcessor::presetDir();
    presets.extension = "balm";
    presets.newName = "My preset";
    presets.step = [this](int by) { stepPreset(by); };
    presets.undo = [this] { p.undo(); };
    presets.redo = [this] { p.redo(); };
    presets.load = [this](const juce::File &f) { return p.loadPreset(f); };
    presets.save = [this](const juce::File &f) { return p.savePreset(f); };
    presets.say = [this](const juce::String &s) { say(s); };
    presets.fillMenu = [this](juce::PopupMenu &m) {
        auto safe = juce::Component::SafePointer<BalmEditor>(this);
        juce::String group;
        for (auto &f : factoryPresets()) {
            if (group != f.group)
                m.addSectionHeader(group = f.group);
            m.addItem(f.name, true, p.presetName() == f.name, [safe, &f] {
                if (safe)
                    safe->p.loadPreset(f);
            });
        }
    };
    help(presets.name, "Presets, named by the problem they fix. Pick the closest, then adjust Depth.");
}

// Layout and painting
void BalmEditor::layout() {
    presets.setBounds(112, 12, 526, 30);
    graph.setBounds(graphBox.getX() + 4, 88, graphBox.getWidth() - 8, 350);
    type.setBounds(98, 460, 116, 28);
    removeBtn.setBounds(1020, 460, 74, 28);
    for (int i = 0; i < 4; ++i)
        bandSliders[i].setBounds(226 + i * 198, 462, 186, 28);
    const int ky = panelY + 36, kh = 126, by = panelY + panelH - 38, kw = 94;
    auto place = [&](int panel, std::initializer_list<ui::Knob *> knobs) {
        const auto &q = panels[panel];
        const int n = (int)knobs.size(), gap = (q.w - n * kw) / (n + 1);
        int x = q.x + gap;
        for (auto *k : knobs) {
            k->setBounds(x, ky, kw, kh);
            x += kw + gap;
        }
    };
    place(0, {&depth, &detail, &maxCut});
    place(1, {&attack, &release});
    place(2, {&detailTilt, &speedTilt});
    place(4, {&mix, &trim});
    link.setBounds(panels[3].x + 21, ky - 4, 80, 98);
    mode.setBounds(26, by, 292, 28);
    ms.setBounds(panels[3].x + 10, by - 34, 102, 28);
    external.setBounds(panels[3].x + 10, by, 102, 28);
    delta.setBounds(912, by, 88, 28);
    live.setBounds(1004, by, 90, 28);
    bypass.setBounds(W - 90, 12, 74, 30);
}
void BalmEditor::draw(juce::Graphics &g) {
    using J = juce::Justification;
    auto text = [&](const juce::String &s, int x, int y, int w, int h, float size, juce::Colour k, bool bold = false,
                    J j = J::centredLeft) {
        g.setColour(k);
        g.setFont(Look::text(size, bold));
        g.drawText(s, x, y, w, h, j, true);
    };
    g.setColour(col::text);
    g.setFont(Look::figures(25));
    g.drawText("Balm", 18, 10, 90, 34, J::left);
    g.setColour(col::dim);
    g.setFont(Look::text(14));
    g.drawFittedText(p.presetNote(), {652, 8, 364, 38}, J::centredLeft, 2, 1.f);
    ::draw::panel(g, graphBox.toFloat());
    text("Where", 26, 60, 60, 24, 17, col::text, true);
    text("Drag the squares up to cut more there, down to cut less. Double-click to add or remove one.", 92, 60, 760, 24,
         14, col::dim);
    text("In " ACCENT_NAME ": what is being cut (dB)", 850, 60, 244, 24, 13, col::ion, false, J::centredRight);
    if (shownBand >= 0) {
        text("Band " + juce::String(shownBand + 1), 26, 460, 70, 28, 15, col::ion, true);
        int i = 0;
        for (auto *s : {"Frequency", "Sensitivity", "Width", "Focus"})
            text(s, 230 + 198 * i++, 444, 120, 18, 12, col::dim);
    } else
        text("Double-click the graph to add a band.", 26, 460, 400, 28, 14, col::dim);
    for (auto &q : panels) {
        ::draw::panel(g, {(float)q.x, (float)panelY, (float)q.w, (float)panelH});
        text(q.title, q.x + 10, panelY + 6, q.w - 20, 24, 16, col::text, true);
    }
    text("Right = more in the highs", panels[2].x, panelY + panelH - 38, panels[2].w, 28, 12, col::dim, false,
         J::centred);
    text(juce::String("Longer = gentler"), panels[1].x, panelY + panelH - 38, panels[1].w, 28, 12, col::dim, false,
         J::centred);
    text(helpText, 18, 729, W - 240, 24, 14, col::dim);
    const double rate = p.getSampleRate();
    text(rate > 0 ? "Delay " + juce::String(juce::roundToInt(p.getLatencySamples() / rate * 1000)) + " ms"
                  : juce::String(),
         W - 216, 729, 198, 24, 14, col::dim, false, J::centredRight);
}
void BalmEditor::tick() {
    const auto bands = p.bands();
    if (const int b = graph.selected();
        b < 0 || !bands[(size_t)b].on) { // the band went away (preset, undo): pick another
        int next = -1;
        for (int i = 0; i < balm::maxBands; ++i)
            if (bands[(size_t)i].on) {
                next = i;
                if (bands[(size_t)i].type != balm::LowCut)
                    break;
            }
        if (next != b)
            graph.select(next);
    }
    graph.refresh();
    if (shownBand >= 0)
        bandSliders[1].setEnabled(balm::hasGain(bands[(size_t)shownBand].type));
    bandSliders[1].setAlpha(bandSliders[1].isEnabled() ? 1.f : 0.35f);
    presets.show(p.presetName(), p.edited(), p.canUndo(), p.canRedo());

    juce::String h = message();
    if (h.isNotEmpty()) {
    } else if (p.value("external") > 0.5f && !p.sidechainConnected)
        h = "Sidechain is on, but nothing is connected to it. Choose a source in your DAW; until then Balm listens to "
            "this track.";
    else if (p.value("delta") > 0.5f)
        h = "You are hearing only what is being removed. Turn off Hear cuts when you are done.";
    if (h.isEmpty())
        h = helpUnderMouse();
    if (h.isEmpty())
        h = "Choose a preset, turn Depth up until the harshness goes, then press Hear cuts to check what is removed.";
    helpText = h;
    body.repaint();
}
