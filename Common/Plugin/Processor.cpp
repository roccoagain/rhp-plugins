#include "Processor.h"

namespace rhp {
juce::File presetFolder(const juce::String &plugin) {
#if JUCE_MAC
    const juce::String inside = "Application Support/";
#else
    const juce::String inside = "Right Half-Plane/";
#endif
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile(inside + plugin + "/Presets");
}

juce::AudioProcessor::BusesProperties Basic::buses(bool sidechain) {
    const auto stereo = juce::AudioChannelSet::stereo();
    auto b = BusesProperties().withInput("Input", stereo, true).withOutput("Output", stereo, true);
    return sidechain ? b.withInput("Sidechain", stereo, false) : b;
}
bool Basic::isBusesLayoutSupported(const BusesLayout &b) const {
    const auto out = b.getMainOutputChannelSet(), mono = juce::AudioChannelSet::mono(),
               stereo = juce::AudioChannelSet::stereo();
    if (out != b.getMainInputChannelSet() || (out != mono && out != stereo))
        return false;
    if (b.inputBuses.size() < 2)
        return true;
    const auto side = b.getChannelSet(true, 1);
    return side.isDisabled() || side == mono || side == stereo;
}

Processor::Processor(const juce::String &name, const juce::String &tag, Params params, bool sidechain)
    : Basic(name, sidechain), state(*this, nullptr, tag, std::move(params.list)) {}
void Processor::set(const juce::String &id, float v) {
    if (auto *q = state.getParameter(id)) {
        q->beginChangeGesture();
        q->setValueNotifyingHost(q->convertTo0to1(v));
        q->endChangeGesture();
    }
}
void Processor::getStateInformation(juce::MemoryBlock &to) {
    auto t = state.copyState();
    t.setProperty("version", stateVersion, nullptr);
    saveMore(t);
    if (const auto x = t.createXml())
        copyXmlToBinary(*x, to);
}
void Processor::setStateInformation(const void *data, int size) {
    const auto x = getXmlFromBinary(data, size);
    if (!x || !x->hasTagName(state.state.getType()))
        return;
    auto t = juce::ValueTree::fromXml(*x);
    loadMore(t, t.getProperty("version", 0));
    t.removeProperty("version", nullptr);
    state.replaceState(t);
}

static bool same(float a, float b) { return std::abs(a - b) < 1e-4f; }
float Loans::own(const juce::RangedAudioParameter &r) const {
    const auto it = loans.find(r.getParameterID());
    return it != loans.end() && same(it->second.lent, r.getValue()) ? it->second.own : r.getValue();
}
void Loans::apply(juce::RangedAudioParameter &r, std::optional<float> wanted) {
    const float mine = own(r), v = wanted.value_or(mine);
    // Setting a parameter can interrupt its automation, so not without a reason.
    if (!same(r.getValue(), v))
        r.setValueNotifyingHost(v);
    if (wanted)
        loans[r.getParameterID()] = {mine, r.getValue()};
    else
        loans.erase(r.getParameterID());
}
void Loans::keep(const juce::RangedAudioParameter &r) { loans[r.getParameterID()] = {own(r), r.getValue()}; }
bool Loans::untouched(const juce::RangedAudioParameter &r) const {
    const auto it = loans.find(r.getParameterID());
    return it == loans.end() || same(it->second.lent, r.getValue());
}
juce::String Loans::text() const {
    juce::StringArray s;
    for (auto &[id, l] : loans)
        s.add(id + " " + juce::String(l.own, 6) + " " + juce::String(l.lent, 6));
    return s.joinIntoString(";");
}
Loans Loans::read(const juce::String &s) {
    Loans l;
    for (auto &t : juce::StringArray::fromTokens(s, ";", ""))
        if (const auto v = juce::StringArray::fromTokens(t, " ", ""); v.size() == 3)
            l.loans[v[0]] = {juce::jlimit(0.f, 1.f, v[1].getFloatValue()),
                             juce::jlimit(0.f, 1.f, v[2].getFloatValue())};
    return l;
}

PresetProcessor::PresetProcessor(const juce::String &name, const juce::String &tag, Params params,
                                 const std::vector<Preset> &list, juce::StringArray keep, bool sidechain)
    : WithUndo(name, tag, std::move(params), sidechain), presets(list), kept(std::move(keep)),
      presetTag(tag + "PRESET") {
    named(presets[0].name, presets[0].note, {});
}
template <class F> void PresetProcessor::forEachInPreset(F f) const {
    for (auto *q : getParameters())
        if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q); r && !kept.contains(r->getParameterID()))
            f(*r);
}
juce::String PresetProcessor::fingerprint() const {
    juce::String f;
    forEachInPreset([&](auto &r) { f << juce::roundToInt(r.getValue() * 5000) << " "; });
    return f;
}
PresetLabel PresetProcessor::document() const {
    const auto &t = state.state;
    return {t.getProperty("preset", presets[0].name), t.getProperty("note", presets[0].note), t.getProperty("clean"),
            Loans::read(t["yours"].toString())};
}
void PresetProcessor::setDocument(const PresetLabel &d) {
    state.state.setProperty("preset", d.name, nullptr);
    state.state.setProperty("note", d.note, nullptr);
    state.state.setProperty("clean", d.clean, nullptr);
    state.state.setProperty("yours", d.loans.text(), nullptr);
}
template <class F> void PresetProcessor::load(const juce::String &name, const juce::String &note, F valueOf) {
    checkpoint();
    auto loans = document().loans;
    forEachInPreset([&](auto &r) {
        const std::optional<float> v = valueOf(r);
        if (borrowed.contains(r.getParameterID()))
            loans.apply(r, v && *v > 0.5f ? v : std::nullopt);
        else
            r.setValueNotifyingHost(v.value_or(r.getDefaultValue()));
    });
    named(name, note, loans);
}
void PresetProcessor::loadPreset(const Preset &preset) {
    load(preset.name, preset.note, [&](auto &r) {
        std::optional<float> v;
        for (auto &[id, x] : preset.values)
            if (r.getParameterID() == id)
                v = r.convertTo0to1(x);
        return v;
    });
}
bool PresetProcessor::loadFactoryPreset(const juce::String &name) {
    for (auto &p : presets)
        if (p.name == name) {
            loadPreset(p);
            return true;
        }
    return false;
}
int PresetProcessor::factoryIndex() const {
    const auto now = document();
    for (int i = 0; i < (int)presets.size() && now.note != savedByUser; ++i)
        if (now.name == presets[(size_t)i].name)
            return i;
    return -1;
}
juce::File PresetProcessor::presetDir() const { return presetFolder(getName()); }
bool PresetProcessor::savePreset(const juce::File &f) {
    f.getParentDirectory().createDirectory();
    juce::XmlElement x(presetTag);
    forEachInPreset([&](auto &r) { x.setAttribute(r.getParameterID(), r.convertFrom0to1(r.getValue())); });
    if (!x.writeTo(f))
        return false;
    named(f.getFileNameWithoutExtension(), savedByUser, document().loans);
    return true;
}
bool PresetProcessor::loadPreset(const juce::File &f) {
    const auto x = juce::parseXML(f);
    if (!x || !x->hasTagName(presetTag))
        return false;
    load(f.getFileNameWithoutExtension(), savedByUser, [&](auto &r) {
        const auto id = r.getParameterID();
        return x->hasAttribute(id) ? std::optional(r.convertTo0to1((float)x->getDoubleAttribute(id))) : std::nullopt;
    });
    return true;
}
} // namespace rhp
