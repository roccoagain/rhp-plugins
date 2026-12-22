#include "PluginProcessor.h"
#include "PluginEditor.h"
using pitched::Note;

juce::StringArray keyNames() { return {dsp::keyNames.data(), (int)dsp::keyNames.size()}; }
juce::StringArray scaleNames() {
    juce::StringArray n{"All 12 notes"};
    for (auto &s : dsp::scales)
        n.add(s.name);
    return n;
}
juce::StringArray gridNames() { return {"1/4", "1/8", "1/8 triplet", "1/16", "1/16 triplet", "1/32"}; }
double gridBeats(int choice) {
    static constexpr double beats[]{1, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125};
    return beats[std::clamp(choice, 0, 5)];
}

static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto percent = [&l](const char *id, const char *name) {
        l.add(std::make_unique<AudioParameterFloat>(ParameterID(id, 1), name, NormalisableRange<float>(0, 100, 1),
                                                    100.f,
                                                    AudioParameterFloatAttributes().withStringFromValueFunction(
                                                        [](float v, int) { return String(roundToInt(v)) + " %"; })));
    };
    l.add(std::make_unique<AudioParameterChoice>(ParameterID("key", 1), "Key", keyNames(), 0));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID("scale", 1), "Scale", scaleNames(), 0));
    percent("tune", "Tune strength");
    l.add(std::make_unique<AudioParameterChoice>(ParameterID("grid", 1), "Grid", gridNames(), 3));
    percent("tighten", "Timing strength");
    l.add(std::make_unique<AudioParameterBool>(ParameterID("bypass", 1), "Original", false));
    return l;
}

PitchEditorProcessor::PitchEditorProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo())
                         .withOutput("Output", juce::AudioChannelSet::stereo())),
      Thread("Pitch Editor"), state(*this, nullptr, "PITCHEDITOR", layout()) {
    pitched::Reader::get(); // built here, not on the audio thread
    startThread(Priority::normal);
}
PitchEditorProcessor::~PitchEditorProcessor() {
    cancelPendingUpdate();
    stopThread(10000);
}
bool PitchEditorProcessor::isBusesLayoutSupported(const BusesLayout &l) const {
    const auto in = l.getMainInputChannelSet();
    return in == l.getMainOutputChannelSet() &&
           (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}
void PitchEditorProcessor::set(const char *id, float v) {
    auto *q = state.getParameter(id);
    q->beginChangeGesture();
    q->setValueNotifyingHost(q->convertTo0to1(v));
    q->endChangeGesture();
}
juce::AudioProcessorEditor *PitchEditorProcessor::createEditor() { return new PitchEditorEditor(*this); }

// ============================================================ Audio thread
void PitchEditorProcessor::prepareToPlay(double, int block) {
    if (stage == Capture::recording)
        stopCapture();
    for (auto *set : {&wet, &old})
        for (auto &v : *set)
            v.assign((size_t)std::max(block, 64), 0.f);
    mask.assign((size_t)std::max(block, 64), 0.f);
    oldMask = mask;
    mix = 0;
    setLatencySamples(0);
}

void PitchEditorProcessor::Playable::Part::read(int channel, juce::int64 from, int n, float *to) const {
    std::fill(to, to + n, 0.f);
    auto s = std::upper_bound(segments.begin(), segments.end(), from,
                              [](juce::int64 t, const pitched::Segment &q) { return t < q.at; });
    if (s != segments.begin())
        --s;
    for (; s != segments.end() && s->at < from + n; ++s) {
        const auto &a = *s->audio;
        if (a.empty())
            continue;
        const auto &x = a[std::min((size_t)channel, a.size() - 1)];
        const auto lo = std::max(from, s->at), hi = std::min(from + n, s->at + s->length());
        for (auto t = lo; t < hi; ++t)
            to[t - from] = x[(size_t)(t - s->at)];
    }
}

// The edited sound for a stretch of the song, and a mask that is 1 where there is any.
void PitchEditorProcessor::mixIn(juce::AudioBuffer<float> &b, const Playable &play, double seconds, float *to[2],
                                 float *where) {
    const int n = b.getNumSamples(), chans = b.getNumChannels();
    std::fill(where, where + n, 0.f);
    for (int c = 0; c < chans; ++c)
        std::fill(to[c], to[c] + n, 0.f);
    constexpr int chunk = 256;
    float temp[chunk * 4 + 80];
    for (auto &part : play.parts) {
        const double ratio = part.take->rate / getSampleRate(), first = seconds * part.take->rate - (double)part.start;
        const bool same = std::abs(ratio - 1) < 1e-9;
        for (auto &k : part.keep) {
            const int from = (int)std::clamp(std::ceil(((double)k.first - first) / ratio - 1e-3), 0.0, (double)n),
                      upTo = (int)std::clamp(std::ceil(((double)k.second - first) / ratio - 1e-3), 0.0, (double)n);
            // Fades to and from the track inside the captured part, where both have sound.
            const double ramp = 0.003 * getSampleRate(), start = ((double)k.first - first) / ratio,
                         end = ((double)k.second - first) / ratio;
            for (int i = from; i < upTo; ++i)
                where[i] = (float)std::clamp(std::min(i - start, end - i) / ramp, 0.0, 1.0);
            for (int c = 0; c < chans && upTo > from; ++c) {
                if (same) {
                    part.read(c, std::llround(first) + from, upTo - from, to[c] + from);
                    continue;
                }
                for (int i = from; i < upTo; i += chunk) { // the song runs at another rate than the take
                    const int m = std::min(chunk, upTo - i);
                    const double t0 = first + i * ratio;
                    const auto base = (juce::int64)std::floor(t0) - 20;
                    const int need = std::min((int)std::size(temp), (int)(m * ratio) + 44);
                    part.read(c, base, need, temp);
                    for (int j = 0; j < m; ++j)
                        to[c][i + j] = pitched::Reader::get().at(t0 + j * ratio - (double)base, [&](juce::int64 t) {
                            return t >= 0 && t < need ? temp[t] : 0.f;
                        });
                }
            }
        }
    }
}

void PitchEditorProcessor::processBlock(juce::AudioBuffer<float> &b, juce::MidiBuffer &) {
    const juce::ScopedNoDenormals noDenormals;
    const double rate = getSampleRate();
    double seconds = clock.seconds;
    bool playing = false;
    if (auto *head = getPlayHead())
        if (const auto pos = head->getPosition()) {
            playing = pos->getIsPlaying();
            const double bpm = pos->getBpm().orFallback(120);
            if (const auto t = pos->getTimeInSamples())
                seconds = (double)*t / rate;
            else if (const auto q = pos->getPpqPosition())
                seconds = *q * 60 / bpm;
            clock.bpm = bpm;
            if (const auto q = pos->getPpqPosition())
                clock.beatAtZero = *q - seconds * bpm / 60;
            if (const auto s = pos->getTimeSignature()) {
                clock.num = std::max(1, s->numerator);
                clock.den = std::max(1, s->denominator);
            }
        }
    clock.seconds = seconds;
    clock.playing = playing;
    lastBlock = juce::Time::getMillisecondCounter();
    record(b, seconds, playing);

    // An offline bounce must not start before the notes are ready.
    if (isNonRealtime() && stage == Capture::idle)
        for (int i = 0; i < 60000 && !settled(); ++i)
            juce::Thread::sleep(1);

    // In pieces, in case a host sends more than it said it would.
    for (int i = 0; i < b.getNumSamples() && !mask.empty();) {
        const int n = std::min((int)mask.size(), b.getNumSamples() - i);
        juce::AudioBuffer<float> piece(b.getArrayOfWritePointers(), std::min(2, b.getNumChannels()), i, n);
        play(piece, seconds + i / rate, playing);
        i += n;
    }
}
void PitchEditorProcessor::play(juce::AudioBuffer<float> &b, double seconds, bool playing) {
    const double rate = getSampleRate();
    const int n = b.getNumSamples(), chans = b.getNumChannels();
    const juce::SpinLock::ScopedLockType lock(playLock);
    bool auditioning = false;
    if (playing)
        auditionEnd = -1;
    if (const int v = auditionVersion; v >= 0 && current && current->version >= v) {
        auditionAt = auditionFrom;
        auditionEnd = playing ? -1 : auditionTo.load();
        auditionVersion = -1;
        mix = 0;
    }
    if (!playing && auditionEnd > auditionAt) {
        auditioning = true;
        seconds = auditionAt;
        auditionAt += n / rate;
    }
    clock.heard = playing || auditioning ? seconds : -1;
    const bool jumped = std::abs(seconds - follows) > 0.002; // the song was moved: nothing to fade from
    follows = seconds + n / rate;
    const bool on = current && (playing || auditioning) && stage != Capture::recording && value("bypass") < 0.5f;
    if (!on && mix <= 0)
        return;
    float *to[2]{wet[0].data(), wet[1].data()};
    if (on)
        mixIn(b, *current, seconds, to, mask.data());
    else {
        // Fade out over whatever was playing.
        std::fill(mask.begin(), mask.end(), 0.f);
        if (current)
            mixIn(b, *current, seconds, to, oldMask.data());
    }
    if (on && fade < 1 && previous) { // the notes were just changed: cross over from how they were
        float *was[2]{old[0].data(), old[1].data()};
        mixIn(b, *previous, seconds, was, oldMask.data());
        const auto step = (float)(1 / (0.01 * rate));
        for (int i = 0; i < n; ++i) {
            for (int c = 0; c < chans; ++c)
                if (oldMask[(size_t)i] > 0)
                    to[c][i] = was[c][i] + (to[c][i] - was[c][i]) * fade;
            fade = std::min(1.f, fade + step);
        }
    }
    if (jumped && playing) {
        mix = mask[0];
        fade = 1;
    }
    const auto step = (float)(1 / (0.003 * rate));
    for (int i = 0; i < n; ++i) {
        float goal = mask[(size_t)i];
        if (auditioning && seconds + (double)i / rate > auditionEnd - 0.004)
            goal = 0;
        mix = std::clamp(goal, mix - step, mix + step);
        for (int c = 0; c < chans; ++c) {
            auto *x = b.getWritePointer(c);
            x[i] = mix >= 1 ? to[c][i] : x[i] * (1 - mix) + to[c][i] * mix;
        }
    }
}

void PitchEditorProcessor::audition(double from, double to) {
    auditionFrom = std::max(0.0, from);
    auditionTo = to;
    auditionVersion = docVersion.load();
}

// ============================================================ Capture
void PitchEditorProcessor::startCapture() {
    if (stage != Capture::idle)
        return;
    captured = 0;
    stopping = false;
    recordRate = getSampleRate() > 0 ? getSampleRate() : 48000;
    ring.setSize(2, (int)(recordRate * 10));
    fifo.setTotalSize(ring.getNumSamples());
    fifo.reset();
    recording.assign(2, {});
    stage = Capture::armed;
}
void PitchEditorProcessor::stopCapture() {
    auto was = Capture::armed;
    if (!stage.compare_exchange_strong(was, Capture::idle))
        stopping = true;
}
void PitchEditorProcessor::record(const juce::AudioBuffer<float> &b, double seconds, bool playing) {
    const int n = b.getNumSamples();
    if (stage == Capture::armed && playing) {
        captureFrom = expected = seconds;
        auto was = Capture::armed;
        stage.compare_exchange_strong(was, Capture::recording);
    }
    if (stage != Capture::recording || stopping)
        return;
    // The transport stopped, or went round a loop.
    if (!playing || std::abs(seconds - expected) > 0.02) {
        stopping = true;
        return;
    }
    while (isNonRealtime() && fifo.getFreeSpace() < n && !threadShouldExit())
        juce::Thread::sleep(1);
    if (fifo.getFreeSpace() < n) {
        stopping = true;
        return;
    }
    int a0, n0, a1, n1;
    fifo.prepareToWrite(n, a0, n0, a1, n1);
    for (int c = 0; c < 2; ++c) {
        const int from = std::min(c, b.getNumChannels() - 1);
        ring.copyFrom(c, a0, b, from, 0, n0);
        if (n1 > 0)
            ring.copyFrom(c, a1, b, from, n0, n1);
    }
    fifo.finishedWrite(n0 + n1);
    expected = seconds + n / getSampleRate();
    captured = (float)(expected - captureFrom);
}

// ============================================================ Worker
void PitchEditorProcessor::run() {
    while (!threadShouldExit()) {
        if (stage == Capture::recording) {
            const bool last = stopping || juce::Time::getMillisecondCounter() - lastBlock > 1000;
            if (last)
                stopping = true;
            const int ready = fifo.getNumReady();
            int a0, n0, a1, n1;
            fifo.prepareToRead(ready, a0, n0, a1, n1);
            for (int c = 0; c < 2; ++c)
                for (auto [at, n] : {std::pair{a0, n0}, std::pair{a1, n1}})
                    recording[(size_t)c].insert(recording[(size_t)c].end(), ring.getReadPointer(c, at),
                                                ring.getReadPointer(c, at) + n);
            fifo.finishedRead(n0 + n1);
            if (last && ready == 0) {
                stage = Capture::analysing;
                finishCapture();
                triggerAsyncUpdate();
            }
        }
        Doc todo;
        int version = 0;
        {
            const juce::ScopedLock sl(jobLock);
            if (jobWaiting) {
                busy = true;
                todo = std::move(job);
                version = jobVersion;
                jobWaiting = false;
            }
        }
        if (busy) {
            renderNow(todo, version);
            busy = false;
        }
        wait(stage == Capture::recording ? 5 : jobWaiting ? 0 : 20);
    }
}

void PitchEditorProcessor::finishCapture() {
    auto clip = std::make_unique<Clip>();
    juce::String text;
    auto take = std::make_shared<Take>();
    take->rate = recordRate;
    take->audio = std::move(recording);
    if (take->audio[0] == take->audio[1])
        take->audio.resize(1);
    const auto length = (juce::int64)take->audio[0].size();
    float peak = 0;
    for (auto &c : take->audio)
        for (float &v : c) {
            if (!std::isfinite(v))
                v = 0;
            peak = std::max(peak, std::abs(v));
        }
    if (length < (juce::int64)(recordRate * 0.1))
        text = "That was too short to use. Press Capture, play the vocal, and stop at its end.";
    else if (peak < 0.001f)
        text = "Only silence came in. Is the vocal on this track, and does it play here?";
    if (text.isNotEmpty())
        clip.reset();
    else {
        take->an = pitched::Analyser::run(take->audio, take->rate);
        take->file = juce::Time::getCurrentTime().formatted("%Y-%m-%d %H%M%S ") +
                     juce::String::toHexString(juce::Random::getSystemRandom().nextInt()).paddedLeft('0', 8);
        const bool saved = saveTake(*take);
        take->state = 1;
        clip->take = take;
        clip->start = std::llround(captureFrom * take->rate);
        clip->keep = {{0, length}};
        clip->notes = take->an.notes;
        const auto found = std::count_if(clip->notes.begin(), clip->notes.end(), [](auto &n) { return n.pitched; });
        text = !saved       ? "The recording could not be saved to disk, so it will be gone when you close the project."
               : found == 0 ? "No sung notes were found. This works on one voice or instrument at a time."
                            : "Found " + juce::String(found) + " notes. Drag one up or down to change it.";
    }
    const juce::ScopedLock sl(jobLock);
    arrived = std::move(clip);
    arrivedBpm = clock.bpm;
    arrivedMessage = text;
}
void PitchEditorProcessor::handleAsyncUpdate() {
    std::unique_ptr<Clip> clip;
    {
        const juce::ScopedLock sl(jobLock);
        clip = std::move(arrived);
        message = std::exchange(arrivedMessage, {});
    }
    if (clip) {
        edit();
        capturedBpm = arrivedBpm;
        place(std::move(*clip));
        changed();
    }
    if (stage == Capture::analysing)
        stage = Capture::idle;
}

// A new capture replaces whatever was in its place; the rest of older ones keeps playing.
void PitchEditorProcessor::place(Clip clip) {
    const juce::ScopedLock sl(docLock);
    const double from = clip.seconds(0), to = clip.seconds((double)clip.keep[0].second);
    for (auto &c : doc) {
        const auto a = (juce::int64)std::llround(c.samples(from)), b = (juce::int64)std::llround(c.samples(to));
        std::vector<std::pair<juce::int64, juce::int64>> left;
        for (auto k : c.keep) {
            if (k.first < a)
                left.push_back({k.first, std::min(k.second, a)});
            if (k.second > b)
                left.push_back({std::max(k.first, b), k.second});
        }
        c.keep = left;
        for (auto &n : c.notes)
            n.selected = false;
    }
    std::erase_if(doc, [](auto &c) { return c.keep.empty(); });
    doc.push_back(std::move(clip));
    std::sort(doc.begin(), doc.end(), [](auto &a, auto &b) { return a.seconds(0) < b.seconds(0); });
}

void PitchEditorProcessor::renderNow(const Doc &d, int version) {
    auto play = std::make_shared<Playable>();
    play->version = version;
    std::map<Take *, pitched::Renderer> used;
    for (auto &c : d) {
        auto &t = *c.take;
        if (!t.ready() && !t.missing())
            t.state = loadTake(t) ? 1 : 2;
        if (!t.ready())
            continue;
        auto notes = c.notes;
        for (auto &n : notes)
            if (!n.slow)
                n.slow = pitched::slowOf(t.an, n);
        auto &r = used[&t] = std::move(renderers[&t]);
        play->parts.push_back({c.take, c.start, c.keep, r.render(t.audio, t.an, notes)});
        if (threadShouldExit())
            return;
    }
    renderers = std::move(used);
    std::shared_ptr<const Playable> done = std::move(play), gone;
    const juce::SpinLock::ScopedLockType lock(playLock);
    gone = std::move(previous);
    previous = std::move(current);
    current = std::move(done);
    fade = 0;
}

// ============================================================ Takes on disk
juce::File PitchEditorProcessor::takeDir() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Application Support/Pitch Editor/Takes");
}
bool PitchEditorProcessor::saveTake(Take &t) const {
    folder.createDirectory();
    const int n = (int)t.audio[0].size(), chans = (int)t.audio.size();
    juce::AudioBuffer<float> b(chans, n);
    for (int c = 0; c < chans; ++c)
        b.copyFrom(c, 0, t.audio[(size_t)c].data(), n);
    const bool loud = b.getMagnitude(0, n) >= 1.f; // FLAC cannot hold anything over 0 dB
    t.file += loud ? ".wav" : ".flac";
    const auto f = folder.getChildFile(t.file);
    std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream>(f);
    using O = juce::AudioFormatWriterOptions;
    const auto opt = O().withSampleRate(t.rate).withNumChannels(chans).withBitsPerSample(loud ? 32 : 24);
    std::unique_ptr<juce::AudioFormatWriter> w;
    if (loud)
        w = juce::WavAudioFormat().createWriterFor(os, opt.withSampleFormat(O::SampleFormat::floatingPoint));
    else
        w = juce::FlacAudioFormat().createWriterFor(os, opt);
    return w != nullptr && w->writeFromAudioSampleBuffer(b, 0, n);
}
bool PitchEditorProcessor::loadTake(Take &t) const {
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const auto f = folder.getChildFile(t.file);
    std::unique_ptr<juce::AudioFormatReader> r(f.existsAsFile() ? formats.createReaderFor(f) : nullptr);
    if (!r || r->lengthInSamples <= 0)
        return false;
    juce::AudioBuffer<float> b((int)r->numChannels, (int)r->lengthInSamples);
    if (!r->read(&b, 0, b.getNumSamples(), 0, true, true))
        return false;
    t.audio.clear();
    for (int c = 0; c < b.getNumChannels(); ++c)
        t.audio.emplace_back(b.getReadPointer(c), b.getReadPointer(c) + b.getNumSamples());
    t.rate = r->sampleRate;
    t.an = pitched::Analyser::run(t.audio, t.rate);
    return true;
}

// ============================================================ Editing
void PitchEditorProcessor::changed() {
    const juce::ScopedLock dl(docLock);
    const juce::ScopedLock sl(jobLock);
    job = doc;
    jobVersion = ++docVersion;
    jobWaiting = true;
    notify();
}
bool PitchEditorProcessor::settled() const {
    const juce::ScopedLock sl(jobLock);
    return !jobWaiting && !busy;
}
void PitchEditorProcessor::settle() {
    while (!settled() || stage == Capture::analysing || (stage == Capture::recording && stopping)) {
        juce::Thread::sleep(1);
        handleUpdateNowIfNeeded();
    }
}
void PitchEditorProcessor::remember(std::vector<Moment> &to) {
    to.push_back({doc, capturedBpm});
    if (&to == &undos)
        redos.clear();
    if (to.size() > 200)
        to.erase(to.begin());
}
void PitchEditorProcessor::travel(std::vector<Moment> &from, std::vector<Moment> &to) {
    if (from.empty())
        return;
    auto m = std::move(from.back());
    from.pop_back();
    to.push_back({doc, capturedBpm});
    {
        const juce::ScopedLock sl(docLock);
        doc = std::move(m.doc);
        capturedBpm = m.bpm;
    }
    changed();
}
int PitchEditorProcessor::selected() {
    int n = 0;
    forEachNote([&](Clip &c, int i) { n += c.notes[(size_t)i].selected ? 1 : 0; });
    return n;
}
void PitchEditorProcessor::tune() {
    edit();
    const bool all = selected() == 0;
    const int key = juce::roundToInt(value("key")), scale = juce::roundToInt(value("scale")) - 1;
    const float strength = value("tune") / 100;
    forEachNote([&](Clip &c, int i) {
        auto &n = c.notes[(size_t)i];
        if (n.pitched && (all || n.selected)) {
            const float to = scale < 0 ? std::round(n.pitch) : pitched::nearestInKey(n.pitch, key, scale);
            n.pitch += (to - n.pitch) * strength;
        }
    });
    changed();
}
void PitchEditorProcessor::tighten() {
    edit();
    const bool all = selected() == 0;
    const double step = gridBeats(juce::roundToInt(value("grid")));
    for (auto &c : doc)
        if (c.take->ready())
            pitched::Editor{c.take->an, c.notes}.quantise(
                value("tighten") / 100, [&](int i) { return all || c.notes[(size_t)i].selected; },
                [&](double t) { return c.samples(clock.time(std::round(clock.beat(c.seconds(t)) / step) * step)); });
    changed();
}
juce::String PitchEditorProcessor::detectKey() {
    std::array<float, 12> sung{};
    float total = 0;
    forEachNote([&](Clip &c, int i) {
        const auto &n = c.notes[(size_t)i];
        if (!n.pitched)
            return;
        const auto length = (float)((double)(n.b - n.a) / c.take->rate);
        sung[(size_t)(((int)std::lround(n.centre) % 12 + 12) % 12)] += length;
        total += length;
    });
    if (total < 1)
        return {};
    const auto [key, scale] = dsp::findKey(sung);
    set("key", (float)key);
    set("scale", (float)scale + 1);
    return juce::String(dsp::keyNames[(size_t)key]) + (scale ? " minor" : " major");
}

// ============================================================ Saving
void PitchEditorProcessor::getStateInformation(juce::MemoryBlock &to) {
    juce::ValueTree root("PITCHEDITORSTATE");
    root.appendChild(state.copyState(), nullptr);
    const juce::ScopedLock sl(docLock);
    root.setProperty("bpm", capturedBpm, nullptr);
    root.setProperty("clockBpm", clock.bpm.load(), nullptr);
    root.setProperty("beatAtZero", clock.beatAtZero.load(), nullptr);
    root.setProperty("num", clock.num.load(), nullptr);
    root.setProperty("den", clock.den.load(), nullptr);
    for (auto &c : doc) {
        juce::ValueTree t("CLIP");
        t.setProperty("file", c.take->file, nullptr);
        t.setProperty("rate", c.take->rate, nullptr);
        t.setProperty("start", c.start, nullptr);
        for (auto &k : c.keep)
            t.appendChild({"KEEP", {{"a", k.first}, {"b", k.second}}}, nullptr);
        juce::MemoryOutputStream o;
        for (auto &n : c.notes) {
            for (auto v : {n.a, n.b, n.voice, n.from, n.to})
                o.writeInt64(v);
            for (float v : {n.centre, n.pitch, n.vibrato, n.drift, n.formant, n.gain, n.esses})
                o.writeFloat(v);
            o.writeBool(n.pitched);
            o.writeBool(n.muted);
        }
        t.setProperty("notes", o.getMemoryBlock(), nullptr);
        root.appendChild(t, nullptr);
    }
    juce::MemoryOutputStream o(to, false);
    root.writeToStream(o);
}
void PitchEditorProcessor::setStateInformation(const void *data, int size) {
    const auto root = juce::ValueTree::readFromData(data, (size_t)size);
    if (!root.hasType("PITCHEDITORSTATE"))
        return;
    if (const auto s = root.getChildWithName(state.state.getType()); s.isValid())
        state.replaceState(s.createCopy());
    Doc d;
    for (const auto &t : root) {
        if (!t.hasType("CLIP"))
            continue;
        Clip c;
        const juce::String file = t["file"];
        const juce::ScopedLock sl(docLock);
        for (auto &have : doc) // the same take as now: no need to load it again
            if (have.take->file == file && !have.take->missing())
                c.take = have.take;
        if (!c.take) {
            c.take = std::make_shared<Take>();
            c.take->file = file;
            c.take->rate = t["rate"];
        }
        c.start = t["start"];
        for (const auto &k : t)
            c.keep.push_back({k["a"], k["b"]});
        if (auto *raw = t["notes"].getBinaryData()) {
            juce::MemoryInputStream in(*raw, false);
            while (in.getNumBytesRemaining() >= 70) {
                Note n;
                for (auto *v : {&n.a, &n.b, &n.voice, &n.from, &n.to})
                    *v = in.readInt64();
                for (auto *v : {&n.centre, &n.pitch, &n.vibrato, &n.drift, &n.formant, &n.gain, &n.esses})
                    *v = in.readFloat();
                n.pitched = in.readBool();
                n.muted = in.readBool();
                c.notes.push_back(n);
            }
        }
        if (c.take->rate > 0)
            d.push_back(std::move(c));
    }
    {
        const juce::ScopedLock sl(docLock);
        doc = std::move(d);
        capturedBpm = root["bpm"];
        clock.bpm = juce::jlimit(20.0, 999.0, (double)root.getProperty("clockBpm", 120));
        clock.beatAtZero = root["beatAtZero"];
        clock.num = juce::jlimit(1, 32, (int)root.getProperty("num", 4));
        clock.den = juce::jlimit(1, 32, (int)root.getProperty("den", 4));
    }
    changed();
}

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new PitchEditorProcessor(); }
