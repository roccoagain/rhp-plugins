// Saving and loading: the project state a host keeps, and your own preset files.
#include "PluginProcessor.h"
#include "ModuleOrder.h"

void MaxQProcessor::getStateInformation (juce::MemoryBlock& mb)
{
    auto t = state.copyState();
    t.setProperty ("chain", chainText (getOrder()), nullptr);
    const auto l = loadedPreset();
    juce::StringArray b;
    for (float v : l.base)
        b.add (juce::String (v, 5));
    t.setProperty ("preset", l.name, nullptr);
    t.setProperty ("style", l.style, nullptr);
    t.setProperty ("levelSet", levelSet.load(), nullptr);
    t.setProperty ("presetBase", b.joinIntoString (" "), nullptr);
    t.setProperty ("presetOrder", juce::String::toHexString ((juce::int64) l.order), nullptr);
    if (auto x = t.createXml())
        copyXmlToBinary (*x, mb);
}
static void restore (juce::AudioProcessorValueTreeState& s, std::atomic<juce::uint64>& order, const juce::XmlElement& x)
{
    auto t = juce::ValueTree::fromXml (x);
    auto o = dsp::defaultOrder();
    // Anything the saved state does not know about (a module added since) goes to its default, which is off.
    for (auto& d : P::defs())
        if (! t.getChildWithProperty ("id", d.id).isValid())
            t.appendChild (juce::ValueTree ("PARAM", { { "id", d.id }, { "value", d.def } }), nullptr);
    // Orders are stored as module IDs. The first version had no OTT, so it is slotted in after Dynamics.
    std::vector<int> ids;
    const bool first = ! t.hasProperty ("chain");
    const auto bits = (juce::uint64) t.getProperty (first ? "order" : "chain", "").toString().getHexValue64();
    for (size_t i = 0; i < o.size() - (first ? 1 : 0); ++i)
    {
        ids.push_back ((int) ((bits >> (4 * i)) & 15));
        if (first && ids.back() == P::moduleId[P::Dynamics])
            ids.push_back (P::moduleId[P::OTT]);
    }
    dsp::Order got;
    got.fill (-1);
    for (size_t i = 0; i < std::min (ids.size(), got.size()); ++i)
        for (int m = 0; m < (int) got.size(); ++m)
            if (P::moduleId[m] == ids[i])
                got[i] = m;
    s.replaceState (t);
    order = pack (valid (got) ? got : o);
}
void MaxQProcessor::setStateInformation (const void* d, int n)
{
    if (auto x = getXmlFromBinary (d, n))
        if (x->hasTagName (state.state.getType()))
        {
            restore (state, order, *x);
            stale = true;
            levelSet = x->getBoolAttribute ("levelSet");
            Loaded l;
            l.name = x->getStringAttribute ("preset", "Custom");
            l.style = x->getIntAttribute ("style", -1);
            l.order = (juce::uint64) x->getStringAttribute ("presetOrder").getHexValue64();
            for (auto& v : juce::StringArray::fromTokens (x->getStringAttribute ("presetBase"), " ", ""))
                l.base.push_back (v.getFloatValue());
            if (! x->hasAttribute ("preset"))
            {
                setLoaded ("Custom");
                return;
            }
            setLoaded (l);
        }
}

juce::File MaxQProcessor::presetDir()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Application Support/Max Q/Presets");
}
bool MaxQProcessor::savePreset (const juce::File& f)
{
    f.getParentDirectory().createDirectory();
    juce::MemoryBlock mb;
    getStateInformation (mb);
    auto x = getXmlFromBinary (mb.getData(), (int) mb.getSize());
    if (! x || ! x->writeTo (f))
        return false;
    setLoaded (f.getFileNameWithoutExtension());
    return true;
}
bool MaxQProcessor::loadPreset (const juce::File& f)
{
    auto x = juce::parseXML (f);
    if (! x || ! x->hasTagName (state.state.getType()))
        return false;
    const float level = value (P::gIn);
    beginEdit ("Load " + f.getFileNameWithoutExtension(), true);
    restore (state, order, *x);
    setParam (P::gIn, level);
    setLoaded (f.getFileNameWithoutExtension());
    endEdit();
    return true;
}
