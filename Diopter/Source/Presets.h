#pragma once
#include <Processor.h>

// Values are in each parameter's own units; anything not listed goes back to its default.
inline const std::vector<rhp::Preset> &factoryPresets() {
    static const std::vector<rhp::Preset> all{
        {"", "Start", "In focus. Turn Focus down to blur, and back up for the drop.", {}},
        {"Song", "Blurred", "Everything out of focus. Automate Focus to 100 % on the drop.", {{"focus", 0}}},
        {"Song", "Tight lows", "Blurred, but the kick and bass stay in time.", {{"focus", 0}, {"keeplows", 150}}},
        {"Song", "Soft focus", "A light blur that keeps the groove.", {{"focus", 85}, {"keeplows", 150}}},
        {"Song", "Halo", "The sharp sound with its blur around it.", {{"focus", 0}, {"mix", 40}}},
        {"Song", "Slow pull", "Takes two seconds to follow wherever Focus is set.", {{"focus", 0}, {"glide", 2000}}},
        {"Track", "Halfway back", "For one track. Focus on the master at 50 % makes it sharp.", {{"depth", 50}}},
        {"Track", "Far back", "For one track. Focus on the master at 0 % makes it sharp.", {{"depth", 100}}},
    };
    return all;
}
