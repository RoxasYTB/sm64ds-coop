#!/bin/sh
# lobbyds.sh [port]: tools/lobby.sh with its waits in DS time (the slowest console's emulated frames,
# /api/state inst[].frames: the game's own vbl is 0 on a guest before its session),
# not wall-clock: a loaded PC slows the consoles, the taps still land at the same DS moments
H=localhost:${1:-8100}
st() { curl -s -m 5 $H/api/state; }
press() { curl -s -m 5 -d '' -XPOST "$H/api/press?i=$1&tx=$2&ty=$3&frames=4" >/dev/null; }
vmin() { st | python3 -c "import json,sys; d=json.load(sys.stdin); print(min(i.get('frames',0) for i in d['inst']))" 2>/dev/null || echo -1; }
# dsw S: wait S seconds of DS time (60 vblanks each), at most 20*S s of wall time
dsw() { t0=$(vmin); w=0; while [ "$t0" -lt 0 ] && [ $w -lt 40 ]; do sleep 0.5; t0=$(vmin); w=$((w+1)); done
  goal=$((t0 + $1 * 60)); lim=$(( $(date +%s) + 20 * $1 ))
  while [ "$(vmin)" -lt $goal ] && [ $(date +%s) -lt $lim ]; do sleep 0.5; done; }
dsw 13
press 0 62 163; dsw 3
press 0 55 66; dsw 3
for i in 1 2 3; do press $i 192 163; done
dsw 9
press 0 128 166
dsw 25
out() { st | python3 -c "import json,sys; d=json.load(sys.stdin); print(' '.join(str(i['i']) for i in d['inst'] if not (i.get('pl') and i['pl'][0]['on'])))" 2>/dev/null; }
for k in 1 2 3 4; do
  for i in $(out); do press $i 192 163; done
  dsw 15
done
for k in 1 2; do
  o=$(out); [ -z "$o" ] && break
  for i in $o; do curl -s -m 5 -d '' -XPOST "$H/api/reset?i=$i" >/dev/null; done
  dsw 14
  for i in $o; do press $i 192 163; done
  dsw 25
done
st | python3 -c "import json,sys; d=json.load(sys.stdin); print([(i['i'],i.get('level'),i.get('phase'),i.get('nm')) for i in d['inst']])"
