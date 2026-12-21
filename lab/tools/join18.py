#!/usr/bin/env python3
"""join18.py PORT XMAP OUTDIR RUNDIR MODE TEMPLATE.sav [N]: rule 1 (a late guest plays the host's file) on a lab booted with
NO lobby from a copy of test.sav (file A, 52 stars), 4 consoles.
P1 hosts file A with P2 and P3; MODE grounds: P1 to the castle grounds (1), P2 P3 to BoB (6) (issue #18);
MODE bob: all three in BoB. Then P4 JOINs. Each console's g_save_block.file vs the host's (stars, words
1..12 under the shared mask), game speed (mailbox ticks a wall second); then P4 pause > Quit > Save:
p4.sav must stay as it was, the host saves its file (log 258 on P4, then 124 on P1: #10). Summary lines start with RESULT.
The lab: bin/cooplab --save TEMPLATE.sav --boot --n 4 (no lobby), run dir RUNDIR."""
import hashlib, json, os, re, struct, sys, time, urllib.request
PORT, XMAP, OUT, RUN, MODE = sys.argv[1:6]
H = 'http://127.0.0.1:%s' % PORT
SB = HH = HS = None
for l in open(XMAP, errors='ignore'):
    m = re.match(r'(?:#>|\s+)([0-9A-F]{8})\s.*?\bg_save_block\b', l)
    if m: SB = int(m.group(1), 16)
    m = re.match(r'\s+([0-9A-F]{8}) [0-9A-F]{8} \.bss\s+g_coop_host_half\b', l)
    if m: HH = int(m.group(1), 16)
    m = re.match(r'\s+([0-9A-F]{8}) [0-9A-F]{8} \.bss\s+g_coop_host_has\b', l)
    if m: HS = int(m.group(1), 16)
def get(p, raw=False):
    with urllib.request.urlopen(H + p, timeout=10) as r: b = r.read()
    return b if raw else json.loads(b)
def post(p): urllib.request.urlopen(urllib.request.Request(H + p, data=b'', method='POST'), timeout=10).read()
def press(i, x, y): post('/api/press?i=%d&tx=%d&ty=%d&frames=4' % (i, x, y))
def key(i, k): post('/api/press?i=%d&keys=%s&frames=4' % (i, k))
def st(): return get('/api/state')['inst']
def shot(i, tag): open('%s/%s-p%d.png' % (OUT, tag, i + 1), 'wb').write(get('/api/shot?i=%d' % i, True))
def mask(w):
    if w == 1: return ~0x3f000000 & 0xffffffff
    if w == 2: return ~0x10000 & 0xffffffff
    if w == 12: return 0xffff
    return 0xffffffff if 3 <= w <= 11 else 0
def fil(i):
    b = get('/api/mem?i=%d&kind=ram&addr=%d&len=%d' % (i, SB, 0x330), True)
    return b[:0x44], b[0x328]
def stars(f): return sum(bin(x).count('1') for x in f[0x14:0x32])
def words(f): return struct.unpack('<17I', f)
def ingame(x): return bool(x.get('pl')) and x['pl'][0]['on'] and x.get('level') not in (None, 0, -1)
bad = []
def dump(tag, n=4):
    I = st()
    hf, _ = fil(0); hw = words(hf)
    for x in I[:n]:
        f, act = fil(x['i']); w = words(f)
        d = [k for k in range(1, 13) if (w[k] ^ hw[k]) & mask(k)]
        pl = ' '.join('%d:%s' % (p['aid'], 'MLWY'[p['ch'] & 3]) for p in x['pl'] if p['on']) if x.get('pl') else ''
        print('%-7s P%d lv %3s ph %s | stars %2d f2 %08x can %08x act %d diff-words %s | %s' % (
            tag, x['i'] + 1, x.get('level'), x.get('phase'), stars(f), w[2], w[4], act, d or '-', pl), flush=True)
    return I
def ticks(sec=4):
    a = {x['i']: x.get('tick', 0) for x in st()}; time.sleep(sec)
    return {x['i']: (x.get('tick', 0) - a[x['i']]) / sec for x in st()}
def warp(cons, L):
    for i in cons: post('/api/lab?i=%d&cmd=1&arg=%d' % (i, L | 1 << 16))
    time.sleep(3)
    for k in range(16):
        todo = [x['i'] for x in st() if x['i'] in cons and not (ingame(x) and x.get('level') == L)]
        if not todo: break
        for i in todo: key(i, 'A')
        time.sleep(1.5)
def savs():
    r = {}
    for k in range(N):
        p = '%s/saves/p%d.sav' % (RUN, k + 1)
        r[k] = (open(p, 'rb').read(), os.stat(p).st_mtime) if os.path.exists(p) else (b'', 0)
    return r
def slots(b):  # file records A B C and the mirror copies: their stars
    return ' '.join('%s%d' % ('ABC'[s] + ("'" if m else ''), stars(b[m * 0x1000 + 10 + s * 0x80: m * 0x1000 + 10 + s * 0x80 + 0x44]))
                    for m in (0, 1) for s in range(3)) if len(b) >= 0x2000 else 'none'

tpl = open(sys.argv[6], 'rb').read() if len(sys.argv) > 6 else b''
N = int(sys.argv[7]) if len(sys.argv) > 7 else 4
J = N - 1
FIRST = list(range(1, N - 1))
time.sleep(14)
press(0, 62, 163); time.sleep(3)   # HOST
press(0, 55, 66); time.sleep(3)    # file A
for i in FIRST: press(i, 192, 163)
time.sleep(9)
for k in range(30):
    press(0, 128, 166); time.sleep(3)
    if ingame(st()[0]): break
for k in range(6):
    time.sleep(6)
    out = [x['i'] for x in st()[:N - 1] if not ingame(x)]
    if not out: break
    for i in out: press(i, 192, 163)
dump('in', N - 1)
if MODE == 'grounds': warp([0], 1); FIRST and warp(FIRST, 6)
else: warp([0] + FIRST, 6)
time.sleep(8)
I0 = dump('stage', N - 1)
h0, _ = fil(0); host0 = stars(h0)
S0 = savs()
t0 = ticks()
print('ticks/s before join', t0, flush=True)
press(J, 192, 163)                 # the last console JOINs
for k in range(20):
    time.sleep(1.5); shot(J, 'j%02d' % k)
    if HH:
        hv = get('/api/mem?i=%d&kind=ram&addr=%d&len=48' % (J, HH), True); hs = struct.unpack('<I', get('/api/mem?i=%d&kind=ram&addr=%d&len=4' % (J, HS), True))[0]
        hw2 = words(fil(0)[0])
        mine = [struct.unpack('<H', hv[2*i:2*i+2])[0] for i in range(24)]
        real = [(hw2[i // 2 + 1] >> ((i & 1) * 16)) & 0xffff for i in range(24)]
        print('j%02d P4 has %06x bad-halves %s' % (k, hs, [(i, '%04x' % mine[i], '%04x' % real[i]) for i in range(24) if (hs >> i) & 1 and mine[i] != real[i]]), flush=True)
for k in range(8):
    if ingame(st()[J]): break
    time.sleep(6)
    if not ingame(st()[J]): press(J, 192, 163)
for t in range(8):
    time.sleep(4); I = dump('t+%02d' % (4 * t + 4), N)
shot(J, 'p4-in'); shot(0, 'p1-in')
t1 = ticks(6)
print('ticks/s after join', t1, flush=True)
hf, _ = fil(0); hw = words(hf)
eq = all(not [k for k in range(1, 13) if (words(fil(i)[0])[k] ^ hw[k]) & mask(k)] for i in range(N))
st4 = [stars(fil(i)[0]) for i in range(N)]
print('RESULT rule1 %s stars %s host-before %d (file A in the template %d) words-equal %s' % (
    'PASS' if eq and len(set(st4)) == 1 and st4[0] == host0 else 'FAIL', st4, host0, stars(tpl[10:10 + 0x44]) if tpl else -1, eq), flush=True)
print('RESULT speed %s min-after %.1f' % ('PASS' if min(t1.values()) >= 27 else 'FAIL', min(t1.values())), flush=True)
# #10: P4 (a guest) saves from the pause menu
def logn(k, ev, slot=None):
    n = 0
    for l in open('%s/logs/p%d.log' % (RUN, k + 1), errors='ignore'):
        f = l.split()
        if len(f) >= 4 and f[0] == 'COOP' and f[3] == str(ev) and (slot is None or f[4] == str(slot)): n += 1
    return n
h124, g258 = logn(0, 124, 0), logn(J, 258, 0)
key(J, 'START'); time.sleep(2); press(J, 128, 165); time.sleep(2); shot(J, 'pause-quit'); press(J, 128, 95); time.sleep(12)
shot(J, 'after-save'); shot(0, 'host-after-save')
S1 = savs()
for k in range(N):
    print('sav p%d: start %s | before %s | after %s | changed %s mtime+%s' % (k + 1, slots(tpl), slots(S0[k][0]), slots(S1[k][0]),
          S0[k][0] != S1[k][0], S1[k][1] > S0[k][1]), flush=True)
g_ok = all(S1[k][0] == S0[k][0] and S1[k][1] == S0[k][1] for k in range(1, N))
h_ok = logn(0, 124, 0) > h124 and logn(J, 258, 0) > g258
print('host 124 slot0 %d -> %d, guest 258 slot0 %d -> %d (host file bytes changed %s)' % (h124, logn(0, 124, 0), g258, logn(J, 258, 0), S1[0][0] != S0[0][0]), flush=True)
for k in range(N):
    for l in open('%s/logs/p%d.log' % (RUN, k + 1), errors='ignore'):
        f = l.split()
        if len(f) >= 4 and f[0] == 'COOP' and f[3] in ('271', '272'): print('P%d log %s' % (k + 1, ' '.join(f[3:])), flush=True)
print('RESULT guest-sav-unchanged %s host-sav-written %s' % ('PASS' if g_ok else 'FAIL', 'PASS' if h_ok else 'FAIL'), flush=True)
dump('end', N)
