# Shared by the tests/qnx/*.sh scripts (sourced, not run).
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
QNX="$ROOT/tools/qnx.sh"
CELL="${CELL:-B0005}"; CYCLES="${CYCLES:-25}"; SPEED="${SPEED:-20000}"

# Build, cut the cell to CYCLES cycles, copy everything to the guest.
setup() {
  "$QNX" build >/dev/null
  CSV="$ROOT/build/qnx/${CELL}-${CYCLES}.csv"
  awk -F, -v n="$CYCLES" 'NR == 1 || $2 <= n' "$ROOT/data/cells/$CELL.csv" > "$CSV"
  LAST=$(tail -1 "$CSV" | cut -d, -f2)
  "$QNX" sh "rm -f /tmp/bm/*.log"
  "$QNX" push "$ROOT"/build/qnx/{guard,feed,recorder,learner,bmstat} \
    "$ROOT/tools/start.sh" "$ROOT/tools/stop.sh" "$CSV" >/dev/null
}
start_bg() { "$QNX" sh "sh /tmp/bm/start.sh --cell /tmp/bm/$(basename "$CSV") --speed $SPEED --background $*"; }
stop_run() { LOGS=$("$QNX" sh "sh /tmp/bm/stop.sh"); echo "$LOGS"; }
stat_json() { "$QNX" sh "/tmp/bm/bmstat"; }
sent() { echo "$LOGS" | sed -n 's/^feed: sent \([0-9]*\) readings.*/\1/p'; }
count() { "$QNX" sh "/tmp/bm/bmstat --count /tmp/bm/battery.db"; }
json() { python3 -c "import json,sys; d=json.loads(sys.argv[1]); print(eval(sys.argv[2]))" "$1" "$2"; }

FAILS=0
check() {  # check "description" test-expression...
  local what="$1"; shift
  if "$@"; then echo "  ok   $what"; else echo "  FAIL $what"; FAILS=$((FAILS + 1)); fi
}
finish() { [[ $FAILS == 0 ]] && echo "PASS $1" || echo "FAIL $1 ($FAILS checks)"; exit $FAILS; }
