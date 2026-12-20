#!/usr/bin/env python3
"""star16.py [--port P] [--level 6] [--mine 3] --map XMAP: issue #16.
The issue's case: two consoles together in a level, P1 takes some red coins and
coins, P2 takes the other red coins, then P1 takes the red-coin star and leaves
with it (P2 may end in a tree, where the lab's teleport cannot move it).
Prints both consoles' counters (g_num_coins / g_num_red_coins / g_num_stage_stars by
slot) each second: P2's must keep every red coin and coin."""
import argparse, json, re, struct, time, urllib.request
import labx

ap = argparse.ArgumentParser()
ap.add_argument('--port', type=int, default=8210)
ap.add_argument('--level', type=int, default=6)
ap.add_argument('--mine', type=int, default=3)
ap.add_argument('--map', required=True)
A = ap.parse_args()
labx.set_port(A.port)
H = 'http://127.0.0.1:%d' % A.port
sym = {}
for line in open(A.map, errors='ignore'):
    m = re.match(r'\s+([0-9A-F]{8}) [0-9A-F]{8} \.bss\s+(g_num_coins|g_num_red_coins|g_num_stage_stars)\s', line)
    if m:
        sym[m.group(2)] = int(m.group(1), 16)


def get(p, raw=False):
    with urllib.request.urlopen(H + p, timeout=8) as r:
        b = r.read()
    return b if raw else json.loads(b)


def post(p):
    urllib.request.urlopen(urllib.request.Request(H + p, data=b'', method='POST'), timeout=8).read()


def counters(i):
    c = struct.unpack('<4h', get('/api/mem?i=%d&kind=ram&addr=%d&len=8' % (i, sym['g_num_coins']), True))
    r = struct.unpack('<4b', get('/api/mem?i=%d&kind=ram&addr=%d&len=4' % (i, sym['g_num_red_coins']), True))
    s = struct.unpack('<4b', get('/api/mem?i=%d&kind=ram&addr=%d&len=4' % (i, sym['g_num_stage_stars']), True))
    return 'coins %s red %s silver %s' % (list(c), list(r), list(s))


def st():
    return get('/api/state')['inst']


def together(I):
    return all(x.get('level') == A.level and x.get('phase') == 1 and x.get('nm') == 1 and x['pl'][0]['on'] for x in I)


post('/api/lab?all=1&cmd=1&arg=%d' % (2 | 1 << 16))
time.sleep(12)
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
J = get('/api/state?acts=1')['inst']
acts = J[1].get('act', [])
before = {a[0] for a in acts if a[1] == 178}
reds = [a for a in acts if a[1] == 289]
coins = [a for a in acts if a[1] == 288][:2]
home = st()[0]['pl'][0]
print('level', A.level, 'red coins', len(reds), 'P1 takes', A.mine, '+ 2 coins, P2 the rest')
for k, a in enumerate(coins + reds):
    who = 0 if k < 2 + A.mine else 1
    labx.place_sync(who, a[2], a[3] + 5, a[4])
    time.sleep(1.5)
    if k == 1 + A.mine:  # P1 done: back where it came in (a Chain Chomp or a Bob-omb took it out before)
        labx.place_sync(0, home['x'], home['y'] + 20, home['z'])
    I = st()
    print('  P%d took %d | P1 lv %s ph %s %s | P2 lv %s ph %s %s' % (who + 1, a[1], I[0].get('level'), I[0].get('phase'), counters(0), I[1].get('level'), I[1].get('phase'), counters(1)), flush=True)
time.sleep(4)
print('before  P1', counters(0))
print('before  P2', counters(1))
time.sleep(6)  # (the star flies to its spot first)
stars = [a for a in get('/api/state?acts=1')['inst'][1].get('act', []) if a[1] == 178 and a[0] not in before]
print('stars', [(a[2], a[3], a[4]) for a in stars])
for t in range(4):
    if not stars or st()[0].get('phase') != 1:
        break
    s = stars[-1]
    labx.place_sync(0, s[2], s[3] - 40 + 40 * t, s[4])
    time.sleep(2)
    J = get('/api/state?acts=1')['inst'][0]
    print('  try', t, 'P1 at', [J['pl'][0][k] for k in ('x', 'y', 'z')], 'state ph', J.get('phase'), 'star now', [(a[0], a[2], a[3], a[4]) for a in J.get('act', []) if a[1] == 178], flush=True)
for k in range(16):
    time.sleep(1)
    I = st()
    print('%2d P1 %s lv %s | P2 %s lv %s ph %s' % (k, counters(0), I[0].get('level'), counters(1), I[1].get('level'), I[1].get('phase')), flush=True)
