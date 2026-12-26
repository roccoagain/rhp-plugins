#pragma once
#include "../PluginProcessor.h"
#include <Widgets.h>

// The big picture: the sound (grey), what is being cut (the accent, hanging from the top), and where Damper listens
// (white line with draggable bands).
class GraphView : public juce::Component {
public:
    explicit GraphView(DamperProcessor &);
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseMove(const juce::MouseEvent &) override;
    void mouseExit(const juce::MouseEvent &) override { over = -1; }
    void mouseDoubleClick(const juce::MouseEvent &) override;
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
    void refresh(); // reads the meters, and repaints if anything moved
    int selected() const { return chosen; }
    void select(int band);
    void remove(int band);
    std::function<void()> onSelect;
    juce::Point<float> nodeAt(int band) const;
    float xOf(float hz) const;
    float hzOf(float x) const;

private:
    juce::Rectangle<float> plot() const {
        return getLocalBounds().toFloat().withTrimmedLeft(36).withTrimmedRight(36).withTrimmedBottom(20).withTrimmedTop(
            4);
    }
    float yOf(float sensitivity) const;
    float dbOf(float y) const;
    int hit(juce::Point<float>) const;

    DamperProcessor &p;
    int chosen = 1, over = -1, held = -1;
    juce::Point<float> grab;
    std::array<float, damper::gridSize> level{}, cut{};
    std::array<float, damper::gridSize> peak{};
    juce::uint32 lastWheel = 0;
    ui::Shown shown;
};
