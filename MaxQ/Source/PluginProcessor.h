#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Assistant.h"

class MaxQProcessor : public juce::AudioProcessor, private juce::AudioProcessorParameter::Listener
{
public:
    MaxQProcessor();
    ~MaxQProcessor() override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Max Q"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return params[P::gBypass]; }

    juce::RangedAudioParameter* param (int i) const { return params[(size_t) i]; }
    float value (int i) const { return raw[(size_t) i]->load (std::memory_order_relaxed); }
    P::Values values() const
    {
        P::Values v;
        for (size_t i = 0; i < v.size(); ++i)
            v[i] = raw[i]->load (std::memory_order_relaxed);
        return v;
    }
    bool isOn (int module) const { return value (P::mOn + module) > 0.5f; }
    void setParam (int i, float v);
    void editParam (int i, float v); // setParam as a finished gesture, so it is one undo step
    void toggleParam (int i) { editParam (i, value (i) > 0.5f ? 0.f : 1.f); }
    void apply (const P::Values&); // message thread
    dsp::Order getOrder() const;
    void setOrder (const dsp::Order&); // message thread

    static juce::StringArray factoryNames();
    static juce::String factoryNote (int);    // what it does, in a few words
    static constexpr float workingLufs = -16; // input loudness the presets are set up for
    // Step 1 of the main screen: hear levelSeconds of sound (silence does not count), then set the input gain to suit.
    enum class Level
    {
        idle,
        listening,
        measured
    };
    static constexpr int levelSeconds = 10;
    void startLevel();
    void cancelLevel() { levelState = Level::idle; }
    void pollLevel(); // message thread
    bool levelListening() const { return levelState == Level::listening; }
    float levelProgress() const { return (float) juce::jlimit (0.0, 1.0, levelHeard / (levelSeconds * rate)); }
    bool hearing() const { return juce::Time::getMillisecondCounter() - lastHeard.load() < 400; } // sound is arriving right now
    std::atomic<bool> levelSet { false };
    juce::String levelNote;
    float assistSecondsLeft() const { return (float) ((capLen - capPos) / rate); }
    P::Values factory (int) const;
    void loadFactory (int);
    // What was last loaded, and whether anything has been changed since. Level and listening controls do not count as changes.
    struct Loaded
    {
        juce::String name;
        int style = -1; // style: which built-in preset, or -1 for one of your own
        std::vector<float> base;
        juce::uint64 order = 0;
    };
    Loaded loadedPreset() const
    {
        const juce::ScopedLock l (loadedLock);
        return loaded;
    }
    bool edited (const Loaded&) const;
    static juce::File presetDir();
    bool savePreset (const juce::File&);
    bool loadPreset (const juce::File&);

    // Undo history (message thread). Built from edit gestures, so host automation never enters it.
    // Everything between beginEdit and endEdit, or inside one gesture, is a single step.
    void beginEdit (const juce::String& name, bool wholeState = false);
    void endEdit();
    void undo() { step (undos, redos, false); }
    void redo() { step (redos, undos, true); }
    juce::String undoName() const { return stale || undos.empty() ? juce::String() : undos.back().name; }
    juce::String redoName() const { return stale || redos.empty() ? juce::String() : redos.back().name; }

    // Master Assistant
    enum class Assist
    {
        idle,
        listening,
        thinking,
        done
    };
    void startAssistant (const assistant::Options&, double seconds);
    void cancelAssistant();
    Assist assistState() const { return astate; }
    float assistProgress() const { return capLen ? (float) capPos / (float) capLen : 0.f; }
    bool assistBusy() const { return astate == Assist::listening || astate == Assist::thinking; }
    void pollAssistant(); // message thread, from the editor timer
    assistant::Result result;

    dsp::Engine engine;
    juce::AudioProcessorValueTreeState state;
    double rate = 48000;
    std::atomic<bool> sideConnected { false };

private:
    // Parameters, looked up once
    std::array<juce::RangedAudioParameter*, P::Count> params {};
    std::array<std::atomic<float>*, P::Count> raw {};
    std::atomic<juce::uint64> order { 0 }; // packed, see ModuleOrder.h
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int, bool) override;

    // Audio thread
    juce::HeapBlock<float> mono; // stands in for the right channel on mono tracks
    int monoLen = 0;
    void listen (const float* l, const float* r, int n);
    void capture (const float* l, const float* r, int n);

    // Setting the level
    std::atomic<Level> levelState { Level::idle };
    std::atomic<bool> probeFresh { false }; // start measuring from nothing
    std::atomic<double> levelHeard { 0 };   // samples so far
    std::atomic<float> levelLufs { -100 };
    std::atomic<juce::uint32> lastHeard { 0 };
    dsp::Loudness probe;

    // The loaded preset
    Loaded loaded;
    juce::CriticalSection loadedLock;
    void setLoaded (const juce::String& name, int style = -1);
    void setLoaded (const Loaded& l)
    {
        const juce::ScopedLock k (loadedLock);
        loaded = l;
    }

    // Undo history, in UndoHistory.cpp
    struct Change
    {
        int index;
        float before, after;
    };
    struct Step
    {
        juce::String name;
        std::vector<Change> changes;
        juce::uint64 orderBefore = 0, orderAfter = 0;
        double time = 0;
        Loaded from, to;
    };
    std::vector<Step> undos, redos;
    std::atomic<bool> stale { false }; // the host loaded a new state
    bool replaying = false;            // undo or redo is making the change
    void open();
    void close();
    void commit();
    void step (std::vector<Step>&, std::vector<Step>&, bool forward);
    // The edit in progress
    int editDepth = 0;
    bool grouped = false; // made by beginEdit, not by a single gesture
    juce::String editName;
    std::vector<Change> touched;
    juce::uint64 editOrder = 0;
    Loaded editLoaded;

    // Master Assistant: the audio thread fills the capture, then the worker reads it
    juce::SpinLock capLock;
    std::vector<float> capL, capR;
    std::atomic<int> capPos { 0 }, capLen { 0 };
    std::atomic<Assist> astate { Assist::idle };
    std::atomic<bool> workDone { false }, cancel { false };
    assistant::Options opts;
    P::Values baseVals {};
    assistant::Result pending;
    struct Worker : juce::Thread
    {
        MaxQProcessor& o;
        explicit Worker (MaxQProcessor& p) : Thread ("Max Q Assistant"), o (p) {}
        void run() override;
    } worker { *this }; // last, so it goes before anything it uses
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MaxQProcessor)
};
