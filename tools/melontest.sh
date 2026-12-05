#!/usr/bin/env bash
# Headless melonDS driver: Xvfb :99 + xdotool + xwd.
# melontest.sh start ROM | shot OUT.png | click X Y | key KEY [ms] | stop
set -u
export DISPLAY=:99
PIDF=/home/yohan/Projets/sm64ds-coop/test/melon.pid
case "$1" in
start)
  pgrep -f "Xvfb :99" >/dev/null || { Xvfb :99 -screen 0 1024x768x24 >/dev/null 2>&1 & sleep 1; }
  rom=$(readlink -f "$2")
  WAYLAND_DISPLAY= QT_QPA_PLATFORM=xcb flatpak run --env=SDL_AUDIODRIVER=dummy --nosocket=pulseaudio --socket=x11 --nosocket=wayland --command=melonDS net.kuribo64.melonDS "$rom" >/home/yohan/Projets/sm64ds-coop/test/melon.log 2>&1 &
  echo $! > "$PIDF" ;;
shot) xwd -root -silent | ffmpeg -loglevel error -y -f xwd_pipe -i - -vf crop=256:384:0:0 "$2" ;;
win)  xdotool search --onlyvisible --name "melonDS" | tail -1 ;;
click) # X Y in window coords
  w=$(xdotool search --onlyvisible --name "melonDS" | tail -1)
  xdotool mousemove --window "$w" "$2" "$3" mousedown 1; sleep 0.15; xdotool mouseup 1 ;;
key)
  w=$(xdotool search --onlyvisible --name "melonDS" | tail -1)
  xdotool keydown --window "$w" "$2"; sleep "$(echo "${3:-150}/1000" | bc -l)"; xdotool keyup --window "$w" "$2" ;;
stop)
  [ -f "$PIDF" ] && pkill -P "$(cat "$PIDF")" ; kill "$(cat "$PIDF")" 2>/dev/null; rm -f "$PIDF" ;;
esac
