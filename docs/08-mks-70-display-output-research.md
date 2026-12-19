# MKS-70 display output research

**Started:** 19 December 2026  
**Purpose:** Maintain a living reference for the original rack display, its remote MIDI representation and the eventual standalone controller display. Record real observations separately from emulator evidence and hypotheses.

## 1. Hardware baseline

| Item | Configuration |
| --- | --- |
| Instrument | Roland MKS-70 with Vecoven Flash module |
| Application | Vecoven 3.24, locally modified display-echo revision 4 (r4) |
| Bootloader | MKS 1.04, as supplied with application 3.24; unchanged |
| MIDI connection | Roland UM-ONE (original revision), bidirectional DIN MIDI |
| Remote receiver | Local Web MIDI controller, charcoal theme |
| Flash image | `firmware_patch/mks70_324_display_echo_r4_EXPERIMENTAL.syx` |
| Image SHA-256 | `46c89533ee200d30efef65bd1fccf6da038008c17d9d55be31f1e758f65581f8` |

On 19 December 2026, the owner successfully uploaded r4, exited the bootloader and returned to the normal A1 patch display. The web editor sent parameter changes successfully. After selecting UM-ONE as the web controller's MIDI input, the owner confirmed that remote mirroring worked. This is the first physical-hardware confirmation; it does not establish full display fidelity or concurrent MIDI performance.

## 2. Display representation and transport

The native display is represented in the application by 32 character positions and parallel attributes. The remote protocol preserves the lower seven bits of each character and the upper two bits of each corresponding attribute byte. This is a logical snapshot, not a recording of the electrical display bus or its instantaneous illumination.

| Zero-based byte positions | Meaning |
| --- | --- |
| 0–4 | `F0 7D 4D 4B 53` (private experimental SysEx signature) |
| 5 | Protocol version `01` |
| 6 | Control channel, encoded 0–15 (UI channels 1–16) |
| 7 | Snapshot command `01` |
| 8–39 | 32 character codes, in display order |
| 40–50 | 32 packed two-bit attributes, three per byte (last byte holds two) |
| 51 | `F7` end of SysEx |

For display position `i` (0–31):

```text
character[i] = frame[8 + i]
attribute[i] = (frame[40 + floor(i/3)] >> (2 * (i mod 3))) & 3
```

The original character codes and the attributes must be kept separately. Do not strip spaces or punctuation before analysing positions; leading and trailing spaces may be meaningful. Each frame is 52 bytes (about 16.6 ms of DIN MIDI transmission time, excluding interleaving).

### Update policy

- Requires MIDI SYSTEM EXCLUSIVE SEND enabled, a matching control channel and a selected MIDI input.
- Sends a full snapshot of a changed canonical display, including attribute-only changes; consecutive identical states are suppressed.
- The r4 scheduler favours MIDI receive activity and waits for quiet input and available transmit capacity. Intermediate display changes may be coalesced; no forced-update timeout is used.
- A receiver retains the last snapshot until another arrives; there is no heartbeat. A fresh screen change or SEND off/on can resynchronise a newly connected receiver.
- Native MIDI and musical parameter feedback remain separate; display messages are never echoed back to the instrument.

## 3. Native character and attribute decoding

| Encoding | Current interpretation | Evidence / status |
| --- | --- | --- |
| `00`–`09` | Digits 0–9 | Observed in emulator captures; web receiver renders as digits |
| `20` | Space | Emulator captures |
| `21`–`7E` | ASCII-printable characters | Current browser mapping; individual special glyphs not yet verified on hardware |
| Other character codes | Unknown; browser displays a middle dot placeholder | Needs physical mapping |
| Attributes `0`, `1`, `2`, `3` | Two native attribute bits per position | Transport and decoder verified in emulator; visual meanings not established |
| Literal `2E` | ASCII full stop, if present as a character byte | Not yet established as the tone-edit indicator encoding |

Native RAM references (specific to exact MKS-70 3.24 application): desired characters `0x1200–0x121F`, desired attributes `0x1240–0x125F`; comparison buffers `0x1220–0x123F` and `0x1260–0x127F`. The attributes are derived from native bits 7 and 6. The precise hardware interpretation of those bits must be confirmed. The browser currently retains them as per-cell `data-attribute` values but does **not** render native dot/cursor/blink semantics.

### Open issue D-001 — Tone-edit selection dot and flashing

**19 December 2026 — owner observation on real hardware:** the physical display uses a full stop (`.`) to indicate which Tone is being edited. The indicator sometimes flashes. The current remote display does not reproduce this indicator.

**Status:** Open; not yet captured as raw MIDI alongside the physical display. Do not assume the dot occupies a separate character cell, or that it is literally character `0x2E`.

Possible explanations to investigate:

- An independently controlled dot segment associated with a character position, represented by a native attribute bit.
- A native character code or display-control state that is not represented by the current glyph mapping.
- A flashing attribute or local display-controller behaviour; the physical blink phase is not included in the current snapshots.

**Next bench experiment:** Hold the Patch and other text constant as far as possible, switch between editing Tone A and Tone B, and capture the complete raw SysEx snapshots for both. Photograph or note exactly which character the dot is adjacent to and whether it is steady or flashing. Repeat with the same Tone selected when the indicator starts/stops flashing. If the physical dot moves but character bytes stay constant, compare attributes cell by cell. If the captured data does not change at all, investigate native display commands and missing state rather than guessing at a browser mapping. For flashing, record whether attribute changes are emitted or whether the physical display flashes autonomously. If autonomous, a verified attribute-to-blink mapping could allow local rendering without additional MIDI traffic.

**Acceptance:** The remote screen identifies the same selected Tone as the rack, in the correct position, with the correct steady/flashing behaviour; no extra MIDI transmissions are required solely to animate a locally rendered blink.

## 4. Reference captures (emulator, not physical hardware)

The following were captured from r4 in MAME and are maintained as executable fixtures in [`test/display_echo_fixtures.mjs`](../test/display_echo_fixtures.mjs). Text includes all 32 positions, including spaces. Attribute strings are decoded position by position, left to right.

| Capture | Text (quoted to retain spacing) | Attributes (positions 0–31) |
| --- | --- | --- |
| Patch recall | `I-A1 ALPHA PRESET          2   1` | `20000000000000000000000000000002` |
| Tone A cutoff edit | `I-A1 TONE-A  1  52 VCF FREQ   17` | `20000000000000000000000000000000` |
| Same recall text, changed attributes | `I-A1 ALPHA PRESET          2   1` | `20000000000000000000000001110113` |

These prove that attribute-only changes can be transported and distinguished. They do not prove what any attribute physically looks like, or explain the missing tone-edit dot.

## 5. Hardware investigation matrix

| Screen/state | Evidence needed | Status |
| --- | --- | --- |
| Normal patch recall | Patch number/name, A/B displayed information, exact character positions | Basic mirroring owner-confirmed; raw physical capture pending |
| Tone A vs Tone B edit | Selection dot position, character and attribute difference | D-001 open |
| Flashing vs steady selection indicator | Blink semantics, phase or attribute flag, update cadence | D-001 open |
| Parameter changes | Parameter number, label, value, edit/modified indicators, stepped and continuous values | Pending detailed physical capture |
| Patch edit / naming / menu navigation | Cursor position, flashing and special glyphs | Pending |
| MIDI / write / bank menus | Prompt text, status messages and transient screens (avoid writing user patches during research) | Pending |
| Rapid edits and sustained notes | Correct final display after traffic settles; no lost or stuck notes or audible glitches | Pending |
| Power cycle and SEND off/on | Initial snapshot, correct screen after reconnect/resync | Pending |

## 6. Capture and observation log

To capture raw display messages, enable **Show display SysEx** in the web controller's MIDI log, or use a receive-only MIDI monitor (e.g. MIDI Monitor on macOS). The latter can preserve complete raw frames even when they are rejected by the browser filter. Ensure no MIDI Thru/echo route sends received messages back to the rack. Avoid note and edit traffic during the first dot/attribute tests.

The existing offline decoder is `firmware_patch/monitor_display.py --hex "F0 ... F7"`. It prints the attributes, but currently uses placeholders for non-ASCII characters (including native digit codes); the browser has the more complete digit mapping. Keep the raw frame as the authoritative evidence.

For each new observation, append a dated entry with:

- **ID / date:**
- **Action and screen mode:**
- **Physical display:** exact text, indicated character position, dot/cursor/blink behaviour; photo if useful.
- **Remote display:** text, discrepancy and timing.
- **Raw SysEx:** full 52-byte hexadecimal frame(s); include time/order for flashing cases.
- **Decoded character and attribute differences:**
- **Conclusion:** confirmed mapping, hypothesis or unresolved question.

### 19 December 2026 — Initial physical validation

- Firmware r4 successfully starts on bootloader 1.04; remote display works once UM-ONE is selected as MIDI input. No raw hardware frame or photograph retained yet.
- Owner reports missing tone selection dot, sometimes flashing (D-001). Character/attribute mapping and blink behaviour remain open.

## 7. Implementation references

- [Firmware patch and wire protocol](../firmware_patch/README.md)
- [Firmware generator](../firmware_patch/display_echo.py)
- [Web receiver and glyph/attribute decoder](../webmidi/display-echo.mjs)
- [Web controller setup and logging](../webmidi/README.md#remote-mks-70-display-experimental-display-echo-firmware)
- [Emulator research and tests](../mame/README.md)
- [Controller specification](03-mks-70-controller-spec.md#display-and-synchronisation)

Use this document as the current display-fidelity research record; the firmware README retains the history of earlier emulator-only validation.

### Capture notebook

Use the receive-only [capture notebook](http://127.0.0.1:8765/capture/) with the controller server (`python3 webmidi/serve.py` from the repository root). Enable MIDI, select UM-ONE, change a rack screen, then choose **Capture current** or **Record 5 seconds**. The latter includes the most recent frame (with its original timestamp) as a baseline and up to 199 further frames if a baseline exists. Annotate the physical dot/cursor, Tone and flashing behaviour; save the observation. The server appends timestamped raw SysEx and independently decoded characters/attributes to `docs/display-captures.jsonl`, which is the shared evidence log. Saved captures are shown in the notebook. No MIDI output is opened by this tool.

### 19 December 2026 — First physical captures and PARAM discrepancy

Three observations survived the local web server stopping. The raw evidence is in `display-captures.jsonl` (all three on MIDI channel 3).

| Capture ID | Physical observation | Decoded attributes (non-zero positions, zero-based) |
| --- | --- | --- |
| `d955d393a5eb` | A2 BACK/FORTH CHASE: dot after 49 | Position 31 (`9`) = 2 |
| `1f0ed3d7b2d8` | Same screen: dot after 41 (Tone B) | Position 27 (`1`) = 2 |
| `6ed59b06c5d1` | C2 SLAP BACK PAD: C2 should flash | Position 2 (`C`) = 1, position 3 (`2`) = 1, position 31 (`1`) = 2 |

**D-001 finding:** The first two frames have identical character bytes. The only attributes that change are positions 27 and 31, and value 2 follows the physical selection dot. This is strong hardware evidence that packed attribute bit 1 (native `0x80`) controls the dot segment associated with the character. The third capture shows that value 1 (native `0x40`) corresponds to the observed flashing C2 characters. Render the dot without consuming a character cell; render flashing locally rather than generating new MIDI traffic. Attribute value 3 (both bits set) and the exact blink cadence/phase remain unverified. No firmware change is currently indicated for these two features.

**D-002 — PARAM button screen change not mirrored:** Owner reports that pressing PARAM changes the physical display but the web display does not update. No paired raw frame capture is available yet. The cause is unresolved: a snapshot might not be transmitted (display-dirty hook, scheduler or different native display path), or a transmitted frame might be rejected/not rendered by the web panel. First record a steady screen in the capture notebook, then start **Record 5 seconds** and press PARAM during the interval. Note exactly what the physical display changes to, and whether it remains there until the capture ends. Save even if the only frame is the pre-recording baseline. If a new frame arrives, compare its characters/attributes and channel; if none arrives, repeat with no other MIDI traffic, then investigate the PARAM display path in the emulator. Do not replace or reflash the currently working firmware until the failing path is understood.

### 19 December 2026 — Further flashing observations

| Capture ID | Owner's physical observation | Captured non-zero attributes (zero-based) |
| --- | --- | --- |
| `ac8d95445a8c` | Tone edit: `78` flashes because the Tone was modified. | None; positions 12 (`7`) and 13 (`8`) both value 0. |
| `e8236f138cb8` | Tone edit: `78` no longer flashing; capture looks correct. | None; exactly the same frame and original receive timestamp as the preceding observation. |
| `df41933c2b08` | Patch screen: `D4` flashing because the Patch was changed. | Position 2 (`D`) = 1, position 3 (`4`) = 1, position 31 (`8`) = 2. |

**D-001 update:** The D4 capture independently supports the per-position flashing bit (`0x40` native / 1 packed). The two Tone edit observations are not independent MIDI samples: both reference the identical frame received at `17:42:57.084Z`, even though saved at different times. The first observation therefore documents a physical symptom but does not establish that the Tone edit flashing attribute itself was zero at the time of observation. No new remote frame appears to have been captured between the two annotations. This could be a missing attribute-only refresh, a separate display control path, or simply the last snapshot predating the Tone edit. The cause is not yet established; do not infer special Tone-specific encoding from these two records alone.

**Next test (D-003 — modified Tone flashing):** Start with an unmodified Tone edit screen and observe the Tone number. Start a five-second sequence recording, then change one Tone parameter on the rack (avoid saving the Patch). Note whether the Tone number begins flashing, which parameter changed, and whether its value changes in the captured text. Save the sequence with the physical observation. Repeat with a change that stops the flashing if possible. Compare the new-frame receive timestamps and attribute positions 12–13. If the character change is mirrored but the flash bits remain absent, investigate the native display attribute source in Tone edit mode; if no new frame arrives, investigate alongside D-002. If repeated frames do not track the physical on/off phase while bit 0 remains set, local animation is appropriate.

### 19 December 2026 — Controlled Tone flashing comparison (D-003 resolved)

The owner repeated the Tone edit capture, suspecting the earlier matched frames were a mis-capture. These are independent receive events with distinct timestamps and identical 32 character codes (`I-D4 TONE-A 78  51 HPF FREQ    2`).

| Capture ID | Receive time (UTC) | Physical observation | Non-zero attributes |
| --- | --- | --- | --- |
| `57e757e01438` | 17:50:37.983 | Before edit: 78 not flashing | None |
| `dfcb4d5d0564` | 17:51:08.935 | After edit: 78 flashing | Positions 12 (`7`), 13 (`8`), 14 (space), all value 1 |

The packed attribute byte at frame offset 44 changed from `00` to `15` (binary `010101`), setting the low bit of each of its three two-bit fields. No other bytes changed. This confirms the firmware transmits attribute-only changes in Tone edit mode; the earlier identical capture was not reliable evidence of missing state. **D-003 is resolved for this tested screen.** The controller can use bit 0 for flashing and bit 1 for the dot independently per character. Exact flash cadence and combined value 3 are still untested. D-002 (PARAM screen change) remains open and separate.

## 8. Automated display feedback benchmark (D-004)

The [Display feedback test](http://127.0.0.1:8765/feedback-test/) automates normal controller-style VCF cutoff IPR edits and logs matching screen snapshots; run instructions are in [the web controller README](../webmidi/README.md#display-feedback-benchmark-physical-rack). The project server must be restarted after adding the result endpoint. Start with six isolated edits (1,200 ms between edits); only after all six are observed before the next edit does a selected rate sweep proceed (500, 250, 125, 100, 50, 25, 12 ms; ten distinct values per interval). The parser requires correct Tone, channel, parameter label/number and expected displayed cutoff. The cutoff display scales 0–127 MIDI to 0–99 (`floor(raw*100/128)`, checked against emulator TX_SCREEN traces). No writes or note events are sent. The test deliberately modifies an expendable Patch's edit buffer; recall it manually afterwards. Physical response time, misses, coalescing and final-state accuracy are to be recorded in `display-feedback-tests.jsonl`. This is the first measurement step before selecting a standalone-controller update policy; absence of a snapshot alone does not prove the edit was lost. Physical benchmark not yet performed.

### 19 December 2026 — Initial physical benchmark and hybrid display proposal

Three isolated benchmark runs (`54474ca1-ef1f-4e9b-9f19-991a16e1149e`, `e4f24534-c9f6-4f7c-bd29-7ce066178133`, `c7f8d63b-d581-47b9-849c-ce023dc784eb`) each sent a priming edit and six cutoff edits at approximately 1,202 ms mean spacing, on channel 3, Tone A, UM-ONE both directions. All three logged **zero incoming SysEx frames** (not merely zero matching values), so no latency or maximum reliable update rate can be inferred. The owner observed that the physical Tone number began flashing immediately after modifying the Tone but the rack did not switch to a parameter/value screen. The test confirms the need to distinguish native display behaviour from edit-value confirmation; it does not yet establish whether the initial flashing snapshot was emitted on each run.

The Vecoven manual (`JX_10_MANUAL_V3.21.pdf`, MIDI 52 EDIT DISPLAY in the JX-10 parameter table; check the MKS-70's displayed setting rather than relying on the numeric index) describes options including OFF, PG-800 and SysEx. Verify that the rack's EDIT DISPLAY setting includes SysEx and repeat a clean-Patch isolated test. First confirm return MIDI with a manual screen change in the benchmark's live display; after recall, allow traffic to settle. A previously modified Tone may already be flashing and consequently needs no new display snapshot. Do not conclude the firmware missed edits from the absence of parameter screens alone.

**Proposed controller architecture:** retain the raw native rack mirror as a separate state (Patch/Tone identity, menus, dots, modified/flashing indicators). Generate an immediate local edit view from the actual transmitted IPR (Tone, parameter, value, pickup state), using the existing parameter cache and distinguishing Sent from Rack-confirmed values. A matching inbound APR/IPR can confirm the value; a verified parameter screen may provide supplementary confirmation where its encoding is known, but a flashing Tone number only confirms a modified-state indication, not a particular value. Do not overwrite the raw mirror with synthetic text. The hardware OLED may prioritise the local view during control movement and revert to the latest native context after inactivity; actual timing and layout remain design choices. MIDI remains higher priority than visual updates. No firmware change is proposed for this architecture.

### D-004 follow-up — Recall feedback before parameter rate testing

The feedback benchmark now defaults to Patch/Tone recall. It alternates two selected internal Patches using Program Change, then two selected Tone numbers using the controller's Patch-level IPR Tone-load messages for both A and B independently. It primes each group and tests three measured changes at 2.5-second spacing, comparing expected Patch/Tone identity against private display frames and separately logging matching native PGR and returned APR. The owner-confirmed patch summary places Tone B at positions 26–27 and Tone A at 30–31 (zero-based). No saved memory is written; recall discards unsaved edits, so back them up before testing. Cutoff rate tests remain available for later. Software tests cover captured physical display identity, exact outgoing commands, separate A/B matching, native response classification and priming exclusion; hardware tests of this new routine are pending.

### D-004 physical confirmation — SysEx EDIT DISPLAY enabled

Owner set EDIT DISPLAY to SYSEX and observed the physical rack now displays incoming parameter changes. The four subsequent isolated runs at 18:17:02, 18:17:25, 18:18:13 and 18:19:20 UTC were automatically saved successfully, but each logged zero incoming SysEx frames. This confirms the physical display mode is controlled by the setting; it does not establish whether display echo is emitted for those edits, or whether the benchmark input is receiving the rack. The benchmark now presents live MIDI, SysEx and decoded display-frame counters, plus a clear automatic-save indicator. Before the next run verify a front-panel Patch change appears on the test page's live display (and increments its display-frame counter), then repeat the isolated test. If front-panel changes reach the benchmark but inbound IPR-driven display changes do not, investigate the scheduler or native display path on r4. If front-panel changes do not arrive, isolate the return MIDI path or test page rather than changing firmware.

### D-004 physical recall benchmark — 19 December 2026, 18:20 UTC

Saved run `f9a65f33-8034-4f75-babc-00fedb4f342c` used UM-ONE/channel 3 with A1/A2 and Tones 41/49. The owner confirmed that the physical rack changed display on the automated Patch/Tone changes and that a manual front-panel Patch change was mirrored by the test page.

| Group (3 measured changes, 2.5 s apart) | Private matching screens | Native matching PGR | Native APR | First matching display latency |
| --- | ---: | ---: | ---: | --- |
| Patch recall | 3/3 | 3/3 | 9 (Patch + both Tones per recall) | 178.1–178.8 ms |
| Tone A load | 0/3 | 3/3 | 3 | No private display frame |
| Tone B load | 0/3 | 3/3 | 3 | No private display frame |

The priming Patch also returned a valid complete display, giving four private frames in the whole run; neither Tone-load priming step nor any measured Tone load produced a private display frame. All eight Tone loads (including primes) returned native PGR and APR. The native Tone PGR arrived about 39–41 ms after the command. Thus the issue is not an absent return MIDI connection or a private display parser mismatch for these Tone loads: there are no private frames in the raw log, even though native Tone feedback confirms reception and the owner observes the physical screen changes. Seven previous isolated cutoff runs returned no SysEx, including runs with SysEx EDIT DISPLAY enabled. The manual front-panel and automated Patch successes give a positive control for the MIDI return path, but repeat isolated cutoff with a live preflight to confirm in the same configuration.

**Investigation priority:** incoming Tone-load and parameter IPR handling in r4, particularly whether the dirty flag is set and whether receive activity / pending edit conditions ever clear in the quiet scheduler after IPR. Reproduce actual channel-3 Patch and Tone-load commands in the emulator, trace display character/attribute RAM, dirty/valid flags, holdoff, receive activity flags and queue state, and compare r3 versus r4 without changing hardware firmware. Distinguish a skipped hook from indefinite scheduling suppression. Native PGR/APR remains the authoritative confirmation of Tone recall and parameter cache, independent of private display echo. No reliable display update rate can yet be inferred for IPR edits.

## 9. MAME replay of the physical D-004 failure — 19 December 2026

### Method and reproducibility

Added `mame/recall_feedback_repro.py` and `mame/recall_feedback_repro.lua`. The fixture reads the exact TX bytes and timing from physical recall run `f9a65f33-8034-4f75-babc-00fedb4f342c` and cutoff run `6c07b96f-0eb4-409d-9d78-f5c6196885ef`. The control channel is 3 as in the rack tests. MAME loads synthetic, valid Tone data into slots 39/41/49 and Patches A1/A2 before starting; A2's A=49/B=41 matches the rack. A1 and the actual sound parameters are not an exact copy of the physical bank. A positive-control Patch recall precedes the cutoff sequence and follows it. Lua writes only the ROM and initial MIDI configuration; all load/recall/edit commands enter the emulated SCI via MIDI. No physical MIDI output or firmware flash is performed.

```sh
python3 -B mame/recall_feedback_repro.py
python3 -B mame/recall_feedback_repro.py --modes r4 --ipr-mode 1
python3 -B mame/recall_feedback_repro.py --modes r4 --edit-display 0
```

The tests use the exact pinned stock 3.24, saved r3 and saved r4 ROMs. The default emulator configuration is the existing functional test's MIDI setup, adjusted to channel 3 and EDIT DISPLAY=2 (SysEx). Two additional r4 runs use receive-only IPR and EDIT DISPLAY=OFF respectively. Full state, character/attribute RAM, dirty/hold/valid transitions, SCI TX/RX and the independent MIDI Out UART are logged in Git-ignored `mame/local/recall-feedback-*.log`, with per-command JSON summaries in matching `.json` files. All five replays verified all 581 received bytes and command-start timing. During the measured phase (after synthetic bank setup) the independent receiver decoded the same complete frames as CPU TDR without a framing error. The independent wire monitor missed four early setup-phase r3/r4 frames, so wire equality is explicitly limited to the measured phase. Stock, r3 and r4 sent byte-identical 52 native measured SysEx frames in the default setup.

### Results — number of commands with at least one private display frame

| Configuration | Patch recall (3) | Tone A load (3) | Tone B load (3) | Cutoff IPR (6) |
| --- | ---: | ---: | ---: | ---: |
| Physical r4, owner reports SysEx edit display | 3/3 | 0/3 | 0/3 | 0/6 |
| MAME stock 3.24 (no private echo by design) | 0/3 | 0/3 | 0/3 | 0/6 |
| MAME r3, SysEx | 3/3 | 3/3 | 3/3 | 6/6 |
| MAME r4, SysEx | 3/3 | 3/3 | 3/3 | 6/6 |
| MAME r4, SysEx + receive-only IPR | 3/3 | 3/3 | 3/3 | 6/6 |
| MAME r4, EDIT DISPLAY OFF | 3/3 | 3/3 | 3/3 | 0/6 |

The physical command groups come from the two different saved hardware runs identified above; the physical cutoff return path was verified separately by manual Patch change, not inside that exact cutoff run.

In normal MAME r4, each of the six measured Tone loads and six cutoff edits emitted two complete display frames: the temporary edit display and the settled Patch summary. Tone load e.g. `I-A2 31 A  TONE NUMBER        49` returned to `I-A2 REPRO A2             41  49`. Each cutoff edit showed the expected value 10–15. First complete private frame latency from nominal command send: Patch recall ~170–171 ms; Tone load ~78–79 ms; cutoff ~55–56 ms (r3 ~38–39 ms). Physical host-observed Patch recall was ~178–179 ms; emulated wire time excludes host and interface overhead. Tone A and B both returned PGR/APR in the emulator and on hardware. With EDIT DISPLAY OFF, the cutoff priming edit emitted one attribute-only frame when the modified flag changed; subsequent six edits still reached the edit buffer but native character/attribute RAM did not change. No repeated private echo is correct in that mode. Tone load still changed the summary and emitted one frame per measured load, so OFF does **not** reproduce the hardware's Tone-load failure.

**Conclusion:** Reproduced the user's MIDI command sequence and native screen transitions, but **did not reproduce the missing IPR-triggered display feedback with EDIT DISPLAY=SYSEX**. Receive-only IPR is also not sufficient to cause it. In MAME r4, the dirty flag is set and cleared; e.g. first measured Tone A load sets `$162C` at 29.0275 s and clears it at 29.0726 s before transmitting. On quiescent samples `$9D` bit 7 is clear, `$AB/$AC/$D5` are zero, the queue is empty (335 slots free) and snapshot valid. The r4 guard is not indefinitely stuck in this fixture. The root cause on real hardware remains unknown. The missing front-panel MCU ROM in MAME, unknown exact physical MIDI configuration/traffic, synthetic bank and lack of the physical flash boot environment are important differences. A standalone MAME success is not proof of hardware parity.

### Proposed firmware investigation task: D-004 / IPR-triggered display echo absent on hardware

**Objective:** Identify why received IPR changes update the physical screen and/or native Tone PGR/APR but produce no private display snapshot on the physical r4 application. Restore reliable final-state feedback when the MIDI path becomes quiet, without prioritising display latency over musical MIDI or introducing a forced timeout. Keep native PGR/APR and display transport separate.

**Boundaries:** No production firmware change or flashable candidate until a missing-payload cause is demonstrated; no bootloader changes. Use the current validated r4 binary and stock 3.24 for comparison. Preserve the current 52-byte protocol, exact deduplication, original MIDI semantics and quiet-input priority unless a proven change requires otherwise. A diagnostic build, if justified later, is separate and explicitly experimental, with backup/recovery and CRC/checksum verification before a controlled hardware test.

**Work packages**

1. **Match physical conditions.** Capture EDIT DISPLAY, Compatibility, SysEx/IPR/APR receive/send, Patch PC settings, control and note channels, key mode, current display mode (Patch versus Tone edit), display hardware type, and any realtime/active-sense traffic. With only UM-ONE and the benchmark connected, save raw input/output traces for a clean Patch recall, one Tone A load, one Tone B load and a cutoff IPR, leaving a five-second gap between actions. Confirm the native panel and the test notebook's live display before each sequence. Repeat from the front panel. This distinguishes a genuine missing private frame from a configuration issue or an unexpected edit screen.
2. **Emulator matrix / trace.** Replay that exact profile and timing. Trace execution of display-output entries `$804A`/`$80EB`, dirty write `$162C`, periodic holdoff `$162D`, valid/cache `$162E` onward, SysEx SEND `$135C` bit 1, activity `$9D` bit 7, pending `$AB/$AC`, activity countdown `$D5` and queue pointers/free count `$90/$92/$94`. Include screen RAM `$1200`/`$1240` and real MIDI TX. Investigate which native routines set/clear the flags; compare r3, r4 and the temporary `rx-pending` variant (removes only D5 guard, not yet a hardware candidate). Sweep the relevant receive/compatibility/display modes and isolated vs realtime input. An emulator-only controlled guard hold can prove suppression mechanics but must not be presented as reproduction of the physical cause.
3. **If still hardware-only, design a narrowly scoped diagnostic.** Prefer a small, opt-in diagnostic firmware image exposing latched per-reason deferral counts, dirty/capture counters and last guard snapshot from a read-only query, collected at the moment of the missing update. Audit RAM/ROM and interrupt safety first; diagnostic output must share the idle MIDI path, avoid self-induced feedback and never add a deadline that competes with notes. Consider separate logic-analyser observation of DIN and the existing display bus if safe access is available; avoid intrusive changes to a working unit. Verify that the diagnostic itself doesn't alter the result. Compare the physical trace with MAME to identify a stuck guard, missed display hook, unsupported display format, or another evidenced cause.
4. **Select minimum fix and regress.** Only after isolating the cause: e.g. if dirty is not set, cover the proven native path; if a guard falsely remains asserted after idle, replace/refine that guard based on genuine pending input (do not simply delete the guard, poll continuously at high overhead or add a forced display timeout). Retest exact replay, recall/parameter edit, bank transfer, deduplication, SEND off/on, concurrent notes, running status and endurance using existing suites. Do not claim an IPR was dropped merely because a display update was coalesced. Preserve physical display and native messages/notes.

**Proposed acceptance criteria:** 20/20 isolated Patch recalls, 20/20 Tone A loads, 20/20 Tone B loads and 20/20 changed cutoff IPRs at 1.2-second spacing on the physical rack with EDIT DISPLAY=SYSEX, matching expected native screen/value and attributes whenever changed. Include no-op edit/deduplication checks and final screen after the temporary edit display returns to Patch summary. Native PGR/APR remains correct; no extra feedback loops. Measure latency and require the latest screen to appear in ordinary quiescent periods (e.g. within 500 ms of the final meaningful screen change in the isolated fixture, as a measured validation target, **not** a forced scheduling timeout). During continuous traffic, allow coalescing and indefinite display deferment; verify the first truly idle period restores the latest state and musical data is not degraded. Compare baseline and any fix in MAME and real-hardware paced/playing tests; no lost/stuck notes, no additional native message regression, no bank corruption, and repeat power-cycle/recovery validation. Record trace and reproducible case before authorising flash.

**Deliverables:** physical settings/trace record; replay fixture and trace comparison; root-cause evidence; proposed minimal patch and rationale; targeted regression and bench acceptance matrix; separate flashable candidate only if approved after validation. The existing firmware remains unchanged at this investigation/scoping stage.

## 10. GU280 enhanced display investigation — 19 December 2026

### Compatibility and purpose

Vecoven added GU280 support in 3.11 and deliberately defaulted it off from 3.12 for users without the replacement display; 3.15 adds a boot-time invalid-settings check. The contributed local v3.21 manual, MIDI parameter 54 GU280, lists OFF and 25/50/75/100% brightness. Vecoven's FAQ identifies non-OFF GU280 mode as a cause of garbage on the original display; holding ENTER on power-up resets the GU280 setting to OFF. **Leave GU280 OFF on this original-VFD instrument.** The Super Synth Projects replacement is a separate microcontroller interpreting additional data sent from the assigner and laying out the replacement LCD/OLED/VFD. Its enhanced modes show more information, e.g. simultaneous Upper/Lower Tone parameter displays and persistent Flash bank identity. It does not document an external MIDI stream carrying all the enhanced UI information; the display-board firmware update via SysEx is a distinct mechanism.

Sources: [Vecoven release notes](https://www.vecoven.com/superjx/superjx/release.html), [Vecoven FAQ](https://www.vecoven.com/superjx/superjx/faq.html), [local v3.21 manual](JX_10_MANUAL_V3.21.pdf), [Super Synth Projects enhanced screen examples](https://supersynthprojects.com/super-jx-display-replacement/example-display-layouts/), [display engineering](https://supersynthprojects.com/super-jx-display-replacement/design-engineering/), [Flash bank display and reset instructions](https://supersynthprojects.com/roland-superjx-maintenance/superjx-flash-module-installation/).

### ROM evidence (exact 3.24 application)

- The selector near `$8023` tests `$1376` (GU280 setting) and a native two-byte cookie `$7FFE–$7FFF = F4 4F` before choosing enhanced display routine `$80EB`; otherwise it chooses original `$804A`. Our existing r4 hooks both refresh entry points, but its MIDI snapshot only captures the 32 character and 32 attribute positions.
- The enhanced routine at `$816B–$81B2` additionally compares fourteen seven-bit values at `$1282–$128F` with shadow `$1290–$129D`. For changed entries it sends an index command `$F0 + index` and the value, then a terminator `$FF`, using the native display serial output routine `$81B3`. These are **internal display commands, not MIDI SysEx**. This is from static opcode inspection; a full bus trace and semantic decoder are still outstanding.
- The enhanced routine assembles `$1284` from `$7FFD` (low five bits shifted left, OR `$40`, with a state bit from `$9E`) and copies `$12DF` into `$1285`. This looks consistent with enhanced bank/state information but bit semantics need verification. `$1282` and `$1283` have native producers elsewhere in the ROM; they can be examined without enabling the enhanced bus path.

### Emulator experiment: metadata available with original VFD mode

Extended `mame/recall_feedback_repro.py` / `.lua` to record the desired and comparison metadata buffers on each change. Run normal r4 and a synthetic enhanced mode in MAME only:

```sh
python3 -B mame/recall_feedback_repro.py --modes r4
python3 -B mame/recall_feedback_repro.py --modes r4 --gu280 4
```

The latter sets `$1376=4` and the native cookie in **emulated RAM** to select the enhanced path, not a test on a real VFD or a verified front-panel brightness setting. Both runs received 581 exact MIDI bytes, emitted 88 measured SysEx frames (52 byte-identical native and 36 private), and mirrored 3/3 Patch recalls, 3/3 Tone A, 3/3 Tone B, 6/6 cutoff edits. The actual physical IPR display echo failure remains unreproduced. The display controller itself is not fully emulated.

| Screen / action | `$1282–$1283` with GU280 OFF | Same with enhanced path |
| --- | --- | --- |
| Initial Patch summary | `41 3F` | `41 3F` |
| Tone number edit | `44 1D` | `44 1D` |
| Cutoff edit | `45 1E` | `45 1E` |
| Return to Patch summary after cutoff | `41 1E` | `41 1E` |
| Bulk load | `57 3F` in fixture | `57 3F` |

Metadata logs demonstrate `$1282` changes with screen type and `$1283` appears to describe a parameter/context index. In this example `$1283` retains the previous parameter code on returning to the Patch screen, so it must be interpreted with the screen type. The displayed parameter number 52, IPR address `$22` and metadata code `$1E` are distinct; do not assume the latter is the SysEx parameter address. Other metadata bytes differed by mode: e.g. enhanced `$1284–$1285` became `40 03`, whereas they remained zero in the original mode. `$1286` also changed during the cutoff sequence only in the enhanced synthetic path. No complete field mapping is established.

**Promising design option:** preserve the original VFD and investigate a versioned supplementary remote metadata message or extend the native snapshot schema after mapping useful fields. Read only metadata already computed in original mode where possible; if mode-dependent bank/brightness/context data is required, determine the native source variables and assemble an equivalent remote representation independently of the physical display selector. Do not enable GU280 on the real VFD, transmit raw display-bus commands over DIN, or add a periodic flood of redundant messages. Prioritise MIDI notes and preserve compatibility with existing 52-byte snapshots. Next steps: map screen code/parameter indices and bank/selection/modified-state fields across real display menus in MAME, verify that metadata-only changes can be detected when needed, and decide what materially benefits the standalone OLED beyond native APR/IPR plus the current mirror. No production ROM or hardware was modified.
