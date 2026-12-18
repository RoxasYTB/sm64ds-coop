#!/usr/bin/env bash
# setup.sh: the decomp checkout the coop builds in, once per machine.
#   ./setup.sh [--readable SRC] [--rom ROM.nds] [--mwccarm DIR] [--bin DIR] [--build DIR]
# Default: tangosdev/sm64ds-decomp at the pinned commit below, shallow (its history is not
# ours), into $SM64DS_DECOMP (default ../sm64ds-deps/decomp), with patches/decomp.patch (our
# few edits to its config, data and build tools) applied. Build there with
#   SM64DS_DECOMP=../sm64ds-deps/decomp ./build.sh
# --readable SRC: the readable decomp (sm64ds-decomp-readable: a path or a git URL; private
# for now) at its pinned commit, into $SM64DS_DECOMP (default ../sm64ds-deps/decomp-readable),
# with patches/decomp-readable.patch. build.sh builds there by default.
# The retail ROM, the toolchain (tools/mwccarm) and the binaries (tools/bin: wibo, dsd.exe)
# are not redistributable: copied from the paths given, or put there by hand (see the
# decomp's README).
# --build: a build/ to start from (the decomp objects; rombuild --full needs the policy fix).
set -euo pipefail

PIN=d26f276caeaccad3985a2b30b7bfa8ca252616db
URL=https://github.com/tangosdev/sm64ds-decomp.git
READABLE_PIN=eb022e27aecf54964c9c0da007da79d167e24e49
REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROM="" MW="" BIN="" BLD="" READABLE=""
while [[ $# -gt 0 ]]; do
    case "$1" in
        --readable) READABLE="$2"; shift 2 ;;
        --rom) ROM="$2"; shift 2 ;;
        --mwccarm) MW="$2"; shift 2 ;;
        --bin) BIN="$2"; shift 2 ;;
        --build) BLD="$2"; shift 2 ;;
        *) echo "unknown option $1" >&2; exit 2 ;;
    esac
done

if [[ -n "${READABLE}" ]]; then
    DECOMP="${SM64DS_DECOMP:-$(cd "${REPO_DIR}/.." && pwd)/sm64ds-deps/decomp-readable}"
    PIN="${READABLE_PIN}" PATCH="${REPO_DIR}/patches/decomp-readable.patch"
else
    DECOMP="${SM64DS_DECOMP:-$(cd "${REPO_DIR}/.." && pwd)/sm64ds-deps/decomp}"
    PATCH="${REPO_DIR}/patches/decomp.patch"
fi
if [[ ! -d "${DECOMP}/.git" && -n "${READABLE}" ]]; then
    git clone -q --no-checkout "${READABLE}" "${DECOMP}"
    git -C "${DECOMP}" checkout -q "${PIN}"
    git -C "${DECOMP}" apply "${PATCH}"
    echo "readable decomp ${PIN:0:7} + ${PATCH##*/} in ${DECOMP}"
elif [[ ! -d "${DECOMP}/.git" ]]; then
    git init -q "${DECOMP}"
    git -C "${DECOMP}" remote add origin "${URL}"
    git -C "${DECOMP}" fetch -q --depth 1 origin "${PIN}"
    git -C "${DECOMP}" checkout -q FETCH_HEAD
    git -C "${DECOMP}" apply "${PATCH}"
    echo "decomp ${PIN:0:7} + ${PATCH##*/} in ${DECOMP}"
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
if [[ -n "${READABLE}" ]]; then echo "then: ./build.sh"; else echo "then: SM64DS_DECOMP=${DECOMP} ./build.sh"; fi
