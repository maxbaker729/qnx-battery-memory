#!/usr/bin/env python3
"""Turn one NASA battery file into the CSV that `feed` replays.

    python3 tools/convert_dataset.py data/raw/B0005.mat data/cells/B0005.csv

Source: NASA PCoE Battery Data Set (see data/README.md). Each file is a
list of operations (charge, discharge, impedance). Each charge or
discharge holds samples of voltage, current and temperature, timed in
seconds from the start of that operation.

Output columns: t_ms,cycle,phase,volts,amps,temp_c
  t_ms   milliseconds since the cell's first operation, always increasing
  cycle  1 at the first charge, +1 at every charge after it
  phase  charge | discharge | rest (current under REST_AMPS)
  amps   negative while discharging (as NASA records it)

Bad samples are dropped and counted, never fatal: NaN values,
times that go backwards, and operations missing a column. Impedance
operations carry no voltage/current/temperature samples and are skipped.

Reading .mat needs scipy (a one-off venv, see data/README.md). A .json
file of the same shape needs only the standard library; the tests use it.
"""
import csv
import json
import math
import os
import sys
from datetime import datetime, timedelta

HEADER = ["t_ms", "cycle", "phase", "volts", "amps", "temp_c"]
FIELDS = ["Time", "Voltage_measured", "Current_measured", "Temperature_measured"]
# Below this the battery is resting. NASA's charge tapers to 20 mA, so
# 10 mA never mistakes the end of a charge for rest.
REST_AMPS = 0.01


def load(path):
    """Return the operations as a list of {type, time, data} dicts."""
    if path.endswith(".json"):
        with open(path) as f:
            return json.load(f)["cycles"]
    return load_mat(path)


def load_mat(path):
    from scipy.io import loadmat  # only needed for the real NASA files

    name = os.path.splitext(os.path.basename(path))[0]
    mat = loadmat(path, squeeze_me=True, struct_as_record=False)
    ops = []
    for op in mat[name].cycle:
        data = {f: list(getattr(op.data, f)) for f in op.data._fieldnames}
        ops.append({"type": str(op.type), "time": list(op.time), "data": data})
    return ops


def start_of(datevec):
    """MATLAB date vector [Y, M, D, h, m, s.sss] to a datetime."""
    y, mo, d, h, mi, s = datevec
    return datetime(int(y), int(mo), int(d), int(h), int(mi)) + timedelta(seconds=float(s))


def rows_from(ops):
    """Return (rows, dropped) for a list of operations."""
    t0 = None
    cycle = 0
    last_ms = -1
    dropped = 0
    rows = []
    for op in ops:
        kind = op["type"]
        if kind not in ("charge", "discharge"):
            continue
        if kind == "charge":
            cycle += 1
        start = start_of(op["time"])
        if t0 is None:
            t0 = start
        data = op["data"]
        if not all(f in data for f in FIELDS):
            dropped += max(len(v) for v in data.values()) if data else 0
            continue
        offset_ms = (start - t0).total_seconds() * 1000
        for t, v, a, c in zip(*(data[f] for f in FIELDS)):
            if not all(math.isfinite(x) for x in (t, v, a, c)):
                dropped += 1
                continue
            t_ms = round(offset_ms + t * 1000)
            if t_ms <= last_ms:
                dropped += 1
                continue
            last_ms = t_ms
            phase = "rest" if abs(a) < REST_AMPS else kind
            rows.append([t_ms, cycle, phase, f"{v:.4f}", f"{a:.4f}", f"{c:.2f}"])
    return rows, dropped


def convert(src_path, out_path):
    rows, dropped = rows_from(load(src_path))
    with open(out_path, "w", newline="") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(HEADER)
        w.writerows(rows)
    return {"rows": len(rows), "dropped": dropped}


def main(argv):
    if len(argv) != 3:
        print(__doc__.splitlines()[2].strip(), file=sys.stderr)
        return 2
    result = convert(argv[1], argv[2])
    name = os.path.basename(argv[1])
    print(f"{name}: {result['rows']} rows, {result['dropped']} dropped", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
