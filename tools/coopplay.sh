#!/usr/bin/env bash
# Opens melonDS on the desktop, nothing else: no ROM, no clicks, no pad tools.
# The menu bar stays in the window (no global app menu). Open the ROM and the
# other consoles yourself (System > Multiplayer > Launch new instance: only
# instances of one melonDS process share the link). Every instance's output,
# the COOP lines included, goes to test/user/log.
set -u
D=/home/yohan/Projets/sm64ds-coop/test/user
mkdir -p $D
(WAYLAND_DISPLAY= QT_QPA_PLATFORM=xcb setsid script -qfc "flatpak run --no-talk-name=com.canonical.AppMenu.Registrar \
   --env=QT_QPA_PLATFORMTHEME=generic --env=SDL_JOYSTICK_HIDAPI=0 --socket=x11 --nosocket=wayland --command=melonDS net.kuribo64.melonDS" \
   $D/log > /dev/null 2>&1 < /dev/null &)
echo "melonDS started. Log: $D/log"
