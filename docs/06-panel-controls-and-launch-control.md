# Panel controls and Launch Control input

**Status** · Draft for discussion. Implementation follows the rack test of the [shared-engine cutoff proof of concept](../webmidi/README.md#shared-engine-cutoff-test).

## 1. Panel control abstraction

Give each input and output a stable ID. A panel definition describes its label, group, type and binding. A Pico board map connects the ID to pins or channels. The browser maps on-screen controls and external MIDI to those same IDs. The Vecoven profile maps musical parameters to SysEx addresses and legal values. This lets a browser knob stand in for a physical fader while both use the same pickup and Tone editing rules. [Shared controller architecture](05-controller-architecture.md#represent-the-real-panel)

| Panel element | Shared representation | Pico and browser responsibilities |
| --- | --- | --- |
| Fader or pot | Absolute position, 0–127. Keep `fader` and `pot` as distinct types for layout. | Pico calibrates and filters ADC readings. The browser uses a widget or an absolute CC value. |
| Multi-position switch | Stable position index with named choices. Bind it to a stepped Tone parameter or an action such as A / B / Both. | Pico debounces and waits for a valid contact pattern. The browser uses a selector. The Vecoven profile translates Tone choices to their MIDI values. |
| Momentary pushbutton | Timestamped press and release edges. The engine emits one **Tap** or **Long press** per gesture. Each can bind a different action. | Pico debounces the contacts. The browser sends pointer or keyboard edges and ignores key auto-repeat. |
| LED | Named indicator with **Off**, **On**, **Slow flash** or **Flash** mode and a defined brightness. | Pico drives the LED at the requested level, using PWM where applicable. The browser renders the same phase and relative brightness. |
| OLED | Read-only display state with active parameter, physical position, A/B values, source and pickup status. | Pico draws to the 128 × 64 Waveshare OLED and the browser renders the pickup preview. |

Start with a small set of typed inputs such as `PositionChanged(control, value)`, `SwitchChanged(control, position)` and `ButtonEdge(control, pressed, time)`. Load initial switch and analogue positions as a separate snapshot. Initialisation, reconnect and target selection should leave the rack sound alone. The engine tracks positions separately from known Tone values and owns pickup, relative Both edits, MANUAL snapshots and output pacing. LED and OLED updates follow the engine state.

### LED modes and brightness

Store an explicit brightness level from **0–100%** alongside the mode. Brightness is the lit-phase level relative to the indicator’s configured maximum. The output adapter maps it to the physical LED driver or browser preview.

| Mode | Behavior |
| --- | --- |
| Off | Dark. Keeps the configured brightness for the next lit mode. |
| On | Steady at the configured brightness. |
| Slow flash | Alternates between the configured brightness and dark. Proposed default is 500 ms lit, 500 ms dark (1 Hz). |
| Flash | Alternates between the configured brightness and dark. Proposed default is 250 ms lit, 250 ms dark (2 Hz). |

Use the shared monotonic clock to determine the flash phase. A change into either flash mode starts with the lit phase. Repeated updates to the same mode and changes to brightness preserve the phase.

### Tap and long press

- **Tap** fires on release if the button was held for less than the long-press threshold.
- **Long press** fires once when a hold reaches the threshold. Its release completes the gesture. Exactly at the threshold counts as a long press, including when the release is processed before a delayed timer update.
- Start with a **600 ms** threshold as a bench default. The engine measures elapsed time from the debounced press. Cancel any pending gesture when the input disconnects or loses the press, and wait for release if the button is already held at initialisation.
- Bind each gesture independently. The existing MANUAL action is a candidate tap binding. Its long-press action is open.

## 2. Launch Control as a browser input

Plug the Launch Control into the computer by USB. In the Web MIDI app, choose its port and a dedicated **Controller CC channel**. Keep the rack’s MIDI feedback input, output interface and **MKS-70 Control Channel** separately selectable. The app accepts mapped CCs from the selected controller port and channel, treats each as movement of a named panel control, then sends Vecoven Tone IPR SysEx to the rack when the engine produces an edit.

```text
Launch Control → USB MIDI CC → browser port/channel/CC mapping
                                     ↓
Browser fader ───────────────→ shared controller engine ← rack APR/IPR feedback
                                     ↓
                               Vecoven SysEx → MIDI interface → MKS-70
```

The first pass assumes 16 knobs sending **absolute 7-bit CC values**. Confirm the model and active template when the unit is available. For the original Launch Control, use a dedicated User template in Novation Components. Keep the browser mapping table independent of the device template so we can match the CCs the unit actually sends. [Novation Launch Control MK1 Components guide](https://support.novationmusic.com/hc/en-gb/articles/4411807282450-Launch-Control-MK1-Components-guide) · [Novation programmer’s reference](https://fael-downloads-prod.focusrite.com/customer/prod/s3fs-public/downloads/launch-control-programmers-reference-guide.pdf)

### Candidate 16-knob map

The browser supports 16 editable bindings on a dedicated input channel. The default map uses MIDI channel **16** and CC numbers **16–31**.

The [Launch Control 3 Custom Mode file](MKS-70-Launch-Control-3.syx) sets up the encoders and pads for this map. [Import instructions](07-launch-control-3-sysex-reference.md#mks-70-custom-mode)

| Row / knob | CC | Tone parameter | Row / knob | CC | Tone parameter |
| --- | ---: | --- | --- | ---: | --- |
| Top 1 | 16 | Filter cutoff | Bottom 1 | 24 | ENV 1 attack |
| Top 2 | 17 | Filter resonance | Bottom 2 | 25 | ENV 1 decay |
| Top 3 | 18 | Filter envelope depth | Bottom 3 | 26 | ENV 1 sustain |
| Top 4 | 19 | Filter LFO depth | Bottom 4 | 27 | ENV 1 release |
| Top 5 | 20 | Filter key follow | Bottom 5 | 28 | ENV 2 attack |
| Top 6 | 21 | LFO rate | Bottom 6 | 29 | ENV 2 decay |
| Top 7 | 22 | DCO 1 level | Bottom 7 | 30 | ENV 2 sustain |
| Top 8 | 23 | DCO 2 level | Bottom 8 | 31 | ENV 2 release |

For an aligned cutoff on Tone A, an incoming CC 16 value of 64 on controller channel 16 is `BF 10 40`. With rack Control Channel 3, the resulting edit is `F0 41 36 02 24 20 01 22 40 F7`. The incoming channel selects which CCs the app accepts. The outgoing message’s unit byte comes from the rack Control Channel. Incoming CCs, unmapped messages and messages from other ports or channels are filtered locally. Rack feedback updates the display without generating an edit. [Vecoven IPR byte map](02-mks-70-vecoven-firmware.md#tone-sysex-ipr-from-pages-5455)

### Pad assignments

Use momentary Note messages on the same dedicated controller channel. The default note numbers for pads 1–8 are **36–43** and can be changed in the browser to match the Launch Control template. The browser triggers the action once on release after a matching press and accepts either Note Off or Note On with velocity zero.

| Pad | Tap action |
| --- | --- |
| 1 | Cycle the edit target **A → B → Both → A**. The browser shows the new target and re-arms pickup. |
| 2 | Cycle shared DCO dynamics **Off → 1 → 2 → 3 → Off** |
| 3 | Cycle shared DCO envelope **ENV 2− → ENV 2+ → ENV 1− → ENV 1+ → ENV 2−** |
| 4 | **MANUAL** sends all 44 panel settings to the selected Tone's edit buffer. A single tap starts the send. Use the browser's STOP control to interrupt it. The existing A/B requirement applies. |
| 5 | Cycle HPF **0 → 1 → 2 → 3 → 0** |
| 6 | Cycle filter envelope **ENV 2− → ENV 2+ → ENV 1− → ENV 1+ → ENV 2−** |
| 7 | Cycle chorus **Off → 1 → 2 → Off** |
| 8 | Cycle LFO waveform **Random → Square → Triangle → Random** |

**Cycling rule for parameter pads.** Start from the selected Tone's known setting, or the panel setting if the Tone value is unknown. In Both, advance from the common setting if both values are known and agree. Otherwise, advance from the displayed panel setting. Apply the chosen option to both Tones and show it in the browser.

### Pickup and input ownership

- The first CC for a knob after connection or remapping displays its physical position. It establishes a baseline without sending an edit. Repeat this when changing templates or reselecting the CC channel. Provide a way to re-arm explicitly if the browser cannot tell that a template changed.
- **A or B.** Reuse the shared pickup rule. The browser shows the mapped knob position and the current Tone value. Crossing the pickup point arms the control quietly. If the Tone value is unknown, wait for rack feedback or use the existing explicit starting-value test action.
- **Both.** Use successive physical values from the same knob to calculate the delta. Require both Tone values and a baseline from that knob. Apply the same delta to both, clamp each independently and send the two frames as a pair.
- **Mouse and encoder input.** Relative encoders and on-screen controls can edit the same parameter. An encoder turn adjusts the value from the latest mouse or encoder edit. Absolute encoders own their mapped widgets while connected. The on-screen target selector reflects target changes from the pads.
- **Disconnect and bursts.** Clear the affected control’s baseline and pending edits from that source on disconnect or remap. Preserve known rack values while the rack connection is unchanged. Use the engine’s output pacing and coalesce rapid intermediate values per parameter, preserving the final value and A/B pairing.

## Checks after the cutoff bench test

- [ ] Replay identical fader moves through the browser fader and an absolute CC binding. Starting from the same state, both produce the same pickup display and SysEx.
- [ ] Connect the Launch Control, confirm its actual port, channel and 16 CC numbers, and try the cutoff binding first. Test an unmapped CC and the same CC on another channel or port. The rack receives no edit from those messages.
- [ ] Recall a Patch or switch A/B with the knob out of position. The display guides pickup and the sound stays put until the next move after alignment. In Dual or Split, confirm that Both moves two distinct cutoff values together.
- [ ] Sweep two mapped knobs quickly and confirm that their final values reach the rack. Reconnect the Launch Control or re-arm after a template change and check that the first CC is silent.
- [ ] Confirm that a stepped switch reports one stable choice. Test releases immediately before and at the long-press threshold, an extended hold, and cancellation before the threshold. Expect one Tap, one Long press, one Long press, and zero activations respectively.
- [ ] Check all four LED modes at a reduced brightness. Verify the lit and dark durations, and confirm that changing brightness partway through a flash keeps its phase. Compare the browser and Pico indicator states for equivalent events.

Confirm the browser assignments against the active template during physical testing. MIDI Learn, Novation LED feedback and direct connection to the Pico are follow-up decisions.
