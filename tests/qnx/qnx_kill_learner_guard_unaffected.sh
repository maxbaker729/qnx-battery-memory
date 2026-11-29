#!/usr/bin/env bash
# Kill the learner mid-run: the guard keeps every deadline and keeps running,
# and the recorder still stores every reading.
set -uo pipefail
source "$(dirname "$0")/lib.sh"
setup
start_bg
sleep 6
mid_run=$("$QNX" sh "[ -f /tmp/bm/feed.done ] && echo no || echo yes")
"$QNX" sh "slay -f learner; sleep 2"   # it finishes its current query first
learner_alive=$("$QNX" sh "pidin -f an | grep -c learner || true")
stop_run
s=$(stat_json)
check "learner killed while the replay was running" [ "$mid_run" = yes ]
check "learner gone" [ "$learner_alive" = 0 ]
check "guard ran to the end" grep -q '^guard:' <<<"$LOGS"
check "guard missed no deadline" [ "$(json "$s" 'd["guard"]["misses"]')" = 0 ]
check "every reading stored ($(count) of $(sent))" [ "$(count)" = "$(sent)" ]
finish "kill the learner, guard unaffected"
