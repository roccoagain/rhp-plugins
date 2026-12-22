#pragma once
// Makes sure projects saved with older versions of a plugin still open the same.
// Tests/Saved/ holds states written by real releases, each with a text file of what is in it. Never edit or replace
// them: if a check fails, the plugin has to learn to read the old state.
#include "Kit.h"
#include <map>

namespace kit {
// Every parameter in its own units, one "id value" per line.
inline juce::StringArray describe(const juce::AudioProcessor &p) {
    juce::StringArray lines;
    for (auto *q : p.getParameters())
        if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q))
            lines.add(r->getParameterID() + " " + juce::String(r->convertFrom0to1(r->getValue()), 4));
    return lines;
}
// Moves every parameter somewhere else, the same way every time.
inline void scramble(juce::AudioProcessor &p, int seed = 1) {
    juce::Random random(seed);
    for (auto *q : p.getParameters())
        q->setValueNotifyingHost(random.nextFloat());
}

template <class Processor> struct Saved {
    // What to save, by name: each function puts the plugin in a state worth keeping.
    std::map<juce::String, std::function<void(Processor &)>> examples;
    // What a state holds besides parameters, as "name value" lines.
    std::function<juce::StringArray(Processor &)> more = [](Processor &) { return juce::StringArray(); };

    static juce::File folder() { return juce::File(KIT_PLUGIN_DIR).getChildFile("Tests/Saved"); }
    juce::StringArray all(Processor &p) const {
        auto lines = describe(p);
        lines.addArray(more(p));
        return lines;
    }
    // Adds this version's states to Tests/Saved. Do it once per release that changes what is saved.
    int write(const juce::String &version) const {
        if (version.isEmpty()) {
            std::cerr << "Which version? For example: ./run_tests.sh save 0.2.0\n";
            return 1;
        }
        folder().createDirectory();
        for (auto &[name, fill] : examples) {
            const auto f = folder().getChildFile(version + " " + name + ".state");
            if (f.exists()) {
                std::cerr << f.getFileName() << " exists, and saved states are never replaced\n";
                return 1;
            }
            Host<Processor> h;
            fill(h.p);
            juce::MemoryBlock state;
            h.p.getStateInformation(state);
            if (!f.replaceWithData(state.getData(), state.getSize()) ||
                !f.withFileExtension("txt").replaceWithText(all(h.p).joinIntoString("\n") + "\n"))
                return 1;
            std::cout << f.getFullPathName() << "\n";
        }
        return 0;
    }
    void test() const {
        section("Saved projects");
        auto files = folder().findChildFiles(juce::File::findFiles, false, "*.state");
        files.sort();
        check(!files.isEmpty(), "there are saved projects to open");
        for (auto &f : files) {
            juce::MemoryBlock state;
            f.loadFileAsData(state);
            Host<Processor> h;
            h.p.setStateInformation(state.getData(), (int)state.getSize());
            juce::StringArray want;
            want.addLines(f.withFileExtension("txt").loadFileAsString().trimEnd());
            check(want.size() > 1 && missing(want, all(h.p)).isEmpty(),
                  f.getFileNameWithoutExtension() + " opens the same" + missing(want, all(h.p)));
        }
        for (auto &[name, fill] : examples) {
            Host<Processor> a, b;
            fill(a.p);
            juce::MemoryBlock state;
            a.p.getStateInformation(state);
            b.p.setStateInformation(state.getData(), (int)state.getSize());
            const auto lost = missing(all(a.p), all(b.p));
            check(lost.isEmpty(), "this version's own: " + name + lost);
        }
    }

private:
    // The first line of want that have does not match. Lines only in have are fine: newer versions save more.
    static juce::String missing(const juce::StringArray &want, const juce::StringArray &have) {
        std::map<juce::String, juce::String> values;
        for (auto &line : have)
            values[line.upToFirstOccurrenceOf(" ", false, false)] = line.fromFirstOccurrenceOf(" ", false, false);
        for (auto &line : want) {
            const auto id = line.upToFirstOccurrenceOf(" ", false, false),
                       a = line.fromFirstOccurrenceOf(" ", false, false), b = values[id];
            const bool number = a.containsOnly("-.0123456789") && b.containsOnly("-.0123456789") && b.isNotEmpty();
            const double x = a.getDoubleValue(), y = b.getDoubleValue();
            if (number ? std::abs(x - y) > 0.001 * std::max(1.0, std::abs(x)) : a != b)
                return ": " + id + " was " + a.substring(0, 60) + ", now " + b.substring(0, 60);
        }
        return {};
    }
};
} // namespace kit
