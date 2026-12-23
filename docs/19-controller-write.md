# Controller WRITE on unmodified Vecoven 3.24

**Implemented in the Pico navigation build** · [Operating instructions](../firmware/pico2/README.md#tone-write) · [Implementation card](https://trello.com/c/hasmQIK5)

Individual Tone A and B writes support internal slots 001–050. The controller always verifies by loading the destination into the chosen part. There is no send-only mode. Patch, linked Voice and cartridge writes remain proposals. The browser retains its demo. The bench Pico was flashed with the [Option B navigation build](16-controller-design-style.md#encoder-menus) on 23 December 2026. The [first physical rack trial](#physical-tone-write-trial) covered both memory protection settings.

## Implementation and validation

The [controller](../src/controller.cpp) retains 59 raw bytes per part from APR and updates those bytes from native IPR and successfully transmitted edits. The [menu](../firmware/pico2/navigation.cpp) requires a matched number and snapshot for the chosen source. A preset can be copied into user memory. A live slot number, cache entry or individual edit alone cannot enable writing.

The [transaction](../firmware/pico2/tone_write.hpp) freezes the working Tone, original assignment and separate destination. For a single Tone the intended payload and pre-write data are identical. The other part and Patch settings stay in place. Only explicit confirmation constructs a 69-byte internal BLD. After a 250 ms settling interval, a Patch IPR at `1D` or `26` requests the destination. Each recall allows three seconds for an ordered, matching PGR and 67-byte APR. Private display frames and MIDI real-time bytes do not count towards verification.

Provisional reports stay outside the normal recall handler. A complete match commits the slot, learned name and confirmed controls, clearing only that part’s badge. On a content mismatch the controller waits 250 ms, reselects the source when needed and requires its matching pair before sending the 67-byte working APR. It treats replayed controls as sent and keeps the edit reminder active. The firmware cannot confirm that the live replay reached the rack. Missing, late or conflicting replies retain a RAM copy and require an explicit decision. A link error can invalidate pickup on both parts.

![Encoder WRITE screens rendered from 128 × 64 firmware frames at triple size](../output/images/oled-128x64/menu-review/firmware-write.png)

### Physical Tone WRITE trial

The operator tested controller-initiated Tone WRITE on the MKS-70 with memory protection on and off.

| Memory protection | Observed result |
| --- | --- |
| ON | The controller reported a write exception and SAVE NOT VERIFIED. The edited value returned on the controller. The operator checked the same parameter on the rack and confirmed that the modified value had returned there too. The controller badge kept flashing. |
| OFF | The controller reported VERIFIED. The edit indicators stopped flashing on both the controller and the rack. |

**Automatic recovery after a mismatch passed.** With protection on, the controller received a complete reply with different contents and replayed the working edit. The operator independently confirmed the value on the rack.

**Manual recovery after loss of MIDI feedback passed on Tone A.** With the return cable disconnected, the controller displayed UNVERIFIED. The operator reconnected the cable from MKS-70 MIDI OUT to controller MIDI IN and selected RESTORE. The edited value returned on both the Pico and the MKS-70. The A badge kept flashing, correctly marking the live edit as unsaved.

Both trials checked the live parameter on the rack. The controller itself can confirm transmission of the replay only. RESTORE does not repeat the storage command or resolve whether the original write succeeded. Conflicting replies remain a separate hardware test.

With protection off, VERIFIED requires the expected part and destination followed by a matching 59-byte Tone snapshot. This establishes immediate readback.

**Follow-up trials.** The operator recalled a different Patch, then explicitly selected the saved Tone and confirmed the edited values were present. The operator also reported that writing to a different slot passed. The tested part and slots were not recorded. Selecting the Tone manually checks stored Tone data. Persistence of a saved Patch assignment and retention across a bank change or power cycle remain separate checks.

### Host and emulator validation on 23 December 2026

- [Navigation host tests](../test/pico_navigation_test.cpp) exercise all 50 destinations for each part, retention of unmapped data, sent edits, confirmation, cancellation, wrong and missing feedback, truncated frames, timeout, manual recovery and discard. They also cover a second failure during assignment recovery.
- Isolated MAME runs used the unmodified Vecoven 3.24 and R8 applications with a local copy of the 50 captured user Tones and a synthetic I-A2 pointing to A049 and B041. A host build of the encoder workflow generated the output frames. A second pass fed emulator replies into the host and checked the same command sequence. For error cases the test deliberately changed the BLD channel only, leaving the recall correctly addressed.
- Both applications passed the six cases below. After every case all 50 stored Tones and 64 stored Patches matched the expected bank, both live Tone buffers matched the intended sound, and the assignments and Tone edit flags agreed. These file-based runs did not measure physical DIN timing, protection, Flash persistence or audible behaviour.

| Source → destination | Emulated outcome | Controller response |
| --- | --- | --- |
| A049 → 049 | Accepted | Verified A, B remained edited |
| B041 → 050 | Accepted | Verified B, A remained edited |
| A049 → 039 | Ignored | Reselected 049, replayed A |
| B041 → 041 | Ignored | Replayed B in place |
| A049 → 040 | Accepted | Verified A, B remained edited |
| B041 → 039 | Ignored | Reselected 041, replayed B |

## When the rack and controller disagree

Use one editor at a time. After a front-panel change, assume the Pico can be out of sync until the next deliberate Patch recall with complete feedback. It will still use valid native messages as they arrive. A flashing A or B means the controller saw an edit since recall. A steady badge gives no guarantee that the sound is saved. Keep R8 optional and leave save detection out of the display parser.

**Preserve wanted edits first.** Recall replaces both live Tones. It refreshes the current Patch and its parts, leaving unrelated browser entries alone. If you saved a Tone to another slot, assign it to the Patch and save that Patch too if you want it back on recall.

On the physical R8 rack, WRITE TONE-A to I-01 produced six display frames in the Pico’s SysEx log. The rack cleared its A edit indication and kept B flashing. I-A1 still pointed to A083 and B039. The log records complete SysEx only. A separate stock 3.24 emulator trial observed zero outgoing MIDI bytes for panel Tone writes. That explains why the controller can miss a rack save.

## What MIDI can do

The [Vecoven 3.x manual, pp. 34–35](https://www.vecoven.com/superjx/downloads/files/JX_10_MANUAL_V3.23.pdf#page=34) describes separate front-panel operations for one Tone, a Patch, or the whole Voice. The [MIDI chapter, pp. 51–56](https://www.vecoven.com/superjx/downloads/files/JX_10_MANUAL_V3.23.pdf#page=51) and [3.24 receiver review](17-pico-resync.md) reveal no documented command to commit the rack’s current edit buffer to a chosen slot, trigger WRITE VOICE, or query an arbitrary stored slot without loading it. The usable route is to supply the complete replacement record.

| Message | Controller use |
| --- | --- |
| PGR `34` and APR `35` | Learn the number and parameters on recall. The Pico needs these in pairs. Replaying a number report does not request a save. |
| IPR `36` | Change a live parameter or assign a stored Tone to A or B. Assignment replaces that live part. |
| Tone BLD `37`, level `20` | One internal user Tone, 59 seven-bit data bytes, 69 bytes total. Wire index 0–49 maps to 001–050. Presets 051–100 can be sources only. |
| Patch BLD `37`, level `30` | One internal Patch, 48 packed bytes transmitted as 96 high/low nibbles, 106 bytes total. Index 0–63 maps to I-A1 through I-H8. Includes Tone references. Saving it alone leaves stored Tone data unchanged. |

For BLD the group identifies **memory**. Group 1 targets internal memory regardless of which part supplied the Tone. Group 2 means cartridge and is outside this proposal. The [BLD tables](https://www.vecoven.com/superjx/downloads/files/JX_10_MANUAL_V3.23.pdf#page=56) describe the dump format. The [Vecoven FAQ](https://www.vecoven.com/superjx/superjx/faq.html) confirms automatic loading with matching control channel, SysEx receive enabled and memory unprotected. A single valid record can overwrite a slot immediately. Keep protection on outside an intentional write.

On Flash systems, the destination is the current internal bank. A modified bank is copied back to flash when changing banks, according to [Vecoven’s Flash guide](https://www.vecoven.com/superjx/downloads/files/SuperJX-flash.pdf#page=3). Never switch banks automatically to force a save. A successful same-bank readback establishes the current contents only.

## Original design options

### 1. Write one Tone first

1. Choose **WRITE → TONE A** or **TONE B**. Even in BOTH mode, select one source explicitly. Browse 001–050 silently. Show the source name and slot, then the destination number and existing name. Mark uncertain names as unknown. Never assume an unnamed slot is free.
2. Review the overwrite. Show which other Patches reference the destination when a current full bank is available. Otherwise warn that usage is unknown. Start on **CANCEL**. Turn to **OVERWRITE** and press to send one record. BACK, timeout, a changed source or a new recall cancels before transmission.
3. Offer **WRITE + VERIFY** once the recovery checks below are in place. Explain that verification loads the destination into the selected part. A new destination changes the live Patch link. If the player wants a copy without changing the current sound, a send-only operation can promise **SENT** at most. Never retry a memory write automatically.

**Example.** Copy edited A083 to 001 and I-A1 still uses 083. Loading 001 into A lets you audition it. Saving the updated Patch is a separate operation. Overwriting a shared 001 can also change other Patches on their next recall.

This option needs one well-defined payload and leaves B alone. Its cost is a separate assignment and Patch save when creating a new sound.

### 2. Save a linked Patch

Choose **WRITE → SAVE PATCH AS**, a Patch destination, then **KEEP LINK** or **SAVE COPY** per part. Show the resulting A/B links and every overwrite together. Warn that KEEP LINK discards that part’s live edits on recall. Reject two different sounds aimed at one Tone slot. If both parts keep their links, this reduces to a Patch-only write.

Write and verify changed Tones individually before sending the Patch that points to them. Then recall and check the destination Patch and both parts. Include recall in the confirmation because it replaces both live parts. Block a Patch-only verification if it could discard unrelated unsaved Tone edits until those edits can be reliably protected. Keep a separate record of which destinations matched.

This would let a player return to the complete sound with one Patch recall. It can overwrite three records and requires reliable Patch packing, current bank knowledge and recovery after interruption.

## Proposed WRITE + VERIFY recovery

**Protect the working sound before the first write.** Keep two separate copies on the Pico. One holds the original live Patch, assignments, A and B, slot identities and edit flags immediately before WRITE. The other holds the intended destination records and expected recall data, including new links for Save As. Keep these separate from incoming verification messages. Finish pending edits first. Block the operation with incomplete source data. A RAM copy only protects the current powered session.

| Result | Proposed behaviour |
| --- | --- |
| Correct destination and complete match | Show **VERIFIED** for that record. Clear only the corresponding edit reminder. Preserve unrelated edits. A new live Tone assignment can still require saving the Patch. |
| Correct destination, complete but different data | Show **WRITE MISMATCH**. Stop further writes. Restore the working sound once through edit messages while the expected session and route remain intact. Keep the snapshot and mark affected edits unsaved. |
| Missing, malformed, late, conflicting or wrong-slot feedback | Show **UNVERIFIED**. Stop and retain the snapshot. Offer **RESTORE EDITS** after the user checks the bank, selection and connection. No blind replay or repeat write. |
| Earlier records verified before a later failure | Show **PARTIAL SAVE** with the verified and uncertain slots. Recover the working sound separately. Restoring an edit buffer cannot undo stored changes. |

Require a fresh matching number and parameter pair for the selected Tone, or all six ordered reports for a Patch. Compare every expected published field in its recall format, including names and assignments. A 48-byte packed Patch must be converted to the expected 53-byte report. Check undisclosed storage fields separately by bulk dump. A match verifies what this bank recalls, with no assurance about persistence across Flash bank changes.

**Replay order matters.** For a failed Tone copy, restore the original assignment if it changed, then send the original working Tone as a full APR (`35`). Leave the other part alone. For a failed Patch Save As, reselect the original Patch when needed and check its identity. Restore the working Patch APR first, then the A and B APRs. Restoring Patch links alone left both Tone buffers unchanged in testing. Use individual edits (`36`) only against a known matching base. Never send another storage record (`37`) as part of recovery.

Keep the recovery copy until the player accepts the result or explicitly discards it. Hold the normal recall-driven badge resets during verification. After recovery show **EDITS SENT** and retain the affected reminders. The Pico cannot inspect the rack’s RAM to prove that recovery was accepted. Resolve unexpected feedback by stopping. Do not infer success from R8, a timer, or silence.

### Recovery trials on stock 3.24

[Measured states](controller-recovery-trials.csv) from two extra isolated MAME runs using the same fixture below. The sequences were scripted with known faults. They test the rack’s response to each step. A Pico state machine, physical transfer timing and audible behaviour remain untested.

- Starting at synthetic I-A2, set balance to 83, A049 cutoff to 80 and B041 cutoff to 96. Deliberately address storage messages to the wrong channel. After failed same-slot and different-slot Tone and Patch writes, recall exposed the old data. Re-selecting the source when needed and replaying the edits restored all 67 live Patch bytes, both 59-byte Tone buffers and the edit flags (`0E`). All stored records stayed unchanged.
- Deliberately store different data in the correct slots. The Tone APR restored A while preserving B. For the Patch, replaying Patch, A and B APRs in order restored the same three live buffers and flags without touching the incorrect stored records. The wrong records remained in memory. A separate partial save verified A, failed B, then recovered B alone. A remained verified.
- Successful control writes returned the expected full APRs and cleared the corresponding flags. The first run used a synthetic zero at Tone offset `0A` which the rack reported as `30` hex. The CSV compares raw emulator RAM to its pre-write state, so these two raw comparisons differ even when the actual MIDI replies match. The second run started with `30` and all three RAM comparisons matched. Only apply verified format conversions.

## What the original storage trials proved

Two isolated MAME runs used the unmodified 3.24 application, [channel 3 settings and synthetic bank fixture](../mame/recall_feedback_repro.py), [record builders](../mame/functional_test.py) and [external MIDI routing model](../mame/module_route.py). Input came from a temporary MIDI file. Every received byte matched the fixture. The setup cleared the synthetic bank’s modified flag before measurement. We compared all 50 stored Tones and 64 Patches before and after each step, plus the live buffers and [edit flags](gu280/README.md#5-edit-buffers-focus-and-modified-indicators).

| Trial | Result |
| --- | --- |
| Save a copy to 040, overwrite active 049, overwrite current I-A2 and later write I-A3 | Each BLD replaced exactly its intended record. Live Patch and both Tone buffers stayed unchanged. The bank flag became `80`. The A/B edit bits stayed `06` until recall. |
| Send 040 on channel 1 to the channel 3 setup | No stored change and zero outgoing bytes. Correctly addressed writes were equally silent. |
| Save A to 040, B to 042, then I-A2 pointing to both | Recalling the same I-A2 returned six native messages, 225 bytes. Both 59-byte Tone payloads matched the intended data, including cutoff 80 and 96. Edit bits cleared on recall. |
| Request an internal dump with the [simulated panel](../mame/stress_test.lua) | All 114 records arrived. The two new Tones and linked Patch matched their three transmitted BLD frames byte for byte. |

The [trial log](controller-write-trials.csv) shows sampled state and MIDI byte counts per indicated second. The deliberately spaced sends establish feasibility only. Those original emulator trials excluded physical writes, the protection switch, Flash bank changes, power cycles and interrupted hardware transfers.

## Remaining validation and future Patch work

- **Check unusual name bytes.** The first synthetic Tone returned `30` hex at offset `0A` for a stored zero, consistent with the [existing dump test](../mame/stress_test.py). The current implementation starts with the rack's APR and compares all bytes strictly. A transformation can cause a conservative mismatch.
- **Preserve Patch fields.** A 53-byte APR cannot be forwarded as a 48-byte stored Patch. The [replay helper](../mame/route_replay.py) fills unreported fields with zero. Start from a verified original packed record, change only understood fields and prove round trips across real bank data.
- **Validate the bank and backup.** Confirm the active bank with the user. The name cache has no reliable bank identity. [Two physical Compatibility 1 dumps](18-patch-tone-names.md#physical-compatibility-1-trial--23-december-2026) matched across all 10,234 bytes. Use that setting for fresh captures and return to the prior setting for editing. Recovery from a backup remains untested. Cumulative name coverage cannot certify a backup.
- **Prove recovery.** Test cancellation, bad channels, protection, interrupted records and restoration in emulation. Then use one explicitly authorised expendable internal Tone, compare an independent dump, restore it and verify again. Check Flash persistence separately before offering the feature to other owners.
