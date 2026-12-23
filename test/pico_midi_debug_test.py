"""Replay raw bench frames through the SWD reader without a Pico."""
import contextlib
import io
import json
from pathlib import Path
import struct
import sys
import unittest

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "firmware/pico2"))
import midi_debug as debug
import cutoff_sweep as sweep


def trace():
    rows = []
    for line in (root / "docs/pico-swd-cutoff-a.txt").read_text().splitlines()[1:]:
        serial, ms, _, direction, *payload = line.split()
        length = 10 if direction == "TX" else 52
        data = bytes.fromhex(" ".join(payload[:length]))
        info = length + (256 if direction == "TX" else 0)
        rows.append([int(serial), int(ms), info, *struct.unpack("<32I", data.ljust(128, b"\0"))])
    return rows


def replay(events):
    value = events[0][5] & 255
    cmd = 0xa1014e00 | value
    before = [0, 0, 0, 0, 0, 1, 0, 0]
    after = [0, cmd, cmd, 2, 4, 1, 256 + 78, 0]
    with contextlib.redirect_stdout(io.StringIO()):
        debug.report(before, after, events, value, 78)


class TraceTest(unittest.TestCase):
    def test_ia1(self):
        events = []
        for line in (root / "docs/pico-swd-ia1.txt").read_text().splitlines()[1:]:
            serial, ms, _, direction, *payload = line.split()
            length = 2 if direction == "TX" else payload.index("F7") + 1
            data = bytes.fromhex(" ".join(payload[:length]))
            info = length | (256 if direction == "TX" else 0)
            events.append([int(serial), int(ms), info, *struct.unpack("<32I", data.ljust(128, b"\0"))])
        before = [0x4d4b5303] + [0] * 7
        after = [before[0], debug.LOAD_IA1, debug.LOAD_IA1, 7, 8, 0, 512 + 44, 512 + 68]
        with contextlib.redirect_stdout(io.StringIO()):
            debug.verify_ia1(before, after, events)
            # The rack can suppress an unchanged display.
            after[4] -= 1
            debug.verify_ia1(before, after, events[:-1])
            after[4] += 1
            before[5] = after[5] = 1
            debug.verify_ia1(before, after, events)
        for index in [1, 2, 3, 4, 5, 6, 7]:
            changed = after.copy()
            changed[index] ^= 1
            with self.assertRaises(ValueError):
                debug.verify_ia1(before, changed, events)
        for i, word, bit in [(0, 3, 8), (1, 4, 24), (3, 3, 24), (6, 4, 16)]:
            changed = [e.copy() for e in events]
            changed[i][word] ^= 1 << bit
            with self.assertRaises(ValueError):
                debug.verify_ia1(before, after, changed)

    def test_sweep(self):
        stages = [json.loads(line) for line in
                  (root / "docs/pico-swd-cutoff-sweep.jsonl").read_text().splitlines()]
        self.assertEqual([s["period"] for s in stages], list(sweep.PERIODS))
        reference = None
        for stage, count in zip(stages, (10, 10, 6, 3, 1)):
            result = sweep.analyse(stage, reference)
            reference = result["reference"]
            self.assertEqual(reference, [debug.expected_cutoff(v) for v in sweep.VALUES])
            self.assertEqual(result["tx_gaps_ms"], [stage["period"]] * 9)
            self.assertEqual(result["matched"], count)
            self.assertTrue(result["final"])
            self.assertEqual(result["restored_display"], 60)
        # A delayed screen belongs to its own edit even after the next TX.
        self.assertEqual(sweep.analyse(stages[3], reference)["latency_ms"][1], 41)
        self.assertEqual(sweep.analyse(stages[2], reference)["latency_ms"][-1], 97)
        stages[4]["events"][-1][-1] = stages[4]["events"][-3][-1]
        with self.assertRaisesRegex(ValueError, "restore echo"):
            sweep.analyse(stages[4], reference)

    def test_trace(self):
        data = trace()
        self.assertEqual(len(data), 40)
        for i in range(0, len(data), 4):
            replay(data[i:i + 4])

    def test_wrong_echo(self):
        data = trace()[:4]
        data[1] = data[3]
        with self.assertRaisesRegex(ValueError, "display echo"):
            replay(data)

    def test_wrong_tone(self):
        data = trace()[:4]
        data[0][4] ^= 3 << 16
        with self.assertRaisesRegex(ValueError, "TX not verified"):
            replay(data)


if __name__ == "__main__":
    unittest.main()
