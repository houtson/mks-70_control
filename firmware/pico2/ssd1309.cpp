#include "ssd1309.hpp"

#include "hardware/spi.h"
#include "pico/stdlib.h"

namespace ssd1309 {
namespace {

constexpr uint clockPin = 10;
constexpr uint dataPin = 11;
constexpr uint resetPin = 12;
constexpr uint selectPin = 13;
constexpr uint dataCommandPin = 14;
constexpr uint spiFrequency = 1'000'000;
Frame displayed;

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

void setWindow(uint8_t left, uint8_t right, uint8_t top, uint8_t bottom) {
    const uint8_t window[] = {0x21, left, right, 0x22, top, bottom};
    writeDisplay(false, window, sizeof(window));
}
} // namespace

void show(const Frame& frame) {
    // Each page covers eight rows. Keep unchanged pages on the OLED and
    // send at most one span per changed page, including any erased pixels.
    for (unsigned page = 0; page < pages; ++page) {
        const auto* next = frame.data() + page * width;
        const auto* old = displayed.data() + page * width;
        unsigned left = 0, right = width - 1;
        while (left < width && next[left] == old[left]) ++left;
        if (left == width) continue;
        while (right > left && next[right] == old[right]) --right;
        setWindow(left, right, page, page);
        writeDisplay(true, next + left, right - left + 1);
    }
    displayed = frame;
}

void start(const Frame& first) {
    initDisplay();
    // The contents of RAM are unknown after reset, including blank areas.
    setWindow(0, width - 1, 0, pages - 1);
    writeDisplay(true, first.data(), first.size());
    displayed = first;
    constexpr uint8_t displayOn = 0xAF;
    writeDisplay(false, &displayOn, 1);
}

} // namespace ssd1309
