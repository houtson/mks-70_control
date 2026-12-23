#pragma once

#include "vcf_panel.hpp"
#include <cstddef>

namespace bench {

// Versioned SWD layout shared with midi_debug.py. Only request is host-written.
// Publish an event by writing its serial last, then advancing the total.
struct MidiEvent {
    uint32_t serial, ms, info; // bit 8 = TX, low byte = length
    uint8_t data[128];
};
struct MidiMailbox {
    static constexpr unsigned capacity = 320; // 128 TX/RX pairs, restore and spare frames
    uint32_t signature, request, reply, status, total, errors, cutoffA, cutoffB;
    MidiEvent events[capacity];
};
static_assert(offsetof(MidiMailbox, events) == 32 && sizeof(MidiEvent) == 140);

class MidiDebug {
public:
    explicit MidiDebug(volatile MidiMailbox& port) : port_(port) {}
    enum Status : uint32_t { Idle, Running, Restored, Invalid, Busy, Stale, Interrupted, Loaded, Timeout };
    static constexpr uint32_t loadIA1 = 0xa4010000; // Fixed command, once per fresh boot
    void start();
    // True while the probe owns panel edits. MIDI input keeps running.
    bool service(VcfPanel& panel, bool idle, uint32_t now, mks70::MidiFrame* command = nullptr);
    bool sweeping() const { return active_ >> 24 == 0xa2 && step_ < 10; }
    void outgoing(const uint8_t* bytes, unsigned count, uint32_t now);
    void incoming(uint8_t byte, uint32_t now);
    void receiveError();

private:
    void log(const uint8_t* bytes, unsigned count, bool tx, uint32_t now);
    void finish(Status status);
    volatile MidiMailbox& port_;
    echo::SysExStream stream_;
    uint32_t active_ = 0, sentAt_ = 0;
    uint32_t firstAt_ = 0;
    unsigned step_ = 0;
    uint8_t lastValue_ = 0;
    uint8_t address_ = 0x22;
    bool sent_ = false, restoring_ = false;
};
} // namespace bench
