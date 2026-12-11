#!/usr/bin/env bash
# setup.sh: the decomp checkout the coop builds in, once per machine.
# tangosdev/sm64ds-decomp at the pinned commit below, shallow (its history is not ours),
# into $SM64DS_DECOMP (default ../sm64ds-deps/decomp), with patches/decomp.patch (our few
# edits to its config, data and build tools) applied. The retail ROM, the toolchain
# (tools/mwccarm) and the binaries (tools/bin: wibo, dsd.exe) are not redistributable:
# copied from the paths given, or put there by hand (see the decomp's README).
#   ./setup.sh [--rom ROM.nds] [--mwccarm DIR] [--bin DIR] [--build DIR]
# --build: a build/ to start from (the decomp objects; rombuild --full needs the policy fix).
set -euo pipefail

PIN=d26f276caeaccad3985a2b30b7bfa8ca252616db
URL=https://github.com/tangosdev/sm64ds-decomp.git
REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DECOMP="${SM64DS_DECOMP:-$(cd "${REPO_DIR}/.." && pwd)/sm64ds-deps/decomp}"
ROM="" MW="" BIN="" BLD=""
while [[ $# -gt 0 ]]; do
    case "$1" in
        --rom) ROM="$2"; shift 2 ;;
        --mwccarm) MW="$2"; shift 2 ;;
        --bin) BIN="$2"; shift 2 ;;
        --build) BLD="$2"; shift 2 ;;
        *) echo "unknown option $1" >&2; exit 2 ;;
    esac
done

if [[ ! -d "${DECOMP}/.git" ]]; then
    git init -q "${DECOMP}"
    git -C "${DECOMP}" remote add origin "${URL}"
    git -C "${DECOMP}" fetch -q --depth 1 origin "${PIN}"
    git -C "${DECOMP}" checkout -q FETCH_HEAD
    git -C "${DECOMP}" apply "${REPO_DIR}/patches/decomp.patch"
    echo "decomp ${PIN:0:7} + patches/decomp.patch in ${DECOMP}"
else
    echo "decomp already in ${DECOMP} ($(git -C "${DECOMP}" rev-parse --short HEAD))"
fi
[[ -n "${ROM}" ]] && cp -a "${ROM}" "${DECOMP}/Super Mario 64 DS (Europe) (En,Fr,De,Es,It).nds"
[[ -n "${MW}" ]] && rsync -a "${MW}/" "${DECOMP}/tools/mwccarm/"
[[ -n "${BIN}" ]] && rsync -a "${BIN}/" "${DECOMP}/tools/bin/"
[[ -n "${BLD}" ]] && rsync -a "${BLD}/" "${DECOMP}/build/"
# wibo-i686: the 32-bit build of wibo 1.2.0 (MIT), ~2x faster links than the x86_64 one
WIBO32_URL=https://github.com/decompals/wibo/releases/download/1.2.0/wibo-i686
WIBO32_SHA256=2575d3b0a2f408b2c2b0850db56f1af5d005a138394a6774eba77b6708ecc304
if [[ ! -x "${DECOMP}/tools/bin/wibo-i686" ]]; then
    mkdir -p "${DECOMP}/tools/bin"
    tmp="${DECOMP}/tools/bin/.wibo-i686.part"
    if curl -fsSL -o "${tmp}" "${WIBO32_URL}" && echo "${WIBO32_SHA256}  ${tmp}" | sha256sum -c --quiet; then
        chmod +x "${tmp}" && mv "${tmp}" "${DECOMP}/tools/bin/wibo-i686"
        echo "wibo-i686 1.2.0 in ${DECOMP}/tools/bin"
    else
        rm -f "${tmp}"
        echo "!! wibo-i686 not fetched: builds use tools/bin/wibo (slower links)" >&2
    fi
fi
[[ -e "${REPO_DIR}/build" ]] || ln -s "${DECOMP}/build" "${REPO_DIR}/build"
echo "then: ./build.sh"
