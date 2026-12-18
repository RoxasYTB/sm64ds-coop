#!/bin/bash
# wsweep.sh NAME N PORT ROM OUT [--opt v]... LEVEL[:kinds]...: the warp sweep over levels, a fresh
# lab (tools/wlab.sh) at the start and after each crash/stall (its crash states and logs kept in
# run-NAME/keep.TIME), resumed at the next warp. Results appended to OUT.
cd "$(dirname "$0")/.."
NAME=$1 N=$2 PORT=$3 ROM=$4 OUT=$5; shift 5
OPTS=(); while [[ "${1:-}" == --* ]]; do OPTS+=("$1" "$2"); shift 2; done
start() { [ -n "${LPID:-}" ] && [ "$(ps -p $LPID -o comm=)" = "cooplab-$NAME" ] && kill $LPID && sleep 2
  LPID=$(./tools/wlab.sh $NAME $N $PORT "$ROM" | sed -n 's/^PID //p'); }
start
for LV in "$@"; do
  FROM=0
  while :; do
    python3 tools/warpsweep.py --port $PORT --n $N "${OPTS[@]}" --from $FROM $LV > $OUT.part 2>&1
    cat $OUT.part >> $OUT
    st=$(sed -n 's/^STOPPED L[0-9]* #//p' $OUT.part)
    [ -z "$st" ] && break
    k=run-$NAME/keep.$(date +%H%M%S); mkdir -p $k; cp -r run-$NAME/crash run-$NAME/logs $k/ 2>/dev/null
    echo "   (crash kept in $k)" >> $OUT
    FROM=$((st+1)); start
  done
done
[ -n "${LPID:-}" ] && [ "$(ps -p $LPID -o comm=)" = "cooplab-$NAME" ] && kill $LPID
echo SWEEP-END >> $OUT
