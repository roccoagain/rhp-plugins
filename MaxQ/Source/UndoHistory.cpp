// Undo and redo, and knowing whether the loaded preset has been changed.
#include "PluginProcessor.h"
#include "ModuleOrder.h"

// Bypass, gain match and delta only change what you hear while working, not the master.
static bool forListening (int i) { return i == P::gBypass || i == P::gMatch || (i >= P::mDelta && i < P::mDelta + P::NumModules); }

void MaxQProcessor::setLoaded (const juce::String& name, int style)
{
    Loaded l;
    l.name = name;
    l.style = style;
    l.order = order;
    for (int i = 0; i < P::Count; ++i)
        l.base.push_back (value (i));
    setLoaded (l);
}
bool MaxQProcessor::edited (const Loaded& l) const
{
    if (l.base.size() != (size_t) P::Count || l.order != order)
        return true;
    for (int i = 0; i < P::Count; ++i)
    {
        if (forListening (i) || i == P::gIn || i == P::gDither || (i == P::rbSource && l.style >= 0))
            continue;
        if (std::abs (param (i)->convertTo0to1 (value (i)) - param (i)->convertTo0to1 (l.base[(size_t) i])) > 0.0005f)
            return true;
    }
    return false;
}
void MaxQProcessor::open()
{
    if (stale.exchange (false))
    {
        undos.clear();
        redos.clear();
    }
    if (editDepth++ == 0)
    {
        touched.clear();
        editOrder = order;
        editLoaded = loadedPreset();
        editName = {};
        grouped = false;
    }
}
void MaxQProcessor::close()
{
    if (editDepth > 0 && --editDepth == 0)
        commit();
}
void MaxQProcessor::beginEdit (const juce::String& name, bool wholeState)
{
    open();
    grouped = true;
    editName = name;
    if (wholeState)
    {
        touched.clear();
        for (int i = 0; i < P::Count; ++i)
            touched.push_back ({ i, value (i), 0 });
    }
}
void MaxQProcessor::endEdit() { close(); }
void MaxQProcessor::parameterGestureChanged (int i, bool starting)
{
    if (replaying || ! juce::MessageManager::existsAndIsCurrentThread())
        return;
    if (! (grouped && editDepth > 0) && forListening (i))
        return;
    if (! starting)
    {
        close();
        return;
    }
    open();
    if (editName.isEmpty())
        editName = P::defs()[(size_t) i].name;
    if (std::none_of (touched.begin(), touched.end(), [i] (const Change& c) { return c.index == i; }))
        touched.push_back ({ i, value (i), 0 });
}
void MaxQProcessor::commit()
{
    Step s;
    s.name = editName;
    s.orderBefore = editOrder;
    s.orderAfter = order;
    s.from = editLoaded;
    s.to = loadedPreset();
    s.time = juce::Time::getMillisecondCounterHiRes();
    for (auto c : touched)
    {
        c.after = value (c.index);
        if (std::abs (c.after - c.before) > 1e-4f)
            s.changes.push_back (c);
    }
    const bool was = grouped;
    grouped = false;
    touched.clear();
    if (s.changes.empty() && s.orderBefore == s.orderAfter)
        return;
    redos.clear();
    if (! was && ! undos.empty() && s.changes.size() == 1 &&
        undos.back().changes.size() == 1) // one scroll is many tiny gestures: join them
    {
        auto& u = undos.back();
        auto& d = P::defs()[(size_t) s.changes[0].index];
        if (u.name == s.name && u.changes[0].index == s.changes[0].index && s.time - u.time < 500 && ! d.toggle && d.choices.isEmpty())
        {
            u.changes[0].after = s.changes[0].after;
            u.time = s.time;
            return;
        }
    }
    undos.push_back (std::move (s));
    if (undos.size() > 200)
        undos.erase (undos.begin());
}
void MaxQProcessor::step (std::vector<Step>& from, std::vector<Step>& to, bool forward)
{
    if (stale.exchange (false))
    {
        undos.clear();
        redos.clear();
        editDepth = 0;
    }
    if (editDepth > 0) // finish anything left open
    {
        editDepth = 0;
        commit();
    }
    if (from.empty())
        return;
    auto s = from.back();
    from.pop_back();
    const juce::ScopedValueSetter<bool> guard (replaying, true);
    for (auto& c : s.changes)
        editParam (c.index, forward ? c.after : c.before);
    if (s.orderBefore != s.orderAfter)
        setOrder (unpack (forward ? s.orderAfter : s.orderBefore));
    setLoaded (forward ? s.to : s.from);
    s.time = 0;
    to.push_back (std::move (s));
}
