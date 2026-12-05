#!/usr/bin/env bash
# Claude's OWN muted host+guest pair (never the user's melonDS): Xvfb :98, its own
# config copy (gdb host 3353/3354, guest 3363/3364), logs in test/box/log.
#   melonbox.sh start ROM | click h|g X Y | key h|g KEYSYM SEC | shot FILE | flow | stop
set -u; N=${BOXN:-98}; export DISPLAY=:$N
BASE=$HOME/.var/app/net.kuribo64.melonDS/config
if [ $N = 98 ]; then D=/home/yohan/Projets/sm64ds-coop/test/box; BOX=$BASE/box
else D=/home/yohan/Projets/sm64ds-coop/test/par/s$N; BOX=$BASE/par$N; fi
win() { xdotool search --name "\[$1\]" 2>/dev/null | head -1; }
case "$1" in
start)
  pgrep -f "Xvfb :$N " >/dev/null || { setsid Xvfb :$N -screen 0 1024x768x24 >/dev/null 2>&1 < /dev/null & sleep 1; }
  pgrep -f "xfwm4.*:$N" >/dev/null || { setsid xfwm4 --compositor=off --display=:$N >/dev/null 2>&1 < /dev/null & sleep 2; }
  pkill -9 -f "$D/host.nds"; sleep 1
  mkdir -p $D $BOX/melonDS
  [ $N = 98 ] || cp $BASE/box/melonDS/melonDS.toml $BOX/melonDS/melonDS.toml
  G=${GDB:-false}; [ $N = 98 ] || G=false; J=true; [ $G = true ] && J=false
  python3 /home/yohan/Projets/sm64ds-coop/tools/melontoml.py $BOX/melonDS/melonDS.toml Instance0.Gdb.Enabled=$G Instance1.Gdb.Enabled=$G JIT.Enable=$J
  [ $N = 98 ] && python3 - $BOX/melonDS/melonDS.toml <<'EOF2'
import sys
p=sys.argv[1]; L=open(p).read().split("\n"); sec=""
want={"Instance0.Gdb":("Enabled","true"),"Instance1.Gdb":("Enabled","true"),
      "Instance0.Gdb.ARM9":("Port","3353"),"Instance0.Gdb.ARM7":("Port","3354"),
      "Instance1.Gdb.ARM9":("Port","3363"),"Instance1.Gdb.ARM7":("Port","3364")}
for k,l in enumerate(L):
    if l.startswith("["): sec=l.strip("[]")
    elif sec in want and l.startswith(want[sec][0]+" ="): L[k]="%s = %s"%want[sec]
open(p,"w").write("\n".join(L))
EOF2
  SAV=/home/yohan/Projets/sm64ds-coop/test/h.sav
  for r in host guest; do cp "$2" $D/$r.nds; cp $SAV $D/$r.sav; done
  (WAYLAND_DISPLAY= QT_QPA_PLATFORM=xcb setsid script -qfc "flatpak run --env=SDL_AUDIODRIVER=dummy \
     --no-talk-name=com.canonical.AppMenu.Registrar --env=QT_QPA_PLATFORMTHEME=generic --nosocket=pulseaudio \
     --socket=x11 --nosocket=wayland --command=sh net.kuribo64.melonDS -c 'XDG_CONFIG_HOME=$BOX exec melonDS $D/host.nds'" $D/log > /dev/null 2>&1 < /dev/null &)
  sleep 8
  H=$(xdotool search --name "melonDS 1" | head -1); xdotool windowmove $H 0 0; sleep 0.5
  xdotool mousemove 70 37 click 1; sleep 1; xdotool mousemove 100 307; sleep 1.2; xdotool mousemove 280 310; sleep 0.4; xdotool click 1; sleep 6
  G=$(win p2); xdotool windowmove $G 300 0; xdotool windowactivate --sync $G; xdotool key --window $G ctrl+o; sleep 3
  xdotool type --delay 15 "$D/guest.nds"; sleep 0.4; xdotool key Return; sleep 8 ;;
click)
  w=$(win p$([ "$2" = h ] && echo 1 || echo 2)); xdotool mousemove --window $w $3 $(( $4 + 19 )) mousedown 1; sleep 0.15; xdotool mouseup 1 ;;
key)  # key h|g KEYSYM SECONDS  (Up/Down/Left/Right, x=A, z=B, a=Y, s=Start)
  w=$(win p$([ "$2" = h ] && echo 1 || echo 2)); xdotool windowactivate --sync $w 2>/dev/null; xdotool keydown --window $w $3; sleep ${4:-0.2}; xdotool keyup --window $w $3 ;;
shot)
  xwd -root -silent | ffmpeg -loglevel error -y -f xwd_pipe -i - -vf crop=566:440:0:0 "$2" ;;
flow)
  $0 click h 64 358; sleep 2; $0 click h 45 255; sleep 2; $0 click g 192 358; sleep 12; $0 click h 128 360 ;;
stop)
  pkill -9 -f "$D/host.nds" ;;
esac
