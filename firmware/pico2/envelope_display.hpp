#pragma once

#include "graph_display.hpp"
#include "panel_map.hpp"
#include <algorithm>
#include <cstdlib>

namespace bench::envelope {
using ssd1309::Frame;
using mks70::Byte;

constexpr bool isStage(Byte address) {
    return (address >= bindings::Env1Attack.address && address <= bindings::Env1Release.address) ||
           (address >= bindings::Env2Attack.address && address <= bindings::Env2Release.address);
}

struct Point { int x, y; };
using Contour = std::array<Point, 5>;
using Levels = std::array<int, 4>;

// Fixed note-off leaves the release in place when attack or decay moves.
// Stage widths show the control positions, independent of real time.
inline Contour points(const Levels& v) {
    constexpr int bottom = 48, peak = 24, noteOff = 86;
    const int a = 4 + (35 * v[0] + 63) / 127;
    const int d = a + (35 * v[1] + 63) / 127;
    const int s = bottom - ((bottom - peak) * v[2] + 63) / 127;
    const int r = noteOff + (37 * v[3] + 63) / 127;
    return {{{4, bottom}, {a, peak}, {d, s}, {noteOff, s}, {r, bottom}}};
}

// Module V1.06, rate table at 0x1AB4. See docs/envelopes/check.py.
// The curve model uses the raw controls with key follow off, as in the preview.
inline constexpr uint16_t coefficients[] = {
    65535, 61685, 58061, 54650, 51440, 48418, 45573, 42896,
    40376, 38004, 35771, 33670, 31692, 29830, 28077, 26428,
    24875, 23414, 22038, 20744, 19525, 18378, 17298, 16282,
    15326, 14425, 13578, 12780, 12029, 11323, 10657, 10031,
     9442,  8887,  8365,  7874,  7411,  6976,  6566,  6180,
     5817,  5475,  5154,  4851,  4566,  4298,  4045,  3808,
     3584,  3373,  3175,  2989,  2813,  2648,  2492,  2346,
     2208,  2078,  1956,  1841,  1733,  1631,  1535,  1445,
     1360,  1280,  1205,  1134,  1068,  1005,   946,   890,
      838,   789,   743,   699,   658,   619,   583,   549,
      516,   486,   457,   431,   405,   381,   359,   338,
      318,   299,   282,   265,   250,   235,   221,   208,
      196,   184,   174,   163,   154,   145,   136,   128,
      121,   114,   107,   101,    95,    89,    84,    79,
       74,    70,    66,    62,    58,    55,    52,    49,
       46,    43,    41,    38,    36,    34,    32,    30,
};
static_assert(std::size(coefficients) == 128);

struct Ramp {
    int from, to, coefficient;

    // The step depends only on the high byte of the current level. Advance
    // a whole run of equal steps at once, even for very long release times.
    int advance(int& level, int ticks) const {
        const bool rising = from < to;
        if (rising && coefficient == 65535 && ticks && level != to) {
            level = to; // Attack at zero jumps directly to the peak.
            return 1;
        }
        int elapsed = 0;
        while (elapsed < ticks && level != to) {
            const int hi = level >> 8;
            const int factor = rising ? std::min(255, 319 - hi) : std::max(1, hi - (to >> 8));
            const int delta = coefficient * factor >> 8;
            if (!delta) break; // Integer rounding can end a tail above its target.
            // Stop at the target itself when a step lands exactly on it.
            const int low = level & 255;
            const int distance = std::min(rising ? 256 - low : low + 1, std::abs(to - level));
            const int run = (distance + delta - 1) / delta;
            const int n = std::min(run, ticks - elapsed);
            level = rising ? std::min(to, level + n * delta) : std::max(to, level - n * delta);
            elapsed += n;
        }
        return elapsed;
    }
};

inline void trace(Frame& f, const Levels& v, bool preview, const Contour& p) {
    int phase = 0;
    for (unsigned j = 0; j < 4; ++j) {
        const auto start = p[j];
        const int dx = p[j+1].x - start.x, dy = p[j+1].y - start.y;
        const int steps = std::max(dx, std::abs(dy));
        if (!steps) continue;

        const int sustain = v[2] * 512;
        const Ramp ramp{j == 0 ? 0 : j == 1 ? 65535 : sustain,
                        j == 0 ? 65535 : j == 1 ? sustain : 0, coefficients[v[j]]};
        // Find the changing part of the stage, then resample it in constant
        // space. Zero attack is vertical. Sustain and flat stages need no ramp.
        int end = ramp.from;
        const int ticks = dx && dy ? ramp.advance(end, 65535) : 0;
        const int count = ticks ? steps * 6 : steps;
        int level = ramp.from, tick = 0;
        int lastX = -1, lastY = start.y;
        auto dot = [&](int x, int y) {
            if (x == lastX && y == lastY) return;
            if (!preview || phase++ % 5 < 3) graph::pixel(f, x, y);
            lastX = x;
            lastY = y;
        };
        for (int k = 0; k <= count; ++k) {
            const int x = start.x + (k * dx + count / 2) / count;
            int y = (start.y * count + k * dy + count / 2) / count;
            if (ticks) {
                const int pos = k * ticks;
                const int whole = pos / count;
                ramp.advance(level, whole - tick);
                tick = whole;
                int next = level;
                ramp.advance(next, 1);
                // Interpolate between updates, preserving the two screen anchors.
                const int progress = (level - ramp.from) * count + (next - level) * (pos % count);
                const int span = std::abs(end - ramp.from) * count;
                y = (start.y * span + dy * std::abs(progress) + span / 2) / span;
            }
            while (std::abs(y - lastY) > 1) dot(x, lastY + (y > lastY ? 1 : -1));
            dot(x, y);
        }
    }
}

inline void trace(Frame& f, const Levels& v, bool preview) {
    trace(f, v, preview, points(v));
}

inline void stacked(Frame& f, const Levels& v, unsigned stage, int row) {
    // Fit the same stage proportions into 84 horizontal intervals.
    const int bottom = row + 8, top = row - 8;
    const auto span = [](int width, int value) {
        return (84 * width * value + 119 * 127 / 2) / (119 * 127);
    };
    const int a = 41 + span(35, v[0]), d = a + span(35, v[1]);
    const int s = bottom - (16 * v[2] + 63) / 127;
    const int off = 41 + span(82, 127);
    const Contour p{{{41,bottom}, {a,top}, {d,s}, {off,s}, {off + span(37,v[3]),bottom}}};
    trace(f, v, false, p);
    auto marker = p[stage + 1];
    if (stage == 2) marker.x = (d + off + 1) / 2;
    graph::box(f, marker.x - 1, marker.y - 1, 3, 3);
}

inline void phaseBoxes(Frame& f, const Contour& p, const Levels& values, unsigned stage) {
    constexpr const char* letters[]{"A", "D", "S", "R"};
    constexpr int top = 53, bottom = 63;
    // Adjacent boxes share a divider. Collapsed stages share the same dot grid.
    const int width = p.back().x - p.front().x + 1;
    graph::box(f, p.front().x, top, width, 1);
    graph::box(f, p.front().x, bottom, width, 1);
    for (const auto& point : p) {
        graph::box(f, point.x, top, 1, bottom - top + 1);
        for (int y = top - 3; y >= point.y + 2; y -= 3)
            graph::pixel(f, point.x, y);
    }
    for (unsigned j = 0; j < values.size(); ++j) {
        const int left = p[j].x, right = p[j+1].x;
        const bool selected = j == stage;
        // Fill only the interior so shared dividers stay lit, even during pickup.
        if (selected && right - left > 1)
            graph::box(f, left + 1, top + 1, right - left - 1, bottom - top - 1);
        // Leave a column of background on each side of the five-pixel letter.
        if (values[j] && right - left >= 8)
            graph::text(f, (left + right + 1) / 2 - 2, top + 2, letters[j], selected);
    }
}

inline void draw(Frame& f, mks70::Target target, Byte address, const mks70::PanelController& panel) {
    constexpr const char* labels[]{"ATTACK", "DECAY", "SUSTAIN", "RELEASE"};
    const bool second = address >= bindings::Env2Attack.address;
    const Byte first = second ? bindings::Env2Attack.address : bindings::Env1Attack.address;
    const unsigned stage = address - first;
    Levels values{};
    for (unsigned j = 0; j < values.size(); ++j)
        values[j] = graph::known(panel.view(first + j), target);
    graph::header(f, target, second ? "ENV 2" : "ENV 1", labels[stage], values[stage]);
    if (std::find(values.begin(), values.end(), -1) != values.end()) {
        graph::text(f, 28, 37, "RECALL PATCH");
        return;
    }

    const auto active = panel.view(address);
    const bool live = active.pickup == mks70::Pickup::Live;
    const auto solid = points(values);
    phaseBoxes(f, solid, values, stage);
    if (!live && active.position != values[stage]) {
        auto preview = values;
        preview[stage] = active.position;
        trace(f, preview, true);
    }
    trace(f, values, false);
    Point marker = solid[stage + 1];
    if (stage == 2) marker.x = (solid[2].x + solid[3].x + 1) / 2;
    graph::box(f, marker.x - 2, marker.y - 2, 6, 6);
    if (!live) graph::box(f, marker.x - 1, marker.y - 1, 4, 4, false);
}
} // namespace bench::envelope
