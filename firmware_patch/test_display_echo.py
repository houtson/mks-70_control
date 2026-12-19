#!/usr/bin/env python3
"""Focused instruction-level tests, not a complete 63B01 emulator."""
import random
import unittest
from hashlib import sha256

from display_echo import (APPLICATION, BOOT, APP_HASH, BOOT_HASH, DIRTY, HOLD, HOLD_TICKS,
                          VALID, CURSOR, SNAPSHOT, SNAPSHOT_SIZE, QUEUE_END_ORIGINAL,
                          QUEUE_FREE, QUEUE_INITIAL_FREE, FRAME_LENGTH, MESSAGE_HEADER, crc, digest, image,
                          injected_code, pack32, parse_update, patched_image, repackage, unpack32)

from monitor_display import decode

C, V, Z, N, I, H = 1, 2, 4, 8, 16, 32


class CPU:
    """Execute the actual injected opcodes and existing MIDI queue producer.

    Original display service and timer routines are opaque stubs. The SCI
    transmit ISR is run in isolation; no asynchronous interrupts or hardware timing are simulated. Branches/flags/stack are modelled only
    for the instructions exercised here. The ROM queue code runs, not a mock.
    """
    def __init__(self, rom):
        self.mem = bytearray(65536)
        self.mem[0x8000:] = rom
        self.a, self.b, self.x, self.cc = 0x9a, 0x62, 0x4321, 0xe3
        self.sp, self.pc = 0x17ff, 0
        self.display_calls, self.tick_calls = 0, 0
        self.steps = 0
        self.put_word(0x94, QUEUE_FREE)
        self.put_word(0x90, 0x14dd)
        self.put_word(0x92, 0x14dd)

    def get_word(self, p):
        return (self.mem[p] << 8) | self.mem[p + 1]

    def put_word(self, p, v):
        self.mem[p:p + 2] = v.to_bytes(2, "big")

    def fetch(self):
        out = self.mem[self.pc]
        self.pc += 1
        return out

    def word(self):
        return self.fetch() * 256 + self.fetch()

    def push(self, v):
        self.mem[self.sp] = v & 255
        self.sp -= 1

    def pop(self):
        self.sp += 1
        return self.mem[self.sp]

    def pushword(self, v):
        self.push(v & 255)
        self.push(v >> 8)

    def popword(self):
        return self.pop() * 256 + self.pop()

    def nz(self, v, bits=8):
        self.cc &= ~(N | Z | V)
        v &= (1 << bits) - 1
        if v == 0:
            self.cc |= Z
        if v & (1 << (bits - 1)):
            self.cc |= N

    def relative(self, condition):
        offset = self.fetch()
        if condition:
            self.pc = (self.pc + (offset if offset < 128 else offset - 256)) & 0xffff

    def run(self, address):
        self.pushword(0xffff)
        self.pc = address
        self.steps = 0
        initial_registers = self.a, self.b, self.x, self.cc
        while self.pc != 0xffff:
            self.steps += 1
            if self.steps > 50000:
                raise AssertionError(f"instruction budget exceeded at {self.pc:04x}")
            if self.pc == 0x8000:
                self.display_calls += 1
                self.pc = self.popword()
                continue
            if self.pc == 0xa8e0:
                self.tick_calls += 1
                self.pc = self.popword()
                continue
            oldpc = self.pc
            op = self.fetch()
            if op == 0x36:
                self.push(self.a)
            elif op == 0x37:
                self.push(self.b)
            elif op == 0x3c:
                self.pushword(self.x)
            elif op == 0x32:
                self.a = self.pop()
            elif op == 0x33:
                self.b = self.pop()
            elif op == 0x38:
                self.x = self.popword()
            elif op == 0x07:
                self.a = self.cc
            elif op == 0x06:
                self.cc = self.a
            elif op == 0x39:
                self.pc = self.popword()
            elif op == 0x3b:
                # Isolated ISR test: model RTI restoring hardware-saved registers.
                self.a, self.b, self.x, self.cc = initial_registers
                self.pc = self.popword()
            elif op == 0xbd:
                target = self.word()
                self.pushword(self.pc)
                self.pc = target
            elif op == 0x7e:
                self.pc = self.word()
            elif op == 0x86:
                self.a = self.fetch()
                self.nz(self.a)
            elif op == 0xb6:
                self.a = self.mem[self.word()]
                self.nz(self.a)
            elif op == 0xb7:
                self.mem[self.word()] = self.a
                self.nz(self.a)
            elif op == 0x97:
                self.mem[self.fetch()] = self.a
                self.nz(self.a)
            elif op == 0x7b:
                imm, dst = self.fetch(), self.fetch()
                self.nz(self.mem[dst] & imm)
            elif op == 0x71:
                imm, dst = self.fetch(), self.fetch()
                self.mem[dst] &= imm
                self.nz(self.mem[dst])
            elif op == 0x72:
                imm, dst = self.fetch(), self.fetch()
                self.mem[dst] |= imm
                self.nz(self.mem[dst])
            elif op == 0x7d:
                self.nz(self.mem[self.word()])
                self.cc &= ~C
            elif op == 0x7a:
                dst = self.word()
                self.mem[dst] = (self.mem[dst] - 1) & 255
                self.nz(self.mem[dst])
                if self.mem[dst] == 127:
                    self.cc |= V
            elif op == 0x7f:
                self.mem[self.word()] = 0
                self.nz(0)
                self.cc &= ~C
            elif op == 0x85:
                self.nz(self.a & self.fetch())
            elif op == 0x84:
                self.a &= self.fetch()
                self.nz(self.a)
            elif op in (0x8c, 0x9c):
                imm = self.word() if op == 0x8c else self.get_word(self.fetch())
                self.nz(self.x - imm, bits=16)
                self.cc = (self.cc & ~C) | (C if self.x < imm else 0)
            elif op in (0xde, 0xfe):
                self.x = self.get_word(self.fetch() if op == 0xde else self.word())
                self.nz(self.x, bits=16)
            elif op == 0xce:
                self.x = self.word()
                self.nz(self.x, bits=16)
            elif op in (0xdf, 0xff):
                self.put_word(self.fetch() if op == 0xdf else self.word(), self.x)
                self.nz(self.x, bits=16)
            elif op == 0xa6:
                self.a = self.mem[(self.x + self.fetch()) & 0xffff]
                self.nz(self.a)
            elif op == 0xa7:
                self.mem[(self.x + self.fetch()) & 0xffff] = self.a
                self.nz(self.a)
            elif op == 0xa1:
                val = self.mem[(self.x + self.fetch()) & 0xffff]
                self.nz(self.a - val)
                self.cc = (self.cc & ~C) | (C if self.a < val else 0)
            elif op == 0xb1:
                val = self.mem[self.word()]
                self.nz(self.a - val)
                self.cc = (self.cc & ~C) | (C if self.a < val else 0)
            elif op == 0x08:
                self.x = (self.x + 1) & 0xffff
                self.cc = (self.cc & ~Z) | (Z if self.x == 0 else 0)
            elif op == 0x09:
                self.x = (self.x - 1) & 0xffff
                self.cc = (self.cc & ~Z) | (Z if self.x == 0 else 0)
            elif op == 0x44:
                carry = self.a & 1
                self.a >>= 1
                self.nz(self.a)
                self.cc = (self.cc & ~C) | carry
                if carry:
                    self.cc |= V
            elif op == 0x16:
                self.b = self.a
                self.nz(self.b)
            elif op == 0x17:
                self.a = self.b
                self.nz(self.a)
            elif op == 0x1b:
                total = self.a + self.b
                half = (self.a & 15) + (self.b & 15)
                overflow = ~(self.a ^ self.b) & (self.a ^ total) & 128
                self.a = total & 255
                self.nz(self.a)
                self.cc = (self.cc & ~(C | H)) | (C if total > 255 else 0) | (H if half > 15 else 0)
                if overflow:
                    self.cc |= V
            elif op == 0x27:
                self.relative(bool(self.cc & Z))
            elif op == 0x26:
                self.relative(not (self.cc & Z))
            elif op == 0x20:
                self.relative(True)
            elif op == 0x25:
                self.relative(bool(self.cc & C))
            elif op == 0x0f:
                self.cc |= I
            elif op == 0x0e:
                self.cc &= ~I
            else:
                raise AssertionError(f"unsupported opcode {op:02x} at {oldpc:04x}")

    def queued(self):
        start, end = self.get_word(0x92), self.get_word(0x90)
        out = bytearray()
        while start != end:
            out.append(self.mem[start])
            start += 1
            if start == DIRTY:
                start = 0x14dd
            if len(out) > QUEUE_FREE:
                raise AssertionError("queue not bounded")
        return bytes(out)

    def drain(self):
        self.put_word(0x92, self.get_word(0x90))
        self.put_word(0x94, QUEUE_FREE)


class TestPatch(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = APPLICATION.read_bytes()
        cls.update = parse_update(cls.source)
        cls.original = bytes(image(cls.update))
        cls.rom, cls.labels, cls.changes = patched_image(cls.original)

    def test_all_source_frames_and_rom_integrity(self):
        self.assertEqual(digest(self.source), APP_HASH)
        self.assertEqual(digest(BOOT.read_bytes()), BOOT_HASH)
        self.assertEqual(len(parse_update(BOOT.read_bytes(), boot=True).blocks), 391)
        self.assertEqual(len(self.update.blocks), 801)
        self.assertEqual(crc(self.original), 0)
        self.assertEqual(crc(self.rom), 0)
        self.assertEqual(self.rom[0x7fec:], self.original[0x7fec:])
        patched = repackage(self.update, self.original, self.rom)
        self.assertEqual(bytes(image(parse_update(patched))), self.rom)
        self.assertEqual(repackage(self.update, self.original, self.original), self.source)
        diff = {0x8000 + i for i, (before, after) in enumerate(zip(self.original, self.rom)) if before != after}
        ranges = {address + i for address, old, new in self.changes for i in range(len(new))}
        self.assertTrue(diff <= ranges)
        self.assertEqual(sha256(APPLICATION.read_bytes()).hexdigest(), APP_HASH)

    def test_rx_quiet_scheduler_defers_without_losing_dirty_snapshot(self):
        rom, labels, changes = patched_image(self.original, scheduler="rx-quiet")
        self.assertEqual(crc(rom), 0)
        self.assertEqual(rom[0x7fec:], self.original[0x7fec:])
        c = CPU(rom)
        c.mem[0x135c] = 3
        c.mem[DIRTY] = 1
        c.mem[0x1200:0x1220] = b"A" * 32
        saved = c.a, c.b, c.x, c.cc, c.sp
        for address, value in ((0x9d, 0x80), (0xab, 1), (0xac, 1), (0xd5, 21)):
            c.mem[address] = value
            c.run(labels["service"])
            self.assertEqual(c.queued(), b"")
            self.assertEqual(c.mem[DIRTY], 1)
            self.assertEqual((c.a, c.b, c.x, c.cc, c.sp), saved)
            c.mem[address] = 0
        # Local display continues to be serviced. The latest, not the
        # originally deferred screen, must be sent when MIDI is quiet.
        c.mem[0x1200:0x1220] = b"B" * 32
        c.run(labels["service"])
        self.assertEqual(c.display_calls, 5)
        self.assertEqual(decode(c.queued()).characters, b"B" * 32)
        self.assertEqual(c.mem[DIRTY], 0)
        self.assertEqual((c.a, c.b, c.x, c.cc, c.sp), saved)
        c.drain()
        c.run(labels["service"])
        self.assertEqual(c.queued(), b"")

    def test_packing_roundtrip(self):
        rng = random.Random(324)
        for _ in range(100):
            raw = bytes(rng.randrange(256) for _ in range(32))
            self.assertEqual(unpack32(pack32(raw)), raw)

    def test_dirty_hook_preserves_registers_and_original_mask(self):
        c = CPU(self.rom)
        c.mem[0x9d] = 0xff
        old = c.a, c.b, c.x, c.sp
        c.run(self.labels["mark_dirty"])
        self.assertEqual(c.mem[DIRTY], 1)
        self.assertEqual(c.mem[0x9d], 0xfd)
        self.assertEqual((c.a, c.b, c.x, c.sp), old)

    def test_snapshot_through_real_queue_producer_and_wrap(self):
        c = CPU(self.rom)
        # Force the actual firmware producer to wrap across our reserved bytes.
        c.put_word(0x90, DIRTY - 3)
        c.put_word(0x92, DIRTY - 3)
        c.mem[QUEUE_END_ORIGINAL] = 0xA5  # adjacent original flash workspace
        c.mem[DIRTY] = 1
        c.mem[0x135c] = 2
        c.mem[0x135a] = 4
        chars = bytes((i * 11) & 255 for i in range(32))
        attrs = bytes((i * 71 + 9) & 255 for i in range(32))
        c.mem[0x1200:0x1220] = chars
        c.mem[0x1240:0x1260] = attrs
        old = c.a, c.b, c.x, c.cc, c.sp
        c.run(self.labels["service"])
        msg = c.queued()
        self.assertEqual(len(msg), FRAME_LENGTH)
        self.assertEqual(msg[:8], MESSAGE_HEADER + bytes((4, 1)))
        self.assertEqual(msg[8:40], bytes(v & 127 for v in chars))
        decoded = [(msg[40 + i // 3] >> (2 * (i % 3))) & 3 for i in range(32)]
        self.assertEqual(decoded, [v >> 6 for v in attrs])
        self.assertEqual(msg[-1], 0xf7)
        monitor = decode(msg)
        self.assertIsNotNone(monitor)
        self.assertEqual(monitor.channel, 5)
        self.assertEqual(monitor.characters, bytes(v & 127 for v in chars))
        self.assertEqual(monitor.attributes, tuple(v >> 6 for v in attrs))
        self.assertIsNone(decode(msg[:-1]))
        self.assertIsNone(decode(msg[:5] + b"\x02" + msg[6:]))
        self.assertTrue(all(v < 128 for v in msg[1:-1]))
        self.assertEqual(c.get_word(0x94), QUEUE_FREE - FRAME_LENGTH)
        self.assertEqual(c.mem[DIRTY], 0)
        self.assertEqual(c.mem[HOLD], HOLD_TICKS)
        self.assertEqual(c.mem[VALID], 1)
        self.assertEqual(c.get_word(CURSOR), QUEUE_END_ORIGINAL)
        self.assertEqual(c.mem[SNAPSHOT:SNAPSHOT+SNAPSHOT_SIZE],
                         msg[6:7]+msg[8:-1])
        self.assertEqual(c.mem[QUEUE_END_ORIGINAL], 0xA5)
        self.assertEqual((c.a, c.b, c.x, c.cc, c.sp), old)
        self.assertEqual(c.display_calls, 1)
        # Also execute the patched original transmit interrupt routine.
        # Drive TDRE (transmitter ready) manually for each byte.
        actual = bytearray()
        for _ in range(FRAME_LENGTH):
            c.mem[0x11] |= 0x20
            c.run(0xd735)
            actual.append(c.mem[0x13])
        self.assertEqual(bytes(actual), msg)
        self.assertEqual(c.get_word(0x94), QUEUE_FREE)
        self.assertEqual(c.get_word(0x92), c.get_word(0x90))
        self.assertEqual(c.mem[0x11] & 4, 0)
        self.assertEqual(c.mem[DIRTY], 0)
        self.assertEqual(c.mem[HOLD], HOLD_TICKS)

    def test_real_startup_sentinel_and_full_queue_guard(self):
        c = CPU(self.rom)
        c.put_word(0x94, QUEUE_INITIAL_FREE)
        c.put_word(0x92, 0x14dc)
        c.mem[0x11] = 0x24
        c.run(0xd735)
        self.assertEqual(c.get_word(0x92), c.get_word(0x90))
        self.assertEqual(c.get_word(0x94), QUEUE_FREE)
        c.mem[DIRTY] = 1
        c.mem[0x135c] = 2
        c.put_word(0x94, 0)  # equal pointers, but ring is full
        c.run(self.labels["service"])
        self.assertEqual(c.get_word(0x94), 0)
        self.assertEqual(c.mem[DIRTY], 1)
        c.put_word(0x94, QUEUE_FREE)
        c.run(self.labels["service"])
        self.assertEqual(len(c.queued()), FRAME_LENGTH)

    def test_holdoff_backpressure_and_sysex_send_setting(self):
        c = CPU(self.rom)
        c.mem[DIRTY] = 1
        c.mem[0x135c] = 1  # receive-only
        c.run(self.labels["service"])
        self.assertEqual(c.queued(), b"")
        self.assertEqual(c.mem[DIRTY], 1)
        c.mem[0x135c] = 3
        c.put_word(0x94, QUEUE_FREE - 1)
        c.mem[0x14dd] = 0x01
        c.put_word(0x90, 0x14de)
        c.run(self.labels["service"])
        self.assertEqual(c.queued(), b"\x01")
        self.assertEqual(c.mem[DIRTY], 1)
        c.drain()
        c.run(self.labels["service"])
        self.assertEqual(len(c.queued()), FRAME_LENGTH)
        c.drain()
        c.run(self.labels["mark_dirty"])
        for _ in range(HOLD_TICKS - 1):
            c.run(self.labels["tick"])
            c.run(self.labels["service"])
            self.assertEqual(c.queued(), b"")
        c.run(self.labels["tick"])
        c.run(self.labels["service"])
        self.assertEqual(c.queued(), b"")  # identical dirty refresh suppressed
        self.assertEqual(c.mem[DIRTY], 0)
        self.assertEqual(c.mem[VALID], 1)
        self.assertEqual(c.tick_calls, HOLD_TICKS)
        c.drain()
        for _ in range(HOLD_TICKS + 2):
            c.run(self.labels["tick"])
            c.run(self.labels["service"])
        self.assertEqual(c.queued(), b"")
        self.assertEqual(c.mem[HOLD], 0)

    def test_exact_identity_and_send_resynchronisation(self):
        c = CPU(self.rom)
        service = self.labels["service"]
        tick = self.labels["tick"]
        mark = self.labels["mark_dirty"]
        c.mem[0x135c] = 2
        # Even an all-zero first snapshot must be sent, with no dirty flag.
        c.run(service)
        first = c.queued()
        self.assertEqual(len(first), FRAME_LENGTH)
        self.assertEqual(c.mem[VALID], 1)

        def idle():
            c.drain()
            for _ in range(HOLD_TICKS):
                c.run(tick)

        idle()
        # Repeated physical-display refreshes without wire-visible changes.
        for _ in range(12):
            c.run(mark)
            c.run(service)
            self.assertEqual(c.queued(), b"")
            self.assertEqual(c.mem[HOLD], 0)
        # High bit of char and low six attribute bits are not sent.
        c.mem[0x1200] = 0x80
        c.mem[0x1240] = 0x3f
        c.run(mark)
        c.run(service)
        self.assertEqual(c.queued(), b"")
        # Attribute-only update, including the last packed group's tail.
        c.mem[0x125f] = 0x80
        c.run(mark)
        c.run(service)
        self.assertEqual(len(c.queued()), FRAME_LENGTH)
        self.assertEqual(decode(c.queued()).attributes[-1], 2)
        idle()
        # Return to an earlier snapshot: only consecutive equals suppressed.
        c.mem[0x125f] = 0
        c.run(mark)
        c.run(service)
        self.assertEqual(c.queued(), first)
        idle()
        # Channel-only change is wire-visible too.
        c.mem[0x135a] = 4
        c.run(service)
        channel_frame = c.queued()
        self.assertEqual(decode(channel_frame).channel, 5)
        idle()
        c.mem[0x135c] = 0
        c.run(service)
        self.assertEqual(c.mem[VALID], 0)
        c.mem[0x135c] = 2
        c.run(service)    # SEND/OFF -> SEND/ON resynchronises once
        self.assertEqual(c.queued(), channel_frame)
        idle()
        c.run(mark)
        c.run(service)
        self.assertEqual(c.queued(), b"")

    def test_latest_pending_change_with_busy_queue_and_holdoff(self):
        c = CPU(self.rom)
        service = self.labels["service"]
        mark = self.labels["mark_dirty"]
        c.mem[0x135c] = 2
        c.mem[0x1200] = ord("A")
        c.run(service)
        first = c.queued()
        cache = bytes(c.mem[SNAPSHOT:SNAPSHOT+SNAPSHOT_SIZE])
        self.assertEqual(decode(first).characters[0], ord("A"))
        # Multiple updates while the previous frame is queued and hold active.
        for char in b"BC":
            c.mem[0x1200] = char
            c.run(mark)
            c.run(service)
            self.assertEqual(c.queued(), first)
            self.assertEqual(c.mem[DIRTY], 1)
            self.assertEqual(bytes(c.mem[SNAPSHOT:SNAPSHOT+SNAPSHOT_SIZE]), cache)
        for _ in range(HOLD_TICKS):
            c.run(self.labels["tick"])
        c.run(service)
        self.assertEqual(c.queued(), first)  # still busy after hold expires
        c.drain()
        c.run(service)
        self.assertEqual(decode(c.queued()).characters[0], ord("C"))
        self.assertEqual(c.mem[DIRTY], 0)

    def test_randomised_snapshots_and_queue_wrap(self):
        rng = random.Random(32403)
        c = CPU(self.rom)
        c.mem[0x135c] = 2
        c.mem[QUEUE_END_ORIGINAL] = 0xA5
        previous = None
        sent = 0
        for i in range(120):
            if i % 4 == 0:
                c.mem[0x1200:0x1220] = bytes(rng.randrange(256) for _ in range(32))
                c.mem[0x1240:0x1260] = bytes(rng.randrange(256) for _ in range(32))
                c.mem[0x135a] = rng.randrange(256)
            elif i % 4 == 1:
                # Change only bits not represented by the wire format.
                c.mem[0x1200+rng.randrange(32)] ^= 0x80
                c.mem[0x1240+rng.randrange(32)] ^= 0x3f
                c.mem[0x135a] ^= 0xf0
            elif i % 4 == 2:
                c.mem[0x1240+rng.randrange(32)] ^= 0x40
            else:
                c.mem[0x1200+rng.randrange(32)] ^= 1
            expected = (1+(c.mem[0x135a]&15),
                        bytes(v&127 for v in c.mem[0x1200:0x1220]),
                        tuple(v>>6 for v in c.mem[0x1240:0x1260]))
            c.run(self.labels["mark_dirty"])
            c.run(self.labels["service"])
            if expected == previous:
                self.assertEqual(c.queued(), b"")
            else:
                message = c.queued()
                snap = decode(message)
                self.assertIsNotNone(snap)
                self.assertEqual((snap.channel, snap.characters, snap.attributes), expected)
                # Drain via original transmit ISR for every actual byte.
                actual = bytearray()
                for _ in message:
                    c.mem[0x11] |= 0x20
                    c.run(0xd735)
                    actual.append(c.mem[0x13])
                self.assertEqual(bytes(actual), message)
                self.assertEqual(c.get_word(0x94), QUEUE_FREE)
                sent += 1
            self.assertEqual(c.get_word(0x90), c.get_word(0x92))
            self.assertEqual(c.mem[QUEUE_END_ORIGINAL], 0xA5)
            for _ in range(HOLD_TICKS):
                c.run(self.labels["tick"])
            previous = expected
        self.assertEqual(sent, 90)


if __name__ == "__main__":
    unittest.main(verbosity=2)
