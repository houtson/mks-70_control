# MKS-70 Web MIDI test panel

A local test panel for **Vecoven 3.x** and the stock 44 Tone sound parameters. It runs without installing JavaScript packages.

## Run it

From the repository root:

```sh
python3 -m http.server 8765 --bind 127.0.0.1 --directory webmidi
```

Open [the test panel](http://127.0.0.1:8765/) in desktop Chrome or Edge. Connect the interface's MIDI OUT to the MKS-70's MIDI IN. For feedback, connect the rack's MIDI OUT to the interface's MIDI IN too.

1. Click **Enable Web MIDI** and allow SysEx access. Choose your interface's output and, if connected, its input. Set **Control channel** to match the rack.
2. On the MKS-70, enable **System Exclusive** and **SysEx IPR** receive and set **Compatibility** to **Off** for explicit A/B addressing. For feedback, enable System Exclusive, IPR and APR send, then try recalling a Patch on the rack.
3. Recall a test sound. In **Direct test**, select **A** or **B** and move a control. The log shows the actual message accepted by the browser's MIDI output. Compare the result with the rack display and audio.
4. In **Both**, Direct test applies the same value to each Tone. **Pickup / relative** uses each Tone's known starting value for continuous controls. The two updates travel as consecutive MIDI messages. Test them in Split or Dual with the rack's parallel outputs monitored separately.
5. **MANUAL** sends the 44 current panel settings to A or B. The settings on screen at startup are example values. You can stop the batch in progress. MANUAL can leave a partial edit if interrupted.

**INIT** restores the app’s 44 startup values and sends them to the selected Tone’s edit buffer. Select A or B first. The same STOP button interrupts either send.

The controls use raw 0–127 values and the documented stepped options. With Pickup enabled, the open marker represents the panel value and the diamond represents the Tone's current known value. A crossing engages the control without sending the crossing value. When the current value is unknown, use rack feedback, Direct test or MANUAL to establish a starting point. A value marked **Sent** is a local estimate. A value marked **Rack** came from received SysEx.

To audition a sweep, set **Note channel** to a MIDI channel that plays the current Patch, then click **Hold C4**. The test note is middle C (MIDI note 60) at velocity 96. Click **Release C4** to stop it. Changing the note channel or MIDI output, or leaving the page, also sends a release to the original output and channel if it is available.

## Recall from the panel

- **Recall Patch** sends a MIDI Program Change on the selected Control Channel. Select **Internal** or **Cartridge** and a slot from **A1** to **H8**. Enable **Patch Program Change** receive on the rack. For example, internal A1 on channel 1 sends `C0 00`. This feature uses the standard 64-slot memory ranges. Flash bank selection remains on the rack.
- **Load Tone A** and **Load Tone B** try the Vecoven 3.x SysEx route on the same Control Channel. Choose a writable Tone from **1–50** or a factory Tone from **51–100**. The buttons send the Patch-level individual parameter for the selected Tone number (`1D` for A, `26` for B). For example, factory Tone 51 into B on channel 1 sends `F0 41 36 00 24 30 01 26 32 F7`. Enable **System Exclusive** and **SysEx IPR** receive, then check the rack's Tone number and audio. A successful send indicates only that the browser accepted the message for output. Actual Tone loading and any feedback from the command are bench checks.
- Recall actions release any held test note. Patch recall clears both cached Tone values. A Tone load clears the affected Tone's cache. Pickup waits for fresh values, so enable APR/IPR feedback if available. A recall replaces current edit state. Use a test Patch and save any edits you want to keep on the rack first.

## Patch names

Connect the rack's MIDI OUT to the interface's MIDI IN and select that input in the panel. Enable **System Exclusive** and **SysEx APR** send. When the rack sends Patch feedback after a recall, the selector adds the name beside the slot.

To fill the list in one pass, send **MIDI BULK DUMP INTERNAL** from the rack's MIDI/WRITE menu while the panel is connected. The panel reads the names and slot numbers from the Vecoven 3.x Patch dump. The cartridge dump populates the Cartridge list. Names are saved in this browser for the selected MIDI input and Control Channel. If you change the rack's Flash bank or cartridge, send a fresh dump or use **Clear names** for the selected memory.

The [Vecoven manual, pp. 51 and 56](../docs/JX_10_MANUAL_V3.21.pdf#page=51) documents the recall and bulk frames. The [Super JX Patch/Tone Reader](https://llamamusic.com/super-jx/superjx-reader.html) provides a reference for the 3.x packed name format.

The **MIDI log** shows transmitted Program Change, test-note and SysEx bytes and labels incoming SysEx it could decode. On the shared panel, `LC RX` entries show CCs and notes from the selected Launch Control input, including messages on a different channel or without an assignment. Stored-program writes and firmware updates are handled on the rack. APR and IPR reception, sound-board routing and usable pacing should be verified on your installed firmware.

## Shared-engine cutoff test

With the same server running, open [Filter cutoff test](http://127.0.0.1:8765/cutoff/). This separate page runs the portable C++ engine as WebAssembly.

1. Enable Web MIDI and select your interface output. Match the rack's **Control Channel**. On the MKS-70, enable **System Exclusive** and **SysEx IPR** receive and set **Compatibility** to **Off**.
2. With the return MIDI cable connected, select the MIDI input in the page. Enable **System Exclusive** and **SysEx APR** send on the rack, then recall a Patch from its front panel. A value labelled **Rack** came from received Tone APR or IPR. You can leave the interface input unselected and use **Test without MIDI feedback** to establish a starting value. **Send fader to A/B** changes the corresponding cutoff in the edit buffer and the page labels the value **Sent**.
3. Select **A** or **B** and move the fader toward the filled diamond. The open circle follows the fader. Reaching or crossing the diamond arms pickup without sending an edit. The next movement edits the sound. After a fast crossing, the engine scales the remaining travel so the first edit starts near the current Tone value.
4. To test **Both** without feedback, select A, set a low fader value and click **Send fader to A**. Select B, set a higher value and click **Send fader to B**. Select Both and move the fader. Both cutoffs move by the same number of steps until either reaches a limit. Use a Dual or Split Patch to check both Tones on the rack.
5. **Hold C4** uses the separate test-note channel. Click **Release C4** when done. The MIDI log shows outgoing messages and incoming SysEx.

The page ships with a prebuilt `engine.wasm`. See the rebuild instructions below.

## Shared-engine full panel

Open the [Super JX Programmer](http://127.0.0.1:8765/?engine=shared) on the same local server. It uses the 44-control panel with the same C++ engine as the cutoff test. The [original JavaScript panel](http://127.0.0.1:8765/) remains available.

The current bench defaults are **Direct test**, **Control channel 3**, and **Note channel 3**. Opening the page or selecting MIDI ports sends no edits.

- **With MIDI OUT only.** Match the rack’s Control Channel and select **Direct test** to audition individual controls immediately. For pickup, arrange the panel and tap **MANUAL** with Tone A or B selected. The panel sends all 44 current values to that Tone’s edit buffer and shows the sent values. To test relative **Both**, initialise A and B separately with different settings, then switch to **Pickup / relative** and select **Both**.
- **With return MIDI.** Select the rack interface input, enable SysEx APR/IPR send, and recall a Patch on the rack. The display distinguishes **Rack** values and locally **Sent** values. A rack recall clears the affected values until feedback arrives. Patch names, Program Change recall, the Tone-load test and **Hold C4** are available.
- **Launch Control.** Open **Launch Control input** and select the controller’s main USB MIDI port. On Launch Control 3, use **Shift + Mode** to check the active Custom Mode’s **Output Port** is **USB** or **All**. The example mapping starts with channel 16 and CCs 16–31. The activity line shows the last CC or note and its channel even when the mapping ignores it. The assigned widgets mirror the external knobs. Each knob’s first CC after mapping or re-arm sets its position quietly. The browser saves the mapping against that input port. During MANUAL, the list on-screen is the snapshot, including any values that have yet to be supplied by a knob.
- **Relative encoders.** The browser defaults to **Relative (Novation)** for a recognized Launch Control 3 port, matching the [Relative MKS-70 Custom Mode](../docs/MKS-70.syx). The on-screen controls stay active, so you can drag a fader and then fine-tune it from the Launch Control. Use **Launch Control input → Encoder behaviour** to change it for a different preset. Both applies an encoder change to each Tone independently. **Pickup / relative** waits for known rack values. **Direct test** can start from the displayed setting if no rack value is available.
- **Launch Control pads.** Set pads 1–8 to send momentary Note messages **36–43** on the controller channel, or edit their note numbers in the browser. Pad 1 cycles A / B / Both. Pads 2 and 3 cycle shared DCO dynamics and envelope. Pad 4 sends MANUAL to A or B. Pads 5–8 cycle HPF, filter envelope, chorus and LFO waveform. The pad notes act as commands inside the browser. See the [complete Launch Control map](../docs/06-panel-controls-and-launch-control.md#pad-assignments).
- **Indicators and MANUAL.** The A and B markers show the selected target. Slow flash indicates waiting for a Tone value and flash indicates MANUAL progress. Adjust **LED brightness** beneath the panel. A tap starts MANUAL or stops a running batch. Long press is recognised independently and has no edit action assigned.

### Rebuild and test

Use a [WASI SDK](https://github.com/WebAssembly/wasi-sdk) Clang or an LLVM Clang with WebAssembly target and linker support. Both pages ship with their compiled modules.

```sh
sh webmidi/shared/build.sh /path/to/clang++
sh webmidi/cutoff/build.sh /path/to/clang++
c++ -std=c++17 -Isrc src/controller.cpp src/vecoven.cpp test/controller_test.cpp -o /tmp/mks70-controller-test
/tmp/mks70-controller-test
```

The shared build also generates the browser control catalog from `src/panel_controls.def` using Node.js. `test/cutoff_test.cpp` can be compiled with the same C++ sources for the original cutoff regression checks.

[Controller spec](../docs/03-mks-70-controller-spec.md) · [Vecoven byte map and bench checks](../docs/02-mks-70-vecoven-firmware.md) · [Web MIDI specification](https://www.w3.org/TR/webmidi/)
