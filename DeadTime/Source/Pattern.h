#pragma once
#include "Engine.h"
#include <juce_audio_utils/juce_audio_utils.h>

// What plays: a time curve and a volume curve, each with its own length.
struct Pattern {
    juce::String name{"Flat"}, note{"Leaves the sound alone. Draw on it to start your own."};
    double timeBars = 1, volumeBars = 1;
    Curve time = Curve::flat(0), volume = Curve::flat(1);
    bool edited = false;

    bool operator==(const Pattern &o) const {
        return name == o.name && timeBars == o.timeBars && volumeBars == o.volumeBars && time == o.time &&
               volume == o.volume && edited == o.edited;
    }
    dsp::CompiledPattern compiled() const {
        dsp::CompiledPattern c;
        c.time.build(time, false);
        c.volume.build(volume, true);
        c.timeBars = timeBars;
        c.volumeBars = volumeBars;
        return c;
    }
    juce::ValueTree save() const;
    static Pattern load(const juce::ValueTree &);
};

namespace lengths {
constexpr double bars[]{0.25, 0.5, 1, 2, 4};
inline juce::String name(double b) {
    return b == 0.25 ? "1/4 bar" : b == 0.5 ? "1/2 bar" : b == 1 ? "1 bar" : juce::String((int)b) + " bars";
}
} // namespace lengths

struct Preset {
    juce::String category;
    Pattern pattern;
};
namespace presets {
const std::vector<Preset> &all(); // grouped by technique
const juce::StringArray &categories();
} // namespace presets
