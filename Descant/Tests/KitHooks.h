#pragma once
// Lets Common/Kit/Render.cpp list and load Descant's built-in presets.
#include "PluginProcessor.h"

namespace kit::hooks {
inline juce::StringArray presets() {
    juce::StringArray n;
    for (auto &p : factoryPresets())
        n.add(p.name);
    return n;
}
inline bool loadPreset(juce::AudioProcessor &proc, const juce::String &name) {
    auto *b = dynamic_cast<DescantProcessor *>(&proc);
    if (b == nullptr)
        return false;
    for (auto &p : factoryPresets())
        if (name == p.name) {
            b->loadPreset(p);
            return true;
        }
    return false;
}
} // namespace kit::hooks
