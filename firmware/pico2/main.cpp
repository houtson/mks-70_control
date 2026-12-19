#include <cstdio>

#include "pico/stdlib.h"

#include "controller.hpp"

int main() {
    stdio_init_all();
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);

    mks70::PanelController controller;

    while (true) {
        gpio_put(PICO_DEFAULT_LED_PIN, true);
        std::printf("MKS-70 Pico 2 | Tone controls: %u | Pending edits: %s\n",
                    mks70::controlCount, controller.hasPending() ? "yes" : "no");
        sleep_ms(500);
        gpio_put(PICO_DEFAULT_LED_PIN, false);
        sleep_ms(500);
    }
}
