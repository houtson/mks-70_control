#include "vcf_panel.hpp"
#ifdef MKS70_NAVIGATION
#include "navigation.hpp"
#include "name_flash.hpp"
#include "midi_debug.hpp"
#include "performance.hpp"
extern "C" {
volatile bench::MidiMailbox mks70_debug{};
bench::PerfMailbox mks70_perf{};
}
#endif
#ifdef MKS70_PANEL
#include "breadboard.hpp"
#endif

#include "hardware/adc.h"
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "hardware/uart.h"
#include "pico/stdlib.h"

namespace {
constexpr uint midiTx = 0, midiRx = 1;
constexpr uint buttonA = 16, buttonB = 17, firstPot = 26;
constexpr uint adcInputs = MKS70_ADC_INPUTS;
static_assert(adcInputs > 0 && adcInputs <= 3);
#ifdef MKS70_PANEL
using bench::bindings::breadboard;
bench::VcfPanel panel(breadboard);
// Target A/B on GP2/3. First bank on GP4..7, optional second on GP18..21.
constexpr uint targetPin = 2, optionPin = 4, secondPin = 18;
constexpr unsigned primary = breadboard.buttons[1].definition() ? 1 : 0;
constexpr bool twoBanks = breadboard.buttons[0].definition() && breadboard.buttons[1].definition();
constexpr uint32_t ledPins = (3u << targetPin) | (15u << optionPin) |
                             (twoBanks ? 15u << secondPin : 0u);
void showLeds(uint32_t now) {
    uint32_t bits = static_cast<uint32_t>(panel.target()) << targetPin;
    bits |= panel.optionLeds(primary, now) << optionPin;
    if constexpr (twoBanks) bits |= panel.optionLeds(0, now) << secondPin;
    gpio_put_masked(ledPins, bits);
}
#else
bench::VcfPanel panel;
#endif
#ifdef MKS70_NAVIGATION
constexpr uint encoderA = 8, encoderB = 15, encoderPush = 22;
bench::Navigation ui(panel);
bench::NameStore store;
bench::NameFlash flash;
bool midiActivity = false;
bench::MidiDebug monitor(mks70_debug);
bench::Performance perf(mks70_perf);
bench::Quadrature encoder;
volatile int detents = 0;

// Keep decoding during the 8 ms blocking OLED write. Only the foreground
// touches the menu, the display, or MIDI transmission.
void onEncoder(uint, uint32_t) {
    const auto levels = gpio_get_all();
    const unsigned ab = ((levels >> encoderA) & 1u) * 2 + ((levels >> encoderB) & 1u);
    detents += encoder.edge(ab);
}

int takeDetents() {
    const auto saved = save_and_disable_interrupts();
    const int count = detents;
    detents = 0;
    restore_interrupts(saved);
    return count;
}
#else
auto& ui = panel;
#endif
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
#ifdef MKS70_NAVIGATION
    bench::Performance::peak(perf.data.maxQueued, static_cast<uint8_t>(in - out));
#endif
    while (true) {
        const auto saved = save_and_disable_interrupts();
        if (lost) {
            out = in;
            lost = false;
            restore_interrupts(saved);
            ui.receiveError();
#ifdef MKS70_NAVIGATION
            monitor.receiveError();
            ++perf.data.rxErrors;
#endif
            return;
        }
        if (out == in) {
            restore_interrupts(saved);
            return;
        }
        const uint8_t byte = fifo[out++];
        restore_interrupts(saved);
        ui.receive(byte, now);
#ifdef MKS70_NAVIGATION
        if (byte != 0xfe) midiActivity = true; // Active sensing can run indefinitely.
        monitor.incoming(byte, now);
        ++perf.data.rxBytes;
#endif
    }
}

void transmit(const uint8_t* data, unsigned length) {
    uart_write_blocking(uart0, data, length);
#ifdef MKS70_NAVIGATION
    monitor.outgoing(data, length, to_ms_since_boot(get_absolute_time()));
    perf.data.txBytes += length;
#endif
}

void startHardware() {
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
#ifdef MKS70_PANEL
    gpio_init_mask(ledPins);
    showLeds(0);
    gpio_set_dir_out_masked(ledPins);
#endif
    for (uint pin : {buttonA, buttonB}) {
        gpio_init(pin);
        gpio_set_dir(pin, GPIO_IN);
        gpio_pull_up(pin);
    }
#ifdef MKS70_NAVIGATION
    for (uint pin : {encoderA, encoderB, encoderPush}) {
        gpio_init(pin);
        gpio_set_dir(pin, GPIO_IN);
        gpio_pull_up(pin);
    }
    constexpr uint edges = GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL;
    gpio_set_irq_enabled_with_callback(encoderA, edges, true, onEncoder);
    gpio_set_irq_enabled(encoderB, edges, true);
#endif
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
#ifdef MKS70_NAVIGATION
    if (flash.available()) store.restore(ui.names, flash);
    else ui.names.error = true;
#endif
    ui.paint(0, frame);
    ssd1309::start(frame);
#ifdef MKS70_NAVIGATION
    monitor.start();
#endif
    while (true) {
        const auto start = get_absolute_time();
        const auto nextScan = delayed_by_ms(start, 1);
        const auto now = to_ms_since_boot(start);
#ifdef MKS70_NAVIGATION
        perf.begin(static_cast<uint32_t>(to_us_since_boot(start)));
        const auto drainStart = time_us_32();
#endif
        drainMidi(now);
        bench::VcfPanel::Readings readings{};
#ifdef MKS70_NAVIGATION
        const auto adcStart = time_us_32();
        perf.data.drain += adcStart - drainStart;
        bench::Performance::peak(perf.data.maxDrain, adcStart - drainStart);
        perf.startAdc(adcStart);
#endif
        for (uint channel = 0; channel < adcInputs; ++channel) {
            adc_select_input(channel);
            busy_wait_us_32(3);
            adc_read(); // Discard the first conversion after switching inputs.
            // Average within the scan so extra noise rejection doesn't add
            // another scan of latency to a fast turn.
            constexpr unsigned samples = 32;
            unsigned sum = 0;
            for (unsigned i = 0; i < samples; ++i) sum += adc_read();
            readings[channel] = (sum + samples / 2) / samples;
        }
#ifdef MKS70_NAVIGATION
        const auto adcTime = time_us_32() - adcStart;
        perf.data.adc += adcTime;
        bench::Performance::peak(perf.data.maxAdc, adcTime);
#endif
        const uint8_t buttons = (!gpio_get(buttonA) ? 1 : 0) | (!gpio_get(buttonB) ? 2 : 0);
#ifdef MKS70_NAVIGATION
        const bool push = !gpio_get(encoderPush);
        const int steps = takeDetents();
        perf.data.detents += steps < 0 ? -steps : steps;
        const bool idle = ui.page() == bench::Navigation::Page::Panel && !buttons && !push && !steps;
        mks70::MidiFrame probe{};
        const bool probing = monitor.service(panel, idle, now, &probe);
        bench::NavigationFrame command = probe;
        if (probing) {
            panel.scan(readings, 0, now, true);
        } else {
            command = ui.scan(readings, buttons, push, steps, now);
        }
        if (command.length) transmit(command.bytes, command.length);
#else
        panel.scan(readings, buttons, now);
#endif

        const auto& batch = panel.prepare(now);
        if (batch.count) {
            for (unsigned i = 0; i < batch.count; ++i)
                transmit(batch.messages[i], batch.messageSize);
            panel.sent(batch.count);
        }
        gpio_put(PICO_DEFAULT_LED_PIN, panel.led(now));
#ifdef MKS70_PANEL
        showLeds(now);
#endif
#ifdef MKS70_NAVIGATION
        // Skip the blocking 8 ms SPI transfer only inside a timed burst.
        // Continue parsing and logging every incoming display frame.
        if (monitor.sweeping()) {
            ++perf.data.sweeps;
            perf.end(time_us_32());
            continue;
        }
        const bool busy = midiActivity || probing || ui.page() == bench::Navigation::Page::Writing ||
                          buttons || push || steps || command.length ||
                          batch.count || panel.pending() || lost || in != out || (uart_get_hw(uart0)->fr & UART_UARTFR_BUSY_BITS);
        midiActivity = false;
        const auto storeStart = time_us_32();
        if (flash.available()) store.service(ui.names, flash, now, busy);
        const auto paintStart = time_us_32();
        bench::Performance::peak(perf.data.maxStore, paintStart - storeStart);
        const bool show = ui.paint(now, frame);
        const auto paintTime = time_us_32() - paintStart;
        perf.data.paint += paintTime;
        bench::Performance::peak(perf.data.maxPaint, paintTime);
        if (show) {
            const auto spiStart = time_us_32();
            ssd1309::show(frame);
            const auto spiTime = time_us_32() - spiStart;
            ++perf.data.shows;
            perf.data.spi += spiTime;
            bench::Performance::peak(perf.data.maxSpi, spiTime);
        }
        perf.end(time_us_32());
#else
        if (ui.paint(now, frame)) ssd1309::show(frame);
#endif
        sleep_until(nextScan);
    }
}
