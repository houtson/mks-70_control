#pragma once

#include <atomic>
#include <cstdint>

namespace bench {

// One writer on core 0. The SWD reader never requests a reset or writes SRAM.
// Keep this word order in sync with performance.py. Times are microseconds.
struct PerfWindow {
    uint32_t elapsed, scans, busy, maxWork, overBudget, maxLoopGap, maxAdcGap, gapsOver5ms;
    uint32_t adc, maxAdc, drain, maxDrain, rxBytes, rxErrors, maxQueued, txBytes;
    uint32_t paint, maxPaint, shows, spi, maxSpi, maxStore, detents, sweeps;
};
static_assert(sizeof(PerfWindow) == 24 * sizeof(uint32_t));

struct PerfSlot {
    volatile uint32_t serial;
    PerfWindow data;
};
struct PerfMailbox {
    static constexpr uint32_t version = 0x50465201; // PFR v1
    static constexpr unsigned capacity = 64;
    volatile uint32_t signature, latest;
    PerfSlot slots[capacity];
};
static_assert(sizeof(PerfSlot) == 100 && sizeof(PerfMailbox) == 6408);

class Performance {
public:
    explicit Performance(PerfMailbox& port) : port_(port) {}
    PerfWindow data{};

    static void peak(uint32_t& maximum, uint32_t value) {
        if (value > maximum) maximum = value;
    }

    // Complete the previous iteration at the next start, including the wait.
    // Unsigned differences handle the 32-bit microsecond timer wrapping.
    void begin(uint32_t now) {
        if (!started_) {
            port_.signature = PerfMailbox::version;
            started_ = true;
            start_ = now;
        } else {
            peak(data.maxLoopGap, now - loop_);
            if (now - start_ >= 1000000) {
                data.elapsed = now - start_;
                publish();
                data = {};
                start_ = now;
            }
        }
        loop_ = now;
        ++data.scans;
    }

    void startAdc(uint32_t now) {
        if (sampled_) {
            const uint32_t gap = now - previousAdc_;
            peak(data.maxAdcGap, gap);
            if (gap > 5000) ++data.gapsOver5ms;
        }
        previousAdc_ = now;
        sampled_ = true;
    }

    void end(uint32_t now) {
        const uint32_t work = now - loop_;
        data.busy += work;
        peak(data.maxWork, work);
        if (work > 1000) ++data.overBudget;
    }

private:
    void publish() {
        const uint32_t serial = port_.latest + 1;
        auto& slot = port_.slots[(serial - 1) % PerfMailbox::capacity];
        slot.serial = 0;
        std::atomic_thread_fence(std::memory_order_release);
        slot.data = data;
        std::atomic_thread_fence(std::memory_order_release);
        slot.serial = serial;
        port_.latest = serial;
    }
    PerfMailbox& port_;
    uint32_t start_ = 0, loop_ = 0, previousAdc_ = 0;
    bool started_ = false, sampled_ = false;
};
} // namespace bench
