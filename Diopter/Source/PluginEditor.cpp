#include "PluginEditor.h"
#include <PresetMenu.h>

DiopterEditor::DiopterEditor(DiopterProcessor &pr)
    : Window(pr, 770, 528), p(pr), lens(pr),
      depth(pr.state, "depth", "Depth",
            "How far back this sound is. Another Diopter after it brings it back when their Depth and Focus add up to "
            "100 %."),
      glide(pr.state, "glide", "Glide", "How long the focus takes to follow."),
      keepLows(pr.state, "keeplows", "Keep lows", "Everything below this stays sharp."),
      mix(pr.state, "mix", "Mix", "Blends the original sound back in."),
      bypass(pr.state, "bypass", "Bypass", "Plays the original sound.") {
    add({&lens, &depth, &glide, &keepLows, &mix, &presets, &bypass});
    rhp::connect(presets, p, [this](const juce::String &s) { say(s); });
    open();
    tick();
    startTimerHz(30);
}

void DiopterEditor::layout() {
    presets.setBounds(152, 12, 404, 30);
    bypass.setBounds(W - 90, 12, 74, 30);
    lens.setBounds(16, 58, 2 * 206 + 20, 454);
    const int kw = 100, kh = 140, x[]{492, 630}, y[]{114, 298};
    int i = 0;
    for (auto *k : {&depth, &glide, &keepLows, &mix}) {
        k->setBounds(x[i % 2], y[i / 2], kw, kh);
        ++i;
    }
}
void DiopterEditor::draw(juce::Graphics &g) {
    ::draw::title(g, "Diopter");
    g.setColour(col::dim);
    g.setFont(Look::text(13));
    g.drawFittedText(notice, {566, 8, 108, 38}, juce::Justification::centredLeft, 2, 0.8f);
}
void DiopterEditor::tick() {
    lens.refresh();
    presets.show(p.presetName(), p.edited(), p.canUndo(), p.canRedo());
    notice = message();
    // Everything else redraws itself.
    if (shown.changed(notice))
        body.repaint();
}
