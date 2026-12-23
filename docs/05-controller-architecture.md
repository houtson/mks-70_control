# Shared browser and Pico 2 controller architecture

> **Bench update · 20 December 2026** — The owner reports that the three-pot VCF breadboard and display echo are running. Use the [C2 specification](03-mks-70-controller-spec.md) for the panel and the [Pico 2 development plan](15-pico-panel-plan.md) for the original test sequence. The original proposal below records the earlier design.

**Status** · Proposed. The existing Web MIDI tester is the reference for rack behavior that has been exercised so far. The target is a standalone hardware editor for the MKS-70 running Vecoven 3.x with the stock voice hardware.

The [cutoff slice](../webmidi/README.md#shared-engine-cutoff-test) has been confirmed sending cutoff edits to the rack over one-way MIDI. The [shared full panel](../webmidi/README.md#shared-engine-full-panel) uses the same portable C++ engine and Vecoven codec in `src/controller.cpp` and `src/vecoven.cpp`. The panel definition in `src/panel_controls.def` generates the browser catalog. The browser modules build as standalone WebAssembly with Clang. The [Pico 2 VCF prototype](../firmware/pico2/README.md#vcf-controller-on-the-breadboard) uses the same engine for cutoff, resonance and envelope depth. The owner verified the receive-only OLED mirror, including flashing, Tone dots and responsiveness, on the r8 rack. Both Tone buttons, the filtered cutoff pot and the return to the mirror were confirmed on the single-pot breadboard. The three-pot build still needs a rack test.

## Goals

- Give all 44 Tone parameters dedicated physical controls, with A / B / Both selection, no-jump pickup, MANUAL and the Waveshare OLED.
- Use the browser to audition the same editing rules and MIDI messages that will run on the Pico 2. Use a bench panel to validate feel, timing and electrical behavior.
- Keep the control mapping usable before GPIO assignments, switch wiring and display layout are final. Preserve room for future Patch/Tone workflows and a separate PWM protocol profile.

## Build one controller engine

Use portable **C++17** for the controller engine and the Vecoven codec. Compile it natively for the Pico 2 with the Raspberry Pi C/C++ SDK, to WebAssembly with Clang for the browser, and to a normal desktop executable for tests. C++ fits the existing project language, and WebAssembly lets Chrome exercise the same implementation that ships on the hardware. Use a small C interface at the JavaScript boundary and fixed-size buffers in the core. [Raspberry Pi C/C++ SDK](https://www.raspberrypi.com/documentation/microcontrollers/c_sdk.html) · [WASI SDK Clang toolchain](https://github.com/WebAssembly/wasi-sdk)

```text
Browser controls / Web MIDI            Pico 2 panel / DIN MIDI
            │                                    │
            └────── control events / MIDI ────────┘
                                │
                   Shared C++ controller engine
                 Edit state · pickup · MIDI codec
                                │
                    MIDI output / display state
            ┌───────────────────┴─────────────────┐
     Web MIDI / browser display           DIN MIDI / SPI OLED
```

| Proposed location | Responsibility |
| --- | --- |
| `core/` | Portable library. The controller owns Tone A/B state, pickup, Both, MANUAL, output pacing and a display snapshot. The Vecoven 3.x codec owns wire addresses, value conversions and MIDI encoding/decoding. |
| `panel/` | Panel definition with stable control IDs, labels, groups, physical control types and parameter bindings. Used by the Pico firmware and exported through the WebAssembly interface for the browser to render. |
| `webmidi/` | Browser view and Web MIDI adapter. DOM events become control events. JavaScript supplies the clock, sends and receives Web MIDI messages, and renders the display snapshot. The browser retains its bench tools and browser-local name storage. |
| `firmware/pico2/` | Pico SDK build, hardware bindings, input scanning and calibration, UART MIDI, SPI OLED and optional settings storage. |
| `test/` | Native tests using timestamped control events and recorded or synthetic MIDI frames. Browser smoke tests exercise the WebAssembly and Web MIDI boundary. |

The [Pico SDK bench project](../firmware/pico2/README.md) builds the shared engine and codec for Pico 2 and exposes an onboard LED heartbeat and USB serial status. Separate targets test the OLED and mirror the rack display over DIN MIDI.

## Represent the real panel

Keep three maps with different jobs. Each panel control has a stable ID such as `filter.cutoff`. The panel definition binds that ID to a musical parameter or action. The protocol profile binds the musical parameter to a MIDI address and legal values. The board map binds the control ID to an ADC channel, switch inputs or GPIO. Changing an input pin or moving a control on the faceplate requires only its own map to change.

| Panel entry | Physical input or output | What crosses the engine boundary |
| --- | --- | --- |
| `filter.cutoff` | Pot | Calibrated position on a 0–127 scale. The Vecoven 3.x profile encodes Filter Cutoff at Tone address `0x22`. |
| `dco2.fine_tune` | Pot | Same position event as cutoff, with its own calibration. |
| `chorus.mode` | Cycle button and three LEDs | Step forward or, with SHIFT, backward. The profile supplies the labels Off / 1 / 2 and their MIDI values. |
| `edit.target` | Momentary button and two LEDs | Cycle A → B → Both. The current edit target also appears on the display. |
| `manual` | Momentary button | Review a frozen physical Tone snapshot. Send only on confirmation for one part. |
| `display` | 128 × 64 Waveshare SSD1309 OLED over SPI | A read-only view of target, active parameter, physical position, A/B values, pickup status and relevant names or send progress. |

The [C2 front panel](03-mks-70-controller-spec.md#tone-control-assignments) uses **26 Tone pots and 18 Tone selectors**, plus three Patch pots and two Patch selectors. Keep the browser’s existing fader and pot events interchangeable with physical pot events. Include a 128 × 64 display preview to test what fits.

The Pico 2 exposes three ADC channels. The 29 analogue controls will need expansion. Prototype a small bank on an analogue multiplexer with one ADC input and keep the choice of final multiplexers or external ADCs in the board design. The scanner owns settling, filtering, hysteresis and endpoint calibration. Switch decoding owns debounce and waits for a stable position before reporting a change. On startup, the adapter reports the initial panel positions without generating edit gestures, so MANUAL has real inputs and connecting the controller leaves the sound alone. [Pico 2 board specifications](https://www.raspberrypi.com/products/raspberry-pi-pico-2/)

For the hardware controller, plan to load user defaults from EEPROM at startup. MIDI channel and edit mode are initial candidates. The final settings list and storage implementation are deferred. Loading defaults should leave the rack sound alone.

## Share behavior across the boundary

The engine accepts initial panel state, user actions, complete MIDI messages and a monotonic clock. It produces complete outgoing MIDI messages and a display snapshot. Web MIDI supplies complete messages directly. The Pico's DIN adapter assembles the UART byte stream into MIDI messages, handles interleaved real-time bytes and preserves message order on output. The engine owns pacing and the order of paired A/B writes. It marks a value as sent once the output accepts the message, and marks it as rack-sourced when feedback supplies the value.

- **Pickup.** Keep physical position, known Tone value and value source separate. On startup, recall or target change, acquire or re-arm as appropriate. A moved pot shows the physical and Tone markers immediately. Crossing the known value arms the control, and the next movement edits the sound. An unknown value keeps pickup waiting.
- **Both.** Use relative movement for continuous controls. A +10 gesture takes cutoff A from 30 to 40 and B from 70 to 80. Clamp each separately. Require both starting values. Compare incremental movement against the [Candidate 1 reversible sweep trial](03-mks-70-controller-spec.md#pickup-and-joint-editing) before changing the shared engine. Cycle buttons step from A and apply the new choice to both.
- **MANUAL.** Snapshot all 44 physical values and the A or B target for review. After confirmation, pace the writes and expose send progress. A detected recall or link failure can interrupt the batch, so report a partial send. Block MANUAL when Both is selected.
- **Feedback and recall.** Decode Patch APR/PGR, Tone APR/IPR and stored Patch names in the shared Vecoven codec as they move over from the tester. Keep received values distinct from local estimates. Invalidate affected Tone values on a detected recall or connection change. DIN MIDI provides no automatic cable-disconnect signal, so allow a deliberate refresh and label local estimates. Keep Patch recall, the experimental Tone load and the C4 hold available as browser bench actions. The hardware product requirements for Patch and Tone recall remain open. [Vecoven 3.x research](02-mks-70-vecoven-firmware.md)

## Prove it in small steps

1. **First shared slice.** Implement Filter Cutoff, A / B / Both and the pickup display model. Compare expected IPR bytes and display state in a native test, then connect a small browser panel to the same engine through WebAssembly. Use the current Web MIDI tester as a reference when auditioning the rack.
2. **Full browser migration.** Bring across the other 43 controls, stepped selectors, MANUAL and recall/feedback. Replay the same scenarios in native tests and Chrome. Check that startup and target selection send no edits, pickup crosses quietly, Both applies paired deltas, and MANUAL sends a fixed snapshot. Verify against the rack in Dual or Split.
3. **Pico 2 bench slice.** Wire one pot, one cycle button with LEDs, target select, MANUAL, the OLED and bidirectional DIN MIDI. Verify that the same gestures produce the same decoded messages in a MIDI capture. Measure jitter, response while playing, and rack acceptance of paced edits. Use those results to settle the analogue input design and expand to the full panel.

Hardware decisions still open include the analogue expansion and scan timing, exact switch wiring, DIN pacing and the OLED layout. Check Both-mode feel on the complete panel. Confirm the rack's return MIDI behavior on the installed firmware before relying on automatic pickup after recall.
