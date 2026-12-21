#pragma once
#include "Engine.h"
#include "Presets.h"
#include <juce_audio_utils/juce_audio_utils.h>

class BalmProcessor : public juce::AudioProcessor,
                      private juce::AudioProcessorValueTreeState::Listener,
                      private juce::AsyncUpdater {
public:
    BalmProcessor();
    ~BalmProcessor() override;
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported(const BusesLayout &) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Balm"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String &) override {}
    void getStateInformation(juce::MemoryBlock &) override;
    void setStateInformation(const void *, int) override;
    juce::AudioProcessorParameter *getBypassParameter() const override { return state.getParameter("bypass"); }

    juce::AudioProcessorValueTreeState state;
    const balm::Engine::View &view() const { return engine.view; }
    balm::Bands bands() const;
    float value(const juce::String &id) const { return state.getRawParameterValue(id)->load(); }
    void set(const juce::String &id, float v); // in the parameter's own units, as one gesture
    static juce::String bandId(int band, const char *what) { return "b" + juce::String(band + 1) + what; }
    std::atomic<bool> sidechainConnected{false};

    // Presets and undo. Message thread only.
    void loadPreset(const Preset &);
    bool loadPreset(const juce::File &);
    bool savePreset(const juce::File &);
    static juce::File presetDir();
    juce::String presetName() const { return state.state.getProperty("preset", "Start"); }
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

    balm::Engine engine;
    struct BandPointers {
        std::atomic<float> *on, *type, *hz, *db, *q, *focus;
    };
    std::array<BandPointers, balm::maxBands> pBands{};
    std::atomic<float> *pDepth, *pDetail, *pMode, *pMaxCut, *pAttack, *pRelease, *pDetailTilt, *pSpeedTilt, *pLink,
        *pMs, *pExternal, *pMix, *pTrim, *pDelta, *pLive, *pBypass;
    std::vector<Moment> undos, redos;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BalmProcessor)
};
