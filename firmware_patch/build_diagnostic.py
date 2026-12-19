#!/usr/bin/env python3
"""Separate r4D investigation application. Never overwrites production images."""
import argparse
from pathlib import Path
from display_echo import *
from display_echo import DIAG_FIELDS
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--output',type=Path,required=True)
    a=p.parse_args()
    require(a.output.name.endswith('_DIAGNOSTIC_UNVALIDATED.syx'),'Explicit diagnostic filename required')
    update,original=load_sources()
    reference,_,_=patched_image(original,scheduler='rx-quiet')
    require(digest(reference)=='3147c9794a75c9f922b53074402a869ba6532606e2b1bc7589de8c2cd3039235','r4 regression')
    rom,labels,changes=patched_image(original,scheduler='rx-quiet',diagnostic=True)
    package=repackage(update,original,rom)
    require(crc(rom)==0,'CRC')
    with a.output.open('xb') as f:f.write(package)
    print('DIAGNOSTIC ONLY',a.output,'package',digest(package),'ROM',digest(rom),'CRC',crc(rom))
    print('fields',DIAG_FIELDS,'labels', {k:hex(v) for k,v in labels.items()})
if __name__=='__main__':main()
