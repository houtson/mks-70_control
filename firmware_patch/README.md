# Experimental MKS-70 3.24 display echo

**Revision 4 is the current experimental application:** `mks70_324_display_echo_r4_EXPERIMENTAL.syx`. It retains r3's deduplication, queue guard and SEND/OFF–ON resynchronisation, and adds the tested quiet-input scheduler. Older experimental copies are retained only for regression and comparison; use r4 for the next bench test. No forced display-update timeout is added: the remote screen is deliberately lower priority than MIDI activity.

**Not hardware-tested. Do not install on a working instrument until the patch has been bench-validated.** This is a locally generated modification to the user's copy of the MKS-70 3.24 Flash application, not a Vecoven release. Never use it on a JX-10, with 4.x/PWM firmware, or as a bootloader update. Keep the original application and a complete patch/tone/bank backup. The utility does not transmit MIDI or program hardware.

## Reverse-engineering findings

Addresses below are 63B01 CPU addresses in the application ROM (0x8000–0xffff). They are specific to the exact input SHA-256 pinned in the script.

- The display's 32 desired character bytes are at 0x1200–0x121f, with a last-output comparison buffer at 0x1220–0x123f. The parallel attribute buffer is at 0x1240–0x125f and its comparison buffer at 0x1260–0x127f. The display routines at 0x804a (original display) and 0x80eb (enhanced display) compare these buffers and write changes to the display serial bus. The attribute path masks with 0xc0 and combines it with the character position. Exact attribute meanings and enhanced-display extensions remain to be bench-confirmed.
- MIDI queue enqueue entry is 0xdec7; it saves X, waits while the free-slot count at direct address 0x94 is zero, enqueues A, updates its pointer and enables the SCI interrupt. The interrupt at 0xd735 increments the free-slot count and advances the read pointer. Both wrap from 0x165d to 0x14dd. Initial free-slot count is 0x017f. The read pointer starts one byte before the write pointer; the first SCI interrupt advances it and increments the empty count to 0x0180, as observed in MAME. Revision 3 adjusts the initial count to 0x014e, and the empty count after that interrupt is 0x014f (335 bytes). Both original wrap comparisons now use the exclusive end 0x162c. The adjacent original flash workspace starts at 0x165d and is unchanged.
- Main loop calls display service at 0xe2c4. Display service calls 0xa8e0 at 0x8008 when its periodic flag is set by the timer ISR. Timer compare increases by 0x380e (approximately 7 ms assuming a 2 MHz E clock).
- 0xe340 onwards is erased in the supplied application, before the version information at 0xff30. Injection is confined to this verified space. 49 bytes at the old MIDI queue tail are reserved by changing **both** queue wrap limits and the initial free count; they are cleared by the original startup RAM clear, not taken from undocumented spare RAM. The original 384-byte ring is now 335 bytes (revision 2 was 382 bytes). This reduces burst buffering, so MIDI-heavy hardware tests remain mandatory.
- Flash update packets contain 32 data bytes in groups of seven with a trailing high-bit mask (bit 6 for the first byte). The packet checksum is the low 7 bits of the sum of command, operation, page, block and unpacked data. The original application has a CRC-16/CCITT-FALSE residue of zero over 0x8000–0xffff; the bootloader calculates this CRC over two mapped 16 KiB halves. A two-byte correction at 0xffea–0xffeb restores the residue without touching the version or vectors. Erase commands and unchanged packets are retained, and newly used blocks are inserted in the already-erased application page.

## Experimental behaviour

An entry hook marks the display dirty, then executes the original displaced instruction. Tracing revision 2 in MAME revealed repeated calls to the display-output entry with no change to the screen, including after the first frame had been queued. Consequently marking a refresh dirty was not sufficient to identify a new screen.

Revision 3 services the actual display first, then captures the exact canonical variable payload (channel, 32 seven-bit characters, 11 packed attribute bytes) only with SysEx SEND enabled, the hold-off expired and enough room in an otherwise idle MIDI queue. The previous payload is compared byte-for-byte, not by a hash. If every transmitted byte is unchanged and the cache is valid, nothing is sent. If any byte differs, the full frame is enqueued from the captured payload, and the cache becomes valid only after successful enqueue. The dirty flag is left pending while the queue is busy. Channel changes are detected even without a display-refresh flag. Untransmitted bits do not cause retransmission.

| Address | Purpose |
|---|---|
| 0x162c | Dirty flag |
| 0x162d | Hold-off counter |
| 0x162e | Snapshot valid flag |
| 0x162f–0x1630 | Capture cursor |
| 0x1631–0x165c | Exact last-transmitted variable payload (44 bytes) |

No busy wait is added for a non-empty queue. The periodic callback decrements a 14-tick hold-off (nominally 100 ms; physical hardware timing not yet measured). Intermediate edits during hold-off are coalesced into the next eligible current screen. The original enqueue primitive is used with interrupts enabled, preserving the original main-loop registers and condition codes after servicing the display. Standard realtime MIDI bytes may be interleaved by the original firmware.

Turning SysEx SEND off invalidates the cache; enabling it again sends one initial snapshot even if the screen is unchanged. This intentional resynchronisation is not a duplicate refresh. The echo setting remains tied to MIDI SYSTEM EXCLUSIVE SEND/ON. Revision 3 does **not** implement an incoming display request, independent settings menu, explicit heartbeat, or all GU280 metadata. Bulk-transfer progress is not guaranteed to mirror because the hook transmits only from the normal main loop. A remote receiver connecting after initial sync must wait for an actual display change or a SEND off/on toggle. A full frame occupies about 16.6 ms on DIN MIDI, so arpeggiator MIDI output latency still needs hardware measurement.

### Wire format (experimental, not a Roland/Vecoven protocol)

```
F0 7D 4D 4B 53 01 cc 01 [32 character bytes] [11 packed attribute bytes] F7
```

`7D` is the non-commercial/experimental SysEx ID; `4D 4B 53` is the private signature, `01` version, `cc` zero-based control channel and `01` snapshot command. The frame is 52 bytes. Characters are masked to seven bits; do not assume all are ASCII (native display glyphs may be special). Each attribute contains the original byte's upper two bits. The first attribute occupies bits 0–1, second 2–3, third 4–5 of each packed byte; the last packed byte contains just two attributes. The actual physical blink phase is not transmitted. Receivers should ignore other sysex, invalid lengths and unknown protocol versions, and never echo this message back to the synth.

## Generate and check (no hardware I/O)

The r4 image can be reproduced with the explicit revision selection below.
The historical default remains r3 so older regression commands remain
reproducible. The r4 application retains the original native firmware
version information (3.24); the r4 designation identifies this local patch.

```sh
python3 -B firmware_patch/display_echo.py --inspect --revision 4
python3 -B firmware_patch/display_echo.py --build --revision 4 --output firmware_patch/mks70_324_display_echo_r4_EXPERIMENTAL.syx
python3 -B mame/smoke_test.py --mode echo --echo-syx firmware_patch/mks70_324_display_echo_r4_EXPERIMENTAL.syx --midi-port-test
python3 -B mame/functional_test.py --scheduler r4
python3 -B mame/stress_test.py --scheduler r4
```

| r4 package verification | Value |
|---|---|
| File size | 38,968 bytes |
| SysEx SHA-256 | `46c89533ee200d30efef65bd1fccf6da038008c17d9d55be31f1e758f65581f8` |
| Decoded raw ROM SHA-256 | `3147c9794a75c9f922b53074402a869ba6532606e2b1bc7589de8c2cd3039235` |
| Full application CRC residue | `0000` |
| Bootloader | Unchanged, not included |
| Application region | 0x8000–0xffff only |

The decoded ROM is byte-identical to the preferred rx-quiet candidate
tested in the scheduling investigation. The exact saved package passes
the 12-phase MAME smoke and serial-port tests. No forced refresh
deadline is imposed. Native running-status/activity detection is not a
per-byte receive-idle detector, and once queued a complete display frame
is not preempted by the echo code. Physical timing and live synth
operation remain unverified.

### Historical r3 commands

From repository root (the build command writes a new file only; use another explicit output path if it already exists):

```sh
python3 firmware_patch/display_echo.py --inspect
python3 firmware_patch/test_display_echo.py
python3 firmware_patch/display_echo.py --build --output firmware_patch/mks70_324_display_echo_r3_EXPERIMENTAL.syx
python3 -B mame/smoke_test.py --mode echo --echo-syx firmware_patch/mks70_324_display_echo_r3_EXPERIMENTAL.syx
```

The generator validates source identity, update checksums, flash pages, firmware CRC, all original patch bytes, ROM space, unchanged packets and a decode/re-encode/decode round trip before writing a separate experimental output. It will refuse to overwrite the original or any existing output. The original image and bootloader are kept untouched. Do not redistribute the original or modified binaries without permission.

## Before bench flashing

1. Confirm the synth actually has the Super JX Flash module and bootloader 1.02, not an EPROM-only installation. Back up memory and confirm a recovery upload of the original application is possible. Do not flash the bootloader.
2. If possible, execute the full application in a 6301 emulator or use a spare Flash module first. The focused software tests execute the injected instructions and the original MIDI queue producer and transmit interrupt, including wraparound at the reduced buffer boundary. Display/timer service routines are stubbed and no asynchronous interrupts or hardware timing are simulated; this is not an emulation of the whole instrument.
3. Stress the reduced 335-byte MIDI queue with bulk transfers and sustained MIDI traffic. Compare initial stock display against the 32-character snapshots, navigate recall/edit/MIDI/write menus and test rapid slider/alpha-dial edits. Test cursor flags independently, special characters and SEND/OFF behaviour. Test every key mode, arpeggiator, MIDI clock, bulk dump, bank changes and long-play operation; verify no lost/stuck notes, corruption, crashes or excessive MIDI latency. Check CRC and original update recovery before enabling routine use.

### Receive-only MIDI monitor

`monitor_display.py` can decode a captured frame offline with `--hex "F0 ... F7"` without dependencies. For eventual hardware validation, install `mido` and `python-rtmidi` into an appropriate Python environment, then use:

```sh
python3 firmware_patch/monitor_display.py --list
python3 firmware_patch/monitor_display.py --port "exact MIDI input port name"
```

The monitor never opens an output port. It prints the native character text (substituting dots for non-ASCII codes) and all 32 two-bit attributes. The live MIDI backend has not been tested on this machine.

## Updated emulator status (18 December 2026)

The local MAME 0.289 MKS-70 driver now supplies the external SCI clock. Original Vecoven 3.24 and display-echo r3 both reach the normal patch screen with RMCR 0x0c unchanged. Revision 2 emitted two identical 52-byte frames for each synthetic display update; the expanded test rejects revision 2 at the first duplicate.

Revision 3 passes all 12 MAME test phases (eight expected frames, no unsolicited duplicates), including unchanged refreshes, masked-bit modifications, attribute-only and text changes, returning to an earlier screen, channel-only changes, SEND/OFF–ON resync and rapid updates where the intermediate edit is coalesced. The observed median SCI TDR interval was 320 µs (31.25 kbit/s inferred). All nine focused instruction-level tests passed, including 120 randomised refreshes, 90 transmitted snapshots and repeated queue wrap with the actual original enqueue and transmit ISR code.

See [MAME test instructions](../mame/README.md). These tests are synthetic and register-level; the reduced MIDI queue and physical display/MIDI behaviour remain to be validated. This is not clearance to flash hardware.

The MAME driver now also connects the native MIDI In and Out serial devices. The isolated MIDI file regression received 22 bytes at the CPU SCI receive register and independently decoded all eight display frames (416 bytes) in the actual MIDI Out serial receiver, with no framing errors. See the MAME README for the real-time IAC-bus launcher. Host CoreMIDI routing could not be exercised in the restricted session. The first normal Terminal run exposed a MAME PortMidi assembler defect, now corrected locally; a live retest is still required.


### Functional MIDI validation

Run `python3 -B mame/functional_test.py` from the repository root. It tests
the original application alongside the exact saved revision-3 binary, with
isolated state and real MIDI BLD/IPR/Program Change commands. Both received
2,984/2,984 bytes, recalled the correct two distinct synthetic patches and
tones seven times, retained the stored patches through unsaved edits, and
produced 42 identical native recall PGR/APR frames. The settled traffic
burst applied all 80 cutoff edits, with correct note table transitions and
modulation/pitch-bend register updates. Revision 3 transmitted 35 real
display frames, each matching the native character and attribute RAM, with
no consecutive duplicates or sampled serial framing errors.

Both images lost the first two of 80 edits in a burst starting 10 ms after
recall, despite receiving all bytes; therefore this remains an original
firmware behaviour to manage or investigate, not a revision-3 regression.
Both accepted edits at 200/210 ms after the last recall in this fixture.
The lowest frame-sampled free queue count was 60 of 335 in revision 3
(110 of 384 in original 3.24); it drained completely. This is evidence of
working moderate concurrent traffic, not proof of full-rate or long-play
safety. See the [detailed emulator regression](../mame/README.md) for the
scope, logs and outstanding tests. No firmware files were changed or
flashed in this validation.


### Maximum-rate and internal bank stress

`python3 -B mame/stress_test.py` compares original 3.24 and the exact r3
binary. Both received all 19,346 MIDI bytes, loaded and preserved every
record in a complete 64-patch / 50-tone internal bank, and completed the
emulated front-panel Write-menu bulk dump (114 frames, 10,234 bytes,
approximately 3.50 s). All 222 native Roland SysEx frames (bank dump and
recall PGR/APR) were byte-identical. All serial output bytes matched the
independent MIDI Out UART, without framing errors. The r3 queue reached
312/335 occupied (23 slots free, observed at every count write), the
same occupied count as the original 312/384. It wrapped 80 times and
drained; literal saturation was not reached. The patched remote display
emitted 71 exact snapshots, with no duplicates, including recovery after
the dump. The complete results and precise fixture are in
[the MAME README](../mame/README.md).

**Additional coalescing at full line rate:** original 3.24 applied
200/320 intermediate mixed-burst cutoff IPRs and r3 applied 194/320.
Both reached the correct final value and handled 280 note pairs plus
one held-note pair, and all 280 CC1 and 280 pitch-bend messages at the
assigner-register level. Both applied only the final two of 160 IPRs
received during the bulk dump; both applied all 80 IPRs in the
2,000-byte/s paced burst (64% wire occupancy). Do not treat the
full-rate result as equivalent or as hardware clearance. Further
investigation of display scheduling/CPU overhead and hardware tests
are outstanding. Keep normal controller traffic paced and avoid
parameter edits during bank transfers. The original images and
experimental r3 file have not been modified.

### Receive-priority scheduler (emulator-only investigation)

Three optional scheduler variants are available to the MAME test scripts.
The preferred `rx-quiet` candidate checks existing native MIDI activity
and pending-edit flags before comparing/enqueuing the display snapshot.
In two timings it applied 202/320 and 200/320 full-rate IPRs, compared to
200/320 on original 3.24 and 194/320 on r3. It retained byte-identical
native SysEx and all paced edits in both runs. It delays the remote
display during sustained MIDI activity (including the 64%-rate stress
burst); bounded latency and running status are outstanding test items.
The default build remains byte-for-byte r3. At the investigation stage no
new flashable image had been generated; the subsequent r4 package above
uses this exact candidate. See [investigation details and reproduction commands](../mame/README.md#receive-priority-display-scheduling-investigation-18-december-2026).

The final saved r4 package passed the functional and full-bank stress
regressions, with no additional regression in the tested scenarios.
The test scripts exited successfully; detailed logs are in
`mame/local/functional-r4-comparison.log`,
`mame/local/stress-r4-comparison.log`, and
`mame/local/smoke-r4-last.log`. It remains experimental and not
hardware-validated.

### Final endurance validation

The exact saved r4 application completed 30 minutes of mixed serial MIDI
against unmodified 3.24: 138,052 incoming bytes, 4,320 assigner note pairs,
1,440 parameter edits, 1,440 pedal transitions, 1,440 modulation/bend
messages and 180 clean recovery checkpoints. Both issued equivalent
8,640 voice starts and 8,640 releases (per-cycle board/pitch/velocity
counts); r4 emitted 2,165 exact deduplicated display frames. A separate
saturated running-status fixture exposed timing-dependent voice-command
coalescing in both original and r4, with more native gate commands in r4
in that run and no residual gates. The display can transmit during a
running-status flood because r4 does not track every data byte. Thus
ordinary traffic endurance passed; absolute full-rate priority and
acoustic equivalence remain unproven. See the detailed
[MAME endurance results](../mame/README.md#30-minute-midi-endurance-and-realtime-validation).
No firmware binary was changed or flashed.
