#!/usr/bin/env bash
# build.sh [--full] [args]: the coop ROM.
# This repo holds only the coop's own files. The decomp (tangosdev/sm64ds-decomp,
# pinned commit, patches/decomp.patch applied) is a separate checkout, set up once
# by setup.sh: $SM64DS_DECOMP (default ../sm64ds-deps/decomp). Before each build our files
# are copied into it (its build tools refuse symlinked sources), then it builds there;
# build/ here is a link to its build/.
set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DECOMP="${SM64DS_DECOMP:-$(cd "${REPO_DIR}/.." && pwd)/sm64ds-deps/decomp}"
WINE_BIN="/home/yohan/.local/share/sm64ds-coop-wine/bin"
VENV_PY="/home/yohan/.local/share/sm64ds-coop-venv/bin/python"

if [[ ! -f "${DECOMP}/tools/rombuild.py" ]]; then
    echo "!! no decomp checkout at ${DECOMP}: run ./setup.sh first" >&2
    exit 1
fi

# our files into the decomp tree (mtimes kept: the incremental builds stay incremental)
cd "${REPO_DIR}"
rsync -a --delete mods/ "${DECOMP}/mods/"
rsync -a --delete menu_edit/ "${DECOMP}/menu_edit/"
rsync -a include/coop.h include/coop_rt.h "${DECOMP}/include/"
rsync -a config/coop-drop.txt config/coop-rom-blank.txt config/thumb_arm_keep.txt "${DECOMP}/config/"
rsync -a tools/ "${DECOMP}/tools/"
[[ -e build ]] || ln -s "${DECOMP}/build" build

export WINEDEBUG=-all
export WINEPREFIX="/home/yohan/.local/share/sm64ds-coop-wineprefix"
export MWCCARM_LAUNCHER="${WINE_BIN}/wine"

# Keep wineserver warm for fast compiles/links
"${WINE_BIN}/wineserver" -p60 9>&- 2>/dev/null || true

cd "${DECOMP}"
if [[ "${1:-}" == "--full" ]]; then
    shift
    exec "${VENV_PY}" tools/rombuild.py --profile mods --no-check --no-data-check -j "$(nproc)" "$@"
else
    # Use native Linux wibo for fast mod compiles + mwldarm links. wibo-i686 (the same
    # wibo release, 32-bit build; setup.sh fetches it) runs the 32-bit tools without a
    # CPU mode switch per kernel32 call: links ~2x faster, same output bytes.
    export MWCCARM_LAUNCHER="${DECOMP}/tools/bin/wibo"
    if [[ "${COOP_WIBO32:-1}" == 1 && -x "${DECOMP}/tools/bin/wibo-i686" ]] \
        && "${DECOMP}/tools/bin/wibo-i686" --version >/dev/null 2>&1; then
        export MWCCARM_LAUNCHER="${DECOMP}/tools/bin/wibo-i686"
    fi
    exec "${VENV_PY}" tools/fast_mod_build.py "$@"
fi
