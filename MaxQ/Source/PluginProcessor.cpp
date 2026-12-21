#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "FactoryPresets.h"
#include "ModuleOrder.h"

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (auto& d : P::defs())
    {
        const juce::ParameterID id (d.id, 1);
        if (d.toggle)
            l.add (std::make_unique<juce::AudioParameterBool> (id, d.name, d.def > 0.5f));
        else if (! d.choices.isEmpty())
            l.add (std::make_unique<juce::AudioParameterChoice> (id, d.name, d.choices, (int) d.def));
        else
        {
            juce::NormalisableRange<float> r (d.lo, d.hi);
            if (d.mid != 0)
                r.setSkewForCentre (d.mid);
            const auto sfx = d.suffix;
            l.add (std::make_unique<juce::AudioParameterFloat> (id, d.name, r, d.def,
                juce::AudioParameterFloatAttributes()
                    .withLabel (sfx.trim())
                    .withStringFromValueFunction (
                        [sfx] (float v, int)
                        {
                            if (sfx == " Hz")
                                return v >= 1000 ? juce::String (v / 1000, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
                            if (std::abs (v) >= 100 || sfx == " %")
                                return juce::String (juce::roundToInt (v)) + sfx;
                            return juce::String (v, sfx.isEmpty() ? 2 : 1) + sfx;
                        })
                    .withValueFromStringFunction (
                        [] (const juce::String& s) { return s.getFloatValue() * (s.containsIgnoreCase ("k") ? 1000.f : 1.f); })));
        }
    }
    return l;
}
MaxQProcessor::MaxQProcessor()
    : AudioProcessor (BusesProperties()
              .withInput ("Input", juce::AudioChannelSet::stereo(), true)
              .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
              .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      state (*this, nullptr, "MAXQ", layout()), order (pack (dsp::defaultOrder()))
{
    for (size_t i = 0; i < P::Count; ++i)
    {
        params[i] = state.getParameter (P::defs()[i].id);
        raw[i] = state.getRawParameterValue (P::defs()[i].id);
        params[i]->addListener (this);
    }
    const auto v = factory (factoryNames().indexOf ("Everything"));
    for (int i = 0; i < P::Count; ++i)
        params[(size_t) i]->setValueNotifyingHost (
            params[(size_t) i]->convertTo0to1 (v[(size_t) i])); // a new instance opens on the full chain
    setLoaded ("Everything", 0);
}
MaxQProcessor::~MaxQProcessor()
{
    cancel = true;
    worker.stopThread (10000);
    for (auto* q : params)
        q->removeListener (this);
}

bool MaxQProcessor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto o = b.getMainOutputChannelSet();
    const auto sc = b.inputBuses.size() > 1 ? b.getChannelSet (true, 1) : juce::AudioChannelSet::disabled();
    if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
        return false;
    return o == b.getMainInputChannelSet() && (o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono());
}
void MaxQProcessor::prepareToPlay (double sr, int block)
{
    if (astate == Assist::listening && sr != rate)
        cancelAssistant();
    if (levelState == Level::listening && sr != rate)
    {
        levelHeard = 0;
        probeFresh = true;
    }
    rate = sr;
    monoLen = std::max (block, 64);
    mono.calloc ((size_t) monoLen);
    engine.prepare (sr);
    setLatencySamples (engine.total);
}
static float peak (const float* x, int n)
{
    const auto r = juce::FloatVectorOperations::findMinAndMax (x, n);
    return juce::jmax (r.getStart(), -r.getStart(), r.getEnd(), -r.getEnd());
}
// Audio thread. Notices whether sound is arriving and, while setting the level, measures its loudness.
void MaxQProcessor::listen (const float* l, const float* r, int n)
{
    const bool sound = peak (l, n) + peak (r, n) > 0.003f;
    if (sound)
        lastHeard = juce::Time::getMillisecondCounter();
    if (levelState != Level::listening)
        return;
    if (probeFresh.exchange (false))
    {
        probe.prepare (rate);
        levelHeard = 0;
    }
    if (! sound)
        return;
    for (int i = 0; i < n; ++i)
        probe.tick (std::isfinite (l[i]) ? l[i] : 0, std::isfinite (r[i]) ? r[i] : 0);
    const double heard = levelHeard + n;
    levelHeard = heard;
    if (heard >= levelSeconds * rate)
    {
        levelLufs = (float) probe.I;
        auto was = Level::listening; // unless it was cancelled meanwhile
        levelState.compare_exchange_strong (was, Level::measured);
    }
}
// Audio thread. Records the passage for the Master Assistant, skipping silence.
void MaxQProcessor::capture (const float* l, const float* r, int n)
{
    const juce::SpinLock::ScopedTryLockType lock (capLock);
    if (! lock.isLocked() || ! (peak (l, n) + peak (r, n) > 0.0005f)) // written this way round so that NaN counts as silence
        return;
    const int at = capPos, k = std::min (n, (int) capL.size() - at);
    if (k <= 0)
        return;
    std::copy (l, l + k, capL.begin() + at);
    std::copy (r, r + k, capR.begin() + at);
    capPos = at + k;
}
void MaxQProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    const int n = buf.getNumSamples(), nc = getMainBusNumInputChannels();
    const bool routed = getBusCount (true) > 1 && getBus (true, 1)->isEnabled();
    sideConnected = routed;
    juce::AudioBuffer<float> sb;
    if (routed)
        sb = getBusBuffer (buf, true, 1);
    const int sn = sb.getNumChannels();
    if (n == 0 || nc == 0 || monoLen == 0)
        return;
    const auto v = values();
    const auto o = unpack (order.load());
    if (astate == Assist::listening || levelState == Level::listening)
        listen (buf.getReadPointer (0), buf.getReadPointer (nc > 1 ? 1 : 0), n);
    for (int pos = 0; pos < n;)
    {
        const int m = nc > 1 ? n : std::min (n - pos, monoLen);
        float* L = buf.getWritePointer (0) + pos;
        float* R = nc > 1 ? buf.getWritePointer (1) + pos : mono.get();
        if (nc == 1)
            std::copy (L, L + m, R);
        if (astate == Assist::listening)
            capture (L, R, m);
        engine.process (L, R, m, v, o, sn > 0 ? sb.getReadPointer (0) + pos : nullptr, sn > 1 ? sb.getReadPointer (1) + pos : nullptr);
        pos += m;
    }
}

void MaxQProcessor::setParam (int i, float v)
{
    auto* p = param (i);
    p->setValueNotifyingHost (p->convertTo0to1 (v));
}
void MaxQProcessor::editParam (int i, float v)
{
    param (i)->beginChangeGesture();
    setParam (i, v);
    param (i)->endChangeGesture();
}
void MaxQProcessor::apply (const P::Values& v)
{
    for (int i = 0; i < P::Count; ++i)
        if (i != P::gBypass && std::abs (value (i) - v[(size_t) i]) > 1e-4f)
            editParam (i, v[(size_t) i]);
}
dsp::Order MaxQProcessor::getOrder() const { return unpack (order); }
void MaxQProcessor::setOrder (const dsp::Order& o)
{
    if (valid (o))
    {
        order = pack (o);
        state.state.setProperty ("chain", chainText (o), nullptr);
        updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    }
}

juce::StringArray MaxQProcessor::factoryNames() { return presets::names(); }
juce::String MaxQProcessor::factoryNote (int n) { return presets::note (n); }
P::Values MaxQProcessor::factory (int n) const { return presets::values (n); }
void MaxQProcessor::loadFactory (int n)
{
    auto v = factory (n);
    v[P::gIn] = value (P::gIn);
    v[P::rbSource] = value (P::rbSource); // these belong to the song, not the preset
    v[P::gMatch] = value (P::gMatch);
    v[P::gDither] = value (P::gDither);
    beginEdit ("Load " + factoryNames()[n]);
    apply (v);
    setLoaded (factoryNames()[n], n);
    endEdit();
}
void MaxQProcessor::startLevel()
{
    levelHeard = 0;
    probeFresh = true;
    levelState = Level::listening;
}
void MaxQProcessor::pollLevel()
{
    if (levelState != Level::measured)
        return;
    levelState = Level::idle;
    const float in = levelLufs;
    if (in < -60)
    {
        levelNote = "That was too quiet to measure. Try a louder part.";
        return;
    }
    const float g = juce::jlimit (-24.f, 24.f, workingLufs - in);
    beginEdit ("Set input level");
    editParam (P::gIn, g);
    endEdit();
    levelSet = true;
    levelNote = {};
}

void MaxQProcessor::startAssistant (const assistant::Options& o, double sec)
{
    cancelAssistant();
    opts = o;
    const auto n = (size_t) (sec * rate);
    std::vector<float> a (n), b (n);
    {
        const juce::SpinLock::ScopedLockType lk (capLock);
        capL.swap (a);
        capR.swap (b);
        capPos = 0;
        capLen = (int) n;
    }
    astate = Assist::listening;
}
void MaxQProcessor::cancelAssistant()
{
    cancel = true;
    worker.stopThread (10000);
    cancel = false;
    workDone = false;
    astate = Assist::idle;
}
void MaxQProcessor::Worker::run()
{
    o.pending = assistant::run (o.capL, o.capR, o.rate, o.opts, o.baseVals, o.cancel);
    o.workDone = true;
}
void MaxQProcessor::pollAssistant()
{
    if (astate == Assist::listening && capPos >= capLen)
    {
        baseVals = values();
        workDone = false;
        astate = Assist::thinking;
        worker.startThread();
    }
    else if (astate == Assist::thinking && workDone)
    {
        worker.waitForThreadToExit (2000);
        result = pending;
        if (result.ok)
        {
            beginEdit ("Master Assistant");
            setOrder (dsp::defaultOrder());
            apply (result.v);
            setLoaded ("Master Assistant");
            endEdit();
        }
        astate = Assist::done;
    }
}
juce::AudioProcessorEditor* MaxQProcessor::createEditor() { return new MaxQEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MaxQProcessor(); }
