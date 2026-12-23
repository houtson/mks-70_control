# MKS-70 Super JX Programmer

A browser-based programmer for the Roland MKS-70 running **Vecoven 3.x**. The aim is to make sound design on the rack as immediate as working with a PG-800. The web panel puts the 44 Tone controls on screen, and an optional Novation Launch Control 3 adds hands-on control of the most-used parameters. You can switch between the mouse and the hardware during an edit, and address Tone A, Tone B, or both without touching the rack’s front panel.

The programmer runs locally and sends Vecoven SysEx through the MKS-70’s rear MIDI IN. This first version targets the standard MKS-70 voice hardware with Vecoven 3.x.

The [controller setup guide](setup.md) explains how to import Patch and Tone names from the rack. The [Pico 2 firmware project](firmware/pico2/README.md) builds the shared controller engine with the Raspberry Pi Pico SDK for bench development in VS Code.

The proposed hardware programmer has a 316 × 180 mm front panel. See the [three-page Candidate 1 specification](output/candidate-1/MKS-70-Candidate-1-Specification.pdf), [renders and vector artwork](output/candidate-1/) and [detailed controller specification](docs/03-mks-70-controller-spec.md). Print the layout at actual size on [one A3 sheet](output/candidate-1/MKS-70-Candidate-1-Print-A3.pdf) or [two A4 sheets](output/candidate-1/MKS-70-Candidate-1-Print-A4.pdf).

The [controller design guide](docs/16-controller-design-style.md) records panel behaviour, OLED layouts and pickup markers. [Getting the Pico back in sync](docs/17-pico-resync.md) explains remote recall after flashing and what happens to unsaved edits.

Edit [breadboard.hpp](firmware/pico2/breadboard.hpp) to reassign the three pots and two buttons in the [configurable Pico firmware](firmware/pico2/README.md#configurable-breadboard). The [hardware development plan](docs/15-pico-panel-plan.md) takes the working VCF breadboard through button and LED trials, full Tone coverage and pre-PCB tests. The [bench sheet](docs/pico-panel-bench.md) maps the three pots and two buttons to all 44 parameters across successive tests.

## Connect and start

1. Connect your computer’s MIDI interface **OUT → MKS-70 MIDI IN**. For feedback, also connect **MKS-70 MIDI OUT → interface IN**. If you’re using a Launch Control 3, connect it to the computer by USB.
2. On the MKS-70, enable **System Exclusive** and **SysEx IPR** receive, and set **Compatibility** to **Off** for explicit Tone A/B addressing. For feedback, enable IPR and APR send as well.
3. From the repository root, start the local server and leave the terminal running. The web app ships with its compiled engine, so there’s no build step.

   ```sh
   python3 webmidi/serve.py
   ```

4. Open the [Super JX Programmer](http://127.0.0.1:8765/?engine=shared) in desktop Chrome or Edge. Click **Enable Web MIDI** and allow SysEx. Use **MIDI output** at the top of the page for the port wired to the rack. If you connected the return cable, select that port under **MIDI input**.
5. Set **Control channel** to the rack’s MIDI Control Channel. The app starts on channel **3**. Recall a sound on the rack, select **A** or **B**, and move **Filter Cutoff** to test the connection. If you enabled feedback, recalling a Patch also gives the panel a fresh set of Tone values.

## Edit a sound

- **A / B / Both** selects which Tone receives edits. Use a Dual or Split Patch to hear how the Tones change relative to one another.
- **Direct test** applies an on-screen value immediately. With **Both** selected, an on-screen edit sends the same value to both Tones. The Launch Control’s relative encoders apply their changes to each Tone’s own value when those values are known.
- **Pickup / relative** uses the rack’s current values. With one Tone selected, an on-screen fader takes over when it crosses the Tone value. With **Both**, a continuous move applies the same change to the two known starting values. Relative hardware encoders also start from the known Tone values. If the display says **Waiting**, recall a Patch with feedback enabled or establish a starting point with **MANUAL** or **INIT**.
- **MANUAL** sends all 44 current panel settings to the selected Tone. **INIT** restores the programmer’s startup settings and sends those to the selected Tone. Both actions require **A** or **B**. **STOP** interrupts a send, so any settings already sent remain in the edit buffer.
- **Hold C4** plays a test note while you edit. Set **Note channel** to a channel that plays the current Patch, then click **Release C4** when you’re finished.

The display labels values received from the MKS-70 as **Rack** and values sent by the app as **Sent**. Tone edits change the rack’s edit buffer. Use the MKS-70’s **WRITE** procedure to keep a sound before recalling another one.

## Use a Launch Control 3

1. In Novation Components, use **Upload Custom Mode** to open the [MKS-70 Relative preset](docs/MKS-70.syx). Send it to a slot on the Launch Control and select that slot. If needed, use **Shift + Mode** on the Launch Control to check that the slot’s **Output Port** is **USB** or **All**.
2. In the web panel, expand **Launch Control input** and select the controller’s main USB port, usually **LC3 1 MIDI Out** on macOS. The **MIDI input** at the top of the page is for the rack’s feedback cable.
3. Check **Controller CC channel 16** and **Encoder behaviour → Relative (Novation)**. That is the default for a recognized Launch Control 3 unless this browser has a saved override. The controller channel is independent of the rack’s Control Channel.

The top row covers the filter, LFO rate and oscillator mix. The bottom row adjusts both envelopes. The eight buttons select the edit target, trigger MANUAL, and step through the assigned switches. All mapped knobs and parameter buttons can be edited from the screen as well. The next hardware move continues from the value you set with the mouse.

[Complete knob and button map](docs/06-panel-controls-and-launch-control.md#candidate-16-knob-map) · [Printable A4 labels](output/pdf/MKS-70%20Launch%20Control%203%20Label%20Strips.pdf) · [Custom Mode file reference](docs/07-launch-control-3-sysex-reference.md#mks-70-custom-mode)

## Recall sounds and see Patch names

- **Recall Patch** selects an **Internal** or **Cartridge** slot from **A1–H8**. Enable **Patch Program Change** receive on the rack. Select the Flash bank on the rack if applicable.
- **Load Tone A / Load Tone B** sends the selected Tone number to the corresponding part of the current Patch. Choose a writable Tone from **1–50** or a factory Tone from **51–100**. Check the Tone number and sound on the rack after loading.
- With MIDI feedback and **SysEx APR** send enabled, Patch names appear in the browser as Patches are recalled. To populate the list in one pass, send **MIDI BULK DUMP INTERNAL** from the rack. Names are saved in the browser for the selected input and Control Channel. Use **Clear names** or send a fresh dump when changing the bank or cartridge.

## Quick checks

| Symptom | Check |
| --- | --- |
| The browser says the site can’t be reached. | Start the local server and keep its terminal open. |
| The Launch Control display reacts, but the web panel doesn’t. | Select its port under **Launch Control input**, verify USB output on the active Custom Mode, and look for `LC RX` in the MIDI log. |
| A knob only changes values around the midpoint. | Set the app’s **Encoder behaviour** to **Relative (Novation)** for the supplied preset. |
| The panel moves, but the rack doesn’t respond. | Check the interface’s output, the rack’s Control Channel and its SysEx IPR receive setting. `TX` in the MIDI log means the browser sent the message to the selected port. |

[Vecoven 3.x MIDI settings and parameter map](docs/02-mks-70-vecoven-firmware.md)

[Remote display output research and hardware observations](docs/08-mks-70-display-output-research.md)

[R8 firmware handover and porting guide for future Vecoven releases](docs/13-r8-firmware-handover.md)
