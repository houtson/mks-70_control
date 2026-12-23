#!/usr/bin/env python3
"""Read completed one-second performance windows over SWD without halting or writing the Pico."""
import argparse
import csv
from datetime import datetime
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
SDK = Path.home() / ".pico-sdk"
VERSION = 0x50465201
CAPACITY = 64
FIELDS = """serial elapsed_us scans busy_us max_work_us over_budget max_loop_gap_us max_adc_gap_us gaps_over_5ms
adc_us max_adc_us drain_us max_drain_us rx_bytes rx_errors max_queued tx_bytes
paint_us max_paint_us shows spi_us max_spi_us max_store_us detents sweep_loops""".split()


def capture(elf, count, recent):
    nm = next(SDK.glob("toolchain/*/bin/arm-none-eabi-nm"), None)
    ocd = next(SDK.glob("openocd/*/openocd"), None)
    if not nm or not ocd:
        raise ValueError("Install the Pico SDK toolchain and OpenOCD under ~/.pico-sdk")
    symbols = subprocess.check_output([nm, "-S", elf], text=True)
    matches = [line.split() for line in symbols.splitlines() if line.endswith(" B mks70_perf")]
    if len(matches) != 1 or int(matches[0][1], 16) != 8 + 4 * len(FIELDS) * CAPACITY:
        raise ValueError("Expected the navigation performance mailbox in the matching SWD ELF")
    base = int(matches[0][0], 16)
    prefix = (f"set USE_CORE cm0; set base {base}; set count {count}; set recent {int(recent)}; "
              f"set version {VERSION}; set words {len(FIELDS)}; set capacity {CAPACITY}")
    script = """
        adapter speed 1000
        gdb port disabled
        tcl port disabled
        telnet port disabled
        init
        set header [read_memory $base 32 2]
        if {[lindex $header 0] != $version} {error "Performance mailbox mismatch. Check firmware and ELF."}
        set end [lindex $header 1]
        if {!$recent} {
            # Skip the in-progress window, then allow the requested windows to finish.
            set target [expr {$end + $count + 1}]
            sleep [expr {$count * 1000}]
            set started [ms]
            while {$end < $target && [ms] - $started < 4000} {
                sleep 100
                set end [lindex [read_memory [expr {$base + 4}] 32 1] 0]
            }
            if {$end < $target} {error "Timed out waiting for the Pico performance log"}
            set end $target
        }
        if {$end < $count} {error "Too few completed windows. Wait or request a shorter interval."}
        for {set id [expr {$end - $count + 1}]} {$id <= $end} {incr id} {
            set ptr [expr {$base + 8 + (($id - 1) % $capacity) * $words * 4}]
            set data [read_memory $ptr 32 $words]
            if {[lindex $data 0] != $id || [lindex [read_memory $ptr 32 1] 0] != $id} {
                error "Window overwritten during read. Retry a shorter interval."
            }
            echo "WINDOW $data"
        }
        echo "COMPLETE"
        shutdown
    """
    result = subprocess.run([ocd, "-s", ocd.parent / "scripts", "-f", "interface/cmsis-dap.cfg",
                             "-c", prefix, "-f", "target/rp2350.cfg", "-c", script],
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=count + 15)
    lines = result.stdout.splitlines()
    if result.returncode or "COMPLETE" not in lines:
        raise ValueError(result.stdout)
    rows = [[int(x, 0) for x in line.split()[1:]] for line in lines if line.startswith("WINDOW ")]
    if len(rows) != count:
        raise ValueError("Incomplete SWD capture")
    return validate(rows)


def validate(rows):
    windows = []
    for row in rows:
        if len(row) != len(FIELDS) or any(x < 0 or x > 0xffffffff for x in row):
            raise ValueError("Malformed performance window")
        w = dict(zip(FIELDS, row))
        if not w["serial"] or (windows and w["serial"] != windows[-1]["serial"] + 1):
            raise ValueError("Non-contiguous performance windows")
        if (w["elapsed_us"] < 1000000 or not w["scans"] or w["busy_us"] > w["elapsed_us"]
                or w["shows"] > w["scans"] or w["max_queued"] > 255):
            raise ValueError("Invalid timing or activity counters")
        windows.append(w)
    if not windows:
        raise ValueError("No performance windows")
    return windows


def replay(path):
    with path.open(newline="") as stream:
        reader = csv.reader(stream)
        if next(reader, None) != FIELDS:
            raise ValueError("Unexpected performance CSV header")
        return validate([list(map(int, row)) for row in reader])


def report(rows):
    def total(key):
        return sum(w[key] for w in rows)

    def peak(key):
        return max(w[key] for w in rows)

    elapsed, scans = total("elapsed_us"), total("scans")
    print(f"Windows {rows[0]['serial']}–{rows[-1]['serial']} over {elapsed/1e6:.3f} s")
    print(f"Core 0 foreground busy {100*total('busy_us')/elapsed:.2f}%   "
          f"peak window {max(100*w['busy_us']/w['elapsed_us'] for w in rows):.2f}%")
    print(f"{scans} scans, {1e6*scans/elapsed:.1f} Hz   mean work {total('busy_us')/scans:.1f} us   "
          f"max {peak('max_work_us')} us   work >1 ms {total('over_budget')}")
    print(f"Max loop gap {peak('max_loop_gap_us')} us   max ADC start gap {peak('max_adc_gap_us')} us   "
          f"ADC gaps >5 ms {total('gaps_over_5ms')}")
    print("Stage              Mean us    Max us   % elapsed")
    for name, key in [("MIDI drain", "drain"), ("ADC", "adc"), ("UI paint", "paint"), ("OLED show", "spi")]:
        n = total("shows") if key == "spi" else scans
        duration = total(key + "_us")
        mean = f"{duration/n:.2f}" if n else "—"
        print(f"{name:16} {mean:>9} {peak('max_'+key+'_us'):9} {100*duration/elapsed:10.2f}%")
    print(f"OLED shows {total('shows')}   max name service {peak('max_store_us')} us   "
          f"encoder steps {total('detents')}   probe sweep loops {total('sweep_loops')}")
    print(f"MIDI RX {total('rx_bytes')} bytes   TX {total('tx_bytes')} bytes   "
          f"RX errors {total('rx_errors')}   max queued at drain {peak('max_queued')}/255")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--seconds", type=int, help="capture new windows (default 10)")
    mode.add_argument("--last", type=int, help="read recent completed windows immediately")
    mode.add_argument("--replay", type=Path, help="analyse a saved CSV offline")
    output = parser.add_mutually_exclusive_group()
    output.add_argument("--save", type=Path, help="save raw windows to a new CSV")
    output.add_argument("--archive", action="store_true", help="save timestamped CSV beside the ELF")
    parser.add_argument("--elf", type=Path, default=ROOT / "build/swd/mks70_navigation.elf")
    args = parser.parse_args()
    if args.replay:
        rows = replay(args.replay)
    else:
        count = args.last if args.last is not None else args.seconds if args.seconds is not None else 10
        if not 1 <= count <= 60:
            parser.error("choose 1–60 seconds")
        if args.last is None:
            print(f"Recording {count} complete windows after the next boundary…", flush=True)
        rows = capture(args.elf, count, args.last is not None)
    report(rows)
    if args.archive:
        args.save = args.elf.with_name(datetime.now().strftime("performance-%Y%m%d-%H%M%S.csv"))
    if args.save:
        with args.save.open("x", newline="") as stream:
            writer = csv.DictWriter(stream, FIELDS, lineterminator="\n")
            writer.writeheader()
            writer.writerows(rows)
        print(f"Saved {args.save}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        sys.exit(str(exc))
