#!/usr/bin/env python3
"""pbench.py: what the players feel, per level, from the lab's timeline (/api/tr, one sample
per game frame of each console, emulated time: the host PC's load is not in the vblank counts).

usage: pbench.py --port P --n N [--win 300] [--lat 2] [--json OUT.jsonl] LEVEL...
Per level (the lab running, its lobby done):
  arrival  every console warped there at once (lab cmd 1, the star select's A pressed on all
           consoles together every 0.25 s): per console the frozen picture of its load (game
           ticks apart by 6 vblanks or more: the sum, in ms), when its player is in (on), and
           when the session holds every console (phase 1, nm N-1): 'alone' = in -> together
           (the slowest console's wait), 'tog' = the warp -> together, then the lost vblanks
           of the session's first 300 frames (its start: the meeting, the world transfer).
  stand    WIN game frames standing (/api/ds): fps, CPU %, lockstep waits (lost vblanks not
           explained by the CPU), holds.
  move     WIN game frames with every player walking (right / left, 20 frames each): the same.
  latency  each console in turn presses B (a jump: the save's controls) and then RIGHT (a step): vblanks from the
           first frame the key is fed to the first game frame its player moved, on its own
           console ('loc') and on the others ('rem'), the median of --lat tries.
One line per level, and a JSON object per level in --json.
"""
import argparse, json, statistics, sys, time, urllib.request

ap = argparse.ArgumentParser()
ap.add_argument('--port', type=int, default=8100)
ap.add_argument('--n', type=int, default=2)
ap.add_argument('--win', type=int, default=300)
ap.add_argument('--lat', type=int, default=2)
ap.add_argument('--skip', default='', help='parts left out: arrival,stand,move,lat')
ap.add_argument('--json', default='')
ap.add_argument('--ab', type=int, default=-1, help="lab cmd 5's argument (g_coop_perf_ab, debug ROMs) on every console after each warp")
ap.add_argument('levels', nargs='+', type=int)
A = ap.parse_args()
H = 'http://127.0.0.1:%d' % A.port
VB = 1000 / 59.8261
SKIP = set(A.skip.split(','))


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


def state():
    for _ in range(5):
        s = get('/api/state?acts=0')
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


def together(I, L):
    return len(I) == A.n and all(x.get('level') == L and x.get('phase') == 1 and x.get('nm') == A.n - 1 and x['pl'][0]['on'] for x in I)


def entrance(L):
    return {14: 1, 18: 4, 31: 1}.get(L, 0)  # (as tools/warp2.sh)


SEL_LEFT_FRAMES = 30  # (the star select: LEFT held this long reaches its first plate, repeat included)
REWARP_S = 6          # a console still elsewhere with its player this long after the warp gets it again


def warp(L):
    """every console to L at once, star 1; the star select's A on all together. 'OK' when together.
    The star select's cursor starts on the save's first missing star: LEFT is held there before A,
    or a console plays another star and meets no one (other objects). A lab warp asked while a
    level ends (a death's fade) is dropped: a console still elsewhere with its player gets it again."""
    arg = L | entrance(L) << 8 | 2 << 16
    post('/api/lab?all=1&cmd=1&arg=%d' % arg)
    t0 = time.time()
    st = 'wait'
    rew = t0
    while time.time() - t0 < 90:
        I = state()
        if any(x.get('crash') for x in I):
            return 'CRASH'
        if together(I, L):
            return 'OK'
        el = time.time() - t0
        todo = [x['i'] for x in I if not (x.get('pl') and x['pl'][0]['on'] and x.get('level') == L)]
        away = [x['i'] for x in I if x.get('pl') and x['pl'][0]['on'] and x.get('level') != L]
        if away and time.time() - rew > REWARP_S:
            for i in away:
                post('/api/lab?i=%d&cmd=1&arg=%d' % (i, arg))
            rew = time.time()
        if el > 1.5 and todo:  # the star select: its first star, then A on every console with no player there yet
            for i in todo:
                post('/api/press?i=%d&keys=LEFT&frames=%d' % (i, SEL_LEFT_FRAMES))
            time.sleep(SEL_LEFT_FRAMES / 60 + 0.1)
            for i in todo:
                post('/api/press?i=%d&keys=A&frames=4' % i)
        if L == 3 and el > 4 and not todo:  # (the courtyard opens on the pause menu: Continue)
            for x in I:
                if x.get('phase') != 1:
                    post('/api/press?i=%d&tx=128&ty=135&frames=4' % x['i'])
        if el > 12:  # a sign's box the A opened (no meeting while one reads)
            for x in I:
                if x.get('level') == L and x['pl'][0]['on'] and (x.get('phase') != 1 or x.get('nm') != A.n - 1):
                    post('/api/press?i=%d&keys=B&frames=4' % x['i'])
        time.sleep(0.25)
    return st


def ticks(S):
    return [s for s in S if s['cmd'] == 0 or True]


def arrival(L, f0):
    """per console from its timeline since frame f0[i]"""
    res = []
    T = [tr(i, f0[i]) for i in range(A.n)]
    for i in range(A.n):
        S = T[i]
        c = next((k for k, s in enumerate(S) if s['cmd'] == 0x101), None)
        if c is None:
            res.append(None)
            continue
        fc = S[c]['fr']
        gaps, prev, on, tog = [], S[c], None, None
        for s in S[c + 1:]:
            if s['tick'] != prev['tick']:
                d = s['fr'] - prev['fr']
                if d >= 6 and (on is None):
                    gaps.append(d)
                prev = s
            if on is None and s['level'] == L and s['on'] and s['tick'] != 0:
                on = s['fr']
            if tog is None and s['level'] == L and s['phase'] == 1 and s['nm'] == A.n - 1:
                tog = s['fr']
        # the session's start: lost vblanks over 2 per game frame, its first 300 frames
        lost, lostmax, nfr = 0, 0, 0
        if tog is not None:
            pv = None
            for s in S:
                if s['fr'] < tog or s['phase'] != 1:
                    continue
                if pv is not None and s['tick'] != pv['tick']:
                    d = s['vbl'] - pv['vbl']
                    if 0 < d < 600:
                        lost += max(0, d - 2)
                        lostmax = max(lostmax, d)
                    nfr += 1
                    if nfr >= 300:
                        break
                if pv is None or s['tick'] != pv['tick']:
                    pv = s
        res.append(dict(load=sum(gaps) * VB, gapmax=max(gaps, default=0) * VB, ngap=len(gaps),
                        on=(on - fc) * VB if on else None, tog=(tog - fc) * VB if tog else None,
                        alone=(tog - on) * VB if tog and on else None, slost=lost * VB, slostmax=lostmax * VB))
    return res


def dsw(walk):
    post('/api/ds/reset?win=%d' % A.win)
    if walk:
        for i in range(A.n):
            for k in range(A.win * 2 // 40 + 1):
                post('/api/press?i=%d&keys=%s&frames=40' % (i, 'RIGHT' if k % 2 == 0 else 'LEFT'))
    t0 = time.time()
    D = None
    while time.time() - t0 < 150:
        D = get('/api/ds')
        if D and all(x['all']['fr'] >= A.win for x in D['inst']):
            break
        time.sleep(2)
    if walk:  # (the rest of the queued walk dropped: stand again)
        for i in range(A.n):
            post('/api/press?i=%d&frames=1&clear=1' % i)
    out = []
    for x in (D or {}).get('inst', []):
        a = x['all']
        if not a['fr']:
            out.append(None)
            continue
        out.append(dict(fps=a['fr'] * 59.8261 / a['vb'], cpu=a['busy'] * a['vb'] / (2 * a['fr']) * 100,
                        lostw=a['lost'] - a['lostCpu'], lostc=a['lostCpu'], holds=a['holdN'], holdms=a['holdMs'], div=a['div']))
    return out


def moved(s, slot, base, kind):  # (the save's controls: B jumps)
    p, b = s['p'][slot], base
    if kind == 'B':
        return p[1] - b[1] > 4096
    return abs(p[0] - b[0]) + abs(p[2] - b[2]) > 2048


def latency(L):
    out = {'B': [], 'RIGHT': []}
    for kind in ('B', 'RIGHT'):
        for rep in range(A.lat):
            for i in range(A.n):
                time.sleep(1.2 if kind == 'B' else 0.8)
                nw = now()
                f0 = [f - 2 for f in nw]
                post('/api/press?i=%d&keys=%s&frames=%d' % (i, kind, 4 if kind == 'B' else 12))
                time.sleep(1.6)
                T = [tr(j, f0[j]) for j in range(A.n)]
                Si = T[i]
                e = next((s for s in Si if s['keys'] & (2 if kind == 'B' else 16)), None)
                if e is None:
                    continue
                aid = Si[0]['a0']
                row = {'i': i, 'loc': None, 'rem': []}
                for j in range(A.n):
                    S = T[j]
                    slot = 0 if j == i else next((k for k in range(1, 4) if S and S[0]['a%d' % k] == aid and S[0]['son'] >> k & 1), None)
                    if slot is None or not S:
                        continue
                    ej = e['fr'] + (nw[j] - nw[i])  # (the press's frame on console j's clock)
                    base = next((s for s in S if s['fr'] >= ej), S[-1])['p'][slot]
                    hit = next((s for s in S if s['fr'] >= ej and moved(s, slot, base, kind)), None)
                    if hit is None:
                        continue
                    v = (hit['fr'] - ej) * VB
                    if j == i:
                        row['loc'] = v
                    else:
                        row['rem'].append(v)
                out[kind].append(row)
    return out


def med(xs):
    xs = [x for x in xs if x is not None]
    return statistics.median(xs) if xs else None


def fmt(v, f='%.0f'):
    return '-' if v is None else f % v


jf = open(A.json, 'a') if A.json else None
nok = ncrash = 0
for L in A.levels:
    rec = {'level': L, 'n': A.n}
    f0 = [f - 2 for f in now()]
    st = warp(L)
    rec['st'] = st
    if A.ab >= 0:
        post('/api/lab?all=1&cmd=5&arg=%d' % A.ab)
    line = 'L%-2d %-5s' % (L, st)
    if st == 'wait':  # (who is where: level/star/phase/nm/on; level 0 off the stage, e.g. the GAME OVER scene)
        I = state()
        rec['who'] = [(x['i'], x.get('level'), x.get('star'), x.get('phase'), x.get('nm'), int(bool(x.get('pl')) and x['pl'][0]['on'])) for x in I]
        line += ' | %s' % ' '.join('%d:%s/%s/%s/%s/%d' % w for w in rec['who'])
    if st == 'OK':
        time.sleep(2)
        if 'arrival' not in SKIP:
            ar = arrival(L, f0)
            rec['arrival'] = ar
            ok = [a for a in ar if a]
            line += ' | load %s gap %s | in %s | tog %s alone %s | start lost %s' % (
                '/'.join(fmt(a['load']) for a in ok), '/'.join(fmt(a['gapmax']) for a in ok),
                '/'.join(fmt(a['on']) for a in ok), fmt(max((a['tog'] or 0) for a in ok)),
                '/'.join(fmt(a['alone']) for a in ok), '/'.join(fmt(a['slost']) for a in ok))
        if 'stand' not in SKIP:
            d = dsw(False)
            rec['stand'] = d
            line += ' | stand fps %s lostw %s holds %s div %s' % ('/'.join(fmt(x and x['fps'], '%.2f') for x in d),
                                                         '/'.join(fmt(x and x['lostw']) for x in d), '/'.join(fmt(x and x['holds']) for x in d),
                                                         sum((x or {}).get('div', 0) for x in d))
        if 'move' not in SKIP:
            d = dsw(True)
            rec['move'] = d
            line += ' | move fps %s lostw %s holds %s div %s' % ('/'.join(fmt(x and x['fps'], '%.2f') for x in d),
                                                        '/'.join(fmt(x and x['lostw']) for x in d), '/'.join(fmt(x and x['holds']) for x in d),
                                                        sum((x or {}).get('div', 0) for x in d))
        if 'lat' not in SKIP:
            time.sleep(2)
            la = latency(L)
            rec['lat'] = la
            for kind in ('B', 'RIGHT'):
                line += ' | lat %s loc %s rem %s' % (kind, fmt(med([r['loc'] for r in la[kind]])),
                                                    fmt(med([v for r in la[kind] for v in r['rem']])))
    nok += st == 'OK'
    ncrash += st == 'CRASH'
    print(line, flush=True)
    if jf:
        jf.write(json.dumps(rec) + '\n')
        jf.flush()
    if st == 'CRASH':
        I = state()
        print('   crash: %s' % [x.get('crash') for x in I if x.get('crash')], flush=True)
        break
print('DONE ok=%d/%d crash=%d' % (nok, len(A.levels), ncrash))
