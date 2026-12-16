#!/usr/bin/env python3
"""Import a 128x128 title-menu atlas PNG into texBank_E.bmd (texture title_menu_E, 8bpp, colour 0 = transparent).
Usage: import_menu_atlas.py ATLAS.png
Pure black is transparent, except in the key/arrow zones which keep the original alpha."""
import struct, sys, pathlib, shutil
from PIL import Image
REPO = pathlib.Path(__file__).resolve().parent.parent
LANG = sys.argv[2] if len(sys.argv) > 2 else "E"   # E F G I S
BMD = REPO / f"extracted/dsd/files/data/DSMT/EUR/texBank_{LANG}.bmd"
ORIG = REPO / f"extracted/originals/data/DSMT/EUR/texBank_{LANG}.bmd"
KEEP = [(96, 0, 128, 32), (80, 100, 128, 128)]   # key, arrows: keep original alpha
sys.path.insert(0, str(REPO / "tools"))

def lz10_decomp(d):
    if d[:4] == b"LZ77": d = d[4:]
    size = d[1] | d[2] << 8 | d[3] << 16; o = bytearray(); i = 4
    while len(o) < size:
        f = d[i]; i += 1
        for b in range(8):
            if len(o) >= size: break
            if f & (0x80 >> b):
                v = d[i] << 8 | d[i+1]; i += 2
                for _ in range((v >> 12) + 3): o.append(o[-((v & 0xfff) + 1)])
            else: o.append(d[i]); i += 1
    return bytes(o)

def lz10_comp(d):  # greedy LZ10, window 4096
    out = bytearray(b"LZ77" + bytes([0x10]) + struct.pack("<I", len(d))[:3]); i = 0; n = len(d)
    while i < n:
        flagpos = len(out); out.append(0); flags = 0
        for b in range(8):
            if i >= n: break
            best_len, best_disp = 0, 0
            for j in range(max(0, i - 4096), i - 1):  # disp >= 2: the DS VRAM-safe decompressor breaks on disp 1
                l = 0
                while l < 18 and i + l < n and d[j + l] == d[i + l]: l += 1
                if l > best_len: best_len, best_disp = l, i - j
                if l == 18: break
            if best_len >= 3:
                v = ((best_len - 3) << 12) | (best_disp - 1); out += bytes([v >> 8, v & 0xff]); flags |= 0x80 >> b; i += best_len
            else:
                out.append(d[i]); i += 1
        out[flagpos] = flags
    return bytes(out)

def cstr(d, o): return d[o:d.index(b"\0", o)].decode("latin1")

if not ORIG.exists():
    ORIG.parent.mkdir(parents=True, exist_ok=True); shutil.copy2(BMD, ORIG)
d = bytearray(lz10_decomp(ORIG.read_bytes()))
ntex, otex, npal, opal = struct.unpack_from("<4I", d, 0x14)
tex = next(i for i in range(ntex) if cstr(d, struct.unpack_from("<I", d, otex + i*20)[0]) == f"title_menu_{LANG}")
_, tdo, tds, w, h, prm = struct.unpack_from("<IIIHHI", d, otex + tex*20)
pal = next(i for i in range(npal) if cstr(d, struct.unpack_from("<I", d, opal + i*16)[0]) == f"title_menu_{LANG}_pl")
_, pdo, pds = struct.unpack_from("<III", d, opal + pal*16)
assert (w, h, (prm >> 26) & 7) == (128, 128, 4) and tds == 128*128 and pds >= 512, (w, h, prm, tds, pds)
# original alpha (colour index 0 = transparent)
orig_idx = d[tdo:tdo+tds]
user = Image.open(sys.argv[1]).convert("RGB")
if user.size != (128, 128):
    user = user.resize((128, 128), Image.BOX)
# Fit each button's artwork to its 96x40 cell (JOIN at y 0, HOST at y 40):
# crop to the non-black bounding box inside the cell and stretch it to fill it.
CELLS = [(0, 0, 96, 40), (0, 40, 96, 80)]
dark = lambda p: max(p) < 48
src = user.copy()
for x0, y0, x1, y1 in CELLS:
    pts = [(x, y) for y in range(y0, y1) for x in range(x0, x1)
           if not dark(src.getpixel((x, y)))]
    if not pts:
        continue
    bx0 = min(p[0] for p in pts); bx1 = max(p[0] for p in pts) + 1
    by0 = min(p[1] for p in pts); by1 = max(p[1] for p in pts) + 1
    cell = src.crop((bx0, by0, bx1, by1)).resize((x1 - x0, y1 - y0), Image.NEAREST)
    user.paste(cell, (x0, y0))
def in_cell(x, y):
    return any(x0 <= x < x1 and y0 <= y < y1 for x0, y0, x1, y1 in CELLS)
def corner(x, y):
    for x0, y0, x1, y1 in CELLS:
        if x0 <= x < x1 and y0 <= y < y1:
            dx = min(x - x0, x1 - 1 - x); dy = min(y - y0, y1 - 1 - y)
            return dx + dy < 3
    return False
keep = lambda x, y: any(x0 <= x < x1 and y0 <= y < y1 for x0, y0, x1, y1 in KEEP)
transp = [[(orig_idx[y*128+x] == 0) if keep(x, y) else (corner(x, y) or (dark(user.getpixel((x, y))) if not in_cell(x, y) else user.getpixel((x, y)) == (0, 0, 0)) or (not in_cell(x, y) and x < 96 and y < 82)) for x in range(128)] for y in range(128)]
opaque = Image.new("RGB", (128, 128))
for y in range(128):
    for x in range(128):
        opaque.putpixel((x, y), user.getpixel((x, y)) if not transp[y][x] else (0, 0, 0))
q = opaque.quantize(colors=255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
qp = q.getpalette()[:255*3]
idx = bytearray(128*128)
for y in range(128):
    for x in range(128):
        idx[y*128+x] = 0 if transp[y][x] else q.getpixel((x, y)) + 1
pal15 = bytearray(512)
for k in range(255):
    if k*3+3 > len(qp): break
    r, g, b = qp[k*3:k*3+3]; struct.pack_into("<H", pal15, (k+1)*2, (r >> 3) | (g >> 3) << 5 | (b >> 3) << 10)
d[tdo:tdo+tds] = idx; d[pdo:pdo+512] = pal15
prm |= 1 << 29  # colour 0 transparent
struct.pack_into("<I", d, otex + tex*20 + 16, prm)
BMD.write_bytes(lz10_comp(bytes(d)))
print(f"wrote {BMD} ({BMD.stat().st_size} bytes, orig {ORIG.stat().st_size}); colours used {len(set(idx))}")
