#!/bin/bash
# devup.sh rom [n]: the second lab (port 8200, run-dev, binary cooplabdev), lobby done
cd /home/yohan/Projets/cooplab; kill $(pgrep -x cooplabdev) 2>/dev/null; until ! pgrep -x cooplabdev >/dev/null; do sleep 0.5; done
(env X=1 setsid nohup ./bin/cooplabdev --rom $1 --boot --n ${2:-4} --port 8200 --run run-dev > run-dev.out 2>&1 &)
until curl -s localhost:8200/api/state >/dev/null; do sleep 0.5; done
timeout 400 sh tools/lobby.sh 8200 2>&1 | tail -1
