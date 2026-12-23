#include "PluginEditor.h"
#include "PluginProcessor.h"

#include "Kit.h"
using namespace kit;

// Runs faster than real time, so the listening happens inside processBlock and every run gives the same answer.
struct Rig : Host<KeyDetectorProcessor> {
    explicit Rig(double r = 48000) : Host(r) { p.setNonRealtime(true); }
    Analyser &l = p.analyser;
    juce::String keyText() const { return KeyDetectorEditor::keyName(l.key, l.minor); }
};
static juce::String n1(double v) { return juce::String(v, 2); }

// measure <file> [file...]: the readings after 10, 20, 40, 80 s and at the end, for tuning against real songs
static int measure(int count, char **files) {
    for (int f = 0; f < count; ++f) {
        double rate = 48000;
        auto song = readAudio(juce::File::getCurrentWorkingDirectory().getChildFile(files[f]), rate);
        Rig r(rate);
        juce::String line;
        int from = 0;
        for (double at : {10., 20., 40., 80., 1e9}) {
            const int to = (int)std::min((double)song.getNumSamples(), at * rate);
            if (to <= from)
                break;
            r.run(song, from, to - from, 512);
            from = to;
            line << n1(r.l.bpm) << " " << r.keyText() << " (" << juce::String(r.l.bpmSure, 2) << " "
                 << juce::String(r.l.keySure, 2) << ") | ";
        }
        std::cout << juce::File(juce::File::getCurrentWorkingDirectory().getChildFile(files[f])).getFileName()
                  << "\n    " << line << "\n";
    }
    return 0;
}

// score <list> [2/5]: plays each labelled file, looped to at least 24 s and cut at 60, and compares. A line of the list
// is key|bpm|path, where key is 0-11 for C to B major, 12-23 for minor, or empty. The notes heard are printed too, for
// trying out other profiles.
static int score(const juce::File &list, Share share) {
    juce::StringArray lines;
    list.readLines(lines);
    for (int i = 0; i < lines.size(); ++i) {
        const auto part = juce::StringArray::fromTokens(lines[i], "|", "");
        double rate = 48000;
        if (part.size() != 3 || !share.mine(i))
            continue;
        const auto loop = readAudio(juce::File(part[2]), rate);
        if (loop.getNumSamples() < rate)
            continue;
        const auto song = make(rate, juce::jlimit(24.0, 60.0, loop.getNumSamples() / rate), 2, [&](double t, int c) {
            return loop.getSample(c % loop.getNumChannels(), juce::roundToInt(t * rate) % loop.getNumSamples());
        });
        Rig r(rate);
        r.process(song);
        const int key = r.l.key;
        juce::String line;
        line << part[0] << "|" << (key < 0 ? juce::String() : juce::String(key + (r.l.minor ? 12 : 0))) << "|"
             << part[1] << "|" << n1(r.l.bpm) << "|" << n1(r.l.keySure) << "|" << n1(r.l.bpmSure) << "|";
        for (auto &n : r.l.notes)
            line << juce::String(n, 3) << " ";
        std::cout << line << "|" << juce::File(part[2]).getFileName() << "|" << r.l.runnerUp << "\n";
    }
    return 0;
}

// follow <list> [2/5] [seconds]: the readings once a second while each labelled file plays (as in score), as key:bpm.
// The file after it on the list then cuts in with no gap, which shows how long the new answer takes.
static int follow(const juce::File &list, Share share, int seconds) {
    juce::StringArray lines;
    list.readLines(lines);
    for (int i = 0; i < lines.size(); ++i) {
        if (!share.mine(i))
            continue;
        Rig r;
        juce::String line;
        for (int turn = 0; turn < 2; ++turn) {
            const auto part = juce::StringArray::fromTokens(lines[(i + turn) % lines.size()], "|", "");
            double rate = 48000;
            if (part.size() != 3 || !juce::File(part[2]).existsAsFile())
                break;
            const auto loop = readAudio(juce::File(part[2]), rate);
            if (loop.getNumSamples() < rate)
                break;
            line << (turn ? "|" : "") << part[0] << "|" << part[1] << "|";
            for (int sec = 0; sec < seconds; ++sec) {
                auto b = make(48000, 1, 2, [&](double t, int c) {
                    const double at = std::fmod((sec + t) * rate, loop.getNumSamples() - 1.0);
                    const int n = (int)at, ch = c % loop.getNumChannels();
                    const float f = (float)(at - n);
                    return loop.getSample(ch, n) * (1 - f) + loop.getSample(ch, n + 1) * f;
                });
                r.run(b);
                line << (r.l.key < 0 ? -1 : r.l.key + (r.l.minor ? 12 : 0)) << ":" << n1(r.l.bpm) << " ";
            }
        }
        std::cout << line << "\n";
    }
    return 0;
}

// Chords from a key (the 1st, 4th, 5th and 1st again), each a bar long at 120 bpm, with bright overtones, a bass and a
// kick. cents puts the whole band out of tune.
static Buf chords(int key, bool minor, double sec, double cents = 0, double rate = 48000) {
    const int third = minor ? 3 : 4, roots[]{0, 5, 7, 0};
    return make(rate, sec, 2, [=](double t, int) {
        const int root = key + roots[(int)(t / 2) % 4];
        auto note = [&](double n, int overtones) {
            const double hz = 440 * std::exp2((n - 69 + cents / 100) / 12);
            double x = 0;
            for (int h = 1; h <= overtones; ++h)
                x += std::sin(tau * hz * h * t) / h;
            return x;
        };
        const double u = std::fmod(t, 0.5), fade = std::min(1.0, std::fmod(t, 2.0) * 50);
        const double kick = std::sin(tau * (50 * u + 3 * (1 - std::exp(-u * 40)))) * std::exp(-u * 12);
        return (float)(0.3 * kick +
                       fade * (0.05 * (note(root + 60, 8) + note(root + 60 + third, 8) + note(root + 67, 8)) +
                               0.12 * note(root + 36, 6)));
    });
}

static void tempoChecks() {
    kit::section("Tempo");
    for (double bpm : {70., 92.5, 120., 140., 153., 174.}) {
        Rig r;
        auto b = beat(20, bpm);
        r.run(b);
        const double got = r.l.bpm;
        // Half and double are the same beat, and the window shows both
        const bool ok = std::abs(got / bpm - 1) < 0.002 || std::abs(got * 2 / bpm - 1) < 0.002 ||
                        std::abs(got / 2 / bpm - 1) < 0.002;
        check(ok, juce::String(bpm, 1) + " bpm reads " + n1(got));
    }
    for (double rate : {44100., 96000., 192000.}) {
        Rig r(rate);
        auto b = beat(20, 128, rate);
        r.run(b);
        check(std::abs(r.l.bpm - 128) < 0.2, juce::String(rate / 1000, 1) + "k: 128 bpm reads " + n1(r.l.bpm));
    }
    { // a quiet ending with no beat
        Rig r;
        auto b = beat(30, 128);
        r.run(b);
        auto end = tone(220, 60, 0.1f);
        r.run(end);
        check(std::abs(r.l.bpm - 128) < 0.2, "a held note at the end does not lose the tempo: " + n1(r.l.bpm));
    }
    int wrong = 0;
    for (int seed = 1; seed <= 8; ++seed) {
        juce::Random dice(seed);
        Rig r;
        r.process(make(48000, 20, 2, [&](double, int) { return dice.nextFloat() * 0.4f - 0.2f; }));
        wrong += r.l.bpm > 0;
    }
    check(wrong == 0, "noise has no tempo: " + juce::String(wrong) + " of 8 had one");
    Rig r;
    auto n = noise(20);
    r.run(n);
    check(juce::exactlyEqual(r.l.bpm.load(), 0.f), "nor does the kit's noise: " + n1(r.l.bpm));
}

static void keyChecks() {
    kit::section("Key");
    juce::StringArray wrong;
    for (int k = 0; k < 24; ++k) {
        Rig r;
        r.process(chords(k % 12, k >= 12, 16));
        if (r.l.key != k % 12 || r.l.minor != (k >= 12))
            wrong.add(KeyDetectorEditor::keyName(k % 12, k >= 12) + " read as " + r.keyText());
    }
    check(wrong.isEmpty(), "all 24 keys " + wrong.joinIntoString(", "));
    for (double cents : {-35., 35.}) {
        Rig r;
        r.process(chords(9, true, 16, cents));
        check(r.keyText() == "A minor", juce::String(cents, 0) + " cents out of tune: " + r.keyText());
    }
    for (double rate : {44100., 96000., 192000.}) {
        Rig r(rate);
        r.process(chords(6, true, 16, 0, rate));
        check(r.keyText() == "F# minor", juce::String(rate / 1000, 1) + "k: " + r.keyText());
    }
    { // one 808 note on its own: the overtones must not win
        Rig r;
        r.process(make(48000, 12, 2, [](double t, int) {
            const double x = std::sin(tau * 34.65 * t);
            return (float)(0.5 * std::tanh(3 * x + 0.5));
        }));
        check(r.l.key == 1, "a distorted C# sub reads " + r.keyText());
    }
    Rig r;
    auto n = noise(12);
    r.run(n);
    check(r.l.key < 0 || r.l.keySure < 0.3f, "noise has no clear key: " + r.keyText() + ", " + n1(r.l.keySure));
    check(KeyDetectorEditor::camelot(9, true) == "8A" && KeyDetectorEditor::camelot(0, false) == "8B" &&
              KeyDetectorEditor::camelot(6, true) == "11A" && KeyDetectorEditor::camelot(4, false) == "12B" &&
              KeyDetectorEditor::camelot(1, true) == "12A",
          "DJ codes");
}

// The music changes with no gap, and the readings go along without being told.
static void followChecks() {
    kit::section("Follow");
    {
        Rig r;
        r.process(chords(9, true, 2));
        check(r.l.key >= 0, "a key shows within 2 s: " + r.keyText());
        r.process(chords(9, true, 58));
        check(r.keyText() == "A minor", "a minute of A minor: " + r.keyText());
        r.process(chords(3, false, 20));
        check(r.keyText() == "Eb major", "20 s after a change of key: " + r.keyText());
    }
    Rig r;
    auto before = beat(4, 100), more = beat(56, 100), after = beat(15, 140);
    r.run(before);
    check(r.l.bpm > 0, "a tempo shows within 4 s: " + n1(r.l.bpm));
    r.run(more);
    check(std::abs(r.l.bpm - 100) < 0.2, "a minute at 100 bpm: " + n1(r.l.bpm));
    r.run(after);
    check(std::abs(r.l.bpm - 140) < 0.3, "15 s after a change to 140: " + n1(r.l.bpm));
}

static void plugin() {
    kit::section("Plugin");
    const auto in = chords(9, true, 16);
    Rig r;
    check(difference(in, r.process(in, 0)) == 0 && r.p.getLatencySamples() == 0, "sound is untouched, no delay");
    check(r.keyText() == "A minor", "random block sizes: " + r.keyText());
    r.prepare();
    check(r.keyText() == "A minor", "stopping and starting keeps the reading");
    r.process(silence(3));
    check(r.keyText() == "A minor", "so does a pause");
    r.process(silence(3));
    check(r.keyText() == "A minor" && r.l.bpm > 0, "and a long silence");
    r.process(chords(3, false, 10));
    check(r.keyText() == "Eb major", "but new sound after it starts afresh: " + r.keyText());

    Host<KeyDetectorProcessor> mono(48000, 4096, false);
    check(kit::layout(mono.p, juce::AudioChannelSet::mono()), "mono is accepted");
    mono.p.setNonRealtime(true);
    mono.prepare();
    auto one = chords(9, true, 16);
    one.setSize(1, one.getNumSamples(), true);
    mono.run(one);
    check(mono.p.analyser.key == 9 && mono.p.analyser.minor, "mono works");

    auto bad = chords(9, true, 16);
    bad.setSample(0, 1000, std::numeric_limits<float>::quiet_NaN());
    bad.setSample(1, 2000, std::numeric_limits<float>::infinity());
    Rig b;
    b.run(bad);
    check(b.keyText() == "A minor", "broken samples do not break it: " + b.keyText());

    // As in a DAW: the background thread does the listening. Fed at 8 times real speed, well inside its queue.
    Host<KeyDetectorProcessor> live;
    auto song = chords(9, true, 16);
    for (int i = 0; i + 9600 <= song.getNumSamples(); i += 9600) {
        live.run(song, i, 9600, 256);
        juce::Thread::sleep(25);
    }
    juce::Thread::sleep(200);
    check(live.p.analyser.key == 9 && live.p.analyser.heard > 15.5f,
          "the background thread keeps up: heard " + n1(live.p.analyser.heard) + " of 16 s");
}

static void window() {
    kit::section("Window");
    Rig r;
    std::unique_ptr<juce::AudioProcessorEditor> own(r.p.createEditor());
    auto &ed = dynamic_cast<KeyDetectorEditor &>(*own);
    const juce::Rectangle<int> ring(70, 84, 264, 264), number(110, 384, 184, 50);
    auto lit = [&] { return countPixels(snapshot(ed, 1), ring, like(col::ion)); };
    auto white = [&] { return countPixels(snapshot(ed, 1), number, like(col::text)); };
    check(lit() == 0 && white() == 0, "empty before any sound");
    auto song = chords(9, true, 16);
    r.run(song);
    const int ringLit = lit(), numberLit = white();
    check(ringLit > 1000 && numberLit > 300,
          "notes light the ring (" + juce::String(ringLit) + "), the tempo shows (" + juce::String(numberLit) + ")");
    ed.setSize(808, 1168);
    ms([&] { snapshot(ed, 1); });
    const double t = ms([&] { snapshot(ed, 1); });
    check(t < 20, "repaint at double size: " + n1(t) + " ms");
}

static void cpu() {
    kit::section("CPU");
    for (double rate : {48000.0, 96000.0}) {
        Rig all(rate);
        auto x = music(rate, 20, 0.5f);
        const double c = cpuPercent(20, [&] { all.run(x, 128); });
        check(c < 5, juce::String(rate / 1000, 0) + "k, listening included: " + n1(c) + " % of one core");
    }
}

int main(int argc, char **argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::String what = argc > 1 ? argv[1] : "all";
    if (what == "measure")
        return measure(argc - 2, argv + 2);
    if (what == "score" && argc > 2)
        return score(juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]),
                     Share::parse(argc > 3 ? argv[3] : "0/1"));
    if (what == "follow" && argc > 2)
        return follow(juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]),
                      Share::parse(argc > 3 ? argv[3] : "0/1"), argc > 4 ? std::max(1, atoi(argv[4])) : 30);
    if (what == "snapshot") { // snapshot <folder> [sound file]: listening, then with a reading
        const juce::File dir(argc > 2 ? juce::String(argv[2]) : juce::String(KIT_PLUGIN_DIR) + "/Previews");
        double rate = 48000;
        auto song = argc > 3 ? readAudio(juce::File::getCurrentWorkingDirectory().getChildFile(argv[3]), rate)
                             : chords(6, true, 20);
        if (song.getNumSamples() < 3 * rate || song.getNumChannels() != 2) {
            std::cerr << "Cannot read that as a stereo file of 3 seconds or more\n";
            return 1;
        }
        Rig r(rate);
        std::unique_ptr<juce::AudioProcessorEditor> ed(r.p.createEditor());
        const int start = (int)(2.5 * rate);
        r.run(song, 0, start, 512);
        std::cout << savePng(snapshot(*ed), dir.getChildFile("Key Detector listening.png")).getFullPathName() << "\n";
        r.run(song, start, song.getNumSamples() - start, 512);
        std::cout << savePng(snapshot(*ed), dir.getChildFile("Key Detector.png")).getFullPathName() << "\n";
        return 0;
    }
    for (auto [n, f] : {std::pair{"tempo", tempoChecks},
                        {"key", keyChecks},
                        {"follow", followChecks},
                        {"plugin", plugin},
                        {"window", window},
                        {"cpu", cpu}})
        if (what == "all" || what == n)
            f();
    return summary();
}
