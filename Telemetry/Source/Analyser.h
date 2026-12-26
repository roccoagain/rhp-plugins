#pragma once
#include <atomic>
#include <juce_dsp/juce_dsp.h>
#include <numeric>

// Works out the key and tempo of whatever is playing. The audio thread only drops sound into a queue with push(); a
// background thread calls work(), which does everything else. The window reads the atomics.
// The readings are moving averages over the last several seconds, so they follow the music by themselves.
class Analyser {
public:
    // The readings. key: 0 = C to 11 = B, or -1 when there is none. bpm: 0 when there is none.
    std::atomic<int> key{-1};
    std::atomic<bool> minor{false};
    std::atomic<int> runnerUp{-1}; // the next best key when it is nearly as likely, + 12 for minor, or -1
    std::atomic<float> bpm{0};
    std::atomic<float> keySure{0}, bpmSure{0};  // 0..1
    std::atomic<float> heard{0};                // seconds of sound since the last long silence
    std::array<std::atomic<float>, 12> notes{}; // how much of each note there is, loudest = 1
    // How hard the sound hit i steps ago, 0..1, or 0 where nothing hit. There are 100 steps in a second.
    float hit(int i) const { return hits[(size_t)((hitAt - 1 - i + 2 * hitsKept) % hitsKept)]; }
    static constexpr int hitsKept = 256;
    static constexpr float keyWait = 1.5f, bpmWait = 3; // seconds of sound needed before the first reading

    void prepare(double sampleRate) {
        const juce::ScopedLock hold(lock);
        rate = sampleRate;
        queue.setTotalSize((int)(rate * 4));
        waiting.assign((size_t)queue.getTotalSize(), 0.f);
        // Everything below runs near 44.1 or 48 kHz, whatever the host uses.
        const int fold = std::max(1, juce::roundToInt(rate / 48000));
        first.prepare(fold);
        second.prepare(4);
        hop = juce::roundToInt(rate / fold / 100);
        frameRate = rate / fold / hop;
        lowRate = rate / fold / 4;
        keyHop = juce::roundToInt(lowRate / 5);
        for (int i = 0; i < beatSize; ++i)
            beatWindow[(size_t)i] = hann(i, beatSize);
        for (int i = 0; i < keySize; ++i)
            keyWindow[(size_t)i] = hann(i, keySize);
        for (int b = 0; b <= bands; ++b)
            edge[(size_t)b] =
                juce::jlimit(1, beatSize / 2 - 1,
                             juce::roundToInt(30 * std::pow(500.0, (double)b / bands) * beatSize * fold / rate));
        clear();
    }
    // Audio thread. right may be null. Never waits: if the queue is full, the sound is skipped.
    void push(const float *left, const float *right, int n) {
        const auto w = queue.write(n);
        int i = 0;
        w.forEach([&](int at) {
            const float x = right ? 0.5f * (left[i] + right[i]) : left[i];
            waiting[(size_t)at] = std::isfinite(x) ? juce::jlimit(-16.f, 16.f, x) : 0.f;
            ++i;
        });
    }
    // Any thread but the audio thread.
    void work() {
        const juce::ScopedLock hold(lock);
        if (rate <= 0)
            return;
        queue.read(queue.getNumReady()).forEach([&](int at) {
            float x = waiting[(size_t)at];
            if (first.tick(x))
                sample(x);
        });
    }

private:
    static constexpr int beatSize = 2048, keySize = 8192, bands = 40, history = 4096;
    static constexpr float quiet = 0.0005f; // -66 dB counts as silence
    // Seconds. Shorter follows a change sooner but flickers more: measure with "follow" before changing these.
    static constexpr double keyMemory = 10, beatMemory = 12;
    static constexpr float faintest = 2; // a smaller rise than this is not a hit
    static float hann(int i, int n) {
        return 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * (float)i / (float)n);
    }

    // Low-pass, then keep one sample in every "by".
    struct Fold {
        int by = 1, at = 0, count = 0;
        std::vector<float> taps, past;
        void prepare(int amount) {
            by = amount;
            const int n = by * 24 + 1;
            taps.resize((size_t)n);
            float sum = 0;
            for (int i = 0; i < n; ++i) {
                const double x = (i - n / 2) * 0.85 / by * juce::MathConstants<double>::pi;
                taps[(size_t)i] = (float)(std::abs(x) < 1e-9 ? 1 : std::sin(x) / x) * hann(i + 1, n + 1);
                sum += taps[(size_t)i];
            }
            for (auto &t : taps)
                t /= sum;
            reset();
        }
        void reset() {
            past.assign(taps.size(), 0.f);
            at = count = 0;
        }
        bool tick(float &x) {
            if (by == 1)
                return true;
            past[(size_t)at] = x;
            at = (at + 1) % (int)past.size();
            if (++count < by)
                return false;
            count = 0;
            const size_t head = past.size() - (size_t)at;
            x = std::inner_product(past.begin() + at, past.end(), taps.begin(), 0.f);
            x = std::inner_product(past.begin(), past.begin() + at, taps.begin() + (std::ptrdiff_t)head, x);
            return true;
        }
    };

    void clear() {
        first.reset();
        second.reset();
        beatPast.fill(0);
        keyPast.fill(0);
        lastBands.fill(0);
        onsets.fill(0);
        chroma.fill(0);
        for (auto &n : notes)
            n = 0;
        for (auto &h : hits)
            h = 0;
        hardest = 0;
        beatAt = beatCount = keyAt = keyCount = onsetAt = onsetCount = 0;
        tuneX = tuneY = 0;
        soundFrames = silentFrames = strength = 0;
        peak = 0;
        key = runnerUp = -1;
        minor = false;
        bpm = keySure = bpmSure = heard = 0;
    }
    void sample(float x) {
        peak = std::max(peak, std::abs(x));
        beatPast[(size_t)beatAt] = x;
        beatAt = (beatAt + 1) % beatSize;
        float low = x;
        if (second.tick(low)) {
            keyPast[(size_t)keyAt] = low;
            keyAt = (keyAt + 1) % keySize;
            if (++keyCount >= keyHop) {
                keyCount = 0;
                if (silentFrames == 0 && soundFrames > 0)
                    keyFrame();
            }
        }
        if (++beatCount >= hop) {
            beatCount = 0;
            const bool sound = peak > quiet;
            peak = 0;
            if (sound) {
                // After a long gap it is probably something else, so start again.
                if (silentFrames > 4 * frameRate)
                    clear();
                silentFrames = 0;
                ++soundFrames;
                heard = (float)(soundFrames / frameRate);
            } else {
                ++silentFrames;
            }
            if (soundFrames > 0 && silentFrames < 4 * frameRate)
                beatFrame();
        }
    }

    // ---------------------------------------------------------------- Tempo
    // How much louder each band just got, summed: high at every hit and note start.
    void beatFrame() {
        for (int i = 0; i < beatSize; ++i)
            work1[(size_t)i] = beatPast[(size_t)((beatAt + i) % beatSize)] * beatWindow[(size_t)i];
        std::fill(work1.begin() + beatSize, work1.end(), 0.f);
        beatFft.performFrequencyOnlyForwardTransform(work1.data(), true);
        float rise = 0;
        for (int b = 0; b < bands; ++b) {
            const int from = edge[(size_t)b], to = std::max(from + 1, edge[(size_t)b + 1]);
            float sum = 0;
            for (int k = from; k < to; ++k)
                sum += work1[(size_t)k];
            const float level = std::log1p(sum / (float)(to - from));
            rise += std::max(0.f, level - lastBands[(size_t)b]);
            lastBands[(size_t)b] = level;
        }
        onsets[(size_t)onsetAt] = onsetCount == 0 ? 0 : rise;
        onsetAt = (onsetAt + 1) % history;
        onsetCount = std::min(onsetCount + 1, history);
        findHit();
        if (++sinceTempo >= (int)frameRate && heard >= bpmWait) {
            sinceTempo = 0;
            findTempo();
        }
    }
    // A hit is a step that rises above all its neighbours and well above the average around it. It takes the steps
    // after it to know, so hits are found 30 ms late.
    void findHit() {
        constexpr int after = 3, around = 40;
        auto ago = [&](int i) { return onsets[(size_t)((onsetAt - 1 - i + history) % history)]; };
        float now = 0;
        if (onsetCount > 2 * after) {
            const int n = std::min(onsetCount, around);
            float mean = 0;
            bool top = true;
            for (int i = 0; i < n; ++i)
                mean += ago(i) / (float)n;
            for (int i = 0; i <= 2 * after; ++i)
                top &= ago(i) <= ago(after);
            // One sound can rise twice, so the next hit has to wait a little.
            for (int i = 0; i < 8; ++i)
                top &= hit(i) <= 0;
            const float over = ago(after) - mean;
            hardest *= 0.998f; // halves in 3.5 s, so quiet parts show too
            if (top && over > std::max(faintest, 0.15f * hardest)) {
                hardest = std::max(hardest, over);
                now = over / hardest;
            }
        }
        hits[(size_t)hitAt.load()] = now;
        hitAt = (hitAt + 1) % hitsKept;
    }
    float likeness(double lag) const { // the autocorrelation between two whole lags
        const int i = (int)lag;
        const float f = (float)(lag - i);
        return i + 1 >= history ? 0 : same[(size_t)i] + f * (same[(size_t)i + 1] - same[(size_t)i]);
    }
    void findTempo() {
        const int n = std::min(onsetCount, (int)(beatMemory * frameRate));
        std::fill(work2.begin(), work2.end(), 0.f);
        // Take away the local average, so only the hits are left.
        const int half = (int)(frameRate * 0.4);
        auto at = [&](int i) { return onsets[(size_t)((onsetAt - n + i + 2 * history) % history)]; };
        double sum = 0;
        for (int i = 0; i < std::min(half, n); ++i)
            sum += at(i);
        for (int i = 0; i < n; ++i) {
            if (i + half < n)
                sum += at(i + half);
            if (i - half - 1 >= 0)
                sum -= at(i - half - 1);
            const int count = std::min(n - 1, i + half) - std::max(0, i - half) + 1;
            work2[(size_t)i] = std::max(0.f, at(i) - (float)(sum / count));
        }
        // Once the beat stops, what is left is too little to measure, so keep the last answer.
        double recent = 0;
        for (int i = n * 2 / 3; i < n; ++i)
            recent += work2[(size_t)i] / (n - n * 2 / 3);
        strength = std::max(recent, strength * 0.97); // falls slowly, so a fade-out does not take it along
        if (bpm > 0 && recent < strength * 0.3)
            return;
        double mean = 0;
        for (int i = 0; i < n; ++i)
            mean += work2[(size_t)i] / n;
        for (int i = 0; i < n; ++i)
            work2[(size_t)i] -= (float)mean;
        tempoFft.performRealOnlyForwardTransform(work2.data(), true);
        for (int k = 0; k <= history; ++k) {
            const float re = work2[(size_t)(2 * k)], im = work2[(size_t)(2 * k + 1)];
            work2[(size_t)(2 * k)] = re * re + im * im;
            work2[(size_t)(2 * k + 1)] = 0;
        }
        tempoFft.performRealOnlyInverseTransform(work2.data());
        if (work2[0] <= 0) {
            bpm = bpmSure = 0;
            return;
        }
        for (int i = 0; i < history; ++i)
            same[(size_t)i] = i < n * 3 / 4 ? work2[(size_t)i] / work2[0] * (float)n / (float)(n - i) : 0.f;

        // A tempo fits if the hits repeat after one beat, two, a bar and two bars. Tempos far from 125 need better
        // proof.
        auto score = [&](double t) {
            const double lag = 60 * frameRate / t, away = std::log2(t / 125) / 0.9;
            const double fit = likeness(lag) + likeness(2 * lag) + 1.5 * likeness(4 * lag) + 1.5 * likeness(8 * lag);
            return fit / 5 * std::exp(-0.5 * away * away);
        };
        double best = 0, bestScore = -1;
        for (double t = 60; t < 200; t *= 1.002)
            if (const double now = score(t); now > bestScore) {
                bestScore = now;
                best = t;
            }
        // Breaks and endings say little about the tempo, so they do not replace one that was clear.
        if (bpm > 0) {
            double still = -1;
            for (double t = bpm * 0.995; t < bpm * 1.005; t *= 1.001)
                still = std::max(still, score(t));
            if (std::abs(best / bpm - 1) > 0.01 && (bestScore < 0.15 || bestScore < still * 1.25)) {
                bpmSure = (float)juce::jlimit(0.0, 1.0, still / 0.4);
                return;
            }
        }
        // Many beats later a small error in tempo is a big one in time, so far repeats give the decimals.
        for (int beats : {8, 16, 32}) {
            const double span = 0.12 / beats, lag = 60 * frameRate / best;
            if (lag * beats * (1 + span) >= n * 0.7)
                break;
            double top = -1, to = best;
            for (int i = -60; i <= 60; ++i) {
                const double t = best * (1 + span * i / 60);
                double fit = 0;
                for (int k = beats / 2; k <= beats; k += beats / 8)
                    fit += likeness(k * 60 * frameRate / t);
                if (fit > top) {
                    top = fit;
                    to = t;
                }
            }
            best = to;
        }
        bpmSure = (float)juce::jlimit(0.0, 1.0, bestScore / 0.4);
        // Noise repeats itself by chance, more so the less there is of it, so little sound needs better proof.
        bpm = bestScore > std::max(0.07, 60.0 / n) ? (float)best : 0.f;
    }

    // ---------------------------------------------------------------- Key
    void keyFrame() {
        for (int i = 0; i < keySize; ++i)
            work3[(size_t)i] = keyPast[(size_t)((keyAt + i) % keySize)] * keyWindow[(size_t)i];
        std::fill(work3.begin() + keySize, work3.end(), 0.f);
        keyFft.performFrequencyOnlyForwardTransform(work3.data(), true);
        // From 28 Hz, because an 808 left out would be heard only as its overtones, a fifth too high.
        const int from = (int)(28 * keySize / lowRate), to = (int)(2000 * keySize / lowRate);
        const float top = *std::max_element(work3.begin() + from, work3.begin() + to);
        if (top < 0.01f)
            return;
        std::array<double, 12> now{};
        const double tune = std::atan2(tuneY, tuneX) / juce::MathConstants<double>::twoPi;
        peaks.clear();
        for (int k = from; k < to; ++k) {
            const float a = work3[(size_t)k - 1], b = work3[(size_t)k], c = work3[(size_t)k + 1];
            // Only peaks well above what surrounds them are notes; the rest is noise and drums.
            if (b < a || b <= c || b < top * 0.01f)
                continue;
            float around = 0;
            for (int j = 4; j <= 10; ++j)
                around += work3[(size_t)std::max(0, k - j)] + work3[(size_t)(k + j)];
            if (b < 3 * around / 14)
                continue;
            const double at = k + 0.5 * (a - c) / (a - 2 * b + c);
            // A peak at 2, 3, 4... times a lower one is probably its overtone, not another note, unless it is far
            // louder.
            double own = 1;
            for (const auto &q : peaks) {
                const double times = at / q.at, whole = std::round(times);
                if (whole >= 2 && whole <= 16 && std::abs(times - whole) < 0.012 * whole)
                    own = std::min(own, juce::jlimit(0.1, 1.0, 0.1 * b / q.size));
            }
            peaks.push_back({at, b});
            const double note = 12 * std::log2(at * lowRate / keySize / 440) + 69, size = (double)b / top;
            const double turn = juce::MathConstants<double>::twoPi * note;
            if (note > 45) { // low notes are too coarse to tune by
                tuneX = tuneX * 0.9999 + size * std::cos(turn);
                tuneY = tuneY * 0.9999 + size * std::sin(turn);
            }
            const double n = note - tune, whole = std::round(n);
            now[(size_t)(((int)whole % 12 + 12) % 12)] +=
                size * own * std::pow(std::cos(juce::MathConstants<double>::pi * (n - whole)), 2);
        }
        const double loudest = *std::max_element(now.begin(), now.end());
        if (loudest <= 0)
            return;
        const double keep = std::exp(-keyHop / lowRate / keyMemory);
        for (size_t i = 0; i < 12; ++i)
            chroma[i] = chroma[i] * keep + now[i] / loudest;
        const double most = *std::max_element(chroma.begin(), chroma.end());
        for (size_t i = 0; i < 12; ++i)
            notes[i] = (float)(chroma[i] / most);
        if (heard >= keyWait)
            findKey();
    }
    void findKey() {
        std::array<double, 24> fit{};
        fits(chroma, fit);
        int best = 0;
        for (int i = 1; i < 24; ++i)
            if (fit[(size_t)i] > fit[(size_t)best])
                best = i;
        // Stay with the key already showing unless another is clearly better, so it does not flicker.
        const int shown = key < 0 ? -1 : key + (minor ? 12 : 0);
        if (shown >= 0 && fit[(size_t)best] < fit[(size_t)shown] + 0.05)
            best = shown;
        int runner = -1;
        for (int i = 0; i < 24; ++i)
            if (i != best && (runner < 0 || fit[(size_t)i] > fit[(size_t)runner]))
                runner = i;
        const double most = fit[(size_t)best], ahead = most - fit[(size_t)runner];
        // In noise every note is about as strong. Music measures 0.4 or more here, noise mostly under 0.35.
        const double mean = std::accumulate(chroma.begin(), chroma.end(), 0.0) / 12;
        double uneven = 0;
        for (double c : chroma)
            uneven += (c - mean) * (c - mean) / 12;
        uneven = std::sqrt(uneven) / mean;
        const bool clear = most > 0.4 && uneven > 0.35;
        keySure = (float)(juce::jlimit(0.0, 1.0, (most - 0.3) * 0.8 + ahead * 3) *
                          juce::jlimit(0.0, 1.0, (uneven - 0.2) / 0.3));
        runnerUp = clear && ahead < 0.12 ? runner : -1;
        minor = best >= 12;
        key = clear ? best % 12 : -1;
    }

    // How well each key fits, -1..1: 12 major, then 12 minor. The profiles say how much of each note a key usually has,
    // from its root up. Notes outside the scale count for nothing, apart from the raised 7th of minor.
    static void fits(const std::array<double, 12> &from, std::array<double, 24> &out) {
        static constexpr double profile[2][12]{{1, 0, 0.6, 0, 0.75, 0.55, 0, 0.85, 0, 0.5, 0, 0.45},
                                               {1, 0.1, 0.5, 0.75, 0, 0.55, 0, 0.85, 0.5, 0, 0.5, 0.15}};
        const double mean = std::accumulate(from.begin(), from.end(), 0.0) / 12;
        for (size_t mode = 0; mode < 2; ++mode) {
            const auto &p = profile[mode];
            const double usual = std::accumulate(std::begin(p), std::end(p), 0.0) / 12;
            for (size_t k = 0; k < 12; ++k) {
                double xy = 0, xx = 1e-12, yy = 1e-12;
                for (size_t i = 0; i < 12; ++i) {
                    const double a = from[(i + k) % 12] - mean, b = p[i] - usual;
                    xy += a * b;
                    xx += a * a;
                    yy += b * b;
                }
                out[mode * 12 + k] = xy / std::sqrt(xx * yy);
            }
        }
    }

    juce::CriticalSection lock; // never taken by the audio thread, except when rendering offline
    juce::AbstractFifo queue{1};
    std::vector<float> waiting;
    double rate = 0, frameRate = 100, lowRate = 12000;
    int hop = 480, keyHop = 2400;
    Fold first, second;

    juce::dsp::FFT beatFft{11}, keyFft{13}, tempoFft{13};
    std::array<float, beatSize> beatPast{}, beatWindow{};
    std::array<float, keySize> keyPast{}, keyWindow{};
    std::vector<float> work1 = std::vector<float>(2 * beatSize), work2 = std::vector<float>(4 * history),
                       work3 = std::vector<float>(2 * keySize);
    struct Peak {
        double at;
        float size;
    };
    std::vector<Peak> peaks;
    std::array<int, bands + 1> edge{};
    std::array<float, bands> lastBands{};
    std::array<float, history> onsets{}, same{};
    std::array<double, 12> chroma{};
    int beatAt = 0, beatCount = 0, keyAt = 0, keyCount = 0, onsetAt = 0, onsetCount = 0, sinceTempo = 0;
    double tuneX = 0, tuneY = 0, soundFrames = 0, silentFrames = 0;
    double strength = 0; // how hard the hits have been lately
    float peak = 0;
    std::array<std::atomic<float>, hitsKept> hits{};
    std::atomic<int> hitAt{0};
    float hardest = 0; // the hardest hit lately
};
