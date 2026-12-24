#pragma once
#include "Dsp.h"
#include <Processor.h>

// Named by the sound they are for or what they do to it. Values are in each parameter's own units; anything not listed
// goes back to its default. Sustain is the stronger knob: 10 % is up to 4 dB, where 10 % of Attack is 1.6 dB.
inline const std::vector<rhp::Preset> &factoryPresets() {
    using E = flint::Emphasis;
    static const std::vector<rhp::Preset> all{
        {"", "Start", "Changes nothing until you turn Attack or Sustain.", {}},
        {"Drums", "Punchy drums", "Harder hits, slightly shorter tails.", {{"attack", 35}, {"sustain", -8}}},
        {"Drums", "Tight drums", "Pulls down what rings between hits.", {{"attack", 10}, {"sustain", -25}}},
        {"Drums",
         "Kick punch",
         "Follows only the lows, so hats don't set it off.",
         {{"attack", 45}, {"sustain", -10}, {"emphasis", E::Low}}},
        {"Drums",
         "Snare crack",
         "Follows only the mids, where a snare hits.",
         {{"attack", 50}, {"sustain", -6}, {"emphasis", E::Mid}}},
        {"Drums",
         "Crisp hats",
         "Follows only the highs. Short and clear.",
         {{"attack", 30}, {"sustain", -15}, {"emphasis", E::High}}},
        {"Shape", "Pluck", "Turns held notes into short ones.", {{"attack", 40}, {"sustain", -50}}},
        {"Shape", "Soft hits", "Rounds off sharp starts.", {{"attack", -50}}},
        {"Shape", "Push back", "Softer and shorter, so it sits behind the rest.", {{"attack", -60}, {"sustain", -12}}},
        {"Room", "More room", "Lifts the tails and the space around each hit.", {{"sustain", 18}}},
        {"Room", "Less room", "Dries up a roomy recording.", {{"sustain", -35}}},
        {"Effect",
         "Hard smack",
         "Big hits flattened at 0 dBFS by Clip.",
         {{"attack", 90}, {"sustain", 6}, {"clip", 1}}},
        {"Effect",
         "Parallel snap",
         "Only the hits, very sharp, blended under the original.",
         {{"attack", 100}, {"sustain", -60}, {"mix", 40}}},
    };
    return all;
}
