#!/usr/bin/env python3
"""l5div.py [--level 5] [--n 2] [--who 0] [--spots x,z,ang;...] [--far 600] [--near 90]: the castle 2F
divergences of the warp sweep (doors #5 / #7), the lab's teleport against a walk.
All to LEVEL (the lab's warp), still for --idle s: divergences so far. Then per spot: WHO placed
--far away facing it and walked in (UP), or --near (the sweep's own placement). Each step prints
the COOP 20 lines since, and the spawned objects near the spots (kind, pos) on every console."""
import argparse, math, os, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from labx import *
ap = argparse.ArgumentParser()
ap.add_argument('--level', type=int, default=5); ap.add_argument('--n', type=int, default=2)
ap.add_argument('--who', type=int, default=0); ap.add_argument('--idle', type=int, default=12)
ap.add_argument('--spots', default='6830,-2215,16384;-197,650,0')
ap.add_argument('--mode', default='far,near'); ap.add_argument('--far', type=int, default=600)
ap.add_argument('--near', type=int, default=90); ap.add_argument('--y', default='1175,2200')
ap.add_argument('--watch', default='4230,-1196;-197,748')
A = ap.parse_args()
N20 = {}
def new20():
    out = []
    for i in range(A.n):
        L = alllogs(i)
        k0 = N20.get(i, 0)
        for r in L[k0:]:
            p = r[3].split()
            if len(p) > 6 and p[3] == '20': out.append('C%d hf%s parts%s #%s' % (i + 1, p[4], p[5], p[6]))
        N20[i] = len(L)
    return out
def near():
    W = [tuple(int(v) for v in w.split(',')) for w in A.watch.split(';') if w]
    s = get('/api/state')
    out = []
    for x in s['inst']:
        got = []
        for a in x.get('act', []):
            for wx, wz in W:
                if abs(a[2] - wx) < 400 and abs(a[4] - wz) < 400: got.append('%x@%d,%d,%d' % (a[1], a[2], a[3], a[4]))
        out.append('C%d: %s' % (int(x['i']) + 1, ' '.join(sorted(got))))
    return out
def together():
    I = st()
    return all(int(x.get('level', -1)) == A.level and int(x.get('phase', 0)) == 1 and int(x.get('nm', 0)) == A.n - 1 and x['pl'][0]['on'] for x in I)
def reset():
    warp(A.level)
    for k in range(60):
        time.sleep(1.5)
        if together(): break
        for x in st():
            if not x['pl'][0]['on']: press(int(x['i']), 'A', 4)
    time.sleep(A.idle)
spots = [tuple(int(v) for v in s.split(',')) for s in A.spots.split(';')]
ys = [int(v) for v in A.y.split(',')]
for (sx, sz, ang), y in zip(spots, ys):
    for mode in A.mode.split(','):
        new20(); reset()
        print('--- spot %d,%d %s: after the warp, %d s idle: %s' % (sx, sz, mode, A.idle, new20() or 'no div'))
        dd = [a for a in get('/api/state')['inst'][0].get('act', []) if a[1] in (0x15c, 0x161, 0x162)]
        dd.sort(key=lambda a: abs(a[2] - sx) + abs(a[4] - sz))
        if dd: ang, y = dd[0][5], dd[0][3]
        a = ang * math.pi / 32768; dx, dz = math.sin(a), math.cos(a)
        d = A.far if mode.startswith('far') else A.near
        (place_sync if mode.endswith('sync') else place)(A.who, sx + dx * d, y + 5, sz + dz * d, int(math.atan2(-dx, -dz) * 32768 / math.pi) & 0xffff)
        time.sleep(3)
        print('   placed %d away: %s' % (d, new20() or 'no div'))
        press(A.who, 'UP', 150 if mode.startswith('far') else 50); time.sleep(7)
        print('   walked in: %s' % (new20() or 'no div'))
        for l in near(): print('    ', l)
        sys.stdout.flush()
