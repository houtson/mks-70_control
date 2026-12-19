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

    def finish(self) -> bytes:
        for pos, label, kind in self.fixups:
            require(kind == "relative", "invalid relocation")
            d = self.labels[label] - (self.base + pos + 1)
            require(-128 <= d <= 127, "relative branch out of range")
            self.code[pos] = d & 255
        return bytes(self.code)


def injected_code(*, scheduler: str = "r3") -> tuple[bytes, dict[str, int]]:
    require(scheduler in ("r3", "rx-quiet", "rx-pending", "rx-tail"), "unknown scheduler")
    a = Assembler(INJECT)
    # Replaces AIM #$fd,$9d at both display-output entries. Preserve A and
    # reproduce the original instruction's condition-code effects.
    a.label("mark_dirty")
    a.emit(0x36, 0x86, 1)               # PSHA; LDAA #1
    a.word(0xb7, DIRTY)                 # STAA dirty
    a.emit(0x32, 0x71, 0xfd, 0x9d, 0x39)  # PULA; AIM; RTS

    # Replaces JSR $a8e0 on the firmware's periodic-display tick.
    a.label("tick")
    a.word(0x7d, HOLD)                  # TST hold
    a.branch(0x27, "old_tick")          # BEQ old_tick
    a.word(0x7a, HOLD)                  # DEC hold
    a.label("old_tick")
    a.word(0x7e, 0xa8e0)               # JMP old_tick (original)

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

    # Replaces the normal main-loop JSR $8000. This leaves the real
    # display service first, and does not poll-send from bulk-dump loops.
    a.label("service")
    a.call(0xc7a8 if scheduler == "rx-tail" else 0x8000)
    a.emit(0x36, 0x37, 0x3c, 0x07, 0x36)  # PSHA; PSHB; PSHX; TPA; PSHA
    # Guard conditions branch to early_restore, close enough for REL8.
    a.word(0xb6, 0x135c)               # existing global SysEx TX flag
    a.emit(0x85, 2)                    # BITA #2
    a.branch(0x26, "enabled")
    a.word(0x7f, VALID)                # SEND/OFF invalidates cache for resync
    a.branch(0x20, "early_restore")
    a.label("enabled")
    a.word(0x7d, DIRTY)
    a.branch(0x26, "pending")
    a.word(0x7d, VALID)
    a.branch(0x27, "pending")          # first snapshot / SEND re-enabled
    a.word(0xb6, 0x135a)               # detect channel-only changes too
    a.emit(0x84, 0x0f)
    a.word(0xb1, SNAPSHOT)             # CMPA cached channel
    a.branch(0x27, "early_restore")    # no pending update, already synchronised
    a.label("pending")
    if scheduler != "r3":
        # Native activity flag, before the status-indicator service clears it.
        a.emit(0x7b, 0x80, 0x9d)       # TIM #$80,$9d
        a.branch(0x26, "early_restore")
        # Native pending edit flags, serviced by the main MIDI dispatcher.
        for address in (0xab, 0xac):
            a.word(0x7d, address)
            a.branch(0x26, "early_restore")
        if scheduler in ("rx-quiet", "rx-tail"):
            # Native MIDI activity LED hold counter (main-loop iterations).
            a.word(0x7d, 0xd5)
            a.branch(0x26, "early_restore")
    a.word(0x7d, HOLD)
    a.branch(0x26, "early_restore")
    a.emit(0xde, 0x90, 0x9c, 0x92)     # LDX write pointer; CPX read pointer
    a.branch(0x26, "early_restore")    # queue not empty
    a.emit(0xde, 0x94)                 # LDX free count
    a.word(0x8c, FRAME_LENGTH)         # equal pointers also occur when full
    a.branch(0x25, "early_restore")    # insufficient room
    a.branch(0x20, "capture")
    a.label("early_restore")
    a.emit(0x32, 0x06, 0x38, 0x33, 0x32, 0x39)  # PULA; TAP; PULX; PULB; PULA; RTS
    a.label("capture")
    # Do not modify the cache until the queue is idle and has space for an
    # entire frame. Capture once, then send from that same buffer, so IRQ
    # activity cannot invalidate the identity of the transmitted snapshot.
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
    a.branch(0x26, "restore")
    # Send through the original MIDI enqueue primitive, not directly to SCI.
    for v in MESSAGE_HEADER:
        send_immediate(v)
    a.word(0xb6, SNAPSHOT)             # cached channel
    a.call(0xdec7)
    send_immediate(1)                  # snapshot message
    a.word(0xce, SNAPSHOT + 1)
    a.label("send_payload")
    a.emit(0xa6, 0)                    # LDAA 0,X
    a.call(0xdec7)
    a.emit(0x08)
    a.word(0x8c, QUEUE_END_ORIGINAL)
    a.branch(0x26, "send_payload")
    send_immediate(0xf7)
    a.emit(0x86, 1)
    a.word(0xb7, VALID)                # only after the full frame is queued
    a.emit(0x86, HOLD_TICKS)
    a.word(0xb7, HOLD)                 # throttle actual sends, not no-op refreshes
    # Separate epilogue to avoid an out-of-range backwards branch.
    a.label("restore")
    a.emit(0x32, 0x06, 0x38, 0x33, 0x32, 0x39)

    return a.finish(), a.labels


def patched_image(original: bytes, *, scheduler: str = "r3") -> tuple[bytes, dict[str, int], list[tuple[int, bytes, bytes]]]:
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

    code, labels = injected_code(scheduler=scheduler)
    patch(INJECT, b"\xff" * len(code), code)
    patch(0x804a, bytes.fromhex("71 fd 9d"), jsr(labels["mark_dirty"]))
    patch(0x80eb, bytes.fromhex("71 fd 9d"), jsr(labels["mark_dirty"]))
    patch(0x8008, jsr(0xa8e0), jsr(labels["tick"]))
    if scheduler == "rx-tail":
        patch(0xe2d6, jsr(0xc7a8), jsr(labels["service"]))
    else:
        patch(0xe2c4, jsr(0x8000), jsr(labels["service"]))
    # Reserve the uppermost queue bytes for our state. Both wrapping
    # comparisons and the initial free-slot count must be adjusted together.
    queue_limit = b"\x8c" + DIRTY.to_bytes(2, "big")
    patch(0xd746, bytes.fromhex("8c 16 5d"), queue_limit)
    patch(0xded1, bytes.fromhex("8c 16 5d"), queue_limit)
    patch(0xe210, bytes.fromhex("ce 01 7f"), b"\xce" + QUEUE_INITIAL_FREE.to_bytes(2, "big"))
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
    p.add_argument("--revision", choices=("3", "4"), default="3",
                   help="3: historical r3 build; 4: receive-priority quiet scheduler")
    p.add_argument("--output", type=Path)
    args = p.parse_args()
    update, original = load_sources()
    scheduler = "rx-quiet" if args.revision == "4" else "r3"
    modified, labels, changes = patched_image(original, scheduler=scheduler)
    print(f"Revision {args.revision} ({scheduler})")
    result = repackage(update, original, modified)
    print(f"Reconstructed application: {len(result)} bytes, SHA256 {digest(result)}, CRC {crc(modified):04x}")
    print("Injection labels: " + ", ".join(f"{name}={address:04x}" for name, address in labels.items()))
    for address, old, new in changes:
        print(f"  {address:04x}: {len(old):3d} bytes; " +
              (f"{old.hex(' ')} -> {new.hex(' ')}" if len(old) <= 8 else "new display-echo code"))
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
