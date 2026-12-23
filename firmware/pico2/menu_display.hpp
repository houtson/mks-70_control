#pragma once

#include "graph_display.hpp"
#include <algorithm>
#include <cstring>

namespace bench::menu {
using ssd1309::Frame;

// The 14-pixel status text at y=21 spans three OLED pages.
inline void tall(Frame& f, int x, int y, const char* text, int pitch, int end = 128) {
    for (; *text && x + 5 <= end; ++text, x += pitch) {
        const auto& glyph = echo::font::glyph(*text);
        for (int i = 0; i < 5; ++i)
            for (int j = 0; j < 7; ++j)
                if (glyph[i] & (1u << j)) graph::box(f, x + i, y + 2*j, 1, 2);
    }
}

inline void heading(Frame& f, const char* label, const char* info = "", bool badge = false) {
    const int edge = 127 - 6 * int(std::strlen(info));
    tall(f, badge ? 45 : 2, 0, label, 8, *info ? edge - 3 : 128);
    if (*info) graph::text(f, edge, 4, info);
    graph::box(f, 0, 16, 128, 1);
}

inline void footer(Frame& f, const char* text) {
    graph::box(f, 0, 50, 128, 1);
    graph::text(f, 3, 54, text);
}

inline void outline(Frame& f, int x, int y, int w, int h) {
    graph::box(f, x, y, w, h);
    graph::box(f, x+1, y+1, w-2, h-2, false);
}

struct Layout {
    int rows = 4, top = 18, bottom = 64;
};

// The thumb follows the visible window. The cursor can move within a
// stationary window at either end. Omit the track for short lists.
template<class Label>
void list(Frame& f, int count, int cursor, Label label, Layout area = {}, int saved = -1) {
    const int rows = area.rows, height = area.bottom - area.top;
    const int first = std::clamp(cursor - 1, 0, std::max(0, count - rows));
    const int width = count > rows ? 119 : 128;
    if (count > rows) {
        const int track = height - 4;
        const int thumb = std::max(5, (track * rows + count/2) / count);
        const int range = count - rows;
        const int offset = ((track - thumb) * first + range/2) / range;
        outline(f, 121, area.top, 7, height);
        graph::box(f, 123, area.top + 2 + offset, 3, thumb);
    }
    for (int k = 0; k < std::min(count, rows); ++k) {
        const int i = first + k;
        const int y = area.top + k * height / rows;
        const int h = area.top + (k+1) * height / rows - y;
        const bool focus = i == cursor;
        if (focus) graph::box(f, 0, y, width, h-1);
        graph::text(f, 4, y + (h-8)/2, label(i), focus);
        if (i == saved) {
            for (int x = 0; x < 6; ++x)
                graph::box(f, width-11+x, y+(h-6)/2+4-std::abs(x-2), 1, 2, !focus);
        }
    }
}

inline void button(Frame& f, int x, int width, const char* text, bool focus) {
    if (focus) graph::box(f, x, 51, width, 13);
    else outline(f, x, 51, width, 13);
    graph::text(f, x + (width - 6*int(std::strlen(text)) + 1)/2, 54, text, focus);
}

inline void confirm(Frame& f, const char* action, bool armed, int split = 62) {
    button(f, 0, split, "CANCEL", !armed);
    button(f, split+4, 124-split, action, armed);
}

inline void message(Frame& f, const char* status, const char* detail = "", const char* hint = "") {
    tall(f, 3, 21, status, 7);
    graph::text(f, 3, 40, detail);
    graph::text(f, 3, 53, hint);
}
} // namespace bench::menu
