#pragma once

#include <stdint.h>

namespace mks70 {

enum class ButtonAction : uint8_t { None, Tap, LongPress };

class MomentaryButton {
public:
    void press(uint32_t now) {
        if (pressed_) return;
        pressed_ = true;
        longPress_ = false;
        since_ = now;
    }

    ButtonAction tick(uint32_t now) {
        if (!pressed_ || longPress_ || now - since_ < 600) return ButtonAction::None;
        longPress_ = true;
        return ButtonAction::LongPress;
    }

    ButtonAction release(uint32_t now) {
        if (!pressed_) return ButtonAction::None;
        const auto action = longPress_ ? ButtonAction::None :
            (now - since_ >= 600 ? ButtonAction::LongPress : ButtonAction::Tap);
        cancel();
        return action;
    }

    void cancel() { pressed_ = false; }
private:
    uint32_t since_{};
    bool pressed_{};
    bool longPress_{};
};

enum class LedMode : uint8_t { Off, On, SlowFlash, Flash };

class Indicator {
public:
    void set(LedMode mode, uint8_t brightness, uint32_t now) {
        if (mode != mode_) since_ = now;
        mode_ = mode;
        brightness_ = brightness > 100 ? 100 : brightness;
    }

    uint8_t level(uint32_t now) const {
        if (mode_ == LedMode::Off) return 0;
        if (mode_ == LedMode::On) return brightness_;
        const uint32_t half = mode_ == LedMode::SlowFlash ? 500 : 250;
        return ((now - since_) / half) % 2 == 0 ? brightness_ : 0;
    }

private:
    uint32_t since_{};
    LedMode mode_{};
    uint8_t brightness_{};
};

}
