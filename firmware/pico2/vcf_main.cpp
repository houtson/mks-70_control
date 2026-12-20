#include "vcf_panel.hpp"

#include "hardware/adc.h"
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "hardware/uart.h"
#include "pico/stdlib.h"

namespace {
constexpr uint midiTx = 0, midiRx = 1;
constexpr uint buttonA = 16, buttonB = 17, firstPot = 26;
constexpr uint adcInputs = MKS70_ADC_INPUTS;
static_assert(adcInputs > 0 && adcInputs <= bench::VcfPanel::parameters.size());
bench::VcfPanel panel;
ssd1309::Frame frame;

// The UART must keep receiving during an 8 ms SPI transfer. Only the ISR
// writes this FIFO. The foreground masks IRQs for one byte at a time.
uint8_t fifo[256];
volatile uint8_t in = 0, out = 0;
volatile bool lost = false;

void onMidi() {
    constexpr uint32_t errors = UART_UARTDR_OE_BITS | UART_UARTDR_BE_BITS |
                                UART_UARTDR_PE_BITS | UART_UARTDR_FE_BITS;
    while (uart_is_readable(uart0)) {
        const auto word = uart_get_hw(uart0)->dr;
        const uint8_t next = static_cast<uint8_t>(in + 1);
        if ((word & errors) || next == out) {
            lost = true;
        } else {
            fifo[in] = static_cast<uint8_t>(word);
            in = next;
        }
    }
}

void drainMidi(uint32_t now) {
    while (true) {
        const auto saved = save_and_disable_interrupts();
        if (lost) {
            out = in;
            lost = false;
            restore_interrupts(saved);
            panel.receiveError();
            return;
        }
        if (out == in) {
            restore_interrupts(saved);
            return;
        }
        const uint8_t byte = fifo[out++];
        restore_interrupts(saved);
        panel.receive(byte, now);
    }
}

void startHardware() {
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
    for (uint pin : {buttonA, buttonB}) {
        gpio_init(pin);
        gpio_set_dir(pin, GPIO_IN);
        gpio_pull_up(pin);
    }
    adc_init();
    for (uint channel = 0; channel < adcInputs; ++channel)
        adc_gpio_init(firstPot + channel);

    uart_init(uart0, 31250);
    uart_set_format(uart0, 8, 1, UART_PARITY_NONE);
    uart_set_hw_flow(uart0, false, false);
    gpio_set_function(midiTx, GPIO_FUNC_UART);
    gpio_pull_up(midiRx);
    gpio_set_function(midiRx, GPIO_FUNC_UART);
    irq_set_exclusive_handler(UART0_IRQ, onMidi);
    irq_set_enabled(UART0_IRQ, true);
    uart_set_irqs_enabled(uart0, true, false);
}
} // namespace

int main() {
    startHardware();
    panel.paint(0, frame);
    ssd1309::start(frame);
    while (true) {
        const auto nextScan = make_timeout_time_ms(1);
        const auto now = to_ms_since_boot(get_absolute_time());
        drainMidi(now);
        bench::VcfPanel::Readings readings{};
        for (uint channel = 0; channel < adcInputs; ++channel) {
            adc_select_input(channel);
            busy_wait_us_32(3);
            adc_read(); // Discard the first conversion after switching inputs.
            unsigned sum = 0;
            for (unsigned i = 0; i < 8; ++i) sum += adc_read();
            readings[channel] = (sum + 4) / 8;
        }
        const uint8_t buttons = (!gpio_get(buttonA) ? 1 : 0) | (!gpio_get(buttonB) ? 2 : 0);
        panel.scan(readings, buttons, now);

        const auto& batch = panel.prepare(now);
        if (batch.count) {
            for (unsigned i = 0; i < batch.count; ++i)
                uart_write_blocking(uart0, batch.messages[i], batch.messageSize);
            panel.sent(batch.count);
        }
        gpio_put(PICO_DEFAULT_LED_PIN, panel.led(now));
        if (panel.paint(now, frame)) ssd1309::show(frame);
        sleep_until(nextScan);
    }
}
