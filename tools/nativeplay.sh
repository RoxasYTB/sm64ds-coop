#!/usr/bin/env bash
# Native-sync play test: both players walk, jump, turn; then report desyncs/stalls.
N=92; P=/home/yohan/Projets/sm64ds-coop/test/par/s$N; T=/home/yohan/Projets/sm64ds-coop/tools; S=${2:-$P}
tools=$T; export BOXN=$N
$T/nativetest.sh $1 2 0 >/dev/null
k() { $T/melonbox.sh key $1 $2 $3; }
for r in 1 2; do
  k h Right 1.5; k g Left 1.5; k h x 0.1; k g x 0.1; k h Up 2; k g Up 2
  k h x 0.1; sleep 0.2; k h x 0.1; k g Down 1.2; k h Left 1; k g z 0.1; k h z 0.1
done
sleep 3
$T/melonbox.sh shot $S/play.png
grep -a "^COOP [01] [0-9]* 2[0-6] \|abort" $P/log | grep -av " 25 " | tail -20
