"""Replay the physical VCF mapping captures without touching the Pico."""
import contextlib
import csv
import io
import json
from pathlib import Path
import sys
import unittest

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "firmware/pico2"))
import vcf_map
import midi_debug

directory = root / "docs/pico-vcf-map"


class VcfMapTest(unittest.TestCase):
    def test_measured_table(self):
        with (directory / "vcf-display.csv").open() as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual([int(row["raw_midi"]) for row in rows], list(range(128)))
        for address, (name, _) in vcf_map.PARAMETERS.items():
            record = json.loads((directory / (name + ".json")).read_text())
            self.assertEqual(record["address"], address)
            with contextlib.redirect_stdout(io.StringIO()):
                table = vcf_map.decode(record)
            self.assertEqual(table, [int(row[name]) for row in rows])
            self.assertEqual(tuple(table), midi_debug.VCF_DISPLAY)

    def test_missing_reading(self):
        record = json.loads((directory / "cutoff.json").read_text())
        # Keep event numbers intact but replace an echo with an unrelated frame.
        event = next(e for e in record["events"] if e[2] == "RX")
        event[3] = "F0 7D 01 F7"
        with self.assertRaisesRegex(ValueError, "missing replies"):
            vcf_map.decode(record)

    def test_wrong_tone(self):
        record = json.loads((directory / "cutoff.json").read_text())
        event = next(e for e in record["events"] if e[2] == "TX")
        event[3] = event[3].replace("20 01 22", "20 02 22")
        with self.assertRaisesRegex(ValueError, "Unexpected TX"):
            vcf_map.decode(record)


if __name__ == "__main__":
    unittest.main()
