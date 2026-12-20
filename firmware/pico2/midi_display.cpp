#include "display_echo.hpp"

#include "hardware/irq.h"
#include "hardware/sync.h"
#include "hardware/uart.h"
#include "pico/stdlib.h"

namespace {

constexpr unsigned midiRx = 1; // Physical pin 2. GP0 stays unassigned.
constexpr unsigned halfPeriodMs = 500;
constexpr unsigned pulseMs = 80;

echo::Receiver receiver;
echo::Snapshot latest;
volatile bool pending = false;
volatile bool midiSeen = false;

// One producer on core 0. The OLED takes ~8.2 ms per refresh, so keep the
// UART draining even during SPI writes and only publish complete snapshots.
void receiveMidi() {
    constexpr uint32_t errors = UART_UARTDR_OE_BITS | UART_UARTDR_BE_BITS |
                                UART_UARTDR_PE_BITS | UART_UARTDR_FE_BITS;
    while (uart_is_readable(uart0)) {
        const auto word = uart_get_hw(uart0)->dr;
        if (word & errors) {
            receiver.reset();
            continue;
        }
        midiSeen = true;
        if (receiver.feed(static_cast<uint8_t>(word), latest)) pending = true;
    }
}

void startMidi() {
    gpio_pull_up(midiRx);
    gpio_set_function(midiRx, GPIO_FUNC_UART);
    uart_init(uart0, 31250);
    uart_set_format(uart0, 8, 1, UART_PARITY_NONE);
    uart_set_hw_flow(uart0, false, false);
    irq_set_exclusive_handler(UART0_IRQ, receiveMidi);
    irq_set_enabled(UART0_IRQ, true);
    uart_set_irqs_enabled(uart0, true, false);
}

bool takeSnapshot(echo::Snapshot& screen) {
    if (!pending) return false;
    const auto saved = save_and_disable_interrupts();
    screen = latest;
    pending = false;
    restore_interrupts(saved);
    return true;
}

} // namespace

int main() {
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
    startMidi();

    static ssd1309::Frame frame;
    auto screen = echo::waiting(false);
    echo::render(screen, true, frame);
    ssd1309::start(frame);

    bool waitingForEcho = false;
    bool blinking = false;
    bool visible = true;
    uint32_t lastToggle = 0;
    uint32_t lastFrame = 0;
    while (true) {
        const uint32_t now = to_ms_since_boot(get_absolute_time());
        bool redraw = false;
        if (takeSnapshot(screen)) {
            lastFrame = now;
            const bool flash = screen.flashes();
            if (flash && !blinking) {
                visible = true;
                lastToggle = now;
            }
            blinking = flash;
            redraw = true;
        } else if (!screen.channel && !waitingForEcho && midiSeen) {
            waitingForEcho = true;
            screen = echo::waiting(true);
            redraw = true;
        }
        if (blinking && now - lastToggle >= halfPeriodMs) {
            lastToggle = now;
            visible = !visible;
            redraw = true;
        }

        // Heartbeat until the first valid frame, then pulse on each reception.
        gpio_put(PICO_DEFAULT_LED_PIN, screen.channel ? now - lastFrame < pulseMs
                                                     : now % 1000 < pulseMs);
        if (redraw) {
            echo::render(screen, visible, frame);
            ssd1309::show(frame);
        }
        sleep_ms(1);
    }
}
