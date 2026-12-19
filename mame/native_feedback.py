#!/usr/bin/env python3
"""Native CoreMIDI physical rack test, run in ordinary macOS Terminal.
Raw unfiltered packet log is the authoritative capture. Analysis is offline."""
import argparse
from collections import Counter
from datetime import datetime
from pathlib import Path
from hashlib import sha256
import sys
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent

sys.path.insert(0, str(HERE.parent / "firmware_patch"))
from monitor_display import decode

def analyse(lines):
    """Reassemble SysEx across packet boundaries; retain truncated/aborted frames.
    Realtime bytes may occur inside SysEx; they remain in the source packet log."""
    reports = []
    fragments = []
    current = None
    active = None
    started = None
    for line in lines:
        fields = line.split()
        if not fields:
            continue
        if fields[0] == 'TX':
            current = {'label': fields[2], 'tx': bytes.fromhex(fields[3]), 'time': float(fields[1]), 'packets': 0,
                       'frames': [], 'realtime': 0}
            reports.append(current)
        elif fields[0] == 'RX':
            time = float(fields[1])
            packet = bytes.fromhex(fields[4]) if len(fields) > 4 else b''
            if len(packet) != int(fields[3]):
                raise ValueError('Raw packet length mismatch')
            if current:
                current['packets'] += 1
            for b in packet:
                if b >= 0xf8:
                    if current: current['realtime'] += 1
                    continue
                if active is not None and 0x80 <= b <= 0xf6:
                    fragments.append((started, bytes(active), 'interrupted'))
                    active = None
                if b == 0xf0:
                    active = bytearray([b])
                    started = (time, current)
                elif active is not None:
                    active.append(b)
                    if b == 0xf7:
                        if started[1]:
                            started[1]['frames'].append((started[0], time, bytes(active)))
                        active = None
    if active is not None:
        fragments.append((started, bytes(active), 'unfinished'))
    return reports, fragments

def summary(lines):
    reports, fragments = analyse(lines)
    output = ['Command                  RX packets  PGR  APR  Display  Diag  Other  RT']
    fields = ('mark','capture','dedup','activity','ab','ac','d5','hold','queue','free','sendoff','tick')
    counts = Counter()
    for row in reports:
        frames = [f[2] for f in row['frames']]
        displays = sum(f.startswith(b'\xf0\x7dMKS\x01') and len(f)==52 and f[7]==1 for f in frames)
        diagnostics = sum(f.startswith(b'\xf0\x7dMKS\x01') and len(f)==21 and f[7]==2 for f in frames)
        private = sum(f.startswith(b'\xf0\x7d') for f in frames)
        pgr = sum(f.startswith(b'\xf0\x41\x34') for f in frames)
        apr = sum(f.startswith(b'\xf0\x41\x35') for f in frames)
        output.append(f"{row['label']:24} {row['packets']:10} {pgr:4} {apr:4} {displays:8} {diagnostics:5} {len(frames)-displays-diagnostics-pgr-apr:6} {row['realtime']:3}")
        counts['private'] += private
        counts['displays'] += displays
        counts['diagnostics'] += diagnostics
        for start, end, f in row['frames']:
            if f.startswith(b'\xf0\x7d'):
                output.append(f"  private {len(f)} bytes, start +{(start-row['time'])*1000:.1f} ms: {f.hex(' ')}")
                if len(f)==21 and f[:6]==b'\xf0\x7dMKS\x01' and f[7]==2:
                    output.append("  diagnostic: " + " ".join(f"{k}={v}{'+' if v==127 else ''}" for k,v in zip(fields,f[8:-1])))
    for (time, row), f, reason in fragments:
        output.append(f"PARTIAL {reason} at {time:.6f}s ({row['label'] if row else 'preflight'}): {f.hex(' ')}")
    output.append(f"Total private complete messages: {counts['private']} ({counts['displays']} display, {counts['diagnostics']} diagnostic); interrupted/unfinished SysEx: {len(fragments)}")
    output.append("Run status: " + ("COMPLETE" if "COMPLETE" in lines else "INCOMPLETE"))
    return '\n'.join(output)

def r8_checks(lines, priority):
    """Score the saved-bank bench fixture. Times are host observations only."""
    rows, fragments = analyse(lines)
    problems = []
    result = []
    if fragments or "COMPLETE" not in lines:
        problems.append("partial SysEx or incomplete run")
    if any(line.startswith(("ERROR", "STOP")) for line in lines):
        problems.append("capture reported an error")
    raw = b''.join(bytes.fromhex(line.split()[4]) for line in lines
                   if line.startswith("RX ") and len(line.split()) > 4)
    payload = b''.join(frame for row in rows for _, _, frame in row['frames'])
    if bytes(b for b in raw if b < 0xf8) != payload or any(b in raw for b in (0xf9, 0xfd)):
        problems.append("unexpected bytes outside messages, preflight traffic or selector")
    reference = HERE/'local/native-feedback-20261219-195409-859622.log'
    if not reference.exists() or sha256(reference.read_bytes()).hexdigest() != (
            'a2adf52f6ff29834f2e3916cca50a0eee08e4cce743d680cbd8340ee8e19c657'):
        return 'REVIEW — missing or changed r4D reference log', False
    baseline, _ = analyse(reference.read_text().splitlines())
    expected = {r['label']: r for r in baseline}
    trials = 'Control80 Control96 Start80 Release96 Chord80 Paced96 Recall80'.split()
    labels = ['Prime_A1', 'Warmup68', *trials, 'Final_A1'] if priority else list(expected)
    if [r['label'] for r in rows] != labels:
        problems.append("incorrect command sequence")
    edges = [(float(t), label, bytes.fromhex(data)) for _, t, label, data in
             (line.split() for line in lines if line.startswith("EDGE "))]
    if priority:
        keys = [60, 64, 67, 72]
        actions = [("On", bytes([0x92, k, 64])) for k in keys]
        releases = [("Off", bytes([0x82, k, 0])) for k in keys]
        pair = [actions[0], releases[0]]
        if [(lab, data) for _, lab, data in edges] != (
                pair*2 + actions + releases + pair*9 + [('Takeover_A2', b'\xc2\x01')]):
            problems.append("unexpected sent notes, releases or takeover")
    elif edges:
        problems.append("unexpected outgoing note test")

    def native(row):
        return [b for _, _, b in row['frames'] if b.startswith(b'\xf0\x41')]

    count = matches = overlaps = 0
    controls = {}
    previous = None
    for row in rows:
        name = row['label']
        ref = {'Final_A1': 'Prime_A1', 'Recall80': 'Patch_A2_1'}.get(name, name)
        goal = native(expected[ref]) if ref in expected else []
        if not priority and ref in expected and row['tx'] != expected[ref]['tx']:
            problems.append(name + " outgoing command differs from r4D")
        actual = native(row)
        if goal != actual:
            problems.append(name + " native response differs from r4D")
        else:
            matches += len(goal)
        displays = []
        for start, end, frame in row['frames']:
            if frame.startswith(b'\xf0\x41'):
                continue
            snap = decode(frame)
            if not snap or snap.channel != 3:
                problems.append(name + " invalid or unexpected message")
                continue
            if previous == frame:
                problems.append(name + " consecutive duplicate")
            previous = frame
            displays.append((start, end, frame))
            text = ''.join(str(b) if b < 10 else c for b, c in zip(snap.characters, snap.text))
            result.append(f"{name:18} {1000*(end-start):6.1f} ms  |{text}|  " +
                          ''.join(map(str, snap.attributes)))
        if name == 'Prime_A1':
            if len(displays)>1:
                problems.append("extra prime display")
            continue
        count += len(displays)
        patch = name.startswith(('Patch_', 'Final_'))
        if len(displays) != (1 if patch else 2):
            problems.append(name + " check screen and return count against VFD")
            continue
        start, end, frame = displays[0]
        if patch:
            patch_ref = expected['Patch_A2_1' if 'A2' in name else 'Patch_A1_1']
            if frame not in [m for _, _, m in patch_ref['frames']]:
                problems.append(name + " unexpected Patch screen")
            continue
        screen = b'I-A1   ELECTRIC PIANO' if priority and name!='Recall80' else b'I-A2   BACK/FORTH CHASE'
        if not displays[-1][2][8:40].startswith(screen):
            problems.append(name + " unexpected return screen")
        if name.startswith('Tone_'):
            title, digits = ((b'31 A  TONE NUMBER', b'\x04\x01') if name.startswith('Tone_A')
                             else (b'41 B  TONE NUMBER', b'\x04\x09'))
            if title not in frame[8:40] or frame[38:40] != digits:
                problems.append(name + " unexpected Tone selection")
        elif name.startswith('Cutoff_'):
            digits = {13:b'\x01\x00',16:b'\x01\x02',19:b'\x01\x04'}
            if len(row['tx']) != 10 or b'52 VCF FREQ' not in frame[8:40] or frame[38:40]!=digits.get(row['tx'][8]):
                problems.append(name + " unexpected cutoff")
        elif name == 'Warmup68':
            if frame[24:35]!=b'52 VCF FREQ' or frame[38:40]!=bytes([5,3]):
                problems.append(name + " unexpected cutoff")
        elif name in trials:
            value = name[-2:]
            if frame[24:35]!=b'52 VCF FREQ' or frame[38:40] != {'80':b'\x06\x02','96':b'\x07\x04'}[value]:
                problems.append(name + " unexpected cutoff")
            if name.startswith('Control'):
                controls[value] = frame
                continue
            if frame != controls.get(value):
                problems.append(name + " snapshot differs from quiet control")
            edge = 'Off' if name=='Release96' else 'On'
            if any(start < t < end and lab == edge for t, lab, _ in edges):
                overlaps += 1
            else:
                problems.append(name + " no host edge inside captured frame")
            if name=='Recall80' and (row['frames'][0][2]!=frame or
                                     any(t < end for t, _, b in row['frames'] if b.startswith(b'\xf0\x41'))):
                problems.append("native reply before display completion")
    result.append(f"Matched native messages {matches}/{18 if priority else 54}. "
                  f"Displays excluding prime {count}/{17 if priority else 24}.")
    if priority:
        result.append(f"Host edge inside received screen {overlaps}/5. Verify sound and releases separately.")
    result.extend("REVIEW — " + issue for issue in problems)
    if not problems:
        result.append("CAPTURE CHECKS PASSED — compare the VFD and audio separately.")
    return '\n'.join(result), not problems


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--analyse', type=Path, help='Analyse an existing raw log without MIDI access')
    parser.add_argument('--input', default='UM-ONE')
    parser.add_argument('--output', default='UM-ONE')
    mode=parser.add_mutually_exclusive_group()
    mode.add_argument('--r8', action='store_true', help='Score the original recall sequence against r4D and r8 expectations')
    mode.add_argument('--priority', action='store_true', help='Play short notes triggered by incoming display headers')
    args=parser.parse_args()
    def report_for(lines):
        report=summary(lines)
        if args.r8 or args.priority:
            checks, ok=r8_checks(lines,args.priority)
            return report+'\n'+checks, 0 if ok else 2
        return report, 0
    if args.analyse:
        report, rc=report_for(args.analyse.read_text().splitlines())
        print(report)
        return rc
    with tempfile.TemporaryDirectory(prefix='mks70-native-') as d:
        exe=Path(d)/'capture'
        subprocess.run(['/usr/bin/clang','-std=c11','-Wall','-Wextra','-Wno-deprecated-declarations',
                        str(HERE/'native_feedback.c'),'-framework','CoreMIDI','-framework','CoreFoundation','-o',str(exe)],check=True)
        if subprocess.run([str(exe),'--list']).returncode:
            print('Could not access CoreMIDI. No MIDI sent. Run in normal macOS Terminal.')
            return 2
        print(f'\nInput {args.input}, output {args.output}, channel 3.')
        if args.priority:
            print('Only after a clean r8 recall test. Low volume, sustain and arp off.\n'
                  'A1 cutoff edits, single notes, chord, eight repeats and a brief note before A2.\n'
                  'Ctrl-C to stop. Check every release. Channels A and B must both be 3.')
        else:
            print('A1/A2 and Tones 41/49, three rounds, 5 seconds between commands.')
        print('Temporary edits only; final recall A1. No write/store or flash.\n'
              'Close or leave idle other MIDI senders. Ensure EDIT DISPLAY=SYSEX.\n'
              'Any unsaved edits to the current patch will be lost on recall.')
        token='NOTES' if args.priority else 'RUN'
        if input(f'Type {token} to proceed: ').strip() != token:
            print('Cancelled. No MIDI sent.'); return 1
        folder=HERE/'local'; folder.mkdir(exist_ok=True)
        prefix='native-priority' if args.priority else 'native-feedback'
        path=folder/f"{prefix}-{datetime.now().strftime('%Y%m%d-%H%M%S-%f')}.log"
        with path.open('x') as log:
            cmd=[str(exe),args.input,args.output]
            if args.priority:
                cmd.append('--priority')
            proc=subprocess.Popen(cmd,stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT,text=True,bufsize=1)
            try:
                for line in proc.stdout:
                    log.write(line); log.flush()
                    if not line.startswith('RX '): print(line,end='',flush=True)
                rc=proc.wait()
            except KeyboardInterrupt:
                proc.terminate()
                for line in proc.stdout:
                    log.write(line)
                proc.wait()
                print('Stopped. Check releases and recall A1 manually.')
                rc=130
        report, check_rc=report_for(path.read_text().splitlines())
        path.with_suffix('.summary.txt').write_text(report+'\n')
        print(report);print(f'\nRaw capture: {path}\nSummary: {path.with_suffix(".summary.txt")}')
        return rc or check_rc

if __name__=='__main__':
    raise SystemExit(main())
