#include "PluginEditor.h"
using pitched::Note;

static const juce::Rectangle<int> notesBox{16, 54, 1168, 456}, tuneBox{16, 520, 330, 202}, timeBox{356, 520, 196, 202},
    oneBox{562, 520, 622, 202};

NoteKnob::NoteKnob(PitchEditorProcessor &pr, const juce::String &name, const juce::String &helpText, double lo,
                   double hi, double normal, const juce::String &unit, std::function<double(const Note &)> g,
                   std::function<void(Note &, float)> s)
    : p(pr), label(name), get(std::move(g)), set(std::move(s)) {
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 84, 20);
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setRange(lo, hi, unit == " %" || unit == " ct" ? 1 : 0.1);
    slider.setDoubleClickReturnValue(true, normal);
    slider.setTitle(name);
    slider.setWantsKeyboardFocus(true);
    const bool sign = lo < 0;
    slider.textFromValueFunction = [unit, sign](double v) {
        const int places = unit == " %" || unit == " ct" ? 0 : 1;
        const auto text = places ? juce::String(v, 1) : juce::String(juce::roundToInt(v));
        return (sign && v > 0.04 ? "+" : "") + text + unit;
    };
    slider.valueFromTextFunction = [](const juce::String &t) { return t.getDoubleValue(); };
    slider.onDragStart = [this] {
        dragging = true;
        p.edit();
    };
    slider.onDragEnd = [this] { dragging = false; };
    slider.onValueChange = [this] {
        if (p.selected() == 0)
            return;
        const juce::ScopedLock hold(p.docLock);
        if (!dragging)
            p.edit();
        p.forEachNote([this](Clip &c, int i) {
            if (auto &n = c.notes[(size_t)i]; n.selected)
                set(n, (float)slider.getValue());
        });
        p.changed();
    };
    slider.setValue(normal, juce::dontSendNotification);
    slider.updateText();
    addAndMakeVisible(slider);
    help(*this, helpText + " Double-click to reset.");
}
void NoteKnob::refresh(const Note *n) {
    if (isEnabled() != (n != nullptr)) {
        setEnabled(n != nullptr);
        setAlpha(n ? 1.f : 0.35f);
    }
    if (n && !dragging && !slider.isMouseButtonDown()) {
        slider.setValue(get(*n), juce::dontSendNotification);
        slider.updateText();
    }
}
void NoteKnob::paint(juce::Graphics &g) {
    g.setColour(col::text);
    g.setFont(Look::text(theme::labelText));
    g.drawText(label, getLocalBounds().removeFromTop(18), juce::Justification::centred);
}

PitchEditorEditor::PitchEditorEditor(PitchEditorProcessor &pr)
    : Window(pr, 1200, 760), notes(pr), p(pr),
      bypass(pr.state, "bypass", "Original", "Plays the track as it was, to compare."),
      key(*pr.state.getParameter("key"), keyNames(), "Key", "The key of the song."),
      scale(*pr.state.getParameter("scale"), scaleNames(), "Scale",
            "The notes to tune to. The lighter rows above are the notes of the key."),
      grid(*pr.state.getParameter("grid"), gridNames(), "Grid", "The lines that notes are moved to."),
      tune(pr.state, "tune", "Strength", "How close to the exact note. 100 % is all the way."),
      tighten(pr.state, "tighten", "Strength", "How close to the grid. 100 % is all the way.") {
    add({&notes, &cover, &captureBtn, &undoBtn, &redoBtn, &fitBtn, &bypass, &key, &scale, &findKey, &tune, &tuneBtn,
         &grid, &tighten, &tightenBtn, &splitBtn, &joinBtn, &muteBtn, &resetBtn});
    cover.setInterceptsMouseClicks(false, false);
    cover.onPaint = [this](juce::Graphics &g) { drawOverNotes(g); };
    notes.say = [this](const juce::String &s) { say(s); };
    notes.onSplitDone = [this] { splitBtn.setToggleState(false, juce::dontSendNotification); };

    help(captureBtn, "Records what is on this track while your DAW plays, and finds the notes in it.");
    captureBtn.onClick = [this] {
        if (p.capture() == PitchEditorProcessor::Capture::idle)
            p.startCapture();
        else
            p.stopCapture();
        tick();
    };
    undoBtn.onClick = [this] { p.undo(); };
    redoBtn.onClick = [this] { p.redo(); };
    fitBtn.onClick = [this] { notes.fit(); };
    help(fitBtn, "Zooms out to show every note.");
    help(findKey, "Works out the key from the notes that were sung, and sets Key and Scale.");
    findKey.onClick = [this] {
        const auto k = p.detectKey();
        say(k.isEmpty() ? "Not enough singing to tell the key."
                        : "It sounds like " + k + ". Change Key and Scale if you know better.");
    };
    help(tuneBtn,
         "Moves notes to the nearest note of the key. Changes the selected notes, or all if none are selected.");
    tuneBtn.onClick = [this] { p.tune(); };
    help(tightenBtn,
         "Moves the start of each vowel to the grid. Changes the selected notes, or all if none are selected.");
    tightenBtn.onClick = [this] { p.tighten(); };

    auto knob = [this](const char *name, const char *text, double lo, double hi, double normal, const char *unit,
                       std::function<double(const Note &)> get, std::function<void(Note &, float)> set) {
        body.addAndMakeVisible(knobs.add(new NoteKnob(p, name, text, lo, hi, normal, unit, get, set)));
    };
    knob(
        "Fine", "Hundredths of a semitone, up or down from the note.", -49, 49, 0, " ct",
        [](const Note &n) { return n.pitched ? std::round((n.pitch - std::round(n.pitch)) * 100) : 0.; },
        [](Note &n, float v) {
            if (n.pitched)
                n.pitch = std::round(n.pitch) + v / 100;
        });
    knob(
        "Vibrato", "Fast wobble and slides. 0 % is flat, the hard-tuned sound; over 100 % exaggerates.", 0, 200, 100,
        " %", [](const Note &n) { return n.vibrato * 100; }, [](Note &n, float v) { n.vibrato = v / 100; });
    knob(
        "Drift", "Slow wandering off the note. 0 % holds the note steady and leaves the vibrato alone.", 0, 200, 100,
        " %", [](const Note &n) { return n.drift * 100; }, [](Note &n, float v) { n.drift = v / 100; });
    knob(
        "Formant", "The size of the throat. Left is bigger and darker, right is smaller and brighter.", -12, 12, 0,
        " st", [](const Note &n) { return n.formant; }, [](Note &n, float v) { n.formant = v; });
    knob(
        "Level", "How loud the note is.", -18, 18, 0, " dB", [](const Note &n) { return n.gain; },
        [](Note &n, float v) { n.gain = v; });
    knob(
        "Esses", "How loud S, T and breath sounds in the note are.", -18, 18, 0, " dB",
        [](const Note &n) { return n.esses; }, [](Note &n, float v) { n.esses = v; });

    help(splitBtn, "Then click a note where you want to cut it in two.");
    splitBtn.setClickingTogglesState(true);
    splitBtn.onClick = [this] { notes.setSplitting(splitBtn.getToggleState()); };
    help(joinBtn, "Makes one note of selected notes that touch.");
    joinBtn.onClick = [this] {
        const juce::ScopedLock hold(p.docLock);
        p.edit();
        bool any = false;
        for (auto &c : p.doc)
            if (c.take->ready())
                for (int i = (int)c.notes.size() - 2; i >= 0; --i)
                    if (c.notes[(size_t)i].selected && c.notes[(size_t)i + 1].selected)
                        any |= pitched::Editor{c.take->an, c.notes}.join(i);
        p.changed();
        if (!any) {
            p.undo();
            say("Select two or more notes that touch each other, then press Join.");
        }
    };
    help(muteBtn, "Silences the selected notes, or brings them back. The Delete key does the same.");
    muteBtn.onClick = [this] { notes.muteSelected(); };
    help(resetBtn, "Puts the selected notes back to how they were sung.");
    resetBtn.onClick = [this] {
        const juce::ScopedLock hold(p.docLock);
        p.edit();
        for (auto &c : p.doc)
            if (c.take->ready())
                for (int pass = 0; pass < 2; ++pass) // neighbours can be in each other's way the first time
                    for (int i = 0; i < (int)c.notes.size(); ++i)
                        if (c.notes[(size_t)i].selected)
                            pitched::Editor{c.take->an, c.notes}.reset(i);
        p.changed();
    };
    open();
    tick();
    startTimerHz(30);
}

void PitchEditorEditor::layout() {
    captureBtn.setBounds(200, 12, 190, 30);
    fitBtn.setBounds(W - 416, 12, 96, 30);
    undoBtn.setBounds(W - 310, 12, 80, 30);
    redoBtn.setBounds(W - 220, 12, 80, 30);
    bypass.setBounds(W - 130, 12, 114, 30);
    notes.setBounds(notesBox.reduced(6));
    cover.setBounds(notes.getBounds());
    const int tx = tuneBox.getX(), ty = tuneBox.getY();
    key.setBounds(tx + 10, ty + 32, 74, 52);
    scale.setBounds(tx + 86, ty + 32, 140, 52);
    findKey.setBounds(tx + 13, ty + 92, 210, 28);
    tune.setBounds(tx + 232, ty + 32, 90, 120);
    tuneBtn.setBounds(tx + 13, ty + 162, tuneBox.getWidth() - 26, 30);
    const int gx = timeBox.getX();
    grid.setBounds(gx + 8, ty + 32, 100, 52);
    tighten.setBounds(gx + 104, ty + 32, 88, 120);
    tightenBtn.setBounds(gx + 11, ty + 162, timeBox.getWidth() - 22, 30);
    const int ox = oneBox.getX(), w = (oneBox.getWidth() - 20) / 6;
    for (int i = 0; i < knobs.size(); ++i)
        knobs[i]->setBounds(ox + 10 + i * w + (w - 90) / 2, ty + 32, 90, 120);
    juce::TextButton *buttons[]{&splitBtn, &joinBtn, &muteBtn, &resetBtn};
    const int bw = (oneBox.getWidth() - 22 - 3 * 8) / 4;
    for (int i = 0; i < 4; ++i)
        buttons[i]->setBounds(ox + 11 + i * (bw + 8), ty + 162, bw, 30);
}
void PitchEditorEditor::draw(juce::Graphics &g) {
    using J = juce::Justification;
    auto text = [&](const juce::String &s, juce::Rectangle<int> r, float size, juce::Colour k, bool bold = false,
                    J j = J::centredLeft) {
        g.setColour(k);
        g.setFont(Look::text(size, bold));
        g.drawText(s, r, j, true);
    };
    g.setColour(col::text);
    g.setFont(Look::figures(25));
    g.drawText("Pitch Editor", 18, 10, 190, 34, J::left);
    text(status, {404, 12, W - 416 - 414, 30}, 14, col::dim);
    for (auto &b : {notesBox, tuneBox, timeBox, oneBox})
        ::draw::panel(g, b.toFloat());
    text("In tune", tuneBox.withHeight(28).translated(12, 3), 17, col::text, true);
    text("In time", timeBox.withHeight(28).translated(12, 3), 17, col::text, true);
    text("Selected notes", oneBox.withHeight(28).translated(12, 3), 17, col::text, true);
    text(shownSelected > 0 ? juce::String(shownSelected) + " selected" : "Click a note above to change it here",
         oneBox.withHeight(28).translated(-12, 3), 13, shownSelected > 0 ? col::ion : col::dim, false, J::centredRight);
    text(helpText, {18, 729, W - 36, 24}, 14, col::dim);
}
void PitchEditorEditor::drawOverNotes(juce::Graphics &g) {
    using C = PitchEditorProcessor::Capture;
    const auto r = cover.getLocalBounds();
    juce::String big, small;
    bool missing = false, loading = false;
    for (auto &c : p.doc) {
        missing |= c.take->missing();
        loading |= !c.take->ready() && !c.take->missing();
    }
    switch (p.capture()) {
    case C::armed:
        big = "Now press play in your DAW";
        small = "Start just before the vocal. Stop when it is over.";
        break;
    case C::recording:
        big = juce::String(p.capturedSeconds(), 1) + " s";
        small = "Capturing. Stop your DAW when the vocal is over.";
        break;
    case C::analysing:
        big = "Finding the notes";
        break;
    case C::idle:
        if (loading)
            big = "Loading";
        else if (missing) {
            big = "The recording is missing";
            small = "It was in " + p.folder.getFullPathName() + ". Press Capture to record it again.";
        } else if (p.doc.empty()) {
            big = "Press Capture, then play your vocal";
            small = "Pitch Editor listens to this track once. After that you can drag its notes, and it plays your "
                    "version.";
        }
    }
    if (big.isEmpty())
        return;
    g.setColour(col::well.withAlpha(0.86f));
    g.fillRect(r);
    ::draw::put(g, big, r.toFloat().withSizeKeepingCentre((float)r.getWidth(), 50).translated(0, -18),
                Look::figures(32), p.capture() == C::idle ? col::text : col::ion);
    ::draw::put(g, small, r.toFloat().withSizeKeepingCentre((float)r.getWidth(), 30).translated(0, 24), Look::text(16),
                col::dim);
}
void PitchEditorEditor::tick() {
    const juce::ScopedLock hold(p.docLock);
    using C = PitchEditorProcessor::Capture;
    if (const auto m = p.takeMessage(); m.isNotEmpty()) {
        say(m);
        notes.fit();
    }
    const auto stage = p.capture();
    captureBtn.setButtonText(stage == C::idle        ? (p.doc.empty() ? "Capture" : "Capture again")
                             : stage == C::armed     ? "Cancel"
                             : stage == C::recording ? "Stop capturing"
                                                     : "Finding notes");
    captureBtn.setToggleState(stage != C::idle, juce::dontSendNotification);
    captureBtn.setEnabled(stage != C::analysing);
    notes.refresh();

    const int n = p.selected();
    shownSelected = n;
    const Note *first = nullptr;
    int all = 0;
    p.forEachNote([&](Clip &c, int i) {
        ++all;
        if (!first && c.notes[(size_t)i].selected)
            first = &c.notes[(size_t)i];
    });
    for (auto *k : knobs)
        k->refresh(first);
    const auto which = n == 0 ? juce::String("all notes") : n == 1 ? "1 note" : juce::String(n) + " notes";
    tuneBtn.setButtonText("Tune " + which);
    tightenBtn.setButtonText("Move " + which);
    for (auto *b : {&tuneBtn, &tightenBtn, &findKey, &splitBtn, &fitBtn})
        b->setEnabled(all > 0);
    for (auto *b : {&joinBtn, &muteBtn, &resetBtn})
        b->setEnabled(n > 0);
    muteBtn.setButtonText(first && first->muted ? "Unmute" : "Mute");
    key.setEnabled(p.value("scale") > 0.5f);
    key.setAlpha(key.isEnabled() ? 1.f : 0.4f);
    undoBtn.setEnabled(p.canUndo());
    redoBtn.setEnabled(p.canRedo());

    status = {};
    if (p.value("bypass") > 0.5f)
        status = "Playing the original";
    else if (p.capturedBpm > 0 && !p.doc.empty() && std::abs(p.capturedBpm - p.clock.bpm) > 0.01)
        status = "The tempo changed since the capture. Capture again.";
    juce::String h = message();
    if (h.isEmpty())
        h = helpUnderMouse();
    if (h.isEmpty())
        h = p.doc.empty() ? "Put Pitch Editor first on a track with one voice, before other effects."
                          : "Drag a note up or down to change it. Drag its ends to change its length.";
    helpText = h;
    bool covered = stage != C::idle || p.doc.empty();
    for (auto &c : p.doc)
        covered |= !c.take->ready();
    if (covered || cover.isVisible())
        cover.repaint();
    cover.setVisible(covered);
    // The notes repaint themselves; the rest only when its words change.
    const auto words = status + "|" + helpText + "|" + juce::String(n);
    if (words != shownWords) {
        shownWords = words;
        body.repaint(0, 0, W, notesBox.getY());
        body.repaint(0, notesBox.getBottom(), W, H - notesBox.getBottom());
    }
}
