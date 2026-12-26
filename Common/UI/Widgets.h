#pragma once
#include "Look.h"
#include <bit>

// Ready-made parts for a plugin window. Damper/Source/PluginEditor.cpp is the example to copy.

// Anything can carry a help text. A window shows the one under the mouse in its help line, or as a pop-up if it has a
// TooltipWindow.
inline void help(juce::Component &c, const juce::String &text) {
    c.getProperties().set("help", text);
    if (auto *t = dynamic_cast<juce::SettableTooltipClient *>(&c))
        t->setTooltip(text);
}

namespace ui {
// The key that juce::ModifierKeys::isCommandDown() means, as it is written on the keyboard.
#if JUCE_MAC
constexpr const char *commandKey = "Cmd";
#else
constexpr const char *commandKey = "Ctrl";
#endif
using State = juce::AudioProcessorValueTreeState;
using Param = juce::RangedAudioParameter;
juce::String helpUnderMouse(const juce::Component &root); // the help text of whatever inside root the mouse is over

// A knob bound to a parameter: name above, number below, double-click to reset.
struct Knob : juce::Component {
    enum class Kind {
        normal,
        main,
        quiet
    }; // main: bold name, bigger number. quiet: grey name, for pages full of knobs
    struct Options {
        Kind kind = Kind::normal;
        std::function<void()> dragStart, dragEnd; // just before the first change, just after the last
        std::function<juce::String(double)> text; // the number, if the parameter's own text will not do
        int valueWidth = 88;
        // To show a part of the parameter's range, or show it upside down (sign = -1): the knob's own range, lo to hi.
        float lo = 0, hi = 0, sign = 1, middle = 0; // middle, if set, is the value at 12 o'clock
    };
    Knob(Param &, const juce::String &name, const juce::String &helpText, Options);
    Knob(State &, const char *id, const juce::String &name, const juce::String &helpText,
         std::function<void()> beforeDrag = {});
    void setDimmed(bool); // for a knob whose section is off; it still works
    void resized() override { slider.setBounds(getLocalBounds().withTrimmedTop(options.kind == Kind::main ? 18 : 20)); }
    void paint(juce::Graphics &) override;
    juce::Slider slider;
    juce::String label;

private:
    Options options;
    bool dimmed = false, dragging = false;
    std::unique_ptr<juce::SliderParameterAttachment> link;
    std::unique_ptr<juce::ParameterAttachment> mapped;
};

// An on/off button bound to a parameter.
struct Switch : juce::TextButton {
    Switch(Param &, const juce::String &name, const juce::String &helpText);
    Switch(State &s, const char *id, const juce::String &name, const juce::String &helpText)
        : Switch(*s.getParameter(id), name, helpText) {}
    std::unique_ptr<juce::ButtonParameterAttachment> link;
};

// A menu bound to a choice parameter, with its name above.
struct Menu : juce::Component {
    Menu(Param &, const juce::StringArray &items, const juce::String &name, const juce::String &helpText,
         Knob::Kind = Knob::Kind::normal);
    void resized() override;
    void paint(juce::Graphics &) override;
    juce::ComboBox box;
    juce::String label;
    Knob::Kind kind;
    std::unique_ptr<juce::ComboBoxParameterAttachment> link;
};

// A choice parameter as buttons, one of them lit.
struct Choice : juce::Component {
    struct Item {
        juce::String name, help;
    };
    Choice(Param &, const std::vector<Item> &, int columns, int gapX, int gapY,
           std::function<void()> beforeChange = {});
    void resized() override;
    int value() const { return now; }
    std::function<void()> onChange;
    juce::OwnedArray<juce::TextButton> buttons;

private:
    int columns, gapX, gapY, now = 0;
    std::unique_ptr<juce::ParameterAttachment> link;
};

// Whatever suits the parameter: a switch for on/off, a menu for choices, otherwise a knob. For pages built from a list.
struct Control : juce::Component {
    Control(Param &, const juce::String &name, const juce::String &helpText, Knob::Options = {});
    void resized() override;
    std::unique_ptr<Knob> knob;
    std::unique_ptr<Menu> menu;
    std::unique_ptr<Switch> button;
};

// The strip at the top of a window: < preset > Save Undo Redo, and any extra buttons. The plugin fills in the
// functions.
struct PresetBar : juce::Component {
    PresetBar();
    void resized() override;
    void addButton(juce::Button &, int width); // goes after Redo; the name gets narrower
    void show(const juce::String &name, bool edited, bool canUndo, bool canRedo);

    std::function<void(juce::PopupMenu &)> fillMenu; // the built-in presets
    int builtIn = 0;                                 // how many there are
    std::function<void(int)> loadBuiltIn;            // counting from 0
    std::function<int()> builtInNow;                 // the loaded one, or -1
    std::function<juce::String()> savedNow;          // the name of the user's own preset, if that is what is loaded
    std::function<void()> undo, redo;
    std::function<bool(const juce::File &)> load, save; // the user's own presets; false if it failed
    std::function<void(const juce::String &)> say;      // shows a message to the user
    juce::File folder;
    juce::String extension, newName; // e.g. "damper", "My preset"
    juce::TextButton name, prev{"<"}, next{">"}, saveBtn{"Save"}, undoBtn{"Undo"}, redoBtn{"Redo"};

private:
    void openMenu();
    void openSave();
    void step(int by); // through the built-in presets and then the user's own, like the menu
    void findSaved();
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Array<juce::File> files;
    std::vector<std::pair<juce::Button *, int>> extras;
};

// A window with a fixed design size that scales to any size. Put children on body, place them in layout(), paint in
// draw(), and call open() at the end of the constructor. Coordinates are always in the design size.
// Tells whether what a component shows is any different from last time, so it only redraws when there is something new.
// On every tick, add() everything paint() depends on, then ask changed(). Round levels to what can be seen first.
class Shown {
public:
    void add(double v) { mix(std::bit_cast<juce::uint64>(v)); }
    void add(const juce::String &s) { mix((juce::uint64)s.hashCode64()); }
    void add(float v, float step) { add((double)std::round(v / step)); }
    template <class... T> bool changed(const T &...last) {
        (add(last), ...);
        const bool is = now != before;
        before = now;
        now = start;
        return is;
    }

private:
    static constexpr juce::uint64 start = 0xcbf29ce484222325;
    void mix(juce::uint64 v) {
        now = (now ^ v) * 0x9e3779b97f4a7c15;
        now ^= now >> 32;
    }
    juce::uint64 now = start, before = 0;
};

class Window : public juce::AudioProcessorEditor {
public:
    Window(juce::AudioProcessor &, int designWidth, int designHeight);
    ~Window() override { setLookAndFeel(nullptr); }
    void paint(juce::Graphics &g) override { g.fillAll(col::ground); }
    void resized() override;

protected:
    virtual void layout() = 0;
    virtual void draw(juce::Graphics &) = 0;
    void open();
    void add(std::initializer_list<juce::Component *> list) {
        for (auto *c : list)
            body.addAndMakeVisible(c);
    }
    void say(const juce::String &message) {
        note = message;
        noteUntil = juce::Time::getMillisecondCounter() + 4000;
    }
    juce::String message() const; // what say() last said, while it is fresh
    juce::String helpUnderMouse() const { return ui::helpUnderMouse(*this); }
    Look look;
    struct Body : juce::Component {
        Window *owner = nullptr;
        void paint(juce::Graphics &g) override {
            if (owner)
                owner->draw(g);
        }
    } body;
    const int W, H;

private:
    juce::String note;
    juce::uint32 noteUntil = 0;
};
} // namespace ui
