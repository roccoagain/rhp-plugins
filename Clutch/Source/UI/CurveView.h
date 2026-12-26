#pragma once
#include "../PluginProcessor.h"
#include <Widgets.h>

// What the toolbar has selected. Shared by both curves.
struct Tools {
    enum Mode { Points, Paint, Select } mode = Points;
    double grid = 0.25; // in quarter notes, 0 = off
};

// One curve you can draw on, over the waveform it is shaping.
class CurveView : public juce::Component {
public:
    CurveView(ClutchProcessor &, Tools &, bool isVolume);
    void refresh(); // call on a timer
    void paint(juce::Graphics &) override;
    void mouseMove(const juce::MouseEvent &) override;
    void mouseExit(const juce::MouseEvent &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseDoubleClick(const juce::MouseEvent &) override;

    // Toolbar actions. They use the selected part, or everything if nothing is selected.
    void copy();
    void paste();
    void mirror();
    void flip();
    void repeat();
    void clear();
    bool hasSelection() const { return to > from; }
    void clearSelection() {
        from = to = 0;
        repaint();
    }

    double bars() const { return volume ? pattern.volumeBars : pattern.timeBars; }
    void setBars(double);
    int depth() const {
        return volume ? 1 : pattern.time.highest() > 1.0001 ? 2 : wantedDepth;
    } // loops shown, top to bottom
    void setDepth(int d) {
        wantedDepth = d;
        repaint();
    }
    double quarters() const { return bars() * p.view().barQuarters.load(); }

    bool focused = false;
    std::function<void()> onFocus;
    static juce::String speedName(double speed, double backQuarters);

    // For tests: where a point of the curve is on screen.
    juce::Point<float> at(double x, double y) const { return {toX(x), toY(y)}; }

private:
    enum class Over { Nothing, Dot, Line, Jump };
    struct Hit {
        Over what = Over::Nothing;
        int index = -1;
        bool operator==(const Hit &o) const { return what == o.what && index == o.index; }
    };
    struct Span {
        double x0, x1;
        juce::String text;
        double s0, s1;
        bool joined;
    };

    Curve &curve() { return volume ? pattern.volume : pattern.time; }
    const Curve &curve() const { return volume ? pattern.volume : pattern.time; }
    juce::Rectangle<float> plot() const;
    float toX(double x) const {
        const auto r = plot();
        return r.getX() + (float)x * r.getWidth();
    }
    float toY(double y) const {
        const auto r = plot();
        return volume ? r.getBottom() - (float)y * r.getHeight() : r.getY() + (float)(y / depth()) * r.getHeight();
    }
    double fromX(float x) const {
        const auto r = plot();
        return std::clamp((double)((x - r.getX()) / r.getWidth()), 0.0, 1.0);
    }
    double fromY(float y) const {
        const auto r = plot();
        const double u = std::clamp((double)((y - r.getY()) / r.getHeight()), 0.0, 1.0);
        return volume ? 1 - u : u * depth();
    }
    double snapX(double x, bool free) const;
    double snapY(double y, double x, int point,
                 bool free) const; // point: its index, or -1 for a level that starts after a jump
    Hit whatIsAt(juce::Point<float>) const;
    void change(); // sends the edited curve to the sound
    void describe(Hit);
    void showMenu(Hit, juce::Point<float>);
    void setSpeed(int segment, double speed);
    void paintStep(const juce::MouseEvent &);
    std::vector<Span> spans() const;
    void drawGrid(juce::Graphics &) const;
    void drawWave(juce::Graphics &) const;
    void drawCurve(juce::Graphics &) const;
    void drawLabels(juce::Graphics &) const;

    ClutchProcessor &p;
    Tools &tools;
    const bool volume;
    Pattern pattern;
    int revision = -1, slot = 0, wantedDepth = 1; // slot: which pattern this is a copy of
    Hit hover, drag;
    bool dragging = false, saved = false, moved = false, justAdded = false;
    Curve before;
    juce::Point<float> start;
    double from = 0, to = 0, anchor = 0, lastPaint = -1;
    ui::Shown shown;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CurveView)
};
