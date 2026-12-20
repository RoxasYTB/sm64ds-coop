#!/usr/bin/env python3
"""exit4.py [--port P] [--n 4] [--level 6] [--who 1] [--back]: the pause menu's Exit Course in a session.
Every console in LEVEL together; console WHO presses START and taps Exit Course (the course page's
4th button, stage_scene.cpp MENU_ROW_Y(24, 3) = y 144..175). Checks, at once and 20 s on:
  the leaver   in the castle's 1st floor (level 2, exit_course's load_level_no_return), its player on,
               no crash, its pause closed;
  the others   still in LEVEL, the session of the N-1 (phase 1, nm N-2), no COOP 20 (div);
with --back the leaver is warped back (lab cmd 1, that console alone) and the N meet again, no div.
One RESULT line: PASS or FAIL with the reasons."""
import argparse, json, time, urllib.request

ap = argparse.ArgumentParser()
ap.add_argument('--port', type=int, default=8100)
ap.add_argument('--n', type=int, default=4)
ap.add_argument('--level', type=int, default=6)
ap.add_argument('--who', type=int, default=1)
ap.add_argument('--back', action='store_true')
A = ap.parse_args()
H = 'http://127.0.0.1:%d' % A.port
CASTLE_1F = 2
EXIT_TAP = (128, 160)  # (the button's middle: x 8..247, y 144..175)
LOGN = {}


def get(p, raw=False):
    for _ in range(4):
        try:
            with urllib.request.urlopen(H + p, timeout=8) as r:
                b = r.read()
            return b if raw else json.loads(b)
        except Exception:
            time.sleep(0.5)
    return None


def post(p):
    try:
        urllib.request.urlopen(urllib.request.Request(H + p, data=b'', method='POST'), timeout=8).read()
    except Exception:
        pass


def st():
    s = get('/api/state?acts=0')
    return s['inst'] if s else []


def on(x):
    return bool(x.get('pl')) and x['pl'][0]['on']


def together(I, L, members):
    return all(I[i].get('level') == L and I[i].get('phase') == 1 and I[i].get('nm') == len(members) - 1 and on(I[i]) for i in members)


def coop(i):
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


def divs(i):
    return [s for s in coop(i) if len(s.split()) > 3 and s.split()[3] == '20']


def gather(L, members, tmo=90):
    t0 = time.time()
    while time.time() - t0 < tmo:
        I = st()
        if any(x.get('crash') for x in I):
            return 'CRASH'
        if len(I) == A.n and together(I, L, members):
            return 'OK'
        el = time.time() - t0
        for i in members:
            x = I[i] if i < len(I) else {}
            if el > 1.5 and not (on(x) and x.get('level') == L):
                post('/api/press?i=%d&keys=A&frames=4' % i)  # (the star select)
        if L == 3 and el > 4:  # (the courtyard opens on the pause menu: Continue)
            for i in members:
                if I[i].get('phase') != 1:
                    post('/api/press?i=%d&tx=128&ty=135&frames=4' % i)
        time.sleep(0.25)
    return 'wait'


def line(I):
    return ' '.join('%d:%s/%s/%s/%s%s' % (x['i'], x.get('level'), x.get('phase'), x.get('nm'), int(on(x)), '/H' if x.get('host') else '') for x in I)


bad = []
everyone = list(range(A.n))
others = [i for i in everyone if i != A.who]
post('/api/lab?all=1&cmd=1&arg=%d' % (A.level | 1 << 16))
g = gather(A.level, everyone)
I = st()
print('together', g, line(I), flush=True)
if g != 'OK':
    print('RESULT FAIL (no session before the exit: %s)' % g)
    raise SystemExit(1)
time.sleep(3)
for i in everyone:
    coop(i)  # (what came before)
post('/api/press?i=%d&keys=START&frames=4' % A.who)
time.sleep(1.5)
t0 = time.time()
while time.time() - t0 < 20 and st()[A.who].get('level') == A.level:
    post('/api/press?i=%d&tx=%d&ty=%d&frames=4' % (A.who, EXIT_TAP[0], EXIT_TAP[1]))
    time.sleep(1.0)
time.sleep(20)
I = st()
print('after exit', line(I), flush=True)
if any(x.get('crash') for x in I):
    bad.append('crash %s' % [x['i'] for x in I if x.get('crash')])
x = I[A.who]
if x.get('level') != CASTLE_1F or not on(x):
    bad.append('leaver not in the castle 1F (level %s on %d)' % (x.get('level'), int(on(x))))
if A.n > 2 and not together(I, A.level, others):
    bad.append('the others not together (%s)' % line([I[i] for i in others]))
if A.n == 2 and not (I[others[0]].get('level') == A.level and on(I[others[0]])):
    bad.append('the other left its level')
for i in everyone:
    d = divs(i)
    if d:
        bad.append('div on %d: %s' % (i, d[:2]))
if A.back:
    post('/api/lab?i=%d&cmd=1&arg=%d' % (A.who, A.level | 1 << 16))
    g = gather(A.level, everyone)
    time.sleep(15)
    I = st()
    print('back', g, line(I), flush=True)
    if g != 'OK':
        bad.append('no meeting again (%s)' % g)
    for i in everyone:
        d = divs(i)
        if d:
            bad.append('div after the return on %d: %s' % (i, d[:2]))
print('RESULT', 'PASS' if not bad else 'FAIL', '; '.join(bad))
