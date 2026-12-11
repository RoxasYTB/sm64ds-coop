#!/bin/bash
# labup.sh bin [env...]: fresh lab on test.nds with that binary (copied to bin/cooplab), lobby done
B=$1; shift
cd /home/yohan/Projets/cooplab; kill $(pgrep -x cooplab) 2>/dev/null; until ! pgrep -x cooplab >/dev/null; do sleep 0.5; done
cp $B bin/cooplab; (env "$@" setsid nohup ./bin/cooplab --rom ${LABROM:-/home/yohan/Projets/sm64ds-coop/test/user/test.nds} --boot --n ${NCON:-4} > run/server.out 2>&1 &)
until curl -s localhost:8100/api/state >/dev/null; do sleep 0.5; done
timeout 400 sh tools/lobby.sh 2>&1 | tail -1
