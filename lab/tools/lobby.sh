#!/bin/sh
# Coop Lab: a fresh co-op session (P1 hosts, the others join), by the API.
# usage: tools/lobby.sh [port]   (the server must be running with --boot)
# 1.3.8 rooms: the host starts its game at once (its room A); each guest's
# JOIN shows the rooms ("LOOKING FOR A GROUP..."), A joins the one chosen (A first).
H=localhost:${1:-8100}
st() { curl -s $H/api/state; }
press() { curl -s -d '' -XPOST "$H/api/press?i=$1&tx=$2&ty=$3&frames=4" >/dev/null; }
key() { curl -s -d '' -XPOST "$H/api/press?i=$1&keys=$2&frames=6" >/dev/null; }
n() { st | python3 -c "import json,sys; print(len(json.load(sys.stdin)['inst']))"; }
out() { st | python3 -c "import json,sys; d=json.load(sys.stdin); print(' '.join(str(i['i']) for i in d['inst'] if not (i.get('pl') and i['pl'][0]['on'])))"; }
N=$(n)
sleep 13
press 0 62 163; sleep 3
press 0 55 66; sleep 3
i=1; while [ $i -lt $N ]; do press $i 192 163; i=$((i+1)); done
sleep 22
# one at a time: each walks in, "YOU ARE", then the castle grounds
i=1; while [ $i -lt $N ]; do key $i A; sleep 30; i=$((i+1)); done # (a late join in a running game: ~25 s with the transfer; two at once can fail)
sleep 20
# still out: A again (back on the rooms after a join that never linked), then from the title
for k in 1 2 3; do
  o=$(out); [ -z "$o" ] && break
  for i in $o; do key $i A; sleep 30; done
  sleep 25
done
for k in 1 2; do
  o=$(out); [ -z "$o" ] && break
  for i in $o; do curl -s -d '' -XPOST "$H/api/reset?i=$i" >/dev/null; done
  sleep 14
  for i in $o; do press $i 192 163; done
  sleep 12
  for i in $o; do key $i A; sleep 30; done
  sleep 30
done
st | python3 -c "import json,sys; d=json.load(sys.stdin); print([(i['i'],i.get('level'),i.get('phase'),i.get('nm')) for i in d['inst']])"
