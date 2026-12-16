#!/bin/bash
# fullsweep.sh rom N out: all 40 levels in two halves, a fresh lab each (no game over carried)
S=$(cd $(dirname $0) && pwd); ROM=$1; N=$2; OUT=$3; : > $OUT
for half in "$(seq -s' ' 1 20)" "$(seq -s' ' 21 40)"; do
  LABROM=$ROM NCON=$N bash $S/labup.sh /home/yohan/Projets/cooplab/bin/cooplab-hw6 X=1 > /dev/null 2>&1
  WIN=300 timeout 4000 bash $S/dsweep.sh $N $half >> $OUT 2>&1
  for p in $(seq 1 $N); do cp /home/yohan/Projets/cooplab/run/logs/p$p.log $OUT.p$p.$(echo $half | cut -d' ' -f1).log; done
done
echo FIN >> $OUT
