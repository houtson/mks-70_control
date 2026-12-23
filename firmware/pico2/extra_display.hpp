#pragma once

#include "extra_params.hpp"
#include "edit_display.hpp"
#include <algorithm>

namespace bench::extra {
using ssd1309::Frame;
using mks70::Target;

// Four equal cells. Compact envelope labels keep the polarity explicit.
inline void choices(Frame& f, Parameter p, int chosen, int y, bool both) {
    const int n = p.definition()->choices;
    const int width = (both ? 116 : 124) / n;
    for (int i = 0; i < n; ++i) {
        const int x = (both ? 12 : 2) + i * width;
        const bool on = chosen == i;
        const char* name = edit::optionName(p.address, i);
        if (std::strncmp(name, "ENV ", 4) == 0) {
            static constexpr const char* modes[]{"E2-", "E2+", "E1-", "E1+"};
            name = modes[i];
        } else if (std::strcmp(name, "Off") == 0) name = "OFF";
        const int length = std::strlen(name);
        if (length == 1 && *name >= '0' && *name <= '9') {
            graph::readout(f, x + (width - 10) / 2, y - 7, name);
        } else {
            graph::text(f, x + (width - (6 * length - 1)) / 2, y - 3, name);
        }
        if (on) {
            for (int row = y - 9; row < y + 9; ++row)
                for (int col = x + 1; col < x + width - 2; ++col)
                    f[(row / 8) * ssd1309::width + col] ^= 1u << (row % 8);
        }
    }
}

inline void comparison(Frame& f, Parameter p, int before, int after, int y, bool both) {
    const auto number = [&](int raw, int centre, bool large) {
        char label[10];
        edit::formatNumber(p, raw, label);
        const int factor = large ? 2 : 1;
        const int w = (12 * int(std::strlen(label)) - 2) * factor;
        graph::readout(f, centre - w / 2, y - 7 * factor, label, large);
    };
    number(before, both ? 35 : 24, false);
    const int x = both ? 65 : 51;
    graph::box(f, x - 6, y, 13, 1);
    for (int j = 1; j <= 4; ++j) {
        graph::pixel(f, x + 6 - j, y - j);
        graph::pixel(f, x + 6 - j, y + j);
    }
    number(after, both ? 99 : 94, !both);
}

inline void draw(Frame& f, const Entry& entry, Target target, const int (&base)[2],
                 int cursor, bool valid, bool changed) {
    graph::badge(f, target);
    graph::text(f, 45, 2, entry.title);
    graph::text(f, 1, 55, "BACK");
    if (!valid) {
        graph::text(f, 28, 28, "RECALL PATCH");
        return;
    }
    const bool both = target == Target::Both;
    const auto p = entry.parameter;
    for (int i = 0; i < 2; ++i) {
        if (!(int(target) & (1 << i))) continue;
        const int y = both ? 22 + i * 20 : 31;
        if (both) {
            graph::box(f, 0, y - 5, 9, 11);
            graph::text(f, 2, y - 3, i ? "B" : "A", true);
        }
        if (p.definition()->choices) choices(f, p, changed ? cursor : base[i], y, both);
        else comparison(f, p, base[i], std::clamp(base[i] + cursor, 0, 127), y, both);
    }
    if (changed) {
        graph::box(f, 64, 53, 64, 11);
        graph::text(f, 66, 55, "PUSH APPLY", true);
    } else graph::text(f, 56, 55, "TURN TO EDIT");
}
} // namespace bench::extra
