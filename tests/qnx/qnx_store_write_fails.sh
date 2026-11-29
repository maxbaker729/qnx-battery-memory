#!/usr/bin/env bash
# Fill the disk mid-run: the recorder's writes fail, it logs and retries;
# the guard is unaffected; once space returns, storing resumes. Every
# reading ends up stored or counted as dropped, none silently lost.
set -uo pipefail
source "$(dirname "$0")/lib.sh"
setup
start_bg
sleep 5
mid_run=$("$QNX" sh "[ -f /tmp/bm/feed.done ] && echo no || echo yes")
# fill every last block (dd stops when the disk is full)
"$QNX" sh "dd if=/dev/zero of=/data/fill bs=1048576 count=100000 >/dev/null 2>&1; df -h /data | tail -1"
sleep 3
"$QNX" sh "rm -f /data/fill"
stop_run
s=$(stat_json)
drops=$(json "$s" 'd["ring_drops"]')
# its final summary (written after space returns) counts the failures
check "recorder saw failed writes and carried on" grep -Eq 'recorder: stored [0-9]+ readings, [1-9][0-9]* failed writes' <<<"$LOGS"
check "guard ran to the end" grep -q '^guard:' <<<"$LOGS"
check "guard missed no deadline" [ "$(json "$s" 'd["guard"]["misses"]')" = 0 ]
check "stored + dropped = sent ($(count) + $drops = $(sent))" [ $(( $(count) + drops )) = "$(sent)" ]
check "fault injected while the replay was running" [ "$mid_run" = yes ]
finish "disk fills, recorder carries on, guard unaffected"
