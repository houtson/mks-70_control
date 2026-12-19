# MKS-70 controller for Pico 2

This C++17 project targets the Arm Cortex-M33 on the Raspberry Pi Pico 2 (RP2350). It builds the shared [controller](../../src/controller.cpp) and [Vecoven codec](../../src/vecoven.cpp) used by the web panel. The bench firmware starts the controller in its idle state, blinks the onboard LED, and reports status over USB serial. DIN MIDI, panel scanning and display drivers are still to be ported.

The [selected display](../../docs/03-mks-70-controller-spec.md#first-display) is the Waveshare 2.42-inch yellow SSD1309 OLED. The separate display test exercises it at 128 × 64 pixels over 4-wire SPI.

## Build in VS Code

1. Open this `firmware/pico2` directory with **File → Open Folder** so the Raspberry Pi Pico extension sees it as a Pico project. Keep the repository checkout intact so CMake can find the shared sources under `src/`.
2. With the Raspberry Pi Pico extension enabled, run **Raspberry Pi Pico: Compile Pico Project** from the Command Palette. The project selects Pico SDK 2.2.0 and the extension's Arm GCC toolchain.
3. Find the output at `build/mks70_pico2.uf2`.

With the extension's SDK, toolchain and picotool installed, the same build can be run from the repository root with CMake and Ninja on your path.

```sh
cmake -S firmware/pico2 -B firmware/pico2/build -G Ninja
cmake --build firmware/pico2/build
```

## Run on the board

1. Hold **BOOTSEL** while connecting the Pico 2 over USB, then copy `build/mks70_pico2.uf2` to the **RP2350** drive.
2. After reboot, the onboard LED should blink once a second. Open the board's USB serial port in a serial monitor. It should report `MKS-70 Pico 2 | Tone controls: 44 | Pending edits: no` once a second.

[Raspberry Pi Pico SDK and USB flashing instructions](https://www.raspberrypi.com/documentation/microcontrollers/c_sdk.html)

## SSD1309 SPI bench test

The same VS Code build creates `build/mks70_ssd1309_test.uf2`. With USB unplugged, connect the OLED in its factory **4-wire SPI** configuration. Use the signal labels on the module to identify the cable leads. The test uses SPI1 at 1 MHz in mode 0, with no MISO connection.

| Waveshare OLED | Pico 2 connection | Physical header pin |
| --- | --- | ---: |
| VCC | 3V3(OUT) | 36 |
| GND | GND | 18 |
| DIN | GP11 / SPI1 TX (MOSI) | 15 |
| CLK | GP10 / SPI1 SCK | 14 |
| CS | GP13 | 17 |
| DC | GP14 | 19 |
| RST / RES | GP12 | 16 |

[Waveshare SPI wiring and interface selection](https://www.waveshare.com/wiki/2.42inch_OLED_Module) · [Raspberry Pi Pico 2 header pinout](https://datasheets.raspberrypi.com/pico/Pico-2-Pinout.pdf)

Hold **BOOTSEL** while connecting USB and copy `mks70_ssd1309_test.uf2` to the **RP2350** drive. After reboot, the OLED should show a full-screen border, a small checkerboard near the upper left, and a vertical line sweeping across the screen. The onboard LED should blink. If the LED blinks and the screen stays blank, check VCC, GND, the SPI mode selection and the CS, DC and RST wiring.
