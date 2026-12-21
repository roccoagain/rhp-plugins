#pragma once
#include "Dsp.h"

// The order of the modules, packed into one number so the audio thread can read it in one go: 4 bits each, first module lowest.
inline juce::uint64 pack (const dsp::Order& o)
{
    juce::uint64 v = 0;
    for (size_t i = 0; i < o.size(); ++i)
        v |= (juce::uint64) o[i] << (4 * i);
    return v;
}
inline dsp::Order unpack (juce::uint64 v)
{
    dsp::Order o;
    for (size_t i = 0; i < o.size(); ++i)
        o[i] = (int) ((v >> (4 * i)) & 15);
    return o;
}
// As saved in projects and presets: by module ID, which never changes, and not by position in the Module list.
inline juce::String chainText (const dsp::Order& o)
{
    dsp::Order ids;
    for (size_t i = 0; i < o.size(); ++i)
        ids[i] = P::moduleId[o[i]];
    return juce::String::toHexString ((juce::int64) pack (ids));
}
// Every module exactly once.
inline bool valid (const dsp::Order& o)
{
    int seen = 0;
    for (int m : o)
        if (m >= 0 && m < (int) o.size())
            seen |= 1 << m;
    return seen == (1 << o.size()) - 1;
}
