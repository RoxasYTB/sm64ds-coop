#!/usr/bin/env python3
"""Diff the two consoles' object dumps of a desync (native sync, log 140-144).

  python3 tools/coopdump.py [log ...]

At a session's first fingerprint mismatch (log 20 `frame parts n`, parts:
1 random state, 2 level objects, 4 spawned ones) both consoles dump every
object at the same frame (mods/extra/coop_spawn.cpp):
  140 F mismatch-frame parts   141 rng-hi rng-lo player-rng-lo
  142 id*1000+actorID pos16 state16   (a level object, by death id)
  143 actorID x z                     (a spawned one, units)
  144 level-lines spawned-lines cut
The logs may be one file with both consoles interleaved (test/user/log) or
one per console. Prints, per dump frame, what only one console has and what
differs (position, or state only), with the actor names. Also lists the
join's lines: 20, 145 (spawned section applied), 146/147 (transfer leftovers).
"""
import collections, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WHO = {1: "host", 0: "guest"}
LINE = re.compile(r"COOP (\d) (-?\d+) (\d+) (-?\d+) (-?\d+) (-?\d+)")

names = {}
try:
    for l in open(os.path.join(ROOT, "symbols", "actor_debug_names.tsv")):
        f = l.split("\t")
        if len(f) > 1 and f[0].isdigit():
            names[int(f[0])] = f[1]
except OSError:
    pass

def nm(aid):
    return f"0x{aid:x} {names.get(aid, '?')}"

paths = sys.argv[1:] or [os.path.join(ROOT, "test", "user", "log")]
rows = []
for p in paths:
    for line in open(p, errors="replace"):
        m = LINE.search(line)
        if m:
            rows.append(tuple(int(x) for x in m.groups()))

for r in rows:  # the join's context
    h, _, code, a, b, c = r
    if code == 20:
        print(f"{WHO[h]:5} 20 mismatch at {a}: parts {b} ({'rng ' if b & 1 else ''}{'level ' if b & 2 else ''}{'spawned' if b & 4 else ''}) #{c}")
    elif code == 145:
        print(f"{WHO[h]:5} 145 section: coins purged {a}, balls {b // 100} bombs {b % 100}, coins spawned {c // 1000} (left out {c % 1000})")
    elif code == 146:
        print(f"{WHO[h]:5} 146 transfer: newcomer-only {a}, first-only {b}, blocks lost {c // 10}, tables full {c % 10}")
    elif code == 147:
        print(f"{WHO[h]:5} 147 {'newcomer' if a == 1 else 'first one'} only: id {b} {nm(c)}")

dumps = {0: {}, 1: {}}  # host -> F -> dump
cur = {}
for h, _, code, a, b, c in rows:
    if code == 140:
        if a < 0:
            print(f"{WHO[h]:5} 140 mismatch at {b} seen at frame {c}: too late, no dump")
            continue
        cur[h] = {"F": a, "hf": b, "parts": c, "rng": None, "lv": {}, "sp": collections.Counter()}
        dumps[h][a] = cur[h]
    elif h in cur:
        d = cur[h]
        if code == 141:
            d["rng"] = (a, b, c)
        elif code == 142:
            d["lv"][(a // 1000, a % 1000)] = (b, c)
        elif code == 143:
            d["sp"][(a, b, c)] += 1
        elif code == 144:
            d["end"] = (a, b, c)
            del cur[h]

for F in sorted(set(dumps[0]) | set(dumps[1])):
    g, t = dumps[0].get(F), dumps[1].get(F)
    if g is None or t is None:
        print(f"\ndump at {F}: only the {'host' if g is None else 'guest'} has it")
        continue
    print(f"\ndump at {F} (mismatch at {t['hf']}, parts {t['parts']})")
    for d, w in ((t, "host"), (g, "guest")):
        if "end" not in d:
            print(f"  {w}: dump cut short")
        elif d["end"][2]:
            print(f"  {w}: lists cut ({d['end'][2]})")
    if t["rng"] and g["rng"]:
        if t["rng"][:2] != g["rng"][:2]:
            print(f"  actors' random state differs: host {t['rng'][0]:04x}{t['rng'][1]:04x} guest {g['rng'][0]:04x}{g['rng'][1]:04x}")
        if t["rng"][2] != g["rng"][2]:
            print("  (players' random state differs: not in the fingerprint)")
    lv = 0
    for k in sorted(set(t["lv"]) | set(g["lv"])):
        a, b = t["lv"].get(k), g["lv"].get(k)
        what = None
        if a is None or b is None:
            what = f"only on the {'guest' if a is None else 'host'}"
        elif a[0] != b[0]:
            what = "position" + (" and state" if a[1] != b[1] else "")
        elif a[1] != b[1]:
            what = "state only"
        if what:
            lv += 1
            print(f"  level id {k[0]:3} {nm(k[1]):28} {what}")
    print(f"  level objects: {lv} differ of {len(set(t['lv']) | set(g['lv']))}")
    for d, o, w in ((t, g, "host"), (g, t, "guest")):
        only = d["sp"] - o["sp"]
        for (aid, x, z), n in sorted(only.items()):
            print(f"  spawned only on the {w}: {nm(aid):28} at {x} {z}" + (f" x{n}" if n > 1 else ""))
    print(f"  spawned: host {sum(t['sp'].values())}, guest {sum(g['sp'].values())}")
