#include "PluginEditor.h"

static const juce::Rectangle<int> drawBox{16, 54, 872, 672}, adjust{904, 54, 200, 672};
static const double grids[]{0, 1, 0.5, 0.25, 0.125, 1.0 / 3, 1.0 / 6};

DeadTimeEditor::DeadTimeEditor(DeadTimeProcessor &pr)
    : Window(pr, 1120, 760), p(pr), timeView(pr, tools, false), volumeView(pr, tools, true),
      timeOn(pr.state, "time", "On", "Switches the time curve on or off."),
      volumeOn(pr.state, "volume", "On", "Switches the volume curve on or off."),
      bypass(pr.state, "bypass", "Bypass", "Plays the original sound."),
      timeSmooth(pr.state, "timefade", "Smooth",
                 "How long jumps take to blend. Short is tight, long is soft. Turn it up if you hear clicks."),
      lows(pr.state, "lows", "Keep lows",
           "Everything below this frequency ignores the time curve, so your sub stays solid."),
      amount(pr.state, "amount", "Amount", "How much the volume curve does. At 0 % it does nothing."),
      volumeSmooth(pr.state, "volumefade", "Smooth", "How long volume jumps take. Turn it up if you hear clicks."),
      mix(pr.state, "mix", "Mix", "Blends the original sound back in. Usually best at 100 %."),
      nudge(pr.state, "nudge", "Nudge", "Moves the curves later or earlier. Use it if they feel off the beat.") {
    add({&timeView, &volumeView, &timeSmooth, &lows, &amount, &volumeSmooth, &mix, &nudge});
    setUpTop();
    setUpTools();
    add({&timeOn, &volumeOn, &bypass});
    focus(timeView);
    open();
    tick();
    startTimerHz(40);
}
DeadTimeEditor::~DeadTimeEditor() { stopTimer(); }

void DeadTimeEditor::setUpTop() {
    add({&presetBar});
    auto &b = presetBar;
    b.folder = DeadTimeProcessor::presetDir();
    b.extension = "deadtime";
    b.newName = "My pattern";
    b.step = [this](int by) { stepPreset(by); };
    b.undo = [this] { p.undo(); };
    b.redo = [this] { p.redo(); };
    b.load = [this](const juce::File &f) { return p.loadPreset(f); };
    b.save = [this](const juce::File &f) { return p.savePreset(f); };
    b.say = [this](const juce::String &s) { say(s); };
    b.fillMenu = [this](juce::PopupMenu &m) {
        const auto &all = presets::all();
        const auto name = p.pattern().name;
        auto safe = juce::Component::SafePointer<DeadTimeEditor>(this);
        m.addItem("Flat: start from nothing", true, name == "Flat", [safe] {
            if (safe) {
                safe->p.checkpoint();
                safe->p.setPattern({});
            }
        });
        m.addSeparator();
        for (auto &c : presets::categories()) {
            juce::PopupMenu sub;
            bool here = false;
            for (int i = 0; i < (int)all.size(); ++i)
                if (const auto &pr = all[(size_t)i]; pr.category == c) {
                    const bool on = pr.pattern.name == name;
                    here |= on;
                    sub.addItem(pr.pattern.name, true, on, [safe, i] {
                        if (safe)
                            safe->load(i);
                    });
                }
            m.addSubMenu(c, sub, true, nullptr, here);
        }
    };
    help(b.name, "Presets, grouped by technique. Pick one to hear it, then draw on it to make it yours.");
    help(b.next, "The next preset. Keep clicking to try them all while the song plays.");
    help(b.saveBtn, "Saves both curves as your own preset. It shows up at the bottom of the preset menu.");
    help(b.undoBtn, "Takes back the last drawing or preset change.");
}
void DeadTimeEditor::setUpTools() {
    const char *modeHelp[]{"Add, move and bend points.",
                           "Paint flat steps, one per grid square. Good for stutters and gates.",
                           "Select a part of a curve to copy, flip or repeat."};
    for (int i = 0; i < 3; ++i) {
        body.addAndMakeVisible(modes[i]);
        help(modes[i], modeHelp[i]);
        modes[i].onClick = [this, i] {
            tools.mode = (Tools::Mode)i;
            if (i != Tools::Select) {
                timeView.clearSelection();
                volumeView.clearSelection();
            }
            for (int k = 0; k < 3; ++k)
                modes[k].setToggleState(k == i, juce::dontSendNotification);
        };
    }
    modes[0].setToggleState(true, juce::dontSendNotification);
    const char *actionHelp[]{
        "Copies the selected part, or the whole curve.",
        "Pastes at the start of the selection, or the start of the loop.",
        "Swaps left and right.",
        "Swaps up and down.",
        "With a selection: copies it until the loop is full. Without: plays the curve twice per loop.",
        "Makes the selected part, or the whole curve, do nothing."};
    void (CurveView::*run[])(){&CurveView::copy, &CurveView::paste,  &CurveView::mirror,
                               &CurveView::flip, &CurveView::repeat, &CurveView::clear};
    for (int i = 0; i < 6; ++i) {
        body.addAndMakeVisible(actions[i]);
        help(actions[i], juce::String(actionHelp[i]) + " Works on the curve with the " ACCENT_NAME " outline.");
        actions[i].onClick = [this, f = run[i]] { (focused().*f)(); };
    }
    int id = 1;
    for (auto *n :
         {"Grid off", "Grid 1/4", "Grid 1/8", "Grid 1/16", "Grid 1/32", "Grid 1/8 triplet", "Grid 1/16 triplet"})
        grid.addItem(n, id++);
    grid.setSelectedId(4, juce::dontSendNotification);
    grid.onChange = [this] { tools.grid = grids[grid.getSelectedId() - 1]; };
    help(grid, "Points and steps line up with this grid. Hold Cmd while dragging to ignore it.");
    body.addAndMakeVisible(grid);

    for (auto [box, view] : {std::pair{&timeLength, &timeView}, {&volumeLength, &volumeView}}) {
        for (int i = 0; i < 5; ++i)
            box->addItem(lengths::name(lengths::bars[i]), i + 1);
        box->onChange = [box, view] { view->setBars(lengths::bars[box->getSelectedId() - 1]); };
        help(*box, "How long this curve takes before it starts again. The speeds you drew stay the same.");
        body.addAndMakeVisible(box);
        view->onFocus = [this, view] { focus(*view); };
    }
    depth.addItem("Near", 1);
    depth.addItem("Far", 2);
    depth.onChange = [this] { timeView.setDepth(depth.getSelectedId()); };
    help(depth, "How far back the picture reaches. Far shows twice as much, for long reverses.");
    body.addAndMakeVisible(depth);
}
void DeadTimeEditor::focus(CurveView &v) {
    auto &other = &v == &timeView ? volumeView : timeView;
    v.focused = true;
    if (other.focused) {
        other.focused = false;
        other.clearSelection();
    }
}

// Presets
void DeadTimeEditor::load(int i) {
    const auto &all = presets::all();
    if (i < 0 || i >= (int)all.size())
        return;
    p.checkpoint();
    p.setPattern(all[(size_t)i].pattern);
}
void DeadTimeEditor::stepPreset(int by) {
    const auto &all = presets::all();
    const auto name = p.pattern().name;
    int at = by > 0 ? -1 : 0;
    for (int i = 0; i < (int)all.size(); ++i)
        if (all[(size_t)i].pattern.name == name)
            at = i;
    load((at + by + (int)all.size()) % (int)all.size());
}
// Layout and painting
void DeadTimeEditor::layout() {
    presetBar.setBounds(172, 12, 526, 30);

    int x = drawBox.getX() + 10;
    const int y = 92;
    const int widths[]{66, 100, 62};
    for (int i = 0; i < 3; ++i) {
        modes[i].setBounds(x, y, widths[i], 28);
        x += widths[i] + 4;
    }
    grid.setBounds(x + 4, y, 140, 28);
    x = drawBox.getRight() - 10;
    for (int i = 6; --i >= 0;) {
        const int w = i == 2 || i == 4 ? 56 : 46;
        x -= w;
        actions[i].setBounds(x, y, w, 28);
        x -= 4;
    }
    timeLength.setBounds(drawBox.getRight() - 112, 130, 102, 26);
    depth.setBounds(drawBox.getRight() - 254, 130, 80, 26);
    timeView.setBounds(drawBox.getX() + 4, 160, drawBox.getWidth() - 14, 316);
    volumeLength.setBounds(drawBox.getRight() - 112, 486, 102, 26);
    volumeView.setBounds(drawBox.getX() + 4, 516, drawBox.getWidth() - 14, 204);

    const int kx = adjust.getX() + 6, kw = 92;
    auto section = [&](int top, juce::Button &on, ui::Knob &a, ui::Knob &b) {
        on.setBounds(adjust.getRight() - 72, top, 62, 26);
        a.setBounds(kx, top + 38, kw, 138);
        b.setBounds(kx + kw + 4, top + 38, kw, 138);
    };
    section(96, timeOn, timeSmooth, lows);
    section(310, volumeOn, amount, volumeSmooth);
    section(524, bypass, mix, nudge);
}
void DeadTimeEditor::draw(juce::Graphics &g) {
    using J = juce::Justification;
    auto text = [&](const juce::String &s, int x, int y, int w, int h, float size, juce::Colour k, bool bold = false,
                    J j = J::centredLeft) {
        g.setColour(k);
        g.setFont(Look::text(size, bold));
        g.drawText(s, x, y, w, h, j, true);
    };
    g.setColour(col::text);
    g.setFont(Look::figures(25));
    g.drawText("Dead Time", 18, 10, 150, 34, J::left);
    g.setColour(col::dim);
    g.setFont(Look::text(14));
    g.drawFittedText(p.pattern().note, {716, 8, W - 732, 38}, J::centredLeft, 2, 1.f);

    for (auto &r : {drawBox, adjust})
        ::draw::panel(g, r.toFloat());
    text("Draw", drawBox.getX() + 10, 62, 80, 24, 17, col::text, true);
    text("Adjust", adjust.getX() + 10, 62, 180, 24, 17, col::text, true);
    text("Click to add a point. Drag a line to bend it. Double-click a point to delete it.", drawBox.getX() + 70, 62,
         700, 24, 14, col::dim);
    text("Time", drawBox.getX() + 10, 130, 60, 26, 16, col::text, true);
    text("How far back to play from", drawBox.getX() + 66, 130, 260, 26, 13, col::dim);
    text("Volume", drawBox.getX() + 10, 486, 80, 26, 16, col::text, true);
    text("How loud it is", drawBox.getX() + 84, 486, 260, 26, 13, col::dim);
    text("Length", timeLength.getX() - 62, 130, 56, 26, 13, col::dim, false, J::centredRight);
    text("Length", volumeLength.getX() - 62, 486, 56, 26, 13, col::dim, false, J::centredRight);
    text("View", depth.getX() - 52, 130, 46, 26, 13, col::dim, false, J::centredRight);
    int n = 0;
    for (auto *s : {"Time", "Volume", "Output"}) {
        const int top = 96 + 214 * n++;
        text(s, adjust.getX() + 12, top, 100, 26, 16, col::text, true);
        if (n > 1) {
            g.setColour(col::rule);
            g.fillRect(adjust.getX() + 10, top - 14, adjust.getWidth() - 20, 1);
        }
    }
    text(helpText, 18, 731, W - 240, 22, 14, col::dim);
    const bool playing = p.view().playing;
    text(playing ? juce::String(p.view().bpm.load(), 1) + " bpm" : juce::String("Stopped"), W - 216, 731, 198, 22, 14,
         playing ? col::ion : col::dim, false, J::centredRight);
}
void DeadTimeEditor::tick() {
    timeView.refresh();
    volumeView.refresh();
    const auto s = p.pattern();
    presetBar.show(s.name, s.edited, p.canUndo(), p.canRedo());
    auto show = [](juce::ComboBox &b, double bars) {
        for (int i = 0; i < 5; ++i)
            if (lengths::bars[i] == bars && b.getSelectedId() != i + 1)
                b.setSelectedId(i + 1, juce::dontSendNotification);
    };
    show(timeLength, s.timeBars);
    show(volumeLength, s.volumeBars);
    if (depth.getSelectedId() != timeView.depth())
        depth.setSelectedId(timeView.depth(), juce::dontSendNotification);
    depth.setItemEnabled(1, s.time.highest() <= 1.0001);

    auto h = message();
    if (h.isEmpty())
        h = helpUnderMouse();
    if (h.isEmpty())
        h = p.view().playing
                ? "Choose a preset at the top, draw on the curves, then adjust. Point at anything to see what it does."
                : "Press play in your DAW: the curves follow the song. While it is stopped, sound passes through "
                  "unchanged.";
    helpText = h;
    body.repaint();
}
