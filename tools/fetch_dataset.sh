#!/usr/bin/env bash
# Download NASA's battery data and convert each cell to data/cells/<cell>.csv.
#
#   tools/fetch_dataset.sh
#
# The data is not committed (NASA states no licence; see data/README.md),
# so every clone fetches it from NASA's own link. About 210 MB.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
URL="https://phm-datasets.s3.amazonaws.com/NASA/5.+Battery+Data+Set.zip"
RAW="$ROOT/data/raw"
CELLS="$ROOT/data/cells"
PY="$ROOT/.venv/bin/python"

[[ -x "$PY" ]] || { echo "error: run first: python3 -m venv .venv && .venv/bin/pip install scipy" >&2; exit 1; }
mkdir -p "$RAW" "$CELLS"

zip="$RAW/battery-data-set.zip"
[[ -f "$zip" ]] || curl -fL --retry 3 -o "$zip" "$URL"

# The NASA zip holds one zip per test batch; each batch holds B00NN.mat files.
unzip -oq "$zip" -d "$RAW/outer"
find "$RAW/outer" -name '*.zip' -print0 | while IFS= read -r -d '' inner; do
  unzip -oq "$inner" -d "$RAW/mat"
done

find "$RAW/mat" -name 'B00*.mat' | sort | while read -r mat; do
  cell="$(basename "$mat" .mat)"
  "$PY" "$ROOT/tools/convert_dataset.py" "$mat" "$CELLS/$cell.csv"
done
