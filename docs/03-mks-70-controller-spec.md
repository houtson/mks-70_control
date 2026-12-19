# MKS-70 hardware controller specification

Draft v0.7 · 11 December 2026

Build a hardware editor for the Roland MKS-70 that keeps the PG-800's hands-on Tone editing and adds direct selection of Tone A, Tone B or Both, plus an editing display. The first target is Vecoven 3.x on an MKS-70 with standard voice hardware. Bidirectional MIDI SysEx is the proposed connection.

See the [shared browser and Pico 2 architecture proposal](05-controller-architecture.md) for the implementation split, panel model and prototype sequence.

## Core controls

| Requirement | Expected behavior |
| --- | --- |
| **Edit every Tone sound parameter** | Provide physical controls for all 44 stock Tone sound parameters. Use faders or pots for continuous values and buttons, switches or detented controls for stepped values. The [first-pass front panel](#first-pass-front-panel) assigns one physical control per parameter. The [Vecoven 3.x parameter map](02-mks-70-vecoven-firmware.md#map-for-the-44-pg-800-tone-controls) is the coverage checklist. |
| **Select Tone A, Tone B or Both at the controller** | A dedicated control selects the edit target, which is always visible. One control movement in Both mode edits the corresponding parameter on A and B, even when the Tones start with different settings. Switching targets sends no parameter changes and works independently of the rack's front-panel Tone selection. |
| **Apply the panel with MANUAL** | In Tone A or Tone B mode, a dedicated MANUAL button takes one snapshot of all 44 current panel settings and applies those values to the selected Tone's edit buffer. Continuous values come from the physical controls and stepped values come from the current selector positions or button settings. The target is fixed when MANUAL is pressed. MANUAL behavior when Both is selected is open. |
| **Show the edit** | Show the edit target, parameter name and value while editing, using musical values and labels where meaningful, such as octave range, waveform or envelope source. Show separate A and B values in Both mode when they differ. Show Patch and Tone identification when the synth supplies it. |

In normal editing, one control changes its own parameter. In Tone A and Tone B modes, absolute pots and faders use **pickup** after a Patch or Tone recall and whenever the edit target switches. Physical movement shows the pickup guide immediately. Parameter changes begin once the physical control aligns with the current parameter value. Buttons and switches apply their chosen setting when operated. MANUAL deliberately uses the whole physical panel immediately, including controls waiting for pickup.

**Proposed Both behavior** applies the same movement to each Tone's current value for continuous parameters. For example, a cutoff increase of 10 MIDI steps takes A from 30 to 40 and B from 70 to 80. Each value is limited to the parameter's range. The moved amount comes from the control gesture, with no requirement to pick up two different values first. A stepped control sends the chosen setting to both Tones. If a starting value is unknown or stale, show that relative editing needs a refresh. An explicit option to set both Tones to a common absolute value remains a panel design decision.

Power-up, edit target selection and received MIDI state should leave the synth's sound untouched. MANUAL changes the edit buffer and leaves stored memory and Tone names intact. Choosing or recalling Tones, Patches and presets from the controller, naming and saving workflows, and support for the optional Vecoven PWM upgrade are deferred.

### Implications of the MKS-70 voice architecture

The rack's assigner receives MIDI edits and controls two six-voice synthesis boards. In Whole A or Whole B, the chosen Tone can play across both boards. In Dual, the boards play the layered Tones. The controller's A, B and Both selections address **logical Tone edit buffers** and leave Patch Key Mode under the rack's control. If the display can derive Key Mode from received Patch data, it can explain why an edit to the inactive Tone in Whole mode produces no immediate audible change. [Voice architecture reference, §1](04-mks-70-voice-architecture.md#1-overall-system-architecture) · [Roland service notes, system block diagram](https://analogpolyphonic.com/public/files/roland-mks-70-service-notes.pdf#page=5) · [Roland MKS-70 reference card](https://www.manualslib.com/manual/3292904/Roland-Super-Jx-Mks-70.html)

- **Control groups and selectors.** Group the panel around DCOs and cross-modulation, mixer, filter, VCA, envelopes/LFO and chorus. Keep Roland's distinct PULS and SQUAR oscillator choices. Cross-modulation has the stock OFF / SYNC 1 / SYNC 2 / X MOD choices, HPF has four steps, and chorus has OFF / 1 / 2. The stock parameter map defines the controls for these circuits. Variable pulse width and chorus rate/depth are outside that map. [Voice architecture reference, §§4–9](04-mks-70-voice-architecture.md#4-analogue-waveform-generation) · [Vecoven 3.x parameter map](02-mks-70-vecoven-firmware.md#map-for-the-44-pg-800-tone-controls)
- **Values on the display.** Match pickup against the encoded parameter value. Use labels for discrete modes and a parameter scale for continuous settings. For VCF cutoff, the circuit analysis does not establish a mapping from MIDI steps to Hz, so use a value scale until a calibrated mapping exists. A cutoff change of ten MIDI steps in Both mode means the same numerical change for each Tone. The resulting response depends on each Tone's settings and the analogue voice circuitry. [Voice architecture reference, §6](04-mks-70-voice-architecture.md#6-voltage-controlled-filter--ir3r05)

## First-pass front panel

Proposed landscape panel, viewed from the playing position. The upper row follows the sound path from left to right. The lower row keeps the modulation sources and the two envelope shapes together. The OLED and function controls sit in a dedicated right-hand column.

```text
┌───────────────────────────────────────────────────────────────┬───────────────────┐
│ DCO 1  │ DCO 2  │ MIXER   │ FILTER (HPF / VCF) │ VCA / CHORUS │   WAVESHARE OLED  │
│ Range  │ Range  │ DCO 1   │ Cutoff / resonance │ VCA level    │     128 × 64      │
│ Wave   │ Wave   │ DCO 2   │ HPF and modulation │ Mode / dyn   │                   │
│ Tune   │ Tune   │ levels  │                    │ Chorus mode  │   A / B / BOTH    │
│ Mod    │ Fine   │ and mod │                    │              │                   │
│        │ X-Mod  │         │                    │              │      MANUAL       │
│ SHARED DCO DYNAMICS / ENV MODE                                │                   │
├───────────────────────────────────────────────────────────────┤                   │
│ LFO              │ ENV 1                   │ ENV 2            │                   │
│ Wave / rate      │ A   D   S   R           │ A   D   S   R    │                   │
│ Delay            │ Key follow              │ Key follow       │                   │
└───────────────────────────────────────────────────────────────┴───────────────────┘
```

### Tone control assignments

Addresses below are hexadecimal Tone IPR addresses. A selector is a physically indexed control, typically a rotary switch for three or four positions and a toggle for two positions. Print the setting names around each selector. [Vecoven 3.x parameter and value map](02-mks-70-vecoven-firmware.md#map-for-the-44-pg-800-tone-controls)

| Group | Faders | Pots | Switches or indexed selectors | Total |
| --- | --- | --- | --- | ---: |
| **DCO 1** | | Coarse tune (`0D`), LFO depth (`0E`), envelope depth (`0F`) | Range (`0B`), waveform (`0C`), four positions each | 5 |
| **DCO 2** | | Coarse tune (`13`), fine tune (`14`), LFO depth (`15`), envelope depth (`16`) | Range (`10`), waveform (`11`), cross-modulation (`12`), four positions each | 7 |
| **Shared DCO modulation** | | | Dynamics (`1A`), envelope mode (`1B`), four positions each | 2 |
| **Mixer** | DCO 1 level (`1C`), DCO 2 level (`1D`) | Envelope depth (`1E`) | Dynamics (`1F`), envelope mode (`20`), four positions each | 5 |
| **Filter** | Low-pass cutoff (`22`), resonance (`23`) | LFO depth (`24`), envelope depth (`25`), key follow (`26`) | HPF step (`21`), dynamics (`27`), envelope mode (`28`), four positions each | 8 |
| **VCA** | Level (`29`) | | Dynamics (`2A`, four positions), VCA mode (`3A`, Gate / ENV 2 toggle) | 3 |
| **Chorus** | | | Chorus mode (`2B`, OFF / 1 / 2) | 1 |
| **LFO** | | Delay (`2D`), rate (`2E`) | Waveform (`2C`, three positions) | 3 |
| **ENV 1** | Attack (`2F`), decay (`30`), sustain (`31`), release (`32`) | | Key follow (`33`, four positions) | 5 |
| **ENV 2** | Attack (`34`), decay (`35`), sustain (`36`), release (`37`) | | Key follow (`38`, four positions) | 5 |
| **Total** | **13** | **13** | **18** | **44** |

- **Fader placement.** Give the mixer pair and cutoff/resonance pair longer travel for live sweeps. Use a shorter, matched set for the two ADSR banks and a short VCA level fader. Align both ADSR banks in the same A–D–S–R order so their contours are easy to compare.
- **Oscillator placement.** Repeat the DCO 1 and DCO 2 control pattern where their functions match. Put DCO 2 fine tune beside coarse tune. Put the shared envelope-mode and dynamics selectors below both oscillators to show that they belong to both.
- **OLED and edit target.** Mount the Waveshare OLED at the upper right, above a labelled three-position **A / B / BOTH** selector. Repeat the selected target on the display. Leave clear reach to cutoff and resonance while the display is in view.
- **MANUAL.** Use a momentary pushbutton below the edit target selector, with enough separation to avoid hitting it when changing targets. For Tone A or B it applies the current panel settings, including the physical rotary-switch positions. Its behavior in Both mode remains open.

The **470 × 260 mm paper mockup** is available as a [single A2 sheet](mks-70-front-panel-1to1-a2.pdf) or [four overlapping A4 sheets](mks-70-front-panel-1to1-a4-tiles.pdf). Print at 100% / Actual size and check the 100 mm ruler. The mockup uses 45 mm travel for mixer and filter faders, 30 mm for ADSR and VCA faders, 24–26 mm centres within fader banks, and 22–27 mm centres for paired pots and indexed selectors. Pot caps are drawn at Ø14 mm and indexed selector caps at Ø16 mm. These are trial dimensions for hand clearance. Verify component body clearances, OLED mounting and window offsets before fixing the enclosure size. Check that a hand sweeping cutoff leaves the display visible and that each four-position selector can be read and set with adjacent controls fitted.

### Candidate parts and fit

| Use | Qty | Prototype part | Size and sourcing |
| --- | ---: | --- | --- |
| Mixer and filter faders | 4 | **Bourns PTA4543-2010CPB103**, 10 kΩ linear | 45 mm travel, 60 × 9 × 6.5 mm body. [DigiKey UK](https://www.digikey.co.uk/en/products/detail/bourns-inc/PTA4543-2010CPB103/3781199) |
| ADSR and VCA faders | 9 | **Bourns PTA3043-2010CPB103**, 10 kΩ linear | 30 mm travel, 45 × 9 × 6.5 mm body. Same CP metal lever style as the long fader. [Mouser UK](https://www.mouser.co.uk/en/ProductDetail/Bourns/PTA3043-2010CPB103?qs=Zq5ylnUbLm7OZz%252BTUi1A9A%3D%3D) |
| Tune and modulation pots | 13 | **Alpha 9 mm vertical D-shaft B10K**, standard non-detent, 10 kΩ linear | 6 mm D-shaft, 15 mm shaft length. Use the Ø14 mm Thonk Synth Pointer Mini cap as a sample. [Thonk pots](https://www.thonk.co.uk/shop/alpha-9mm-pots-dshaft/) · [Alpha drawing](https://www.thonk.co.uk/wp-content/uploads/2017/05/Alpha-D-shaft.pdf) · [Thonk caps](https://www.thonk.co.uk/shop/synth-pointer-knobs/) |
| Four-position Tone selectors | 15 | **Alpha SR1712F-0204-20F0A-N9-N-027** | Compact PCB-pin rotary switch with 6 mm D-shaft and M9 bushing. Use one pole. Sample the Ø16 mm Thonk Synth Pointer Small cap and check pointer orientation. [Alpha outline](https://www.mouser.com/datasheet/2/13/R1712F-1522327.pdf#page=2) · [Mouser UK](https://www.mouser.co.uk/en/ProductDetail/Alpha-Taiwan/SR1712F-0204-20F0A-N9-N-027?qs=8%252Br4Hz5Xir8jgfyVwPHVzQ%3D%3D) |
| LFO waveform, Chorus and A/B/BOTH | 3 | **Alpha SR1712F-0203-20F0A-N9-N-027** | Three-position version of the same family. [Mouser UK](https://www.mouser.co.uk/en/ProductDetail/Alpha-Taiwan/SR1712F-0203-20F0A-N9-N-027?qs=8%252Br4Hz5Xir%252B0dlzfd1ezOQ%3D%3D) |
| VCA mode | 1 | **NKK MN12SS1W01**, SPDT maintained ON–ON | Ø6.5 mm panel opening, solder lugs. [DigiKey UK](https://www.digikey.co.uk/en/products/detail/nkk-switches/MN12SS1W01/20839411) |
| MANUAL | 1 | **E-Switch PV6F240SS**, normally open momentary | Ø16 mm opening, Ø18 mm bezel, solder lugs. [DigiKey UK](https://www.digikey.co.uk/en/products/detail/e-switch/PV6F240SS/4028824) · [E-Switch drawing](https://zu.ariat-tech.com/datasheet/d1/PV6F240SS.pdf) |

A 2D check of all 46 control positions plus the OLED used 10 × 60 or 10 × 45 mm fader envelopes, 12 × 16 mm for each pot, 18 × 22 mm for each Alpha rotary, 14 × 14 mm for the toggle and 22 × 22 mm for the MANUAL button and nut. These are allowance boxes for the first fit check, oriented with their long sides vertically on the panel. The boxes clear at the current coordinates. The closest is **3.5 mm** below the DCO 2 mixer fader to the mixer Dynamics selector. The DCO 1 Range and Wave selectors are **22 mm** centre-to-centre, leaving **4 mm** between the assumed rotary boxes and **6 mm** between the Ø16 mm caps. A pair of Ø27.5 mm Lorlin CK bodies would overlap there by **5.5 mm**. [Bourns body and pin drawings](https://bourns.com/docs/product-datasheets/PTA.pdf#page=2) · [Alpha switch drawing](https://www.mouser.com/datasheet/2/13/R1712F-1522327.pdf#page=2) · [Lorlin CK1059 dimensions](https://cpc.farnell.com/lorlin/ck1059/switch-1-pole-12-pos/dp/SW02751)

Use the Bourns M2 mounting points or a supported PCB. The **56 mm and 41 mm** fixing pitches differ from the **45 mm and 30 mm** travel shown on the paper layout. Before cutting metal, fit one of each control with its cap through a test panel of the intended thickness. Check cap engagement on the CP lever, shaft shoulders, the underside depth, terminals, solder joints, PCB mounting and wire exit at the two tight spots. The earlier 2D check used the Newhaven board outline. Check the Waveshare module's window offset, mounting points and cable exit on the physical sample. [Bourns lever and mounting drawings](https://bourns.com/docs/product-datasheets/PTA.pdf) · [Waveshare module drawings](https://www.waveshare.com/wiki/2.42inch_OLED_Module)

## Proposed transport and MANUAL behavior

Use standard MIDI OUT from the controller to MKS-70 MIDI IN for edits, and MKS-70 MIDI OUT to controller MIDI IN for feedback. The controller uses the MKS-70's configured MIDI Control Channel, with the SysEx group selecting Tone A or B. Start development with Compatibility set to OFF so the rack can address each Tone explicitly. The dedicated PG-800 socket remains an alternative if testing reveals a requirement that MIDI cannot meet. [Vecoven 3.x SysEx and MIDI settings](02-mks-70-vecoven-firmware.md#midi-settings-for-a-first-controller-test)

Start with one Individual Parameter (IPR) message per single-Tone edit. For Both, send two consecutive IPR messages for each control update, one to each Tone group with its calculated value. This is one control gesture with two serial writes. Verify that both sound boards respond during the same audible sweep. For MANUAL, prototype a paced batch of 44 IPR messages addressed to the selected Tone. With 10-byte frames, the batch takes about 141 ms on a standard DIN MIDI link before pacing or interleaved traffic. Changes can become audible during the batch. Capture whether the synth accepts the full batch reliably during playing, and show when the controller has finished sending. If the batch is interrupted, show that the edit may be partial. A whole-Tone APR write is another option to bench-test if it preserves the Tone name and slot and has clean edit-buffer behavior. [Vecoven 3.x message formats](02-mks-70-vecoven-firmware.md#tone-sysex-ipr-from-pages-5455)

## Display and synchronisation

### First display

The controller uses the **Waveshare 2.42-inch yellow monochrome OLED** (The Pi Hut SKU **WAV-25743**). It has an **SSD1309**, **128 × 64 pixels**, a **55.01 × 27.49 mm** active area and a **61.50 × 39.50 mm** module outline. Prototype with 3.3 V and the module's default 4-wire SPI interface. [Selected Pi Hut variant](https://thepihut.com/products/2-42-oled-display-module-128-x-64?variant=43344851173571) · [Waveshare pinout and dimensions](https://www.waveshare.com/wiki/2.42inch_OLED_Module)

Build the 128 × 64 editing view around the edit target, the active parameter, the pickup guide and the values on the affected Tones. Fit Patch and Tone names or numbers where space allows. Keep rack modes and menu screens for a later decision about how closely the controller should follow the original display.

### Pickup guide for pots and faders

![Tone B filter cutoff in pickup. The pot is at 36 and the Tone is at 94, with an arrow pointing higher.](pickup-display-mockup.png)

- **While aligning.** The display shows the parameter on one scale. The diamond marks the Tone's current value and the dot moves with the pot or fader. Shape and labels distinguish the markers on the monochrome OLED. In the mockup, Tone B cutoff stays at 94 while the pot moves up from 36. If the pot starts above the target, the display says **MOVE LOWER** and points left.
- **At alignment.** The markers converge and the display changes from **PICKUP** to **LIVE**. Accept a crossing between samples so the player can catch the target in one motion. The crossing itself leaves the parameter at its current value. Further deliberate movement changes the sound, and the markers track together. Set the alignment tolerance and noise filtering during bench tests.
- **After recall or target change.** Reset pickup for every absolute control against the newly active Tone values. Each control aligns independently. When a value is unknown or stale, show that the control is waiting for a fresh value before allowing a pickup edit.

Track the physical position, the last transmitted value and the last received value separately. A transmitted edit can be shown immediately as a local value, and rack feedback can confirm or revise it. Mark values unknown at startup and potentially stale after a detected recall or link interruption. In one-way MIDI use, an explicit MANUAL operation can establish locally known values for the selected Tone. Show those as local.

### Proposed source for rack values

1. **Initial snapshot.** Enable outbound APR (All Parameters). Test whether recalling a Patch from the rack supplies the Patch and both current Tone payloads described in the contributed manual. Also test changing a Tone on the rack. This can establish initial state while recall itself stays on the MKS-70.
2. **Live updates.** Enable outbound IPR. Apply incoming changes to the matching Patch or Tone cache, using the message's level and group. Check whether edits made on the rack, on a connected PG-800 or over MIDI produce feedback. Receiving a value updates the display without retransmitting the edit.
3. **Refresh.** Start with a deliberate rack recall as a way to get a fresh snapshot if verified. Investigate an on-demand request for the actual edit buffers separately. A bulk bank dump can supply stored settings and names, while unsaved edits require live data or an edit-buffer readout.

Vecoven documents musical parameter messages and the internal display upgrade has its own data path. The sources reviewed here establish a path to recreating the main editing information. A full mirror of the original display, including its cursor, menus and transient messages, would need additional evidence. If those details become important, investigate the MKS-70's internal display data connection and Vecoven's GU280 enhanced stream as a separate hardware option. [Vecoven Super JX overview](https://www.vecoven.com/superjx/superjx.html) · [APR and IPR research](02-mks-70-vecoven-firmware.md#patch-editing-feedback-and-storage) · [Super Synth Projects display data examples](https://supersynthprojects.com/super-jx-display-replacement/example-display-layouts/) · [MKS-70 display connection reference](https://supersynthprojects.com/super-jx-display-replacement/super-jx-display-failure-modes/)

## First prototype acceptance checks

- **Control coverage.** Exercise all 44 entries through physical inputs. Capture the intended address, endpoints for continuous controls, and each available state for stepped controls. Compare with the synth display or audible response as applicable.
- **A/B isolation.** Use a Patch with audibly different Tones and monitor the A and B parallel outputs separately during Split and Dual tests. With the rack's selected Tone fixed, compare the reported edit-buffer change with the output that actually changes. Vecoven reported that a correctly addressed edit could reach the wrong sound board in these modes. In each Whole mode, check that the active Tone edit is audible across both boards and that editing the inactive Tone leaves the active sound intact. [Voice architecture reference, §§1 and 10](04-mks-70-voice-architecture.md#10-output-architecture) · [Roland jack-board schematic](https://analogpolyphonic.com/public/files/roland-mks-70-service-notes.pdf#page=16) · [Vecoven release notes, 3.02](https://www.vecoven.com/superjx/superjx/release.html)
- **Both-Tone edit.** With different A and B cutoffs, select Both and confirm that the selection itself sends no edits. Sweep cutoff and verify paired A/B updates, audible changes on both Tones in Dual and Split, and independent displayed values. For the proposed relative behavior, check that the cutoff difference is preserved away from the parameter limits and that stepped controls apply the chosen setting to both.
- **MANUAL.** Set a recognisable panel configuration, recall a different sound on the rack, then press MANUAL. Verify all 44 values for the chosen Tone. Confirm the other Tone and stored program stay intact. Change the controller's A/B selection during a send and verify all remaining messages keep the original target.
- **Display and resync.** Start with unknown rack values, recall a Patch, edit locally, then change a parameter on the rack. Verify that available name and value data populate the correct Tone and that no MIDI feedback loop occurs. With the return MIDI cable absent, initialise a test Tone with MANUAL and verify that subsequent edits are shown as local.
- **Pickup and display.** Start with a pot at 36 and Tone B cutoff at 94. Move the pot toward 94 and verify that only the physical marker moves and zero cutoff messages are sent before alignment. Cross the target between two samples and verify LIVE appears without a cutoff jump. Continue moving and verify live edits. Repeat from above the target, after recall and after switching between A and B.
- **Response during playing.** Measure audible response and dropped or delayed edits during single-control sweeps, simultaneous movement and a MANUAL batch. Use these results to set pacing before committing to the panel electronics.

## Decisions to revisit

- Check fader travel, selector spacing and overall enclosure size against the full-size front-panel mockup.
- Which display details matter while playing? Test the pickup guide and Both mode at the OLED's actual size, then decide how much screen space to give to Patch identity and Tone names.
- For Both, audition the proposed relative movement and decide whether to add a common-value option and how to show two starting values during the gesture.
- What should MANUAL do with Both selected? Applying the same full panel to both edit buffers would replace their differing settings. Confirm the desired interaction before defining this operation.
- Can the installed Vecoven version emit a reliable snapshot on rack recall and identify edits made in both directions? This determines whether MIDI alone can support the desired display.
- Requirements for controller-side Tone, Patch and preset selection will be added in a later revision.

### Hybrid display proposal following physical r4 validation (19 December 2026)

Treat the native MIDI display snapshot and the generated local editor UI as separate sources. Native snapshots provide the rack's actual Patch/Tone identity, menu text, selection dots and modified-state attributes, while locally generated edit information provides an immediate response to controller controls. The editor should display the last **sent** value, selected Tone(s), parameter label, and pickup state independently of the rack's current display mode. Distinguish a value confirmed by inbound parameter data from an optimistic local value; a native screen that shows only a flashing Tone number does not confirm a specific parameter value. Keep the native snapshot intact, including any later refresh after heavy MIDI activity. On a space-limited standalone OLED, a temporary local parameter view may take precedence during edits, then return to the latest rack context; placement and timeout are yet to be selected. See [physical benchmark observations](08-mks-70-display-output-research.md#19-december-2026--initial-physical-benchmark-and-hybrid-display-proposal).
