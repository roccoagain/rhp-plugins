#pragma once
#include <juce_graphics/juce_graphics.h>

// The look of every plugin in this folder. Change something here, then run Common/scripts/preview_all.sh to see all of
// them. Nothing outside this file should contain a colour, a font name or a line width that is meant to match across
// plugins.
#define ACCENT_NAME "pink" // what help texts call col::ion. Keep the two in step.
namespace col {
using C = juce::Colour;
const C ground{0xff1b1e20},                       // behind everything
    well{0xff0e1011},                             // inside buttons and menus
    raised{0xff31393d},                           // faint grid lines and unlit segments
    rule{0xff5a6469},                             // quiet lines, unlit knob ticks
    line{0xffffffff},                             // bright outlines
    faceTop{0xff282e31}, faceEnd{0xff1e2225},     // a menu, top to bottom
    edgeTop{0xff5a666b}, edgeEnd{0xff3a4347},     // the outline of a well
    keyTop{0xff3d484c}, keyEnd{0xff272e31},       // anything to press, and knob caps
    keyLight{0xff839095}, keyShade{0xff485358},   // its outline, lit from above
    keyText{0xffdce3e5},                          // words on a button that is off
    text{0xffffffff}, dim{0xffa9b3b7},            // secondary text
    ion{0xffff4da6},                              // the accent: whatever is switched on, or being changed right now
    sig{0xffffffff},                              // the sound itself
    hot{0xffff4da6},                              // the sound where it is being pushed
    limit{0xffffffff},                            // ceilings
    soundFill{0xff3f494d}, soundLine{0xff7a8790}, // a spectrum behind other things
    bass{0xfff01428}, mids{0xff10b848}, highs{0xff2458ff}; // coloured waveforms
} // namespace col

namespace theme {
// Text. The two faces are Common/UI/Fonts; to change the font, swap the files there and the names in Look.cpp and
// PluginKit.cmake.
constexpr float wordScale = 0.9f; // words are set a little smaller than asked, because every letter is as wide as an m
constexpr float labelText = 14, smallLabelText = 13.5f; // names above knobs; the small size is for main and quiet knobs
constexpr float controlText = 14, valueText = 14,
                bigValueText = 17; // buttons and menus, numbers under knobs, numbers under main knobs

// Boxes: buttons, menus.
enum class Corners { square, round, cut }; // cut = the top right and bottom left are sliced off
constexpr Corners corners = Corners::round;
constexpr float cornerSize = 6; // ignored when square
constexpr float lineWidth = 1, focusWidth = 2;
constexpr float overFill = 0.10f, onFill = 0.38f, downFill = 0.48f; // how strongly the accent fills a button
constexpr float halo = 0.16f;                                       // the glow round lit ticks and lights; 0 = none

constexpr float litFrom = 0.45f; // how bright the start of a lit bar or knob ring is; the end is always 1

// Knobs: a ring of ticks round a circle with a pointer.
constexpr int knobTicks = 40, knobLongEvery = 10;
constexpr float knobTick = 5, knobLongTick = 7, knobTickWidth = 1.2f, knobLitWidth = 2, knobPointerWidth = 2;
constexpr bool knobCircle = true;

// Straight sliders.
constexpr float sliderHeight = 6, sliderSegment = 4; // sliderSegment 0 = one solid bar
constexpr float sliderHandle = 20, sliderHandleWidth = 3;
} // namespace theme
