#pragma once

#include "envelope_display.hpp"
#include "lfo_display.hpp"
#include "vcf_display.hpp"
#include <cstring>

namespace bench::edit {
using mks70::Byte;
using mks70::Target;
using mks70::PanelController;
using ssd1309::Frame;

inline const char* caption(Parameter p) {
    using namespace bindings;
    switch (p.address) {
    case Cutoff.address: return "VCF CUTOFF";
    case Resonance.address: return "VCF RESONANCE";
    case VcfEnv.address: return "VCF ENV DEPTH";
    case VcfLfo.address: return "VCF LFO DEPTH";
    case Chorus.address: return "CHORUS MODE";
    case Env1Attack.address: return "ENV 1 ATTACK";
    case Env1Decay.address: return "ENV 1 DECAY";
    case Env1Sustain.address: return "ENV 1 SUSTAIN";
    case Env1Release.address: return "ENV 1 RELEASE";
    case Env2Attack.address: return "ENV 2 ATTACK";
    case Env2Decay.address: return "ENV 2 DECAY";
    case Env2Sustain.address: return "ENV 2 SUSTAIN";
    case Env2Release.address: return "ENV 2 RELEASE";
    default: return p.label;
    }
}

inline const char* optionName(Byte address, int index) {
    if (address == bindings::LfoWave.address) return lfo::names[index];
    switch (address) {
#define TONE_GROUP(...)
#define TONE_FADER(...)
#define TONE_POT(...)
#define TONE_SELECTOR(address, label, initial, stride, ...) \
    case address: { static constexpr const char* names[]{__VA_ARGS__}; return names[index]; }
#include "panel_controls.def"
#undef TONE_GROUP
#undef TONE_FADER
#undef TONE_POT
#undef TONE_SELECTOR
    default: return "";
    }
}

inline void formatNumber(Parameter p, int raw, char (&label)[10]) {
    int n = graph::scale[raw], pos = 0;
    // Tuning uses BB29 and BB5A, not BB30. Preserve the rack's -00 at
    // raw 63 and reserve the sign cell at centre (docs/gu280/scales.csv).
    if (p.address == bindings::Dco1Coarse.address || p.address == bindings::Dco2Coarse.address) {
        constexpr int8_t coarse[]{-12,-12,-11,-10,-9,-8,-7,-7,-6,-5,-4,-3,-2,-1,0,0,
                                  0,0,1,2,3,4,5,6,7,7,8,9,10,11,12,12};
        const int pitch = coarse[raw / 4];
        label[pos++] = pitch < 0 ? '-' : pitch > 0 ? '+' : ' ';
        n = std::abs(pitch);
    } else if (p.address == bindings::Dco2Fine.address) {
        label[pos++] = raw < 64 ? '-' : raw > 64 ? '+' : ' ';
        n = graph::scale[raw < 64 ? 64 - raw : raw - 63];
    }
    label[pos++] = '0' + n / 10;
    label[pos++] = '0' + n % 10;
    label[pos] = 0;
}

// Return false for an unavailable value. The panel and the LEDs use the same
// pending selector choice, while a continuous readout follows known values.
inline bool format(Parameter p, const mks70::ControlView& v, unsigned tone, char (&label)[10]) {
    label[0] = label[1] = '-';
    label[2] = 0;
    if (v.tones[tone].source == mks70::Source::Unknown) return false;
    const auto& def = *p.definition();
    if (def.choices) {
        const char* name = optionName(p.address, v.displayedChoice(def, tone));
        unsigned i = 0;
        while (*name && i < sizeof(label) - 1) {
            if (std::strncmp(name, "′", 3) == 0) { label[i++] = 39; name += 3; }
            else if (std::strncmp(name, "−", 3) == 0) { label[i++] = '-'; name += 3; }
            else {
                const char ch = *name++;
                label[i++] = ch >= 'a' && ch <= 'z' ? ch - 'a' + 'A' : ch;
            }
        }
        label[i] = 0;
        return true;
    }
    formatNumber(p, v.tones[tone].value, label);
    return true;
}

inline void value(Frame& f, const char* label, int row) {
    const bool single = row < 0;
    const std::string_view s(label);
    const bool blockText = s.size() <= 3 && (s == "OFF" || s.find_first_not_of(" 0123456789-+") == s.npos);
    const int size = single ? (blockText ? 4 : s.size() <= 7 ? 3 : 2) : 2;
    const int x = single ? (128 - int(6 * s.size() - 1) * size) / 2 : 12;
    const int y = single ? (64 - 7 * size) / 2 : row - 7;
    if (blockText) graph::readout(f, x, y, s, single);
    else graph::text(f, x, y, label, false, size);
}

// If a related parameter has not arrived, retain the known number and
// substitute a level scale instead of inventing a curve.
inline bool picture(Frame& f, Byte address, const PanelController& panel, unsigned tone, int row) {
    using namespace bindings;
    const auto known = [&](Byte a) {
        return graph::known(panel.view(a), tone ? Target::B : Target::A);
    };
    if (address == Cutoff.address || address == Resonance.address) {
        const int cutoff = known(Cutoff.address), resonance = known(Resonance.address);
        if (cutoff < 0 || resonance < 0) return false;
        const int top = vcf::trace(f, cutoff, resonance, false, row);
        const int x = vcf::stackedX(cutoff);
        for (int y = top + 3; y <= row + 8; y += 3) graph::pixel(f, x, y);
        if (address == Resonance.address) graph::box(f, x - 1, top - 1, 3, 3);
    } else if (envelope::isStage(address)) {
        const Byte first = address >= Env2Attack.address ? Env2Attack.address : Env1Attack.address;
        envelope::Levels levels{};
        for (unsigned j = 0; j < levels.size(); ++j) {
            levels[j] = known(first + j);
            if (levels[j] < 0) return false;
        }
        envelope::stacked(f, levels, address - first, row);
    } else if (lfo::isControl(address)) {
        const int wave = panel.view(LfoWave.address).displayedChoice(*LfoWave.definition(), tone);
        const int rate = known(LfoRate.address), delay = known(LfoDelay.address);
        if (wave < 0 || rate < 0 || delay < 0) return false;
        const int left = address == LfoWave.address ? 51 : 41;
        const int start = left + ((125 - left) * 52 * delay + 119 * 127 / 2) / (119 * 127);
        lfo::trace(f, wave, start, lfo::periods[rate], left, 125, row);
        if (address == LfoDelay.address) graph::box(f, start - 1, row - 1, 3, 3);
    } else return false;
    return true;
}

inline void draw(Frame& f, Target target, Parameter p, const PanelController& panel, bool hasPot = true) {
    f.fill(0);
    graph::badge(f, target);
    const auto* def = p.definition();
    if (!def) return;
    graph::text(f, 45, 2, caption(p));
    const auto v = panel.view(p.address);
    char label[10];
    if (target != Target::Both) {
        const unsigned tone = target == Target::B;
        const bool known = format(p, v, tone, label);
        value(f, label, -1);
        if (!known) graph::text(f, 28, 53, "RECALL PATCH");
        else if (!def->choices && hasPot)
            graph::pickupGuide(f, v.tones[tone].value, v.position, v.pickup == mks70::Pickup::Live);
        return;
    }
    const bool missing = v.tones[0].source == mks70::Source::Unknown ||
                         v.tones[1].source == mks70::Source::Unknown;
    for (unsigned tone = 0; tone < 2; ++tone) {
        const int row = 26 + 25 * tone;
        graph::box(f, 0, row - 5, 9, 11);
        graph::text(f, 2, row - 3, tone ? "B" : "A", true);
        format(p, v, tone, label);
        value(f, label, row);
        if (missing || picture(f, p.address, panel, tone, row) || def->choices) continue;
        const int left = label[2] ? 51 : 43;
        const int x = left + ((124 - left) * v.tones[tone].value + 63) / 127;
        graph::drawGuide(left, 124, x, 0, true,
            [&](int col, int dy, bool on = true) { graph::pixel(f, col, row + dy, on); });
    }
    if (missing) graph::text(f, 48, 35, "RECALL PATCH");
}
} // namespace bench::edit
