#include "ssd1309.hpp"
#include "pico/stdlib.h"

using namespace ssd1309;

namespace {

Frame makePattern(uint sweepColumn) {
    Frame frame{};
    for (uint page = 0; page < pages; ++page) {
        auto* row = frame.data() + page * width;
        if (page == 0 || page == pages - 1) {
            const uint8_t edge = page == 0 ? 0x01 : 0x80;
            for (uint x = 0; x < width; ++x) {
                row[x] = edge;
            }
        }
        // Place the checkerboard off-centre so the orientation is visible.
        if (page >= 2 && page < 4) {
            for (uint x = 12; x < 44; ++x) {
                row[x] = (x / 4) % 2 == 0 ? 0x0F : 0xF0;
            }
        }
        row[0] = 0xFF;
        row[width - 1] = 0xFF;
        row[sweepColumn] = 0xFF;
    }
    return frame;
}

} // namespace

int main() {
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
    start(makePattern(1));

    for (uint frame = 1; ; ++frame) {
        const auto nextFrame = make_timeout_time_ms(50);
        gpio_put(PICO_DEFAULT_LED_PIN, frame % 20 < 10);
        show(makePattern(1 + frame % (width - 2)));
        sleep_until(nextFrame);
    }
}
