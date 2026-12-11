#!/usr/bin/env python3
"""Copy p1's gamepad mapping ([Instance0.Joystick]) to p2 ([Instance1.Joystick]), every launch."""
import re, os
T = os.path.expanduser("~/.var/app/net.kuribo64.melonDS/config/melonDS/melonDS.toml")
s = open(T).read()
sec = lambda n: re.search(r"^\[Instance%d\.Joystick\]\n(.*?)(?=^\[)" % n, s, re.M | re.S)
a, b = sec(0), sec(1)
# p2 always takes p1's mapping: one physical pad, cloned (a stray axis bound in
# p2's dialog, e.g. R = button + "Trigger 4", reads a centred stick as pressed)
if a and b and a.group(1) != b.group(1):
    s = s[:b.start(1)] + a.group(1) + s[b.end(1):]
    print("p2 pad mapping = p1")
# p1 -> "Coop pad p1", p2 -> "Coop pad p2" (SDL index 0 = real pad, grabbed by padswap.py)
for i, j in ((0, 1), (1, 2)):
    s = re.sub(r"(^\[Instance%d\]\n(?:[^\[].*\n)*?)JoystickID = \d+" % i, r"\g<1>JoystickID = %d" % j, s, count=1, flags=re.M)
open(T, "w").write(s)
