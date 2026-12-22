#pragma once
#include "Edit.h"
#include <juce_audio_utils/juce_audio_utils.h>

juce::StringArray keyNames();
juce::StringArray scaleNames();
juce::StringArray gridNames();
double gridBeats(int choice); // length of a grid step, in quarter notes

// One recording that came in through Capture. Its sound and analysis never change once ready() is true.
struct Take {
    juce::String file; // name inside takeDir()
    double rate = 48000;
    pitched::Audio audio;
    pitched::Analysis an;
    bool ready() const { return state == 1; }
    bool missing() const { return state == 2; }
    std::atomic<int> state{0};
};
// A take on the song's timeline, with its edited notes.
struct Clip {
    std::shared_ptr<Take> take;
    juce::int64 start = 0;                                 // in the song, in samples at the take's rate
    std::vector<std::pair<juce::int64, juce::int64>> keep; // the parts that play; newer captures cut into older ones
    std::vector<pitched::Note> notes;
    double seconds(double t) const { return ((double)start + t) / take->rate; }
    double samples(double sec) const { return sec * take->rate - (double)start; }
    bool plays(double t) const {
        return std::any_of(keep.begin(), keep.end(),
                           [t](auto &k) { return t >= (double)k.first && t < (double)k.second; });
    }
};
using Doc = std::vector<Clip>;

class PitchEditorProcessor : public juce::AudioProcessor, private juce::Thread, private juce::AsyncUpdater {
public:
    PitchEditorProcessor();
    ~PitchEditorProcessor() override;
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout &) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Pitch Editor"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String &) override {}
    void getStateInformation(juce::MemoryBlock &) override;
    void setStateInformation(const void *, int) override;
    juce::AudioProcessorParameter *getBypassParameter() const override { return state.getParameter("bypass"); }

    juce::AudioProcessorValueTreeState state;
    float value(const char *id) const { return state.getRawParameterValue(id)->load(); }
    void set(const char *id, float v);

    // ---- Capture
    enum class Capture { idle, armed, recording, analysing };
    Capture capture() const { return stage; }
    void startCapture(); // waits for the transport to play, then records until it stops
    void stopCapture();
    float capturedSeconds() const { return captured; }

    // ---- The notes. Message thread only. Change doc between edit() and changed().
    Doc doc;
    void edit() { remember(undos); } // call before a change that undo should take back
    void changed();                  // call after every change: the new sound follows within moments
    template <class F> void forEachNote(F f) {
        for (auto &c : doc)
            if (c.take->ready())
                for (int i = 0; i < (int)c.notes.size(); ++i)
                    f(c, i);
    }
    int selected();
    // These work on the selected notes, or on all of them if none are.
    void tune();
    void tighten();
    juce::String detectKey(); // sets Key and Scale from the notes that were sung; returns what it found
    void undo() { travel(undos, redos); }
    void redo() { travel(redos, undos); }
    bool canUndo() const { return !undos.empty(); }
    bool canRedo() const { return !redos.empty(); }
    int version() const { return docVersion; } // goes up with every change
    juce::CriticalSection docLock;             // held while doc is swapped by the host

    // ---- What the window shows
    struct Clock {
        std::atomic<double> seconds{0}, bpm{120}, beatAtZero{0};
        std::atomic<double> heard{-1}; // the moment of the song that is sounding; -1 = none
        std::atomic<int> num{4}, den{4};
        std::atomic<bool> playing{false};
        double beat(double sec) const { return beatAtZero + sec * bpm / 60; }
        double time(double beat) const { return (beat - beatAtZero) * 60 / bpm; }
    } clock;
    juce::String takeMessage() { return std::exchange(message, {}); }
    double capturedBpm = 0;                // the tempo when the notes were captured; 0 = none yet
    void audition(double from, double to); // plays a stretch of the song once, while the DAW is stopped
    void stopAudition() { audition(0, 0); }
    bool settled() const; // nothing is being worked out
    void settle();        // waits until then. Message thread

    static juce::File takeDir();
    juce::File folder = takeDir(); // tests use another one

private:
    // What the audio thread plays: the finished sound of every clip.
    struct Playable {
        struct Part {
            std::shared_ptr<Take> take; // keeps what the segments came from
            juce::int64 start;
            std::vector<std::pair<juce::int64, juce::int64>> keep;
            pitched::Segments segments;
            void read(int channel, juce::int64 from, int n, float *to) const;
        };
        std::vector<Part> parts;
        int version = 0;
    };
    struct Moment {
        Doc doc;
        double bpm;
    };
    void run() override;
    void handleAsyncUpdate() override;
    void remember(std::vector<Moment> &);
    void travel(std::vector<Moment> &from, std::vector<Moment> &to);
    void place(Clip); // puts a new capture on the timeline
    void renderNow(const Doc &, int version);
    void finishCapture();
    bool loadTake(Take &) const;
    bool saveTake(Take &) const;
    void record(const juce::AudioBuffer<float> &, double seconds, bool playing);
    void play(juce::AudioBuffer<float> &, double seconds, bool playing);
    void mixIn(juce::AudioBuffer<float> &, const Playable &, double seconds, float *to[2], float *mask);

    std::vector<Moment> undos, redos;
    std::atomic<int> docVersion{0};
    juce::String message;

    // Handed to the worker, and back.
    juce::CriticalSection jobLock;
    Doc job;
    int jobVersion = 0;
    bool jobWaiting = false;
    std::unique_ptr<Clip> arrived;
    double arrivedBpm = 0;
    juce::String arrivedMessage;
    std::atomic<bool> busy{false}, takesLoaded{false};
    std::map<Take *, pitched::Renderer> renderers;

    // Recording: the audio thread writes to a ring, the worker empties it.
    std::atomic<Capture> stage{Capture::idle};
    std::atomic<bool> stopping{false};
    std::atomic<float> captured{0};
    juce::AbstractFifo fifo{1};
    juce::AudioBuffer<float> ring;
    std::vector<std::vector<float>> recording;
    double captureFrom = 0, expected = 0, recordRate = 48000;
    std::atomic<juce::uint32> lastBlock{0};

    juce::SpinLock playLock; // the worker only holds it to swap two pointers
    std::shared_ptr<const Playable> current, previous;
    float fade = 1;
    std::array<std::vector<float>, 2> wet, old;
    std::vector<float> mask, oldMask;
    float mix = 0;       // how much of the edited sound is heard, moving smoothly
    double follows = -1; // where the next block should start

    std::atomic<double> auditionFrom{0}, auditionTo{0};
    std::atomic<int> auditionVersion{-1}; // what to wait for; -1 = nothing asked
    double auditionAt = 0, auditionEnd = -1;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PitchEditorProcessor)
};
