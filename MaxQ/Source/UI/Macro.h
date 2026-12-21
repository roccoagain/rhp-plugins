#pragma once
#include "../PluginProcessor.h"
#include <Widgets.h>

// One of the knobs on the main screen: a shared knob that also switches its module on when you reach for it.
struct Macro : ui::Knob {
    Macro(MaxQProcessor &, int index, int module, const char *name, float lo, float hi, float sign, const char *suffix,
          const char *tip);
    void refresh() { setDimmed(!p.isOn(module)); }

private:
    void start();
    void end();
    MaxQProcessor &p;
    int module;
    bool grouped = false; // the drag also switched the module on, as one undo step
};
