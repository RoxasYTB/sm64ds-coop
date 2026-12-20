#!/bin/bash
# detrep.sh K N LV R [BURN]: reproducibility of the "DS réelle" numbers. Lab K (port 8300+10K) on
# test.nds, N consoles, warp to LV, session formed, state saved; then R times: state loaded (paused),
# counters reset (first WIN game frames), the same scripted moves queued on every console, run.
# Run r>=2 with BURN busy loops at nice 19 (a loaded PC; they count in the CPU budget). Each run's /api/ds in $OUTD/det_<tag>_r.json (default run-pK).
# FRESH=1: the lab process started again before each run (state loaded from run-pK/states): the reloads of one
# process could leave a console out of its session after a 2nd/3rd load (L13 4P, L3 2P).
# OFFAT=i@V: console i idles V emulated frames (60 a second) then is powered off, in emulated time
# (the same frame every run; it plays no moves). LEAVE=i@F: console i powered off (/api/reset) once console 1 has F frames in the window: a player leaving
# (the others' numbers to WIN frames; console i's own row is its new boot's).
# PROF=1: run 1 profiled (/api/prof, cycles by address and by actor kind: PROFACT=cur,loop,players, default from the ROM's xMAP; PROFSEL=bucket: the per-address profile of that bucket only) in $OUTD/prof_<tag>_i.txt.
# ROM: test.nds, or a snapshot's pf_NAME/rom.nds: the lab reads the final_link.o.xMAP next to the ROM (a stale one there
# misplaces its mailbox and counters).
# Needs a lab binary that resets the radio queues and the cache tags on a state load (cooplab-c10+).
S=$(cd $(dirname $0) && pwd); K=$1; O=${OUTD:-/home/yohan/Projets/cooplab/run-p$1}; N=$2; LV=$3; R=$4; BURN=${BURN:-0}; P=$((8300+10*K)); H=localhost:$P; B=cooplab-p$K
C=/home/yohan/Projets/cooplab; T=${TAG:-L$LV}; WIN=${WIN:-600}
RM=${ROM:-/home/yohan/Projets/sm64ds-coop/test/user/test.nds}; [ "${RM##*/}" = rom.nds ] && [ ! -f "${RM%/*}/final_link.o.xMAP" ] && { echo "no xMAP next to $RM"; exit 1; }
[ "${RM##*/}" != rom.nds ] && [ "${RM%/*}" != /home/yohan/Projets/sm64ds-coop/test/user ] && { echo "ROM: a snapshot's pf_NAME/rom.nds (its xMAP next to it), not $RM"; exit 1; }
cd $C; kill $(pgrep -x $B) 2>/dev/null; until ! pgrep -x $B >/dev/null; do sleep 0.3; done
cp bin/${LABBIN:-cooplab-c16} bin/$B; mkdir -p run-p$K
(env X=1 LAB_CACHE=1 setsid nohup nice -n 40 taskset -c ${CPUS:-0-2} ./bin/$B --rom ${ROM:-/home/yohan/Projets/sm64ds-coop/test/user/test.nds} --boot --n $N --port $P --run run-p$K > run-p$K.out 2>&1 &)
until curl -s $H/api/state >/dev/null; do sleep 0.3; done
timeout 1500 sh $S/lobby_ds.sh $P > $O/det_$T.lobby 2>&1; tail -1 $O/det_$T.lobby
curl -s -XPOST -d '' "$H/api/speed?x=0" >/dev/null
P=$P bash $S/warp2.sh $LV
t0=$SECONDS; until [ $((SECONDS-t0)) -gt 120 ] || curl -s -m 4 $H/api/state | python3 -c "
import json,sys; I=json.load(sys.stdin)['inst']; sys.exit(0 if all(x.get('level')==$LV and x.get('phase')==1 and x.get('nm')==$N-1 for x in I) else 1)"; do sleep 2; done
sleep 3; curl -s -XPOST -d '' "$H/api/pause?on=1" >/dev/null; curl -s -XPOST -d '' "$H/api/state/save?slot=1"; echo
pat0="Up,Y:40 Up,Right:25 A:4 Right:30 Up,A:10 Down,Y:35 Left:20 B:4 Up:30 :10"
pat1="Down:30 Down,Left,Y:30 A:4 :6 A:4 Left:25 Up,Left:30 B:6 Right,Y:40 :8"
pat2="Left,Y:35 Up:30 A:4 Right,Down:30 :10 Up,Y:25 B:4 Down:20"
pat3="Right:30 Up,Right,Y:30 A:6 Left:30 Down,Left:20 :12 Up:25"
for r in $(seq 1 $R); do
  BP=""; if [ $r -ge 2 ] && [ $BURN -gt 0 ]; then for b in $(seq 1 $BURN); do (exec nice -n 40 timeout 900 sh -c "while :; do :; done") & BP="$BP $!"; done; fi
  if [ -n "$FRESH" ]; then # (a new lab process for each run: nothing of the run before in it; the state from disk)
    kill $(pgrep -x $B) 2>/dev/null; until ! pgrep -x $B >/dev/null; do sleep 0.3; done
  (env X=1 LAB_CACHE=1 setsid nohup nice -n 40 taskset -c ${CPUS:-0-2} ./bin/$B --rom ${ROM:-/home/yohan/Projets/sm64ds-coop/test/user/test.nds} --boot --n $N --port $P --run run-p$K > run-p$K.out 2>&1 &)
    until curl -s $H/api/state >/dev/null; do sleep 0.3; done; sleep 2; curl -s -XPOST -d "" "$H/api/speed?x=0" >/dev/null
  fi
  curl -s -XPOST -d '' "$H/api/pause?on=1" >/dev/null; curl -s -XPOST -d '' "$H/api/state/load?slot=1" >/dev/null
  curl -s -XPOST -d '' "$H/api/ds/reset?win=$WIN" >/dev/null
  LI=-1; [ -n "$OFFAT" ] && { LI=${OFFAT%@*}; curl -s -d '' -m 3 -XPOST "$H/api/press?i=$LI&keys=&frames=${OFFAT#*@}" >/dev/null; curl -s -d '' -m 3 -XPOST "$H/api/press?i=$LI&keys=OFF&frames=1" >/dev/null; }
  for rr in 1 2 3 4; do for i in $(seq 0 $((N-1))); do [ $i = $LI ] && continue; eval p=\$pat$i
    for st in $p; do k=${st%%:*}; f=${st##*:}; curl -s -d '' -m 3 -XPOST "$H/api/press?i=$i&keys=$k&frames=$f" >/dev/null; done; done; done
  if [ -n "$PROF" ] && [ $r = 1 ]; then # (m_now_loop_proc and g_players move with each build: from its xMAP)
    X="${RM%/*}/final_link.o.xMAP"; [ -f "$X" ] || X=/home/yohan/Projets/sm64ds-coop/build/final_link.o.xMAP
    PA=${PROFACT:-23c0118,$(awk '/ FManagerC::m_now_loop_proc\t/{print $1} / g_players\t/{print $1}' "$X" | head -2 | tr 'A-F\n' 'a-f,' | sed 's/,$//')${PROFSEL:+,$PROFSEL}}
    echo "prof act=$PA"
    for i in $(seq 0 $((N-1))); do curl -s -XPOST -d '' "$H/api/prof?i=$i&on=1&act=$PA" >/dev/null; done
  fi
  curl -s -XPOST -d '' "$H/api/pause?on=0" >/dev/null; t1=$SECONDS
  if [ -n "$LEAVE" ]; then LI=${LEAVE%@*}; LF=${LEAVE#*@}
    F0=$(curl -s -m 4 $H/api/state | python3 -c "import json,sys; print(json.load(sys.stdin)['inst'][0]['F'])") # (the game's session frame: the ds counters reset late)
    until [ $((SECONDS-t1)) -gt ${RTO:-300} ] || curl -s -m 4 $H/api/state | python3 -c "
import json,sys; I=json.load(sys.stdin)['inst']; sys.exit(0 if I[0]['F']>=$F0+$LF else 1)"; do sleep 0.1; done
    curl -s -XPOST -d '' "$H/api/reset?i=$LI" >/dev/null; echo "run $r: console $LI off at F $(curl -s -m 4 $H/api/state | python3 -c "import json,sys; print(json.load(sys.stdin)['inst'][0]['F'])") (start $F0)"
  fi
  until [ $((SECONDS-t1)) -gt ${RTO:-300} ] || curl -s -m 4 $H/api/ds | python3 -c "
import json,sys; I=json.load(sys.stdin)['inst']; sys.exit(0 if all(x['all']['fr']>=$WIN for x in I if x['i']!=$LI) else 1)"; do sleep 2; done
  curl -s -XPOST -d '' "$H/api/pause?on=1" >/dev/null
  [ -n "$PROF" ] && [ $r = 1 ] && for i in $(seq 0 $((N-1))); do curl -s -XPOST -d '' "$H/api/prof?i=$i&off=1&dump=1" >/dev/null; cp run-p$K/prof_$i.txt $O/prof_${T}_$i.txt; done
  curl -s -m 4 $H/api/state > $O/det_${T}_$r.state.json; curl -s -m 4 $H/api/ds > $O/det_${T}_$r.json; echo "run $r: $((SECONDS-t1)) s wall, load $(cut -d' ' -f1 /proc/loadavg), burn $([ -n "$BP" ] && echo $BURN || echo 0)"
  [ -n "$BP" ] && kill $BP 2>/dev/null; wait $BP 2>/dev/null
done
for p in $(seq 1 $N); do cp run-p$K/logs/p$p.log $O/det_$T.p$p.log 2>/dev/null; done
[ -n "$KEEP" ] || kill $(pgrep -x $B) 2>/dev/null
python3 - $O $T $R <<'PY'
import json,sys,os
S,T,R=sys.argv[1],sys.argv[2],int(sys.argv[3])
for r in range(1,R+1):
    D=json.load(open('%s/det_%s_%d.json'%(S,T,r)))
    row=[]
    for x in D['inst']:
        a=x[os.environ.get('ROW','all')]; row.append('fr %d vb %d busy %.5f worst %d lost %d/%d holds %d/%dms div %d' % (a['fr'],a['vb'],a['busy'],a['worst'],a['lost'],a['lostCpu'],a['holdN'],a['holdMs'],a['div']))
    print('run %d: %s' % (r, ' | '.join(row)))
PY
