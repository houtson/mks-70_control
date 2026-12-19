# MKS-70 Web MIDI test panel

A local test panel for **Vecoven 3.x** and the stock 44 Tone sound parameters. It runs without installing JavaScript packages.

## Run it

From the repository root:

```sh
python3 webmidi/serve.py
```

Open [the test panel](http://127.0.0.1:8765/) in desktop Chrome or Edge. Connect the interface's MIDI OUT to the MKS-70's MIDI IN. For feedback, connect the rack's MIDI OUT to the interface's MIDI IN too.

The [charcoal panel](http://127.0.0.1:8765/?theme=charcoal) uses the shared engine with a matte face, fine dividers and an amber display. Use **Classic panel** in its header to switch to the original shared-engine design.

1. Click **Enable Web MIDI** and allow SysEx access. Choose your interface's output and, if connected, its input. Set **Control channel** to match the rack.
2. On the MKS-70, enable **System Exclusive** and **SysEx IPR** receive and set **Compatibility** to **Off** for explicit A/B addressing. For feedback, enable System Exclusive, IPR and APR send, then try recalling a Patch on the rack.
3. Recall a test sound. In **Direct test**, select **A** or **B** and move a control. The log shows the actual message accepted by the browser's MIDI output. Compare the result with the rack display and audio.
4. In **Both**, Direct test applies the same value to each Tone. **Pickup / relative** uses each Tone's known starting value for continuous controls. The two updates travel as consecutive MIDI messages. Test them in Split or Dual with the rack's parallel outputs monitored separately.
5. **MANUAL** sends the 44 current panel settings to A or B. The settings on screen at startup are example values. You can stop the batch in progress. MANUAL can leave a partial edit if interrupted.

**INIT** restores the app’s 44 startup values and sends them to the selected Tone’s edit buffer. Select A or B first. The same STOP button interrupts either send.

The controls use raw 0–127 values and the documented stepped options. With Pickup enabled, the open marker represents the panel value and the diamond represents the Tone's current known value. A crossing engages the control without sending the crossing value. When the current value is unknown, use rack feedback, Direct test or MANUAL to establish a starting point. A value marked **Sent** is a local estimate. A value marked **Rack** came from received SysEx.

To audition a sweep, set **Note channel** to a MIDI channel that plays the current Patch, then click **Hold C4**. The test note is middle C (MIDI note 60) at velocity 96. Click **Release C4** to stop it. Changing the note channel or MIDI output, or leaving the page, also sends a release to the original output and channel if it is available.

## Recall from the panel

Press **PATCH**, **TONE A**, or **TONE B** to open its three-row list on the panel display. Use the wheel over **LOAD**, the **− / +** buttons, or the arrow keys with the encoder focused. Page Up and Page Down jump eight Patch slots or ten Tones. Browsing works offline. Click **LOAD** or press Enter on the encoder to send the highlighted slot when a MIDI output is selected. **BACK** or Escape returns to the edit display. The list distinguishes **SENT** requests from **LOADED** slots reported by the rack. **Direct recall and Patch names** opens the original slot selectors and name tools.

- **PATCH** sends a MIDI Program Change on the selected Control Channel. Select **Internal** or **Cartridge** and a slot from **A1** to **H8**. Enable **Patch Program Change** receive on the rack. For example, internal A1 on channel 1 sends `C0 00`. This feature uses the standard 64-slot memory ranges. Flash bank selection remains on the rack.
- **TONE A** and **TONE B** try the Vecoven 3.x SysEx route on the same Control Channel. Choose a writable Tone from **1–50** or a factory Tone from **51–100**. LOAD sends the Patch-level individual parameter for the selected Tone number (`1D` for A, `26` for B). For example, factory Tone 51 into B on channel 1 sends `F0 41 36 00 24 30 01 26 32 F7`. Enable **System Exclusive** and **SysEx IPR** receive, then check the rack's Tone number and audio. Actual Tone loading and any feedback from the command are bench checks.
- Recall actions release any held test note. Patch recall clears both cached Tone values. A Tone load clears the affected Tone's cache. Pickup waits for fresh values, so enable APR/IPR feedback if available. A recall replaces current edit state. Use a test Patch and save any edits you want to keep on the rack first.

## Patch names

Connect the rack's MIDI OUT to the interface's MIDI IN and select that input in the panel. Enable **System Exclusive** and **SysEx APR** send. When the rack sends Patch feedback after a recall, the list and direct selector add the name beside the slot. The Tone lists show slot numbers and can show the current Tone's name when the rack reports both its slot and name.

To fill the list in one pass, send **MIDI BULK DUMP INTERNAL** from the rack's MIDI/WRITE menu while the panel is connected. The panel reads the names and slot numbers from the Vecoven 3.x Patch dump. The cartridge dump populates the Cartridge list. Names are saved in this browser for the selected MIDI input and Control Channel. If you change the rack's Flash bank or cartridge, send a fresh dump or use **Clear names** for the selected memory.

The [Vecoven manual, pp. 51 and 56](../docs/JX_10_MANUAL_V3.21.pdf#page=51) documents the recall and bulk frames. The [Super JX Patch/Tone Reader](https://llamamusic.com/super-jx/superjx-reader.html) provides a reference for the 3.x packed name format.

The **MIDI log** shows transmitted Program Change, test-note and SysEx bytes and labels incoming SysEx it could decode. On the shared panel, `LC RX` entries show CCs and notes from the selected Launch Control input, including messages on a different channel or without an assignment. Stored-program writes and firmware updates are handled on the rack. APR and IPR reception, sound-board routing and usable pacing should be verified on your installed firmware.

## Two-encoder edit prototype

- **PATCH EDIT** opens **A/B Balance** and **Key Mode**. Scroll over **BROWSE**, use its **− / +** buttons, or focus it and press the arrow keys to choose a parameter. Turn **VALUE** the same way. Balance changes live.
- **Key Mode** previews Dual, Split, Whole A or Whole B. Push **VALUE** (or press Enter with it focused) to send the two Patch IPR fields. **BACK** or Escape discards an unapplied choice. The rack's 51-byte Patch APR can report Balance, while the second Key Mode field needs separate feedback or a longer snapshot. An unknown current mode is shown as **—** and you can still explicitly choose and apply a mode. Check the rack display and sound after applying.
- **TONE EDIT** adjusts **DCO 2 Fine Tune** live on the selected Tone A or B. The existing Fine Tune control follows encoder edits. For live relative edits, Balance and Fine Tune need a current rack value or a value already sent by the panel. Connect return MIDI, enable APR send and recall a Patch to get starting values.
- With no MIDI output selected, the screen says **DEMO**. All three parameters can be tried using local example values. Connecting a MIDI output starts with rack or newly sent values.

## Practice a Patch or Tone write

1. Press **WRITE** beside **MANUAL**. Choose **Patch**, **Tone A**, or **Tone B** and select **Internal** or **Cartridge**.
2. Turn **BROWSE** to choose a destination. Patch slots run from **A1–H8** and writable Tone slots from **01–50**. Push **BROWSE** to review the exact destination. The display shows a known Patch name or a previous practice write when available.
3. Push **VALUE** to confirm the practice overwrite. **BACK** or Escape from the confirmation returns to destination selection. Press **WRITE** again to exit at any stage.

The display is labelled **DEMO** throughout. The practice bank remembers slot labels until the page is reloaded. The workflow sends no MIDI and does not save sound data. For a hardware save, use the rack's WRITE procedure.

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

## Remote MKS-70 display (experimental display-echo firmware)

The separate 32-character strip below MIDI setup mirrors the actual rack
display using the private display-echo protocol in the locally patched
Vecoven 3.24 r3/r4 application. It works with the original JavaScript,
shared-engine and charcoal panels; no WebAssembly rebuild is needed.

1. Select the rack's **MIDI input** and match its **Control channel**.
2. On the rack, enable **System Exclusive SEND**. Change a parameter or
   recall a patch. If the connection is made after the rack's first
   snapshot, wait for an actual screen change or toggle SEND off/on on
   the rack to resynchronise.
3. The remote strip shows the latest received screen, its source channel
   and last update time. It retains the screen during busy MIDI periods.
   The native programmer OLED continues to show editing/pickup/recall
   information independently.
4. For troubleshooting enable **Show display SysEx** in the MIDI log.
   This includes rejected and duplicate private messages. They are
   filtered out of the regular feedback engine and never transmitted.

Stock or unmodified Vecoven firmware will leave the remote strip waiting
for a snapshot; normal feedback continues to work. The receiver accepts
only complete, valid 52-byte version-1 private frames from the selected
input and control channel. It never requests updates, times out a valid
screen or sends MIDI. Changing the input/channel or disconnecting the
port clears the screen. Numeric glyphs 0–9 are rendered as digits, as
observed in captured firmware edit screens; unknown non-printing glyphs
are shown as middle dots. The exact raw glyph and attribute values are
retained per character in DOM data attributes. Physical VFD attribute
semantics and blink phase remain unverified, so no guessed visual
highlight/blink interpretation is applied.

### Remote-display regression tests

From repository root:

```sh
node test/display_echo_test.mjs
# With the local HTTP server running and Playwright + Chrome installed:
node test/display_echo_browser_test.mjs
```

The first test also runs on macOS JavaScriptCore:
`/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers/jsc -m test/display_echo_test.mjs`.
It verifies genuine MAME captures, decoding, malformed frames, duplicate
and cross-channel handling, source changes and the 32-cell rendering.
The browser test uses simulated MIDI ports (not hardware), exercises all
three layouts, normal IPR feedback, diagnostic logging and the no-send
requirement. It can use `PLAYWRIGHT_MODULE` to specify an installed
Playwright package and `PANEL_URL` for a different local HTTP address.
Actual live CoreMIDI routing and the physical VFD remain bench tests.

Validation on 19 December 2026: all 50 focused assertions passed in Node
and JavaScriptCore, and all 2,165 actual r4 endurance messages were
decoded and compared with their independent MAME display-RAM observations
(byte-for-byte characters and reconstructed attribute bits). The
headless Chrome integration runner was blocked at browser launch by the
restricted execution session (SIGABRT); run it in a normal Terminal to
complete browser validation. No physical MIDI port was opened.

## Capture notebook

The [receive-only display capture notebook](http://127.0.0.1:8765/capture/) uses the same local server. Enable MIDI, select the rack input, capture the current frame or a five-second sequence, enter a note, and save. Observations are appended to `docs/display-captures.jsonl` by `webmidi/serve.py` (the plain Python HTTP server cannot save captures). Keep the raw frame and physical observations together for the [display research](../docs/08-mks-70-display-output-research.md).

## Display feedback benchmark (physical rack)

Open [Display feedback test](http://127.0.0.1:8765/feedback-test/) using the current `python3 webmidi/serve.py` server (restart an older server process before running, to enable the result endpoint). Select UM-ONE in both directions, match the actual rack Control Channel, and enable System Exclusive send and receive, IPR receive and Edit Display including SysEx. The default channel 3 is based on the first physical captures; verify it. Use a backed-up or expendable Patch, preferably in Whole A with Tone A selected for the first run. Do not play notes, operate another controller or navigate the rack during this baseline. No patch write, recall or note message is sent by the benchmark.

The first test sends only VCF cutoff (`0x22`) as 10-byte Tone IPRs using `encodeEdit()` from `tone.mjs`. The displayed 0–99 value is `floor(raw * 100 / 128)`, supported by emulator capture comparisons; verify against physical results. A priming edit precedes six isolated changes at 1,200 ms intervals. The optional rate sweep runs only after all six are confirmed in time, then sends ten distinct values at each of 500, 250, 125, 100, 50, 25 and 12 ms intervals, with a 1.5-second final settle and 0.5-second gap. It stops automatically on a missing final response or if the operator stops it, changes MIDI ports, hides the page or loses the link. Intermediate values may be coalesced by design; missing display feedback is not proof that the actual parameter change failed. The 12 ms endpoint approximates the web controller's scheduler interval, not necessarily its actual output rate with pickup, deduplication and multiple controls.

Each stage reports values seen within 1.5 seconds, values seen before the next edit (last edit uses the settle deadline), final-value confirmation, actual mean send spacing, and p95 end-to-end host-observed latency. One short run is a discovery run, not a statistical reliability claim. Test repeated sweeps and both Tones/multiple parameters after baseline success; concurrent notes/clock remain a later separate test. The screen parser only accepts the confirmed `TONE-A/B … 52 VCF FREQ …` format on the selected channel, so an unexpected format is retained raw rather than falsely counted.

Results are appended to `docs/display-feedback-tests.jsonl`, with timestamped TX IPR and RX SysEx, raw frames, decoded screen text/attributes and per-edit matching results. An unsaved run is retained in browser local storage and can be saved again or downloaded as JSON. No physical tests are performed until the operator explicitly presses Start. After the test recall the scratch Patch to undo the edits (the test does not automatically restore unknown original values).

Pure JavaScript regression: `node test/display_feedback_benchmark_test.mjs`.

### Patch and Tone recall benchmark (default)

Select **Patch and Tone recall** (default) in the same feedback test. Choose two distinct internal Patch slots (defaults A1/A2) and two distinct Tone numbers (defaults 41/49, range 1–99 to match the observed two-character display). The test uses native Program Change for Patch recall and the existing controller's Patch-level IPR Tone load commands for each Tone. Each group primes the first slot/value, then alternates the second, first and second (three measured changes per group with 2.5 seconds between commands). It measures Patch recall, Tone A load and Tone B load separately, continuing even if one group has no return frames. Enable Patch Program Change receive, IPR receive, SysEx SEND, and optionally native APR/PGR SEND. Verify the live display by a manual screen change before starting. Do not play or change the rack during the run. **Recall discards unsaved work**; load only after saving/backing up what you want to retain. Tone loads are temporary edits. No WRITE or firmware messages are sent.

Rows report matching private display snapshots, final matching display identity, native PGR matching the requested slot/Tone, number of returned native APR payloads (not themselves proof of identity), and first matching display latency. The last native summary positions 26–27 and 30–31 are Tone B and A, respectively, from physical captures; edit-screen identity is also recognised. Prime responses are logged but excluded from measured results. Raw SysEx is retained even when nothing matches. Restart the server after this revision to enable saving of recall-mode results. The existing cutoff modes remain available; their results and the new recall tests share `docs/display-feedback-tests.jsonl`.
