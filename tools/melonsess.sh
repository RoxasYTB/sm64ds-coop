#!/usr/bin/env bash
# Muted host+guest pair in ONE melonDS process (local MP needs that), on Xvfb :99 + xfwm4.
# GDB stubs: host 3333, guest 3343.
#   melonsess.sh start ROM | click h|g X Y (DS coords, bottom screen y 192..383) | shot FILE | stop | flow
set -u; export DISPLAY=:99
ST=/tmp/user/1000/melonsess; mkdir -p $ST
D=/home/yohan/Projets/sm64ds-coop/test/dbg; CFG=$HOME/.var/app/net.kuribo64.melonDS/config/melonDS/melonDS.toml
gdbcfg() { python3 - "$CFG" <<'EOF2'
import sys
p=sys.argv[1]; L=open(p).read().split("\n"); sec=""
want={"Instance0.Gdb":("Enabled","true"),"Instance1.Gdb":("Enabled","true"),
      "Instance0.Gdb.ARM9":("Port","3333"),"Instance0.Gdb.ARM7":("Port","3334"),
      "Instance1.Gdb.ARM9":("Port","3343"),"Instance1.Gdb.ARM7":("Port","3344")}
keys={"A":"88","B":"90","R":"87","Y":"65","Start":"83"}  # host keys: x=A z=B w=R a=Y
for k,l in enumerate(L):
    if l.startswith("["): sec=l.strip("[]")
    elif sec in want and l.startswith(want[sec][0]+" ="): L[k]="%s = %s"%want[sec]
    elif sec=="Instance0.Keyboard" and l.split(" =")[0] in keys: L[k]="%s = %s"%(l.split(" =")[0],keys[l.split(" =")[0]])
open(p,"w").write("\n".join(L))
EOF2
}
win() { xdotool search --name "\[$1\]" | head -1; }
case "$1" in
start)
  pgrep -f "Xvfb :99" >/dev/null || { setsid Xvfb :99 -screen 0 1024x768x24 >/dev/null 2>&1 < /dev/null & sleep 1; }
  pgrep -x xfwm4 >/dev/null || { setsid xfwm4 --compositor=off --display=:99 >/dev/null 2>&1 < /dev/null & sleep 2; }
  pkill -9 -x melonDS; sleep 1; gdbcfg
  mkdir -p $D; SAV=/home/yohan/Projets/sm64ds-coop/test/h.sav
  for r in host guest; do cp "$2" $D/$r.nds; cp $SAV $D/$r.sav; done
  (WAYLAND_DISPLAY= QT_QPA_PLATFORM=xcb setsid flatpak run --env=SDL_AUDIODRIVER=dummy --no-talk-name=com.canonical.AppMenu.Registrar \
     --env=QT_QPA_PLATFORMTHEME=generic --nosocket=pulseaudio --socket=x11 --nosocket=wayland net.kuribo64.melonDS $D/host.nds > $D/log 2>&1 < /dev/null &)
  sleep 8
  H=$(xdotool search --name "melonDS 1" | head -1); xdotool windowmove $H 0 0; sleep 0.5
  # System > Multiplayer > Launch new instance
  xdotool mousemove 70 37 click 1; sleep 1; xdotool mousemove 100 307; sleep 1.2; xdotool mousemove 280 310; sleep 0.4; xdotool click 1; sleep 6
  G=$(win p2); xdotool windowmove $G 300 0; xdotool windowactivate --sync $G; xdotool key --window $G ctrl+o; sleep 3
  xdotool type --delay 15 "$D/guest.nds"; sleep 0.4; xdotool key Return; sleep 8 ;;
click)
  w=$(win p$([ "$2" = h ] && echo 1 || echo 2)); xdotool mousemove --window $w $3 $(( $4 + 19 )) mousedown 1; sleep 0.15; xdotool mouseup 1 ;;
shot)
  xwd -root -silent | ffmpeg -loglevel error -y -f xwd_pipe -i - -vf crop=566:440:0:0 "$2" ;;
flow)  # host picks file A + lobby, guest joins, host starts
  $0 click h 64 358; sleep 2; $0 click h 45 255; sleep 2; $0 click g 192 358; sleep 12; $0 click h 128 360 ;;
stop)
  pkill -9 -x melonDS ;;
esac
