#!/bin/bash
# wlab.sh NAME N PORT ROM: start the lab binary bin/cooplab-NAME (its own copy: no other
# script's pgrep matches it) with N consoles on PORT (WebSocket PORT+1), run dir run-NAME,
# then the lobby; prints the server's PID first (kill that PID only).
cd "$(dirname "$0")/.."
NAME=$1 N=$2 PORT=$3 ROM=$4
if curl -s -m 2 localhost:$PORT/api/state >/dev/null; then echo "port $PORT busy: a lab runs there" >&2; exit 1; fi
rm -f run-$NAME/saves/p*.sav
setsid nohup nice -n 19 ./bin/cooplab-$NAME --rom "$ROM" ${LABSAVE:+--save $LABSAVE} --boot --n $N --port $PORT --ws $((PORT+1)) --run run-$NAME > run-$NAME.out 2>&1 &
echo "PID $!"
until curl -s -m 2 localhost:$PORT/api/state >/dev/null; do sleep 0.5; done
timeout 400 sh tools/lobby.sh $PORT 2>&1 | tail -1
