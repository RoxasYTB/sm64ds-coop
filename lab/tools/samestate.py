#!/usr/bin/env python3
"""samestate.py: two ROMs play the same game, bit for bit (the A/B same-state test).

Every console goes to LEVEL on ROM A (the lab already running on it, its lobby done:
tools/wlab.sh), the session formed, and the lab saves the state of every console. Then
three runs from that state, each loaded paused, with the world fingerprint on (lab cmd 5,
g_coop_perf_ab bit 8: log 272, F and hash every 30 game frames) and the same scripted moves
queued on every console (frame-exact from the unpause, as tools/detrep.sh): A, A again,
then ROM B (the lab booted on it, the same state loaded: the two ROMs run the same code
from the same RAM). The same game gives the same fingerprints at the same session
frames on every console:
  A run 1 = A run 2  (the run is exact: without it the test proves nothing)
  A run 2 = B run    (the two ROMs: same state)
and, in each run, every console has the same hash at a frame (the lockstep; B no more
frames apart than A).
(A replay from a fresh boot is not exact: the clock and the lobby differ each boot.)

usage: samestate.py --port P --n N --rom-a A.nds --rom-b B.nds --level L --run RUNDIR
                    [--hashes K] [--fresh NAME --pid PID] OUT
  K: fingerprints compared per console (default 40 = 1200 frames)
  --fresh: each run on a new lab process (needed in 4-player mode: see the option)
  e.g. 4P on HMC, A = unstable's debug ROM, B = this tree's:
    LPID=$(tools/wlab.sh ss 4 8260 A.nds | sed -n 's/^PID //p')
    tools/samestate.py --fresh ss --pid $LPID --port 8260 --n 4 --rom-a A.nds --rom-b B.nds \
        --level 13 --run run-ss out/
Prints one line per run and PASS / FAIL at the end (exit 0 / 1). OUT: A1/A2/B.txt.
"""
import argparse, json, os, subprocess, sys, time, urllib.request

ap = argparse.ArgumentParser()
ap.add_argument('--port', type=int, default=8200)
ap.add_argument('--n', type=int, default=2)
ap.add_argument('--rom-a', required=True)
ap.add_argument('--rom-b', required=True)
ap.add_argument('--level', type=int, default=13)
ap.add_argument('--hashes', type=int, default=40)
ap.add_argument('--run', default='', help="the lab's run dir (its logs/pN.log)")
ap.add_argument('--fresh', default='', help="NAME: each run on a new lab process bin/cooplab-NAME "
                "(the state read from the run dir): reloads in one process can leave a console out "
                "of its session (4P); the lab's PID: --pid")
ap.add_argument('--pid', type=int, default=0)
ap.add_argument('out')
a = ap.parse_args()
H = 'http://127.0.0.1:%d' % a.port
os.makedirs(a.out, exist_ok=True)


def req(path, body=None, t=10):
    for _ in range(5):
        try:
            r = urllib.request.Request(H + path, data=(body if body is not None else b''), method='POST') \
                if body is not None or path.startswith('!') else urllib.request.Request(H + path)
            with urllib.request.urlopen(r, timeout=t) as f:
                return f.read()
        except Exception:
            time.sleep(1)
    return b''


def post(path, body=b''):
    return req(path, body)


def state():
    try:
        return json.loads(req('/api/state?acts=0'))['inst']
    except Exception:
        return []


def logpath(i):
    return os.path.join(a.run, 'logs', 'p%d.log' % (i + 1))


def offsets():
    return {i: (os.path.getsize(logpath(i)) if os.path.exists(logpath(i)) else 0) for i in range(a.n)}


def hashes(off=None):
    """{console: [(F, hash)]} from the logs (log 272), after the byte offsets off."""
    out = {}
    for i in range(a.n):
        rows = []
        try:
            with open(logpath(i), 'rb') as fb:
                fb.seek(off[i] if off else 0)
                f = fb.read().decode(errors='replace').splitlines()
                for line in f:
                    p = line.split()
                    # COOP host logFrame 272 F hash g_coop_perf_ab (wbt_state.cpp's coop_log:
                    # each value printed by its last 6 digits)
                    if len(p) >= 6 and p[0] == 'COOP' and p[3] == '272':
                        rows.append((int(p[4]), int(p[5])))
        except OSError:
            pass
        out[i] = rows
    return out


def inrun(h):
    """this run's fingerprints: from the state's frame on (a log flushed late can still
    hold the end of the run before)"""
    return {i: [r for r in h[i] if F0 < r[0] <= F0 + 30 * a.hashes] for i in range(a.n)}


def wait_hashes(count, off, tmo):
    t0 = time.time()
    while time.time() - t0 < tmo:
        h = inrun(hashes(off))
        if all(len(h[i]) >= count for i in range(a.n)):
            return h
        time.sleep(3)
    return inrun(hashes(off))


def together(level, tmo=150):
    t0 = time.time()
    while time.time() - t0 < tmo:
        I = state()
        if I and all(x.get('level') == level and x.get('phase') == 1 and x.get('nm') == a.n - 1 for x in I):
            return True
        time.sleep(2)
    return False


# ---- run 1 on ROM A: lobby done by wlab.sh; warp, session, the fingerprint on, moves
L = a.level
E = {18: 4, 31: 1}.get(L, 0)
post('/api/lab?all=1&cmd=1&arg=%d' % (L | E << 8 | 1 << 16))
time.sleep(3)
for _ in range(16):
    todo = [x['i'] for x in state() if not (x.get('pl') and x['pl'][0]['on'] and x.get('level') == L)]
    if not todo:
        break
    for i in todo:
        post('/api/press?i=%d&keys=A&frames=4' % i)
    time.sleep(1.5)
if not together(L):
    print('FAIL: the session never formed in L%d on ROM A' % L)
    sys.exit(1)
time.sleep(3)
post('/api/pause?on=1')
time.sleep(1)
post('/api/state/save?slot=1')
F0 = min(x.get('F', 0) for x in state())   # the state's session frame (paused: as saved)
pats = ["Up,Y:40 Up,Right:25 A:4 Right:30 Up,A:10 Down,Y:35 Left:20 B:4 Up:30 :10",
        "Down:30 Down,Left,Y:30 A:4 :6 A:4 Left:25 Up,Left:30 B:6 Right,Y:40 :8",
        "Left,Y:35 Up:30 A:4 Right,Down:30 :10 Up,Y:25 B:4 Down:20",
        "Right:30 Up,Right,Y:30 A:6 Left:30 Down,Left:20 :12 Up:25"]


LABDIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
lab_pid = a.pid


def stop_lab():
    global lab_pid
    if lab_pid and subprocess.run(['ps', '-p', str(lab_pid), '-o', 'comm='], capture_output=True,
                                  text=True).stdout.strip() == 'cooplab-' + a.fresh:
        os.kill(lab_pid, 15)
        for _ in range(50):
            if subprocess.run(['ps', '-p', str(lab_pid)], capture_output=True).returncode:
                break
            time.sleep(0.2)
    lab_pid = 0


def fresh_lab(rom):
    """a new lab process on rom, every console booted, paused"""
    global lab_pid
    stop_lab()
    time.sleep(2)
    out = open(os.path.join(LABDIR, 'run-%s.out' % a.fresh), 'a')
    lab_pid = subprocess.Popen(['nice', '-n', '19', './bin/cooplab-' + a.fresh, '--rom', rom, '--boot',
                                '--n', str(a.n), '--port', str(a.port), '--ws', str(a.port + 1),
                                '--run', a.run] + (['--save', os.environ['LABSAVE']] if os.environ.get('LABSAVE') else []), cwd=LABDIR, stdout=out, stderr=out,
                               start_new_session=True).pid
    t0 = time.time()
    while time.time() - t0 < 60 and len(state()) != a.n:
        time.sleep(0.5)
    time.sleep(8)


def run(rom=None):
    if a.fresh:
        fresh_lab(rom or a.rom_a)
    elif rom:   # the lab on that ROM, the saved state (kept in memory) loaded into it
        post('/api/boot?n=%d&rom=%s' % (a.n, urllib.request.quote(rom)))
        time.sleep(3)
        t0 = time.time()   # every console booted (a state loaded into one still booting is lost)
        while time.time() - t0 < 60 and not (len(state()) == a.n and all(x.get('F', 0) > 0 for x in state())):
            time.sleep(1)
        time.sleep(5)
    post('/api/pause?on=1')
    time.sleep(1)
    post('/api/state/load?slot=1')
    time.sleep(1)
    off = offsets()
    post('/api/lab?all=1&cmd=5&arg=256')
    for rep in range(4):
        for i in range(a.n):
            for st in pats[i].split():
                keys, fr = st.split(':')
                post('/api/press?i=%d&keys=%s&frames=%s' % (i, keys, fr))
    post('/api/pause?on=0')
    h = wait_hashes(a.hashes, off, 900)
    post('/api/pause?on=1')
    return h


def dump(name, h):
    with open(os.path.join(a.out, name + '.txt'), 'w') as f:
        for i in range(a.n):
            for fr, x in h[i]:
                f.write('%d %d %d\n' % (i, fr, x))


hA1 = run()
dump('A1', hA1)
hA2 = run()
dump('A2', hA2)
hB = run(a.rom_b)
dump('B', hB)


def window(h):
    return {i: h[i][:a.hashes] for i in range(a.n)}


def lockstep(h):
    by = {}
    for i in range(a.n):
        for fr, x in h[i]:
            by.setdefault(fr, set()).add(x)
    return sum(1 for v in by.values() if len(v) > 1)


wA1, wA2, wB = window(hA1), window(hA2), window(hB)
ok = True
apartA = lockstep(wA2)   # (the first fingerprint after a load can differ between consoles,
for name, w in (('A1', wA1), ('A2', wA2), ('B ', wB)):   # on A too: B may not do worse)
    n = [len(w[i]) for i in range(a.n)]
    bad = lockstep(w)
    print('%s L%d %dP from F %d: fingerprints per console %s, frames with consoles apart %d' % (name, L, a.n, F0, n, bad))
    if min(n) < a.hashes or bad > apartA:
        ok = False


def first_diff(x, y):
    for i in range(a.n):
        for r, s in zip(x[i], y[i]):
            if r != s:
                return 'console %d F %d: %d vs %d (F %d)' % (i, r[0], r[1], s[1], s[0])
        if len(x[i]) != len(y[i]):
            return 'console %d: %d vs %d fingerprints' % (i, len(x[i]), len(y[i]))
    return None


d1, d2 = first_diff(wA1, wA2), first_diff(wA2, wB)
print('A run 1 = A run 2: %s' % ('yes' if d1 is None else 'NO, ' + d1))
print('A run 2 = B run: %s' % ('yes' if d2 is None else 'NO, ' + d2))
ok = ok and d1 is None and d2 is None
print('PASS' if ok else 'FAIL')
if a.fresh:
    stop_lab()
sys.exit(0 if ok else 1)
