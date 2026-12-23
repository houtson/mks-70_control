#include "midi_debug.hpp"

namespace bench {
using namespace mks70;

void MidiDebug::start() {
    port_.signature = 0x4d4b5303; // MKS, protocol version 3
}

void MidiDebug::log(const Byte* bytes, unsigned count, bool tx, uint32_t now) {
    if (!count || count > 128) return;
    const uint32_t index = port_.total;
    auto& event = port_.events[index % MidiMailbox::capacity];
    event.serial = 0;
    event.ms = now;
    event.info = count | (tx ? 256u : 0u);
    for (unsigned i = 0; i < count; ++i) event.data[i] = bytes[i];
    event.serial = index + 1;
    port_.total = index + 1;
}

void MidiDebug::finish(Status status) {
    port_.status = status;
    port_.reply = active_;
    active_ = 0;
}

void MidiDebug::incoming(Byte byte, uint32_t now) {
    const unsigned count = stream_.feed(byte);
    if (!count) return;
    const auto* data = stream_.data();
    log(data, count, false, now);
    if (!active_) return;
    const auto feedback = vecoven::decode(data, count, VcfPanel::channel);
    if (active_ == loadIA1) {
        // Expect PGR, APR for Patch 0, then A and B. A display echo is optional.
        if (feedback.kind == FeedbackKind::Ignored || feedback.kind == FeedbackKind::StoredPatch ||
            feedback.kind == FeedbackKind::StoredTone) return;
        const unsigned part = step_ / 2;
        const auto expected = step_ % 2 == 0 ? FeedbackKind::Recall :
                              part == 0 ? FeedbackKind::Patch : FeedbackKind::Snapshot;
        if (!sent_ || step_ >= 6 || feedback.kind != expected || feedback.tone != part ||
            (expected == FeedbackKind::Recall && (part ? feedback.number >= 100 : feedback.number != 0)) ||
            (expected == FeedbackKind::Patch && count != 61)) {
            finish(Interrupted);
        } else {
            ++step_;
        }
        return;
    }
    // Do not apply the old cutoff to a newly recalled sound.
    if ((feedback.kind == FeedbackKind::Recall && feedback.tone != 2) ||
        feedback.kind == FeedbackKind::Patch) finish(Interrupted);
}

void MidiDebug::receiveError() {
    stream_.reset();
    port_.errors = port_.errors + 1;
    if (active_ == loadIA1) finish(Interrupted);
}

void MidiDebug::outgoing(const Byte* bytes, unsigned count, uint32_t now) {
    log(bytes, count, true, now);
    if (active_ == loadIA1) {
        if (sent_ || count != 2 || bytes[0] != (0xc0 | (VcfPanel::channel - 1)) || bytes[1] != 0)
            finish(Interrupted);
        else sent_ = true;
        return;
    }
    if (!active_ || count != EditBatch::messageSize || bytes[6] != 1 || bytes[7] != address_)
        return;
    if (restoring_) {
        finish(Restored);
    } else {
        if (!step_) firstAt_ = now;
        ++step_;
        lastValue_ = bytes[8];
        sentAt_ = now;
        sent_ = true;
    }
}

bool MidiDebug::service(VcfPanel& panel, bool idle, uint32_t now, MidiFrame* command) {
    const auto cutoff = panel.view(0x22);
    const auto encode = [](ToneValue tone) {
        return (uint32_t(tone.source) << 8) | tone.value;
    };
    port_.cutoffA = encode(cutoff.tones[0]);
    port_.cutoffB = encode(cutoff.tones[1]);
    if (active_ == loadIA1) {
        if (step_ == 6) {
            panel.showTestPatchReady();
            finish(Loaded);
        } else if (now - sentAt_ >= 3000) {
            finish(Timeout);
        }
        return active_ != 0;
    }
    if (!active_) {
        // A1 tests one raw value. A2 sweeps cutoff. A3 maps a VCF address.
        const uint32_t request = port_.request;
        if (!request || request == port_.reply) return false;
        active_ = request;
        if (request == loadIA1) {
            // Never load on startup alone, on a used link, or via a delayed host write.
            if (!command || !idle || panel.pending()) finish(Busy);
            else if (now >= 10000 || port_.reply || port_.total) finish(Stale);
            else {
                panel.invalidate(Target::Both);
                panel.resetPatchTarget();
                *command = vecoven::recall(VcfPanel::channel, 0);
                sentAt_ = now;
                sent_ = false;
                step_ = 0;
                port_.status = Running;
            }
            return active_ != 0;
        }
        const Byte restore = request >> 8;
        const Byte value = request;
        const Byte opcode = request >> 24;
        const bool single = opcode == 0xa1 && value <= 127 && value != restore;
        const bool sweep = opcode == 0xa2 && (value == 250 || value == 100 ||
                            value == 50 || value == 25 || value == 12);
        const bool mapping = opcode == 0xa3 && (value == 0x22 || value == 0x23 || value == 0x25);
        address_ = mapping ? value : 0x22;
        const auto baseline = panel.view(address_).tones[0];
        if (restore > 127 || (!single && !sweep && !mapping)) {
            finish(Invalid);
        } else if (baseline.source != Source::Unknown && baseline.value != restore) {
            finish(Stale);
        } else if (!idle || !panel.queueVcfProbe(address_, mapping ? 0 : sweep ? 10 : value)) {
            finish(Busy);
        } else {
            sent_ = restoring_ = false;
            step_ = 0;
            port_.status = Running;
        }
    } else if (sent_ && !restoring_) {
        const auto current = panel.view(address_).tones[0];
        const bool mapping = active_ >> 24 == 0xa3 && step_ < 128;
        // An external VCF change takes precedence over our old baseline.
        if (current.source == Source::Rack && current.value != lastValue_) {
            finish(Interrupted);
        } else if (sweeping() || mapping) {
            // Anchor to actual first TX. The normal controller enforces
            // its 12 ms minimum even if the foreground fell behind.
            if (now - firstAt_ >= step_ * (mapping ? 250u : Byte(active_))) {
                // Separate adjacent inputs that may display the same number.
                const Byte next = mapping ? (step_ % 32) * 4 + step_ / 32 : 10 * (step_ + 1);
                if (panel.queueVcfProbe(address_, next)) sent_ = false;
                else finish(Interrupted);
            }
        } else if (now - sentAt_ >= 1200) {
            if (panel.queueVcfProbe(address_, Byte(active_ >> 8))) restoring_ = true;
            else finish(Interrupted);
        }
    } else if (!panel.pending()) {
        // A recall or receive error cancelled a queued edit before TX.
        finish(Interrupted);
    }
    return active_ != 0;
}
} // namespace bench
