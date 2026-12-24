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

// DEADTIME names the state in saved projects, from when the plugin was called that, so it stays.
ClutchProcessor::ClutchProcessor() : WithUndo("Clutch", "DEADTIME", params()) {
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
void ClutchProcessor::prepareToPlay(double rate, int) { engine.prepare(rate); }
void ClutchProcessor::reset() { engine.reset(); }

void ClutchProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &) {
    juce::ScopedNoDenormals noDenormals;
    if (waiting.load(std::memory_order_acquire))
        if (const juce::SpinLock::ScopedTryLockType l(mailLock); l.isLocked()) {
            engine.setPattern(mail);
            waiting = false;
        }

    clutch::Transport t;
    if (auto *head = getPlayHead())
        if (const auto p = head->getPosition()) {
            t.bpm = juce::jlimit(10.0, 999.0, p->getBpm().orFallback(120.0));
            if (const auto sig = p->getTimeSignature(); sig && sig->numerator > 0 && sig->denominator > 0)
                t.barQuarters = sig->numerator * 4.0 / sig->denominator;
            t.ppq = p->getPpqPosition().orFallback(0.0);
            t.barStart = p->getPpqPositionOfLastBarStart().orFallback(0.0);
            t.playing = p->getIsPlaying() && p->getPpqPosition().hasValue();
        }
    clutch::Settings s;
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
Pattern ClutchProcessor::pattern() const {
    const juce::ScopedLock l(lock);
    return current;
}
bool ClutchProcessor::store(const Pattern &p) {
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
void ClutchProcessor::setPattern(const Pattern &p) {
    if (store(p))
        updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
} // so the DAW knows there is something to save
// Saving
void ClutchProcessor::saveMore(juce::ValueTree &t) {
    t.removeChild(t.getChildWithName("PATTERN"), nullptr);
    t.appendChild(pattern().save(), nullptr);
    t.setProperty("yours", currentLoans().text(), nullptr);
}
void ClutchProcessor::loadMore(juce::ValueTree &t, int) {
    setLoans(rhp::Loans::read(t["yours"].toString()));
    t.removeProperty("yours", nullptr);
    if (const auto p = t.getChildWithName("PATTERN"); p.isValid()) {
        store(Pattern::load(p));
        t.removeChild(p, nullptr);
    }
}
juce::File ClutchProcessor::presetDir() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Application Support/Clutch/Presets");
}
rhp::Loans ClutchProcessor::currentLoans() const {
    const juce::ScopedLock l(lock);
    return loans;
}
void ClutchProcessor::setLoans(const rhp::Loans &now) {
    const juce::ScopedLock l(lock);
    loans = now;
}
template <class F> void ClutchProcessor::forEachInPreset(F f) const {
    // What presets never store or change.
    static const juce::StringArray skipped{"bypass"};
    for (auto *q : getParameters())
        if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q); r && !skipped.contains(r->getParameterID()))
            f(*r);
}
bool ClutchProcessor::savePreset(const juce::File &f) {
    f.getParentDirectory().createDirectory();
    auto p = pattern();
    p.name = f.getFileNameWithoutExtension();
    p.note = rhp::savedByUser;
    p.edited = false;
    auto now = currentLoans();
    juce::ValueTree knobs("KNOBS");
    forEachInPreset([&](auto &r) {
        knobs.setProperty(r.getParameterID(), r.convertFrom0to1(r.getValue()), nullptr);
        now.keep(r);
    });
    auto t = p.save();
    t.appendChild(knobs, nullptr);
    const auto x = t.createXml();
    if (!x || !x->writeTo(f))
        return false;
    setLoans(now);
    setPattern(p);
    return true;
}
template <class F> void ClutchProcessor::load(const Pattern &p, F valueOf) {
    checkpoint();
    auto now = currentLoans();
    forEachInPreset([&](auto &r) { now.apply(r, valueOf(r)); });
    setLoans(now);
    setPattern(p);
}
void ClutchProcessor::loadPreset(const Pattern &p) {
    load(p, [](auto &) { return std::optional<float>(); });
}
bool ClutchProcessor::loadPreset(const juce::File &f) {
    const auto x = juce::parseXML(f);
    if (!x)
        return false;
    const auto t = juce::ValueTree::fromXml(*x);
    if (!t.hasType("PATTERN"))
        return false;
    auto p = Pattern::load(t);
    // The file may have been renamed since.
    p.name = f.getFileNameWithoutExtension();
    p.note = rhp::savedByUser;
    p.edited = false;
    const auto knobs = t.getChildWithName("KNOBS");
    load(p, [&](auto &r) {
        const auto *v = knobs.getPropertyPointer(r.getParameterID());
        const float value = v != nullptr ? v->toString().getFloatValue() : NAN;
        return std::isfinite(value) ? std::optional(r.convertTo0to1(value)) : std::nullopt;
    });
    return true;
}
bool ClutchProcessor::edited() const {
    const auto p = pattern();
    bool same = !p.edited;
    if (p.note == rhp::savedByUser) {
        const auto now = currentLoans();
        forEachInPreset([&](auto &r) { same &= now.untouched(r); });
    }
    return !same;
}

juce::AudioProcessorEditor *ClutchProcessor::createEditor() { return new ClutchEditor(*this); }
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new ClutchProcessor(); }
