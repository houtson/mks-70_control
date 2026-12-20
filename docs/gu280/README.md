# MKS-70 Flash 3.24 controller investigation

This is an offline study of the existing assigner and r8. [Review brief](../14-gu280-controller-review.md) · [Image identities and r8 constraints](../13-r8-firmware-handover.md)

**Keep r8 and leave GU280 off on the original VFD.** The existing echo identified every completed Tone parameter entry in the panel test. Native MIDI supplies exact values for some actions that the display rounds or suppresses. Two gaps remain after a missed change or a late connection. The receiver cannot reliably identify the active Flash bank from the settled screen or recover the precise live edit buffers from display data. No additional firmware is proposed for installation.

The fastest way to inspect the evidence is to compare the `missed`, `pair`, `twin` and `dirty` rows in [RAM samples](samples.csv) with the same runs in [routed output](routed.csv).

## 1. Tone parameters and formatting

The [parameter index](parameters.csv) links each Roland panel number to its IPR byte, both live RAM addresses, ROM descriptor, formatter and first value cell (one-based). Its final column selects a column in [the display scales](scales.csv). Read values as **text**, including leading zeroes and signs. The scales use the first tested descriptor as an identifier for each distinct sequence of displayed values. Different records can share a scale.

At `$BEB7`, the assigner reads a seven-byte record via `$1481`. Bytes 0–1 point to the label, +2 indexes the current edit buffer via `$1483`, and +3–4 point to the formatter. Across the 44 Tone records, +6 equals the IPR address and +5 numerically equals `$80 + (IPR − $0B)`. This matches the NRPN numbering in the [project reference](../02-mks-70-vecoven-firmware.md). That correlation does not establish how every consumer uses byte 5.

- **Levels.** `$82B5` indexes the 128-entry table at `$CBA9`. Raw 0 and 1 both display 00, 63 displays 49, 64 displays 50, and 124–127 all display 99. Inverting a displayed value loses information.
- **Coarse tuning.** `$831F` masks with `$7C` to select a four-character entry at `$95F0`. There are 25 distinct readings from −12 to +12.
- **DCO2 fine tuning.** `$832F` handles sign and centre before reusing the level table. Raw 63, 64 and 65 display −00, 00 and +01 respectively. A numeric conversion would lose that distinction.
- **Selectors.** The four-character strings beginning at `$94A6` supply the displayed labels. The DCO waveform order is NOIS, SQUA, PULS, SAWT. The LFO table ends in SINE. These differ from Saw/Square at raw 32/96 and Triangle at raw 64 in [the panel definition](../../src/panel_controls.def). This identifies differences in naming and ordering only. A rack display check and an isolated oscillator or modulation measurement are separate tests. Keep stored values and defaults unchanged.

**Sweep result.** All 5,632 Tone A IPRs (44 × 128, 50 ms spacing) reached the expected formatting record with the unaltered input byte. Sampling the desired screen 25 ms after each scheduled command produced 12 distinct scales. The first 20 samples were obtained from a corrected repeat of the first parameter because the initial sampler started one second late. The previous [A/B sweep](../gu280-r8-tone-probe.csv) separately checks group selection. Neither run proves that every intermediate screen reaches DIN or that the voice board distinguishes all 128 settings. For example, chorus displays 2 across raw 64–127.

## 2. Flash bank and modified state

At `$8211` the original path renders the low five bits of `$7FFD` plus one. With GU280 enabled, the pass beginning near `$816C` instead supplies `$40 + 2 × bankIndex + ($9E & 1)` in `$1284`. These are distinct from the I/C Patch slot, pending group and bank modification flag.

| Internal index | Original r8 transient | Enhanced bus pair at A focus |
| --- | --- | --- |
| 0 | FLASH BANK 1 | `F2 40` |
| 15 | FLASH BANK 16 | `F2 5E` |
| 16 | FLASH BANK 17 | `F2 60` |
| 31 | FLASH BANK 32 | `F2 7E` |

The bank tests used two independent methods. First, set the emulated index and press VALUE twice from the normal Patch screen. The second press left selection and reported the current bank in original mode. The enhanced run emitted indexed changes on the internal display bus, with no temporary banner. Second, use the normal panel selector on clean synthetic memory. VALUE then 8 selected 16, VALUE then A selected 1. With the capacity flag `$A3.6` supplied artificially, VALUE then Forward then A or 8 selected 17 or 32. Forward set `$A2.5` and Back cleared it while `$A2.4` was set. The bank index changed only on selection. The flashing I and dotted hyphen describe the choice in progress. [Vecoven's Flash guide](https://www.vecoven.com/superjx/downloads/files/SuperJX-flash.pdf) describes these indicators.

**What a late receiver misses.** With the same synthetic Patch and Tone slots, the complete 52-byte returns after banks 1, 16, 17 and 32 were identical. In a separate run, turning SEND off in emulated RAM, selecting 16 from 1, waiting for the summary and restoring SEND produced exactly the same summary bytes as before. VALUE twice then reported 16. Selecting a missing cartridge produced an error with `$1282=57`, the same class as the bank message. Only accept the explicit numeric bank banner. Treat bank identity as last observed and invalidate it on a known gap. A missed change can be invisible even when the current Patch name looks plausible.

**Modification.** The fixture's first Tone bulk load set `$7FFD.7` through `$CD24`. The original renderer tests it at `$83C6` and lights the dot at I. Changing 1F to 9F left bank 32 unchanged and added that dot. The save path clears it at `$E03E` before programming and sets it again on error. It is a bank-level dirty flag, not a report of live Tone edits or successful storage. `$E076–$E098` also uses the index temporarily during copy. A future reader would need a stable post-operation sample.

MAME exercises the assigner and its menu handler. It does not reproduce actual daughterboard storage, cartridge presence or persistence through power loss. The matches above demonstrate formatting and the selector logic. Bank contents, successful storage and reset behaviour on hardware remain unverified.

## 3. Interpreting the current r8 echo offline

A disposable decoder checked frame length, signature, version, command, test channel, terminator and packed bit limits. It accepted a Tone parameter only with a recognised slot header, explicit TONE-A/B, valid Tone number, complete two-digit parameter number, matching label and a value belonging to the mapped scale. It interpreted native glyphs 0–9 separately from ASCII. No receiver was installed.

| Test input | Outcome |
| --- | --- |
| Earlier 96 decoded r8 screens rewrapped with neutral attributes | All 96 matched the expected part and IPR address. Each of six deliberate corruptions per screen was rejected. This checks text recognition, not the original packet transport. |
| Independent panel entry of every number on A and B | 88/88 completed entries matched the requested parameter and the live record. All 88 partial entries were left unclassified. |
| Nine other emulated sequences, 161 display packets | 15 Tone-parameter matches and 146 other screens. No disagreement with the sampled screen class and formatter in this set. |
| Four saved physical r8 captures, 73 displays | All 19 visible Tone A cutoff screens recognised. The other 54 were left alone, including the six Patch-level Tone-number changes. This set covers just one sound parameter. |
| Rapid alternating edits | 60 primary format calls for 60 IPRs spaced 12 ms apart. Only the final B resonance screen (77) and the return appeared for that burst. |

**Partial entry matters.** After pressing 5 to begin entering 52, class 45 and the old DCO label remained while the number was incomplete. Wait for both digits. On the three dial steps from cutoff 89 to 92, native IPR values 90, 91 and 92 appeared. The screen showed 70 for two consecutive steps and r8 correctly suppressed one duplicate. An OLED can highlight the control from a recognised frame, but it needs raw feedback for the pickup point. Keep the controller's chosen edit target independent of the rack cursor. Fall back to the original glyphs and attributes for unfamiliar screens.

The 5,632-input sweep produced 1,631 routed Tone screens and one final summary after the start of the sweep. That is consistent with coalescing and deduplication. Treat snapshots as observations of the latest visible state. They cannot reconstruct every edit. No confidence rate for unseen screen types follows from these fixtures.

## 4. Screen classes and the internal display bus

The table lists the literal stores to `$1282` in this ROM. The grouped `$4C/$4D` paths share a store. A store address is not necessarily a function entry. Unobserved cases remain provisional.

| Hex | Store | Observed or inferred use |
| --- | --- | --- |
| 40 | E26D | Initialisation, static |
| 41 | 8575 | Patch summary |
| 42 | 85A4 | Channel summary |
| 43 | 85EC | Tone-name summary. KEY MODE followed it with 43 still present |
| 44 | 8698 | Patch parameter, including Tone number and Key Mode |
| 45 | 86B2 | Tone parameter, including incomplete numeric entry |
| 46 | 8735 | RECALL overlay |
| 47 | 8749 | MIDI settings, including the 21 entries from 11 through 43 |
| 48 | 8775 | Master tune |
| 49 | 878C | WRITE menu including bulk operations |
| 4A | 879F | Generic confirmation including internal and cartridge dump |
| 4B | 87F4 | WRITE VOICE destination. Same code path has a Patch branch |
| 4C / 4D | 8840 | WRITE TONE-A / TONE-B destinations |
| 4E | 8855 | WRITE ARPEGGIATOR destination |
| 4F / 50 | A8F4 / A939 | Bit-pattern and status renderers, static only |
| 54 | 8757 | Arpeggiator settings, observed pages 1–8 |
| 55 / 56 | 8551 / 86A6 | Patch / Tone naming |
| 57 | 81FE / 890D / 8965 | Shared transient class, including Flash, error, WRITTEN and bulk load |
| 7F | 81CB | Special enhanced path that also writes `$1286`, static only |

**PARAM.** Four native presses in PLAY returned channels, Tone names, Key Mode and the Patch summary. All four reached the modelled r8 MIDI destination. Stock and r8 matched the desired glyphs, attributes and metadata at all 38 sampled navigation actions. This does not close the [previous physical PARAM observation](../08-mks-70-display-output-research.md#19-december-2026--first-physical-captures-and-param-discrepancy) on the rack. The shared 43 value is a direct counterexample to treating the class as a unique layout ID.

**Key Mode.** The enhanced copy of `$12DF` at `$1285` is the internal Key Mode. Patch IPR fields are hex addresses, values are decimal. The tested sequence set `$18` to 1, 2, 3, 0, then `$33` to 1, 2, 0, then `$18` to 1. The original path showed matching names. The serial F3 updates on the enhanced path followed each transition.

| Patch $18 | Patch $33 | Internal | Screen |
| ---: | ---: | ---: | --- |
| 0 | 0 | 3 | DUAL |
| 1 | 0 | 2 | SPLIT |
| 2 | 0 | 0 | A WHOLE |
| 3 | 0 | 1 | B WHOLE |
| 0 | 1 | 5 | X-FADE |
| 0 | 2 | 4 | T-VOICE |

**Other fields.** The bus probe reconstructed bytes at the serial clock write inside `$81B3` from eight successive port-2 data bits. F0 through F7 indexed changed metadata bytes in the enhanced tests, with FF endings. These are internal display commands. F2 changed between 40 and 41 when panel focus changed at bank 1. F3 carried the mode. F4–F7 carried the other Tone's characters on the tested numeric and waveform edits. There were no F8–FD metadata commands in the four enhanced r8 traces examined. No semantic claim is made for those remaining positions.

The second value test matched stock and r8 at all ten sampled actions in each display mode. The enhanced run changed from SQUA to a two-digit value with bytes `02 04 55 41` at `$1286`. Only the first two bytes were newly formatted. The old UA survived. In original mode the secondary formatting pass was absent. Read the two actual edit buffers where available, or use confirmed native values on the controller.

## 5. Edit buffers, focus and modified indicators

The low nibble of `$9E` separates four things. Observe the bits at a stable point. During an incoming B edit, bit 0 can change temporarily and be restored before the r8 snapshot.

| Mask | Meaning supported by traces | Display evidence, one-based |
| --- | --- | --- |
| 01 | Rack focus, clear for A and set for B in the tested Dual summary | Dot at 32 for A or 28 for B. Different from the part targeted by an incoming IPR |
| 02 | A edited | Summary cells 30–32 flash |
| 04 | B edited | Summary cells 26–28 flash |
| 08 | Patch edited | Patch slot cells 3–4 flash |

The summary renderers at `$84D8/$8503` combine the respective Tone flag with the selection dot. Only interpret these positions on a matching layout. The single-Tone screen has a separate indicator across cells 13–15. A new SysEx edit may render **before** the dirty bit is set. In the buffer run, the first A cutoff screen had no Tone flash, then the summary indicated A edited. An absent flash on that first screen cannot prove the buffer is clean.

**Selective replacement.** A cutoff → B cutoff → Patch balance → load A41 → edit A → load B39 → edit B → recall A1 yielded hex flags `02 06 0E 0C 0E 0A 0E 00`. The two edits immediately after individual Tone loads used the values already stored in those Tones. Even these set the edited flag. Each load cleared only its own Tone flag and returned that group's native PGR and APR. A1 and then A2 recalls supplied Patch and both Tone pairs. The nine summary messages with EDIT DISPLAY OFF matched the nine summaries with SYSEX byte for byte.

**Separate synthetic WRITE tests.** With a clean bank, dialling A cutoff 89 → 90 → 91 → 90 → 89 left mask 02 set. WRITE TONE-A cleared it and set the bank flag at `$7FFD.7`. A fresh Tone edit and a Patch edit set 0A. WRITE PATCH cleared only 08, leaving 02. A cancelled WRITE VOICE returned directly to the summary. The confirmed run showed WRITTEN. This distinguishes three separate concepts: the last edit operation, the destination written and whether bank storage is pending. The tests used disposable emulator memory. They do not demonstrate Flash persistence. Do not use a prompt, its disappearance or a class 57 message alone as a save acknowledgement.

**Two different sounds can produce identical feedback.** In two fresh A2 runs the only changed input was a Tone A cutoff IPR of 64 versus 65. The sampled RAM bytes at `$1305` were 40 and 41 hex. The two complete routed replies in each run were byte-identical (display 50 and a Patch summary). There was no native value echo for either incoming edit. This establishes ambiguity for a passive receiver or an editor that needs independent confirmation. It does not hide the original request from the sender. By contrast the panel dial produced exact outbound IPRs. Preserve separate sent and confirmed values.

## 6. Does this justify additional firmware?

Use the existing display echo for context and native MIDI messages for exact sound data. The bank ambiguity is the strongest reason to revisit the protocol. Exact readback of both live edit buffers after reconnect is a separate problem. The GU280 bytes alone cannot provide it.

| Need | First choice with current firmware | Remaining gap |
| --- | --- | --- |
| Highlight current parameter | Recognise a complete layout or retain the mirror. Never send an edit from a screen change | Unknown or suppressed screens |
| A and B values | Native Tone APRs, subsequent received IPRs and separately labelled local edits | No guaranteed return of an incoming edit. No inferred pickup from converted glyphs |
| Key Mode | Combine Patch fields 18 and 33 hex when both current | Incomplete state after reconnect |
| Unsaved changes | Use attributes as rack indications on known layouts | Dirty flags reflect edit history and can lag. They cannot verify storage |
| Internal library selection | Use explicit FLASH BANK banners as observations. Withhold unverified cached names | Identical returns after a missed switch. The bank index alone also cannot identify a replaced library |

**Feasibility only.** The enhanced handler already formats a second value, but invoking it would introduce extra work and change display behaviour. A future experiment should measure a small, independently versioned report containing only proven stable fields. A bank index with explicit validity fits in one seven-bit data byte. A second byte can hold the three mode bits and four low flags if sampled coherently. Neither byte identifies a particular delayed screen. Do not apply a late report to an unrelated display. Keep a bank report independent or prove explicit pairing, ordering and recovery. Do not export raw pointers, reserved bytes or literal bus commands.

Using the existing nine-byte envelope as a cost example, two additional payload bytes in a **separate** report cost 11 DIN bytes or 3.52 ms at 31.25 kbit/s. Sending this after every r8 frame would increase the 52-byte display traffic by about 21%. A separate full 14-byte message would cost 23 bytes or 7.36 ms and carry stale information. These are wire-time calculations, not measured processor or note latency. Sending only after a changed screen misses metadata-only changes. Sending on bank changes plus SEND resynchronisation still misses an arbitrary late connection. A reliable initial read would need an explicit synchronisation mechanism or an operator action.

The [existing builder](../../firmware_patch/display_echo.py) compares a 44-byte cache, reserves 49 bytes at the ring tail and preflights 53 internal bytes for a normal r8 send. It has no independent metadata validity or delivery state. The receiver also validates length and packed attribute bounds. Avoid hiding data in spare bits. Any later design would require a new RAM and scheduling audit, deduplication tests, native routing and timing checks, late attachment, pause/resume and the [full note and bank regression](../11-r8-display-preemption.md). No new firmware, protocol or controller behaviour was implemented.

## Evidence and repeat conditions

- [Parameter records](parameters.csv) and [display mappings](scales.csv) are derived from the primary formatter and sampled desired glyphs. Input order follows the shared panel definition. Fields named hex use hexadecimal. Import CSV attributes, addresses and display values as text.
- [RAM and screen observations](samples.csv) contain selected simulator observations, including snapshots after panel events or time delays. `!` marks a synthetic RAM setup, `@` a wait in seconds, and +/− a dial pulse. Slots are zero-based RAM values. The raw column byte can retain BF after startup even though the enhanced comparison masks it to 3F. Unused bytes are included to show stale data. Repeated unchanged dial rows are omitted from the saves run.
- [Modelled MIDI output](routed.csv) contains selected runs from emulated 13.9 s onward. The r8 rows give 32 decoded cells and one attribute digit per cell (0 plain, 1 flash, 2 dot, 3 both). Native rows retain level/group and the next two bytes for PGR/IPR, just level/group for APR. These are summaries, not a lossless MIDI capture. Compare rows by run and event rather than assuming matching timestamps across the two files.
- [Internal display commands](bus.csv) list changed metadata pairs up to each FF with at least one such pair. All four runs use synthetic enhanced mode. The serial tap sampled bit 5 at the eight clock writes with post-instruction PC `$81C4`. These are assigner port writes. No replacement display processor was emulated.
- The physical comparison used the two r8 feedback logs ending 220912 and 221131 and the two priority logs at 222109 and 222504 identified in [the r8 handover](../13-r8-firmware-handover.md). No new physical traffic was generated.

Use the [original fixture recipe](../14-gu280-controller-review.md#how-to-repeat-the-initial-probes) with the saved stock or r8 application, file-only MIDI, fresh NVRAM, channel 3, test A2 at emulated 13 s and independent temporary outputs. The main sweep starts at 16 s. Tap `$1283` at PC `$BF6C`, sample the descriptor and live byte, then take desired glyphs at scheduled time +25 ms. The digit walk starts at 14.025 s with Tone, each two-digit number in panel order, Back to B, the same numbers and Tone to exit. G9 selects digit 9. Hold keys 120 ms then release for 200 ms. The [routing model](../../mame/module_route.py) removes internal selectors before classifying MIDI.

The 161-frame check combined nav, walk, confirm, buffer, bank, switch, modes, menus and missed, with GU280 off. In the sample file, suffix 4 denotes synthetic GU280 and the last number is EDIT DISPLAY (2 SYSEX, 0 OFF). Default is r8, GU280 off, SYSEX. For timed runs:

- **buffer** starts at 15 s with one edit per second. Send A cutoff 80, B cutoff 96, Patch balance 90, A slot 40, A cutoff 65, B slot 38, B cutoff 42, then Program Changes 0 and 1. Values are decimal.
- **modes** follows the sequence in section 4 from 15 s at one-second intervals. **secondary** uses the ten edits from the earlier review starting at 15 s. **pair/twin** each send one A cutoff at 15 s.
- **edges** alternates Tone A slot requests 0, 99, 49 with cutoff edits, covering displayed Tone numbers 1, 100 and 50. At 23 s send 60 edits spaced 12 ms apart cycling A cutoff, B cutoff, A resonance, B resonance with raw values 40–99.
- **dirty** starts from a cleared synthetic bank flag. Dial directions use SCAN0 bits 6/7, 45 ms on and 105 ms off. The WRITE actions only ran inside isolated MAME sessions. The private application, module images and complete machine logs are excluded from the deliverables.
