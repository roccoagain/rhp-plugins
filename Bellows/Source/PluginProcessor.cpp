#include "PluginProcessor.h"
#include "PluginEditor.h"

// Keep lows below this is off.
constexpr float lowest = 20;

static rhp::Params params() {
    using namespace rhp::text;
    rhp::Params l;
    l.add("focus", "Focus", {0, 100, 0.1f}, 100, percent);
    l.add("depth", "Depth", {0, 100, 0.1f}, 0, percent);
    l.add(
        "glide", "Glide", rhp::Params::skewed(0, 8000, 1, 1000), 0,
        [](float v) { return v < 1000 ? juce::String(juce::roundToInt(v)) + " ms" : juce::String(v / 1000, 2) + " s"; },
        [](const juce::String &s) {
            return s.containsIgnoreCase("s") && !s.containsIgnoreCase("ms") ? s.getFloatValue() * 1000
                                                                            : s.getFloatValue();
        });
    l.add(
        "keeplows", "Keep Lows", rhp::Params::skewed(0, 1000, 1, 150), 0,
        [](float v) { return v < lowest ? juce::String("Off") : hz(v, 2); }, readHz);
    l.add("mix", "Mix", {0, 100, 0.1f}, 100, percent);
    l.onOff("bypass", "Bypass", false);
    return l;
}

BellowsProcessor::BellowsProcessor() : PresetProcessor("Bellows", "BELLOWS", params(), factoryPresets(), {"bypass"}) {
    pFocus = raw("focus");
    pDepth = raw("depth");
    pGlide = raw("glide");
    pLows = raw("keeplows");
    pMix = raw("mix");
    pBypass = raw("bypass");
    state.getParameter("focus")->addListener(&focusHeld);
    state.getParameter("depth")->addListener(&depthHeld);
}
BellowsProcessor::~BellowsProcessor() {
    state.getParameter("focus")->removeListener(&focusHeld);
    state.getParameter("depth")->removeListener(&depthHeld);
}

void BellowsProcessor::prepareToPlay(double rate, int) {
    engine.prepare(rate);
    setLatencySamples(bellows::Engine::latencyFor(rate));
}

void BellowsProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &) {
    juce::ScopedNoDenormals noDenormals;
    bellows::Settings s;
    s.focus = *pFocus * 0.01f;
    s.depth = 1 - *pDepth * 0.01f;
    s.glide = *pGlide * 0.001f;
    s.keepLows = *pLows < lowest ? 0.f : pLows->load();
    s.mix = *pMix * 0.01f;
    s.bypass = *pBypass > 0.5f;
    s.turningFocus = focusHeld.now;
    s.turningDepth = depthHeld.now;
    if (const int channels = std::min(getMainBusNumOutputChannels(), buffer.getNumChannels()); channels > 0)
        engine.process(buffer.getArrayOfWritePointers(), channels, buffer.getNumSamples(), s);
}

juce::AudioProcessorEditor *BellowsProcessor::createEditor() { return new BellowsEditor(*this); }
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new BellowsProcessor(); }
