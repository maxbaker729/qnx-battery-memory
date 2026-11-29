#!/bin/sh
# Runs on the QNX guest: start the Battery Memory pipeline, replay one
# cell through it, then stop (unless --keep).
#   sh /tmp/bm/start.sh --cell FILE [--speed N] [--load normal|heavy]
#                       [--guard-prio N] [--interval-ms N] [--keep]
DIR=/tmp/bm
CELL= SPEED=1000 LOAD=normal GPRIO=50 INTERVAL=500 KEEP=0 BACKEND=sqlite
DB=$DIR/battery.db
while [ $# -gt 0 ]; do
  case "$1" in
    --cell) CELL=$2; shift ;;
    --speed) SPEED=$2; shift ;;
    --load) LOAD=$2; shift ;;
    --guard-prio) GPRIO=$2; shift ;;
    --interval-ms) INTERVAL=$2; shift ;;
    --backend) BACKEND=$2; shift ;;
    --db) DB=$2; shift ;;
    --keep) KEEP=1 ;;
  esac
  shift
done
cd $DIR || exit 1
slay -f guard recorder learner feed dashd >/dev/null 2>&1
rm -f "$DB" "$DB-wal" "$DB-shm"

./guard --prio "$GPRIO" > guard.log 2>&1 & G=$!
sleep 1
./recorder --db "$DB" --backend "$BACKEND" > recorder.log 2>&1 & R=$!
./learner --db "$DB" --backend "$BACKEND" --load "$LOAD" --interval-ms "$INTERVAL" > learner.log 2>&1 & L=$!
sleep 1
./feed --cell "$CELL" --speed "$SPEED"
sleep 3   # let the recorder and the learner catch up
if [ $KEEP = 0 ]; then
  kill $L $R $G
  wait
  cat guard.log recorder.log learner.log
fi
