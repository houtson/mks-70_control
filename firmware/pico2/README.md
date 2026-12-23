# MKS-70 controller for Pico 2

This C++17 project targets the Arm Cortex-M33 on the Raspberry Pi Pico 2 (RP2350). The build produces seven independent UF2 files. Load one at a time.

See the [controller design guide](../../docs/16-controller-design-style.md) for the shared screen conventions and [getting back in sync](../../docs/17-pico-resync.md) for Patch recall after flashing.

| File in `build/` | Purpose |
| --- | --- |
| [`mks70_navigation.uf2`](#encoder-navigation) | Configurable panel plus one push encoder, live Patch and Tone recall, and **real internal Tone WRITE** with recall verification. |
| **[`mks70_panel.uf2`](#configurable-breadboard)** | Three assignable pots, two assignable buttons, Tone and option LEDs. Uses the same DIN, OLED and switch wiring as the VCF build. |
| **`mks70_vcf.uf2`** | Edit cutoff, resonance and VCF envelope depth on Tone A, Tone B or both. Default VS Code build, Flash and F5 target. |
| `mks70_cutoff.uf2` | Single-pot version with pickup and display echo. Only GP26 is sampled. |
| `mks70_display_echo.uf2` | Receive the rack's r8 display SysEx on DIN MIDI IN and mirror it on the OLED. |
| `mks70_ssd1309_test.uf2` | Test OLED wiring with a moving pattern. |
| `mks70_pico2.uf2` | Run the idle [controller](../../src/controller.cpp) and [Vecoven codec](../../src/vecoven.cpp) bench build with USB serial status. |

The [selected display](../../docs/03-mks-70-controller-spec.md#first-display) is the Waveshare 2.42-inch yellow SSD1309 OLED. The separate display test exercises it at 128 × 64 pixels over 4-wire SPI.

## Encoder navigation

Choose the navigation task in either VS Code workspace according to what you want to happen on the rack.

| Task | After the Pico restarts |
| --- | --- |
| **Flash Pico 2 encoder navigation (SWD)** | Wait for MIDI. Keeps unsaved rack edits. |
| **Flash Pico 2 + load I-A1 test Patch (SWD)** | Same firmware. The computer asks the Pico to recall saved I-A1 once and verifies the replies. **Replaces unsaved rack edits.** |

For the I-A1 task, power the rack first, connect both MIDI cables and the Debug Probe, and leave the controls idle until the terminal reports **Verified I-A1**. The task requires Python 3 and the local Pico SDK tools. It never retries a recall. If verification fails, check the rack before trying again because the sound may already have changed. See [the test record and MIDI settings](../../docs/17-pico-resync.md).

The previous **Flash Pico 2 configurable panel (SWD)** task restores the original panel. Both builds use the same [breadboard map](breadboard.hpp). Keep its default GP16 target, GP17 Chorus and GP26 cutoff assignments for this trial.

**Save wanted edits before pressing on a Patch row.** One press sends a real Program Change on channel 3, even for the current Patch. **WRITE can overwrite a user Tone.** The previous WRITE DEMO build cannot save sounds.

The [Option B menus](../../docs/16-controller-design-style.md#encoder-menus) show the focused row or action in yellow. A tick marks the current setting. The outlined scroll track appears only when more entries are available.

- Press and release the encoder to open the menu. Turn to highlight an entry, push to choose it. GP17 acts as BACK inside the menu, and as Chorus on the normal screen. Set the edit target with GP16 before opening the menu. While browsing, pot positions are tracked silently and GP16 is ignored.
- **EXTRA PARAMS** opens first. Press again to browse, turn to a parameter and press to edit. The selected row is remembered until restart. The nine selectors cover DCO, mixer and VCF dynamics and envelope mode, VCA dynamics and ENV 1/2 key follow. **10/10 VCF KEY FOL** is the continuous bench test. These replace the HPF and cutoff menu trials. Edit [the short allocation list](extra_params.hpp) independently of GP28.
- With native Tone data, turn to preview. Press when **PUSH APPLY** lights to send and return to the panel. BACK discards the preview. On stepped controls E2− means inverted ENV 2 and E2+ means normal ENV 2. In Both, start from A and apply the same choice to both. Returning to A’s starting choice restores the original pair. Continuous edits move both by the same raw delta, limiting each independently. The digits use 00–99. One detent is one MIDI step, so the digits can stay put while Apply lights up.
- **PATCH** browses I-A1 through I-H8 followed by C-A1 through C-H8. Turn to browse silently. The full highlighted name appears above the rows when known. Press once to recall that Patch and return to the main Patch display. Recalling a Patch here or on the rack resets the edit target to **A**, even for the same Patch. GP17 backs out without changing the target. A missing reply leaves the controller waiting for feedback.
- **TONE A** and **TONE B** browse 001–100, independently of the local target. Both share one list of names. Press to review. CANCEL is highlighted first. Turn clockwise to LOAD and push again to send. BACK, a 10-second review timeout or a new native sound update cancels confirmation.
- SENT identifies an outgoing request. RACK identifies a slot reported by native PGR. After Patch recall both Tones need fresh data. A Tone load disarms just its destination. TONE DATA IN requires a full APR for each affected Tone. Individual IPRs can restore particular values. If feedback is missing, check the rack and its MIDI settings before editing. No sound data is inferred from the echo display.
- **WRITE** stores a single Tone A or B in the current internal bank. [Review the write and recovery steps](#tone-write) before use.
- **ENCODER TEST** shows signed detents and push state. Push and release to zero it. Follow the [bench trial](../../docs/pico-panel-bench.md#encoder-trial) to assess feel.
- **SETUP** shows the current main display and local save status. Press again to choose the layout.

### Tone WRITE

**Experimental.** This build can replace a stored Tone. The [rack trials](../../docs/19-controller-write.md#physical-tone-write-trial) confirmed immediate readback with protection off and recovery of the checked edit with protection on. The edited values survived a later Tone recall after changing Patch. A different-slot write and manual Tone A recovery after reconnecting MIDI feedback also passed. Bank changes and power cycles remain untested. Confirm your active bank and [save an independent backup](../../docs/18-patch-tone-names.md#checking-one-internal-dump). Use Compatibility OFF for editing, channel 3 and bidirectional MIDI with SysEx, APR and IPR enabled. Use one editor at a time. Keep protection on except during an intended write.

1. Start from a fresh Patch or Tone recall and make the edits on the controller. **RECALL TONE A FIRST** or **RECALL TONE B FIRST** means the source lacks a complete, identified record. Preserve wanted edits before recalling.
2. Open **WRITE**, explicitly choose **TONE A** or **TONE B**, then browse internal **001–050**. Only one part is written, even in BOTH. Under **WRITE + RELOAD A** or **WRITE + RELOAD B**, check the FROM and TO rows. The destination name comes from the cache and may be stale. **UNKNOWN** can contain a valuable sound.
3. Review starts on **CANCEL**. BACK and ten seconds of inactivity also cancel. Turning to **OVERWRITE** and pressing sends one real write, then reloads the selected part for verification. This may interrupt playing. Other Patches using the destination will pick up its new sound on recall.
4. **VERIFIED** means the expected slot and all 59 Tone bytes came back. The corresponding badge stops flashing. If the slot changed, save the Patch separately on the rack to keep that assignment. Return memory protection to its original safe position.

**WRITE EXCEPTION** means a complete readback differed. The controller tries to reselect the source if needed and send the working Tone back into the selected live edit buffer. **EDITS SENT** means the replay was transmitted. Check the sound before pressing to accept. The badge flashes and the other part stays untouched. Recovery does not reverse a stored overwrite.

**UNVERIFIED** means the result is uncertain. Both buttons start outlined with neither selected. Keep the Pico powered. Check the bank, MIDI connection, part and original slot before proceeding. Turn clockwise to **RESTORE EDITS?** and press to reload the source and replay the retained copy. This replaces the selected live part. Turn anticlockwise to **DISCARD COPY?** and press only to abandon the copy. BACK disarms the choice. Recovery never repeats a memory write. The copy lives in RAM until acknowledgement, discard or reset.

[View the actual OLED frames](../../output/images/oled-128x64/menu-review/firmware-write.png) · [Protocol and test results](../../docs/19-controller-write.md)

### Main display

Press the encoder, turn to **SETUP** and press. Select **MAIN DISPLAY**. Turn to highlight a layout. Press to apply it and return to the panel. GP17 backs out without changing the setting. Changing layouts sends no MIDI and leaves the local target and pickup alone.

| Choice | What you see |
| --- | --- |
| **NAME FIRST** (default) | Full Patch name, location, local edit target and a row for each Tone with its number and name. |
| **SLOT FIRST** | Large I-A1 to C-H8 location, both three-digit Tone numbers and full Patch name. The location repeats across Flash banks. |
| **DISPLAY ECHO** | The existing rack view with dots, flashing and rack menus. Live mirroring requires the optional R8 modification. A Pico-requested Patch can still show a basic summary from the matching native reply when the rack suppresses a duplicate echo. |

![Setup, choice list, cold boot, all three layouts on I-A1, long names and an unmodified emulator recall](../../output/images/oled-128x64/encoder-edit/main-display.png)

Both local views use standard Vecoven number and parameter reports. Connect MIDI both ways. On the bench, use channel 3 with Patch Program Change, SysEx, APR and IPR enabled. On startup **NO PATCH DATA** means the Pico has no confirmed active sound yet. Save any wanted edits before recalling a Patch. A matched number and snapshot update the relevant row whether the recall came from the rack or controller. Missing pairs show dashes. An intentionally empty name stays blank. Editing takes priority for 1.8 seconds after the last gesture.

**Flashing A or B** on either local main page means the Pico has sent or received a Tone edit since recall. Each affected badge alternates between inverse and plain every half second. Both flash together if both Tones were edited. The target badge stays steady. A Patch recall report clears both flags. An individual Tone recall report clears only its own flag. Turning back to the original value leaves the warning active.

**Use one editor at a time.** If you edit or WRITE on the rack while using the Pico, the displayed values, assignments and flashing badges can disagree with the rack. A badge can keep flashing after a successful rack save. It records edits the Pico knows about. Restarting the Pico forgets those flags.

Save anything you want to keep on the rack first. Then deliberately recall the intended Patch, even if it is already selected, and wait for fresh Patch, A and B data before continuing. **Recall replaces live edits on both parts.** A Tone saved to a different slot only comes back with a Patch that points to it. Recall refreshes the current sound, leaving other [cached names](../../docs/18-patch-tone-names.md) alone. See the [WRITE investigation](../../docs/19-controller-write.md).

The choice shares the name directory’s verified flash record. Leave MIDI and controls quiet for three seconds and check **SETUP → SAVED LOCALLY** before powering down. Clearing learned names keeps the choice. A full flash erase restores NAME FIRST. The saved list never supplies active identities or arms pickup.

The mirror recognises Patch and Tone screens for formatting. The onboard status LED reflects echo activity. The target LEDs, selector LEDs, graphs, pickup, browser and MIDI edits use controller state and native messages. The SWD cutoff sweep and mapping tools still use echo to score the rack readout. The I-A1 bench command verifies native replies independently.

### Learned names

The [name directory](../../docs/18-patch-tone-names.md#sending-the-internal-bank-to-the-pico) learns from matched PGR and APR replies. It also accepts compatible Patch and internal user Tone bulk records. Factory Tone names are built in. Browse silently after restart. A remembered name cannot enable editing.

For an internal dump on the tested MKS-70, temporarily set **MIDI → 41 COMPATIBILITY → 1**. Use **WRITE → MIDI BULK DUMP INTERNAL**, confirm the internal dump and allow about 50 seconds. Restore the previous setting afterwards. Fast dumps lost records on this rack. [Check one complete transfer](../../docs/18-patch-tone-names.md#checking-one-internal-dump) independently of the cumulative name counts.

Leave the controls and MIDI link quiet for at least three seconds before switching off. **NAME CACHE** shows cumulative coverage for internal Patches and user Tones. **P 64/64  T 50/50** means all internal slots are known. The second line reports **SAVE PENDING**, **SAVED LOCALLY** or **SAVE FAILED**. MIDI clock and other traffic can defer a save. A failed save leaves the list in RAM. Press BACK to exit.

After a Flash bank or cartridge change, use **NAME CACHE → CLEAR** to discard the previous directory, then learn fresh names. The menu starts on CANCEL. Turn and press to confirm. This clears the Pico list only, including both internal and cartridge entries. The built-in factory table remains. The controller cannot automatically identify the active Flash bank.

### GP28 encoder assignments

The navigation build starts with the usual VCF controls. With the default map and the menu closed, turn the encoder without pressing to assign GP28. GP26 stays on cutoff and GP27 stays on resonance.

| Clockwise steps from the lower stop | GP28 |
| --- | --- |
| 0 | VCF envelope depth |
| 1–4 | ENV 1 attack, decay, sustain, release |
| 5–8 | ENV 2 attack, decay, sustain, release |
| 9 | LFO rate |
| 10 | LFO delay |
| 11 | LFO waveform |

Turn anticlockwise to return. Changing assignments sends no MIDI and re-arms pickup for continuous controls. The assignment persists when the overlay times out. Pressing the encoder still enters the menu. Custom pot maps can also bind any of the eight ADSR stages directly in [breadboard.hpp](breadboard.hpp).

### Editing one or both Tones

On the navigation build, try GP28 at its lower assignment stop for **VCF ENV DEPTH**. The large value uses native 20 × 28 block digits. Move the open triangle to the hollow square. The square fills at pickup. Turn further to edit. The same 10 × 14 numerals appear on single-Tone graphs and in Both.

Press GP16 to cycle to **Both**. The reversed A and B labels stay on the left. Try GP26 and GP27 for stacked filter responses, GP28 assignments 1–8 for both envelope banks and 9–11 for the LFO. Each row shows its own value and shape. The phase name and a small square identify the envelope stage. Ordinary controls use aligned dotted scales. A missing related parameter can leave a row with only the value or scale. If the active value is unknown on either part, wait for feedback before editing.

![Firmware examples with sample Tone settings](../../output/images/oled-128x64/edit-options/block/firmware.png)

### LFO graph

Select Tone A or B to see the LFO graph. The flat section shows delay and closer cycles show a faster rate. Timing and the repeatable random pattern are illustrative.

Rate, Delay and Wave keep the waveform at the same size and position. On Rate (step 9) and Delay (step 10), the hollow square marks the stored value and the open triangle tracks GP28 directly on the dotted scale, just as on VCF Cutoff. Turn clockwise to move the triangle right or anticlockwise to move it left. At pickup the triangle disappears and the square fills. The Wave screen leaves the space below the graph clear.

At step 11 GP28 acts as a three-position switch. Turn clockwise through **Random → Square → Triangle**. Cross a zone boundary to select a shape. A small margin at each boundary prevents chatter. In Both, rate and delay remain relative and a waveform change selects the same shape on both Tones. Recall a saved Patch when safe if **RECALL PATCH** appears.

![LFO Rate and Delay before pickup on the left and live on the right](../../output/images/MKS-70-Pico-2-LFO-open.png)

### Envelope graphs

On A or B the solid contour uses the four last received or transmitted envelope values. The dotted preview substitutes the current physical position for the selected stage. The square fills at pickup even when the two contours overlap. Turn further to edit. Recall a saved Patch when safe if **RECALL PATCH** appears. Both shows two contours and moves the selected stage relatively.

The one-pixel contour follows the [V1.06 envelope calculations](../../docs/envelopes/README.md) with key follow off. Each curve fits the original stage width. Note-off stays fixed, so the horizontal axis is a guide to the controls. The square marker retains its original size. The same top-left badge identifies the local Tone on the graphs, control overlays, navigation menu and encoder edit page. The rack echo retains its original layout.

On ENV 1 and ENV 2, dotted guides connect the solid curve to the boxed A, D, S and R labels. The selected stage appears in black on yellow before and after pickup. The boxes follow the stored values until pickup. A letter disappears when its value is zero or its box has fewer than seven interior pixels. The highlight fills any remaining space inside the box.

![ENV 1 attack and decay, ENV 2 sustain and release](../../output/images/MKS-70-Pico-2-ADSR-highlight.png)

### VCF graphs

After a restart, recall a saved test Patch when safe to replace the rack edit buffer. The graph needs native cutoff and resonance values for the selected Tone. Missing data shows **RECALL PATCH**.

On Tone A or B, turn GP26 for **VCF CUTOFF** or GP27 for **VCF RESONANCE**. The large digits show the last received or sent value for the active control on the [measured 00–99 scale](../../docs/pico-vcf-map/README.md). The solid curve shows the current filter shape. The dotted curve previews the pot with the other parameter held fixed.

The dotted vertical line beneath the peak marks cutoff on both graphs. Cutoff uses a horizontal pickup scale below the curve. The vertical resonance scale extends below the curve to the bottom of the screen, with higher values at the top. It normally sits on the right and moves to the left at high cutoff settings to keep the filter bend visible. The trace stays at the same height and position.

Move the open triangle along the scale towards the hollow square marking the stored value. At pickup the triangle disappears and the square fills, even if the two curves already overlap. Pickup uses the full 0–127 range. The first crossing is silent. Subsequent movements edit the sound. The selected main display returns after 1.8 seconds of inactivity.

The graph is illustrative. The peak grows narrower and higher with resonance. Both shows two responses with separate numeric readouts. Envelope depth uses the same measured 00–99 scale as cutoff and resonance. The encoder menu retains its original scale.

![Host-rendered cutoff and resonance, pickup on the left and live on the right](../../output/images/MKS-70-Pico-2-VCF-vertical.png)

### SWD performance monitor

The navigation build continuously records the last 64 complete one-second windows in RAM, starting after OLED initialisation. Use **Flash Pico 2 encoder navigation (SWD)** once to install it. This restarts the Pico and clears volatile diagnostics and live pickup state. The ordinary flash task sends no recall. Keep the matching SWD ELF for reading this build.

Run **Measure Pico 2 performance for 30 seconds (SWD)** in either VS Code workspace to save a timestamped CSV under `build/swd/`. **Read last 10 seconds of Pico 2 performance (SWD)** gives an immediate report. Neither reader task flashes, halts, resets or sends a MIDI command. The [reader](performance.py) uses a separate mailbox from the MIDI log. Run one OpenOCD client at a time.

From the repository root, choose a fresh recording, a retrospective reading, or an offline report.

```sh
python3 -B firmware/pico2/performance.py --seconds 30 --save /tmp/mks70-idle.csv
python3 -B firmware/pico2/performance.py --last 10
python3 -B firmware/pico2/performance.py --replay /tmp/mks70-idle.csv
```

Choose 1–60 windows. Fresh captures skip the current partial window. For a run with no debugger connected during the measurement, let the workload run for an extra couple of seconds and use `--last` afterwards. The reader checks the layout signature and the serial before accepting each slot. A previous CSV is never overwritten.

- **Core 0 foreground busy** is summed work time divided by actual elapsed time. Work runs from loop entry to just before the scheduled wait, including blocking ADC, UART, SPI, storage, measurement overhead and interrupts during work. Interrupts and SDK overhead inside the wait are excluded. This estimates the fraction of time unavailable to other foreground work. It is not a hardware cycle counter. Core 1 is idle.
- **Scan timing** includes the maximum loop start gap, maximum ADC start gap, ADC gaps over 5 ms and the number of iterations doing over 1 ms of work. The 1 ms target is relative to each loop start. All times use the Pico microsecond timer. The ADC measurement covers the entire three-pot bank including settling, discarded reads and averaging.
- **Display** separates rendering checks and drawing per scan from `show()` per requested update. The latter includes comparison and blocking SPI writes, possibly zero changed pixels. Maximum name service includes any flash erase or programming. The short diagnostic cutoff sweep bypasses display and scheduled sleep, so exclude runs with sweep loops from normal baselines.
- **MIDI** counts consumed bytes including active sensing, bytes handed to the UART, receive error recoveries and the largest software queue observed at drain entry. It cannot establish wire latency or rack acceptance. Encoder steps sum absolute net movement per scan. Separate physical tests are needed to detect missed edges.

Follow the [three-pot baseline procedure](../../docs/pico-panel-bench.md#performance-before-expansion) to compare builds.

### SWD MIDI diagnostics

The navigation firmware includes a [debug mailbox](midi_debug.hpp). With the Debug Probe connected, close any competing debugger and run the following from the repository root. The reader finds OpenOCD and Arm nm under `~/.pico-sdk`. Supply `--elf firmware/pico2/build/mks70_navigation.elf` if using the release UF2 instead of the SWD build. Use the ELF matching the running firmware.

```sh
python3 firmware/pico2/midi_debug.py
```

With no arguments this reads up to the last 320 events without halting or writing the Pico. TX is a frame handed to the UART, RX is a complete incoming SysEx up to 128 bytes. The parser ignores interleaved real-time bytes. It does not capture every MIDI byte or message class. Times are Pico milliseconds at UART enqueue and foreground processing of the completed input frame. This measures end-to-end display response, including serial, buffering and scan time.

**Active test** — Select A, leave the menus, and keep the controls still. Use the known raw cutoff as the restore value. This example assumes 78. The two commands sent to the rack affect the temporary edit buffer.

```sh
python3 firmware/pico2/midi_debug.py --cutoff-a 40 --restore 78
```

The Pico queues one Tone A cutoff edit through the normal controller, waits 1.2 seconds from TX and queues the restore even if the probe disconnects. An incoming recall or conflicting native A cutoff can interrupt the test. A reset or MIDI cable failure can also prevent restoration. Check both replies. A known starting value must match the supplied restore value. After a restart the cache may be unknown, so provide the actual raw value from before the reset. A rounded display alone cannot uniquely identify it. Recall a saved test Patch on the rack to repopulate missing Tone data when appropriate.

The reader checks the mailbox signature and submits one aligned request word (opcode A1, sequence, restore, test). The response repeats that word with a completion status. A successful TX report means the Pico sent the pair. Matching display echoes establish the rounded rack response separately. The [complete mapping](../../docs/pico-vcf-map/README.md) supplies measured references for all 128 raw settings.

### Tone A cutoff sweep

Use the [bench results](../../docs/pico-panel-bench.md#tone-a-cutoff-sweep) and [saved trace](../../docs/pico-swd-cutoff-sweep.jsonl) to replay the five stages without accessing hardware.

```sh
python3 -B firmware/pico2/cutoff_sweep.py --replay docs/pico-swd-cutoff-sweep.jsonl
```

For a **live** run, use the navigation SWD build, a disposable edit buffer, A selected and the menu closed. Keep the controls still. Substitute the current raw cutoff for 78 and choose a new output path.

```sh
python3 -B firmware/pico2/cutoff_sweep.py --restore 78 --save /tmp/mks70-sweep.jsonl
```

The host requests one stage at a time using opcode A2 with the interval in the low byte. The Pico times ten edits from 10 through 100 and restores the starting raw value 1.2 s after the last transmission. The host checks the restore echo before continuing. The 250 ms pass establishes the display reference. The analysis matches late replies by value and excludes the restore from the ten-step score. The Pico defers OLED transfers while transmitting each burst so that SPI writes do not distort the requested cadence.

### Tone A display mapping

Run the [mapping reader](vcf_map.py) against the saved captures from the repository root. This comparison runs offline, validates the outgoing packets, checks the returned parameter screens and regenerates the CSV.

```sh
python3 -B firmware/pico2/vcf_map.py --compare docs/pico-vcf-map
```

For another live run, use the matching navigation firmware and SWD ELF, select A and close the menu. Select the corresponding parameter on the MKS-70 before each run (Tone A 52 VCF FREQ, 53 VCF RES, 55 VCF ENV). Keep the controls still. Use a disposable edit buffer, monitor at low volume and replace each restore number below with the known current **raw** value. Use a fresh directory so earlier captures are preserved.

```sh
python3 -B firmware/pico2/vcf_map.py --measure cutoff --restore 78 /tmp/mks70-map
python3 -B firmware/pico2/vcf_map.py --measure resonance --restore 27 /tmp/mks70-map
python3 -B firmware/pico2/vcf_map.py --measure envelope --restore 20 /tmp/mks70-map
python3 -B firmware/pico2/vcf_map.py --compare /tmp/mks70-map
```

Opcode A3 accepts only 0x22, 0x23 and 0x25. Each run takes about 34 seconds. The Pico sends four ascending passes starting at 0, 1, 2 and 3, stepping by four every 250 ms. This separates neighbouring inputs that can display the same number, especially 124–127. The last edit is followed by the restore after 1.2 seconds. Each reading must come from the requested Tone A parameter before the next edit. The reader rejects missing or contradictory screens and compares the restore screen with the measured entry for that raw value.

## Configurable breadboard

For **`mks70_panel`** edit [breadboard.hpp](breadboard.hpp). The names in [panel_map.hpp](panel_map.hpp) cover all 44 Tone parameters. This is the complete default mapping.

```cpp
inline constexpr PanelMap breadboard{
    {Cutoff, Resonance, VcfEnv},  // GP26, GP27, GP28
    {CycleTarget, Chorus},        // GP16, GP17
    mks70::Target::A
};
```

Change `Chorus` to `Hpf` for a four-way test or `VcaMode` for a two-way test. For envelope work try `{Env1Attack, Env1Decay, Env1Release}` and `{CycleTarget, Env1Key}`. Use `Unused` for a disconnected input. Assign two selectors such as `{Dco2Range, Dco2Wave}` to keep the target fixed at the configured A, B or Both. Duplicate and wrong-kind assignments fail at compile time. Each mapping automatically picks the display titles, option names, MIDI addresses and step sizes. The [bench sheet](../../docs/pico-panel-bench.md) covers all nine test groups.

**Build after each change.** In VS Code, open the project root or `firmware/pico2` and select **Terminal → Run Task → Flash Pico 2 configurable panel (SWD)**. This builds, programs and verifies the new target. For a build alone choose **Build Pico 2 configurable panel (SWD)**. Both use `build/swd/`. The default build shortcut and the original VCF flash and debug actions still target `mks70_vcf`. Alternatively build the normal UF2 with `cmake --build firmware/pico2/build --target mks70_panel` from the repository root after configuring that directory, then copy `build/mks70_panel.uf2` from the Pico project to the BOOTSEL drive.

### Wiring and operation

[Print the two-page breadboard wiring guide](../../output/pdf/MKS-70-Pico-2-breadboard.pdf) · [Pico pin map](../../output/images/MKS-70-Pico-2-breadboard.png) · [MIDI, LED and encoder details](../../output/images/MKS-70-Pico-2-breadboard-details.png)

The drawing assumes a MIDI breakout with a 3.3 V-compatible output driver and isolated input. Connect GP0 to the driver's logic input. A receive-only board needs a separate output driver. The LED example uses one 1 kΩ resistor per high-efficiency red or amber LED.

**Encoder wiring** — For a bare mechanical push encoder use GP8 (pin 11) for A, GP15 (pin 20) for B and GP22 (pin 29) for the push contact. Connect common and the other push contact to GND (pin 13). Give each of the three signals its own 10 kΩ pull-up to 3V3 (pin 36). Check the part's terminal drawing first. Modules may already have pull-ups. Leave GP9 (pin 12) available for a second MIDI receiver. Only the navigation build reads the encoder. It also enables internal pull-ups.

Keep the [VCF connections and rack settings](#vcf-controller-on-the-breadboard). The two switches stay wired to ground. The table below gives their new default functions and the optional, active-high LED outputs. Power off for wiring. Connect each LED through its own current-limiting resistor to the GPIO, with the cathode to ground. Choose the resistor for the LED and the GPIO current budget. Leave unused outputs unconnected.

| GPIO | Physical pins | Function in the configurable build |
| --- | --- | --- |
| GP16, GP17 | 21, 22 | Default target cycle and Chorus buttons |
| GP2, GP3 | 4, 5 | Local A and B target LEDs. Both on for Both |
| GP4–GP7 | 6, 7, 9, 10 | Options in catalogue order for GP17, or GP16 if it is the only selector. Chorus uses Off, 1, 2 and leaves GP7 dark |
| GP18–GP21 | 24, 25, 26, 27 | Only driven when both buttons are selectors. These are GP16's four option outputs |

Save any edits you want to keep before a rack recall. With the default map, recall a Patch on the rack to obtain Tone data. GP16 cycles A → B → Both → A silently and previews the selected Chorus values, so the OLED works without external LEDs. GP17 advances once per press. A simultaneous target press takes priority. A button held at startup needs a release first. In Both, both target LEDs stay steady. For differing options, A stays lit while B flashes for 500 ms on and 500 ms off. Matching choices light one steady LED. The next press always advances from A and applies that choice to both, even when B is in the dark half of its flash cycle. With any selected value unknown the option bank is dark and pressing the selector prompts for recall without sending an edit. Switching to A or B re-arms each pot independently. Its next movement shows the pickup guide for the new destination. Both retains relative movement. The latest echoed screen returns after 1.8 seconds.

### Value sources

Each of the 44 parameters has separate A and B values. In `panel.view(address)`, `tones[0]` is A and `tones[1]` is B. Each has its own `value` and `source`. Read the source before using a value.

| State | Meaning |
| --- | --- |
| `Unknown` | No valid value for this Tone. Startup, a detected recall or a receive error can leave values unknown. |
| `Rack` | Native APR or IPR supplied this value. Display echo alone never establishes a parameter value. |
| `Sent` | The controller submitted the edit to the UART. The rack may still disagree. Native feedback takes precedence when received. |
| `pending[t] >= 0` | A new value awaits transmission. The previous source and value are still available. The selector and its LEDs preview the pending choice. |

For a connected pot, `position` is its filtered reading and `pickup` describes takeover for the current target. A rack update can change the Tone value independently of the pot. A selector's physical button has no absolute position, so its LEDs derive from the selected Tone data and pending changes. The ordinary edit screens omit source labels. The navigation confirmation screen still distinguishes a request from a rack reply. MANUAL is intentionally unavailable on the partial panel.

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
4. On the [VCF graphs](#vcf-graphs), turn until the dotted preview merges with the solid curve and the marker fills. On envelope depth, follow the open triangle towards the square. Crossing silently acquires pickup. Further movement edits the parameter.
5. Press both buttons together, then release. Turning the pot moves the selected parameter on both Tones by the same amount, limiting each to 0–127. Both starting values must be known. Tap either button to return to single-Tone pickup.
6. Stop moving the pots. After **1.8 seconds** the newest mirrored screen returns, including changes received while editing. This timeout leaves the target and pickup state intact.

![Earlier pickup and live examples alongside the relative and returned rack screens](../../output/images/MKS-70-Pico-2-VCF.png)

The [adapter](vcf_panel.cpp) feeds filtered 12-bit ADC readings and debounced presses to the [same engine as the browser](../../src/controller.cpp). Outbound Tone IPR addresses are `0x22` for cutoff, `0x23` for resonance and `0x25` for envelope depth. The engine sends one parameter per 12 ms batch, with one message per selected Tone. When several knobs move together, it takes turns sending their latest values. It does not send patch changes, MIDI Thru or storage commands. Recall messages invalidate obsolete values. Incoming APR and IPR can establish or update pickup. A UART error or overflow disarms both Tones. Silent disconnection cannot be detected.

### Pot stability

The first breadboard test confirmed both buttons and the Tone A cutoff view. The stationary pot fluctuated by one or two MIDI steps. The revised [pot filter](responsive_pot.hpp) adapts the [ResponsiveAnalogRead](https://github.com/dxinteractive/ResponsiveAnalogRead) smoothing curve for Pico SDK samples. It rejects isolated spikes and checks small changes against a rolling average of 40 scans. Fast turns bypass that wait. Only accepted changes reach pickup or restart the OLED timer.

The three-pot build uses a separate filter per input. After each ADC channel change it discards the first conversion and averages the next 32 within the same scan. On the breadboard, consecutive dips on GP28 could survive the median filter and look like a quick turn. To bypass the rolling average from rest, both the median and the smoothed reading must now move more than three MIDI steps from the current step's centre. The one-step threshold is unchanged.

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

Local graphs use 5 × 7 lettering and native 10 × 14 block digits. Echoed `TONE-A` and `TONE-B` parameter screens use the same light 5 × 14 lettering as the Patch screen. Startup and menu screens retain the heavier lettering. The rack mirror supports native digit codes, printable ASCII and independent flashing. Unknown glyphs use a centre dot.

![Host-rendered OLED buffers from r8 Patch and cutoff captures](../../output/images/MKS-70-Pico-2-echo.png)

## Build in VS Code

For the **VCF controller**, press **⌘⇧B** on macOS (Terminal → Run Build Task) with either the repository root or `firmware/pico2` open. Both default tasks build `firmware/pico2/build/swd/mks70_vcf.elf` and its UF2 with the Pico SDK.

With the repository root open, **Terminal → Run Task → Flash Pico 2 VCF controller (SWD)** programs the Pico via the probe. Open `firmware/pico2` directly for F5 debugging and the Raspberry Pi Pico sidebar.

To build all six firmware images in the normal build directory, follow these steps.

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
c++ -std=c++17 -Wall -Wextra -Isrc -Ifirmware/pico2 test/pico_panel_test.cpp firmware/pico2/vcf_panel.cpp firmware/pico2/display_echo.cpp src/controller.cpp src/vecoven.cpp -o /tmp/mks70-pico-panel-test
/tmp/mks70-pico-panel-test
c++ -std=c++17 -Wall -Wextra -Isrc -Ifirmware/pico2 test/pico_navigation_test.cpp firmware/pico2/navigation.cpp firmware/pico2/vcf_panel.cpp firmware/pico2/display_echo.cpp src/controller.cpp src/vecoven.cpp -o /tmp/mks70-pico-navigation-test
/tmp/mks70-pico-navigation-test
c++ -std=c++17 -Wall -Wextra -Isrc -Ifirmware/pico2 test/pico_midi_debug_test.cpp firmware/pico2/midi_debug.cpp firmware/pico2/vcf_panel.cpp firmware/pico2/display_echo.cpp src/controller.cpp src/vecoven.cpp -o /tmp/mks70-debug-test
/tmp/mks70-debug-test
python3 -B test/pico_midi_debug_test.py
python3 -B test/pico_vcf_map_test.py
c++ -std=c++17 -Wall -Wextra -Ifirmware/pico2 test/pico_performance_test.cpp -o /tmp/mks70-perf-test
/tmp/mks70-perf-test
python3 -B test/pico_performance_test.py
```
