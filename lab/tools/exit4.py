#!/usr/bin/env python3
"""exit4.py [--port P] [--n 4] [--level 6] [--who 1] [--back] [--map XMAP] [--shots DIR]: the pause menu's
Exit Course in a session. Every console in LEVEL together; console WHO presses START (again till
g_game_paused, with --map) and taps Exit Course (the course page's
4th button, stage_scene.cpp MENU_ROW_Y(24, 3) = y 144..175). Checks, at once and 20 s on:
  the leaver   in the castle's 1st floor (level 2, exit_course's load_level_no_return), its player on,
               no crash, its pause closed;
  the others   still in LEVEL, the session of the N-1 (phase 1, nm N-2), no COOP 20 (div);
with --back the leaver is warped back (lab cmd 1, that console alone) and the N meet again, no div.
The star select's cursor starts on the save's first missing star: LEFT is held there before A, so
every console plays the first star (a console back at another star meets no one: other objects).
One RESULT line: PASS or FAIL with the reasons."""
import argparse, json, time, urllib.request

ap = argparse.ArgumentParser()
ap.add_argument('--port', type=int, default=8100)
ap.add_argument('--n', type=int, default=4)
ap.add_argument('--level', type=int, default=6)
ap.add_argument('--who', type=int, default=1)
ap.add_argument('--back', action='store_true')
ap.add_argument('--map', default='', help='the ROM\'s xMAP: the leaver\'s pause gates printed before START')
ap.add_argument('--shots', default='', help='a directory: the leaver\'s screens after START and after the taps')
A = ap.parse_args()
H = 'http://127.0.0.1:%d' % A.port
CASTLE_1F = 2
EXIT_TAP = (128, 160)  # (the button's middle: x 8..247, y 144..175)
LOGN = {}
GATES = ('g_game_paused', 'g_next_actor_update_mask', 'g_msg_box_open', 'g_next_sublevel', 'g_level_clear_screen_active',
         'g_transition_fader', 's_pause_input_lockout', 'g_local_player_id', 'g_active_player_slot', 'g_current_star_id')
SEL_LEFT_FRAMES = 30  # (the star select: LEFT held this long reaches its first plate, repeat included)
SIZE = {'g_next_actor_update_mask': 4, 'g_transition_fader': 4, 's_pause_input_lockout': 2}
SYM = {}
if A.map:
    import re
    for ln in open(A.map, errors='ignore'):
        for rx in (r'\s+([0-9A-F]{8}) [0-9A-F]{8} \.\w+\s+(\w+)\s', r'(?:#>|\s+)([0-9A-F]{8})\s.*?\b(\w+)\b'):
            m = re.match(rx, ln)
            if m and m.group(2) in GATES:
                SYM.setdefault(m.group(2), int(m.group(1), 16))
                break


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
            if el > 1.5 and not (on(x) and x.get('level') == L):  # (the star select: its first star, then A)
                post('/api/press?i=%d&keys=LEFT&frames=%d' % (i, SEL_LEFT_FRAMES))
                time.sleep(SEL_LEFT_FRAMES / 60 + 0.1)
                post('/api/press?i=%d&keys=A&frames=4' % i)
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
post('/api/lab?all=1&cmd=1&arg=%d' % (A.level | 2 << 16))
g = gather(A.level, everyone)
I = st()
print('together', g, line(I), flush=True)
if g != 'OK':
    print('RESULT FAIL (no session before the exit: %s)' % g)
    raise SystemExit(1)
time.sleep(3)
for i in everyone:
    coop(i)  # (what came before)
def gates(i):
    out = []
    for k in GATES:
        if k in SYM:
            n = SIZE.get(k, 1)
            b = get('/api/mem?i=%d&kind=ram&addr=%d&len=%d' % (i, SYM[k], n), raw=True) or b''
            v = int.from_bytes(b, 'little', signed=(k == 'g_next_sublevel'))
            out.append('%s=%x' % (k[2:], v))
    return ' '.join(out)


def paused(i):
    b = get('/api/mem?i=%d&kind=ram&addr=%d&len=1' % (i, SYM['g_game_paused']), raw=True) or b'\0'
    return b[0] != 0


def shot(tag):
    if A.shots:
        b = get('/api/shot?i=%d' % A.who, raw=True)
        if b:
            open('%s/exit_w%d_%s.png' % (A.shots, A.who, tag), 'wb').write(b)


if SYM:
    print('gates before', gates(A.who), flush=True)
# START until the pause is open (with --map: g_game_paused read back; a player hit, in the air or
# with no control cannot pause, daPly_c::can_pause / is_pause_disabled, and an idle one in a course
# is hit now and then), at most 20 s; without --map one START
for k in range(10):
    post('/api/press?i=%d&keys=START&frames=4' % A.who)
    time.sleep(1.5)
    if not SYM or paused(A.who):
        break
    time.sleep(0.5)
shot('start')
if SYM:
    print('gates after START (%d tries)' % (k + 1), gates(A.who), flush=True)
t0 = time.time()
while time.time() - t0 < 20 and st()[A.who].get('level') == A.level:
    post('/api/press?i=%d&tx=%d&ty=%d&frames=4' % (A.who, EXIT_TAP[0], EXIT_TAP[1]))
    time.sleep(1.0)
shot('tap')
time.sleep(20)
I = st()
print('after exit', line(I), flush=True)
if any(x.get('crash') for x in I):
    bad.append('crash %s' % [x['i'] for x in I if x.get('crash')])
x = I[A.who]
if x.get('level') != CASTLE_1F or not on(x):
    bad.append('leaver not in the castle 1F (level %s on %d)' % (x.get('level'), int(on(x))))
if SYM and paused(A.who):
    bad.append('the leaver\'s pause still open')
if A.n > 2 and not together(I, A.level, others):
    bad.append('the others not together (%s)' % line([I[i] for i in others]))
if A.n == 2 and not (I[others[0]].get('level') == A.level and on(I[others[0]])):
    bad.append('the other left its level')
for i in everyone:
    d = divs(i)
    if d:
        bad.append('div on %d: %s' % (i, d[:2]))
if A.back:
    post('/api/lab?i=%d&cmd=1&arg=%d' % (A.who, A.level | 2 << 16))
    g = gather(A.level, everyone)
    time.sleep(15)
    I = st()
    print('back', g, line(I), flush=True)
    if 'g_current_star_id' in SYM:
        stars = [int.from_bytes(get('/api/mem?i=%d&kind=ram&addr=%d&len=1' % (i, SYM['g_current_star_id']), raw=True) or b'\0', 'little')
                 for i in everyone]
        print('stars', stars, flush=True)
        if len(set(stars)) > 1:
            bad.append('back at another star (%s)' % stars)
    if g != 'OK':
        bad.append('no meeting again (%s)' % g)
    for i in everyone:
        d = divs(i)
        if d:
            bad.append('div after the return on %d: %s' % (i, d[:2]))
print('RESULT', 'PASS' if not bad else 'FAIL', '; '.join(bad))
