#!/usr/bin/env bash
# Parallel coop-pair tests: one Xvfb+xfwm4+melonDS (host+guest instances) per ROM
# on displays :90.. ; runs the Host/Join flow, waits, reports OK/CRASH/HANG.
#   PT_LABEL=x parpair.sh WAIT rom1 rom2 ...
set -u; W=$1; shift; T=/home/yohan/Projets/sm64ds-coop/tools; P=/home/yohan/Projets/sm64ds-coop/test/par
i=0
for rom in "$@"; do n=$((90+i)); mkdir -p $P/s$n
  echo "${PT_LABEL:-test} #$((i+1)) $(basename $rom)" > $P/s$n/label; echo "…" > $P/s$n/result
  (BOXN=$n $T/melonbox.sh start $rom; BOXN=$n $T/melonbox.sh flow) >/dev/null 2>&1 &
  i=$((i+1)); sleep 3; done
wait; sleep $W; i=0
for rom in "$@"; do n=$((90+i)); L=$P/s$n/log
  if grep -aq abort $L; then r=CRASH; elif grep -aq "^COOP 1 [0-9]* 14" $L; then r=OK; else r=HANG; fi
  echo "$r $rom"; echo $r > $P/s$n/result; BOXN=$n $T/melonbox.sh stop; pkill -f "xfwm4 --compositor=off --display=:$n\b"; pkill -f "^Xvfb :$n "; i=$((i+1)); done
