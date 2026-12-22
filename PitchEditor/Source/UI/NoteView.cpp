#include "NoteView.h"
using namespace juce;
using pitched::Note;

static String nameOf(double note) {
    const int n = roundToInt(note);
    return String(dsp::keyNames[(size_t)((n % 12 + 12) % 12)]) + String(dsp::floorDiv(n, 12) - 1);
}

NoteView::NoteView(PitchEditorProcessor &pr) : p(pr) {
    setWantsKeyboardFocus(true);
    setTitle("Notes");
    setOpaque(true);
}
void NoteView::resized() {
    auto r = getLocalBounds().toFloat();
    ruler = r.removeFromTop(22);
    overview = r.removeFromBottom(34).withTrimmedTop(6);
    keys = r.removeFromLeft(40);
    ruler.removeFromLeft(40);
    overview.removeFromLeft(40);
    roll = r;
    clampView();
}
std::pair<double, double> NoteView::span() const {
    double a = 1e18, b = -1e18;
    for (auto &c : p.doc)
        for (auto &k : c.keep) {
            a = std::min(a, c.seconds((double)k.first));
            b = std::max(b, c.seconds((double)k.second));
        }
    return a < b ? std::pair{a, b} : std::pair{0.0, 16.0};
}
void NoteView::clampView() {
    if (roll.isEmpty())
        return;
    const auto [a, b] = span();
    const double width = roll.getWidth(), room = 0.03 * width;
    perSecond = jlimit(std::min(40.0, (width - 2 * room) / (b - a)), 3000.0, perSecond);
    left = jlimit(a - room / perSecond, std::max(a - room / perSecond, b + room / perSecond - width / perSecond), left);
    perNote = jlimit(7.0, 60.0, perNote);
    top = jlimit(24 + roll.getHeight() / perNote, 108.0, top);
}
void NoteView::fit() {
    const auto [a, b] = span();
    const double room = 0.03 * roll.getWidth();
    perSecond = (roll.getWidth() - 2 * room) / (b - a);
    left = a - room / perSecond;
    float lo = 200, hi = 0;
    for (auto &c : p.doc)
        for (auto &n : c.notes)
            if (n.pitched) {
                lo = std::min(lo, n.pitch);
                hi = std::max(hi, n.pitch);
            }
    if (hi > 0) {
        perNote = jlimit(9.0, 26.0, (double)roll.getHeight() / (hi - lo + 5));
        top = (hi + lo) / 2 + roll.getHeight() / perNote / 2;
    }
    clampView();
    repaint();
}
void NoteView::refresh() {
    int ready = 0;
    for (auto &c : p.doc)
        if (c.take->ready()) {
            ++ready;
            for (auto &n : c.notes)
                if (!n.slow)
                    n.slow = pitched::slowOf(c.take->an, n);
        }
    const bool first = clips == 0 && !p.doc.empty();
    clips = (int)p.doc.size();
    const int key =
        roundToInt(p.value("key")) + 100 * roundToInt(p.value("scale")) + 10000 * roundToInt(p.value("grid"));
    const double heard = p.clock.heard;
    if (first || (ready != shownReady && drag == Drag::none))
        fit();
    // Follow the sound, a page at a time, unless the user is busy with a note.
    if (heard >= 0 && drag == Drag::none && std::abs(heard - shownHeard) < 0.5) {
        const float x = xOf(heard), was = xOf(shownHeard);
        if (was <= roll.getRight() && x > roll.getRight()) {
            left = heard - 0.03 * roll.getWidth() / perSecond;
            clampView();
        }
    }
    if (key != shownKey || p.version() != shownVersion || ready != shownReady || shownBpm != p.clock.bpm ||
        std::abs(shownBeat - p.clock.beatAtZero) > 1e-3)
        repaint();
    else if (heard != shownHeard) // only the line that moves with the sound
        for (double t : {heard, shownHeard})
            if (t >= 0)
                repaint(Rectangle<float>(xOf(t) - 2, roll.getY(), 6, roll.getHeight()).getSmallestIntegerContainer());
    shownHeard = heard;
    shownKey = key;
    shownVersion = p.version();
    shownReady = ready;
    shownBpm = p.clock.bpm;
    shownBeat = p.clock.beatAtZero;
}

float NoteView::rowOf(const Clip &c, int note) const {
    const auto &all = c.notes;
    if (all[(size_t)note].pitched)
        return all[(size_t)note].pitch;
    for (int away = 1; away < (int)all.size(); ++away)
        for (int k : {note + away, note - away})
            if (k >= 0 && k < (int)all.size() && all[(size_t)k].pitched)
                return all[(size_t)k].pitch;
    return 60;
}
float NoteView::snapped(float pitch) const {
    const int scale = roundToInt(p.value("scale")) - 1;
    return scale < 0 ? std::round(pitch) : pitched::nearestInKey(pitch, roundToInt(p.value("key")), scale);
}
Rectangle<float> NoteView::boxOf(const Clip &c, int note) const {
    const auto &n = c.notes[(size_t)note];
    const float x0 = xOf(c.seconds((double)n.from)), x1 = xOf(c.seconds((double)n.to)),
                half = std::max(7.f, (float)perNote * 0.5f), y = yOf(rowOf(c, note));
    return {x0, y - half, std::max(2.f, x1 - x0), 2 * half};
}

// ============================================================ Painting
void NoteView::drawNote(Graphics &g, const Clip &c, int index, bool hovered) const {
    const auto &n = c.notes[(size_t)index];
    const auto &an = c.take->an;
    const auto r = boxOf(c, index);
    const auto shown = g.getClipBounds().toFloat().expanded(4, 0); // often only a strip around the playhead
    if (r.getRight() < std::max(roll.getX(), shown.getX()) || r.getX() > std::min(roll.getRight(), shown.getRight()))
        return;
    std::vector<pitched::Piece> pieces;
    pitched::layOut(an, n, 0, pieces);
    const float mid = r.getCentreY(), gain = Decibels::decibelsToGain(n.gain);
    Path shape, curve;
    std::vector<Point<float>> under;
    bool pen = false;
    const float x0 = std::max(r.getX(), roll.getX() - 4), upTo = std::min(r.getRight(), roll.getRight() + 4);
    size_t k = 0;
    for (float x = x0;; x = std::min(x + 1.5f, upTo)) {
        const double d = c.samples(secondsAt(x));
        while (k + 1 < pieces.size() && d >= (double)pieces[k].d1)
            ++k;
        const auto &q = pieces[k];
        const double s = (double)q.s0 + jlimit(0.0, 1.0, (d - (double)q.d0) / (double)std::max<int64>(1, q.d1 - q.d0)) *
                                            (double)(q.s1 - q.s0);
        const float level = an.level[(size_t)an.frameOf((int64)s)] / an.loudest *
                            (q.voiced ? gain : gain * Decibels::decibelsToGain(n.esses));
        const float h = std::max(1.2f, std::min(1.4f, std::pow(level, 0.6f)) * std::max(8.f, (float)perNote * 0.62f));
        if (x == x0)
            shape.startNewSubPath(x, mid - h);
        else
            shape.lineTo(x, mid - h);
        under.push_back({x, mid + h});
        if (q.voiced && n.slow) {
            const float y = yOf(pitched::playedBy(an, n, s));
            if (pen)
                curve.lineTo(x, y);
            else
                curve.startNewSubPath(x, y);
        }
        pen = q.voiced;
        if (x >= upTo)
            break;
    }
    for (size_t i = under.size(); i-- > 0;)
        shape.lineTo(under[i]);
    shape.closeSubPath();

    if (n.selected && !n.muted) { // where it was sung
        const float a = xOf(c.seconds((double)n.a)), b = xOf(c.seconds((double)n.b)),
                    y = n.pitched ? yOf(n.centre) : mid;
        if (std::abs(y - mid) > 3 || std::abs(a - r.getX()) > 2 || std::abs(b - r.getRight()) > 2) {
            Path was, dashed;
            was.addRectangle(a, y - 4, b - a, 8);
            const float dash[]{3, 3};
            PathStrokeType(1).createDashedStroke(dashed, was, dash, 2);
            g.setColour(col::soundLine);
            g.fillPath(dashed);
        }
    }
    const auto k0 = n.selected ? col::ion : col::soundLine;
    if (!n.muted) {
        g.setColour(n.selected  ? col::ion.withAlpha(0.45f)
                    : n.pitched ? col::soundFill.brighter(hovered ? 0.35f : 0.12f)
                                : col::soundFill.withMultipliedAlpha(hovered ? 0.9f : 0.55f));
        g.fillPath(shape);
    }
    g.setColour(n.muted && !n.selected ? col::rule : hovered && !n.selected ? col::text : k0);
    g.strokePath(shape, PathStrokeType(n.selected ? 1.4f : 1.f));
    if (!n.muted) {
        g.setColour(col::sig.withAlpha(n.selected ? 1.f : 0.85f));
        g.strokePath(curve, PathStrokeType(1.5f, PathStrokeType::curved));
    }
    if (n.selected && n.pitched && (hovered || (held.note == index && drag != Drag::none))) {
        const int cents = roundToInt((n.pitch - std::round(n.pitch)) * 100);
        g.setFont(Look::figures(13));
        g.setColour(col::text);
        const float y = r.getY() - 20 > roll.getY() ? r.getY() - 20 : r.getBottom() + 4;
        g.drawText(nameOf(n.pitch) + (cents ? (cents > 0 ? " +" : " ") + String(cents) : String()),
                   Rectangle<float>(std::max(roll.getX(), r.getX()), y, 90, 16), Justification::left);
    }
}
void NoteView::drawOverview(Graphics &g) const {
    const auto all = span();
    auto x = [&](double sec) {
        return overview.getX() + (float)((sec - all.first) / (all.second - all.first)) * overview.getWidth();
    };
    float lo = 200, hi = 0;
    for (auto &c : p.doc)
        for (auto &n : c.notes)
            if (n.pitched) {
                lo = std::min(lo, n.pitch);
                hi = std::max(hi, n.pitch);
            }
    for (auto &c : p.doc)
        for (auto &n : c.notes)
            if (n.pitched && c.plays((double)(n.from + n.to) / 2)) {
                const float y =
                    overview.getBottom() - 4 - (n.pitch - lo) / std::max(1.f, hi - lo) * (overview.getHeight() - 8);
                g.setColour(n.selected ? col::ion : col::soundLine);
                const float x0 = x(c.seconds((double)n.from));
                g.fillRect(x0, y - 1, std::max(1.f, x(c.seconds((double)n.to)) - x0), 2.f);
            }
    const float x0 = std::max(overview.getX(), x(left)),
                x1 = std::min(overview.getRight(), x(left + roll.getWidth() / perSecond));
    g.setColour(col::text.withAlpha(0.08f));
    g.fillRect(x0, overview.getY(), x1 - x0, overview.getHeight());
    g.setColour(col::dim);
    g.drawRect(Rectangle<float>(x0, overview.getY(), x1 - x0, overview.getHeight()), 1.f);
}
void NoteView::paint(Graphics &g) {
    g.fillAll(col::well);
    const ScopedLock sl(p.docLock);
    if (p.doc.empty())
        return;
    // Rows: notes of the key are lighter. Without a key, the white keys are.
    const int key = roundToInt(p.value("key")), scale = roundToInt(p.value("scale")) - 1;
    {
        Graphics::ScopedSaveState save(g);
        g.reduceClipRegion(
            Rectangle<float>(keys.getX(), roll.getY(), keys.getWidth() + roll.getWidth(), roll.getHeight())
                .toNearestInt());
        for (int n = (int)std::floor(noteAt(roll.getBottom())); n <= (int)std::ceil(top); ++n) {
            const float y = yOf(n + 0.5);
            const bool in = dsp::inScale(n, scale < 0 ? 0 : key, std::max(0, scale)),
                       home = (n % 12 + 12) % 12 == (scale < 0 ? 0 : key);
            if (in) {
                g.setColour(col::raised.withMultipliedAlpha(0.75f));
                g.fillRect(roll.getX(), y + 0.5f, roll.getWidth(), (float)perNote - 1);
            }
            if (perNote >= 13 || home) {
                g.setColour(home ? col::text : in ? col::dim : col::rule);
                g.setFont(Look::figures(jlimit(10.f, 13.f, (float)perNote * 0.8f)));
                g.drawText(nameOf(n), Rectangle<float>(keys.getX(), y, keys.getWidth() - 8, (float)perNote),
                           Justification::centredRight);
            }
        }
    }
    // Bars and beats.
    const double beatPx = perSecond * 60 / p.clock.bpm, bar = p.clock.num * 4.0 / p.clock.den,
                 grid = gridBeats(roundToInt(p.value("grid")));
    const double step = grid * beatPx >= 9 ? grid
                        : beatPx >= 9      ? 1
                                           : bar * std::max(1.0, std::exp2(std::ceil(std::log2(9 / (beatPx * bar)))));
    const double labelEvery = bar * std::max(1.0, std::exp2(std::ceil(std::log2(44 / (beatPx * bar)))));
    auto multiple = [](double x, double of) { return std::abs(x / of - std::round(x / of)) < 1e-4; };
    const double first = std::floor(p.clock.beat(secondsAt(roll.getX())) / step);
    for (double i = first; i < first + 2000; ++i) {
        const double beat = i * step;
        const float x = xOf(p.clock.time(beat));
        if (x > roll.getRight())
            break;
        if (x < roll.getX())
            continue;
        const bool isBar = multiple(beat, bar);
        g.setColour(isBar ? col::rule : col::rule.withAlpha(multiple(beat, 1) ? 0.55f : 0.28f));
        g.fillRect(x, roll.getY(), 1.f, roll.getHeight());
    }
    g.setFont(Look::figures(12));
    for (double i = std::floor(p.clock.beat(secondsAt(roll.getX())) / labelEvery), n = 0; n < 500; ++i, ++n) {
        const float x = xOf(p.clock.time(i * labelEvery));
        if (x > ruler.getRight() - 10)
            break;
        if (x < ruler.getX())
            continue;
        const int number = roundToInt(i * labelEvery / bar);
        g.setColour(col::dim);
        g.drawText(String(number >= 0 ? number + 1 : number),
                   Rectangle<float>(x + 4, ruler.getY(), 50, ruler.getHeight()), Justification::centredLeft);
    }
    {
        Graphics::ScopedSaveState save(g);
        g.reduceClipRegion(roll.toNearestInt());
        for (int pass = 0; pass < 2; ++pass) // selected notes on top
            for (int c = 0; c < (int)p.doc.size(); ++c) {
                const auto &clip = p.doc[(size_t)c];
                if (!clip.take->ready())
                    continue;
                for (int i = 0; i < (int)clip.notes.size(); ++i) {
                    const auto &n = clip.notes[(size_t)i];
                    if (n.selected == (pass == 1) && clip.plays((double)(n.from + n.to) / 2))
                        drawNote(g, clip, i, hover.clip == c && hover.note == i);
                }
            }
        if (drag == Drag::box) {
            g.setColour(col::ion.withAlpha(0.12f));
            g.fillRect(box);
            g.setColour(col::ion);
            g.drawRect(box, 1.f);
        }
        if (cutting && hover.note >= 0) {
            g.setColour(col::ion);
            g.fillRect(mouse.x, roll.getY(), 1.5f, roll.getHeight());
        }
        if (shownHeard >= 0) {
            g.setColour(col::text);
            g.fillRect(xOf(shownHeard), roll.getY(), 1.5f, roll.getHeight());
        }
    }
    g.setColour(col::rule);
    g.fillRect(roll.getX() - 1, roll.getY(), 1.f, roll.getHeight());
    g.fillRect(keys.getX(), roll.getY() - 1, keys.getWidth() + roll.getWidth(), 1.f);
    drawOverview(g);
}

// ============================================================ Mouse
NoteView::Hit NoteView::hitAt(Point<float> at) const {
    if (!roll.contains(at))
        return {};
    for (int pass = 0; pass < 2; ++pass)
        for (int c = 0; c < (int)p.doc.size(); ++c) {
            const auto &clip = p.doc[(size_t)c];
            if (!clip.take->ready())
                continue;
            for (int i = 0; i < (int)clip.notes.size(); ++i) {
                const auto &n = clip.notes[(size_t)i];
                if (n.selected != (pass == 0) || !clip.plays((double)(n.from + n.to) / 2))
                    continue;
                const auto r = boxOf(clip, i);
                if (!r.expanded(1, 0).contains(at))
                    continue;
                const float edge = std::min(7.f, r.getWidth() * 0.22f);
                return {c, i,
                        at.x < r.getX() + edge       ? Part::left
                        : at.x > r.getRight() - edge ? Part::right
                                                     : Part::body};
            }
        }
    return {};
}
void NoteView::hear(const Clip &c, int note) {
    if (p.clock.playing)
        return;
    const auto &n = c.notes[(size_t)note];
    p.audition(c.seconds((double)n.from), c.seconds((double)n.to));
}
void NoteView::mouseMove(const MouseEvent &e) {
    const ScopedLock hold(p.docLock);
    mouse = e.position;
    const auto h = hitAt(e.position);
    setMouseCursor(h.note < 0             ? MouseCursor::NormalCursor
                   : cutting              ? MouseCursor::CrosshairCursor
                   : h.part == Part::body ? MouseCursor::PointingHandCursor
                                          : MouseCursor::LeftRightResizeCursor);
    if (!(h == hover) || cutting)
        repaint();
    hover = h;
    const bool noise = h.note >= 0 && !p.doc[(size_t)h.clip].notes[(size_t)h.note].pitched;
    help(*this,
         cutting ? "Click a note where you want to cut it in two."
         : h.part == Part::left || h.part == Part::right
             ? "Drag this edge to make the note longer or shorter. It sticks to the grid; hold Option to move freely."
         : noise       ? "A breath or a noise. Drag it sideways to move it, or use Level and Mute below."
         : h.note >= 0 ? "Drag up or down to change the note, sideways to change when it is sung. Double-click: "
                         "to the nearest note. Hold Option to move freely."
         : ruler.contains(e.position) ? "Click to listen from here, while your DAW is stopped."
         : overview.contains(e.position)
             ? "All of it. Drag to move the view above."
             : "Drag over notes to select several. Scroll to move, pinch or Cmd-scroll to zoom.");
}
void NoteView::mouseExit(const MouseEvent &) {
    hover = {};
    repaint();
}
void NoteView::mouseDown(const MouseEvent &e) {
    const ScopedLock hold(p.docLock);
    grabKeyboardFocus();
    from = mouse = e.position;
    drag = Drag::none;
    held = {};
    if (p.doc.empty())
        return;
    if (ruler.contains(e.position)) {
        if (!p.clock.playing) {
            if (p.clock.heard >= 0)
                p.stopAudition();
            else
                p.audition(secondsAt(e.position.x), span().second);
        }
        return;
    }
    if (overview.contains(e.position)) {
        drag = Drag::overview;
        mouseDrag(e);
        return;
    }
    held = hitAt(e.position);
    if (cutting) {
        if (held.note >= 0) {
            auto &c = p.doc[(size_t)held.clip];
            const auto &n = c.notes[(size_t)held.note];
            std::vector<pitched::Piece> pieces;
            pitched::layOut(c.take->an, n, 0, pieces);
            const double d = c.samples(secondsAt(e.position.x));
            int64 s = n.b;
            for (auto &q : pieces)
                if (d < (double)q.d1) {
                    s = q.s0 +
                        (int64)((d - (double)q.d0) * (double)(q.s1 - q.s0) / (double)std::max<int64>(1, q.d1 - q.d0));
                    break;
                }
            p.edit();
            if (pitched::Editor{c.take->an, c.notes}.split(held.note, s)) {
                p.changed();
            } else {
                p.undo();
                if (say)
                    say("Too close to the edge of the note to cut there.");
            }
        }
        held = {};
        setSplitting(false);
        if (onSplitDone)
            onSplitDone();
        return;
    }
    const bool more = e.mods.isShiftDown() || e.mods.isCommandDown();
    if (held.note < 0) {
        if (!more)
            selectAll(false);
        wasSelected.clear();
        p.forEachNote([&](Clip &c, int i) { wasSelected.push_back(c.notes[(size_t)i].selected); });
        drag = roll.contains(e.position) ? Drag::box : Drag::none;
        box = {};
        return;
    }
    auto &n = p.doc[(size_t)held.clip].notes[(size_t)held.note];
    if (more)
        n.selected = !n.selected;
    else if (!n.selected) {
        selectAll(false);
        n.selected = true;
    }
    drag = n.selected ? Drag::waiting : Drag::none;
    before = p.doc;
    repaint();
}
void NoteView::mouseDrag(const MouseEvent &e) {
    const ScopedLock hold(p.docLock);
    mouse = e.position;
    if (drag == Drag::overview) {
        const auto [a, b] = span();
        left = a + (e.position.x - overview.getX()) / overview.getWidth() * (b - a) - roll.getWidth() / perSecond / 2;
        clampView();
        repaint();
        return;
    }
    if (drag == Drag::box) {
        box = Rectangle<float>(from, e.position);
        size_t k = 0;
        p.forEachNote([&](Clip &c, int i) {
            c.notes[(size_t)i].selected =
                (k < wasSelected.size() && wasSelected[k]) ||
                (c.plays((double)(c.notes[(size_t)i].from + c.notes[(size_t)i].to) / 2) && boxOf(c, i).intersects(box));
            ++k;
        });
        repaint();
        return;
    }
    if (drag == Drag::none || held.note < 0 || held.clip >= (int)before.size() ||
        held.note >= (int)before[(size_t)held.clip].notes.size())
        return;
    const auto by = e.position - from;
    if (drag == Drag::waiting) { // the first few pixels decide what this is
        if (by.getDistanceFromOrigin() < 4)
            return;
        const auto &n = before[(size_t)held.clip].notes[(size_t)held.note];
        drag = held.part == Part::left                        ? Drag::left
               : held.part == Part::right                     ? Drag::right
               : std::abs(by.y) > std::abs(by.x) && n.pitched ? Drag::pitch
                                                              : Drag::time;
        p.edit();
    }
    p.doc = before;
    auto &clip = p.doc[(size_t)held.clip];
    const auto was = clip.notes[(size_t)held.note];
    const bool free = e.mods.isAltDown();
    auto toGrid = [&](double samples) { // sticks to a line that is close
        const double step = gridBeats(roundToInt(p.value("grid"))), beat = p.clock.beat(clip.seconds(samples)),
                     line = clip.samples(p.clock.time(std::round(beat / step) * step));
        return !free && std::abs(line - samples) / clip.take->rate * perSecond < 7 ? line : samples;
    };
    const double samples = by.x / perSecond * clip.take->rate;
    if (drag == Drag::pitch) {
        const float to = was.pitch - by.y / (float)perNote, delta = (free ? to : snapped(to)) - was.pitch;
        p.forEachNote([&](Clip &c, int i) {
            auto &n = c.notes[(size_t)i];
            if (n.selected && n.pitched)
                n.pitch = jlimit(24.f, 100.f, n.pitch + delta);
        });
    } else if (drag == Drag::time) {
        const double onset = pitched::Editor{clip.take->an, clip.notes}.onset(held.note),
                     move = (toGrid(onset + samples) - onset) / clip.take->rate;
        for (auto &c : p.doc)
            if (c.take->ready())
                pitched::Editor{c.take->an, c.notes}.move(std::llround(move * c.take->rate),
                                                          [&](int i) { return c.notes[(size_t)i].selected; });
    } else {
        pitched::Editor ed{clip.take->an, clip.notes};
        if (drag == Drag::left)
            ed.setFrom(held.note, std::llround(toGrid((double)was.from + samples)));
        else
            ed.setTo(held.note, std::llround(toGrid((double)was.to + samples)));
    }
    p.changed();
    repaint();
}
void NoteView::mouseUp(const MouseEvent &) {
    const ScopedLock hold(p.docLock);
    if (held.note >= 0 && drag != Drag::none && held.clip < (int)p.doc.size() &&
        held.note < (int)p.doc[(size_t)held.clip].notes.size())
        hear(p.doc[(size_t)held.clip], held.note);
    drag = Drag::none;
    before.clear();
    repaint();
}
void NoteView::mouseDoubleClick(const MouseEvent &e) {
    const ScopedLock hold(p.docLock);
    const auto h = hitAt(e.position);
    if (h.note < 0 || cutting || e.mods.isShiftDown() || e.mods.isCommandDown())
        return;
    p.edit();
    p.forEachNote([&](Clip &c, int i) {
        auto &n = c.notes[(size_t)i];
        if (n.selected && n.pitched)
            n.pitch = snapped(n.pitch);
    });
    p.changed();
    held = h;
    drag = Drag::waiting;
    before = p.doc;
}
void NoteView::zoom(double by, float x) {
    const double at = secondsAt(x);
    perSecond *= by;
    clampView();
    left = at - (x - roll.getX()) / perSecond;
    clampView();
    repaint();
}
void NoteView::mouseWheelMove(const MouseEvent &e, const MouseWheelDetails &w) {
    if (e.mods.isCommandDown()) {
        zoom(std::exp(w.deltaY * 2.0), e.position.x);
        return;
    }
    const bool sideways = e.mods.isShiftDown() && w.deltaX == 0;
    left -= (sideways ? w.deltaY : w.deltaX) * 400 / perSecond;
    if (!sideways)
        top += w.deltaY * 200 / perNote;
    clampView();
    repaint();
}
void NoteView::mouseMagnify(const MouseEvent &e, float by) { zoom(by, e.position.x); }

// ============================================================ Commands
void NoteView::setSplitting(bool on) {
    cutting = on;
    repaint();
}
void NoteView::selectAll(bool on) {
    p.forEachNote([on](Clip &c, int i) {
        auto &n = c.notes[(size_t)i];
        n.selected = on && c.plays((double)(n.from + n.to) / 2);
    });
    repaint();
}
void NoteView::muteSelected() {
    if (p.selected() == 0)
        return;
    bool all = true;
    p.forEachNote([&](Clip &c, int i) { all &= !c.notes[(size_t)i].selected || c.notes[(size_t)i].muted; });
    p.edit();
    p.forEachNote([&](Clip &c, int i) {
        if (c.notes[(size_t)i].selected)
            c.notes[(size_t)i].muted = !all;
    });
    p.changed();
}
bool NoteView::keyPressed(const KeyPress &k) {
    const ScopedLock hold(p.docLock);
    const auto mods = k.getModifiers();
    if (k.getKeyCode() == 'Z' && mods.isCommandDown()) {
        if (mods.isShiftDown())
            p.redo();
        else
            p.undo();
        return true;
    }
    if (k.getKeyCode() == 'A' && mods.isCommandDown()) {
        selectAll(true);
        return true;
    }
    if (k == KeyPress::escapeKey) {
        setSplitting(false);
        if (onSplitDone)
            onSplitDone();
        selectAll(false);
        return true;
    }
    if (p.selected() == 0)
        return false;
    if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) {
        muteSelected();
        return true;
    }
    const int up = k.getKeyCode() == KeyPress::upKey     ? 1
                   : k.getKeyCode() == KeyPress::downKey ? -1
                                                         : 0,
              on = k.getKeyCode() == KeyPress::rightKey  ? 1
                   : k.getKeyCode() == KeyPress::leftKey ? -1
                                                         : 0;
    if (up == 0 && on == 0)
        return false;
    p.edit();
    for (auto &c : p.doc) {
        if (!c.take->ready())
            continue;
        for (auto &n : c.notes)
            if (n.selected && n.pitched)
                n.pitch = jlimit(24.f, 100.f, n.pitch + (float)up * (mods.isShiftDown() ? 12.f : 1.f));
        if (on)
            pitched::Editor{c.take->an, c.notes}.move((int64)(on * 0.01 * c.take->rate),
                                                      [&](int i) { return c.notes[(size_t)i].selected; });
    }
    p.changed();
    return true;
}
