#!/usr/bin/env bash
# Task 8: the whole pipeline on the QNX guest, at normal load.
# Replays the first CYCLES cycles of a cell and checks that every cycle was
# stored, no reading was dropped, and the guard missed no deadline.
#   tests/qnx/test_pipeline.sh [cell] [cycles] [speed]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
CELL="${1:-B0005}"; CYCLES="${2:-25}"; SPEED="${3:-20000}"
QNX="$ROOT/tools/qnx.sh"

"$QNX" build
csv="$ROOT/build/qnx/${CELL}-${CYCLES}.csv"
awk -F, -v n="$CYCLES" 'NR == 1 || $2 <= n' "$ROOT/data/cells/$CELL.csv" > "$csv"
last=$(tail -1 "$csv" | cut -d, -f2)

"$QNX" push "$ROOT"/build/qnx/{guard,feed,recorder,learner,bmstat} "$ROOT/tools/start.sh" "$csv"
"$QNX" sh "sh /tmp/bm/start.sh --cell /tmp/bm/$(basename "$csv") --speed $SPEED"

stored=$("$QNX" sh "/tmp/bm/bmstat --max-cycle /tmp/bm/battery.db")
stats=$("$QNX" sh "/tmp/bm/bmstat")
echo "$stats"
fail=0
[[ "$stored" == "$last" ]] || { echo "FAIL stored max cycle $stored, CSV ends at $last"; fail=1; }
python3 - "$stats" <<'PY' || fail=1
import json, sys
s = json.loads(sys.argv[1])
ok = True
for key, want in (("ring_drops", 0), ("misses", 0)):
    got = s["guard"][key] if key == "misses" else s[key]
    if got != want:
        print(f"FAIL {key} = {got}, expected {want}"); ok = False
if s["guard"]["n"] == 0:
    print("FAIL guard saw no readings"); ok = False
sys.exit(0 if ok else 1)
PY
[[ $fail == 0 ]] && echo "PASS pipeline: $last cycles stored, no drops, no missed deadlines"
exit $fail
