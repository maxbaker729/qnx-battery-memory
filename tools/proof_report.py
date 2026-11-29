#!/usr/bin/env python3
"""Render the overload proof's two runs into docs/PROOF.md.

    python3 tools/proof_report.py output/proof-protected.json \
        output/proof-unprotected.json > docs/PROOF.md

Each JSON comes from tools/proof.sh: the guard's own timing for one run.
"""
import json
import sys

LABEL = "relative, QEMU TCG, not hardware"


def load(path):
    with open(path) as f:
        return json.load(f)


def bucket_range(b):
    """Reaction times in histogram bucket b, in microseconds."""
    lo = 0 if b == 0 else 1 << (b - 1)
    return lo, (1 << b) - 1


def histogram(run, width=40):
    hist = run["hist"]
    used = [b for b, n in enumerate(hist) if n]
    if not used:
        return "(no readings)"
    top = max(hist)
    lines = []
    for b in range(used[0], used[-1] + 1):
        lo, hi = bucket_range(b)
        bar = "#" * max(1 if hist[b] else 0, round(width * hist[b] / top))
        late = "  <- late" if lo > 5000 else ""
        lines.append(f"{lo:>7,}-{hi:<7,} us | {bar} {hist[b]:,}{late}")
    return "\n".join(lines)


def row(name, run):
    rate = 100.0 * run["misses"] / run["n"] if run["n"] else 0.0
    return (f"| {name} | {run['guard_prio']} | {run['n']:,} | {run['misses']:,} "
            f"| {rate:.2f}% | {run['p99_us']:,} | {run['max_us']:,} |")


def render(protected_path, unprotected_path):
    p, u = load(protected_path), load(unprotected_path)
    return f"""# The overload proof

Timing is **{LABEL}**: QEMU emulates the CPU in software on a Mac, so the
numbers show how the two runs compare under the same load, not what a real
car computer would measure.

## What was run

The same build twice, on one emulated CPU (`-smp 1`), replaying battery
data at {p['speed']}x for {p['seconds']} s while the learner ran its
{p['learner_load']} analysis (the whole battery history re-analysed every
round). The guard must react to every reading within 5,000 us.

- **Protected:** the guard at priority {p['guard_prio']}, above the learner
  (priority 8). QNX runs the guard the moment a reading arrives.
- **Unprotected:** the guard started at priority {u['guard_prio']}, the same
  as the learner. This is a **deliberate comparison**, made by changing one
  number; it is not a failure that happened by itself. It shows what the
  priority buys.

## Results

| run | guard priority | readings | missed deadlines | miss rate | 99% react within (us)* | worst (us) |
|---|---|---|---|---|---|---|
{row("Protected", p)}
{row("Unprotected", u)}

## Reaction times

Protected:

```
{histogram(p)}
```

Unprotected:

```
{histogram(u)}
```

Buckets double in width; "late" marks buckets past the 5,000 us deadline.
\* The top of the histogram bucket that holds the 99th percentile.
"""


def main(argv):
    if len(argv) != 3:
        print(__doc__.splitlines()[2].strip(), file=sys.stderr)
        return 2
    sys.stdout.write(render(argv[1], argv[2]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
