#include "PluginProcessor.h"
#include "PluginEditor.h"

static rhp::Params params() {
    using namespace juce;
    using namespace rhp::text;
    rhp::Params l;
    auto db = [](float v) { return withSign(v, 1, " dB"); };
    auto tilt = [](float v) { return withSign(v, 0, " %"); };
    auto kHz = [](float v) { return hz(v, 2); };

    l.add("depth", "Depth", {0, 100, 0.1f}, 50, percent);
    l.add("detail", "Detail", {0, 100, 0.1f}, 50, percent);
    l.choice("mode", "Mode", {"Soft", "Hard"}, 0);
    l.add("maxcut", "Max Cut", rhp::Params::skewed(1, 36, 0.1f, 12), 18, [](float v) { return String(v, 1) + " dB"; });
    l.add("attack", "Attack", rhp::Params::skewed(0.1f, 200, 0.1f, 10), 5, ms);
    l.add("release", "Release", rhp::Params::skewed(5, 1000, 0.1f, 80), 60, ms);
    l.add("detailtilt", "Detail Tilt", {-100, 100, 1}, 0, tilt);
    l.add("speedtilt", "Speed Tilt", {-100, 100, 1}, 0, tilt);
    l.add("link", "Stereo Link", {0, 100, 1}, 100, percent);
    l.onOff("ms", "Mid/Side", false);
    l.onOff("external", "Sidechain", false);
    l.add("mix", "Mix", {0, 100, 0.1f}, 100, percent);
    l.add("trim", "Wet Trim", {-12, 12, 0.1f}, 0, db);
    l.onOff("delta", "Hear Cuts", false);
    l.onOff("live", "No Latency", false);
    l.onOff("bypass", "Bypass", false);

    const damper::Band start[]{{true, damper::LowCut, 80, 0, 1, 0},
                               {true, damper::Bell, 3000, 0, 1, 0},
                               {true, damper::HighCut, 18000, 0, 1, 0}};
    for (int i = 0; i < damper::maxBands; ++i) {
        const auto b = i < 3 ? start[i] : damper::Band{};
        const auto n = "Band " + String(i + 1) + " ";
        auto id = [i](const char *w) { return DamperProcessor::bandId(i, w); };
        l.onOff(id("on"), n + "On", b.on);
        l.choice(id("type"), n + "Type",
                 {"Bell", "Low cut", "High cut", "Low shelf", "High shelf", "Only here", "Tilt"}, b.type);
        l.add(id("hz"), n + "Frequency", rhp::Params::skewed(20, 20000, 0.1f, 640), b.hz, kHz, readHz);
        l.add(id("db"), n + "Sensitivity", {-24, 24, 0.1f}, b.db, db);
        l.add(
            id("q"), n + "Width", rhp::Params::skewed(0.2f, 8, 0.01f, 1), b.q,
            [](float v) { return "Q " + String(v, 2); },
            [](const String &s) { return s.retainCharacters("0123456789.").getFloatValue(); });
        l.add(id("focus"), n + "Focus", {-100, 100, 1}, 0, tilt);
    }
    return l;
}

// BALM names the state in saved projects, from when the plugin was called that, so it stays.
DamperProcessor::DamperProcessor()
    : PresetProcessor("Damper", "BALM", params(), factoryPresets(), {"bypass", "delta"}, true) {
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
    for (int i = 0; i < damper::maxBands; ++i)
        pBands[(size_t)i] = {raw(bandId(i, "on")), raw(bandId(i, "type")), raw(bandId(i, "hz")),
                             raw(bandId(i, "db")), raw(bandId(i, "q")),    raw(bandId(i, "focus"))};
    state.addParameterListener("live", this);
    notUndone = {"bypass", "delta"};
    borrowed = {"external", "live"};
}
DamperProcessor::~DamperProcessor() {
    state.removeParameterListener("live", this);
    cancelPendingUpdate();
}

void DamperProcessor::prepareToPlay(double rate, int) {
    engine.prepare(rate);
    handleAsyncUpdate();
}
void DamperProcessor::handleAsyncUpdate() {
    setLatencySamples(damper::Engine::latencyFor(getSampleRate() > 0 ? getSampleRate() : 48000, *pLive > 0.5f));
}
void DamperProcessor::parameterChanged(const juce::String &, float) {
    if (juce::MessageManager::existsAndIsCurrentThread())
        handleAsyncUpdate();
    else
        triggerAsyncUpdate();
}

damper::Bands DamperProcessor::bands() const {
    damper::Bands all;
    for (size_t i = 0; i < all.size(); ++i) {
        const auto &b = pBands[i];
        all[i] = {*b.on > 0.5f, juce::roundToInt(b.type->load()), *b.hz, *b.db, *b.q, *b.focus * 0.01f};
    }
    return all;
}
void DamperProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &) {
    juce::ScopedNoDenormals noDenormals;
    damper::Settings s;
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
    if (const int n = buffer.getNumSamples(); connected && n > 0) {
        auto heard = [n](const float *x) {
            const auto r = juce::FloatVectorOperations::findMinAndMax(x, n);
            return std::max(-r.getStart(), r.getEnd()) > 1e-5f;
        };
        const bool waiting = chans > 0 && heard(buffer.getReadPointer(0)) && !heard(sc[0]) && !heard(sc[1]);
        sidechainQuietFor = waiting ? sidechainQuietFor + (float)(n / getSampleRate()) : 0.f;
    }
    if (chans > 0)
        engine.process(buffer.getArrayOfWritePointers(), connected ? sc : nullptr, chans, buffer.getNumSamples(), s);
}

juce::AudioProcessorEditor *DamperProcessor::createEditor() { return new DamperEditor(*this); }
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new DamperProcessor(); }
