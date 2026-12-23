#pragma once

#include "panel_map.hpp"

namespace bench::extra {
// The compact panel's menu allocation is independent of the test wiring.
// Everything else in panel_controls.def stays direct. VCF Key is a bench extra.
struct Entry { Parameter parameter; const char* title; };
inline constexpr Entry list[]{
    {bindings::DcoDynamics, "DCO DYNAMICS"},
    {bindings::DcoMode,     "DCO ENV MODE"},
    {bindings::MixDynamics, "MIX DYNAMICS"},
    {bindings::MixMode,     "MIX ENV MODE"},
    {bindings::VcfDynamics, "VCF DYNAMICS"},
    {bindings::VcfMode,     "VCF ENV MODE"},
    {bindings::VcaDynamics, "VCA DYNAMICS"},
    {bindings::Env1Key,     "ENV1 KEY FOL"},
    {bindings::Env2Key,     "ENV2 KEY FOL"},
    {bindings::VcfKey,      "VCF KEY FOL"},
};
inline constexpr int count = std::size(list);
constexpr bool valid() {
    bool used[256]{};
    for (const auto& e : list) {
        if (!e.parameter.definition() || used[e.parameter.address] ||
            std::string_view(e.title).size() > 13) return false;
        used[e.parameter.address] = true;
    }
    return count >= 3 && count <= 99;
}
static_assert(valid(), "Check Extra Params addresses and OLED titles");
} // namespace bench::extra
