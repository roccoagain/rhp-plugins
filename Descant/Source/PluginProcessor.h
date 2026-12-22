#pragma once
#include "Engine.h"
#include "Presets.h"

// The choices in each list. A voice's interval is stored as its place in the list: steps + maxSteps, semitones +
// maxSemis.
juce::StringArray stepNames();
juce::StringArray semitoneNames();
juce::StringArray keyNames();
juce::StringArray scaleNames();

class DescantProcessor : public rhp::PresetProcessor,
                         private juce::AudioProcessorValueTreeState::Listener,
                         private juce::AsyncUpdater {
public:
    DescantProcessor();
    ~DescantProcessor() override;
    void prepareToPlay(double, int) override;
    void reset() override { engine.reset(); }
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    juce::AudioProcessorEditor *createEditor() override;
    bool acceptsMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0.4; }

    const descant::Engine::View &view() const { return engine.view; }
    bool inUse(int voice) const { return value(voiceId(voice, "on")) > 0.5f; }
    descant::Mode mode() const { return (descant::Mode)juce::roundToInt(value("mode")); }
    static juce::String voiceId(int voice, const char *what) { return "v" + juce::String(voice + 1) + what; }
    std::atomic<int> notesHeld{0}; // from MIDI

    // Find key: listens to a few seconds of singing, then sets Key and Scale. Message thread only.
    static constexpr float secondsToHear = 8;
    void startListening();
    void stopListening() { listening = false; }
    bool isListening() const { return listening; }
    float secondsLeft() const { return engine.toHear; }
    bool finishListening(); // true once, when a key has just been found and set

private:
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
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DescantProcessor)
};
