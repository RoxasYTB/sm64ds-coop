#!/bin/bash
# warp2.sh <level> [star]: every console to the level; A pressed only on a console
# with no player yet (the star select): none lands in the level as a jump
H=localhost:${P:-8100}; L=$1; S=${2:-0}
curl -s -d '' -m 4 -XPOST "$H/api/lab?all=1&cmd=1&arg=$(( L | (S+1)<<16 ))" >/dev/null
sleep 3
for k in $(seq 1 16); do
  todo=$(curl -s -m 4 $H/api/state | python3 -c "
import json,sys; I=json.load(sys.stdin)['inst']
print(' '.join(str(x['i']) for x in I if not (x.get('pl') and x['pl'][0]['on'] and x.get('level')==$L)))")
  [ -z "$todo" ] && break
  for i in $todo; do curl -s -d '' -m 3 -XPOST "$H/api/press?i=$i&keys=A&frames=4" >/dev/null; done
  sleep 1.5
done
