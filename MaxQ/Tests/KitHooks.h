#pragma once
// Lets Common/Kit/Render.cpp list and load Max Q's factory presets.
#include "PluginProcessor.h"

namespace kit::hooks {
inline juce::StringArray presets() { return MaxQProcessor::factoryNames(); }
inline bool loadPreset(juce::AudioProcessor &proc, const juce::String &name) {
    auto *mq = dynamic_cast<MaxQProcessor *>(&proc);
    const int i = MaxQProcessor::factoryNames().indexOf(name);
    if (mq == nullptr || i < 0)
        return false;
    mq->loadFactory(i);
    return true;
}
} // namespace kit::hooks
