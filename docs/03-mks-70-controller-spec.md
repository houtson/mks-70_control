# MKS-70 hardware controller specification

**Revision 1.0 · Front panel Candidate 1 · 316 × 180 mm**

The programmer puts all 44 standard Tone parameters under the player’s hands. One push encoder handles fine adjustments, menu editing and storage. The first target is the MKS-70 with standard voice hardware, Vecoven 3.x and bidirectional MIDI SysEx. This document specifies the full panel. The [Pico prototype](../firmware/pico2/README.md) and browser implement subsets of the design.

The [Candidate 1 review](../output/candidate-1-review/MKS-70-Candidate-1-Review.pdf) informs this revision. Keep the mechanical layout and control count fixed. The named home view already exists. The revised load sequence is the design target. Five-second fine adjustment and reversible linked sweeps are trials pending hardware comparison. See [review work](#review-work) for implementation and validation.

## Front panel

Candidate 1 retains the C2 CONTROL layout with two large keys for EDIT TARGET and SHIFT. See the [three-page product specification](../output/candidate-1/MKS-70-Candidate-1-Specification.pdf) and the [complete artwork folder](../output/candidate-1/).

![Candidate 1 with the named Patch view, the LFO above the OLED and paired ivory and amber keys below DATA](../output/candidate-1/MKS-70-Candidate-1-Front.png)

[Full-size A3](../output/candidate-1/MKS-70-Candidate-1-Print-A3.pdf) · [Two overlapping A4 sheets](../output/candidate-1/MKS-70-Candidate-1-Print-A4.pdf) · [1:1 vector PDF](../output/candidate-1/MKS-70-Candidate-1-Panel.pdf) · [Editable SVG](../output/candidate-1/MKS-70-Candidate-1-Editable.svg) · [Outlined SVG](../output/candidate-1/MKS-70-Candidate-1-Outlined.svg) · [Component centres in mm](../output/candidate-1/MKS-70-Candidate-1-Centres.csv)

Print at 100% and measure the 50 mm scale. The coordinate table uses the top-left corner of the face as its origin, with X increasing rightwards and Y downwards. The front and rear sizes are layout allowances. Confirm actual footprints, panel openings, fasteners, PCB spacing and the enclosure before machining. The [earlier 470 × 260 mm design and parts list](03-first-pass-panel-archive.md) are retained for reference.

- **Upper panel** — DCO 1, DCO 2, DCO MOD, MIXER and VCF. LFO Wave, Rate and Delay align with the top row at Y = 35 mm above the OLED.
- **Lower panel** — ENVELOPES → VCA / CHORUS → PATCH. The two ADSR rows use pots on 21 mm centres. Both rows include Key Follow. VCA / CHORUS has Level, Mode, Dynamics and Chorus. PATCH sits beside the right-hand controls.
- **Right-hand 76 mm** — WAVE, RATE and DELAY sit below their LFO controls. The blue **CONTROL** heading sits at Y = 52.8 above the OLED. The display centre is (278, 73). LOAD PATCH, LOAD TONE and MANUAL share the row at Y = 102. The 39.5 mm display module and 10.1 mm button bodies have 4.2 mm nominal clearance behind the panel. Check connectors and mounting hardware against the actual parts. BACK and the DATA push encoder are centred at (263, 126) and (292, 126). Ivory EDIT TARGET and amber SHIFT sit at (259, 165) and (297, 165), with A and B indicators at (279.6, 161) and (279.6, 169).

| Group | Pots | Round selectors | Rectangular buttons | MX keys | LEDs |
|---|---:|---:|---:|---:|---:|
| Tone | 26 | 18 | 0 | 0 | 68 |
| Patch | 3 | 2 | 0 | 0 | 10 |
| Controller | 0 | 0 | 4 | 2 | 2 |
| **Total** | **29** | **20** | **4** | **2** | **80** |

The four smaller buttons use Multimec 5G switches with 12.5 × 6.5 mm 1PS caps. The two PCB-mounted CHERRY MX switches use 1.25U DSA-style caps, shown at 23.2 × 18.4 mm. The 24.2 × 19.5 mm rectangles in the coordinate table are trial openings. Check full travel and skirt clearance against physical samples with the proposed 10 mm PCB-to-panel gap.

The single DATA encoder and its integral push switch are additional to the table. The drawing assumes Ø14 mm pot knobs, an Ø22 mm encoder knob, Ø6.5 mm selector caps and Ø3 mm indicators. Each round selector has its own vertical LED stack to the right on a 5 mm pitch. Give OFF its own lamp where applicable. All lamps dark means the choice is unknown.

### Tone control assignments

These are hexadecimal Tone IPR addresses for the [44 standard sound parameters](02-mks-70-vecoven-firmware.md#map-for-the-44-pg-800-tone-controls). Every continuous input is a rotary pot on Candidate 1, including the mixer, filter, VCA and both envelopes. The shared [parameter definitions](../src/panel_controls.def) still contain fader identifiers for earlier interfaces.

| Section | Pots | Cycle buttons | Count |
|---|---|---|---:|
| DCO 1 | Coarse (0D), LFO depth (0E), envelope depth (0F) | Range (0B), wave (0C) | 5 |
| DCO 2 | Coarse (13), fine (14), LFO depth (15), envelope depth (16) | Range (10), wave (11) | 6 |
| DCO MOD | — | X-Mod (12), dynamics (1A), envelope mode (1B) | 3 |
| MIXER | DCO 1 (1C), DCO 2 (1D), envelope depth (1E) | Dynamics (1F), envelope mode (20) | 5 |
| VCF | Cutoff (22), resonance (23), LFO depth (24), envelope depth (25), key follow (26) | HPF (21), dynamics (27), envelope mode (28) | 8 |
| LFO | Rate (2E), delay (2D) | Wave (2C) | 3 |
| ENV 1 | Attack (2F), decay (30), sustain (31), release (32) | Key follow (33) | 5 |
| ENV 2 | Attack (34), decay (35), sustain (36), release (37) | Key follow (38) | 5 |
| VCA / CHORUS | Level (29) | Mode (3A), dynamics (2A), chorus (2B) | 4 |
| **Total** | **26** | **18** | **44** |

### Patch controls

A/B Balance and Dual Detune occupy the upper row. Porta Time and one Portamento selector occupy the lower row. **Portamento** cycles OFF → A → B → A+B. **Key Mode** is centred vertically between the rows at Y = 148 mm and cycles Dual → Split → Whole A → Whole B → X-Fade → T-Voice. Both selectors wrap. All five Patch controls operate independently of EDIT TARGET. Volume and Chase live in PATCH EDIT.

## Core controls

| Button | Action |
|---|---|
| LOAD PATCH | Browse silently. Warn in the browser that recall replaces Patch edits and both working Tones. One press of DATA recalls the highlighted Patch and returns home. Any Patch recall from the rack or controller resets EDIT TARGET to A, even on the same Patch. |
| LOAD TONE | Choose A or B. Show destination, slot, name, edit loss and the continuing EDIT TARGET. Start on CANCEL. Confirm LOAD deliberately. After confirmation from the rack and fresh Tone data, return to the live home screen with the target unchanged. |
| MANUAL | Review the 26 physical Tone pots and 18 displayed Tone choices as one snapshot for A or B. Include pots awaiting pickup. Block Both or incomplete data. Freeze the snapshot and target for the send. Exclude Patch controls, names and stored memory. |
| BACK | Leave one level or discard an unconfirmed choice. Live edits remain audible. |
| EDIT TARGET | Cycle A → B → Both. Light the corresponding A/B lamps, both steady for Both. Changing the target is silent and re-arms pickup. |
| SHIFT | Hold while pressing any of the 20 round selectors to step backwards. Wrap at both ends. Sample SHIFT at button-down and take exactly one step regardless of release order. SHIFT alone sends nothing. |

### After a Tone load

![Review B, return home editing A, then deliberately select B](../output/candidate-1-review/revision.png)

The destination changes the sound assigned to a part. EDIT TARGET determines where the next Tone edit goes. With A selected, loading B should show **B LOADED** briefly alongside the persistent **TONE A** badge and updated A/B names. EDIT TARGET works immediately on return home. One press now selects B. Skip that press to keep editing A. From Both, explicitly choose one destination and retain Both after the load. Opening LOAD TONE again returns to browsing.

Wait for the matching slot report and complete fresh destination data for this request, in either order. A sent request or display echo alone cannot establish success. Show pending feedback, invalidate stale values and block edits that depend on missing data. A late or unrelated reply must not acknowledge another load. Preserve the existing review cancellation protections.

### DATA encoder and menu

Push DATA from the main display to open the menu on PATCH EDIT. Turn to highlight, press to enter, turn to adjust a musical value live and press to return. Keep browsing silent. Confirm assignments and settings separately. When a continuous panel parameter is visible, turn DATA to fine-adjust its known value one step per detent. Re-arm that pot afterwards. Clear focus on BACK, expiry, recall, menu entry or target change. A turn on the main Patch screen leaves the sound alone.

**Timing trial.** Compare the present 1.8 seconds with five seconds of inactivity following a deliberate continuous edit or DATA adjustment. Show a DATA cue only while fine adjustment can act on the visible value. Background feedback must not prolong focus. BACK ends fine adjustment without undoing edits. Test a long release and two bars at 100 bpm. Keep the existing confirmation timeouts. Defer a latch and extra Setup choice.

| Order | Entry | Purpose |
|---:|---|---|
| 1 | PATCH EDIT | Additional Patch parameters, including Volume and Chase |
| 2 | TONE EDIT | Select a Tone parameter by group for precise adjustment without moving a pot |
| 3 | **WRITE TONE** | Store a single working Tone in internal memory |
| 4 | SETUP | Controller settings |
| 5 | TOOLS | Diagnostics and name cache |

**WRITE TONE is menu-only.** It stays visible on the first four-row screen, two detents from PATCH EDIT. Select one source (A or B) and an internal destination (001–050). Show both names and slots, the reload consequence and a warning that other Patches can use this Tone. Default to CANCEL. Require a deliberate turn to OVERWRITE and a press. BACK or a ten-second review timeout cancels before sending. Reload the written slot into the chosen part and verify it by readback. Follow the [existing failure and recovery procedure](19-controller-write.md). Patch, linked Voice and cartridge writes remain future work.

### Recovering the complete sound

A verified Tone write covers one internal slot. Identify the verified part and slot. If verification changes a live assignment, show the new link and **SAVE PATCH ON RACK**. A same-slot write can also affect other Patches that use that Tone. Preserve the shared-slot warning. A Tone write does not save either the Patch settings or the other working Tone. Avoid asserting that a rack-side save happened based on silence or display text.

For the initial product, demonstrate writing each edited Tone separately and saving the Patch on the rack. Document the actual rack steps and prerequisites once checked. Test a changed assignment on backed-up test material, switch away, then recall and compare both Tones, both assignments, A/B balance, detune, key mode, Volume and Chase. Repeat while playing from a sequencer. State any unverified steps. Defer combined **SAVE PATCH AS** until all affected records can be reviewed, verified and recovered after interruption.

### Pickup and joint editing

On A or B, acquire an absolute pot silently as it reaches or crosses the known current value. Wait for fresh data if the value is unknown. Power-up, inbound feedback and target changes must leave the sound alone.

**Both, continuous controls.** With both working values known, move relatively from the first deliberate turn. There is no single pickup point. Show both values and separate curves where available. If one is unknown, retain known data, mark missing values and wait. Do not send on target selection.

**Reversible sweep trial.** For each parameter retain its starting pair and the knob position when Both becomes active with valid data. Add the total displacement from that position to each starting value and limit each output to 0–127. Show when one Tone is at a limit and how far to unwind before it moves again. Re-establish the reference after a new recall, target change, intentional DATA edit, displaced SHIFT release or confirmed external change. Never rebase just because the edit overlay expired or our own matching MIDI feedback arrived. Test both limits, pauses, repeated reversals and loss of fresh data.

| Raw knob | Current incremental A/B | Trial A/B |
|---:|---:|---:|
| 50 | 40 / 110 | 40 / 110 |
| 60 | 50 / 120 | 50 / 120 |
| 80 | 70 / 127 | 70 / 127 |
| 50 | 40 / 97 | 40 / 110 |

The [host check](../output/candidate-1-review/sweep-check.cpp) reproduces the current column. The trial column is calculated. B waits through 13 steps on the way back. Compare the pause against the loss of separation by ear. These are MIDI steps, distinct from displayed 00–99 values. At a physical end stop with no usable travel, trial **USE TONE EDIT** as a cue and test reaching the value with DATA.

**Both, selectors.** When choices differ, show A steady and B flashing before the press. A selector steps from A in the chosen direction and applies that choice to both. The two target lamps remain steady. Preserve immediate forward steps and SHIFT reverse. Do not add a long-press action.

**SHIFT safeguards to validate** — Continue scanning while held, freeze ordinary pot output and leave secondary pot functions unused on the standard profile. On release, re-arm displaced pots or rebase relative movement on Both. Preserve untouched pickup states. Inhibit MANUAL while SHIFT is held and flag displaced controls before accepting a physical snapshot. Start on CANCEL. See the [implementation card](https://trello.com/c/bGoQwjDl) and [single-encoder workflow](22-single-encoder-workflow.md) for bench checks and optional future PWM mappings.

### Implications of the MKS-70 voice architecture

The rack's assigner receives MIDI edits and controls two six-voice synthesis boards. In Whole A or Whole B, the chosen Tone can play across both boards. In Dual, the boards play the layered Tones. The controller's A, B and Both selections address **logical Tone edit buffers** and are independent of the Patch Key Mode selector. If the display can derive Key Mode from received Patch data, it can explain why an edit to the inactive Tone in Whole mode produces no immediate audible change. [Voice architecture reference, §1](04-mks-70-voice-architecture.md#1-overall-system-architecture) · [Roland service notes, system block diagram](https://analogpolyphonic.com/public/files/roland-mks-70-service-notes.pdf#page=5) · [Roland MKS-70 reference card](https://www.manualslib.com/manual/3292904/Roland-Super-Jx-Mks-70.html)

- **Control groups and selectors.** Group the panel around DCOs and cross-modulation, mixer, filter, VCA, envelopes/LFO and chorus. Keep Roland's distinct PULS and SQUAR oscillator choices. Cross-modulation has the stock OFF / SYNC 1 / SYNC 2 / X MOD choices, HPF has four steps, and chorus has OFF / 1 / 2. The stock parameter map defines the controls for these circuits. Variable pulse width and chorus rate/depth are outside that map. [Voice architecture reference, §§4–9](04-mks-70-voice-architecture.md#4-analogue-waveform-generation) · [Vecoven 3.x parameter map](02-mks-70-vecoven-firmware.md#map-for-the-44-pg-800-tone-controls)
- **Values on the display.** Match pickup against the encoded parameter value. Use labels for discrete modes and a parameter scale for continuous settings. For VCF cutoff, the circuit analysis does not establish a mapping from MIDI steps to Hz, so use a value scale until a calibrated mapping exists. A cutoff change of ten MIDI steps in Both mode means the same numerical change for each Tone. The resulting response depends on each Tone's settings and the analogue voice circuitry. [Voice architecture reference, §6](04-mks-70-voice-architecture.md#6-voltage-controlled-filter--ir3r05)

## Proposed transport and MANUAL behavior

Use standard MIDI OUT from the controller to MKS-70 MIDI IN for edits, and MKS-70 MIDI OUT to controller MIDI IN for feedback. The controller uses the MKS-70's configured MIDI Control Channel, with the SysEx group selecting Tone A or B. Start development with Compatibility set to OFF so the rack can address each Tone explicitly. The dedicated PG-800 socket remains an alternative if testing reveals a requirement that MIDI cannot meet. [Vecoven 3.x SysEx and MIDI settings](02-mks-70-vecoven-firmware.md#midi-settings-for-a-first-controller-test)

Start with one Individual Parameter (IPR) message per single-Tone edit. For Both, send two consecutive IPR messages for each control update, one to each Tone group with its calculated value. This is one control gesture with two serial writes. Verify that both sound boards respond during the same audible sweep. For MANUAL, prototype a paced batch of 44 IPR messages addressed to the selected Tone. With 10-byte frames, the batch takes about 141 ms on a standard DIN MIDI link before pacing or interleaved traffic. Changes can become audible during the batch. Capture whether the synth accepts the full batch reliably during playing, and show when the controller has finished sending. If the batch is interrupted, show that the edit may be partial. A whole-Tone APR write is another option to bench-test if it preserves the Tone name and slot and has clean edit-buffer behavior. [Vecoven 3.x message formats](02-mks-70-vecoven-firmware.md#tone-sysex-ipr-from-pages-5455)

## Display and synchronisation

### Named Patch home screen

Use **Name first** in the product renders and as the default. Keep the edit target visible above the Patch name and slot, then show A above B, with each Tone’s name and slot whenever known. Respect the full 18-character Patch and ten-character Tone names. Never invent a missing name. Slot first and optional Display Echo stay available. The rack’s B-first order in echo mode is independent of the controller’s edit target. Follow the [display guide](16-controller-design-style.md#main-display) for edited indicators.

### First display

The controller uses the **Waveshare 2.42-inch yellow monochrome OLED** (The Pi Hut SKU **WAV-25743**). It has an **SSD1309**, **128 × 64 pixels**, a **55.01 × 27.49 mm** active area and a **61.50 × 39.50 mm** module outline. Prototype with 3.3 V and the module's default 4-wire SPI interface. [Selected Pi Hut variant](https://thepihut.com/products/2-42-oled-display-module-128-x-64?variant=43344851173571) · [Waveshare pinout and dimensions](https://www.waveshare.com/wiki/2.42inch_OLED_Module)

Build the 128 × 64 editing view around the edit target, the active parameter, the pickup guide and the values on the affected Tones. Fit Patch and Tone names or numbers where space allows. Follow the [display guide](16-controller-design-style.md) for main pages, encoder menus and the pickup view.

### Pickup guide for pots

- **While aligning.** For one Tone, a hollow square marks the known value. An open triangle shows the knob on a scale, or a dotted curve previews its position on an envelope or filter graph. Keep the solid contour on the known sound.
- **At alignment.** Fill the square and remove the preview. Crossing between samples is silent. Further deliberate movement edits the sound. Check tolerance and noise filtering on hardware.
- **After recall or target change.** Reset pickup for every absolute control against the newly active Tone values. Each control aligns independently. When a value is unknown or stale, show that the control is waiting for a fresh value before allowing a pickup edit.

Track the physical position, the last transmitted value and the last received value separately. A transmitted edit can be shown immediately as a local value, and rack feedback can confirm or revise it. Mark values unknown at startup and potentially stale after a detected recall or link interruption. In one-way MIDI use, an explicit MANUAL operation can establish locally known values for the selected Tone. Show those as local.

### Proposed source for rack values

1. **Initial snapshot.** Enable outbound APR (All Parameters). Test whether recalling a Patch from the rack supplies the Patch and both current Tone payloads described in the contributed manual. Also test changing a Tone on the rack. This can establish initial state while recall itself stays on the MKS-70.
2. **Live updates.** Enable outbound IPR. Apply incoming changes to the matching Patch or Tone cache, using the message's level and group. Check whether edits made on the rack, on a connected PG-800 or over MIDI produce feedback. Receiving a value updates the display without retransmitting the edit.
3. **Refresh.** Start with a deliberate rack recall as a way to get a fresh snapshot if verified. Investigate an on-demand request for the actual edit buffers separately. A bulk bank dump can supply stored settings and names, while unsaved edits require live data or an edit-buffer readout.

Vecoven documents musical parameter messages and the internal display upgrade has its own data path. The sources reviewed here establish a path to recreating the main editing information. A full mirror of the original display, including its cursor, menus and transient messages, would need additional evidence. If those details become important, investigate the MKS-70's internal display data connection and Vecoven's GU280 enhanced stream as a separate hardware option. [Vecoven Super JX overview](https://www.vecoven.com/superjx/superjx.html) · [APR and IPR research](02-mks-70-vecoven-firmware.md#patch-editing-feedback-and-storage) · [Super Synth Projects display data examples](https://supersynthprojects.com/super-jx-display-replacement/example-display-layouts/) · [MKS-70 display connection reference](https://supersynthprojects.com/super-jx-display-replacement/super-jx-display-failure-modes/)

## Review work

| Priority | Deliverable | Trello |
|---|---|---|
| Release demonstration | Store the complete sound and reproduce it after another Patch | [Rack round trip](https://trello.com/c/I6xO5q0c) |
| Release demonstration | Validate keyboard and sequencer coexistence, publish wiring and filtering | [Existing MIDI routing work](https://trello.com/c/rU7nSs85) |
| Interaction | Confirm the load destination and retain the edit target | [Tone load](https://trello.com/c/5wcXQwJK) |
| Trial | Listen before fine adjustment | [Five-second window](https://trello.com/c/OiASkLEN) |
| Trial | Compare returns from a linked sweep at both limits | [Both sweeps](https://trello.com/c/pMuXnmXK) |
| Physical prototype | Test real caps and markings on the 316 × 180 mm layout | [Fit and legibility](https://trello.com/c/ZXitucdt) |
| Later | Assess combined Patch writing and recovery | [Existing WRITE investigation](https://trello.com/c/hasmQIK5) |

## Prototype acceptance checks

- **Candidate 1 layout.** Check full key travel and OLED sightlines at the LFO and DATA. Test 7 mm minimum knob gaps, 4.55 mm between VCA LEVEL and MODE and 5.35 mm between RELEASE and KEY FOLLOW with real caps. These are nominal edge gaps. In dim light check ENV MODE signs, waveform symbols, six KEY MODE legends and target lamps. Compare the 295 mm SHIFT to DCO 1 WAVE span and the 270 mm ENV 1 ATTACK to DATA reach while seated. Try a removable reverse arrow at SHIFT. Record errors before proposing artwork changes.
- **Playing setup.** Compare the agreed routing with a SysEx-capable external merger if available. Feed notes and controller edits to rack IN, with rack OUT returning only to controller IN for feedback. Check note and pedal releases, simultaneous sweeps, latency, feedback isolation, unexpected recalls and recovery. Publish the tested channels, filters and wiring. Built-in merge, Thru and USB MIDI remain unconfirmed.
- **Load review.** Test all targets, full-length and unknown names, missing or late replies, CANCEL and BACK. Verify the next edit addresses the displayed target. Compare the named home screen and review text on the OLED at playing distance.
- **Navigation and storage.** Check that the initial menu shows WRITE TONE third. Repeated presses alone must never write. Test CANCEL, BACK, timeout and the shared-slot warning. Use the [Tone write test procedure](19-controller-write.md) for a controlled readback test.
- **SHIFT and Patch.** Exercise all 20 selectors in both directions including wrap. Check both release orders. Move a frozen pot, release SHIFT and check for silence until pickup. Check the displaced-pot warning and cancel MANUAL without a send. Confirm the five Patch controls behave identically on A, B and Both.

- **Control coverage.** Exercise all 44 entries through physical inputs. Capture the intended address, endpoints for continuous controls, and each available state for stepped controls. Compare with the synth display or audible response as applicable.
- **A/B isolation.** Use a Patch with audibly different Tones and monitor the A and B parallel outputs separately during Split and Dual tests. With the rack's selected Tone fixed, compare the reported edit-buffer change with the output that actually changes. Vecoven reported that a correctly addressed edit could reach the wrong sound board in these modes. In each Whole mode, check that the active Tone edit is audible across both boards and that editing the inactive Tone leaves the active sound intact. [Voice architecture reference, §§1 and 10](04-mks-70-voice-architecture.md#10-output-architecture) · [Roland jack-board schematic](https://analogpolyphonic.com/public/files/roland-mks-70-service-notes.pdf#page=16) · [Vecoven release notes, 3.02](https://www.vecoven.com/superjx/superjx/release.html)
- **Both-Tone edit.** With different A and B cutoffs, select Both and confirm that the selection itself sends no edits. Sweep cutoff and verify paired A/B updates, audible changes on both Tones in Dual and Split, and independent displayed values. For relative movement, check that the cutoff difference is preserved away from the parameter limits and that stepped controls apply the chosen setting to both.
- **MANUAL.** Set a recognisable panel configuration, recall a different sound on the rack, then press MANUAL, review and confirm. Verify all 44 values for the chosen Tone. Confirm the other Tone and stored program stay intact. Change the controller's A/B selection during a send and verify all remaining messages keep the original target.
- **Display and resync.** Start with unknown rack values, recall a Patch, edit locally, then change a parameter on the rack. Verify that available name and value data populate the correct Tone and that no MIDI feedback loop occurs. With the return MIDI cable absent, initialise a test Tone with MANUAL and verify that subsequent edits are shown as local.
- **Pickup and display.** Start with a pot at 36 and Tone B cutoff at 94. Move the pot toward 94 and verify that only the physical marker moves and zero cutoff messages are sent before alignment. Cross the target between two samples and verify the marker fills without a cutoff jump. Continue moving and verify live edits. Repeat from above the target, after recall and after switching between A and B.
- **Response during playing.** Measure audible response and dropped or delayed edits during single-control sweeps, simultaneous movement and a MANUAL batch. Use these results to set pacing before committing to the panel electronics.

## Remaining checks

- Verify mounting and finger clearance with actual parts before adapting the earlier ASA enclosure. Check the six-choice LED stack and the lower controls from the playing position.
- Confirm the pickup guide and two-value display on the OLED. Listen for jumps at the limits of relative edits.
- Test live state recovery after rack-side edits, recall and loss of MIDI feedback against the [resync procedure](17-pico-resync.md).

### Hybrid display proposal following physical r4 validation (19 December 2026)

Treat the native MIDI display snapshot and the generated local editor UI as separate sources. Native snapshots provide the rack's actual Patch/Tone identity, menu text, selection dots and modified-state attributes, while locally generated edit information provides an immediate response to controller controls. The editor should display the last **sent** value, selected Tone(s), parameter label, and pickup state independently of the rack's current display mode. Distinguish a value confirmed by inbound parameter data from an optimistic local value; a native screen that shows only a flashing Tone number does not confirm a specific parameter value. Keep the native snapshot intact, including any later refresh after heavy MIDI activity. On a space-limited standalone OLED, a temporary local parameter view may take precedence during edits, then return to the latest rack context; see the [current display guide](16-controller-design-style.md) for placement and timing. See [physical benchmark observations](08-mks-70-display-output-research.md#19-december-2026--initial-physical-benchmark-and-hybrid-display-proposal).
