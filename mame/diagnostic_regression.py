#!/usr/bin/env python3
"""Check explicitly experimental r4D with existing functional and bank fixtures."""
from pathlib import Path
import argparse
import functional_test as f
import stress_test as s
from display_echo import crc,image,parse_update,digest
from concurrent.futures import ThreadPoolExecutor

def run(kind,path):
    exe=f.HERE/'local/mame-mks70'
    if kind=='functional':
        events=f.fixture()
        original=f.check('vecoven', (f.HERE/'local/functional-vecoven-last.log').read_text().splitlines(),events)
        lines=f.run(exe,'echo',events,f.HERE/'local',diagnostic=path)
        got=f.check('echo',lines,events,diagnostic=True)
        f.require(got==original,'native functional output differs')
        print('PASS diagnostic functional: native output matches original')
    else:
        events=s.fixture()
        original=s.check('vecoven',(f.HERE/'local/stress-vecoven-last.log').read_text().splitlines(),events)
        lines=s.run(exe,'echo',events,diagnostic=path)
        got=s.check('echo',lines,events,diagnostic=True)
        f.require(got['native']==original['native'],'native stress output differs')
        print('PASS diagnostic stress: native output matches original; full rate applied',got['full'])
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('image',type=Path);p.add_argument('--kind',choices=['functional','stress','both'],default='both');a=p.parse_args()
    rom=image(parse_update(a.image.read_bytes()))
    f.require(crc(rom)==0,'CRC')
    print('Diagnostic ROM',digest(rom),flush=True)
    with ThreadPoolExecutor(max_workers=2) as pool:
        list(pool.map(lambda k:run(k,a.image),['functional','stress'] if a.kind=='both' else [a.kind]))
