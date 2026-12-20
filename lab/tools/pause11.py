#!/usr/bin/env python3
"""pause11.py [--port P] [--level 6] [--map XMAP]: issue #11 (the locked pause).
Two consoles together in a level; P2 reads a sign, and while its message is
open P1 presses START: P1's pause menu must open (g_game_paused), and the
consoles must not diverge (no COOP 20 line) once P1 closes it and P2's
message ends."""
import argparse, json, math, re, struct, time, urllib.request

ap = argparse.ArgumentParser()
ap.add_argument('--port', type=int, default=8200)
ap.add_argument('--level', type=int, default=6)
ap.add_argument('--map', required=True)
ap.add_argument('--nostart', action='store_true')  # (the control: no START)
ap.add_argument('--actor', type=int, default=184)  # (a sign)
A = ap.parse_args()
H = 'http://127.0.0.1:%d' % A.port
NAMES = ('g_game_paused', 'g_next_actor_update_mask', 'g_msg_box_open')
sym = {}
for line in open(A.map, errors='ignore'):
    m = re.match(r'(?:#>|\s+)([0-9A-F]{8})\s.*?\b(\w+)\b', line)
    if m and m.group(2) in NAMES:
        sym.setdefault(m.group(2), int(m.group(1), 16))
    else:
        m = re.match(r'\s+([0-9A-F]{8}) [0-9A-F]{8} \.\w+\s+(\w+)\s', line)
        if m and m.group(2) in NAMES:
            sym.setdefault(m.group(2), int(m.group(1), 16))
LOGN = {}


def get(p, raw=False):
    with urllib.request.urlopen(H + p, timeout=8) as r:
        b = r.read()
    return b if raw else json.loads(b)


def post(p):
    urllib.request.urlopen(urllib.request.Request(H + p, data=b'', method='POST'), timeout=8).read()


def rd(i, name, n):
    b = get('/api/mem?i=%d&kind=ram&addr=%d&len=%d' % (i, sym[name], n), True)
    return int.from_bytes(b, 'little')


def vals(i):
    return 'paused %d mask %08x box %d' % (rd(i, 'g_game_paused', 1), rd(i, 'g_next_actor_update_mask', 4), rd(i, 'g_msg_box_open', 1))


def coop_lines(i):
    out = []
    while True:
        r = get('/api/log?i=%d&coop=1&after=%d&max=2000' % (i, LOGN.get(i, 0)))
        if not r:
            break
        for n, fr, t, s in r:
            LOGN[i] = n
            out.append(s)
        if len(r) < 2000:
            break
    return out


def st():
    return get('/api/state')['inst']


def together(I):
    return all(x.get('level') == A.level and x.get('phase') == 1 and x.get('nm') == 1 and x['pl'][0]['on'] for x in I)


print('symbols', {k: hex(v) for k, v in sym.items()})
post('/api/lab?all=1&cmd=1&arg=%d' % (A.level | 1 << 16))
time.sleep(3)
for _ in range(60):
    I = st()
    if together(I):
        break
    for x in I:
        if not x['pl'][0]['on']:
            post('/api/press?i=%d&keys=A&frames=4' % x['i'])
    time.sleep(1.5)
time.sleep(3)
for i in range(2):
    coop_lines(i)  # (the log so far: only what follows counts)
I = get("/api/state?acts=1")["inst"]
signs = [a for a in I[1].get('act', []) if a[1] == A.actor]
print('level', A.level, 'signs', len(signs), 'together', together(I))
p2 = I[1]['pl'][0]
s = min(signs, key=lambda a: math.hypot(a[2] - p2['x'], a[4] - p2['z']))
ay = s[5] * math.pi / 32768
x, z = s[2] + 70 * math.sin(ay), s[4] + 70 * math.cos(ay)
post('/api/lab?i=1&cmd=2&x=%d&y=%d&z=%d&arg=%d' % (x, s[3] + 10, z, (s[5] + 0x8000) & 0xffff))
time.sleep(1)
for _ in range(4):
    post('/api/press?i=1&keys=A&frames=4')
    time.sleep(0.8)
    if rd(1, 'g_msg_box_open', 1):
        break
time.sleep(1)
print('P2 reads  P1', vals(0), '| P2', vals(1))
if not A.nostart:
    post('/api/press?i=0&keys=START&frames=4')
time.sleep(1.5)
p1 = rd(0, 'g_game_paused', 1)
print('P1 START  P1', vals(0), '| P2', vals(1))
print('RESULT pause during the other\'s message:', 'OPENS' if p1 else 'LOCKED')
if p1:
    post('/api/press?i=0&keys=START&frames=4')  # (closes it)
    time.sleep(2)
for _ in range(12):
    if not rd(1, 'g_msg_box_open', 1):
        break
    post('/api/press?i=1&keys=A&frames=4')
    time.sleep(0.8)
time.sleep(5)
print('after     P1', vals(0), '| P2', vals(1))
div = []
for i in range(2):
    for ln in coop_lines(i):
        p = ln.split()
        if len(p) > 3 and p[3] == '20':
            div.append('P%d: %s' % (i + 1, ln))
print('DIV', len(div), div[:3])
