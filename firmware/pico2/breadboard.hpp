#pragma once

#include "panel_map.hpp"

namespace bench::bindings {

// Edit these assignments and rebuild mks70_panel. See panel_map.hpp for all names.
// Use Unused for disconnected controls. Two selectors leave the target fixed.
inline constexpr PanelMap breadboard{
    {Cutoff, Resonance, VcfEnv},  // pots     GP26, GP27, GP28
    {CycleTarget, Chorus},        // buttons  GP16, GP17
    mks70::Target::A              // starting Tone: A, B or Both
};

// Other examples:
//   {Env1Attack, Env1Decay, Env1Release}, {CycleTarget, Env1Key},
//   {Dco2Coarse, Dco2Fine, Unused},       {Dco2Range, Dco2Wave},
static_assert(breadboard.valid(),
    "Check breadboard.hpp: use continuous pots, stepped buttons and no duplicates.");

} // namespace bench::bindings
