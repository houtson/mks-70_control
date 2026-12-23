#pragma once

#include "controller.hpp"
#include <array>
#include <string_view>

namespace bench {

// Short ASCII titles fit beside the local Tone badge on the SSD1309.
// Ranges, option names, strides and defaults still come from panel_controls.def.
struct Parameter {
    mks70::Byte address;
    const char* label;

    constexpr const mks70::ControlDefinition* definition() const {
        for (const auto& control : mks70::controls)
            if (control.address == address) return &control;
        return nullptr;
    }
};

namespace bindings {
inline constexpr Parameter
    Unused{0, ""}, CycleTarget{0xff, "TARGET"},
    // Continuous inputs (pot or slider)
    Dco1Coarse{0x0d, "D1 COARSE"}, Dco1Lfo{0x0e, "DCO1 LFO"}, Dco1Env{0x0f, "DCO1 ENV"},
    Dco2Coarse{0x13, "D2 COARSE"}, Dco2Fine{0x14, "DCO2 FINE"},
    Dco2Lfo{0x15, "DCO2 LFO"}, Dco2Env{0x16, "DCO2 ENV"},
    Mix1{0x1c, "MIX DCO1"}, Mix2{0x1d, "MIX DCO2"}, MixEnv{0x1e, "MIX ENV"},
    Cutoff{0x22, "CUTOFF"}, Resonance{0x23, "RESONANCE"},
    VcfLfo{0x24, "VCF LFO"}, VcfEnv{0x25, "ENV DEPTH"}, VcfKey{0x26, "VCF KEY"},
    VcaLevel{0x29, "VCA LEVEL"}, LfoDelay{0x2d, "LFO DELAY"}, LfoRate{0x2e, "LFO RATE"},
    Env1Attack{0x2f, "E1 ATTACK"}, Env1Decay{0x30, "E1 DECAY"},
    Env1Sustain{0x31, "E1 SUST"}, Env1Release{0x32, "E1 REL"},
    Env2Attack{0x34, "E2 ATTACK"}, Env2Decay{0x35, "E2 DECAY"},
    Env2Sustain{0x36, "E2 SUST"}, Env2Release{0x37, "E2 REL"},
    // Stepped inputs (one button per parameter)
    Dco1Range{0x0b, "D1 RANGE"}, Dco1Wave{0x0c, "DCO1 WAVE"},
    Dco2Range{0x10, "D2 RANGE"}, Dco2Wave{0x11, "DCO2 WAVE"}, CrossMod{0x12, "CROSS MOD"},
    DcoDynamics{0x1a, "DCO DYN"}, DcoMode{0x1b, "DCO MODE"},
    MixDynamics{0x1f, "MIX DYN"}, MixMode{0x20, "MIX MODE"},
    Hpf{0x21, "HPF STEP"}, VcfDynamics{0x27, "VCF DYN"}, VcfMode{0x28, "VCF MODE"},
    VcaDynamics{0x2a, "VCA DYN"}, Chorus{0x2b, "CHORUS"}, LfoWave{0x2c, "LFO WAVE"},
    Env1Key{0x33, "ENV1 KEY"}, Env2Key{0x38, "ENV2 KEY"}, VcaMode{0x3a, "VCA MODE"};
} // namespace bindings

struct PanelMap {
    std::array<Parameter, 3> pots;
    std::array<Parameter, 2> buttons;
    mks70::Target start = mks70::Target::A;

    constexpr bool valid() const {
        bool used[256]{};
        for (unsigned i = 0; i < pots.size() + buttons.size(); ++i) {
            const bool button = i >= pots.size();
            const Parameter p = button ? buttons[i - pots.size()] : pots[i];
            if (p.address == bindings::Unused.address) continue;
            if (used[p.address] || std::string_view(p.label).size() > 9) return false;
            used[p.address] = true;
            if (button && p.address == bindings::CycleTarget.address) continue;
            const auto* def = p.definition();
            if (!def || (def->kind == mks70::ControlKind::Selector) != button) return false;
        }
        return true;
    }
};
} // namespace bench
