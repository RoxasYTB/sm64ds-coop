#!/bin/sh
# lab/setup.sh: the melonDS core the Coop Lab links, once per machine: melonDS-emu/melonDS at the
# pinned commit below, shallow, with patches/melonDS.patch (the lab's hooks: ARM9 cycle counters
# and profiler, hardware-time radio, the cache model, the stats mailbox) applied, configured and
# built as a library (no Qt frontend) into $MELONDS (default ../../sm64ds-deps/melonDS).
# Then ./build.sh builds bin/cooplab.
set -e
cd "$(dirname "$0")"
PIN=b86390e4428bf38ce4c1ce0e9ca446d6d25955e8
M=${MELONDS:-../../sm64ds-deps/melonDS}
if [ ! -d "$M/.git" ]; then
  git init -q "$M"
  git -C "$M" remote add origin https://github.com/melonDS-emu/melonDS.git
  git -C "$M" fetch -q --depth 1 origin $PIN
  git -C "$M" checkout -q FETCH_HEAD
  git -C "$M" apply "$PWD/patches/melonDS.patch"
fi
[ -f "$M/build/CMakeCache.txt" ] || cmake -S "$M" -B "$M/build" -DCMAKE_BUILD_TYPE=Release -DBUILD_QT_SDL=OFF \
  -DENABLE_JIT=ON -DENABLE_GDBSTUB=OFF -DENABLE_OGLRENDERER=OFF -DENABLE_LTO_RELEASE=OFF
make -C "$M/build" -j"$(nproc)" core
echo "then: ./build.sh"
