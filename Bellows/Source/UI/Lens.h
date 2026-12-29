#pragma once
#include "../PluginProcessor.h"
#include <Widgets.h>
#include <juce_dsp/juce_dsp.h>

// The Focus control. The ring around it is the knob. Inside, every point of light is a small range of frequencies, as
// bright as it is loud, and out of focus the points swell into soft discs like lights behind a camera lens.
class Lens : public juce::Slider {
public:
    explicit Lens(BellowsProcessor &);
    void refresh(); // on every tick of the window
    void paint(juce::Graphics &) override;
    void resized() override;

    static constexpr float radius = 172; // of the glass
    juce::Point<float> centre() const { return {(float)getWidth() / 2, radius + 34}; }

private:
    struct Light {
        juce::Point<float> at; // inside a circle of radius 1
        float hz, size, turn;
        bool pink;
        float level = 0;
    };
    void listen(bool playing);
    void drawRing(juce::Graphics &) const;
    void drawLights(juce::Graphics &) const;

    BellowsProcessor &p;
    std::vector<Light> lights;
    juce::dsp::FFT fft{12};
    std::vector<float> window, spectrum;
    juce::uint32 heardAt = 0;
    int quietTicks = 100;
    float blur = 0;
    juce::Path iris;
    ui::Shown shown;
    juce::SliderParameterAttachment link;
};
