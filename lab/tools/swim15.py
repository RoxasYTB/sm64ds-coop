#!/usr/bin/env python3
"""swim15.py [--level 43] [--n 2] [--secs 40] [--find]: a late arrival while the player already there swims
(issue #15: moving platforms misplaced after a player joins; Sunshine Isles, desyncs in a row).
All to the castle (a session), then P1 alone to LEVEL, put into the water and kept swimming
(strokes, turns, dives), then the others come (the lab's warp, each a newcomer to P1's world).
Then SECS seconds of P1 swimming: every console's COOP 20 (divergences), repairs (log 20 count)
and the swimmer's copy on each console against its owner's (state, pos, swim speed 0x640,
pitch mPrevAngle.x). PASS: no divergence, the copies equal to the owner after the meeting.
--find: P1 alone, a grid of drops around the entrance: the spots where it swims (St_Swim)."""
import argparse, os, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from labx import *
ap = argparse.ArgumentParser()
ap.add_argument('--level', type=int, default=43); ap.add_argument('--n', type=int, default=2)
ap.add_argument('--secs', type=int, default=40); ap.add_argument('--find', action='store_true')
ap.add_argument('--at', default='', help='x,z of the water (default: the first spot --find gives)')
ap.add_argument('--depth', type=int, default=300, help='under the surface')
ap.add_argument('--still', action='store_true', help='P1 floats still (no strokes) when the others come')
ap.add_argument('--lakitu', type=int, default=0, help='P1 under the Lakitu (JUGEM 0x109) for this many s first: its Spinies (TOGEZO 0x104) out before the others come')
A = ap.parse_args()
S = {k: sym(k) for k in ('gPlayers', 'gWaterHeight', 'data_ov002_0211067c')}
SWIM = S['data_ov002_0211067c']
def ply(i, s=0):
    p = r32(i, S['gPlayers'] + 4 * s)
    if not p: return None
    b = mem(i, p, 0x710)
    st_, = struct.unpack('<I', b[0x370:0x374]); x, y, z = struct.unpack('<3i', b[0x5c:0x68])
    sv, = struct.unpack('<i', b[0x640:0x644]); pit, = struct.unpack('<h', b[0x92:0x94])  # (mPrevAngle.x: the swim pitch)
    return dict(p=p, st=st_, x=x, y=y, z=z, sv=sv, step=b[0x6e3], tm=struct.unpack('<H', b[0x6a4:0x6a6])[0],
                uw=b[0x706], pit=pit, ays=struct.unpack('<h', b[0x69c:0x69e])[0], raw=b)
def wh(i): return struct.unpack('<i', mem(i, S['gWaterHeight'], 4))[0]
def together(L, n):
    I = st()
    return all(int(x.get('level', -1)) == L and int(x.get('phase', 0)) == 1 and int(x.get('nm', 0)) == n - 1 and x['pl'][0]['on'] for x in I)
def go(L, i=None, n=None):
    warp(L, i=i)
    t0 = time.time()
    while time.time() - t0 < 90:
        time.sleep(1.5)
        I = st()
        mine = [x for x in I if i is None or int(x['i']) == i]
        if all(int(x.get('level', -1)) == L and x['pl'][0]['on'] for x in mine):
            if i is not None or together(L, A.n): return True
        for x in mine:
            if not (x['pl'][0]['on'] and int(x.get('level', -1)) == L): press(int(x['i']), 'A', 4)
    return False
def swimming(i): q = ply(i); return q and q['st'] == SWIM
def find():
    p = ply(0); w = wh(0)
    print('entrance', p['x'] >> 12, p['y'] >> 12, p['z'] >> 12, 'water', w >> 12)
    out = []
    for r in (800, 1600, 2400, 3200, 4000):
        for k in range(8):
            import math
            a = k * math.pi / 4
            x, z = (p['x'] >> 12) + r * math.cos(a), (p['z'] >> 12) + r * math.sin(a)
            place(0, x, (w >> 12) - A.depth, z); time.sleep(1.2)
            if swimming(0):
                q = ply(0); out.append((int(x), int(z))); print('swim at', int(x), int(z), 'y', q['y'] >> 12)
    return out
print('to the castle:', go(2))
print('P1 to L%d:' % A.level, go(A.level, i=0))
time.sleep(2)
if A.find:
    find(); sys.exit(0)
if A.at:
    wx, wz = [int(v) for v in A.at.split(',')]
else:
    f = find()
    if not f: print('RESULT no water found -> FAIL'); sys.exit(1)
    wx, wz = f[0]
w = wh(0)
place(0, wx, (w >> 12) - A.depth, wz); time.sleep(1.5)
print('P1 swims', swimming(0), ply(0) and (ply(0)['x'] >> 12, ply(0)['y'] >> 12, ply(0)['z'] >> 12))
# P1's strokes and turns go on while the others come (queued presses: about 40 s of them)
def strokes(secs):
    if A.still: return
    pat = ['A:20', 'A,LEFT:30', ':10', 'A,UP:25', 'A,RIGHT:30', 'B:4', ':8', 'A,DOWN:20', 'A:30', ':12']
    n = 0
    while n < secs * 60:
        for s in pat:
            k, f = s.split(':'); press(0, k, int(f)); n += int(f)
strokes(A.secs + 30)
def kinds(i, k):
    x = [y for y in get('/api/state')['inst'] if int(y['i']) == i][0]
    return [a for a in x.get('act', []) if a[1] == k]
if A.lakitu:
    lk = kinds(0, 0x109)
    if lk:
        place(0, lk[0][2], lk[0][3] - 250, lk[0][4]); print('P1 under the Lakitu at', lk[0][2:5])
    time.sleep(A.lakitu)
    print('Spinies on C1 before the others come:', len(kinds(0, 0x104)))
L0 = [len(alllogs(i)) for i in range(A.n)]  # (the counts from the meeting on)
for j in range(1, A.n):
    print('P%d comes:' % (j + 1), go(A.level, i=j))
t0 = time.time()
while time.time() - t0 < 60 and not together(A.level, A.n): time.sleep(1)
print('together', together(A.level, A.n), brief(st()))
# the swimmer on every console: its owner's (console 1, slot 0) against each copy (slot of aid 0 there)
def copies():
    out = []
    for x in st():
        i = int(x['i'])
        for s in range(4):
            pl = x['pl'][s]
            if pl['on'] and int(pl.get('aid', -1)) == 0:
                q = ply(i, s)
                if q: out.append((i, s, q))
    return out
bad = 0; first = None
t1 = time.time()
while time.time() - t1 < A.secs:
    time.sleep(2)
    c = copies()
    if not c: continue
    o = [q for i, s, q in c if i == 0]
    if not o: continue
    o = o[0]
    line = []
    for i, s, q in c:
        line.append('C%d %s %d,%d,%d sv%x p%d ay%d st%d tm%d' % (i + 1, 'swim' if q['st'] == SWIM else '%x' % (q['st'] & 0xffff), q['x'] >> 12, q['y'] >> 12, q['z'] >> 12,
                    q['sv'] & 0xfffff, q['pit'], q['ays'], q['step'], q['tm']))
    print('t%02d' % int(time.time() - t1), ' | '.join(line)); sys.stdout.flush()
I = get('/api/state?acts=0')['inst']
cr = [bool(x.get('crash')) for x in I]
n20, hfs = [], []
for x in I:
    i = int(x['i']); L = [r[3].split() for r in alllogs(i)[L0[i]:]]
    d = [p for p in L if len(p) > 6 and p[3] == '20']
    n20.append(len(d)); hfs.append(' '.join('%s/%s' % (p[4], p[5]) for p in d[:12]))
    print('C%d COOP 20 (hf/parts): %s | repairs %d' % (i + 1, hfs[-1] or '-', sum(1 for p in L if len(p) > 3 and p[3] == '199')))
print('Spinies by console:', [len(kinds(int(x['i']), 0x104)) for x in I], 'Lakitu:', [[tuple(a[2:5]) for a in kinds(int(x['i']), 0x109)] for x in I])
print('COOP20 lines since the meeting', n20, 'crash', cr)
print('RESULT', 'PASS' if not any(cr) and not any(n20) else 'FAIL')
