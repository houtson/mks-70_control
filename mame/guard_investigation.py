#!/usr/bin/env python3
"""D-004 isolated replay of native capture; optionally fault only echo guard reads."""
import argparse, json, os, subprocess, tempfile
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
from recall_feedback_repro import PROFILE_STRING
from functional_test import HERE, ROOT, bld, tone_record, patch_record, midi_file, load_test_rom, sysex_frames, require, DISPLAY_PREFIX, ROLAND_PREFIX
from display_echo import digest, image, parse_update, injected_code, DIAG_FIELDS

def fixture(short=False,captured=False):
    log=HERE/'local/native-feedback-20261219-190217-828247.log'
    commands=[]
    for line in log.read_text().splitlines():
        if line.startswith('TX '):
            _,t,label,hexbytes=line.split()
            commands.append((float(t),bytes.fromhex(hexbytes),label))
    require(len(commands)==16,'Expected completed native capture')
    if short: commands=commands[:6]
    base=commands[0][0]
    labelled=[(16+t-base,msg,label) for t,msg,label in commands]
    def ch3(msg):return msg[:3]+b'\x02'+msg[4:]
    events=[(10+.2*i,ch3(bld(0x20,n-1,tone_record(('T%d'%n).encode(),value)))) for i,(n,value) in enumerate([(39,42),(41,65),(49,89),(43,72)])]
    events += [(11,ch3(bld(0x30,0,patch_record(b'REPRO A1',64,42,38)))),(11.3,ch3(bld(0x30,1,patch_record(b'REPRO A2',64,48,40))))]
    if captured:
        from native_feedback import analyse
        rows,_=analyse(log.read_text().splitlines())
        tones={}
        patches={}
        for row in rows[:2]:
            slot=None
            for _,_,frame in row['frames']:
                if frame[:3]==b"\xf0\x41\x34":
                    slot=frame[7]
                elif frame[:3]==b"\xf0\x41\x35":
                    if frame[5]==0x20:
                        tones[slot]=frame[7:-1]
                    elif frame[5]==0x30:
                        patches[slot]=frame[7:-1]
        require(set(tones)=={38,40,48,82} and set(patches)=={0,1},"Unexpected captured data")
        # Tone 83 cannot be populated as a 0..49 internal BLD in this
        # fixture. Remap its captured data to slot 43; A1 identity differs.
        events=[(10+.2*i,ch3(bld(0x20,42 if n==82 else n,payload))) for i,(n,payload) in enumerate(sorted(tones.items()))]
        for i,(n,apr) in enumerate(sorted(patches.items())):
            # Exact patch name, balance and Tone slots; not an exact native BLD
            # reconstruction, since APR expands packed flags.
            record=patch_record(apr[:18],apr[18],42 if apr[29]==82 else apr[29],apr[38])
            events.append((11+.3*i,ch3(bld(0x30,n,record))))
    events.extend((t,msg) for t,msg,_ in labelled)
    return [(t-10,msg) for t,msg in events],labelled,labelled[-1][0]+5.5

def run(case,short,diagnostic=None,captured=False):
    fault=case.removeprefix('diagnostic-') if case not in ('baseline','diagnostic','rx-pending','rx-tail') else ''
    rom=bytes(image(parse_update(diagnostic.read_bytes()))) if diagnostic else load_test_rom('echo',case if case in ('rx-pending','rx-tail') else 'r4')
    events,labelled,finish=fixture(short,captured)
    pcs={}
    guard_end='e3bf'
    if diagnostic:
        _,labels=injected_code(scheduler='rx-quiet',diagnostic=True)
        pcs={field:labels['pass_'+field]-13 for field in ('activity','ab','ac','d5','hold','queue','free')}
        pcs['free']-=3
        pcs['dirty']=labels['enabled']+3
        guard_end=f"{labels['capture']:x}"

    windows=[]
    for i,(t,msg,label) in enumerate(labelled):
        if label.startswith(('Tone','Cutoff')):
            windows.append(f'{t:.6f}:{labelled[i+1][0]:.6f}')
    log=HERE/'local'/f'guard-investigation-{case}{"-short" if short else ""}{"-captured" if captured else ""}.log'
    with tempfile.TemporaryDirectory(prefix='mks-guard-') as d:
        tmp=Path(d);(tmp/'app.bin').write_bytes(rom);midi_file(tmp/'input.mid',events)
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',MKS70_FUNCTIONAL_ROM=str(tmp/'app.bin'),MKS70_REPRO_FINISH=str(finish),MKS70_REPRO_EDIT_DISPLAY='2',MKS70_REPRO_SETTINGS=PROFILE_STRING,MKS70_REPRO_PATCHED='yes',MKS70_GUARD_TRACE='yes' if (not diagnostic or fault) and case not in ('rx-pending','rx-tail') else 'no',MKS70_GUARD_PCS=','.join(f'{k}:{v:x}' for k,v in pcs.items()),MKS70_GUARD_END=guard_end,MKS70_FAULT_GUARD=fault,MKS70_FAULT_WINDOWS=','.join(windows))
        cmd=[str(HERE/'local/mame-mks70'),'mks70','-bios','v108','-rompath',str(HERE),'-noreadconfig','-cfg_directory',str(tmp/'cfg'),'-nvram_directory',str(tmp/'nvram'),'-video','none','-sound','none','-nothrottle','-skip_gameinfo','-seconds_to_run',str(int(finish+1)),'-autoboot_delay','1','-autoboot_script',str(HERE/'recall_feedback_repro.lua'),'-midiin',str(tmp/'input.mid')]
        with log.open('w') as fp: proc=subprocess.run(cmd,cwd=tmp,env=env,stdout=fp,stderr=subprocess.STDOUT,timeout=180)
    lines=log.read_text().splitlines();require(proc.returncode==0 and not any('error in' in l.lower() for l in lines),f'Failed {log}')
    def rows(k): return [l.split()[1:] for l in lines if l.startswith(k+' ')]
    rx=bytes(int(v,16) for t,v in rows('RX'));require(rx==b''.join(m for _,m in events),f'RX mismatch {case}')
    wire=sysex_frames((float(t),int(v,16)) for t,v,e in rows('WIRE'))
    tx=sysex_frames((float(t),int(v,16)) for t,v in rows('TX'))
    require(all(e=='0' for t,v,e in rows('WIRE')),'Framing error')
    def measured(f):return [x.data for x in f if x.start>=15.9]
    require(measured(wire)==measured(tx),'Wire mismatch')
    screen=[(float(t),bytes.fromhex(s)) for t,s in rows('SCREEN')]
    result=[]
    for i,(t,msg,label) in enumerate(labelled):
        end=labelled[i+1][0] if i+1<len(labelled) else finish
        frames=[f.data for f in wire if t<=f.start<end]
        result.append(dict(label=label,echo=sum(f.startswith(DISPLAY_PREFIX) and f[7]==1 for f in frames),native=sum(f.startswith(ROLAND_PREFIX) for f in frames),diagnostic=[f.hex(' ') for f in frames if f.startswith(DISPLAY_PREFIX) and f[7]==2],screens=sum(t<=st<end for st,_ in screen)))
    forced=sum(int(l.split()[-1]) for l in lines if l.startswith('GUARDTRACE FORCED '))
    if fault:
        require(forced>0,f'{case}: fault never exercised')
        require(all(r['echo']==0 and r['screens']>0 for r in result if r['label'].startswith(('Tone','Cutoff'))),f'{case}: symptom not reproduced')
        require(result[-1]['echo']>0,'no recovery on final Patch')
    if diagnostic:
        private=[f for f in measured(wire) if f.startswith(DISPLAY_PREFIX)]
        require([f[7] for f in private]==[1,2]*(len(private)//2),'diagnostic ordering')
        require(all(len(f)==(52 if f[7]==1 else 21) for f in private),'diagnostic frame length')
        if fault in DIAG_FIELDS:
            last=bytes.fromhex(result[-1]['diagnostic'][-1])
            require(last[8+DIAG_FIELDS.index(fault)]==127,f'{case}: diagnostic did not latch fault')
    data=dict(case=case,rx=len(rx),forced=forced,native_sha=digest(b''.join(f for f in measured(wire) if f.startswith(ROLAND_PREFIX))),commands=result)
    log.with_suffix('.json').write_text(json.dumps(data,indent=2)+'\n')
    print(case,'forced',forced,'native',data['native_sha'][:12],[(r['label'],r['echo'],r['native'],r['screens']) for r in result],flush=True)
    return data

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--cases',nargs='+',default=['baseline']);p.add_argument('--short',action='store_true');p.add_argument('--diagnostic',type=Path);p.add_argument('--captured-data',action='store_true');a=p.parse_args()
    with ThreadPoolExecutor(max_workers=3) as pool:
        results=list(pool.map(lambda c:run(c,a.short,a.diagnostic,a.captured_data),a.cases))
