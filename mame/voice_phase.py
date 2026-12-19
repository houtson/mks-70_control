#!/usr/bin/env python3
"""Sweep the start of the saturated mixed burst. Assigner SCI, no DIN sampling."""
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import argparse
import csv

from module_route import BOARDS, destinations, verify_modules
from route_replay import f, OUT, LOCAL, application
from display_echo import note_scan_code
import stress_test as s


def gates(tx, start, end):
    # Keep selection state across the window, including F5 before private
    # frames. C0..C5 / D0..D5 are board gates only on a board route.
    bus = list(destinations(tx))
    events = Counter()
    active = {}
    for i, (t, b, dest) in enumerate(bus):
        if dest not in BOARDS or not (0xc0 <= b <= 0xc5 or 0xd0 <= b <= 0xd5):
            continue
        if t >= end:
            break
        (_, pitch, d1), (_, velocity, d2) = bus[i+1:i+3]
        f.require(dest == d1 == d2 and max(pitch,velocity)<128, "malformed voice command")
        key = dest, b & 15
        if b < 0xd0:
            active[key] = pitch
        else:
            f.require(active.pop(key, None) == pitch, "orphan release or gate pitch mismatch")
        if t >= start:
            events[dest,b & 0xf0,pitch,velocity] += 1
    return events, active


def measure(case):
    offset, revision = case
    events = [(t,b) for t,b in s.fixture(full_rate_offset=offset*.001) if t<9]
    mode = "vecoven" if revision=="stock" else "echo"
    diag = revision=="r4D"
    lines = s.run(LOCAL/"mame-mks70",mode,events,logdir=OUT/"phase",
                  log_suffix=f"-{offset}",scheduler="r3" if diag or mode=="vecoven" else revision,
                  diagnostic=f.R4D if diag else None,phase_only=True)
    rx = bytes(int(b,16) for t,_,b in f.parse(lines,"RX"))
    f.require(rx==b"".join(msg for t,msg in events), "RDR mismatch")
    s.performance_check(lines,16,17.75,s.GROUPS)
    edits = sum(s.apply_counts(lines,16,17.75,s.GROUPS))
    tx = [(float(t),int(b,16)) for t,_,b in f.parse(lines,"TX")]
    frames = f.sysex_frames(tx, priority=revision=="r8")
    busy = sum(16+offset*.001 <= x.start < 16+offset*.001+1.6384
               and x.data.startswith(f.DISPLAY_PREFIX) for x in frames)
    counts, active = gates(tx,16,18.95)
    on, off = (sum(n for k,n in counts.items() if k[1]==op) for op in (192,208))
    # PC in a MAME memory tap is already past the instruction operands.
    # Count a definite loss only when a *different* value was cleared.
    claims = {}
    losses = 0
    load_pc, clear_pc = "d30e", "d31c"
    if revision in ("r7", "r8"):
        claim = note_scan_code()[1]["claim"]
        load_pc, clear_pc = f"{claim+3:04x}", f"{claim+5:04x}"
    reads = 0
    for t, kind, addr, value, pc in f.parse(lines, "SLOT"):
        if kind == "R" and pc == load_pc:
            claims[addr] = value
        if kind == "R" and pc == clear_pc and addr in claims:
            reads += 1
            losses += claims.pop(addr) != value
    if revision in ("r7", "r8"):
        f.require(reads >= s.GROUPS and not claims and losses == 0,
                  f"missing or inconsistent slot claims at {offset} ms")
    return (offset, revision, edits, on, off, len(active), busy, losses if revision != "scan" else "-"), counts


if __name__ == "__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--versions", nargs="+", choices=("stock","r4","r4D","selector","r5","r6","r7","r8","scan"), default=["stock","r4","r4D","r6"])
    args=p.parse_args()
    verify_modules()
    for rev in args.versions:
        application(rev)
    (OUT/"phase").mkdir(parents=True,exist_ok=True)
    cases=[(ms,v) for ms in range(21) for v in args.versions]
    results, voices = {}, {}
    filename = "phase-r8.csv" if "r8" in args.versions else "phase-r7.csv" if "r7" in args.versions else "phase.csv"
    with ThreadPoolExecutor(max_workers=4) as pool, (OUT/filename).open("w") as fp:
        writer=csv.writer(fp, lineterminator="\n")
        writer.writerow(["ms","revision","edits","starts","releases","active","busy_private", "changed_before_clear"])
        for row, counts in pool.map(measure,cases):
            voices[row[:2]] = counts
            results[row[:2]] = row[2:]
            writer.writerow(row)
            fp.flush()
            print(*row, flush=True)

    failed = False
    for rev in args.versions:
        rows = [results[ms, rev] for ms in range(21)]
        active = [ms for ms, row in enumerate(rows) if row[3]]
        print(rev, "starts", sum(row[1] for row in rows), "releases", sum(row[2] for row in rows),
              "unreleased at offsets", active)
        if "stock" in args.versions and rev != "stock":
            new = [ms for ms in active if not results[ms, "stock"][3]]
            fewer = [ms for ms, row in enumerate(rows) if row[1] < results[ms, "stock"][1]]
            print(rev, "new unreleased offsets", new, "fewer starts at offsets", fewer)
            failed |= bool(new or fewer or any(row[4] for row in rows))
            if rev in ("r7", "r8"):
                lost = {ms: voices[ms, "stock"] - voices[ms, rev] for ms in range(21)}
                deficits = {ms: dict(v) for ms, v in lost.items() if v}
                print(rev, "stock-only counts by offset, board, command, pitch and velocity", deficits)
                failed |= bool(active or deficits)
    if failed:
        print("HOLD: saturated voice traffic differs adversely from stock.")
        raise SystemExit(2)
