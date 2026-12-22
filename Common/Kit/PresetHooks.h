#pragma once
// The KitHooks for a plugin derived from rhp::PresetProcessor: include this in Tests/KitHooks.h after its processor.
namespace kit::hooks {
inline juce::StringArray presets() {
    juce::StringArray n;
    for (auto &p : factoryPresets())
        n.add(p.name);
    return n;
}
inline bool loadPreset(juce::AudioProcessor &proc, const juce::String &name) {
    auto *p = dynamic_cast<rhp::PresetProcessor *>(&proc);
    return p != nullptr && p->loadFactoryPreset(name);
}
} // namespace kit::hooks
