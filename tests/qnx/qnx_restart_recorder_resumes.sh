#!/usr/bin/env bash
# Restart the recorder mid-run: no reading stored twice, none lost (the
# downtime is shorter than the ring holds), every cycle present.
set -uo pipefail
source "$(dirname "$0")/lib.sh"
setup
start_bg
sleep 6
# nohup and </dev/null so the ssh session does not wait for the new recorder
# only the recorder goes in the background ("cd && x &" would background a
# shell that keeps the ssh session open)
mid_run=$("$QNX" sh "[ -f /tmp/bm/feed.done ] && echo no || echo yes")
"$QNX" sh "slay -f recorder; sleep 1; cd /tmp/bm; nohup ./recorder --db /tmp/bm/battery.db </dev/null > recorder2.log 2>&1 &"
stop_run
s=$(stat_json)
check "the restarted recorder stored the rest" [ "$(grep -cE '^recorder: stored [1-9]' <<<"$LOGS")" = 2 ]
check "no reading stored twice or lost ($(count) of $(sent))" [ "$(count)" = "$(sent)" ]
check "every cycle stored" [ "$("$QNX" sh "/tmp/bm/bmstat --max-cycle /tmp/bm/battery.db")" = "$LAST" ]
check "guard missed no deadline" [ "$(json "$s" 'd["guard"]["misses"]')" = 0 ]
check "fault injected while the replay was running" [ "$mid_run" = yes ]
finish "restart the recorder, it resumes"
