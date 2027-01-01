#include "Lens.h"

static constexpr float from = -2.356194f, to = 2.356194f; // the ring, from its top

Lens::Lens(DiopterProcessor &pr)
    : p(pr), window((size_t)fft.getSize()), spectrum((size_t)fft.getSize() * 2),
      link(*pr.state.getParameter("focus"), *this) {
    setSliderStyle(RotaryHorizontalVerticalDrag);
    setTextBoxStyle(TextBoxBelow, false, 110, 28);
    setColour(textBoxOutlineColourId, juce::Colours::transparentBlack);
    getProperties().set("big", true);
    setTitle("Focus");
    setWantsKeyboardFocus(true);
    setMouseDragSensitivity(320);
    help(*this, "Turn it down to blur the sound and up to make it sharp.");
    juce::dsp::WindowingFunction<float>::fillWindowingTables(window.data(), window.size(),
                                                             juce::dsp::WindowingFunction<float>::hann, false);
    juce::Random random(11);
    const int count = 170;
    std::vector<float> order;
    for (int i = 0; i < count; ++i)
        order.push_back((float)i / (count - 1));
    for (int i = count; --i > 0;)
        std::swap(order[(size_t)i], order[(size_t)random.nextInt(i + 1)]);
    for (int i = 0; i < count; ++i) { // a sunflower's pattern, a little shaken: scattered, with no bare patches
        const float far = std::sqrt(((float)i + 0.5f) / count) * 0.94f, angle = (float)i * 2.399963f,
                    f = order[(size_t)i];
        const auto shake = juce::Point<float>(random.nextFloat() - 0.5f, random.nextFloat() - 0.5f) * 0.12f;
        auto at = juce::Point<float>(std::cos(angle), std::sin(angle)) * far + shake;
        if (at.getDistanceFromOrigin() > 0.95f)
            at *= 0.95f / at.getDistanceFromOrigin();
        lights.push_back({at, 45 * std::pow(320.f, f), (1.25f - 0.6f * f) * (0.75f + 0.5f * random.nextFloat()),
                          random.nextFloat() * 0.9f, random.nextFloat() < 0.6f});
    }
    iris.addPolygon({}, 7, 1, 0);
}

void Lens::resized() {
    Slider::resized();
    if (auto *box = getChildComponent(0)) // the number, in the gap of the ring
        box->setBounds(getWidth() / 2 - 55, getHeight() - 30, 110, 28);
}

void Lens::listen(bool playing) {
    auto &v = p.view();
    const int n = fft.getSize();
    const float rate = v.rate;
    if (playing && rate > 0) {
        const auto end = v.soundAt.load(std::memory_order_acquire);
        for (int i = 0; i < n; ++i)
            spectrum[(size_t)i] = window[(size_t)i] * v.sound[(end - (juce::uint32)(n - i)) % v.sound.size()].load(
                                                          std::memory_order_relaxed);
        std::fill(spectrum.begin() + n, spectrum.end(), 0.f);
        fft.performFrequencyOnlyForwardTransform(spectrum.data(), true);
    }
    for (auto &l : lights) {
        float level = 0;
        if (playing && rate > 0) {
            const float bin = l.hz * (float)n / rate;
            const int lo = juce::jlimit(1, n / 2 - 1, (int)(bin * 0.97f)),
                      hi = std::min(n / 2, std::max(lo + 1, (int)(bin * 1.03f)));
            for (int k = lo; k <= hi; ++k)
                level = std::max(level, spectrum[(size_t)k]);
            // Highs are quieter in music, so they count for more.
            const float db = juce::Decibels::gainToDecibels(level * 4 / (float)n) + 3 * std::log2(l.hz / 200);
            level = juce::jlimit(0.f, 1.f, (db + 62) / 52);
        }
        l.level = level > l.level ? l.level + 0.75f * (level - l.level) : l.level + 0.16f * (level - l.level);
        if (l.level < 0.004f)
            l.level = 0;
    }
}

void Lens::refresh() {
    auto &v = p.view();
    const auto at = v.soundAt.load();
    quietTicks = at == heardAt ? quietTicks + 1 : 0;
    heardAt = at;
    const bool playing = quietTicks < 6;
    if (playing) {
        blur = std::abs(v.blur.load());
    } else { // nothing runs while the song is stopped, so show where the controls are
        const float want = std::abs(1 - (p.value("depth") + p.value("focus")) * 0.01f);
        blur += 0.4f * (want - blur);
        if (std::abs(want - blur) < 0.002f)
            blur = want;
    }
    listen(playing);
    shown.add(blur, 0.002f);
    for (auto &l : lights)
        shown.add(l.level, 0.02f);
    if (shown.changed(getValue(), isMouseOverOrDragging(), hasKeyboardFocus(true)))
        repaint();
}

void Lens::paint(juce::Graphics &g) {
    const auto c = centre();
    g.setColour(col::well);
    g.fillEllipse(juce::Rectangle<float>(2 * radius, 2 * radius).withCentre(c));
    {
        const juce::Graphics::ScopedSaveState keep(g);
        juce::Path glass;
        glass.addEllipse(juce::Rectangle<float>(2 * radius, 2 * radius).withCentre(c));
        g.reduceClipRegion(glass);
        drawLights(g);
    }
    drawRing(g);
    draw::put(g, "Focus", {c.x - 60, (float)getHeight() - 52, 120, 20}, Look::text(theme::labelText + 1, true),
              col::text);
}

void Lens::drawLights(juce::Graphics &g) const {
    const auto c = centre();
    const float open = std::pow(blur, 0.8f);
    for (auto &l : lights) {
        const float lit = 0.10f + 0.90f * l.level;
        // A lens pulls the picture in a little as it goes out of focus.
        const auto at = c + l.at * radius * (1 - 0.07f * open);
        const auto k = l.pink ? col::ion : col::sig;
        const float dot = (1.6f + 1.9f * l.level) * l.size, disc = (12 + 21 * l.level) * l.size * open;
        // The same light spread over a bigger disc is fainter.
        const float sharp = juce::jlimit(0.f, 1.f, 1 - 5 * open), soft = juce::jmin(1.f, 6 * open);
        if (sharp > 0) {
            auto ball = [&](float r, float alpha) {
                g.setColour(k.withAlpha(alpha * sharp));
                g.fillEllipse(juce::Rectangle<float>(2 * r, 2 * r).withCentre(at));
            };
            ball(dot * 3, 0.10f * lit);
            ball(dot * 1.9f, 0.22f * lit);
            ball(dot, 0.25f + 0.75f * lit);
        }
        if (soft > 0) {
            const float r = dot + disc;
            const auto place = juce::AffineTransform::rotation(l.turn).scaled(r).translated(at);
            const float alpha = soft * lit * juce::jmap(open, 0.50f, 0.15f);
            g.setColour(k.withAlpha(alpha));
            g.fillPath(iris, place);
            auto edge = iris;
            edge.applyTransform(place);
            g.setColour(k.withAlpha(std::min(1.f, alpha * 1.6f)));
            g.strokePath(edge, juce::PathStrokeType(1));
        }
    }
}

void Lens::drawRing(juce::Graphics &g) const {
    const auto c = centre();
    constexpr int ticks = 100;
    const float value = (float)(getValue() / getMaximum());
    juce::Path unlit;
    for (int i = 0; i <= ticks; ++i) {
        const float u = (float)i / ticks, a = from + u * (to - from), in = radius + 14,
                    out = in + (i % 10 ? 12.f : 18.f);
        const juce::Line<float> tick(c.getPointOnCircumference(in, a), c.getPointOnCircumference(out, a));
        if (u > value + 0.001f) {
            unlit.addLineSegment(tick, theme::knobTickWidth);
            continue;
        }
        const float near = value > 0 ? u / value : 1, bright = theme::litFrom + (1 - theme::litFrom) * near * near;
        g.setColour(col::ion.withAlpha(theme::halo * bright));
        g.drawLine(tick, theme::knobLitWidth + 4);
        g.setColour(col::raised.interpolatedWith(col::ion, bright));
        g.drawLine(tick, theme::knobLitWidth + 0.4f);
    }
    g.setColour(col::rule);
    g.fillPath(unlit);
    const float a = from + value * (to - from);
    juce::Path hand;
    hand.startNewSubPath(c.getPointOnCircumference(radius + 8, a));
    hand.lineTo(c.getPointOnCircumference(radius + 30, a));
    g.setColour(isMouseOverOrDragging() || hasKeyboardFocus(true) ? col::text : col::text.withAlpha(0.9f));
    g.strokePath(hand, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
