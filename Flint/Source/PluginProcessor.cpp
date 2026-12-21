#include "PluginProcessor.h"
#include "PluginEditor.h"

static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto add = [&l](const char *id, const char *name, float lo, float hi, float def, const char *unit) {
        const String u(unit);
        l.add(std::make_unique<AudioParameterFloat>(
            ParameterID(id, 1), name, NormalisableRange<float>(lo, hi), def,
            AudioParameterFloatAttributes()
                .withLabel(u)
                .withStringFromValueFunction([u](float v, int) {
                    if (std::abs(v) < 0.05f)
                        v = 0;
                    return String(v, u == "dB" || std::abs(v) < 10 ? 1 : 0) + " " + u;
                })
                .withValueFromStringFunction([](const String &s) { return s.getFloatValue(); })));
    };
    add("attack", "Attack", -100, 100, 0, "%");
    add("sustain", "Sustain", -100, 100, 0, "%");
    add("mix", "Dry/Wet", 0, 100, 100, "%");
    l.add(std::make_unique<AudioParameterBool>(ParameterID("clip", 1), "Clip", true));
    l.add(std::make_unique<AudioParameterBool>(ParameterID("external", 1), "External Sidechain", false));
    add("scgain", "Sidechain Gain", -24, 24, 0, "dB");
    l.add(std::make_unique<AudioParameterChoice>(ParameterID("emphasis", 1), "Emphasis",
                                                 StringArray{"Off", "Low", "Mid", "High"}, 0));
    l.add(std::make_unique<AudioParameterBool>(ParameterID("bypass", 1), "Bypass", false));
    return l;
}

FlintProcessor::FlintProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                         .withInput("Sidechain", juce::AudioChannelSet::stereo(), false)),
      state(*this, nullptr, "FLINT", layout()) {
    auto raw = [this](const char *id) { return state.getRawParameterValue(id); };
    pAttack = raw("attack");
    pSustain = raw("sustain");
    pMix = raw("mix");
    pClip = raw("clip");
    pExternal = raw("external");
    pGain = raw("scgain");
    pEmphasis = raw("emphasis");
    pBypass = raw("bypass");
}

bool FlintProcessor::isBusesLayoutSupported(const BusesLayout &b) const {
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo(),
               out = b.getMainOutputChannelSet();
    if (out != b.getMainInputChannelSet() || (out != mono && out != stereo))
        return false;
    const auto sc = b.inputBuses.size() > 1 ? b.getChannelSet(true, 1) : juce::AudioChannelSet::disabled();
    return sc.isDisabled() || sc == mono || sc == stereo;
}

void FlintProcessor::prepareToPlay(double rate, int) {
    shaper.prepare(rate);
    sliceLength = std::max(1, (int)(rate * sliceTime));
    slice = {};
    sliceFill = 0;
    for (auto &f : filter)
        f.prepare(rate);
    for (auto *s : {&attack, &sustain, &mix})
        s->reset(rate, 0.02);
    reset();
}
void FlintProcessor::reset() {
    shaper.reset();
    for (auto &f : filter)
        f.reset();
    attack.setCurrentAndTargetValue(*pAttack / 100);
    sustain.setCurrentAndTargetValue(*pSustain / 100);
    mix.setCurrentAndTargetValue(*pMix / 100);
}

static void holdLargest(std::atomic<float> &a, float v) {
    if (std::abs(v) > std::abs(a.load(std::memory_order_relaxed)))
        a.store(v, std::memory_order_relaxed);
}

void FlintProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &) {
    juce::ScopedNoDenormals noDenormals;
    auto main = getBusBuffer(buffer, true, 0);
    const int n = buffer.getNumSamples(), channels = std::min(2, main.getNumChannels());
    const bool connected = getBusCount(true) > 1 && getBus(true, 1)->isEnabled();
    externalConnected = connected;
    if (n == 0 || channels == 0 || *pBypass > 0.5f)
        return;

    const bool external = connected && *pExternal > 0.5f, clip = *pClip > 0.5f, solo = listen;
    auto side = external ? getBusBuffer(buffer, true, 1) : main;
    const int sideChannels = std::min(2, side.getNumChannels());
    const float scGain = juce::Decibels::decibelsToGain(pGain->load());
    if (const int e = (int)*pEmphasis; e != filter[0].type)
        for (auto &f : filter)
            f.set(e);
    attack.setTargetValue(*pAttack / 100);
    sustain.setTargetValue(*pSustain / 100);
    mix.setTargetValue(*pMix / 100);

    float *out[2]{main.getWritePointer(0), channels > 1 ? main.getWritePointer(1) : nullptr};
    const float *in[2]{sideChannels > 0 ? side.getReadPointer(0) : nullptr,
                       sideChannels > 1 ? side.getReadPointer(1) : nullptr};
    float topA = 0, topS = 0;
    bool over = false;

    for (int i = 0; i < n; ++i) {
        float det[2]{}, level = 0;
        for (int c = 0; c < sideChannels; ++c) {
            const float x = in[c][i];
            det[c] = filter[c](std::isfinite(x) ? x * scGain
                                                : 0.0f); // a bad sample must not stick in the filters or envelopes
            level = std::max(level, std::abs(det[c]));
        }
        const auto g = shaper.next(level, attack.getNextValue(), sustain.getNextValue(), external);
        const float wet = mix.getNextValue();
        if (std::abs(g.attack) > std::abs(topA))
            topA = g.attack;
        if (std::abs(g.sustain) > std::abs(topS))
            topS = g.sustain;

        const float lin = std::exp(g.total * 0.11512925465f), amount = 1.0f + wet * (lin - 1.0f);
        for (int c = 0; c < channels; ++c) {
            const float dry = out[c][i];
            float y = solo ? det[std::min(c, std::max(0, sideChannels - 1))] : out[c][i] * amount;
            if (clip && std::abs(y) > 1.0f) {
                over = true;
                y = std::copysign(1.0f, y);
            }
            out[c][i] = y;
            slice.out[c] = std::max(slice.out[c], std::abs(y));
            slice.in[c] = std::max(slice.in[c], std::abs(solo ? y : dry));
        }
        if (std::abs(g.attack) > std::abs(slice.attack))
            slice.attack = g.attack;
        if (std::abs(g.sustain) > std::abs(slice.sustain))
            slice.sustain = g.sustain;
        if (++sliceFill >= sliceLength) {
            if (channels == 1) {
                slice.in[1] = slice.in[0];
                slice.out[1] = slice.out[0];
            }
            sliceFifo.write(1).forEach([this](int k) { slices[(size_t)k] = slice; });
            slice = {};
            sliceFill = 0;
        }
    }
    holdLargest(attackDb, topA);
    holdLargest(sustainDb, topS);
    if (over)
        clipped = true;
}

void FlintProcessor::getStateInformation(juce::MemoryBlock &mb) {
    if (auto x = state.copyState().createXml())
        copyXmlToBinary(*x, mb);
}
void FlintProcessor::setStateInformation(const void *d, int n) {
    if (auto x = getXmlFromBinary(d, n))
        if (x->hasTagName(state.state.getType()))
            state.replaceState(juce::ValueTree::fromXml(*x));
}

juce::AudioProcessorEditor *FlintProcessor::createEditor() { return new FlintEditor(*this); }
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new FlintProcessor(); }
