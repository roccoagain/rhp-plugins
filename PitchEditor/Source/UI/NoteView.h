#pragma once
#include "../PluginProcessor.h"
#include <Widgets.h>

// The notes, drawn where they sound: time goes right, pitch goes up. Everything about pitch and timing is done by
// dragging here. A ruler with bars runs along the top, and the whole song along the bottom.
class NoteView : public juce::Component {
public:
    explicit NoteView(PitchEditorProcessor &);
    void refresh(); // call often: repaints when something has changed
    void fit();     // shows every note
    void setSplitting(bool);
    bool splitting() const { return cutting; }
    std::function<void()> onSplitDone;
    std::function<void(const juce::String &)> say;

    void paint(juce::Graphics &) override;
    void resized() override;
    void mouseMove(const juce::MouseEvent &) override;
    void mouseExit(const juce::MouseEvent &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseDoubleClick(const juce::MouseEvent &) override;
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
    void mouseMagnify(const juce::MouseEvent &, float) override;
    bool keyPressed(const juce::KeyPress &) override;

    void selectAll(bool);
    void muteSelected();
    // Where a note is drawn, for tests.
    juce::Rectangle<float> boxOf(const Clip &, int note) const;

private:
    enum class Part { none, body, left, right };
    struct Hit {
        int clip = -1, note = -1;
        Part part = Part::none;
        bool operator==(const Hit &) const = default;
    };
    enum class Drag { none, waiting, pitch, time, left, right, box, overview };
    Hit hitAt(juce::Point<float>) const;
    float xOf(double sec) const { return (float)(roll.getX() + (sec - left) * perSecond); }
    double secondsAt(float x) const { return left + (x - roll.getX()) / perSecond; }
    float yOf(double note) const { return (float)(roll.getY() + (top - note) * perNote); }
    double noteAt(float y) const { return top - (y - roll.getY()) / perNote; }
    float rowOf(const Clip &, int note) const; // the pitch a note is drawn at; breaths sit beside what follows
    float snapped(float pitch) const;
    void drawNote(juce::Graphics &, const Clip &, int note, bool hovered) const;
    void drawOverview(juce::Graphics &) const;
    void zoom(double by, float x);
    void clampView();
    std::pair<double, double> span() const; // of everything captured, in seconds
    void hear(const Clip &, int note);

    PitchEditorProcessor &p;
    juce::Rectangle<float> ruler, keys, roll, overview;
    double left = 0, perSecond = 120, top = 72, perNote = 18;
    bool cutting = false;
    int shownVersion = -1, shownKey = -1, clips = 0;
    double shownHeard = -2, shownBpm = 0, shownBeat = 0;
    int shownReady = -1;

    Hit hover, held;
    Drag drag = Drag::none;
    juce::Point<float> from, mouse{-1, -1};
    Doc before; // as it was when the drag began
    std::vector<bool> wasSelected;
    juce::Rectangle<float> box;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NoteView)
};
