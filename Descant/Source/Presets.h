#pragma once
#include <string>
#include <vector>

constexpr int maxSteps = 14, maxSemis = 24; // furthest a voice can go: two octaves

// Named by the technique. Values are in each parameter's own units; anything not listed goes back to its default,
// except the key and scale, which presets never touch.
struct Preset {
    const char *group, *name, *note;
    std::vector<std::pair<std::string, float>> values;
};
namespace preset {
struct V { // one voice
    int interval;
    float db, pan, formant = 0, cents = 0, delay = 0;
};
using Values = std::vector<std::pair<std::string, float>>;
inline Values voices(const std::vector<V> &list, bool exact, Values rest) {
    rest.push_back({"mode", exact ? 1.f : 0.f});
    for (size_t i = 0; i < 8; ++i) {
        const auto id = "v" + std::to_string(i + 1);
        rest.push_back({id + "on", i < list.size() ? 1.f : 0.f});
        if (i >= list.size())
            continue;
        const auto &v = list[i];
        rest.push_back({id + (exact ? "semis" : "steps"), (float)(v.interval + (exact ? maxSemis : maxSteps))});
        rest.push_back({id + "db", v.db});
        rest.push_back({id + "pan", v.pan});
        rest.push_back({id + "formant", v.formant});
        rest.push_back({id + "cents", v.cents});
        rest.push_back({id + "delay", v.delay});
    }
    return rest;
}
inline Values inKey(const std::vector<V> &list, Values rest = {}) { return voices(list, false, std::move(rest)); }
inline Values exact(const std::vector<V> &list, Values rest = {}) { return voices(list, true, std::move(rest)); }
inline Values midi(const std::vector<V> &list, Values rest = {}) {
    auto all = inKey(list, std::move(rest));
    for (auto &[id, v] : all)
        if (id == "mode")
            v = 2;
    return all;
}
} // namespace preset

// In key, intervals are scale steps: 2 = 3rd, 4 = 5th, 7 = octave. Exact ones are semitones.
inline const std::vector<Preset> &factoryPresets() {
    using namespace preset;
    static const std::vector<Preset> all{
        {"Harmony", "Third up", "One voice a third above. Set the key first.", inKey({{2, -6, 0}})},
        {"Harmony", "Third up, fourth down", "One above, one below: the usual pop chorus.",
         inKey({{2, -7, -45, 0.5f}, {-3, -8, 45, -0.5f}})},
        {"Harmony", "Triad stack", "Third, fifth and a low octave under the lead.",
         inKey({{2, -8, -50, 0.4f}, {4, -10, 50, 0.8f}, {-7, -10, 0, -0.8f}})},
        {"Harmony", "Sixth below", "A warm lower part, tucked behind the lead.",
         inKey({{-5, -7, 0, -0.7f}}, {{"highcut", 9000}})},
        {"Harmony", "Choir", "Eight loose voices, spread wide.",
         inKey({{2, -12, -70, 0.8f, 4, 12},
                {4, -13, 70, 1.2f, -5, 18},
                {-3, -12, -35, -0.8f, -4, 9},
                {-7, -12, 20, -1.5f, 3, 14},
                {7, -17, -20, 1.6f, 6, 22},
                {2, -14, 90, -0.6f, -9, 27},
                {4, -15, -90, -0.4f, 9, 31},
                {0, -12, 40, 0.6f, -7, 20}},
               {{"human", 75}, {"esses", 12}, {"tune", 45}, {"highcut", 11000}, {"lowcut", 150}})},
        {"Double", "Wide double", "Two copies of the lead, left and right. No key needed.",
         exact({{0, -7, -90, 0.4f, -7, 9}, {0, -7, 90, -0.4f, 7, 17}}, {{"human", 60}, {"tune", 0}, {"esses", 25}})},
        {"Double", "Four-track double", "Thick chorus vocals: four loose copies.",
         exact({{0, -9, -100, 0.5f, -8, 8},
                {0, -9, 100, -0.5f, 8, 15},
                {0, -11, -50, -0.9f, 5, 24},
                {0, -11, 50, 0.9f, -5, 31}},
               {{"human", 80}, {"tune", 0}, {"esses", 15}})},
        {"Double", "Octave down", "Weight under the lead. No key needed.",
         exact({{-12, -8, 0, -1}}, {{"highcut", 7000}, {"lowcut", 60}, {"human", 15}})},
        {"Double", "Octave up air", "A thin, bright octave on top.",
         exact({{12, -13, -30, 1, -4, 6}, {12, -13, 30, 0.4f, 4, 13}}, {{"lowcut", 500}, {"human", 40}})},
        {"Effect", "Hyperpop stack", "Hard-tuned, tiny voices above the lead.",
         inKey({{2, -8, -60, 2}, {4, -9, 60, 2}, {7, -9, 0, 3}},
               {{"tune", 100}, {"glide", 0}, {"human", 0}, {"chipmunk", 35}, {"lowcut", 200}})},
        {"Effect", "Monster", "Big throat, an octave and more below.",
         exact({{-12, -4, 0, -4}, {-24, -8, 0, -2}, {-12, -8, -70, -6, -12, 10}, {-12, -8, 70, -5, 12, 16}},
               {{"lowcut", 35}, {"lead", -9}, {"human", 20}, {"esses", 60}})},
        {"Effect", "Chipmunk choir", "Fifth and octave up, like a sped-up record.",
         exact({{7, -8, -50}, {12, -8, 50}, {19, -14, 0}}, {{"chipmunk", 100}, {"human", 20}})},
        {"Effect", "Staircase", "Each voice comes in later and higher.",
         inKey({{2, -8, -50, 0, 0, 90}, {4, -9, 50, 0, 0, 180}, {7, -11, -20, 0, 0, 270}}, {{"esses", 60}})},
        {"Play it", "Play the chords", "Hold notes on a MIDI keyboard and your voice sings them.",
         midi({{0, -7, -30}, {0, -7, 30}, {0, -8, -65}, {0, -8, 65}, {0, -10, 0}, {0, -10, 90}}, {{"tune", 60}})},
        {"Play it", "Robot keys", "The same, locked hard to the notes, with the lead off.",
         midi({{0, -5, -20}, {0, -5, 20}, {0, -5, -60}, {0, -5, 60}, {0, -5, 0}, {0, -5, 0}},
              {{"tune", 100}, {"human", 0}, {"glide", 0}, {"esses", 45}, {"lead", -60}})},
    };
    return all;
}
