#!/usr/bin/env bash
# Restart the recorder mid-run: no reading stored twice, none lost (the
# downtime is shorter than the ring holds), every cycle present.
set -uo pipefail
source "$(dirname "$0")/lib.sh"
setup
start_bg
sleep 6
# nohup and </dev/null so the ssh session does not wait for the new recorder
"$QNX" sh "slay -f recorder; sleep 1; cd /tmp/bm && nohup ./recorder --db /tmp/bm/battery.db </dev/null > recorder2.log 2>&1 &"
stop_run
s=$(stat_json)
check "second recorder skipped what was already stored" grep -q 'already stored' <<<"$LOGS"
check "no reading stored twice or lost ($(count) of $(sent))" [ "$(count)" = "$(sent)" ]
check "every cycle stored" [ "$("$QNX" sh "/tmp/bm/bmstat --max-cycle /tmp/bm/battery.db")" = "$LAST" ]
check "guard missed no deadline" [ "$(json "$s" 'd["guard"]["misses"]')" = 0 ]
finish "restart the recorder, it resumes"
