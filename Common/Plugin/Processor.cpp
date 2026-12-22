#include "Processor.h"

namespace rhp {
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

PresetProcessor::PresetProcessor(const juce::String &name, const juce::String &tag, Params params,
                                 const std::vector<Preset> &list, juce::StringArray keep, bool sidechain)
    : WithUndo(name, tag, std::move(params), sidechain), presets(list), kept(std::move(keep)),
      presetTag(tag + "PRESET") {
    named(presets[0].name, presets[0].note);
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
    return {t.getProperty("preset", presets[0].name), t.getProperty("note", presets[0].note), t.getProperty("clean")};
}
void PresetProcessor::setDocument(const PresetLabel &d) {
    state.state.setProperty("preset", d.name, nullptr);
    state.state.setProperty("note", d.note, nullptr);
    state.state.setProperty("clean", d.clean, nullptr);
}
void PresetProcessor::loadPreset(const Preset &preset) {
    checkpoint();
    forEachInPreset([&](auto &r) {
        float v = r.getDefaultValue();
        for (auto &[id, x] : preset.values)
            if (r.getParameterID() == id)
                v = r.convertTo0to1(x);
        r.setValueNotifyingHost(v);
    });
    named(preset.name, preset.note);
}
bool PresetProcessor::loadFactoryPreset(const juce::String &name) {
    for (auto &p : presets)
        if (p.name == name) {
            loadPreset(p);
            return true;
        }
    return false;
}
void PresetProcessor::stepPreset(int by) {
    const int n = (int)presets.size();
    int at = by > 0 ? -1 : 0;
    for (int i = 0; i < n; ++i)
        if (presetName() == presets[(size_t)i].name)
            at = i;
    loadPreset(presets[(size_t)((at + by + n) % n)]);
}
juce::File PresetProcessor::presetDir() const {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Application Support/" + getName() + "/Presets");
}
bool PresetProcessor::savePreset(const juce::File &f) {
    f.getParentDirectory().createDirectory();
    juce::XmlElement x(presetTag);
    forEachInPreset([&](auto &r) { x.setAttribute(r.getParameterID(), r.convertFrom0to1(r.getValue())); });
    if (!x.writeTo(f))
        return false;
    named(f.getFileNameWithoutExtension(), "Saved by you.");
    return true;
}
bool PresetProcessor::loadPreset(const juce::File &f) {
    const auto x = juce::parseXML(f);
    if (!x || !x->hasTagName(presetTag))
        return false;
    checkpoint();
    forEachInPreset([&](auto &r) {
        const auto id = r.getParameterID();
        r.setValueNotifyingHost(x->hasAttribute(id) ? r.convertTo0to1((float)x->getDoubleAttribute(id))
                                                    : r.getDefaultValue());
    });
    named(f.getFileNameWithoutExtension(), "Saved by you.");
    return true;
}
} // namespace rhp
