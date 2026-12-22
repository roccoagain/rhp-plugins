#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

// For building a plugin's list of parameters. IDs are in saved projects and presets, so they never change.
namespace rhp {
struct Params {
    using Range = juce::NormalisableRange<float>;
    using Text = std::function<juce::String(float)>;
    using Read = std::function<float(const juce::String &)>;

    juce::AudioProcessorValueTreeState::ParameterLayout list;

    // read is only needed when the text is not simply the number followed by a unit.
    void add(const juce::String &id, const juce::String &name, Range range, float normal, Text text, Read read = {}) {
        list.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID(id, 1), name, range, normal,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction([text](float v, int) { return text(v); })
                .withValueFromStringFunction(
                    [read](const juce::String &s) { return read ? read(s) : s.getFloatValue(); })));
    }
    void onOff(const juce::String &id, const juce::String &name, bool normal) {
        list.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(id, 1), name, normal));
    }
    void choice(const juce::String &id, const juce::String &name, const juce::StringArray &items, int normal) {
        list.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID(id, 1), name, items, normal));
    }
    // A range with centre at 12 o'clock.
    static Range skewed(float lo, float hi, float step, float centre) {
        Range r(lo, hi, step);
        r.setSkewForCentre(centre);
        return r;
    }
};

// Values as text.
namespace text {
inline juce::String percent(float v) { return juce::String(juce::roundToInt(v)) + " %"; }
inline juce::String ms(float v) { return juce::String(v, v < 10 ? 1 : 0) + " ms"; }
// With a + in front when above zero, for controls with zero in the middle.
inline juce::String withSign(float v, int places, const char *unit) {
    if (std::abs(v) < 0.05f)
        v = 0;
    return (v > 0 ? "+" : "") + (places == 0 ? juce::String(juce::roundToInt(v)) : juce::String(v, places)) + unit;
}
inline juce::String hz(float v, int places) {
    return v < 1000 ? juce::String(juce::roundToInt(v)) + " Hz" : juce::String(v / 1000, places) + " kHz";
}
inline float readHz(const juce::String &s) {
    const float v = s.getFloatValue();
    return s.containsIgnoreCase("k") ? v * 1000 : v;
}
} // namespace text
} // namespace rhp
