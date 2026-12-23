#!/usr/bin/env python3
"""Measure the three MKS-70 Tone A VCF scales. Keep the original SWD traces."""
import argparse
import csv
import json
from pathlib import Path
import struct
import subprocess
import sys

import midi_debug as debug

PARAMETERS = {0x22: ("cutoff", "52 VCF FREQ"), 0x23: ("resonance", "53 VCF RES"),
              0x25: ("envelope", "55 VCF ENV")}
ORDER = [raw for offset in range(4) for raw in range(offset, 128, 4)]


def collect(elf, address, restore):
    before, after, rows = debug.capture(elf, address, restore, mapping=True)
    events = []
    for serial, ms, info, *words in rows:
        data = struct.pack("<32I", *words)[:info & 255]
        events.append([serial, ms, "TX" if info & 256 else "RX", data.hex(" ").upper()])
    return dict(address=address, restore=restore, before=before, after=after, events=events)


def decode(record):
    address, restore = record["address"], record["restore"]
    before, after = record["before"], record["after"]
    events = record["events"]
    name, label = PARAMETERS[address]
    request = 0xa3000000 | ((((before[2] >> 16) + 1) & 255) << 16) | (restore << 8) | address
    if after[1:4] != [request, request, 2]:
        raise ValueError(f"{name}: restore not verified, status {debug.STATUS[after[3]]}")
    if before[5] != after[5] or [e[0] for e in events] != list(range(before[4] + 1, after[4] + 1)):
        raise ValueError(f"{name}: MIDI RX error or overwritten trace")
    values = ORDER + [restore]
    prefix = bytes.fromhex("F0 41 36 02 24 20 01") + bytes([address])
    replies, times, identities = [], [], set()
    for serial, ms, direction, hexdata in events:
        data = bytes.fromhex(hexdata)
        if direction == "TX":
            if len(times) >= len(values) or data != prefix + bytes([values[len(times)], 0xF7]):
                raise ValueError(f"Unexpected TX at event {serial}")
            replies.append([])
            times.append(ms)
        elif replies:
            screen = debug.display(data)
            if screen[5:11] == "TONE-A" and screen[16:30].strip() == label:
                field = screen[30:].strip()
                if field.isdigit():
                    identities.add(screen[:16])
                    replies[-1].append((int(field), (ms - times[-1]) & 0xffffffff))
    if not identities:
        raise ValueError(f"{name}: no matching screens. Check the rack is displaying Tone A {label}.")
    if len(times) != 129 or len(identities) != 1:
        raise ValueError(f"{name}: {len(times)} transmissions, rack identities {identities}")
    missing = [v for v, r in zip(ORDER + ["restore"], replies) if not r]
    if missing:
        raise ValueError(f"{name}: missing replies for {missing}")
    if any(len(set(v for v, _ in r)) != 1 for r in replies):
        raise ValueError(f"{name}: inconsistent replies inside one step")
    mapping = dict(zip(ORDER, (r[0][0] for r in replies)))
    if replies[-1][0][0] != mapping[restore]:
        raise ValueError(f"{name}: restore screen does not match measured value")
    delays = [r[0][1] for r in replies[:-1]]
    gaps = [(y - x) & 0xffffffff for x, y in zip(times, times[1:-1])]
    identity = identities.pop().strip()
    print(f"{identity} {name}: 128/128, {len(set(mapping.values()))} distinct, "
          f"gap {min(gaps)}..{max(gaps)} ms, echo {min(delays)}..{max(delays)} ms, "
          f"restore {restore} -> {mapping[restore]}")
    return [mapping[i] for i in range(128)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--elf", type=Path, default=debug.ROOT / "build/swd/mks70_navigation.elf")
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--measure", choices=[p[0] for p in PARAMETERS.values()])
    mode.add_argument("--compare", action="store_true")
    parser.add_argument("--restore", type=int)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    if args.measure:
        if args.restore is None or not 0 <= args.restore <= 127:
            parser.error("supply the raw starting value with --restore")
        address = next(a for a, p in PARAMETERS.items() if p[0] == args.measure)
        args.directory.mkdir(parents=True, exist_ok=True)
        with (args.directory / (args.measure + ".json")).open("x") as log:
            record = collect(args.elf, address, args.restore)
            json.dump(record, log, indent=1)
        decode(record)
    else:
        tables = {}
        for address, (name, _) in PARAMETERS.items():
            record = json.loads((args.directory / (name + ".json")).read_text())
            if record["address"] != address:
                raise ValueError(f"Wrong address in {name} trace")
            tables[name] = decode(record)
        rows = list(zip(*tables.values()))
        with (args.directory / "vcf-display.csv").open("w", newline="") as f:
            writer = csv.writer(f, lineterminator="\n")
            writer.writerow(["raw_midi", *tables])
            writer.writerows((i, *row) for i, row in enumerate(rows))
        print("Differences by raw MIDI value:", [(i, row) for i, row in enumerate(rows) if len(set(row)) != 1])


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        sys.exit(str(exc))
