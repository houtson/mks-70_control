# R8 display transmission and note priority

See the [r8 rack procedure](12-r8-rack-test.md) for the application upload, recovery and two separate live tests. **R8 is a potential candidate.** Both tests passed and Paul reported no hanging notes or noticeable delays. See the [firmware handover for future Vecoven releases](13-r8-firmware-handover.md).

**Experimental application for the MKS-70 Flash 3.24.** R8 pauses a private transmission on the internal assigner link. It sends the note to the sound boards, then resumes the same external message at its next unsent byte. There is no protocol change, timeout, new RAM allocation, per-byte hook or interrupt-vector change. The [r7 protected note claim and sparse scanner](10-r7-note-release.md) and [r6 destination selection](09-display-routing-audit.md) remain in use.

## What the link permits

The [two reference module ROMs](../mame/module_route.py) consume F1 at `$2015`, F9 at `$201E` and F4 at `$200C`. These select a board or both boards and clear external routing. F5 at `$2027` restores MIDI Out. The data path at `$2041` uses the current selection with a separate clock exception. A private F0 can therefore reach DIN, followed by a **gap** while the board processors receive their own commands, followed by the remainder and one F7. Inserting ordinary note status bytes into SysEx at the external DIN connection would corrupt the message.

The driver’s MIDI Out UART decodes the internal assigner stream. The edge and takeover tests compare every raw UART byte with the assigner transmit register, then independently apply module selection and decode the external SysEx. A second check allows interruptions only inside a private message, keeps the board commands for the gate comparison and rejects an incomplete resume. Neither model emulates the installed module's queue depth, the physical interface's timeout behaviour, actual audio nor the VFD controller.

## How r8 works

* **Send and tag.** The unchanged eligibility policy starts a fresh display only with an idle ring. At `$E42D` the sender selects F5 through the native `$DF28` interface. At `$E520` it publishes ownership after queuing F7. Native `$D8` is normally zero or a board selector F1/F4/F9. A positive value is distinct from all four and cannot match a board selector at `$DF17`. A new native destination replaces the tag. The additional check against the saved write pointer protects against intervening enqueues. The native LED code at `$D6F3/$D717` follows board selection.
* **Eligibility.** The foreground scanner entry at `$D302` checks whether a message is paused, then checks the signed tag. If eligible, `$E540` compares write `$90` with the snapshot cursor `$162F–1630` and checks free space `$94–95`. A full ring has zero free. An empty ring has 335 free. The first tag is 1Bh, the low byte of 335 − 52. Resumed transmissions use their own threshold. Until F5 has reached the transmitter, the count is too low. If only F7 remains the ordinary scan wins without changing the queue.
* **Pause.** At `$E558` SEI protects a final free-count sample, disabling the ring transmit interrupt, setting read `$92` to write `$90` and restoring the empty count. CLI follows at `$E569`. Bytes already handed to the UART remain untouched. Only a verified private suffix is removed. The low free byte minus 1Bh gives the next external byte index. R8 keeps that low byte in the spent cursor, sets hold `$162D` to 82h and invalidates the destination cache. The original r7 scanner runs with interrupts enabled except for its existing protected claim. No copying occurs before the note.
* **During the pause.** `$E630` calls the same scanner. If the first table alone was posted again during its scan, the routine claims that request under a short mask and permits one further pass. The second table already has a native loop at `$D2E6`. A waiting second table, bit 2 selecting the other table, or non-zero `$12D2` excludes the extra pass. It cannot loop here. The r7 Tone A edit check at `$9D19` is unchanged. The interrupted snapshot remains immutable even if the VFD changes.
* **Resume.** The existing foreground tick routes negative hold values to `$E590`. It still calls `$A8E0`. It skips the load loop, checks pending notes, native display and MIDI activity, edits, D5 and queue space. Two eligible observations are needed. Activity resets the count, and the special load path skips observation. Persistent traffic may leave the message open indefinitely. `$E5DA` invalidates the cache, sends F5 through `$DF2B` and re-enters the existing sender for the next header byte, channel, command or payload. Payload begins at external index 8. The original cached channel, glyphs and attributes are used. The usual 14-tick hold then applies. Further changes await the next eligible capture.
* **Other external traffic.** Native `$DF28` now branches through `$E610`. A pending suffix must be closed before the next native external message. This path completes the already started message, then performs the native cache clear and selection. It never starts a fresh display. The native real-time paths for F8 and FA/FC at `$D5BF` and `$DF2F` remain untouched. A subsequent native selection or queued non-display traffic can still delay a note. Turning SEND off cannot retract bytes already sent. The ordinary SEND guard resumes after completion.

The [generator](../firmware_patch/display_echo.py) keeps the two display entry hooks, 335-byte ring, r7 note code at `$E480–E4E7` and `$E500–E51A`, native receive handler and shared queue producer/consumer. The code uses no added timer or main-loop poll.

## Why this version

| Approach | Cost or observed limitation |
| --- | --- |
| r7 full-frame FIFO | 53 internal bytes occupy 16.96 ms at 31.25 kbit/s. A later gate sits behind the outstanding bytes. |
| Delaying the start further | No way to predict a note arriving after F0. |
| Cutting a message short or adding independent short packets | A partial display or a changed controller protocol. |
| Checking every outgoing byte in the ISR | Permanent work on the shared serial path and more interrupt latency. Excluded by the design constraints. |
| Immediate suffix requeue after each scan | At +43 ms with a 6 ms note-pair period this required 30 interruptions and delivered 236 starts against r7's 240. Rejected. |
| Single pause without an extra scan | Restored all 6 ms pairs. Across the 16 start offsets at 2 ms it produced 880 board starts against r7's 938. At 4 ms it produced 3,204 against 3,226. Rejected. |
| Single pause and bounded repeat | No scan change outside suspended traffic apart from the entry checks. Earlier guard orderings shifted the functional Tone B checkpoint or reduced running-status starts. The chosen ordering checks pause first. |

The comparison establishes a low-cost implementation for these fixtures. It does not establish an absolute optimum across all possible patches.

### Processor and memory cost

The cycle estimates use the same MAME 63701 instruction table and 2 MHz E clock as the [r7 audit](10-r7-note-release.md). They exclude interrupt response time unless stated.

* Ordinary scanner entry adds 13 cycles (6.5 µs) per requested table to r7, zero per empty main-loop pass. The 825-cycle empty scan still compares with 3,854 cycles in stock. The native F5 selection adds 13 cycles when there is no pause. The tick adds three cycles when the hold is non-zero, with no added instructions on the zero-hold path. Fresh publication costs about 34 additional cycles. No per-byte producer, receive or transmit ISR work is added.
* The pause critical sequence is approximately 27 cycles (13.5 µs) once per actual cut. The conditional extra request claim takes at most 18 cycles (9 µs) while paused. The existing 11-cycle note claim is unchanged. Saving X costs two stack bytes before the scan. A paused call adds a return address during the first scan. Native completion can add nine stack bytes over the normal selector path including the nested return, saved registers and producer call. Stack observations are bounds for the exercised cases only.
* The suspended frame incurs no snapshot comparison or copy while busy. Resumption re-enqueues only F5 and the unsent bytes. This is a one-off cost per pause. A further note can interrupt the resumed message. The original 49-byte reservation, exact snapshot, native ring wrap limits and 335 usable entries remain unchanged.

In the zero-offset stress window the taps counted 155 scans, 300 occupied slots and 51 edit hand-offs. The scanner and edit path model gives 171,194 cycles plus one tagged slow-path check. The r7 fixture measured 166,676 and stock 398,743. The calculation excludes callback bodies and interrupts. On the r4D replay, r8 saw 136,031 main-loop display visits and 12,600 ticks. Wrapper counts were 1,047,707 guard cycles, 2,719 duplicate and 178,803 sending. The display cost remains about 0.77% under the r7 accounting. For actual collisions the measured resume-to-restore intervals were 1,102–3,766 cycles including any interrupts in these windows. No evidence supports paying that cost on each note during a burst.

## Results before packaging

### Notes overlapping a private frame

The [edge fixture](../mame/priority_regression.py) varied the time after an edit from 23 to 38 ms. The measurements run from the final input byte read at RDR to the board command status written to TDR. Each note or release produces a command on each of the two boards. The test checks order, pitch, velocity, final gate state, independently decoded serial output and display bytes against the snapshot at F0. The [576 observations](display-priority-edges-r8.csv) include stock and non-overlapping events. Only actual overlaps are summarised here. Their counts change with the firmware phase.

| Event | r7 overlaps | r8 overlaps | r7 first board median / worst ms | r8 first board median / worst ms | r8 second board worst ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Single start | 9 | 9 | 8.999 / 15.010 | 0.935 / 1.471 | 2.751 |
| Single release | 10 | 9 | 9.319 / 15.174 | 1.032 / 1.471 | 2.695 |
| Four-note chords | 37 | 40 | 9.885 / 16.902 | 1.951 / 3.110 | 4.391 |

All 58 overlapping r8 events reached the first board before F7. None of the 56 r7 overlaps did. The three fixtures each produced the same complete ordered gate sequence across versions, 384 board commands in total per version. In the older 20–95 ms fixture the +25 ms example went from 14.94 to 1.69 ms (stock 1.59). The +20 ms test still includes unrelated native work. Across the entire older fixture the worst r8 delay to either board was 34.151 ms versus 33.884 in r7 and 33.958 in stock. This change targets private FIFO blocking only. These are assigner timings, with no acoustic latency measurement.

**Native takeover.** In a separate test a note, release and Patch recall followed the edit. R8 sent private F0 at 15.341847 s. Board starts occurred at 15.348351 and 15.349583 and releases at 15.352877 and 15.354095. The native selector finished the interrupted frame at 15.444079 before the first Roland F0 at 15.444720. All six native replies matched. The first Roland F0 was about 5.34 ms later than r7 and 10.34 ms later than stock. A simultaneous external message has to share DIN with the pending suffix. R8 gives internal notes priority but cannot guarantee unchanged native response timing.

### Sustained notes starting mid-frame

The [144 runs](display-priority-bursts-r8.csv) sent 120 note pairs across four pitches per run, starting at offsets 42–57 ms after an edit. The first event overlapped a display at all 16 r8 offsets in each set. The full UART decoder ran on the edge and takeover fixtures. The larger burst sweep checks the assigner stream and module routing directly. No r7 or r8 gate remained active after recovery.

| Period per pair | Stock starts / releases | r7 starts / releases | r8 starts / releases | Longest r8 display frame |
| --- | ---: | ---: | ---: | ---: |
| 2 ms | 818 / 614 | 938 / 936 | 1,154 / 1,154 | 284.696 ms |
| 4 ms | 2,610 / 266 | 3,226 / 3,226 | 3,652 / 3,652 | 618.777 ms |
| 6 ms | 3,636 / 2,540 | 3,840 / 3,840 | 3,840 / 3,840 | 760.711 ms |

The dual fixture requires about 16 internal bytes per complete pair including alternating selectors, or 5.12 ms at line rate. The 2 and 4 ms cases demand more sustained output bandwidth than available. Native pending bytes can be superseded before claim. The totals conceal a deficit at +57 ms. R8 delivered 60 starts versus r7's 64 and stock's 62 at 2 ms, and 204 versus r7's 212 and stock's 170 at 4 ms. The first note reached RDR at 15.3579935, just 134 µs before the private F7 at 15.3581275. The frame finished without a pause and the first gate followed the input in under 0.86 ms. This does not explain every later coalesced transition. Do not infer identical note behaviour under saturation.

### Other regression checks

* The [21-offset mixed sweep](display-voice-phase-r8.csv) found zero residual gates, zero changed values at protected clears and no new display starts inside the bursts. Stock had nine offsets with open gates. R8 produced 5,938 starts and 5,980 releases against r7's 5,946 and 5,988. No offset had fewer than stock by board, gate type, pitch and velocity. One held note on each board predates each counting window.
* Both CoreMIDI timelines received 525 bytes including setup, returned all 54 native frames exactly and routed all 24 display frames to F5. Artificial dirty suppression yielded six. All 21 hardware menu settings matched. See [the original replay assumptions](09-display-routing-audit.md). The smoke fixture verified eight displays, 22 input bytes, characters, flashing attributes, no duplicates, SEND off/on and rapid edits.
* Functional testing reproduced 42 native replies, the original Tone B checkpoint, 80/80 settled edits and the same 78/80 immediate recall result as stock. Bank stress at zero and +7 ms received all 19,346 bytes, retained all 64 Patches and 50 Tones, reproduced 114 dump records and matched 222 native SysEx messages. Both runs produced 48 correct displays, 79 wraps and a drained ring with at least 24/335 free. The lowest non-initialisation stack-area write was $17E2 in stress and $17E3 on replay. Worst-case stack depth is unproven.
* Full-rate edits were 203/320 and 201/320 against stock's 200/320. At +19 ms in the wider sweep r8 applied 201 against stock's 202. The original bulk-time limit of 2/160 remained. Final values matched. Paced traffic delivered 80/80 edits and 80 starts and releases across the boards on both runs.
* **Strict running-status comparison returned 2.** Stock produced 62 starts and 56 releases against r8's 150 and 84. There were 116 additional commands and no stock-only counts. The separate [claim check](../mame/note_release_regression.py) matched all 138 commands during the flood to the ordered claim sequence. Of 280 transitions, 137 were claimed and 143 superseded. No unsolicited private message started in the flood. The comparison remains qualified.
* Thirty emulated minutes delivered 138,052 bytes, 4,320 note pairs and matching 8,640 starts and 8,640 releases per version. Counts matched by pitch, board, velocity and cycle. No lingering gates, queue error or bank change appeared. The six native SysEx frames and real-time handling matched. Raw SCI ordering differed, including 21,478 board selectors against 21,502 stock. R8 sent 2,165 display frames.
* The [instruction tests](../firmware_patch/test_note_priority.py) cover 54 cut positions at four ring origins, repeated notes and interruptions, native selection, a final ISR between queue checks, pointer ownership, second-table and timed-mode exclusions, and indefinite deferral. All 21 host tests passed.

## Identity and reproduction

The local ignored file is `firmware_patch/mks70_324_display_echo_r8_EXPERIMENTAL_UNVALIDATED.syx`. The original application, boot reference, r4, r4D, r6 and r7 hashes matched their [existing manifests](10-r7-note-release.md#package-and-reproduction). No hardware I/O took place.

| Item | Verified value |
| --- | --- |
| Raw ROM SHA-256 before packaging and after decoding | `18d835d66099c8b72cd1cdf1b43e6cb68813750582b569934760a988e3720bcb` |
| SysEx SHA-256 | `d90e372c9637c7db76c5edc3ec7ed2272d8ca1708f1e9f8766947f1b708fd925` |
| Format | 39,736 bytes, 826 canonical checksummed data blocks, eight erases, pages 08–0F only. No boot commit. |
| Changes relative to r7 | Confined to `$D302–D313`, `$DF28–DF2A`, `$E340–E47B`, `$E520–E650` and `$FFEA–FFEB`. CRC word BC DE, residue 0000. Unchanged version and vectors. |

Use the local patched MAME, supplied ROMs, captures and r7 package. The harness regenerates the pinned raw image and verifies the saved r8 package if present. The final command in the first group intentionally reports differences in the saturated comparison.

```sh
python3 -B -m unittest discover -s firmware_patch -p 'test*.py'
python3 -B mame/smoke_test.py --mode echo --r8-preview --midi-port-test
python3 -B mame/recall_feedback_repro.py --modes r8 --hardware-settings
python3 -B mame/route_replay.py --versions r8 --capture r4
python3 -B mame/route_replay.py --versions r8 --capture r4D --dirty-control
python3 -B mame/functional_test.py --scheduler r8
python3 -B mame/stress_test.py --scheduler r8 --audit
python3 -B mame/stress_test.py --scheduler r8 --audit --full-rate-offset-ms 7
python3 -B mame/voice_phase.py --versions stock r8
python3 -B mame/note_release_regression.py --revision r8
python3 -B mame/priority_regression.py --bursts
python3 -B mame/endurance_test.py --revision r8 --seconds 1800 --parallel --log-dir mame/local/audit/r8
python3 -B mame/endurance_test.py --revision r8 --seconds 10 --running-flood --parallel
```

A fresh rebuild matched byte for byte. The saved package passed the serial smoke test.

```sh
candidate=firmware_patch/mks70_324_display_echo_r8_EXPERIMENTAL_UNVALIDATED.syx
scratch=$(mktemp -d)
python3 -B firmware_patch/display_echo.py --build --revision 8 --output "$scratch/rebuilt.syx"
cmp "$candidate" "$scratch/rebuilt.syx"
python3 -B mame/smoke_test.py --mode echo --echo-syx "$candidate" --midi-port-test
```

## Hardware decision

Keep r8 for research until the actual modules, interface and controller have been checked. The most important new risk is **a long gap between bytes of the same external SysEx**. The longest observed duration was about 761 ms and there is deliberately no deadline. A receiver which discards that message may miss a screen until the next change or SEND resynchronisation. The [stage 2 hardware capture](08-mks-70-display-output-research.md#19-r8-note-priority-capture) preserved a 102.9 ms message with an 87.1 ms packet gap on UM-ONE and CoreMIDI. Longer gaps and the web controller remain untested.

1. Follow the [existing recovery and backup procedure](09-display-routing-audit.md#controlled-hardware-validation). Installation is a separate owner decision. Use expendable edit buffers, low monitoring levels and a known-good stock reference.
2. If authorised, compare the original isolated recall sequence, then record MIDI and audio synchronously for spaced notes and releases at both SEND settings. Time relative to the final received MIDI data byte. Check dual, split, sustain and arpeggiated operation before increasing traffic.
3. Sweep 23–38 ms after a cutoff edit for notes, releases and chords. Repeat with a Patch request while a frame is paused. Require a single complete 52-byte private message with correct glyphs and indicators, followed by the native messages. No internal board status or selector should appear at DIN.
4. Increase to short paced runs with recovery gaps. Compare the raw DIN capture with CoreMIDI and the controller, especially across gaps of hundreds of milliseconds. Verify the latest screen after genuine idle. Stop on a missing release, new note loss, unacceptable delay, partial frame, native mismatch, corruption or panel anomaly. Avoid destructive loads on the working rack.
