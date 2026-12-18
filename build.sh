#!/usr/bin/env bash
# build.sh [--full] [args]: the coop ROM.
# This repo holds only the coop's own files. The decomp is a separate checkout, set up
# once by setup.sh, in $SM64DS_DECOMP. Before each build our files are copied into it
# (its build tools refuse symlinked sources), then it builds there; build/ here is a
# link to its build/.
#
# Two decomps, the same ROM but for one unused word (ov030's daObjHmMaruta_c type info: the
# readable decomp relocates its base-class pointer, tangosdev's keeps the retail address):
#   * the readable decomp (sm64ds-decomp-readable, default ../sm64ds-deps/decomp-readable,
#     patches/decomp-readable.patch): our files use its names, they are copied as they are;
#   * tangosdev/sm64ds-decomp (../sm64ds-deps/decomp, patches/decomp.patch), for as long as
#     the readable one is private: SM64DS_DECOMP=../sm64ds-deps/decomp ./build.sh. The
#     copies get the tangosdev names back (tools/readable_port.py tangos, with
#     config/readable-names.tsv), and the link map gets the readable names (the lab
#     reads it).
set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DECOMP="${SM64DS_DECOMP:-$(cd "${REPO_DIR}/.." && pwd)/sm64ds-deps/decomp-readable}"
WINE_BIN="/home/yohan/.local/share/sm64ds-coop-wine/bin"
VENV_PY="/home/yohan/.local/share/sm64ds-coop-venv/bin/python"

if [[ ! -f "${DECOMP}/tools/rombuild.py" ]]; then
    echo "!! no decomp checkout at ${DECOMP}: run ./setup.sh first" >&2
    exit 1
fi
READABLE=0
[[ -d "${DECOMP}/symbols/renames" ]] && READABLE=1

# our files into the decomp tree (mtimes kept: the incremental builds stay incremental)
cd "${REPO_DIR}"
rsync -a --delete mods/ "${DECOMP}/mods/"
rsync -a --delete menu_edit/ "${DECOMP}/menu_edit/"
rsync -a include/coop.h include/coop_rt.h "${DECOMP}/include/"
rsync -a config/coop-drop.txt config/coop-rom-blank.txt config/thumb_arm_keep.txt "${DECOMP}/config/"
rsync -a tools/ "${DECOMP}/tools/"
if [[ "${READABLE}" == 0 ]]; then
    # tangosdev: its names in the copies (a moved file takes its old name back; the
    # mtimes stay those of our files)
    (cd "${DECOMP}" && "${VENV_PY}" "${REPO_DIR}/tools/readable_port.py" tangos \
        --table "${REPO_DIR}/config/readable-names.tsv" \
        mods/*.cpp mods/extra/*.cpp include/coop.h include/coop_rt.h \
        config/coop-drop.txt config/coop-rom-blank.txt config/thumb_arm_keep.txt \
        $(cd "${REPO_DIR}" && git ls-files tools | grep -v '^tools/readable_port.py$'))
fi
# build/ here: the link to the decomp the last build used
[[ -e build && ! -L build ]] || ln -sfn "${DECOMP}/build" build

export WINEDEBUG=-all
export WINEPREFIX="/home/yohan/.local/share/sm64ds-coop-wineprefix"
export MWCCARM_LAUNCHER="${WINE_BIN}/wine"

# Keep wineserver warm for fast compiles/links. 9>&-: it outlives the build, and must
# not hold a lock the caller passed on fd 9 (slot.sh's: the next build would wait on it).
"${WINE_BIN}/wineserver" -p60 9>&- 2>/dev/null || true

cd "${DECOMP}"
if [[ "${1:-}" == "--full" ]]; then
    shift
    if [[ -x tools/readable/wine-launch.sh ]]; then
        # the readable decomp's launcher: each tool's output in temp files (a Wine daemon
        # that inherits a compile's stdout pipe would make the build wait forever)
        export SM64DS_WINE="${WINE_BIN}/wine" MWCCARM_LAUNCHER="${DECOMP}/tools/readable/wine-launch.sh"
    fi
    "${VENV_PY}" tools/rombuild.py --profile mods --no-check --no-data-check -j "$(nproc)" "$@"
else
    # Use native Linux wibo for fast mod compiles + mwldarm links. wibo-i686 (the same
    # wibo release, 32-bit build; setup.sh fetches it) runs the 32-bit tools without a
    # CPU mode switch per kernel32 call: links ~2x faster, same output bytes.
    export MWCCARM_LAUNCHER="${DECOMP}/tools/bin/wibo"
    if [[ "${COOP_WIBO32:-1}" == 1 && -x "${DECOMP}/tools/bin/wibo-i686" ]] \
        && "${DECOMP}/tools/bin/wibo-i686" --version >/dev/null 2>&1; then
        export MWCCARM_LAUNCHER="${DECOMP}/tools/bin/wibo-i686"
    fi
    "${VENV_PY}" tools/fast_mod_build.py "$@"
fi
if [[ "${READABLE}" == 0 && -f build/final_link.o.xMAP ]]; then
    # the lab and our tools read the readable names in the link map
    "${VENV_PY}" "${REPO_DIR}/tools/readable_port.py" readable \
        --table "${REPO_DIR}/config/readable-names.tsv" build/final_link.o.xMAP >/dev/null
fi
