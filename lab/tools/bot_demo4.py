#!/usr/bin/env python3
"""bot_demo4.py: the bot at 4 players in the castle grounds (bot.py).

From a state slot where the 4 consoles are at the grounds' start (lab --n 4, lobby, warp 1), one session:
  each player runs alone to its own place at the head of the bridge (x -300 .. 300, z 2400);
  then console 0 crosses the bridge to the castle door and the 3 others follow in a file (each the one before);
  at the door: Mario (or whoever) jumps, the others punch.
Recorded with the trajectory of every player object at every frame (bot.py record/stop, LABRUN), replayed
from the same state and checked frame by frame, the replay filmed (the 4 consoles side by side).

  bot_demo4.py --port 8470 --slot 2 --out DIR --run LABRUN      (env XMAP, ROM)
"""
import argparse, glob, json, os, shutil, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bot

ap = argparse.ArgumentParser()
ap.add_argument('--port', type=int, default=8470)
ap.add_argument('--slot', type=int, default=2)
ap.add_argument('--out', required=True)
ap.add_argument('--run', required=True, help="the lab's run dir (trajectories, state files)")
ap.add_argument('--take-slot', type=int, default=8)
A = ap.parse_args()
os.makedirs(A.out, exist_ok=True)
log = open(os.path.join(A.out, 'demo.log'), 'w')


class Tee:
    def write(self, s): sys.stdout.write(s); log.write(s)
    def flush(self): sys.stdout.flush(); log.flush()


B = bot.Bot(A.port, run=A.run); B.out = Tee()
B.lab.slot(A.slot); time.sleep(0.5)
I = B.lab.state(); N = len(I)
B.say('start: %s' % ' | '.join('console %d L%s phase %s nm %s ch %s' % (x['i'], x.get('level'), x.get('phase'), x.get('nm'), x['pl'][0]['ch']) for x in I))
take = os.path.join(A.out, 'take.json')
B.record(take, slot=A.take_slot)
t0 = time.time(); res = {}
spots = [(-300 + 200 * i, 2400) for i in range(N)]
B.par([(lambda i=i: res.__setitem__('spot%d' % i, B.goto(i, *spots[i], tol=50, timeout=40))) for i in range(N)])
B.say('at the bridge: %.1f s' % (time.time() - t0))
import threading
done = threading.Event()
def lead():
    res['door'] = B.path(0, [(0, 1800), (0, 300)], tol=80, timeout=40); done.set()
legs = [lead]
legs += [(lambda i=i: res.__setitem__('file%d' % i, B.follow(i, i - 1, tol=220, timeout=50, until=done.is_set))) for i in range(1, N)]
B.par(legs)
B.par([(lambda i=i: B.act(i, 'jump' if I[i]['pl'][0]['ch'] != 3 else 'punch')) for i in range(N)])
doc = B.stop()
B.say('bot run: %.1f s, %s' % (time.time() - t0, res))
for i in range(N): B.say('end %d: %s' % (i, B.player(i)))
for f in glob.glob(os.path.join(A.run, 'states', 's%d_*' % A.take_slot)): shutil.copy(f, A.out)
ok = B.replay(take, video=os.path.join(A.out, 'demo4.mp4'), speed=0.5, scale=1)
B.say('replay identical, every frame: %s' % ok)
I = B.lab.state()
B.say('session after: %s' % ' | '.join('console %d nm %s div %s' % (x['i'], x.get('nm'), x.get('ds', {}).get('cur', {}).get('div')) for x in I))
