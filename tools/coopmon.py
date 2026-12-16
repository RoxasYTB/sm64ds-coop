#!/usr/bin/env python3
"""Live co-op world-sync journal of both consoles (CoopSync.log, via the melonDS
gdb stubs: host ARM9 3333, guest ARM9 3343). Each poll halts the emulator for
one short read, then continues it.  Usage: coopmon.py [period_s]"""
import sys, struct, time, socket
sys.path.insert(0, __file__.rsplit("/", 1)[0])
from gdbmem import G

RT_PTR = 0x020A0F60
OFS_DC = 0x2916     # CoopRuntime.sync.dc (u16[8]) then dlast (s16[4])
OFS_LOG = 0x292E    # sync.logN, logFrame, log[16] {u16 f; u8 t, a; s16 b, c}
N = 16
NAMES = {1: "COUP envoye", 2: "COUP recu", 3: "DISPARU ici", 4: "DISPARU applique",
         5: "CREE ici (envoye)", 6: "CREE recu", 7: "SUPPR (absent hote)",
         8: "DOUBLON suppr", 9: "BLOC force suppr", 10: "REJEU: copie locale ignoree", 11: "ETOILE creee ici", 12: "ENTREE joueur", 13: "TAS (Ko): niveau, max allouable, libre", 14: "PROFIL image (17476=30fps): lentes, moyenne, pire", 15: "PROFIL ticks/image: Coop_Tick, SkipActor", 16: "PROFIL CcSkip appels/image"}
KINDS = ["pound", "atk1", "atk2", "kick", "push", "cannon", "mega", "dessous"]

def fmt(t, a, b, c):
    n = NAMES.get(t, "?%d" % t)
    if t == 1:
        return f"{n}: {KINDS[a & 7]} sur id {b} (actor {c})"
    if t == 2:
        if a == 0xff:
            return f"{n}: id {b} INTROUVABLE"
        return f"{n}: {KINDS[a & 7]} sur id {b}, etat bloc {(c >> 8) & 0xff} -> {c & 0xff}"
    if t == 3:
        return f"{n}: id {b} (actor {c}) {'cree' if a else 'niveau'}"
    if t == 4:
        return f"{n}: id {b} (actor {c}) {'bloc: coup rejoue' if a else 'detruit'}"
    if t == 5:
        return f"{n}: id {b} actor {c} (enfant n{a})"
    if t == 12:
        return f"{n}: entree {a}, ecart x {b} z {c}"
    if t == 11:
        return f"{n}: id {b}, spawner actor {c}, {'copie distante supprimee' if a else 'premiere'}"
    if t == 10:
        return f"{n}: parent id {b}, actor {c} (vient de l'autre)"
    if t == 6:
        return f"{n}: id {b} actor {c} {'(liste hote)' if a else '(creation)'}"
    return f"{n}: id {b} actor {c}"

class Con:
    def __init__(self, name, port):
        self.name, self.port, self.g, self.seen, self.rt = name, port, None, None, None
        self.paused = False

    def poll(self):
        if self.g is None:
            self.g = G(self.port)
        g = self.g
        if self.rt is None:  # one short pause, once: where the runtime is
            g.halt()
            try:
                self.rt = struct.unpack("<I", g.read(RT_PTR, 4))[0]
            finally:
                g.cont()
        if not self.rt:
            self.rt = None
            return
        # then only memory reads, without pausing the game (melonDS serves
        # them while it runs); nothing more is read while the journal is quiet
        if self.paused:
            g.halt()
        try:
            n = struct.unpack("<H", g.read(self.rt + OFS_LOG, 2))[0]
            d = g.read(self.rt + OFS_LOG, 4 + 8 * N) if n != self.seen else b""
        except (socket.timeout, ValueError):
            if self.paused:
                raise
            print(f"[{self.name}] lecture sans pause refusee: mode pause", flush=True)
            self.paused = True
            raise
        finally:
            if self.paused:
                g.cont()
        if not d:
            return
        if len(d) < 4 + 8 * N:
            return
        logN, _ = struct.unpack_from("<HH", d, 0)
        if self.seen is None:
            self.seen = (logN - 4) & 0xffff  # show the last few at start
        new = (logN - self.seen) & 0xffff
        if new > N:
            print(f"[{self.name}] ... {new - N} entrees perdues", flush=True)
            new = N
        for k in range(new, 0, -1):
            i = (logN - k) & (N - 1)
            f, t, a, b, c = struct.unpack_from("<HBBhh", d, 4 + 8 * i)
            print(f"[{self.name} f{f:5d}] {fmt(t, a, b, c)}", flush=True)
        self.seen = logN

LOG = "/home/yohan/Projets/sm64ds-coop/test/dbg/log"

def follow(path):
    """Lines the DSes push (debug-print port -> melonDS's log): no pause, no gdb."""
    import os
    f = None
    while True:
        if f is None:
            try:
                f = open(path, "r", errors="replace")
                f.seek(0, os.SEEK_END)
                print(f"coopmon: lit {path} (lignes poussees par les DS)", flush=True)
            except OSError:
                time.sleep(1)
                continue
        line = f.readline()
        if not line:
            try:
                if os.stat(path).st_size < f.tell():  # melonDS restarted: file truncated
                    f.close(); f = None
                    continue
            except OSError:
                pass
            time.sleep(0.1)
            continue
        p = line.split()
        if len(p) == 7 and p[0].endswith("COOP"):
            try:
                h, fr, t, a, b, c = map(int, p[1:])
            except ValueError:
                continue
            who = "HOTE  " if h else "INVITE"
            print(f"[{who} f{fr:5d}] {fmt(t, a, b, c)}", flush=True)

def main():
    if "--ram" not in sys.argv:
        follow(sys.argv[1] if len(sys.argv) > 1 else LOG)
        return
    sys.argv.remove("--ram")
    period = float(sys.argv[1]) if len(sys.argv) > 1 else 1.0
    cons = [Con("HOTE  ", 3333), Con("INVITE", 3343)]
    print("coopmon: en ecoute", flush=True)
    while True:
        for c in cons:
            try:
                c.poll()
            except (OSError, socket.timeout, ValueError) as e:
                print(f"[{c.name}] gdb: {type(e).__name__} {e} (reconnexion)", flush=True)
                time.sleep(1)
                if c.g is not None:
                    try:
                        c.g.cont()
                    except Exception:
                        pass
                c.g = None
                c.rt = None
        time.sleep(period)

if __name__ == "__main__":
    main()
