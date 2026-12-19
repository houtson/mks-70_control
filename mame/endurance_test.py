#!/usr/bin/env python3
"""Compare saved echo applications versus stock 3.24 with a repeatable raw-wire MIDI endurance fixture."""
from __future__ import annotations

import argparse
from collections import Counter
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor

from functional_test import (HERE, TONES, PATCHES, bld, ipr, pc, vlq, require,
    load_test_rom, private_frames, R4D, R4D_HASH, digest, image, parse_update, crc, parse, sysex_frames, decode, DISPLAY_PREFIX, ROLAND_PREFIX)


def wire_fixture(seconds, running_flood=False):
    # 10 s cycles, each with four six-note chords under pedal and
    # ongoing clock/active sense. Every cycle ends with transport
    # start/stop/continue, then a quiet recovery interval.
    events = [(0, bld(0x20,0,TONES[0])), (.2,bld(0x20,1,TONES[1])),
              (.4,bld(0x30,0,PATCHES[0])), (.6,bld(0x30,1,PATCHES[1])),
              (1,pc(0))]
    notes, edits, pedal = [], [], []
    for cycle in range(seconds//10):
        t=3+cycle*10
        # Keep the native arpeggiator stopped for ordinary chord tests.
        events.append((t,b"\xfc"))
        for tick in range(450):
            events.append((t+.02+tick/48,b"\xf8"))
        for tick in range(46):
            events.append((t+.05+tick*.2,b"\xfe"))
        events.extend(((t+8.4,b"\xfa"),(t+8.7,b"\xfc"),(t+8.9,b"\xfb"),(t+9.5,b"\xfc")))
        for j in range(4):
            k=cycle*4+j
            start=t+.25+j*2
            chord=[48+(k%4)+i for i in (0,4,7,12,16,19)]
            # MAME's file parser normally expands running status. A
            # length-prefixed realtime event carries the exact following
            # bytes without expansion. F8 and FE deliberately interrupt
            # note number/velocity pairs and the running-status stream.
            on=b"\xf8\x90"+bytes((chord[0],0xfe,100))+b"".join(
                bytes((n,100)) for n in chord[1:])
            off=b"\xf8\x80"+bytes((chord[0],0xf8,0))+b"".join(
                bytes((n,0)) for n in chord[1:])
            events.extend(((start,on),(start+.13,b"\xb0\x40\x7f"),
                           (start+.4,off),(start+.7,b"\xb0\x40\x00"),
                           (start+.8,bytes((0xb0,1,k%128))),
                           (start+.85,bytes((0xe0,0,64+k%16)))))
            notes.extend((0x78ee+n-21,v) for v in (100,128) for n in chord)
            pedal.extend((a,v) for v in (127,0) for a in (0x782e,0x78a4))
            for offset,part,address,value in ((.9,1,0x1305,(k*7+23)%128),
                                              (1.05,2,0x1340,(k*11+45)%128)):
                msg=ipr(0x20,part,0x22,value)
                # Realtime clock/active sense can interrupt a SysEx too.
                msg=msg[:4]+b"\xf8"+msg[4:7]+b"\xfe"+msg[7:]
                events.append((start+offset,msg))
                edits.append((address,value))
        if running_flood:
            # A pending screen edit immediately precedes a saturated
            # running-status stream. Repeated note-on/velocity-zero
            # pairs carry no new channel-status bytes. Clock and active
            # sense remain interleaved. This specifically challenges r4's
            # native activity heuristic, which does not see every byte.
            for part,address,value in ((1,0x1305,99),(2,0x1340,42)):
                events.append((t+7.59,ipr(0x20,part,0x22,value)))
                edits.append((address,value))
            raw=bytearray(b"\xf8\x90")
            for i in range(140):
                n=60+i%4
                raw.extend((n,100,n,0))
                if i%8==0: raw.append(0xf8)
                if i%20==0: raw.append(0xfe)
                notes.extend(((0x78ee+n-21,100),(0x78ee+n-21,128)))
            events.append((t+7.6,bytes(raw)))
        # Explicit final state and a quiet recovery interval across cycles.
    events.sort(key=lambda e:e[0])
    return events,notes,edits,pedal


def exact_wire_file(path,events):
    """MAME-specific SMF fixture: non-meta system events are length-prefixed.
    This is not a portable MIDI file; confirm exact wire bytes at CPU RDR.
    """
    track=bytearray(b"\x00\xff\x51\x03\x0f\x42\x40")
    previous=0
    for when,msg in events:
        tick=round(when*1000)
        track.extend(vlq(tick-previous))
        previous=tick
        if msg[0]>=0xf0:
            track.extend(bytes((msg[0],))+vlq(len(msg)-1)+msg[1:])
        else:
            track.extend(msg)
    track.extend(b"\x00\xff\x2f\x00")
    path.write_bytes(b"MThd"+struct.pack(">IHHH",6,0,1,1000)+b"MTrk"+
                     struct.pack(">I",len(track))+track)


def run(mode, seconds, exe, running_flood=False, revision="r4", logdir=None):
    scheduler=revision if mode=="echo" else "r3"
    if scheduler == "r4D":
        data = R4D.read_bytes()
        require(digest(data) == R4D_HASH, "unexpected r4D package")
        rom = image(parse_update(data))
        require(crc(rom) == 0, "r4D CRC")
        capacity = 323
    else:
        rom=load_test_rom(mode,scheduler)
        capacity=335 if mode=="echo" else 384
    events,notes,edits,pedal=wire_fixture(seconds,running_flood)
    finish=seconds+14
    logdir=logdir or HERE/"local"
    logdir.mkdir(exist_ok=True)
    suffix="-running-flood" if running_flood else ""
    log=logdir/f"endurance-{scheduler if mode=='echo' else mode}-{seconds}s{suffix}.log"
    with tempfile.TemporaryDirectory(prefix="mks70-endurance-") as folder:
        tmp=Path(folder)
        (tmp/"app.bin").write_bytes(rom)
        exact_wire_file(tmp/"input.mid",events)
        env=dict(os.environ,SDL_VIDEODRIVER="dummy",MKS70_FUNCTIONAL_ROM=str(tmp/"app.bin"),
                 MKS70_CAPACITY=str(capacity),MKS70_FINISH=str(finish))
        if scheduler in ("r7","r8") and running_flood:
            from display_echo import note_scan_code
            env.update(MKS70_CLAIM_TRACE="1", MKS70_CLAIM_PC=f"{note_scan_code()[1]['dispatch']-2:x}")
        cmd=[str(exe),"mks70","-bios","v108","-rompath",str(HERE),
             "-noreadconfig","-cfg_directory",str(tmp/"cfg"),
             "-nvram_directory",str(tmp/"nvram"),"-video","none","-sound","none",
             "-nothrottle","-skip_gameinfo","-seconds_to_run",str(finish+1),
             "-autoboot_delay","1","-autoboot_script",str(HERE/"endurance_test.lua"),
             "-midiin",str(tmp/"input.mid")]
        with log.open("w") as fp:
            proc=subprocess.run(cmd,cwd=tmp,env=env,stdout=fp,stderr=subprocess.STDOUT,
                                timeout=max(120,seconds*3))
        received=(tmp/"rx.bin").read_bytes()
    lines=log.read_text().splitlines()
    require(proc.returncode==0 and "CONFIGURED" in lines and
            not any("error in" in l.lower() for l in lines),f"MAME/Lua failed: {log}")
    expected=b"".join(m for _,m in events)
    if received!=expected:
        first=next((i for i,(x,y) in enumerate(zip(received,expected)) if x!=y),
                   min(len(received),len(expected)))
        raise AssertionError(f"{mode}: RDR mismatch at {first}, got {received[first:first+20].hex()}, expected {expected[first:first+20].hex()}, lengths {len(received)}/{len(expected)}")
    print(f"PASS {mode}: {len(received):,} serial bytes identical, including running status and realtime",flush=True)
    gotnotes=[(int(a,16),int(v,16)) for _,a,v in parse(lines,"NOTE")]
    require(gotnotes==notes,f"{mode}: note table mismatch {len(gotnotes)}/{len(notes)}; first mismatch {next(((i,a,b) for i,(a,b) in enumerate(zip(gotnotes,notes)) if a!=b),None)}")
    gotpedal=[(int(a,16),int(v,16)) for _,a,v in parse(lines,"PERF") if int(a,16) in (0x782e,0x78a4)]
    require(gotpedal==pedal,f"{mode}: pedal mismatch {len(gotpedal)}/{len(pedal)}")
    gotedits=[(int(a,16),int(v,16)) for _,a,v in parse(lines,"EDIT")]
    require(gotedits==edits,f"{mode}: IPR mismatch {len(gotedits)}/{len(edits)}")
    expected_perf=[]
    for k in range(seconds//10*4):
        mod=2*((k%128*100)//256)
        expected_perf.extend(((0x781c,mod),(0x7892,mod),(0x783e,64+k%16),(0x78b4,64+k%16)))
    perf=[(int(a,16),int(v,16)) for _,a,v in parse(lines,"PERF")
          if int(a,16) not in (0x782e,0x78a4)]
    require(perf==expected_perf,"modulation or pitch bend mismatch")
    rt=parse(lines,"REALTIME")
    require(len(rt)==1,"missing realtime handler counts")
    start,stop,cont,clock=map(int,rt[0])
    cycles=seconds//10
    require((start,stop,cont)==(cycles,cycles*3,cycles) and clock>=cycles,
            f"incorrect transport processing: {rt}")
    print(f"PASS {mode}: {len(notes)//2:,} note pairs, {len(pedal)//2:,} pedal transitions, "
          f"{len(edits):,} parameter edits and {len(perf)//2:,} modulation/bend messages; "
          f"transport handlers {start}/{stop}/{cont}, {clock:,} clock counter increments",flush=True)
    final=parse(lines,"FINAL")
    require(len(final)==1,"missing final state")
    _,p,t,ta,tb,screen,w,r,free,rmcr,minfree,qerr=final[0]
    require(bytes.fromhex(p)==b"".join(PATCHES) and bytes.fromhex(t)==b"".join(TONES),"saved records changed")
    require((bytes.fromhex(ta)[34],bytes.fromhex(tb)[34])==(edits[-2][1],edits[-1][1]),"incorrect final edits")
    require(w==r and int(free,16)==capacity and int(rmcr,16)==12 and int(qerr)==0,"queue or SCI error")
    require(all(v in (0,128) for v in bytes.fromhex(parse(lines,"FINAL_NOTES")[0][0])),"active note remains in assigner table")
    require(parse(lines,"FINAL_PEDAL")==[["00","00"]],"pedal remains on")
    checkpoints=parse(lines,"CHECKPOINT")
    require(len(checkpoints)==cycles and all(row[1:4]==["0","00","00"] for row in checkpoints),
            "note/pedal recovery checkpoint failed")
    tx=[(float(t),int(v,16)) for t,a,v in parse(lines,"TX")]
    frames=sysex_frames(tx,priority=scheduler=="r8")
    native=[f.data for f in frames if f.data.startswith(ROLAND_PREFIX)]
    display,diag=private_frames(frames, scheduler=="r4D")
    if scheduler in ("selector", "r5", "r6", "r7", "r8", "scan"):
        from module_route import check_routed
        check_routed(tx, priority=scheduler=="r8")
    require(len(frames)==len(native)+len(display)+len(diag),"unexpected SysEx type")
    if mode=="echo":
        obs={float(t):bytes.fromhex(v) for t,v in parse(lines,"TX_SCREEN")}
        previous=None
        for f in display:
            d=decode(f.data)
            require(d and d.characters+bytes(a<<6 for a in d.attributes)==obs[f.start],"display payload mismatch")
            require(f.data!=previous,"duplicate display")
            previous=f.data
        require(display and obs[display[-1].start]==bytes.fromhex(screen),"final display not synchronised")
        for when,_,_,_,snapshot in checkpoints:
            last=next((f for f in reversed(display) if f.end<float(when)),None)
            require(last and obs[last.start]==bytes.fromhex(snapshot),f"screen not synchronised at checkpoint {when}")
    else:
        require(not display,"unexpected private display")
    print(f"PASS {mode}: {len(display):,} display frames; queue drained (min free {minfree}/{capacity}), saved bank and final note/pedal state intact",flush=True)
    # Compare all other transmitted bytes too, retaining realtime bytes
    # even if interleaved with a private frame. No assumptions about the
    # interpretation of native non-SysEx traffic on this incomplete driver.
    return native, rt, without_display(tx,[f for f in frames if f.data.startswith(DISPLAY_PREFIX)],
                                       priority=scheduler=="r8")


def without_display(tx,display,*,priority=False):
    from module_route import separate_priority
    keep = separate_priority(tx)[1] if priority else set()
    result=bytearray()
    j=0
    for when,value in tx:
        while j<len(display) and when>display[j].end:
            j+=1
        if j==len(display) or when<display[j].start or value>=0xf8 or when in keep:
            result.append(value)
    return bytes(result)


def analyse_voice_output(lines, *, priority=False):
    """Decode native board selectors and voice gate commands.

    ROM $d3cd/$d4f7 selects F1/F9 and sends C0+slot (note on) or
    D0+slot (off), followed by note and velocity. $df17 suppresses
    repeated board selectors. This is assigner traffic, not audio.
    Compare per-cycle note semantics independent of slot allocation.
    """
    tx=[(float(t),int(v,16)) for t,a,v in parse(lines,"TX")]
    from module_route import separate_priority
    serial, keep = separate_priority(tx) if priority else (tx, set())
    frames=sysex_frames(serial)
    seq=[]; j=0
    for t,v in tx:
        while j<len(frames) and t>frames[j].end:
            j+=1
        if j==len(frames) or t<frames[j].start or (t in keep and v!=0xf5):
            seq.append((t,v))
    # Remove only the internal F5 immediately preceding a private
    # frame. Keep every native F5, including those before Roland SysEx.
    private_starts={f.start for f in frames if f.data.startswith(DISPLAY_PREFIX)}
    private_selectors={tx[i-1][0] for i,(t,_) in enumerate(tx)
                       if i and t in private_starts and tx[i-1][1]==0xf5}
    seq=[(t,v) for t,v in seq if t not in private_selectors]
    semantic=Counter()
    selectors=Counter()
    active={}
    other=bytearray()
    i=0; board=None; cycle=None
    while i<len(seq):
        t,v=seq[i]
        current=int((t-13)//10)
        if cycle!=current:
            require(not active,"voice gate still active between cycles")
            cycle=current
        if v in (0xf1,0xf9):
            board=v; selectors[v]+=1
        elif (0xc0<=v<=0xc5 or 0xd0<=v<=0xd5) and i+2<len(seq) and seq[i+1][1]<128 and seq[i+2][1]<128:
            note,velocity=seq[i+1][1],seq[i+2][1]
            require(board is not None,"voice gate without board selector")
            key=(board,v&15)
            if v<0xd0:
                active[key]=note
            else:
                require(key not in active or active[key]==note,"voice release pitch mismatch")
                active.pop(key,None)
            semantic[(cycle,board,v&0xf0,note,velocity)]+=1
            i+=3
            continue
        else:
            other.append(v)
        i+=1
    require(not active,"voice gate still active at end")
    return semantic,bytes(other),selectors


def compare_voice_logs(logs, revision="r4"):
    a,b=[analyse_voice_output(p.read_text().splitlines(), priority=i==1 and revision=="r8")
         for i,p in enumerate(logs)]
    for name,result in zip(("vecoven",revision),(a,b)):
        on=sum(n for k,n in result[0].items() if k[2]==0xc0)
        off=sum(n for k,n in result[0].items() if k[2]==0xd0)
        print(f"VOICE {name}: {on:,} starts, {off:,} releases, "
              f"{sum(result[2].values()):,} board selectors; no final/cross-cycle active gate",flush=True)
    require(a[1]==b[1],"other non-SysEx, non-voice, non-selector bytes differ")
    if a[0]!=b[0]:
        print(f"QUALIFIED: voice gate semantics differ: original-only {sum((a[0]-b[0]).values())}, "
              f"{revision}-only {sum((b[0]-a[0]).values())}; "
              "timing-dependent native coalescing; not proof of acoustic equivalence.",flush=True)
        return False
    print("PASS: per-cycle board/pitch/velocity/gate counts and other native commands match; "
          "voice slot/ordering/board-selector bytes may vary.",flush=True)
    return True


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--seconds",type=int,default=60,help="10-second blocks, 1800 = 30 minutes emulated")
    p.add_argument("--mame-bin",type=Path,default=HERE/"local/mame-mks70")
    p.add_argument("--revision", choices=("r4","r4D","selector","r5","r6","r7","r8","scan"), default="r4")
    p.add_argument("--parallel",action="store_true")
    p.add_argument("--log-dir",type=Path,default=HERE/"local")
    p.add_argument("--running-flood",action="store_true",help="add a saturated running-status burst after pending edits")
    a=p.parse_args()
    require(a.seconds>=10 and a.seconds%10==0,"duration must be a positive multiple of 10")
    if a.parallel:
        with ThreadPoolExecutor(max_workers=2) as pool:
            results=list(pool.map(lambda m:run(m,a.seconds,a.mame_bin.resolve(),a.running_flood,a.revision,a.log_dir),("vecoven","echo")))
    else:
        results=[run(m,a.seconds,a.mame_bin.resolve(),a.running_flood,a.revision,a.log_dir) for m in ("vecoven","echo")]
    require(results[0][:2]==results[1][:2],"native SysEx or realtime handling differs")
    print(f"PASS: {len(results[0][0])} native SysEx frames and realtime-handler results identical over {a.seconds}s of mixed MIDI traffic.",flush=True)
    print(f"Native SCI byte-for-byte match: {results[0][2]==results[1][2]} "
          f"({len(results[0][2]):,}/{len(results[1][2]):,} bytes)",flush=True)
    suffix="-running-flood" if a.running_flood else ""
    logs=[a.log_dir/f"endurance-{name}-{a.seconds}s{suffix}.log" for name in ("vecoven",a.revision)]
    return 0 if compare_voice_logs(logs,a.revision) else 2

if __name__=="__main__":
    raise SystemExit(main())
