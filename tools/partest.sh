#!/usr/bin/env bash
# Parallel host-only boot tests. Each ROM gets its own Xvfb (:90+i), its own
# melonDS config copy (JIT on, muted), its own log. Never touches the user's melonDS.
#   partest.sh SECONDS rom1.nds rom2.nds ...   -> "OK|CRASH|NOLOG rom"
set -u
T=$1; shift
P=/home/yohan/Projets/sm64ds-coop/test/par
BASE=$HOME/.var/app/net.kuribo64.melonDS/config
mkdir -p $P
i=0
for rom in "$@"; do
  n=$((90+i)); d=$P/s$n; c=$BASE/par$n
  mkdir -p $d $c/melonDS
  cp $BASE/box/melonDS/melonDS.toml $c/melonDS/melonDS.toml
  sed -i 's/^Enable = false/Enable = true/' $c/melonDS/melonDS.toml   # JIT on: less CPU
  sed -i 's/^Enabled = true/Enabled = false/' $c/melonDS/melonDS.toml # no gdb stubs
  cp "$rom" $d/r.nds; cp /home/yohan/Projets/sm64ds-coop/test/h.sav $d/r.sav; : > $d/log; echo "${PT_LABEL:-test} #$((i+1)) $(basename $rom)" > $d/label; : > $d/result
  pgrep -f "Xvfb :$n " >/dev/null || { setsid Xvfb :$n -screen 0 300x420x24 >/dev/null 2>&1 </dev/null & }
  i=$((i+1))
done
sleep 1; i=0
for rom in "$@"; do
  n=$((90+i)); d=$P/s$n; c=$BASE/par$n
  (DISPLAY=:$n WAYLAND_DISPLAY= QT_QPA_PLATFORM=xcb setsid script -qfc "flatpak run --env=SDL_AUDIODRIVER=dummy \
     --env=QT_QPA_PLATFORMTHEME=generic --nosocket=pulseaudio --socket=x11 --nosocket=wayland \
     --command=sh net.kuribo64.melonDS -c 'XDG_CONFIG_HOME=$c exec melonDS $d/r.nds'" $d/log >/dev/null 2>&1 </dev/null &)
  i=$((i+1)); sleep 2
done
[ -n "${PT_CLICKS:-}" ] && { sleep 12; for n in $(seq 90 $((89+$#))); do for xy in $PT_CLICKS; do DISPLAY=:$n xdotool mousemove ${xy%,*} ${xy#*,} mousedown 1; sleep 0.15; DISPLAY=:$n xdotool mouseup 1; sleep 2; done & done; wait; }
sleep $T; i=0
for rom in "$@"; do
  n=$((90+i)); d=$P/s$n
  if grep -aq abort $d/log; then r=CRASH; elif grep -aq "COOP" $d/log; then r=OK; else r=NOLOG; fi
  echo "$r $rom"; echo $r > $d/result; pkill -9 -f "$d/r.nds"; i=$((i+1))
done
