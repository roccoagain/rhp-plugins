#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::StringArray stepNames() {
    static const char *const sizes[]{"Unison", "2nd",  "3rd",  "4th",  "5th",  "6th",  "7th",      "Octave",
                                     "9th",    "10th", "11th", "12th", "13th", "14th", "2 octaves"};
    juce::StringArray n;
    for (int i = -maxSteps; i <= maxSteps; ++i)
        n.add(juce::String(sizes[std::abs(i)]) + (i < 0 ? " down" : i > 0 ? " up" : ""));
    return n;
}
juce::StringArray semitoneNames() {
    static const char *const sizes[]{"unison",  "minor 2nd", "major 2nd", "minor 3rd", "major 3rd", "4th",
                                     "tritone", "5th",       "minor 6th", "major 6th", "minor 7th", "major 7th"};
    juce::StringArray n;
    for (int i = -maxSemis; i <= maxSemis; ++i) {
        const int a = std::abs(i);
        n.add((i > 0 ? "+" : "") + juce::String(i) + "  " +
              (a == 24   ? "2 octaves"
               : a == 12 ? "octave"
                         : (a > 12 ? "octave + " : "") + juce::String(sizes[a % 12])));
    }
    return n;
}
juce::StringArray keyNames() { return {dsp::keyNames.data(), (int)dsp::keyNames.size()}; }
juce::StringArray scaleNames() {
    juce::StringArray n;
    for (auto &s : descant::scales)
        n.add(s.name);
    return n;
}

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
    auto percent = [](float v) { return String(roundToInt(v)) + " %"; };
    auto ms = [](float v) { return String(roundToInt(v)) + " ms"; };
    auto signedText = [](float v, int places, const char *unit) {
        if (std::abs(v) < 0.05f)
            v = 0;
        return (v > 0 ? "+" : "") + (places == 0 ? String(roundToInt(v)) : String(v, places)) + unit;
    };
    auto semis = [signedText](float v) { return signedText(v, 1, " st"); };
    auto level = [signedText](float v) { return v <= -59.9f ? String("Off") : signedText(v, 1, " dB"); };
    auto readLevel = [](const String &s) { return s.containsIgnoreCase("off") ? -60.f : s.getFloatValue(); };
    auto pan = [](float v) {
        const int n = roundToInt(std::abs(v));
        return n == 0 ? String("Centre") : (v < 0 ? "L " : "R ") + String(n);
    };
    auto readPan = [](const String &s) {
        const float v = std::abs(s.retainCharacters("0123456789.").getFloatValue());
        return s.containsIgnoreCase("L") || s.startsWith("-") ? -v : v;
    };
    auto hz = [](float v) { return v < 1000 ? String(roundToInt(v)) + " Hz" : String(v / 1000, 1) + " kHz"; };
    auto readHz = [](const String &s) {
        const float v = s.getFloatValue();
        return s.containsIgnoreCase("k") ? v * 1000 : v;
    };

    choice("mode", "Follow", {"In key", "Exact", "MIDI"}, 0);
    choice("key", "Key", keyNames(), 0);
    choice("scale", "Scale", scaleNames(), 0);
    add("human", "Human", {0, 100, 0.1f}, 30, percent);
    add("tune", "Tune", {0, 100, 0.1f}, 30, percent);
    add("glide", "Glide", skewed(0, 400, 0.1f, 60), 20, ms);
    add("formant", "Formant", {-12, 12, 0.1f}, 0, semis);
    add("chipmunk", "Chipmunk", {0, 100, 0.1f}, 0, percent);
    add("esses", "Esses", {0, 100, 0.1f}, 40, percent);
    add("lowcut", "Low Cut", skewed(20, 1000, 0.1f, 160), 110, hz, readHz);
    add("highcut", "High Cut", skewed(1000, 20000, 1, 6000), 20000, hz, readHz);
    add("lead", "Lead", skewed(-60, 6, 0.1f, -12), 0, level, readLevel);
    add("harmony", "Harmony", skewed(-60, 6, 0.1f, -12), 0, level, readLevel);
    add("width", "Width", {0, 100, 0.1f}, 100, percent);
    onOff("nodelay", "Lead Undelayed", false);
    onOff("bypass", "Bypass", false);

    static const int steps[]{2, 4, -2, -7, 7, -3, 5, 0}, semitones[]{4, 7, -5, -12, 12, -8, 9, 0};
    static const float pans[]{-35, 35, -60, 0, 60, 20, -20, 80};
    for (int i = 0; i < descant::maxVoices; ++i) {
        const auto n = "Voice " + String(i + 1) + " ";
        auto id = [i](const char *w) { return DescantProcessor::voiceId(i, w); };
        onOff(id("on"), n + "On", i == 0);
        choice(id("steps"), n + "Interval", stepNames(), steps[i] + maxSteps);
        choice(id("semis"), n + "Semitones", semitoneNames(), semitones[i] + maxSemis);
        add(id("db"), n + "Level", {-30, 6, 0.1f}, -6, level);
        add(id("pan"), n + "Pan", {-100, 100, 1}, pans[i], pan, readPan);
        add(id("formant"), n + "Formant", {-12, 12, 0.1f}, 0, semis);
        add(id("cents"), n + "Fine", {-50, 50, 1}, 0, [signedText](float v) { return signedText(v, 0, " ct"); });
        add(id("delay"), n + "Delay", skewed(0, 300, 1, 60), 0, ms);
    }
    return l;
}

DescantProcessor::DescantProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "DESCANT", layout()) {
    auto raw = [this](const juce::String &id) { return state.getRawParameterValue(id); };
    pMode = raw("mode");
    pKey = raw("key");
    pScale = raw("scale");
    pHuman = raw("human");
    pTune = raw("tune");
    pGlide = raw("glide");
    pFormant = raw("formant");
    pChipmunk = raw("chipmunk");
    pEsses = raw("esses");
    pLowCut = raw("lowcut");
    pHighCut = raw("highcut");
    pLead = raw("lead");
    pHarmony = raw("harmony");
    pWidth = raw("width");
    pNoDelay = raw("nodelay");
    pBypass = raw("bypass");
    for (int i = 0; i < descant::maxVoices; ++i)
        pVoices[(size_t)i] = {raw(voiceId(i, "on")),    raw(voiceId(i, "steps")), raw(voiceId(i, "semis")),
                              raw(voiceId(i, "db")),    raw(voiceId(i, "pan")),   raw(voiceId(i, "formant")),
                              raw(voiceId(i, "cents")), raw(voiceId(i, "delay"))};
    state.addParameterListener("nodelay", this);
    named(factoryPresets()[0].name, factoryPresets()[0].note);
}
DescantProcessor::~DescantProcessor() {
    state.removeParameterListener("nodelay", this);
    cancelPendingUpdate();
}

bool DescantProcessor::isBusesLayoutSupported(const BusesLayout &b) const {
    const auto out = b.getMainOutputChannelSet();
    return out == b.getMainInputChannelSet() &&
           (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}
void DescantProcessor::prepareToPlay(double rate, int) {
    engine.prepare(rate);
    handleAsyncUpdate();
}
void DescantProcessor::handleAsyncUpdate() {
    const double rate = getSampleRate() > 0 ? getSampleRate() : 48000;
    setLatencySamples(*pNoDelay > 0.5f ? 0 : descant::Engine::latencyFor(rate));
}
void DescantProcessor::parameterChanged(const juce::String &, float) {
    if (juce::MessageManager::existsAndIsCurrentThread())
        handleAsyncUpdate();
    else
        triggerAsyncUpdate();
}

void DescantProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi) {
    juce::ScopedNoDenormals noDenormals;
    auto gain = [](float db) { return juce::Decibels::decibelsToGain(db, -59.9f); };
    descant::Settings s;
    s.mode = juce::roundToInt(pMode->load());
    s.key = juce::roundToInt(pKey->load());
    s.scale = juce::roundToInt(pScale->load());
    s.human = *pHuman * 0.01f;
    s.tune = *pTune * 0.01f;
    s.glide = *pGlide * 0.001f;
    s.formant = *pFormant;
    s.chipmunk = *pChipmunk * 0.01f;
    s.esses = *pEsses * 0.01f;
    s.lowCut = *pLowCut;
    s.highCut = *pHighCut;
    s.lead = gain(*pLead);
    s.harmony = gain(*pHarmony);
    s.width = *pWidth * 0.01f;
    s.noDelay = *pNoDelay > 0.5f;
    s.bypass = *pBypass > 0.5f;
    for (size_t i = 0; i < s.voices.size(); ++i) {
        const auto &v = pVoices[i];
        s.voices[i] = {*v.on > 0.5f,
                       juce::roundToInt(v.steps->load()) - maxSteps,
                       juce::roundToInt(v.semis->load()) - maxSemis,
                       gain(*v.db),
                       *v.pan * 0.01f,
                       *v.formant,
                       *v.cents,
                       *v.delay * 0.001f};
    }
    const int chans = std::min({getMainBusNumOutputChannels(), buffer.getNumChannels(), 2}), n = buffer.getNumSamples();
    int done = 0;
    auto upTo = [&](int end) {
        if (chans > 0 && end > done) {
            float *ch[2]{};
            for (int c = 0; c < chans; ++c)
                ch[c] = buffer.getWritePointer(c, done);
            engine.process(ch, chans, end - done, s);
        }
        done = std::max(done, end);
    };
    for (const auto event : midi) {
        upTo(std::min(n, event.samplePosition));
        const auto m = event.getMessage();
        if (m.isNoteOn())
            engine.noteOn(m.getNoteNumber(), s);
        else if (m.isNoteOff())
            engine.noteOff(m.getNoteNumber());
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            engine.allNotesOff();
    }
    upTo(n);
    notesHeld = engine.notesHeld();
}

void DescantProcessor::startListening() {
    for (auto &h : engine.heard)
        h = 0;
    engine.toHear = secondsToHear;
    listening = true;
}
bool DescantProcessor::finishListening() {
    if (!listening || engine.toHear > 0)
        return false;
    listening = false;
    std::array<float, 12> sung{};
    for (size_t i = 0; i < 12; ++i)
        sung[i] = engine.heard[i];
    const auto [key, scale] = descant::findKey(sung);
    checkpoint();
    set("key", (float)key);
    set("scale", (float)scale);
    return true;
}

// Presets, undo and saving
void DescantProcessor::set(const juce::String &id, float v) {
    if (auto *q = state.getParameter(id)) {
        q->beginChangeGesture();
        q->setValueNotifyingHost(q->convertTo0to1(v));
        q->endChangeGesture();
    }
}
// Presets leave the song's key alone.
static bool belongsToPreset(const juce::String &id) {
    return id != "bypass" && id != "nodelay" && id != "key" && id != "scale";
}
juce::String DescantProcessor::fingerprint() const {
    juce::String f;
    for (auto *q : getParameters())
        if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q); r && belongsToPreset(r->getParameterID()))
            f << juce::roundToInt(r->getValue() * 5000) << " ";
    return f;
}
void DescantProcessor::named(const juce::String &name, const juce::String &note) {
    state.state.setProperty("preset", name, nullptr);
    state.state.setProperty("note", note, nullptr);
    state.state.setProperty("clean", fingerprint(), nullptr);
}
bool DescantProcessor::edited() const { return state.state.getProperty("clean").toString() != fingerprint(); }

void DescantProcessor::loadPreset(const Preset &preset) {
    checkpoint();
    for (auto *q : getParameters())
        if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q); r && belongsToPreset(r->getParameterID())) {
            float v = r->getDefaultValue();
            for (auto &[id, x] : preset.values)
                if (r->getParameterID() == juce::String(id))
                    v = r->convertTo0to1(x);
            r->setValueNotifyingHost(v);
        }
    named(preset.name, preset.note);
}
juce::File DescantProcessor::presetDir() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Application Support/Descant/Presets");
}
bool DescantProcessor::savePreset(const juce::File &f) {
    f.getParentDirectory().createDirectory();
    juce::XmlElement x("DESCANTPRESET");
    for (auto *q : getParameters())
        if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q); r && belongsToPreset(r->getParameterID()))
            x.setAttribute(r->getParameterID(), r->convertFrom0to1(r->getValue()));
    if (!x.writeTo(f))
        return false;
    named(f.getFileNameWithoutExtension(), "Saved by you.");
    return true;
}
bool DescantProcessor::loadPreset(const juce::File &f) {
    const auto x = juce::parseXML(f);
    if (!x || !x->hasTagName("DESCANTPRESET"))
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
DescantProcessor::Moment DescantProcessor::now() const {
    Moment m;
    for (auto *q : getParameters())
        m.values.push_back(q->getValue());
    m.name = presetName();
    m.note = presetNote();
    m.clean = state.state.getProperty("clean");
    return m;
}
void DescantProcessor::restore(const Moment &m) {
    for (int i = 0; i < getParameters().size(); ++i)
        if (auto *q = getParameters()[i]; !juce::exactlyEqual(q->getValue(), m.values[(size_t)i]))
            q->setValueNotifyingHost(m.values[(size_t)i]);
    state.state.setProperty("preset", m.name, nullptr);
    state.state.setProperty("note", m.note, nullptr);
    state.state.setProperty("clean", m.clean, nullptr);
}
void DescantProcessor::checkpoint() {
    undos.push_back(now());
    redos.clear();
    if (undos.size() > 100)
        undos.erase(undos.begin());
}
void DescantProcessor::travel(std::vector<Moment> &from, std::vector<Moment> &to) {
    const auto here = now();
    while (!from.empty() && from.back().values == here.values && from.back().name == here.name)
        from.pop_back(); // a click that changed nothing is not a step
    if (from.empty())
        return;
    to.push_back(here);
    restore(from.back());
    from.pop_back();
}
void DescantProcessor::getStateInformation(juce::MemoryBlock &mb) {
    if (auto x = state.copyState().createXml())
        copyXmlToBinary(*x, mb);
}
void DescantProcessor::setStateInformation(const void *d, int n) {
    if (const auto x = getXmlFromBinary(d, n); x && x->hasTagName(state.state.getType()))
        state.replaceState(juce::ValueTree::fromXml(*x));
}

juce::AudioProcessorEditor *DescantProcessor::createEditor() { return new DescantEditor(*this); }
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new DescantProcessor(); }
