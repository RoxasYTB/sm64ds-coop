#!/usr/bin/env python3
"""ptrans.py: the transitions as players take them, timed from the lab's timeline (/api/tr,
emulated vblanks of each console).

usage: ptrans.py --port P --n N [--reps 3] [--json OUT.jsonl] KIND...
  door      castle 1F (2): every player through the front door to the grounds (1) at once
  painting  castle 1F: every player into Bob-omb Battlefield's painting (6) at once, the star
            select's A pressed together on all
  death     Bob-omb Battlefield: player 1 falls out (the death, the castle again)
Per console, from its trigger (the last lab command / key it got before its level changed):
  out    the trigger -> its level changes (the door, the fade, the dance)
  black  the frozen picture of its load (game ticks 6 vblanks or more apart)
  in     the trigger -> its player is in the new level
  tog    the trigger -> the session holds every console that went (door / painting)
  alone  in -> together (the wait for the slowest console)
  stay   (death) the other consoles' lost vblanks in session, 4 s from the trigger
One line per run, a JSON object per run in --json.
"""
import argparse, json, math, statistics, threading, time, urllib.request

ap = argparse.ArgumentParser()
ap.add_argument('--port', type=int, default=8100)
ap.add_argument('--n', type=int, default=2)
ap.add_argument('--reps', type=int, default=3)
ap.add_argument('--json', default='')
ap.add_argument('kinds', nargs='+')
A = ap.parse_args()
H = 'http://127.0.0.1:%d' % A.port
VB = 1000 / 59.8261
EXIT, ROOM, DOOR, STAR = 0x15d, 0x15c, 0x161, 178


def get(path, t=8, raw=False):
    for _ in range(4):
        try:
            with urllib.request.urlopen(H + path, timeout=t) as r:
                d = r.read()
                return d.decode() if raw else json.loads(d)
        except Exception:
            time.sleep(0.5)
    return '' if raw else None


def post(path, t=8):
    try:
        req = urllib.request.Request(H + path, data=b'', method='POST')
        with urllib.request.urlopen(req, timeout=t) as r:
            return json.loads(r.read() or b'{}')
    except Exception:
        return None


def state(acts=False):
    for _ in range(5):
        s = get('/api/state' + ('' if acts else '?acts=0'))
        if s and 'inst' in s:
            return s['inst']
        time.sleep(1)
    return []


def now():
    return get('/api/trnow') or [0] * A.n


K = ('fr vbl tick keys cmd F level area phase nm on conn hN hMs son a0 a1 a2 a3').split()


def tr(i, frm):
    out = []
    for ln in get('/api/tr?i=%d&from=%d' % (i, frm), t=20, raw=True).splitlines():
        v = [int(x) for x in ln.split()]
        if len(v) < 31:
            continue
        d = dict(zip(K, v[:19]))
        d['p'] = [v[19 + 3 * k:22 + 3 * k] for k in range(4)]
        out.append(d)
    return out


def together(I, L, who=None):
    who = range(A.n) if who is None else who
    return all(I[i].get('level') == L and I[i].get('phase') == 1 and I[i].get('nm') == len(who) - 1 and I[i]['pl'][0]['on'] for i in who)


def warp_all(L, star=0):
    post('/api/lab?all=1&cmd=1&arg=%d' % (L | (star + 1) << 16))
    t0 = time.time()
    while time.time() - t0 < 90:
        I = state()
        if len(I) == A.n and together(I, L):
            return True
        if time.time() - t0 > 1.5:
            for x in I:
                if not (x['pl'][0]['on'] and x.get('level') == L):
                    post('/api/press?i=%d&keys=A&frames=4' % x['i'])
        time.sleep(0.4)
    return False


def place(i, x, y, z, ang=None):
    """as tools/warpsweep.py: in a session, on every console at one session frame (cmd 7)"""
    I = state()
    me = I[i]
    mates = [q for q in I if q.get('level') == me.get('level') and q.get('phase') == 1 and q.get('nm', 0) > 0]
    if me.get('phase') == 1 and me.get('nm', 0) > 0 and len(mates) > 1:
        if ang is None:
            ang = int(me['pl'][0]['ry'])
        tf = max(int(q['F']) for q in mates) + 20
        arg = (tf & 0xffff) | (int(me['aid']) & 3) << 16 | ((ang & 0xffff) >> 4) << 18
        for q in mates:
            post('/api/lab?i=%d&cmd=7&x=%g&y=%g&z=%g&arg=%d' % (q['i'], x, y, z, arg))
        t0 = time.time()
        while time.time() - t0 < 6 and int(state()[i].get('F', 0)) <= tf:
            time.sleep(0.1)
        return
    q = '/api/lab?i=%d&cmd=2&x=%g&y=%g&z=%g' % (i, x, y, z)
    if ang is not None:
        q += '&arg=%d' % (ang & 0xffff)
    post(q)


def find(kind, pred):
    I = state(True)
    for a in (I[0].get('act', []) if I else []):
        if a[1] == kind and pred(a):
            return dict(x=a[2], y=a[3], z=a[4], ay=a[5], prm=a[7] if len(a) > 7 else 0, ax=a[8] if len(a) > 9 else 0)
    return None


def go_exit(i, w):
    ax = w['ax'] * math.pi / 32768
    a = w['ay'] * math.pi / 32768
    n = (-math.cos(ax) * math.sin(a), math.sin(ax), math.cos(ax) * math.cos(a))
    place(i, w['x'] + 45 * n[0], w['y'] + 45 * n[1], w['z'] + 45 * n[2])
    time.sleep(0.35)
    place(i, w['x'] - 45 * n[0], w['y'] - 45 * n[1], w['z'] - 45 * n[2])


def go_doors(movers, w):
    """as tools/warpsweep.py: in front of the door facing it (inside the castle: the camera's
    UP goes in from side -1), one by one, each one's walk right after its placement; the ones
    still here: the other side. No walk left queued at the end (a late UP walked the players
    out of the grounds again, back into the castle)"""
    a = w['ay'] * math.pi / 32768
    dx, dz = math.sin(a), math.cos(a)
    lv0 = state()[movers[0]].get('level')
    left = list(movers)
    for sd in (-1, 1):
        for k, i in enumerate(left):
            if state()[i].get('level') != lv0:
                continue
            px, pz = w['x'] + dx * 90 * sd, w['z'] + dz * 90 * sd
            ang = int(math.atan2(-dx * sd, -dz * sd) * 32768 / math.pi)
            o = 12 * (k - (len(left) - 1) / 2)
            place(i, px + o * dz, w['y'] + 5, pz - o * dx, ang)
            post('/api/press?i=%d&keys=UP&frames=40&clear=1' % i)
        t0 = time.time()
        while time.time() - t0 < 6:
            time.sleep(0.5)
            J = state()
            left = [i for i in left if J[i].get('level') == lv0 and J[i]['pl'][0]['on']]
            if not left:
                break
        if not left:
            break
    for i in movers:
        post('/api/press?i=%d&keys=&frames=1&clear=1' % i)


def analyze(kind, f0, movers, L0):
    T = [tr(i, f0[i]) for i in range(A.n)]
    out = []
    trig = {}
    # the ones that went (a door: the 4th player of 4 stays sometimes, the lab's walk): the
    # session they meet in counts them
    went = [i for i in movers if any(s['level'] != L0 and s['tick'] != 0 for s in T[i])]
    for i in range(A.n):
        S = T[i]
        ch = next((k for k, s in enumerate(S) if s['level'] != L0 and s['tick'] != 0), None)
        if i not in movers or ch is None:
            out.append(None)
            continue
        ev = [k for k in range(ch) if S[k]['cmd'] or (S[k]['keys'] not in (0, 1) and (k == 0 or S[k - 1]['keys'] != S[k]['keys']))]
        # door / painting: the last walk or placement before the level changed; death:
        # the first input (the A presses that wait for a player do not count)
        t = S[(ev[-1] if kind in ('door', 'painting') else ev[0]) if ev else 0]['fr']
        trig[i] = t
        L1 = S[ch]['level']
        # the frozen stretches from the trigger to its player in
        gaps, prev, on, tog = [], None, None, None
        for s in S:
            if s['fr'] < t:
                continue
            if prev is not None and s['tick'] != prev['tick']:
                d = s['fr'] - prev['fr']
                if d >= 6 and on is None:
                    gaps.append(d)
            if prev is None or s['tick'] != prev['tick']:
                prev = s
            if on is None and s['level'] == L1 and s['on'] and s['fr'] > S[ch]['fr']:
                on = s['fr']
            if tog is None and on is not None and s['level'] == L1 and s['phase'] == 1 and s['nm'] == len(went) - 1 and len(went) > 1:
                tog = s['fr']
        out.append(dict(L1=L1, out=(S[ch]['fr'] - t) * VB, black=sum(gaps) * VB, gapmax=max(gaps, default=0) * VB,
                        on=(on - t) * VB if on else None, tog=(tog - t) * VB if tog else None,
                        alone=(tog - on) * VB if tog and on else None))
    # the ones who stay: lost vblanks in session, 4 s from the first mover's trigger
    if trig:
        m0 = min(trig, key=lambda k: trig[k])
        for i in range(A.n):
            if i in movers:
                continue
            S = T[i]
            ts = trig[m0] + (f0[i] - f0[m0])
            lost, mx, pv = 0, 0, None
            for s in S:
                if s['fr'] < ts or s['fr'] > ts + 240:
                    continue
                if pv is not None and s['tick'] != pv['tick'] and s['phase'] == 1:
                    d = s['vbl'] - pv['vbl']
                    lost += max(0, d - 2)
                    mx = max(mx, d)
                if pv is None or s['tick'] != pv['tick']:
                    pv = s
            out[i] = dict(stay=lost * VB, staymax=mx * VB)
    return out


def run(kind):
    if kind in ('door', 'painting'):
        if not warp_all(2):
            return 'reset', None
        L0 = 2
        time.sleep(3)
        if kind == 'door':
            w = find(DOOR, lambda a: abs(a[2] + 1075) < 60 and abs(a[4] - 2150) < 60) or find(DOOR, lambda a: abs(a[2] + 925) < 60 and abs(a[4] - 2150) < 60)
        else:
            w = find(EXIT, lambda a: len(a) > 7 and (a[7] >> 24) & 0xff == 6 and (a[7] >> 16) & 0xff == 0)
        if not w:
            return 'nowarp', None
        movers = list(range(A.n))
    else:
        if not warp_all(6, 0):
            return 'reset', None
        L0 = 6
        time.sleep(3)
        movers = [0]
    f0 = [f - 2 for f in now()]
    if kind == 'door':
        th = [threading.Thread(target=go_doors, args=(movers, w))]
    elif kind == 'painting':
        # one by one (placements in a session at once overwrite one another)
        th = [threading.Thread(target=lambda: [go_exit(i, w) for i in movers])]
    else:
        p = state()[0]['pl'][0]
        th = [threading.Thread(target=place, args=(0, p['x'], -20000, p['z']))]
    for t in th:
        t.start()
    for t in th:
        t.join()
    t0, res = time.time(), 'wait'
    while time.time() - t0 < 60:
        I = state()
        if any(x.get('crash') for x in I):
            res = 'CRASH'
            break
        gone = [i for i in movers if I[i].get('level') != L0]
        lv = [I[i].get('level') for i in gone]
        if gone and all(I[i]['pl'][0]['on'] for i in gone) and time.time() - t0 > 4 and \
                (len(movers) == 1 or (len(set(lv)) == 1 and together(I, lv[0], gone))):
            res = 'OK' if len(gone) == len(movers) else 'OK%d' % len(gone)
            break
        for i in movers:
            if not I[i]['pl'][0]['on'] or (kind == 'painting' and I[i].get('level') == L0 and time.time() - t0 > 8):
                post('/api/press?i=%d&keys=A&frames=4' % i)
        time.sleep(0.3)
    time.sleep(2)
    return res, analyze(kind, f0, movers, L0)


def fmt(v):
    return '-' if v is None else '%.0f' % v


jf = open(A.json, 'a') if A.json else None
for kind in A.kinds:
    for rep in range(A.reps):
        res, an = run(kind)
        line = '%-8s #%d %-6s' % (kind, rep, res)
        if an:
            for k in ('out', 'black', 'on', 'tog', 'alone', 'stay', 'staymax'):
                vals = [x.get(k) for x in an if x]
                if any(v is not None for v in vals):
                    line += ' | %s %s' % (k, '/'.join(fmt(v) for v in vals))
        print(line, flush=True)
        if jf:
            jf.write(json.dumps(dict(kind=kind, rep=rep, n=A.n, res=res, an=an)) + '\n')
            jf.flush()
print('DONE')
