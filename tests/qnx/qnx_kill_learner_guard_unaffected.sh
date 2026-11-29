#!/usr/bin/env bash
# Kill the learner mid-run: the guard keeps every deadline and keeps running,
# and the recorder still stores every reading.
set -uo pipefail
source "$(dirname "$0")/lib.sh"
setup
start_bg
sleep 6
"$QNX" sh "slay -f learner"
learner_alive=$("$QNX" sh "pidin -f a -P learner 2>/dev/null | grep -c learner || true")
stop_run
s=$(stat_json)
check "learner was killed" [ "$learner_alive" = 0 ]
check "guard ran to the end" grep -q '^guard:' <<<"$LOGS"
check "guard missed no deadline" [ "$(json "$s" 'd["guard"]["misses"]')" = 0 ]
check "every reading stored ($(count) of $(sent))" [ "$(count)" = "$(sent)" ]
finish "kill the learner, guard unaffected"
