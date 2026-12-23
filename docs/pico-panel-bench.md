# Pico 2 panel bench sheet

Use with the [development plan](15-pico-panel-plan.md). Use `mks70_vcf` for the baseline and [`mks70_panel`](../firmware/pico2/README.md#configurable-breadboard) for the assignable tests. All checkboxes are for new runs. Record the firmware revision, wiring, rack settings, bank and Patch with each result. Preserve any edits you want to keep before recalling a Patch.

## Baseline

Use [the existing wiring and rack setup](../firmware/pico2/README.md#vcf-controller-on-the-breadboard). Keep channel 3, the two DIN cables and SPI OLED. Record outgoing edits with a monitor or diagnostic trace when available. Separate what the Pico queued, what reached the wire, what came back and what you heard.

- [ ] Start the Pico with all pots at different positions. No edits. Recall a different Patch on the rack. Confirm the mirror returns and native Tone values are available.
- [ ] On A and B separately, approach cutoff, resonance and VCF envelope depth from both sides. Crossing is silent. Continue one step, sweep quickly, then stop. Check only the intended Tone and parameter change. Check the latest mirror returns about 1.8 s after motion stops.
- [ ] Select Both with the existing chord. Move all three pots, stop, and compare final A/B values. Check independent limiting and reversal. Repeat with target changes mid-sweep.
- [ ] Compare the two-button feel for A → B → A and B → Both → A while playing. Use a Dual or Split sound with distinctive Tones. In Whole mode the inactive Tone may be inaudible.

## Performance before expansion

Use the [SWD performance monitor](../firmware/pico2/README.md#swd-performance-monitor) on the navigation Debug build. Keep GP26/27/28 on cutoff, resonance and VCF envelope depth, 32 samples per input, 1 MHz OLED and the same DIN routing. Record the build, display mode, rack connection and active sensing traffic with the CSV. Compare equal workloads after each hardware or firmware change.

| Run | 30-second workload | Check |
|---|---|---|
| Idle | Wait five seconds after silent startup. Leave controls untouched and the main screen steady. | Busy percentage, ADC cost, scan rate and worst gap. Expect no TX. |
| Display | Browse menu entries with the encoder, without selecting a sound, changing settings or applying edits. | Compare paint and OLED times, detents and scan gaps. Expect no TX. |
| Playing and editing | After saving wanted edits and obtaining fresh Tone data, sweep the three controls in Both on a disposable sound while playing. Leave the OLED active. | Record busy percentage, worst gap, RX queue and errors. Verify final A/B values independently. |

Record unexpected ADC gaps above 5 ms and correlate their one-second windows with display, name storage and MIDI activity. The maximum stage times in one window may belong to different scans. Keep the diagnostic cutoff burst separate because it bypasses normal display and sleep timing.

## First session

**Configurable panel build** — Keep GP26/27/28 as cutoff, resonance and VCF envelope depth. Repurpose GP16 as target and GP17 as the option button. Try GP2/3 for A/B LEDs and GP4–7 for the four choices, in printed order. Check the [Pico 2 pinout](https://datasheets.raspberrypi.com/pico/Pico-2-Pinout.pdf) and actual breakout first. Power down for wiring. Use a separate series resistor per LED, sized for its forward voltage and modest current within GPIO limits. Leave the onboard activity LED alone. Start with just three option LEDs for Chorus if needed.

Here are two starting points from the [19 December r8 SYSEX capture](08-mks-70-display-output-research.md#18-r8-physical-display-captures--19-december-2026), file `native-feedback-20261219-221131-197421.log`. Values are decoded from the native Tone APRs at Patch recall, before later Tone loads. Check your bank and current values first. The final column gives the agreed first press.

| Captured Patch | Cutoff A / B, raw decimal | Chorus A / B | Both LEDs for Chorus | First Chorus press in Both |
| --- | --- | --- | --- | --- |
| I-A1 Electric Piano 1 | 44 / 68 | 1 / Off | 1 steady, Off slow flash | 2 on both, advancing from A |
| I-A2 Back/Forth Chase | 59 / 71 | 2 / 2 | 2 steady | Off on both, wrapping round |

- [ ] **No data.** Cold boot with a button held. Release it. A target lamp on, choice lamps dark. Pressing the option button with no known value prompts for refresh and sends nothing. Echo alone does not unlock the button.
- [ ] **Select.** Recall A1. Cycle A → B → Both → A. Check the two target lamps and Chorus lamps without turning a pot. No MIDI edits. Repeat while moving cutoff. No queued edit should leak across the change.
- [ ] **Re-arm pickup.** On A1, acquire A cutoff and move it to 50. Select B. Move towards 68. Check the OLED shows B, the new target value and the pickup direction. No edits until the crossing, then continue to 69. Cycle through Both to A without turning. Now approach 50 from above. Confirm A needs pickup again, B stays at 69 and the other two pots still need their own pickup.
- [ ] **Cycle.** On A, step Chorus 1 → 2 → Off → 1. Hold for two seconds and check one advance only. Try rapid presses, checking the final state even if edits were coalesced. B stays unchanged. Repeat on B.
- [ ] **Compare.** Restore the starting sound before each Both test. Try the two rows above. On A1 confirm both target lamps are steady, Chorus 1 stays lit and Off flashes once per second. Press during the dark half and check both land on 2 steady. Repeat in the lit half. On A2 check one steady 2 wraps to one steady Off. Check the overlay names both values when they differ. Confirm the desired result on each Tone after the press. No unselected parameter changes.
- [ ] **Change at the rack.** Edit a choice from the rack. Log whether native feedback arrives. If it does, LEDs must follow without retransmission. Recall during a local overlay. Old values must not survive a detected recall. Confirm the newest mirrored screen reappears.
- [ ] **Repeat with HPF and VCA.** Check all four HPF steps then Gate / ENV 2, wrapping in catalogue order. Unused LEDs stay dark. Check that a choice press never resets an unrelated pot's pickup.
- [ ] **Recovery.** Inject a UART loss in a host test. Confirm pending work clears and pickup waits. Separately unplug the return cable with edits stopped. Silence alone gives no disconnect event. Reconnect, deliberately resync and verify both Tone values before continuing.

On channel 3 the expected Tone edit is `F0 41 36 02 24 20 tt aa vv F7`. Tone `tt` is `01` or `02`. For A1's first Both press, expect `01 2B 40` then `02 2B 40` in those three fields. These are hexadecimal. The 2-, 3- and 4-way representative values are respectively `00 40`, `00 20 40` and `00 20 40 60`. Check the [parameter map](02-mks-70-vecoven-firmware.md#map-for-the-44-pg-800-tone-controls) for labels.

## Test assignments

Use nine bench groups with two variants each. Each variant binds **one** of the last two columns to GP17. GP16 remains target. Change [breadboard.hpp](../firmware/pico2/breadboard.hpp) and rebuild. To test both variants at once, bind one to each button and use a fixed target. A boot-time chooser could be added later. These groups are for testing. They do not dictate any paging in the finished panel.

| Group | GP26 | GP27 | GP28 | GP17 first variant | GP17 second variant |
| --- | --- | --- | --- | --- | --- |
| 1 | 22 Cutoff | 23 Resonance | 25 VCF env depth | 2B Chorus | 21 HPF |
| 2 | 0D DCO1 coarse | 0E DCO1 LFO | 0F DCO1 env | 0B DCO1 range | 0C DCO1 wave |
| 3 | 13 DCO2 coarse | 14 DCO2 fine | 15 DCO2 LFO | 10 DCO2 range | 11 DCO2 wave |
| 4 | 1C Mix DCO1 | 1D Mix DCO2 | 1E Mix env | 1F Mix dynamics | 20 Mix env mode |
| 5 | 24 VCF LFO | 26 VCF key follow | 29 VCA level | 27 VCF dynamics | 28 VCF env mode |
| 6 | 2D LFO delay | 2E LFO rate | 16 DCO2 env | 2C LFO wave | 12 Cross-mod |
| 7 | 2F ENV1 attack | 30 ENV1 decay | 31 ENV1 sustain | 33 ENV1 key follow | 1A DCO dynamics |
| 8 | 34 ENV2 attack | 35 ENV2 decay | 36 ENV2 sustain | 38 ENV2 key follow | 1B DCO env mode |
| 9 | 32 ENV1 release | 37 ENV2 release | Disabled | 3A VCA mode | 2A VCA dynamics |

For every group check both endpoints, one-step movement, pickup, neighbour isolation, each choice including wrap, A, B and Both. Check the actual response as well as the bytes. Use a sound with the relevant modulation source active. Replace one pot with the intended slider for an ADSR run. Keep MANUAL disabled on this reduced panel.

## Main display trial

Use the [navigation firmware](../firmware/pico2/README.md#main-display). Save wanted rack edits before any recall. Keep stock Vecoven 3.24 and R8 results separate.

- [ ] From a fresh start, verify NAME FIRST, no automatic recall and no active names from the saved directory. Try SETUP → MAIN DISPLAY, turn then BACK and check for no MIDI output.
- [ ] Choose SLOT FIRST. Check the location and full title at playing distance. Wait for SAVED LOCALLY, restart the Pico only and check that the preference survives while active values remain unknown.
- [ ] Recall I-A1 from the Pico and I-A2 from the rack. Check both names and numbers. Load Tone A 041 and check that B stays at 041 on the reference I-A2. Confirm the same results in both local views without any echo messages.
- [ ] Check A, B and Both, the 1.8 second overlay return, pickup and held notes during recall and local saving. Verify that display changes leave pickup and MIDI output alone.
- [ ] In both local views, cross pickup silently and check steady badges. Edit A, then B. After the overlay expires, expect A to flash first, then both in sync. Load only A and check B keeps flashing. Recall the Patch to clear both. Compare with the VFD after a rack-side edit and note whether a native IPR arrived.
- [ ] With R8, select DISPLAY ECHO and compare menus and flashing against the VFD. Switch back to NAME FIRST during rack activity. Confirm the last native identity appears and subsequent echoes leave it unchanged.

## Encoder trial

Use [mks70_navigation](../firmware/pico2/README.md#encoder-navigation) and the [breadboard wiring](../output/pdf/MKS-70-Pico-2-breadboard.pdf). GP8 and GP15 are A/B, GP22 is push and GP17 is BACK only while in a menu. GP9 stays free. The probe tests confirmed both directions and the push contact after the switch ground was connected. Firmware timing needs its own trial.

1. **Without loading anything**, push to open the menu. Turn to ENCODER TEST. Count five detents each way, then repeat quickly and during incoming display traffic. Check for missed detents, reverse steps or repeated pushes. Push resets the count on release. BACK twice returns to normal controls.
2. With native Tone data, open **EXTRA PARAMS**. Cancel a change to DCO dynamics with BACK. Check silence on MIDI OUT. Repeat and apply. Try A, B and Both. With mixed choices verify that reversing the turn restores the pair. Try **VCF KEY FOL** at the end of the list. Check parameter 56 against the rack, including equal rounded values and one Tone at a limit.
3. Compare the three-row lists with the [browser](../webmidi/README.md#recall-from-the-panel). Browse past I-H8 into C-A1 and from user Tone 050 to factory 051. Check that browsing and BACK send nothing. For a Tone, also check CANCEL and timeout. For WRITE, keep protection on and check CANCEL, BACK and timeout with a MIDI monitor. **OVERWRITE is live.** Reserve a confirmed write for a separately authorised expendable user slot with a verified backup.
4. **Save wanted edits on the rack first.** With a disposable Patch and MIDI monitoring, press once on one known internal Patch and check the return to the main screen without a confirmation or result page. For I-A2 expect `C2 01`. Check both Tones wait for fresh feedback. Then try Tone B 051 while the local edit target stays A. Expect `F0 41 36 02 24 30 01 26 32 F7`. Check the rack display, audio, PGR slot and APR/IPR values separately. Only B should need refreshing. A SENT label alone cannot establish that the sound loaded.
5. After a confirmed recall, leave the link quiet and check **NAME CACHE → SAVED LOCALLY**. Power-cycle the Pico alone. Before another recall, browse the saved Patch and Tone names. Check that Extra Params waits for live Tone data and no MIDI is sent. Verify a real outgoing internal bank dump separately with idle controls. Test for lost MIDI or encoder edges around flash writes.
6. Compare repeated Extra Params edits with browsing distant slots. Record whether a shortcut would save time.

## Complete VCF display mapping

See the [physical lookup table and test method](pico-vcf-map/README.md) for all 128 inputs on Tone A cutoff, resonance and envelope depth. These measurements supersede earlier scale estimates for the three tested parameters.

## SWD cutoff trial

The [navigation debug interface](../firmware/pico2/README.md#swd-midi-diagnostics) sent ten temporary edits to Tone A cutoff on channel 3 and restored raw 78 after each. The [raw log](pico-swd-cutoff-a.txt) contains 20 transmitted IPRs and 20 returned r8 displays on I-A1, Tone A 83. Each restore displayed 60. The display responses took 41–47 ms, averaging 44.05 ms across all 20 sends. The RX error counter was already 1 before the first command and did not increase.

| Raw cutoff | 20 | 32 | 40 | 60 | 64 | 78 | 80 | 99 | 100 | 101 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Rack display | 15 | 24 | 31 | 46 | 50 | 60 | 62 | 77 | 77 | 78 |

Raw 32 and 100 displayed one below the browser estimate. Raw 100 gave 77 twice. Raw 64 gave 50, which also rules out simply scaling by 99/127 and truncating. Leave the full mapping open. The display echoes provided no independent raw-value acknowledgement. There were no Tone B sends. Its cached value was 68 before flashing and unknown afterwards, so the test did not independently verify B.

## Tone A cutoff sweep

One pass per rate on I-A1, Tone A 83, channel 3. Each row shows the **rack display values** returned for ten outgoing cutoff edits. A dash means the Pico received no separate matching screen. The last column measures the delay from sending raw 100 to receiving its screen. The timing uses the Pico millisecond clock.

| Interval | 10 | 20 | 30 | 40 | 50 | 60 | 70 | 80 | 90 | 100 | Seen | Final delay |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 250 ms | 7 | 15 | 23 | 31 | 38 | 46 | 54 | 62 | 70 | 77 | 10/10 | 46 ms |
| 100 ms | 7 | 15 | 23 | 31 | 38 | 46 | 54 | 62 | 70 | 77 | 10/10 | 50 ms |
| 50 ms | 7 | – | 23 | – | 38 | – | 54 | – | 70 | 77 | 6/10 | 97 ms |
| 25 ms | – | 15 | – | – | – | 46 | – | – | – | 77 | 3/10 | 43 ms |
| 12 ms | – | – | – | – | – | – | – | – | – | 77 | 1/10 | 42 ms |

The [raw capture](pico-swd-cutoff-sweep.jsonl) contains 55 outgoing Tone A edits including restores and 35 incoming display frames including restores. All 45 inter-step gaps matched the requested intervals at 1 ms resolution. There were no reported receive errors. Raw 78 restored the rack display to 60 after each stage. There were no Tone B transmissions or independent native parameter acknowledgements. The two slowest runs agree on raw 50 displaying 38, one below the earlier emulator estimate.

The 12 ms run reached the final displayed value, but these data cannot establish whether the synth applied each intermediate value audibly. Keep fast knob response independent of the returning display. For a check requiring every screen, 100 ms was the fastest complete pass here. Repeat under playing load before treating it as a reliable limit. The Pico deferred local OLED writes during the timed bursts. See [replay and live commands](../firmware/pico2/README.md#tone-a-cutoff-sweep).

## Run record

Copy a row per group or failure. Mark unobserved results as unknown. A correct outgoing value alone cannot confirm rack acceptance.

| Build / wiring / group | Bank, Patch and mode | Gesture and expected result | Actual TX / native RX | LEDs / OLED / sound | Timing, errors and decision |
| --- | --- | --- | --- | --- | --- |
| mks70_navigation, GP26 cutoff, before POT refresh fix | Patch recalled, slot and target unrecorded | Apply encoder cutoff, then approach from a mismatched pot position | Rack accepted the edit and tracked subsequent pot moves after pickup. No MIDI trace recorded. | VCF FREQ changes verified on the MKS-70. POT display lagged until the encoder turned. | Pickup passed. Retest live POT display on the next flash. |
| | | | | | |
