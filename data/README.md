# Battery data

## Source

NASA Prognostics Center of Excellence (PCoE), **Battery Data Set**:

> B. Saha and K. Goebel (2007). "Battery Data Set", NASA Prognostics Data
> Repository, NASA Ames Research Center, Moffett Field, CA.

- Repository page: <https://www.nasa.gov/intelligent-systems-division/discovery-and-systems-health/pcoe/pcoe-data-set-repository/> (item 5)
- Download: <https://phm-datasets.s3.amazonaws.com/NASA/5.+Battery+Data+Set.zip>
  (209,708,670 bytes, last modified 18 Sep 2022, checked 2026-11-29)
- Catalogue entry: <https://data.nasa.gov/dataset/li-ion-battery-aging-datasets>

Lithium-ion cells rated 2 Ah, run through charge, discharge and
impedance operations until they lost 30% of rated capacity (2 Ah to 1.4 Ah),
NASA's end-of-life mark. Samples at roughly 10 Hz.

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
| `cycle` | 1 at the first charge, +1 at each charge after it |
| `phase` | `charge`, `discharge`, or `rest` (current under 10 mA) |
| `volts` | measured terminal voltage |
| `amps` | measured current, negative while discharging |
| `temp_c` | measured cell temperature, °C |

NASA's rests between operations are not recorded, so `t_ms` jumps across
them. Samples with NaN values, times that go backwards, or a missing column
are dropped and counted; the converter prints the count per cell.

## Cells

To be filled in after the first download: which cells the zip contains,
cycles per cell, and the dropped counts.
