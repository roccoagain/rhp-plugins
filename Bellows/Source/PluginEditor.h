#pragma once
#include "PluginProcessor.h"
struct BellowsEditor : juce::GenericAudioProcessorEditor {
    explicit BellowsEditor(BellowsProcessor &p) : GenericAudioProcessorEditor(p) {}
};
