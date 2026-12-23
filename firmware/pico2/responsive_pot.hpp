/*
 * Adapted from ResponsiveAnalogRead for the Pico SDK and MIDI controls.
 * https://github.com/dxinteractive/ResponsiveAnalogRead
 *
 * Copyright (c) 2016 Damien Clarke
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace bench {

// Pico SDK adaptation of Damien Clarke's ResponsiveAnalogRead snap curve.
// One instance per pot. Input is a 12-bit ADC average, output is 7-bit MIDI.
class ResponsivePot {
public:
    int position() const { return position_; }

    // Don't re-seed pickup from a single noisy conversion on a Tone press.
    // A large simultaneous pot movement does need a fresh starting point.
    int rebase(int adc) {
        if (position_ >= 0 && std::abs(adc - anchor_) <= 3 * step)
            return reset(anchor_);
        return reset(adc);
    }

    int reset(int adc) {
        older_ = previous_ = adc;
        smooth_ = static_cast<float>(adc);
        error_ = 0;
        variation_ = 0;
        direction_ = 0;
        restartWindow(adc);
        position_ = adc / step;
        return position_;
    }

    int update(int adc, uint32_t now) {
        if (position_ < 0) return reset(adc);
        // Reject isolated spikes before fast tracking can amplify them.
        const int raw = std::clamp(adc, std::min(older_, previous_), std::max(older_, previous_));
        variation_ += (std::abs(adc - previous_) - variation_) * 0.125f;
        older_ = previous_;
        previous_ = adc;

        // Signed error cancels alternating noise. Sustained motion gives a
        // larger gain, up to unity for a quick turn.
        const float delta = raw - smooth_;
        error_ += (delta - error_) * 0.2f;
        const float activity = std::abs(error_);
        const float gain = std::clamp(2 * activity / (activity + 256), 0.09f, 1.0f);
        smooth_ += delta * gain;

        // A second path measures small movements even in noisy readings.
        sum_ += adc - history_[cursor_];
        history_[cursor_] = adc;
        cursor_ = (cursor_ + 1) % window;
        const int mean = sum_ / window;

        const int centre = position_ * step + step / 2;
        const int sign = raw >= centre ? 1 : -1;
        // For a continuing sweep bypass the long average. High unsigned
        // variation with little net movement indicates noise instead.
        const bool following = sign == direction_ && now - lastMove_ < 30 &&
                               (variation_ < step / 2 || activity > 56);
        const int distance = std::abs(raw - centre);
        const float travel = (smooth_ - centre) * sign;
        if (distance < step / 2 || travel < 26) return position_;

        const int fast = static_cast<int>(smooth_ + 0.5f);
        int sample = fast;
        // Two noisy scans can push the median past three steps. Bypass the
        // average only when the smoothed reading confirms a large move too.
        const bool largeMove = distance > 3 * step && travel > 3 * step;
        if (!following && !largeMove) {
            // Both estimates must agree on the direction. Keeping the wake
            // threshold below 32 counts allows a sustained one-step edit.
            if ((mean - centre) * sign < 27 || (mean - anchor_) * sign < 27)
                return position_;
            sample = sign > 0 ? std::min(mean, fast) : std::max(mean, fast);
        }
        position_ = std::clamp(sample / step, 0, 127);
        direction_ = sign;
        lastMove_ = now;
        restartWindow(sample);
        return position_;
    }

private:
    void restartWindow(int value) {
        // Old history must not pull the pot back after a fast sweep.
        anchor_ = value;
        history_.fill(value);
        sum_ = value * window;
    }
    static constexpr int step = 4096 / 128;
    int position_ = -1, previous_ = 0, older_ = 0;
    float smooth_ = 0, error_ = 0, variation_ = 0;
    int anchor_ = 0;
    static constexpr int window = 40;
    std::array<uint16_t, window> history_{};
    int cursor_ = 0, sum_ = 0;
    int direction_ = 0;
    uint32_t lastMove_ = 0;
};

} // namespace bench
