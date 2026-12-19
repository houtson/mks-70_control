# MKS-70 / Vecoven emulator smoke tests

See the [r8 rack procedure](../docs/12-r8-rack-test.md) for the application upload, recovery and two separate live tests. **R8 is a potential candidate.** Both tests passed and Paul reported no hanging notes or noticeable delays. See the [firmware handover for future Vecoven releases](../docs/13-r8-firmware-handover.md).

The [r8 investigation](../docs/11-r8-display-preemption.md) gives the full regression commands. Run `python3 -B mame/priority_regression.py --bursts` for overlapping note starts, releases, chords, native takeover and 144 burst comparisons. The internal stream can carry board commands between private F0 and F7. Check the routed external bytes and the board gates independently.

See the [r7 regression commands and results](../docs/10-r7-note-release.md) for both capture replays, the 21-offset comparison, note and display collisions, bank stress and 30-minute endurance. The strict saturated running-status test reports a difference. `python3 -B mame/note_release_regression.py` separately checks the pending note sequence against transmitted gate commands.

The four user-supplied ROMs in `mks70/` match MAME's expected SHA1 and CRC32 values. They are ignored in Git. MAME calls the absent 4 KiB physical VFD controller ROM (`upd7538a-013_15179240.ic3`) undumped, so ROM verification passes as best available. The MKS-70 machine driver is preliminary and sound emulation is incomplete.

## Assigner SCI and physical MIDI Out

**The emulated MIDI Out UART observes the internal assigner stream.** The local driver bypasses module destination filtering. Earlier references to wire output below describe this UART. See the [routing audit](../docs/09-display-routing-audit.md) for the two supplied 8031 ROMs, setup substitutions, timing limits and the full comparison. Both routed experiments are on hold because of the saturated note results.

```sh
python3 -B mame/route_replay.py --capture r4
python3 -B mame/route_replay.py --capture r4D --dirty-control
python3 -B mame/voice_phase.py --versions stock r4 r4D r6
```

The first two commands compare captures with decoded UART traffic after applying the module routing decision. The third checks actual board gate commands after concurrent full-rate input, returning status 2 on adverse differences. See `local/audit/` for local traces. The optional `scan` version is an emulator-only race control with known functional differences. The commands use MIDI files without opening host MIDI endpoints.

## External SCI clock fix (18 December 2026)

MAME 0.289's MKS-70 driver did not clock the HD6303R assigner CPU's external serial communications interface (SCI). Vecoven 3.24 correctly selects external clock mode (RMCR 0x0c), but the queue stalled at 0xdec1/0xdec3. Changing RMCR to an internal clock was a diagnostic workaround, not a correct MIDI model.

`external-sci-clock-0289.patch` adds a 250 kHz clock device to the MKS-70 machine configuration. Each rising edge calls the existing CPU core's `clock_serial()` function, which divides by eight in external mode. This yields 31,250 bit/s, or 320 µs per 8N1 byte. No CPU instruction/peripheral implementation or firmware bytes are changed by this patch. Other Roland machine configurations are unaffected.

Hardware basis: the [Roland MKS-70 service notes](https://analogpolyphonic.com/public/files/roland-mks-70-service-notes.pdf), p. 11, show the MB63H149 gate array's SRCK signal and the external-clock-capable HD63B01V/HD63B03RP assigner CPU. The patch supplies the effective serial clock, rather than modelling the internal gate-array divider circuit. The 250 kHz rate follows from the MIDI line rate and the MAME HD6303R core's divide-by-eight; no physical board frequency measurement has been made.

## MIDI In and Out (18 December 2026)

`midi-ports-0289.patch` adds two standard MAME MIDI-port devices specifically
to the MKS-70 machine. MIDI In drives IC8's P2.3/RxD input and defaults to
idle high with nothing connected. The SCI TxD callback drives MIDI Out.
Both use the existing emulated 31,250 bit/s, 8N1 UART; incoming bytes are
not injected directly into RAM or the receive register. Other JX machines
retain their previous configuration. Hardware MIDI Thru is not modelled.

```text
Controller MIDI Out -> host virtual bus -> MAME MIDI In -> P2.3 / SCI RxD
Controller MIDI In  <- host virtual bus <- MAME MIDI Out <- SCI TxD
```

### Connect the Web MIDI controller on macOS

1. Open **Audio MIDI Setup**, choose **Window > Show MIDI Studio**, and
   double-click **IAC Driver**. Enable **Device is online** and add two
   distinct buses, e.g. **To MKS-70 Emulator** and **From MKS-70 Emulator**.
   Do not connect either bus to the physical MKS-70.
2. From the repository root, in a normal Terminal session, list the exact
   names visible to the local MAME executable:

   ```sh
   python3 -B mame/run_midi.py --list-ports
   ```

3. Start a live revision-3 emulator session using the names returned by
   the preceding command (these are examples; PortMidi may include the
   IAC Driver prefix):

   ```sh
   python3 -B mame/run_midi.py --mode echo \
       --midi-in "IAC Driver To MKS-70 Emulator" \
       --midi-out "IAC Driver From MKS-70 Emulator" --sysex
   ```

   Wait for the terminal to print "MIDI session ready". The launcher runs
   at real-time speed and loads the firmware into emulated ROM only.
   `--sysex` explicitly enables the global SEND/RECEIVE bits in temporary
   RAM once Vecoven reaches the patch screen; it does not configure all
   IPR/APR options. Use `--mode vecoven` for unmodified 3.24, or
   `--echo-syx firmware_patch/mks70_324_display_echo_r3_EXPERIMENTAL.syx`
   to load the exact saved experimental image. No output is routed unless
   explicitly named, and same-name input/output and the ambiguous "default"
   endpoint are rejected. Stop with Ctrl-C. Each launch has temporary
   configuration/NVRAM and does not save the user's actual patches.
4. Open your Web MIDI panel in a browser that supports Web MIDI/SysEx.
   Select the **To MKS-70 Emulator** bus as its MIDI output and
   **From MKS-70 Emulator** as its MIDI input; start with control channel 1.
   The existing panel accepts Roland/Vecoven feedback, but the new private
   display protocol is not yet integrated into the panel. To view the
   remote screen frames independently, use the receive-only
   `firmware_patch/monitor_display.py` with the From bus.

**Host connectivity limitation:** CoreMIDI client creation returned
268435459 in this execution session, and MAME reported no host ports.
The IAC-bus instructions have not been exercised here. No host MIDI
endpoint was created, opened or modified for the regression. The live
launcher was tested with a local MIDI file, including the Vecoven boot
and global SysEx enable; opening the virtual buses in a normal macOS
Terminal remains to be checked. Keep the two buses separate to avoid feedback.

### Verify live CoreMIDI automatically (normal macOS Terminal)

From the repository root, run:

```sh
python3 -B mame/live_midi_test.py
```

This creates two uniquely named temporary CoreMIDI endpoints (not permanent
IAC buses) using a small compiled CoreMIDI helper. It waits for MAME to
enumerate both exact names, then runs the revision-3 firmware at real-time
speed. The test independently captures all eight synthetic display
SysEx frames at the host destination and compares them to the CPU SCI
transmit-register trace. It then sends the 22-byte input fixture via the
host virtual source and compares it to the actual firmware's receive
register reads. It does not inject MIDI into the CPU registers.

No existing MIDI port, physical synth, persistent IAC configuration
or firmware updater is used. The helper closes its virtual endpoints and
MAME uses isolated temporary state. The run takes about 20 seconds;
the detailed result is saved to `mame/local/live-midi-test-last.log`.

- `PASS`: both host virtual MIDI paths verified.
- `FAIL`: an endpoint or firmware data-path test failed; inspect the log.
- `BLOCKED`: CoreMIDI or the required build tools are unavailable in the
  current process. Try a normal Terminal session.

The helper compiled successfully in the restricted development session,
but `MIDIClientCreate` returned 268435459 before any endpoints could be
created. The first normal Terminal run successfully enumerated both virtual
ports and received all 22 input bytes, but one of eight output SysEx frames
was lost: MAME's PortMidi byte assembler swallowed the first F0 after an
incomplete channel message, emitting the payload as CC data instead.
The original evidence is archived locally as
`mame/local/live-midi-test-first-run-failed.log`.

`portmidi-status-resync-0289.patch` corrects the host output assembler's
status-byte resynchronisation and preserves partially assembled channel
messages across real-time messages. It also corrects the system common
message lengths for F1 and F3 and clears running status after system
common messages. The original implementation reproduces the missing F0
failure in a focused test; the corrected implementation passes all four
cases. No Vecoven firmware bytes have changed. Run the corrected
executable's live test again to verify the entire host path.
A pass validates live CoreMIDI/PortMidi transport, not yet the browser
Web MIDI permissions, the permanent IAC buses or the musical effect of
the incoming IPR messages.

The output parser regression compiles the actual patched
`midi_output_pm::write` method with a stub PortMidi transport:

```sh
python3 -B mame/test_portmidi_out.py mame/.build/mame-mame0289
```

Use the actual source directory if `MKS70_MAME_BUILD_DIR` was overridden.

### Deterministic port regression (no host MIDI devices)

```sh
python3 -B mame/smoke_test.py --mode echo --midi-port-test
```

The test creates a temporary standard MIDI file containing Note On,
Note Off, CC, pitch bend and a documented Tone A cutoff IPR. It loads
the file through MAME's actual MIDI In image device and checks all bytes
read at the CPU SCI receive-data register. The output test samples the
actual MIDI Out image device's UART receiver (read-only saved serial state,
16 µs sampling) and compares complete, decoded SysEx frames against
the CPU's transmit-register frames. It also checks framing errors.
The test deliberately does not assert the musical/parameter effects of the
incoming messages, which are a separate firmware-validation milestone.

### Functional MIDI regression: actual edits, recall and concurrent traffic

```sh
python3 -B mame/functional_test.py
```

This runs **both** unmodified Vecoven 3.24 and the exact saved experimental
revision-3 application (SHA-256 pinned, CRC checked). Both use fresh temporary
NVRAM, the native external SCI clock and the MIDI In file device. The test
configures only the temporary MIDI menu bytes (control/part channels, global
SysEx, IPR/APR, Patch Program Change, modulation, compatibility and edit
display). No Lua code writes a Patch, Tone, edit/display buffer or MIDI
receive register. All Patch/Tone data is loaded by genuine MIDI BLD messages,
all edits are IPR and all recalls are channel Program Change. The fixture
contains two deliberately synthetic, distinct patches and two tones; the
owner's patch data is not used.

The test verifies the stored and live assigner buffers, correct Patch and
Tone A/B recall, wrong-channel rejection, and original PGR/APR replies.
During two bursts of 40 groups (32 bytes per group, 25 ms spacing, nominal
1,280 bytes/s or 41% MIDI line occupancy), it checks every cutoff write,
note-on/off table transition, modulation and pitch-bend register update.
The first burst begins 10 ms after Program Change, and overlaps actual
outgoing recall APR transmission; the second starts on the settled patch.
Every display frame is compared with the native character and attribute
RAM independently sampled when the CPU writes F0, and all tested SysEx
frames are compared against the actual MIDI Out UART decoder. It checks
convergence to the last rapid edit, settled edit screens, recall screens,
absence of consecutive duplicate display payloads, sampled queue bounds
and final queue drain.

**Results (18 December 2026)**

| Check | Original 3.24 | Display echo r3 |
|---|---:|---:|
| Incoming bytes received byte-for-byte | 2,984/2,984 | 2,984/2,984 |
| Two BLD patches and tones stored; saved records unchanged after edits | Pass | Pass |
| Independent A/B cutoff, Patch balance, wrong-channel rejection | Pass | Pass |
| Distinct patch recalls | 7/7 | 7/7 |
| Native recall PGR/APR frames | 42 | 42, byte-identical |
| Rapid cutoff edits after recall settled | 80/80 | 80/80 |
| Rapid cutoff edits starting 10 ms after recall | **78/80** | **78/80** |
| Note-on/off pairs, modulation, pitch bend | 80 pairs; 80 CC + 80 bend | Identical expected register updates |
| Follow-on IPR at 200 and 210 ms after final recall | 2/2 | 2/2 |
| Actual remote display snapshots (after 9.9 s) | N/A | 35 complete, exact, no consecutive duplicates |
| MIDI Out framing error (sampled UART) | None | None |
| Lowest frame-sampled queue free count | 110/384 | 60/335 |
| Queue drained, native SCI mode unchanged | Pass | Pass |

**Known original-firmware limitation:** the first Tone A and Tone B edits
in the immediate-recall burst are received by SCI but do not reach the
working edit buffers, in **both** firmware variants. The subsequent 78
edits arrive in order. This is an observed baseline limitation, not a
regression caused by revision 3, and the test deliberately reports it
rather than treating that scenario as an unqualified pass. For a remote
controller, wait for the last Tone APR of a recall and allow a short
settling interval before sending edits. A fixed 200 ms delay worked in
this fixture, but is not a universal timing guarantee.

Detailed independent traces are written to the Git-ignored
`mame/local/functional-vecoven-last.log` and
`mame/local/functional-echo-last.log`. On success the script prints that
no *additional* regression was observed; that does not imply permission
to flash. The sampled queue low-water mark is not a continuous minimum.
The two bursts exercise MIDI at a moderate load, not sustained maximum
line rate, full bank dumps, long held notes, every key mode or arpeggiation.
The actual sound-board forwarding and physical display remain unverified;
the preliminary MAME driver cannot establish the audible result. The
host CoreMIDI retest following the PortMidi patch is also still pending.

### Maximum-rate MIDI and complete bank stress regression

```sh
python3 -B mame/stress_test.py
```

This is a separate 37-second emulated-time test for each pinned firmware
image. It begins with all 64 synthetic internal patches and 50 user
tones sent as 114 contiguous BLD messages (10,234 MIDI bytes).
It then drives a 160-group unpaced mixed MIDI burst (5,120 bytes),
including Note On/Off, two cutoff IPRs, CC1 and pitch bend per group.
A separate note is held across the burst. The measured median RDR
interval is 320 µs/byte, and the span of each continuous burst agrees
with 31,250 bit/s, 8N1. No hardware MIDI endpoint is opened.

To test the actual bulk **output** path, Lua presses the emulated Write
button, advances the alpha dial using the SCAN0 bit-7 pulse (bit 6 is
direction; MAME currently labels both unknown), and presses Enter
twice on the displayed internal bank dump confirmation. It does not
jump to the firmware's internal dump function. During the dump,
another continuous mixed burst of 80 groups (2,560 bytes) exercises
the input path. Finally, 40 rapid PC requests at 50 ms spacing put
pressure on the transmit ring, followed by a settled recall and a
paced 40-group mixed burst at 16 ms/group (2,000 bytes/s, 64% of
MIDI's serial-byte capacity).

The test compares all 64 stored patch records (48 bytes each) and all
50 stored tone records (59 bytes each) at four checkpoints, and
independently checks every returned BLD record. The native BLD sender
converts numeric glyph bytes 0–9 within the first 11 tone-name bytes
to ASCII. Each synthetic tone fixture has a zero at offset 10, which
is correctly exported as ASCII '0' (50 known native differences
from the input records). Every other byte of the returned bank
matches the loaded fixture, and the entire 114-frame dump is identical
between the firmware images. The working-bank data is not altered
by the dump. This tests a native internal bank, not Flash-module
storage switching or cartridge banks.

Unlike the earlier frame-rate sampling, the stress harness observes
every completed write of the queue's 16-bit count and pointers,
checks that they remain within the actual ring, and counts wraps.
The independent MIDI Out UART decoder verifies **all** serial output
bytes during the test, not just SysEx. The script also checks the
actual note and performance register transitions, the edit
subsequences, final values, saved bank integrity, and the display
character/attribute RAM at each outgoing private frame.

**Measured results (18 December 2026)**

| Test | Original 3.24 | Experimental r3 |
|---|---:|---:|
| MIDI input byte-for-byte | 19,346/19,346 | 19,346/19,346 |
| Full internal bank loaded and retained | 64 patches + 50 tones | 64 patches + 50 tones |
| Panel-driven full bank dump | 114 BLD, 10,234 bytes | Identical 114 BLD, 10,234 bytes |
| Dump duration (first to last SCI write) | 3.495 s | 3.496 s |
| Full-rate mixed burst cutoff IPRs applied | 200/320 | **194/320** |
| Final values after full-rate burst | Correct | Correct |
| Cutoff IPRs during bulk output | 2/160, final values | 2/160, final values |
| Paced mixed burst at 64% line rate | 80/80 | 80/80 |
| Note pairs / modulation / pitch bend | 280 each + one held note pair | Identical expected register transitions |
| Rapid recall requests processed (final correct) | 15/40 | 15/40 |
| Native Roland SysEx (including all 18 recalls and bulk output) | 222 frames | All 222 byte-identical |
| All emulated serial output bytes, zero framing errors | 23,141 | 26,709 |
| Real private display snapshots, no consecutive duplicates | N/A | 71 |
| Minimum free TX slots (every count write) | 72/384 | 23/335 |
| Maximum occupied TX slots | 312/384 | 312/335 |
| Observed write-pointer wraps | 60 | 80 |
| Final queue drain and native SCI mode | Pass | Pass |

**Qualification:** both versions overwrite or coalesce intermediate
IPR values at continuous full wire rate. Revision 3 applied six
fewer intermediate edits (200 versus 194 out of 320; 100/100
versus 97/97 for A/B), although the final values, exact MIDI
receive bytes, notes/CC/bend register writes and native recall
output were correct. This measured additional coalescing is not an
unqualified pass. During bulk output both versions defer parameter
processing and apply only the last value for each tone afterwards.
The remote display then converges to the correct screen, rather
than mirroring every individual bulk progress message. Do not
send time-critical edits while a bulk operation is active.

The 64%-rate paced test passed every edit on both images. This is
a tested fixture, not a universal safe bandwidth claim; a controller
should start with conservative pacing (e.g. the previous 41% test),
coalesce redundant intermediate slider requests and wait for recall
feedback before editing. The reduced ring reached 93.1% occupied
but not literal saturation. Neither a continuously full queue nor
every key mode, sustained musical playback, arpeggiation, bank
switching, actual sound-board behaviour or physical MIDI timing
is certified by these tests. The held-note check is at assigner
register level only.

Detailed traces are kept in Git-ignored `mame/local/stress-vecoven-last.log`
and `mame/local/stress-echo-last.log`. Integrity assertions fail normally;
the script returns exit status **2** when r3 applies fewer full-rate
IPRs than the baseline, as observed. Investigate traffic-aware
display scheduling / reduced CPU overhead before treating full-rate
editing as equivalent to the original. Original and r3 firmware
images are unchanged; no physical synth or host port is used.

### Use the locally built executable

From the repository root:

```sh
mame/local/mame-mks70 -rompath "$PWD/mame" -verifyroms mks70
mame/local/mame-mks70 -validate mks70
python3 -B mame/smoke_test.py --mode stock
python3 -B mame/smoke_test.py --mode vecoven
python3 -B mame/smoke_test.py --mode echo
```

The smoke tests automatically select `mame/local/mame-mks70` if present. Otherwise they use the system MAME (which is expected to fail the Vecoven tests if it lacks the clock correction). Override the executable explicitly with `--mame-bin /path/to/mame`.

To test the exact saved experimental update rather than regenerating it:

```sh
python3 -B mame/smoke_test.py --mode echo --echo-syx firmware_patch/mks70_324_display_echo_r3_EXPERIMENTAL.syx
```

For an explicit deduplication negative control, the same command with
`firmware_patch/mks70_324_display_echo_r2_SUPERSEDED_DO_NOT_FLASH.syx`
must fail: expected one frame and received two in the initial phase.

The headless tests use temporary config, NVRAM and application data. They do not touch any physical MIDI device or flash anything. Lua replaces the emulated assigner ROM in memory and performs an emulated soft reset; the user's original Roland ROMs and Vecoven SysEx files are unchanged. The echo test regenerates revision 3 in memory from the pinned source, validates SCI transmit-data-register bytes and checks their cadence using emulated time (not host time). The optional MIDI port test additionally verifies the complete emulated serial paths. The tests use blank emulator NVRAM, not the owner's saved patches.

### Build or rebuild (macOS/Apple Silicon)

Requires Xcode Command Line Tools, Python 3 and Homebrew SDL2 (already available on the development Mac). No global installation is performed. The script downloads the pinned official [MAME 0.289 source archive](https://github.com/mamedev/mame/archive/refs/tags/mame0289.tar.gz), verifies its SHA-256, applies the SCI-clock, MIDI-port and PortMidi status-resynchronisation patches and builds only the driver subset containing the MKS-70, JX-10 and related JX-8P machines.

```sh
mame/build_local_mame.sh
```

It uses `mame/.build/` for source/build artefacts and installs the result into `mame/local/mame-mks70`, both Git-ignored. Override the build directory with `MKS70_MAME_BUILD_DIR`, compilation jobs with `JOBS`, or SDL2 location with `SDL2_ROOT`. The original installed Homebrew MAME remains untouched. The prebuilt executable is local-only and should be rebuilt on other machines.

### Negative control and diagnostic workaround

```sh
python3 -B mame/smoke_test.py --mode vecoven --mame-bin /opt/homebrew/bin/mame --expect-stall
python3 -B mame/smoke_test.py --mode echo --mame-bin /opt/homebrew/bin/mame --diagnostic-sci-override
```

The first command asserts the old external-clock stall; the second intentionally uses the old incorrect internal-clock workaround and skips timing validation. Neither is needed with the corrected driver.

## Results (18 December 2026)

| Test | Result |
|---|---|
| Legacy MAME, original Vecoven 3.24 | Confirmed stall in queue-empty wait (RMCR 0x0c) |
| Patched MAME, Roland stock ROM | CPU ran, register sampling passed; not proof of complete stock firmware boot |
| Patched MAME, original Vecoven 3.24 | Reached I-A1 patch screen; queue drained, RMCR remained 0x0c |
| Patched MAME, display echo r2 (negative control) | Duplicate detected: two frames instead of one on first update |
| Patched MAME, display echo r3 | 12 phases, eight expected 52-byte frames, zero unsolicited duplicates; all 32 characters, 32 attributes and channel matched |
| Native SCI transmit data register timing | Median 320.00 µs per byte; range 288.50–352.00 µs (r3 expanded regression); inferred 31,250 bit/s |
| MIDI In serial path | 22 fixture bytes (channel messages and SysEx IPR) received byte-for-byte at CPU RDR |
| MIDI Out serial path | Eight 52-byte display frames (416 bytes) decoded by the MIDI Out UART identically to SCI TDR; no framing errors |
| Live launcher | Boot and temporary SysEx SEND/RECEIVE enable passed using MIDI file; host IAC endpoints not verified |
| ROM set and driver validation | Best available ROMs verified; driver validation successful |
| Focused firmware patch tests | All nine passed |

Timing is inferred from TDR write intervals after the double buffer has filled. Small variations arise from CPU interrupt service and instruction timing. This verifies the emulated SCI throughput, not measured physical DIN MIDI signals. The MIDI In and Out devices are now attached and tested within MAME. Host CoreMIDI routing and the missing display controller remain unverified.

Real startup drains a sentinel location before the queue, raising the original free count to 0x0180 (not 0x017f). The initial experimental firmware's guard incorrectly assumed the latter as the steady empty count. Revision 2 introduced checking queue pointer equality and available capacity instead of the exact empty count. Revision 3 retains that guard and reserves 49 bytes for the exact last-transmitted snapshot and state (original ring capacity 384 bytes, now 335). Its post-startup free count is 0x014f; both original queue wrap sites were updated. Reduced MIDI burst capacity remains a validation item. Both old experimental files are superseded and must not be flashed.

## Remaining pre-hardware milestones

- Revision 3 suppresses duplicate snapshots in synthetic and real MIDI-driven editing and recall tests; a deliberate SEND/OFF–ON resync sends one snapshot. Consider making display echo independently configurable.
- Confirm corrected live macOS CoreMIDI routing and persistent IAC buses. The functional regression covers real IPR, BLD, PC, note/CC/bend traffic, recall feedback and moderate queue load; the full-rate and internal bank stress test now covers emulated Write/dial/Enter navigation, a held note at assigner level, complete bank BLD load/dump and rapid recalls. Investigate the measured extra full-rate edit coalescing, test literal queue saturation if attainable through genuine traffic, archived patches, other front-panel operations, all key modes, arpeggiation, Flash/cartridge banks and long-duration operation. Integrate the private display protocol into the Web MIDI panel, including a recall/edits guard.
- Confirm user-visible display text against the physical VFD and validate MIDI pacing on hardware.
- Establish backup and rollback before any physical flash. Correct serial timing is necessary, but not proof of overall firmware safety. The smoke test injects into RAM buffers, whereas the functional test drives MIDI commands through the emulated serial input; the stress test exercises emulated panel inputs, not the physical control panel; the undumped display CPU and incomplete sound emulation remain limitations.

### Receive-priority display scheduling investigation (18 December 2026)

The native SCI handler accepts MIDI bytes and stores pending application-level
IPRs; the main loop applies those staged values later. At sufficiently high
rates a new IPR can replace a pending one before application. The r3 display
service runs before the native MIDI dispatcher and performs a full snapshot
comparison plus 52 enqueue calls when sending a changed display. The
investigation did not change the SCI ISR, protocol, 335-byte queue or local
display routine. Three alternative scheduler settings are generated only as
temporary raw emulator ROMs; the default generator and saved r3 SysEx are
unchanged.

- `rx-pending`: before capturing, defer if native activity bit 7 of
  RAM $9d or either pending-edit byte $ab/$ac is nonzero. The guard does
  not clear any original flags. (Only bit 7 of $9d is examined.)
- `rx-quiet`: additionally defer while native activity countdown $d5
  is nonzero. Routine $c193 reloads it to 21 main-loop passes on detected
  MIDI status activity and decrements it once per pass. This is **not**
  a time-based timeout; the actual delay depends on workload.
- `rx-tail`: same quiet guard, but move the echo hook to the end of the
  main loop, after the native MIDI dispatcher; preserve both original
  main-loop calls and their order.

| Scheduler | Full-rate IPRs applied / 320 | Paced / 80 | Private frames | Native messages identical to 3.24 |
|---|---:|---:|---:|---|
| Original 3.24 | 200 | 80 | 0 | reference |
| r3 | 194 | 80 | 71 | yes |
| rx-pending | 201 | 80 | 64 | no (one intermediate flooded recall differs) |
| rx-quiet | 202 | 80 | 48 | yes |
| rx-tail | 202 | 80 | 48 | yes |

All three candidates passed the detailed fixture checks for 19,346
received bytes, full bank load/dump, all note/CC/bend transitions, ordered
IPR subsequences with correct final values, paced edits, queue bounds and
exact, deduplicated display snapshots. Only rx-quiet and rx-tail preserved
all 222 native SysEx frames in the comparative check. rx-pending returned
patch 30 instead of patch 31 for one of 15 intermediate flood recalls;
both reached the same final requested patch. Reject it as the preferred
candidate.

A second stress run with the full-rate burst delayed by 7 ms produced
200/320 original, 194/320 r3 and 200/320 rx-quiet; the latter again matched
all 222 native SysEx frames. Both quiet candidates also passed the separate
functional fixture, including 2,984 incoming bytes, 80/80 settled IPRs,
78/80 immediate-recall IPRs (original limitation), 42 identical native
recall frames and 21 exact private display frames. No change to native
bulk-time coalescing (only final 2/160 edits applied).

The downside: rx-quiet suppresses display frames during both the 1.64 s
full-rate burst and the 0.63 s 64%-rate burst. The next frame starts about
28 ms and 24 ms respectively after nominal burst completion. The screen
can remain stale during indefinitely sustained qualifying status activity.
The guard does not detect every byte of running-status input, and realtime
MIDI requires separate testing. Native activity countdown is a pragmatic
heuristic, not a proof of receive bandwidth or bounded display latency.

**Preferred emulator-only candidate: rx-quiet**, because it needs no
main-loop relocation or receive-ISR modification. The evidence removes
r3's additional coalescing in two tested timings; the two extra edits in
one run reflect scheduling sensitivity, not guaranteed improvement over
original 3.24. The next design/test step is to determine acceptable screen
latency under continuous notes, running status and controller sweeps,
and evaluate a bounded, lower-priority snapshot service if needed.
Ten focused instruction tests pass, including dirty-state preservation
when all four native guards defer and latest-snapshot transmission when
they clear.

Reproduce from the repository root (all commands are emulator-only):

```sh
python3 -B mame/stress_test.py --scheduler rx-quiet
python3 -B mame/stress_test.py --scheduler rx-quiet --full-rate-offset-ms 7
python3 -B mame/functional_test.py --scheduler rx-quiet
python3 -B -m unittest discover -s firmware_patch -p 'test_*.py'
```

Candidate logs use scheduler names under Git-ignored `mame/local/`; shifted
runs have an offset suffix. Candidate rx-quiet raw-ROM SHA-256:
`3147c9794a75c9f922b53074402a869ba6532606e2b1bc7589de8c2cd3039235`.
No new installable firmware has been produced, and no hardware flash or
physical MIDI tests were attempted.

### Revision 4 packaged application

Following the receive-priority investigation, r4 packages the exact
rx-quiet ROM into the original flash-update packet format:
`firmware_patch/mks70_324_display_echo_r4_EXPERIMENTAL.syx`.
The remote screen may remain stale during busy MIDI periods by design;
no forced-refresh deadline is implemented. The `--scheduler r4` option
in functional/stress tests loads the saved SysEx and verifies both its
package and decoded ROM SHA-256 before execution. Historical candidate
and r3 commands remain available. The full CRC residue is zero and the
version, vectors, bootloader and source application are unchanged.

The saved image passes the 12-phase smoke test, all eight exact private
frames, 22 serial input bytes and 416 decoded output bytes; native SCI
cadence is 320 microseconds/byte median. No physical hardware has been
flashed. See [firmware build and bench precautions](../firmware_patch/README.md).

The exact saved r4 package also passed both comparative regressions (exit
status 0): functional 2,984 receive bytes, all seven recalls, 42
byte-identical native recall frames, 80/80 settled IPRs and 21 exact
private frames; stress 19,346 receive bytes, all 64 patches and 50 tones,
all 222 byte-identical native messages, all note/CC/bend writes, 80/80
paced edits and 202/320 full-rate edits versus original 200/320.
The stress queue drained after 77 write-pointer wraps, with minimum 23
free slots of 335. All 48 display snapshots matched and were deduplicated.
Native immediate-recall and bulk-time coalescing remain as documented.

### 30-minute MIDI endurance and realtime validation

```sh
python3 -B mame/endurance_test.py --seconds 1800 --parallel
python3 -B mame/endurance_test.py --seconds 10 --parallel --running-flood
```

The first command loads the original and hash-pinned saved r4 applications
in independent MAME instances. It generates 180 ten-second cycles
containing four six-note chords per cycle, running-status note on/off,
CC64 sustain, CC1 modulation, pitch bend, paired Tone A/B cutoff IPRs,
MIDI Clock and Active Sense. Realtime bytes interrupt note number and
velocity pairs and SysEx payloads. MIDI Start, Stop and Continue are
exercised between chord sequences because Start activates the original
arpeggiator and changes the native note processing path. The temporary
sustain-receive settings for both parts are enabled after initial patch
recall (which reloads those flags). No performance buffer, note table,
saved patch or screen data is written by the test harness.

MAME normally expands running status in MIDI files. The fixture deliberately
uses MAME's length-prefixed non-meta event parser to schedule unexpanded
raw serial bytes. This is a test-only MAME-specific file, not a portable
SMF. The CPU RDR receipt is compared byte-for-byte to prove the transport
actually carried the required running status and realtime interleaving.

| 30-minute result | Original 3.24 | r4 |
|---|---:|---:|
| Exact received bytes | 138,052 | 138,052 |
| Note pairs written to assigner | 4,320 | 4,320 |
| Pedal transitions, both parts | 1,440 | 1,440 |
| Parameter edits | 1,440 | 1,440 |
| CC1/pitch-bend messages | 1,440 | 1,440 |
| F8 clocks received | 84,600 | 84,600 |
| FE Active Sense bytes received | 10,440 | 10,440 |
| Native Start/Stop/Continue ISR handler writes | 180/540/180 | 180/540/180 |
| Native arpeggiator clock counter increments | 6,660 | 6,660 |
| Native voice starts/releases (both modules) | 8,640/8,640 | 8,640/8,640 |
| Exact private display frames | 0 | 2,165 |
| Minimum TX queue free slots | 72/384 | 24/335 |
| Clean note/pedal recovery checkpoints | 180 | 180 |

All 180 r4 screen recovery checkpoints matched the original character and
attribute RAM. No consecutive duplicates, saved-record changes, queue
bound violations, incorrect final working values or residual active gates
were observed. The six native recall SysEx messages were byte-identical.
The endurance comparison also decodes the original SCI board selectors
F1/F9 and C0+voice / D0+voice note gate commands (see original ROM
routines $d3cd, $d4f7 and $df17). Both versions produce identical
per-cycle board/pitch/velocity/gate counts, and all other non-SysEx,
non-voice, non-selector bytes match. Raw native SCI output is **not**
byte-identical (82,443 versus 82,483 bytes, reflecting 40 extra board
selectors as well as timing-sensitive slot allocation/order). The
native SCI stream includes voice-board protocol; it is not a claim about
the physical DIN MIDI-only stream.

The additional running-status flood deliberately places two IPRs before
a continuous group of 140 note-on/velocity-zero pairs at DIN speed
(without repeated channel statuses, and with F8/FE interleaved).
Both versions receive exactly 1,724 fixture bytes, apply all 164 note
pairs (including the ordinary chords) at the assigner note-table level,
pass all ten IPRs, clear all voice gates and recover the display.
They **do not generate identical voice gate counts**: original
62 starts / 56 releases; r4 74 starts / 74 releases across the full
10-second fixture and both boards. All original per-cycle gate
semantics are represented in r4, with 30 additional gate commands.
Both coalesce numerous fast note transitions at native voice-processing
level; changes in scheduling phase change which survive. A private display
frame started at emulated t=20.755 s inside the running-status burst:
r4's existing status-activity guard does not detect every received data
byte. The stricter test therefore reports a qualified result (exit 2);
this is not proof of a lost-note regression, but does not demonstrate
full-rate voice equivalence or absolute input priority. No active gates
remain in either final decoded command stream.

The long run supports controlled bench testing at ordinary MIDI rates,
not a blanket determination of physical sound or latency. The emulated
voice-module/audio output remains incomplete, Active Sense timeout on
cable loss is not established, and sustained maximum-rate running-status
voice scheduling remains timing-sensitive. Consider one narrowly scoped
follow-up on receive-data-aware scheduling before flashing if absolute
note priority under continuous line-rate running status is required.
The r4 application and source/bootloader files have not been modified.

The detailed logs are under `mame/local/endurance-vecoven-1800s.log`,
`endurance-r4-1800s.log`, `endurance-comparison-1800s.log` and the two
`endurance-*-10s-running-flood.log` files. Voice-command semantic
comparison was applied to the recorded full-run traces after extending
the test script; the final script includes it directly.

## Physical display-feedback replay (19 December 2026)

`python3 -B mame/recall_feedback_repro.py` replays the saved physical channel-3 Patch/Tone recall and cutoff IPR command timing on stock 3.24, saved r3 and saved r4, using synthetic bank data. The variant `--modes r4 --ipr-mode 1` tests receive-only IPR; `--modes r4 --edit-display 0` tests no temporary edit display. `--reuse-logs` analyses a previously recorded matching trace. Requires the saved physical run IDs in `docs/display-feedback-tests.jsonl`. Logs and per-command JSON summaries are in `mame/local/recall-feedback-*`. All five runs received 581 exact bytes; independent UART and SCI TX agree in the measured phase; default native SysEx payloads are byte-identical across the three versions. The r4 physical IPR echo failure was **not reproduced** with SysEx edit display enabled: every tested Tone load and cutoff edit echoed. See [research and proposed firmware investigation task](../docs/08-mks-70-display-output-research.md#9-mame-replay-of-the-physical-d-004-failure--19-december-2026) for the measured results, limitations and next diagnostic work.

The replay also traces GU280 metadata `$1282–$128F` and its shadow buffer. `--modes r4 --gu280 4` selects the enhanced branch using synthetic emulated setting/cookie state; never use this option on real hardware. The default GU280-OFF and synthetic enhanced runs return identical native MIDI and mirror all measured edits, but demonstrate that the first two metadata bytes track screen and context even in original display mode. See the [GU280 investigation](../docs/08-mks-70-display-output-research.md#10-gu280-enhanced-display-investigation--19-december-2026) for findings and limitations.

`python3 -B mame/recall_feedback_repro.py --modes r4 --hardware-settings` validates all 21 *captured MKS-70* MIDI menu values by walking MAME's native panel and monitoring the menu formatter's RAM reads, then replays the original hardware commands with those values. It matches every captured menu string and native address. With the exact captured configuration, all measured recall and cutoff display echoes still succeed in MAME. See [hardware settings comparison](../docs/08-mks-70-display-output-research.md#11-exact-captured-hardware-midi-menu-comparison--19-december-2026).

### D-004 native-capture replay and diagnostic fault injection

`python3 -B mame/guard_investigation.py --cases baseline` replays the exact saved 16-command native capture timings with the 21 matched MIDI settings. `--short` restricts the fixture to one interleaved round; `--captured-data` uses Tone APRs from the rack and partially reconstructed Patch BLDs (including remapping the A1 Tone 83 data to a representable internal slot 43). No hardware output is connected. Isolated read-tap faults (`activity ab ac d5 hold queue free dirty`) modify only the scheduler's reads at its verified instruction PCs, only within IPR windows, preserving the native RAM/dispatcher. These tests demonstrate sufficient mechanisms, not the physical cause. The last Patch is an explicit recovery control.

```sh
python3 -B mame/guard_investigation.py --short --cases activity ab ac d5 hold queue free dirty
python3 -B mame/guard_investigation.py --short --captured-data --cases baseline rx-pending rx-tail
python3 -B mame/guard_investigation.py --cases diagnostic --diagnostic firmware_patch/mks70_324_display_echo_r4D_DIAGNOSTIC_UNVALIDATED.syx
python3 -B mame/guard_investigation.py --short --cases diagnostic-d5 diagnostic-ab diagnostic-dirty --diagnostic firmware_patch/mks70_324_display_echo_r4D_DIAGNOSTIC_UNVALIDATED.syx
python3 -B mame/diagnostic_regression.py firmware_patch/mks70_324_display_echo_r4D_DIAGNOSTIC_UNVALIDATED.syx
```

Logs under `mame/local/guard-investigation-*.log/.json`; diagnostics also pass existing functional/stress checks via explicit diagnostic-mode parsing and queue bounds. Normal tests still reject unexpected diagnostic traffic. Do not use the diagnostic image as a production update.
