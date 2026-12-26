#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

// A drawn curve over one loop. x runs 0 to 1. Time curves: y is how far back to play from, in loops (0 = live, up to
// 2). Volume curves: y is the gain, 0 to 1. Two points at the same x make a jump. Because x and y of a time curve share
// a unit, its speed is simply 1 - slope: flat plays normally, a slope of 1 stands still, a slope of 2 plays backwards.
struct Point {
    double x = 0, y = 0, bend = 0; // bend, -1 to 1, shapes the line from this point to the next
    bool operator==(const Point &o) const { return x == o.x && y == o.y && bend == o.bend; }
};

namespace shape {
constexpr double maxBack = 2.0, bendRange = 10.0;
constexpr int maxPoints = 256;

// Exponential bend. Any part of one is another one, so curves can be cut without changing their shape.
inline double at(double u, double bend) {
    const double k = bend * bendRange;
    return std::abs(k) < 1.0e-4 ? u : std::expm1(k * u) / std::expm1(k);
}
inline double slopeAt(double u, double bend) {
    const double k = bend * bendRange;
    return std::abs(k) < 1.0e-4 ? 1.0 : k * std::exp(k * u) / std::expm1(k);
}
} // namespace shape

struct Curve {
    std::vector<Point> points;

    static Curve flat(double y) { return {{{0, y, 0}, {1, y, 0}}}; }
    bool operator==(const Curve &o) const { return points == o.points; }
    bool isFlatAt(double y) const {
        return std::all_of(points.begin(), points.end(), [y](auto &p) { return std::abs(p.y - y) < 1.0e-9; });
    }
    double highest() const {
        double m = 0;
        for (auto &p : points)
            m = std::max(m, p.y);
        return m;
    }

    // The index of the segment that plays at x (it starts at points[i]), or -1.
    int segmentAt(double x) const {
        for (int i = (int)points.size() - 2; i >= 0; --i)
            if (points[(size_t)i].x <= x && points[(size_t)i + 1].x > points[(size_t)i].x &&
                x <= points[(size_t)i + 1].x)
                return i;
        return -1;
    }
    double valueAt(double x) const {
        const int i = segmentAt(x);
        if (i < 0)
            return points.empty() ? 0 : points.back().y;
        const auto &a = points[(size_t)i], &b = points[(size_t)i + 1];
        return a.y + (b.y - a.y) * shape::at((x - a.x) / (b.x - a.x), a.bend);
    }

    // The part between x0 and x1, cut exactly.
    std::vector<Point> slice(double x0, double x1) const {
        std::vector<Point> out;
        for (size_t i = 0; i + 1 < points.size(); ++i) {
            const auto &a = points[i], &b = points[i + 1];
            const double l = std::max(a.x, x0), r = std::min(b.x, x1), w = b.x - a.x;
            if (w <= 0 || r - l <= 1.0e-9)
                continue;
            auto y = [&](double x) {
                return x == a.x ? a.y : x == b.x ? b.y : a.y + (b.y - a.y) * shape::at((x - a.x) / w, a.bend);
            };
            append(out, {l, y(l), a.bend * (r - l) / w});
            append(out, {r, y(r), 0});
        }
        return out;
    }
    // Swaps in new points between x0 and x1 and leaves the sound of everything outside alone.
    void replace(double x0, double x1, const std::vector<Point> &with) {
        auto out = slice(0, x0);
        for (auto &p : with)
            append(out, p);
        for (auto &p : slice(x1, 1))
            append(out, p);
        if (out.size() < 2 || (int)out.size() > shape::maxPoints)
            return;
        out.front().x = 0;
        out.back().x = 1;
        points = std::move(out);
        tidy();
    }
    void mirror(double x0, double x1) {
        auto s = slice(x0, x1);
        std::vector<Point> r;
        for (size_t i = s.size(); i-- > 0;)
            r.push_back({x0 + x1 - s[i].x, s[i].y, i > 0 ? -s[i - 1].bend : 0});
        replace(x0, x1, r);
    }
    void flip(double x0, double x1, bool volume) {
        auto s = slice(x0, x1);
        double lo = 0, hi = 1;
        if (!volume) {
            lo = 9;
            hi = 0;
            for (auto &p : s) {
                lo = std::min(lo, p.y);
                hi = std::max(hi, p.y);
            }
        }
        for (auto &p : s)
            p.y = lo + hi - p.y;
        replace(x0, x1, s);
    }
    // Copies x0..x1 to the right until the loop is full.
    void repeatToEnd(double x0, double x1) {
        const double w = x1 - x0;
        if (w < 1.0e-4)
            return;
        const auto s = slice(x0, x1);
        std::vector<Point> out;
        for (double at = x0; at < 1 - 1.0e-6 && (int)out.size() < shape::maxPoints; at += w)
            for (auto p : s) {
                p.x = std::min(1.0, p.x - x0 + at);
                append(out, p);
                if (p.x >= 1)
                    break;
            }
        if (const double end = x0 + w * std::floor((1 - x0) / w + 1.0e-6);
            end < 1 - 1.0e-6) { // the last copy does not fit: cut it where the loop ends
            while (!out.empty() && out.back().x > end + 1.0e-9)
                out.pop_back();
            Curve part{s};
            for (auto p : part.slice(x0, x0 + 1 - end)) {
                p.x += end - x0;
                append(out, p);
            }
        }
        replace(x0, 1, out);
    }
    // Plays the whole curve twice per loop, at the same speeds.
    void twice(bool volume) {
        if ((int)points.size() * 2 > shape::maxPoints)
            return;
        std::vector<Point> out;
        for (double at : {0.0, 0.5})
            for (auto p : points)
                append(out, {at + p.x / 2, volume ? p.y : p.y / 2, p.bend});
        points = std::move(out);
        tidy();
    }
    // Drops points that change nothing.
    void tidy() {
        for (size_t i = 1; i + 1 < points.size();) {
            const auto &a = points[i - 1], &b = points[i], &c = points[i + 1];
            const bool stacked = a.x == b.x && b.x == c.x;
            const bool straight = b.x > a.x && c.x > b.x && a.bend == 0 && b.bend == 0 &&
                                  std::abs((b.y - a.y) * (c.x - b.x) - (c.y - b.y) * (b.x - a.x)) < 1.0e-9;
            if (stacked || straight)
                points.erase(points.begin() + (long)i);
            else
                ++i;
        }
        while (points.size() > 2 && points[1].x <= 0)
            points.erase(points.begin());
        while (points.size() > 2 && points[points.size() - 2].x >= 1)
            points.pop_back();
    }

private:
    static void append(std::vector<Point> &out, Point p) {
        if (!out.empty() && std::abs(out.back().x - p.x) < 1.0e-9 && std::abs(out.back().y - p.y) < 1.0e-9)
            out.back().bend = p.bend;
        else {
            if (!out.empty() && std::abs(out.back().x - p.x) < 1.0e-9)
                p.x = out.back().x;
            out.push_back(p);
        }
    }
};

// A curve ready for the audio thread: fixed size, no allocation, jumps found in advance so they can be faded before
// they happen.
struct Track {
    struct Segment {
        double x0 = 0, x1 = 1, y0 = 0, y1 = 0, bend = 0;
        int nextJump = -1;
        double jumpRoom = 0;
        double scale = 0; // for bent segments: 1 / expm1 (k)
        double startSlope = 0;
    };
    Segment seg[shape::maxPoints];
    int count = 0;

    void build(const Curve &c, bool volume) {
        count = 0;
        for (size_t i = 0; i + 1 < c.points.size() && count < shape::maxPoints; ++i) {
            const auto &a = c.points[i], &b = c.points[i + 1];
            const double w = b.x - a.x;
            if (w <= 1.0e-9)
                continue;
            // An almost vertical line is meant as a jump. Played literally it would only be a click.
            const bool steep = volume ? w < 0.0015 && std::abs(b.y - a.y) > 0.01 : std::abs(1 - (b.y - a.y) / w) > 64;
            seg[count++] = {a.x, b.x, a.y, steep ? a.y : b.y, steep ? 0 : a.bend};
        }
        if (count == 0) {
            seg[0] = {};
            seg[0].y0 = seg[0].y1 = volume ? 1 : 0;
            count = 1;
        }
        seg[0].x0 = 0;
        seg[count - 1].x1 = 1;
        for (int i = 0; i < count; ++i) {
            auto &q = seg[i];
            const double k = q.bend * shape::bendRange;
            q.scale = std::abs(k) < 1.0e-4 ? 0 : 1 / std::expm1(k);
            q.startSlope = (q.y1 - q.y0) / (q.x1 - q.x0) * shape::slopeAt(0, q.bend);
        }
        double last = 0;
        for (int i = 0, from = 0; i < count; ++i)
            if (std::abs(seg[i].y1 - seg[(i + 1) % count].y0) > 1.0e-7) {
                for (; from <= i; ++from) {
                    seg[from].nextJump = i;
                    seg[from].jumpRoom = seg[i].x1 - last;
                }
                last = seg[i].x1;
            }
    }
    struct Look {
        double y, slope, nextY = 0, nextSlope = 0, toJump = 1.0e9, room = 0;
    };
    // The value at x, and the jump coming up. hint remembers the last segment so this stays cheap.
    Look look(double x, int &hint) const {
        if (hint >= count || x < seg[hint].x0)
            hint = 0;
        while (hint < count - 1 && x >= seg[hint].x1)
            ++hint;
        const auto &s = seg[hint];
        const double w = s.x1 - s.x0, u = std::clamp((x - s.x0) / w, 0.0, 1.0), h = s.y1 - s.y0;
        // The same as shape::at and shape::slopeAt, with everything that stays the same worked out before.
        double at = u, slope = 1;
        if (s.scale != 0) {
            const double k = s.bend * shape::bendRange, e = std::expm1(k * u);
            at = e * s.scale;
            slope = k * (e + 1) * s.scale;
        }
        Look l{s.y0 + h * at, h / w * slope};
        if (s.nextJump >= 0) {
            const auto &n = seg[(s.nextJump + 1) % count];
            l.toJump = seg[s.nextJump].x1 - x;
            l.room = s.jumpRoom;
            l.nextY = n.y0;
            l.nextSlope = n.startSlope;
        }
        return l;
    }
};
