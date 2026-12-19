#!/usr/bin/env python3
"""Measure both note edges during display transmission with MAME's serial decoder."""
import argparse
import csv
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from statistics import median

from module_route import check_routed, external, verify_modules
from note_release_regression import EXE, OUT, board_events, f, gates, s

LOG = OUT / "r8"
REVISIONS = ("stock", "r7", "r8")
KINDS = ("on", "off", "chord")


def fixture(kind):
    events = [(t, msg) for t, msg in s.fixture() if t <= 5]
    for i, delay in enumerate(range(23, 39)):
        when = 5.3 + i * .225
        events.append((when, s.ipr(0x20, 1, 0x22, i + 32)))
        edge = when + delay * .001
        for j in range(4 if kind == "chord" else 1):
            note = 60 + j if kind == "chord" else 60 + i % 4
            on = when - .08 if kind == "off" else edge + j * .002
            off = edge if kind == "off" else edge + .055 + j * .005
            events.extend(((on, bytes([0x90, note, 100])), (off, bytes([0x80, note, 0]))))
    return sorted(events)


def measure(case):
    revision, kind = case
    events = fixture(kind)
    stock = revision == "stock"
    lines = s.run(EXE, "vecoven" if stock else "echo", events, logdir=LOG, log_suffix="-edge-"+kind,
                  scheduler="r3" if stock else revision, phase_only=True, priority_trace=True)
    tx, frames = transport(lines, events, revision)
    rx = [(float(t), int(b,16)) for t,_,b in f.parse(lines,"RX")]
    displays = [x for x in frames if x.data.startswith(f.DISPLAY_PREFIX)]
    f.require(stock or len(displays)>=16,"insufficient frames")
    expected, arrival = [], []
    pos = 0
    for t, msg in events:
        pos += len(msg)
        if msg[0] in (0x90, 0x80):
            for board in (0xf9, 0xf1):
                expected.append((board, 0xc0 if msg[2] else 0xd0, msg[1], msg[2]))
                arrival.append(rx[pos-1][0])
    actual = list(board_events(tx, 15.2))
    f.require([x[1:] for x in actual]==expected, f"{revision} {kind} gate count/order")
    f.require(not gates(tx, 15.2, 18.95)[1], "unreleased gate")
    states = f.parse(lines, "STATE")
    f.require(states[-1][-4]==states[-1][-3] and int(states[-1][-2],16)==(384 if stock else 335), "queue")
    rows = []
    for i in range(0, len(expected), 2):
        t = arrival[i]
        window = next((x for x in displays if x.start <= t <= x.end), None)
        first, second = actual[i][0], actual[i+1][0]
        index = i//(16 if kind=="chord" else 4)
        rows.append((kind, revision, index+23, expected[i][2], "on" if expected[i][1]==192 else "off",
                     int(bool(window)), int(bool(window and first < window.end)),
                     round(1000*(first-t),4), round(1000*(second-t),4)))
    overlap = [r for r in rows if r[5]]
    during = sum(r[6] for r in overlap)
    if not stock:
        f.require(len(overlap)>=8, "overlap missing")
        if revision=="r8":
            f.require(during == len(overlap), "gate missed interrupted frame")
            f.require(all(0 <= row[-2] <= row[-1] for row in rows), "out-of-order board timing")
        else:
            f.require(during == 0, "unexpected priority on r7")
    counts = Counter(addr for t, addr, free, tag in f.parse(lines, "PRIO"))
    print(revision, kind, "gates", len(actual), "frames",len(displays), "overlap",len(overlap),
          "priority",during,"median/worst ms",median(r[-2] for r in (overlap or rows)),
          max(r[-2] for r in (overlap or rows)), "paths",dict(counts), flush=True)
    return rows, [x.data for x in frames if x.data.startswith(f.ROLAND_PREFIX)]


def transport(lines, events, revision, wire_check=True):
    rx, tx = ([(float(t), int(b, 16)) for t, _, b in f.parse(lines, key)] for key in ("RX", "TX"))
    stock = revision == "stock"
    wire = [(float(t), int(b, 16)) for t, b, err in f.parse(lines,"WIRE") if float(t) >= 9.9]
    f.require(all(err=="0" for t,b,err in f.parse(lines,"WIRE")), "framing error")
    f.require(not wire_check or bytes(b for t,b in tx)==bytes(b for t,b in wire), "R8 serial wire mismatch")
    f.require(bytes(b for t,b in rx)==b"".join(m for t,m in events), "input mismatch")
    if not stock:
        check_routed(wire if wire_check else tx, priority=revision=="r8")
    frames = f.sysex_frames(external(tx))
    screens = {float(t):bytes.fromhex(raw) for t,raw in f.parse(lines, "TX_SCREEN")}
    displays = [x for x in frames if x.data.startswith(f.DISPLAY_PREFIX)]
    f.require(stock or displays, "insufficient private frames")
    last = None
    for x in displays:
        d = f.decode(x.data)
        f.require(d and d.channel == 1 and d.characters+bytes(a<<6 for a in d.attributes)==screens[x.start],
                  "interrupted display bytes differ from snapshot")
        f.require(last != x.data, "duplicate")
        last = x.data
    return tx, frames


def takeover(revision):
    """A native external recall arriving before the quiet resume must wait for F7."""
    events = [(t,m) for t,m in s.fixture() if t <= 5]
    events.extend([(5.30,s.ipr(0x20,1,0x22,32)), (5.346,bytes([0x90,60,100])),
                   (5.351,bytes([0x80,60,0])), (5.355,s.pc(1))])
    lines = s.run(EXE,"vecoven" if revision=="stock" else "echo",events,logdir=LOG,
                  log_suffix="-native", scheduler="r3" if revision=="stock" else revision,
                  phase_only=True,priority_trace=True)
    tx, frames = transport(lines, events, revision)
    events_out = list(board_events(tx,15.3))
    f.require([event[1:] for event in events_out] ==
              [(b,op,60,v) for op,v in [(0xc0,100),(0xd0,0)] for b in (0xf9,0xf1)],
              "lost gate before native recall")
    native = [x for x in frames if x.start>15.3 and x.data.startswith(f.ROLAND_PREFIX)]
    f.require(len(native)==6, "recall")
    if revision=="r8":
        display = next(x for x in frames if x.start>15.3 and x.data.startswith(f.DISPLAY_PREFIX))
        f.require(display.start < events_out[0][0] < events_out[-1][0] < display.end < native[0].start,
                  "native SysEx did not follow resumed F7")
        f.require(any(a=="e61d" for t,a,free,tag in f.parse(lines,"PRIO")), "takeover not exercised")
        print("Both note edges before F7, next native reply at",native[0].start,flush=True)
    return [x.data for x in native]


def burst(case):
    revision, spacing, delay = case
    events = [(t,m) for t,m in s.fixture() if t <= 5]
    events.append((5.30,s.ipr(0x20,1,0x22,32)))
    for i in range(120):
        note = 60 + i % 4
        t = 5.30 + delay*.001 + spacing*.001*i
        events.extend(((t,bytes([0x90,note,100])),(t+spacing*.0005,bytes([0x80,note,0]))))
    lines = s.run(EXE,"vecoven" if revision=="stock" else "echo",events,logdir=LOG,
                  log_suffix=f"-profile-{spacing}-{delay}",scheduler="r3" if revision=="stock" else revision,
                  phase_only=True)
    tx, frames = transport(lines, events, revision, wire_check=False)
    first = float(f.parse(lines, "RX")[-718][0])
    overlap = next((x for x in frames if x.start<=first<x.end and x.data.startswith(f.DISPLAY_PREFIX)),None)
    counts, active = gates(tx,15.3,18.95)
    on, off = [sum(n for k,n in counts.items() if k[1]==op) for op in (192,208)]
    if revision != "stock":
        f.require(not active, "unreleased gate")
        if spacing==6:
            f.require(on==off==240,"lost a gate at 6 ms per pair")
    length = round(1000*(overlap.end-overlap.start),3) if overlap else 0
    return spacing, delay, revision, on, off, len(active), length


def bursts():
    with ThreadPoolExecutor(max_workers=4) as pool, (LOG/"bursts.csv").open("w") as fp:
        writer = csv.writer(fp, lineterminator="\n")
        writer.writerow(("pair_ms","offset_ms","revision","starts","releases","active","overlap_frame_ms"))
        for spacing in (2,4,6):
            cases = [(v,spacing,delay) for delay in range(42,58) for v in REVISIONS]
            rows = list(pool.map(burst,cases))
            writer.writerows(rows)
            for rev in REVISIONS:
                selected = [row for row in rows if row[2]==rev]
                print(spacing,rev,"starts/releases",sum(r[3] for r in selected),sum(r[4] for r in selected),
                      "residual offsets",sum(bool(r[5]) for r in selected),flush=True)
            f.require(sum(r[6]>0 for r in rows if r[2]=="r8")>=12, "missing burst collisions")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bursts", action="store_true", help="also run 144 short sustained burst comparisons")
    args = parser.parse_args()
    verify_modules()
    LOG.mkdir(exist_ok=True, parents=True)
    with ThreadPoolExecutor(max_workers=3) as pool, (LOG/"edges.csv").open("w") as fp:
        writer = csv.writer(fp, lineterminator="\n")
        writer.writerow(("test","revision","offset_ms","pitch","edge","during_frame","before_f7",
                         "first_board_ms","second_board_ms"))
        replies = list(pool.map(takeover, REVISIONS))
        f.require(replies[0]==replies[1]==replies[2], "native replies changed following interruption")
        for kind in KINDS:
            results = list(pool.map(measure, [(v,kind) for v in REVISIONS]))
            f.require(results[0][1] == results[1][1] == results[2][1], "native SysEx mismatch")
            for board in (-2,-1):
                worst = [max(row[board] for row in rows if row[5]) for rows,_ in results[1:]]
                f.require(worst[1] < worst[0], "no improvement in worst overlapping board delay")
            for rows,_ in results:
                writer.writerows(rows)
    if args.bursts:
        bursts()
