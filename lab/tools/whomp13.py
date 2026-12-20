#!/usr/bin/env python3
"""whomp13.py [--n 2] [--fall 1] [--who 0] [--void 1] [--rejoin 0]: issue #13 (env XP, XMAP; labx.py).
 King Whomp fight, one player falls off, another beats the king and takes the star."""
import os, sys, struct, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import labx as xl
G=xl.sym('g_players'); AL=xl.sym('s_actor_list')
def pp(i,s=0):
    p=xl.r32(i,G+4*s)
    if not p: return None
    b=xl.mem(i,p+0x5c,12); x,y,z=struct.unpack('<3i',b); return (int(x/4096),int(y/4096),int(z/4096),hex(xl.r32(i,p+0x370))[-3:])
def king(i):
    k=[a for a,id in xl.actors(i,AL) if id==0xa5]
    if not k: return None
    a=k[0]; b=xl.mem(i,a+0x39c,0x80)
    pos=struct.unpack('<3i',xl.mem(i,a+0x5c,12))
    return dict(a=a,pl=[hex(x) for x in struct.unpack('<4I',b[:16])],pounder=hex(struct.unpack('<I',b[0x10:0x14])[0]),
        st=struct.unpack('<I',b[0x14:0x18])[0],near=b[0x3ec-0x39c],hp=b[0x401-0x39c],pos=tuple(int(v/4096) for v in pos),
        sub=xl.mem(i,a+0x40c,1)[0],pd=xl.mem(i,a+0x3f0,0x20).hex())
def vmin():
    s = xl.get('/api/state?acts=0')
    return min(i.get('frames', 0) for i in s['inst']) if s else -1
def dsw(sec):
    g = vmin() + sec * 60; lim = time.time() + 20 * sec
    while vmin() < g and time.time() < lim: time.sleep(0.05)
import argparse, sys
ap = argparse.ArgumentParser()
ap.add_argument('--n', type=int, default=2)
ap.add_argument('--fall', type=int, default=1)      # console that falls off (-1: none)
ap.add_argument('--who', type=int, default=0)       # console that beats the king
ap.add_argument('--talk', type=int, default=None)   # console that hears the intro
ap.add_argument('--void', type=int, default=1)      # 1: into the void (a death), 0: onto the ground below
ap.add_argument('--rejoin', type=int, default=0)    # the faller warps back into WF before the pound
ap.add_argument('--tag', default='w')
A = ap.parse_args()
if A.talk is None: A.talk = A.who
def info(tag):
    I = xl.st(); out = []
    for x in I:
        i = int(x['i']); k = king(i) if x.get('pl') and x['pl'][0]['on'] else None
        out.append('C%d L%s ph%s nm%s F%s %s king=%s div=%s' % (i, x.get('level'), x.get('phase'), x.get('nm'), x.get('F'),
                   'CRASH' if x.get('crash') else '', k and (k['st'], k['sub'], k['hp']), x.get('ds', {}).get('cur', {}).get('div')))
    print(tag, ' | '.join(out)); sys.stdout.flush(); return I
def onl(i, lv):
    I = xl.st(); x = I[i]
    return x.get('level') == lv and x.get('pl') and x['pl'][0]['on']
for t in range(4):
    xl.warp(7, 1); dsw(9)
    I = xl.st()
    if all(x.get('level') == 7 and x.get('phase') == 1 and x.get('nm') == A.n - 1 for x in I): break
    if all(x.get('level') == 7 for x in I):
        dsw(6); I = xl.st()
        if all(x.get('phase') == 1 and x.get('nm') == A.n - 1 for x in I): break
    for i in range(A.n): xl.press(i, 'A', 4)
    dsw(2)
info('start')
C0 = {int(x['i']): (x.get('crash') or {}).get('frame') for x in xl.st()}
LV = xl.sym('g_num_lives')
xl.poke(LV, 20, 0xffffff00); dsw(0.4)
xl.place(A.talk, 404, 3520, 405, 0x2000); dsw(0.6)
xl.press(A.talk, 'DOWN', 12); dsw(1.5)
if king(A.talk)['st'] == 0 and king(A.talk)['sub'] == 0:
    xl.place(A.talk, 450, 3520, 450, 0x2000); dsw(1.5)
for k in range(16):
    k0 = king(A.talk)
    if k0 and k0['st'] != 0: break
    xl.press(A.talk, 'A', 4); dsw(1.0)
k0 = king(A.who); print('king', k0)
xl.poke(k0['a'] + 0x400, 0x100, 0xffff00ff); dsw(0.4)
others = [i for i in range(A.n) if i not in (A.who, A.fall)]
for i in others:
    xl.place(i, 3000 + 60 * i, 300, 4400, 0x2000); dsw(0.35)
if A.who != A.talk:
    xl.place(A.who, 404, 3520, 405, 0x2000); dsw(0.35)
if A.fall >= 0:
    xl.place(A.fall, *((7000, 300, 7000) if A.void else (2500, 300, 4000))); dsw(0.35)
if A.rejoin and A.fall >= 0:
    for k in range(80):
        if onl(A.fall, 1): break
        dsw(0.5)
    info('fallen')
    dsw(2); xl.warp(7, 1, i=A.fall)
    for k in range(80):
        if onl(A.fall, 7): break
        if k % 4 == 3: xl.press(A.fall, 'A', 4)
        dsw(0.5)
    dsw(3); info('back')
def lying():
    aside = 0
    for k in range(400):
        k1 = king(A.who)
        if k % 20 == 0: print(' wait', k, [pp(i) for i in range(A.n)], k1 and (k1['st'], k1['sub'], k1['hp']))
        if k1 is None or k1['st'] == 6: return k1
        if k1['st'] in (3, 4, 5) and not aside:
            xl.place(A.who, 684 + 300, 3520, 685 - 300, 0x2000); aside = 1
        if k1['st'] in (1, 2) and k % 30 == 29:
            xl.place(A.who, 404, 3520, 405, 0x2000); aside = 0
        dsw(0.08)
kk = lying()
info('lying')
BX, BZ = kk['pos'][0] - 180, kk['pos'][2] - 180
xl.place(A.who, BX, 3800, BZ); time.sleep(0.15); xl.press(A.who, 'R', 6)
for k in range(60):
    dsw(0.5)
    k1 = king(A.who)
    if k < 12 or k % 10 == 0: print(' pound', k, [pp(i) for i in range(A.n)], k1 and (k1['st'], k1['sub'], k1['hp'], k1['pounder']))
    if k1 and k1['st'] == 8: xl.press(A.who, 'A', 4)
    if k1 is None or k1['st'] >= 9: break
info('beaten')
dsw(1.5)
s = xl.get('/api/state?acts=1')
stars = [(int(x['i']), a) for x in s['inst'] for a in x.get('act', []) if a[1] == 0xb2 and a[6] == -1]
print('stars', stars)
mine = [a for i, a in stars if i == A.who and a[7] != 103]
if mine:
    a = mine[-1]
    for k in range(3):
        xl.place(A.who, a[2], a[3] - 60, a[4]); dsw(0.3); xl.press(A.who, 'A', 6); dsw(1.5)
bad = 0
for k in range(24):
    dsw(1); I = info('after%02d' % k)
    if any(x.get('crash') and x['crash'].get('frame') != C0.get(int(x['i'])) for x in I): bad = 1; break
    if k % 3 == 2:
        for i in range(A.n): xl.press(i, 'A', 4)
for i in range(A.n): xl.shot(i, '%s_c%d.png' % (A.tag, i))
print('RESULT', 'CRASH' if bad else 'ok')
