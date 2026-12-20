#include "vcf_panel.hpp"

#include <cstdlib>
#include <cstring>

namespace bench {
using namespace mks70;

void VcfPanel::receive(uint8_t byte, uint32_t now) {
    if (!midiSeen_) {
        midiSeen_ = true;
        rack_ = echo::waiting(true);
        if (!overlay_) dirty_ = true;
    }
    const unsigned length = stream_.feed(byte);
    if (!length) return;
    const auto* bytes = stream_.data();
    if (bytes[1] == 0x7d) {
        const bool flashing = rack_.flashes();
        if (!echo::decode(bytes, length, rack_)) return;
        if (!flashing) {
            visible_ = true;
            lastBlink_ = now;
        }
        lastEcho_ = now;
        if (!overlay_) dirty_ = true;
        return;
    }

    // Never infer a value from rounded display text. Native PGR messages
    // invalidate old values and APR/IPR restore them in the shared engine.
    const auto feedback = controller_.receive(bytes, length);
    if (overlay_ && feedback.kind != FeedbackKind::Ignored) dirty_ = true;
}

void VcfPanel::receiveError() {
    stream_.reset();
    controller_.invalidate(Target::Both);
    dirty_ = true;
}

void VcfPanel::showControls(uint32_t now) {
    lastGesture_ = now;
    overlay_ = dirty_ = true;
}

void VcfPanel::scan(const Readings& adc, uint8_t buttons, uint32_t now) {
    if (buttons != candidate_) {
        changed_ = now;
        candidate_ = buttons;
        // Don't send queued edits for the old target while deciding a press.
        if (buttons & ~held_) controller_.stop();
    }
    bool pressed = false;
    if (candidate_ != held_ && now - changed_ >= 15) {
        pressed = (candidate_ & ~held_) != 0;
        held_ = candidate_;
        if (pressed) {
            // Latch on new presses only. Releasing a chord keeps Both selected.
            target_ = static_cast<Target>(held_);
            controller_.selectTarget(target_);
            showControls(now);
        }
    }

    unsigned moved = pots_.size();
    for (unsigned i = 0; i < pots_.size(); ++i) {
        auto& pot = pots_[i];
        const auto address = parameters[i].address;
        const int previous = pot.position();
        // Rebase every pot so a previous sweep cannot bleed into a new Tone.
        const int position = pressed ? pot.rebase(adc[i]) : pot.update(adc[i], now);
        if (position == previous) continue;
        if (previous < 0 || pressed || (candidate_ & ~held_)) {
            controller_.setPosition(address, position);
            continue;
        }
        controller_.move(address, position);
        // Keep the displayed pot if it is still moving during a multi-pot scan.
        if (moved != active_) moved = i;
    }
    if (moved < pots_.size()) {
        active_ = moved;
        showControls(now);
    }
}

void VcfPanel::sent(uint8_t count) {
    controller_.completeEdits(count);
    if (overlay_) dirty_ = true;
}

bool VcfPanel::led(uint32_t now) const {
    return rack_.channel ? now - lastEcho_ < 80 : now % 1000 < 80;
}

namespace {
using ssd1309::Frame;

void text(Frame& frame, unsigned row, unsigned column, const char* s, unsigned inset = 1) {
    const unsigned shift = row == 1 ? 2 : 1;
    while (*s && column < 16) {
        const unsigned pos = row * 2 * ssd1309::width + 8 * column++ + inset;
        echo::drawGlyph(frame, pos, *s++, shift);
    }
}

void number(Frame& frame, unsigned row, unsigned column, unsigned value) {
    char digits[] = "   ";
    digits[2] = '0' + value % 10;
    if (value >= 10) digits[1] = '0' + (value / 10) % 10;
    if (value >= 100) digits[0] = '1';
    text(frame, row, column, digits);
}

void value(Frame& frame, unsigned column, const ToneValue& tone) {
    if (tone.source == Source::Unknown) text(frame, 1, column, "---");
    else number(frame, 1, column, tone.value);
}

void bar(Frame& frame, unsigned page, unsigned level) {
    for (unsigned x = 0; x < 128; ++x)
        frame[page * 128 + x] = x <= level ? 0x3c : 0x08;
}

void drawControls(Frame& frame, Target target, const char* label, const ControlView& v) {
    frame.fill(0);
    if (target == Target::Both) text(frame, 0, 1, "BOTH", 3);
    else text(frame, 0, 0, target == Target::A ? "TONE A" : "TONE B", 3);
    text(frame, 0, 16 - std::strlen(label), label);
    for (unsigned x = 0; x < 52; ++x) {
        frame[x] ^= 0xff;
        frame[128 + x] ^= 0xff;
    }

    if (target == Target::Both) {
        text(frame, 1, 0, "A        B");
        value(frame, 2, v.tones[0]);
        value(frame, 11, v.tones[1]);
        if (v.pickup == Pickup::Relative) {
            bar(frame, 4, v.tones[0].value);
            bar(frame, 5, v.tones[1].value);
            text(frame, 3, 4, "RELATIVE");
        }
    } else {
        const auto& tone = v.tones[target == Target::A ? 0 : 1];
        text(frame, 1, 0, "POT");
        number(frame, 1, 4, v.position);
        text(frame, 1, 8, tone.source == Source::Sent ? "SENT" : "RACK");
        value(frame, 13, tone);
        // Opposing pointers share the same 0..127 scale.
        constexpr Byte upper[] = {0x7c, 0x3c, 0x1c, 0x0c, 0x04};
        constexpr Byte lower[] = {0x7c, 0x78, 0x70, 0x60, 0x40};
        for (int x = 0; x < 128; ++x) {
            const int a = std::abs(x - tone.value);
            const int b = std::abs(x - v.position);
            if (tone.source != Source::Unknown && a < 5) frame[4 * 128 + x] = upper[a];
            frame[5 * 128 + x] = 0x01 | (b < 5 ? lower[b] : 0);
        }
        if (v.pickup == Pickup::Live) text(frame, 3, 6, "LIVE");
        else if (v.pickup == Pickup::Align) {
            if (v.position < tone.value) text(frame, 3, 1, "MOVE HIGHER >>");
            else if (v.position > tone.value) text(frame, 3, 1, "<< MOVE LOWER");
            else text(frame, 3, 4, "ALIGNED");
        }
    }
    if (v.pickup == Pickup::Waiting) text(frame, 3, 2, "RECALL PATCH");
}
} // namespace

bool VcfPanel::paint(uint32_t now, ssd1309::Frame& frame) {
    if (overlay_ && now - lastGesture_ >= overlayMs) {
        overlay_ = false;
        dirty_ = true;
    }
    if (rack_.flashes() && now - lastBlink_ >= 500) {
        lastBlink_ = now;
        visible_ = !visible_;
        if (!overlay_) dirty_ = true;
    }
    // Limit local OLED writes during a sweep. Incoming echo never extends
    // the overlay, and the most recent snapshot survives behind it.
    if (!dirty_ || (overlay_ && now - lastPaint_ < 33)) return false;
    if (overlay_) drawControls(frame, target_, parameters[active_].label, view());
    else echo::render(rack_, visible_, frame);
    lastPaint_ = now;
    dirty_ = false;
    return true;
}

} // namespace bench
