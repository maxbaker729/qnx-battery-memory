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


class ConvertTransients(unittest.TestCase):
    """Lab artefacts in NASA's data (see data/README.md, "Cleaning")."""

    def setUp(self):
        self.out = tempfile.NamedTemporaryFile(suffix=".csv", delete=False).name
        self.result = convert(os.path.join(FIX, "transients.json"), self.out)
        self.rows = read_rows(self.out)

    def tearDown(self):
        os.unlink(self.out)

    def test_glitches_and_charger_spikes_dropped(self):
        # dropped: the -4.48 A spike when the charger connects, 8.39 V, 0.003 V
        self.assertEqual(self.result, {"rows": 6, "dropped": 3})
        self.assertEqual([int(r["t_ms"]) for r in self.rows],
                         [20000, 40000, 50000, 3600000, 3610000, 3620000])

    def test_small_wrong_way_current_is_rest(self):
        self.assertEqual([r["phase"] for r in self.rows],
                         ["charge", "rest", "charge", "discharge", "rest", "discharge"])

    def test_deep_discharge_voltage_kept(self):
        # NASA drained some cells to 2.0 V; 1.9 V under load is real
        self.assertAlmostEqual(float(self.rows[-1]["volts"]), 1.9)

    def test_reasons_on_stderr(self):
        proc = subprocess.run(
            [sys.executable, TOOL, os.path.join(FIX, "transients.json"), self.out],
            capture_output=True, text=True)
        self.assertIn("6 rows, 3 dropped", proc.stderr)
        self.assertIn("implausible volts 2", proc.stderr)
        self.assertIn("charger spike 1", proc.stderr)


class ConvertMissingCharge(unittest.TestCase):
    def test_discharge_after_discharge_starts_a_cycle(self):
        # NASA B0005 cycle 91: two discharges with no charge between, so a
        # charge is missing from the log. Each discharge gets its own cycle.
        out = tempfile.NamedTemporaryFile(suffix=".csv", delete=False).name
        try:
            convert(os.path.join(FIX, "missing_charge.json"), out)
            self.assertEqual([r["cycle"] for r in read_rows(out)], ["1", "1", "2", "3"])
        finally:
            os.unlink(out)


try:
    import numpy as np
    from scipy.io import savemat
except ImportError:  # the system python has no scipy; .venv does
    savemat = None


@unittest.skipIf(savemat is None, "needs scipy (.venv/bin/python)")
class LoadMat(unittest.TestCase):
    def test_load_mat_scalar_field(self):
        # NASA stores each discharge's Capacity as one number, not a list.
        op = {"type": "discharge", "ambient_temperature": 24,
              "time": np.array([2008, 4, 2, 15, 0, 0.0]),
              "data": {"Time": np.array([0.0, 10.0]),
                       "Voltage_measured": np.array([4.1, 3.9]),
                       "Current_measured": np.array([-2.0, -2.0]),
                       "Temperature_measured": np.array([26.0, 30.0]),
                       "Capacity": 1.85}}
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "B9999.mat")
            # two operations, so scipy keeps the list (one would be squeezed too)
            charge = dict(op, type="charge", time=np.array([2008, 4, 2, 13, 0, 0.0]),
                          data={k: v for k, v in op["data"].items() if k != "Capacity"})
            charge["data"]["Current_measured"] = np.array([1.5, 1.5])
            savemat(src, {"B9999": {"cycle": np.array([charge, op], dtype=object)}})
            out = os.path.join(d, "out.csv")
            self.assertEqual(convert(src, out), {"rows": 4, "dropped": 0})

    def test_load_mat_single_operation(self):
        op = {"type": "charge", "time": np.array([2008, 4, 2, 13, 0, 0.0]),
              "data": {"Time": np.array([0.0, 10.0]),
                       "Voltage_measured": np.array([3.9, 4.0]),
                       "Current_measured": np.array([1.5, 1.5]),
                       "Temperature_measured": np.array([24.0, 25.0])}}
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "B9998.mat")
            savemat(src, {"B9998": {"cycle": np.array([op], dtype=object)}})
            out = os.path.join(d, "out.csv")
            self.assertEqual(convert(src, out), {"rows": 2, "dropped": 0})


if __name__ == "__main__":
    unittest.main()
