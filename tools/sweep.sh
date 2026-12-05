#!/usr/bin/env bash
# Level sweep on a parallel pair display: sweep.sh N ROM  (ROM built with COOP_SWEEP=1)
N=$1; P=/home/yohan/Projets/sm64ds-coop/test/par/s$N; T=/home/yohan/Projets/sm64ds-coop/tools
mkdir -p $P; echo "sweep 15 niveaux $(basename $2)" > $P/label; echo "…" > $P/result
BOXN=$N $T/melonbox.sh start $2 >/dev/null 2>&1; BOXN=$N $T/melonbox.sh flow >/dev/null 2>&1
for i in $(seq 110); do BOXN=$N $T/melonbox.sh click h 128 330 >/dev/null 2>&1; sleep 4
  grep -aq abort $P/log && break; [ $(grep -ac "^COOP 1 [0-9]* 13 " $P/log) -ge 15 ] && break; done
grep -a "^COOP 1 [0-9]* 13 " $P/log; grep -a abort $P/log | head -3
c=$(grep -ac "^COOP 1 [0-9]* 13 " $P/log); grep -aq abort $P/log && r="CRASH après $c niveaux" || r="$c/15 niveaux"
echo "$r" > $P/result; echo "$r"; BOXN=$N $T/melonbox.sh stop
