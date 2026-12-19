#!/usr/bin/env python3
"""silver17.py [--n 2] [--who 0] [--grab 1] (env XP, XMAP; labx.py): issue #17, Sunshine Isles (level 43).
Everyone into the rec room's painting (level 50, exit to 43), then player WHO takes the five silver
stars (SILVER 0xb3), player GRAB the star they make (0xb2); then everyone back through the painting
(the star now collected). Prints the consoles each step; a crash or a stall stops it (FAIL)."""
import argparse, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from labx import *
ap = argparse.ArgumentParser()
ap.add_argument('--n', type=int, default=2); ap.add_argument('--who', type=int, default=0)
ap.add_argument('--grab', type=int, default=1)
A = ap.parse_args()
PAINT = (2542, 850, -4444)


def bad(I):
    return [int(x['i']) for x in I if x.get('crash')]


def wait_level(L, secs=40, who=None):
    t0 = time.time()
    while time.time() - t0 < secs:
        I = st()
        if bad(I): return 'CRASH'
        xs = I if who is None else [I[k] for k in who]
        if all(int(x.get('level', -1)) == L and int(x.get('phase', 0)) == 1 and x['pl'][0]['on'] for x in xs):
            return 'OK'
        for x in I:  # a message box (silver star, star got): A
            pass
        time.sleep(1)
    return 'TIMEOUT'


def acts(i, ids):
    I = st(True)
    return [a for a in I[i].get('act', []) if a[1] in ids]


def mv(i, x, y, z):
    I = st(); me = I[i]
    mates = [m for m in I if m.get('level') == me.get('level') and int(m.get('phase', 0)) == 1]
    if int(me.get('nm', 0)) > 0 and len(mates) > 1: place_sync(i, x, y, z)
    else: place(i, x, y, z)


def enter_painting(order):
    for i in order:
        mv(i, *PAINT)
        r = wait_level(43, 30, [i])
        print('  P%d into the painting: %s | %s' % (i + 1, r, brief(st())), flush=True)
        if r == 'CRASH': return r
    return 'OK'


def to_rec_room():
    warp(50)
    t0 = time.time()
    while time.time() - t0 < 60:
        I = st()
        if bad(I): return 'CRASH'
        if all(int(x.get('level', -1)) == 50 and int(x.get('phase', 0)) == 1 and int(x.get('nm', 0)) == A.n - 1 for x in I):
            return 'OK'
        time.sleep(1)
    return 'TIMEOUT'


res = []
for rnd in range(2):
    r = to_rec_room(); print('round %d rec room: %s | %s' % (rnd, r, brief(st())), flush=True)
    if r == 'CRASH': res.append(r); break
    r = enter_painting(list(range(A.n)))
    if r == 'CRASH': res.append(r); break
    time.sleep(4)
    r = wait_level(43, 30); print(' together in 43: %s | %s' % (r, brief(st())), flush=True)
    if r != 'OK': res.append(r); break
    if rnd == 0:
        sv = acts(A.who, (0xb3,))
        print(' silver stars:', [tuple(a[2:5]) for a in sv], flush=True)
        for a in sv:
            mv(A.who, a[2], a[3] + 20, a[4]); time.sleep(2.5)
            I = st(); print('  silver at %s: %s' % (tuple(a[2:5]), brief(I)), flush=True)
            if bad(I): res.append('CRASH'); break
        if res: break
        time.sleep(6)
        for k in range(20):
            s = acts(A.grab, (0xb2,))
            if s: break
            time.sleep(1)
        print(' star:', [tuple(a[2:5]) for a in s], flush=True)
        if s:
            a = s[-1]; mv(A.grab, a[2], a[3], a[4]); time.sleep(1)
            for k in range(25):
                time.sleep(1); press(A.grab, 'a', 4)
                I = st()
                if bad(I): break
            print('  star taken: %s' % brief(st()), flush=True)
            if bad(st()): res.append('CRASH'); break
        time.sleep(5)
I = st()
print('RESULT', 'FAIL' if res or bad(I) else 'PASS', res, brief(I))
