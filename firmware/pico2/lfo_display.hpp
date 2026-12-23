#pragma once

#include "graph_display.hpp"
#include "panel_map.hpp"
#include <cstdlib>

namespace bench::lfo {
using mks70::Byte;
using ssd1309::Frame;

constexpr bool isControl(Byte address) {
    return address == bindings::LfoWave.address || address == bindings::LfoDelay.address ||
           address == bindings::LfoRate.address;
}

// Display geometry from Option A. One cycle spans round(68 * (14/68)^(rate/127))
// pixels. This is a visual scale, independent of the rack's physical timing.
inline constexpr Byte periods[] = {
    68, 67, 66, 66, 65, 64, 63, 62, 62, 61, 60, 59, 59, 58, 57, 56,
    56, 55, 54, 54, 53, 52, 52, 51, 50, 50, 49, 49, 48, 47, 47, 46,
    46, 45, 45, 44, 43, 43, 42, 42, 41, 41, 40, 40, 39, 39, 38, 38,
    37, 37, 36, 36, 36, 35, 35, 34, 34, 33, 33, 33, 32, 32, 31, 31,
    31, 30, 30, 30, 29, 29, 28, 28, 28, 27, 27, 27, 26, 26, 26, 25,
    25, 25, 25, 24, 24, 24, 23, 23, 23, 22, 22, 22, 22, 21, 21, 21,
    21, 20, 20, 20, 20, 19, 19, 19, 19, 18, 18, 18, 18, 18, 17, 17,
    17, 17, 16, 16, 16, 16, 16, 15, 15, 15, 15, 15, 15, 14, 14, 14,
};
static_assert(std::size(periods) == 128);
constexpr int centre = 38, amplitude = 12;

constexpr int onset(int delay) { return graph::guideLeft + (52 * delay + 63) / 127; }

inline int height(int wave, int x, int period, int amplitude = lfo::amplitude) {
    // Native selector order is Random, Square, Triangle. Keep the random
    // example repeatable as the user changes delay or switches controls.
    constexpr int8_t levels[]{78,-44,37,-94,14,98,-63,54,22,-80,81,-15,66,-46,20,-82,47,94,-33};
    if (wave == 0) {
        const int level = levels[(2 * x / period) % std::size(levels)];
        return ((level + 100) * amplitude + 50) / 100 - amplitude;
    }
    const int phase = x % period;
    if (wave == 1) return 2 * phase < period ? amplitude : -amplitude;
    const int triangle = period - std::abs((4 * phase + period) % (4 * period) - 2 * period);
    return (amplitude * (triangle + period) + period / 2) / period - amplitude;
}

inline void trace(Frame& f, int wave, int start, int period,
                  int left = graph::guideLeft, int right = graph::guideRight, int row = centre) {
    graph::box(f, left, row, start - left + 1, 1);
    int last = row;
    for (int x = start; x <= right; ++x) {
        const int y = row - height(wave, (x - start) * 119, period * (right - left),
                                   left == graph::guideLeft ? amplitude : 8);
        do {
            if (last != y) last += y > last ? 1 : -1;
            graph::pixel(f, x, last);
        } while (last != y);
    }
}

inline constexpr const char* names[]{"RND", "SQR", "TRI"};

inline void draw(Frame& f, mks70::Target target, Byte address, const mks70::PanelController& panel) {
    using namespace bindings;
    const auto waves = panel.view(LfoWave.address);
    const auto delays = panel.view(LfoDelay.address);
    const auto rates = panel.view(LfoRate.address);
    const int wave = waves.displayedChoice(*LfoWave.definition(), target == mks70::Target::B ? 1 : 0);
    const int delay = graph::known(delays, target), rate = graph::known(rates, target);
    const bool editingWave = address == LfoWave.address, editingDelay = address == LfoDelay.address;
    if (editingWave) {
        f.fill(0);
        graph::badge(f, target);
        graph::text(f, 45, 1, "LFO");
        graph::text(f, 45, 13, "WAVE");
        graph::text(f, 93, 4, wave < 0 ? "---" : names[wave], false, 2);
    } else {
        graph::header(f, target, "LFO", editingDelay ? "DELAY" : "RATE", editingDelay ? delay : rate);
    }
    if (wave < 0 || delay < 0 || rate < 0) {
        graph::text(f, 28, 37, "RECALL PATCH");
        return;
    }

    // Switching controls changes only the header and the guide below the trace.
    trace(f, wave, onset(delay), periods[rate]);
    if (editingWave) return;
    const auto& control = editingDelay ? delays : rates;
    graph::pickupGuide(f, editingDelay ? delay : rate, control.position, control.pickup == mks70::Pickup::Live);
}
} // namespace bench::lfo
