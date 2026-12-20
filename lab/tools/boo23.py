#!/usr/bin/env python3
"""boo23.py [--port P] [--near 1] [--secs 60]: issue #23 (Yoshi in the Luigi boss level, 47).
Every console to level 47; the host's player (Yoshi in the lab's save) to the mirror's middle,
the intro talk of the key Boo (BOSS_TERESA 0xd2, daTrs_c) starts with it; --near 1: the other
player then comes to the Boo's side while it fades in (the box opened on the nearest player).
A pressed every second on every console. Prints each second the Boo's state/step, its talk and
closest player slots, each player's state (talk step) on every console, and the box's message id.
PASS: the Boo reaches its chase (state != 8/intro), every player free, both consoles alike."""
import argparse, os, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from labx import *
ap = argparse.ArgumentParser()
ap.add_argument('--port', type=int, default=8230); ap.add_argument('--near', type=int, default=1)
ap.add_argument('--secs', type=int, default=70); ap.add_argument('--shots', default='')
A = ap.parse_args(); set_port(A.port)
S = {k: sym(k) for k in ('g_players', 'st_talk', 's_actor_list')}
def plys(i):
    out = []
    for s in range(4):
        p = r32(i, S['g_players'] + 4 * s)
        if not p: out.append(None); continue
        b = mem(i, p, 0x710)
        st_, = struct.unpack('<I', b[0x370:0x374]); x, y, z = struct.unpack('<3i', b[0x5c:0x68])
        out.append(dict(p=p, talk=st_ == S['st_talk'], step=b[0x6e3], x=x >> 12, y=y >> 12, z=z >> 12, ch=b[0x6c4] if 0 else None))
    return out
def boo(i):
    for a, aid in actors(i, S['s_actor_list']):
        if aid == 0xd2:
            b = mem(i, a, 0x5d0)
            x, y, z = struct.unpack('<3i', b[0x5c:0x68])
            return dict(a=a, st=b[0x5cc], sub=b[0x5ce], cp=struct.unpack('<I', b[0x484:0x488])[0],
                        tp=struct.unpack('<I', b[0x488:0x48c])[0], x=x >> 12, y=y >> 12, z=z >> 12)
    return None
def slot(P, a):
    for k, q in enumerate(P):
        if q and q['p'] == a: return k
    return '-' if a == 0 else '?'
def together(I): return all(x.get('level') == 47 and x.get('phase') == 1 and x.get('nm') == 1 for x in I)
time.sleep(5); warp(47)
t0 = time.time()
while time.time() - t0 < 60 and not together(st()):
    time.sleep(1)
I = st(); print('together', together(I), brief(I))
H = [int(x['i']) for x in I if x.get('host')][0]; G = [int(x['i']) for x in I if not x.get('host')]
time.sleep(3)
P = plys(H); print('players', [(q['x'], q['y'], q['z']) for q in P if q], 'boo', boo(H))
y0 = P[0]['y']
place_sync(H, 0, y0, 0)        # host's player in the middle: the intro starts (x > -700, |pos| < 300)
moved = 0
res = []
for t in range(A.secs):
    time.sleep(1)
    I = st()
    line = []
    for x in I:
        i = int(x['i']); P = plys(i); b = boo(i)
        line.append('c%d boo %s pl %s' % (i, '-' if not b else 'st%d/%d tp%s cp%s (%d,%d)' % (b['st'], b['sub'], slot(P, b['tp']), slot(P, b['cp']), b['x'], b['z']),
                    ' '.join('%s%s' % ('T%d' % q['step'] if q['talk'] else 'f', '(%d,%d)' % (q['x'], q['z'])) for q in P if q)))
    print('%3d %s' % (t, ' || '.join(line)), flush=True)
    b = boo(H)
    if A.near and not moved and b and b['sub'] >= 6:  # the Boo appears: the other player comes beside it
        for g in G:
            place_sync(g, b['x'] + 40, y0, b['z'])
        moved = 1
    if b and b['sub'] >= 9 or t > 25:
        for x in I: press(int(x['i']), 'A', 4)
    if A.shots and t % 10 == 0:
        for x in I: shot(int(x['i']), '%s-%d-c%d.png' % (A.shots, t, int(x['i'])))
    res.append(b)
b = boo(H); P = plys(H)
ok = b is not None and b['st'] not in (8,) and b['sub'] == 0 or (b and b['st'] != boo(H)['st'])
free = all(not q['talk'] for i in range(len(I)) for q in plys(i) if q)
print('END boo', b, 'free', free, 'div', [x['ds']['ses']['div'] for x in I])
