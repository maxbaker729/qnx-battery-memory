#!/usr/bin/env python3
"""Turn one NASA battery file into the CSV that `feed` replays.

    python3 tools/convert_dataset.py data/raw/B0005.mat data/cells/B0005.csv

Source: NASA PCoE Battery Data Set (see data/README.md). Each file is a
list of operations (charge, discharge, impedance). Each charge or
discharge holds samples of voltage, current and temperature, timed in
seconds from the start of that operation.

Output columns: t_ms,cycle,phase,volts,amps,temp_c
  t_ms   milliseconds since the cell's first operation, always increasing
  cycle  1 at the first charge, +1 at every charge after it, and +1 at a
         discharge that follows a discharge (a charge missing from the log)
  phase  charge | discharge | rest (current under REST_AMPS)
  amps   negative while discharging (as NASA records it)

Bad samples are dropped and counted by reason, never fatal:
  nan               a value is missing
  backwards         time goes backwards or repeats
  missing column    the whole operation lacks a field
  implausible volts outside VOLTS_MIN..VOLTS_MAX: sensor glitches
  charger spike     the reading as the charger connects, current the
                    wrong way for the operation (load spike: same on discharge)
Impedance operations carry no voltage/current/temperature samples and are
skipped.

Reading .mat needs scipy (a one-off venv, see data/README.md). A .json
file of the same shape needs only the standard library; the tests use it.
"""
import csv
import json
from collections import Counter
import math
import os
import sys
from datetime import datetime, timedelta

HEADER = ["t_ms", "cycle", "phase", "volts", "amps", "temp_c"]
FIELDS = ["Time", "Voltage_measured", "Current_measured", "Temperature_measured"]
# Below this the battery is resting. NASA's charge tapers to 20 mA, so
# 10 mA never mistakes the end of a charge for rest.
REST_AMPS = 0.01
# A current the wrong way for its operation: under this it is sensor
# offset (rest), over it a switching spike (dropped). NASA's spikes are -3.5 to -4.5 A.
SPIKE_AMPS = 0.1
# NASA drained some cells to 2.0 V and charged to 4.2 V. Readings far
# outside (0.003 V, 8.39 V) are the sensor, not the cell.
VOLTS_MIN = 1.5
VOLTS_MAX = 4.5


def load(path):
    """Return the operations as a list of {type, time, data} dicts."""
    if path.endswith(".json"):
        with open(path) as f:
            return json.load(f)["cycles"]
    return load_mat(path)


def load_mat(path):
    import numpy as np  # only needed for the real NASA files
    from scipy.io import loadmat

    name = os.path.splitext(os.path.basename(path))[0]
    mat = loadmat(path, squeeze_me=True, struct_as_record=False)
    ops = []
    for op in np.atleast_1d(mat[name].cycle):
        # atleast_1d: squeeze_me turns one-value fields (Capacity) into floats
        data = {f: np.atleast_1d(getattr(op.data, f)).tolist() for f in op.data._fieldnames}
        ops.append({"type": str(op.type), "time": list(op.time), "data": data})
    return ops


def start_of(datevec):
    """MATLAB date vector [Y, M, D, h, m, s.sss] to a datetime."""
    y, mo, d, h, mi, s = datevec
    return datetime(int(y), int(mo), int(d), int(h), int(mi)) + timedelta(seconds=float(s))


def classify(kind, volts, amps):
    """Return the phase for a sample, or the reason it is dropped."""
    if not VOLTS_MIN <= volts <= VOLTS_MAX:
        return None, "implausible volts"
    wrong_way = amps < 0 if kind == "charge" else amps > 0
    if wrong_way and abs(amps) > SPIKE_AMPS:
        return None, "charger spike" if kind == "charge" else "load spike"
    if wrong_way or abs(amps) < REST_AMPS:
        return "rest", None
    return kind, None


def rows_from(ops):
    """Return (rows, Counter of dropped samples by reason)."""
    t0 = None
    cycle = 0
    prev_kind = None
    last_ms = -1
    dropped = Counter()
    rows = []
    for op in ops:
        kind = op["type"]
        if kind not in ("charge", "discharge"):
            continue
        if kind == "charge" or prev_kind == "discharge":
            cycle += 1
        prev_kind = kind
        start = start_of(op["time"])
        if t0 is None:
            t0 = start
        data = op["data"]
        if not all(f in data for f in FIELDS):
            dropped["missing column"] += max(len(v) for v in data.values()) if data else 0
            continue
        offset_ms = (start - t0).total_seconds() * 1000
        for t, v, a, c in zip(*(data[f] for f in FIELDS)):
            if not all(math.isfinite(x) for x in (t, v, a, c)):
                dropped["nan"] += 1
                continue
            phase, reason = classify(kind, v, a)
            if reason:
                dropped[reason] += 1
                continue
            t_ms = round(offset_ms + t * 1000)
            if t_ms <= last_ms:
                dropped["backwards"] += 1
                continue
            last_ms = t_ms
            rows.append([t_ms, cycle, phase, f"{v:.4f}", f"{a:.4f}", f"{c:.2f}"])
    return rows, dropped


def convert(src_path, out_path, reasons=None):
    """Write the CSV. If `reasons` (a Counter) is given, add drop reasons to it."""
    rows, dropped = rows_from(load(src_path))
    if reasons is not None:
        reasons.update(dropped)
    with open(out_path, "w", newline="") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(HEADER)
        w.writerows(rows)
    return {"rows": len(rows), "dropped": sum(dropped.values())}


def main(argv):
    if len(argv) != 3:
        print(__doc__.splitlines()[2].strip(), file=sys.stderr)
        return 2
    reasons = Counter()
    result = convert(argv[1], argv[2], reasons)
    name = os.path.basename(argv[1])
    why = ", ".join(f"{k} {n}" for k, n in sorted(reasons.items()))
    print(f"{name}: {result['rows']} rows, {result['dropped']} dropped"
          + (f" ({why})" if why else ""), file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
