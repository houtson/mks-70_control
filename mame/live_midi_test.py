#!/usr/bin/env python3
"""Verify MAME's live macOS CoreMIDI ports using owned, transient endpoints.

Run from a normal macOS Terminal. No IAC configuration, physical MIDI
ports, persistent NVRAM, third-party Python packages or firmware flashing
are involved. A restricted execution session may return BLOCKED.
"""
from datetime import datetime
from pathlib import Path
import os
import platform
import subprocess
import sys
import tempfile
import threading
import time
import uuid

from smoke_test import (MIDI_TEST_MESSAGES, display_frames, verify_echo,
                        verify_timing, APPLICATION, APP_HASH, digest, image,
                        parse_update, patched_image, crc)

HERE = Path(__file__).resolve().parent
EXE = HERE / "local" / "mame-mks70"
LOG = HERE / "local" / "live-midi-test-last.log"


class Blocked(RuntimeError):
    pass


def find_ports(listing, source, dest):
    """Match only the exact newly created endpoints, never default/physical ports."""
    ports = {"input": [], "output": []}
    direction = None
    for line in listing.splitlines():
        text = line.strip()
        if text == "MIDI input ports:":
            direction = "input"
        elif text == "MIDI output ports:":
            direction = "output"
        elif direction and text:
            suffix = " (default)"
            if text.endswith(suffix):
                text = text[:-len(suffix)]
            ports[direction].append(text)
    return (ports["input"].count(source) == 1 and
            ports["output"].count(dest) == 1)


def terminate(proc):
    if proc is not None and proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait(timeout=5)


def read_lines(pipe, lines):
    for line in pipe:
        lines.append(line.rstrip("\r\n"))


def host_display_frames(lines):
    stream = b"".join(bytes.fromhex(line[3:]) for line in lines if line.startswith("RX "))
    return display_frames(stream)


def run_test(report):
    if platform.system() != "Darwin":
        raise Blocked("This test requires macOS CoreMIDI.")
    if not EXE.is_file():
        raise Blocked(f"Missing local MAME build: {EXE}")
    source_bytes = APPLICATION.read_bytes()
    if digest(source_bytes) != APP_HASH:
        raise RuntimeError("Vecoven source hash mismatch")
    rom = patched_image(bytes(image(parse_update(source_bytes))))[0]
    if crc(rom) != 0:
        raise RuntimeError("Invalid generated firmware CRC")

    token = uuid.uuid4().hex[:10]
    source, dest = f"MK70-To-{token}", f"MK70-From-{token}"
    report.append(f"Dedicated virtual endpoints: {source} / {dest}")
    print("Preparing two private, temporary CoreMIDI endpoints...", flush=True)
    with tempfile.TemporaryDirectory(prefix="mks70-live-check-") as temp:
        tmp = Path(temp)
        helper = tmp / "coremidi_probe"
        compile_result = subprocess.run(
            ["/usr/bin/clang", "-std=c11", "-Wall", "-Wextra",
             "-Wno-deprecated-declarations", str(HERE/"coremidi_probe.c"),
             "-framework", "CoreMIDI", "-framework", "CoreFoundation",
             "-o", str(helper)], capture_output=True, text=True, timeout=60)
        report.append(compile_result.stdout + compile_result.stderr)
        if compile_result.returncode:
            raise Blocked("CoreMIDI test helper could not compile; see log.")

        endpoint = None
        mame = None
        reader = None
        helper_lines = []
        mame_log = tmp / "mame.log"
        listing = ""
        try:
            endpoint = subprocess.Popen([str(helper), source, dest],
                                        stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=subprocess.STDOUT, text=True, bufsize=1)
            reader = threading.Thread(target=read_lines, args=(endpoint.stdout, helper_lines),
                                      daemon=True)
            reader.start()
            deadline = time.monotonic() + 8
            ready = f"READY {source} {dest}"
            while ready not in helper_lines:
                if endpoint.poll() is not None:
                    reader.join(timeout=1)
                    detail = " | ".join(helper_lines) or f"exit {endpoint.returncode}"
                    raise Blocked(f"CoreMIDI endpoint creation failed: {detail}")
                if time.monotonic() >= deadline:
                    raise Blocked("CoreMIDI did not report endpoint readiness.")
                time.sleep(0.05)

            # PortMidi enumerates endpoints at startup. Wait until the exact
            # owned names appear in MAME's separate input/output lists.
            deadline = time.monotonic() + 8
            while True:
                res = subprocess.run([str(EXE), "-listmidi"],
                                     capture_output=True, text=True, timeout=10)
                listing = res.stdout + res.stderr
                if res.returncode == 0 and find_ports(res.stdout, source, dest):
                    break
                if endpoint.poll() is not None or time.monotonic() >= deadline:
                    raise Blocked("MAME did not enumerate the two temporary CoreMIDI endpoints.")
                time.sleep(0.25)
            print(f"PASS enumeration: {source} -> MAME; MAME -> {dest}", flush=True)

            (tmp/"application.bin").write_bytes(rom)
            for name in ("cfg", "nvram", "state", "snap"):
                (tmp/name).mkdir()
            marker = tmp/"host-input-ready"
            env = os.environ.copy()
            env.update(SDL_VIDEODRIVER="dummy", MKS70_EMU_MODE="echo",
                       MKS70_EMU_SCI_OVERRIDE="0", MKS70_EMU_MIDI_PORT_TEST="0",
                       MKS70_EMU_HOST_MIDI_TEST="1", MKS70_EMU_HOST_READY=str(marker),
                       MKS70_EMU_ROM=str(tmp/"application.bin"))
            cmd = [str(EXE), "mks70", "-bios", "v108", "-rompath", str(HERE),
                   "-noreadconfig", "-cfg_directory", str(tmp/"cfg"),
                   "-nvram_directory", str(tmp/"nvram"), "-state_directory", str(tmp/"state"),
                   "-snapshot_directory", str(tmp/"snap"), "-video", "none", "-sound", "none",
                   "-throttle", "-skip_gameinfo", "-seconds_to_run", "20",
                   "-autoboot_delay", "1", "-autoboot_script", str(HERE/"smoke_test.lua"),
                   "-midiin", source, "-midiout", dest]
            report.append("MAME command: " + repr(cmd))
            print("Exercising the real-time MAME serial output and incoming MIDI...", flush=True)
            with mame_log.open("w") as output:
                mame = subprocess.Popen(cmd, cwd=tmp, env=env, stdout=output,
                                        stderr=subprocess.STDOUT)
                deadline = time.monotonic() + 35
                while not marker.is_file():
                    if mame.poll() is not None:
                        raise RuntimeError(f"MAME exited before host input phase: {mame.returncode}")
                    if endpoint.poll() is not None:
                        raise RuntimeError("CoreMIDI helper exited unexpectedly.")
                    if time.monotonic() >= deadline:
                        raise RuntimeError("MAME did not reach the live input phase.")
                    time.sleep(0.05)

                # The last synthetic frame has had over half a second to
                # reach CoreMIDI; allow additional host callback scheduling.
                time.sleep(0.25)
                before_input = list(helper_lines)
                host_frames = host_display_frames(before_input)
                expected_rx = b"".join(MIDI_TEST_MESSAGES)
                for message in MIDI_TEST_MESSAGES:
                    endpoint.stdin.write(f"SEND {message.hex()}\n")
                    endpoint.stdin.flush()
                    # Normal host MIDI pacing, independent of emulator speed.
                    time.sleep(0.12)
                mame.wait(timeout=35)
                if mame.returncode != 0:
                    raise RuntimeError(f"MAME exited {mame.returncode}")

            stdout = mame_log.read_text(errors="replace")
            if "CASE midi_input" not in stdout:
                raise RuntimeError("MAME did not record the live input test phase")
            before = stdout.split("CASE midi_input")[0]
            count = verify_echo(before)
            verify_timing(before, count)
            native = [bytes.fromhex(line[5:]) for line in before.splitlines()
                      if line.startswith("ECHO ")]
            if not native or host_frames != native:
                raise RuntimeError(f"Host MIDI Out mismatch: {len(host_frames)} "
                                   f"CoreMIDI display frames vs {len(native)} SCI frames")
            outgoing = f"PASS live MIDI Out: {len(host_frames)} complete SysEx frames, {sum(map(len, host_frames))} bytes exact."
            print(outgoing, flush=True)
            report.append(outgoing)

            sent = [bytes.fromhex(line[5:]) for line in helper_lines if line.startswith("SENT ")]
            rx = bytes(int(line.split()[2], 16) for line in stdout.splitlines()
                       if line.startswith("RX_BYTE "))
            if sent != list(MIDI_TEST_MESSAGES) or rx != expected_rx:
                raise RuntimeError(f"Host MIDI In/RDR mismatch: expected {expected_rx.hex(' ')}, "
                                   f"received {rx.hex(' ')}")
            incoming = f"PASS live MIDI In: {len(rx)} bytes reached the CPU receive register exactly."
            print(incoming, flush=True)
            report.append(incoming)
            if any(line.startswith(("ERROR ", "BLOCKED ")) for line in helper_lines):
                raise RuntimeError("CoreMIDI helper reported an error")
        finally:
            terminate(mame)
            if endpoint is not None:
                if endpoint.poll() is None:
                    try:
                        endpoint.stdin.write("QUIT\n")
                        endpoint.stdin.flush()
                        endpoint.wait(timeout=3)
                    except (OSError, subprocess.TimeoutExpired):
                        terminate(endpoint)
                endpoint.stdin.close()
                if reader is not None:
                    reader.join(timeout=2)
                endpoint.stdout.close()
            report.extend(["\n--- MAME port enumeration ---", listing,
                           "\n--- CoreMIDI helper output ---", "\n".join(helper_lines)])
            if mame_log.exists():
                report.extend(["\n--- MAME output ---", mame_log.read_text(errors="replace")])


def main():
    report = [f"MKS-70 live MIDI check: {datetime.now().astimezone().isoformat()}"]
    try:
        run_test(report)
        status, rc = "PASS: both live macOS virtual MIDI paths verified.", 0
    except Blocked as exc:
        status, rc = f"BLOCKED: {exc}", 2
    except (Exception, SystemExit) as exc:
        status, rc = f"FAIL: {exc}", 1
    except KeyboardInterrupt:
        status, rc = "CANCELLED: live MIDI test interrupted.", 130
    report.append(status)
    LOG.parent.mkdir(parents=True, exist_ok=True)
    LOG.write_text("\n".join(report) + "\n")
    print(status)
    print(f"Test log: {LOG}")
    if rc == 2:
        print("Try the same command from a normal macOS Terminal session.")
    return rc


if __name__ == "__main__":
    sys.exit(main())
