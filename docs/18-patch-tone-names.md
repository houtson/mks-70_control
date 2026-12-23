# Patch and Tone names in the encoder browser

On this MKS-70 running Vecoven 3.24 with r8, **we can learn names on recall or receive a bank of saved names in one go**. I found no documented MIDI command to ask for the name of a particular slot or to read the three current names on demand without a recall. The [receive-path investigation](17-pico-resync.md#evidence) also found that the ordinary program-number reports are ignored as incoming requests.

**Keep scrolling silent.** Loading a slot to discover its name changes the sound. Even recalling the same Patch can overwrite unsaved edits. A bank of saved names also cannot initialise pickup or recover edits after a Pico restart.

## What the rack already sends

With SysEx and APR transmission enabled, the number report (PGR, `34`) identifies the slot. The following full parameter report (APR, `35`) contains the name. Patch names occupy the first 18 payload bytes, Tone names the first 10. The [native decoder](../src/vecoven.cpp#L52-L68) already reads all three. An individual knob edit is not a reliable way to get a name.

| Operation in the saved bench captures | Patch | Tone A | Tone B |
| --- | --- | --- | --- |
| Recall I-A1 | ELECTRIC PIANO 1 | 083 · PIANO 4 | 039 · HARMO1 |
| Recall I-A2 | BACK/FORTH CHASE | BACK SAW | SHORT SAW1 |
| Load Tone 041 into A | — | SHORT SAW1 | — |
| Load Tone 049 into B | — | — | BACK SAW |
| Edit A cutoff | — | — | — |

A dash means no name arrived for that part. The [I-A1 trace](pico-swd-ia1.txt) contains all three names within 160 ms of Program Change, before the display echo. The remaining examples came from reassembling the saved r8 CoreMIDI packets in `mame/local/native-feedback-20261219-221131-197421.log`. See the [capture report](08-mks-70-display-output-research.md) for the hardware trials. This investigation used recordings only.

## Filling the list without loading sounds

The [Vecoven manual, pp. 51–56](https://www.vecoven.com/superjx/downloads/files/JX_10_MANUAL_V3.23.pdf#page=51) documents an **outgoing** bulk dump (BLD, `37`) started at the rack in the WRITE menu. In both saved [emulator stress runs](../mame/stress_test.py) (`stress-vecoven-last.log` and `stress-r8-last.log`), reassembling TX packets produced 64 saved Patches of 106 bytes each and 50 user Tones of 69 bytes each. These were synthetic banks. Schedule the physical test with the controls idle, since the rack can defer edits during a dump.

**Factory Tones 051–100 are available locally.** The [1.02 boot image](../original_firmware/mks70_boot_midi_102.syx) contains 50 distinct printable names in preset order. Decode the file offline with [parse_update and image](../firmware_patch/display_echo.py#L87-L135), passing `boot=True` to both. Each preset starts at byte `59 × (slot − 51)` from the beginning of the decoded image. The first ten bytes hold its name. The endpoints are PIANO 1 and GOWESTVOX, consistent with the [preset table on p. 69](JX_10_MANUAL_V3.21.pdf#page=69). All 59 bytes of preset 083 match the physical I-A1 Tone A payload. That is the one preset checked against hardware. No boot update is needed.

## Implemented browser behaviour

The [navigation build](../firmware/pico2/navigation.cpp) keeps all 18 Patch characters and 10 Tone characters. The full highlighted Patch name appears above the list. Press once to load it and return to the main screen. A Tone still has a separate review step. The [directory](../firmware/pico2/name_list.hpp) pairs each number with the next matching native snapshot within 500 ms. An error, another native update or an outgoing load cancels the match. An individual Tone recall updates the shared slot whether loaded into A or B. Live edits do not rename saved sounds.

![Cold-start Patch browser, main screen after one press with replayed I-A1 feedback, and Tone browser](../output/images/oled-128x64/encoder-edit/learned-names.png)

- A fresh recall or dump updates the slot and its source. The 50 [factory defaults](../firmware/pico2/factory_names.hpp) fill unknown preset slots. A confirmed blank stays blank. The [published charts](https://www.vecoven.com/superjx/downloads/files/JX_10_MANUAL_V3.21.pdf#page=68) remain a possible import for a matching original bank. We leave unidentified user slots empty.
- The directory stores 128 Patch slots across internal and cartridge memory, 50 internal user Tones and 50 presets. Cartridge Tone dump data must not overwrite presets. There is one directory for the current setup. Use **NAME CACHE → CLEAR** when changing banks or cartridges. Automatic bank detection remains open.
- [Storage](../firmware/pico2/name_store.hpp) rotates eight 4 KiB sectors at the end of Pico 2 flash. The [single-core flash adapter](../firmware/pico2/name_flash.hpp) checks the application boundary. The store skips unrelated sectors, coalesces incoming names after two quiet seconds, verifies each page and commits the checksum in the final page. On restart it selects the newest complete valid record. Identical repeats from the same source do not cause writes. Wait for **SAVED LOCALLY** before switching off. A full chip erase also clears names.
- The stored data excludes active slots, edit buffers and pickup. Neither the list nor a cold boot requests a recall. A bank dump can supply saved names independently of the Stage 2 live sync work.

## Sending the internal bank to the Pico

1. Keep the rack MIDI OUT connected to Pico MIDI IN, with control channel 3 and SysEx enabled. The running navigation firmware listens automatically. Leave the Pico controls idle. **Use Compatibility 1 for this transfer.** On the tested MKS-70 press **MIDI → 4 → 1**, note the original setting of **41 COMPATIBILITY**, dial **1**, then press **MIDI** to exit. Leave memory protection on. No MIDI settings save is required.
2. On the rack, press **WRITE** once. Leave **WRITE VOICE** unconfirmed. Turn the alpha dial to **MIDI BULK DUMP INTERNAL ?**. This is the outgoing internal dump. Skip the cartridge and copy options.
3. Press **ENTER**, verify **MIDI BULK DUMP INTERN  CONFIRM ?**, then press **ENTER** again. Wait about 50 seconds for the rack to return to the Patch display. Leave the link quiet for another three seconds. Restore the original Compatibility setting after the last dump.
4. Check **NAME CACHE** for a completed local save. This indicates that flash was written. The new header reads **P 64/64  T 50/50** when all internal entries are known. It includes names already learned by recall, so it measures cumulative coverage across transfers. A second dump can fill missing entries without clearing the first.

See the [Vecoven WRITE menu, pages 33–34](https://www.vecoven.com/superjx/downloads/files/JX_10_MANUAL_V3.21.pdf#page=33) and the [emulated rack button sequence](../mame/stress_test.lua#L151-L170).

## Physical dump trial · 22 December 2026

The first transfer returned 59 complete Patch records and 49 complete user Tone records. All 108 names matched the verified generation 2 flash copy. I-B5, I-B6, I-D3, I-E8, I-G5 and Tone 018 were missing. The trace included three 42-byte messages and one 5-byte message with the bulk opcode. The UART error count stayed at its startup value of one. The cause is unconfirmed.

### Physical repeat at the existing speed · 23 December 2026

SWD events 161–162 show the internal menu and confirmation. Events 163–273 contain 111 BLD frames, followed by the I-A2 display. The fresh run yielded **59/64 Patches and 48/50 Tones** with zero RX errors before and after. No Pico transmission appeared during the dump. Of the seven missing slots only I-B6 also failed on the first run.

| Affected records | Pico observation |
| --- | --- |
| I-B6, I-D4, I-F2 | Events 176, 190 and 204 each held 42 of 106 bytes. Their end times were 4,570,818, 4,571,316 and 4,571,816 ms since boot. |
| I-G7, I-G8 | The log went straight from I-G6 to I-H1 in 91 ms. Partial frames without a valid ending are invisible to this log. |
| Tones 029 and 030 | One malformed 74-byte frame with the 029 header, then 031. Two normal 69-byte frames minus 64 bytes would give exactly 74 bytes. |

Uninterrupted stretches averaged 37.13 ms per Patch and 24.17 ms per Tone, both about 350 µs per byte. That is slower than the 320 µs per byte in the emulated assigner stream. The three short Patches were spaced 498 and 500 ms apart. A timing or buffering problem is plausible. The log alone cannot locate the loss. The checker rejected this run and produced no backup.

### Physical Compatibility 1 trial · 23 December 2026

The rack reported **41 COMPATIBILITY OFF** before the change and **1** on exit. The first slow transfer delivered 64 Patches and 50 Tones in order, 10,234 bytes, with no RX errors. Events 291–404 spanned 49.171 s from the end of the first record to the end of the last. All 107 valid records in the preceding fast transfer matched exactly, and all seven missing slots arrived intact.

**Repeat passed.** A separate internal confirmation at event 414 preceded records 415–528, spanning 49.172 s between first and last record ends. All 10,234 bytes matched the first slow transfer, with zero RX errors. A read-only SWD inspection of the Pico's newest committed name sector (generation 9) verified the checksum, all 114 decoded names and their dump origins. The two raw SysEx files and source logs are local to the bench in the Git-ignored directory `mame/local/bank-capture-20261223/`. The Pico stores the names. The complete bank files are on the Mac. No restore or memory write was attempted on the rack.

Comparing the malformed fast messages against the slow capture confirms the 64-byte pattern. Removing 64 consecutive bytes from the corresponding good record at zero-based offset 34, 25 and 13 or 14 respectively recreates the three short Patches exactly. Removing 64 bytes at offset 63 or 64 across the boundary of Tones 029 and 030 reproduces the single 74-byte message exactly. Adjacent equal bytes make some offsets ambiguous. There are no intact fragments in the log to make that comparison for I-G7 and I-G8. The evidence establishes the loss pattern without identifying its physical source.

## Checking one internal dump

Compare fresh events from a single run. No need to clear the name cache or recall a Patch. Leave the controls idle and use the matching SWD navigation ELF. From the project root, capture the baseline, perform the outgoing internal dump above, then capture again after the rack returns to the Patch display. Use separate files for every run.

```sh
python3 -B firmware/pico2/midi_debug.py > /tmp/mks-before.log
# Perform one internal dump on the rack and wait for completion.
python3 -B firmware/pico2/midi_debug.py > /tmp/mks-after.log
python3 -B firmware/pico2/bank_check.py /tmp/mks-before.log /tmp/mks-after.log
```

The [offline checker](../firmware/pico2/bank_check.py) expects channel 3 and validates the event sequence, stable RX error count, internal group, lengths, data ranges, 64 Patch IDs and 50 Tone IDs in order. It rejects duplicates and gaps over one second. It can save the 10,234 validated bytes to a **new** file with `--save PATH` or test the next independent run against that file with `--compare PATH`. It has no MIDI output. Keep personal bank files and debug logs outside the repository. A valid record has no data checksum in this format, so use two matching independent captures for backup confidence. No restore test is implied.

### Why test slower transmission?

The short lengths fit a 64-byte loss in either type of record (106 − 64 = 42 and 69 − 64 = 5). This was visible in the complete-frame MIDI log before name storage. The [reference Roland module routing code](09-display-routing-audit.md) has a relevant boundary. In both supplied v1.03 module ROMs the enqueue path at `$2047` advances the write pointer with `INC A / ORL A,#C0h` and the drain at `$21B6` advances the read pointer the same way. Both wrap within `$C0–FF`. Equal pointers signal empty and there is no full check at enqueue. Lapping the reader could lose a block of 64 bytes. This is a hypothesis. The installed module ROM and its queue occupancy are unknown. The Pico event log also omits interrupted frames.

Using the [captured MKS-70 MIDI profile](08-mks-70-display-output-research.md#11-exact-captured-hardware-midi-menu-comparison--19-december-2026), isolated R8 MAME tests with the same synthetic bank returned identical data for all 114 records in both modes. OFF took 3.485 s and mode 1 took 49.570 s. The longest interval between record ends was 51 ms and 488 ms respectively. The emulator captures the assigner output with module selection applied. It does not model physical module queue timing.

For a controlled slower trial, note the original setting. Press **MIDI → 4 → 1** and verify **41 COMPATIBILITY**. Set **1** with the alpha dial and press **MIDI** to exit. Repeat the internal dump and allow about a minute. Restore the original setting afterwards for normal editing. Leave mode 2 alone because it also changes routing. The rack menu number was checked with emulated button presses and the earlier physical menu capture. The JX-10 manual uses a different number.

## Verification

Replayed the physical I-A1 trace through the host navigation code and restored the names from simulated flash with live values still unknown. Replayed all 114 outgoing bank records from the saved r8 emulator run, adjusting the channel to the bench setting. All 64 Patch names and 50 user Tone names matched the fixture. No edits were queued and live Tone data stayed unknown. Host tests cover A and B name learning, stale and incorrect pairs, known blanks, user Tone bulk records, cancellation, clear, sector rotation, interruption between pages, a damaged latest record and occupied sectors. A physical Pico power cycle, display review and MIDI timing during flash erase still need the [bench trial](pico-panel-bench.md#encoder-trial).

Reading the live buffers after a restart remains a separate [Stage 2 investigation](17-pico-resync.md#stage-2--read-only-sync).
