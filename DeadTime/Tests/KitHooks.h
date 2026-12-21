#pragma once
// Lets Common/Kit/Render.cpp list and load Dead Time's built-in presets.
#include "PluginProcessor.h"

namespace kit::hooks {
inline juce::StringArray presets() {
    juce::StringArray n;
    for (auto &p : ::presets::all())
        n.add(p.pattern.name);
    return n;
}
inline bool loadPreset(juce::AudioProcessor &proc, const juce::String &name) {
    auto *dt = dynamic_cast<DeadTimeProcessor *>(&proc);
    if (dt == nullptr)
        return false;
    for (auto &p : ::presets::all())
        if (p.pattern.name == name) {
            dt->setPattern(p.pattern);
            return true;
        }
    return false;
}
} // namespace kit::hooks
