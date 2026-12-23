#include "controller.hpp"

namespace mks70 {
namespace {
constexpr uint32_t paceMs = 12;

int limit(int value) {
    if (value < 0) return 0;
    if (value > 127) return 127;
    return value;
}

bool includes(Target target, unsigned tone) {
    return (static_cast<Byte>(target) & (1u << tone)) != 0;
}
}

int PanelController::indexOf(Byte address) {
    for (unsigned index = 0; index < controlCount; ++index) {
        if (controls[index].address == address) return index;
    }
    return -1;
}

bool PanelController::validPosition(unsigned index, Byte value) {
    if (value > 127) return false;
    const auto& definition = controls[index];
    return definition.kind != ControlKind::Selector ||
        (value % definition.stride == 0 && value / definition.stride < definition.choices);
}

void PanelController::clearPending() {
    for (auto& control : state_) control.pending[0] = control.pending[1] = -1;
}

void PanelController::resetPickup() {
    for (auto& control : state_) control.aligned = false;
}

void PanelController::stop() {
    clearPending();
    batch_.count = 0;
    manualTone_ = 0;
}

bool PanelController::hasPending() const {
    if (manualActive()) return true;
    for (const auto& control : state_) {
        if (control.pending[0] >= 0 || control.pending[1] >= 0) return true;
    }
    return false;
}

void PanelController::resetLink(Byte channel) {
    if (channel >= 1 && channel <= 16) channel_ = channel;
    invalidate(Target::Both);
    editedTones_ = 0;
    paced_ = false;
}

void PanelController::invalidate(Target target) {
    complete_ &= ~static_cast<Byte>(target);
    if (manualTone_ && includes(target, manualTone_ - 1)) stop();
    clearPending();
    for (auto& control : state_) {
        for (unsigned tone = 0; tone < 2; ++tone) {
            if (!includes(target, tone)) continue;
            control.tones[tone] = {};
            if (includes(target_, tone)) control.aligned = false;
        }
    }
}

void PanelController::selectTarget(Target target) {
    if (target == target_) return;
    target_ = target;
    resetPickup();
    clearPending();
}

void PanelController::setDirect(bool direct) {
    if (direct_ == direct) return;
    direct_ = direct;
    resetPickup();
    clearPending();
}

void PanelController::setPosition(Byte address, Byte value) {
    const int index = indexOf(address);
    if (index < 0 || !validPosition(index, value)) return;
    auto& control = state_[index];
    control.position = value;
    control.absolutePosition = value;
    control.aligned = false;
    control.pending[0] = control.pending[1] = -1;
}

void PanelController::move(Byte address, Byte position) {
    const int index = indexOf(address);
    if (index < 0 || !validPosition(index, position) || manualActive()) return;
    auto& control = state_[index];
    const int previous = control.position;
    control.position = position;
    control.absolutePosition = position;

    if (direct_ || controls[index].kind == ControlKind::Selector) {
        for (unsigned tone = 0; tone < 2; ++tone) {
            if (includes(target_, tone)) control.pending[tone] = position;
        }
        return;
    }
    if (position == previous) return;
    if (target_ == Target::Both) {
        if (control.tones[0].source == Source::Unknown || control.tones[1].source == Source::Unknown) return;
        const int delta = position - previous;
        for (unsigned tone = 0; tone < 2; ++tone) {
            const int starting = control.pending[tone] >= 0 ? control.pending[tone] : control.tones[tone].value;
            control.pending[tone] = limit(starting + delta);
        }
        return;
    }

    const unsigned tone = target_ == Target::A ? 0 : 1;
    if (control.tones[tone].source == Source::Unknown) return;
    const int value = control.tones[tone].value;
    if (!control.aligned && previous == value) {
        control.aligned = true;
        control.pickupPosition = control.pickupValue = value;
    }
    if (control.aligned) {
        // Scale the remaining travel when a fast move overshoots the pickup point.
        int next = control.pickupValue;
        if (position < control.pickupPosition) next = position * control.pickupValue / control.pickupPosition;
        if (position > control.pickupPosition) {
            next += (position - control.pickupPosition) * (127 - control.pickupValue) / (127 - control.pickupPosition);
        }
        if (next != value || control.pending[tone] >= 0) control.pending[tone] = next;
        return;
    }

    control.aligned = (previous < value && position >= value) || (previous > value && position <= value);
    if (control.aligned) {
        control.pickupPosition = position;
        control.pickupValue = value;
    }
}

bool PanelController::nudge(Byte address, int delta, NudgeMode mode) {
    const int index = indexOf(address);
    if (index < 0 || controls[index].kind == ControlKind::Selector || manualActive() || delta == 0) return false;
    auto& control = state_[index];
    for (unsigned tone = 0; tone < 2; ++tone) {
        if (includes(target_, tone) && !direct_ && control.tones[tone].source == Source::Unknown) return false;
    }
    const int position = control.position;
    for (unsigned tone = 0; tone < 2; ++tone) {
        if (!includes(target_, tone)) continue;
        const auto known = control.tones[tone];
        const int base = control.pending[tone] >= 0 ? control.pending[tone] :
            (known.source == Source::Unknown ? position : known.value);
        const int next = limit(base + delta);
        if (next != base) control.pending[tone] = next;
        if (mode == NudgeMode::MoveWidget && (tone == 0 || target_ == Target::B))
            control.position = next;
    }
    // A panel encoder edits the sound while the absolute pot stays put.
    control.aligned = mode == NudgeMode::MoveWidget;
    control.pickupPosition = control.pickupValue = control.position;
    return true;
}

// A bench request provides an absolute value even after a Pico restart,
// when a fresh Tone snapshot might not yet be available.
bool PanelController::queueVcfProbe(Byte address, Byte value) {
    if (target_ != Target::A || value > 127 || hasPending()) return false;
    if (address != 0x22 && address != 0x23 && address != 0x25) return false;
    auto& control = state_[indexOf(address)];
    control.aligned = false;
    control.pending[0] = value;
    return true;
}

void PanelController::seed(Byte address, Target tone) {
    const int index = indexOf(address);
    if (index < 0 || tone == Target::Both || manualActive()) return;
    auto& control = state_[index];
    control.pending[0] = control.pending[1] = -1;
    control.pending[tone == Target::A ? 0 : 1] = control.position;
    control.aligned = false;
}

bool PanelController::startManual(ManualSource source) {
    if (manualActive() || target_ == Target::Both) return false;
    const unsigned tone = target_ == Target::A ? 0 : 1;
    // Finish validating and freezing the snapshot before disturbing any edits.
    for (unsigned i = 0; i < controlCount; ++i) {
        const auto& def = controls[i];
        if (source == ManualSource::WidgetPositions) {
            manualValues_[i] = state_[i].position;
        } else if (def.kind == ControlKind::Selector) {
            const int choice = view(def.address).displayedChoice(def, tone);
            if (choice < 0) return false;
            manualValues_[i] = choice * def.stride;
        } else {
            if (state_[i].absolutePosition < 0) return false;
            manualValues_[i] = state_[i].absolutePosition;
        }
    }
    clearPending();
    resetPickup();
    manualTone_ = static_cast<Byte>(target_);
    manualProgress_ = 0;
    return true;
}

void PanelController::updateFromRack(unsigned index, unsigned tone, Byte value) {
    auto& control = state_[index];
    const auto previous = control.tones[tone];
    if (previous.source == Source::Unknown || previous.value != value) {
        if (includes(target_, tone)) control.aligned = false;
        if (!direct_ && control.pending[tone] >= 0) control.pending[0] = control.pending[1] = -1;
    }
    control.tones[tone] = {value, Source::Rack};
}

Feedback PanelController::receive(const Byte* message, unsigned length) {
    const Feedback feedback = vecoven::decode(message, length, channel_);
    if (feedback.kind == FeedbackKind::Recall) {
        const auto recalled = feedback.tone ? static_cast<Target>(feedback.tone) : Target::Both;
        editedTones_ &= ~static_cast<Byte>(recalled);
        invalidate(recalled);
    }
    if (feedback.kind == FeedbackKind::Snapshot) {
        invalidate(static_cast<Target>(feedback.tone));
        auto& tone = tones_[feedback.tone - 1];
        for (unsigned i = 0; i < sizeof tone.bytes; ++i) tone.bytes[i] = message[7 + i];
        complete_ |= feedback.tone;
        for (unsigned index = 0; index < controlCount; ++index) {
            updateFromRack(index, feedback.tone - 1, message[7 + controls[index].address]);
        }
    }
    if (feedback.kind == FeedbackKind::Edit) {
        editedTones_ |= feedback.tone;
        for (unsigned offset = 7; offset < length - 1; offset += 2) {
            auto& tone = tones_[feedback.tone - 1];
            if (message[offset] < sizeof tone.bytes)
                tone.bytes[message[offset]] = message[offset + 1];
            else complete_ &= ~feedback.tone;
            const int index = indexOf(message[offset]);
            if (index >= 0) updateFromRack(index, feedback.tone - 1, message[offset + 1]);
        }
    }
    return feedback;
}

void PanelController::applyWriteResult(Byte part, const ToneData& tone, Source source) {
    if (part != 1 && part != 2) return;
    invalidate(static_cast<Target>(part));
    tones_[part - 1] = tone;
    complete_ |= part;
    if (source == Source::Rack) editedTones_ &= ~part;
    else editedTones_ |= part;
    for (unsigned i = 0; i < controlCount; ++i)
        state_[i].tones[part - 1] = {tone.bytes[controls[i].address], source};
}

const EditBatch& PanelController::prepareEdits(uint32_t now) {
    batch_.count = 0;
    if (paced_ && now - lastSend_ < paceMs) return batch_;

    auto append = [this](Byte tone, unsigned index, Byte value) {
        const auto frame = vecoven::edit(channel_, tone, controls[index].address, value);
        auto& destination = batch_.messages[batch_.count++];
        for (unsigned byte = 0; byte < EditBatch::messageSize; ++byte) destination[byte] = frame.bytes[byte];
    };
    if (manualActive()) {
        append(manualTone_, manualProgress_, manualValues_[manualProgress_]);
    } else {
        for (unsigned count = 0; count < controlCount; ++count) {
            const unsigned index = (nextControl_ + count) % controlCount;
            auto& control = state_[index];
            if (control.pending[0] < 0 && control.pending[1] < 0) continue;
            for (unsigned tone = 0; tone < 2; ++tone) {
                const int value = control.pending[tone];
                if (value >= 0) append(tone + 1, index, value);
                control.pending[tone] = -1;
            }
            nextControl_ = (index + 1) % controlCount;
            break;
        }
    }
    if (batch_.count) {
        lastSend_ = now;
        paced_ = true;
    }
    return batch_;
}

void PanelController::completeEdits(Byte sentCount) {
    if (sentCount != batch_.count) {
        invalidate(Target::Both);
        return;
    }
    for (unsigned index = 0; index < sentCount; ++index) {
        const auto& frame = batch_.messages[index];
        // Use the actual destination. A Both nudge can move only one
        // part when the other is at a limit.
        editedTones_ |= frame[6];
        tones_[frame[6] - 1].bytes[frame[7]] = frame[8];
        state_[indexOf(frame[7])].tones[frame[6] - 1] = {frame[8], Source::Sent};
        if (manualActive() && ++manualProgress_ == controlCount) manualTone_ = 0;
    }
    batch_.count = 0;
}

ControlView PanelController::view(Byte address) const {
    const int index = indexOf(address);
    if (index < 0) return {};
    const auto& control = state_[index];
    Pickup pickup = Pickup::Waiting;
    if (controls[index].kind == ControlKind::Selector) {
        pickup = Pickup::Stepped;
    } else if (direct_) {
        pickup = Pickup::Direct;
    } else if (target_ == Target::Both) {
        if (control.tones[0].source != Source::Unknown && control.tones[1].source != Source::Unknown) {
            pickup = Pickup::Relative;
        }
    } else {
        const unsigned tone = target_ == Target::A ? 0 : 1;
        if (control.tones[tone].source != Source::Unknown) pickup = control.aligned ? Pickup::Live : Pickup::Align;
    }
    return {control.position, pickup, {control.tones[0], control.tones[1]},
            {control.pending[0], control.pending[1]}};
}

int PanelController::nextChoice(Byte address) const {
    const int index = indexOf(address);
    if (index < 0 || controls[index].kind != ControlKind::Selector) return -1;
    const auto& definition = controls[index];
    const auto& state = state_[index];
    int current = -1;
    for (unsigned tone = 0; tone < 2; ++tone) {
        if (!includes(target_, tone)) continue;
        const auto known = state.tones[tone];
        const int value = state.pending[tone] >= 0 ? state.pending[tone] :
            known.source == Source::Unknown ? -1 : known.value;
        const int choice = definition.choiceIndex(value);
        if (choice < 0 || (current >= 0 && current != choice)) {
            current = -1;
            break;
        }
        current = choice;
    }
    if (current < 0) current = definition.choiceIndex(state.position);
    return ((current + 1) % definition.choices) * definition.stride;
}

}
