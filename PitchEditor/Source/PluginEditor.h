#pragma once
#include "UI/NoteView.h"

// A knob for something about the selected notes, which the host does not know as a parameter.
struct NoteKnob : juce::Component {
    NoteKnob(PitchEditorProcessor &, const juce::String &name, const juce::String &helpText, double lo, double hi,
             double normal, const juce::String &unit, std::function<double(const pitched::Note &)> get,
             std::function<void(pitched::Note &, float)> set);
    void refresh(const pitched::Note *); // the note to show, or nullptr if none is selected
    void resized() override { slider.setBounds(getLocalBounds().withTrimmedTop(20)); }
    void paint(juce::Graphics &) override;
    juce::Slider slider;

private:
    PitchEditorProcessor &p;
    juce::String label;
    std::function<double(const pitched::Note &)> get;
    std::function<void(pitched::Note &, float)> set;
    bool dragging = false;
};

// The window: capture at the top, the notes in the middle. Below: put everything in tune, in time, or change the
// selected notes.
class PitchEditorEditor : public ui::Window, private juce::Timer {
public:
    explicit PitchEditorEditor(PitchEditorProcessor &);
    ~PitchEditorEditor() override { stopTimer(); }
    void tick();
    NoteView notes;
    juce::TextButton captureBtn{"Capture"};

private:
    void timerCallback() override { tick(); }
    void layout() override;
    void draw(juce::Graphics &) override;
    void drawOverNotes(juce::Graphics &);

    struct Cover : juce::Component { // instructions, where the notes will be
        std::function<void(juce::Graphics &)> onPaint;
        void paint(juce::Graphics &g) override { onPaint(g); }
    } cover;
    PitchEditorProcessor &p;
    juce::TextButton undoBtn{"Undo"}, redoBtn{"Redo"}, fitBtn{"Show all"}, findKey{"Find key"}, tuneBtn, tightenBtn,
        splitBtn{"Split"}, joinBtn{"Join"}, muteBtn{"Mute"}, resetBtn{"Reset"};
    ui::Switch bypass;
    ui::Menu key, scale, grid;
    ui::Knob tune, tighten;
    juce::OwnedArray<NoteKnob> knobs;
    juce::String helpText, status, shownWords;
    int shownSelected = -1;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PitchEditorEditor)
};
