#pragma once
#include <vector>

// Named by the problem they fix or the technique. Values are in each parameter's own units; anything not listed goes back to its default.
struct Preset { const char *group, *name, *note; std::vector<std::pair<const char*, float>> values; };
inline const std::vector<Preset>& factoryPresets()
{
    using B = balm::BandType;
    static const std::vector<Preset> all {
        { "", "Start", "A gentle all-round setting. Turn Depth until the harshness goes.", {} },
        { "Fix", "Harsh highs", "Focuses on 2 to 6 kHz, where voices and synths bite.", { { "depth", 55 }, { "detail", 60 }, { "b1hz", 700 }, { "b2hz", 3500 }, { "b2db", 6 }, { "b2q", 0.7f } } },
        { "Fix", "Sibilance", "Only works around 5 to 10 kHz, fast, so S sounds soften.", { { "depth", 80 }, { "detail", 30 }, { "attack", 1 }, { "release", 35 }, { "b1on", 0 }, { "b2type", B::OnlyHere }, { "b2hz", 7000 }, { "b2q", 1 }, { "b3on", 0 } } },
        { "Fix", "Mud", "Only works around 150 to 600 Hz, slowly.", { { "depth", 60 }, { "detail", 40 }, { "attack", 15 }, { "release", 150 }, { "b1on", 0 }, { "b2type", B::OnlyHere }, { "b2hz", 300 }, { "b2q", 0.8f }, { "b3on", 0 } } },
        { "Fix", "Boom", "Evens out ringing low notes, 50 to 250 Hz.", { { "depth", 60 }, { "detail", 50 }, { "attack", 20 }, { "release", 200 }, { "maxcut", 9 }, { "b1hz", 40 }, { "b2on", 0 }, { "b3hz", 220 } } },
        { "Fix", "Whistles and rings", "Narrow and deep. For single tones that poke out, such as snare ring.", { { "depth", 70 }, { "detail", 95 }, { "maxcut", 24 }, { "attack", 8 }, { "release", 100 }, { "b1hz", 200 } } },
        { "Fix", "Fizzy cymbals", "Smooths everything above 5 kHz.", { { "depth", 65 }, { "detail", 45 }, { "attack", 2 }, { "release", 50 }, { "b1hz", 4500 }, { "b2on", 0 } } },
        { "Polish", "Whole mix", "Barely there. Never cuts more than 3 dB.", { { "depth", 35 }, { "detail", 50 }, { "maxcut", 3 }, { "attack", 15 }, { "release", 120 }, { "b1hz", 120 } } },
        { "Polish", "Smooth voice", "Soft on the lows, firmer on the bite.", { { "depth", 45 }, { "detail", 55 }, { "maxcut", 9 }, { "attack", 6 }, { "release", 80 }, { "b1hz", 160 }, { "b2hz", 3200 }, { "b2db", 4 } } },
        { "Polish", "Sides only", "Leaves the middle alone and smooths the sides.", { { "ms", 1 }, { "link", 0 }, { "depth", 60 }, { "b1focus", 0 }, { "b1hz", 300 }, { "b2type", B::LowShelf }, { "b2hz", 20000 }, { "b2db", -24 }, { "b2q", 2 }, { "b2focus", -100 } } },
        { "Technique", "Sidechain unmask", "Send the lead to the sidechain: this track steps aside where the lead is loud.", { { "external", 1 }, { "mode", 1 }, { "depth", 50 }, { "detail", 25 }, { "maxcut", 8 }, { "attack", 5 }, { "release", 120 }, { "b2on", 0 } } },
        { "Technique", "Hard squash", "Obvious, level-driven flattening. An effect, not a fix.", { { "mode", 1 }, { "depth", 100 }, { "detail", 80 }, { "maxcut", 36 }, { "attack", 1 }, { "release", 30 }, { "b1on", 0 }, { "b2on", 0 }, { "b3on", 0 } } },
        { "Technique", "Track with it", "No latency, for monitoring while you record.", { { "live", 1 }, { "depth", 45 }, { "detail", 50 }, { "maxcut", 10 }, { "attack", 3 }, { "b1hz", 150 } } },
    };
    return all;
}
