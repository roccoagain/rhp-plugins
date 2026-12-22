#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

// Notes, keys and scales, for plugins that follow or change pitch. Free of JUCE. Notes are MIDI numbers: 69 = A, 440
// Hz.
namespace dsp {
inline double hzOf(double note) { return 440 * std::exp2((note - 69) / 12); }
inline double noteOf(double hz) { return 69 + 12 * std::log2(hz / 440); }
inline int floorDiv(int a, int b) { return a >= 0 ? a / b : -((b - 1 - a) / b); }

inline const std::array<const char *, 12> keyNames{"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
struct Scale {
    const char *name;
    std::array<int, 7> notes;
};
inline const std::array<Scale, 7> scales{{{"Major", {0, 2, 4, 5, 7, 9, 11}},
                                          {"Minor", {0, 2, 3, 5, 7, 8, 10}},
                                          {"Harmonic minor", {0, 2, 3, 5, 7, 8, 11}},
                                          {"Dorian", {0, 2, 3, 5, 7, 9, 10}},
                                          {"Phrygian", {0, 1, 3, 5, 7, 8, 10}},
                                          {"Lydian", {0, 2, 4, 6, 7, 9, 11}},
                                          {"Mixolydian", {0, 2, 4, 5, 7, 9, 10}}}};
inline bool inScale(int note, int key, int scale) {
    const int pc = note - key - 12 * floorDiv(note - key, 12);
    const auto &s = scales[(size_t)scale].notes;
    return std::find(s.begin(), s.end(), pc) != s.end();
}

// The key that best fits how long each of the twelve notes was sung (Krumhansl and Kessler's profiles).
// second = 0 major, 1 minor, which are also their places in scales.
inline std::pair<int, int> findKey(const std::array<float, 12> &sung) {
    static constexpr double profile[2][12]{{6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88},
                                           {6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17}};
    std::pair<int, int> best{0, 0};
    double top = -10;
    double mean = 0;
    for (float v : sung)
        mean += v / 12;
    for (int scale = 0; scale < 2; ++scale) {
        double average = 0;
        for (double v : profile[scale])
            average += v / 12;
        for (int key = 0; key < 12; ++key) {
            double xy = 0, xx = 1e-12, yy = 1e-12;
            for (int i = 0; i < 12; ++i) {
                const double a = sung[(size_t)((i + key) % 12)] - mean, b = profile[scale][i] - average;
                xy += a * b;
                xx += a * a;
                yy += b * b;
            }
            if (const double r = xy / std::sqrt(xx * yy); r > top) {
                top = r;
                best = {key, scale};
            }
        }
    }
    return best;
}
} // namespace dsp
