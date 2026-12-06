#!/usr/bin/env bash
# The user's own coop pair on the desktop: melonDS p1 (host) + p2 (guest, opened
# through "New instance") with the same ROM, sound on, log in test/user/log.
#   coopplay.sh [ROM]     (default: test/par/native.nds)
#   coopplay.sh stop
set -u
export DISPLAY=${DISPLAY:-:0}  # XWayland: xdotool needs X windows
R=/home/yohan/Projets/sm64ds-coop; D=$R/test/user; ROM=${1:-$R/test/par/native.nds}
if [ "$ROM" = stop ]; then pkill -9 -f "$D/(host|guest).nds"; pkill -f tools/padswap.py; exit 0; fi
pkill -9 -f "$D/(host|guest).nds"; sleep 1; mkdir -p $D
python3 $R/tools/padcopy.py
# JIT on for full speed (the interpreter runs the pair at ~50 fps); no gdb stub.
# The threaded software 3D deadlocks melonDS 1.1 with two instances: off, which
# costs speed (each emu thread draws itself). So the OpenGL 3D by default
# (fast, no rasterizer threads; the emulated DS's timing is the same);
# COOP_GL=0 goes back to the software one.
case "${COOP_GL:-1}" in
  0) GLSET="3D.Renderer=0 Screen.UseGL=false" ;;
  *) GLSET="3D.Renderer=1 Screen.UseGL=true" ;;
esac
python3 $R/tools/melontoml.py ~/.var/app/net.kuribo64.melonDS/config/melonDS/melonDS.toml Instance0.Gdb.Enabled=false Instance1.Gdb.Enabled=false JIT.Enable=true 3D.Soft.Threaded=false $GLSET
pgrep -f tools/padswap.py >/dev/null || (setsid python3 $R/tools/padswap.py > $D/padswap.log 2>&1 &); sleep 1
for r in host guest; do cp "$ROM" $D/$r.nds; python3 $R/tools/romrole.py $D/$r.nds $r >/dev/null; [ -f $D/$r.sav ] || cp $R/test/h.sav $D/$r.sav; done
# p1 starts on the host ROM; p2 is opened from p1 (System > Multiplayer >
# Launch new instance): only instances of one melonDS process share the link.
(WAYLAND_DISPLAY= QT_QPA_PLATFORM=xcb setsid script -qfc "flatpak run --no-talk-name=com.canonical.AppMenu.Registrar \
   --env=QT_QPA_PLATFORMTHEME=generic --env=SDL_JOYSTICK_HIDAPI=0 --socket=x11 --nosocket=wayland --command=sh net.kuribo64.melonDS \
   -c 'exec melonDS $D/host.nds'" $D/log > /dev/null 2>&1 < /dev/null &)
for i in $(seq 40); do H=$(xdotool search --name "melonDS 1" 2>/dev/null | head -1); [ -n "$H" ] && break; sleep 0.5; done
[ -z "$H" ] && { echo "melonDS did not start, see $D/log"; exit 1; }
# windows stay where they open: the menu is clicked relative to p1's window
# (System at 66,9; Multiplayer at y 280; its submenu to the right), and the
# mouse goes back where it was
sleep 3; xdotool windowactivate --sync $H; sleep 0.5
eval $(xdotool getmouselocation --shell | sed 's/^/M/')
xdotool mousemove --window $H 66 9 click 1; sleep 1; xdotool mousemove --window $H 100 280; sleep 1.2
xdotool mousemove --window $H 230 280; sleep 0.3; xdotool mousemove --window $H 300 280; sleep 0.4; xdotool click 1; sleep 6
xdotool mousemove $MX $MY
G=$(xdotool search --name "\[p2\]" 2>/dev/null | head -1)
[ -z "$G" ] && echo "p2 not opened: in p1 use System > Multiplayer > Launch new instance"
# p2 loads nothing: open guest.nds yourself (File > Open recent)
echo "L2 = pad on p1, R2 = pad on p2"
echo "p1 = host; in p2: File > Open recent > guest.nds. Log: $D/log (COOP lines)"
