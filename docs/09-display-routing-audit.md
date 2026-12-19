# MKS-70 display echo, assigner routing and note priority

The [r7 follow-up](10-r7-note-release.md) addresses the note race identified here. The r5/r6 hold remains in force.

19 December 2026 · Vecoven Flash 3.24 · original VFD · D-004

**Hold r5 and r6 for research.** The display sender omitted the native MIDI Out selector. Correcting that omission accounts for the selective loss in both recorded sequences using the supplied module ROMs. The instrument has not run either correction. A separate stress test found additional offsets at which r6 leaves a gate open. The release criterion takes precedence over improved display feedback.

## What the two receivers see

The local [MAME port patch](../mame/midi-ports-0289.patch) connects the assigner TxD callback straight to the emulated output UART. A clean second decode of that wire proves serial framing at the **assigner**. The physical path includes a module processor. See the [Roland service notes, block diagram p. 5](https://analogpolyphonic.com/public/files/roland-mks-70-service-notes.pdf#page=5) and [assigner schematic p. 11](https://analogpolyphonic.com/public/files/roland-mks-70-service-notes.pdf#page=11), particularly ASSIGN SIG towards the upper module and the separate MIDI OUT return at CN7. The internal stream carries both board commands and external MIDI.

[The receiver model](../mame/module_route.py) pins both supplied B/C v1.03 ROMs by SHA-256 and checks the selector instructions. In each 8031 the serial vector at `$0023` leads to the receive path at `$2000`. The ISR reads SBUF at `$200A`. These are **module** addresses.

| Compare | Byte | Effect on subsequent data |
| --- | --- | --- |
| `$200C` | F4 | Both boards selected. Clear external bit 14h. |
| `$2015` | F1 | Set local bit 0Fh on B, clear it on C. Clear external bit 14h. |
| `$201E` | F9 | Set local bit 0Fh on C, clear it on B. Clear external bit 14h. |
| `$2027` | F5 | Set external bit 14h, clear local bit 0Fh. Consume the selector. |
| `$2030`, `$2041` | FD, F8 | FD has separate handling. JB 14h selects the output queue, with a clock exception for F8. |

The output path enqueues at `$2047–205D` and drains through SBUF at `$21B6–21E0`. The offline model implements the routing decisions for the fixture bytes. It does not simulate module queue occupancy, timing, interpretation of misdirected bytes, electrical faults or the installed module ROM revision.

On the **assigner**, native `$97EB` calls `$DF28` before enqueuing F0 41. The seven bytes `7F 00 D8 86 F5 20 98` clear the cached board selector, load F5 and branch to `$DEC7`. Board functions `$DF15/$DF20/$DF24` request F1/F9/F4. At `$DF17` a match with `$D8` suppresses redundant selection. Inserting a literal F5 without invalidating that cache risks sending the next voice command to DIN. The private r4/r4D writer starts with F0 7D and inherits the previous destination.

| Operation | Last relevant native work before private data | Predicted r4 result |
| --- | --- | --- |
| Patch | Unpack through `$AAA9/$AB5E`, finish at `$AB51/$AB55/$AB5A` through `$9924/$9806`. Final Roland SysEx leaves F5 selected. | Patch frame visible |
| Tone A or B | `$AFDB/$B00D` use `$9806` with PGR `$98FB` and APR `$981F`. The subsequent level/balance work at `$B185` through `$B144/$B153/$B15B` emits F9 9E … F1 9E … | Native replies visible. Temporary and return screens inherit F1. |
| Tone A cutoff | `$B401/$B419/$B42C` board traffic ends on F9, including 97 0D for raw 13. There is no native PGR/APR for this edit. | Both screens inherit F9. |

This explains how all the native replies can survive while **18 of 24 private frames** are missing. A first unchanged A1 produces no new display. In r4D the report follows the display on the same route. Counters reset when the sender queues the report. A later received report therefore cannot be assumed to cover the entire period since the last report seen at DIN. The model also hides 18 reports. It does **not** explain every counter. For A1 after three edits MAME projects 8 marks, 2 captures, 1 duplicate and 111–115 hold deferrals, against 5, 1, 0 and 0 physically. Different screen activity or an additional hardware fault remains possible. No observation on the assigner side of the real module has been made.

## Assigner execution and display audit

All addresses below refer to the pinned 32 KiB application. The relevant calls were checked against its instructions, native register writes and execution taps.

* **Foreground** starts the repeating sequence at `$E2C4` with `JSR $8000`, followed by `$C193` (activity), `$968F` (panel), `$D2D0` (notes), `$9ADC` (including pending edits via `$9AE3/$9C39`), `$CAA2` and `$C7A8`, then loops at `$E2D9`. `$C193` consumes `$9D.7`, loads `$D5` with 21 and decrements a non-zero count immediately and on subsequent passes. The unit is a **loop pass**. The native activity indicator is an imperfect proxy for quiet, especially for running status and note-offs.
* **Timer** vector `$FFF4` reaches `$D56E`. It sets bits 2 and 3 of `$9D` and advances compare by `$380E`, 14,350 cycles or 7.175 ms at 2 MHz. The foreground tests and clears bit 3 at `$8000–8005` before calling `$A8E0` at `$8008`. Multiple ticks can coalesce. At `$800B` bit 0 requests refresh. `$8010/$8023` select `$804A` unless `$1376` is non-zero and `$7FFE–7FFF` contain F4 4F, in which case they select `$80EB`. Dispatch is indirect at `$8012`.
* **Original VFD** at `$804A` clears `$9D.1` for the current pass. `$8054–805E` compare 32 seven-bit characters at `$1200` with shadow `$1220` and update both on a difference. `$806C` sets bit 1. Any character work ends the pass at `$8080–8083`. A later pass compares raw attributes at `$1240` against `$1260`, groups runs at `$80A5/$80BC`, masks C0 at `$80CB` for the VFD and sets bit 1 at `$80D5`. Only a clean pass reaches `$80A1` and clears bit 0. `$81B3` drives the serial display bus via port 02. The enhanced path has its own completion at `$8169` and additional metadata. It was not selected in the profile.
* **Time-limited screens** use the 16-bit counter `$129E` decremented by `$8014–801D`. Edits write 04 to the high byte, giving 1,024 passes if the low byte was zero. On expiry `$801F` calls `$BC98`, which requests redraw and dispatches via the renderer pointer at `$9A`. Other refresh request writers include `$8201/$8910/$8968/$89BB/$B24D/$B399/$B539/$CB1F`. A refresh request can produce several marks, including a final clean pass.
* **Other contexts** include startup at `$E2A5`, the special load loop at `$A818/$A87F` (bit 0 of `$AF`), dump calls directly to `$804A` at `$9A9C/$9ABD` and enhanced entry via `$81D4`. These can bypass the old main-loop wrapper. In the measured r6 replay all 136,033 entries to `$8000` matched main-loop visits. There were 82 original refresh entries, 516 character writes at the flag site, 33 attribute groups and 25 clean completions. No IPR-specific bypass appeared.
* **SCI receive** at vector `$FFF0` enters `$D735`, reads RDR at `$D76B`, dispatches status through `$D7D5/$D819` and data via `$D856`. For the captured IPRs, `$DD9F/$DDB1` set `$AB.0` for Patch offsets 1D/26 in staging at `$13A7` (Tone A/B numbers). `$DDC1/$DDD3` use `$AB.1` for Tone A offset 22 at `$13EA+$22 = $140C`. Tone B uses bit 2 and `$1425` via `$DDF7`. The staging marker is bit 7 at `$DDDE`. Repeated values can replace an unconsumed edit.
* **Edit consumption** at `$9CD2/$9CF1/$9D35` clears the respective requests. `$9DA7` scans, claims each tagged value under `SEI` at `$9DB0` through `CLI` at `$9DBB/$9DC5`, updates live data at `$9DBF` (bases `$12A0/$12E3/$131E`) and calls through `$9DC3`. Callbacks are `$9D8D→$B1EC`, `$9D97→$B4FB` and `$9D9F→$B503`. `$B240/$B52F` test bit 1 of `$136F` and call `$8696/$86B0` for SysEx edit display. `$B24D/$B539` request refresh six and three times respectively, set the countdown and set `$A1.2` to avoid immediate redraw at `$9D79`. Other pending work includes `$AC.5` at `$9D6A`. The display remains foreground work throughout.

## RAM, Flash and queue audit

| Range | Ownership and evidence |
| --- | --- |
| `$83–FF`, `$1200–17FF`, `$7800–7FFC` | Reset `$E1E0` loads SP with `$17FF`. Clear loops at `$E1E7/$E1F2/$E1FD` include the entire reserved range. |
| `$14CD–14DC` | Native arpeggiator staging near `$D8C0`. The last byte also precedes the ring and is the initial read sentinel. |
| `$14DD–165C` stock | `$E208` sets write `$90=$14DD`, read `$92=$14DC` and free `$94=$017F`. The first transmit interrupt advances the sentinel and gives 384 free. Producer A at `$DEC7` and B at `$DEE7` write indirectly at `$DECE/$DEEE`. Both increment and wrap at `$DED0/$DED1`, then protect pointer/count publication at `$DED9–DEE4`. ISR `$D741` reads through `$92`, wraps at `$D746`, disables TX when drained and increments `$94` at `$D757`. Native clock can use a separate direct path. |
| `$14DD–15C4` overlay | After a queue drain at `$DEBE`, the Flash path at `$E033` uses `$DFD3/$CDBB` to copy E8h bytes from `$E0F9` for routines at `$14DD/$14EA/$14F7/$150C/$1554`. This overlay ends below the reservation. No physical Flash programming was tested. |
| `$1620–162B` | Twelve r4D counters only. Other versions retain these bytes for the ring. |
| `$162C–165C` | Dirty, hold and valid at `$162C/D/E`, cursor `$162F–1630`, exact channel plus masked characters and packed attributes `$1631–165C`. Both wraps and the startup free count at `$E210` change together. Initial 014Eh becomes 335 free in r4/r5/r6. Initial 0142h becomes 323 free in r4D. Equal pointers alone can also mean full. |
| `$165D–1690` | Startup `$E205→$DFB2→$DFC3` copies 34h bytes from `$E0C6` through `$CDBB`. RAM-resident code includes entries at `$165D/$166C/$167B`. This remains separate from the ring. |
| `$1691–17FF` | Write taps excluding startup saw a low address of `$17E3` on replay and `$17E2` on r6 stress (29 and 30 bytes from the top inclusive). This bounds observed writes, without proving a worst-case stack depth. |

No decoded direct stock instruction targeting `$162C` was found. Apparent operand hits around `$8325/$8400/$AA9E` must be checked against instruction boundaries. The stronger dynamic check records **all reads and writes** to `$1620–1690` by CPU PC, including indirect accesses. During r6 stress the ring touched `$1620–162B` 924 times each way and stopped there. Only reset and injected code wrote the reservation. The native copy wrote 52 bytes above it. The replay rejects unexpected access to the reservation. Tap PCs commonly point just beyond the instruction operands. These traces cover the exercised paths, without ruling out unexecuted indirect accesses or hardware aliasing.

The [Flash module installation reference](https://supersynthprojects.com/roland-superjx-maintenance/superjx-flash-module-installation/) and the RAM-resident routines support a distinction between banked program storage and assigner work RAM. MAME substitutes application bytes in its assigner region. It does not reproduce the daughterboard decoder, bank switching, wait states, VFD controller ROM, gating or physical RAM integrity. There is no positive evidence of a bank change at the dirty byte. A full bank MIDI transfer exercises sound data, separate from programming the Flash application.

## Correction and processor costs

The smallest routing correction is a **single call to the existing `$DF28` immediately before a committed private frame**, with a 53-byte space check. Keep the current event, cache and queue controls. No new RAM, timer interrupt, incoming parser, forced deadline or periodic screen scan is required. The first F5 is internal only. Each frame occupies 53 internal byte times (16.96 ms at 31.25 kbit/s) and 52 on DIN (16.64 ms). Up to one extra board selector may follow. At 2 MHz the call, clear, load, branch and ordinary enqueue cost about 73 cycles (76 on wrap) plus a TX interrupt. The native TX path is about 62 cycles through RTI before interrupt entry, wrap and last-byte adjustments. This is one additional queued byte per actual send. There is no per-received-byte change.

* **Selector alone**, tested as an emulator-only r4 control with a 53-byte check, routed all 24 displays on the r4D timeline and retained all 54 Roland replies. The measured 24 send windows increased by 1,834 cycles overall, about 76 per frame. It still began a private frame at 20.758 s during the separate 20.600–20.788 s running-status flood (92 starts and 92 releases). This is why the routed experiments also check pending notes.
* **r5 comparison** adds that selection and checks `$9F & 3` before capture, then `$9F & 3` and `$9D & 80h` immediately before committing. The three TIM/branch pairs cost 21 cycles on a successful path. It keeps the expensive r4 main-loop wrapper.
* **r6 display experiment** retains the two entry marks at `$804A/$80EB`, restores the native `$E2C4` call and uses only the existing foreground tick at `$8008→$E34B`. It calls `$A8E0`, excludes the special load loop and defers while `$9D.0` still requests VFD work. At `$E372` it honours SEND, dirty/invalid/channel change, activity, AB, AC, D5, hold, queue, free count and pending notes. `$E3CA` captures only pending state. Exact duplicates stop there. A late note or activity at `$E41E` leaves valid clear for retry, without selecting a destination. `$E428` calls `$DF28`. SEND off invalidates the cache, then SEND on resynchronises. Fourteen serviced ticks limit repetition. Continuous deferral is allowed. An IRQ can still arrive after the last check, and a frame already in the FIFO cannot be pre-empted. Tick sampling can miss very short SEND transitions.
* **Interrupts and stack.** No new interrupt handler or wider interrupt mask in r5/r6. The original enqueue critical section is repeated for the extra selector. A mark adds three bytes of stack. The tick call adds two during `$A8E0`. The scheduler saves five bytes, plus a two-byte return and two-byte X save in either the record helper or producer. `$DF28` tail-branches to the producer, adding no extra nested return there. Allow for the existing caller chain and seven-byte CPU interrupt frame. The original r4/r5 wrapper adds a return around `$8000`.
* **Measurement** uses [MAME 0.289 CPU timing](https://github.com/mamedev/mame/blob/mame0289/src/devices/cpu/m6800/m6801.cpp#L157) and emulated elapsed time, including overlapping interrupts. The 90.42 s r4D timeline below starts at 15.9 s. Guard, duplicate and send costs run from the return of the native call to resumption of the original path. These measurements exclude serial drain after return.

| Application | Main-loop visits | Typical idle wrapper cycles | Duplicate attempts | Changed frames and elapsed cycles each | Usable queue |
| --- | ---: | ---: | ---: | ---: | ---: |
| Stock | 137,182 | 0 | 0 | 0 | 384 |
| r4 | 128,902 | 73 per pass | 10 | 24 × 7,270–7,406 | 335 |
| r4D | 128,425 | 76 per pass | 10 | 24 × 9,057–9,178 including report | 323 |
| r5 | 128,899 | 73 per pass | 10 | 24 × 7,364–7,500 | 335 |
| r6 | 136,033 | 83 per serviced tick | 1 | 24 × 7,374–7,437 | 335 |

The extra native JSR costs six cycles, and each entry mark adds 24. The old tick adds 10 plus six if decrementing. The r6 tick adds seven before the native call plus six for the call, giving **96 cycles idle per tick**, about 0.67% at 139.4 Hz and zero on non-tick passes. r6 accumulated 1,047,618 guard, 2,719 duplicate and 177,675 send cycles in 12,600 ticks. Including calls, marks and hold maintenance gives roughly **0.77%** against **5.87%** for r4 on this replay. These are estimates of foreground time in the measured windows. Later serial interrupts cost extra. The reduction in total loop visits versus stock was 0.84% for r6 and 6.04% for r4.

| Other option | Incremental cost and decision |
| --- | --- |
| Mark only on clean completion | On the original path A is C0 at `$80A1`. A JMP to STAA, displaced AIM and RTS costs about seven extra cycles per completion, no additional stack or state. Enhanced `$8169` needs its own return and verified A value. Trial variants with early busy exits left gates active at 10/21 offsets. Direct or interrupted passes may never reach completion promptly. |
| Use native bit 0 or 1 alone | A TIM/branch costs seven cycles per test. Bit 1 describes only one pass and bit 0 clears at completion. Neither preserves a deferred update. An independent latch is still needed. |
| Generation instead of latch | INC extended with JSR/RTS adds about 17 cycles per mark, two stack bytes and one extra stored generation if tracking sent separately. A compare and branch costs about 11 cycles per opportunity. Wrap after 256 marks can hide a change. It leaves the routing omission untouched. |
| Idle fallback comparison | At least about 2,719 cycles per unchanged full comparison using the r6 path. Even one per second adds about 0.136% plus scheduling and a rate counter, sharing the nine bytes of working stack. No queue or IRQ cost until sending. No evidence warrants this fallback. |

All alternatives retaining the same cache have the same ring reservation and eventual transmit contention. Only actual sends add serial work. No fallback or timeout is included.

## Validation and adverse result

The two pinned CoreMIDI logs are `native-feedback-20261219-190217-828247.log` and `native-feedback-20261219-195409-859622.log` in `mame/local/`. Both contain 16 TX events, 104 bytes and no incomplete frames. Physical r4 and r4D each delivered all 54 Roland replies identically and six Patch displays, with zero of three for each of Tone A, Tone B and cutoff. Only r4D delivered six reports.

[Replay](../mame/route_replay.py) uses the 21 recorded menu settings, channel 3, original VFD and EDIT DISPLAY = SYSEX. Each run serialises the exact input bytes with relative command timing rounded to milliseconds. The harness checks the first RDR event of each command within 8 ms. Setup accounts for another 421 bytes (three Tone and two Patch BLDs, then A1). Patch data are reconstructed from APR by reversing the relevant packing, leaving unknown fields zero. After setup, the modified bank bit is cleared once before A1. A bounded tap supplies captured preset 83 for the 59-byte bank copy at `$8760` only when the tap PC is `$CDC1`. Five copies were observed. No live display or measured edit data are forced. This reproduces the observed replies without claiming a bit-exact physical bank or sub-millisecond timing.

| Both capture timelines, each run | Native replies identical to rack | SCI displays | External projection | Private reports SCI / external |
| --- | ---: | ---: | ---: | ---: |
| Stock | 54 | 0 | 0 | 0 |
| r4 | 54 | 24 | 6 | 0 |
| r4D | 54 | 24 | 6 | 24 / 6 |
| r5 and r6 each | 54 | 24 | 24 | 0 |
| r6 dirty-read control, r4D timeline only | 54 | 6 | 6 | 0 |

Both normal r4 variants leave 6 displays on F5, 12 on F1 and 6 on F9. The correction increases calls to `$DF28` from 54 to 78. All six Patch payloads match the hardware captures. For r6 the extra nine temporary and nine return screens match all 32 masked glyphs and all 32 upper attribute pairs at F0 with no consecutive duplicate. The edited A2 positions 2–3 carry attribute 1. Cutoff returns end with attributes 1, 1, 3. Verification covers transmitted blink flags, without simulating luminous phase. On the r4D timeline r6 times from input command to decoded F7 were about 173–176 ms for a Patch, 81–87 ms for a Tone, 56–62 ms for cutoff and 765–777 ms for return from the IPR. The negative control masked 6,273 reads at PC `$E386` only inside IPR windows. It removed frames **before** the module. The two mechanisms are distinguishable upstream even though the projected DIN counts agree.

| Test | Stock, r4, r4D, r5 and r6 unless specified |
| --- | --- |
| Instruction and package tests | 14 passed. Actual queue producer, wrap and transmit ISR, startup sentinel, full and insufficient queue, guard persistence, late activity, retry, next-board reselection, deduplication, canonical packing, CRC, vector and older package identity checks. |
| r6 synthetic smoke | Eight expected frames, masked and attribute-only changes including last position, rapid edits, no duplicates, SEND off/on resynchronisation, 22 exact input bytes. Median serial interval 320 µs. |
| Functional | 2,984 input bytes, 42 identical native frames, 80 note pairs and associated CC/bend changes reached the expected RAM. 78/80 edits immediately after recall, 80/80 settled. r6 had 22 displays against 21 on r4. |
| Full bank and concurrent stress | 19,346 input bytes. All 64 Patches and 50 Tones retained. Panel dump 114 frames and 10,234 bytes, 222 native messages identical to stock. Three full-rate bursts, 280 note pairs plus held note, CC and bend reached RAM. 80/80 edits at 2,000 bytes/s. Only final 2/160 edits applied during dump. Rapid recalls coalesced, final selection correct. Each patch variant sent 48 exact screens and recovered after traffic. |
| Mixed burst, 320 IPRs at 0 / 7 ms offset | Stock 200 / 200, r4 202 / 200, r4D 200 / 200, r5 202 / 202, r6 200 / 202. All reached final values. |
| Queue pressure | Minimum free slots 72/384 stock, 23/335 r4/r5/r6, 11/323 r4D in the stress test. 77 r6 write wraps and complete drain. |
| 1,800 emulated seconds | 138,052 input bytes, running status, realtime, 4,320 note pairs, 1,440 pedal transitions, 1,440 edits, modulation and bend, 180 clean recovery checkpoints. 8,640 starts and releases each, matching per-cycle board/pitch/velocity counts and other native command data. Slot order and selector counts can differ. Patched builds delivered 2,165 SCI displays each. |
| Separate saturated running-status fixture | 1,724 bytes, 164 input pairs. Board starts/releases were 62/56 stock, 74/74 r4, 72/70 r4D, 70/66 r5 and 62/56 r6. No final open gate. r6 matched stock semantics here. No r6 private frame began during this flood. This does not guarantee detection of every busy interval. |

### Why r6 cannot be accepted

The conventional input, recovery and endurance checks missed a real delay in releasing a voice. [The phase sweep](../mame/voice_phase.py) varies the start of the 1.6384 s mixed full-rate burst over 0–20 ms in 1 ms steps. It decodes assigner C0–C5 starts and D0–D5 releases by **selected board and slot**. The initial held note starts before the counting window, and retriggers can replace a slot. Open gates at 18.95 s after release are a more informative check than subtracting totals. No private display started inside any of these bursts. Results are deterministic fixture observations, not estimates of the probability of failure on the rack.

| Version | Board starts | Releases | Offsets with gates still open | New offsets versus stock |
| --- | ---: | ---: | ---: | ---: |
| Stock | 4,108 | 3,658 | 9/21 | — |
| r4 | 3,924 | 3,616 | 11/21 | 7 |
| r4D | 3,998 | 3,626 | 8/21 | 5 |
| Selector alone | 3,902 | 3,622 | 8/21 | 5 |
| r5 | 3,804 | 3,568 | 13/21 | 8 |
| r6 | 3,966 | 3,640 | 14/21 | 8 |
| Emulator-only scan control | 4,248 | 4,290 | 0/21 | 0 |

See [all 147 rows](display-voice-phase.csv). The final column of the CSV counts occasions when the value seen on the CLR read differed from the foreground load. It misses identical overwrites and does not itself count stuck notes. Each residual pair in these tests represents one pitch on both boards. At offset 7 ms stock was clear while r6 left pitch 62 on both boards.

| r6 time in seconds | Evidence for slot `$7917` |
| ---: | --- |
| 17.6342865 | `$D30C` reads 64h (100). The foreground calls its voice handler via `$D316`. |
| 17.6352490 | The receive ISR at `$D94A` writes 80h (release) into the same slot. |
| 17.6354590 | `$D31A` reads 80h during CLR and writes zero, destroying the new release. |
| 17.6356640 / 17.6369440 | F9 and F1 board routes carry C3 3E 64. |
| 26.9692945 / 26.9705110 | The next D3 commands are observed only after later dump-time traffic in the full run. |

Stock at 7 ms cleared the original 64h at 17.6292745, before the 80h arrived, and read the release at 17.6426235. The stock code has the same race at other offsets. `$D931/$D939` set masks 02/01 in `$9F` and index `$796E/$78EE`. `$D2D0` clears pending requests under interrupt protection, then scans with interrupts enabled. The unconditional post-callback clear can erase a later request's data even though its pending bit survives. Altering foreground cost changes the alignment. No observation of an audible or electrical gate is implied.

An isolated emulator control claimed the value under a short interrupt mask before the callback. It removed residual gates but reduced aggregate starts to 3,754. The [faster scan control](../mame/note_scan_control.py) keeps the index in B and saves X and B across callbacks, cutting empty-slot work from about 30 to 12 cycles. It adds three stack bytes during callbacks and masks interrupts for roughly 11 cycles per non-empty claim. This changes native scratch and register lifetimes. Although it passed both replays, full-bank stress and 30-minute endurance, it had fewer starts than stock at 0, 3, 10 and 17 ms, 102/90 on the running flood and Tone B 52 instead of 51 at the 21 s functional checkpoint. It is excluded from the SysEx builder. No change to native note processing is accepted. A future fix needs a separately verified note claim with equivalent callback state and phase sweeps, including arrivals just after a private frame starts.

## Build identity and repeatability

[The generator](../firmware_patch/display_echo.py) checks the pinned source, original CRC, displaced instructions, native selector and erased injection range. It reparses every new packet, verifies each checksum and canonical 7-bit packing and compares the reassembled image. The r6 package has 39,016 bytes, eight retained erase commands for pages 08–0F and 811 data blocks of 32 bytes. Only application pages are accepted. No boot commit command or page 1C–1F is present. The 311-byte injection occupies `$E340–E476`. Other edits are at `$8008/$804A/$80EB/$D746/$DED1/$E210` and `$FFEA–FFEB` (25 13 → AE CD, whole-ROM CCITT residue 0000). The version area and `$FFEC–FFFF` including vectors are unchanged. The local 1.02 boot file is a read-only input check. The owner reports 1.04 installed. No boot image was built, transmitted or changed.

| SHA-256 input or output | Digest |
| --- | --- |
| Original application | `e40af35250dfe54fcbde2a0a1ac7008bec36a77b8e499c8b41da34ca76ab31ff` |
| Local boot reference | `66fef2e0fb0d5178921bb208007a79ce77884178217800af23917c69b39e2d1c` |
| Preserved r4 | `46c89533ee200d30efef65bd1fccf6da038008c17d9d55be31f1e758f65581f8` |
| Preserved r4D | `d0ab3753826ebc002b826cf0d9b2ff73709ac1ea77b876397db2c072da7a000d` |
| r5 comparison package | `ff0a98682d500afeceadc8e9ba6bd21bbeac2fb9d0f6d3275fb954cbc2a0f25b` |
| r6 experimental package | `6a04e3ff9170bc3e011e95f62e7964bb8a063e8ff5473cc1735fdf811f44a7cb` |
| r6 decoded ROM | `0f031f19a212fec57c7f21b7b19af13c1b7408970dc5074722c4ac7e987241b0` |

Run from the project root with the local supplied ROMs, patched MAME and saved captures. The builder creates a new file exclusively. For an independent check use a fresh temporary directory.

```sh
python3 -B -m unittest discover -s firmware_patch -p 'test*.py'
python3 -B firmware_patch/display_echo.py --inspect --revision 6
candidate=firmware_patch/mks70_324_display_echo_r6_EXPERIMENTAL_UNVALIDATED.syx
scratch=$(mktemp -d)
python3 -B firmware_patch/display_echo.py --build --revision 6 --output "$scratch/rebuilt.syx"
cmp "$candidate" "$scratch/rebuilt.syx"
python3 -B mame/route_replay.py --capture r4
python3 -B mame/route_replay.py --capture r4D --dirty-control
python3 -B mame/smoke_test.py --mode echo --echo-syx "$candidate" --midi-port-test
python3 -B mame/functional_test.py --scheduler r6
python3 -B mame/stress_test.py --scheduler r6 --audit
python3 -B mame/stress_test.py --scheduler r6 --full-rate-offset-ms 7
python3 -B mame/endurance_test.py --revision r6 --seconds 1800 --parallel
python3 -B mame/endurance_test.py --revision r6 --seconds 10 --running-flood --parallel
python3 -B mame/voice_phase.py --versions stock r4 r4D selector r5 r6 scan
```

The last command deliberately returns 2 for adverse differences. It runs separate shortened stress fixtures without panel or UART sampling, and writes `mame/local/audit/phase.csv` and `phase/stress-*-last.log`. Use `--versions stock r4 r4D r6` for the main comparison. Use `python3 -B mame/route_replay.py --capture r4D --versions selector` and `python3 -B mame/endurance_test.py --revision selector --seconds 10 --running-flood` for the minimal correction control. Both replay commands also support `--versions` and `--reuse` for already generated matching logs. Replay results and this investigation's original stress and endurance logs are local under `mame/local/audit/`. The usual standalone tests write under `mame/local/`. The r5 comparison lives only under `mame/local/audit/mks70_324_display_echo_r5_EXPERIMENTAL_UNVALIDATED.syx`. Regenerate with `--build --revision 5 --output` and that path if absent. The r6 file also stays local under the existing Git ignore rules. Rebuild with the indicated candidate path if absent. Use [diagnostic regression](../mame/diagnostic_regression.py) for the preserved r4D functional and bank comparison. No command above opens a physical MIDI endpoint.

## Controlled hardware validation

**Current decision is hold.** No update or rack action is requested. Do not use either research package for a performance or the next flash. The following separates physical diagnosis from any subsequent firmware acceptance.

1. Retain both existing raw logs. Record the actual application and module ROM revisions if available and preserve the exact menu profile. The most discriminating optional test on the existing r4D is a simultaneous **passive** capture of ASSIGN SIG and the module MIDI OUT return by a qualified service technician, alongside isolated CoreMIDI logging. The internal link is logic level. Do not connect a DIN interface to it. No Flash change is needed for this observation.
2. Use an expendable edit buffer with A1 already selected, no unsaved work, clock, MIDI Thru, software echo, second sender or notes. Record the VFD alongside the timed channel-3 sequence. The existing `python3 -B mame/native_feedback.py` is a **live** test on macOS, run only by the operator after checking the two UM-ONE endpoints and explicitly confirming RUN. It recalls A1/A2, selects Tones 41 and 49, edits cutoff to 13/16/19 over three rounds at roughly five-second spacing, then leaves A1. For offline analysis use `--analyse PATH` instead.
3. On r4D look for F0 7D after F1 or F9 internally with no matching downstream message. That would directly support the selector diagnosis. If internal frames are absent too, re-open dirty/scheduler investigation and compare the VFD changes with r4D marks. If F5 and a complete private frame reach the module but fail downstream, inspect module revision, buffering and the physical return path. A DIN-only miss cannot distinguish those cases.
4. Only once a build passes the note criteria, verify known-good stock 3.24 recovery media, the installed bootloader's documented application recovery procedure, stable power, verified full sound backups and an independent application hash check. Keep the bootloader unchanged. Any future application installation is a separate owner decision. Stop on a transfer, version, startup, panel or bank anomaly and use the established recovery procedure.
5. Repeat the isolated sequence on that future build. Require 54 byte-identical native frames for the same bank, six changed Patch frames, three each of Tone A, Tone B and cutoff indications, plus returns **where the physical screen actually returns**. Compare glyphs, flashing positions and timing visually. Check SEND off/on, repeated identical screens, no internal selectors or board commands at DIN, manual controls, pitch bend, pedal and a note immediately after each frame. A changing physical screen is the reference for any difference in count.
6. At low monitoring level compare note starts and releases with stock before increasing traffic. Add sustained notes, running status, paced editing and bursts at varied start times, including notes arriving just after private F0. Require clean releases, no new missed or delayed notes, intact sound data, normal panel behaviour and latest-screen recovery after genuine idle. Continuous MIDI can defer display indefinitely. Abort on any hanging note, unexpected command, native response difference, corruption or recovery failure. Avoid destructive bank loads on the working instrument. Retain timestamped captures and the exact build identity.
