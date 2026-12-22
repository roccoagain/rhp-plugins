#include "PluginProcessor.h"
#include "PluginEditor.h"

static rhp::Params params() {
    using juce::String, juce::roundToInt, rhp::text::ms, rhp::text::percent;
    rhp::Params l;

    l.onOff("time", "Time On", true);
    l.add("timefade", "Time Smooth", rhp::Params::skewed(0.5f, 60, 0.1f, 8), 5, ms);
    l.add("lows", "Keep Lows", rhp::Params::skewed(20, 500, 1, 130), 20,
          [](float v) { return v <= 20.5f ? String("Off") : String(roundToInt(v)) + " Hz"; });
    l.onOff("volume", "Volume On", true);
    l.add("amount", "Volume Amount", {0, 100, 1}, 100, percent);
    l.add("volumefade", "Volume Smooth", rhp::Params::skewed(0.5f, 60, 0.1f, 8), 4, ms);
    l.add("mix", "Mix", {0, 100, 1}, 100, percent);
    l.add("nudge", "Nudge", {-50, 50, 0.1f}, 0, [](float v) { return rhp::text::withSign(v, 1, " ms"); });
    l.onOff("bypass", "Bypass", false);
    return l;
}

DeadTimeProcessor::DeadTimeProcessor() : WithUndo("Dead Time", "DEADTIME", params()) {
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
void DeadTimeProcessor::prepareToPlay(double rate, int) { engine.prepare(rate); }
void DeadTimeProcessor::reset() { engine.reset(); }

void DeadTimeProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &) {
    juce::ScopedNoDenormals noDenormals;
    if (waiting.load(std::memory_order_acquire))
        if (const juce::SpinLock::ScopedTryLockType l(mailLock); l.isLocked()) {
            engine.setPattern(mail);
            waiting = false;
        }

    deadtime::Transport t;
    if (auto *head = getPlayHead())
        if (const auto p = head->getPosition()) {
            t.bpm = juce::jlimit(10.0, 999.0, p->getBpm().orFallback(120.0));
            if (const auto sig = p->getTimeSignature(); sig && sig->numerator > 0 && sig->denominator > 0)
                t.barQuarters = sig->numerator * 4.0 / sig->denominator;
            t.ppq = p->getPpqPosition().orFallback(0.0);
            t.barStart = p->getPpqPositionOfLastBarStart().orFallback(0.0);
            t.playing = p->getIsPlaying() && p->getPpqPosition().hasValue();
        }
    deadtime::Settings s;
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
// Saving
void DeadTimeProcessor::saveMore(juce::ValueTree &t) {
    t.removeChild(t.getChildWithName("PATTERN"), nullptr);
    t.appendChild(pattern().save(), nullptr);
}
void DeadTimeProcessor::loadMore(juce::ValueTree &t, int) {
    if (const auto p = t.getChildWithName("PATTERN"); p.isValid()) {
        store(Pattern::load(p));
        t.removeChild(p, nullptr);
    }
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
