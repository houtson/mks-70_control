# MKS-70 controller for Pico 2

This C++17 project targets the Arm Cortex-M33 on the Raspberry Pi Pico 2 (RP2350). The build produces five independent UF2 files. Load one at a time.

| File in `build/` | Purpose |
| --- | --- |
| **`mks70_vcf.uf2`** | Edit cutoff, resonance and VCF envelope depth on Tone A, Tone B or both. Default VS Code build, Flash and F5 target. |
| `mks70_cutoff.uf2` | Single-pot version with pickup and display echo. Only GP26 is sampled. |
| `mks70_display_echo.uf2` | Receive the rack's r8 display SysEx on DIN MIDI IN and mirror it on the OLED. |
| `mks70_ssd1309_test.uf2` | Test OLED wiring with a moving pattern. |
| `mks70_pico2.uf2` | Run the idle [controller](../../src/controller.cpp) and [Vecoven codec](../../src/vecoven.cpp) bench build with USB serial status. |

The [selected display](../../docs/03-mks-70-controller-spec.md#first-display) is the Waveshare 2.42-inch yellow SSD1309 OLED. The separate display test exercises it at 128 × 64 pixels over 4-wire SPI.

## VCF controller on the breadboard

Keep the [OLED](#ssd1309-spi-bench-test) and MIDI IN wiring from the echo test. Disconnect power before wiring. Use the MIDI breakout's 3.3 V logic pins.

| Function | GPIO | Physical pin | Connect to |
| --- | --- | ---: | --- |
| UART0 TX | GP0 | 1 | MIDI OUT driver's logic input |
| UART0 RX | GP1 | 2 | MIDI IN receiver's logic output |
| Select Tone A | GP16 | 21 | Momentary switch to GND, internal pull-up |
| Select Tone B | GP17 | 22 | Momentary switch to GND, internal pull-up |
| VCF cutoff | GP26 / ADC0 | 31 | Linear pot wiper, outer legs to 3V3 OUT (36) and AGND (33) |
| VCF resonance | GP27 / ADC1 | 32 | Second pot wiper, same outer connections |
| VCF envelope depth | GP28 / ADC2 | 34 | Third pot wiper, same outer connections |

Connect **MKS-70 OUT → breakout IN** and **breakout OUT → MKS-70 IN**. Use the [SWD Flash task](#flash-and-debug-over-swd) or copy `mks70_vcf.uf2` in BOOTSEL mode. The display and buttons work without a computer after programming.

### First test

1. Use control channel **3**, SYSTEM EXCLUSIVE **ON**, SYSEX APR **ON**, SYSEX IPR **ON**, COMPATIBILITY **OFF** and EDIT DISPLAY **SYSEX** on the r8 rack. The [controller channel](vcf_panel.hpp) is fixed for this bench build. The mirror still accepts any display channel.
2. Save any edits you want to keep. With the Pico running, recall a different Patch on the rack. The display echo alone cannot initialise pickup. **RECALL PATCH** means a selected Tone still lacks the displayed parameter value. Check MIDI 13, 14 and 15 and the control channel if the prompt persists. Repeat the recall after reconnecting MIDI.
3. Tap **A** (the power-up default) or **B**. The buttons latch the local edit destination and send no MIDI. The selection dot on the mirrored screen still belongs to the rack. Turn each knob separately. The last one moved selects **CUTOFF**, **RESONANCE** or **ENV DEPTH** on the OLED. Each has its own pickup state and 0–127 range.
4. Follow **MOVE HIGHER** or **MOVE LOWER**. The top pointer is the target value, the bottom pointer the pot. Reaching or crossing the target silently acquires pickup. Further movement edits just that parameter. **RACK** identifies native feedback, **SENT** the last value transmitted. Check the rack's temporary screen and listen for the change.
5. Press both buttons together, then release. **RELATIVE** moves the selected parameter on both Tones by the same amount, limiting each to 0–127. Both starting values must be known. Tap either button to return to single-Tone pickup.
6. Stop moving the pots. After **1.8 seconds** the newest mirrored screen returns, including changes received while editing. This timeout leaves the target and pickup state intact.

![Host-rendered pickup, live, relative and returned rack screens](../../output/images/MKS-70-Pico-2-VCF.png)

The [adapter](vcf_panel.cpp) feeds filtered 12-bit ADC readings and debounced presses to the [same engine as the browser](../../src/controller.cpp). Outbound Tone IPR addresses are `0x22` for cutoff, `0x23` for resonance and `0x25` for envelope depth. The engine sends one parameter per 12 ms batch, with one message per selected Tone. When several knobs move together, it takes turns sending their latest values. It does not send patch changes, MIDI Thru or storage commands. Recall messages invalidate obsolete values. Incoming APR and IPR can establish or update pickup. A UART error or overflow disarms both Tones. Silent disconnection cannot be detected.

### Pot stability

The first breadboard test confirmed both buttons and the Tone A cutoff view. The stationary pot fluctuated by one or two MIDI steps. The revised [pot filter](responsive_pot.hpp) adapts the [ResponsiveAnalogRead](https://github.com/dxinteractive/ResponsiveAnalogRead) smoothing curve for Pico SDK samples. It rejects isolated spikes and checks small changes against a rolling average of 40 scans. Fast turns bypass that wait. Only accepted changes reach pickup or restart the OLED timer.

The revised filter stopped the jitter and restored the idle display on the single-pot breadboard. The three-pot build uses a separate filter per input. After each ADC channel change it discards the first conversion and averages the next eight.

To check the expanded breadboard, hold all three pots still for ten seconds at several positions, including the middle. The rack echo should return after 1.8 seconds and stay visible. Then try a single step in each direction, a fast sweep and both end stops. Check that sweeping one knob leaves the other two parameters untouched.

## Display echo on the breadboard

1. With USB disconnected, wire the OLED using the [SPI table below](#ssd1309-spi-bench-test). All OLED targets share the same driver and pin assignments.
2. Connect the isolated 3.3 V DIN MIDI receiver's logic supply to **3V3 OUT (pin 36)** and logic ground to **GND (pin 3)**. Wire the receiver's idle-high 3.3 V data output to **GP1 (pin 2)**. Verify the signal direction on the breakout. Leave GP0 free. Connect **MKS-70 MIDI OUT → receiver MIDI IN**.
3. For the receive-only test, hold **BOOTSEL** while connecting USB and copy **`build/mks70_display_echo.uf2`** to the **RP2350** drive. USB provides power after reboot. This target has no USB serial console or MIDI output.
4. On the [r8 rack](../../docs/13-r8-firmware-handover.md#external-contract), enable **SYSTEM EXCLUSIVE SEND**. Change screens on the front panel. If the screen is unchanged after connection, toggle SEND off and back on to request a fresh snapshot from r8. Set **EDIT DISPLAY** to **SYSEX** for temporary screens during external SysEx edits. Leave GU280 off with the original VFD.

| OLED | How to interpret it |
| --- | --- |
| `WAITING FOR MIDI` | No clean UART byte yet. Check the cable direction, breakout and GP1 after changing screens. |
| `WAITING FOR ECHO` | Bytes have arrived but no complete display snapshot yet. Check SEND and the rack's display-echo firmware. Ordinary MIDI and stock Vecoven messages alone cannot supply the screen. |
| Rack text | The onboard LED changes from a once-per-second heartbeat to a short pulse per valid display reception. The latest screen stays visible through silence or disconnection. |

The receiver listens to all 16 control channels on this single cable. UART0 uses 31,250 baud, 8N1. Its interrupt handler accepts only valid 52-byte snapshots, ignores interleaved MIDI real-time bytes and tolerates pauses during a frame. The foreground loop takes the newest complete snapshot and writes the OLED over SPI1.

The main Patch screen centres the name on the top row in light 5 × 14 pixel lettering. The [renderer](display_echo.cpp) trims the rack's outer padding and keeps spaces within the name. Characters start eight pixels apart for names of up to 16 characters and seven pixels apart for 17 or 18 characters. Flashing characters keep their place.

The bottom row shows the Patch identifier, Tone B and Tone A in rack order. The 3 × 3 dot follows the rack's selection even while the Tone number flashes. The local A/B edit target is shown separately on the VCF overlay.

![Firmware rendering of Back/Forth Chase and Electric Piano 1 with opposite Tone selections](../../output/images/MKS-70-Pico-2-Patch.png)

The local VCF overlay and echoed `TONE-A` and `TONE-B` parameter screens use the same light 5 × 14 lettering as the Patch screen. Startup and menu screens retain the heavier lettering. The rack mirror supports native digit codes, printable ASCII and independent flashing. Unknown glyphs use a centre dot.

![Host-rendered OLED buffers from r8 Patch and cutoff captures](../../output/images/MKS-70-Pico-2-echo.png)

## Build in VS Code

For the **VCF controller**, press **⌘⇧B** on macOS (Terminal → Run Build Task) with either the repository root or `firmware/pico2` open. Both default tasks build `firmware/pico2/build/swd/mks70_vcf.elf` and its UF2 with the Pico SDK.

With the repository root open, **Terminal → Run Task → Flash Pico 2 VCF controller (SWD)** programs the Pico via the probe. Open `firmware/pico2` directly for F5 debugging and the Raspberry Pi Pico sidebar.

To build all five firmware images in the normal build directory, follow these steps.

1. Open this `firmware/pico2` directory with **File → Open Folder** so the Raspberry Pi Pico extension sees it as a Pico project. Keep the repository checkout intact so CMake can find the shared sources under `src/`.
2. With the Raspberry Pi Pico extension enabled, run **Raspberry Pi Pico: Compile Pico Project** from the Command Palette. The project selects Pico SDK 2.2.0 and the extension's Arm GCC toolchain.
3. Select the UF2 for the desired test from `build/`.

With the extension's SDK, toolchain and picotool installed, the same build can be run from the repository root with CMake and Ninja on your path.

```sh
cmake -S firmware/pico2 -B firmware/pico2/build -G Ninja
cmake --build firmware/pico2/build
```

## Flash and debug over SWD

Open **`firmware/pico2`** as the VS Code folder. To reopen it later, choose **File → Open Recent → pico2**. Enable the Raspberry Pi Pico and Cortex-Debug extensions. Connect the [Debug Probe](https://www.raspberrypi.com/documentation/microcontrollers/debug-probe.html) **D** socket to the Pico 2 DEBUG header (SWCLK, GND, SWDIO), connect the probe to the computer and power the Pico separately by USB. Leave **U** disconnected so the MIDI receiver has GP1 to itself. BOOTSEL is unnecessary.

| Action | VS Code command |
| --- | --- |
| Flash and run | **Raspberry Pi Pico: Flash Pico Project (SWD)** in the Command Palette or **Terminal → Run Task → Flash**. OpenOCD programs, verifies, resets and exits. |
| Debug | Choose **Pico 2: MKS-70 VCF controller (SWD)** in Run and Debug. **F5** builds, programs and pauses at `main` before the OLED is initialised. Press **F5** again to continue. |
| End the session | **Shift+F5** releases the probe. Stop debugging before using the standalone Flash command. |

Both actions build only `mks70_vcf` in Debug mode under `build/swd/`. They use the same ELF and leave the usual `build/` outputs alone. The [tasks](.vscode/tasks.json) and [launch configuration](.vscode/launch.json) use the Pico extension's installed SDK tools under `~/.pico-sdk`.

To inspect outgoing bytes, break at `uart_write_blocking` in [vcf_main.cpp](vcf_main.cpp) and examine `batch.messages`. To inspect incoming feedback, break after `controller_.receive` in [vcf_panel.cpp](vcf_panel.cpp). Pausing can lose MIDI bytes. After a long pause, continue and recall a Patch when safe.

## Controller engine bench test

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

## Host test

From the repository root, test the stream decoder and OLED pixels without a Pico SDK or hardware.

```sh
c++ -std=c++17 -Wall -Wextra -Ifirmware/pico2 test/pico_display_test.cpp firmware/pico2/display_echo.cpp -o /tmp/mks70-pico-display-test
/tmp/mks70-pico-display-test
c++ -std=c++17 -Wall -Wextra -Isrc -Ifirmware/pico2 test/pico_vcf_test.cpp firmware/pico2/vcf_panel.cpp firmware/pico2/display_echo.cpp src/controller.cpp src/vecoven.cpp -o /tmp/mks70-pico-vcf-test
/tmp/mks70-pico-vcf-test
```
