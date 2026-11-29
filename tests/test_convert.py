"""Tests for tools/convert_dataset.py (plan Task 2).

Fixtures are JSON in the same shape the .mat loader returns, so these
tests need only the Python standard library.
"""
import csv
import os
import subprocess
import sys
import tempfile
import unittest

from tools.convert_dataset import HEADER, convert

HERE = os.path.dirname(os.path.abspath(__file__))
FIX = os.path.join(HERE, "fixtures")
TOOL = os.path.join(HERE, "..", "tools", "convert_dataset.py")


def read_rows(path):
    with open(path, newline="") as f:
        return list(csv.DictReader(f))


class ConvertBasic(unittest.TestCase):
    def setUp(self):
        self.out = tempfile.NamedTemporaryFile(suffix=".csv", delete=False).name
        self.result = convert(os.path.join(FIX, "two_cycles.json"), self.out)
        self.rows = read_rows(self.out)

    def tearDown(self):
        os.unlink(self.out)

    def test_convert_basic(self):
        self.assertEqual(self.result, {"rows": 8, "dropped": 0})
        with open(self.out) as f:
            self.assertEqual(f.readline().strip(), ",".join(HEADER))

    def test_cycle_counts_each_charge(self):
        self.assertEqual([r["cycle"] for r in self.rows], ["1"] * 5 + ["2"] * 3)

    def test_phases_and_rest(self):
        # 0.005 A at the end of a charge is the battery at rest
        self.assertEqual([r["phase"] for r in self.rows],
                         ["charge", "charge", "rest", "discharge", "discharge",
                          "charge", "charge", "discharge"])

    def test_amps_negative_on_discharge(self):
        for r in self.rows:
            if r["phase"] == "discharge":
                self.assertLess(float(r["amps"]), 0)

    def test_time_runs_from_zero_across_operations(self):
        # discharge starts 1 h 51 min 43 s after the first charge
        self.assertEqual([int(r["t_ms"]) for r in self.rows],
                         [0, 10000, 20000, 6703000, 6713000,
                          13903000, 13913000, 21103000])

    def test_values_carried_through(self):
        r = self.rows[4]
        self.assertAlmostEqual(float(r["volts"]), 3.9)
        self.assertAlmostEqual(float(r["amps"]), -2.0)
        self.assertAlmostEqual(float(r["temp_c"]), 30.0)


class ConvertBadRows(unittest.TestCase):
    def setUp(self):
        self.out = tempfile.NamedTemporaryFile(suffix=".csv", delete=False).name

    def tearDown(self):
        os.unlink(self.out)

    def test_convert_bad_rows(self):
        # NaN (1), out-of-order time (1), an operation missing its
        # temperature column (2 samples): 4 dropped. The 6-hour gap is kept.
        result = convert(os.path.join(FIX, "bad_rows.json"), self.out)
        self.assertEqual(result, {"rows": 5, "dropped": 4})
        times = [int(r["t_ms"]) for r in read_rows(self.out)]
        self.assertEqual(times, [0, 20000, 30000, 21600000, 21610000])

    def test_dropped_count_on_stderr(self):
        proc = subprocess.run(
            [sys.executable, TOOL, os.path.join(FIX, "bad_rows.json"), self.out],
            capture_output=True, text=True)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn("5 rows, 4 dropped", proc.stderr)


if __name__ == "__main__":
    unittest.main()
