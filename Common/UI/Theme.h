#pragma once
#include <juce_graphics/juce_graphics.h>

// The look of every plugin in this folder. Change something here, then run Common/scripts/preview_all.sh to see all of
// them. Nothing outside this file should contain a colour, a font name or a line width that is meant to match across
// plugins.
#define ACCENT_NAME "cyan" // what help texts call col::ion. Keep the two in step.
namespace col {
using C = juce::Colour;
const C ground{0xff000000},                       // behind everything
    well{0xff000000},                             // inside panels, buttons and menus
    raised{0xff161b1d},                           // faint grid lines and unlit segments
    rule{0xff434b4f},                             // quiet lines, unlit knob ticks
    line{0xffffffff},                             // outlines of panels and buttons
    text{0xffffffff}, dim{0xffa9b3b7},            // secondary text
    ion{0xff22e0ff},                              // the accent: whatever is switched on, or being changed right now
    sig{0xffffffff},                              // the sound itself
    hot{0xff22e0ff},                              // the sound where it is being pushed
    limit{0xffffffff},                            // ceilings
    soundFill{0xff30383b}, soundLine{0xff66727a}, // a spectrum behind other things
    bass{0xfff01428}, mids{0xff10b848}, highs{0xff2458ff}; // coloured waveforms
} // namespace col

namespace theme {
// Text. The two faces are Common/UI/Fonts; to change the font, swap the files there and the names in Look.cpp and
// PluginKit.cmake.
constexpr float wordScale = 0.9f; // words are set a little smaller than asked, because every letter is as wide as an m
constexpr float labelText = 14, smallLabelText = 13.5f; // names above knobs; the small size is for main and quiet knobs
constexpr float controlText = 14, valueText = 14,
                bigValueText = 17; // buttons and menus, numbers under knobs, numbers under main knobs

// Boxes: panels, buttons, menus.
enum class Corners { square, round, cut }; // cut = the top right and bottom left are sliced off
constexpr Corners corners = Corners::square;
constexpr float cornerSize = 6; // ignored when square
constexpr float lineWidth = 1, focusWidth = 2;
constexpr float overFill = 0.10f, onFill = 0.22f, downFill = 0.35f; // how strongly the accent fills a button

// Knobs: a ring of ticks round a circle with a pointer.
constexpr int knobTicks = 40, knobLongEvery = 10;
constexpr float knobTick = 5, knobLongTick = 7, knobTickWidth = 1.2f, knobLitWidth = 2, knobPointerWidth = 2;
constexpr bool knobCircle = true;

// Straight sliders.
constexpr float sliderHeight = 8, sliderSegment = 5; // sliderSegment 0 = one solid bar
constexpr float sliderHandle = 20, sliderHandleWidth = 3;
} // namespace theme
