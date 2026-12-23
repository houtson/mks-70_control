#pragma once

#include <cstdint>

namespace bench {

// AB is (GP8 << 1) | GP15. Measured clockwise cycle: 11 10 00 01 11.
// Count whole detents only. Contact bounce walks the same path backwards.
class Quadrature {
public:
    int edge(unsigned ab) {
        static constexpr int8_t step[4][4] = {
            {0, 1,-1, 0}, {-1,0,0,1}, {1,0,0,-1}, {0,-1,1,0}
        };
        if ((last_ ^ ab) == 3) quarter_ = 0;
        quarter_ += step[last_][ab];
        last_ = ab;
        if (ab != 3) return 0;
        const int result = quarter_ / 4;
        quarter_ = 0;
        return result;
    }
private:
    unsigned last_ = 3;
    int quarter_ = 0;
};

// Trigger once on stable release, so a held button cannot confirm the
// next screen, including a button held across boot.
class Click {
public:
    bool update(bool down, uint32_t now) {
        if (!started_) {
            started_ = true;
            stable_ = raw_ = down;
        }
        if (raw_ != down) {
            raw_ = down;
            since_ = now;
        }
        if (stable_ == raw_ || now - since_ < 15) return false;
        stable_ = raw_;
        if (stable_) {
            armed_ = true;
            return false;
        }
        const bool click = armed_;
        armed_ = false;
        return click;
    }
    bool held() const { return raw_ || stable_; }
private:
    uint32_t since_ = 0;
    bool started_ = false, raw_ = false, stable_ = false, armed_ = false;
};

} // namespace bench
