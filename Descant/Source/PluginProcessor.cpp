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

static rhp::Params params() {
    using namespace juce;
    using namespace rhp::text;
    rhp::Params l;
    auto wholeMs = [](float v) { return String(roundToInt(v)) + " ms"; };
    auto semis = [](float v) { return withSign(v, 1, " st"); };
    auto level = [](float v) { return v <= -59.9f ? String("Off") : withSign(v, 1, " dB"); };
    auto readLevel = [](const String &s) { return s.containsIgnoreCase("off") ? -60.f : s.getFloatValue(); };
    auto pan = [](float v) {
        const int n = roundToInt(std::abs(v));
        return n == 0 ? String("Centre") : (v < 0 ? "L " : "R ") + String(n);
    };
    auto readPan = [](const String &s) {
        const float v = std::abs(s.retainCharacters("0123456789.").getFloatValue());
        return s.containsIgnoreCase("L") || s.startsWith("-") ? -v : v;
    };
    auto kHz = [](float v) { return hz(v, 1); };

    l.choice("mode", "Follow", {"In key", "Exact", "MIDI"}, 0);
    l.choice("key", "Key", keyNames(), 0);
    l.choice("scale", "Scale", scaleNames(), 0);
    l.add("human", "Human", {0, 100, 0.1f}, 30, percent);
    l.add("tune", "Tune", {0, 100, 0.1f}, 30, percent);
    l.add("glide", "Glide", rhp::Params::skewed(0, 400, 0.1f, 60), 20, wholeMs);
    l.add("formant", "Formant", {-12, 12, 0.1f}, 0, semis);
    l.add("chipmunk", "Chipmunk", {0, 100, 0.1f}, 0, percent);
    l.add("esses", "Esses", {0, 100, 0.1f}, 40, percent);
    l.add("lowcut", "Low Cut", rhp::Params::skewed(20, 1000, 0.1f, 160), 110, kHz, readHz);
    l.add("highcut", "High Cut", rhp::Params::skewed(1000, 20000, 1, 6000), 20000, kHz, readHz);
    l.add("lead", "Lead", rhp::Params::skewed(-60, 6, 0.1f, -12), 0, level, readLevel);
    l.add("harmony", "Harmony", rhp::Params::skewed(-60, 6, 0.1f, -12), 0, level, readLevel);
    l.add("width", "Width", {0, 100, 0.1f}, 100, percent);
    l.onOff("nodelay", "Lead Undelayed", false);
    l.onOff("bypass", "Bypass", false);

    static const int steps[]{2, 4, -2, -7, 7, -3, 5, 0}, semitones[]{4, 7, -5, -12, 12, -8, 9, 0};
    static const float pans[]{-35, 35, -60, 0, 60, 20, -20, 80};
    for (int i = 0; i < descant::maxVoices; ++i) {
        const auto n = "Voice " + String(i + 1) + " ";
        auto id = [i](const char *w) { return DescantProcessor::voiceId(i, w); };
        l.onOff(id("on"), n + "On", i == 0);
        l.choice(id("steps"), n + "Interval", stepNames(), steps[i] + maxSteps);
        l.choice(id("semis"), n + "Semitones", semitoneNames(), semitones[i] + maxSemis);
        l.add(id("db"), n + "Level", {-30, 6, 0.1f}, -6, level);
        l.add(id("pan"), n + "Pan", {-100, 100, 1}, pans[i], pan, readPan);
        l.add(id("formant"), n + "Formant", {-12, 12, 0.1f}, 0, semis);
        l.add(id("cents"), n + "Fine", {-50, 50, 1}, 0, [](float v) { return withSign(v, 0, " ct"); });
        l.add(id("delay"), n + "Delay", rhp::Params::skewed(0, 300, 1, 60), 0, wholeMs);
    }
    return l;
}

DescantProcessor::DescantProcessor()
    // Presets leave the song's key alone.
    : PresetProcessor("Descant", "DESCANT", params(), factoryPresets(), {"bypass", "nodelay", "key", "scale"}) {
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
}
DescantProcessor::~DescantProcessor() {
    state.removeParameterListener("nodelay", this);
    cancelPendingUpdate();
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
    const auto both = step();
    set("key", (float)key);
    set("scale", (float)scale);
    return true;
}

juce::AudioProcessorEditor *DescantProcessor::createEditor() { return new DescantEditor(*this); }
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new DescantProcessor(); }
