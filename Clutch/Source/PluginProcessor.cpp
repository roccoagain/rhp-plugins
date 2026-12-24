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
    juce::StringArray slots;
    for (int i = 1; i <= Bank::size; ++i)
        slots.add(String(i));
    l.choice("pattern", "Pattern", slots, 0);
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
    pPattern = raw("pattern");
    // Undo must never move it: that would take the choice away from the DAW's automation.
    notUndone.add("pattern");
    state.addParameterListener("pattern", this);
    for (int i = 0; i < Bank::size; ++i)
        post({}, i);
}
ClutchProcessor::~ClutchProcessor() { state.removeParameterListener("pattern", this); }
void ClutchProcessor::prepareToPlay(double rate, int) { engine.prepare(rate); }
void ClutchProcessor::reset() { engine.reset(); }

void ClutchProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &) {
    juce::ScopedNoDenormals noDenormals;
    if (waiting.load(std::memory_order_acquire))
        if (const juce::SpinLock::ScopedTryLockType l(mailLock); l.isLocked()) {
            for (int i = 0; i < Bank::size; ++i)
                if (std::exchange(inMail[(size_t)i], false))
                    engine.setPattern(i, mail[(size_t)i]);
            waiting = false;
        }
    engine.play(slot());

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

// The patterns
void ClutchProcessor::select(int n) {
    if (n == slot())
        return;
    aboutToSelect();
    set("pattern", (float)n);
}
Pattern ClutchProcessor::pattern(int n) const {
    const juce::ScopedLock l(lock);
    return current.bank.patterns[(size_t)n];
}
void ClutchProcessor::post(const Pattern &p, int n) {
    const auto c = p.compiled();
    const juce::SpinLock::ScopedLockType l(mailLock);
    mail[(size_t)n] = c;
    inMail[(size_t)n] = true;
    waiting.store(true, std::memory_order_release);
}
bool ClutchProcessor::store(const Pattern &p, int n) {
    {
        const juce::ScopedLock l(lock);
        auto &old = current.bank.patterns[(size_t)n];
        if (old == p)
            return false;
        old = p;
    }
    post(p, n);
    ++revision;
    return true;
}
void ClutchProcessor::setPattern(const Pattern &p, int n) {
    if (store(p, n))
        updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
} // so the DAW knows there is something to save
ClutchDocument ClutchProcessor::document() const {
    const juce::ScopedLock l(lock);
    return current;
}
void ClutchProcessor::setDocument(const ClutchDocument &d) {
    const auto was = document().bank.patterns;
    const auto &now = d.bank.patterns;
    setLoans(d.loans, d.borrower);
    int other = -1;
    for (int i = 0; i < Bank::size; ++i) {
        if (!(now[(size_t)i] == was[(size_t)i]))
            other = i;
        setPattern(now[(size_t)i], i);
    }
    // Show what undo changed, unless the DAW is the one choosing.
    if (const int n = slot(); other >= 0 && now[(size_t)n] == was[(size_t)n] && !automated)
        select(other);
}
// Saving
void ClutchProcessor::saveMore(juce::ValueTree &t) {
    const auto d = document();
    d.bank.save(t);
    t.setProperty("yours", d.loans.text(), nullptr);
    t.setProperty("borrower", d.borrower + 1, nullptr);
}
void ClutchProcessor::loadMore(juce::ValueTree &t, int) {
    setLoans(rhp::Loans::read(t["yours"].toString()), (int)t.getProperty("borrower", 1) - 1);
    t.removeProperty("yours", nullptr);
    t.removeProperty("borrower", nullptr);
    if (!t.getChildWithName("PATTERN").isValid())
        return;
    const auto b = Bank::load(t);
    for (int i = 0; i < Bank::size; ++i)
        store(b.patterns[(size_t)i], i);
    while (t.getChildWithName("PATTERN").isValid())
        t.removeChild(t.getChildWithName("PATTERN"), nullptr);
}
void ClutchProcessor::setStateInformation(const void *data, int size) {
    WithUndo::setStateInformation(data, size);
    automated = false;
}
juce::File ClutchProcessor::presetDir() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Application Support/Clutch/Presets");
}
void ClutchProcessor::setLoans(const rhp::Loans &loans, int borrower) {
    const juce::ScopedLock l(lock);
    current.loans = loans;
    current.borrower = borrower;
}
template <class F> void ClutchProcessor::forEachInPreset(F f) const {
    // What presets never store or change.
    static const juce::StringArray skipped{"bypass", "pattern"};
    for (auto *q : getParameters())
        if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q); r && !skipped.contains(r->getParameterID()))
            f(*r);
}
bool ClutchProcessor::savePreset(const juce::File &f) {
    f.getParentDirectory().createDirectory();
    const int n = slot();
    auto p = pattern(n);
    p.name = f.getFileNameWithoutExtension();
    p.note = rhp::savedByUser;
    p.edited = false;
    auto now = document().loans;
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
    setLoans(now, n);
    setPattern(p, n);
    return true;
}
template <class F> void ClutchProcessor::load(const Pattern &p, bool hasKnobs, F valueOf) {
    checkpoint();
    const int n = slot();
    if (auto d = document(); hasKnobs || d.borrower == n) {
        forEachInPreset([&](auto &r) { d.loans.apply(r, valueOf(r)); });
        setLoans(d.loans, n);
    }
    setPattern(p, n);
}
void ClutchProcessor::loadPreset(const Pattern &p) {
    load(p, false, [](auto &) { return std::optional<float>(); });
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
    load(p, knobs.isValid(), [&](auto &r) {
        const auto *v = knobs.getPropertyPointer(r.getParameterID());
        const float value = v != nullptr ? v->toString().getFloatValue() : NAN;
        return std::isfinite(value) ? std::optional(r.convertTo0to1(value)) : std::nullopt;
    });
    return true;
}
bool ClutchProcessor::edited() const {
    const int n = slot();
    const auto d = document();
    const auto &p = d.bank.patterns[(size_t)n];
    bool same = !p.edited;
    if (p.note == rhp::savedByUser && d.borrower == n) {
        forEachInPreset([&](auto &r) { same &= d.loans.untouched(r); });
    }
    return !same;
}

juce::AudioProcessorEditor *ClutchProcessor::createEditor() { return new ClutchEditor(*this); }
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new ClutchProcessor(); }
