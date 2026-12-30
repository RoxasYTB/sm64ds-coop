#!/usr/bin/env bash
# build.sh [--force]: the coop ROM (build/sm64ds-mod.nds in the decomp checkout).
# This repo holds only the coop's own files. The decomp is a separate checkout, set up
# once by setup.sh, in $SM64DS_DECOMP. Before each build our files are copied into it
# (its build tools refuse symlinked sources), then it builds there; build/ here is a
# link to its build/.
#
# The decomp is the readable one (sm64ds-decomp-readable, default
# ../sm64ds-deps/decomp-readable, at setup.sh's PIN with patches/decomp-readable.patch):
# our files use its names (config/readable-names.txt). Its own relocatable build
# (`build.sh mod`) runs once per decomp state; tools/fast_mod_build.py swaps our objects
# into that link (--force: recompile all of ours).
# The ROM's files: extracted/dsd (setup.sh extracts the retail ROM there), with our
# changes applied from assets/ (text patches, no retail data) by tools/coop_assets.py.
set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DECOMP="${SM64DS_DECOMP:-$(cd "${REPO_DIR}/.." && pwd)/sm64ds-deps/decomp-readable}"
WINE_BIN="/home/yohan/.local/share/sm64ds-coop-wine/bin"
VENV_PY="/home/yohan/.local/share/sm64ds-coop-venv/bin/python"

if [[ ! -f "${DECOMP}/tools/build/make.py" ]]; then
    echo "!! no decomp checkout at ${DECOMP}: run ./setup.sh first" >&2
    exit 1
fi
if [[ ! -d "${DECOMP}/symbols/renames" ]]; then
    echo "!! ${DECOMP} is not the readable decomp (sm64ds-decomp-readable): run ./setup.sh --readable" >&2
    exit 1
fi

# our files into the decomp tree (mtimes kept: the incremental builds stay incremental)
cd "${REPO_DIR}"
rsync -a --delete mods/ "${DECOMP}/mods/"
[[ -d menu_edit ]] && rsync -a --delete menu_edit/ "${DECOMP}/menu_edit/"
rsync -a include/coop.h include/coop_rt.h include/coop_names.h include/coop_world.h "${DECOMP}/include/"
rsync -a config/coop-drop.txt config/coop-rom-blank.txt "${DECOMP}/config/"
rsync -a tools/ "${DECOMP}/tools/"
rsync -a --delete assets/ "${DECOMP}/coop_assets/"
# build/ here: the link to the decomp the last build used
[[ -e build && ! -L build ]] || ln -sfn "${DECOMP}/build" build

export WINEDEBUG=-all
export WINEPREFIX="/home/yohan/.local/share/sm64ds-coop-wineprefix"
export MWCCARM_LAUNCHER="${WINE_BIN}/wine"

# Keep wineserver warm for fast compiles/links. 9>&-: it outlives the build, and must
# not hold a lock the caller passed on fd 9 (slot.sh's: the next build would wait on it).
"${WINE_BIN}/wineserver" -p60 9>&- 2>/dev/null || true

cd "${DECOMP}"
# wibo for our compiles and links (the decomp's own stock build runs its compiler under
# Wine). wibo-i686 (the same wibo release, 32-bit build; setup.sh fetches it) runs the
# 32-bit tools without a CPU mode switch per kernel32 call: links ~2x faster, same bytes.
export MWCCARM_LAUNCHER="${DECOMP}/tools/bin/wibo"
if [[ "${COOP_WIBO32:-1}" == 1 && -x "${DECOMP}/tools/bin/wibo-i686" ]] \
    && "${DECOMP}/tools/bin/wibo-i686" --version >/dev/null 2>&1; then
    export MWCCARM_LAUNCHER="${DECOMP}/tools/bin/wibo-i686"
fi
# our messages, banner and title menu atlases into the extracted ROM files (from the
# retail ones and assets/: tools/coop_assets.py; a file already right is left alone)
"${VENV_PY}" tools/coop_assets.py
"${VENV_PY}" tools/fast_mod_build.py "$@"
# the crash screen's function names into the ROM's blank padding (mods/extra/coop_crash.cpp)
"${VENV_PY}" tools/crash_syms.py build/final_link.o.xMAP build/sm64ds-mod.nds
