#!/bin/sh
# Coop Lab server: melonDS 1.1's core (melonDS/build/src/libcore.a) + LocalMP + httplib.
set -e
cd "$(dirname "$0")"
M=${MELONDS:-../../sm64ds-deps/melonDS} # (setup.sh: melonDS 1.1 + patches/melonDS.patch, out of this repo)
mkdir -p bin obj
CXX="g++ -std=c++20 -O2 -pthread -fwrapv -DJIT_ENABLED -I$M/src -I$M/src/net -I$M/build/src -Ithird -Iserver"
for f in server/main.cpp server/platform.cpp $M/src/net/LocalMP.cpp; do
  o=obj/$(basename "$f" .cpp).o
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ server/lab.h -nt "$o" ] || [ server/ws.h -nt "$o" ]; then
    echo "  CXX $f"; $CXX -c "$f" -o "$o"
  fi
done
$CXX obj/*.o ${CORE:-$M/build}/src/libcore.a ${CORE:-$M/build}/src/teakra/src/libteakra.a -lpng -lz -lrt -lm -o "${OUT:-bin/cooplab}"
echo "${OUT:-bin/cooplab} OK"
