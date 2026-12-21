#include "PluginProcessor.h"
#include "PluginEditor.h"

static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto add = [&l](const char *id, const char *name, NormalisableRange<float> range, float def,
                    std::function<String(float)> text) {
        l.add(std::make_unique<AudioParameterFloat>(
            ParameterID(id, 1), name, range, def,
            AudioParameterFloatAttributes()
                .withStringFromValueFunction([text](float v, int) { return text(v); })
                .withValueFromStringFunction([](const String &s) { return s.getFloatValue(); })));
    };
    auto onOff = [&l](const char *id, const char *name, bool def) {
        l.add(std::make_unique<AudioParameterBool>(ParameterID(id, 1), name, def));
    };
    auto skewed = [](float lo, float hi, float step, float centre) {
        NormalisableRange<float> r(lo, hi, step);
        r.setSkewForCentre(centre);
        return r;
    };
    auto ms = [](float v) { return String(v, v < 10 ? 1 : 0) + " ms"; };
    auto percent = [](float v) { return String(roundToInt(v)) + " %"; };

    onOff("time", "Time On", true);
    add("timefade", "Time Smooth", skewed(0.5f, 60, 0.1f, 8), 5, ms);
    add("lows", "Keep Lows", skewed(20, 500, 1, 130), 20,
        [](float v) { return v <= 20.5f ? String("Off") : String(roundToInt(v)) + " Hz"; });
    onOff("volume", "Volume On", true);
    add("amount", "Volume Amount", {0, 100, 1}, 100, percent);
    add("volumefade", "Volume Smooth", skewed(0.5f, 60, 0.1f, 8), 4, ms);
    add("mix", "Mix", {0, 100, 1}, 100, percent);
    add("nudge", "Nudge", {-50, 50, 0.1f}, 0, [](float v) {
        if (std::abs(v) < 0.05f)
            v = 0;
        return (v > 0 ? "+" : "") + String(v, 1) + " ms";
    });
    onOff("bypass", "Bypass", false);
    return l;
}

DeadTimeProcessor::DeadTimeProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "DEADTIME", layout()) {
    auto raw = [this](const char *id) { return state.getRawParameterValue(id); };
    pTime = raw("time");
    pVolume = raw("volume");
    pTimeFade = raw("timefade");
    pVolumeFade = raw("volumefade");
    pAmount = raw("amount");
    pLows = raw("lows");
    pMix = raw("mix");
    pNudge = raw("nudge");
    pBypass = raw("bypass");
    store({});
}
bool DeadTimeProcessor::isBusesLayoutSupported(const BusesLayout &b) const {
    const auto out = b.getMainOutputChannelSet();
    return out == b.getMainInputChannelSet() &&
           (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}
void DeadTimeProcessor::prepareToPlay(double rate, int) { engine.prepare(rate); }
void DeadTimeProcessor::reset() { engine.reset(); }

void DeadTimeProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &) {
    juce::ScopedNoDenormals noDenormals;
    if (waiting.load(std::memory_order_acquire))
        if (const juce::SpinLock::ScopedTryLockType l(mailLock); l.isLocked()) {
            engine.setPattern(mail);
            waiting = false;
        }

    dsp::Transport t;
    if (auto *head = getPlayHead())
        if (const auto p = head->getPosition()) {
            t.bpm = juce::jlimit(10.0, 999.0, p->getBpm().orFallback(120.0));
            if (const auto sig = p->getTimeSignature(); sig && sig->numerator > 0 && sig->denominator > 0)
                t.barQuarters = sig->numerator * 4.0 / sig->denominator;
            t.ppq = p->getPpqPosition().orFallback(0.0);
            t.barStart = p->getPpqPositionOfLastBarStart().orFallback(0.0);
            t.playing = p->getIsPlaying() && p->getPpqPosition().hasValue();
        }
    dsp::Settings s;
    s.timeOn = *pTime > 0.5f;
    s.volumeOn = *pVolume > 0.5f;
    s.bypass = *pBypass > 0.5f;
    s.timeFade = *pTimeFade * 0.001;
    s.volumeFade = *pVolumeFade * 0.001;
    s.nudge = *pNudge * 0.001;
    s.amount = *pAmount * 0.01f;
    s.mix = *pMix * 0.01f;
    s.lowsHz = *pLows > 20.5f ? pLows->load() : 0.0f;
    engine.process(buffer.getArrayOfWritePointers(), std::min(getTotalNumOutputChannels(), buffer.getNumChannels()),
                   buffer.getNumSamples(), t, s);
}

// The pattern
Pattern DeadTimeProcessor::pattern() const {
    const juce::ScopedLock l(lock);
    return current;
}
bool DeadTimeProcessor::store(const Pattern &p) {
    {
        const juce::ScopedLock l(lock);
        if (current == p && revision > 0)
            return false;
        current = p;
    }
    const auto c = p.compiled();
    {
        const juce::SpinLock::ScopedLockType l(mailLock);
        mail = c;
        waiting.store(true, std::memory_order_release);
    }
    ++revision;
    return true;
}
void DeadTimeProcessor::setPattern(const Pattern &p) {
    if (store(p))
        updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
} // so the DAW knows there is something to save
void DeadTimeProcessor::checkpoint() {
    undos.push_back(pattern());
    redos.clear();
    if (undos.size() > 100)
        undos.erase(undos.begin());
}
void DeadTimeProcessor::travel(std::vector<Pattern> &from, std::vector<Pattern> &to) {
    const auto now = pattern();
    while (!from.empty() && from.back() == now)
        from.pop_back(); // a click that changed nothing is not a step
    if (from.empty())
        return;
    to.push_back(now);
    setPattern(from.back());
    from.pop_back();
}
void DeadTimeProcessor::undo() { travel(undos, redos); }
void DeadTimeProcessor::redo() { travel(redos, undos); }

// Saving
void DeadTimeProcessor::getStateInformation(juce::MemoryBlock &mb) {
    auto t = state.copyState();
    t.removeChild(t.getChildWithName("PATTERN"), nullptr);
    t.appendChild(pattern().save(), nullptr);
    if (auto x = t.createXml())
        copyXmlToBinary(*x, mb);
}
void DeadTimeProcessor::setStateInformation(const void *d, int n) {
    const auto x = getXmlFromBinary(d, n);
    if (!x || !x->hasTagName(state.state.getType()))
        return;
    auto t = juce::ValueTree::fromXml(*x);
    const auto p = t.getChildWithName("PATTERN");
    if (p.isValid()) {
        store(Pattern::load(p));
        t.removeChild(p, nullptr);
    }
    state.replaceState(t);
}
juce::File DeadTimeProcessor::presetDir() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Application Support/Dead Time/Presets");
}
bool DeadTimeProcessor::savePreset(const juce::File &f) {
    f.getParentDirectory().createDirectory();
    auto p = pattern();
    p.name = f.getFileNameWithoutExtension();
    p.note = "Saved by you.";
    p.edited = false;
    const auto x = p.save().createXml();
    if (!x || !x->writeTo(f))
        return false;
    setPattern(p);
    return true;
}
bool DeadTimeProcessor::loadPreset(const juce::File &f) {
    const auto x = juce::parseXML(f);
    if (!x)
        return false;
    const auto t = juce::ValueTree::fromXml(*x);
    if (!t.hasType("PATTERN"))
        return false;
    checkpoint();
    setPattern(Pattern::load(t));
    return true;
}

juce::AudioProcessorEditor *DeadTimeProcessor::createEditor() { return new DeadTimeEditor(*this); }
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new DeadTimeProcessor(); }
