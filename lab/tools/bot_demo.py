#!/usr/bin/env python3
"""bot_demo.py: the bot's demo, Whomp's Fortress at 2 players (bot.py).

From a state slot where both consoles are in WF's start area, in one session (lab --n 2, lobby, warp 7):
  Mario (console 1) runs to the top of the step block south-east of the start, a running jump onto it;
  Yoshi (console 0) goes around that block by a hand-placed waypoint, down to the east lawn;
  then Mario joins Yoshi (follow), both face each other, Mario punches, Yoshi jumps.
Recorded (inputs by frame, bot.py record/stop), replayed from the same state (check: same end positions),
the replay filmed to an MP4 (both consoles' screens side by side).

  bot_demo.py --port 8450 --slot 1 --out DIR [--run LABRUN]   (env XMAP, ROM: the lab's ROM and its xMAP)
"""
import argparse, json, math, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bot

ap = argparse.ArgumentParser()
ap.add_argument('--port', type=int, default=8450)
ap.add_argument('--slot', type=int, default=1, help='state slot: both players at the start of WF')
ap.add_argument('--out', required=True)
ap.add_argument('--mario', type=int, default=1)
ap.add_argument('--yoshi', type=int, default=0)
ap.add_argument('--run', help="the lab's run dir: the take's state files are copied next to it")
A = ap.parse_args()
os.makedirs(A.out, exist_ok=True)
log = open(os.path.join(A.out, 'demo.log'), 'w')


class Tee:
    def write(self, s): sys.stdout.write(s); log.write(s)
    def flush(self): sys.stdout.flush(); log.flush()


B = bot.Bot(A.port); B.out = Tee()
M, Y = A.mario, A.yoshi
B.lab.slot(A.slot); time.sleep(0.5)
I = B.lab.state()
B.say('start: %s' % ' | '.join('console %d L%s phase %s nm %s' % (x['i'], x.get('level'), x.get('phase'), x.get('nm')) for x in I))
take = os.path.join(A.out, 'take.json')
B.record(take, slot=8)
t0 = time.time()
res = {}
B.par([lambda: res.__setitem__('mario', B.goto(M, 3700, 3880, 60)),                       # A -> B, a step of 250 on the way
       lambda: res.__setitem__('yoshi', B.path(Y, [(4400, 4300), (4500, 3000)]))])        # around the block by a waypoint
res['follow'] = B.follow(M, Y, tol=260)
PM, PY = B.player(M), B.player(Y)
B.par([lambda: B.face(M, bot.ang_of(PY.x - PM.x, PY.z - PM.z)), lambda: B.face(Y, bot.ang_of(PM.x - PY.x, PM.z - PY.z))])
B.act(M, 'punch'); B.act(Y, 'jump')
doc = B.stop()
B.say('bot run: %.1f s, %s' % (time.time() - t0, res))
end = {i: B.player(i) for i in (M, Y)}
B.say('end: mario %s | yoshi %s | distance %.0f' % (end[M], end[Y], math.hypot(end[M].x - end[Y].x, end[M].z - end[Y].z)))
json.dump(B.trace, open(os.path.join(A.out, 'trace.json'), 'w'))
if A.run:
    import glob, shutil
    for f in glob.glob(os.path.join(A.run, 'states', 's8_p*.mst')): shutil.copy(f, A.out)
# the replay: same state, same inputs, filmed
ok = B.replay(take, video=os.path.join(A.out, 'demo.mp4'))
B.say('replay identical: %s' % ok)
I = B.lab.state()
B.say('session after: %s' % ' | '.join('console %d L%s nm %s div %s' % (x['i'], x.get('level'), x.get('nm'), x.get('ds', {}).get('cur', {}).get('div')) for x in I))
