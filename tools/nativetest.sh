#!/usr/bin/env bash
# Native-sync pair test: nativetest.sh ROM [seconds]  -> COOP 20-25 lines (desync, stalls)
N=92; P=/home/yohan/Projets/sm64ds-coop/test/par/s$N; T=/home/yohan/Projets/sm64ds-coop/tools
mkdir -p $P; echo "native sync $(basename $1)" > $P/label
BOXN=$N $T/melonbox.sh stop >/dev/null 2>&1; BOXN=$N $T/melonbox.sh start $1 >/dev/null 2>&1; BOXN=$N $T/melonbox.sh flow >/dev/null 2>&1
for i in $(seq 40); do sleep 3; grep -aq "^COOP [01] [0-9]* 21 \|abort" $P/log && break; done
sleep ${2:-25}
grep -a "^COOP [01] [0-9]* 2[0-9] \|abort" $P/log | head -${3:-30}
