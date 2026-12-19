#!/usr/bin/env python3
"""Replay the real channel-3 recall and cutoff commands in isolated MAME.
Uses synthetic data at the hardware's Tone/Patch slots, not user's synth memory.
No hardware I/O, firmware write or production ROM modification.
"""
from __future__ import annotations
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from functional_test import (HERE, ROOT, bld, tone_record, patch_record, midi_file,
                             load_test_rom, sysex_frames, require, DISPLAY_PREFIX, ROLAND_PREFIX)
from display_echo import digest

RECALL_ID='f9a65f33-8034-4f75-babc-00fedb4f342c'
CUTOFF_ID='6c07b96f-0eb4-409d-9d78-f5c6196885ef'
# Menu numbers and native RAM addresses confirmed by the actual MAME panel
# menu formatter's LDAA 0,X at PC $BEC2, not inferred from the JX-10 manual.
HARDWARE_SETTINGS={
    11:(0x135a,2),12:(0x135b,3),13:(0x135c,3),14:(0x1373,3),15:(0x1374,3),
    16:(0x1371,3),17:(0x1375,3),18:(0x1365,0),21:(0x135d,2),22:(0x135e,1),
    23:(0x135f,1),24:(0x1360,1),25:(0x1367,3),31:(0x1361,2),32:(0x1362,1),
    33:(0x1363,1),34:(0x1364,1),35:(0x136c,3),41:(0x1372,0),42:(0x136f,2),43:(0x1376,0),
}
PROFILE_STRING=','.join(f'{a:04x}:{v:02x}' for a,v in HARDWARE_SETTINGS.values())


def verify_hardware_settings(exe, revision="r4"):
    captures=[json.loads(line) for line in (ROOT/'docs/display-captures.jsonl').read_text().splitlines()]
    wanted={}
    for obs in captures:
        for frame in obs['frames']:
            t=frame.get('text','')
            if len(t)==32 and t.startswith('I-A1 ') and t[5:7].isdigit() and int(t[5:7]) in HARDWARE_SETTINGS and '2026-12-19T18:41'<=obs['savedAt']<'2026-12-19T18:45':
                wanted[int(t[5:7])]=t
    require(set(wanted)==set(HARDWARE_SETTINGS),'Hardware menu capture incomplete')
    rom=load_test_rom('echo',revision)
    log=HERE/'local'/(f"midi-settings-{revision}.log" if revision in ("r7","r8") else "midi-settings-match.log")
    with tempfile.TemporaryDirectory(prefix='mks-settings-') as d:
        tmp=Path(d);(tmp/'app.bin').write_bytes(rom)
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',MKS70_FUNCTIONAL_ROM=str(tmp/'app.bin'),MKS70_REPRO_SETTINGS=PROFILE_STRING)
        cmd=[str(exe),'mks70','-bios','v108','-rompath',str(HERE),'-noreadconfig','-cfg_directory',str(tmp/'cfg'),'-nvram_directory',str(tmp/'nvram'),'-video','none','-sound','none','-nothrottle','-skip_gameinfo','-seconds_to_run','15','-autoboot_delay','1','-autoboot_script',str(HERE/'midi_settings_verify.lua')]
        with log.open('w') as f: proc=subprocess.run(cmd,cwd=tmp,env=env,stdout=f,stderr=subprocess.STDOUT,timeout=60)
    require(proc.returncode==0,f'Settings verification failed: {log}')
    got={}
    for line in log.read_text().splitlines():
        if not line.startswith('MENU '): continue
        addresses,screen,_=line.split('|');n=int(screen[5:7]);addr=int(addresses.split()[1],16)
        require(addr==HARDWARE_SETTINGS[n][0],f'Address mismatch {n}');got[n]=screen
    require(wanted==got,f'Hardware settings differ: {[(n,wanted[n],got.get(n)) for n in wanted if wanted[n]!=got.get(n)]}')
    print(f'PASS: {len(got)}/21 exact hardware MIDI menu screen and native RAM-address matches',flush=True)



def fixture():
    # Reconstruct the saved transmitted bytes and their measured inter-command spacing.
    runs = {r['id']:r for r in map(json.loads,(ROOT/'docs/display-feedback-tests.jsonl').read_text().splitlines())}
    recall, cutoff = runs[RECALL_ID], runs[CUTOFF_ID]
    # We do not have the hardware's bank contents. Use valid synthetic internal
    # tones 39, 41, 49 and patches A1/A2; reproduce A2's actual tone slot numbers.
    def ch3(msg): return msg[:3]+b'\x02'+msg[4:]
    events = [(10+.2*i,ch3(bld(0x20,n-1,tone_record(name,value)))) for i,(n,name,value) in enumerate([(39,b'T39',42),(41,b'T41',65),(49,b'T49',89)])]
    events += [(10.7,ch3(bld(0x30,0,patch_record(b'REPRO A1',64,38,40)))),(10.9,ch3(bld(0x30,1,patch_record(b'REPRO A2',64,48,40))))]
    labelled=[]
    for stage in recall['stages']:
        for kind,edit in [('prime',stage['prime'])]+[('measured',e) for e in stage['edits']]:
            labelled.append((16+edit['t']/1000,bytes.fromhex(edit['hex']),stage['name']+' '+kind))
    end_recall=labelled[-1][0]+3.0
    labelled.append((end_recall,b'\xc2\x01','Cutoff preflight Patch recall'))
    base=end_recall+2.5
    for kind,edit in [('prime',cutoff['prime'])]+[('measured',e) for stage in cutoff['stages'] for e in stage['edits']]:
        labelled.append((base+edit['t']/1000,bytes.fromhex(edit['hex']),'Cutoff '+kind))
    # A final positive control shows whether queued changes recover on a PC.
    labelled.append((labelled[-1][0]+3.0,b'\xc2\x00','Final Patch recall'))
    events.extend((t,msg) for t,msg,_ in labelled)
    # MAME's MIDI image device starts playback at emulated t=10 s.
    # Keep labels in emulated time; encode the corresponding file-relative time.
    return [(t-10,msg) for t,msg in events],labelled,labelled[-1][0]+3


def glyph(v): return str(v) if v<10 else chr(v) if 32<=v<127 else '·'
def text(b): return ''.join(map(glyph,b))

def run(mode, edit_display, exe, events, labelled, finish, reuse=False, ipr_mode=3, gu_mode=0, hardware=False):
    rom=load_test_rom('vecoven' if mode=='stock' else 'echo', 'r3' if mode=='stock' else mode)
    log=HERE/'local'/f'recall-feedback-{mode}-display{edit_display}{"-ipr1" if ipr_mode==1 else ""}{"-gu"+str(gu_mode) if gu_mode else ""}{"-hardware" if hardware else ""}.log'
    if not reuse:
        with tempfile.TemporaryDirectory(prefix='mks-recall-') as d:
            tmp=Path(d);(tmp/'app.bin').write_bytes(rom);midi_file(tmp/'input.mid',events)
            env=dict(os.environ,SDL_VIDEODRIVER='dummy',MKS70_FUNCTIONAL_ROM=str(tmp/'app.bin'),MKS70_REPRO_FINISH=str(finish),MKS70_REPRO_EDIT_DISPLAY=str(edit_display),MKS70_REPRO_IPR_MODE=str(ipr_mode),MKS70_REPRO_GU280=str(gu_mode),MKS70_REPRO_SETTINGS=PROFILE_STRING if hardware else "",MKS70_REPRO_PATCHED='no' if mode=='stock' else 'yes')
            cmd=[str(exe),'mks70','-bios','v108','-rompath',str(HERE),'-noreadconfig','-cfg_directory',str(tmp/'cfg'),'-nvram_directory',str(tmp/'nvram'),'-video','none','-sound','none','-nothrottle','-skip_gameinfo','-seconds_to_run',str(int(finish+1)),'-autoboot_delay','1','-autoboot_script',str(HERE/'recall_feedback_repro.lua'),'-midiin',str(tmp/'input.mid')]
            with log.open('w') as fp:
                proc=subprocess.run(cmd,cwd=tmp,env=env,stdout=fp,stderr=subprocess.STDOUT,timeout=150)
        require(proc.returncode==0,f"MAME failure: {log}")
    lines=log.read_text().splitlines();require(any(l.startswith("CONFIGURED") for l in lines) and not any("error in" in l.lower() for l in lines),f"MAME/Lua failed: {log}")
    def rows(k):return [l.split()[1:] for l in lines if l.startswith(k+' ')]
    rx_rows=rows('RX');rx=bytes(int(v,16) for t,v in rx_rows);require(rx==b''.join(m for _,m in events),f'RX mismatch {len(rx)} expected {sum(len(m) for _,m in events)}: {log}')
    offset=0
    for when,msg in events:
        require(abs(float(rx_rows[offset][0])-(when+10))<.008,f'Unexpected MIDI playback offset: {log}')
        offset+=len(msg)
    require(all(err=='0' for t,v,err in rows('WIRE')),f'Framing error: {log}')
    tx=sysex_frames((float(t),int(v,16)) for t,v in rows('TX'));wire=sysex_frames((float(t),int(v,16)) for t,v,err in rows('WIRE'));require([f.data for f in tx if f.start>=15.9]==[f.data for f in wire if f.start>=15.9],f'TDR and wire differ in measured phase: {log}')
    screen=[(float(t),bytes.fromhex(s)) for t,s in rows('SCREEN')]
    states=[(float(r[0]),r[1:]) for r in rows('STATE')]
    commands=[]
    for i,(t,msg,label) in enumerate(labelled):
        end=labelled[i+1][0] if i+1<len(labelled) else finish
        frames=[f for f in wire if t<=f.start<end];screens=[(st,b) for st,b in screen if t<=st<end]
        display=[f for f in frames if f.data.startswith(DISPLAY_PREFIX)];native=[f for f in frames if f.data.startswith(ROLAND_PREFIX)]
        last=next((r for st,r in reversed(states) if t<=st<end),None)
        commands.append(dict(label=label,time=round(t,3),tx=msg.hex(' '),native=len(native),display=len(display),screens=[(round(st-t,3),text(b[:32]),b[32:].hex()) for st,b in screens],display_text=[(round(f.end-t,3),text(f.data[8:40])) for f in display],settled=last))
    result=dict(mode=mode,edit_display=edit_display,ipr_mode=ipr_mode,gu_mode=gu_mode,hardware_settings=hardware,rom_sha=digest(rom),rx=len(rx),tx_frames=sum(f.start>=15.9 for f in wire),native_sha=digest(b''.join(f.data for f in wire if f.start>=15.9 and f.data.startswith(ROLAND_PREFIX))),state_fields=['screen','9d','ab','ac','d5','135c','write_ptr','read_ptr','free','dirty','hold','valid','cutoff_a','cutoff_b'],log=str(log.relative_to(ROOT)),commands=commands)
    target=log.with_suffix('.json');target.write_text(json.dumps(result,indent=2)+'\n')
    print(f'{mode} display={edit_display}: {len(rx)} RX bytes exact, {sum(f.start>=15.9 for f in wire)} measured wire SysEx frames, {target.name}',flush=True)
    for c in commands:
        print(f"  {c['label']:<30} {c['tx']:<29} screen={len(c['screens'])} echo={c['display']} native={c['native']} settled={c['settled'][1:12] if c['settled'] else None}",flush=True)
    return result


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--modes',nargs='+',choices=['stock','r3','r4','r6','r7','r8','rx-pending','rx-tail'],default=['stock','r3','r4']);p.add_argument('--edit-display',type=int,default=2,choices=range(8));p.add_argument('--exe',type=Path,default=HERE/'local/mame-mks70');p.add_argument('--ipr-mode',type=int,choices=[1,3],default=3,help='Native IPR setting: receive only (1) or both (3)');p.add_argument('--gu280',type=int,choices=range(5),default=0,help='Emulator-only synthetic enhanced-display setting and mode cookie');p.add_argument('--hardware-settings',action='store_true',help='Use all 21 captured physical MIDI menu settings; validate via native menu first');p.add_argument('--reuse-logs',action='store_true',help='Analyse existing traces without rerunning MAME');args=p.parse_args()
    if args.hardware_settings:
        require(args.edit_display==2 and args.ipr_mode==3 and args.gu280==0,"Hardware profile incompatible with override")
        verify_hardware_settings(args.exe.resolve(), "r8" if "r8" in args.modes else "r7" if "r7" in args.modes else "r4")
    events,labelled,finish=fixture()
    with ThreadPoolExecutor(max_workers=min(3,len(args.modes))) as pool:
        futures=[pool.submit(run,m,args.edit_display,args.exe.resolve(),events,labelled,finish,args.reuse_logs,args.ipr_mode,args.gu280,args.hardware_settings) for m in args.modes]
        results=[f.result() for f in futures]
    if set(args.modes)=={"stock","r3","r4"} and args.edit_display==2 and args.ipr_mode==3 and args.gu280==0:
        require(len({r["native_sha"] for r in results})==1,"Native SysEx differs across ROMs")
        print("PASS: measured native SysEx payloads byte-identical across stock, r3 and r4")

if __name__=='__main__':main()
