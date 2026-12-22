#pragma once
#include "Engine.h"
#include "Presets.h"
#include <juce_audio_utils/juce_audio_utils.h>

// The choices in each list. A voice's interval is stored as its place in the list: steps + maxSteps, semitones +
// maxSemis.
juce::StringArray stepNames();
juce::StringArray semitoneNames();
juce::StringArray keyNames();
juce::StringArray scaleNames();

class DescantProcessor : public juce::AudioProcessor,
                         private juce::AudioProcessorValueTreeState::Listener,
                         private juce::AsyncUpdater {
public:
    DescantProcessor();
    ~DescantProcessor() override;
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported(const BusesLayout &) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Descant"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.4; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String &) override {}
    void getStateInformation(juce::MemoryBlock &) override;
    void setStateInformation(const void *, int) override;
    juce::AudioProcessorParameter *getBypassParameter() const override { return state.getParameter("bypass"); }

    juce::AudioProcessorValueTreeState state;
    const descant::Engine::View &view() const { return engine.view; }
    bool inUse(int voice) const { return value(voiceId(voice, "on")) > 0.5f; }
    descant::Mode mode() const { return (descant::Mode)juce::roundToInt(value("mode")); }
    float value(const juce::String &id) const { return state.getRawParameterValue(id)->load(); }
    void set(const juce::String &id, float v); // in the parameter's own units, as one gesture
    static juce::String voiceId(int voice, const char *what) { return "v" + juce::String(voice + 1) + what; }
    std::atomic<int> notesHeld{0}; // from MIDI

    // Find key: listens to a few seconds of singing, then sets Key and Scale. Message thread only.
    static constexpr float secondsToHear = 8;
    void startListening();
    void stopListening() { listening = false; }
    bool isListening() const { return listening; }
    float secondsLeft() const { return engine.toHear; }
    bool finishListening(); // true once, when a key has just been found and set

    // Presets and undo. Message thread only.
    void loadPreset(const Preset &);
    bool loadPreset(const juce::File &);
    bool savePreset(const juce::File &);
    static juce::File presetDir();
    juce::String presetName() const { return state.state.getProperty("preset", factoryPresets()[0].name); }
    juce::String presetNote() const { return state.state.getProperty("note", factoryPresets()[0].note); }
    bool edited() const;
    void checkpoint(); // call before a change that undo should take back
    void undo() { travel(undos, redos); }
    void redo() { travel(redos, undos); }
    bool canUndo() const { return !undos.empty(); }
    bool canRedo() const { return !redos.empty(); }

private:
    struct Moment {
        std::vector<float> values;
        juce::String name, note, clean;
    };
    Moment now() const;
    void restore(const Moment &);
    void travel(std::vector<Moment> &from, std::vector<Moment> &to);
    void named(const juce::String &name, const juce::String &note);
    juce::String fingerprint() const;
    void parameterChanged(const juce::String &, float) override;
    void handleAsyncUpdate() override;

    descant::Engine engine;
    struct VoicePointers {
        std::atomic<float> *on, *steps, *semis, *db, *pan, *formant, *cents, *delay;
    };
    std::array<VoicePointers, descant::maxVoices> pVoices{};
    std::atomic<float> *pMode, *pKey, *pScale, *pHuman, *pTune, *pGlide, *pFormant, *pChipmunk, *pEsses, *pLowCut,
        *pHighCut, *pLead, *pHarmony, *pWidth, *pNoDelay, *pBypass;
    bool listening = false;
    std::vector<Moment> undos, redos;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DescantProcessor)
};
