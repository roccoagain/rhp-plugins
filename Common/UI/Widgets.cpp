#include "Widgets.h"

namespace ui {
juce::String helpUnderMouse(const juce::Component &root) {
    auto *c = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    if (c == nullptr || !(c == &root || root.isParentOf(c)))
        return {};
    for (; c != nullptr; c = c == &root ? nullptr : c->getParentComponent()) {
        if (const auto h = c->getProperties()["help"].toString(); h.isNotEmpty())
            return h;
        if (auto *t = dynamic_cast<juce::TooltipClient *>(c))
            if (const auto h = t->getTooltip(); h.isNotEmpty())
                return h;
    }
    return {};
}
static void drawLabel(juce::Graphics &g, const juce::Component &c, const juce::String &label, Knob::Kind kind,
                      bool dimmed) {
    using K = Knob::Kind;
    g.setColour(dimmed || kind != K::main ? col::dim : col::text);
    g.setFont(Look::text(kind == K::normal ? theme::labelText : theme::smallLabelText, kind == K::main));
    g.drawText(label, c.getLocalBounds().removeFromTop(18), juce::Justification::centred);
}

Knob::Knob(State &state, const char *id, const juce::String &name, const juce::String &text,
           std::function<void()> beforeDrag)
    : Knob(*state.getParameter(id), name, text, [&] {
          Options o;
          o.dragStart = std::move(beforeDrag);
          return o;
      }()) {}
Knob::Knob(Param &param, const juce::String &name, const juce::String &text, Options o)
    : label(name), options(std::move(o)) {
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, options.valueWidth, 20);
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    if (options.kind == Kind::main)
        slider.getProperties().set("big", true);
    slider.setTitle(name);
    slider.setWantsKeyboardFocus(true);
    addAndMakeVisible(slider);
    if (options.hi > options.lo) { // its own range: the parameter is moved by hand
        slider.setRange(options.lo, options.hi, 0);
        if (options.middle != 0)
            slider.setSkewFactorFromMidPoint(options.middle);
        if (options.text)
            slider.textFromValueFunction = options.text;
        slider.valueFromTextFunction = [](const juce::String &s) { return s.getDoubleValue(); };
        mapped = std::make_unique<juce::ParameterAttachment>(param, [this](float v) {
            slider.setValue(v * options.sign, juce::dontSendNotification);
            slider.updateText();
        });
        slider.onDragStart = [this] {
            dragging = true;
            if (options.dragStart)
                options.dragStart();
            mapped->beginGesture();
        };
        slider.onValueChange = [this] {
            const float v = (float)slider.getValue() * options.sign;
            if (dragging)
                mapped->setValueAsPartOfGesture(v);
            else
                mapped->setValueAsCompleteGesture(v);
        };
        slider.onDragEnd = [this] {
            mapped->endGesture();
            if (options.dragEnd)
                options.dragEnd();
            dragging = false;
        };
        mapped->sendInitialUpdate();
        help(*this, text);
    } else {
        link = std::make_unique<juce::SliderParameterAttachment>(param, slider);
        slider.setDoubleClickReturnValue(true, param.convertFrom0to1(param.getDefaultValue()));
        if (options.text) {
            slider.textFromValueFunction = options.text;
            slider.updateText();
        }
        slider.onDragStart = options.dragStart;
        slider.onDragEnd = options.dragEnd;
        help(*this, text.isEmpty() ? text : text + " Double-click to reset.");
    }
}
void Knob::setDimmed(bool d) {
    if (d == dimmed)
        return;
    dimmed = d;
    slider.setAlpha(d ? 0.4f : 1.f);
    repaint();
}
void Knob::paint(juce::Graphics &g) { drawLabel(g, *this, label, options.kind, dimmed); }

Switch::Switch(Param &param, const juce::String &name, const juce::String &text) : TextButton(name) {
    setClickingTogglesState(true);
    link = std::make_unique<juce::ButtonParameterAttachment>(param, *this);
    help(*this, text);
}

Menu::Menu(Param &param, const juce::StringArray &items, const juce::String &name, const juce::String &text,
           Knob::Kind k)
    : label(name), kind(k) {
    box.addItemList(items, 1);
    box.setTitle(name);
    addAndMakeVisible(box);
    link = std::make_unique<juce::ComboBoxParameterAttachment>(param, box);
    help(*this, text);
}
void Menu::resized() {
    const auto r = getLocalBounds().withTrimmedTop(20);
    box.setBounds(r.withSizeKeepingCentre(r.getWidth() - 6, std::min(30, r.getHeight())));
}
void Menu::paint(juce::Graphics &g) { drawLabel(g, *this, label, kind, false); }

Choice::Choice(Param &param, const std::vector<Item> &items, int c, int gx, int gy, std::function<void()> before)
    : columns(c), gapX(gx), gapY(gy) {
    for (auto &item : items) {
        auto *b = buttons.add(new juce::TextButton(item.name));
        const int i = buttons.size() - 1;
        help(*b, item.help);
        addAndMakeVisible(b);
        b->onClick = [this, i, before] {
            if (i == now)
                return;
            if (before)
                before();
            link->setValueAsCompleteGesture((float)i);
        };
    }
    link = std::make_unique<juce::ParameterAttachment>(param, [this](float v) {
        now = juce::roundToInt(v);
        for (int i = 0; i < buttons.size(); ++i)
            buttons[i]->setToggleState(i == now, juce::dontSendNotification);
        if (onChange)
            onChange();
    });
    link->sendInitialUpdate();
}
void Choice::resized() {
    const int rows = (buttons.size() + columns - 1) / columns, w = (getWidth() - gapX * (columns - 1)) / columns,
              h = (getHeight() - gapY * (rows - 1)) / rows;
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setBounds((i % columns) * (w + gapX), (i / columns) * (h + gapY), w, h);
}

Control::Control(Param &param, const juce::String &name, const juce::String &text, Knob::Options o) {
    if (dynamic_cast<juce::AudioParameterBool *>(&param))
        addAndMakeVisible(*(button = std::make_unique<Switch>(param, name, text)));
    else if (auto *c = dynamic_cast<juce::AudioParameterChoice *>(&param))
        addAndMakeVisible(*(menu = std::make_unique<Menu>(param, c->choices, name, text, o.kind)));
    else
        addAndMakeVisible(*(knob = std::make_unique<Knob>(param, name, text, std::move(o))));
}
void Control::resized() {
    const auto r = getLocalBounds();
    if (button)
        button->setBounds(r.withSizeKeepingCentre(r.getWidth() - 6, std::min(30, r.getHeight())));
    if (menu)
        menu->setBounds(r);
    if (knob)
        knob->setBounds(r);
}

PresetBar::PresetBar() {
    for (auto *b : {&name, &prev, &next, &saveBtn, &undoBtn, &redoBtn})
        addAndMakeVisible(b);
    name.onClick = [this] { openMenu(); };
    prev.onClick = [this] { step(-1); };
    next.onClick = [this] { step(1); };
    saveBtn.onClick = [this] { openSave(); };
    undoBtn.onClick = [this] { undo(); };
    redoBtn.onClick = [this] { redo(); };
    help(name, "Presets. Pick one, then adjust it to make it yours.");
    help(prev, "The preset before this one.");
    help(next, "The next preset.");
    help(saveBtn, "Saves everything as your own preset. It shows up at the bottom of the preset menu.");
    help(undoBtn, "Takes back the last change.");
    help(redoBtn, "Puts back what you undid.");
}
void PresetBar::addButton(juce::Button &b, int width) {
    extras.push_back({&b, width});
    addAndMakeVisible(b);
    resized();
}
void PresetBar::resized() { // the name takes whatever width is left over
    int side = 274;
    for (auto &e : extras)
        side += e.second + 6;
    const int h = getHeight(), w = getWidth() - side;
    prev.setBounds(0, 0, 28, h);
    name.setBounds(32, 0, w, h);
    next.setBounds(36 + w, 0, 28, h);
    saveBtn.setBounds(76 + w, 0, 62, h);
    undoBtn.setBounds(144 + w, 0, 62, h);
    redoBtn.setBounds(212 + w, 0, 62, h);
    int x = 280 + w;
    for (auto &e : extras) {
        e.first->setBounds(x, 0, e.second, h);
        x += e.second + 6;
    }
}
void PresetBar::show(const juce::String &n, bool edited, bool canUndo, bool canRedo) {
    name.setButtonText(n + (edited ? " (edited)" : ""));
    undoBtn.setEnabled(canUndo);
    redoBtn.setEnabled(canRedo);
}
void PresetBar::findSaved() {
    files = folder.findChildFiles(juce::File::findFiles, false, "*." + extension);
    files.sort();
}
void PresetBar::step(int by) {
    findSaved();
    const int n = builtIn + files.size();
    // Not found, such as a preset whose file is gone: start from the first or the last.
    int at = by > 0 ? -1 : 0;
    if (const int i = builtInNow(); i >= 0)
        at = i;
    else
        for (int k = 0; k < files.size(); ++k)
            if (files[k].getFileNameWithoutExtension() == savedNow())
                at = builtIn + k;
    // A file that does not open is skipped.
    for (int tries = 0; tries < n; ++tries) {
        at = (at + by + n) % n;
        if (at < builtIn)
            return loadBuiltIn(at);
        if (load(files[at - builtIn]))
            return;
    }
}
void PresetBar::openMenu() {
    juce::PopupMenu m;
    m.setLookAndFeel(&getLookAndFeel());
    auto safe = juce::Component::SafePointer<PresetBar>(this);
    fillMenu(m);
    findSaved();
    if (!files.isEmpty())
        m.addSectionHeader("Saved by you");
    for (auto &f : files)
        m.addItem(f.getFileNameWithoutExtension(), true, f.getFileNameWithoutExtension() == savedNow(), [safe, f] {
            if (safe && !safe->load(f))
                safe->say("Could not open that preset.");
        });
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(name).withMinimumWidth(name.getWidth()));
}
void PresetBar::openSave() {
    folder.createDirectory();
    chooser = std::make_unique<juce::FileChooser>("Save preset", folder.getChildFile(newName + "." + extension),
                                                  "*." + extension);
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                         [safe = juce::Component::SafePointer<PresetBar>(this)](const juce::FileChooser &c) {
                             if (!safe || c.getResult() == juce::File())
                                 return;
                             safe->say(safe->save(c.getResult().withFileExtension(safe->extension))
                                           ? "Saved. It is in the preset menu under Saved by you."
                                           : "Could not save the preset.");
                         });
}

Window::Window(juce::AudioProcessor &p, int w, int h) : AudioProcessorEditor(p), W(w), H(h) {
    setLookAndFeel(&look);
    body.owner = this;
    addAndMakeVisible(body);
}
void Window::open() {
    setResizable(true, true);
    getConstrainer()->setFixedAspectRatio((double)W / H);
    setResizeLimits(W * 7 / 10, H * 7 / 10, W * 2, H * 2);
    setSize(W, H);
}
void Window::resized() {
    body.setBounds(0, 0, W, H);
    body.setTransform(juce::AffineTransform::scale((float)getWidth() / (float)W));
    layout();
}
juce::String Window::message() const { return juce::Time::getMillisecondCounter() < noteUntil ? note : juce::String(); }
} // namespace ui
