"""Check one channel-3 transfer in the Pico's SWD log without accessing USB."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "firmware/pico2"))
from bank_check import check


def log(messages, errors=1, gap=0):
    lines = [f"Events {len(messages)}, RX errors {errors}, state idle"]
    for i, m in enumerate(messages, 1):
        lines.append(f"{i} {i * 35 + (gap if i > 30 else 0)} ms RX {m.hex(' ').upper()}")
    return "\n".join(lines)


def bank():
    return [bytes([240, 65, 55, 2, 36, level, 1, 0, n]) + bytes(size) + b'\xf7'
            for level, count, size in [(48, 64, 96), (32, 50, 59)] for n in range(count)]


class TestBank(unittest.TestCase):
    def test_fresh(self):
        rows = bank()
        self.assertEqual(check(log(rows), log(rows + rows)), b''.join(rows))
        with self.assertRaisesRegex(ValueError, "No fresh"):
            check(log(rows), log(rows))

    def test_short_and_missing(self):
        rows = bank()
        for i in (26, 39, 52, 81):
            rows[i] = rows[i][:-65] + b'\xf7'
        del rows[12:14]
        with self.assertRaisesRegex(ValueError, "I-B5, I-B6, I-D3, I-E8, I-G5, Tone 018"):
            check(log([]), log(rows))

    def test_second_rack_pattern(self):
        rows = bank()
        for i in (13, 27, 41):
            rows[i] = rows[i][:16] + rows[i][80:]
        # A 64-byte gap spanning two Tone frames can leave a single
        # valid-looking F0...F7 envelope with 74 bytes and the first ID.
        rows[92:94] = [rows[92][:32] + rows[93][27:]]
        del rows[54:56]
        with self.assertRaisesRegex(ValueError, "I-B6, I-D4, I-F2, I-G7, I-G8, Tone 029, Tone 030"):
            check(log([]), log(rows))

    def test_slow_transfer(self):
        rows = bank()
        self.assertEqual(check(log([]), log(rows, gap=453)), b''.join(rows))

    def test_bad_record(self):
        for offset, value in [(3, 0), (6, 2), (7, 1), (8, 64), (9, 16), (-1, 246)]:
            rows = bank()
            bad = bytearray(rows[1])
            bad[offset] = value
            rows[1] = bad
            with self.assertRaisesRegex(ValueError, "invalid BLD"):
                check(log([]), log(rows))

    def test_discontinuity(self):
        rows = bank()
        for after in [log(rows, errors=2), log(rows, gap=1000), log(rows + rows),
                      log(rows[::-1]), log(rows[1:] + rows[:1])]:
            with self.assertRaises(ValueError):
                check(log([]), after)


if __name__ == "__main__":
    unittest.main()
