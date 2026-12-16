#!/bin/bash
# dsweep.sh N levels...: per level (lab running, session of N consoles): warp, the session formed,
# then the "DS réelle" counters over the whole stay (from the warp: arrival, session start, transfer)
# and over the next WIN (300) game frames standing; crash check. One line per level.
SP=$(cd $(dirname $0) && pwd); H=localhost:${P:-8100}; N=$1; shift; WIN=${WIN:-300}
for L in "$@"; do
  curl -s -XPOST -d '' "$H/api/ds/reset" >/dev/null
  bash $SP/warp2.sh $L
  t0=$SECONDS; st=wait
  while [ $((SECONDS-t0)) -lt 90 ]; do
    st=$(curl -s -m 4 "$H/api/state" | python3 -c "
import json,sys; I=json.load(sys.stdin)['inst']
c=[x['i'] for x in I if x.get('crash')]
print('CRASH' if c else ('OK' if all(x.get('level')==$L and x.get('phase')==1 and x.get('nm')==$N-1 for x in I) else 'wait'))" 2>/dev/null)
    case "$st" in OK|CRASH) break;; esac; sleep 2
  done
  sleep 3
  curl -s -m 4 $H/api/ds > $SP/dsw_arr$P.json
  curl -s -XPOST -d '' "$H/api/ds/reset?win=$WIN" >/dev/null
  t1=$SECONDS
  until [ $((SECONDS-t1)) -gt 120 ] || curl -s -m 4 $H/api/ds | python3 -c "
import json,sys; I=json.load(sys.stdin)['inst']; sys.exit(0 if all(x['all']['fr']>=$WIN for x in I) else 1)"; do sleep 2; done
  curl -s -m 4 $H/api/ds > $SP/dsw_run$P.json
  python3 - "$L" "$st" $SP/dsw_arr$P.json $SP/dsw_run$P.json <<'PY'
import json,sys
L,st,fa,fr=sys.argv[1:5]
A=json.load(open(fa)); R=json.load(open(fr))
def s(a):
    if not a['fr']: return None
    return dict(fps=a['fr']*59.8261/a['vb'], cpu=a['busy']*a['vb']/(2*a['fr'])*100, w=a['worst']/10, lc=a['lostCpu'], lw=a['lost']-a['lostCpu'], h=a['holdN'], hm=a['holdMs'], d=a['div'])
ar=[s(x['all']) for x in A['inst']]; rr=[s(x['all']) for x in R['inst']]
f=lambda xs,k,fmt: '/'.join(fmt % x[k] if x else '-' for x in xs)
print('L%-2s %-5s | stand: fps %s cpu %s worst %s holds %s div %s | arrival: worst %s lostCpu %s lostWait %s holds %s div %s' % (L, st,
  f(rr,'fps','%.2f'), f(rr,'cpu','%.0f'), f(rr,'w','%.0f'), f(rr,'h','%d'), f(rr,'d','%d'),
  f(ar,'w','%.0f'), f(ar,'lc','%d'), f(ar,'lw','%d'), f(ar,'h','%d'), f(ar,'d','%d')))
PY
  [ "$st" = wait ] && curl -s -m 4 $H/api/state | python3 -c "import json,sys; print('   ', [(x['i'],x.get('level'),x.get('star'),x.get('phase'),x.get('nm')) for x in json.load(sys.stdin)['inst']])"
  [ -n "$DUMPS" ] && bash $SP/lastdump.sh "L$L"
  if [ "$st" = CRASH ]; then curl -s -m 4 $H/api/state | python3 -c "import json,sys; print([x.get('crash') for x in json.load(sys.stdin)['inst']])"; fi
done
echo DONE
