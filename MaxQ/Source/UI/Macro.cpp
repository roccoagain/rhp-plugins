#include "Macro.h"
#include "Drawing.h"

static ui::Knob::Options macroOptions(int index, float lo, float hi, float sign, const juce::String &suffix) {
    ui::Knob::Options o;
    o.kind = ui::Knob::Kind::main;
    o.valueWidth = 110;
    o.lo = lo;
    o.hi = hi;
    o.sign = sign;
    if (index == P::rbRel)
        o.middle = 150;
    o.text = [suffix, lo](double v) { return (lo < 0 && v >= 0.00005 ? "+" : "") + draw::knobText(v, suffix); };
    return o;
}
Macro::Macro(MaxQProcessor &pr, int index, int m, const char *name, float lo, float hi, float sign, const char *suffix,
             const char *tip)
    : ui::Knob(*pr.param(index), name, tip,
               [&] {
                   auto o = macroOptions(index, lo, hi, sign, suffix);
                   o.dragStart = [this] { start(); };
                   o.dragEnd = [this] { end(); };
                   return o;
               }()),
      p(pr), module(m) {}
void Macro::start() {
    grouped = !p.isOn(module);
    if (grouped) {
        p.beginEdit(label);
        p.editParam(P::mOn + module, 1);
    }
}
void Macro::end() {
    if (grouped)
        p.endEdit();
    grouped = false;
}
