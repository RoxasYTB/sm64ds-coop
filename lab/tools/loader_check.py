#!/usr/bin/env python3
"""loader_check.py PORT [EVERY]: on a lab started with LAB_LOADER=1 (a resident loader simulated in
0x023DA400..0x023FF000, server/main.cpp), each console's words there that are no longer the
pattern (the game's or the co-op's writes over the loader). EVERY > 0: again every EVERY s"""
import json, struct, sys, time, urllib.request
PORT = sys.argv[1]; EVERY = float(sys.argv[2]) if len(sys.argv) > 2 else 0
LO, HI, WORD = 0x023DA400, 0x023FF000, 0xE12FFF1E
H = 'http://127.0.0.1:%s' % PORT
def get(p):
    with urllib.request.urlopen(H + p, timeout=30) as r: return r.read()
while True:
    try:
        n = len(json.loads(get('/api/state?acts=0'))['inst'])
        out = []
        for i in range(n):
            b = get('/api/mem?i=%d&kind=ram&addr=%d&len=%d' % (i, LO, HI - LO))
            w = struct.unpack('<%dI' % (len(b) // 4), b)
            bad = [LO + 4 * k for k, v in enumerate(w) if v != WORD]
            out.append('P%d %d%s' % (i + 1, len(bad), ' @%08x' % bad[0] if bad else ''))
        print(time.strftime('%H:%M:%S'), 'loader words overwritten:', ' | '.join(out), flush=True)
    except Exception as e:
        print(time.strftime('%H:%M:%S'), 'no lab:', e, flush=True)
    if EVERY <= 0: break
    time.sleep(EVERY)
