# R8 firmware handover for a future Vecoven release

**Decision on 19 December 2026 — potential candidate.** Paul installed the local r8 application on his Roland MKS-70 with Vecoven Flash 3.24, standard voice hardware and original VFD. Both physical capture stages passed. Paul reported that all notes sounded fine, with no hanging notes or noticeable delays. This is the reference for a future port. It is a local modification, with no claim of production qualification.

## Request to use when the next application arrives

> Read `docs/13-r8-firmware-handover.md`. Port the behaviour of the MKS-70 3.24 r8 candidate to the new Vecoven application at `<path to new .syx>`. Preserve every original file, the existing 3.24 build and the bootloader. Verify the target and compare the two stock applications first. Document each relocated hook, RAM dependency and any equivalent fixes Vecoven has already made. Keep MIDI notes and native functions ahead of display traffic, with no forced timeout, continuous screen comparison or extra per-byte work. Adapt the tests and run the full offline regression against the new stock application and the r8 reference before packaging. Explain any differences or blockers. If justified, generate a separately named experimental application, verify a reproducible rebuild and provide bench instructions. Do not send MIDI or flash the rack.

The new file belongs alongside the old one under `original_firmware/` with its own name. The existing builder deliberately recognises **only** the pinned 3.24 input. Changing the filename or replacing its hash would leave dozens of unverified addresses in executable code and tests.

## 1. Establish the reference

Use the repository root. [display_echo.py](../firmware_patch/display_echo.py) is the source of the machine code. It builds r8 directly from stock with `patched_image(original, scheduler="r8")`. The CLI defaults to historical r3, so always specify `--revision 8`. Keep the saved filename and the builder's original research warnings for traceability. The bench evidence below postdates those warnings.

| Reference | SHA-256 |
| --- | --- |
| `original_firmware/mks70_midi_324.syx` | `e40af35250dfe54fcbde2a0a1ac7008bec36a77b8e499c8b41da34ca76ab31ff` |
| Decoded stock 32 KiB application | `d7325d379d2721dc49db07b831c790c5898c90f44df93f934a9ebc91fef2dffd` |
| `original_firmware/mks70_boot_midi_102.syx` — read-only builder reference | `66fef2e0fb0d5178921bb208007a79ce77884178217800af23917c69b39e2d1c` |
| `firmware_patch/display_echo.py` at handover | `b730c8c8258c8c30a87e3472fbaa9c42dc5c8891ee0905305ee77f737f34607b` |
| Decoded r8 application | `18d835d66099c8b72cd1cdf1b43e6cb68813750582b569934760a988e3720bcb` |
| `firmware_patch/mks70_324_display_echo_r8_EXPERIMENTAL_UNVALIDATED.syx` | `d90e372c9637c7db76c5edc3ec7ed2272d8ca1708f1e9f8766947f1b708fd925` |

The rack's recorded loader is **MKS 1.04**. The 1.02 file is a local reference required by `load_sources()`. Leave the installed loader alone. The application still reports 3.24, so identify a package by its digest and installation record.

**Preserve the working copy and private inputs.** A fresh clone alone cannot reproduce this work. Git ignores the firmware files, `mame/mks70/` ROMs and `mame/local/` captures and builds. Keep private backups of these, particularly the earlier r4, r4D and r7 packages, the four reference ROMs and the six raw logs listed below. Preserve the Python, Lua, C, patch and launcher files including any untracked files. The [local build script](../mame/build_local_mame.sh) rebuilds the modified MAME 0.289 with external SCI clock and MIDI port support. Avoid distributing proprietary binaries.

### Reproduce the existing candidate offline

Run this block in a shell at the repository root. It writes the comparison build to a fresh temporary directory. The smoke test uses a MIDI file and emulated serial ports.

```sh
(
set -eu
candidate=firmware_patch/mks70_324_display_echo_r8_EXPERIMENTAL_UNVALIDATED.syx
scratch=$(mktemp -d)
python3 -B firmware_patch/display_echo.py --inspect --revision 8
python3 -B -m unittest discover -s firmware_patch -p 'test*.py'
python3 -B firmware_patch/display_echo.py --build --revision 8 --output "$scratch/rebuilt.syx"
cmp "$candidate" "$scratch/rebuilt.syx"
shasum -a 256 "$candidate"
python3 -B mame/smoke_test.py --mode echo --echo-syx "$candidate" --midi-port-test
)
```

Expected results are 21 host tests, a silent successful `cmp`, the package hash above, eight display frames, 22 received MIDI bytes and the native external clock setting. The [full regression commands](11-r8-display-preemption.md#identity-and-reproduction) cover the rest. Preserve previous logs before rerunning fixtures that reuse output names.

## 2. Behaviour to carry forward

| Problem | R8 behaviour and rationale |
| --- | --- |
| A display refresh can be repeated, split between character and attribute passes, or deferred by MIDI. | Latch a refresh at both native display entries. Use the existing foreground tick for eligibility. Compare the exact transmitted payload only when pending and quiet. Coalesce edits and retry the latest screen after idle. |
| r4 and r4D returned Patch screens but missed Tone and cutoff screens at DIN. | Select external MIDI explicitly before every private send and resume. The internal assigner stream also carries sound-board traffic. Tone and cutoff processing can leave a board selected. A raw UART decode alone missed this distinction. |
| A release arriving during a voice callback could disappear at stock `$D31A`. | Retain r7's protected read and clear before the callback, sparse scan and narrow opportunity to service notes between backlogged edits. A new arrival survives the previous callback. |
| A note arriving after a display starts could wait behind 53 internal byte times, about 16.96 ms. | R8 removes only the unsent bytes it can prove belong to its display. It services notes and later completes the same external message. Native external traffic must wait for that message to close. |

**Priorities.** Preserve playing, native editing, clock, bulk transfers and voice-board routing. Allow indefinite display deferral under continuous activity. Do not add a deadline, periodic redraw, extra MIDI-byte processing, a new ISR or fresh display traffic during a busy interval to improve the remote screen. If the incoming firmware already solves a problem, prove its behaviour and retain the native solution where possible.

### External contract

```text
F0 7D 4D 4B 53 01 cc 01 [32 glyphs] [11 packed attribute bytes] F7
```

Exactly 52 bytes excluding interleaved MIDI real-time bytes. `cc` is the zero-based control channel. Use seven-bit glyphs, including native numeric glyphs 0–9. For cell `i`, put `(attribute[i] >> 6) & 3` in bits `2*(i%3)` and the next bit of packed byte `i//3`. The last group has two cells. Preserve flashing and selection-dot flags, including combined values. Blink phase is local to the receiver. Compare with [the Python decoder](../firmware_patch/monitor_display.py) and [the web receiver](../webmidi/display-echo.mjs).

SEND off invalidates the cache on a normal tick. Re-enabling SEND resynchronises once. A changed channel also triggers a snapshot. EDIT DISPLAY controls which native screens appear. Keep the original VFD on GU280 OFF. No incoming request, heartbeat, diagnostic command 02 or external F5 belongs in r8.

## 3. Stock 3.24 to r8 patch map

All addresses below are **HD63B01 CPU addresses for this exact application**, unless explicitly labelled as module addresses. Subtract `$8000` for an offset in the decoded ROM. Never apply these offsets to a packed SysEx file. `patched_image()` checks the original instructions and returns the final labels and changes.

| Site | Stock bytes | R8 bytes | Purpose |
| --- | --- | --- | --- |
| `$8008` | `BD A8 E0` | `BD E3 4B` | Foreground tick wrapper, still calls the native routine once |
| `$804A`, `$80EB` | `71 FD 9D` | `BD E3 40` | Original and enhanced display entries, replay displaced AIM |
| `$9D19` | `72 02 9E` | `BD E5 00` | Replay OIM and consider waiting notes after Tone A |
| `$D302–D313` | First 18 bytes of `STOCK_SCAN` | `7D 16 2D 2B 0A 96 D8 2E 03 7E E4 80 7E E5 40 7E E6 30` | Choose ordinary, interruptible or paused scan. Verify all 36 stock bytes through `$D325` |
| `$D746`, `$DED1` | `8C 16 5D` | `8C 16 2C` | Consumer and shared producer exclusive ring limits |
| `$DF28` | `7F 00 D8` | `7E E6 10` | Finish a paused private frame before native external selection |
| `$E210` | `CE 01 7F` | `CE 01 4E` | Initial free count before sentinel interrupt |
| `$FFEA–FFEB` | `25 13` | `BC DE` | Recomputed CRC adjustment for this image only |

| Originally erased span | Bytes | Generator and principal entries |
| --- | ---: | --- |
| `$E340–E47B` | 316 | `injected_code()` mark E340, tick E34B, service E377, capture E3CF, preflight E423, select E42D, restore E476 |
| `$E480–E4E7` | 104 | `note_scan_code()` scan E480, claim E4CA, dispatch E4D6 |
| `$E500–E51A` | 27 | `note_yield_code()` after Tone A |
| `$E520–E650` | 305 | `priority_code()` publish E520, eligibility E540, detach E558, paused tick E590, resume E5DA, native selection E610, bounded repeat E630 |

There are 734 differing ROM bytes after accounting for unchanged bytes and padding. Keep the main-loop `$E2C4 → $8000` call, native timer and SCI handlers, vectors and version fields intact. The old clear at `$D31A` remains in ROM but the new scanner bypasses it. Check for any alternate entries before doing the same in another release.

## 4. Dependencies to rediscover in a new release

### Display and foreground scheduling

Trace reset and the repeating loop. On 3.24 the loop calls display, activity, panel, note dispatcher, edits and other MIDI work in that order. The timer at `$D56E` posts `$9D.3`. The foreground at `$8000` consumes it and calls `$A8E0` via `$8008`. Timer spacing is nominally 7.175 ms at 2 MHz. A busy loop can merge ticks. Preserve the load exclusion `$AF & 1` even when paused.

* Trace indirect refresh dispatch, direct dump calls and both display paths. The mark preserves A and reproduces the original flag effects of `AIM #$FD,$9D`. Desired text and attributes are at `$1200` and `$1240`. The shadows at `$1220` and `$1260` can lag. The native clean pass clears `$9D.0`. Keep a separate dirty latch until capture.
* Normal eligibility uses SEND `$135C & 2` and dirty, invalid cache or changed channel `$135A & $0F`. Defer on `$9D & $81`, pending edits `$AB/$AC`, activity countdown `$D5`, hold, unequal queue pointers, fewer than 53 free entries or notes `$9F & 3`. The countdown is in loop passes. It cannot detect every running-status byte.
* Clear dirty at capture, compare and store the canonical 44 bytes once with interrupts enabled. A mismatch clears valid. Suppress exact duplicates. Recheck pending notes and `$9D.7` immediately before selection. An interrupted attempt remains invalid for retry. Publish valid and a 14-tick hold only after queuing F7. A new mark during a pause survives until a fresh capture.
* Follow an incoming IPR from SCI `$D735` via `$DD9F–DDF7`, staged edits and foreground `$9DA7` to the renderers. On this build `$136F.1` controls SysEx edit screens. Trace back to the summary on expiry of `$129E`. Verify the real menu values and callbacks in a new image.

### Ring, reserved RAM and interrupt assumptions

The stock ring spans `$14DD–165C`. R8 reserves its last 49 bytes and leaves 335 usable. Write, read and free are 16-bit words at `$90/$92/$94`. Startup puts read at `$14DC` and free at 334. The initial SCI interrupt advances the sentinel and makes free 335. Equal pointers alone can mean full. Audit **both** enqueue entries `$DEC7/$DEE7`, shared wrap and publication, the SCI drain, startup, queue resets and every direct or indirect writer.

| R8 RAM | Meaning |
| --- | --- |
| `$162C` | Dirty latch |
| `$162D` | Non-negative hold count or negative pause state |
| `$162E` | Canonical cache valid |
| `$162F–1630` | Capture cursor, then saved ring write pointer. While paused its high byte holds the low free-count byte at detachment |
| `$1631–165C` | Channel, 32 glyphs and 11 packed attribute bytes. Immutable until the pending frame is complete |

Confirm that reset clears this area. Trace RAM reads and writes through boot, note traffic, queue wrap, bulk operations and recovery. In 3.24 the temporary Flash overlay uses `$14DD–15C4` after draining and separate RAM code begins at `$165D`. The stack starts at `$17FF`. Verify aliases, new scratch uses, the Flash paths and stack margins independently. The r4D diagnostic counters are absent.

### Internal routing, interruption and resumption

1. Locate the native Roland F0 writer (`$97EB`) and follow external selection. Stock `$DF28` clears the board cache `$D8` and falls into `$DF2B` to queue F5. `$DF17` suppresses repeated board selection. A bare F5 with stale cache can send the next voice command to DIN. The reference B/C 8031 routines at module `$200C–2041` consume F4/F1/F9 for boards and F5 for MIDI Out. Check the [routing model](../mame/module_route.py) against the relevant ROMs. MAME's raw TxD includes internal commands.
2. Publish a positive `$D8` tag and the current write pointer after queuing a private frame. Stock values are 00/F1/F4/F9. Verify all readers, selectors and writers still respect this distinction. Before removing any bytes require the tag, matching pointer, free high byte 01, low byte at least the tag and below `$4E`. Otherwise scan normally. A native enqueue or selector must defeat stale ownership.
3. The fresh threshold is `(335 − 52) & $FF = $1B`. The resumed threshold is the prior saved count. Reaching it means F5 has left the ring. At `$4E` only F7 remains. Recheck under SEI, disable the transmit interrupt with `AIM #$FB,$11`, set read to write, restore free to 335 and execute CLI. Leave bytes already handed to the UART alone. Save the count, set hold to `$82`, clear the destination cache and scan notes. Prove the ISR can only increase free space between checks.
4. A paused tick runs the native tick once. Skip load mode. Reset hold to `$82` on notes, activity, refresh, edits, D5 or a non-empty ring. Two eligible observations reach `$80`. There is no timeout. Reselect via cache clear and `$DF2B` to avoid recursion. The next external byte index is the saved low count minus `$1B`. Indices 0–5 re-enter five-byte immediate send sequences at `$E430`, 6 uses the cached channel, 7 the command and 8 onward the cached payload. Reuse the sender's register save/restore contract, queue F7 once and publish again.
5. A native external selection during a pause must finish the old suffix before sending native data. `$E610` handles this exception, then performs the native selection. It cannot start a fresh display. SEND off cannot retract an open message. Preserve separate real-time paths. Check all other external senders for bypasses.

Recalculate the thresholds, sign tests, cursor reuse, high-byte assumptions and resume instruction stride if anything moves or changes size. With the current layout the fresh end cursor high byte `$16` is less than `$1B`. A new address can silently break that distinction. If exclusive ownership cannot be proven, never discard a queue suffix.

### Note handling

Trace the ISR's stores to both 128-byte tables (`$78EE/$796E`) and requests `$9F.0/.1`. Empty is 00, release is 80h and a start carries 01h–7Fh. Stock `$D2D0` enters the scanner with interrupts enabled and X one byte below the table. A callback could receive a new release before the old foreground clear. A per-slot staging byte still permits supersession before claim.

* Probe empty pairs in groups of eight. On a hit walk in ascending order, restoring B before callbacks. Only an occupied slot needs `SEI / LDAA 0,X / CLR 0,X / CLI`. Mask the claimed value and dispatch through `$C5` with interrupts enabled. Preserve X scratch `$83`, index `$C9`, velocity `$CA` and the terminal comparison. The index and group arithmetic using X + `$12` depends on both table bases. Verify incoming interrupt state before reusing CLI.
* After Tone A, replay `OIM #2,$9E`. Offer native `$D2D0` service only with waiting notes, a new `$AB & 2` request, at least 256 free entries and zero `$12D2`. Resume at `$9D1C`. This limits reordering under edit backlog.
* While paused, permit one extra scan only if `$12D2 == 0` and the protected test `($9F & 7) == 1` succeeds. Claim just that request. Table two already has a native repeat path. Never loop indefinitely in the added code.

## 5. Porting procedure and acceptance checks

### Before changing anything

1. Record the incoming model, hardware requirements, version, file length, SHA-256 and release notes. Confirm compatibility with the owner's Flash board, loader and standard voice hardware. Treat a different CPU, JX-10, PWM/4.x image, boot update, combined update or changed package format as a new investigation. Keep the original application and known recovery media.
2. Decode both **stock** applications first. Check input CRC, framing, erase order, address bounds, checksums and packing. Compare disassembly from reset and the vectors. Trace call sites, branch targets, indirect callbacks, flag writers and register lifetimes. Use byte signatures to find candidates and instruction traces to confirm them. Record the new stock behaviour in MAME before patching.
3. For each row in sections 3–4 record the old and new address, original bytes, callers, side effects, evidence and decision to keep, adapt or omit. Include unchanged dependencies such as the SCI status register, queue producer and note callback. Prove any reclaimed ROM is unused across all banks, tables, code paths and update metadata. An erased byte pattern alone is insufficient.
4. Add a separate, explicitly selected version profile or builder with its own source pins, labels, assertions and output name. Keep 3.24 reproducible. Relocate absolute operands and relative branches as well as entry points. Validate displaced instructions, live registers, condition codes, interrupt masks, stack balance and return addresses. Reject any unknown signature, overlapping region, unverified RAM use or unresolved queue ownership.

### Before creating a new application package

Run the [entire offline suite](11-r8-display-preemption.md#identity-and-reproduction) against the candidate **raw ROM**. The commands there target 3.24. Add explicit new-stock and new-port selections, and record the actual ROM hash loaded for each run. Compare native behaviour against the new unmodified release, using 3.24 r8 as the feature reference. Account for deliberate vendor changes separately. Use fresh log paths.

| Tests to adapt | Required evidence |
| --- | --- |
| [Instruction tests](../firmware_patch/test_display_echo.py) and [priority tests](../firmware_patch/test_note_priority.py) | Both tables, ISR arrival during callbacks, equal retriggers, register/stack contract, full and empty ring, all 54 cut positions at four origins, wrap, late ISR, ownership loss, repeated pause, native takeover and indefinite busy deferral |
| [Smoke](../mame/smoke_test.py), [menu replay](../mame/recall_feedback_repro.py), [route replay](../mame/route_replay.py) | Actual external clock, exact serial input, raw UART and separately routed DIN, matching characters and attributes, SEND off/on, channel change, deduplication, both original capture timelines, all 21 settings and dirty-loss control |
| [Functional](../mame/functional_test.py), [stress](../mame/stress_test.py), [phase sweep](../mame/voice_phase.py) | Recall, edits, running status, full rate and paced traffic, 64 Patch / 50 Tone bank load and dump in emulation, queue recovery, RAM bounds, stack and the 21 timing offsets. Include the separate zero and +7 ms stress runs |
| [Claims](../mame/note_release_regression.py), [overlaps and bursts](../mame/priority_regression.py), [endurance](../mame/endurance_test.py) | Ordered note commands per board, pitch and velocity, releases and residual gates, native takeover, repeated cuts, 144 burst runs, 30-minute endurance and the separate strict running-status flood |

Audit hard-coded PCs and RAM in **both Python and Lua**. In particular [echo_audit.lua](../mame/echo_audit.lua) recognises r8 by instruction bytes and assigns cycle costs to fixed PCs. Update profile writes, ROM loaders, snapshot taps, staging addresses, expected module selectors and timing calculations. Require non-zero hits for every claimed path. The smoke harness's `stock` mode selects the Roland BIOS. Its `vecoven` mode currently selects unmodified Vecoven 3.24. A new target needs a verified baseline of its own.

**Decision rule.** Stop on new missed notes, hanging gates, unexplained timing or native-data regressions, buffer corruption, malformed SysEx or changes outside the approved map. Investigate per-pitch and per-offset differences even if totals improve. Keep strict failures visible. Never trade note integrity for faster screen updates. Where the vendor has changed behaviour, record the new baseline and rerun the relevant controls before accepting a difference.

### Packaging and delivery

For the existing format, [the builder](../firmware_patch/display_echo.py) uses `parse_update`, `image`, `patched_image` and `repackage`. Verify these assumptions afresh.

* Header `F0 41 3E 00 24`, erase operation `04 02`, data operation `29 00`, 32 decoded bytes per block. Seven low bytes at a time are followed by a high-bit mask, first byte in bit 6. Checksum is the low seven bits of the sum of the two operation bytes, page, block and decoded data. Application pages 08–0F cover `$8000–FFFF`. Reject any boot page or boot commit.
* Preserve original erases and unmodified packets. Add only required blocks inside verified erased application pages. Recalculate the version-specific adjustment to give zero CRC-16/CCITT-FALSE residue over the complete decoded ROM, initial value FFFF. Verify the whole diff against the allowed spans, including unchanged version data and interrupt vectors.
* For 3.24 r8 there are 801 original data blocks, ten rewritten and 25 added, giving 826 plus eight erases, 834 messages and 39,736 bytes. These counts and adjustment word are reference values only.
* Use a new exclusive-create filename identifying the vendor version and local revision. Decode the result and require byte identity with the raw ROM that passed regression. Rebuild independently, compare packages, rerun serial smoke and overlap tests on the saved bytes, and save the hashes, patch map, commands, logs and limitations. Never overwrite recovery material. Leave uploading to Paul.

## 6. Evidence and limits of the reference candidate

* **Cost at the emulated 2 MHz E clock.** The display scheduler used about 0.77% of the replay window. The normal r8 scanner adds 13 cycles per requested table over r7. An empty scan costs 825 cycles against 3,854 stock. Masked sections cost about 11 cycles per occupied claim, 27 for a successful pause and up to 18 for the optional extra request claim. Exceptional native completion can add nine stack bytes. The lowest stress stack-region write observed was `$17E2`. These figures are fixture measurements and estimates. Recalculate on a new layout.
* **Emulation.** All 58 observed overlapping edges reached the first board before F7. Worst overlapping single start or release to the first board was 1.471 ms. The 21-offset sweep left no r8 gates open. Thirty minutes matched 8,640 starts and 8,640 releases. Full-bank stress matched 222 native replies with at least 24 queue entries free. The strict running-status flood returned status 2 for different counts. Heavy overload still coalesces events, with deficits at some offsets. A native reply during takeover can be delayed. See [measurements and qualifications](11-r8-display-preemption.md#results-before-packaging).
* **Physical display.** With EDIT DISPLAY set to SYSEX, all 24 frames matched the routed emulator replay, including attributes. All 54 native replies matched r4D. OFF gave 15 correct summaries without temporary edit screens. Explicit external selection is strongly supported by the earlier routing controls and these results. The physical internal bus was never directly probed.
* **Physical note priority.** Both captures below passed 5/5 host overlaps, 17/17 display frames and 18/18 native replies. The returned messages were identical across the two runs. The first run preserved a 102.874 ms frame including an 87.097 ms packet interval. Paul heard normal notes, no hanging notes and no noticeable delays. CoreMIDI does not measure the time to an audible attack or release. The longest emulated frame was about 761 ms, and continuous activity may defer resumption indefinitely. Longer physical gaps, browser/controller tolerance and extended playing remain open.

### Private evidence to retain

All files in this table are relative to `mame/local/`. The two 3.24 replay inputs are pinned in [route_replay.py](../mame/route_replay.py). Preserve the original log files with timestamps and packet boundaries.

| Capture | Raw file |
| --- | --- |
| r4 comparison | `native-feedback-20261219-190217-828247.log` |
| r4D native reference | `native-feedback-20261219-195409-859622.log` |
| r8 stage 1 OFF | `native-feedback-20261219-220912-722823.log` |
| r8 stage 1 SYSEX | `native-feedback-20261219-221131-197421.log` |
| r8 stage 2 first and repeat | `native-priority-20261219-222109-880271.log`, `native-priority-20261219-222504-943500.log` |

For offline review only, keep the `--analyse` argument. Omitting it starts the live-test workflow.

```sh
python3 -B mame/native_feedback.py --r8 --analyse mame/local/native-feedback-20261219-221131-197421.log
python3 -B mame/native_feedback.py --priority --analyse mame/local/native-priority-20261219-222109-880271.log
python3 -B mame/native_feedback.py --priority --analyse mame/local/native-priority-20261219-222504-943500.log
```

For a future owner-led bench comparison adapt [the rack procedure](12-r8-rack-test.md) to the new verified application, known-good recovery image, compatible bank and menu settings. Recheck EDIT DISPLAY after updating. Establish native replies on the new version before interpreting a mismatch with the 3.24 reference. Run display tests before notes, check physical releases and listen at low volume. Keep destructive bank fixtures in MAME.

Further evidence is in [physical observations, sections 18–19](08-mks-70-display-output-research.md), [routing and RAM audit](09-display-routing-audit.md), [the note race and rejected alternatives](10-r7-note-release.md) and [r8 pre-emption](11-r8-display-preemption.md).
