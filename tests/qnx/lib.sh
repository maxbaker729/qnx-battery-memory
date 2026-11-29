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
# QNX's sshd keeps a session open until every program it started exits, so
# the start command runs in the background here and the test goes on.
start_bg() {
  "$QNX" sh "sh /tmp/bm/start.sh --cell /tmp/bm/$(basename "$CSV") --speed $SPEED --background $*" >/dev/null 2>&1 &
  START_PID=$!
  sleep 3   # guard, recorder and learner up, feed started
}
stop_run() { LOGS=$("$QNX" sh "sh /tmp/bm/stop.sh"); wait "$START_PID" 2>/dev/null; echo "$LOGS"; }
stat_json() { "$QNX" sh "/tmp/bm/bmstat"; }
# readings sent: the guard answers every one, and its count survives a full
# disk (a log line written while the disk is full is lost)
sent() { json "$(stat_json)" 'd["guard"]["n"]'; }
count() { "$QNX" sh "/tmp/bm/bmstat --count /tmp/bm/battery.db"; }
json() { python3 -c "import json,sys; d=json.loads(sys.argv[1]); print(eval(sys.argv[2]))" "$1" "$2"; }

FAILS=0
check() {  # check "description" test-expression...
  local what="$1"; shift
  if "$@"; then echo "  ok   $what"; else echo "  FAIL $what"; FAILS=$((FAILS + 1)); fi
}
finish() { [[ $FAILS == 0 ]] && echo "PASS $1" || echo "FAIL $1 ($FAILS checks)"; exit $FAILS; }
