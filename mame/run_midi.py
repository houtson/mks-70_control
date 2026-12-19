#!/usr/bin/env python3
"""Run the isolated MKS-70 emulator with explicitly selected MIDI endpoints."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "firmware_patch"))
from display_echo import APPLICATION, APP_HASH, crc, digest, image, parse_update, patched_image


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--mode", choices=("stock", "vecoven", "echo"), default="echo")
    p.add_argument("--mame-bin", type=Path, default=HERE / "local" / "mame-mks70")
    p.add_argument("--list-ports", action="store_true", help="list host MIDI endpoints and exit")
    p.add_argument("--midi-in", help="exact host source name, or a .mid/.syx file")
    p.add_argument("--midi-out", help="exact host destination name")
    p.add_argument("--sysex", action="store_true",
                   help="enable global SysEx send/receive in emulator RAM after Vecoven boots")
    p.add_argument("--seconds", type=int, help="optional finite run (emulated seconds)")
    p.add_argument("--echo-syx", type=Path, help="test a saved echo build rather than regenerate it")
    args = p.parse_args()
    exe = args.mame_bin.resolve()
    if not exe.is_file() or not os.access(exe, os.X_OK):
        p.error(f"local MAME executable missing: {exe}; run mame/build_local_mame.sh")
    if args.list_ports:
        return subprocess.run([str(exe), "-listmidi"]).returncode
    if not args.midi_in and not args.midi_out:
        p.error("select at least one explicit MIDI endpoint; use --list-ports")
    if any(name and name.lower() == "default" for name in (args.midi_in, args.midi_out)):
        p.error("select an exact named endpoint, not 'default'")
    if args.midi_in and args.midi_in == args.midi_out:
        p.error("use two distinct MIDI endpoints to avoid a MIDI feedback loop")
    if args.sysex and args.mode == "stock":
        p.error("--sysex is specific to Vecoven 3.24")
    if args.echo_syx is not None and args.mode != "echo":
        p.error("--echo-syx requires --mode echo")
    if args.seconds is not None and args.seconds <= 0:
        p.error("--seconds must be positive")

    # No installed MAME configuration, persistent NVRAM or real instrument
    # is used. MIDI routes are only those explicitly named by the operator.
    with tempfile.TemporaryDirectory(prefix="mks70-live-") as temp:
        tmp = Path(temp)
        for name in ("cfg", "nvram", "state", "snap"):
            (tmp/name).mkdir()
        env = os.environ.copy()
        env.update(SDL_VIDEODRIVER="dummy", MKS70_LIVE_MODE=args.mode,
                   MKS70_LIVE_SYSEX="1" if args.sysex else "0")
        if args.mode != "stock":
            raw = APPLICATION.read_bytes()
            if digest(raw) != APP_HASH:
                raise SystemExit("wrong original Vecoven firmware")
            rom = bytes(image(parse_update(raw)))
            if args.mode == "echo":
                rom = (bytes(image(parse_update(args.echo_syx.read_bytes())))
                       if args.echo_syx is not None else patched_image(rom)[0])
            if crc(rom) != 0:
                raise SystemExit("invalid application CRC")
            (tmp/"application.bin").write_bytes(rom)
            env["MKS70_LIVE_ROM"] = str(tmp/"application.bin")
        cmd = [str(exe), "mks70", "-bios", "v108", "-rompath", str(HERE),
               "-noreadconfig", "-cfg_directory", str(tmp/"cfg"),
               "-nvram_directory", str(tmp/"nvram"), "-state_directory", str(tmp/"state"),
               "-snapshot_directory", str(tmp/"snap"), "-video", "none", "-sound", "none",
               "-throttle", "-skip_gameinfo", "-autoboot_delay", "1",
               "-autoboot_script", str(HERE/"run_midi.lua")]
        if args.midi_in:
            source = Path(args.midi_in).expanduser()
            cmd.extend(["-midiin", str(source.resolve()) if source.is_file() else args.midi_in])
        if args.midi_out:
            cmd.extend(["-midiout", args.midi_out])
        if args.seconds is not None:
            cmd.extend(["-seconds_to_run", str(args.seconds)])
        print(f"Isolated {args.mode} emulator (no physical firmware update).", flush=True)
        print(f"MIDI IN:  {args.midi_in or '(disconnected)'}", flush=True)
        print(f"MIDI OUT: {args.midi_out or '(disconnected)'}", flush=True)
        print("Stop with Ctrl-C. Use virtual buses, not your physical MKS-70.", flush=True)
        try:
            return subprocess.run(cmd, cwd=tmp, env=env).returncode
        except KeyboardInterrupt:
            print("\nEmulator stopped.")
            return 130


if __name__ == "__main__":
    sys.exit(main())
