#!/usr/bin/env bash
# Native-sync fuzz: random inputs on both consoles for N rounds; reports desyncs.
N=92; P=/home/yohan/Projets/sm64ds-coop/test/par/s$N; T=/home/yohan/Projets/sm64ds-coop/tools; export BOXN=$N
$T/nativetest.sh $1 2 0 >/dev/null
K=(Up Up Up Down Left Right x x z a Up Left Right)
for i in $(seq ${2:-40}); do
  for c in h g; do
    $T/melonbox.sh key $c ${K[$((RANDOM % ${#K[@]}))]} 0.$((RANDOM % 9 + 1)) &
  done; wait
done
sleep 2; $T/melonbox.sh shot ${3:-$P}/fuzz.png
echo "desync: $(grep -ac '^COOP [01] [0-9]* 20 ' $P/log)  frames: $(grep -a '^COOP [01] [0-9]* 23 ' $P/log | tail -1)"
grep -a "^COOP [01] [0-9]* 2[0-2] \|abort" $P/log | head -6
