#pragma once

#include <array>
#include <cstdint>

namespace ssd1309 {

inline constexpr unsigned width = 128;
inline constexpr unsigned height = 64;
inline constexpr unsigned pages = height / 8;
using Frame = std::array<uint8_t, width * pages>;

// Write the first frame while the panel is blanked.
void start(const Frame& first);
void show(const Frame& frame);

} // namespace ssd1309
