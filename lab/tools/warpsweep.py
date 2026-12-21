#!/usr/bin/env python3
"""warpsweep.py: the warp sweep. The players are not sent into levels directly
(that never meets the bugs players report): each one is put on a warp of the
level (scene exits = paintings, pipes, holes, sub-area doors; castle doors, star
doors, key doors; teleports; stars; the pause menu's exit; a fall out), one
after the other, and the game does the transition itself.

usage: warpsweep.py [--port 8200] [--n 2] [--order host,guest] LEVEL[:kinds] ...
  kinds: exit,door,tele,star,pause,death (default exit,door,tele)
One line per (level, warp, order): where each player went, the session after,
crash / stall / divergence (COOP 20) / never-together; the summary at the end
counts the bad lines. A crash or a stall stops it (STOPPED L #k, exit 2):
tools/wsweep.sh then starts a fresh lab and goes on from the next warp.
Lab artifacts to know: the lab's place (cmd 2) moves a player on its own
console only (a COOP 20 when done inside a session: the copies elsewhere
follow a truth later, a door or a room's objects ran apart meanwhile), so a
mover in a session goes by cmd 7 (every console of it, the same session
frame; --sync 0: cmd 2 as before).

Each warp: everyone back to LEVEL (the lab's direct warp, the reset), the
session formed, then the movers one by one (order host: console 0 first, then
the others; guest: the last console first, the host last), each waiting for its
level or area to change (or 12 s), then all together in the destination.
A door that only shows its message (no key, too few stars: the box holds the
mover) is 'locked' for that mover: the others still go, and the result line
says P<n>>locked.
"""
import json, math, sys, time, urllib.request, argparse

EXIT, ROOM, DOOR, GATE, TELE, STAR, SILVER = 0x15d, 0x15c, 0x161, 0x162, 0x15b, 178, 179
KINDS = {'exit': (EXIT,), 'door': (ROOM, DOOR, GATE), 'tele': (TELE,), 'star': (STAR,)}

ap = argparse.ArgumentParser()
ap.add_argument('--port', type=int, default=8200)
ap.add_argument('--n', type=int, default=2)
ap.add_argument('--order', default='host,guest')
ap.add_argument('--max', type=int, default=99, help='warps per level')
ap.add_argument('--only', default='', help='indexes of the warps to run (a,b,c)')
ap.add_argument('--star', type=int, default=0)
ap.add_argument('--from', dest='frm', type=int, default=0, help='first warp index (a resumed sweep)')
ap.add_argument('--sync', type=int, default=1, help='1: a player placed in a session moves on every console at once (cmd 7)')
ap.add_argument('levels', nargs='+')
A = ap.parse_args()
H = 'http://127.0.0.1:%d' % A.port


def get(path, t=6):
    try:
        with urllib.request.urlopen(H + path, timeout=t) as r:
            return json.loads(r.read())
    except Exception:
        return None


def post(path, t=6):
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


def press(i, keys, frames=6, gap=0):
    post('/api/press?i=%d&keys=%s&frames=%d&gap=%d' % (i, keys, frames, gap))


def place(i, x, y, z, ang=None):
    """console i's player to (x, y, z). In a session: on every console of it at the same
    session frame (cmd 7; the debug ROM's coop_lab_warp), else the copies follow a truth later
    and what they passed meanwhile runs apart (a divergence of the bench's own). Alone: cmd 2."""
    I = state()
    me = I[i] if i < len(I) else {}
    mates = [x_ for x_ in I if x_.get('level') == me.get('level') and x_.get('phase') == 1 and x_.get('nm', 0) > 0]
    if A.sync and me.get('phase') == 1 and me.get('nm', 0) > 0 and len(mates) > 1:
        if ang is None:
            ang = int(me['pl'][0]['ry'])
        tf = max(int(x_['F']) for x_ in mates) + 20
        arg = (tf & 0xffff) | (int(me['aid']) & 3) << 16 | ((ang & 0xffff) >> 4) << 18
        for x_ in mates:
            post('/api/lab?i=%d&cmd=7&x=%g&y=%g&z=%g&arg=%d' % (x_['i'], x, y, z, arg))
        t0 = time.time()
        while time.time() - t0 < 6 and int((state()[i] or {}).get('F', 0)) <= tf:
            time.sleep(0.2)
        return
    q = '/api/lab?i=%d&cmd=2&x=%g&y=%g&z=%g' % (i, x, y, z)
    if ang is not None:
        q += '&arg=%d' % (ang & 0xffff)
    post(q)


LOGN = {}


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


def drain():
    for i in range(A.n):
        coop_lines(i)


def together(I, L):
    return all(x.get('lab') and x.get('level') == L and x.get('phase') == 1 and x.get('nm') == A.n - 1
               and x['pl'][0]['on'] for x in I)


def crashes(I):
    return [x['i'] for x in I if x.get('crash')]


def warp_all(L, star):
    post('/api/lab?all=1&cmd=1&arg=%d' % (L | (star + 1) << 16))
    time.sleep(3)
    t0 = time.time()
    while time.time() - t0 < 90:
        I = state()
        if crashes(I):
            return 'CRASH'
        if together(I, L):
            return 'OK'
        for x in I:  # the star select: A only on a console with no player yet
            if not (x.get('pl') and x['pl'][0]['on'] and x.get('level') == L):
                press(x['i'], 'A', 4)
                if time.time() - t0 > 20:  # (a Game Over screen: CONTINUE, lives spent by the sweep's falls)
                    post('/api/press?i=%d&tx=128&ty=71&frames=4' % x['i'])
        time.sleep(1.5)
    return 'wait'


def warps(L, kinds):
    I = state(True)
    acts = I[0].get('act', []) if I else []
    want = set()
    for k in kinds:
        want.update(KINDS.get(k, ()))
    seen, out = set(), []
    for a in acts:
        uid, aid, x, y, z, ay = a[0], a[1], a[2], a[3], a[4], a[5]
        prm = a[7] if len(a) > 7 else 0
        if aid not in want:
            continue
        key = (aid, x // 50, y // 50, z // 50)
        if key in seen:
            continue
        seen.add(key)
        out.append(dict(kind=aid, x=x, y=y, z=z, ay=ay, prm=prm, ax=a[8] if len(a) > 9 else 0))
    if 'pause' in kinds:
        out.append(dict(kind='pause'))
    if 'death' in kinds:
        out.append(dict(kind='death'))
    return out


def name(w):
    k = w['kind']
    if k == 'pause' or k == 'death':
        return k
    n = {EXIT: 'exit', ROOM: 'room', DOOR: 'door', GATE: 'stargate', TELE: 'tele', STAR: 'star'}.get(k, str(k))
    if k == EXIT:
        n += '>L%d.%d' % ((w['prm'] >> 24) & 0xff, (w['prm'] >> 16) & 0xff)
    return '%s(%d,%d,%d)' % (n, w['x'], w['y'], w['z'])


def act_on(i, w, I):
    """put console i's player on the warp"""
    k = w['kind']
    if k == 'pause':  # START, then the menu's exit course (down, A), as a player does
        press(i, 'START', 4, 30)
        post('/api/press?i=%d&tx=128&ty=160&frames=4' % i)  # EXIT COURSE (touch screen)
        return
    if k == 'death':
        p = I[i]['pl'][0]
        place(i, p['x'], -20000, p['z'])
        return
    x, y, z = w['x'], w['y'], w['z']
    if k in (ROOM, DOOR, GATE):
        # in front of the door, facing it, then walk in; the other side when nothing happened.
        # A player that did not take a step was held by the door's message box (locked: a key
        # door without its key, a star door short of stars, a character door): the box closed
        # (B), the same side once more with a short walk (an unlock's box: the door opens now);
        # still shut, the door is locked for this player: 'locked', no other side and no retry
        # (a walk at a shut door slid the mover into the stairs exit next to it, castle 1F/2F,
        # or met the door's message music still fading: the players apart, an artefact). Known
        # artefact left: the basement key doors at the foot of the 1F stairs (L2 #11/#12, L4 #1/#2)
        # have no floor on one side; a mover put there first is out of bounds, lost a life later
        # (the castle grounds): apart, no divergence
        lv0, ar0 = I[i].get('level'), I[i].get('area')
        a = w['ay'] * math.pi / 32768
        dx, dz = math.sin(a), math.cos(a)

        def gone(J):
            return J and (J[i].get('level') != lv0 or J[i].get('area') != ar0 or J[i]['pl'][0]['on'] == 0)

        for side in ((1, -1) if i % 2 == 0 else (-1, 1)):
            px, pz = x + dx * 90 * side, z + dz * 90 * side
            ang = int(math.atan2(-dx * side, -dz * side) * 32768 / math.pi)
            held = False
            for walk in (50, 15):
                place(i, px, y + 5, pz, ang)
                time.sleep(0.3)
                J0 = state()
                press(i, 'UP', walk)
                time.sleep(2.5)
                J = state()
                if gone(J):
                    return
                p0, p1 = J0[i]['pl'][0], J[i]['pl'][0]
                if abs(p1['x'] - p0['x']) + abs(p1['z'] - p0['z']) > 2:
                    break  # it walked and nothing happened: the other side
                held = True
                press(i, 'B', 4, 20)
                press(i, 'B', 4, 20)
                time.sleep(1.5)
            if held:
                return 'locked'
        return
    if k == STAR:
        place(i, x, y - 40, z)
        return
    if k == EXIT:
        # through the exit's plane (daChScene_c: the sign of the local z changes in its box)
        ax = w.get('ax', 0) * math.pi / 32768
        a = w['ay'] * math.pi / 32768
        n = (-math.cos(ax) * math.sin(a), math.sin(ax), math.cos(ax) * math.cos(a))
        place(i, x + 45 * n[0], y + 45 * n[1], z + 45 * n[2])
        time.sleep(0.35)
        place(i, x - 45 * n[0], y - 45 * n[1], z - 45 * n[2])
        return
    place(i, x, y + 10, z)


def run_one(L, w, order):
    drain()
    r = warp_all(L, A.star)
    if r != 'OK':
        return 'reset:%s' % r, None
    I = state()
    movers = list(range(A.n)) if order == 'host' else list(range(A.n - 1, -1, -1))
    went, t_all = [], time.time()
    for i in movers:
        I = state()
        lv0, ar0 = I[i].get('level'), I[i].get('area')
        if act_on(i, w, I) == 'locked':
            went.append('P%d>locked' % (i + 1))
            continue
        t0, dest, again = time.time(), None, 1
        while time.time() - t0 < 12:
            J = state()
            if again and time.time() - t0 > 5 and J[i]['pl'][0]['on'] and J[i].get('level') == lv0 and J[i].get('area') == ar0:
                # (not on a star select or a load: a placement now would wait in the mailbox and land in the next level)
                # still here: a box this placement opened (a locked door next to the warp) closed, then once more
                again = 0
                press(i, 'A', 4, 20)
                press(i, 'A', 4, 20)
                time.sleep(1.5)
                act_on(i, w, state())
            time.sleep(0.7)
            I = state()
            if crashes(I):
                return 'CRASH %s' % [I[c].get('crash') for c in crashes(I)], I
            x = I[i]
            if x['pl'][0]['on'] == 0 and time.time() - t0 > 2:
                press(i, 'A', 4)  # a painting's star select: the first star, as a player picks one
            if x.get('level') != lv0 or x.get('area') != ar0:
                dest = '%s.%s' % (x.get('level'), x.get('area'))
                # the level, when it is one: wait for this console's load
                break
        went.append('P%d>%s' % (i + 1, dest or 'stay'))
        time.sleep(2.5)
    # all together where they went (or where they stayed)
    t0, last_tick, frozen = time.time(), {}, {}
    res = 'apart'
    while time.time() - t0 < 60:
        I = state()
        if crashes(I):
            return 'CRASH %s' % [I[c].get('crash') for c in crashes(I)], I
        for x in I:
            tk = x.get('tick')
            if tk == last_tick.get(x['i']):
                frozen[x['i']] = frozen.get(x['i'], 0) + 1
            else:
                frozen[x['i']] = 0
            last_tick[x['i']] = tk
        if any(v >= 12 for v in frozen.values()):
            res = 'STALL P%s' % ','.join(str(k + 1) for k, v in frozen.items() if v >= 12)
            break
        for x in I:
            if x['pl'][0]['on'] == 0 and time.time() - t0 > 3:
                press(x['i'], 'A', 4)
            elif x['pl'][0]['on'] and x.get('phase') != 1 and time.time() - t0 > 8 and int(time.time() - t0) % 3 == 0:
                press(x['i'], 'B', 4)  # a sign read at arrival (the A presses above): its box holds the session
        lv = {x.get('level') for x in I}
        if len(lv) == 1 and together(I, lv.pop()):
            res = 'together'
            break
        time.sleep(1)
    # a few seconds together: the first divergence shows by then
    time.sleep(4)
    I = state()
    lk = [k for k, g in enumerate(went) if g.endswith('>locked')]
    if res == 'apart' and lk:
        # a door locked for some movers (their message only): they stay, the others went, as in
        # the game; right when the locked ones are all still here and the others all in one place
        mv = [movers[k] for k in range(len(went)) if k not in lk]
        here = {I[movers[k]].get('level') for k in lk}
        there = {I[i].get('level') for i in mv}
        if here == {L} and len(there) <= 1:
            res = 'split:locked'
    div = []
    for i in range(A.n):
        for s in coop_lines(i):
            p = s.split()
            if len(p) > 3 and p[3] == '20':
                div.append('P%d:%s' % (i + 1, ' '.join(p[2:7])))
    out = '%s | %s | L%s' % (' '.join(went), res, '/'.join(str(x.get('level')) for x in I))
    if div:
        out += ' | DIV %d %s' % (len(div), div[0])
    return out, I


bad = 0
for spec in A.levels:
    L, _, ks = spec.partition(':')
    L = int(L)
    kinds = (ks or 'exit,door,tele').split(',')
    r = warp_all(L, A.star)
    if r != 'OK':
        print('L%d: no session (%s)' % (L, r), flush=True)
        bad += 1
        continue
    W = warps(L, kinds)[:A.max]
    only = {int(v) for v in A.only.split(',') if v != ''}
    print('L%d: %d warps: %s' % (L, len(W), ', '.join('%d=%s' % (k, name(w)) for k, w in enumerate(W))), flush=True)
    for k, w in enumerate(W):
        if (only and k not in only) or k < A.frm:
            continue
        for order in A.order.split(','):
            res, I = run_one(L, w, order)
            # (a star, a death, the pause menu's exit take out the one who does it: the others stay, apart is right)
            bad_t = ('CRASH', 'STALL', 'DIV', 'reset') + (() if w['kind'] in ('pause', 'death', STAR) else ('apart',))
            flag = any(t in res for t in bad_t)
            bad += flag
            print('%s L%d #%d %-34s %-5s %s' % ('!!' if flag else 'ok', L, k, name(w), order, res), flush=True)
            if res.startswith('CRASH') or 'STALL' in res:
                print('STOPPED L%d #%d' % (L, k), flush=True)
                sys.exit(2)
print('DONE bad=%d' % bad)
