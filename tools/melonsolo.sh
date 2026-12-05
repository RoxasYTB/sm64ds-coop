#!/usr/bin/env bash
# Two melonDS instances in ONE flatpak sandbox (so local MP works), host+guest flow.
# melonpair.sh ROM OUTDIR [extra-seconds]
set -u; export DISPLAY=:99
ROM=$(readlink -f "$1"); OUT=$(readlink -f "$2"); mkdir -p "$OUT"
pgrep -f "Xvfb :99" >/dev/null || { Xvfb :99 -screen 0 1024x768x24 >/dev/null 2>&1 & sleep 1; }
pkill -9 -x melonDS; sleep 1
SAV=/home/yohan/Projets/sm64ds-coop/test/h.sav
for r in host guest; do cp "$ROM" "$OUT/$r.nds"; cp "$SAV" "$OUT/$r.sav"; done
(WAYLAND_DISPLAY= QT_QPA_PLATFORM=xcb flatpak run --env=SDL_AUDIODRIVER=dummy --nosocket=pulseaudio --socket=x11 --nosocket=wayland --command=sh net.kuribo64.melonDS -c "melonDS $OUT/host.nds & sleep 6; XDG_CONFIG_HOME=$HOME/.var/app/net.kuribo64.melonDS/config/guestcfg melonDS $OUT/guest.nds" > "$OUT/log" 2>&1 &)
sleep 14
W=($(xdotool search --onlyvisible --name melonDS)); H=${W[0]}; G=${W[1]}
xdotool windowmove $G 300 0; sleep 6
click(){ xdotool mousemove --window $1 $2 $3 mousedown 1; sleep 0.15; xdotool mouseup 1; }
shot(){ xwd -root -silent | ffmpeg -loglevel error -y -f xwd_pipe -i - -vf crop=556:384:0:0 "$OUT/$1.png"; }
click $H ${HX:-64} 358; sleep 4; click $H 45 255; sleep 3; click $G ${GX:-192} 358
sleep 8; shot l1; click $H 128 372; sleep 3; shot l2; click $H 80 360; for i in 3 4 5 6 7 8 9; do sleep 2; shot l$i; done
echo "H=$H G=$G" > "$OUT/wins"
pkill -9 -x melonDS
