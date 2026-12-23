#pragma once

#include "graph_display.hpp"
#include <cmath>

namespace bench::vcf {
using ssd1309::Frame;
using graph::pixel;
constexpr int baseline = 36, bottom = 50, peakHeight = 12;
constexpr int topRow = baseline - peakHeight, tailLength = 27;

// The resonance scale extends below the trace. Leave room for the three
// pixels of the open triangle below its centre at minimum resonance.
constexpr int scaleBottom = ssd1309::height - 1 - 3;

inline void resonanceGuide(Frame& f, int cutoffX, int value, int position, bool live) {
    // Keep the scale on the right unless it would cover the filter bend.
    constexpr int margin = 9, rightEdge = ssd1309::width - margin;
    const bool onLeft = cutoffX + tailLength >= rightEdge;
    const int axis = onLeft ? 3 : ssd1309::width - 4;
    graph::box(f, onLeft ? 0 : rightEdge, topRow, margin, bottom - topRow + 1, false);
    auto coordinate = [](int raw) {
        // Only zero lands on the last tick, leaving room for a near miss.
        return topRow + (scaleBottom - topRow) * (127 - raw) / 127;
    };
    const int target = coordinate(value);
    int pot = coordinate(position);
    if (pot == target && position != value) pot += position > value ? -1 : 1;
    graph::drawGuide(topRow, scaleBottom, target, pot, live,
                     [&](int y, int offset, bool on = true) {
                         pixel(f, axis + (onLeft ? -offset : offset), y, on);
                     });
}

inline int stackedX(int cutoff) { return 43 + (80 * cutoff + 63) / 127; }

// Illustrative low-pass curve, in OLED pixels. Higher resonance sharpens
// the peak. Outside the bend the tails already round to the flat levels.
inline int trace(Frame& f, int cutoff, int resonance, bool preview, int row = -1) {
    const bool stacked = row >= 0;
    const int left = stacked ? 41 : 0;
    const int centre = stacked ? stackedX(cutoff) : graph::guideX(cutoff);
    const int base = stacked ? row - 1 : baseline;
    const int floorY = stacked ? row + 8 : bottom;
    const float q = resonance / 127.0f;
    const float width = 7 - 3.8f * q;
    auto height = [&](float dx) {
        if (stacked) dx *= 128.0f / 85;
        if (dx < -17) return base;
        if (dx > tailLength) return floorY;
        const float z = dx / width;
        const float peak = (stacked ? 7 : peakHeight) * q * std::exp(-0.5f * z * z);
        const float fall = dx <= 0 ? 0 : (floorY - base) * (1 - std::exp(-std::pow(dx / 11.0f, 1.55f)));
        return int(base + 0.5f + fall - peak);
    };

    int previous = height(left - centre), distance = 0, top = 0;
    for (int x = left; x < (stacked ? 126 : int(ssd1309::width)); ++x) {
        const int y = height(x - centre);
        if (x == centre) top = y;
        // Count vertical runs too, so steep sections keep the dash pattern.
        const int step = y < previous ? -1 : 1;
        const int first = y == previous ? y : previous + step;
        for (int row = first; row != y + step; row += step) {
            if (!preview || distance % 5 < 3) pixel(f, x, row);
            ++distance;
        }
        previous = y;
    }
    return top;
}

inline void draw(Frame& f, mks70::Target target, bool editingRes,
                 const mks70::ControlView& freq, const mks70::ControlView& res) {
    const auto& active = editingRes ? res : freq;
    const int cutoff = graph::known(freq, target), resonance = graph::known(res, target);
    const int current = editingRes ? resonance : cutoff;
    const bool live = active.pickup == mks70::Pickup::Live;
    graph::header(f, target, "VCF", editingRes ? "RESONANCE" : "CUTOFF", current);
    if (cutoff < 0 || resonance < 0) {
        graph::text(f, 28, 37, "RECALL PATCH");
        return;
    }
    if (!live && current != active.position)
        trace(f, editingRes ? cutoff : active.position, editingRes ? active.position : resonance, true);
    const int top = trace(f, cutoff, resonance, false);
    // The vertical guide locates cutoff in both views.
    const int x = graph::guideX(cutoff);
    for (int y = top + 3; y <= bottom; y += 3) pixel(f, x, y);
    if (editingRes) resonanceGuide(f, x, current, active.position, live);
    else graph::pickupGuide(f, current, active.position, live);
}
} // namespace bench::vcf
