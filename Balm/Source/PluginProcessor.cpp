#include "PluginProcessor.h"
#include "PluginEditor.h"

static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto add = [&l](const String &id, const String &name, NormalisableRange<float> range, float def,
                    std::function<String(float)> text, std::function<float(const String &)> read = {}) {
        l.add(std::make_unique<AudioParameterFloat>(
            ParameterID(id, 1), name, range, def,
            AudioParameterFloatAttributes()
                .withStringFromValueFunction([text](float v, int) { return text(v); })
                .withValueFromStringFunction([read](const String &s) { return read ? read(s) : s.getFloatValue(); })));
    };
    auto onOff = [&l](const String &id, const String &name, bool def) {
        l.add(std::make_unique<AudioParameterBool>(ParameterID(id, 1), name, def));
    };
    auto choice = [&l](const String &id, const String &name, StringArray items, int def) {
        l.add(std::make_unique<AudioParameterChoice>(ParameterID(id, 1), name, items, def));
    };
    auto skewed = [](float lo, float hi, float step, float centre) {
        NormalisableRange<float> r(lo, hi, step);
        r.setSkewForCentre(centre);
        return r;
    };
    auto ms = [](float v) { return String(v, v < 10 ? 1 : 0) + " ms"; };
    auto percent = [](float v) { return String(roundToInt(v)) + " %"; };
    auto signedText = [](float v, int places, const char *unit) {
        if (std::abs(v) < 0.05f)
            v = 0;
        return (v > 0 ? "+" : "") + (places == 0 ? String(roundToInt(v)) : String(v, places)) + unit;
    };
    auto db = [signedText](float v) { return signedText(v, 1, " dB"); };
    auto tilt = [signedText](float v) { return signedText(v, 0, " %"); };
    auto hz = [](float v) { return v < 1000 ? String(roundToInt(v)) + " Hz" : String(v / 1000, 2) + " kHz"; };
    auto readHz = [](const String &s) {
        const float v = s.getFloatValue();
        return s.containsIgnoreCase("k") ? v * 1000 : v;
    };

    add("depth", "Depth", {0, 100, 0.1f}, 50, percent);
    add("detail", "Detail", {0, 100, 0.1f}, 50, percent);
    choice("mode", "Mode", {"Soft", "Hard"}, 0);
    add("maxcut", "Max Cut", skewed(1, 36, 0.1f, 12), 18, [](float v) { return String(v, 1) + " dB"; });
    add("attack", "Attack", skewed(0.1f, 200, 0.1f, 10), 5, ms);
    add("release", "Release", skewed(5, 1000, 0.1f, 80), 60, ms);
    add("detailtilt", "Detail Tilt", {-100, 100, 1}, 0, tilt);
    add("speedtilt", "Speed Tilt", {-100, 100, 1}, 0, tilt);
    add("link", "Stereo Link", {0, 100, 1}, 100, percent);
    onOff("ms", "Mid/Side", false);
    onOff("external", "Sidechain", false);
    add("mix", "Mix", {0, 100, 0.1f}, 100, percent);
    add("trim", "Wet Trim", {-12, 12, 0.1f}, 0, db);
    onOff("delta", "Hear Cuts", false);
    onOff("live", "No Latency", false);
    onOff("bypass", "Bypass", false);

    const balm::Band start[]{
        {true, balm::LowCut, 80, 0, 1, 0}, {true, balm::Bell, 3000, 0, 1, 0}, {true, balm::HighCut, 18000, 0, 1, 0}};
    for (int i = 0; i < balm::maxBands; ++i) {
        const auto b = i < 3 ? start[i] : balm::Band{};
        const auto n = "Band " + String(i + 1) + " ";
        auto id = [i](const char *w) { return BalmProcessor::bandId(i, w); };
        onOff(id("on"), n + "On", b.on);
        choice(id("type"), n + "Type", {"Bell", "Low cut", "High cut", "Low shelf", "High shelf", "Only here", "Tilt"},
               b.type);
        add(id("hz"), n + "Frequency", skewed(20, 20000, 0.1f, 640), b.hz, hz, readHz);
        add(id("db"), n + "Sensitivity", {-24, 24, 0.1f}, b.db, db);
        add(
            id("q"), n + "Width", skewed(0.2f, 8, 0.01f, 1), b.q, [](float v) { return "Q " + String(v, 2); },
            [](const String &s) { return s.retainCharacters("0123456789.").getFloatValue(); });
        add(id("focus"), n + "Focus", {-100, 100, 1}, 0, tilt);
    }
    return l;
}

BalmProcessor::BalmProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withInput("Sidechain", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "BALM", layout()) {
    auto raw = [this](const juce::String &id) { return state.getRawParameterValue(id); };
    pDepth = raw("depth");
    pDetail = raw("detail");
    pMode = raw("mode");
    pMaxCut = raw("maxcut");
    pAttack = raw("attack");
    pRelease = raw("release");
    pDetailTilt = raw("detailtilt");
    pSpeedTilt = raw("speedtilt");
    pLink = raw("link");
    pMs = raw("ms");
    pExternal = raw("external");
    pMix = raw("mix");
    pTrim = raw("trim");
    pDelta = raw("delta");
    pLive = raw("live");
    pBypass = raw("bypass");
    for (int i = 0; i < balm::maxBands; ++i)
        pBands[(size_t)i] = {raw(bandId(i, "on")), raw(bandId(i, "type")), raw(bandId(i, "hz")),
                             raw(bandId(i, "db")), raw(bandId(i, "q")),    raw(bandId(i, "focus"))};
    state.addParameterListener("live", this);
    named("Start", factoryPresets()[0].note);
}
BalmProcessor::~BalmProcessor() {
    state.removeParameterListener("live", this);
    cancelPendingUpdate();
}

bool BalmProcessor::isBusesLayoutSupported(const BusesLayout &b) const {
    const auto out = b.getMainOutputChannelSet(), mono = juce::AudioChannelSet::mono(),
               stereo = juce::AudioChannelSet::stereo();
    if (out != b.getMainInputChannelSet() || (out != mono && out != stereo))
        return false;
    if (b.inputBuses.size() < 2)
        return true;
    const auto sc = b.getChannelSet(true, 1);
    return sc.isDisabled() || sc == mono || sc == stereo;
}
void BalmProcessor::prepareToPlay(double rate, int) {
    engine.prepare(rate);
    handleAsyncUpdate();
}
void BalmProcessor::handleAsyncUpdate() {
    setLatencySamples(balm::Engine::latencyFor(getSampleRate() > 0 ? getSampleRate() : 48000, *pLive > 0.5f));
}
void BalmProcessor::parameterChanged(const juce::String &, float) {
    if (juce::MessageManager::existsAndIsCurrentThread())
        handleAsyncUpdate();
    else
        triggerAsyncUpdate();
}

balm::Bands BalmProcessor::bands() const {
    balm::Bands all;
    for (size_t i = 0; i < all.size(); ++i) {
        const auto &b = pBands[i];
        all[i] = {*b.on > 0.5f, juce::roundToInt(b.type->load()), *b.hz, *b.db, *b.q, *b.focus * 0.01f};
    }
    return all;
}
void BalmProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &) {
    juce::ScopedNoDenormals noDenormals;
    balm::Settings s;
    s.depth = *pDepth * 0.01f;
    s.detail = *pDetail * 0.01f;
    s.hard = *pMode > 0.5f;
    s.maxCut = *pMaxCut;
    s.attack = *pAttack * 0.001f;
    s.release = *pRelease * 0.001f;
    s.detailTilt = *pDetailTilt * 0.01f;
    s.speedTilt = *pSpeedTilt * 0.01f;
    s.link = *pLink * 0.01f;
    s.midSide = *pMs > 0.5f;
    s.external = *pExternal > 0.5f;
    s.mix = *pMix * 0.01f;
    s.trim = juce::Decibels::decibelsToGain(pTrim->load());
    s.delta = *pDelta > 0.5f;
    s.live = *pLive > 0.5f;
    s.bypass = *pBypass > 0.5f;
    s.bands = bands();

    const int chans = std::min(getMainBusNumOutputChannels(), buffer.getNumChannels()),
              sideChans = getBusCount(true) > 1 ? getChannelCountOfBus(true, 1) : 0;
    const float *sc[2]{};
    const bool connected = sideChans > 0 && buffer.getNumChannels() >= getMainBusNumInputChannels() + sideChans;
    if (connected)
        for (int c = 0; c < 2; ++c)
            sc[c] = buffer.getReadPointer(getChannelIndexInProcessBlockBuffer(true, 1, std::min(c, sideChans - 1)));
    sidechainConnected = connected;
    if (chans > 0)
        engine.process(buffer.getArrayOfWritePointers(), connected ? sc : nullptr, chans, buffer.getNumSamples(), s);
}

// Presets, undo and saving
void BalmProcessor::set(const juce::String &id, float v) {
    if (auto *q = state.getParameter(id)) {
        q->beginChangeGesture();
        q->setValueNotifyingHost(q->convertTo0to1(v));
        q->endChangeGesture();
    }
}
static bool belongsToPreset(const juce::String &id) { return id != "bypass" && id != "delta"; }
juce::String BalmProcessor::fingerprint() const {
    juce::String f;
    for (auto *q : getParameters())
        if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q); r && belongsToPreset(r->getParameterID()))
            f << juce::roundToInt(r->getValue() * 5000) << " ";
    return f;
}
void BalmProcessor::named(const juce::String &name, const juce::String &note) {
    state.state.setProperty("preset", name, nullptr);
    state.state.setProperty("note", note, nullptr);
    state.state.setProperty("clean", fingerprint(), nullptr);
}
bool BalmProcessor::edited() const { return state.state.getProperty("clean").toString() != fingerprint(); }

void BalmProcessor::loadPreset(const Preset &preset) {
    checkpoint();
    for (auto *q : getParameters())
        if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q); r && belongsToPreset(r->getParameterID())) {
            float v = r->getDefaultValue();
            for (auto &[id, x] : preset.values)
                if (r->getParameterID() == id)
                    v = r->convertTo0to1(x);
            r->setValueNotifyingHost(v);
        }
    named(preset.name, preset.note);
}
juce::File BalmProcessor::presetDir() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Application Support/Balm/Presets");
}
bool BalmProcessor::savePreset(const juce::File &f) {
    f.getParentDirectory().createDirectory();
    juce::XmlElement x("BALMPRESET");
    for (auto *q : getParameters())
        if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q); r && belongsToPreset(r->getParameterID()))
            x.setAttribute(r->getParameterID(), r->convertFrom0to1(r->getValue()));
    if (!x.writeTo(f))
        return false;
    named(f.getFileNameWithoutExtension(), "Saved by you.");
    return true;
}
bool BalmProcessor::loadPreset(const juce::File &f) {
    const auto x = juce::parseXML(f);
    if (!x || !x->hasTagName("BALMPRESET"))
        return false;
    checkpoint();
    for (auto *q : getParameters())
        if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q); r && belongsToPreset(r->getParameterID()))
            r->setValueNotifyingHost(x->hasAttribute(r->getParameterID())
                                         ? r->convertTo0to1((float)x->getDoubleAttribute(r->getParameterID()))
                                         : r->getDefaultValue());
    named(f.getFileNameWithoutExtension(), "Saved by you.");
    return true;
}
BalmProcessor::Moment BalmProcessor::now() const {
    Moment m;
    for (auto *q : getParameters())
        m.values.push_back(q->getValue());
    m.name = presetName();
    m.note = presetNote();
    m.clean = state.state.getProperty("clean");
    return m;
}
void BalmProcessor::restore(const Moment &m) {
    for (int i = 0; i < getParameters().size(); ++i)
        if (auto *q = getParameters()[i]; !juce::exactlyEqual(q->getValue(), m.values[(size_t)i]))
            q->setValueNotifyingHost(m.values[(size_t)i]);
    state.state.setProperty("preset", m.name, nullptr);
    state.state.setProperty("note", m.note, nullptr);
    state.state.setProperty("clean", m.clean, nullptr);
}
void BalmProcessor::checkpoint() {
    undos.push_back(now());
    redos.clear();
    if (undos.size() > 100)
        undos.erase(undos.begin());
}
void BalmProcessor::travel(std::vector<Moment> &from, std::vector<Moment> &to) {
    const auto here = now();
    while (!from.empty() && from.back().values == here.values && from.back().name == here.name)
        from.pop_back(); // a click that changed nothing is not a step
    if (from.empty())
        return;
    to.push_back(here);
    restore(from.back());
    from.pop_back();
}
void BalmProcessor::getStateInformation(juce::MemoryBlock &mb) {
    if (auto x = state.copyState().createXml())
        copyXmlToBinary(*x, mb);
}
void BalmProcessor::setStateInformation(const void *d, int n) {
    if (const auto x = getXmlFromBinary(d, n); x && x->hasTagName(state.state.getType()))
        state.replaceState(juce::ValueTree::fromXml(*x));
}

juce::AudioProcessorEditor *BalmProcessor::createEditor() { return new BalmEditor(*this); }
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new BalmProcessor(); }
