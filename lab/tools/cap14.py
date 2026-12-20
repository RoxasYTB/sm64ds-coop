#!/usr/bin/env python3
"""cap14.py [--port P] [--level 25] [--star 1] [--who 0] [--cap 0]: issues #14 / #15 (the cap loop).
Two consoles together in a level with caps; one player (--who, Yoshi in
the lab's saves) is put on the nearest cap of --cap's character. Prints
every half second, for 12 s, that player's form and animation and the caps
at that spot: a loop shows as new caps made there again and again."""
import argparse, json, math, time, urllib.request

ap = argparse.ArgumentParser()
ap.add_argument('--port', type=int, default=8200)
ap.add_argument('--level', type=int, default=25)  # (THI: a Mario cap by the start; BBH's are in the basement)
ap.add_argument('--star', type=int, default=1)
ap.add_argument('--who', type=int, default=0)
ap.add_argument('--cap', type=int, default=0, help='the cap character (param1 >> 8): 0 Mario, 1 Luigi, 2 Wario')
A = ap.parse_args()
H = 'http://127.0.0.1:%d' % A.port


def get(p):
    with urllib.request.urlopen(H + p, timeout=8) as r:
        return json.loads(r.read())


def post(p):
    urllib.request.urlopen(urllib.request.Request(H + p, data=b'', method='POST'), timeout=8).read()


def st(acts=False):
    return get('/api/state' + ('?acts=1' if acts else '?acts=0'))['inst']


def together(I):
    return all(x.get('level') == A.level and x.get('phase') == 1 and x.get('nm') == 1 and x['pl'][0]['on'] for x in I)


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
I = st(True)
print('together', together(I), 'chars', [x['pl'][0].get('ch') for x in I])
caps = [a for a in I[A.who]['act'] if a[1] == 269]
print('caps', [(a[2], a[3], a[4], a[7]) for a in caps])
me = I[A.who]['pl'][0]
mine = [a for a in caps if (a[7] >> 8) & 0xff == A.cap]
c = min(mine, key=lambda a: math.hypot(a[2] - me['x'], a[4] - me['z'])) if mine else None
print('cap taken', c[:8] if c else None)
if c:
    post('/api/lab?i=%d&cmd=2&x=%d&y=%d&z=%d' % (A.who, c[2], c[3] + 10, c[4]))
seen = set()
for k in range(24):
    time.sleep(0.5)
    I = st(True)
    q = I[A.who]['pl'][0]
    near = [a[0] for a in I[A.who].get('act', []) if a[1] == 269 and c and math.hypot(a[2] - c[2], a[4] - c[4]) < 300]
    new = [u for u in near if u not in seen]
    seen.update(near)
    print('%4.1f P%d ch %s form %s anim %s | caps there %d, new %d' % (k * 0.5, A.who + 1, q.get('ch'), q.get('form'), q.get('bcaIdx'), len(near), len(new if k else [])))
print('RESULT', 'LOOP (caps made again and again)' if len(seen) > len(near) + 2 else 'no loop')
