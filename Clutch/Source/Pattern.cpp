#include "Pattern.h"

static juce::String write(const Curve &c) {
    juce::StringArray s;
    for (auto &p : c.points)
        s.add(juce::String(p.x, 7) + " " + juce::String(p.y, 7) + " " + juce::String(p.bend, 5));
    return s.joinIntoString(";");
}
// Whatever the file says, the result is a curve that can be played.
static Curve read(const juce::String &s, double top, double fallback) {
    Curve c;
    for (auto &t : juce::StringArray::fromTokens(s, ";", "")) {
        const auto v = juce::StringArray::fromTokens(t, " ", "");
        if (v.size() < 2 || (int)c.points.size() >= shape::maxPoints)
            continue;
        auto num = [&](int i, double lo, double hi) {
            const double d = v[i].getDoubleValue();
            return std::isfinite(d) ? std::clamp(d, lo, hi) : lo;
        };
        c.points.push_back(
            {std::max(num(0, 0, 1), c.points.empty() ? 0.0 : c.points.back().x), num(1, 0, top), num(2, -1, 1)});
    }
    if (c.points.size() < 2)
        return Curve::flat(fallback);
    c.points.front().x = 0;
    c.points.back().x = 1;
    return c;
}
juce::ValueTree Pattern::save() const {
    return {"PATTERN",
            {{"name", name},
             {"note", note},
             {"edited", edited},
             {"timeBars", timeBars},
             {"volumeBars", volumeBars},
             {"time", write(time)},
             {"volume", write(volume)}}};
}
Pattern Pattern::load(const juce::ValueTree &t) {
    auto bars = [&](const char *id) {
        const double want = t.getProperty(id, 1.0);
        double best = 1;
        for (double b : lengths::bars)
            if (std::abs(b - want) < std::abs(best - want))
                best = b;
        return best;
    };
    Pattern p;
    p.name = t.getProperty("name", "Flat");
    p.note = t.getProperty("note", "");
    p.edited = t.getProperty("edited", false);
    p.timeBars = bars("timeBars");
    p.volumeBars = bars("volumeBars");
    p.time = read(t["time"].toString(), shape::maxBack, 0);
    p.volume = read(t["volume"].toString(), 1, 1);
    return p;
}
void Bank::save(juce::ValueTree &t) const {
    for (int i = 0; i < size; ++i)
        if (const auto &p = patterns[(size_t)i]; i == 0 || !(p == Pattern())) {
            auto x = p.save();
            if (i > 0)
                x.setProperty("slot", i + 1, nullptr);
            t.appendChild(x, nullptr);
        }
}
Bank Bank::load(const juce::ValueTree &t) {
    Bank b;
    for (const auto &x : t)
        if (const int i = (int)x.getProperty("slot", 1) - 1; x.hasType("PATTERN") && i >= 0 && i < size)
            b.patterns[(size_t)i] = Pattern::load(x);
    return b;
}
