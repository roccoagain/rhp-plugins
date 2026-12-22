// The built-in presets, grouped by technique. Everything is written in sixteenth notes: a bar is 16.
#include "Pattern.h"

namespace {
double ratio(double semitones) { return std::pow(2.0, semitones / 12.0); }

// Builds a time curve from left to right. y is how far behind live we are, in sixteenths.
struct Time {
    double len, x = 0, y = 0;
    std::vector<Point> pts;
    explicit Time(double sixteenths) : len(sixteenths) {}
    Time &line(double d, double to, double bend = 0) {
        if (pts.empty() || pts.back().x != x / len || pts.back().y != y / len)
            pts.push_back({x / len, y / len, 0});
        pts.back().bend = bend;
        x += d;
        y = std::abs(to) < 1.0e-9 ? 0 : to;
        pts.push_back({x / len, y / len, 0});
        return *this;
    }
    Time &at(double back) {
        y = back;
        return *this;
    }
    Time &live(double d) {
        y = 0;
        return line(d, 0);
    }
    Time &hold(double d) { return line(d, y); } // normal speed, staying behind
    Time &on(double d, double speed) { return line(d, y + d * (1 - speed)); }
    Time &play(double d, double speed) {
        y = std::max(0.0, d * (speed - 1));
        return on(d, speed);
    } // starts as close to live as it can
    Time &semis(double d, double n) { return play(d, ratio(n)); }
    Time &back(double d, double speed = 1) { return on(d, -speed); }
    Time &catchUp(double d) { return line(d, 0); }
    Time &stop(double d) { return line(d, y + d * 0.31674, 0.3); } // from normal speed down to a standstill
    Time &from(double pos, double d, double speed = 1) {
        y = x - pos;
        return on(d, speed);
    } // plays the sound found at pos
    Time &roll(std::initializer_list<double> steps) {
        const double start = x;
        for (double d : steps)
            from(start, d);
        return *this;
    }
    Time &rep(int n, double d) {
        const double start = x;
        for (int i = 0; i < n; ++i)
            from(start, d);
        return *this;
    }
    Time &stroke(double d, double pos) // a hand moving the record to pos, easing in and out
    {
        const double x0 = x, p0 = x - y;
        for (double u : {0.25, 0.75, 1.0})
            line(x0 + d * u - x,
                 x0 + d * u - (p0 + (pos - p0) * (0.5 - 0.5 * std::cos(u * juce::MathConstants<double>::pi))));
        return *this;
    }
    template <typename F>
    Time &path(double d, int steps, F &&speed) // follows any speed curve, u = 0 to 1
    {
        const double x0 = x, y0 = y;
        double gone = 0;
        for (int i = 1; i <= steps; ++i) {
            for (int k = 0; k < 16; ++k)
                gone += (1 - speed((i - 1 + (k + 0.5) / 16) / steps)) * d / steps / 16;
            line(x0 + d * i / steps - x, std::max(0.0, y0 + gone));
        }
        return *this;
    }
    Time &spinUp(double d) // from a standstill back to live, exactly on time
    {
        const double extra = ((d + y) / d - 0.8) / 0.5;
        path(d, 12, [extra](double u) {
            const double s = std::sin(u * juce::MathConstants<double>::pi);
            return deadtime::ease(u / 0.4) + extra * s * s;
        });
        pts.back().y = y = 0;
        return *this;
    }
    Curve done() const {
        Curve c{pts};
        c.points.back().x = 1;
        c.tidy();
        return c;
    }
};

struct Vol {
    double len, x = 0, y = 1;
    std::vector<Point> pts;
    explicit Vol(double sixteenths) : len(sixteenths) {}
    Vol &line(double d, double to, double bend = 0) {
        if (pts.empty() || pts.back().x != x / len || pts.back().y != y)
            pts.push_back({x / len, y, 0});
        pts.back().bend = bend;
        x += d;
        y = to;
        pts.push_back({x / len, y, 0});
        return *this;
    }
    Vol &at(double v) {
        y = v;
        return *this;
    }
    Vol &on(double d, double v = 1) {
        y = v;
        return line(d, v);
    }
    Vol &off(double d) { return on(d, 0); }
    Vol &duck(double d, double low, double hold, double rise) {
        at(low);
        if (hold > 0)
            line(hold, low);
        line(rise, 1, -0.22);
        if (d - hold - rise > 1.0e-6)
            line(d - hold - rise, 1);
        return *this;
    }
    Vol &steps(const char *s, double step, double open) // x = open, - = hold the step before, . = closed
    {
        for (int i = 0; s[i]; ++i) {
            if (s[i] == '.') {
                off(step);
                continue;
            }
            if (s[i + 1] == '-')
                on(step);
            else {
                on(step * open);
                off(step * (1 - open));
            }
        }
        return *this;
    }
    Vol &waves(int n, double d, double low = 0) {
        for (int i = 0; i < n; ++i) {
            at(low);
            for (double to : {1.0, low}) {
                const double mid = (1 + low) / 2, w = d / n / 4;
                line(w, mid, 0.2);
                line(w, to, -0.2);
            }
        }
        return *this;
    }
    Curve done() const {
        Curve c{pts};
        c.points.back().x = 1;
        c.tidy();
        return c;
    }
};

std::vector<Preset> make() {
    std::vector<Preset> v;
    juce::String category;
    auto add = [&](const char *name, const char *note, const Time *t, const Vol *g) {
        Pattern p;
        p.name = name;
        p.note = note;
        if (t) {
            p.time = t->done();
            p.timeBars = t->len / 16;
            jassert(std::abs(t->x - t->len) < 1.0e-6);
        }
        if (g) {
            p.volume = g->done();
            p.volumeBars = g->len / 16;
            jassert(std::abs(g->x - g->len) < 1.0e-6);
        }
        v.push_back({category, p});
    };
    auto time = [&](const char *name, const char *note, const Time &t) { add(name, note, &t, nullptr); };
    auto vol = [&](const char *name, const char *note, const Vol &g) { add(name, note, nullptr, &g); };
    auto both = [&](const char *name, const char *note, const Time &t, const Vol &g) { add(name, note, &t, &g); };
    const auto pump = [] { return Vol(4).duck(4, 0, 0.15, 2.6); };

    category = "Half-time";
    time("Half-Time 1 Bar", "Half speed and an octave down. Catches up every bar.", Time(16).on(16, 0.5));
    time("Half-Time 1/2 Bar", "Half speed, catching up every half bar, so more of the beat survives.",
         Time(8).on(8, 0.5));
    time("Half-Time 1 Beat", "Half speed, catching up on every beat.", Time(4).on(4, 0.5));
    time("Half-Time 2 Bars", "Half speed over two bars, for long phrases.", Time(32).on(32, 0.5));
    time("Half-Time, Then Normal", "Half speed for two beats, then straight.", Time(16).on(8, 0.5).live(8));
    time("Normal, Then Half-Time", "Straight for two beats, then half speed.", Time(16).live(8).on(8, 0.5));
    time("Half-Time Last Beat", "Only beat 4 drops to half speed.", Time(16).live(12).on(4, 0.5));
    time("Half-Time 3+3+2", "Half speed, restarting in a 3+3+2 rhythm.",
         Time(8).play(3, 0.5).play(3, 0.5).play(2, 0.5));
    both("Half-Time Pump", "Half speed with a pump on every beat.", Time(16).on(16, 0.5), pump());
    both("Half-Time Chopped", "Half speed, cut into eighth notes.", Time(16).on(16, 0.5), Vol(4).steps("xx", 2, 0.7));
    time("Quarter Speed", "Two octaves down. Huge on drums and vocals.", Time(16).on(16, 0.25));

    category = "Tape stop";
    time("Tape Stop Last Beat", "Beat 4 slows to a standstill.", Time(16).live(12).stop(4));
    time("Tape Stop 1/2 Bar", "The second half of the bar slows to a standstill.", Time(16).live(8).stop(8));
    time("Tape Stop 1 Bar", "The whole bar winds down.", Time(16).stop(16));
    time("Tape Stop Every 2 Bars", "Straight, then a half-bar stop before the next phrase.", Time(32).live(24).stop(8));
    time("Stop on 2 and 4", "Every second beat slows to a standstill.", Time(8).live(4).stop(4));
    both("Stop, Silence, Drop", "Stops on beat 3, leaves beat 4 empty, then slams back in.",
         Time(16).live(8).stop(4).hold(4), Vol(16).on(12).off(4));
    time("Stop and Restart", "Winds down, then spins back up and lands on the next bar.", Time(16).stop(8).spinUp(8));
    time("Power Up", "The first beat spins up from a standstill.", Time(16).spinUp(4).live(12));
    time("Tape Drag", "Sags to half speed over the bar.", Time(16).path(16, 10, [](double u) { return 1 - 0.5 * u; }));
    time("Tape Wobble", "A worn cassette: the pitch drifts gently.",
         Time(16).path(16, 32, [](double u) { return 1 - 0.014 * std::sin(u * 4 * juce::MathConstants<double>::pi); }));
    time("Seasick Tape", "The same drift, far too much of it.",
         Time(16).path(16, 32, [](double u) { return 1 - 0.11 * std::sin(u * 4 * juce::MathConstants<double>::pi); }));

    category = "Stutter";
    time("Stutter 1/8", "The first eighth of every half bar, four times.", Time(8).rep(4, 2));
    time("Stutter 1/16", "The first sixteenth of every beat, four times.", Time(4).rep(4, 1));
    time("Stutter 1/32", "The first thirty-second of every beat, eight times.", Time(4).rep(8, 0.5));
    time("Stutter Triplets", "Six even repeats per beat.", Time(4).rep(6, 4.0 / 6));
    time("Stutter Last Beat", "Straight until beat 4, then it sticks.", Time(16).live(12).rep(4, 1));
    time("Speeding-Up Roll", "Repeats the first hit faster and faster over a bar.",
         Time(16).roll({4, 4, 2, 2, 1, 1, 0.5, 0.5, 0.5, 0.5}));
    time("Stutter 3+3+2", "Repeats the first hit of the bar in a 3+3+2 rhythm.", Time(16).roll({3, 3, 2, 3, 3, 2}));
    {
        Time t(16);
        for (double n : {0, 0, 3, 3, 5, 7, 10, 12})
            t.from(0, 2, ratio(n));
        time("Stutter Rising", "One eighth note, repeated higher each time.", t);
    }
    {
        Time t(16);
        for (double n : {0, 0, -2, -3, -5, -7, -10, -12})
            t.from(0, 2, ratio(n));
        time("Stutter Falling", "One eighth note, repeated lower each time.", t);
    }
    both("Stutter Echo", "Repeats that fade away like an echo.", Time(8).rep(4, 2),
         Vol(8).on(2).on(2, 0.55).on(2, 0.3).on(2, 0.14));
    time("Buzz Last 1/8", "The end of the bar sticks so fast it becomes a note.", Time(16).live(14).rep(8, 0.25));

    category = "Reverse";
    time("Reverse Last Beat", "Beat 4 plays beat 3 backwards.", Time(16).live(12).back(4));
    time("Reverse Every Other Beat", "Forwards, backwards, forwards, backwards.", Time(8).live(4).back(4));
    time("Reverse Last 1/2 Bar", "The second half plays the first half backwards.", Time(16).live(8).back(8));
    time("Reverse Every Other Bar", "One bar forwards, the same bar backwards.", Time(32).live(16).back(16));
    time("All Reversed, Beats", "Every beat plays the one before it backwards.", Time(4).back(4));
    time("All Reversed, 1/2 Bars", "Everything backwards in half-bar pieces.", Time(8).back(8));
    both("Reverse Swell", "Sucks backwards into the next bar, rising from silence.", Time(16).live(8).back(8),
         Vol(16).on(8).at(0).line(8, 1, 0.22));
    time("Zigzag 1/16", "Forwards and backwards on every sixteenth.", Time(4).live(1).back(1).live(1).back(1));
    time("Zigzag 1/8", "Forwards and backwards on every eighth.", Time(4).live(2).back(2));
    time("Slow Reverse", "The second half crawls backwards an octave down.", Time(16).live(8).back(8, 0.5));
    time("Boomerang", "Flies backwards on beat 2, then races back in time for the next bar.",
         Time(16).live(4).back(4).catchUp(8));

    category = "Scratch";
    time("Baby Scratch", "Beat 1 plays, then gets scratched back and forth.",
         Time(8).live(4).stroke(0.75, 0).stroke(1, 2).stroke(0.75, 0).stroke(0.75, 1.5).stroke(0.75, 0));
    time("Scratch Last Beat", "Straight until beat 4, then a scratch fill.",
         Time(16).live(12).stroke(0.75, 8).stroke(1, 10).stroke(0.75, 8).stroke(0.75, 9.5).stroke(0.75, 8));
    {
        Time t(16);
        t.live(8).stroke(0.5, 4).stroke(1.5, 6);
        for (int i = 0; i < 3; ++i)
            t.stroke(1, 4).stroke(1, 6);
        Vol g(16);
        g.on(8).off(0.5).at(1).line(1.5, 0, 0.2);
        for (int i = 0; i < 3; ++i)
            g.line(1, 1, 0.2).line(1, 0, 0.2);
        both("Chirp Scratch", "The fader closes at the end of every push, so it chirps.", t, g);
    }
    {
        Vol g(16);
        g.on(8);
        for (int i = 0; i < 12; ++i) {
            g.on(0.4);
            g.off(8.0 / 12 - 0.4);
        }
        both("Transformer Scratch", "A slow pull back and push, chopped by the fader.",
             Time(16).live(8).stroke(4, 3).stroke(4, 8), g);
    }
    {
        Time t(16);
        t.live(12).stroke(0.5, 8);
        for (int i = 0; i < 7; ++i)
            t.stroke(0.5, i % 2 ? 8 : 8.9);
        time("Scribble Scratch", "Beat 4 is tiny, nervous scratches.", t);
    }
    both("Rewind", "The second half spins backwards, as if the DJ pulled the record.",
         Time(16).live(8).path(8, 14, [](double u) { return -(1 + 5 * (1 - u) * (1 - u)); }),
         Vol(16).on(14).line(2, 0, 0.1));
    both("Quick Rewind", "Spins back on beat 4.",
         Time(16).live(12).path(4, 10, [](double u) { return -(1 + 4 * (1 - u) * (1 - u)); }),
         Vol(16).on(15).line(1, 0, 0.1));
    time("Rubber Band 1/2 Bar", "Slows down, then snaps back into time.",
         Time(8).path(8, 16, [](double u) { return 1 - 0.7 * std::sin(u * 2 * juce::MathConstants<double>::pi); }));
    time("Rubber Band 1 Beat", "The same stretch on every beat.",
         Time(4).path(4, 12, [](double u) { return 1 - 0.7 * std::sin(u * 2 * juce::MathConstants<double>::pi); }));
    time("Slingshot", "Drags almost to a stop, then fires back to the beat.", Time(8).on(6, 0.25).catchUp(2));

    category = "Pitch";
    time("Octave Up", "Double speed in tiny slices. Best on vocals, chords and leads.",
         Time(4).play(1, 2).play(1, 2).play(1, 2).play(1, 2));
    time("Fifth Up", "Seven semitones up in tiny slices. Best on vocals, chords and leads.",
         Time(4).semis(1, 7).semis(1, 7).semis(1, 7).semis(1, 7));
    time("Fifth Down", "Seven semitones down in eighth-note slices, so the rhythm stays.",
         Time(4).semis(2, -7).semis(2, -7));
    time("Octave Down", "An octave down in eighth-note slices, so the rhythm stays.",
         Time(4).play(2, 0.5).play(2, 0.5));
    time("Double-Time", "Two bars squeezed into one.", Time(16).play(16, 2));
    time("Arp 1/16", "Root, fifth, octave, fifth. Try it on a held vocal or chord.",
         Time(4).semis(1, 0).semis(1, 7).semis(1, 12).semis(1, 7));
    time("Arp 1/8", "Root, fifth, octave, fifth, half as fast.",
         Time(8).semis(2, 0).semis(2, 7).semis(2, 12).semis(2, 7));
    time("Minor Arp 1/16", "Root, minor third, fifth, octave.",
         Time(4).semis(1, 0).semis(1, 3).semis(1, 7).semis(1, 12));
    {
        Time t(16);
        for (double n : {0, -2, -3, -5, -7, -8, -10, -12})
            t.semis(2, n);
        time("Falling Steps", "Steps down a minor scale, one note per eighth.", t);
    }
    {
        Time t(16);
        for (double n : {0, 2, 3, 5, 7, 8, 10, 12})
            t.semis(2, n);
        time("Rising Steps", "Climbs a minor scale, one note per eighth.", t);
    }
    time("Pitch Dive", "Beat 4 dives more than an octave.",
         Time(16).live(12).path(4, 10, [](double u) { return 1 - 0.68 * u; }));

    category = "Groove";
    time("Swing 1/16, Light", "Every second sixteenth comes slightly late.",
         Time(4).live(1).at(0.16).hold(1).live(1).at(0.16).hold(1));
    time("Swing 1/16, Full", "Every second sixteenth comes late enough to feel like triplets.",
         Time(4).live(1).at(1.0 / 3).hold(1).live(1).at(1.0 / 3).hold(1));
    time("Swing 1/8", "Every second eighth comes late. Turns straight beats into a shuffle.",
         Time(4).live(2).at(2.0 / 3).hold(2));
    time("Late Snare", "Beats 2 and 4 sit a little behind.", Time(8).live(4).at(0.18).hold(4));
    time("Same Two Beats", "Beats 3 and 4 repeat beats 1 and 2.", Time(16).live(8).at(8).hold(8));
    {
        Time t(16);
        int i = 0;
        for (int p : {0, 1, 0, 3, 4, 1, 4, 3}) {
            t.at((i++ - p) * 2.0);
            t.hold(2);
        }
        time("Shuffle the Beat A", "Eighth notes in a new order.", t);
    }
    {
        Time t(16);
        int i = 0;
        for (int p : {0, 1, 2, 0, 4, 5, 0, 2, 8, 0, 4, 5, 12, 8, 4, 5}) {
            t.at(i++ - p);
            t.hold(1);
        }
        time("Shuffle the Beat B", "Sixteenths in a new order, with the downbeats kept.", t);
    }
    both("Ghost Hits", "Adds a quiet echo of each beat just before the next.", Time(4).live(3).at(3).hold(1),
         Vol(4).on(3).on(1, 0.45));

    category = "Gate";
    vol("Gate 1/16", "Open, closed, on every sixteenth.", Vol(4).steps("xxxx", 1, 0.5));
    vol("Gate 1/8", "Open, closed, on every eighth.", Vol(4).steps("xx", 2, 0.5));
    vol("Gate 1/32", "A fast flutter.", Vol(4).steps("xxxxxxxx", 0.5, 0.5));
    vol("Gate Triplets", "Three hits per beat.", Vol(4).steps("xxx", 4.0 / 3, 0.55));
    vol("Trance Gate A", "The classic rolling pattern.", Vol(16).steps("x.xx.xx.x.xx.xxx", 1, 0.75));
    vol("Trance Gate B", "Longer notes with gaps between them.", Vol(16).steps("x-.x-.x.x-.x.xx.", 1, 0.75));
    vol("Gate 3+3+2", "Three long hits per half bar.", Vol(8).steps("x-.x-.x.", 1, 0.8));
    vol("Offbeats Only", "Silences the first half of every beat.", Vol(4).off(2).on(2));
    vol("Speeding-Up Gate", "Eighths, then sixteenths, then thirty-seconds.",
        Vol(16).steps("xxxx", 2, 0.55).steps("xxxx", 1, 0.55).steps("xxxxxxxx", 0.5, 0.55));
    vol("Wobble", "Smooth pulses that change speed on every beat. Put it on a bass.",
        Vol(16).waves(2, 4).waves(3, 4).waves(4, 4).waves(1, 4));
    vol("Tremolo 1/8", "Smooth pulses in eighth notes.", Vol(4).waves(2, 4, 0.15));

    category = "Pump";
    vol("Pump 1/4", "Ducks on every beat, like a sidechain from a four-on-the-floor kick.", pump());
    vol("Pump 1/4, Gentle", "The same pump, only down to half.", Vol(4).duck(4, 0.5, 0.1, 2.4));
    vol("Pump 1/4, Hard", "Stays shut longer, so the beat breathes.", Vol(4).duck(4, 0, 1, 2.8));
    vol("Pump 1/8", "Ducks twice per beat.", Vol(4).duck(2, 0, 0.1, 1.5).duck(2, 0, 0.1, 1.5));
    vol("Duck on 1 and 3", "Makes room for a half-time kick and snare.", Vol(8).duck(8, 0, 0.4, 3.2));
    vol("Duck for 2-Step", "Makes room for a kick on 1 and the and of 3, and snares on 2 and 4.",
        Vol(16).duck(4, 0, 0.2, 2.2).duck(6, 0, 0.2, 2.2).duck(2, 0, 0.2, 1.4).duck(4, 0, 0.2, 2.2));
    vol("Duck on 1, 2+ and 3", "Makes room for a syncopated kick and a snare on 3.",
        Vol(16).duck(6, 0, 0.3, 2.6).duck(2, 0, 0.2, 1.4).duck(8, 0, 0.4, 3));
    vol("Pluck 1/16", "Every sixteenth starts loud and dies fast. Turns pads into plucks.",
        Vol(4).at(1).line(1, 0, -0.3).at(1).line(1, 0, -0.3).at(1).line(1, 0, -0.3).at(1).line(1, 0, -0.3));
    vol("Pluck 1/8", "Every eighth starts loud and dies fast.", Vol(4).at(1).line(2, 0, -0.35).at(1).line(2, 0, -0.35));
    vol("Swell 1 Bar", "Rises from silence over every bar.", Vol(16).at(0).line(16, 1, 0.2));
    vol("Fade Out 1 Bar", "Falls to silence over every bar.", Vol(16).at(1).line(16, 0, -0.1));

    category = "Combos";
    time("Glitch Bar A", "Normal, stutter, half speed, reverse: one beat each.",
         Time(16).live(4).rep(4, 1).play(4, 0.5).at(0).back(4));
    time("Glitch Bar B", "A roll in the middle and a tape stop to finish.",
         Time(16).live(6).from(4, 0.5).from(4, 0.5).from(4, 0.5).from(4, 0.5).live(4).stop(4));
    both("Glitch Bar C", "Skips, jumps back an octave up, then cuts out.",
         Time(16)
             .live(3)
             .from(0, 3)
             .from(2, 2)
             .semis(2, 12)
             .semis(2, 12)
             .from(8, 1)
             .from(8, 1)
             .from(8, 0.5)
             .from(8, 0.5)
             .from(8, 0.5)
             .from(8, 0.5),
         Vol(16).on(15).off(1));
    {
        Time t(32);
        Vol g(32);
        int i = 0;
        const double steps[]{4, 4, 4, 4, 2, 2, 2, 2, 1, 1, 1, 1, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5};
        for (double d : steps) {
            t.from(0, d, ratio(i < 4 ? 0 : (i - 3) * 12.0 / 16));
            ++i;
        }
        g.at(0.45).line(30, 1, 0.12).off(2);
        both("Build-Up 2 Bars", "One hit repeats faster and higher, then a gap before the drop.", t, g);
    }
    both("Vocal Chop", "Slices that jump in pitch and flip backwards. Made for vocals.",
         Time(16).live(2).semis(2, 12).from(0, 2).semis(2, 7).live(2).at(0).back(2).semis(2, 12).semis(2, -5),
         Vol(16).steps("xxxxxxxx", 2, 0.82));
    {
        Time t(16);
        for (int b = 0; b < 4; ++b)
            for (double n : {0, 12, 7, 12})
                t.from(b * 4, 1, ratio(b == 3 ? n - 5 : n)); // every slice restarts the beat
        time("Hyper Chop", "Every beat restarts four times at jumping pitches.", t);
    }
    both("Half-Time Wobble", "Half speed with smooth pulses that change speed.", Time(16).on(16, 0.5),
         Vol(16).waves(2, 4).waves(3, 4).waves(4, 4).waves(1, 4));
    both("Reverse Gate", "Every beat backwards, cut into sixteenths.", Time(4).back(4), Vol(4).steps("xxxx", 1, 0.6));
    time("Broken CD", "Skips on odd lengths, then finds its place again.",
         Time(16)
             .live(5)
             .from(4.25, 0.75)
             .from(4.25, 0.75)
             .from(4.25, 0.75)
             .from(4.25, 0.75)
             .live(4)
             .from(11, 0.75)
             .from(11, 0.75)
             .from(11, 0.75)
             .from(11, 0.75)
             .from(11, 1));
    both("Melt", "One bar straight, then everything sinks and fades.",
         Time(32).live(16).path(16, 16, [](double u) { return 1 - u * (0.55 + 0.4 * u); }),
         Vol(32).on(24).line(8, 0, 0.1));
    both("Pump and Stutter", "A pump on every beat and a stutter before the bar ends.", Time(16).live(14).rep(4, 0.5),
         pump());
    return v;
}
} // namespace

const std::vector<Preset> &presets::all() {
    static const auto v = make();
    return v;
}
const juce::StringArray &presets::categories() {
    static const auto c = [] {
        juce::StringArray s;
        for (auto &p : all())
            s.addIfNotAlreadyThere(p.category);
        return s;
    }();
    return c;
}
