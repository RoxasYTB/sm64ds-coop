#!/bin/sh
# Coop Lab: a fresh 4-console co-op session (P1 hosts, the others join), by the API.
# usage: tools/lobby.sh [port]   (the server must be running with --boot)
H=localhost:${1:-8100}
st() { curl -s $H/api/state; }
press() { curl -s -d '' -XPOST "$H/api/press?i=$1&tx=$2&ty=$3&frames=4" >/dev/null; }
sleep 13
press 0 62 163; sleep 3
press 0 55 66; sleep 3
for i in 1 2 3; do press $i 192 163; done
sleep 9
press 0 128 166
sleep 25
# a console still on the title (slow to boot): JOIN again, it comes in on its own
for k in 1 2 3 4; do
  for i in $(st | python3 -c "import json,sys; d=json.load(sys.stdin); print(' '.join(str(i['i']) for i in d['inst'] if not (i.get('pl') and i['pl'][0]['on'])))"); do
    press $i 192 163
  done
  sleep 15
done
# still out (stuck at "Loading game data"): that console started again, then JOIN
out() { st | python3 -c "import json,sys; d=json.load(sys.stdin); print(' '.join(str(i['i']) for i in d['inst'] if not (i.get('pl') and i['pl'][0]['on'])))"; }
for k in 1 2; do
  o=$(out); [ -z "$o" ] && break
  for i in $o; do curl -s -d '' -XPOST "$H/api/reset?i=$i" >/dev/null; done
  sleep 14
  for i in $o; do press $i 192 163; done
  sleep 25
done
st | python3 -c "import json,sys; d=json.load(sys.stdin); print([(i['i'],i.get('level'),i.get('phase'),i.get('nm')) for i in d['inst']])"
