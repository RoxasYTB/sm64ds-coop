#!/usr/bin/env python3
"""lobby9.py N STEP: issue #9 (env XP; labx.py). STEPs: lobby, key I KEYS, tap I X Y, wait S.
 the host leaves the lobby (back to the title) with guests in it; then HOST / JOIN again."""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import labx as xl
N = int(sys.argv[1]) if len(sys.argv) > 1 else 2
def vmin():
    s = xl.get('/api/state?acts=0')
    return min(i.get('frames', 0) for i in s['inst']) if s else -1
def dsw(sec):
    g = vmin() + sec * 60; lim = time.time() + 20 * sec
    while vmin() < g and time.time() < lim: time.sleep(0.4)
def tap(i, x, y): xl.press(i, frames=4, tx=x, ty=y)
def shots(tag):
    for i in range(N): xl.shot(i, '%s_c%d.png' % (tag, i))
def lab(tag):
    s = xl.get('/api/state?acts=0')
    print(tag, [(x['i'], x.get('level'), x.get('phase'), x.get('crash')) for x in s['inst']]); sys.stdout.flush()
step = sys.argv[2] if len(sys.argv) > 2 else 'lobby'
if step == 'lobby':   # host + guests into the lobby (no start)
    dsw(13); tap(0, 62, 163); dsw(3); tap(0, 55, 66); dsw(3)
    for i in range(1, N): tap(i, 192, 163)
    dsw(12); lab('lobby'); shots('l9a')
elif step == 'hostB':  # the host leaves with B
    for k in range(3): xl.press(0, 'B', 6); dsw(1)
    dsw(3); lab('hostB'); shots('l9b')
elif step == 'wait':
    dsw(float(sys.argv[3]) if len(sys.argv) > 3 else 5); lab('wait'); shots('l9c')
elif step == 'tap':
    i, x, y = map(int, sys.argv[3:6]); tap(i, x, y); dsw(2); lab('tap'); shots('l9t')
elif step == 'key':
    i = int(sys.argv[3]); xl.press(i, sys.argv[4], 6); dsw(2); lab('key'); shots('l9k')
