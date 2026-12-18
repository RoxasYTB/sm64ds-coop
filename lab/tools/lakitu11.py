#!/usr/bin/env python3
"""lakitu11.py --mode 1|2 [--n 2] [--who 0] [--other 1,..]: issue #11, the castle-grounds Lakitu.
Flags cleared (Lakitu's talk not done, main door locked), all to the castle grounds.
mode 2: player WHO pushes the locked main door (its message open), then the OTHERS go to the bridge (z>0).
mode 1: WHO reads the door, closes it, walks back to the bridge (Lakitu comes down), the OTHERS step
        onto the bridge right then, nearer to Lakitu.
Then 25 s: every console's Lakitu state / talker, each player's state; PASS when WHO got Lakitu's
message on its console and nobody stays frozen (St_NoControl kind 0x12) at the end."""
import argparse, os, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from labx import *
ap = argparse.ArgumentParser()
ap.add_argument('--mode', type=int, default=2); ap.add_argument('--n', type=int, default=2)
ap.add_argument('--who', type=int, default=0); ap.add_argument('--other', default='')
ap.add_argument('--shots', default='')
A = ap.parse_args()
oth = [int(v) for v in A.other.split(',')] if A.other else [i for i in range(A.n) if i != A.who]
S = {k: sym(k) for k in ('gSaveBlock', 'gPlayers', 'sActorList', 'data_ov002_0211022c', 'data_ov002_0211046c',
                         'data_0209d660', 'data_ov085_021307e0', 'data_ov085_02130800', 'data_ov085_02130810',
                         'data_ov085_02130830', 'data_ov085_02130790')}
LST = {S['data_ov085_021307e0']: 'hidden', S['data_ov085_02130800']: 'fly', S['data_ov085_02130810']: 'talk',
       S['data_ov085_02130830']: 'leave', S['data_ov085_02130790']: 'arrive'}
SB = S['gSaveBlock']
def plst(i):
    out = []
    for s in range(4):
        p = r32(i, S['gPlayers'] + 4 * s)
        if not p: out.append(None); continue
        st_ = r32(i, p + 0x370); b = mem(i, p + 0x708, 4)
        nm = {S['data_ov002_0211022c']: 'NoCtl', S['data_ov002_0211046c']: 'Talk'}.get(st_, '%x' % (st_ & 0xffff))
        if nm == 'NoCtl': nm += '%x' % b[2]
        out.append((p, nm))
    return out
def lak(i):
    for a, id_ in actors(i, S['sActorList']):
        if id_ == 235:
            b = mem(i, a, 0x2e0)
            stp, = struct.unpack('<I', b[0x1ec:0x1f0]); tp, = struct.unpack('<I', b[0x2a0:0x2a4])
            var, = struct.unpack('<i', b[0x2d0:0x2d4]); ts, = struct.unpack('<i', b[0x2d8:0x2dc])
            if var == 1:
                return LST.get(stp, '%x' % stp), tp, ts
    return None
def show(tag):
    I = st()
    line = []
    for x in I:
        i = int(x['i']); pl = plst(i); lk = lak(i)
        who = '-'
        if lk and lk[1]:
            who = 'P?'
            for s, q in enumerate(pl):
                if q and q[0] == lk[1]: who = 'slot%d' % s
        msg = mem(i, S['data_0209d660'], 1)[0]
        line.append('C%d[msg%d lak=%s/%s ts%s | %s]' % (i + 1, msg, lk[0] if lk else None, who, lk[2] if lk else '',
                    ' '.join(q[1] if q else '.' for q in pl)))
    print(tag, brief(I)); print('   ', ' '.join(line)); sys.stdout.flush()
    return I
def together(L):
    I = st()
    return all(int(x.get('level', -1)) == L and int(x.get('phase', 0)) == 1 and int(x.get('nm', 0)) == A.n - 1 and x['pl'][0]['on'] for x in I)
# the flags: Lakitu's talk not done (0x20000), no "Lakitu come" (0x10000); the main door locked (key 5: 0x40, 0x2000)
for x in (0, 1):
    poke(SB + 4, 0, ~0x2040); time.sleep(0.3)
    poke(SB + 8, 0, ~0x30000); time.sleep(0.3)
warp(1)
for k in range(60):
    time.sleep(2)
    if together(1): break
    for x in st():
        if not x['pl'][0]['on']: press(int(x['i']), 'A', 4)
time.sleep(3)
show('start')
def door(i):
    place(i, 0, 790, -930, 0x8000); time.sleep(0.4)
    for k in range(6):
        press(i, 'UP', 30); time.sleep(1.0)
        if mem(i, S['data_0209d660'], 1)[0]: return True
    return False
def bridge(i, z=300, x=0):
    place(i, x, 1150, z, 0x8000)   # (the bridge: y 790-970 for z 0..1600; the moat below)
t0 = time.time()
if A.mode == 2:
    print('door msg', door(A.who)); show('at door')
    time.sleep(0.5)
    for j in oth: bridge(j, 300 + 100 * j, 100 * j)
    show('others on bridge')
    time.sleep(3)
    show('others on bridge +3s')
    for k in range(10):
        if not mem(A.who, S['data_0209d660'], 1)[0]: break
        press(A.who, 'A', 4); time.sleep(1.2)
    show('door closed')
    bridge(A.who, 100)
elif A.mode == 1:
    print('door msg', door(A.who)); time.sleep(1)
    for k in range(10):
        if not mem(A.who, S['data_0209d660'], 1)[0]: break
        press(A.who, 'A', 4); time.sleep(1.2)
    show('door closed')
    bridge(A.who, 100)
    for k in range(40):
        time.sleep(0.25)
        lk = lak(A.who)
        if lk and lk[0] != 'hidden': break
    show('lakitu moved for who')
    for j in oth: bridge(j, 800, 80 * j)   # nearer to Lakitu (z 2200 y 1088)
    show('others on bridge')
got = False
for k in range(26):
    time.sleep(1)
    I = show('t%02d' % k)
    if A.shots and k in (3, 10, 20):
        for x in I: shot(int(x['i']), '%s_t%02d_c%d.png' % (A.shots, k, int(x['i']) + 1))
    m = mem(A.who, S['data_0209d660'], 1)[0]
    lk = lak(A.who)
    me = r32(A.who, S['gPlayers'])
    if lk and lk[1] == me and (lk[0] == 'leave' or (lk[0] == 'talk' and lk[2] >= 1)): got = True  # its box went up for WHO
    if m: press(A.who, 'A', 4)  # the message, read on
frozen = []
for x in st():
    i = int(x['i'])
    for s, q in enumerate(plst(i)):
        if q and q[1].startswith('NoCtl12'): frozen.append('C%d slot%d' % (i + 1, s))
I = get('/api/state?acts=0')['inst']
div = [x['ds']['all'].get('div') for x in I]; cr = [bool(x.get('crash')) for x in I]
print('div', div, 'crash', cr)
if any(cr) or any(div): frozen.append('div/crash')
print('RESULT talk-to-who %s frozen %s ->' % (got, frozen or 'none'), 'PASS' if got and not frozen else 'FAIL')
