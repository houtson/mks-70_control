#pragma once

#include "controller.hpp"
#include "block_font.hpp"
#include "font.hpp"
#include "ssd1309.hpp"
#include <cstdlib>
#include <string_view>

namespace bench::graph {
using ssd1309::Frame;
using mks70::Byte;

// BB30 covers both envelopes (docs/gu280/parameters.csv) and matches the
// measured filter scale (docs/pico-vcf-map). Only the digits use it.
inline constexpr Byte scale[] = {
     0, 0, 1, 1, 2, 3, 4, 5, 6, 7, 7, 8, 9,10,10,11,
    12,13,14,14,15,16,17,17,18,19,20,21,21,22,23,24,
    24,25,26,27,28,28,29,30,31,31,32,33,34,35,35,36,
    37,38,38,39,40,41,42,42,43,44,45,45,46,47,48,49,
    50,50,51,52,53,53,54,55,56,56,57,58,59,60,60,61,
    62,63,63,64,65,66,67,67,68,69,70,70,71,72,73,74,
    74,75,76,77,77,78,79,80,81,81,82,83,84,84,85,86,
    87,88,89,90,91,92,93,94,95,96,97,98,99,99,99,99
};
static_assert(std::size(scale) == 128);

inline void pixel(Frame& f, int x, int y, bool on = true) {
    auto& column = f[(y / 8) * ssd1309::width + x];
    const Byte mask = 1u << (y % 8);
    if (on) column |= mask;
    else column &= ~mask;
}

inline void box(Frame& f, int x, int y, int w, int h, bool on = true) {
    for (int i = 0; i < w; ++i)
        for (int j = 0; j < h; ++j) pixel(f, x + i, y + j, on);
}

constexpr int guideLeft = 4, guideRight = 123;
constexpr int guideX(int value) { return guideLeft + ((guideRight - guideLeft) * value + 63) / 127; }

// Draw the same open triangle and square along either axis. The caller
// maps the along/across coordinates to the display.
template<typename Dot>
inline void drawGuide(int start, int end, int target, int pot, bool live, Dot dot) {
    for (int i = start; i <= end; i += 3)
        if (std::abs(i - target) > 2 && (live || std::abs(i - pot) > 3)) dot(i, 0);
    if (!live) {
        for (int i = -3; i <= 3; ++i) {
            dot(pot + i, std::abs(i) - 2);
            dot(pot + i, 2);
        }
    }
    // Keep the square hollow even as the two markers overlap.
    for (int i = -2; i <= 2; ++i)
        for (int j = -2; j <= 2; ++j)
            dot(target + i, j, live || std::abs(i) == 2 || std::abs(j) == 2);
}

inline void pickupGuide(Frame& f, int value, int position, bool live) {
    const int target = guideX(value);
    int pot = guideX(position);
    // Preserve direction when adjacent MIDI values share a display pixel.
    if (pot == target && position != value) pot += position > value ? 1 : -1;
    drawGuide(guideLeft, guideRight, target, pot, live,
              [&](int x, int offset, bool on = true) { pixel(f, x, 56 + offset, on); });
}

inline void text(Frame& f, int x, int y, const char* s, bool inverse = false, int size = 1) {
    for (; *s; ++s, x += 6 * size) {
        const auto& glyph = echo::font::glyph(*s);
        for (int i = 0; i < 5; ++i)
            for (int j = 0; j < 7; ++j)
                if (glyph[i] & (1u << j)) box(f, x + i * size, y + j * size, size, size, !inverse);
    }
}

// Fixed advance leaves room for the sign even at the centre of a tuning range.
inline void readout(Frame& f, int x, int y, std::string_view label, bool large = false) {
    constexpr std::string_view alphabet = block::alphabet;
    const int factor = large ? 2 : 1;
    for (const char ch : label) {
        const auto index = alphabet.find(ch);
        if (index != alphabet.npos) {
            for (int j = 0; j < 14 * factor; ++j) {
                const auto bits = large ? block::large[index][j] : block::compact[index][j];
                for (int i = 0; i < 10 * factor; ++i)
                    if (bits & (1u << i)) pixel(f, x + i, y + j);
            }
        }
        x += 12 * factor;
    }
}

inline void digits(Frame& f, int raw) {
    char label[] = "--";
    if (raw >= 0) {
        label[0] = '0' + scale[raw] / 10;
        label[1] = '0' + scale[raw] % 10;
    }
    readout(f, 105, 4, label);
}

inline void badge(Frame& f, mks70::Target target) {
    box(f, 0, 0, 39, 11);
    if (target == mks70::Target::Both) text(f, 8, 2, "BOTH", true);
    else text(f, 2, 2, target == mks70::Target::A ? "TONE A" : "TONE B", true);
}

inline void header(Frame& f, mks70::Target target, const char* group, const char* label, int raw) {
    f.fill(0);
    badge(f, target);
    text(f, 45, 1, group);
    text(f, 45, 13, label);
    digits(f, raw);
}

inline int known(const mks70::ControlView& v, mks70::Target target) {
    const auto& t = v.tones[target == mks70::Target::B ? 1 : 0];
    return t.source == mks70::Source::Unknown ? -1 : int(t.value);
}
} // namespace bench::graph
