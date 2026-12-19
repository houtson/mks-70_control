#!/usr/bin/env python3
"""Functional MIDI regression against original Vecoven 3.24 and display echo experiments."""
from __future__ import annotations
import argparse
from pathlib import Path
import os
import struct
import subprocess
import tempfile
from dataclasses import dataclass

from smoke_test import (HERE, ROOT, APPLICATION, APP_HASH, crc, digest, image,
                        parse_update, decode)

EXPERIMENT = ROOT / "firmware_patch/mks70_324_display_echo_r3_EXPERIMENTAL.syx"
R3_HASH = "c15f95cf4a0aed50247660ff7a47741a98c2838479f3d06bcbc2daf0fe30f051"
R4_EXPERIMENT = ROOT / "firmware_patch/mks70_324_display_echo_r4_EXPERIMENTAL.syx"
R4_HASH = "46c89533ee200d30efef65bd1fccf6da038008c17d9d55be31f1e758f65581f8"
R4_ROM_HASH = "3147c9794a75c9f922b53074402a869ba6532606e2b1bc7589de8c2cd3039235"
R5_EXPERIMENT = HERE / "local/audit/mks70_324_display_echo_r5_EXPERIMENTAL_UNVALIDATED.syx"
R5_HASH = "ff0a98682d500afeceadc8e9ba6bd21bbeac2fb9d0f6d3275fb954cbc2a0f25b"
R5_ROM_HASH = "5b1231a313936f71fd9331655cd4a0774d94f9427f53d61138e69da01fe18306"
R6_EXPERIMENT = ROOT / "firmware_patch/mks70_324_display_echo_r6_EXPERIMENTAL_UNVALIDATED.syx"
R6_HASH = "6a04e3ff9170bc3e011e95f62e7964bb8a063e8ff5473cc1735fdf811f44a7cb"
R6_ROM_HASH = "0f031f19a212fec57c7f21b7b19af13c1b7408970dc5074722c4ac7e987241b0"
R7_EXPERIMENT = ROOT / "firmware_patch/mks70_324_display_echo_r7_EXPERIMENTAL_UNVALIDATED.syx"
R7_HASH = "721e716366cb2c92f3bd86d31b7b2397366686c0bf9924374a4dd6153fae0cad"
R7_ROM_HASH = "6973b1c1fae9d846ee17afdf705950e1357897fb546a541cb95d447b9b33d57f"
R8_EXPERIMENT = ROOT / "firmware_patch/mks70_324_display_echo_r8_EXPERIMENTAL_UNVALIDATED.syx"
R8_HASH = "d90e372c9637c7db76c5edc3ec7ed2272d8ca1708f1e9f8766947f1b708fd925"
R8_ROM_HASH = "18d835d66099c8b72cd1cdf1b43e6cb68813750582b569934760a988e3720bcb"
R4D = ROOT / "firmware_patch/mks70_324_display_echo_r4D_DIAGNOSTIC_UNVALIDATED.syx"
R4D_HASH = "d0ab3753826ebc002b826cf0d9b2ff73709ac1ea77b876397db2c072da7a000d"
SCHEDULERS = ("r3", "r4", "r5", "r6", "r7", "r8", "scan", "selector", "rx-quiet", "rx-pending", "rx-tail")
DISPLAY_PREFIX = bytes.fromhex("f0 7d 4d 4b 53")
ROLAND_PREFIX = bytes.fromhex("f0 41")
STRESS_GROUPS = 40


def require(condition, text):
    if not condition:
        raise AssertionError(text)


def vlq(value):
    parts = [value & 127]
    value >>= 7
    while value:
        parts.append(128 | (value & 127))
        value >>= 7
    return bytes(reversed(parts))


def midi_file(path, events):
    # Explicit tempo 1 second/quarter + 1000 ticks/quarter = 1 ms/tick.
    track = bytearray(b"\x00\xff\x51\x03\x0f\x42\x40")
    previous = 0
    for when, msg in events:
        tick = round(when * 1000)
        require(tick >= previous, "out-of-order fixture")
        track.extend(vlq(tick - previous))
        previous = tick
        if msg[0] == 0xf0:
            track.extend(b"\xf0" + vlq(len(msg) - 1) + msg[1:])
        else:
            track.extend(msg)
    track.extend(b"\x00\xff\x2f\x00")
    path.write_bytes(b"MThd" + struct.pack(">IHHH", 6, 0, 1, 1000) +
                     b"MTrk" + struct.pack(">I", len(track)) + track)


def tone_record(name, cutoff):
    data = bytearray(59)
    data[:10] = name.ljust(10, b" ")
    data[0x0b] = 32
    data[0x0c] = 96
    data[0x1c] = 90
    data[0x22] = cutoff
    data[0x29] = 100
    return bytes(data)


def patch_record(name, balance, a, b):
    # Native 48-byte BLD record, not the expanded 53-byte APR.
    # The firmware's unpacker at 0xab5e extracts the low seven bits
    # and packed flags from these fields.
    data = bytearray(48)
    data[:18] = name.ljust(18, b" ")
    data[0x12] = balance
    data[0x14] = 0  # lower limit of upper keyboard zone
    data[0x15] = 127
    data[0x1a] = 100  # total volume
    data[0x1b] = a
    data[0x1e] = 100  # upper modulation depth
    data[0x1f] = 1    # upper bender enable
    data[0x20] = b
    data[0x23] = 100  # lower modulation depth
    data[0x24] = 1    # lower bender enable
    return bytes(data)


TONES = (tone_record(b"ALPHA", 24), tone_record(b"BETA", 88))
PATCHES = (patch_record(b"ALPHA PRESET", 28, 0, 1),
           patch_record(b"BETA PRESET", 92, 1, 0))


def bld(level, number, record):
    payload = (bytes(v for byte in record for v in (byte >> 4, byte & 15))
               if level == 0x30 else record)
    return bytes((0xf0, 0x41, 0x37, 0, 0x24, level, 1, 0, number)) + payload + b"\xf7"


def ipr(level, group, address, value, channel=0):
    return bytes((0xf0, 0x41, 0x36, channel, 0x24, level, group, address, value, 0xf7))


def pc(n):
    return bytes((0xc0, n))


def fixture():
    events = [(0, bld(0x20, 0, TONES[0])), (.2, bld(0x20, 1, TONES[1])),
              (.4, bld(0x30, 0, PATCHES[0])), (.6, bld(0x30, 1, PATCHES[1])),
              (2, pc(1)), (3, pc(0)),
              (4, ipr(0x20, 1, 0x22, 64)),
              (5, ipr(0x20, 2, 0x22, 37)),
              (6, ipr(0x30, 1, 0x12, 83)),
              (7, ipr(0x20, 1, 0x22, 11, channel=1)),  # wrong control channel
              (8, pc(1)), (9, pc(0)), (10, pc(1))]
    # Start while the recall's PGR/APR output is active.  Each group is
    # 32 bytes (about 10.24 ms of DIN wire time), spaced 25 ms apart.
    for start, abase, bbase in ((10.010, 40, 90), (11.150, 10, 110)):
        for i in range(STRESS_GROUPS):
            t = start + i * .025
            note = 60 + i % 4
            events.extend([(t, bytes((0x90, note, 100))),
                           (t, ipr(0x20, 1, 0x22, abase + i)),
                           (t, bytes((0xb0, 1, i))),
                           (t, ipr(0x20, 2, 0x22, bbase - i)),
                           (t, bytes((0xe0, 0, 64 + i % 16))),
                           (t, bytes((0x80, note, 0)))])
    events.extend([(13, pc(0)), (14, pc(1)),
                   (14.200, ipr(0x20, 1, 0x22, 66)),
                   (14.210, ipr(0x20, 2, 0x22, 44))])
    return events


@dataclass(frozen=True)
class Frame:
    start: float
    end: float
    data: bytes


def sysex_frames(stream, *, priority=False):
    """Extract complete frames with timing; allow MIDI real-time interleave."""
    if priority:
        from module_route import separate_priority
        stream, _ = separate_priority(stream)
    output = []
    pending = None
    for when, byte in stream:
        if byte >= 0xf8:
            continue
        if byte == 0xf0:
            require(pending is None, "nested/unterminated SysEx")
            pending = bytearray((byte,))
            start = when
        elif pending is not None:
            pending.append(byte)
            if byte == 0xf7:
                output.append(Frame(start, when, bytes(pending)))
                pending = None
            else:
                require(byte < 0x80, f"non-realtime status {byte:02x} inside SysEx")
    require(pending is None, "unfinished SysEx")
    return output


def private_frames(frames, diagnostic=False):
    private=[f for f in frames if f.data.startswith(DISPLAY_PREFIX)]
    display=[f for f in private if len(f.data)>7 and f.data[7]==1]
    diag=[f for f in private if len(f.data)>7 and f.data[7]==2]
    require(len(private)==len(display)+len(diag),"unknown private command")
    if diagnostic:
        require(len(diag)==len(display) and all(len(f.data)==21 and f.data[5]==1 for f in diag),
                "diagnostic frame shape/count mismatch")
        require([f.data[7] for f in private]==[1,2]*len(display),"diagnostic ordering mismatch")
    else:
        require(not diag,"unexpected diagnostic frame")
    return display,diag

def load_test_rom(mode, scheduler="r3"):
    """Load a pinned saved application, or regenerate an emulator-only candidate."""
    require(mode in ("vecoven", "echo"), "unknown mode")
    require(scheduler in SCHEDULERS, "unknown scheduler")
    require(mode == "echo" or scheduler == "r3", "candidate requires echo mode")
    if mode == "vecoven" or scheduler in ("selector", "r7", "r8"):
        path, expected = APPLICATION, APP_HASH
    elif scheduler in ("r6", "scan"):
        path, expected = R6_EXPERIMENT, R6_HASH
    elif scheduler == "r5":
        path, expected = R5_EXPERIMENT, R5_HASH
    elif scheduler == "r4":
        path, expected = R4_EXPERIMENT, R4_HASH
    else:
        path, expected = EXPERIMENT, R3_HASH
    syx = path.read_bytes()
    require(digest(syx) == expected, "unexpected image hash")
    rom = image(parse_update(syx))
    if scheduler in ("r6", "scan"):
        require(digest(rom) == R6_ROM_HASH, "unexpected r6 ROM")
        if scheduler == "scan":
            from note_scan_control import scan_control
            rom = scan_control(rom)
    elif scheduler == "r5":
        require(digest(rom) == R5_ROM_HASH, "unexpected r5 ROM")
    elif scheduler == "r4":
        require(digest(rom) == R4_ROM_HASH, "r4 differs from validated quiet-input ROM")
        print(f"Testing saved r4 SysEx SHA256 {digest(syx)}", flush=True)
    elif scheduler != "r3":
        from display_echo import patched_image
        original = APPLICATION.read_bytes()
        require(digest(original) == APP_HASH, "unexpected original image")
        rom, _, _ = patched_image(bytes(image(parse_update(original))), scheduler=scheduler)
        if scheduler in ("r7", "r8"):
            path, package_hash, rom_hash = ((R7_EXPERIMENT, R7_HASH, R7_ROM_HASH) if scheduler == "r7"
                                            else (R8_EXPERIMENT, R8_HASH, R8_ROM_HASH))
            require(digest(rom) == rom_hash, f"unexpected {scheduler} ROM")
            if path.exists():
                saved = path.read_bytes()
                require(digest(saved) == package_hash and image(parse_update(saved)) == rom,
                        f"saved {scheduler} differs from the tested ROM")
                print(f"Verified saved {scheduler} SysEx SHA256 {package_hash}", flush=True)
        print(f"Testing {scheduler} raw ROM SHA256 {digest(rom)}", flush=True)
    require(crc(rom) == 0, "invalid application CRC")
    return rom


def run(exe, mode, events, logdir, *, scheduler="r3", diagnostic=None):
    rom = image(parse_update(diagnostic.read_bytes())) if diagnostic else load_test_rom(mode, scheduler)
    with tempfile.TemporaryDirectory(prefix="mks70-functional-") as directory:
        tmp = Path(directory)
        (tmp / "app.bin").write_bytes(rom)
        midi_file(tmp / "input.mid", events)
        env = dict(os.environ, SDL_VIDEODRIVER="dummy", MKS70_FUNCTIONAL_ROM=str(tmp / "app.bin"))
        cmd = [str(exe), "mks70", "-bios", "v108", "-rompath", str(HERE),
               "-noreadconfig", "-cfg_directory", str(tmp / "cfg"),
               "-nvram_directory", str(tmp / "nvram"), "-video", "none", "-sound", "none",
               "-nothrottle", "-skip_gameinfo", "-seconds_to_run", "26",
               "-autoboot_delay", "1", "-autoboot_script", str(HERE / "functional_test.lua"),
               "-midiin", str(tmp / "input.mid")]
        proc = subprocess.run(cmd, cwd=tmp, env=env, capture_output=True, text=True, timeout=90)
    log = logdir / f"functional-{'diagnostic' if diagnostic else mode if scheduler == 'r3' else scheduler}-last.log"
    log.write_text(proc.stdout + "\n--- STDERR ---\n" + proc.stderr)
    require(proc.returncode == 0 and "CONFIGURED" in proc.stdout and
            "error in" not in proc.stderr.lower(), f"MAME/Lua failed: {log}")
    lines = proc.stdout.splitlines()
    if scheduler in ("selector", "r5", "r6", "r7", "r8", "scan"):
        from module_route import check_routed
        check_routed([(float(t),int(v,16)) for t,_,v in parse(lines,"TX") if float(t)>=9.9], priority=scheduler=="r8")
    return lines


def parse(lines, kind):
    return [line.split()[1:] for line in lines if line.startswith(kind + " ")]


def check(mode, lines, events, *, diagnostic=False, priority=False):
    rx = [(float(t), int(v, 16)) for t, a, v in parse(lines, "RX")]
    want = b"".join(m for _, m in events)
    require(bytes(v for _, v in rx) == want, f"{mode}: RDR mismatch")
    print(f"PASS {mode}: {len(want)} MIDI input bytes reached SCI RDR exactly")
    tx = [(float(t), int(v, 16)) for t, a, v in parse(lines, "TX")]
    wire = [(float(t), int(v, 16)) for t, v, err in parse(lines, "WIRE")]
    require(all(err == "0" for _, _, err in parse(lines, "WIRE")), f"{mode}: UART framing error")
    tx_frames = sysex_frames(((t,v) for t,v in tx if t>=9.9), priority=priority)
    frames = sysex_frames(((t,v) for t,v in wire if t>=9.9), priority=priority)
    require([f.data for f in tx_frames] == [f.data for f in frames], f"{mode}: emulated serial decoder differs from TDR")

    states = {round(float(t), 2): tuple(bytes.fromhex(x) for x in rest)
              for t,*rest in parse(lines, "STATE")}
    # All four BLD messages must populate the intended saved memory,
    # and editing/recall must never change those records.
    for t in (11.5, 13.5, 16.5, 19.5, 21.5, 24.5):
        require(states[t][4:] == (b"".join(PATCHES), b"".join(TONES)),
                f"{mode}: stored records differ at {t}")
    print(f"PASS {mode}: 2 distinct patches and 2 tones stored via BLD; saved records unchanged after edits")

    # Check actual live edit buffers and the firmware-generated display.
    expected = [
        (12.5, b"I-A2 BETA PRESET", 88,24,92),
        (13.5, b"I-A1 ALPHA PRESET", 24,88,28),
        (14.5, b"I-A1 TONE-A", 64,88,28),
        (15.5, b"I-A1 TONE-B", 64,37,28),
        (16.5, b"I-A1 11 A / B  BALANCE", 64,37,83),
        (17.5, b"I-A1 ALPHA PRESET", 64,37,83),
        (18.5, b"I-A2 BETA PRESET", 88,24,92),
        (19.5, b"I-A1 ALPHA PRESET", 24,88,28),
        (21.0, None, 79,51,92),
        (22.5, None, 49,71,92),
        (23.5, b"I-A1 ALPHA PRESET", 24,88,28),
        (24.5, b"I-A2 TONE-B", 66,44,92),
        (25.5, b"I-A2 BETA PRESET", 66,44,92),
    ]
    for t, screen, a,b,p in expected:
        patch, tone_a,tone_b,disp,*_ = states[t]
        values=(tone_a[34],tone_b[34],patch[18])
        require(values == (a,b,p), f"{mode}: {t}s edit buffers {values} != {(a,b,p)}")
        if screen:
            require(disp.startswith(screen), f"{mode}: {t}s display {disp[:32]!r} expected {screen!r}")
    print(f"PASS {mode}: independent Tone A/B cutoff, Patch balance, wrong-channel rejection and recall restoration")
    print(f"PASS {mode}: both edits accepted 200/210 ms after final recall")

    # APR on each recall is checked against independent fixture values.
    native = [f for f in frames if f.data.startswith(ROLAND_PREFIX)]
    aprs = [f for f in native if f.data[2] == 0x35]
    pgrs = [f for f in native if f.data[2] == 0x34]
    recalls = [(12,1),(13,0),(18,1),(19,0),(20,1),(23,0),(24,1)]
    for t,n in recalls:
        group = [f.data for f in native if t <= f.start < t+.9]
        wantp = PATCHES[n]
        require(len(group)==6 and [m[2] for m in group]==[0x34,0x35]*3,
                f"{mode}: {t}s: expected 3 PGR/APR pairs, got {len(group)}")
        require(group[0][7]==n and group[1][7:25]==wantp[:18] and
                group[1][7+18]==wantp[18], f"{mode}: patch PGR/APR mismatch at {t}")
        for j,tone in enumerate((n,1-n)):
            pgr,apr=group[2+j*2:4+j*2]
            require(pgr[6]==apr[6]==j+1 and pgr[7]==tone and
                    apr[7:17]==TONES[tone][:10] and
                    apr[7+34]==TONES[tone][34], f"{mode}: tone APR mismatch at {t}")
    require(len(pgrs)==len(aprs)==3*len(recalls), f"{mode}: unsolicited or missing native recall frames")
    print(f"PASS {mode}: {len(pgrs)} PGR and {len(aprs)} APR frames; all seven recalls return correct patch/Tone data")

    # Capture whether actual firmware stores every requested edit under
    # concurrent traffic, rather than merely receiving the bytes.
    edits = [(float(t),int(a,16),int(v,16)) for t,a,v in parse(lines,"EDIT")]
    for begin,end,abase,bbase,skip in ((20.01,21.1,40,90,1),(21.15,22.3,10,110,0)):
        for address, values in ((0x1305,list(range(abase,abase+STRESS_GROUPS))),
                                (0x1340,list(range(bbase,bbase-STRESS_GROUPS,-1)))):
            got=[v for t,a,v in edits if begin<=t<end and a==address]
            require(got==values[skip:], f"{mode}: stress edits at {address:04x}: {got} vs {values[skip:]}")
    notes=[(float(t),int(a,16),int(v,16)) for t,a,v in parse(lines,"NOTE") if 20.01<=float(t)<22.3]
    on=[a for _,a,v in notes if v==100]
    off=[a for _,a,v in notes if v==128]
    # The ISR maps MIDI notes 60–63 to these four consecutive note-table slots.
    expected_notes=[0x7915+i%4 for i in range(STRESS_GROUPS)]*2
    require(on==off==expected_notes,
            f"{mode}: note table transitions: {len(on)} on, {len(off)} off")
    perf=[(float(t),int(a,16),int(v,16)) for t,a,v in parse(lines,"PERF") if 20.01<=float(t)<22.3]
    # Ensure at least one incoming byte arrives during an outgoing APR.
    require(any(f.start<t<f.end for f in aprs for t,_ in rx if t>=20.01),
            f"{mode}: stress did not overlap recall transmission")
    print(f"PASS {mode}: 80/80 settled edits; 78/80 during immediate recall (known baseline loss); 80 paired note on/off writes")
    expected_perf=[]
    for _ in range(2):
        for i in range(STRESS_GROUPS):
            # Firmware multiplies CC1 by patch modulation depth (100),
            # takes the high byte, then doubles it. Pitch bend uses MSB.
            mod=2*((i*100)//256)
            expected_perf.extend([(0x781c,mod),(0x7892,mod),
                                  (0x783e,64+i%16),(0x78b4,64+i%16)])
    require([(a,v) for _,a,v in perf]==expected_perf,
            f"{mode}: modulation/pitch bend register updates differ")
    print(f"PASS {mode}: 80 modulation + 80 pitch bend messages updated both part registers exactly")
    queues=[(float(t),int(w,16),int(r,16),int(f,16),int(rm,16))
            for t,w,r,f,rm in parse(lines,"QUEUE")]
    capacity=(323 if diagnostic else 335) if mode=="echo" else 384
    low=min(f for _,_,_,f,_ in queues)
    end=(0x1620 if diagnostic else 0x162c) if mode=="echo" else 0x165d
    require(all(0<=f<=capacity and rm==0x0c and
                0x14dd<=w<end and 0x14dd<=r<end for _,w,r,f,rm in queues),
            f"{mode}: FIFO count or SCI mode invalid")
    require(queues[-1][1]==queues[-1][2] and queues[-1][3]==capacity,
            f"{mode}: queue did not drain")
    print(f"PASS {mode}: queue drained; lowest sampled free count {low}/{capacity}")
    # Check every private payload against independently read native display
    # bytes at the actual SCI F0 write (not the patch's snapshot cache).
    display,diag=private_frames(tx_frames, diagnostic)
    if mode=="vecoven":
        require(not display, "original firmware emitted private display frames")
    else:
        observations={float(t):bytes.fromhex(s) for t,s in parse(lines,"TX_SCREEN")}
        last=None
        for frame in display:
            snap=decode(frame.data)
            require(snap is not None and snap.channel==1, "invalid display frame")
            payload=snap.characters+bytes(a<<6 for a in snap.attributes)
            require(payload==observations[frame.start], f"display differs from RAM at {frame.start}")
            require(frame.data!=last, f"duplicate consecutive display frame at {frame.start}")
            last=frame.data
        # The remote screen must reach each isolated edit and the final
        # actual value after each rapid burst, rather than just emit frames.
        for begin,end,at in ((14,14.7,14.5),(15,15.7,15.5),(16,16.7,16.5),
                             (20.97,21.15,21.0),(22.07,22.5,22.5),
                             (23,23.5,23.5),(24.2,24.7,24.5)):
            require(any(observations[f.start]==states[at][3] for f in display
                        if begin<=f.start<end), f"remote display did not converge at {at}s")
        require(any(24<=f.start<24.2 and decode(f.data).characters.startswith(b"I-A2 BETA PRESET")
                    for f in display), "remote screen missed guarded recall")
        require(not any(17<=f.start<18 for f in display), "wrong-channel edit caused display traffic")
        print(f"PASS {mode}: {len(display)} real display frames; exact glyphs/attributes, no consecutive duplicates; burst final values reflected")
    return [f.data for f in native]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mame-bin", type=Path, default=HERE/"local/mame-mks70")
    parser.add_argument("--scheduler", choices=SCHEDULERS, default="r3")
    args=parser.parse_args()
    logdir=HERE/"local"; logdir.mkdir(exist_ok=True)
    events=fixture()
    results={}
    for mode in ("vecoven","echo"):
        lines=run(args.mame_bin.resolve(),mode,events,logdir,scheduler=args.scheduler if mode=="echo" else "r3")
        results[mode]=check(mode,lines,events,priority=mode=="echo" and args.scheduler=="r8")
    require(results["vecoven"]==results["echo"], "native Roland SysEx differs from original Vecoven")
    print("PASS: 42 native recall SysEx frames byte-identical to original firmware.")
    print("LIMITATION: immediate recall lost two edits in BOTH variants; not a clean pass for that scenario.")
    print(f"PASS: no additional regression observed in {args.scheduler}. Physical synth not tested.")


if __name__=="__main__":
    main()
