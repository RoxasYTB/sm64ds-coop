#!/usr/bin/env python3
"""coins16.py [--port P] [--level 6] [--how warp|pause|death] [--map XMAP]: issue #16.
Two consoles together in a level; P2 takes red coins and coins, then leaves the
level (the lab's warp, its pause menu's exit, or a fall). Prints both consoles'
counters (g_num_coins / g_num_red_coins / g_num_stage_stars by slot) before and after:
P1's totals must keep what P2 took."""
import argparse, json, re, struct, time, urllib.request

ap = argparse.ArgumentParser()
ap.add_argument('--port', type=int, default=8210)
ap.add_argument('--level', type=int, default=6)
ap.add_argument('--how', default='warp')
ap.add_argument('--map', required=True)
A = ap.parse_args()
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


post('/api/lab?all=1&cmd=1&arg=%d' % (2 | 1 << 16))  # (from the castle: the counters start at 0)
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
I = st()
acts = I[1].get('act', [])
reds = [a for a in acts if a[1] == 289][:2]
coins = [a for a in acts if a[1] == 288][:3]
print('level', A.level, 'red coins here', len([a for a in acts if a[1] == 289]), 'taking', len(reds), 'red', len(coins), 'yellow')
for a in reds + coins:
    post('/api/lab?i=1&cmd=2&x=%d&y=%d&z=%d' % (a[2], a[3] + 5, a[4]))
    time.sleep(1.2)
time.sleep(2)
print('before  P1', counters(0))
print('before  P2', counters(1))
if A.how == 'warp':
    post('/api/lab?i=1&cmd=1&arg=%d' % (2 | 1 << 16))
elif A.how == 'death':
    p = st()[1]['pl'][0]
    post('/api/lab?i=1&cmd=2&x=%d&y=-20000&z=%d' % (p['x'], p['z']))
else:
    post('/api/press?i=1&keys=START&frames=4&gap=30')
    post('/api/press?i=1&tx=128&ty=160&frames=4')  # EXIT COURSE
time.sleep(14)
I = st()
print('after   P1', counters(0), '| P1 level', I[0].get('level'), 'phase', I[0].get('phase'), '| P2 level', I[1].get('level'))
