#pragma once
#include "../Params.h"

// What the details screen shows under the display for one module: its controls, how many band buttons it has, and one
// line of help.
struct ModulePage {
    std::vector<std::pair<int, juce::String>> controls; // parameter index and label
    int bands = 0;
    juce::String hint;
};
ModulePage modulePage(int module, int band);
