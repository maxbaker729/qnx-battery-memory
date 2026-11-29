#!/bin/sh
# Runs on the QNX guest: wait for a --background replay to finish, let the
# recorder and learner catch up, stop everything and print the logs.
cd /tmp/bm || exit 1
i=0
while [ ! -f feed.done ] && [ $i -lt 600 ]; do sleep 1; i=$((i + 1)); done
sleep 3
slay -f learner recorder guard >/dev/null 2>&1
sleep 1
cat feed.log guard.log recorder.log recorder2.log learner.log 2>/dev/null
