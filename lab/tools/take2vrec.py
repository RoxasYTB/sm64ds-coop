#!/usr/bin/env python3
"""take2vrec.py TAKE.json OUT_DIR [--port 8480] [--frames N] [--grid out.mp4]

A bot take (bot.py record/stop: take.json + its states sN_p*.mst, sN_base.txt) replayed by the video
server (~/Projets/cooplab-video, the same lab with /api/vrec: every console's screens rendered at
--scale, x264, one video frame per emulated frame). The server must run with the take's ROM, and its
--run dir must be given (--vrun) so the states can be put in it:

  LAB_CACHE=1 ROM=the take's rom.nds sh ~/Projets/cooplab-video/tools/vserve.sh 4 8480 VRUN \\
      --scale 5 --renderer compute --codec x264 --crf 16 --preset veryfast --rate 60 --enc-threads 1
  take2vrec.py take.json OUT --port 8480 --vrun VRUN --grid out.mp4

OUT gets p{i+1}_top.mp4 / p{i+1}_bottom.mp4 (as cooplab-video's footage/: meta.json, rec.txt, run.json) and,
with --grid, the top screens 2x2 in 1920x1080 (ffmpeg only, no Remotion). The trajectory is checked
frame by frame (needs the take's lab and the video server on the same core timing: LAB_CACHE=1 on both, or on neither) against the take's .traj.json over the frames recorded (the server's /api/watch)."""
import argparse, glob, json, os, shutil, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bot import Bot, compare_traj

ap = argparse.ArgumentParser()
ap.add_argument('take'); ap.add_argument('out')
ap.add_argument('--port', type=int, default=8480)
ap.add_argument('--vrun', required=True, help="the video server's --run dir")
ap.add_argument('--frames', type=int, default=0, help='frames recorded (default: the whole take)')
ap.add_argument('--grid', help='a 1920x1080 2x2 of the top screens')
A = ap.parse_args()

doc = json.load(open(A.take)); slot = doc['slot']; td = os.path.dirname(os.path.abspath(A.take))
os.makedirs(os.path.join(A.vrun, 'states'), exist_ok=True); os.makedirs(A.out, exist_ok=True)
sts = glob.glob(os.path.join(td, 's%d_*' % slot))
if not sts: sys.exit('no states s%d_* next to the take' % slot)
for f in sts: shutil.copy(f, os.path.join(A.vrun, 'states'))

B = Bot(port=A.port, run=A.vrun); L = B.lab
n = len(doc['frames']); NF = A.frames or max(doc['frames'])
L.pause(True)
L.slot(slot, run=False)                       # (one call: paused, every console)
B.queue_take(doc)
B._watch(True)
r = L.post('/api/vrec?dir=%s&frames=%d&delay=4' % (os.path.abspath(A.out), NF))
B.say('recording armed: %s' % r)
L.post('/api/speed?x=0'); t0 = time.time(); L.pause(False)
while True:
    v = L.get('/api/vrec'); cons = v['cons'][:n]
    if all(c and c['state'] == 2 for c in cons): break
    time.sleep(0.5)
L.pause(True); wall = time.time() - t0
B._watch(False)
open(os.path.join(A.out, 'rec.txt'), 'wb').write(L.get('/api/rec', raw=True))
json.dump({'take': os.path.abspath(A.take), 'slot': slot, 'n': n, 'frames': NF, 'wall_s': wall}, open(os.path.join(A.out, 'run.json'), 'w'), indent=1)
B.say('recorded %d frames x %d consoles in %.1f s' % (NF, n, wall))

tp = A.take[:-5] + '.traj.json'
if os.path.exists(tp):
    ref = json.load(open(tp)); got = B._traj(n)
    # only the frames this recording ran through (a shorter --frames: the take's start), its last one
    # left out (cut between two writes by the pause)
    end = {i: max(g) for i, g in got.items() if g}
    sub = {i: {k: v for k, v in t.items() if int(i) in end and int(k) < end[int(i)]} for i, t in ref.items()}
    ok, rep = compare_traj(sub, got)
    for l in rep: B.say('video replay ' + l)
    B.say('video replay identical, every frame: %s' % ok)

if A.grid:
    tops = [os.path.join(A.out, 'p%d_top.mp4' % (i + 1)) for i in range(n)]
    ins = sum([['-i', t] for t in tops], [])
    if n >= 4:
        fc = ''.join('[%d:v]scale=720:540:flags=lanczos[v%d];' % (i, i) for i in range(4))
        fc += '[v0][v1][v2][v3]xstack=inputs=4:layout=0_0|w0_0|0_h0|w0_h0,pad=1920:1080:240:0:color=black[o]'
    else:
        w = 1920 // n
        fc = ''.join('[%d:v]scale=%d:-2:flags=lanczos[v%d];' % (i, w, i) for i in range(n))
        fc += ''.join('[v%d]' % i for i in range(n)) + 'hstack=inputs=%d,pad=1920:1080:(ow-iw)/2:(oh-ih)/2[o]' % n
    subprocess.run(['nice', '-n', '19', 'ffmpeg', '-v', 'error', '-y'] + ins + ['-filter_complex', fc, '-map', '[o]',
                    '-c:v', 'libx264', '-crf', '18', '-preset', 'medium', '-pix_fmt', 'yuv420p', '-threads', '2', A.grid], check=True)
    B.say('grid %s' % A.grid)
