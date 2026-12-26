#include "PluginEditor.h"

static const juce::Rectangle<int> drawBox{16, 56, 968, 428}, row{16, 496, 968, 126};
static const double grids[]{0, 1, 0.5, 0.25, 0.125, 1.0 / 3, 1.0 / 6};

static std::vector<ui::Choice::Item> slotItems() {
    std::vector<ui::Choice::Item> items;
    for (int i = 1; i <= Bank::size; ++i)
        items.push_back({juce::String(i), "Pattern " + juce::String(i) +
                                              ". Each one has its own two curves. Automate Pattern to switch between "
                                              "them during the song."});
    return items;
}

ClutchEditor::ClutchEditor(ClutchProcessor &pr)
    : Window(pr, 1000, 636), p(pr), timeView(pr, tools, false), volumeView(pr, tools, true),
      timeOn(pr.state, "time", "Time", "Switches the time curve on or off."),
      volumeOn(pr.state, "volume", "Volume", "Switches the volume curve on or off."),
      bypass(pr.state, "bypass", "Bypass", "Plays the original sound."),
      slots(*pr.state.getParameter("pattern"), slotItems(), 4, 4, 4, [&pr] { pr.aboutToSelect(); }),
      timeSmooth(pr.state, "timefade", "Time smooth",
                 "How long jumps take to blend. Short is tight, long is soft. Turn it up if you hear clicks."),
      lows(pr.state, "lows", "Keep lows",
           "Everything below this frequency ignores the time curve, so your sub stays solid."),
      amount(pr.state, "amount", "Volume amount", "How much the volume curve does. At 0 % it does nothing."),
      volumeSmooth(pr.state, "volumefade", "Volume smooth",
                   "How long volume jumps take. Turn it up if you hear clicks."),
      mix(pr.state, "mix", "Mix", "Blends the original sound back in. Usually best at 100 %."),
      nudge(pr.state, "nudge", "Nudge", "Moves the curves later or earlier. Use it if they feel off the beat.") {
    add({&timeView, &volumeView, &timeSmooth, &lows, &amount, &volumeSmooth, &mix, &nudge});
    setUpTop();
    setUpTools();
    add({&timeOn, &volumeOn, &bypass, &slots});
    focus(timeView);
    open();
    tick();
    startTimerHz(40);
}
ClutchEditor::~ClutchEditor() { stopTimer(); }

void ClutchEditor::setUpTop() {
    add({&presetBar});
    auto &b = presetBar;
    b.folder = ClutchProcessor::presetDir();
    b.extension = "clutch";
    b.newName = "My pattern";
    b.builtIn = (int)presets::all().size();
    b.builtInNow = [this] { return builtInNow(); };
    b.savedNow = [this] {
        const auto now = p.pattern();
        return now.note == rhp::savedByUser ? now.name : juce::String();
    };
    b.loadBuiltIn = [this](int i) { load(i); };
    b.undo = [this] { p.undo(); };
    b.redo = [this] { p.redo(); };
    b.load = [this](const juce::File &f) { return p.loadPreset(f); };
    b.save = [this](const juce::File &f) { return p.savePreset(f); };
    b.say = [this](const juce::String &s) { say(s); };
    b.fillMenu = [this, &b](juce::PopupMenu &m) {
        const auto &all = presets::all();
        const int now = builtInNow();
        auto safe = juce::Component::SafePointer<ClutchEditor>(this);
        m.addItem("Flat: start from nothing", true, now < 0 && b.savedNow().isEmpty(), [safe] {
            if (safe)
                safe->p.loadPreset(Pattern());
        });
        m.addSeparator();
        for (auto &c : presets::categories()) {
            juce::PopupMenu sub;
            bool here = false;
            for (int i = 0; i < (int)all.size(); ++i)
                if (const auto &pr = all[(size_t)i]; pr.category == c) {
                    const bool on = i == now;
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
    help(b.saveBtn,
         "Saves the curves, knobs and switches as your own preset. It shows up at the bottom of the preset menu.");
}
void ClutchEditor::setUpTools() {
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
        help(actions[i], juce::String(actionHelp[i]) + " Works on the brighter curve, the one you clicked last.");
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
    depth.addItem("Near view", 1);
    depth.addItem("Far view", 2);
    depth.onChange = [this] { timeView.setDepth(depth.getSelectedId()); };
    help(depth, "How far back the picture reaches. Far shows twice as much, for long reverses.");
    body.addAndMakeVisible(depth);
}
void ClutchEditor::focus(CurveView &v) {
    auto &other = &v == &timeView ? volumeView : timeView;
    v.focused = true;
    if (other.focused) {
        other.focused = false;
        other.clearSelection();
    }
}

// Presets
void ClutchEditor::load(int i) { p.loadPreset(presets::all()[(size_t)i].pattern); }
int ClutchEditor::builtInNow() const {
    const auto &all = presets::all();
    const auto now = p.pattern();
    for (int i = 0; i < (int)all.size() && now.note != rhp::savedByUser; ++i)
        if (all[(size_t)i].pattern.name == now.name)
            return i;
    return -1;
}
// Layout and painting
void ClutchEditor::layout() {
    presetBar.setBounds(128, 12, 480, 30);
    bypass.setBounds(W - 90, 12, 74, 30);

    int x = drawBox.getX();
    const int y = drawBox.getY();
    const int widths[]{66, 100, 62};
    for (int i = 0; i < 3; ++i) {
        modes[i].setBounds(x, y, widths[i], 28);
        x += widths[i] + 4;
    }
    grid.setBounds(x + 4, y, 140, 28);
    x = drawBox.getRight();
    for (int i = 6; --i >= 0;) {
        const int w = i == 2 || i == 4 ? 56 : 46;
        x -= w;
        actions[i].setBounds(x, y, w, 28);
        x -= 4;
    }
    // Each curve has its switch and menus on its left, level with the top of its frame.
    const int left = drawBox.getX(), wide = 108, curveX = left + wide + 2, curveW = drawBox.getRight() - curveX;
    timeView.setBounds(curveX, 90, curveW, 238);
    timeOn.setBounds(left, 112, wide, 30);
    timeLength.setBounds(left, 148, wide, 28);
    depth.setBounds(left, 182, wide, 28);
    slots.setBounds(left, 252, wide, 60);
    volumeView.setBounds(curveX, 336, curveW, 148);
    volumeOn.setBounds(left, 336, wide, 30);
    volumeLength.setBounds(left, 372, wide, 28);

    ui::Knob *const knobs[]{&lows, &timeSmooth, &volumeSmooth, &amount, &mix, &nudge};
    const int n = (int)std::size(knobs), kw = 96, kh = 126;
    const float gap = (float)(row.getWidth() - n * kw) / (float)(n + 1);
    for (int i = 0; i < n; ++i)
        knobs[i]->setBounds(row.getX() + juce::roundToInt(gap + (float)i * (gap + (float)kw)),
                            row.getCentreY() - kh / 2, kw, kh);
}
void ClutchEditor::draw(juce::Graphics &g) {
    g.setColour(col::text);
    g.setFont(Look::figures(25));
    g.drawText("Clutch", 18, 10, 106, 34, juce::Justification::left);
    g.setColour(col::dim);
    g.setFont(Look::text(theme::labelText));
    g.drawText("Pattern", slots.getBounds().translated(0, -24).withHeight(20), juce::Justification::centred);
    // Only when something needs saying, such as a preset that would not open.
    g.setColour(col::dim);
    g.setFont(Look::text(13));
    g.drawFittedText(message(), {620, 8, 280, 38}, juce::Justification::centredLeft, 2, 0.8f);
}
void ClutchEditor::tick() {
    timeView.refresh();
    volumeView.refresh();
    const auto s = p.pattern();
    presetBar.show(s.name, p.edited(), p.canUndo(), p.canRedo());
    // Slots with something in them stand out from the empty ones.
    for (int i = 0; i < Bank::size; ++i) {
        const auto c = p.pattern(i).isFlat() ? col::rule : col::text;
        slots.buttons[i]->setColour(juce::TextButton::textColourOffId, c);
    }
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

    // Everything else redraws itself.
    if (shown.changed(message()))
        body.repaint();
}
