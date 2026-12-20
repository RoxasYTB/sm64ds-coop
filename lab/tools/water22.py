#!/usr/bin/env python3
"""water22.py [--port P]: issue #22 (Jolly Roger Bay, a player in the bay leaves the water and walks
on the sea floor). Every console to JRB (star 2); the host's player into the bay through its
surface, then down to y -800 (swimming); the other player put in the cave's water (its own
surface at y -2947, x 4350..5700, z -4150..-700). Prints, every half second, the host's player
on its console and its copy on the other (state, mIsUnderwater 0x706), the other's player and
its water surface (mWaterSurfaceY 0x64c), and g_water_height on both. v1.3.2: the host's player
goes st_swim -> st_fall -> st_land / St_Wait at the bottom (mIsUnderwater 0) as soon as the other
swims in the cave (g_water_height -2947 on both). PASS: the host's player stays in the water."""
import os, sys, time, struct, re
sys.path.insert(0, '/home/yohan/Projets/sm64ds-coop-i2223/lab/tools')
from labx import *
import argparse
ap = argparse.ArgumentParser(); ap.add_argument('--port', type=int, default=8230); A = ap.parse_args()
set_port(A.port)
ST = {}
for line in open(os.environ['XMAP'], errors='replace'):
    m = re.match(r'\s+([0-9A-F]{8}) [0-9A-F]{8} \.(?:bss|data)\s+(?:daPly_c::)?(St_\w+|ST_WAIT)\s', line)
    if m: ST[int(m.group(1), 16)] = m.group(2)
S = {k: sym(k) for k in ('g_players', 'g_water_height')}
def ply(i, s):
    p = r32(i, S['g_players'] + 4 * s)
    if not p: return None
    b = mem(i, p, 0x710); x, y, z = struct.unpack('<3i', b[0x5c:0x68])
    return dict(st=ST.get(struct.unpack('<I', b[0x370:0x374])[0], '?')[3:], y=y >> 12, uw=b[0x706], ws=struct.unpack('<i', b[0x64c:0x650])[0] >> 12)
def wh(i): return struct.unpack('<i', mem(i, S['g_water_height'], 4))[0] >> 12
time.sleep(3); warp(8, 1); time.sleep(8)
for _ in range(45):
    I = st()
    if all(x.get('level') == 8 and x.get('phase') == 1 and x['pl'][0]['on'] for x in I): break
    for x in I:
        if not x['pl'][0]['on']: press(int(x['i']), 'A', 4)
    time.sleep(2)
time.sleep(3)
I = st(); H = [int(x['i']) for x in I if x.get('host')][0]; G = 1 - H
print(brief(I))
# the host into the bay through its surface, then down to y -800 (still swimming)
place_sync(H, -2050, 880, 3650); place_sync(G, -1850, 880, 3650)
time.sleep(4)
place_sync(H, -2050, -800, 3650); place_sync(G, -1850, -800, 3650)
time.sleep(2)
print('bay   host', ply(H, 0), 'copy', ply(G, 1), 'gW', wh(H), wh(G))
# the guest to the cave's water (its own surface at y -2947), from just under it
place_sync(G, 5000, -3070, -2400)
bad = 0
for t in range(16):
    time.sleep(0.5)
    h, c, g = ply(H, 0), ply(G, 1), ply(G, 0)
    print('%4.1fs host %s y%d uw%d | its copy %s uw%d | guest %s y%d ws%d | gW %d %d' % (t / 2, h['st'], h['y'], h['uw'], c['st'], c['uw'], g['st'], g['y'], g['ws'], wh(H), wh(G)), flush=True)
    bad |= h['uw'] == 0
print('RESULT', 'BAD (the host left the water)' if bad else 'OK', 'div', [x['ds']['ses']['div'] for x in st()])
