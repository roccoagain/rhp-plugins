#pragma once
#include "../PluginProcessor.h"
#include <Widgets.h>

// One control on the details screen. The shared part picks a knob, menu or switch; this gives it Max Q's number format.
struct Control : ui::Control {
    Control(MaxQProcessor &, int index, const juce::String &label, const juce::String &helpText = {});
};
