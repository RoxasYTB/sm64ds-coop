#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WINE_BIN="/home/yohan/.local/share/sm64ds-coop-wine/bin"
VENV_PY="/home/yohan/.local/share/sm64ds-coop-venv/bin/python"

export WINEDEBUG=-all
export WINEPREFIX="/home/yohan/.local/share/sm64ds-coop-wineprefix"
export MWCCARM_LAUNCHER="${WINE_BIN}/wine"

# Keep wineserver warm for fast compiles/links
"${WINE_BIN}/wineserver" -p60 2>/dev/null || true

cd "${REPO_DIR}"
if [[ "${1:-}" == "--full" ]]; then
    shift
    exec "${VENV_PY}" tools/rombuild.py --profile mods --no-check --no-data-check -j "$(nproc)" "$@"
else
    # Use native Linux wibo for fast mod compiles + mwldarm link (~15-20s)
    export MWCCARM_LAUNCHER="${REPO_DIR}/tools/bin/wibo"
    exec "${VENV_PY}" tools/fast_mod_build.py "$@"
fi
