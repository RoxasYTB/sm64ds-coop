#!/bin/bash
# warp2.sh <level> [star]: the sweeps' warp = ../warp2.sh (one copy: this one had lost its
# fixes, the courtyard's Continue (3) and the entrances of 18 and 31, so those levels
# were "wait" in every sweep)
exec bash "$(cd "$(dirname "$0")/.." && pwd)/warp2.sh" "$@"
