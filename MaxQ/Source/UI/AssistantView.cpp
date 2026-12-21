#include "AssistantView.h"
#include "Drawing.h"
using namespace draw;

AssistantView::AssistantView(MaxQProcessor &pr) : p(pr) {
    for (int m = 0; m < P::NumModules; ++m) {
        auto *b = mods.add(new juce::TextButton(P::moduleNames[m]));
        b->setClickingTogglesState(true);
        b->setToggleState(m != P::Rumble, juce::dontSendNotification);
        if (m != P::Rumble)
            addAndMakeVisible(b);
    }
    genre.addItemList(P::genres, 1);
    genre.setSelectedId(1);
    strength.addItemList({"Light", "Medium", "Heavy"}, 1);
    strength.setSelectedId(2);
    addAndMakeVisible(genre);
    addAndMakeVisible(strength);
    for (auto *s : {&lufs, &secs}) {
        s->setSliderStyle(juce::Slider::LinearHorizontal);
        s->setTextBoxStyle(juce::Slider::TextBoxRight, false, 80, 22);
        s->setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible(s);
    }
    lufs.setRange(-18, -6, 0.5);
    lufs.setValue(-11);
    lufs.setTextValueSuffix(" LUFS");
    secs.setRange(5, 60, 1);
    secs.setValue(15);
    secs.setTextValueSuffix(" s");
    addAndMakeVisible(start);
    start.setColour(juce::TextButton::buttonColourId, col::ion);
    start.setColour(juce::TextButton::buttonOnColourId, col::text);
    start.setColour(juce::TextButton::textColourOffId, col::well);
    start.onClick = [this] {
        if (p.assistBusy()) {
            p.cancelAssistant();
            refresh();
            return;
        }
        assistant::Options o;
        for (int m = 0; m < P::NumModules; ++m)
            o.use[(size_t)m] = mods[m]->getToggleState();
        o.genre = genre.getSelectedId() - 1;
        o.intensity = strength.getSelectedId() - 1;
        o.lufs = (float)lufs.getValue();
        p.startAssistant(o, secs.getValue());
        refresh();
    };
    refresh();
}
void AssistantView::refresh() {
    const auto s = p.assistState();
    start.setButtonText(p.assistBusy()                     ? "Cancel"
                        : s == MaxQProcessor::Assist::done ? "Listen again"
                                                           : "Start listening");
    repaint();
}
void AssistantView::resized() {
    for (int m = 0, i = 0; m < mods.size(); ++m)
        if (m != P::Rumble) {
            mods[m]->setBounds(28 + (i % 4) * 105, 92 + (i / 4) * 40, 98, 32);
            ++i;
        }
    genre.setBounds(28, 258, 200, 32);
    strength.setBounds(242, 258, 198, 32);
    lufs.setBounds(20, 328, 425, 28);
    secs.setBounds(20, 396, 425, 28);
    start.setBounds(28, 470, 412, 44);
}
void AssistantView::paint(juce::Graphics &g) {
    auto r = getLocalBounds().toFloat();
    {
        const auto o = box(r.reduced(0.5f));
        g.setColour(col::raised.withAlpha(0.45f));
        g.fillPath(o);
        g.setColour(col::line);
        g.strokePath(o, juce::PathStrokeType(1));
    }
    auto right = r.withTrimmedLeft(476).reduced(14);
    panel(g, right);
    g.setColour(col::text);
    g.setFont(Look::text(22, true));
    g.drawText("Build a starting master", 28, 20, 420, 28, juce::Justification::left);
    g.setFont(Look::text(13.5f));
    g.setColour(col::dim);
    g.drawText("Modules it may use", 28, 66, 300, 20, juce::Justification::left);
    g.drawText("Tonal target", 28, 234, 200, 20, juce::Justification::left);
    g.drawText("Strength", 242, 234, 200, 20, juce::Justification::left);
    g.drawText("Loudness", 28, 306, 200, 20, juce::Justification::left);
    g.drawText("Listening time", 28, 374, 200, 20, juce::Justification::left);
    auto t = right.reduced(24);
    using A = MaxQProcessor::Assist;
    const auto s = p.assistState();
    g.setColour(col::text);
    g.setFont(Look::text(18, true));
    const auto head = s == A::listening  ? (p.hearing() ? "Listening. Keep the loudest section playing."
                                                        : "Waiting for sound. Press play in your DAW.")
                      : s == A::thinking ? "Heard enough. Building your master now."
                      : s == A::done     ? (p.result.ok ? "Your master is set" : "Nothing was changed")
                                         : "How it works";
    g.drawText(head, t.removeFromTop(30).toNearestInt(), juce::Justification::left);
    t.removeFromTop(8);
    if (p.assistBusy()) {
        const bool hear = s == A::listening;
        countdown(g, {t.getCentreX(), t.getCentreY() - 20}, 100, hear ? p.assistProgress() : 1.f,
                  hear ? secondsLeft(p.assistSecondsLeft()) : "0", hear ? "seconds left" : "Working",
                  p.hearing() || !hear);
        return;
    }
    g.setFont(Look::text(14.5f));
    g.setColour(col::text);
    juce::StringArray l = p.result.notes;
    if (s != A::done)
        l = {"1. Play the loudest part of your song.",          "2. Press Start listening and let it run.",
             "3. Every setting it picks stays editable.",       "",
             "This replaces the current settings. Undo brings", "them back."};
    for (auto &n : l)
        g.drawFittedText(n, t.removeFromTop(n.length() > 58 ? 44.f : 29.f).toNearestInt(),
                         juce::Justification::centredLeft, 2);
}
