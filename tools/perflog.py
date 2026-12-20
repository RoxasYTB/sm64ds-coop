#!/usr/bin/env python3
"""Summarise a co-op perf log (test/user/log), host vs guest.

  python3 tools/perflog.py [log] [--before N]

Reads the COOP lines (COOP isHost logFrame code a b c) of a perf build:
17/18/11 windows, 83/88/98 pacing, 27 radio, spike records 100-103 (matched
by session frame across the two consoles) with what that console logged
just before (--before N lines, default 8) and the blocking waits after them
(110-113), the 105/106 profiler buckets (named by every function they
overlap, from build/final_link.o.xMAP), 67 slow file loads (by name),
110-113 blocking waits with their caller chains, 115/116 anim cache misses.
Melon's own lines (SaveManager: a backup write) are kept in the timeline.
"""
import collections, os, re, struct, sys

ROOT = "/home/yohan/Projets/sm64ds-coop"
args = [a for a in sys.argv[1:]]
nbefore = 8
if "--before" in args:
    i = args.index("--before")
    nbefore = int(args[i + 1])
    del args[i:i + 2]
path = args[0] if args else f"{ROOT}/test/user/log"

rows = []  # (host, logFrame, code, a, b, c, line index)
emu = []   # (line index, text): the emulator's own lines worth seeing
for n, line in enumerate(open(path, errors="replace")):
    p = line.split()
    if len(p) >= 7 and p[0] == "COOP":
        try:
            rows.append((int(p[1]), int(p[2]), int(p[3]), int(p[4]), int(p[5]), int(p[6]), n))
        except ValueError:
            pass
    elif line.startswith("SaveManager:"):
        emu.append((n, line.strip()))
WHO = {1: "host", 0: "guest"}

def by(code):
    return [r for r in rows if r[2] == code]

def mean(v):
    return sum(v) / len(v) if v else 0

# ---- symbols (the relocated build's own map; config symbols are retail)
syms = []
try:
    sect = -1
    for l in open(f"{ROOT}/build/final_link.o.xMAP", errors="replace"):
        if l.startswith("# ."):
            m = re.match(r"# \.ov(\d+)", l)
            sect = int(m.group(1)) if m else -1
            continue
        m = re.match(r"  ([0-9A-F]{8}) ([0-9A-F]{8}) \.(text|itcm)\S*\s+(.+?)\t", l)
        if m and not m.group(4).startswith("$") and int(m.group(2), 16) > 0:
            syms.append((int(m.group(1), 16), int(m.group(2), 16), m.group(4).strip(), sect))
except OSError:
    pass
syms.sort()

def short(n):
    n = re.sub(r"\(.*\)$", "", n)
    return n

def names(addr, size, ov):
    """every function overlapping [addr, addr + size)"""
    out = []
    for a, sz, n, o in syms:
        if a >= addr + size:
            break
        if a + sz > addr and (o == -1 or ov is None or o == ov):
            out.append(short(n) + (f"@ov{o}" if o != -1 and ov is None else ""))
    return out

def name1(addr, ov):
    best = None
    for a, sz, n, o in syms:
        if a > addr:
            break
        if (o == -1 or ov is None or o == ov) and addr < a + sz:
            best = f"{short(n)}+0x{addr - a:x}" + (f"@ov{o}" if o != -1 and ov is None else "")
    return best or f"0x{addr:08x}"

# ---- loaded overlays per console, from 109 (A start, size), as of a line index
ovsets = {0: [], 1: []}  # (line index, {id: (start, size)})
for h in (0, 1):
    cur, last = {}, -10
    for r in rows:
        if r[0] != h:
            continue
        if r[2] == 109:
            if r[6] - last > 40:
                cur = {}
                ovsets[h].append((r[6], cur))
            cur[r[3]] = (0x01ff8000 + 16 * r[4], r[5])
            last = r[6]

def ov_at(h, addr, at):
    s = None
    for n, d in ovsets[h]:
        if n > at:
            break
        s = d
    for i, (st, sz) in (s or {}).items():
        if st <= addr < st + sz:
            return i
    return -1 if addr < 0x020c0000 or not s else None

# ---- file names: FAT ids (ROM FNT), >= 0x8000 in the NARCs (g_archive_table)
ARCS = ["arc0", "en1", "vs1", "vs2", "vs3", "vs4", "c2d", "ar1", "cee", "cef", "ceg", "cei", "ces"]
fnames = {}

def fnt_walk(d, fnto, did, prefix, out):
    sub, first, _ = struct.unpack_from("<IHH", d, fnto + (did & 0xfff) * 8)
    p, fid = fnto + sub, first
    while True:
        l = d[p]; p += 1
        if l == 0:
            break
        nm = d[p:p + (l & 0x7f)].decode("latin1"); p += l & 0x7f
        if l & 0x80:
            c = struct.unpack_from("<H", d, p)[0]; p += 2
            fnt_walk(d, fnto, c, prefix + nm + "/", out)
        else:
            out[fid] = prefix + nm; fid += 1

def load_fnames():
    for rom in (f"{ROOT}/test/user/perf.nds", f"{ROOT}/build/sm64ds-mod.nds"):
        try:
            d = open(rom, "rb").read()
            fnto = struct.unpack_from("<I", d, 0x40)[0]
            fnt_walk(d, fnto, 0xf000, "/", fnames)
            break
        except (OSError, struct.error, IndexError):
            continue
    for k, a in enumerate(ARCS):
        try:
            d = open(f"{ROOT}/extracted/dsd/files/ARCHIVE/{a}.narc", "rb").read()
            off, ch = struct.unpack_from("<H", d, 0xc)[0], {}
            while off < len(d):
                ch[d[off:off + 4]] = off
                off += struct.unpack_from("<I", d, off + 4)[0]
            out = {}
            fnt_walk(d, ch[b"BTNF"] + 8, 0xf000, "", out)
            for i, nm in out.items():
                fnames[0x8000 + 0x400 * k + i] = f"{a}:{nm}"
        except (OSError, KeyError, struct.error, IndexError):
            continue
load_fnames()

def fname(i):
    return fnames.get(i, str(i)).split("/")[-1] if i in fnames else str(i)

PH = {0: "none", 1: "connect", 2: "create", 3: "exec", 4: "delete", 5: "draw"}

def chain(h, hs, at):
    out = []
    for v in hs:
        if v == 0:
            continue
        ret = 0x01ff8000 + 2 * v
        call = (ret & ~1) - 4
        out.append(name1(call, ov_at(h, call, at)))
    return " < ".join(out) or "-"

# ---- per-console summary
print(f"{len(rows)} COOP lines")
for h in (1, 0):
    w17 = [r for r in by(17) if r[0] == h]
    w18 = [r for r in by(18) if r[0] == h]
    w11 = [r for r in by(11) if r[0] == h]
    if not w17:
        continue
    print(f"\n== {WHO[h]}: {len(w17)} windows of 64 frames")
    print(f"  vblanks lost/window mean {mean([r[3] for r in w17]):.2f}  windows with loss {sum(r[3] > 0 for r in w17)}"
          f"  worst frame {max(r[4] for r in w17)} vb  wait mean {mean([r[5] for r in w17]):.1f}%")
    if w18:
        print(f"  logic {mean([r[3] for r in w18]):.1f}%  draw {mean([r[4] for r in w18]):.1f}%"
              f"  worst logic+draw {max(r[5] for r in w18)}%  windows >100%: {sum(r[5] > 100 for r in w18)}")
    if w11:
        print(f"  worst wait {max(r[3] for r in w11)}%  co-op step {mean([r[5] for r in w11]) / 10:.1f}%")
    for code, nm in ((83, "holds / holds past vblank / unheld past vblank"), (88, "1-vblank frames / lead min / lead max"),
                     (98, "late captures / sent at once / catch-up wakes"), (82, "P1 wakes / catch-up wakes / credits")):
        rs = [r for r in by(code) if r[0] == h]
        if rs:
            print(f"  {code} {nm}: " + "  ".join(f"{r[3]},{r[4]},{r[5]}" for r in rs[-8:]))
    rs = [r for r in by(27) if r[0] == h and r[3] > 0]
    if rs:
        gaps = collections.Counter(r[4] for r in rs)
        print(f"  27 radio: {len(rs)} windows, longest gap (vblanks) histogram "
              + " ".join(f"{g}:{n}" for g, n in sorted(gaps.items())) + f"  errors {sum(r[5] for r in rs)}")

# ---- spikes: 100 F vb total, 101 exec draw wait, 102 step loads gx, 103 other cdc dropped,
# then (same console, same frame) 110-113 blocking waits
AFTER_OK = {17, 18, 11, 19, 92, 90, 91, 80, 110, 111, 112, 113}
NOISE = {25, 105, 106, 90, 91, 80, 104, 107, 108, 66, 54, 57, 75, 76, 77, 17, 18, 11, 19, 92, 60, 109, 115, 116}
crow = {0: [r for r in rows if r[0] == 0], 1: [r for r in rows if r[0] == 1]}
cidx = {h: {r[6]: i for i, r in enumerate(crow[h])} for h in (0, 1)}
spk = collections.defaultdict(dict)
order = []
for h in (0, 1):
    cr = crow[h]
    i = 0
    while i < len(cr):
        r = cr[i]
        if r[2] == 100 and i + 3 < len(cr) and [cr[i + k][2] for k in (1, 2, 3)] == [101, 102, 103]:
            s = {"F": r[3], "vb": r[4], "tot": r[5], "line": r[6], "ci": i}
            for k, keys in ((1, ("exec", "draw", "wait")), (2, ("step", "loads", "gx")), (3, ("other", "cdc", "drop"))):
                s.update(dict(zip(keys, cr[i + k][3:6])))
            ev, j = [], i + 4
            while j < len(cr) and cr[j][2] in AFTER_OK:
                ev.append(cr[j])
                j += 1
            s["ev"] = ev
            s["slip"] = s["vb"] >= 3 and s["tot"] < (s["vb"] - 0.6) * 501
            key = (s["F"], s["line"]) if s["F"] < 0 else s["F"]
            spk[key][h] = s
            i = j
            continue
        i += 1

def evlines(h, ev, at):
    out = []
    k = 0
    while k < len(ev):
        r = ev[k]
        if r[2] == 110:
            hs = []
            if k + 1 < len(ev) and ev[k + 1][2] == 111:
                hs += ev[k + 1][3:6]
            if k + 2 < len(ev) and ev[k + 2][2] == 113:
                hs += ev[k + 2][3:6]
            out.append("    " + wait_str(h, r, hs, at))
        elif r[2] == 112:
            out.append(f"    112 blocked in mainLoop {r[3] / 10:.1f}% in {r[4]} sleeps, longest {r[5] / 10:.1f}%")
        k += 1
    return out

KIND = {1: "sleep", 2: "BACKUP WRITE", 3: "sound archive read"}

def wait_str(h, r, hs, at):
    kind, t, c = r[3], r[4], r[5]
    ph, det = divmod(c, 10000)
    if kind == 2:
        det = f"file {det // 1000} size {det % 1000}"
    elif kind == 3:
        det = f"sound file {det}"
    else:
        det = ""
    return f"110 {KIND.get(kind, kind)} {t / 10:.1f}% ({t * 33.37 / 1000:.1f} ms) phase {PH.get(ph, ph)} {det} | {chain(h, hs, at)}"

def before(h, s):
    """the codes this console logged before its spike, back to its previous frame's spike or N notable lines"""
    cr = crow[h]
    out, j = [], s["ci"] - 1
    while j >= 0 and len(out) < nbefore and s["ci"] - j < 400:
        r = cr[j]
        if r[2] == 103:
            break
        if r[2] not in NOISE and r[2] not in AFTER_OK:
            out.append(r)
        j -= 1
    lo = cr[j][6] if j >= 0 else 0
    sm = [e for e in emu if lo < e[0] < s["line"]]
    txt = []
    for r in reversed(out):
        t = f"{r[2]}:{r[3]},{r[4]},{r[5]}"
        if r[2] == 67:
            t = f"67:{fname(r[3])},{r[4] / 10:.1f}%,{PH.get(r[5], r[5])}"
        txt.append(t)
    flush = sum("Flush requested" in e[1] for e in sm)
    if flush:
        txt.append(f"[emu, either console: {flush}x SaveManager flush = backup EEPROM writes]")
    return txt

def radio_after(h, s):
    for r in crow[h][s["ci"]:s["ci"] + 400]:
        if r[2] == 27:
            return r
    return None

print(f"\n== spikes: {len(spk)} frames (tenths of % of a 30 fps frame; slip: 3+ vblanks counted in ~2 vblanks"
      " of time, a late previous wake)")
keys = sorted(spk, key=lambda k: (k if isinstance(k, int) else k[0], spk[k][min(spk[k])]["line"]))
for k in keys[-60:]:
    f = k if isinstance(k, int) else k[0]
    line = f"  F {f:6d}"
    for h in (1, 0):
        s = spk[k].get(h)
        if s:
            line += (f" | {WHO[h]} vb {s['vb']} tot {s['tot']} exec {s['exec']} draw {s['draw']} wait {s['wait']}"
                     f" step {s['step']} load {s['loads']} gx {s['gx']} other {s['other']}" + (" SLIP" if s["slip"] else ""))
    print(line)
    for h in (1, 0):
        s = spk[k].get(h)
        if not s or (f < 0 and s["vb"] > 30):
            continue  # (a level load: its own story)
        if s["vb"] >= 3 or s["wait"] >= 500:
            print(f"    {WHO[h]} before: " + " ".join(before(h, s)))
            for l in evlines(h, s["ev"], s["line"]):
                print(l)
            r27 = radio_after(h, s)
            if r27 and r27[4] > 2:
                print(f"    {WHO[h]} radio window: {r27[3]} packets, longest gap {r27[4]} vblanks (normal 2)")

# ---- blocking waits (all)
ws = [r for r in rows if r[2] == 110]
if ws:
    print("\n== blocking waits (110-113): kind time phase | caller chain, innermost first")
    for h in (1, 0):
        cr = crow[h]
        for i, r in enumerate(cr):
            if r[2] != 110:
                continue
            hs = []
            if i + 1 < len(cr) and cr[i + 1][2] == 111:
                hs += cr[i + 1][3:6]
            if i + 2 < len(cr) and cr[i + 2][2] == 113:
                hs += cr[i + 2][3:6]
            print(f"  {WHO[h]:5s} " + wait_str(h, r, hs, r[6]))
    for h in (1, 0):
        b = [r for r in rows if r[2] == 112 and r[0] == h]
        if b:
            print(f"  {WHO[h]} 112: {len(b)} frames blocked > 2 ms in mainLoop, worst {max(r[3] for r in b) / 10:.1f}%")

# ---- profiler buckets: ITCM 64 bytes, main RAM 512 (105); 32-byte parts (106)
for h in (1, 0):
    b = collections.Counter()
    for r in by(105):
        if r[0] == h:
            b[(r[3], r[5])] += r[4]
    if not b:
        continue
    print(f"\n== profiler {WHO[h]} (top buckets: every function in the range)")
    tot = sum(b.values())
    for (a, ov), n in b.most_common(15):
        addr = 0x01ff8000 + a * 16
        size = 64 if addr < 0x02000000 else 512
        nm = names(addr, size, ov)
        print(f"  {100 * n / tot:5.1f}%  0x{addr:08x}+{size:<3d} ov{ov:<3d} " + (" | ".join(nm[:8]) or "?")
              + (f" (+{len(nm) - 8})" if len(nm) > 8 else ""))
    f = collections.Counter()
    for r in by(106):
        if r[0] == h:
            f[r[3]] += r[4]
    if f:
        print(f"  32-byte parts of the hot main-RAM buckets:")
        for a, n in f.most_common(10):
            addr = 0x01ff8000 + a * 16
            print(f"    {n:6d}  0x{addr:08x} " + (" | ".join(names(addr, 32, None)) or "?"))

# ---- loads
loads = by(67)
if loads:
    print("\n== slow file loads (67, over 1 ms; at most 8 per 64 frames): count, mean, file, phase")
    agg = collections.defaultdict(list)
    for r in loads:
        agg[(r[0], r[3], r[5])].append(r[4])
    for (h, fid, ph), v in sorted(agg.items(), key=lambda kv: -len(kv[1]) * mean(kv[1]))[:20]:
        print(f"  {WHO[h]:5s} {len(v):4d}x {mean(v) / 10:5.1f}% ({mean(v) * 0.03337:.1f} ms)  {fid:5d} {fname(fid):28s} {PH.get(ph, ph)}")
an = [r for r in rows if r[2] == 115]
if an:
    print("\n== anim cache: player files not kept (115: not the root heap, too big, no room;"
          " 116 last file, heap-full sheds, min largest free KB)")
    for h in (1, 0):
        rs = [r for r in an if r[0] == h]
        if rs:
            r116 = [r for r in rows if r[2] == 116 and r[0] == h]
            last = r116[-1:]
            print(f"  {WHO[h]}: {sum(r[3] for r in rs)} {sum(r[4] for r in rs)} {sum(r[5] for r in rs)}"
                  + (f"  last {fname(last[0][3])}  sheds {sum(r[4] for r in r116)}"
                     f"  min free {min(r[5] for r in r116)} KB" if last else ""))
for h in (1, 0):
    r57 = [r for r in rows if r[2] == 57 and r[0] == h and r[5] > 0]
    if r57:
        print(f"  {WHO[h]} anim cache (57): up to {max(r[3] for r in r57)} files / {max(r[4] for r in r57)} B;"
              f" root heap largest free {min(r[5] for r in r57)}-{max(r[5] for r in r57)} KB")
