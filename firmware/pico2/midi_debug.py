#!/usr/bin/env python3
"""Read the Pico MIDI log, probe cutoff or load the I-A1 bench Patch over SWD."""
import argparse
from pathlib import Path
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
SDK = Path.home() / ".pico-sdk"
STATUS = ("idle", "running", "restore sent", "invalid", "busy", "stale", "interrupted",
          "I-A1 loaded", "timeout")
LOAD_IA1 = 0xa4010000


def address(elf):
    nm = next(SDK.glob("toolchain/*/bin/arm-none-eabi-nm"))
    symbols = subprocess.check_output([nm, elf], text=True)
    for row in symbols.splitlines():
        if row.endswith(" B mks70_debug"):
            return int(row.split()[0], 16)
    raise ValueError("No mks70_debug symbol in this build")


def capture(elf, value, restore, *, sweep=False, mapping=False, load_ia1=False):
    base = address(elf)
    ocd = next(SDK.glob("openocd/*/openocd"))
    # No halt or reset. Check the running signature before the sole SWD write.
    script = """
        adapter speed 1000
        gdb port disabled
        tcl port disabled
        telnet port disabled
        init
        set before [read_memory $base 32 8]
        if {$opcode == 164} {
            set started [ms]
            while {[lindex $before 0] != 0x4d4b5303 && [ms] - $started < 3000} {
                sleep 20
                set before [read_memory $base 32 8]
            }
            if {[lindex $before 0] != 0x4d4b5303} {error "Navigation firmware not ready"}
            # A UART error before the request resets the parsers. Compare
            # the error counter against this baseline after the exchange.
            foreach word [concat [lrange $before 1 4] [lrange $before 6 7]] {
                if {$word != 0} {error "Expected a fresh idle Pico. No recall sent."}
            }
        } elseif {[lindex $before 0] != 0x4d4b5302 && [lindex $before 0] != 0x4d4b5303} {
            error "Mailbox mismatch - check ELF and firmware"
        }
        echo "BEFORE $before"
        if {$value >= 0} {
            if {[lindex $before 1] != [lindex $before 2]} {error "Request in progress"}
            set seq [expr {(([lindex $before 2] >> 16) + 1) & 255}]
            set cmd [expr {($opcode << 24) | ($seq << 16) | ($restore << 8) | $value}]
            mww [expr {$base + 4}] $cmd
            set started [ms]
            while {[ms] - $started < $deadline} {
                sleep 20
                if {[lindex [read_memory [expr {$base + 8}] 32 1] 0] == $cmd} {break}
            }
            sleep 600
        }
        set after [read_memory $base 32 8]
        echo "AFTER $after"
        set end [lindex $after 4]
        set first [expr {$end > 320 ? $end - 320 : 0}]
        if {$value >= 0 && [lindex $before 4] > $first} {set first [lindex $before 4]}
        for {set i $first} {$i < $end} {incr i} {
            set ptr [expr {$base + 32 + ($i % 320) * 140}]
            set data [read_memory $ptr 32 35]
            if {[lindex $data 0] != $i+1 || [lindex [read_memory $ptr 32 1] 0] != $i+1} {
                error "Trace overwritten during read"
            }
            echo "EVENT $data"
        }
        echo "COMPLETE"
        shutdown
    """
    opcode = 0xa3 if mapping else 0xa2 if sweep else 0xa1
    if load_ia1:
        opcode, value, restore = LOAD_IA1 >> 24, 0, 0
    prefix = f"set base {base}; set value {value}; set restore {restore}; set opcode {opcode}; set USE_CORE cm0"
    prefix += f"; set deadline {38000 if mapping else 5000}"
    result = subprocess.run([ocd, "-s", ocd.parent / "scripts", "-f", "interface/cmsis-dap.cfg",
                             "-c", prefix, "-f", "target/rp2350.cfg", "-c", script],
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=65 if mapping else 20)
    if result.returncode or "COMPLETE" not in result.stdout.splitlines():
        raise ValueError(result.stdout)
    def rows(tag):
        return [[int(x, 0) for x in line.split()[1:]] for line in result.stdout.splitlines()
                if line.startswith(tag + " ")]
    return rows("BEFORE")[0], rows("AFTER")[0], rows("EVENT")


def display(data):
    if len(data) != 52 or not data.startswith(bytes.fromhex("f0 7d 4d 4b 53 01 02 01")) or data[-1] != 247:
        return ""
    return "".join(str(x) if x < 10 else chr(x) if 32 <= x < 127 else "?" for x in data[8:40])


# Physical Tone A measurements, docs/pico-vcf-map/vcf-display.csv.
# The replay test checks every entry against the three original traces.
VCF_DISPLAY = (
     0,  0,  1,  1,  2,  3,  4,  5,  6,  7,  7,  8,  9, 10, 10, 11,
    12, 13, 14, 14, 15, 16, 17, 17, 18, 19, 20, 21, 21, 22, 23, 24,
    24, 25, 26, 27, 28, 28, 29, 30, 31, 31, 32, 33, 34, 35, 35, 36,
    37, 38, 38, 39, 40, 41, 42, 42, 43, 44, 45, 45, 46, 47, 48, 49,
    50, 50, 51, 52, 53, 53, 54, 55, 56, 56, 57, 58, 59, 60, 60, 61,
    62, 63, 63, 64, 65, 66, 67, 67, 68, 69, 70, 70, 71, 72, 73, 74,
    74, 75, 76, 77, 77, 78, 79, 80, 81, 81, 82, 83, 84, 84, 85, 86,
    87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99, 99, 99, 99,
)


def expected_cutoff(raw):
    return VCF_DISPLAY[raw]


def tone(word):
    return f"{word & 127} ({'sent' if word >> 8 == 1 else 'rack'})" if word else "unknown"


def verify_ia1(before, after, events):
    _, request, reply, status, total, errors, a, b = after
    if request != LOAD_IA1 or reply != request or status != 7:
        state = STATUS[status] if status < len(STATUS) else "unknown"
        raise ValueError(f"I-A1 not confirmed ({state}). Check rack and both MIDI cables. No retry.")
    if any(before[1:5] + before[6:]) or total != len(events) or errors != before[5]:
        raise ValueError("Incomplete I-A1 trace or MIDI error")
    frames = [(ms, bool(info & 256), struct.pack("<32I", *words)[:info & 255])
              for _, ms, info, *words in events]
    if not frames or not frames[0][1] or [d for _, tx, d in frames if tx] != [b"\xc2\x00"]:
        raise ValueError("Expected exactly one I-A1 Program Change")
    native = [(ms, d) for ms, tx, d in frames if not tx and d.startswith(b"\xf0\x41")]
    if len(native) != 6:
        raise ValueError("Expected six native replies for I-A1")
    for i, (_, data) in enumerate(native):
        part = i // 2
        header = bytes([0xf0, 0x41, 0x34 + i % 2, 2, 0x24, 0x20 if part else 0x30, part or 1])
        length = 10 if i % 2 == 0 else 67 if part else 61
        if len(data) != length or not data.startswith(header) or data[-1] != 0xf7:
            raise ValueError(f"Unexpected I-A1 reply {i + 1}")
    if native[0][1][7:9] != b"\0\0" or (a, b) != tuple(512 + native[i][1][7 + 0x22] for i in (3, 5)):
        raise ValueError("Patch number or received cutoff values do not match Pico state")
    print(f"Verified I-A1 in {native[-1][0] - frames[0][0]} ms. One C2 00, six native replies, "
          f"Tone A {native[2][1][7]+1:03}, Tone B {native[4][1][7]+1:03}, "
          f"raw cutoff A {a & 127}, B {b & 127}, no RX errors during recall "
          f"({before[5]} before request).")


def report(before, after, events, value, restore):
    _, request, reply, status, total, errors, a, b = after
    print(f"Events {total}, RX errors {errors}, state {STATUS[status]}, cutoff A {tone(a)}, B {tone(b)}")
    sent, matches, observed = [], [], []
    for serial, ms, info, *words in events:
        data = struct.pack("<32I", *words)[:info & 255]
        tx = bool(info & 256)
        screen = display(data)
        print(f"{serial:5} {ms:10} ms {'TX' if tx else 'RX'} {data.hex(' ').upper()} {screen}".rstrip())
        if tx:
            sent.append((ms, data))
            matches.append(None)
            observed.append([])
        elif sent and matches[-1] is None and screen[5:11] == "TONE-A" and screen[16:27] == "52 VCF FREQ":
            expected = expected_cutoff(sent[-1][1][8]) if len(sent[-1][1]) == 10 else -1
            number = screen[30:32].strip()
            if number.isdigit():
                observed[-1].append(int(number))
            if number.isdigit() and int(number) == expected:
                matches[-1] = (ms - sent[-1][0]) & 0xffffffff
    if value < 0:
        return
    expected = [bytes.fromhex("F0 41 36 02 24 20 01 22") + bytes([v, 247]) for v in (value, restore)]
    cmd = 0xa1000000 | ((((before[2] >> 16) + 1) & 255) << 16) | (restore << 8) | value
    if request != cmd or reply != cmd or status != 2 or [data for _, data in sent] != expected:
        raise ValueError("Expected test and restore TX not verified. Check rack and log before retrying.")
    if total - before[4] != len(events) or errors != before[5]:
        raise ValueError("Incomplete capture or MIDI input error")
    for v, elapsed, seen in zip((value, restore), matches, observed):
        timing = "no match" if elapsed is None else f"first matching echo {elapsed} ms"
        print(f"Tone A raw {v} -> bench reference {expected_cutoff(v)}, observed {seen}, {timing}")
    if None in matches:
        raise ValueError("TX pair verified. Check observed values for an absent or different display echo.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--elf", type=Path, default=ROOT / "build/swd/mks70_navigation.elf")
    parser.add_argument("--cutoff-a", type=int, help="temporary raw cutoff (0..127), otherwise read only")
    parser.add_argument("--restore", type=int, help="known starting raw value, required for a probe")
    parser.add_argument("--load-test-ia1", action="store_true",
                        help="after flashing, recall I-A1 once, replacing unsaved rack edits")
    args = parser.parse_args()
    value, restore = args.cutoff_a, args.restore
    if args.load_test_ia1:
        if value is not None or restore is not None:
            parser.error("I-A1 recall cannot be combined with a cutoff probe")
        print("Loading saved I-A1. This replaces unsaved rack edits.", flush=True)
        verify_ia1(*capture(args.elf, 0, 0, load_ia1=True))
        return
    if value is None and restore is None:
        value = restore = -1
    elif any(v is None or not 0 <= v <= 127 for v in (value, restore)) or value == restore:
        parser.error("provide distinct --cutoff-a and --restore values in 0..127")
    elif expected_cutoff(value) == expected_cutoff(restore):
        parser.error("choose test and restore values that read differently on the rack display")
    report(*capture(args.elf, value, restore), value, restore)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, subprocess.TimeoutExpired) as exc:
        sys.exit(str(exc))
