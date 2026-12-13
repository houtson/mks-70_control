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
    paced_ = false;
}

void PanelController::invalidate(Target target) {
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
    control.aligned = false;
    control.pending[0] = control.pending[1] = -1;
}

void PanelController::move(Byte address, Byte position) {
    const int index = indexOf(address);
    if (index < 0 || !validPosition(index, position) || manualActive()) return;
    auto& control = state_[index];
    const int previous = control.position;
    control.position = position;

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

bool PanelController::nudge(Byte address, int delta) {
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
        if (tone == 0 || target_ == Target::B) control.position = next;
    }
    control.aligned = true;
    control.pickupPosition = control.pickupValue = control.position;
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

bool PanelController::startManual() {
    if (manualActive() || target_ == Target::Both) return false;
    clearPending();
    resetPickup();
    for (unsigned index = 0; index < controlCount; ++index) manualValues_[index] = state_[index].position;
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
        invalidate(feedback.tone ? static_cast<Target>(feedback.tone) : Target::Both);
    }
    if (feedback.kind == FeedbackKind::Snapshot) {
        invalidate(static_cast<Target>(feedback.tone));
        for (unsigned index = 0; index < controlCount; ++index) {
            updateFromRack(index, feedback.tone - 1, message[7 + controls[index].address]);
        }
    }
    if (feedback.kind == FeedbackKind::Edit) {
        for (unsigned offset = 7; offset < length - 1; offset += 2) {
            const int index = indexOf(message[offset]);
            if (index >= 0) updateFromRack(index, feedback.tone - 1, message[offset + 1]);
        }
    }
    return feedback;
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
    return {control.position, pickup, {control.tones[0], control.tones[1]}};
}

int PanelController::nextChoice(Byte address) const {
    const int index = indexOf(address);
    if (index < 0 || controls[index].kind != ControlKind::Selector) return -1;
    const auto& definition = controls[index];
    const auto& state = state_[index];
    auto choice = [&definition](int value) {
        const int option = value / definition.stride;
        return option < definition.choices ? option : definition.choices - 1;
    };
    int current = -1;
    for (unsigned tone = 0; tone < 2; ++tone) {
        if (!includes(target_, tone)) continue;
        const auto known = state.tones[tone];
        const int value = state.pending[tone] >= 0 ? state.pending[tone] :
            known.source == Source::Unknown ? -1 : known.value;
        if (value < 0 || (current >= 0 && current != choice(value))) {
            current = -1;
            break;
        }
        current = choice(value);
    }
    if (current < 0) current = choice(state.position);
    return ((current + 1) % definition.choices) * definition.stride;
}

}
