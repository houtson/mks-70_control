#!/usr/bin/env python3
"""Build a version-pinned, offline display-echo experiment for MKS-70 Flash 3.24."""
from __future__ import annotations

import argparse
from binascii import crc_hqx
from dataclasses import dataclass
from hashlib import sha256
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APPLICATION = ROOT / "original_firmware/mks70_midi_324.syx"
BOOT = ROOT / "original_firmware/mks70_boot_midi_102.syx"
APP_HASH = "e40af35250dfe54fcbde2a0a1ac7008bec36a77b8e499c8b41da34ca76ab31ff"
BOOT_HASH = "66fef2e0fb0d5178921bb208007a79ce77884178217800af23917c69b39e2d1c"
HEADER = bytes.fromhex("f0 41 3e 00 24")
ROM_START, ROM_END = 0x8000, 0x10000
INJECT = 0xE340
CRC_WORD = 0xFFEA
HOLD_TICKS = 14
MESSAGE_HEADER = bytes.fromhex("f0 7d 4d 4b 53 01")
FRAME_LENGTH = 52
# Store the exact variable part of the wire message: channel, 32 masked
# characters, and 11 packed attributes. No hash collisions are possible.
# Allocate only from the verified MIDI ring tail (original end exclusive).
SNAPSHOT_SIZE = 1 + 32 + 11
QUEUE_END_ORIGINAL = 0x165D
RESERVED = 5 + SNAPSHOT_SIZE  # dirty, hold, valid, two-byte cursor, snapshot
DIRTY = QUEUE_END_ORIGINAL - RESERVED
HOLD, VALID, CURSOR, SNAPSHOT = DIRTY+1, DIRTY+2, DIRTY+3, DIRTY+5
QUEUE_INITIAL_FREE = 0x017F - RESERVED
QUEUE_FREE = QUEUE_INITIAL_FREE + 1  # first SCI sentinel IRQ increments count
DIAG_FIELDS = ("mark", "capture", "dedup", "activity", "ab", "ac", "d5", "hold", "queue", "free", "sendoff", "tick")
DIAG_START = DIRTY - len(DIAG_FIELDS)
DIAG_FRAME_LENGTH = 9 + len(DIAG_FIELDS)


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def digest(data: bytes) -> str:
    return sha256(data).hexdigest()


def unpack32(payload: bytes) -> bytes:
    require(len(payload) == 37 and all(v < 128 for v in payload), "invalid packed data")
    out = bytearray()
    for start in range(0, len(payload), 8):
        group = payload[start:start + 8]
        mask = group[-1]
        require(mask & ((1 << (8 - len(group))) - 1) == 0, "unused mask bits set")
        out.extend(v | (((mask >> (6 - i)) & 1) << 7) for i, v in enumerate(group[:-1]))
    return bytes(out)


def pack32(raw: bytes) -> bytes:
    require(len(raw) == 32, "block not 32 bytes")
    out = bytearray()
    for start in range(0, 32, 7):
        group = raw[start:start + 7]
        out.extend(v & 0x7f for v in group)
        out.append(sum(((v >> 7) & 1) << (6 - i) for i, v in enumerate(group)))
    return bytes(out)


@dataclass(frozen=True)
class Block:
    page: int
    index: int
    raw: bytes
    packet: bytes

    @property
    def address(self) -> int:
        return (self.page * 128 + self.index) * 32


@dataclass
class Update:
    frames: list[bytes]
    blocks: dict[int, Block]
    pages: list[int]


def parse_update(data: bytes, *, boot: bool = False) -> Update:
    require(data.endswith(b"\xf7"), "missing final F7")
    frames = [part + b"\xf7" for part in data[:-1].split(b"\xf7")]
    blocks: dict[int, Block] = {}
    pages: list[int] = []
    active_page = None
    for f in frames:
        require(f.startswith(HEADER) and all(v < 128 for v in f[1:-1]), "invalid frame")
        if len(f) == 11 and f[5:7] == b"\x04\x02":
            require(f[9] == 0x55 and f[7] == (f[5] + f[6] + f[8] + f[9]) & 127,
                    "bad erase command")
            active_page = f[8]
            require(active_page not in pages, "duplicate erase page")
            pages.append(active_page)
        elif len(f) == 48 and f[5:7] == b"\x29\x00":
            raw = unpack32(f[10:47])
            require(f[8] == active_page, "data before erase / unexpected page")
            require(f[7] == (sum(raw) + sum(f[5:7]) + f[8] + f[9]) & 127,
                    "data checksum mismatch")
            block = Block(f[8], f[9], raw, f)
            require(block.address not in blocks, "duplicate block")
            require(block.packet == encode_block(block.address, raw), "packing not canonical")
            blocks[block.address] = block
        elif boot and f == bytes.fromhex("f0 41 3e 00 24 03 04 08 01 f7"):
            require(f is frames[-1], "unexpected bootloader commit location")
        else:
            raise ValueError(f"unrecognised frame: {f[:10].hex()}")
    expected = list(range(28, 32)) if boot else list(range(8, 16))
    require(pages == expected, f"unexpected page list {pages}")
    return Update(frames, blocks, pages)


def encode_block(address: int, raw: bytes) -> bytes:
    require(address % 32 == 0, "unaligned block")
    page, index = divmod(address // 32, 128)
    check = (0x29 + page + index + sum(raw)) & 127
    return HEADER + bytes((0x29, 0, check, page, index)) + pack32(raw) + b"\xf7"


def image(update: Update, *, boot: bool = False) -> bytearray:
    start = 0x1C000 if boot else ROM_START
    end = 0x20000 if boot else ROM_END
    result = bytearray(b"\xff" * (end - start))
    for a, block in update.blocks.items():
        require(start <= a <= end - 32, "block outside image")
        result[a - start:a - start + 32] = block.raw
    return result


def crc(rom: bytes) -> int:
    return crc_hqx(rom, 0xffff)


class Assembler:
    """Small explicit opcode emitter with checked relative branches and labels."""
    def __init__(self, base: int):
        self.base = base
        self.code = bytearray()
        self.labels: dict[str, int] = {}
        self.fixups: list[tuple[int, str, str]] = []

    def emit(self, *values: int) -> None:
        self.code.extend(values)

    def word(self, opcode: int, address: int) -> None:
        self.emit(opcode, address >> 8, address & 0xff)

    def label(self, name: str) -> None:
        require(name not in self.labels, "duplicate label")
        self.labels[name] = self.base + len(self.code)

    def branch(self, opcode: int, label: str) -> None:
        self.emit(opcode, 0)
        self.fixups.append((len(self.code) - 1, label, "relative"))

    def call(self, address: int) -> None:
        self.word(0xbd, address)

    def jump(self, label: str) -> None:
        self.emit(0x7e, 0, 0)
        self.fixups.append((len(self.code)-2, label, "absolute"))

    def finish(self) -> bytes:
        for pos, label, kind in self.fixups:
            if kind == "absolute":
                self.code[pos:pos+2] = self.labels[label].to_bytes(2, "big")
                continue
            require(kind == "relative", "invalid relocation")
            d = self.labels[label] - (self.base + pos + 1)
            require(-128 <= d <= 127, "relative branch out of range")
            self.code[pos] = d & 255
        return bytes(self.code)


def injected_code(*, scheduler: str = "r3", diagnostic: bool = False) -> tuple[bytes, dict[str, int]]:
    priority = scheduler == "r8"
    if priority:
        scheduler = "r6"
    require(scheduler in ("r3", "rx-quiet", "rx-pending", "rx-tail", "selector", "r5", "r6"), "unknown scheduler")
    require(not diagnostic or scheduler == "rx-quiet", "diagnostic only supports r4")
    # Selector alone is an emulator control, excluded from the package CLI.
    note_guards = scheduler in ("r5", "r6")
    routed = note_guards or scheduler == "selector"
    tick_only = scheduler == "r6"
    a = Assembler(INJECT)

    def count(field: str) -> None:
        # INC/DEC preserve carry and A/B/X. Signed overflow at 127
        # temporarily sets the high bit; immediately restore to 127.
        # Neither the native hook's carry nor its original A is altered.
        if diagnostic:
            addr = DIAG_START + DIAG_FIELDS.index(field)
            a.word(0x7c, addr)   # INC counter
            a.emit(0x2a, 3)      # BPL skip DEC
            a.word(0x7a, addr)   # DEC counter (saturate)

    def blocked(op: int, field: str) -> None:
        if not diagnostic:
            a.branch(op, "early_restore")
            return
        # Invert BNE/BCS; skip instrumentation if guard permits capture.
        a.branch({0x26:0x27, 0x25:0x24}[op], "pass_"+field)
        count(field)
        a.jump("early_restore")
        a.label("pass_"+field)

    # Replaces AIM #$fd,$9d at both display-output entries. Preserve A and
    # reproduce the original instruction's condition-code effects.
    a.label("mark_dirty")
    a.emit(0x36, 0x86, 1)               # PSHA; LDAA #1
    a.word(0xb7, DIRTY)                 # STAA dirty
    count("mark")
    a.emit(0x32, 0x71, 0xfd, 0x9d, 0x39)  # PULA; AIM; RTS

    # Replaces JSR $a8e0 on the firmware's periodic-display tick.
    a.label("tick")
    count("tick")                    # original TST overwrites N/Z/V
    a.word(0x7d, HOLD)                  # TST hold
    a.branch(0x27, "old_tick")          # BEQ old_tick
    if priority:
        a.branch(0x2b, "parked")       # BMI, private frame suspended
    a.word(0x7a, HOLD)                  # DEC hold
    a.label("old_tick")
    if tick_only:
        # Foreground callback reached via $8000, never the timer ISR.
        # $AF bit 0 excludes the special $A818/$A87F load loop.
        a.call(0xa8e0)
        a.emit(0x7b, 1, 0xaf)
        a.branch(0x26, "tick_done")
        a.jump("service")
        a.label("tick_done")
        a.emit(0x39)
        if priority:
            a.label("parked")
            a.word(0x7e, PARK_TICK)
    else:
        a.word(0x7e, 0xa8e0)           # JMP old_tick (original)

    # Record a canonical payload byte in the last-snapshot buffer. If it
    # differs, invalidate the cache until this whole snapshot is queued.
    # X is the caller's display-buffer pointer; preserve X and B.
    a.label("record_byte")
    a.emit(0x3c)                       # PSHX
    a.word(0xfe, CURSOR)               # LDX cursor
    a.emit(0xa1, 0)                    # CMPA 0,X
    a.branch(0x27, "same_byte")
    a.word(0x7f, VALID)                # CLR valid
    a.emit(0xa7, 0)                    # STAA 0,X
    a.label("same_byte")
    a.emit(0x08)                       # INX
    a.word(0xff, CURSOR)               # STX cursor
    a.emit(0x38, 0x39)                 # PULX; RTS

    # r6 leaves the main loop untouched. Earlier versions wrap its call.
    a.label("service")
    if not tick_only:
        a.call(0xc7a8 if scheduler == "rx-tail" else 0x8000)
    a.emit(0x36, 0x37, 0x3c, 0x07, 0x36)  # PSHA; PSHB; PSHX; TPA; PSHA
    # Guard conditions branch to early_restore, close enough for REL8.
    a.word(0xb6, 0x135c)               # existing global SysEx TX flag
    a.emit(0x85, 2)                    # BITA #2
    a.branch(0x26, "enabled")
    a.word(0x7f, VALID)                # SEND/OFF invalidates cache for resync
    if diagnostic:
        count("sendoff")
        a.jump("early_restore")
    else:
        a.branch(0x20, "early_restore")
    a.label("enabled")
    a.word(0x7d, DIRTY)
    a.branch(0x26, "pending")
    a.word(0x7d, VALID)
    a.branch(0x27, "pending")          # first snapshot / SEND re-enabled
    a.word(0xb6, 0x135a)               # detect channel-only changes too
    a.emit(0x84, 0x0f)
    a.word(0xb1, SNAPSHOT)             # CMPA cached channel
    if diagnostic:
        a.branch(0x26, "pending")
        a.jump("early_restore")
    else:
        a.branch(0x27, "early_restore")    # no pending update, already synchronised
    a.label("pending")
    if scheduler != "r3":
        # Native activity flag, before the status-indicator service clears it.
        # At $8008 a native refresh may still be due later in this
        # pass. Let the VFD finish before attempting a snapshot.
        a.emit(0x7b, 0x81 if tick_only else 0x80, 0x9d)
        blocked(0x26, "activity")
        # Native pending edit flags, serviced by the main MIDI dispatcher.
        for address,field in ((0xab,"ab"), (0xac,"ac")):
            a.word(0x7d, address)
            blocked(0x26, field)
        if scheduler in ("rx-quiet", "rx-tail", "selector", "r5", "r6"):
            # Native MIDI activity LED hold counter (main-loop iterations).
            a.word(0x7d, 0xd5)
            blocked(0x26, "d5")
    a.word(0x7d, HOLD)
    blocked(0x26, "hold")
    a.emit(0xde, 0x90, 0x9c, 0x92)     # LDX write pointer; CPX read pointer
    blocked(0x26, "queue")             # queue not empty
    a.emit(0xde, 0x94)                 # LDX free count
    # The module consumes one internal destination byte before the DIN frame.
    a.word(0x8c, FRAME_LENGTH + int(routed) + (DIAG_FRAME_LENGTH if diagnostic else 0))
    blocked(0x25, "free")              # insufficient room
    if note_guards:
        # Note table work, including running status, is pending until $D2D0.
        a.emit(0x7b, 3, 0x9f)
        a.branch(0x26, "early_restore")
    a.branch(0x20, "capture")
    a.label("early_restore")
    a.emit(0x32, 0x06, 0x38, 0x33, 0x32, 0x39)  # PULA; TAP; PULX; PULB; PULA; RTS
    a.label("capture")
    # Do not modify the cache until the queue is idle and has space for an
    # entire frame. Capture once, then send from that same buffer, so IRQ
    # activity cannot invalidate the identity of the transmitted snapshot.
    count("capture")
    a.word(0x7f, DIRTY)                # CLR dirty (new refresh can set it again)
    a.word(0xce, SNAPSHOT)
    a.word(0xff, CURSOR)

    def send_immediate(value: int) -> None:
        a.emit(0x86, value)
        a.call(0xdec7)
    a.word(0xb6, 0x135a)               # control channel
    a.emit(0x84, 0x0f)
    a.call(a.labels["record_byte"])
    a.word(0xce, 0x1200)
    a.label("characters")
    a.emit(0xa6, 0, 0x84, 0x7f)        # LDAA 0,X; ANDA #$7f
    a.call(a.labels["record_byte"])
    a.emit(0x08)                       # INX
    a.word(0x8c, 0x1220)               # CPX #end
    a.branch(0x26, "characters")

    # Pack each group's high two attribute bits into six 7-bit-safe bits.
    # B is preserved by record_byte.
    a.word(0xce, 0x1240)
    a.label("attributes")
    a.emit(0xa6, 0, *([0x44] * 6), 0x16)     # LDAA 0,X; LSRA*6; TAB
    a.emit(0xa6, 1, *([0x44] * 4), 0x84, 0x0c, 0x1b, 0x16)
    a.word(0x8c, 0x125e)                     # final two attributes?
    a.branch(0x27, "last_attrs")
    a.emit(0xa6, 2, 0x44, 0x44, 0x84, 0x30, 0x1b)
    a.call(a.labels["record_byte"])
    a.emit(0x08, 0x08, 0x08)
    a.branch(0x20, "attributes")
    a.label("last_attrs")
    a.emit(0x17)                           # TBA
    a.call(a.labels["record_byte"])

    # Valid means every canonical byte matched and a previous complete
    # snapshot had been enqueued. A refresh alone must not send anything.
    a.word(0x7d, VALID)
    if diagnostic:
        a.branch(0x27, "changed")
        count("dedup")
        a.jump("restore")
        a.label("changed")
    else:
        a.branch(0x26, "restore")
    if note_guards:
        # Interrupts stayed enabled while packing. VALID is already zero on
        # this path, so a newly pending note/status can defer the whole send
        # without losing the retry or changing the native destination.
        a.label("preflight")
        for mask, address in ((3, 0x9f), (0x80, 0x9d)):
            a.emit(0x7b, mask, address)
            a.branch(0x26, "restore")
    if routed:
        # Match $97EB. $DF28 clears the board cache ($D8) and tail-branches
        # to $DEC7 with F5. The next board command must reselect its target.
        a.label("select_midi")
        a.call(0xdf28)
    # Send through the original MIDI enqueue primitive, not directly to SCI.
    if priority:
        a.label("prefix")
    for v in MESSAGE_HEADER:
        send_immediate(v)
    if priority:
        a.label("channel")
    a.word(0xb6, SNAPSHOT)             # cached channel
    a.call(0xdec7)
    if priority:
        a.label("command")
    send_immediate(1)                  # snapshot message
    a.word(0xce, SNAPSHOT + 1)
    a.label("send_payload")
    a.emit(0xa6, 0)                    # LDAA 0,X
    a.call(0xdec7)
    a.emit(0x08)
    a.word(0x8c, QUEUE_END_ORIGINAL)
    a.branch(0x26, "send_payload")
    send_immediate(0xf7)
    if diagnostic:
        # A separate record accompanies only successful changed display frames.
        # No query, forced deadline or new scheduler entry; report the interval
        # since last successful send, then clear the counters in main context.
        for v in MESSAGE_HEADER:
            send_immediate(v)
        a.word(0xb6, SNAPSHOT)
        a.call(0xdec7)
        send_immediate(2)
        a.word(0xce, DIAG_START)
        a.label("diagnostic_payload")
        a.emit(0xa6, 0)
        a.call(0xdec7)
        a.emit(0x6f, 0, 0x08)       # CLR 0,X; INX
        a.word(0x8c, DIRTY)
        a.branch(0x26, "diagnostic_payload")
        send_immediate(0xf7)
    a.emit(0x86, 1)
    a.word(0xb7, VALID)                # only after the full frame is queued
    a.emit(0x86, HOLD_TICKS)
    if priority:
        a.call(PUBLISH)
    else:
        a.word(0xb7, HOLD)             # throttle actual sends, not no-op refreshes
    # Separate epilogue to avoid an out-of-range backwards branch.
    a.label("restore")
    a.emit(0x32, 0x06, 0x38, 0x33, 0x32, 0x39)

    return a.finish(), a.labels


# These addresses are above the unchanged r6 display code ($E340..E476).
NOTE_SCAN = 0xe480
NOTE_YIELD = 0xe500
STOCK_SCAN = bytes.fromhex(
    "df 83 7f 00 c9 de 83 08 df 83 a6 00 27 0c 84 7f 97 ca "
    "de c5 ad 00 de 83 6f 00 7c 00 c9 96 c9 81 80 26 e2 39"
)


def note_scan_code():
    """Replace the single shared foreground scanner, leaving both ISRs intact.

    X enters one byte below either $78EE or $796E. The low seven bits of
    (X + $12) give the same 0..127 index for both tables. D is used for
    empty-pair tests only. Restore B before processing either byte.
    """
    a = Assembler(NOTE_SCAN)
    a.label("scan")
    a.emit(0x08, 0x37)                   # INX / PSHB
    a.label("group")
    for i in range(0, 8, 2):
        a.emit(0xec, i)                  # LDD i,X (zero only if both empty)
        a.branch(0x26, f"pair_{i}")
    a.emit(0xc6, 8, 0x3a)                # LDAB #8 / ABX
    a.label("boundary")
    a.emit(0xdf, 0x83, 0x96, 0x84, 0x8b, 0x12, 0x84, 0x7f)
    a.branch(0x26, "group")              # wrap after exactly 128 slots
    a.emit(0x09, 0xdf, 0x83, 0x33)      # DEX / STX $83 / PULB
    a.emit(0x86, 0x80, 0x97, 0xc9, 0x81, 0x80, 0x39)  # terminal A/C9 and CMPA
    for i in range(0, 8, 2):
        a.label(f"pair_{i}")
        a.emit(0xc6, i)                  # offset of first occupied pair
        a.branch(0x20, "walk")
    a.label("walk")
    a.emit(0x3a, 0x33)                   # ABX / PULB
    a.label("slot")
    a.emit(0xa6, 0)
    a.branch(0x27, "advance")
    a.emit(0xdf, 0x83, 0x96, 0x84, 0x8b, 0x12, 0x84, 0x7f, 0x97, 0xc9)
    # A new arrival before SEI supersedes the previous value as in native
    # staging. An arrival after CLI remains queued even during the callback.
    a.label("claim")
    a.emit(0x0f, 0xa6, 0, 0x6f, 0, 0x0e)  # SEI / LDAA ,X / CLR ,X / CLI
    a.emit(0x84, 0x7f, 0x97, 0xca, 0xde, 0xc5)
    a.label("dispatch")
    a.emit(0xad, 0, 0xde, 0x83)           # JSR ,X / LDX $83
    a.label("advance")
    a.emit(8, 0xdf, 0x83, 0x96, 0x84, 0x8b, 0x12, 0x84, 7)
    a.branch(0x26, "slot")
    a.emit(0x37)
    a.branch(0x20, "boundary")
    return a.finish(), a.labels


def note_yield_code():
    """A pending note can otherwise wait behind two successive Tone scans."""
    a = Assembler(NOTE_YIELD)
    a.label("after_tone_a")
    a.emit(0x72, 2, 0x9e)                # displaced OIM at $9D19
    for address in (0x9f, 0xab):
        a.emit(0x7b, 3 if address == 0x9f else 2, address)
        a.branch(0x27, "resume_edits")   # need notes AND a new Tone A request
    a.word(0x7d, 0x94)                   # free count high byte
    a.branch(0x27, "resume_edits")       # leave bulk traffic alone
    a.word(0x7d, 0x12d2)
    a.branch(0x26, "resume_edits")       # avoid extra timed-voice service
    a.word(0x7e, 0xd2d0)                 # native note dispatcher returns to $9D1C
    a.label("resume_edits")
    a.emit(0x39)
    return a.finish(), a.labels


# A private transmission starts only with an empty native ring. D8 is
# normally 00/F1/F4/F9. A positive value tags private ownership and is
# invalidated by every native destination selection.
PUBLISH = 0xe520
PRIORITY = 0xe540
PARK_TICK = 0xe590
NATIVE_SELECT = 0xe610
PARK_SCAN = 0xe630
PRIVATE_FLOOR = (QUEUE_FREE - FRAME_LENGTH) & 255
ONE_LEFT = (QUEUE_FREE - 1) & 255


def priority_code(labels):
    """Suspend an owned private suffix, resume from the immutable snapshot."""
    a = Assembler(PUBLISH)

    def pad(address):
        require(a.base + len(a.code) <= address, "overlapping priority routines")
        a.emit(*([0xff] * (address - a.base - len(a.code))))

    def save():
        a.emit(0x36, 0x37, 0x3c, 0x07, 0x36)  # match the sender's restore

    a.label("publish")
    a.word(0xb7, HOLD)
    # A fresh capture leaves CURSOR at $165D. A resume saved the low
    # free count in its high byte. Until at least that much is free,
    # the F5 is still in front of the suffix.
    a.word(0xb6, CURSOR)
    a.emit(0x81, PRIVATE_FLOOR)
    a.branch(0x24, "owned")
    a.emit(0x86, PRIVATE_FLOOR)
    a.label("owned")
    a.emit(0x97, 0xd8, 0xde, 0x90)
    a.word(0xff, CURSOR)
    a.emit(0x39)

    pad(PRIORITY)
    a.label("priority")
    # X enters one below the requested table. A is dead on entry.
    a.emit(0x3c, 0xde, 0x90)
    a.word(0xbc, CURSOR)
    a.branch(0x26, "ordinary")
    a.emit(0x96, 0x94, 0x81, 1)
    a.branch(0x26, "ordinary")
    a.emit(0x96, 0x95, 0x91, 0xd8)
    a.branch(0x25, "ordinary")              # selector not consumed yet
    a.emit(0x81, ONE_LEFT)
    a.branch(0x24, "ordinary")
    # Only the ISR can change free space here, and only upwards.
    a.label("detach")
    a.emit(0x0f, 0x96, 0x95, 0x81, ONE_LEFT)
    a.branch(0x24, "late")
    a.emit(0x71, 0xfb, 0x11, 0xdf, 0x92)
    a.word(0xce, QUEUE_FREE)
    a.emit(0xdf, 0x94, 0x0e)
    a.label("pause")
    a.word(0xb7, CURSOR)
    a.emit(0x86, 0x82)
    a.word(0xb7, HOLD)
    a.word(0x7f, 0xd8)
    a.branch(0x20, "ordinary")
    a.label("late")
    a.emit(0x0e)
    a.label("ordinary")
    a.emit(0x38)
    a.word(0x7e, NOTE_SCAN)

    pad(PARK_TICK)
    a.label("park_tick")
    a.call(0xa8e0)
    a.emit(0x7b, 1, 0xaf)
    a.branch(0x26, "skip")
    for mask, addr in ((3, 0x9f), (0x81, 0x9d)):
        a.emit(0x7b, mask, addr)
        a.branch(0x26, "busy")
    for addr in (0xab, 0xac, 0xd5):
        a.word(0x7d, addr)
        a.branch(0x26, "busy")
    save()
    a.emit(0xde, 0x94)
    a.word(0x8c, QUEUE_FREE)
    a.branch(0x26, "queued")
    a.word(0x7a, HOLD)
    a.word(0xb6, HOLD)
    a.emit(0x81, 0x80)
    a.branch(0x27, "resume")
    a.word(0x7e, labels["restore"])
    a.label("queued")
    a.emit(0x86, 0x82)
    a.word(0xb7, HOLD)
    a.word(0x7e, labels["restore"])
    a.label("busy")
    a.emit(0x36, 0x86, 0x82)
    a.word(0xb7, HOLD)
    a.emit(0x32)
    a.label("skip")
    a.emit(0x39)
    a.label("resume")
    a.word(0x7f, 0xd8)                      # select F5 without recursing
    a.call(0xdf2b)
    a.word(0xf6, CURSOR)
    a.emit(0xc0, PRIVATE_FLOOR)              # offset from F0, 0..50
    a.emit(0xc1, 8)
    a.branch(0x25, "header")
    a.emit(0xc0, 8)
    a.word(0xce, SNAPSHOT + 1)
    a.emit(0x3a)
    a.word(0x7e, labels["send_payload"])
    a.label("header")
    a.emit(0xc1, 6)
    a.branch(0x25, "resume_prefix")
    a.branch(0x27, "resume_channel")
    a.word(0x7e, labels["command"])
    a.label("resume_channel")
    a.word(0x7e, labels["channel"])
    a.label("resume_prefix")
    a.emit(0x86, 5, 0x3d)                  # five bytes per immediate header field
    a.word(0xce, labels["prefix"])
    a.emit(0x3a, 0x6e, 0)

    pad(NATIVE_SELECT)
    a.label("native_select")
    # A subsequent external message may never appear inside a SysEx.
    a.word(0x7d, HOLD)
    a.branch(0x2a, "native")
    a.branch(0x8d, "finish_private")
    a.label("native")
    a.word(0x7f, 0xd8)
    a.word(0x7e, 0xdf2b)
    a.label("finish_private")
    save()
    a.jump("resume")

    # The native dispatcher already repeats after table two. During a
    # paused frame, allow one extra table-one pass when only table one
    # was posted again. Never loop here or take work from table two.
    pad(PARK_SCAN)
    a.label("park_scan")
    a.call(NOTE_SCAN)
    a.word(0x7d, 0x12d2)
    a.branch(0x26, "done")
    a.emit(0x0f, 0x96, 0x9f, 0x84, 7, 0x81, 1)
    a.branch(0x26, "release")
    a.emit(0x71, 0xfe, 0x9f, 0x0e)
    a.word(0xce, 0x78ed)
    a.word(0x7e, NOTE_SCAN)
    a.label("release")
    a.emit(0x0e)
    a.label("done")
    a.emit(0x86, 0x80, 0x81, 0x80, 0x39)
    return a.finish(), a.labels


def patched_image(original: bytes, *, scheduler: str = "r3", diagnostic: bool = False) -> tuple[bytes, dict[str, int], list[tuple[int, bytes, bytes]]]:
    require(len(original) == 0x8000 and crc(original) == 0, "input application CRC is invalid")
    rom = bytearray(original)
    changes = []

    def patch(address: int, expected: bytes, new: bytes) -> None:
        i = address - ROM_START
        require(len(expected) == len(new), "unequal patch length")
        require(rom[i:i + len(expected)] == expected, f"unexpected bytes at {address:04x}")
        rom[i:i + len(new)] = new
        changes.append((address, expected, new))

    def jsr(address: int) -> bytes:
        return b"\xbd" + address.to_bytes(2, "big")

    priority = scheduler == "r8"
    revision7 = scheduler in ("r7", "r8")
    if revision7:
        scheduler = "r6"
    code, labels = injected_code(scheduler="r8" if priority else scheduler, diagnostic=diagnostic)
    if revision7:
        require(rom[0x5302:0x5326] == STOCK_SCAN, "unexpected pending note scanner")
        scan, scan_labels = note_scan_code()
        handoff, handoff_labels = note_yield_code()
        require(INJECT + len(code) <= NOTE_SCAN and NOTE_SCAN + len(scan) <= NOTE_YIELD,
                "note code overlaps display or handoff")
        labels.update(scan_labels)
        labels.update(handoff_labels)
        patch(NOTE_SCAN, b"\xff" * len(scan), scan)
        patch(NOTE_YIELD, b"\xff" * len(handoff), handoff)
        if priority:
            require(PRIVATE_FLOOR > QUEUE_END_ORIGINAL >> 8 and NOTE_YIELD + len(handoff) <= PUBLISH, "unexpected r8 layout")
            require(rom[0x5f17:0x5f1f] == bytes.fromhex("91 d8 27 04 97 d8 20 a8"), "board cache")
            extra, more = priority_code(labels)
            labels.update(more)
            patch(PUBLISH, b"\xff" * len(extra), extra)
            entry = Assembler(0xd302)
            entry.word(0x7d, HOLD)
            entry.branch(0x2b, "park_scan")
            entry.emit(0x96, 0xd8)          # 00/F1/F4/F9 never compare positive
            entry.branch(0x2e, "priority")
            entry.word(0x7e, NOTE_SCAN)
            entry.label("priority")
            entry.word(0x7e, PRIORITY)
            entry.label("park_scan")
            entry.word(0x7e, PARK_SCAN)
            redirect = entry.finish()
            patch(0xd302, STOCK_SCAN[:len(redirect)], redirect)
        else:
            patch(0xd302, STOCK_SCAN[:3], b"\x7e" + NOTE_SCAN.to_bytes(2, "big"))
        patch(0x9d19, bytes.fromhex("72 02 9e"), jsr(NOTE_YIELD))
    if scheduler in ("selector", "r5", "r6"):
        require(rom[0x5f28:0x5f2f] == bytes.fromhex("7f 00 d8 86 f5 20 98"),
                "unexpected native MIDI Out selector")
    if priority:
        patch(0xdf28, bytes.fromhex("7f 00 d8"), b"\x7e" + NATIVE_SELECT.to_bytes(2, "big"))
    patch(INJECT, b"\xff" * len(code), code)
    patch(0x804a, bytes.fromhex("71 fd 9d"), jsr(labels["mark_dirty"]))
    patch(0x80eb, bytes.fromhex("71 fd 9d"), jsr(labels["mark_dirty"]))
    patch(0x8008, jsr(0xa8e0), jsr(labels["tick"]))
    if scheduler == "rx-tail":
        patch(0xe2d6, jsr(0xc7a8), jsr(labels["service"]))
    elif scheduler != "r6":
        patch(0xe2c4, jsr(0x8000), jsr(labels["service"]))
    # Reserve the uppermost queue bytes for our state. Both wrapping
    # comparisons and the initial free-slot count must be adjusted together.
    queue_limit = b"\x8c" + (DIAG_START if diagnostic else DIRTY).to_bytes(2, "big")
    patch(0xd746, bytes.fromhex("8c 16 5d"), queue_limit)
    patch(0xded1, bytes.fromhex("8c 16 5d"), queue_limit)
    patch(0xe210, bytes.fromhex("ce 01 7f"), b"\xce" + (QUEUE_INITIAL_FREE - (len(DIAG_FIELDS) if diagnostic else 0)).to_bytes(2, "big"))
    # Correct the two-byte CRC adjustment word, retaining version, timestamp,
    # and vectors. Unmodified source has zero CRC residue over the complete ROM.
    i = CRC_WORD - ROM_START
    prefix = crc_hqx(rom[:i], 0xffff)
    suffix = bytes(rom[i + 2:])
    correction = next((v.to_bytes(2, "big") for v in range(65536)
                        if crc_hqx(v.to_bytes(2, "big") + suffix, prefix) == 0), None)
    require(correction is not None, "no CRC correction")
    patch(CRC_WORD, bytes.fromhex("25 13"), correction)
    require(crc(rom) == 0, "patched image CRC is invalid")
    require(rom[0x7fec:] == original[0x7fec:], "version or interrupt vectors changed")
    return bytes(rom), labels, changes


def repackage(update: Update, original: bytes, modified: bytes) -> bytes:
    frames: list[bytes] = []
    for page in update.pages:
        erase = next(f for f in update.frames if len(f) == 11 and f[8] == page)
        frames.append(erase)
        for index in range(128):
            address = (page * 128 + index) * 32
            i = address - ROM_START
            raw = modified[i:i + 32]
            old = update.blocks.get(address)
            if old is not None:
                frames.append(old.packet if raw == old.raw else encode_block(address, raw))
            elif raw != original[i:i + 32]:
                frames.append(encode_block(address, raw))
    result = b"".join(frames)
    decoded = parse_update(result)
    require(bytes(image(decoded)) == modified, "repack verification failed")
    for address, block in update.blocks.items():
        i = address - ROM_START
        if modified[i:i + 32] == original[i:i + 32]:
            require(decoded.blocks[address].packet == block.packet, "unchanged packet modified")
    require(crc(image(decoded)) == 0, "repacked CRC failed")
    return result


def load_sources() -> tuple[Update, bytes]:
    raw, boot = APPLICATION.read_bytes(), BOOT.read_bytes()
    require(digest(raw) == APP_HASH, "input application not exact known MKS-70 3.24")
    require(digest(boot) == BOOT_HASH, "input bootloader not exact known 1.02")
    update = parse_update(raw)
    boot_update = parse_update(boot, boot=True)
    original = bytes(image(update))
    require(crc(original) == 0, "original CRC failed")
    print(f"Original application: {len(update.frames)} frames, {len(update.blocks)} blocks, CRC {crc(original):04x}")
    print(f"Bootloader: {len(boot_update.frames)} frames, {len(boot_update.blocks)} blocks; not modified")
    return update, original


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__)
    mode = p.add_mutually_exclusive_group(required=True)
    mode.add_argument("--inspect", action="store_true")
    mode.add_argument("--build", action="store_true")
    p.add_argument("--revision", choices=("3", "4", "5", "6", "7", "8"), default="3",
                   help="3: historical build, 4: quiet scheduler, 5: routed comparison, 6: routed foreground tick, 7: routed tick with protected note claims, 8: interruptible private display")
    p.add_argument("--output", type=Path)
    args = p.parse_args()
    update, original = load_sources()
    scheduler = {"3": "r3", "4": "rx-quiet", "5": "r5", "6": "r6", "7": "r7", "8": "r8"}[args.revision]
    modified, labels, changes = patched_image(original, scheduler=scheduler)
    print(f"Revision {args.revision} ({scheduler})")
    if args.revision in ("5", "6"):
        print("RESEARCH ONLY. Additional unreleased gates under saturated MIDI. Do not flash.")
    if args.revision == "7":
        require(digest(modified) == "6973b1c1fae9d846ee17afdf705950e1357897fb546a541cb95d447b9b33d57f",
                "r7 ROM differs from the regression image")
        print("RESEARCH ONLY. Saturated note coalescing and in-flight display delays remain. Hardware unvalidated.")
    if args.revision == "8":
        require(digest(modified) == "18d835d66099c8b72cd1cdf1b43e6cb68813750582b569934760a988e3720bcb",
                "r8 ROM differs from the regression image")
        print("RESEARCH ONLY. Hardware unvalidated. Display gaps and saturated note timing need testing.")
    result = repackage(update, original, modified)
    print(f"Reconstructed application: {len(result)} bytes, SHA256 {digest(result)}, CRC {crc(modified):04x}")
    print("Injection labels: " + ", ".join(f"{name}={address:04x}" for name, address in labels.items()))
    for address, old, new in changes:
        print(f"  {address:04x}: {len(old):3d} bytes; " +
              (f"{old.hex(' ')} -> {new.hex(' ')}" if len(old) <= 8 else "injected code"))
    if args.build:
        require(args.output is not None, "--build requires explicit --output")
        require(args.output.suffix.lower() == ".syx", "output must be a .syx file")
        require(args.output.resolve() not in (APPLICATION.resolve(), BOOT.resolve()), "refusing to overwrite source")
        with args.output.open("xb") as out:
            out.write(result)
        print(f"Wrote EXPERIMENTAL, NOT HARDWARE-TESTED application: {args.output}")
    else:
        require(args.output is None, "--inspect does not write files")


if __name__ == "__main__":
    main()
