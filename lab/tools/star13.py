#!/usr/bin/env python3
"""star13.py [--port P] [--level 7] [--star 1] [--fall X,Y,Z]: issue #13.
Two consoles together in a level; P1 goes elsewhere (--fall: placed there,
e.g. below WF's fortress), P2 takes every red coin, then the red coins'
star once it spawns. Prints each console's state every second for 30 s
after the star: a crash or a stall shows (pc in /api/state when frozen)."""
import argparse, json, time, urllib.request

ap = argparse.ArgumentParser()
ap.add_argument('--port', type=int, default=8200)
ap.add_argument('--level', type=int, default=7)
ap.add_argument('--star', type=int, default=1)
ap.add_argument('--fall', default='')
A = ap.parse_args()
H = 'http://127.0.0.1:%d' % A.port


def get(p):
    with urllib.request.urlopen(H + p, timeout=8) as r:
        return json.loads(r.read())


def post(p):
    urllib.request.urlopen(urllib.request.Request(H + p, data=b'', method='POST'), timeout=8).read()


def st():
    return get('/api/state')['inst']


def together(I):
    return all(x.get('level') == A.level and x.get('phase') == 1 and x.get('nm') == 1 and x['pl'][0]['on'] for x in I)


def brief(I):
    return ' | '.join('P%d L%s ph%s nm%s tick%s F%s' % (x['i'] + 1, x.get('level'), x.get('phase'), x.get('nm'), x.get('tick'), x.get('F')) for x in I)


post('/api/lab?all=1&cmd=1&arg=%d' % (A.level | A.star << 16))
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
print('together', together(I), brief(I))
if A.fall:
    x, y, z = (int(v) for v in A.fall.split(','))
    post('/api/lab?i=0&cmd=2&x=%d&y=%d&z=%d' % (x, y, z))
    time.sleep(3)
J = get('/api/state?acts=1')['inst']
before = {a[0] for a in J[1].get('act', []) if a[1] == 178}
reds = [a for a in J[1].get('act', []) if a[1] == 289]
print('red coins', len(reds))
for a in reds:
    post('/api/lab?i=1&cmd=2&x=%d&y=%d&z=%d' % (a[2], a[3] + 5, a[4]))
    time.sleep(1.5)
time.sleep(4)
stars = [a for a in get('/api/state?acts=1')['inst'][1].get('act', []) if a[1] == 178 and a[0] not in before]
print('stars', [(a[2], a[3], a[4], a[6]) for a in stars])
if stars:
    s = stars[-1]
    post('/api/lab?i=1&cmd=2&x=%d&y=%d&z=%d' % (s[2], s[3] - 20, s[4]))
last = None
for k in range(30):
    time.sleep(1)
    I = st()
    t = [x.get('tick') for x in I]
    print('%2d %s' % (k, brief(I)), 'FROZEN' if t == last else '')
    last = t
    for x in I:
        if x.get('crash') or x.get('pc'):
            print('  P%d' % (x['i'] + 1), {k2: x.get(k2) for k2 in ('crash', 'pc', 'lr')})
