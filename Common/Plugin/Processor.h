#pragma once
#include "Params.h"
#include <map>
#include <optional>

// What every plugin's processor has in common. Pick the one that fits and derive from it:
//   Basic            no settings, nothing to save (a meter)
//   Processor        parameters, saved with the project
//   WithUndo         and undo, over the parameters and one more thing of your own (a drawn curve)
//   PresetProcessor  and presets that are a set of parameter values
namespace rhp {
// Where the user's own presets for a plugin are kept.
juce::File presetFolder(const juce::String &plugin);

class Basic : public juce::AudioProcessor {
public:
    // Stereo or mono in and out, and a sidechain input if asked for.
    explicit Basic(const juce::String &name, bool sidechain = false) : AudioProcessor(buses(sidechain)), title(name) {}
    bool isBusesLayoutSupported(const BusesLayout &) const override;
    void releaseResources() override {}
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return title; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String &) override {}
    void getStateInformation(juce::MemoryBlock &) override {}
    void setStateInformation(const void *, int) override {}

private:
    static BusesProperties buses(bool sidechain);
    const juce::String title;
};

class Processor : public Basic {
public:
    // tag names the state in saved projects, so it never changes.
    Processor(const juce::String &name, const juce::String &tag, Params, bool sidechain = false);
    juce::AudioProcessorParameter *getBypassParameter() const override { return state.getParameter("bypass"); }
    void getStateInformation(juce::MemoryBlock &) override;
    void setStateInformation(const void *, int) override;

    juce::AudioProcessorValueTreeState state;
    std::atomic<float> *raw(const juce::String &id) const { return state.getRawParameterValue(id); }
    float value(const juce::String &id) const { return raw(id)->load(); }
    void set(const juce::String &id, float); // in the parameter's own units, as one gesture

protected:
    // Raise this when a new version saves something an older loadMore() would read wrongly, and keep reading the old
    // ones. Projects from before there were versions are 0. Then run ./run_tests.sh save <version>.
    static constexpr int stateVersion = 1;
    // For anything saved besides parameters.
    virtual void saveMore(juce::ValueTree &) {}
    virtual void loadMore(juce::ValueTree &, int /*version*/) {} // take out what is yours
};

// Undo. Document is whatever undo restores besides parameters; it needs ==.
// Every change made with a control is a step by itself, because controls tell the host when a change starts. Only two
// things need help: checkpoint() before changing the document, and step() around code that sets several parameters.
// Message thread only.
template <class Document> class WithUndo : public Processor, private juce::AudioProcessorParameter::Listener {
public:
    template <class... Args> explicit WithUndo(Args &&...args) : Processor(std::forward<Args>(args)...) {
        for (auto *q : getParameters())
            q->addListener(this);
    }
    ~WithUndo() override {
        for (auto *q : getParameters())
            q->removeListener(this);
    }
    void checkpoint() {
        if (inStep > 0)
            return;
        remember();
        redos.clear();
    }
    // While the result is alive, every change belongs to one step. fresh = false adds to the step before.
    class Step {
    public:
        Step(WithUndo &w, bool fresh) : owner(w) {
            if (fresh)
                owner.checkpoint();
            ++owner.inStep;
        }
        ~Step() { --owner.inStep; }
        JUCE_DECLARE_NON_COPYABLE(Step)

    private:
        WithUndo &owner;
    };
    [[nodiscard]] Step step(bool fresh = true) { return {*this, fresh}; }
    void undo() { travel(undos, redos); }
    void redo() { travel(redos, undos); }
    bool canUndo() const { return !undos.empty(); }
    bool canRedo() const { return !redos.empty(); }

protected:
    virtual Document document() const = 0;
    virtual void setDocument(const Document &) = 0;
    // For listening, not part of the sound being made: undo leaves these alone.
    juce::StringArray notUndone{"bypass"};

private:
    struct Moment {
        std::vector<float> values;
        Document document;
        bool operator==(const Moment &o) const { return values == o.values && document == o.document; }
    };
    void remember() {
        undos.push_back(now());
        if (undos.size() > 100)
            undos.erase(undos.begin());
    }
    bool undoes(const juce::AudioProcessorParameter *q) const {
        auto *r = dynamic_cast<const juce::RangedAudioParameter *>(q);
        return r != nullptr && !notUndone.contains(r->getParameterID());
    }
    Moment now() const {
        Moment m{{}, document()};
        for (auto *q : getParameters())
            m.values.push_back(undoes(q) ? q->getValue() : 0);
        return m;
    }
    void travel(std::vector<Moment> &from, std::vector<Moment> &to) {
        const auto here = now();
        while (!from.empty() && from.back() == here)
            from.pop_back(); // a click that changed nothing is not a step
        if (from.empty())
            return;
        to.push_back(here);
        const auto there = from.back();
        for (int i = 0; i < getParameters().size(); ++i)
            if (auto *q = getParameters()[i]; undoes(q) && !juce::exactlyEqual(q->getValue(), there.values[(size_t)i]))
                q->setValueNotifyingHost(there.values[(size_t)i]);
        setDocument(there.document);
        while (!from.empty() && from.back() == there)
            from.pop_back(); // moving two parameters at once leaves the same moment twice
    }
    void parameterValueChanged(int, float) override {}
    void parameterGestureChanged(int index, bool starting) override {
        if (inStep > 0 || !juce::MessageManager::existsAndIsCurrentThread() || !undoes(getParameters()[index]))
            return;
        if (starting)
            remember();
        else if (!undos.empty() && undos.back() == now())
            undos.pop_back(); // only touched, not changed: not a step, and Redo still works
        else
            redos.clear();
    }
    std::vector<Moment> undos, redos;
    int inStep = 0;
};

// Settings that belong to the user, which a preset only borrows: a preset that asks for one changes it, and the next
// preset puts it back the way the user had it. A setting the user changes in between is theirs again.
class Loans {
public:
    // Sets r to wanted (0 to 1), or gives it back if the new preset does not ask for it.
    void apply(juce::RangedAudioParameter &r, std::optional<float> wanted);
    // Makes the current value part of the preset, for when one is saved.
    void keep(const juce::RangedAudioParameter &);
    // Whether r still is what the preset made it. True if the preset did not ask for it.
    bool untouched(const juce::RangedAudioParameter &) const;
    bool operator==(const Loans &) const = default;

    // For saving with the project.
    juce::String text() const;
    static Loans read(const juce::String &);

private:
    struct Loan {
        float own, lent;
        bool operator==(const Loan &) const = default;
    };
    float own(const juce::RangedAudioParameter &) const;
    std::map<juce::String, Loan> loans;
};

// The note on every preset the user saved. Projects hold it too, so it tells their presets from built-in ones.
inline const juce::String savedByUser{"Saved by you."};

// Values are in each parameter's own units; anything not listed goes back to its default.
struct Preset {
    juce::String group, name, note;
    std::vector<std::pair<juce::String, float>> values;
};
// The preset that was loaded last, and what the parameters were then.
struct PresetLabel {
    juce::String name, note, clean;
    Loans loans;
    bool operator==(const PresetLabel &) const = default;
};
class PresetProcessor : public WithUndo<PresetLabel> {
public:
    // The first preset is the one a new instance starts with. keep: parameters that presets never touch.
    PresetProcessor(const juce::String &name, const juce::String &tag, Params, const std::vector<Preset> &factory,
                    juce::StringArray keep, bool sidechain = false);
    const std::vector<Preset> &factory() const { return presets; }
    void loadPreset(const Preset &);
    bool loadPreset(const juce::File &);
    bool savePreset(const juce::File &);
    bool loadFactoryPreset(const juce::String &name);
    int factoryIndex() const; // of the loaded preset, or -1 if it is one the user saved
    juce::File presetDir() const;
    juce::String presetExtension() const { return getName().toLowerCase(); }
    juce::String presetName() const { return document().name; }
    juce::String presetNote() const { return document().note; }
    bool edited() const { return document().clean != fingerprint(); }

protected:
    PresetLabel document() const override;
    void setDocument(const PresetLabel &) override;
    // On/off settings that depend on the song, such as a sidechain. A preset can switch one on while it is loaded, but
    // never switches off what the user switched on.
    juce::StringArray borrowed;

private:
    template <class F> void forEachInPreset(F) const;
    // valueOf gives a parameter's value in the preset from 0 to 1, or nothing if the preset does not list it.
    template <class F> void load(const juce::String &name, const juce::String &note, F valueOf);
    void named(const juce::String &name, const juce::String &note, const Loans &loans) {
        setDocument({name, note, fingerprint(), loans});
    }
    juce::String fingerprint() const;
    const std::vector<Preset> &presets;
    const juce::StringArray kept;
    const juce::String presetTag;
};
} // namespace rhp
