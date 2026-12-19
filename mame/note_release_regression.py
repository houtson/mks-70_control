#!/usr/bin/env python3
"""Verify r7 note claims, including notes arriving during a private transmission."""
from concurrent.futures import ThreadPoolExecutor
import argparse
import statistics

import endurance_test as e
import stress_test as s
from module_route import destinations, verify_modules
from route_replay import LOCAL, OUT, f
from voice_phase import gates

LOG = OUT / "r7"
EXE = LOCAL / "mame-mks70"


def board_events(tx, start):
    """The dual-mode fixtures expect each native gate on F9 then F1."""
    bus = list(destinations(tx))
    for i, (t, b, dest) in enumerate(bus):
        if t < start or dest not in (0xf9, 0xf1):
            continue
        if 0xc0 <= b <= 0xc5 or 0xd0 <= b <= 0xd5:
            yield t, dest, b & 0xf0, bus[i+1][1], bus[i+2][1]


def check_claims(lines, *, priority=False):
    pending, active = {}, set()
    claimed = None
    expected = []
    overwritten = arrivals = consumed = 0
    for line in lines:
        if not line.startswith(("NOTE ", "CLEAR ", "HANDLER ")):
            continue
        kind, t, slot, *values = line.split()
        slot = int(slot, 16)
        data = [int(x, 16) for x in values]
        flood = float(t) >= 20.6
        if kind == "NOTE":
            if flood:
                arrivals += 1
                overwritten += slot in pending
            pending[slot] = data[0]
        elif kind == "CLEAR":
            f.require(claimed is None and pending.pop(slot, None) == data[0], line)
            claimed = slot, data[0] & 127
        else:
            index, velocity = data
            f.require(claimed == (slot, velocity) and index == slot - 0x78ee, line)
            claimed = None
            if not flood:
                continue
            consumed += 1
            pitch = index + 21
            if velocity or pitch in active:
                for board in (0xf9, 0xf1):
                    expected.append((float(t), board, 0xc0 if velocity else 0xd0, pitch, velocity))
            if velocity:
                active.add(pitch)
            else:
                active.discard(pitch)
    f.require(arrivals == 280 and consumed + overwritten == arrivals, "incomplete flood trace")
    f.require(not pending and claimed is None and not active, "undrained note state")
    tx = [(float(t), int(b, 16)) for t, _, b in f.parse(lines, "TX")]
    actual = list(board_events(tx, 20.6))
    f.require(actual and len(actual) == len(expected), "flood gate count differs from claims")
    for got, want in zip(actual, expected):
        f.require(got[0] >= want[0] and got[1:] == want[1:], (got, want))
    f.require(not gates(tx, 20.6, 21.5)[1], "unreleased running-status gate")
    f.require(not any(20.6 <= x.start < 20.788 and x.data.startswith(f.DISPLAY_PREFIX)
                      for x in f.sysex_frames(tx, priority=priority)), "private frame during running flood")
    print(f"{len(actual)} flood board commands match the claimed sequence. "
          f"{consumed} claims, {overwritten} input transitions superseded before claim.")


def collision(revision):
    # One bank and known dual Patch. Vary the first note relative to the
    # edit, including times inside the non-pre-emptible private frame.
    events = [(t, m) for t, m in s.fixture() if t <= 5]
    for i, delay in enumerate(range(20, 100, 5)):
        when = 5.1 + i * .225
        note = 60 + i % 4
        events.extend([(when, s.ipr(0x20, 1, 0x22, i+32)),
                       (when+delay*.001, bytes([0x90, note, 100])),
                       (when+delay*.001+.055, bytes([0x80, note, 0]))])
    mode = "vecoven" if revision == "stock" else "echo"
    lines = s.run(EXE, mode, events, logdir=LOG, log_suffix="-collision",
                  scheduler="r3" if mode == "vecoven" else revision, phase_only=True)
    rx = [(float(t), int(b, 16)) for t, _, b in f.parse(lines, "RX")]
    f.require(bytes(b for t,b in rx) == b"".join(m for t,m in events), "input mismatch")
    tx = [(float(t), int(b, 16)) for t, _, b in f.parse(lines, "TX")]
    from module_route import separate_priority
    frames = [x for x in f.sysex_frames(separate_priority(tx)[0] if revision=="r8" else tx) if x.data.startswith(f.DISPLAY_PREFIX)]
    expected, arrival = [], []
    pos = 0
    for t, msg in events:
        pos += len(msg)
        if msg[0] in (0x90, 0x80):
            for board in (0xf9, 0xf1):
                expected.append((board, 0xc0 if msg[2] else 0xd0, msg[1], msg[2]))
                arrival.append(rx[pos-1][0])
    actual = list(board_events(tx, 15.05))
    f.require([x[1:] for x in actual] == expected, f"{revision} collision gates")
    f.require(not gates(tx, 15.05, 18.95)[1], f"{revision} collision release")
    overlap = sum(any(x.start <= t <= x.end for x in frames) for t in arrival[::2])
    f.require(mode == "vecoven" or overlap > 0, "missed display overlap")
    delays = [(event[0]-t)*1000 for event,t in zip(actual,arrival)]
    f.require(min(delays) >= 0, "early gate")
    print(f"{revision} first-board delays in ms by edit offset (on, off): " +
          " ".join(f"{delay}({delays[4*i]:.2f}, {delays[4*i+2]:.2f})"
                   for i, delay in enumerate(range(20, 100, 5))))
    print(f"{revision} {len(actual)} ordered commands, {overlap} arrivals during display, "
          f"median {statistics.median(delays):.3f} ms, worst {max(delays):.3f} ms")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--revision", choices=("r7","r8"), default="r7")
    rev = parser.parse_args().revision
    LOG = OUT / rev
    verify_modules()
    LOG.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(max_workers=3) as pool:
        list(pool.map(collision, ("stock", "r7" if rev=="r8" else "r6", rev)))
    stock = e.run("vecoven", 10, EXE, True, rev, LOG)
    current = e.run("echo", 10, EXE, True, rev, LOG)
    f.require(stock[:2] == current[:2], "native SysEx or realtime difference")
    trace = [(LOG/f"endurance-{v}-10s-running-flood.log").read_text().splitlines()
             for v in ("vecoven", rev)]
    a = e.analyse_voice_output(trace[0])
    b = e.analyse_voice_output(trace[1], priority=rev=="r8")
    f.require(a[1] == b[1] and not (a[0]-b[0]), "lost native voice or other commands")
    check_claims(trace[1], priority=rev=="r8")
