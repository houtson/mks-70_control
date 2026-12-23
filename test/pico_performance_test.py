"""Exercise the SWD reader against simulated OpenOCD memory without a debug probe."""
import contextlib
import csv
import io
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "firmware/pico2"))
import performance as perf

RUN = subprocess.run


class PerformanceTest(unittest.TestCase):
    def simulated(self, *, recent=True, torn=False, mismatch=False):
        def emulate(cmd, **kwargs):
            prefix, script = cmd[-5], cmd[-1]
            # Tcl interpreter with a monotonically advancing mock Pico clock.
            # No write, reset or halt operation is defined.
            mock = """
                proc adapter args {}
                proc gdb args {}
                proc tcl args {}
                proc telnet args {}
                proc init args {}
                proc shutdown args {}
                proc ms {} {return $::clock}
                proc sleep {n} {incr ::clock $n}
                proc echo {s} {puts $s}
                proc read_memory {ptr width count} {
                    global base clock version torn mismatch
                    set end [expr {65 + $clock / 1000}]
                    if {$ptr == $base} {return [list [expr {$version + $mismatch}] $end]}
                    if {$ptr == $base + 4} {return $end}
                    set index [expr {($ptr - $base - 8) / 100}]
                    set id [expr {$end - (($end - 1 - $index) % 64)}]
                    if {$count == 1} {return [expr {$id + $torn}]}
                    return [list $id 1000000 1000 250000 300 0 1010 1011 0 200000 210 1000 2 3 0 1 0 1000 3 0 0 0 1 0 0]
                }
            """
            options = f"set clock 0; set torn {int(torn)}; set mismatch {int(mismatch)}"
            return RUN(["tclsh"], input="\n".join([prefix, options, mock,
                       "if {[catch {" + script + "} msg]} {puts $msg; exit 1}"]), **kwargs)

        with patch.object(perf, "SDK") as sdk, patch.object(subprocess, "run", side_effect=emulate), \
                patch.object(subprocess, "check_output", return_value="20000000 00001908 B mks70_perf\n"):
            sdk.glob.side_effect = lambda _: iter([Path("mock")])
            return perf.capture("mock.elf", 2, recent)

    def test_windows(self):
        self.assertEqual([r["serial"] for r in self.simulated()], [64, 65])
        rows = self.simulated(recent=False)
        self.assertEqual([r["serial"] for r in rows], [67, 68])
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "test.csv"
            with path.open("w", newline="") as f:
                writer = csv.DictWriter(f, perf.FIELDS)
                writer.writeheader()
                writer.writerows(rows)
            self.assertEqual(perf.replay(path), rows)
        rows[1].update(elapsed_us=2000000, busy_us=500000, spi_us=5000, shows=2)
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            perf.report(rows)
        self.assertIn("busy 25.00%", output.getvalue())
        self.assertIn("2500.00", output.getvalue())

    def test_reject(self):
        with self.assertRaisesRegex(ValueError, "overwritten"):
            self.simulated(torn=True)
        with self.assertRaisesRegex(ValueError, "mismatch"):
            self.simulated(mismatch=True)
        row = list(self.simulated()[0].values())
        for bad in [[], [row, row], [row[:-1]], [row[:3] + [1000001] + row[4:]]]:
            with self.assertRaises(ValueError):
                perf.validate(bad)


if __name__ == "__main__":
    unittest.main()
