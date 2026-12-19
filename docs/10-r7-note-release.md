# MKS-70 r7 note release investigation

See the [r8 follow-up](11-r8-display-preemption.md) for in-flight note priority and the receiver implications of pausing an external message.

**Experimental application for offline evaluation. Hardware acceptance remains open.** The stock assigner can clear a new release after dispatching an older velocity. r7 moves the clear into a short protected read and clear before the native callback. It also reduces sparse scanning time and lets waiting notes run between backlogged edits. The [r6 display routing and deferral code](09-display-routing-audit.md) is byte-identical. No new MIDI-byte work, polling, display timeout, interrupt handler, RAM reservation or queue reduction.

The [21-offset comparison](display-voice-phase-r7.csv) found no remaining open gates in r7. The ordinary 30-minute run matched native command counts for each pitch, velocity, board and ten-second cycle. **Saturation still changes which events survive.** The strict running-status comparison returned 2. A separate trace explains the additional commands. A note can also wait behind an already transmitting private frame. These differences prevent a claim of universal native timing or musical equivalence.

## How the release disappears

* The SCI receiver sets bit 1 or 0 of `$9F` at `$D931` or `$D939`. X starts at `$796E` or `$78EE` respectively. The index in `$BE` selects one of 128 bytes. At `$D944–D951` a release or zero velocity stores 80h and a start stores velocity 01h–7Fh. Zero means empty. There is one pending byte per index, so a second arrival before service can supersede the first.
* The foreground main loop calls `$D2D0` at `$E2CD`. It clears each request bit with interrupts masked. `$D2F2/$D2FB` re-enable interrupts, select the table through bit 2 and enter `$D302` one byte below the table. At `$D30C` the foreground loads the slot. It masks off bit 7, writes `$CA`, loads the callback from `$C5`, calls it at `$D316`, restores X from `$83` and only then clears the slot at `$D31A`. The callback can span several serial bytes. The request bit survives another arrival but its data can disappear.
* At +7 ms the [r6 trace](09-display-routing-audit.md#why-r6-cannot-be-accepted) shows precisely this for pitch 62 at `$7917`. In the corresponding r7 trace the protected read takes 64h at 17.6322385 s, clears it at 17.6322405, the ISR stores 80h at 17.6352585, then the next claim reads 80h at 17.6449825 and clears it at 17.6449845. Both boards release. The instruction tests separately force the same interrupt inside the callback on **both** tables. Stock leaves a live request with zero data, r7 delivers velocity 100 followed by release. This controlled test removes dependence on phase alignment. The physical instrument has not been probed at these addresses.

## Implementation and limits

The [builder](../firmware_patch/display_echo.py) verifies the entire original 36-byte scanner before replacing the first three bytes at `$D302` with JMP `$E480`. The old post-callback clear is unreachable on both normal paths. The 104-byte replacement ends at `$E4E7`.

1. Probe four consecutive pairs with LDD and skip groups of eight empty slots. On a hit, visit bytes in ascending order from the first non-empty pair through the end of the group. Any later ISR write behind the cursor has its own request. The probe never consumes a note. B is saved for probes and restored before callbacks.
2. Save X to `$83` and set `$C9` to the low seven bits of X + 12h, valid at both bases. Only for an occupied slot execute `SEI / LDAA 0,X / CLR 0,X / CLI` at `$E4CA–E4CF`. A replacement before SEI wins the protected reread. A write after CLI is left pending. This also handles identical retriggers which a compare-before-clear could miss. The callback itself runs with interrupts enabled.
3. Mask bit 7, set `$CA`, load X from `$C5` and call through X at `$E4D6`. Preserve the callback's B on the next probe. Return with X and `$83` at the last slot, A and `$C9` at 80h and the native final comparison. Scratch lifetimes between calls and incidental condition codes can differ. The tests cover the arguments, table bounds, register restoration and stack balance. They do not prove every possible callback ignores all incidental flags.
4. `$E2D0 → $9ADC → $9AE3 → $9C39` normally handles pending edits after notes. When another Tone A edit arrives during the scan at `$9D16`, waiting notes can sit through further scans. The three-byte JSR at `$9D19` calls `$E500–E51A`, performs the displaced `OIM #02,$9E`, then checks pending notes (`$9F & 3`), a new A request (`$AB & 2`), at least 256 free queue entries (high byte `$94`) and zero `$12D2`. Only then does it tail-jump to the existing dispatcher. Otherwise it returns directly. Both paths resume at `$9D1C` before the Tone B check. The last guard avoids deliberately invoking the timed service at `$D2EE`. These are instantaneous checks. The normal dispatcher still runs every loop. No request is consumed by the new checks. The extra entry changes processing order under backlog.

### Why spend ROM on scanning?

| Emulated alternative | Result and decision |
| --- | --- |
| Compact in-place protected claim with shorter loop counter | No extra stack or RAM. 26 cycles per empty slot. Removed sampled open gates but produced 186 starts against stock's 204 at +7 ms and 184 against 210 at +17 ms. |
| Eight unrolled byte probes | About 10 cycles per empty slot. No residual gates across 21 offsets, but 208 starts against 210 at +17 ms. |
| Eight-slot word probes with only the ordinary dispatcher | 812 cycles per empty scan. At +7 ms only 188 starts against 204. |
| Earlier service before Tone B whenever notes waited and timed service was off, using a compact scanner | 318 starts at +7 ms, but only 167 of 320 edits against stock's 200. Too much disruption to editing. |
| r7 word probes with the guarded extra opportunity after A | No stock deficit by board, gate type, pitch or velocity at any tested offset. The narrow guard limits reordering to actual backlog. |

These are development controls with different timings, not a proof of a global minimum. The small atomic claim is the essential correctness change. The other changes are the lowest-cost combination found here that met the tested note criteria. Comparing only aggregate starts hid individual pitch losses in earlier trials.

### Cost at the emulated 2 MHz E clock

The [audit taps](../mame/echo_audit.lua) count executed paths. Costs use MAME's 63701 opcode cycle table. The original empty scan costs 14 + 128 × 30 = 3,854 cycles. r7 costs 28 + 16 × 49 = 812 including the redirect. Each hit group adds 165, 129, 93 or 57 cycles according to the first occupied pair. Each occupied slot adds another 43 cycles (stock 23), excluding the callback body. A single occupied slot therefore costs 912–1,020 cycles for the whole scan. A hypothetical full table costs 8,956 against 6,798. The speed-up assumes sparse notes.

The protected sequence costs 11 cycles (5.5 µs) per occupied slot. This is instruction time, not a bound on interrupt response. No mask is added on empty slots. The extra edit check costs 18 cycles with no notes pending, up to 39 on a late rejection, or 37 plus native dispatch on acceptance. The probe uses one transient stack byte outside callbacks. The extra dispatch path has four more bytes of live return addresses than the main-loop call. Observed non-initialisation writes reached `$17E2` in stress and `$17E3` on replay. This does not establish the worst case for nested interrupts.

In the 16.000–18.950 s window of the zero-offset bank test, stock executed 102 scans and 245 occupied paths (398,743 cycles). r7 executed 152 scans and 303 occupied paths, including 49 extra dispatches from 103 edit checks (166,676 cycles including the checks). This reduces measured scanner and check cost from 6.76% to 2.83% of that window. Dispatch bodies, native callbacks, ISR work and extra board traffic are excluded. This is **not** a whole-processor saving estimate. The r4D replay still showed 12,600 display ticks, 82 marks and 136,033 main-loop display visits. The inherited scheduler costs about 0.77% on this replay using the [r6 accounting](09-display-routing-audit.md).

## Emulator results before creating the SysEx file

The candidate ran as a raw ROM in the local modified MAME. The earlier stock rows reproduced exactly. The r6 column comes from the [original sweep](display-voice-phase.csv). All figures below refer to the assigner or the reconstructed route through the supplied 8031 code. MAME lacks the original VFD controller dump and complete sound emulation.

| Mixed burst at offsets 0–20 ms | Stock | r6 | r7 |
| --- | ---: | ---: | ---: |
| Board starts | 4,108 | 3,966 | 5,946 |
| Board releases | 3,658 | 3,640 | 5,988 |
| Offsets with gates still open | 9 | 14 | 0 |
| Different value at clear versus foreground read | 384 | 338 | 0 |
| Private frames started inside burst | 0 | 0 | 0 |

One held note per board begins before each counting window, hence 42 extra releases for r7. Retriggers can reuse slots. The sweep tracks board and voice slot until 18.95 s and separately compares command counts by offset, board, type, pitch and velocity. Equal counts cannot establish identical timing or identify which of several identical retriggers survived. The value-change test alone cannot detect an identical replacement.

| Test | Observation |
| --- | --- |
| Both CoreMIDI replays | Each received 525 bytes including setup and returned 54 exact native messages. Each routed 24 private screens to F5, including Tone A/B, cutoff, return screens and edit attributes. The r4D timeline with dirty reads artificially masked produced six. The [setup substitutions and receiver limits](09-display-routing-audit.md) still apply. |
| Native settings and smoke | All 21 menu settings matched. Recall fixture received 581 bytes. Smoke verified eight frames, 22 input bytes, attributes, duplicate suppression, SEND off/on and rapid edits. Median 320 µs per byte, native external clock. |
| Functional | 2,984 input bytes, 42 exact native replies, 22 exact displays, correct Tone B at the original checkpoint, channel rejection and recall restoration. Both versions applied 78/80 edits during immediate recall and 80/80 once settled. |
| Full-bank stress at 0 and +7 ms | Each received 19,346 bytes. All 64 Patches and 50 Tones retained. Each dump reproduced 114 frames and 10,234 bytes after native glyph conversion. All 222 native replies matched. 48 exact displays, no consecutive duplicates, final display recovered. 79 queue wraps and at least 23/335 free. At zero offset the queue touched the monitored tail only through `$162B` (948 reads and 948 writes), reset and display code alone wrote the reservation. |
| Edits and notes in stress | At both offsets r7 applied 203/320 full-rate edits against 200/320 stock. At +12 ms in the wider sweep it applied 199 against 203, the only sampled offset with fewer. Final values matched. Both applied only the last 2/160 during the dump. No board starts were observed in that dump window on either version. Both accepted 80/80 paced edits. r7 delivered 80 starts and 80 releases across the boards in the paced section at both offsets, stock 70/70 and 76/76 respectively. |
| 30 emulated minutes | 138,052 received bytes, 4,320 note pairs, 1,440 pedal transitions, 1,440 edits, 1,440 modulation/bend messages and 6,660 clock increments. Both produced 8,640 starts and 8,640 releases, with matching counts for every cycle and no lingering gates. Other command data and six native SysEx frames matched. Voice ordering and selectors differed (21,502 selectors in stock, 21,538 in r7). r7 sent 2,165 displays. |

### Two qualifications that matter for playing

**Running status at saturation.** The unchanged strict ten-second comparison returned status 2. Stock sent 62 starts and 56 releases. r7 sent 140 and 82. That is 104 additional board commands and no stock-only counts. The [claim trace](../mame/note_release_regression.py) follows all 280 transitions in the four-pitch flood through the actual slot, protected clear, callback index and velocity. Of those, 143 were superseded before claim and 137 were consumed. Releases on inactive pitches need no board command. All 126 board commands inside the flood matched the predicted sequence on F9 then F1, including retriggers. The other 96 commands came from the ordinary 24 note pairs. No extra display started in the flood. The trace supports legitimate processing of more input changes under load. It does not guarantee every input transition survives.

**Notes during an in-flight display.** Sixteen separate cutoff edits were each followed by a 55 ms note at offsets 20–95 ms in 5 ms steps. All three versions produced 64 ordered gate commands. Four input events overlapped a private transmission on r6 and r7. From final input RDR to board command TDR, median/worst over both boards was 2.051/33.958 ms stock, 2.371/33.886 ms r6 and 1.955/33.884 ms r7. The first note overlaps other native work. At +25 ms the first board waited **1.59 ms stock, 14.68 ms r6 and 14.94 ms r7**. The 53 internal bytes occupy about 16.96 ms at line rate. The guard can defer a new send indefinitely but cannot predict a future note or interrupt an already queued frame. The overlap is a real latency risk. Neither the median nor the clean final gate state clears it for performance.

## Package and reproduction

The local ignored file is `firmware_patch/mks70_324_display_echo_r7_EXPERIMENTAL_UNVALIDATED.syx`. The [source and earlier package hashes](09-display-routing-audit.md#build-identity-and-repeatability) were rechecked for original 3.24, the local 1.02 boot reference, r4, r4D and r6. All matched. No boot data was included. The builder requires a fresh path.

| Item | Verified value |
| --- | --- |
| Raw ROM SHA-256 before packaging and after decoding | `6973b1c1fae9d846ee17afdf705950e1357897fb546a541cb95d447b9b33d57f` |
| SysEx SHA-256 | `721e716366cb2c92f3bd86d31b7b2397366686c0bf9924374a4dd6153fae0cad` |
| Application format | 39,256 bytes, eight erase commands for pages 08–0F only, 816 checksummed and canonically packed data blocks. No boot commit. |
| Difference from r6 | 139 changed bytes confined to `$9D19–1B`, `$D302–04`, `$E480–E4E7`, `$E500–E51A` and `$FFEA–EB`. CRC word E0 76, whole-ROM residue 0000. Version and vectors unchanged. |

Run from the repository root with the existing private ROMs, captures, r6 and patched MAME. The emulator tests regenerate the pinned raw r7 image and also check the saved package if present. The strict flood comparison is intentionally separate. Read the differences even if the claim check succeeds.

```sh
python3 -B -m unittest discover -s firmware_patch -p 'test*.py'
python3 -B mame/smoke_test.py --mode echo --r7-preview --midi-port-test
python3 -B mame/recall_feedback_repro.py --modes r7 --hardware-settings
python3 -B mame/route_replay.py --versions r7 --capture r4
python3 -B mame/route_replay.py --versions r7 --capture r4D --dirty-control
python3 -B mame/functional_test.py --scheduler r7
python3 -B mame/stress_test.py --scheduler r7 --audit
python3 -B mame/stress_test.py --scheduler r7 --audit --full-rate-offset-ms 7
python3 -B mame/voice_phase.py --versions stock r7
python3 -B mame/endurance_test.py --revision r7 --seconds 1800 --parallel
python3 -B mame/note_release_regression.py
python3 -B mame/endurance_test.py --revision r7 --seconds 10 --running-flood --parallel
```

A second build compared equal and the saved package passed the same serial smoke checks. Reproduce without overwriting any application using a temporary directory.

```sh
candidate=firmware_patch/mks70_324_display_echo_r7_EXPERIMENTAL_UNVALIDATED.syx
scratch=$(mktemp -d)
python3 -B firmware_patch/display_echo.py --build --revision 7 --output "$scratch/rebuilt.syx"
cmp "$candidate" "$scratch/rebuilt.syx"
python3 -B mame/smoke_test.py --mode echo --echo-syx "$candidate" --midi-port-test
```

## Bench decision

Keep the installed application unchanged pending an owner's separate decision. Use the [passive diagnostic, backup, recovery and isolated replay procedure](09-display-routing-audit.md#controlled-hardware-validation) first. No physical MIDI or Flash operation formed part of this investigation.

If a bench comparison is authorised, use an expendable edit buffer and a low monitoring level. Record audio timing as well as MIDI. Start with spaced notes, repeated pitches, velocity-zero releases, sustain and held chords. Compare both parts, split and dual modes, then timed and arpeggiated operation. Include the 20–95 ms overlap sweep with SEND disabled and enabled. Check each start and release against the stock reference and listen for latency and doubled attacks. Only then increase to paced edits and short running-status bursts with recovery gaps. Keep destructive loads off the working rack. Verify native responses, the actual VFD and flashing attributes, no selector leakage at DIN and the latest screen after genuine idle. Stop on hanging or missing notes, extra attacks, unacceptable timing, panel or memory anomalies, or any recovery failure.
