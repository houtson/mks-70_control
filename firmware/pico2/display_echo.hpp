#pragma once

#include <array>
#include <cstdint>

#include "ssd1309.hpp"

namespace echo {

struct Snapshot {
    std::array<uint8_t, 32> glyphs{};
    std::array<uint8_t, 32> attributes{};
    uint8_t channel = 0; // 1..16 for received frames, 0 for the startup screen

    bool flashes() const;
};

// MIDI real-time can interrupt both the r8 echo and native PGR/APR/IPR.
// The buffer includes F0 and F7. Drop oversized messages until the next F0.
class SysExStream {
public:
    unsigned feed(uint8_t byte);
    bool partial() const { return used_ != 0; }
    void reset() { used_ = 0; }
    const uint8_t* data() const { return bytes_.data(); }

private:
    std::array<uint8_t, 128> bytes_{};
    unsigned used_ = 0;
};

bool decode(const uint8_t* bytes, unsigned length, Snapshot& destination);

class Receiver {
public:
    // Only write the destination on receipt of a complete, valid snapshot.
    bool feed(uint8_t byte, Snapshot& destination) {
        const auto length = stream_.feed(byte);
        return length && decode(stream_.data(), length, destination);
    }
    void reset() { stream_.reset(); }

private:
    SysExStream stream_;
};

// Light 5 x 14 lettering shared by the Patch, rack Tone and local VCF screens.
void drawGlyph(ssd1309::Frame& frame, unsigned pos, uint8_t code, unsigned shift = 0);
Snapshot waiting(bool midiSeen);
void render(const Snapshot& screen, bool flashVisible, ssd1309::Frame& frame);

} // namespace echo
