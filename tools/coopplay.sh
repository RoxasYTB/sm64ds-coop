#!/usr/bin/env bash
# Opens ONE melonDS on the desktop: no ROM, no clicks. Only the PS4 pad is taken
# (padswap: two virtual pads, L2 -> p1, R2 -> p2); keyboard and mouse stay yours.
# The menu bar stays in the window (no global app menu). Open the ROM and the
# other consoles yourself (System > Multiplayer > Launch new instance: only
# instances of one melonDS process share the link). Every instance's output,
# the COOP lines included, goes to test/user/log.
#   coopplay.sh        start (refused if a melonDS is already open)
#   coopplay.sh stop   close melonDS and padswap, start nothing
# melonDS's local link makes each instance wait for the other at every
# exchange (60 a second), and each has its own frame limiter: two sleeps
# out of phase cost frames. Untick Config > Limit framerate in the GUEST
# windows once linked (the host's limiter paces them all: they wait for its
# packets). That menu also writes the global key: it is set back here, so
# every instance starts limited.
set -u
D=/home/yohan/Projets/sm64ds-coop/test/user
mkdir -p $D
running() { pgrep -x melonDS >/dev/null || pgrep -f 'command=melonDS net.kuribo64.melonDS' >/dev/null; }

if [ "${1:-}" = stop ]; then
    pkill -f 'tools/padswap.py'
    pkill -x melonDS; pkill -f 'command=melonDS net.kuribo64.melonDS'
    for i in $(seq 50); do running || break; sleep 0.1; done
    running && { pkill -9 -x melonDS; sleep 0.5; }
    echo "melonDS stopped."
    exit 0
fi
if [ $# -gt 0 ]; then echo "usage: coopplay.sh [stop]"; exit 2; fi
if running; then
    echo "melonDS is already running: close it first (or coopplay.sh stop)."; exit 1
fi

# Instance n>0 boots firmware.bin.<n+1> when that file exists, a copy saved
# with its MAC already shifted: melonDS shifts it again (by n), so it can
# match another instance's (the 4th console then took the 2nd one's aid).
# Set aside, every instance derives its MAC from firmware.bin.
FW="$HOME/Nintendo DS Bios and Firmware"
for f in "$FW"/firmware.bin.[0-9]*; do
    [ -f "$f" ] && mkdir -p "$FW/per-instance-bak" && mv -f "$f" "$FW/per-instance-bak/"
done
CFG=$HOME/.var/app/net.kuribo64.melonDS/config/melonDS/melonDS.toml
[ -f "$CFG" ] && sed -i 's/^LimitFPS = false$/LimitFPS = true/' "$CFG"
pgrep -f 'tools/padswap.py' >/dev/null || (setsid python3 /home/yohan/Projets/sm64ds-coop/tools/padswap.py > $D/padswap.log 2>&1 < /dev/null &); sleep 1
(WAYLAND_DISPLAY= QT_QPA_PLATFORM=xcb setsid script -qfc "flatpak run --no-talk-name=com.canonical.AppMenu.Registrar \
   --env=QT_QPA_PLATFORMTHEME=generic --env=SDL_JOYSTICK_HIDAPI=0 --socket=x11 --nosocket=wayland --command=melonDS net.kuribo64.melonDS" \
   $D/log > /dev/null 2>&1 < /dev/null &)
echo "melonDS started. Log: $D/log"
