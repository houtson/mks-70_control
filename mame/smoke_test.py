#!/usr/bin/env python3
"""Run MKS-70 in local MAME with isolated state and optional Vecoven ROM."""
from pathlib import Path
import argparse
import os
import shutil
import statistics
import struct
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(ROOT / "firmware_patch"))
from display_echo import APPLICATION, APP_HASH, crc, digest, image, parse_update, patched_image
from monitor_display import decode


def verify_timing(stdout, count):
    """Check TDR cadence once the SCI's double buffer has filled."""
    samples = [list(map(float, line.split()[1:]))
               for line in stdout.splitlines() if line.startswith("ECHO_TIMES ")]
    if len(samples) != count or any(len(ts) != 52 for ts in samples):
        raise SystemExit("missing or incomplete emulated SCI timing")
    # Each write after the initial filling of TDR + shift register is
    # paced by the transmitter. IRQ service introduces slight jitter.
    gaps = [(b - a) * 1e6 for ts in samples for a, b in zip(ts[2:], ts[3:])]
    median = statistics.median(gaps)
    print(f"SCI TDR timing: median {median:.2f} us/byte; "
          f"range {min(gaps):.2f}–{max(gaps):.2f} us; "
          f"{10e6 / median:.1f} bit/s inferred (8N1)")
    if abs(median - 320) > 2 or any(not 280 <= gap <= 360 for gap in gaps):
        raise SystemExit("SCI TDR cadence does not match 31.25 kbit/s MIDI")


def verify_echo(stdout):
    """Check each phase, including deliberate no-output refreshes."""
    attrs = tuple(i % 4 for i in range(32))
    attr_edit = attrs[:-1] + (1,)
    a = b"VCF CUTOFF  75".ljust(32)
    b = b"VCF CUTOFF  90".ljust(32)
    expected = {
        "initial": [(1, a, attrs)],
        "repeated_refresh": [],
        "masked_bits": [],
        "attributes_only": [(1, a, attr_edit)],
        "changed_text": [(1, b, attrs)],
        "same_text_again": [],
        "return_to_earlier": [(1, a, attrs)],
        "channel_only": [(5, a, attrs)],
        "send_off": [],
        "send_on": [(5, a, attrs)],
        "final_refresh": [],
        "rapid_updates": [
            (5, b"VCF CUTOFF  80".ljust(32), attrs),
            (5, b"VCF CUTOFF  82".ljust(32), attrs),
        ],
    }
    actual = {}
    phase = None
    for line in stdout.splitlines():
        if line.startswith("CASE "):
            phase = line.split(" ", 1)[1]
            if phase == "midi_input":
                break  # later MIDI file playback is a separate test
            if phase in actual:
                raise SystemExit(f"duplicate test phase: {phase}")
            actual[phase] = []
        elif line.startswith("ECHO "):
            snap = decode(bytes.fromhex(line.split(" ", 1)[1]))
            if snap is None or phase is None:
                raise SystemExit("invalid or unsolicited SCI display frame")
            actual[phase].append((snap.channel, snap.characters, snap.attributes))
    if list(actual) != list(expected):
        raise SystemExit(f"missing or unexpected echo test phases: {list(actual)}")
    for phase, want in expected.items():
        got = actual[phase]
        if got != want:
            raise SystemExit(f"FAIL {phase}: expected {len(want)} exact snapshot(s), "
                             f"got {len(got)}; payloads match: {got == want}")
        print(f"PASS {phase}: {len(got)} frame(s)")
    count = sum(len(frames) for frames in actual.values())
    print(f"PASS: {count} expected SCI frames, no unsolicited duplicates; "
          "characters, attributes, channel, SEND/OFF–ON resync and rapid edits correct.")
    return count


MIDI_TEST_MESSAGES = tuple(bytes.fromhex(message) for message in (
    "94 3c 64",       # note on, channel 5
    "b4 01 40",       # modulation
    "84 3c 00",       # note off
    "e4 00 40",       # centre pitch bend
    "f0 41 36 04 24 20 01 22 40 f7",  # Vecoven 3.x Tone A cutoff IPR
))


def midi_fixture(path):
    """Create a small Standard MIDI File (no host MIDI ports or dependencies)."""
    events = [(0 if i == 0 else 96, event)
              for i, event in enumerate(MIDI_TEST_MESSAGES)]
    track = bytearray()
    for delay, event in events:
        assert 0 <= delay < 128
        track.append(delay)
        if event[0] == 0xf0:
            track.extend((0xf0, len(event)-1))
            track.extend(event[1:])
        else:
            track.extend(event)
    track.extend(b"\x00\xff\x2f\x00")
    path.write_bytes(b"MThd" + struct.pack(">IHHH", 6, 0, 1, 96) +
                     b"MTrk" + struct.pack(">I", len(track)) + track)
    return b"".join(event for _, event in events)


def display_frames(stream):
    """Extract our framed display messages from a raw serial byte stream."""
    frames = []
    pending = None
    for value in stream:
        if value >= 0xf8:  # realtime bytes may be interleaved with SysEx
            continue
        if value == 0xf0:
            pending = bytearray([value])
        elif pending is not None:
            pending.append(value)
            if value == 0xf7:
                if pending.startswith(bytes.fromhex("f0 7d 4d 4b 53")):
                    if decode(pending) is None:
                        raise SystemExit("invalid display frame on emulated wire")
                    frames.append(bytes(pending))
                pending = None
            elif value >= 0x80:
                pending = None
    return frames


def verify_midi_ports(stdout, expected_rx):
    """Check CPU RDR ingress and the actual MIDI Out UART decoder."""
    if "CASE midi_input" not in stdout:
        raise SystemExit("MIDI file input phase was not reached")
    rx = bytes(int(line.split()[2], 16) for line in stdout.splitlines()
               if line.startswith("RX_BYTE "))
    if rx != expected_rx:
        raise SystemExit(f"MIDI In/RDR mismatch: expected {expected_rx.hex(' ')}, "
                         f"received {rx.hex(' ')}")
    print(f"PASS MIDI In: {len(rx)} bytes from MIDI file reached CPU RDR exactly.")
    wire = []
    for line in stdout.splitlines():
        if line.startswith("WIRE_BYTE "):
            _, timestamp, value, error = line.split()
            # Compare the synthetic display-echo phases only, before the
            # separate incoming MIDI stream begins at 10 seconds.
            if float(timestamp) < 9.5:
                if error != "0":
                    raise SystemExit("MIDI Out serial framing error")
                wire.append(int(value, 16))
    native = [bytes.fromhex(line[5:]) for line in
              stdout.split("CASE midi_input")[0].splitlines()
              if line.startswith("ECHO ")]
    received = display_frames(wire)
    if not native or received != native:
        raise SystemExit(f"MIDI Out mismatch: {len(received)} fully decoded "
                         f"display frames vs {len(native)} written to SCI")
    print(f"PASS MIDI Out: {len(received)} complete display SysEx frames "
          f"({sum(map(len,received))} bytes) decoded identically by the serial MIDI Out device.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mode", choices=("stock", "vecoven", "echo"), default="echo")
    parser.add_argument("--mame-bin", default=None,
                        help="MAME executable (defaults to local patched build if present)")
    parser.add_argument("--r8-preview", action="store_true", help="test raw r8 ROM without generating SysEx")
    parser.add_argument("--r7-preview", action="store_true", help="test raw r7 ROM without generating SysEx")
    parser.add_argument("--echo-syx", type=Path,
                        help="test a saved experimental application instead of regenerating it")
    parser.add_argument("--midi-port-test", action="store_true",
                        help="also test MIDI file input and the serial MIDI Out decoder (no host endpoints)")
    clocks = parser.add_mutually_exclusive_group()
    clocks.add_argument("--diagnostic-sci-override", action="store_true",
                        help="force internal clock for legacy MAME only; no timing validation")
    clocks.add_argument("--expect-stall", "--no-sci-override", action="store_true",
                        help="negative control: expect legacy MAME to stall with external SCI clock")
    args = parser.parse_args()
    if (args.r7_preview or args.r8_preview) and (args.r7_preview == args.r8_preview or args.mode != "echo" or args.echo_syx is not None):
        parser.error("choose one preview, which needs echo mode and no package")
    if args.echo_syx is not None and args.mode != "echo":
        parser.error("--echo-syx requires --mode echo")
    if args.midi_port_test and (args.mode != "echo" or args.diagnostic_sci_override or args.expect_stall):
        parser.error("--midi-port-test requires --mode echo with the native SCI clock")
    local = HERE / "local" / "mame-mks70"
    candidate = args.mame_bin or (str(local) if local.is_file() else "mame")
    exe = shutil.which(candidate)
    if not exe:
        raise SystemExit(f"MAME executable not found: {candidate}")
    exe = str(Path(exe).resolve())
    print(f"Using MAME: {exe}")
    with tempfile.TemporaryDirectory(prefix="mks70-mame-") as tmp:
        tmp = Path(tmp)
        for name in ("cfg", "nvram", "state", "snap"):
            (tmp / name).mkdir()
        env = os.environ.copy()
        env.update(SDL_VIDEODRIVER="dummy", MKS70_EMU_MODE=args.mode,
                   MKS70_EMU_SCI_OVERRIDE="1" if args.diagnostic_sci_override else "0",
                   MKS70_EMU_MIDI_PORT_TEST="1" if args.midi_port_test else "0",
                   MKS70_EMU_HOST_MIDI_TEST="0")
        if args.mode != "stock":
            syx = APPLICATION.read_bytes()
            if digest(syx) != APP_HASH:
                raise ValueError("wrong Vecoven source")
            rom = bytes(image(parse_update(syx)))
            if args.mode == "echo":
                if args.echo_syx is None:
                    rom, _, _ = patched_image(rom, scheduler="r8" if args.r8_preview else "r7" if args.r7_preview else "r3")
                else:
                    rom = bytes(image(parse_update(args.echo_syx.read_bytes())))
                    print(f"Testing saved experimental application: {args.echo_syx}")
            if crc(rom) != 0:
                raise ValueError("invalid application CRC")
            raw_path = tmp / "application.bin"
            raw_path.write_bytes(rom)
            env["MKS70_EMU_ROM"] = str(raw_path)
        cmd = [exe, "mks70", "-bios", "v108", "-rompath", str(HERE),
               "-noreadconfig", "-cfg_directory", str(tmp/"cfg"),
               "-nvram_directory", str(tmp/"nvram"), "-state_directory", str(tmp/"state"),
               "-snapshot_directory", str(tmp/"snap"), "-video", "none", "-sound", "none",
               "-nothrottle", "-skip_gameinfo", "-seconds_to_run", "16" if args.midi_port_test else "10",
               "-autoboot_delay", "1", "-autoboot_script", str(HERE/"smoke_test.lua")]
        if args.midi_port_test:
            fixture = tmp / "input.mid"
            expected_rx = midi_fixture(fixture)
            cmd.extend(["-midiin", str(fixture)])
        proc = subprocess.run(cmd, env=env, cwd=tmp, capture_output=True, text=True, timeout=60)
        print(proc.stdout, end="")
        print(proc.stderr, end="", file=sys.stderr)
        if proc.returncode:
            raise SystemExit(proc.returncode)
        if "Frame 480" not in proc.stdout:
            raise SystemExit("Lua sampling failed")
        if args.mode == "stock":
            print("PASS: stock machine ran and CPU state was sampled; not proof of complete boot.")
        elif args.expect_stall:
            if "DISPLAY=I-A1" in proc.stdout or "ECHO " in proc.stdout:
                raise SystemExit("negative control unexpectedly progressed")
            if not any("RMCR=0c" in line and ("PC=dec1" in line or "PC=dec3" in line)
                       for line in proc.stdout.splitlines() if line.startswith("Frame ")):
                raise SystemExit("expected SCI queue wait was not observed")
            print("PASS (negative control): legacy MAME stalled in the external SCI queue wait.")
        else:
            if "DISPLAY=I-A1" not in proc.stdout:
                raise SystemExit("Vecoven patch screen not observed")
            if not args.diagnostic_sci_override:
                checks = [line for line in proc.stdout.splitlines()
                          if line.startswith("Frame ") and "DISPLAY=I-A1" in line]
                if not checks or any("RMCR=0c" not in line for line in checks):
                    raise SystemExit("firmware's external SCI clock selection was not preserved")
            if args.mode == "echo":
                count = verify_echo(proc.stdout)
                if not args.diagnostic_sci_override:
                    verify_timing(proc.stdout.split("CASE midi_input")[0], count)
                if args.midi_port_test:
                    verify_midi_ports(proc.stdout, expected_rx)
            else:
                print("PASS: original Vecoven application reached patch screen.")
            if args.diagnostic_sci_override:
                print("Diagnostic internal-clock override used; no real MIDI timing validation.")
            else:
                print("PASS: firmware RMCR remained 0x0c (native external clock).")
        print("Original ROMs and persistent MAME state left untouched.")


if __name__ == "__main__":
    main()
