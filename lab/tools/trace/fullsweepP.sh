#!/bin/bash
# fullsweepP.sh rom N out: as fullsweep.sh, on the dev lab (port 8200, run-dev)
S=$(cd $(dirname $0) && pwd); ROM=$1; N=$2; OUT=$3; : > $OUT
for half in "$(seq -s' ' 1 20)" "$(seq -s' ' 21 40)"; do
  bash $S/devup.sh $ROM $N > /dev/null 2>&1
  P=8200 WIN=300 timeout 4000 bash $S/dsweepP.sh $N $half >> $OUT 2>&1
  for p in $(seq 1 $N); do cp /home/yohan/Projets/cooplab/run-dev/logs/p$p.log $OUT.p$p.$(echo $half | cut -d' ' -f1).log; done
done
echo FIN >> $OUT
