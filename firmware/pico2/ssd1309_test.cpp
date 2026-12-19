#include <array>
#include <cstddef>
#include <cstdint>

#include "hardware/spi.h"
#include "pico/stdlib.h"

namespace {

constexpr uint clockPin = 10;
constexpr uint dataPin = 11;
constexpr uint resetPin = 12;
constexpr uint selectPin = 13;
constexpr uint dataCommandPin = 14;
constexpr uint spiFrequency = 1'000'000;

constexpr uint width = 128;
constexpr uint height = 64;
constexpr uint pages = height / 8;
using Frame = std::array<uint8_t, width * pages>;

void initOutput(uint pin, bool level) {
    gpio_init(pin);
    gpio_put(pin, level);
    gpio_set_dir(pin, GPIO_OUT);
}

void writeDisplay(bool data, const uint8_t* bytes, std::size_t size) {
    gpio_put(dataCommandPin, data);
    gpio_put(selectPin, false);
    spi_write_blocking(spi1, bytes, size);
    gpio_put(selectPin, true);
}

void initDisplay() {
    initOutput(selectPin, true);
    initOutput(dataCommandPin, false);
    initOutput(resetPin, false);

    spi_init(spi1, spiFrequency);
    spi_set_format(spi1, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    gpio_set_function(clockPin, GPIO_FUNC_SPI);
    gpio_set_function(dataPin, GPIO_FUNC_SPI);

    sleep_ms(20);
    gpio_put(resetPin, true);
    sleep_ms(20);

    constexpr uint8_t commands[] = {
        0xAE,       // Display off while filling RAM.
        0xD5, 0x80, // Display clock.
        0xA8, height - 1, // Multiplex ratio for 64 rows.
        0xD3, 0,    // Display offset.
        0x40,       // Start at row 0.
        0xA1,       // Segment remap.
        0xC8,       // Reversed COM scan.
        0xDA, 0x12, // Alternate COM pin configuration.
        0x81, 0x7F, // Contrast.
        0xD9, 0x22, // Pre-charge period.
        0x20, 0,    // Horizontal RAM addressing.
        0xA4,       // Display follows RAM.
        0xA6,       // Normal polarity.
    };
    writeDisplay(false, commands, sizeof(commands));
}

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

void show(const Frame& frame) {
    constexpr uint8_t window[] = {
        0x21, 0, width - 1, // Column range.
        0x22, 0, pages - 1, // Page range.
    };
    writeDisplay(false, window, sizeof(window));
    writeDisplay(true, frame.data(), frame.size());
}

} // namespace

int main() {
    initOutput(PICO_DEFAULT_LED_PIN, false);
    initDisplay();
    show(makePattern(1));
    constexpr uint8_t displayOn = 0xAF;
    writeDisplay(false, &displayOn, 1);

    for (uint frame = 1; ; ++frame) {
        const auto nextFrame = make_timeout_time_ms(50);
        gpio_put(PICO_DEFAULT_LED_PIN, frame % 20 < 10);
        show(makePattern(1 + frame % (width - 2)));
        sleep_until(nextFrame);
    }
}
