#!/usr/bin/env python3
"""Audit a single internal dump between two read-only midi_debug.py log captures."""
import argparse
from pathlib import Path
import re
import sys


def label(slot):
    if slot < 64:
        return f"I-{chr(65 + slot // 8)}{1 + slot % 8}"
    return f"Tone {slot - 63:03d}"


def classify(frame):
    if (len(frame) < 10 or frame[:5] != bytes.fromhex("f0 41 37 02 24")
            or frame[6:8] != b"\x01\x00" or frame[-1] != 247
            or any(x >= 128 for x in frame[1:-1])):
        return None
    level, index = frame[5], frame[8]
    if level == 48 and index < 64 and len(frame) == 106 and max(frame[9:-1]) < 16:
        return index
    if level == 32 and index < 50 and len(frame) == 69:
        return 64 + index
    return None


def parse(text):
    lines = text.splitlines()
    header = re.match(r"Events (\d+), RX errors (\d+),", lines[0] if lines else "")
    if not header:
        raise ValueError("Expected a midi_debug.py log")
    total, errors = map(int, header.groups())
    events = {}
    for line in lines[1:]:
        n, ms, unit, direction, *data = line.split()
        if unit != "ms" or direction not in ("TX", "RX") or int(n) in events:
            raise ValueError("Invalid trace row")
        # The debug report appends rendered display text after the SysEx.
        if "F7" in data:
            data = data[:data.index("F7") + 1]
        events[int(n)] = (int(ms), direction, bytes.fromhex(" ".join(data)))
    if list(events) != list(range(max(1, total - 319), total + 1)):
        raise ValueError("Incomplete event log")
    return total, errors, events


def check(before, after):
    start, errors, previous = parse(before)
    end, final_errors, events = parse(after)
    if end <= start or end - start > 320:
        raise ValueError("No fresh capture or ring overwritten")
    if start and (start not in events or events[start] != previous[start]):
        raise ValueError("Baseline lost or Pico restarted")
    if errors != final_errors:
        raise ValueError(f"RX errors changed from {errors} to {final_errors}")
    records, problems = {}, []
    last = None
    for serial in range(start + 1, end + 1):
        ms, direction, frame = events[serial]
        if direction != "RX" or frame[:3] != b"\xf0\x41\x37":
            continue
        # Compatibility 1 can take about half a second per record.
        # Reject long gaps rather than joining two partial transfers.
        if last is not None and ((ms - last) & 0xffffffff) > 1000:
            problems.append(f"Transfer interrupted at event {serial}")
        last = ms
        slot = classify(frame)
        if slot is None:
            problems.append(f"Event {serial} at {ms} ms invalid BLD ({len(frame)} bytes)")
        elif slot in records:
            problems.append(f"Duplicate {label(slot)}")
        else:
            records[slot] = frame
    missing = [label(i) for i in range(114) if i not in records]
    if missing:
        problems.append("Missing " + ", ".join(missing))
    if list(records) != sorted(records):
        problems.append("Records out of order")
    patches = sum(s < 64 for s in records)
    summary = f"Patches {patches}/64, Tones {len(records) - patches}/50"
    if problems:
        raise ValueError("\n".join([summary] + problems))
    return b"".join(records.values())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("--compare", type=Path, help="compare to an earlier complete binary dump")
    parser.add_argument("--save", type=Path, help="save complete records to a new local .syx file")
    args = parser.parse_args()
    bank = check(args.before.read_text(), args.after.read_text())
    print(f"Complete internal transfer: 64 Patches, 50 Tones, {len(bank)} bytes")
    if args.compare:
        if bank != args.compare.read_bytes():
            raise ValueError("Bank bytes differ")
        print("Every byte matched the reference.")
    if args.save:
        with args.save.open("xb") as output:
            output.write(bank)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError) as exc:
        sys.exit(str(exc))
