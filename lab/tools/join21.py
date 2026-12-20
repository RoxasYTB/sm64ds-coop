#!/usr/bin/env python3
"""join21.py PORT XMAP OUTDIR MODE [N]: issue #21 on a lab booted with NO lobby, from a save whose
three files are new (`bin/cooplab --save` a copy of test.sav with slots 0-2 and their mirrors at
+0x1000 erased to 0xff: the opening's TOUCH TO START comes first).
MODE late: P1 hosts file A (new) with P2..P(N-1); the last console JOINs once they are in game.
MODE rejoin: all in from the lobby; the last console is reset once in game, then JOINs again.
Dumps each console's g_save_block.file (stars, character, flags2) and players' characters; shots."""
import json, re, struct, sys, time, urllib.request
PORT, XMAP, OUT, MODE = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
N = int(sys.argv[5]) if len(sys.argv) > 5 else 2
H = 'http://127.0.0.1:%s' % PORT
SB = None
for l in open(XMAP, errors='ignore'):
    m = re.match(r'(?:#>|\s+)([0-9A-F]{8})\s.*?\bg_save_block\b', l)
    if m: SB = int(m.group(1), 16)
def get(p, raw=False):
    with urllib.request.urlopen(H + p, timeout=10) as r: b = r.read()
    return b if raw else json.loads(b)
def post(p): urllib.request.urlopen(urllib.request.Request(H + p, data=b'', method='POST'), timeout=10).read()
def press(i, x, y): post('/api/press?i=%d&tx=%d&ty=%d&frames=4' % (i, x, y))
def st(): return get('/api/state')['inst']
def shot(i, tag): open('%s/%s-p%d.png' % (OUT, tag, i + 1), 'wb').write(get('/api/shot?i=%d' % i, True))
def fil(i):
    b = get('/api/mem?i=%d&kind=ram&addr=%d&len=%d' % (i, SB, 0x330), True)
    n = sum(bin(x).count('1') for x in b[0x14:0x32])
    return 'stars %2d ch %d f43 %02x flags2 %08x act %d' % (n, b[0x41], b[0x43], struct.unpack('<I', b[8:12])[0], b[0x328])
def dump(tag):
    I = st()
    for x in I:
        pl = ' '.join('%d:%s' % (p['aid'], 'MLWY'[p['ch'] & 3]) for p in x['pl'] if p['on'])
        print('%-8s P%d lv %3s ph %s nm %s | %s | players %s' % (tag, x['i'] + 1, x.get('level'), x.get('phase'), x.get('nm'), fil(x['i']), pl), flush=True)
time.sleep(14)
for i in range(N): press(i, 128, 100)   # the opening's TOUCH TO START (no file yet)
time.sleep(16)
press(0, 62, 163); time.sleep(3)   # HOST
press(0, 55, 66); time.sleep(3)    # file A
first = list(range(1, N)) if MODE == 'rejoin' else list(range(1, N - 1))
joiners = [N - 1]
for i in first: press(i, 192, 163)
time.sleep(9)
dump('lobby')
for k in range(40):
    press(0, 128, 166)             # start
    time.sleep(3)
    if st()[0].get('level') not in (None, 0, -1): break
time.sleep(8)
dump('host-in'); shot(0, 'a-host')
if MODE == 'rejoin':
    time.sleep(10); dump('all-in')
    last = N - 1
    post('/api/reset?i=%d' % last); time.sleep(14)
    press(last, 128, 100); time.sleep(16)
    joiners = [last]
for i in joiners: press(i, 192, 163)
for k in range(16):
    time.sleep(1)
    for i in joiners: shot(i, 'j%02d' % k)
for t in range(12):
    time.sleep(4)
    dump('t+%02d' % (4 * t + 4))
    if t in (1, 3, 6): [shot(i, 'b%02d' % t) for i in range(N)]
for i in range(N): shot(i, 'z-end')
