#pragma once
#include "Params.h"

// The built-in presets, by their place in the menu.
namespace presets {
juce::StringArray names();
juce::String note(int); // what it does, in a few words
P::Values values(int);
} // namespace presets
