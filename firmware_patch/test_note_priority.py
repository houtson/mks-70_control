"""R8 queue ownership and instruction tests with deterministic ISR boundaries."""
import unittest

from display_echo import APPLICATION, CURSOR, DIRTY, QUEUE_FREE, HOLD, image, parse_update, patched_image
from test_display_echo import CPU, I


class PriorityTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rom, cls.labels, _ = patched_image(bytes(image(parse_update(APPLICATION.read_bytes()))), scheduler="r8")

    def begin(self, start):
        c = CPU(self.rom)
        c.put_word(0x90, start)
        c.put_word(0x92, start)
        c.mem[0x135a], c.mem[0x135c] = 11, 2
        c.mem[0x1200:0x1220] = bytes(range(32, 64))
        c.mem[0x1240:0x1260] = bytes((i % 4) << 6 for i in range(32))
        c.run(self.labels["tick"])
        self.assertEqual(len(c.queued()), 53)
        self.assertEqual(c.get_word(CURSOR), c.get_word(0x90))
        c.put_word(0xc5, 0x6000)
        # A test callback using the real native F1 selector and producer.
        code = bytes.fromhex("bd df 15 86 c0 bd de c7 86 3c bd de c7 86 64 bd de c7 39")
        c.mem[0x6000:0x6000+len(code)] = code
        return c

    def scan(self, c):
        c.mem[0x78ee] = 100
        c.x = 0x78ed
        saved = c.sp, c.b
        c.run(0xd302)
        self.assertEqual((c.sp, c.b), saved)
        self.assertEqual((c.x, c.a, c.cc & I), (0x796d, 128, 0))
        self.assertEqual(len(c.queued()) + c.get_word(0x94), QUEUE_FREE)

    def drain(self, c, n):
        out = bytearray()
        for _ in range(n):
            self.assertTrue(c.mem[0x11] & 4)
            c.mem[0x11] |= 0x20
            c.run(0xd735)
            out.append(c.mem[0x13])
        self.assertEqual(len(c.queued()) + c.get_word(0x94), QUEUE_FREE)
        return bytes(out)

    def test_all_boundaries_and_back_to_back_scans(self):
        note = bytes.fromhex("f1 c0 3c 64")
        for start in (0x14dd, 0x14ff, 0x15ea, DIRTY-2):
            for cut in range(54):
                with self.subTest(start=start, cut=cut):
                    c = self.begin(start)
                    frame = c.queued()
                    self.assertEqual(self.drain(c, cut), frame[:cut])
                    c.mem[0x1200] ^= 1  # no recapture when resuming
                    self.scan(c)
                    if cut == 0 or cut >= 52:
                        # No selector consumed yet, or at most F7 left.
                        self.assertEqual(c.queued(), frame[cut:] + note)
                        continue
                    self.assertEqual(c.queued(), note)
                    self.assertEqual(c.mem[HOLD], 0x82)
                    self.scan(c)
                    # Same board remains selected until the private resume.
                    self.assertEqual(self.drain(c, 7), note + note[1:])
                    c.run(self.labels["tick"])
                    self.assertFalse(c.queued())
                    c.run(self.labels["tick"])
                    want = b"\xf5" + frame[cut:]
                    self.assertEqual(c.queued(), want)
                    self.assertEqual(self.drain(c, len(want)), want)
                    self.assertFalse(c.mem[0x11] & 4)
                    self.assertEqual(c.get_word(0x94), QUEUE_FREE)

    def test_repeated_partial_drains_and_native_takeover(self):
        for n in range(1, 15):
            c = self.begin(DIRTY-24)
            frame = c.queued()
            self.drain(c, 17)
            self.scan(c)
            self.drain(c, 4)
            for _ in range(2):
                c.run(self.labels["tick"])
            self.drain(c, n)
            self.scan(c)
            self.assertEqual(self.drain(c, 4), bytes.fromhex("f1 c0 3c 64"))
            c.run(0xdf28)  # next native external message must follow F7
            self.assertEqual(c.queued(), b"\xf5" + frame[16+n:] + b"\xf5")
            self.assertEqual(c.mem[0xd8], 0)
            self.assertEqual(c.sp, 0x17ff)

        for target in (0xdf28, 0xdf20, 0xdf24):
            c = self.begin(0x14dd)
            self.drain(c, 15)
            c.run(target)
            before = c.queued()
            self.scan(c)
            self.assertEqual(c.queued(), before + bytes.fromhex("f1 c0 3c 64"))

    def test_parked_frame_has_no_deadline(self):
        c = self.begin(0x14ff)
        frame = c.queued()
        self.drain(c, 12)
        self.scan(c)
        for _ in range(10):
            c.run(self.labels["tick"])
        self.assertEqual(self.drain(c, 4), bytes.fromhex("f1 c0 3c 64"))
        for address in (0x9d, 0x9f, 0xab, 0xac, 0xd5, 0xaf):
            c.mem[address] = 1
            for _ in range(300):
                c.run(self.labels["tick"])
            self.assertFalse(c.queued())
            c.mem[address] = 0
        for _ in range(2):
            c.run(self.labels["tick"])
        self.assertEqual(c.queued(), b"\xf5" + frame[12:])

    def test_final_isr_race_and_pointer_ownership(self):
        # Advance the real transmitter after the optimistic length check,
        # just before SEI. A one-byte suffix must stay in place.
        c = self.begin(DIRTY-3)
        self.drain(c, 51)
        fetch = c.fetch
        def interrupt():
            if c.pc == self.labels["detach"]:
                c.fetch = fetch
                pc = c.pc
                self.drain(c, 1)
                c.pc = pc
            return fetch()
        c.fetch = interrupt
        self.scan(c)
        self.assertEqual(c.queued(), bytes.fromhex("f7 f1 c0 3c 64"))
        c = self.begin(0x14dd)
        self.drain(c, 12)
        c.a = 0xf8
        c.run(0xdec7)  # an untagged writer also invalidates ownership
        before = c.queued()
        self.scan(c)
        self.assertEqual(c.queued(), before + bytes.fromhex("f1 c0 3c 64"))

    def test_parked_rescan_is_bounded_and_respects_other_requests(self):
        for request, timed, calls in ((1,0,2), (1,1,1), (3,0,1), (5,0,1), (2,0,1)):
            c = self.begin(0x14ff)
            self.drain(c, 23)
            self.scan(c)
            self.drain(c, 4)
            c.mem[0x12d2] = timed
            fetch = c.fetch
            visits = []
            def during_callback():
                if c.pc == 0x6000:
                    visits.append(c.mem[0xca])
                    c.mem[0x9f] = request
                    c.mem[0x78ee] = 0x80
                return fetch()
            c.fetch = during_callback
            self.scan(c)
            self.assertEqual(visits, [100, 0][:calls])
            self.assertEqual(c.mem[0x9f], request)
            self.assertEqual(c.mem[0x78ee], 0x80)
