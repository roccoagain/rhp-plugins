#include "Control.h"
#include "Drawing.h"

static ui::Knob::Options options (int index)
{
    ui::Knob::Options o;
    o.kind = ui::Knob::Kind::quiet;
    o.valueWidth = 100;
    o.text = [suffix = P::defs()[(size_t) index].suffix] (double v) { return draw::knobText (v, suffix); };
    return o;
}
Control::Control (MaxQProcessor& p, int index, const juce::String& label, const juce::String& helpText)
    : ui::Control (*p.param (index), label, helpText, options (index))
{
}
