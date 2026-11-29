#!/usr/bin/env bash
# Task 11: the driver screen answers on the Mac's localhost:8080 while the
# pipeline runs, with every key the page needs.
set -uo pipefail
source "$(dirname "$0")/lib.sh"
setup
"$QNX" push "$ROOT/build/qnx/dashd" >/dev/null
start_bg
"$QNX" sh "cd /tmp/bm && slay -f dashd >/dev/null 2>&1; nohup ./dashd </dev/null > dashd.log 2>&1 &"
sleep 8
page=$(curl -s --max-time 5 http://localhost:8080/)
api=$(curl -s --max-time 5 http://localhost:8080/api/state)
stop_run >/dev/null
"$QNX" sh "slay -f dashd >/dev/null 2>&1; true"
echo "$api" | head -c 400; echo
check "page served" grep -q '<title>' <<<"$page"
check "state is JSON with every key" python3 -c '
import json, sys
d = json.loads(sys.argv[1])
need = ["health_pct", "months_to_eol", "status", "reason", "cycles_seen", "latest", "guard", "ring_drops", "history"]
missing = [k for k in need if k not in d]
assert not missing, missing
assert d["status"] in ("LEARNING", "OK", "DRIFT"), d["status"]
assert {"volts", "amps", "temp_c"} <= set(d["latest"]), d["latest"]
assert {"n", "misses", "max_us"} <= set(d["guard"]), d["guard"]
' "$api"
finish "driver screen"
