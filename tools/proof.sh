#!/usr/bin/env bash
# The overload proof: does the guard keep its deadline while the learner
# re-analyses the whole battery history non-stop?
#   tools/proof.sh protected|unprotected [seconds] [speed]
# Boots the guest with ONE CPU, builds up 60 cycles of history, then replays
# cycles 61-100 with the learner on --load heavy for `seconds`, and writes
# output/proof-<mode>.json. "unprotected" is the same build with the guard
# started at the learner's priority: a deliberate comparison.
# Timing is relative, QEMU TCG, not hardware.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QNX="$ROOT/tools/qnx.sh"
MODE="${1:?protected or unprotected}"; SECONDS_RUN="${2:-120}"; SPEED="${3:-1000}"
case "$MODE" in protected) GPRIO=50 ;; unprotected) GPRIO=8 ;; *) echo "mode?" >&2; exit 2 ;; esac
mkdir -p "$ROOT/output"

echo "== boot the guest with one CPU"
"$QNX" down >/dev/null 2>&1 || true
QNX_QEMU_SMP=1 QNX_QEMU_MEM=3G "$QNX" up >/dev/null
for i in $(seq 1 60); do "$QNX" sh true 2>/dev/null && break; sleep 2; done
"$QNX" sh "pidin info | head -3"

echo "== build and copy"
"$QNX" build >/dev/null
seed="$ROOT/build/qnx/B0005-seed.csv"; run="$ROOT/build/qnx/B0005-run.csv"
awk -F, 'NR == 1 || $2 <= 60' "$ROOT/data/cells/B0005.csv" > "$seed"
awk -F, 'NR == 1 || ($2 > 60 && $2 <= 100)' "$ROOT/data/cells/B0005.csv" > "$run"
"$QNX" sh "rm -rf /tmp/bm/*"
"$QNX" push "$ROOT"/build/qnx/{guard,feed,recorder,learner,bmstat} \
  "$ROOT/tools/start.sh" "$ROOT/tools/stop.sh" "$seed" "$run" >/dev/null

echo "== build up 60 cycles of history (normal load)"
"$QNX" sh "sh /tmp/bm/start.sh --cell /tmp/bm/B0005-seed.csv --speed 50000 > /dev/null; /tmp/bm/bmstat --count /tmp/bm/battery.db"

echo "== measure: $MODE (guard priority $GPRIO), learner heavy, ${SECONDS_RUN}s at ${SPEED}x"
# in the background: QNX's sshd holds the session until the programs exit
"$QNX" sh "sh /tmp/bm/start.sh --cell /tmp/bm/B0005-run.csv --speed $SPEED --load heavy --interval-ms 0 --guard-prio $GPRIO --keep-db --background" >/dev/null 2>&1 &
sleep $((SECONDS_RUN - 12))
"$QNX" sh "tracelogger -n 0 -s 10 -f /tmp/bm/proof-$MODE.kev >/dev/null 2>&1 || echo 'tracelogger not run'" || true
sleep 2
stats=$("$QNX" sh "/tmp/bm/bmstat")
"$QNX" sh "slay -f feed learner recorder guard >/dev/null 2>&1; true"
scp -q -P "${QNX_SSH_PORT:-2222}" -i "$HOME/.ssh/qnx_qemu_ed25519" \
  -o UserKnownHostsFile="$HOME/qnxprojects/targets/qemu-qnx800-aarch64le/known_hosts" \
  "root@localhost:/tmp/bm/proof-$MODE.kev" "$ROOT/output/" 2>/dev/null || true

python3 - "$stats" "$MODE" "$GPRIO" "$SECONDS_RUN" "$SPEED" > "$ROOT/output/proof-$MODE.json" <<'PY'
import json, sys
s = json.loads(sys.argv[1]); g = s["guard"]
print(json.dumps({"mode": sys.argv[2], "guard_prio": int(sys.argv[3]), "learner_load": "heavy",
                  "seconds": int(sys.argv[4]), "speed": int(sys.argv[5]),
                  "n": g["n"], "misses": g["misses"], "max_us": g["max_us"], "p99_us": g["p99_us"],
                  "hist": g["hist"], "learner_rounds": s["learner"]["rounds"],
                  "learner_round_ms": s["learner"]["query_ms"], "ring_drops": s["ring_drops"]}))
PY
cat "$ROOT/output/proof-$MODE.json"; echo
