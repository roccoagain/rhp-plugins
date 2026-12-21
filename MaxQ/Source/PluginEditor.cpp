#include "PluginEditor.h"
#include "UI/Drawing.h"
#include "UI/ModulePages.h"

using Components = std::initializer_list<juce::Component*>;

MaxQEditor::MaxQEditor (MaxQProcessor& pr)
    : Window (pr, 1120, 700), p (pr), chain (pr, data), display (pr, data), levels (pr, data), assist (pr), home (pr, data)
{
    for (auto* c : Components { &chain, &display, &levels, &assistBtn, &presets, &hint })
        body.addAndMakeVisible (c);
    body.addChildComponent (assist);
    body.addChildComponent (home);
    body.addAndMakeVisible (viewBtn);
    setUpDetails();
    setUpTitleBar();
    select (P::EQ);
    showHome (true);
    open();
    startTimerHz (30);
}
void MaxQEditor::setUpDetails()
{
    levels.setTooltip ("Centre: integrated loudness. Ring: the last 13 seconds of output. Click to reset the readings.");
    chain.setTooltip (
        "Square: on/off. Triangle: hear only what the module changes. The " ACCENT_NAME " bar: how much it is changing the sound now. Drag to reorder.");
    chain.onSelect = [this] (int m) { select (m); };
    display.onBand = [this] (int b)
    {
        if (b != display.band)
        {
            display.band = b;
            rebuild();
        }
    };
    auto add = [&] (std::unique_ptr<Control>& c, int index, const char* label)
    {
        c = std::make_unique<Control> (p, index, label);
        body.addAndMakeVisible (*c);
    };
    add (inputGain, P::gIn, "Input");
    add (outputGain, P::gOut, "Output");
    add (gainMatch, P::gMatch, "Gain match");
    add (bypass, P::gBypass, "Bypass");
    add (dither, P::gDither, "Dither");
    help (*gainMatch->button, "Plays the result at the input's loudness for fair comparison. Turn off before exporting.");
    hint.setFont (Look::text (13));
    hint.setColour (juce::Label::textColourId, col::dim);
}
void MaxQEditor::setUpTitleBar()
{
    help (shotBtn, "Snapshot: saves a picture of this window to the Snapshots folder in MaxQ.");
    shotBtn.onClick = [this] { saveSnapshot(); };
    viewBtn.onClick = [this] { showHome (! home.isVisible()); };
    assistBtn.setClickingTogglesState (true);
    assistBtn.onClick = [this] { showAssistant (assistBtn.getToggleState()); };
    presets.addButton (shotBtn, 78);
    presets.folder = MaxQProcessor::presetDir();
    presets.extension = "maxq";
    presets.newName = "My master";
    presets.step = [this] (int by)
    {
        const int n = MaxQProcessor::factoryNames().size(), at = p.loadedPreset().style;
        p.loadFactory (at < 0 ? (by > 0 ? 0 : n - 1) : (at + by + n) % n);
        chain.repaint();
    };
    presets.undo = [this] { p.undo(); chain.repaint(); };
    presets.redo = [this] { p.redo(); chain.repaint(); };
    presets.load = [this] (const juce::File& f) { const bool ok = p.loadPreset (f); chain.repaint(); return ok; };
    presets.save = [this] (const juce::File& f) { return p.savePreset (f); };
    presets.say = [this] (const juce::String& s) { say (s); };
    presets.fillMenu = [this] (juce::PopupMenu& m)
    {
        const auto names = MaxQProcessor::factoryNames();
        const int now = p.loadedPreset().style;
        for (int i = 0; i < names.size(); ++i)
        {
            if (i == 0)
                m.addSectionHeader ("Full chain");
            if (i == 1)
                m.addSectionHeader ("One technique at a time");
            if (names[i] == "Start Flat")
                m.addSectionHeader ("Other");
            m.addItem (names[i] + ":  " + MaxQProcessor::factoryNote (i), true, i == now,
                [safe = juce::Component::SafePointer<MaxQEditor> (this), i]
                {
                    if (safe)
                    {
                        safe->p.loadFactory (i);
                        safe->chain.repaint();
                    }
                });
        }
    };
    help (presets.name, "Presets, named by technique. Pick one, then work through the steps.");
    showPreset();
}
MaxQEditor::~MaxQEditor()
{
    stopTimer();
}
void MaxQEditor::saveSnapshot()
{
    const bool ok = snapshot (snapshotDir()) != juce::File();
    shotBtn.setButtonText (ok ? "Saved" : "Failed");
    juce::Timer::callAfterDelay (2000,
        [safe = juce::Component::SafePointer<MaxQEditor> (this)]
        {
            if (safe)
                safe->shotBtn.setButtonText ("Snapshot");
        });
}
void MaxQEditor::showPreset()
{
    const auto l = p.loadedPreset();
    const auto u = p.undoName(), r = p.redoName();
    presets.show (l.name, p.edited (l), u.isNotEmpty(), r.isNotEmpty());
    if (const auto m = message(); m.isNotEmpty())
        presets.name.setButtonText (m.upToFirstOccurrenceOf (".", false, false));
    help (presets.undoBtn, u.isEmpty() ? juce::String ("Nothing to undo.") : "Undo: " + u);
    help (presets.redoBtn, r.isEmpty() ? juce::String ("Nothing to redo.") : "Redo: " + r);
}
void MaxQEditor::select (int m)
{
    showAssistant (false);
    chain.selected = m;
    display.module = m;
    display.band = m == P::EQ ? 1 : 0;
    rebuild();
    chain.repaint();
}
void MaxQEditor::showModuleControls (bool s)
{
    display.setVisible (s);
    hint.setVisible (s);
    for (auto* c : controls)
        c->setVisible (s);
    for (auto* b : bandBtns)
        b->setVisible (s);
}
void MaxQEditor::showAssistant (bool s)
{
    assistBtn.setToggleState (s, juce::dontSendNotification);
    assist.setVisible (s);
    assist.refresh();
    showModuleControls (! s);
}
void MaxQEditor::showHome (bool s)
{
    showAssistant (false);
    for (auto* c :
        Components { &chain, &levels, &assistBtn, inputGain.get(), outputGain.get(), gainMatch.get(), bypass.get(), dither.get() })
        c->setVisible (! s);
    home.setVisible (s);
    if (s)
    {
        showModuleControls (false);
        home.refresh();
    }
    tips.setMillisecondsBeforeTipAppears (s ? 1 << 30 : 600); // the main screen explains things in its own help line
    viewBtn.setButtonText (s ? "Show details" : "Main screen");
    body.repaint();
}
void MaxQEditor::rebuild()
{
    const int band = display.band;
    const auto page = modulePage (display.module, band);
    controls.clear();
    bandBtns.clear();
    hint.setText (page.hint, juce::dontSendNotification);
    const bool named = display.module == P::Dynamics; // its bands have names, the equalizers only numbers
    for (int i = 0; i < page.bands; ++i)
    {
        auto* t = bandBtns.add (new juce::TextButton (named ? juce::String (::draw::bandNames[i]) : juce::String (i + 1)));
        t->setToggleState (i == band, juce::dontSendNotification);
        t->onClick = [this, i]
        {
            juce::MessageManager::callAsync (
                [s = juce::Component::SafePointer<MaxQEditor> (this), i]
                {
                    if (s)
                    {
                        s->display.band = i;
                        s->rebuild();
                    }
                });
        };
        t->setTitle ("Band " + juce::String (i + 1));
        body.addAndMakeVisible (t);
    }
    for (auto& [index, label] : page.controls)
        body.addAndMakeVisible (controls.add (new Control (p, index, label)));
    const int cw = 108;
    for (int i = 0; i < controls.size(); ++i)
    {
        auto* c = controls[i];
        const bool flat = c->knob == nullptr;
        c->setBounds (16 + i * cw + (cw - 104) / 2, flat ? 570 : 544, 104, flat ? 54 : 124);
    }
    for (int i = 0; i < bandBtns.size(); ++i)
    {
        const int w = named ? 84 : 40;
        bandBtns[i]->setBounds (16 + i * (w + 6), 504, w, 28);
    }
    hint.setBounds (12, 672, 870, 22);
    display.repaint();
}
void MaxQEditor::draw (juce::Graphics& g)
{
    g.setColour (col::text);
    g.setFont (Look::figures (27));
    g.drawText ("Max Q", 18, 10, 140, 34, juce::Justification::left);
    g.setColour (col::dim);
    g.setFont (Look::figures (13));
    const bool main = home.isVisible();
    g.drawText (juce::String (p.rate / 1000, 1) + (main ? " kHz   " : " kHz  ") + juce::String (p.getLatencySamples() / p.rate * 1000, 1) +
                    (main ? " ms latency" : " ms"),
        main ? W - 372 : 682, 12, main ? 200 : 120, 30, juce::Justification::centredRight);
}
juce::File MaxQEditor::snapshot (const juce::File& dir)
{
    if (! dir.createDirectory())
        return {};
    const auto f = dir.getNonexistentChildFile ("Max Q " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M.%S"), ".png");
    const auto img = createComponentSnapshot (getLocalBounds(), true, 2.f);
    juce::FileOutputStream o (f);
    return o.openedOk() && juce::PNGImageFormat().writeImageToStream (img, o) ? f : juce::File();
}
void MaxQEditor::layout()
{
    presets.setBounds (108, 12, 568, 30);
    assistBtn.setBounds (W - 310, 12, 146, 30);
    viewBtn.setBounds (W - 156, 12, 140, 30);
    home.setBounds (16, 54, 1088, 634);
    chain.setBounds (16, 54, W - 24, 60);
    display.setBounds (16, 124, 880, 368);
    assist.setBounds (16, 124, 880, 560);
    levels.setBounds (908, 124, 196, 290);
    inputGain->setBounds (908, 424, 96, 112);
    outputGain->setBounds (1008, 424, 96, 112);
    dither->setBounds (908, 540, 196, 54);
    gainMatch->setBounds (905, 606, 202, 32);
    bypass->setBounds (905, 646, 202, 32);
}
void MaxQEditor::tick()
{
    const auto before = p.assistState();
    p.pollAssistant();
    p.pollLevel();
    showPreset();
    if (assist.isVisible() && (before != MaxQProcessor::Assist::idle || p.assistState() != before))
        assist.refresh();
    data.update (p.engine.tel, p.rate, display.module == P::Rumble);
    if (home.isVisible())
    {
        home.refresh();
        return;
    }
    if (display.isVisible())
        display.repaint();
    levels.repaint();
    if (data.hp % 2)
        chain.repaint();
}
