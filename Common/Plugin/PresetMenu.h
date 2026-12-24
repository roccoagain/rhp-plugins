#pragma once
#include "Processor.h"
#include <Widgets.h>

namespace rhp {
// Makes the strip at the top of a window work with a plugin's presets and undo.
inline void connect(ui::PresetBar &bar, PresetProcessor &p, std::function<void(const juce::String &)> say) {
    bar.folder = p.presetDir();
    bar.extension = p.presetExtension();
    bar.newName = "My preset";
    bar.builtIn = (int)p.factory().size();
    bar.builtInNow = [&p] { return p.factoryIndex(); };
    bar.savedNow = [&p] { return p.factoryIndex() < 0 ? p.presetName() : juce::String(); };
    bar.loadBuiltIn = [&p](int i) { p.loadPreset(p.factory()[(size_t)i]); };
    bar.undo = [&p] { p.undo(); };
    bar.redo = [&p] { p.redo(); };
    bar.load = [&p](const juce::File &f) { return p.loadPreset(f); };
    bar.save = [&p](const juce::File &f) { return p.savePreset(f); };
    bar.say = std::move(say);
    bar.fillMenu = [&p, safe = juce::Component::SafePointer<ui::PresetBar>(&bar)](juce::PopupMenu &m) {
        juce::String group;
        for (auto &f : p.factory()) {
            if (group != f.group)
                m.addSectionHeader(group = f.group);
            m.addItem(f.name, true, &f == &p.factory()[0] + p.factoryIndex(), [&p, &f, safe] {
                if (safe) // the menu can outlive the window
                    p.loadPreset(f);
            });
        }
    };
}
} // namespace rhp
