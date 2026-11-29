# Battery data

## Source

NASA Prognostics Center of Excellence (PCoE), **Battery Data Set**:

> B. Saha and K. Goebel (2007). "Battery Data Set", NASA Prognostics Data
> Repository, NASA Ames Research Center, Moffett Field, CA.

- Repository page: <https://www.nasa.gov/intelligent-systems-division/discovery-and-systems-health/pcoe/pcoe-data-set-repository/> (item 5)
- Download: <https://phm-datasets.s3.amazonaws.com/NASA/5.+Battery+Data+Set.zip>
  (209,708,670 bytes, last modified 18 Sep 2022, checked 2026-11-29)
- Catalogue entry: <https://data.nasa.gov/dataset/li-ion-battery-aging-datasets>

34 lithium-ion cells rated 2 Ah (B0005 to B0056, in 9 test groups), run
through charge, discharge and impedance operations. Charging is always
1.5 A to 4.2 V, then 4.2 V until the current falls to 20 mA. Groups differ
in discharge current (1, 2 or 4 A), cut-off voltage (2.0 to 2.7 V), ambient
temperature (4, 24 or 43–44 °C) and when they stopped: most at 30% fade
(1.4 Ah, NASA's end-of-life mark), some at 20% (1.6 Ah), one group when the
test software crashed. Each group's README is inside the download.

## Licence and how we use it

- NASA's catalogue says "License not specified" and the access level is
  public.
- The repository page asks publications using the data to acknowledge the
  repository and the people who donated the data. The citation above does
  that.
- Because no licence is stated, **this repository does not redistribute
  the data**, raw or converted. `tools/fetch_dataset.sh` downloads it from
  NASA's own link and converts it locally. `data/raw/` and `data/cells/`
  are git-ignored.
- NASA: users employ the data at their own risk, and neither NASA nor the
  donors are liable for systems built with it.

## Getting it

```bash
python3 -m venv .venv && .venv/bin/pip install scipy   # once; reads MATLAB .mat
tools/fetch_dataset.sh                                  # download + convert
```

scipy is used only by this one-off converter, on the Mac. Nothing on QNX
needs it: `feed` reads the CSV.

## Output format

`data/cells/<cell>.csv`, one per battery:

| column | meaning |
|---|---|
| `t_ms` | milliseconds since the cell's first operation; always increasing |
| `cycle` | 1 at the first charge, +1 at each charge after it, and +1 at a discharge that follows a discharge (a charge missing from the log: B0005 cycle 91) |
| `phase` | `charge`, `discharge`, or `rest` (current under 10 mA) |
| `volts` | measured terminal voltage |
| `amps` | measured current, negative while discharging |
| `temp_c` | measured cell temperature, °C |

NASA's rests between operations are not recorded, so `t_ms` jumps across
them.

## Cleaning

The converter drops a sample, and counts it by reason, when:

| reason | what it is | how often (2026-11-29 run) |
|---|---|---|
| charger spike | the first reading as the charger connects: −3.5 to −4.5 A during a charge | one per charge in B0005–B0040, none after |
| implausible volts | outside 1.5–4.5 V: 0.003 V, 4.98 V, 8.39 V on a 4.2 V cell | 5 in each of B0005–7; thousands in B0050 and B0052 |
| nan | a value is missing | 0–59 per cell |
| backwards | time goes backwards or repeats | none in this data |
| missing column | an operation lacks a field | none in this data |

A current the wrong way under 0.1 A is sensor offset and is kept as `rest`.
Readings down to 1.5 V are kept: NASA drained some cells to 2.0 V, and
under load the voltage dips below the cut-off. Without the spike rule the
guard would raise a false over-current alarm at almost every charge.

Checks on the cleaned output (2026-11-29): `t_ms` strictly increases in
every cell, no discharge row has positive current and no charge row negative.
Capacity integrated from our CSV agrees with NASA's own `Capacity` field to
within 0.03 Ah on every discharge of B0005, B0006, B0007 and B0018.

## Cells

**Use these four** (24 °C, 2 A discharge, run to end of life):

| cell | cycles | capacity first → last (NASA, Ah) | discharge cut-off | role |
|---|---|---|---|---|
| B0005 | 170 | 1.86 → 1.33 | 2.7 V | the demo battery |
| B0006 | 170 | 2.04 → 1.19 | 2.5 V | fastest fade |
| B0007 | 170 | 1.89 → 1.43 | 2.2 V | never quite reaches 1.4 Ah: the "healthy" comparison |
| B0018 | 134 | 1.86 → 1.34 | 2.5 V | a second full life |

**Test on all 34** (Task 12). A real car meets every kind of battery, and
results reported on all of them cannot be accused of cherry-picking. Each
kind tests something different:

- **Clean, full life** (B0005, B0006, B0007, B0018, B0042–B0048, B0053–B0056):
  how many cycles before end of life the learner warns.
- **Short or unusual runs** (B0025–B0036, the 43 °C group B0029–B0032):
  the learner must say "still learning" or "can't tell", not guess.
- **Erratic from the start** (B0038–B0041: B0041 starts at 0.06 Ah) and
  **broken** (B0049–B0052: the test software crashed; B0050 and B0052 lose
  15,243 and 69,583 readings to impossible voltages, B0050 has discharges
  with no capacity recorded): in a car this is a faulty sensor, and the
  right answer is to notice it, not to learn from it.

## Guard limits

NASA does not name the cell model, so the guard's defaults
(`limits_default()` in `src/core/guard_logic.c`) come from NASA's test
protocol plus a margin, not from a datasheet:

| limit | value | why |
|---|---|---|
| over-voltage | 4.4 V | NASA charges to 4.2 V |
| under-voltage | 2.0 V | NASA's deepest discharge cut-off |
| over-current | 4.5 A | NASA's highest load is 4 A |
| over-temperature | 60 °C | the usual lithium-ion limit |

Alerts these give on the cleaned data (2026-11-29):

| cell | readings | alerts |
|---|---|---|
| B0005 (the demo) | 591,284 | none |
| B0006, B0018, B0046 | | none |
| B0007 | 591,284 | 24 under-voltage (dips below 2.0 V under load) |
| B0029 (43 °C) | 110,447 | 30 over-temperature, 40 under-voltage |
| B0038 (24/44 °C) | 138,375 | 167 over-temperature (up to 70 °C) |

A real overheating event from B0038 can be shown in the demo after B0005
runs clean. In a real car the battery's own chip makes the first cut-off;
this guard is the car computer's vehicle-level response.
