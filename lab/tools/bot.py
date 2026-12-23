#!/usr/bin/env python3
"""bot.py: a light bot that plays in the Coop Lab (emulator side only, nothing in the ROM).

It drives one console's own player with the lab's scripted input (/api/press): the touch screen
as an analog stick, the buttons for the moves. Closed loop on the player read in RAM (/api/mem,
fields of daPly_c from the readable decomp), a straight line to the target plus reflexes
(jump when blocked against a wall or when the floor ends ahead, from the stage's KCL: kcl.py).

    import bot
    B = bot.Bot(port=8450, xmap='.../final_link.o.xMAP', rom='.../rom.nds')
    B.goto(0, x, z, tol=60)               # console 0's player walks/runs to (x, z)
    B.path(0, [(x1, z1), (x2, z2)])       # waypoints given by hand
    B.act(0, 'jump' | 'punch' | 'crouch' | 'longjump' | 'groundpound' | 'grab')
    B.face(0, angle)                      # turns on the spot (s16 angle, 0 = +z)
    B.follow(0, 1, tol=120)               # console 0's player to console 1's player (Yoshi or not)
    B.par([lambda: B.goto(0, ...), lambda: B.goto(1, ...)])   # several consoles at once

Recording / replay (frame exact): with B.record('take.json') ... B.stop() the lab is paused, the
state saved and loaded (slot), every console's input script is taken out of /api/rec from that
frame on; bot.py replay take.json loads the same state and queues the same inputs, frame for frame.

The stick (stage_scene.cpp, check_input): a touch fixes the origin for TOUCH_DELAY_FRAMES (5)
frames, then the stick is the offset from it (radius 36 px, dead zone 4, angle = atan2(dx, dy)
on the screen, camera relative). So the finger stays down at (128, 96) for the whole move and
the stick is (128 + dx, 96 + dy). The camera yaw is read from the view matrix
(column 2 of g_view_mtx = m_desired_angle_y - pad angle).

CLI:  bot.py [--port P] [--xmap X] [--rom R] state | goto I X Z | follow I J | act I NAME |
      face I ANG | replay FILE [OUT.mp4] | kclcheck I
"""
import argparse, json, math, os, struct, sys, threading, time, urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kcl as kclmod

# daPly_c fields (offsets from the readable decomp, include/game/player/player_actor.h, g++ -m32 offsetof)
OFF = dict(pos=0x5c, ang=0x8c, horz_speed=0x98, speed=0xa4, state=0x370, prev_state=0x374,
           ground_y=0x644, desired_ang=0x6d2, airborne=0x6de, clsn=0x6e9, wall_n=0x560)
PLY_LEN = 0x700
PLAYER_ACTOR = 0xbf                # the players' actor id (daPly_c)
CX, CY, R = 128, 96, 34          # the stick's centre on the touch screen and the offset used at full tilt
ORIGIN_FRAMES = 14                # > TOUCH_DELAY_FRAMES (5 game frames = 10 emulated: the game runs at 30 fps)
# the save's control mode, as seen in the lab: B jumps, A punches (and grabs), R crouches
KEYS = dict(jump='B', punch='A', grab='A', crouch='R')
J, PU, CR = KEYS['jump'], KEYS['punch'], KEYS['crouch']
MAG_MIN = 0.42                    # below ~0.35 of the stick the player does not start walking
DROP_OK = 900                     # a drop walked off as is (bigger: a stop at the edge, unless a jump lands)
RUNUP = 450                       # the run-up a 140..320 step needs (a running jump at full speed)
STOP_LAT = 7                      # game frames from letting the stick go to the skid (stop_dist)
LAT = 5                           # game frames from a press here to the player's reaction (lockstep delay + queue)


def s16(v): return (int(v) + 0x8000) % 0x10000 - 0x8000
def ang_of(dx, dz): return s16(round(math.atan2(dx, dz) * 32768 / math.pi))


class Lab:
    def __init__(self, port):
        self.port = port; self.lock = threading.Lock(); self.trnow = True

    def _req(self, path, post=False, raw=False, t=10, tries=4):
        url = 'http://127.0.0.1:%d%s' % (self.port, path)
        for k in range(tries):
            try:
                rq = urllib.request.Request(url, data=b'' if post else None, method='POST' if post else 'GET')
                with urllib.request.urlopen(rq, timeout=t) as r:
                    b = r.read()
                return b if raw else (json.loads(b) if b[:1] in (b'{', b'[') else b)
            except Exception as e:
                err = e; time.sleep(0.2)
        raise RuntimeError('lab %s: %s' % (path, err))

    def get(self, p, **k): return self._req(p, **k)
    def post(self, p, **k): return self._req(p, post=True, **k)
    def mem(self, i, a, n): return self._req('/api/mem?i=%d&addr=%d&len=%d' % (i, a, n), raw=True)
    def pause(self, on): self.post('/api/pause?on=%d' % (1 if on else 0))

    def slot(self, slot, save=False, run=True):
        """state save/load of every console (one call: the lab parks each console first, up to 30 s;
        a second call during it would leave the lab paused), then running again if run"""
        self.pause(True)
        r = self._req('/api/state/%s?slot=%d' % ('save' if save else 'load', slot), post=True, t=45, tries=1)
        if run: self.pause(False)
        if not (isinstance(r, dict) and r.get('ok')): raise RuntimeError('state %s slot %d failed' % ('save' if save else 'load', slot))

    def frames(self):
        """every console's emulated frame now (/api/trnow; a lab binary older than c24 lacks it: then the
        telemetry's, up to 30 ms old)"""
        if self.trnow:
            try:
                return json.loads(self._req('/api/trnow', raw=True, tries=1))
            except RuntimeError:
                self.trnow = False
                print('lab :%d has no /api/trnow (build lab/bin/cooplab-c24+): frames from the telemetry' % self.port, file=sys.stderr)
        return [x['frames'] for x in self.state()]
    def state(self): return self._req('/api/state?acts=0')['inst']

    def press(self, i, keys='', frames=1, tx=None, ty=None):
        q = '/api/press?i=%d&frames=%d' % (i, frames)
        if keys: q += '&keys=' + keys
        if tx is not None: q += '&tx=%d&ty=%d' % (tx, ty)
        r = self.post(q)
        return r.get('queued', 0) if isinstance(r, dict) else 0


def load_syms(xmap):
    """g_players and the player's state machine states (daPly_c::s_state_*), from the build's xMAP"""
    s = {}; states = {}
    for line in open(xmap, errors='replace'):
        p = line.split()
        if len(p) >= 4 and p[2].startswith('.'):
            nm = p[3]
            if nm in ('g_players', 'g_controller_inputs', 'g_view_mtx', 's_actor_list'):
                s[nm] = int(p[0], 16)
            elif nm.startswith('daPly_c::s_state_'):
                states[int(p[0], 16)] = nm[len('daPly_c::s_state_'):]
            elif nm.startswith('st_') and p[1] == '00000018' and '(player_states.o)' in line:
                states[int(p[0], 16)] = nm[3:]
    return s, states


class Player:
    __slots__ = ('x', 'y', 'z', 'ry', 'hs', 'vy', 'gy', 'air', 'st', 'des', 'clsn', 'frame', 'ok')

    def __repr__(self):
        return '(%.0f %.0f %.0f) ry %d hs %.1f vy %.1f gy %.0f air %d %s' % (self.x, self.y, self.z, self.ry, self.hs, self.vy, self.gy, self.air, self.st)


class Bot:
    def __init__(self, port=8450, xmap=None, rom=None, log=True, run=None):
        self.lab = Lab(port)
        self.run = run or os.environ.get('LABRUN')    # the lab's --run dir (the per-frame trajectory files)
        self.xmap = xmap or os.environ.get('XMAP'); self.rom = rom or os.environ.get('ROM')
        self.sym, self.states = load_syms(self.xmap)
        self.kcl = {}; self.touch = {}; self.log = log; self.out = sys.stdout
        self.trace = []; self.qend = {}; self.kcl_by_level = {}

    # ---------- reading
    def player(self, i):
        b = self.lab.mem(i, self.sym['g_players'], 4)
        p = struct.unpack('<I', b)[0]
        P = Player(); P.ok = 0x02000000 <= p < 0x02400000
        if not P.ok: return P
        d = self.lab.mem(i, p, PLY_LEN)
        P.x, P.y, P.z = (v / 4096 for v in struct.unpack_from('<3i', d, OFF['pos']))
        P.ry = struct.unpack_from('<h', d, OFF['ang'] + 2)[0]
        P.hs = struct.unpack_from('<i', d, OFF['horz_speed'])[0] / 4096
        P.vy = struct.unpack_from('<i', d, OFF['speed'] + 4)[0] / 4096
        P.gy = struct.unpack_from('<i', d, OFF['ground_y'])[0] / 4096
        P.des = struct.unpack_from('<h', d, OFF['desired_ang'])[0]
        P.air = d[OFF['airborne']]; P.clsn = d[OFF['clsn']]
        st = struct.unpack_from('<I', d, OFF['state'])[0]
        P.st = self.states.get(st, hex(st))
        return P

    def pad(self, i):
        """the game's stick for slot 0 (g_controller_inputs[0]): mag (0..4096), ang"""
        c = struct.unpack('<hhHHhhhhBBBBBB', self.lab.mem(i, self.sym['g_controller_inputs'], 22))
        return dict(mag=c[4], ang=c[7], touching=c[12])

    def stage(self, i):
        """the stage's KCL (found in console i's RAM once per level/area, then cached)"""
        try:
            x = self.lab.state()[i]; key = (x.get('level'), x.get('area'))
        except Exception:
            key = None
        if key is not None and key in self.kcl_by_level: return self.kcl_by_level[key]
        K = self._stage_ram(i)
        if key is not None and K is not None: self.kcl_by_level[key] = K
        return K

    def _stage_ram(self, i):
        ram = self.lab.mem(i, 0x02000000, 0x400000)
        for k in self.kcl.values():
            d = k._probe
            if ram.find(d[0]) >= 0 and ram.find(d[1]) >= 0: return k
        K = kclmod.Kcl.from_ram(self.rom, ram)
        if K:
            raw = kclmod.Rom(self.rom).get('data/stage/%s/%s.kcl' % (K.name, K.name))
            oa, ob = (len(raw) // 3) & ~3, (len(raw) * 2 // 3) & ~3
            K._probe = (raw[oa:oa + 32], raw[ob:ob + 32]); self.kcl[K.name] = K
        return K

    def say(self, *a):
        if self.log: print(*a, file=self.out); self.out.flush()

    # ---------- low level input: the finger on the touch screen + buttons, K frames at a time
    def _send(self, i, keys='', frames=2, stick=None):
        """stick None: finger up; (ang_pad, mag 0..1): finger down at the offset; 0: finger down, neutral"""
        if stick is None:
            self.touch[i] = False
            return self._push(i, keys, frames)
        if not self.touch.get(i):
            self._push(i, '', ORIGIN_FRAMES, CX, CY); self.touch[i] = True
        if stick == 0:
            return self._push(i, keys, frames, CX, CY)
        a, m = stick
        r = R * max(0.0, min(1.0, m))
        t = a * math.pi / 32768
        tx, ty = CX + round(r * math.sin(t)), CY + round(r * math.cos(t))
        return self._push(i, keys, frames, tx, ty)

    def _push(self, i, keys, frames, tx=None, ty=None):
        """queues one script entry; returns how many frames of input are still queued ahead of now"""
        now = self.lab.frames()[i]
        end = max(self.qend.get(i, 0), now)
        self.lab.press(i, keys, frames, tx, ty)
        self.qend[i] = end + frames
        return self.qend[i] - now

    def now(self, i):
        return self.lab.frames()[i]

    def ahead(self, i):
        return self.qend.get(i, 0) - self.lab.frames()[i]

    def drain(self, i, keep=2, timeout=2):
        """waits till at most `keep` frames of input are queued (never empty while the finger is down)"""
        t0 = time.time()
        while self.ahead(i) > keep and time.time() - t0 < timeout: time.sleep(0.004)

    def cam_yaw(self, i):
        """the camera's yaw: column 2 of g_view_mtx (MtxFx43), the same angle as m_desired_angle_y - pad angle"""
        m = struct.unpack('<12i', self.lab.mem(i, self.sym['g_view_mtx'], 48))
        return ang_of(m[2], m[8])

    def stick_for(self, i, world_ang, P=None):
        """the pad angle that moves console i's player towards world_ang"""
        return s16(world_ang - self.cam_yaw(i))

    def release(self, i, frames=2):
        self._send(i, '', frames, None)

    def wait_frames(self, i, n):
        f0 = self.lab.frames()[i]
        t0 = time.time()
        while self.lab.frames()[i] < f0 + n and time.time() - t0 < 10 + n / 20: time.sleep(0.004)

    # ---------- moves
    def stop_dist(self, hs):
        """how far the player still goes once the stick is let go at speed hs (game units, measured in the
        lab: the input lands ~STOP_LAT game frames later, then a skid from <= 13.4 losing 2 a frame;
        Mario 34 -> 290, Yoshi 30.2 -> 252, a walk at 4.4 -> 35)"""
        v = min(hs, 13.4); tail = 0.0
        while v > 0: tail += v; v -= 2
        return hs * STOP_LAT + tail

    def _step_ahead(self, K, P, ang, dists):
        """the rise of the floor at these distances along ang (None: no floor within +400)"""
        hx, hz = math.sin(ang * math.pi / 32768), math.cos(ang * math.pi / 32768)
        out = []
        for la in dists:
            up = K.floor(P.x + hx * la, P.z + hz * la, P.y + 400)
            out.append(None if up is None else up - P.y)
        return out

    def _edge(self, K, P, ang, la):
        """(floor at la, True if the floor ends before la: none there, or a fall of > 120 within 20 units;
        a slope down, however steep, is not an edge)"""
        hx, hz = math.sin(ang * math.pi / 32768), math.cos(ang * math.pi / 32768)
        prev = P.y; k = 20.0; edge = False; f = P.y
        while k <= la:
            f = K.floor(P.x + hx * k, P.z + hz * k, prev + 60)
            if f is None or f < prev - 120: edge = True; break
            prev = f; k += 20
        if edge: f = K.floor(P.x + hx * la, P.z + hz * la, P.y + 60)
        return f, edge

    def _player_ahead(self, i, P, ang, dist=170, cone=0x2aaa):
        """another player (g_players[1..3] of console i) within dist, within +-60 degrees of ang"""
        ptrs = struct.unpack('<4I', self.lab.mem(i, self.sym['g_players'], 16))
        for p in ptrs[1:]:
            if not 0x02000000 <= p < 0x02400000: continue
            x, y, z = (v / 4096 for v in struct.unpack('<3i', self.lab.mem(i, p + OFF['pos'], 12)))
            if abs(y - P.y) < 200 and math.hypot(x - P.x, z - P.z) < dist and abs(s16(ang_of(x - P.x, z - P.z) - ang)) < cone:
                return True
        return False

    def _flat_to(self, K, P, x, z):
        """no step up (> 60) and no edge between the player and (x, z): a slide there is not stopped by a wall"""
        if K is None: return True
        d = math.hypot(x - P.x, z - P.z)
        if d < 1: return True
        ang = ang_of(x - P.x, z - P.z)
        return not self._is_step(K, P, ang, d) and not self._edge(K, P, ang, d)[1]

    def _is_step(self, K, P, ang, la):
        """a step (a jump needed), not a slope: the floor rises > 50 within 40 units somewhere before la"""
        hx, hz = math.sin(ang * math.pi / 32768), math.cos(ang * math.pi / 32768)
        prev = P.y; k = 20.0
        while k <= la:
            f = K.floor(P.x + hx * k, P.z + hz * k, P.y + 400)
            if f is not None and f - prev > 50: return True
            if f is not None: prev = f
            k += 20
        return False

    def goto(self, i, x, z, tol=60, timeout=20, run=1.0, stop=True, jumps=True, settle=True, unblock=True):
        """runs console i's player to (x, z) in a straight line, with reflexes. True when within tol.
        x may be a function returning (x, z) (a moving target: follow). Reflexes, on the ground and heading
        the right way: a step 60..320 up ahead (KCL) -> a running jump timed for the latency; a step too high
        for a standing jump (> 140) with too little speed -> back off for a run-up first; the floor ends or drops
        > 300 ahead -> jump if a landing is in reach, else stop at the edge; blocked (no progress for 8 game
        frames) -> jump (twice), then side steps (3 at most), then give up.
        Stopping: the stick is let go when the distance left is the slide (stop_dist), so the player brakes
        before the target instead of sliding past; a short slow correction if it still misses by > tol."""
        K = self.stage(i) if jumps else None
        target = x if callable(x) else None
        t0 = time.time(); fails = 0; side = 0; sideT = 0; n = 0; cool = 0; sides = 0; runups = 0
        hist = []; runup = None; walked = 0; dodges = 0; gone = 0; talks = 0
        def start_runup(P, why):
            # back off along the line from the target, as far as RUNUP (less if the floor ends): then run at it
            ux, uz = (P.x - x), (P.z - z); dd = math.hypot(ux, uz) or 1; ux /= dd; uz /= dd
            for r in (RUNUP, RUNUP * 0.7, RUNUP * 0.45):
                f = K.floor(P.x + ux * r, P.z + uz * r, P.y + 60) if K else P.y
                if f is not None and abs(f - P.y) < 120: break
            self.say('goto %d: %s: run-up of %.0f' % (i, why, r))
            return (P.x + ux * r, P.z + uz * r)
        while time.time() - t0 < timeout:
            P = self.player(i)
            if not P.ok:
                # (no player: a level loading, the console reset; gone for 2 s: given up)
                gone = gone or time.time()
                if time.time() - gone > 2:
                    self.release(i, 1); self.say('goto %d: no player any more, given up' % i); return False
                time.sleep(0.05); continue
            gone = 0
            if P.st == 'talk':
                # a box opened on the way (a sign walked into, a Toad): read through it (jump button), then on
                talks += 1
                if talks == 1: self.say('goto %d: a box opened at (%.0f %.0f), reading through it' % (i, P.x, P.z))
                if talks > 60:
                    self.release(i, 1); self.say('goto %d: the box does not close, given up' % i); return False
                tb = time.time()
                self.release(i, 4); self._send(i, J, 4); self.release(i, 8)   # (the jump button turns the pages)
                # (the player stays in 'talk' a few frames after the box closed, and the state read lags
                # the press: a press sent too soon reads the sign again. ~1 s a page)
                self.drain(i, 0); self.wait_frames(i, 48); hist.clear(); n = 0
                t0 += time.time() - tb   # (the reading does not count against the timeout)
                continue
            if target: x, z = target()
            if runup and math.hypot(runup[0] - P.x, runup[1] - P.z) < 70: runup = None; hist.clear(); n = 0
            dx, dz = x - P.x, z - P.z; d = math.hypot(dx, dz)
            hist.append((P.x, P.z)); n += 1; cool -= 1
            self.trace.append((i, self.now(i), round(P.x), round(P.y), round(P.z), round(P.hs, 1), P.st))
            ground = not P.air and abs(P.y - P.gy) < 2
            # (the slide is predicted from a run only: a landing ('land') brakes by itself)
            if not runup and ground and (d < tol or (stop and n > 4 and P.st == 'walk' and d <= self.stop_dist(P.hs) + tol * 0.3
                                                      and self._flat_to(K, P, x, z))):
                if not stop:
                    self.say('goto %d: by (%.0f %.0f) d %.0f in %.1f s' % (i, P.x, P.z, d, time.time() - t0)); return True
                self._send(i, '', 2, 0); self.release(i, 1)
                if not settle:
                    self.say('goto %d: at (%.0f %.0f) d %.0f in %.1f s' % (i, P.x, P.z, d, time.time() - t0)); return True
                Q = self.at_rest(i)
                if target: x, z = target()
                dd = math.hypot(x - Q.x, z - Q.z)
                if dd > tol and time.time() - t0 < timeout:
                    self.say('goto %d: stopped %.0f from the target, slow correction' % (i, dd))
                    return self.goto(i, target or x, z, tol, timeout - (time.time() - t0), run=0.45, stop=True, jumps=jumps,
                                     settle=dd > 2 * tol, unblock='soft')
                self.say('goto %d: at (%.0f %.0f) d %.0f in %.1f s' % (i, Q.x, Q.z, dd, time.time() - t0))
                return True
            want = ang_of(dx, dz) if not runup else ang_of(runup[0] - P.x, runup[1] - P.z)
            if side and time.time() < sideT: want = s16(want + side)
            else: side = 0
            mag = run
            pa = self.stick_for(i, want)
            keys = ''
            if P.st in ('ledge_grab', 'ledge_hang') and cool <= 0:
                # hanging on a ledge: the stick to the wall and a jump climbs up
                keys = J; self.say('goto %d: on a ledge at (%.0f %.0f %.0f), climb' % (i, P.x, P.y, P.z))
                pa = self.stick_for(i, P.ry); mag = 1.0
            elif ground and cool <= 0 and n > 12 and not side and not runup:
                head_ok = abs(s16(P.ry - want)) < 0x1800
                if K is not None and head_ok and P.hs > 6:
                    # timing (game frames): the input lands LAT frames later, the body stops ~50 short of a
                    # wall, a running jump is above +250 from ~6 to ~13 frames after take-off
                    if P.hs > 18:
                        # (the latest safe take-off: the earliest one lands far past a narrow block)
                        for la in (P.hs * (LAT + 7) + 50, P.hs * (LAT + 6.2) + 50):
                            if la > d + 60: continue
                            r_ = self._step_ahead(K, P, P.ry, [la])[0]
                            if r_ is not None and 60 < r_ < 320 and self._is_step(K, P, P.ry, la):
                                keys = J; self.say('goto %d: step %.0f up %.0f ahead at (%.0f %.0f), jump' % (i, r_, la, P.x, P.z)); break
                    elif runups < 2:
                        # too slow for the jump a high step needs: back off for a run-up before reaching it
                        near = [r for r in self._step_ahead(K, P, want, (70, 110, 150)) if r is not None]
                        if near and 140 < max(near) < 320 and d > 150 and self._is_step(K, P, want, 150):
                            runups += 1; runup = start_runup(P, 'step %.0f up close ahead, too slow for it' % max(near))
                    if not keys and not side:
                        hx, hz = math.sin(P.ry * math.pi / 32768), math.cos(P.ry * math.pi / 32768)
                        la = P.hs * (LAT + 1) + 20
                        if la < d:
                            fy, edge = self._edge(K, P, P.ry, la)
                            if edge:
                                # a landing within a running jump (~12 game frames of flight)?
                                land = [K.floor(P.x + hx * (la + P.hs * k), P.z + hz * (la + P.hs * k), P.y + 200) for k in (4, 6, 8, 10, 12)]
                                if any(f is not None and f > P.y - 150 for f in land):
                                    keys = J; self.say('goto %d: the floor ends ahead at (%.0f %.0f), jump' % (i, P.x, P.z))
                                elif fy is not None and fy > P.y - DROP_OK and fy > -1500:
                                    pass                     # (a drop the player just walks off: no fall damage)
                                elif d > la + 100:
                                    self._send(i, '', 2, 0); self.release(i, 1)
                                    self.say('goto %d: the floor ends ahead at (%.0f %.0f) and no landing within a jump: stop' % (i, P.x, P.z))
                                    return False
                # blocked: no progress over 8 game frames although the stick is held
                if unblock and not keys and not side and not runup and len(hist) > 8:
                    mv = math.hypot(hist[-1][0] - hist[-9][0], hist[-1][1] - hist[-9][1])
                    if mv < 16 and self._player_ahead(i, P, want) and dodges < 8:
                        # another player in the way (a file, a crowd at a door): a dodge, not a jump nor a give-up
                        dodges += 1; side = (0x2800 if dodges % 2 else -0x2800); sideT = time.time() + 0.4
                        self.say('goto %d: a player in the way at (%.0f %.0f), dodge' % (i, P.x, P.z)); hist.clear()
                    elif mv < 16:
                        fails += 1
                        near = [r for r in self._step_ahead(K, P, want, (60, 90, 120, 160)) if r is not None] if K is not None else []
                        hi = max(near) if near else None
                        if hi is not None and 140 < hi < 320 and runups < 2:
                            # a step too high for a standing jump: back off for a run-up (no jump on the spot)
                            runups += 1; fails = 0; runup = start_runup(P, 'step %.0f up, too high from a stop' % hi)
                        elif fails <= 2 and unblock != 'soft' and not talks:
                            # (not after a box: the jump against a sign reads it again; side steps instead)
                            keys = J; self.say('goto %d: blocked at (%.0f %.0f %.0f) %s, jump' % (i, P.x, P.y, P.z, P.st))
                        elif sides >= 3 or unblock == 'soft':
                            self._send(i, '', 2, 0); self.release(i, 1)
                            self.say('goto %d: gave up at (%.0f %.0f), %.0f from the target' % (i, P.x, P.z, d)); return False
                        else:
                            sides += 1
                            side = (0x3000 if sides % 2 else -0x3000); sideT = time.time() + 0.6; fails = 0
                            self.say('goto %d: still blocked, side step %s' % (i, 'left' if side > 0 else 'right'))
                        hist.clear(); cool = 12
            # (a jump is as high as B is held: 16 frames = the full height)
            self._send(i, keys, 2 if not keys else 16, (pa, mag))
            if keys: hist.clear(); cool = 14
            self.drain(i, 2)     # (the queue short: latency; never empty: the finger would lift)
        self._send(i, '', 2, 0); self.release(i, 1)
        P = self.player(i)
        if not P.ok:
            self.say('goto %d: timeout, no player' % i); return False
        if target: x, z = target()
        self.say('goto %d: timeout at (%.0f %.0f), %.0f from the target' % (i, P.x, P.z, math.hypot(x - P.x, z - P.z)))
        return False

    def at_rest(self, i, timeout=1.5):
        """waits till console i's player stands still on the ground; returns it"""
        t0 = time.time()
        while time.time() - t0 < timeout:
            Q = self.player(i)
            if Q.ok and Q.hs < 0.05 and not Q.air: return Q
            time.sleep(0.02)
        return self.player(i)

    def path(self, i, pts, tol=80, **k):
        for j, p in enumerate(pts):
            if not self.goto(i, p[0], p[1], tol=tol if j < len(pts) - 1 else k.pop('last_tol', 60), stop=j == len(pts) - 1, **k):
                return False
        return True

    def face(self, i, ang, tol=0x600, timeout=4):
        t0 = time.time(); pa = 0
        while time.time() - t0 < timeout:
            P = self.player(i)
            if abs(s16(P.ry - ang)) < tol:
                self._send(i, '', 1, 0); self.release(i, 1); return True
            pa = self.stick_for(i, ang, P)
            self._send(i, '', 2, (pa, 0.25)); self.drain(i, 2)
        self.release(i, 1); return False

    def act(self, i, name, hold=None):
        """one move from where the player is; a stick still held (after goto(stop=False)) is kept forward.
        jump: B 16 frames (the full height; Yoshi flutters if held longer); punch / grab: A; crouch: R 30 frames;
        longjump: (a run-up if standing) R then R+B; groundpound: B, then R at the jump's top"""
        P = self.player(i); keep = (self.stick_for(i, P.ry), 1.0) if self.touch.get(i) else None
        if name == 'jump':
            self._send(i, J, hold or 16, keep)
        elif name in ('punch', 'grab'):
            self._send(i, PU, hold or 4, keep)
        elif name == 'crouch':
            self._send(i, CR, hold or 30, 0 if keep else None)
        elif name == 'longjump':
            if keep is None:
                keep = (self.stick_for(i, P.ry), 1.0)
                self._send(i, '', 30, keep)
            self._send(i, CR, 2, keep); self._send(i, CR + ',' + J, 6, keep); self._send(i, '', 40, keep)
        elif name == 'groundpound':
            self._send(i, J, 6, keep); self._send(i, '', 14, keep); self._send(i, CR, 6, 0 if keep else None)
        else:
            raise ValueError(name)
        self.release(i, 1)
        self.drain(i, 0, timeout=3)
        return True

    def follow(self, i, j, tol=150, timeout=20, until=None, **k):
        """console i's player to console j's player (Mario, Luigi, Wario or Yoshi), the target read each frame.
        It aims at the point `tol` short of j on the line from j to i (not at j itself), so it ends about
        `tol` away instead of running into j; True when within 1.25 tol of j, at rest.
        until=cond: j is followed on (each time it gets > 1.1 tol away) till cond() is true"""
        def where():
            Q = self.player(j); P = self.player(i)
            dx, dz = P.x - Q.x, P.z - Q.z; dd = math.hypot(dx, dz) or 1
            r = min(tol * 0.85, dd)
            return Q.x + dx / dd * r, Q.z + dz / dd * r
        t0 = time.time()
        if until is None:
            self.goto(i, where, None, tol=max(30, tol * 0.25), timeout=timeout, **k)
        else:
            # keep following (j moving on) till until() is true, then the last stretch
            while time.time() - t0 < timeout and not until():
                P, Q = self.player(i), self.player(j)
                if math.hypot(P.x - Q.x, P.z - Q.z) > tol * 1.1:
                    self.goto(i, where, None, tol=max(30, tol * 0.25), timeout=min(3, timeout - (time.time() - t0)), settle=False, **k)
                else:
                    time.sleep(0.05)
            self.goto(i, where, None, tol=max(30, tol * 0.25), timeout=max(1, timeout - (time.time() - t0)), **k)
        P, Q = self.at_rest(i), self.player(j)
        d = math.hypot(P.x - Q.x, P.z - Q.z); ok = d <= tol * 1.25
        self.say('follow %d->%d: %s, %.0f apart' % (i, j, 'together' if ok else 'not there', d))
        return ok

    # ---------- tasks
    def actors(self, i, ids=None):
        """the live actors of console i: [(addr, actor id, x, y, z)], ids: only those actor ids"""
        node = struct.unpack('<I', self.lab.mem(i, self.sym['s_actor_list'], 4))[0]; out = []
        for g in range(1500):
            if not 0x02000000 <= node < 0x02400000: break
            b = self.lab.mem(i, node, 12); a = struct.unpack_from('<I', b, 8)[0]; node = struct.unpack_from('<I', b, 4)[0]
            if not 0x02000000 <= a < 0x02400000: continue
            h = self.lab.mem(i, a, 0x68)
            aid = struct.unpack_from('<H', h, 0x0c)[0]
            if h[0x0f] or (ids is not None and aid not in ids): continue
            x, y, z = (v / 4096 for v in struct.unpack_from('<3i', h, 0x5c))
            out.append((a, aid, x, y, z))
        return out

    def take(self, i, what, timeout=20, near=None):
        """console i's player takes an object: an actor id (int) or a name in ACTOR_IDS ('coin', 'star', ...),
        the nearest one (or the nearest to `near`=(x, z)). It runs there (jumping up to it if it floats above
        reach), and is done when that actor is gone from the list. True if taken"""
        ids = set(ACTOR_IDS.get(what, [what]) if isinstance(what, str) else [what])
        P = self.player(i)
        ref = near or (P.x, P.z)
        cand = sorted(self.actors(i, ids), key=lambda a: math.hypot(a[2] - ref[0], a[4] - ref[1]))
        if not cand:
            self.say('take %d: no %s here' % (i, what)); return False
        addr, aid, x, y, z = cand[0]
        self.say('take %d: %s (actor 0x%x at %08x) at (%.0f %.0f %.0f)' % (i, what, aid, addr, x, y, z))
        def alive():
            return any(a[0] == addr and a[1] == aid for a in self.actors(i, {aid}))
        t0 = time.time()
        while time.time() - t0 < timeout:
            self.goto(i, x, z, tol=40, timeout=max(1, timeout - (time.time() - t0)), settle=False)
            if not alive(): self.say('take %d: taken' % i); return True
            P = self.player(i)
            if y > P.y + 60 and not P.air:          # above the head: a jump under it
                self.act(i, 'jump')
                if not alive(): self.say('take %d: taken (jump)' % i); return True
            time.sleep(0.1)
            if not alive(): self.say('take %d: taken' % i); return True
        self.say('take %d: not taken' % i); return False

    def climb(self, i, x, z, y=None, timeout=20, approach=450):
        """console i's player onto the platform at (x, z) (its top: y, or the highest KCL floor there).
        A step <= 320 is taken by goto's own running jump; for a higher one it backs off `approach` and
        takes a run-up straight at it. True when standing on it (|y - top| < 40)"""
        K = self.stage(i)
        top = y if y is not None else (K.floor(x, z, 1e6) if K else None)
        if top is None:
            self.say('climb %d: no floor at (%.0f %.0f)' % (i, x, z)); return False
        t0 = time.time(); tries = 0
        while time.time() - t0 < timeout and tries < 3:
            tries += 1
            self.goto(i, x, z, tol=60, timeout=max(1, timeout - (time.time() - t0)))
            P = self.at_rest(i)
            if abs(P.y - top) < 40:
                self.say('climb %d: on top (y %.0f) at (%.0f %.0f)' % (i, P.y, P.x, P.z)); return True
            # a run-up: back off along the line, then straight at it
            dx, dz = P.x - x, P.z - z; dd = math.hypot(dx, dz) or 1
            self.say('climb %d: at y %.0f, the top is %.0f: run-up %d' % (i, P.y, top, tries))
            self.goto(i, x + dx / dd * (dd + approach), z + dz / dd * (dd + approach), tol=80, timeout=4, jumps=False, settle=False)
        P = self.player(i)
        self.say('climb %d: not up (y %.0f, top %.0f)' % (i, P.y, top)); return False

    def wait_until(self, cond, timeout=20, poll=0.03, what='condition'):
        """polls cond(bot) (or cond()) till it is true; True, or False on timeout"""
        t0 = time.time()
        while time.time() - t0 < timeout:
            try:
                ok = cond(self)
            except TypeError:
                ok = cond()
            if ok: return True
            time.sleep(poll)
        self.say('wait_until: %s not met in %.0f s' % (what, timeout)); return False

    # ready-made conditions for wait_until
    def near(self, i, j, d):
        return lambda b: (lambda P, Q: math.hypot(P.x - Q.x, P.z - Q.z) < d)(b.player(i), b.player(j))

    def in_state(self, i, *names):
        return lambda b: b.player(i).st in names

    def resting(self, i):
        return lambda b: (lambda P: P.ok and not P.air and P.hs < 0.05)(b.player(i))

    def par(self, fns):
        ts = [threading.Thread(target=f) for f in fns]
        for t in ts: t.start()
        for t in ts: t.join()

    # ---------- recording / replay
    # The trajectory, every emulated frame: the lab's /api/watch act=0xbf writes each live player object
    # (every console, its own player and the copies of the others) to RUN/watch_<i>.bin, 'WTCA' records
    # (F, vbl, len, then len bytes). The game's vbl counter is in the saved state: a replay from it
    # has the same vbl at the same frame, the key the two runs are compared by.
    def _watch(self, on):
        L = self.lab
        L.post('/api/watch?f1=-5')                      # (no record now: act=-1 closes the files, a write would reopen them empty)
        if on:
            L.post('/api/watch?act=-1')
            L.post('/api/watch?f0=0&f1=2000000000&len=256&act=%d' % PLAYER_ACTOR)
        else:
            L.post('/api/watch?flush=1')

    def _traj(self, n):
        """the watch files read: {console: {vbl: [(x, y, z, ry, hs) raw, per player object in list order]}}"""
        out = {}
        for i in range(n):
            fn = os.path.join(self.run, 'watch_%d.bin' % i)
            d = open(fn, 'rb').read() if os.path.exists(fn) else b''
            o = 0; t = {}
            while o + 16 <= len(d):
                mg, F, vbl, ln = struct.unpack_from('<4I', d, o); o += 16
                if mg != 0x41435457 or o + ln > len(d): break
                x, y, z = struct.unpack_from('<3i', d, o + OFF['pos'])
                ry = struct.unpack_from('<h', d, o + OFF['ang'] + 2)[0]
                hs = struct.unpack_from('<i', d, o + OFF['horz_speed'])[0]
                t.setdefault(vbl, []).append([x, y, z, ry, hs]); o += ln
            out[i] = t
        self.lab.post('/api/watch?act=-1')
        return out

    def record(self, path, slot=7):
        """pause, save the state (slot), load it (the replay starts from a load too), note every console's frame"""
        L = self.lab
        L.slot(slot, save=True, run=False); L.slot(slot, run=False)
        self.rec = dict(path=path, slot=slot, f0=L.frames(), t0=time.time(), n=len(L.state()))
        self.touch = {}; self.qend = {}
        if self.run: self._watch(True)
        else: self.say('record: no LABRUN (the lab run dir): the take keeps end positions only, no trajectory')
        L.pause(False)

    def stop(self, settle=4.0):
        """the end of a take: fingers up, every player at rest (on the ground, no speed: the replay's
        check compares end positions, a replay pauses a few frames later or earlier than the take did),
        the inputs since record() out of /api/rec into the take file"""
        L = self.lab
        for i in range(self.rec['n']): self.release(i, 1)
        t0 = time.time(); calm = 0
        while time.time() - t0 < settle and calm < 8:
            Ps = [self.player(i) for i in range(self.rec['n'])]
            calm = calm + 1 if all(P.ok and not P.air and P.hs < 0.05 and abs(P.vy) < 9 for P in Ps) else 0
            time.sleep(0.03)
        L.post('/api/pause?on=1'); time.sleep(0.2)
        f1 = L.frames()
        traj = None
        if self.run:
            self._watch(False); traj = self._traj(self.rec['n'])
            json.dump({str(i): {str(k): v for k, v in t.items()} for i, t in traj.items()}, open(self.rec['path'][:-5] + '.traj.json' if self.rec['path'].endswith('.json') else self.rec['path'] + '.traj.json', 'w'))
        ev = []
        for line in L.get('/api/rec', raw=True).decode().splitlines():
            p = line.split()
            if len(p) < 8 or p[1] != 'P': continue
            i, at = int(p[0]), int(p[2])
            if at >= self.rec['f0'][i]:
                ev.append([i, at - self.rec['f0'][i], int(p[3]), int(p[4]), int(p[5]), int(p[6])])
        end = {}
        for i in range(self.rec['n']):
            P = self.player(i); end[i] = [round(P.x, 3), round(P.y, 3), round(P.z, 3), P.ry]
        doc = dict(slot=self.rec['slot'], state='the lab run dir: states/s%d_p*.mst (keep them with the take)' % self.rec['slot'], frames=[f1[i] - self.rec['f0'][i] for i in range(self.rec['n'])],
                   events=ev, end=end, note='i frame-from-start keys frames tx ty (bot.py)')
        json.dump(doc, open(self.rec['path'], 'w'))
        L.post('/api/pause?on=0')
        self.say('recorded %s: %d inputs, %s frames%s' % (self.rec['path'], len(ev), doc['frames'],
                 ', trajectory %s player-frames' % [sum(len(v) for v in t.values()) for t in traj.values()] if traj else ''))
        return doc

    def queue_take(self, doc, lab=None):
        """a take's inputs queued on every console (paused, right after its state is loaded), frame for frame:
        the gaps between entries as empty entries (no key, finger up, as when the take's queue ran dry)"""
        L = lab or self.lab
        for i in range(len(doc['frames'])):
            cur = 0
            for e in sorted([e for e in doc['events'] if e[0] == i], key=lambda e: e[1]):
                if e[1] > cur: L.press(i, '', e[1] - cur); cur = e[1]
                L.post('/api/press?i=%d&frames=%d%s%s' % (i, e[3], '&keys=' + keyname(e[2]) if e[2] else '',
                       '&tx=%d&ty=%d' % (e[4], e[5]) if e[4] >= 0 else ''))
                cur += e[3]

    def replay(self, path, check=True, video=None, speed=0.5, scale=2):
        """the same state, the same inputs, frame for frame. Checked: every player object's position, angle
        and speed at every emulated frame of the take (its .traj.json, when the take has one and LABRUN is
        set), else the end positions. video=out.mp4: both screens of every console side by side, 30 fps of
        emulated time (the lab slowed to `speed` meanwhile; a picture missed repeats the one before)"""
        doc = json.load(open(path)); L = self.lab
        tp = path[:-5] + '.traj.json' if path.endswith('.json') else path + '.traj.json'
        ref = json.load(open(tp)) if os.path.exists(tp) else None
        L.slot(doc['slot'], run=False); self.touch = {}; self.qend = {}
        n = len(doc['frames'])
        self.queue_take(doc)
        watch = bool(self.run and ref)
        if watch: self._watch(True)
        f0 = L.frames()
        goal = max(doc['frames'])
        cap = None
        if video:
            L.post('/api/speed?x=%g' % speed)
            cap = Capture(L, n, video, scale); cap.start()
        L.post('/api/pause?on=0')
        t0 = time.time()
        while min(L.frames()[i] - f0[i] for i in range(n)) < goal + 2 and time.time() - t0 < goal / 20 / speed + 30: time.sleep(0.01)
        L.post('/api/pause?on=1'); time.sleep(0.2)
        if cap:
            cap.stop(); L.post('/api/speed?x=1')
            self.say('video %s: %d frames (%d repeated)' % (video, cap.n, cap.rep))
        f1 = L.frames()
        ok = True
        if watch:
            self._watch(False); got = self._traj(n)
            ok, rep = compare_traj(ref, got)
            for line in rep: self.say('replay ' + line)
        else:
            for i in range(n):
                P = self.player(i); e = doc['end'][str(i)]
                same = [round(P.x, 3), round(P.y, 3), round(P.z, 3), P.ry] == e
                ok &= same
                self.say('replay %d: end (%.1f %.1f %.1f) %s recorded, +%d frames (end only: no trajectory)' % (i, P.x, P.y, P.z, '=' if same else '!= %s' % e, f1[i] - f0[i]))
        L.post('/api/pause?on=0')
        return ok


def compare_traj(ref, got):
    """ref: a take's .traj.json ({console: {vbl: [[x, y, z, ry, hs], ...]}}), got: a replay's. Every frame of the
    take must be in the replay, the same. (ok, report lines)"""
    ok = True; rep = []
    for i, t in ref.items():
        g = got.get(int(i), {}); keys = sorted(int(k) for k in t)
        miss = [k for k in keys if k not in g]
        # (the take's last frame may be cut between its two writes by the pause: a prefix there)
        bad = [k for k in keys if k in g and ([list(v) for v in g[k]] if k != keys[-1] else [list(v) for v in g[k]][:len(t[str(k)])]) != t[str(k)]]
        okc = not miss and not bad; ok &= okc
        line = 'console %s: %d frames, %d player records: %s' % (i, len(keys), sum(len(v) for v in t.values()),
               'identical' if okc else '%d missing, %d different' % (len(miss), len(bad)))
        if bad:
            k = bad[0]; line += '; first at vbl %d (frame %d of the take): %s vs %s' % (k, k - keys[0], t[str(k)], g[k])
        rep.append(line)
    return ok, rep


class Capture(threading.Thread):
    """/api/frames (RGB565, 256x384 per console) -> ffmpeg, one picture per 2 emulated frames of console 0"""
    def __init__(self, lab, n, out, scale=2):
        super().__init__(daemon=True)
        import subprocess
        self.lab, self.nc, self.halt = lab, n, False
        self.n = self.rep = 0
        w, h = 256 * n, 384
        self.ff = subprocess.Popen(['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb565le', '-s', '%dx%d' % (w, h),
                                    '-r', '30', '-i', '-', '-vf', 'scale=%d:%d:flags=neighbor' % (w * scale, h * scale),
                                    '-c:v', 'libx264', '-crf', '16', '-preset', 'medium', '-pix_fmt', 'yuv420p', out], stdin=subprocess.PIPE)

    def run(self):
        import numpy as np
        since = [0] * 4; last = [None] * self.nc
        f0 = self.lab.frames()[0]
        url = '/api/frames?want=%d&since=' % ((1 << self.nc) - 1)
        while not self.halt:
            b = self.lab.get(url + ','.join(map(str, since)), raw=True)
            f = self.lab.frames()[0] - f0
            if len(b) >= 20:
                hdr = struct.unpack_from('<5I', b, 0); o = 20
                for i in range(self.nc):
                    if hdr[4] >> i & 1:
                        last[i] = b[o:o + 256 * 384 * 2]; o += 256 * 384 * 2; since[i] = hdr[i]
            if any(x is None for x in last): continue
            # (a picture is sent only when it changed: the console's frame counter is the clock,
            # one picture per game frame = 2 emulated frames, the last one repeated meanwhile)
            pic = np.hstack([np.frombuffer(x, dtype='<u2').reshape(384, 256) for x in last]).tobytes()
            k = 0
            while self.n < f // 2:
                self.ff.stdin.write(pic); self.n += 1; k += 1
            self.rep += max(0, k - 1)

    def stop(self):
        self.halt = True; self.join(5)
        self.ff.stdin.close(); self.ff.wait()


def _actor_ids():
    """actor ids by name (take(i, 'coin')), from the lab's own table (lab/web/models.js: id: ["NAME", class, ...])"""
    import re
    out = {}
    try:
        for m in re.finditer(r'^\s+(\d+): \["([A-Z0-9_]+)"', open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'web', 'models.js')).read(), re.M):
            out.setdefault(m.group(2).lower(), []).append(int(m.group(1)))
    except OSError:
        pass
    out.setdefault('coin', [288]); out.setdefault('star', [178])
    return out


ACTOR_IDS = _actor_ids()

KEYBITS = ['A', 'B', 'SELECT', 'START', 'RIGHT', 'LEFT', 'UP', 'DOWN', 'R', 'L', 'X', 'Y']


def keyname(mask):
    return ','.join(KEYBITS[b] for b in range(12) if mask >> b & 1)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--port', type=int, default=int(os.environ.get('XP', '8450')))
    ap.add_argument('--xmap', default=os.environ.get('XMAP'))
    ap.add_argument('--rom', default=os.environ.get('ROM'))
    ap.add_argument('--run', default=os.environ.get('LABRUN'), help="the lab's --run dir (per-frame trajectories)")
    ap.add_argument('cmd'); ap.add_argument('args', nargs='*')
    A = ap.parse_args()
    B = Bot(A.port, A.xmap, A.rom, run=A.run)
    a = A.args
    if A.cmd == 'state':
        for i in range(len(B.lab.state())): print(i, B.player(i), B.pad(i))
    elif A.cmd == 'goto': B.goto(int(a[0]), float(a[1]), float(a[2]), tol=float(a[3]) if len(a) > 3 else 60)
    elif A.cmd == 'follow': B.follow(int(a[0]), int(a[1]))
    elif A.cmd == 'act': B.act(int(a[0]), a[1])
    elif A.cmd == 'face': B.face(int(a[0]), int(a[1], 0))
    elif A.cmd == 'replay': sys.exit(0 if B.replay(a[0], video=a[1] if len(a) > 1 else None) else 1)
    elif A.cmd == 'kclcheck':
        i = int(a[0]) if a else 0; K = B.stage(i); P = B.player(i)
        print(K and K.name, 'player y %.1f ground %.1f kcl floor %s' % (P.y, P.gy, K and K.floor(P.x, P.z, P.y + 50)))
    else:
        ap.error('unknown command ' + A.cmd)


if __name__ == '__main__':
    main()
