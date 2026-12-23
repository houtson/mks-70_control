#include "vcf_panel.hpp"
#include "edit_display.hpp"

#include <algorithm>

namespace bench {
using namespace mks70;

VcfPanel::VcfPanel()
    : VcfPanel(PanelMap{{bindings::Cutoff, bindings::Resonance, bindings::VcfEnv},
                        {bindings::Unused, bindings::Unused}}) {
    chordButtons_ = true;
}

VcfPanel::VcfPanel(PanelMap map) : map_(map), target_(map.start) {
    controller_.resetLink(channel);
    controller_.selectTarget(target_);
    // Only the standard VCF test layout offers the GP28 shortcut.
    if (map.pots[0].address == bindings::Cutoff.address &&
        map.pots[1].address == bindings::Resonance.address &&
        map.pots[2].address == bindings::VcfEnv.address) thirdPot_ = 0;
    for (auto p : map_.pots) {
        if (p.address) {
            active_ = p;
            return;
        }
    }
    for (auto p : map_.buttons) {
        if (p.definition()) {
            active_ = p;
            return;
        }
    }
}

mks70::Feedback VcfPanel::receive(uint8_t byte, uint32_t now) {
    const unsigned length = parse(byte);
    return length ? receiveFrame(message(), length, now) : Feedback{};
}

unsigned VcfPanel::parse(uint8_t byte) {
    if (!midiSeen_) {
        midiSeen_ = true;
        rack_ = echo::waiting(true);
        if (!overlay_) dirty_ = true;
    }
    return stream_.feed(byte);
}

Feedback VcfPanel::receiveFrame(const uint8_t* bytes, unsigned length, uint32_t now) {
    if (bytes[1] == 0x7d) {
        const bool flashing = rack_.flashes();
        if (!echo::decode(bytes, length, rack_)) return {};
        if (!flashing) {
            visible_ = true;
            lastBlink_ = now;
        }
        patchRequest_ = -1;
        lastEcho_ = now;
        if (!overlay_) dirty_ = true;
        return {};
    }

    // Never infer a value from rounded display text. Native PGR messages
    // invalidate old values and APR/IPR restore them in the shared engine.
    const auto feedback = controller_.receive(bytes, length);
    if (feedback.kind == FeedbackKind::Recall && !feedback.tone) resetPatchTarget();
    if (patchRequest_ >= 0 && feedback.kind == FeedbackKind::Recall) {
        patchNumberSeen_ = !feedback.tone && feedback.number == patchRequest_;
        if (!patchNumberSeen_) patchRequest_ = -1;
    } else if (patchRequest_ >= 0 && patchNumberSeen_ && feedback.kind == FeedbackKind::Patch) {
        // Same-slot recalls can suppress the r8 display echo. Use only the
        // matching native Patch reply for a fallback, never the saved names.
        const auto* payload = bytes + 7;
        const int a = payload[0x1d] + 1, b = payload[0x26] + 1;
        if (a <= 100 && b <= 100) {
            auto& g = rack_.glyphs;
            g.fill(' ');
            g[0] = patchRequest_ < 64 ? 'I' : 'C';
            g[1] = '-';
            g[2] = 'A' + patchRequest_ / 8 % 8;
            g[3] = '1' + patchRequest_ % 8;
            std::copy_n(feedback.name, std::strlen(feedback.name), g.begin() + 5);
            // Original two-cell Tone fields use 00 for the hundredth slot.
            for (int i : {26, 30}) {
                const int n = i == 26 ? b : a;
                g[i] = n < 10 ? ' ' : '0' + n / 10 % 10;
                g[i + 1] = '0' + n % 10;
            }
            rack_.channel = channel;
            dirty_ = true;
        }
        patchRequest_ = -1;
    }
    if (!rack_.channel && feedback.kind == FeedbackKind::Recall) {
        rack_ = echo::waiting(true);
        dirty_ = true;
    }
    if (overlay_ && feedback.kind != FeedbackKind::Ignored) dirty_ = true;
    return feedback;
}

void VcfPanel::resetPatchTarget() {
    resumeMain();
    // A on the standard panel. Keep fixed-target bench maps on their configured part.
    if (target_ == map_.start) return;
    target_ = map_.start;
    controller_.selectTarget(target_);
    rebasePots_ = true;
}

void VcfPanel::beginPatchLoad(int slot, uint32_t now) {
    patchRequest_ = slot;
    patchNumberSeen_ = false;
    patchStarted_ = now;
    rack_ = echo::waiting(true);
    resumeMain();
}

void VcfPanel::showTestPatchReady() {
    // An unchanged Patch may return all six native frames without an r8 echo.
    if (rack_.channel) return;
    std::copy_n("      I-A1      " "  TONE DATA IN  ", rack_.glyphs.size(), rack_.glyphs.begin());
    dirty_ = true;
}

void VcfPanel::receiveError() {
    patchRequest_ = -1;
    stream_.reset();
    if (!rack_.channel) rack_ = echo::waiting(midiSeen_);
    controller_.invalidate(Target::Both);
    dirty_ = true;
}

void VcfPanel::showControls(uint32_t now) {
    lastGesture_ = now;
    overlay_ = dirty_ = true;
}

namespace {
// GP28 can stand in for the stepped waveform switch on the breadboard.
// Keep two counts of hysteresis on each side of the zone boundaries.
int waveformPosition(int position, int previous = -1) {
    constexpr int stride = bindings::LfoWave.definition()->stride;
    constexpr int low = 43, high = 85, margin = 2;
    if (previous == 0 && position < low + margin) return previous;
    if (previous == stride && position >= low - margin && position < high + margin) return previous;
    if (previous == 2 * stride && position >= high - margin) return previous;
    return position < low ? 0 : position < high ? stride : 2 * stride;
}

struct Choices {
    int index[2]{-1, -1};
    Byte mask = 0;
};

// Use the same pending / known choice for drawing, cycling and driving LEDs.
// A partial Both snapshot must never look like a matching pair.
Choices choices(const ControlDefinition& def, Target target, const ControlView& view) {
    Choices result;
    bool missing = false;
    for (unsigned tone = 0; tone < 2; ++tone) {
        if (!(static_cast<Byte>(target) & (1u << tone))) continue;
        result.index[tone] = view.displayedChoice(def, tone);
        if (result.index[tone] < 0) {
            missing = true;
            continue;
        }
        result.mask |= 1u << result.index[tone];
    }
    if (missing) result.mask = 0;
    return result;
}
} // namespace

Byte VcfPanel::optionLeds(unsigned button, uint32_t now) {
    if (button >= map_.buttons.size()) return 0;
    const auto p = map_.buttons[button];
    const auto* def = p.definition();
    if (!def || !def->choices) return 0;
    const auto selected = choices(*def, target_, view(p.address));
    const bool mixed = target_ == Target::Both && selected.mask &&
                       selected.index[0] != selected.index[1];
    // Only B's differing option flashes. Keep A visible as the cycling reference.
    auto& flash = mixedFlash_[button];
    flash.set(mixed ? LedMode::SlowFlash : LedMode::Off, 100, now);
    if (mixed && !flash.level(now)) return 1u << selected.index[0];
    return selected.mask;
}

void VcfPanel::advance(Parameter p, uint32_t now) {
    const auto* def = p.definition();
    if (!def || !def->choices) return;
    active_ = p;
    showControls(now);
    const auto current = choices(*def, target_, view());
    if (!current.mask) return;
    // With different known values in Both, advance from A and set both.
    const int next = (current.index[target_ == Target::B ? 1 : 0] + 1) % def->choices;
    controller_.move(p.address, next * def->stride);
}

void VcfPanel::applyEncoder(Parameter p, int change, uint32_t now) {
    // Selectors take a representative value. Continuous edits use a delta
    // so that Both retains the difference between A and B.
    if (p.definition()->choices) controller_.move(p.address, change);
    else controller_.nudge(p.address, change, NudgeMode::KeepPot);
    active_ = p;
    showControls(now);
}

void VcfPanel::selectThirdPot(int steps, uint16_t adc, uint32_t now) {
    using namespace bindings;
    constexpr Parameter options[]{VcfEnv, Env1Attack, Env1Decay, Env1Sustain, Env1Release,
                                  Env2Attack, Env2Decay, Env2Sustain, Env2Release,
                                  LfoRate, LfoDelay, LfoWave};
    if (thirdPot_ < 0) return;
    const int next = std::clamp(thirdPot_ + steps, 0, int(std::size(options)) - 1);
    if (next != thirdPot_) {
        // Discard only GP28's queued motion and re-arm pickup at its physical
        // position. Cutoff and resonance keep their pickup and pending edits.
        const int position = pots_[2].rebase(adc);
        const auto rearm = [&](Parameter p) {
            controller_.setPosition(p.address, p.address == LfoWave.address ?
                                    waveformPosition(position) : position);
        };
        rearm(options[thirdPot_]);
        thirdPot_ = next;
        map_.pots[2] = options[next];
        rearm(map_.pots[2]);
    }
    active_ = map_.pots[2];
    showControls(now);
}

void VcfPanel::scan(const Readings& adc, uint8_t buttons, uint32_t now, bool trackingOnly) {
    if (firstScan_) {
        // A button down at power-up must be released before it can act.
        candidate_ = held_ = buttons;
        firstScan_ = false;
    }
    Byte targetButtons = 0, presses = 0;
    for (unsigned i = 0; i < map_.buttons.size(); ++i) {
        const Byte bit = 1u << i;
        if (chordButtons_ || map_.buttons[i].address == bindings::CycleTarget.address)
            targetButtons |= bit;
        if ((buttons ^ candidate_) & bit) {
            candidate_ ^= bit;
            changed_[i] = now;
            if (buttons & bit & targetButtons) controller_.stop();
        }
        if (((candidate_ ^ held_) & bit) && now - changed_[i] >= 15) {
            held_ ^= bit;
            presses |= held_ & bit;
        }
    }
    const bool targetPressed = (presses & targetButtons) != 0;
    const bool decidingTarget = (candidate_ & ~held_ & targetButtons) != 0;
    if (targetPressed) {
        if (chordButtons_) target_ = static_cast<Target>(held_);
        else target_ = target_ == Target::A ? Target::B :
                       target_ == Target::B ? Target::Both : Target::A;
        controller_.selectTarget(target_);
        // Make the selected choice visible even without the external LEDs.
        for (auto p : map_.buttons)
            if (p.definition()) active_ = p;
        showControls(now);
    }

    const bool rebase = targetPressed || rebasePots_;
    rebasePots_ = false;
    Parameter moved = bindings::Unused;
    for (unsigned i = 0; i < pots_.size(); ++i) {
        const auto p = map_.pots[i];
        if (!p.address) continue;
        auto& pot = pots_[i];
        const int previous = pot.position();
        // Rebase every pot so a previous sweep cannot bleed into a new Tone.
        const int position = rebase ? pot.rebase(adc[i]) : pot.update(adc[i], now);
        if (position == previous) continue;
        const bool silent = previous < 0 || rebase || decidingTarget || trackingOnly;
        if (p.address == bindings::LfoWave.address) {
            const auto v = view(p.address);
            const int next = waveformPosition(position, v.position);
            if (silent) {
                controller_.setPosition(p.address, next);
                continue;
            }
            if (next != v.position) {
                const auto* def = p.definition();
                const auto current = choices(*def, target_, v);
                // A new zone selects the same shape on both parts. Never
                // write on missing feedback or re-send the existing shape.
                if (current.mask && current.mask != (1u << def->choiceIndex(next)))
                    controller_.move(p.address, next);
                else
                    controller_.setPosition(p.address, next);
            }
        } else if (silent) {
            controller_.setPosition(p.address, position);
            continue;
        } else {
            controller_.move(p.address, position);
        }
        if (moved.address != active_.address) moved = p;
    }
    if (moved.address) {
        active_ = moved;
        showControls(now);
    }
    // A simultaneous target press wins. A selector alone never stops a pot edit.
    if (!targetPressed && !decidingTarget) {
        for (unsigned i = 0; i < map_.buttons.size(); ++i)
            if (presses & (1u << i)) advance(map_.buttons[i], now);
    }
}

void VcfPanel::sent(uint8_t count) {
    controller_.completeEdits(count);
    if (overlay_) dirty_ = true;
}

bool VcfPanel::led(uint32_t now) const {
    return rack_.channel ? now - lastEcho_ < 80 : now % 1000 < 80;
}

bool VcfPanel::editing(uint32_t now) {
    if (overlay_ && now - lastGesture_ >= overlayMs) resumeMain();
    return overlay_;
}

bool VcfPanel::paint(uint32_t now, ssd1309::Frame& frame) {
    // Keep the selected row visible during the short MIDI round trip.
    // A missing response must not leave the old sound looking current.
    if (patchRequest_ >= 0) {
        if (now - patchStarted_ < 400 && !overlay_) return false;
        patchRequest_ = -1;
    }
    editing(now);
    if (rack_.flashes() && now - lastBlink_ >= 500) {
        lastBlink_ = now;
        visible_ = !visible_;
        if (!overlay_) dirty_ = true;
    }
    // Limit local OLED writes during a sweep. Incoming echo never extends
    // the overlay, and the most recent snapshot survives behind it.
    if (!dirty_ || (overlay_ && now - lastPaint_ < 33)) return false;
    if (!overlay_) {
        echo::render(rack_, visible_, frame);
    } else if (target_ != Target::Both &&
               (active_.address == bindings::Cutoff.address || active_.address == bindings::Resonance.address)) {
        vcf::draw(frame, target_, active_.address == bindings::Resonance.address,
                  view(bindings::Cutoff.address), view(bindings::Resonance.address));
    } else if (target_ != Target::Both && envelope::isStage(active_.address)) {
        envelope::draw(frame, target_, active_.address, controller_);
    } else if (target_ != Target::Both && lfo::isControl(active_.address)) {
        lfo::draw(frame, target_, active_.address, controller_);
    } else {
        const bool hasPot = std::any_of(map_.pots.begin(), map_.pots.end(), [&](Parameter p) {
            return p.address == active_.address;
        });
        edit::draw(frame, target_, active_, controller_, hasPot);
    }
    lastPaint_ = now;
    dirty_ = false;
    return true;
}

} // namespace bench
