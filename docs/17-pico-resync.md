# Getting the Pico back in sync after flashing

**A saved Patch can be loaded remotely. Reading the sound as it stands, including unsaved edits, is a different operation.** On the MKS-70 with Vecoven 3.24 and our r8 display firmware, we have a verified route for the first. I found no documented MIDI request for the second.

## Available on the breadboard now

For bench work, select **Flash Pico 2 + load I-A1 test Patch (SWD)** in either VS Code workspace. This replaces unsaved rack edits. Keep the rack powered and the controls idle. Wait for **Verified I-A1** in the task terminal. A normal power-up or **Flash Pico 2 encoder navigation (SWD)** leaves the rack alone.

When it is safe to replace the current edits, press the encoder, choose **PATCH**, highlight a saved test slot and press once. The main Patch screen returns automatically. Wait for fresh Tone data before editing. This works from a fresh boot without selecting anything on the MKS-70 front panel. The encoder build can also load **TONE A** or **TONE B** individually, with the usual **CANCEL** / **LOAD** confirmation.

**Save any edits you want to keep before recalling, even if you select the same slot.** The navigation build supports [individual Tone WRITE](../firmware/pico2/README.md#tone-write). Save Patch assignments separately on the rack. Older WRITE DEMO builds cannot store edits. Resetting the Pico alone clears its local knowledge and pickup state. A subsequent recall replaces the sound in the rack’s edit buffers.

Use both MIDI directions. The bench uses control channel 3, with MIDI options 16 Patch Program Change, 21 System Exclusive and 22 SysEx APR set to ON. For individual Tone loads the rack must also receive IPR. Check the active bank before using a particular slot.

## What the rack can send

| Action | Feedback on this setup | Effect on edits |
| --- | --- | --- |
| MIDI Program Change, e.g. `C2 01` for internal A2 on channel 3 | Six native messages in order. Patch number and parameters, Tone A number and parameters, then Tone B number and parameters. | Reloads the saved Patch and its Tones. |
| Assign a saved Tone to A or B via Patch parameter `1D` or `26` | Number and full parameters for that part. | Replaces that Tone and changes the Patch assignment if different. |
| Receive a native individual parameter report (IPR) | Updates only the reported parameter(s). A MIDI edit sent to the rack need not produce an IPR in return. | Sending an IPR sets a value. It cannot safely probe an unknown value. |
| Listen for r8 display echo | Changed screen text and attributes. Repeated identical screens can be suppressed. | Passive. Display digits can represent several raw values and cannot initialise pickup reliably. |
| Receive a bulk dump (BLD) | Stored bank data. The documented procedure starts in the rack’s WRITE menu. | Useful for a library or names. Does not capture unsaved edits. |

PGR reports a number and APR carries all parameters for a Patch or Tone. The [decoder](../src/vecoven.cpp) currently extracts the Patch name and recognises both Tone snapshots. The [controller](../src/controller.cpp) uses the Tone data for the 44 controls per part. A name, a program number or a display echo alone cannot establish those values.

I found no separate request to report the active slot, read a single parameter, resend the live edit buffers or force a screen refresh in the documented protocol or the normal 3.24 SysEx receive path examined. That conclusion is specific to the firmware reviewed.

## Evidence

**Physical rack.** The [r8 capture report, section 18](08-mks-70-display-output-research.md) records the hardware trials. In the SYSEX run, `Patch_A2_1` returned six native messages. `Tone_A_41_1` and `Tone_B_49_1` each returned the corresponding two. `Cutoff_A_raw13_1` produced display feedback without a native reply. The [display investigation](gu280/README.md) covers the limits of deriving raw values from text.

**Offline same-slot trial.** Used the [MAME recall harness](../mame/recall_feedback_repro.py), the r8 ROM, recorded rack settings and the five synthetic bank records from the fixture. Sent the following commands two seconds apart, starting at emulated time 16 s. The cutoff columns are raw edit-buffer bytes at $1305 and $1340, shown in decimal. The native Tone APRs agreed with both bytes after every recall.

| Input on channel 3, in order | Cutoff A | Cutoff B | Native messages | Display frames |
| --- | ---: | ---: | ---: | ---: |
| Load A2, `C2 01` | 89 | 65 | 6 | 1 |
| Repeat A2 unchanged, `C2 01` | 89 | 65 | 6 | 0 |
| Set A cutoff, `F0 41 36 02 24 20 01 22 25 F7` | 37 | 65 | 0 | 2 |
| Set B cutoff, `F0 41 36 02 24 20 02 22 55 F7` | 37 | 85 | 0 | 2 |
| Repeat A2 after edits, `C2 01` | 89 | 65 | 6 | 1 |
| Load A1, `C2 00` | 42 | 65 | 6 | 1 |
| Load A2 again, `C2 01` | 89 | 65 | 6 | 1 |

The unchanged repeat shows why a display frame must never be required for success. The edited repeat shows why blindly recalling the last slot on startup risks losing work. This same-slot experiment used synthetic sounds in the emulator only.

The original 3.24 and [r8](13-r8-firmware-handover.md) receive code matched byte for byte over `$DC78–$DDFF`. The operation selector at `$DC88` and dispatch table at `$DCFE` handle the familiar `34–37` family. The three ordinary PGR entries point to an immediate return at `$DD3E`. Sending a number report back is not a documented query.

See the [Vecoven manual, pp. 44 and 51–56](https://www.vecoven.com/superjx/downloads/files/JX_10_MANUAL_V3.21.pdf#page=51) and [release notes through 3.24](https://www.vecoven.com/superjx/superjx/release.html).

## Stage 1 · Implemented and verified on the bench

The new task depends on the existing build, flash, verify and reset task. Only then does [the SWD tool](../firmware/pico2/midi_debug.py) wait for the navigation firmware’s ready signature and issue a fixed I-A1 command. [The firmware](../firmware/pico2/midi_debug.cpp) accepts it in the first ten seconds on an idle link with no previous command or logged message. It invalidates old values and sends one Program Change on channel 3. No startup preference is stored.

The Pico checks the six ordered native replies and stops after three seconds if any are missing. An intervening recall or receive error interrupts the transaction. The host checks the trace, Patch number and received cutoff values against the live controller state. A receive error recorded before the transaction is reported separately. No automatic retry is made. If the rack suppresses its display echo, the OLED can show **I-A1 / TONE DATA IN** using the confirmed native replies.

**Physical test.** The first flash stopped before sending MIDI because of a pre-existing UART error. After separating startup errors from transaction errors, the corrected build verified and [the SWD trace](pico-swd-ia1.txt) showed a single `C2 00` at 142 ms after boot. Both Tone snapshots were in by 302 ms, 160 ms after the request. The r8 display echo followed at 321 ms. There were zero receive errors on this run.

| I-A1 · ELECTRIC PIANO 1 | Slot | Raw cutoff |
| --- | ---: | ---: |
| Tone A · PIANO 4 | 083 | 44 |
| Tone B · HARMO1 | 039 | 68 |

## Stage 2 · Read-only sync

[Track the read-only request on Trello](https://trello.com/c/jVpj73Aq). First prove offline that the rack can transmit the live Patch and both Tone buffers without reloading, writing memory, clearing edit flags or interrupting notes. Test with unsaved edits and with the same display text before and after. Keep this separate from the bench shortcut.
