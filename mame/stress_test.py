#!/usr/bin/env python3
"""Full-bank round trip and full-rate MIDI tests (isolated local MAME)."""
from __future__ import annotations
import argparse
from collections import Counter
from pathlib import Path
import os
import statistics
import subprocess
import tempfile

from functional_test import (HERE, APPLICATION, APP_HASH, EXPERIMENT, R3_HASH,
                             crc, digest, image, parse_update, require,
                             midi_file, tone_record, patch_record, bld, ipr, pc,
                             sysex_frames, parse, decode, DISPLAY_PREFIX, ROLAND_PREFIX,
                             load_test_rom, SCHEDULERS, private_frames)

GROUPS = 160
DUMP_GROUPS = 80
PACED_GROUPS = 40
BANK_TONES = tuple(tone_record(f"TONE {chr(65+i//26)}{chr(65+i%26)}".encode(), (3*i+19)%128)
                   for i in range(50))
BANK_PATCHES = tuple(patch_record(f"PATCH {chr(65+i//26)}{chr(65+i%26)}".encode(),
                                 (5*i+23)%128, i%50, (i+1)%50)
                     for i in range(64))
BANK_FRAMES = tuple(bld(0x30,i,p) for i,p in enumerate(BANK_PATCHES)) + tuple(
                    bld(0x20,i,t) for i,t in enumerate(BANK_TONES))
BANK_BYTES = b"".join(BANK_FRAMES)


def mixed_group(i):
    note=60+i%4
    return (bytes((0x90,note,100)), ipr(0x20,1,0x22,(17+i)%128),
            bytes((0xb0,1,i%128)), ipr(0x20,2,0x22,(111-i)%128),
            bytes((0xe0,0,64+i%16)), bytes((0x80,note,0)))


def fixture(*, full_rate_offset=0.0):
    # All events at a common timestamp are serialised by MAME's real MIDI
    # input UART: 31.25 kbit/s, 8N1. Total fixture is far below its input ring.
    events=[(0,m) for m in BANK_FRAMES]
    events += [(5,pc(0)), (5.75,bytes((0x90,72,100)))]
    events += [(6+full_rate_offset,m) for i in range(GROUPS) for m in mixed_group(i)]
    events += [(7.85,bytes((0x80,72,0))), (8,ipr(0x20,1,0x22,66)),
               (8.1,ipr(0x20,2,0x22,44))]
    # Start after the UI has confirmed the dump, while the bulk send
    # loop is active. No saved-memory writes occur during this burst.
    events += [(14,m) for i in range(DUMP_GROUPS) for m in mixed_group(i)]
    events += [(18.2,pc(63))]
    # Rapid program changes put substantial APR pressure on the output
    # ring. A final widely spaced recall provides an unambiguous result.
    events += [(19+i*.050,pc(i%64)) for i in range(40)]
    events += [(23,pc(63)), (23.3,ipr(0x20,1,0x22,77)),
               (23.4,ipr(0x20,2,0x22,38))]
    # Follow the full-rate/recall tests with a 64%-occupancy sweep.
    # Each group occupies 10.24 ms of serial time, repeated every 16 ms.
    events += [(24+i*.016,m) for i in range(PACED_GROUPS) for m in mixed_group(i)]
    events += [(25,ipr(0x20,1,0x22,77)),(25.1,ipr(0x20,2,0x22,38))]
    return events


def run(exe, mode, events, *, scheduler="r3", log_suffix="", diagnostic=None, logdir=None, audit=False, phase_only=False, priority_trace=False):
    rom=image(parse_update(diagnostic.read_bytes())) if diagnostic else load_test_rom(mode,scheduler)
    with tempfile.TemporaryDirectory(prefix="mks70-stress-") as directory:
        tmp=Path(directory)
        (tmp/"app.bin").write_bytes(rom)
        midi_file(tmp/"input.mid",events)
        env=dict(os.environ,SDL_VIDEODRIVER="dummy",MKS70_FUNCTIONAL_ROM=str(tmp/"app.bin"))
        env["MKS70_PHASE_ONLY"]="1" if phase_only else "0"
        if priority_trace:
            env["MKS70_PRIORITY_TRACE"]="1"
        if audit:
            env.update(MKS70_ECHO_AUDIT=str(HERE/"echo_audit.lua"), MKS70_AUDIT_END="37")
        cmd=[str(exe),"mks70","-bios","v108","-rompath",str(HERE),
             "-noreadconfig","-cfg_directory",str(tmp/"cfg"),
             "-nvram_directory",str(tmp/"nvram"),"-video","none","-sound","none",
             "-nothrottle","-skip_gameinfo","-seconds_to_run","19" if phase_only else "37",
             "-autoboot_delay","1","-autoboot_script",str(HERE/"stress_test.lua"),
             "-midiin",str(tmp/"input.mid")]
        proc=subprocess.run(cmd,cwd=tmp,env=env,capture_output=True,text=True,timeout=120)
    log=(logdir or HERE/"local")/f"stress-{'diagnostic' if diagnostic else mode if scheduler == 'r3' else scheduler}{log_suffix}-last.log"
    log.parent.mkdir(exist_ok=True)
    log.write_text(proc.stdout+"\n--- STDERR ---\n"+proc.stderr)
    require(proc.returncode==0 and "CONFIGURED" in proc.stdout and
            (phase_only or "DUMP_REQUEST" in proc.stdout) and "error in" not in proc.stderr.lower(),
            f"MAME/Lua failed ({proc.returncode}): {log}")
    lines = proc.stdout.splitlines()
    if scheduler in ("selector", "r5", "r6", "r7", "r8", "scan"):
        from module_route import check_routed
        check_routed([(float(t),int(v,16)) for t,_,v in parse(lines,"TX")], priority=scheduler=="r8")
    return lines


def window(rows, start, end):
    return [r for r in rows if start <= float(r[0]) < end]


def apply_counts(lines, start, end, n):
    edits=window(parse(lines,"EDIT"),start,end)
    counts=[]
    for address, want in ((0x1305,[(17+i)%128 for i in range(n)]),
                          (0x1340,[(111-i)%128 for i in range(n)])):
        got=[int(v,16) for _,a,v in edits if int(a,16)==address]
        # Earlier values can be overwritten in Vecoven's pending IPR
        # staging area. Require a subsequence, including the final value.
        remaining=iter(want)
        require(bool(got) and got[-1]==want[-1] and all(
                any(x==value for x in remaining) for value in got),
                f"out-of-order or incorrect final edit at {address:04x}")
        counts.append(len(got))
    return tuple(counts)


def performance_check(lines, start, end, n):
    notes=window(parse(lines,"NOTE"),start,end)
    expected_notes=[(0x7915+i%4,v) for i in range(n) for v in (100,128)]
    require([(int(a,16),int(v,16)) for _,a,v in notes]==expected_notes,
            f"note table mismatch during {start:g}s burst")
    perf=window(parse(lines,"PERF"),start,end)
    expected=[]
    for i in range(n):
        mod=2*((i%128*100)//256)
        expected.extend(((0x781c,mod),(0x7892,mod),
                         (0x783e,64+i%16),(0x78b4,64+i%16)))
    require([(int(a,16),int(v,16)) for _,a,v in perf]==expected,
            f"modulation/pitch bend mismatch during {start:g}s burst")


def wire_rate(rx,start,end,length):
    stamps=[t for t,v in rx if start<=t<end]
    require(len(stamps)==length, f"unexpected byte count in {start:g}s burst")
    median=statistics.median((b-a)*1e6 for a,b in zip(stamps,stamps[1:]))
    require(abs(median-320)<2 and abs((stamps[-1]-stamps[0])-(length-1)*.00032)<.001,
            f"not a continuous 31.25 kbit/s wire burst at {start:g}s")
    return median


def check(mode,lines,events,*,diagnostic=False,priority=False):
    rx=[(float(t),int(v,16)) for t,a,v in parse(lines,"RX")]
    want=b"".join(m for _,m in events)
    require(bytes(v for _,v in rx)==want, f"{mode}: MIDI RDR mismatch")
    rates=[wire_rate(rx,10,13.4,len(BANK_BYTES)),
           wire_rate(rx,16,17.7,GROUPS*32),
           wire_rate(rx,24,25,DUMP_GROUPS*32)]
    print(f"PASS {mode}: {len(want):,} incoming bytes exact; three full-rate bursts, "
          f"median {min(rates):.1f}–{max(rates):.1f} us/byte")

    banks=parse(lines,"BANK")
    require(len(banks)==4,"missing bank snapshots")
    for t,p,a in banks:
        require(bytes.fromhex(p)==b"".join(BANK_PATCHES) and
                bytes.fromhex(a)==b"".join(BANK_TONES),
                f"{mode}: saved bank changed at {t}")
    print(f"PASS {mode}: all 64 patches and 50 tones loaded and retained exactly")

    tx=[(float(t),int(v,16)) for t,a,v in parse(lines,"TX")]
    wire=[(float(t),int(v,16),int(e)) for t,v,e in parse(lines,"WIRE") if float(t)>=9.9]
    require(all(e==0 for _,_,e in wire),"MIDI Out UART framing error")
    require(bytes(v for _,v in tx)==bytes(v for _,v,_ in wire),
            f"{mode}: entire serial output differs from SCI TDR")
    frames=sysex_frames(tx,priority=priority)
    native=[f for f in frames if f.data.startswith(ROLAND_PREFIX)]
    bulk=[f for f in native if f.data[2]==0x37]
    # Vecoven's BLD tone sender uses the first 11 bytes as name data;
    # internal numeric glyph values 0..9 are converted to ASCII.
    # Our synthetic records have a zero at offset 10 (other name bytes
    # are printable). Specify the exact canonical wire transformation.
    canonical_tones=tuple(t[:10]+b"0"+t[11:] for t in BANK_TONES)
    expected_dump=tuple(bld(0x30,i,p) for i,p in enumerate(BANK_PATCHES))+tuple(
                        bld(0x20,i,t) for i,t in enumerate(canonical_tones))
    require(tuple(f.data for f in bulk)==expected_dump,f"{mode}: bank dump not exact canonical data")
    dump_time=bulk[-1].end-bulk[0].start
    require(dump_time<5 and bulk[0].start<24<24.82<bulk[-1].end,
            f"{mode}: incomplete dump or no concurrent input")
    print(f"PASS {mode}: panel-initiated bank dump, {len(bulk)} frames / "
          f"{sum(len(f.data) for f in bulk):,} bytes in {dump_time:.3f} s; "
          f"all records exact after native name-glyph conversion")
    print(f"PASS {mode}: every one of {len(tx):,} output bytes decoded identically; no framing errors")

    # All note on/off transitions and performance registers must be
    # correct even when the edit staging area coalesces intermediate IPRs.
    for start,end,n in ((16,17.75,GROUPS),(24,25,DUMP_GROUPS),(34,34.9,PACED_GROUPS)):
        performance_check(lines,start,end,n)
    held= [(int(a,16),int(v,16)) for t,a,v in parse(lines,"NOTE")
           if 15.5<=float(t)<18 and int(a,16)==0x7921]
    require(held==[(0x7921,100),(0x7921,128)],"held note on/off transition mismatch")
    print(f"PASS {mode}: 280 note-on/off pairs, one held note, 280 modulation and "
          "280 pitch-bend messages; expected performance registers updated")

    full=apply_counts(lines,16,17.75,GROUPS)
    paced=apply_counts(lines,34,34.9,PACED_GROUPS)
    require(paced==(PACED_GROUPS,PACED_GROUPS),f"{mode}: paced IPR loss: {paced}")
    during_dump=window(parse(lines,"EDIT"),24,25)
    after_dump=window(parse(lines,"EDIT"),bulk[-1].end,28)
    require(not during_dump and [(int(a,16),int(v,16)) for _,a,v in after_dump]==[
            (0x1305,(17+DUMP_GROUPS-1)%128),(0x1340,(111-DUMP_GROUPS+1)%128)],
            f"{mode}: bulk-time edit behaviour changed")
    print(f"LIMITATION {mode}: full-rate applied {sum(full)}/{GROUPS*2} IPRs "
          f"(A/B {full[0]}/{full[1]}), final values correct; during the dump "
          f"only final 2/{DUMP_GROUPS*2} IPRs applied")
    print(f"PASS {mode}: paced 2,000 bytes/s (64% line rate), {sum(paced)}/{PACED_GROUPS*2} IPRs applied")

    states={round(float(t),2):(bytes.fromhex(p),bytes.fromhex(a),bytes.fromhex(b),
            bytes.fromhex(s),*[int(v,16) for v in q])
            for t,p,a,b,s,*q in parse(lines,"STATE")}
    for t,n,a,b in ((15.5,0,19,22),(17.75,0,48,80),(18.5,0,66,44),
                    (27.5,0,96,32),(28.5,63,58,61),(33.75,63,77,38),
                    (34.75,63,56,72),(36.5,63,77,38)):
        patch,ta,tb,*_=states[t]
        require(patch[:18]==BANK_PATCHES[n][:18] and (ta[34],tb[34])==(a,b),
                f"{mode}: unexpected working state at {t}s")

    # Every recall group contains 3 complete PGR/APR pairs. Compare
    # patch identity and each tone's independent fixture data.
    recall=[f for f in native if f.data[2]!=0x37]
    require(len(recall)%6==0,"incomplete recall")
    ids=[]
    for i in range(0,len(recall),6):
        group=[f.data for f in recall[i:i+6]]
        require([f[2] for f in group]==[0x34,0x35]*3,"unexpected recall message sequence")
        n=group[0][7]
        ids.append(n)
        patch=BANK_PATCHES[n]
        require(group[1][7:25]==patch[:18] and group[1][25]==patch[18],
                "patch APR differs from bank")
        for j,tid in enumerate((n%50,(n+1)%50)):
            pgr,apr=group[2+j*2:4+j*2]
            require(pgr[6]==apr[6]==j+1 and pgr[7]==tid and
                    apr[7:17]==BANK_TONES[tid][:10] and apr[41]==BANK_TONES[tid][34],
                    "tone APR differs from bank")
    flood=[f.data[7] for f in recall if f.data[:7]==bytes.fromhex("f0413400243001")
           and 29<=f.start<32]
    require(flood[-1]==39 and len(flood)<=40,"rapid recall did not converge")
    print(f"PASS {mode}: {len(ids)} recalled patches, {len(recall)} PGR/APR frames; "
          f"flood coalesced {len(flood)}/40 recall requests and reached the final one")

    capacity=(323 if diagnostic else 335) if mode=="echo" else 384
    limit=(0x1620 if diagnostic else 0x162c) if mode=="echo" else 0x165d
    q=parse(lines,"QWRITE")
    free=[int(v,16) for t,a,v in q if int(a,16)==0x94]
    for t,a,v in q:
        a,v=int(a,16),int(v,16)
        require((0<=v<=capacity) if a==0x94 else (0x14dd<=v<limit),
                f"{mode}: queue count/pointer outside ring at {t}")
    last=states[36.5]
    require(last[4]==last[5] and last[6:]==(capacity,0x0c),"queue did not drain")
    require(all(value[-1]==0x0c for value in states.values()),"native SCI clock changed")
    writes=[int(v,16) for _,a,v in q if int(a,16)==0x90]
    wraps=sum(b<a for a,b in zip(writes,writes[1:]))
    require(wraps>30,"insufficient queue wrap stress")
    print(f"PASS {mode}: queue min free {min(free)}/{capacity} (every count write), "
          f"{wraps} write-pointer wraps, drained")

    display,diag=private_frames(frames,diagnostic)
    require(len(native)+len(display)+len(diag)==len(frames),"unexpected SysEx family")
    if mode=="echo":
        obs={float(t):bytes.fromhex(v) for t,v in parse(lines,"TX_SCREEN")}
        previous=None
        for f in display:
            d=decode(f.data)
            require(d is not None and d.channel==1,"invalid remote display frame")
            require(d.characters+bytes(a<<6 for a in d.attributes)==obs[f.start],
                    "display snapshot differed from actual display")
            require(f.data!=previous,"consecutive duplicate display")
            previous=f.data
        for start,end,t in ((17.6,17.85,17.75),(26.9,27.5,27.5),
                            (34.65,34.9,34.75),(35.8,36.5,36.5)):
            require(any(obs[f.start]==states[t][3] for f in display if start<=f.start<end),
                    f"remote display failed to converge at {t}")
        require(not any(bulk[0].start<=f.start<=bulk[-1].end for f in display),
                "unexpected private display traffic inside native bulk dump")
        print(f"PASS {mode}: {len(display)} real display frames exact, no duplicates; "
              "latest screen recovered after dump and bursts")
    else:
        require(not display,"original unexpectedly emitted display messages")

    return {"native":[f.data for f in native], "full":full, "paced":paced,
            "flood":flood,"ids":ids,"bulk_time":dump_time}


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mame-bin",type=Path,default=HERE/"local/mame-mks70")
    parser.add_argument("--scheduler", choices=SCHEDULERS, default="r3")
    parser.add_argument("--audit", action="store_true", help="record stack, tail RAM and execution taps")
    parser.add_argument("--full-rate-offset-ms", type=float, default=0,
                        help="delay the full-rate burst by 0–20 ms to vary scheduler phase")
    args=parser.parse_args()
    if not 0 <= args.full_rate_offset_ms <= 20:
        parser.error("offset must be 0–20 ms")
    events=fixture(full_rate_offset=args.full_rate_offset_ms/1000)
    suffix=f"-offset-{args.full_rate_offset_ms:g}ms" if args.full_rate_offset_ms else ""
    results={}
    for mode in ("vecoven","echo"):
        print(f"Running {mode} full-bank and full-rate stress fixture...",flush=True)
        lines=run(args.mame_bin.resolve(),mode,events,scheduler=args.scheduler if mode=="echo" else "r3",log_suffix=suffix,audit=args.audit)
        results[mode]=check(mode,lines,events,priority=mode=="echo" and args.scheduler=="r8")
        if args.scheduler in ("r7", "r8"):
            from voice_phase import gates
            tx = [(float(t), int(b, 16)) for t, _, b in parse(lines, "TX")]
            for start, end in ((16, 18.95), (24, 28.1), (34, 36.9)):
                counts, active = gates(tx, start, end)
                on, off = (sum(n for k, n in counts.items() if k[1] == op) for op in (0xc0, 0xd0))
                print(f"VOICE {mode} at {end}s: {on} starts, {off} releases, {len(active)} active")
                if mode == "echo":
                    require(not active, f"{args.scheduler} gate left open at {end}s")
                    if start == 34:
                        require(on == off == 2 * PACED_GROUPS, "missing paced board commands")
    original,modified=results["vecoven"],results["echo"]
    require(original["native"]==modified["native"],
            "native Roland output differs from original 3.24")
    print(f"PASS: all {len(original['native'])} native SysEx frames byte-identical to original.")
    delta=sum(modified["full"])-sum(original["full"])
    if delta<0:
        print(f"QUALIFIED RESULT: {args.scheduler} coalesced {-delta} more intermediate IPRs at full line rate. "
              "All transport, bank, final state and paced edit checks passed; do not treat as flash clearance.")
        return 2
    print("QUALIFIED RESULT: full-rate and bulk-time IPR coalescing remain baseline limitations.")
    return 0


if __name__=="__main__":
    raise SystemExit(main())
