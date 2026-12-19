#!/usr/bin/env python3
"""Replay either CoreMIDI capture with the 8031 routing decision applied offline."""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import tempfile

import functional_test as f
from native_feedback import analyse
from recall_feedback_repro import HARDWARE_SETTINGS, PROFILE_STRING
from module_route import verify_modules, external, destinations, check_routed, MIDI

LOCAL = f.HERE / "local"
OUT = LOCAL / "audit"
CAPTURES = {
    "r4": ("190217-828247", "c889bcb07446e3d0e0f21ebbe6270d513544a3d14f0c7ed7a3e9832c9c58f21a"),
    "r4D": ("195409-859622", "a2adf52f6ff29834f2e3916cca50a0eee08e4cce743d680cbd8340ee8e19c657"),
}


def patch(apr):
    """Invert $AB5E for the two captured APRs. Unreported fields stay zero."""
    a = apr
    record = bytearray(48)
    record[:18] = a[:18]
    record[17] = 1 if a[17] == ord("1") else a[17]  # A1 VFD digit
    for dst, src in ((18,18),(19,19),(20,20),(21,21),(22,22),(23,25),(24,26),
                     (25,27),(26,28),(27,29),(28,30),(29,32),(30,34),(31,36),
                     (32,38),(33,39),(34,41),(35,43),(36,45),(37,47),(38,49)):
        record[dst] = a[src]
    record[18] |= (a[23] & 32) << 2
    record[26] |= (a[23] & 64) << 1
    for pos, bits in ((20,a[24]), (24,a[51]), (37,a[48])):
        record[pos] |= (bits & 2) << 6
        record[pos+1] |= (bits & 1) << 7
    for pos, src in ((27,33),(30,35),(32,42),(35,44),(45,50)):
        record[pos] |= a[src] << 7
    record[39] = a[31] << 5
    record[40] = a[40] << 5
    record[47] = a[52]
    return bytes(record)


def fixture(capture):
    stamp, expected = CAPTURES[capture]
    data = (LOCAL / f"native-feedback-20261219-{stamp}.log").read_bytes()
    f.require(f.digest(data)==expected, "capture changed")
    lines = data.decode().splitlines()
    rows, fragments = analyse(lines)
    tx = [(float(t),bytes.fromhex(msg),label) for t,label,msg in f.parse(lines,"TX")]
    f.require(len(rows)==len(tx)==16 and not fragments and "COMPLETE" in lines,"capture incomplete")
    labelled = [(16+t-tx[0][0], msg, label) for t,msg,label in tx]
    tones, patches = {}, {}
    for row in rows[:2]:
        for _,_,msg in row["frames"]:
            if msg.startswith(b"\xf0\x41\x34"):
                slot = msg[7]
            elif msg.startswith(b"\xf0\x41\x35"):
                (tones if msg[5]==32 else patches)[slot] = msg[7:-1]
    preset = tones.pop(82)
    def load(level,n,record):
        msg = f.bld(level,n,record)
        return msg[:3]+b"\x02"+msg[4:]
    events = [(i*.2,load(32,n,v)) for i,(n,v) in enumerate(sorted(tones.items()))]
    events += [(1+n*.3,load(48,n,patch(v))) for n,v in sorted(patches.items())]
    events.append((3,b"\xc2\x00"))  # start on A1 as on the rack
    events.extend((t-10,msg) for t,msg,_ in labelled)
    return events,labelled,preset,rows


def application(rev):
    if rev=="r4D":
        data=f.R4D.read_bytes()
        f.require(f.digest(data)==f.R4D_HASH,"wrong r4D")
        rom=f.image(f.parse_update(data))
        f.require(f.crc(rom)==0,"r4D CRC")
        return rom
    return f.load_test_rom("vecoven") if rev=="stock" else f.load_test_rom("echo",rev)


def run(capture,rev,fault=False,reuse=False):
    events,labels,preset,rows=fixture(capture)
    rom=application(rev)
    finish=labels[-1][0]+15
    name=f"route-{capture}-{rev}"+("-dirty" if fault else "")
    log=OUT/(name+".log")
    if not reuse:
        with tempfile.TemporaryDirectory(prefix="mks-route-") as d:
            tmp=Path(d)
            (tmp/"app.bin").write_bytes(rom)
            f.midi_file(tmp/"input.mid",events)
            windows=",".join(f"{t:.6f}:{labels[i+1][0]:.6f}" for i,(t,msg,_) in enumerate(labels) if msg[0]==240)
            env=dict(os.environ,SDL_VIDEODRIVER="dummy",MKS70_FUNCTIONAL_ROM=str(tmp/"app.bin"),
                     MKS70_REPRO_FINISH=str(finish),MKS70_REPRO_EDIT_DISPLAY="2",
                     MKS70_REPRO_SETTINGS=PROFILE_STRING+",7ffd:00",MKS70_PRESET83=preset.hex(),
                     MKS70_REPRO_PATCHED="yes" if rev!="stock" else "no",
                     MKS70_ECHO_AUDIT=str(f.HERE/"echo_audit.lua"),MKS70_AUDIT_END=str(finish),
                     MKS70_GUARD_TRACE="yes" if fault else "no",MKS70_FAULT_GUARD="dirty" if fault else "",
                     MKS70_FAULT_WINDOWS=windows)
            if fault:
                from display_echo import injected_code
                _, symbols = injected_code(scheduler="r6" if rev == "r7" else rev)
                env["MKS70_GUARD_PCS"] = f"dirty:{symbols['enabled']+3:x}"
                env["MKS70_GUARD_END"] = f"{symbols['capture']:x}"
            cmd=[str(LOCAL/"mame-mks70"),"mks70","-bios","v108","-rompath",str(f.HERE),
                 "-noreadconfig","-cfg_directory",str(tmp/"cfg"),"-nvram_directory",str(tmp/"nvram"),
                 "-video","none","-sound","none","-nothrottle","-skip_gameinfo",
                 "-seconds_to_run",str(int(finish+1)),"-autoboot_delay","1",
                 "-autoboot_script",str(f.HERE/"recall_feedback_repro.lua"),"-midiin",str(tmp/"input.mid")]
            with log.open("w") as fp:
                subprocess.run(cmd,cwd=tmp,env=env,stdout=fp,stderr=subprocess.STDOUT,timeout=360,check=True)
    return check(name,log,rev,events,labels,rows,fault)


def check_memory(lines, rev):
    limits = {"stock": 0x165d, "r4D": 0x1620}
    limit = limits.get(rev, 0x162c)
    audit = f.parse(lines, "AUDIT")
    low, = [row for row in audit if row[0] == "low"]
    f.require(int(low[1], 16) >= 0x1700 and low[2:] == ["preset", "295"],
              f"unexpected low water mark or preset copy count {low}")
    rows = f.parse(lines, "TAIL")
    f.require(rows, "missing tail taps")
    for kind, pc, lo, hi, n in rows:
        pc, lo, hi = (int(v, 16) for v in (pc, lo, hi))
        if hi < limit or lo >= 0x165d:
            continue
        startup = kind == "W" and pc == 0xe1f4 and (lo, hi) == (0x1620, 0x1690)
        injected = 0xe340 <= pc < (0xe64f if rev == "r8" else 0xe520) and limit <= lo <= hi < 0x165d
        f.require(startup or injected, f"unexpected tail access {kind} PC {pc:04x} {lo:04x}-{hi:04x}")


def check(name,log,rev,events,labels,rows,fault):
    lines=log.read_text().splitlines()
    f.require(not any("error in" in l.lower() for l in lines) and f.parse(lines,"AUDIT"),str(log))
    configured, = f.parse(lines, "CONFIGURED")
    settings = bytes.fromhex(configured[0])
    f.require(len(HARDWARE_SETTINGS) == 21 and all(
        settings[addr - 0x135a] == value for addr, value in HARDWARE_SETTINGS.values()
    ), "unexpected menu profile")
    check_memory(lines, rev)
    rx=f.parse(lines,"RX")
    f.require(bytes(int(b,16) for t,b in rx)==b"".join(msg for _,msg in events),"RDR")
    i=0
    for t,msg in events:
        f.require(abs(float(rx[i][0])-t-10)<.008,"event timing")
        i+=len(msg)
    wire=[(float(t),int(b,16)) for t,b,err in f.parse(lines,"WIRE") if float(t)>=15.9]
    tx=[(float(t),int(b,16)) for t,b in f.parse(lines,"TX") if float(t)>=15.9]
    f.require(all(e=="0" for t,b,e in f.parse(lines,"WIRE")),"framing")
    f.require(bytes(b for t,b in tx)==bytes(b for t,b in wire),"SCI vs UART")
    raw=f.sysex_frames(wire,priority=rev=="r8")
    routed=f.sysex_frames(external(wire))
    native=[x.data for x in routed if x.data.startswith(f.ROLAND_PREFIX)]
    expected=[m for row in rows for _,_,m in row["frames"] if m.startswith(f.ROLAND_PREFIX)]
    f.require(native==expected and len(native)==54,f"{name} PGR/APR mismatch")
    if rev in ("selector","r5","r6","r7","r8","scan"):
        check_routed(wire,priority=rev=="r8")
    screens={float(t):bytes.fromhex(s) for t,s in f.parse(lines,"TX_SCREEN")}
    displays,diagnostics=f.private_frames(f.sysex_frames(tx,priority=rev=="r8"),rev=="r4D")
    prev=None
    for x in displays:
        snap=f.decode(x.data)
        f.require(snap and snap.channel==3 and snap.characters+bytes(a<<6 for a in snap.attributes)==screens[x.start],"screen")
        f.require(x.data!=prev,"duplicate")
        prev=x.data
    route={t:d for t,b,d in destinations(wire) if b==240}
    counts=Counter(route[x.start] for x in raw if x.data.startswith(f.DISPLAY_PREFIX) and x.data[7]==1)
    expected_routes = {MIDI: 24} if rev in ("selector", "r5", "r6", "r7", "r8", "scan") else {MIDI: 6, 0xf1: 12, 0xf9: 6}
    if fault:
        expected_routes = {MIDI: 6}
    f.require(counts == ({} if rev == "stock" else expected_routes), f"unexpected routes {counts}")
    _, reports = f.private_frames(routed, rev == "r4D")
    f.require(len(reports) == (6 if rev == "r4D" else 0), "unexpected routed report count")
    for i,(t,msg,label) in enumerate(labels):
        end=labels[i+1][0] if i<15 else t+15
        visible=[x.data for x in routed if t<=x.start<end and x.data.startswith(f.DISPLAY_PREFIX) and x.data[7]==1]
        observed=[m for _,_,m in rows[i]["frames"] if m.startswith(f.DISPLAY_PREFIX) and m[7]==1]
        if rev=="stock":
            f.require(not visible and not displays,"stock private frame")
        elif rev in ("selector","r5","r6","r7","r8","scan") and msg[0]==240 and not fault:
            title = {0x1d: b"31 A  TONE NUMBER", 0x26: b"41 B  TONE NUMBER",
                     0x22: b"52 VCF FREQ"}[msg[7]]
            f.require(len(visible) == 2 and title in visible[0][8:40] and
                      visible[1][8:40].startswith(b"I-A2   BACK/FORTH CHASE"), label)
            f.require(f.decode(visible[0]).attributes[2:4] == (1, 1), "edit indicators")
            if msg[7] == 0x22:
                f.require(f.decode(visible[1]).attributes[-3:] == (1, 1, 3), "return indicators")
        else:
            f.require(visible==observed,f"{name} {label}: projected vs capture")
    if fault:
        f.require(any(l.startswith("GUARDTRACE FORCED dirty ") for l in lines) and len(displays)==6,"dirty control")
    elapsed = Counter()
    for row in f.parse(lines, "AUDIT"):
        if row[0] == "cycles":
            elapsed[row[1]] += int(row[2]) * int(row[3])
    print(name,len(rx),"RDR, 54 native exact, SCI displays by selector",
          {hex(k):v for k,v in counts.items()}, "reports",len(diagnostics), "wrapper cycles", dict(elapsed), flush=True)
    return counts


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--capture",choices=CAPTURES,default="r4D")
    parser.add_argument("--versions",nargs="+",choices=("stock","r4","r4D","selector","r5","r6","r7","r8","scan"),default=["stock","r4","r4D","r6"])
    parser.add_argument("--dirty-control",action="store_true")
    parser.add_argument("--reuse",action="store_true")
    args=parser.parse_args()
    verify_modules()
    OUT.mkdir(exist_ok=True)
    cases=[(v,False) for v in args.versions]
    if args.dirty_control: cases.append(("r8" if "r8" in args.versions else "r7" if "r7" in args.versions else "r6",True))
    with ThreadPoolExecutor(max_workers=4) as pool:
        list(pool.map(lambda c:run(args.capture,*c,args.reuse),cases))
