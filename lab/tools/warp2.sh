#!/bin/bash
# warp2.sh <level> [star]: every console to the level; A pressed only on a console
# with no player yet (the star select): none lands in the level as a jump. E=n: entrance n (default 0)
H=localhost:${P:-8100}; L=$1; S=${2:-0}
# entrance 0 of DDD (18) lands on the whirlpool and of the Tower of the Wing Cap (31) falls past the tower:
# an idle player leaves the course in seconds (retail); 4 / 1 are entries a player stays at.
# Lethal Lava Land's entrance 0 faces a sign: an A for the star select that comes after the
# player is in reads it, and no session forms while a player reads (14: entrance 1 instead)
[ -z "$E" ] && case $L in 14) E=1;; 18) E=4;; 31) E=1;; esac
curl -s -d '' -m 4 -XPOST "$H/api/lab?all=1&cmd=1&arg=$(( L | ${E:-0}<<8 | (S+1)<<16 ))" >/dev/null
sleep 3
for k in $(seq 1 16); do
  todo=$(curl -s -m 4 $H/api/state | python3 -c "
import json,sys; I=json.load(sys.stdin)['inst']
print(' '.join(str(x['i']) for x in I if not (x.get('pl') and x['pl'][0]['on'] and x.get('level')==$L)))")
  [ -z "$todo" ] && break
  for i in $todo; do curl -s -d '' -m 3 -XPOST "$H/api/press?i=$i&keys=A&frames=4" >/dev/null; done
  sleep 1.5
done
# the courtyard (3) loaded this way opens on the pause menu (save / continue): Continue tapped
if [ "$L" = 3 ]; then for k in 1 2 3 4 5; do sleep 3; todo=$(curl -s -m 4 $H/api/state | python3 -c "
import json,sys; I=json.load(sys.stdin)['inst']
print('' if all(x.get('phase')==1 for x in I) else ' '.join(str(x['i']) for x in I))"); [ -z "$todo" ] && break
  for i in $todo; do curl -s -d '' -m 3 -XPOST "$H/api/press?i=$i&tx=128&ty=135&frames=4" >/dev/null; done; done; fi
