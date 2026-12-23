#pragma once

#include "vecoven.hpp"
#include <cstring>

namespace bench {

// Keep the engine's ordinary ten-byte commands and the web ABI unchanged.
struct NavigationFrame {
    mks70::Byte bytes[69]{};
    mks70::Byte length{};
    NavigationFrame() = default;
    NavigationFrame(const mks70::MidiFrame& shortFrame) : length(shortFrame.length) {
        std::memcpy(bytes, shortFrame.bytes, sizeof shortFrame.bytes);
    }
};

// One foreground transaction. Only begin() can emit a storage command.
// No response, no matching identity, or interrupted MIDI means no automatic replay.
class ToneWrite {
    using Byte = mks70::Byte;
    using Frame = NavigationFrame;
public:
    enum class State {
        Idle, Settling, VerifyNumber, VerifyData, Verified,
        Mismatch, RestoreNumber, RestoreData, ReplayReady, Replayed, Unverified
    };
    State state() const { return state_; }
    bool active() const { return state_ != State::Idle; }
    Byte part() const { return part_; }
    Byte source() const { return source_; }
    Byte destination() const { return destination_; }
    const mks70::ToneData& working() const { return working_; }
    bool waiting() const {
        return state_ == State::VerifyNumber || state_ == State::VerifyData ||
               state_ == State::RestoreNumber || state_ == State::RestoreData;
    }
    void interrupt() {
        if (active()) state_ = State::Unverified;
    }
    void finish() { *this = {}; }

    // Zero-based slots. BLD group 1 means internal memory for BOTH parts.
    Frame begin(Byte channel, Byte part, int source, int destination,
                const mks70::ToneData* tone, uint32_t now) {
        if (active() || !tone || channel < 1 || channel > 16 || (part != 1 && part != 2) ||
            source < 0 || source >= 100 || destination < 0 || destination >= 50) return {};
        for (Byte b : tone->bytes) if (b > 127) return {};
        channel_ = channel;
        part_ = part;
        source_ = source;
        destination_ = destination;
        working_ = *tone;
        since_ = now;
        state_ = State::Settling;
        Frame out = mks70::MidiFrame{{0xf0, 0x41, 0x37, Byte(channel - 1), 0x24, 0x20, 1, 0, destination_}, 9};
        out.length = 69;
        std::memcpy(out.bytes + 9, working_.bytes, sizeof working_.bytes);
        out.bytes[68] = 0xf7;
        return out;
    }

    // Explicit manual recovery always re-establishes the original assignment.
    Frame restore(uint32_t now) {
        if (state_ != State::Unverified && state_ != State::Mismatch) return {};
        since_ = now;
        state_ = State::RestoreNumber;
        return mks70::vecoven::loadTone(channel_, part_, source_ + 1);
    }

    Frame poll(uint32_t now, bool partial) {
        const uint32_t elapsed = now - since_;
        if (waiting() && elapsed >= timeout) interrupt();
        if (state_ != State::Settling && state_ != State::Mismatch && state_ != State::ReplayReady)
            return {};
        if (elapsed >= timeout) { interrupt(); return {}; }
        if (partial || elapsed < settle) return {};
        if (state_ == State::Settling) {
            since_ = now;
            state_ = State::VerifyNumber;
            return mks70::vecoven::loadTone(channel_, part_, destination_ + 1);
        }
        if (state_ == State::Mismatch && source_ != destination_) return restore(now);
        // APR replaces the live part only. No BLD on the recovery path.
        Frame out = mks70::MidiFrame{{0xf0, 0x41, 0x35, Byte(channel_ - 1), 0x24, 0x20, part_}, 7};
        out.length = 67;
        std::memcpy(out.bytes + 7, working_.bytes, sizeof working_.bytes);
        out.bytes[66] = 0xf7;
        state_ = State::Replayed;
        return out;
    }

    void receive(const Byte* bytes, unsigned length, uint32_t now) {
        using namespace mks70;
        if (!waiting() || now - since_ >= timeout) { interrupt(); return; }
        const auto f = vecoven::decode(bytes, length, channel_);
        if (f.tone != part_) { interrupt(); return; }
        const bool verify = state_ == State::VerifyNumber || state_ == State::VerifyData;
        if (state_ == State::VerifyNumber || state_ == State::RestoreNumber) {
            if (f.kind != FeedbackKind::Recall || f.number != (verify ? destination_ : source_)) {
                interrupt();
                return;
            }
            state_ = verify ? State::VerifyData : State::RestoreData;
            return;
        }
        if (f.kind != FeedbackKind::Snapshot) { interrupt(); return; }
        since_ = now;
        if (!verify) state_ = State::ReplayReady;
        else if (!std::memcmp(bytes + 7, working_.bytes, sizeof working_.bytes))
            state_ = State::Verified;
        else state_ = State::Mismatch;
    }

private:
    // Includes UART drain time (69 bytes take 22.08 ms at DIN rate).
    static constexpr uint32_t settle = 250, timeout = 3000;
    State state_ = State::Idle;
    Byte channel_{}, part_{}, source_{}, destination_{};
    uint32_t since_{};
    mks70::ToneData working_{};
};

} // namespace bench
