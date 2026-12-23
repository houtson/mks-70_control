#!/usr/bin/env python3
"""Run or replay a Pico-timed channel 3 Tone A cutoff experiment."""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import sys

import midi_debug as debug

PERIODS = (250, 100, 50, 25, 12)
VALUES = tuple(range(10, 101, 10))
PREFIX = bytes.fromhex("f0 41 36 02 24 20 01 22")


def capture_stage(elf, period, restore):
    before, after, rows = debug.capture(elf, period, restore, sweep=True)
    events = []
    for serial, ms, info, *words in rows:
        data = struct.pack("<32I", *words)[:info & 255]
        events.append([serial, ms, "TX" if info & 256 else "RX", data.hex(" ").upper()])
    return dict(period=period, restore=restore, before=before, after=after, events=events)


def analyse(stage, reference=None):
    period, restore = stage["period"], stage["restore"]
    before, after = stage["before"], stage["after"]
    _, request, reply, status, total, errors, a, _ = after
    cmd = 0xa2000000 | ((((before[2] >> 16) + 1) & 255) << 16) | (restore << 8) | period
    if request != cmd or reply != cmd or status != 2 or (a & 127) != restore or not a:
        raise ValueError(f"Restore not verified: {debug.STATUS[status]}, A={debug.tone(a)}")
    if errors != before[5] or [row[0] for row in stage["events"]] != list(range(before[4]+1, total+1)):
        raise ValueError("Input error or incomplete trace")
    tx, rx = [], []
    for serial, ms, direction, hexdata in stage["events"]:
        data = bytes.fromhex(hexdata)
        if direction == "TX":
            tx.append((serial, ms, data))
        else:
            screen = debug.display(data)
            if screen[5:11] == "TONE-A" and screen[16:27] == "52 VCF FREQ" and screen[30:32].strip().isdigit():
                rx.append((serial, ms, int(screen[30:32])))
    if [x[2] for x in tx] != [PREFIX + bytes((v, 247)) for v in (*VALUES, restore)]:
        raise ValueError("Unexpected transmission or missing edit/restore")
    restored = [v for i, _, v in rx if i > tx[-1][0]]
    if not restored or restored[-1] != debug.expected_cutoff(restore):
        raise ValueError(f"Check rack: restore echo {restored} for raw {restore}")
    # Ignore old screens and keep restoration out of the sweep statistics.
    screens = [e for e in rx if tx[0][0] < e[0] < tx[-1][0]]
    if reference is None:
        if period != 250:
            raise ValueError("Run 250 ms first to obtain the display reference")
        reference = []
        for left, right in zip(tx, tx[1:]):
            seen = [v for i, _, v in screens if left[0] < i < right[0]]
            if not seen:
                raise ValueError("Incomplete baseline: no echo before the next edit")
            reference.append(seen[-1])
        if any(y <= x for x, y in zip(reference, reference[1:])):
            raise ValueError(f"Ambiguous baseline: {reference}")
    latencies, timely = [], 0
    for index, expected in enumerate(reference):
        # A frame can arrive several commands late. Match by the distinct
        # display value, never just by the most recent outgoing message.
        serial, ms, _ = tx[index]
        match = next(((i, t) for i, t, v in screens if i > serial and v == expected), None)
        latencies.append(None if not match else (match[1] - ms) & 0xffffffff)
        if match and match[0] < tx[index + 1][0]:
            timely += 1
    gaps = [(y[1] - x[1]) & 0xffffffff for x, y in zip(tx, tx[1:-1])]
    final = bool(screens and screens[-1][2] == reference[-1] and latencies[-1] is not None)
    return dict(interval_ms=period, tx_gaps_ms=gaps, echo_values=[e[2] for e in screens],
                matched=sum(x is not None for x in latencies), before_next=timely,
                latency_ms=latencies, final=final, restored_display=restored[-1],
                reference=reference)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--replay", type=Path, help="analyse a saved capture offline")
    mode.add_argument("--save", type=Path, help="run live and create a new JSONL trace")
    parser.add_argument("--elf", type=Path, default=debug.ROOT / "build/swd/mks70_navigation.elf")
    parser.add_argument("--restore", type=int, help="known raw cutoff before starting")
    args = parser.parse_args()
    reference = None
    if args.replay:
        for row in args.replay.read_text().splitlines():
            result = analyse(json.loads(row), reference)
            reference = result["reference"]
            print(json.dumps(result))
        return
    if args.restore is None or not 0 <= args.restore <= 127:
        parser.error("supply a known raw --restore value from 0 to 127")
    if debug.expected_cutoff(args.restore) in (debug.expected_cutoff(10), debug.expected_cutoff(100)):
        parser.error("baseline must be distinguishable from the first and last steps")
    with args.save.open("x") as log:
        for period in PERIODS:
            stage = capture_stage(args.elf, period, args.restore)
            print(json.dumps(stage), file=log, flush=True)
            result = analyse(stage, reference)
            reference = result["reference"]
            print(json.dumps(result), flush=True)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, subprocess.TimeoutExpired) as exc:
        sys.exit(str(exc))
