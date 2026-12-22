#include "PluginEditor.h"
#include <PresetMenu.h>

static const juce::Rectangle<int> keyBox{16, 54, 232, 292}, rollBox{258, 54, 506, 292}, stageBox{774, 54, 330, 292},
    voicesBox{16, 356, 1088, 144};
static const struct {
    const char *title, *hint;
    int x, w;
} panels[]{{"How human", "Tune at 100 % = the hard-tuned sound", 16, 292},
           {"Tone of the harmonies", "Formant: smaller or bigger throat. Esses: how loud S and T are.", 318, 474},
           {"Output", "", 802, 302}};
static constexpr int panelY = 510, panelH = 212;
static const char *const words[]{"db", "pan", "formant", "cents", "delay"};
static const char *const wordNames[]{"Level", "Pan", "Formant", "Fine", "Delay"};

DescantEditor::DescantEditor(DescantProcessor &pr)
    : Window(pr, 1120, 760), p(pr), roll(pr), stage(pr),
      mode(*pr.state.getParameter("mode"),
           {{"In key", "Harmonies stay in the key: a 3rd is major or minor, whichever fits the note you sing."},
            {"Exact", "Harmonies keep the same distance in semitones, whatever the key. Good for octaves and doubles."},
            {"MIDI", "Harmonies sing the notes you play. Send a MIDI track to Descant and hold a chord."}},
           3, 6, 0),
      key(*pr.state.getParameter("key"), keyNames(), "Key", "The key of the song. Presets never change it."),
      scale(*pr.state.getParameter("scale"), scaleNames(), "Scale", "The scale of the song. Presets never change it."),
      human(pr.state, "human", "Human",
            "Lets every voice drift a little in pitch, timing and level, like real singers."),
      tune(pr.state, "tune", "Tune",
           "At 0 % harmonies copy every bend and wobble you sing. At 100 % they are locked to the note."),
      glide(pr.state, "glide", "Glide", "How long harmonies take to slide from one note to the next."),
      formant(pr.state, "formant", "Formant", "Left: a bigger, darker throat. Right: a smaller, brighter one."),
      chipmunk(pr.state, "chipmunk", "Chipmunk",
               "At 0 % every note sounds like the same person. At 100 % high notes go chipmunk and low ones go giant."),
      esses(pr.state, "esses", "Esses",
            "How loud consonants and breaths are in the harmonies. Lower keeps S sounds from piling up."),
      lowCut(pr.state, "lowcut", "Low cut", "Removes everything below this from the harmonies."),
      highCut(pr.state, "highcut", "High cut",
              "Removes everything above this from the harmonies, to tuck them behind."),
      lead(pr.state, "lead", "Lead", "Level of what you sang. All the way down leaves only the harmonies."),
      harmony(pr.state, "harmony", "Harmony", "Level of all the harmonies together."),
      width(pr.state, "width", "Width", "Brings every voice in towards the centre, or lets it stand where you put it."),
      noDelay(pr.state, "nodelay", "Lead has no delay",
              "For recording: you hear yourself at once and the harmonies follow 30 ms later."),
      bypass(pr.state, "bypass", "Bypass", "Plays the original sound.") {
    add({&roll,    &stage,    &mode,  &key,    &scale,   &findKey, &interval, &removeBtn, &human,   &tune,   &glide,
         &formant, &chipmunk, &esses, &lowCut, &highCut, &lead,    &harmony,  &width,     &noDelay, &bypass, &presets});
    for (int i = 0; i < descant::maxVoices; ++i) {
        auto *t = tiles.add(new VoiceTile(p, i));
        t->choose = [this](int v) { choose(v); };
        t->setTitle("Voice " + juce::String(i + 1));
        help(*t, "Click to see this voice's settings, or to add it.");
        body.addAndMakeVisible(t);
    }
    stage.choose = [this](int v) { choose(v); };
    rhp::connect(presets, p, [this](const juce::String &s) { say(s); });
    help(presets.name, "Presets: which voices sing, and how. They never change the key.");
    help(roll, "White is what you sing. " ACCENT_NAME " is the harmonies. The shaded rows are the notes of the key.");
    help(stage, "Drag a voice left or right to pan it, up or down to change its level. Double-click to reset it.");
    help(findKey, "Listens to 8 seconds of singing and sets Key and Scale for you.");
    help(removeBtn, "Switches this voice off. Click its number to bring it back.");
    help(interval, "Which note this voice sings, counted from yours.");
    findKey.onClick = [this] {
        if (p.isListening())
            p.stopListening();
        else
            p.startListening();
    };
    removeBtn.onClick = [this] { p.set(p.voiceId(chosen, "on"), 0); };
    const char *texts[]{"How loud this voice is.", "Where this voice stands, left to right.",
                        "This voice's throat. A small difference makes it sound like another singer.",
                        "Fine pitch, in hundredths of a semitone. A few either way thickens a double.",
                        "How much later this voice comes in."};
    for (int i = 0; i < 5; ++i) {
        auto &s = sliders[i];
        s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 24);
        s.setTitle(wordNames[i]);
        help(s, texts[i]);
        body.addAndMakeVisible(s);
    }
    open();
    tick();
    startTimerHz(30);
}

void DescantEditor::choose(int voice) {
    if (!p.inUse(voice)) {
        p.set(p.voiceId(voice, "on"), 1);
    }
    chosen = voice;
    showVoice();
}
void DescantEditor::showVoice() {
    const int now = chosen >= 0 && p.inUse(chosen) ? chosen : -1, m = p.mode();
    stage.chosen = now;
    for (int i = 0; i < tiles.size(); ++i)
        tiles[i]->chosen = i == now;
    if (now == shown && m == shownMode)
        return;
    shown = now;
    shownMode = m;
    intervalLink.reset();
    for (auto &l : links)
        l.reset();
    interval.setVisible(now >= 0);
    removeBtn.setVisible(now >= 0);
    for (auto &s : sliders)
        s.setVisible(now >= 0);
    if (now < 0)
        return;
    interval.clear(juce::dontSendNotification);
    interval.setEnabled(m != descant::Midi);
    if (m == descant::Midi) {
        interval.setTextWhenNothingSelected("Your keys");
    } else {
        interval.addItemList(m == descant::InKey ? stepNames() : semitoneNames(), 1);
        intervalLink = std::make_unique<ui::State::ComboBoxAttachment>(
            p.state, p.voiceId(now, m == descant::InKey ? "steps" : "semis"), interval);
    }
    for (int i = 0; i < 5; ++i)
        links[i] = std::make_unique<ui::State::SliderAttachment>(p.state, p.voiceId(now, words[i]), sliders[i]);
}

// Layout and painting
void DescantEditor::layout() {
    presets.setBounds(130, 12, 526, 30);
    bypass.setBounds(W - 90, 12, 74, 30);
    const int kx = keyBox.getX() + 10, kw = keyBox.getWidth() - 20;
    mode.setBounds(kx, 88, kw, 28);
    key.setBounds(kx - 3, 124, 80, 50);
    scale.setBounds(kx + 75, 124, kw - 72, 50);
    findKey.setBounds(kx, 184, kw, 28);
    roll.setBounds(rollBox.reduced(8).withTrimmedTop(26));
    stage.setBounds(stageBox.reduced(4).withTrimmedTop(28));
    const int tw = (voicesBox.getWidth() - 20 - 7 * 6) / 8;
    for (int i = 0; i < tiles.size(); ++i)
        tiles[i]->setBounds(26 + i * (tw + 6), 388, tw, 44);
    interval.setBounds(26, 460, 166, 28);
    for (int i = 0; i < 5; ++i)
        sliders[i].setBounds(202 + i * 163, 460, 155, 28);
    removeBtn.setBounds(1022, 460, 72, 28);
    auto place = [&](int panel, std::initializer_list<ui::Knob *> knobs) {
        const auto &q = panels[panel];
        const int n = (int)knobs.size(), w = 90, gap = (q.w - n * w) / (n + 1);
        int x = q.x + gap;
        for (auto *k : knobs) {
            k->setBounds(x, panelY + 36, w, 126);
            x += w + gap;
        }
    };
    place(0, {&human, &tune, &glide});
    place(1, {&formant, &chipmunk, &esses, &lowCut, &highCut});
    place(2, {&lead, &harmony, &width});
    noDelay.setBounds(panels[2].x + 10, panelY + panelH - 38, panels[2].w - 20, 28);
}
void DescantEditor::draw(juce::Graphics &g) {
    using J = juce::Justification;
    auto text = [&](const juce::String &s, juce::Rectangle<int> r, float size, juce::Colour k, bool bold = false,
                    J j = J::centredLeft) {
        g.setColour(k);
        g.setFont(Look::text(size, bold));
        g.drawText(s, r, j, true);
    };
    g.setColour(col::text);
    g.setFont(Look::figures(25));
    g.drawText("Descant", 18, 10, 110, 34, J::left);
    g.setColour(col::dim);
    g.setFont(Look::text(14));
    g.drawFittedText(p.presetNote(), {670, 8, 346, 38}, J::centredLeft, 2, 1.f);

    for (auto &b : {keyBox, rollBox, stageBox, voicesBox})
        ::draw::panel(g, b.toFloat());
    text("Which notes", {26, 60, 200, 24}, 17, col::text, true);
    text("What you sing", {268, 60, 200, 24}, 17, col::text, true);
    text("In " ACCENT_NAME ": the harmonies", {500, 60, 254, 24}, 13, col::ion, false, J::centredRight);
    text("Where they stand", {784, 60, 200, 24}, 17, col::text, true);
    text("Up = louder", {960, 60, 134, 24}, 13, col::dim, false, J::centredRight);

    const juce::Rectangle<int> under(26, 218, 212, 122);
    if (p.isListening()) {
        const float left = p.secondsLeft();
        ::draw::countdown(g, {132, 280}, 50, 1 - left / p.secondsToHear, juce::String((int)std::ceil(left)), "sing now",
                          true);
    } else {
        g.setColour(col::dim);
        g.setFont(Look::text(13));
        const auto m = p.mode();
        g.drawFittedText(
            m == descant::InKey   ? "Set the key of the song, or press Find key and sing. Then pick a preset."
            : m == descant::Exact ? "The key is not used here. Every voice stays the same distance from yours."
            : p.notesHeld > 0     ? "Singing the " + juce::String(p.notesHeld.load()) + " notes you are holding."
                                  : juce::String("In your DAW, make a MIDI track and send its MIDI to Descant. "
                                                 "Then hold a chord while you sing."),
            under, J::topLeft, 7, 1.f);
    }

    text("Voices", {26, 361, 100, 24}, 17, col::text, true);
    text("Click a voice to change it, or an empty one to add it.", {110, 361, 700, 24}, 14, col::dim);
    if (shown >= 0) {
        text(p.mode() == descant::Midi ? "Sings" : "Interval", {30, 441, 160, 18}, 12, col::dim);
        for (int i = 0; i < 5; ++i)
            text(wordNames[i], {206 + 163 * i, 441, 120, 18}, 12, col::dim);
    } else
        text("No voice selected.", {26, 460, 400, 28}, 14, col::dim);
    for (auto &q : panels) {
        ::draw::panel(g, {(float)q.x, (float)panelY, (float)q.w, (float)panelH});
        text(q.title, {q.x + 10, panelY + 6, q.w - 20, 24}, 16, col::text, true);
        text(q.hint, {q.x, panelY + panelH - 38, q.w, 28}, 12, col::dim, false, J::centred);
    }
    text(helpText, {18, 729, W - 240, 24}, 14, col::dim);
    const double rate = p.getSampleRate();
    text(rate > 0 ? "Delay " + juce::String(juce::roundToInt(p.getLatencySamples() / rate * 1000)) + " ms"
                  : juce::String(),
         {W - 216, 729, 198, 24}, 14, col::dim, false, J::centredRight);
}
void DescantEditor::tick() {
    if (p.finishListening())
        say("Found " + keyNames()[juce::roundToInt(p.value("key"))] + " " +
            scaleNames()[juce::roundToInt(p.value("scale"))].toLowerCase() + ". Undo puts the old key back.");
    if (chosen < 0 || !p.inUse(chosen)) { // the voice went away (preset, undo, Remove): show the first one left
        chosen = -1;
        for (int v = descant::maxVoices; --v >= 0;)
            if (p.inUse(v))
                chosen = v;
    }
    showVoice();
    const bool keyed = p.mode() == descant::InKey;
    for (auto *m : {&key, &scale}) {
        m->setEnabled(keyed);
        m->setAlpha(keyed ? 1.f : 0.4f);
    }
    findKey.setButtonText(p.isListening() ? "Stop" : "Find key");
    findKey.setEnabled(keyed || p.isListening());
    roll.refresh(shown);
    presets.show(p.presetName(), p.edited(), p.canUndo(), p.canRedo());

    juce::String h = message();
    if (h.isEmpty() && p.isListening())
        h = "Listening. Sing, or play the vocal track. The countdown only moves while there is singing.";
    if (h.isEmpty())
        h = helpUnderMouse();
    if (h.isEmpty())
        h = "Set the key, choose a preset, then drag the numbered squares to place the voices.";
    helpText = h;
    body.repaint();
}
