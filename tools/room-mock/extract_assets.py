#!/usr/bin/env python3
"""The room-choice mock-up's graphics, from the ROM and a lab capture.

    extract_assets.py [FILES] [CAPTURE]

FILES: the decomp's extracted ROM files (default
~/Projets/sm64ds-deps/decomp/extracted/dsd/files). CAPTURE: a lab capture of the
lobby, four DS side by side at 2x (default ~/youtube/drafts/capl/lobby-caps-fixed.png).
Writes assets.js beside this script: retail graphics, so it stays out of git
(.gitignore). Everything is taken as it is, nothing is drawn here:
  - the lobby's bottom screen parchment: its 32x32 tile, from the capture (the
    BG repeats every 32 px; the tile is read where nothing is drawn over it);
  - the lobby's top screen (the room with the figures), from the capture;
  - the 16x16 "3D" font (c2d.narc, d_2d_mario_3Dfont_16_16_PAL_ncg), in the blue of
    WAITING FOR FRIENDS... (its six shades read off the capture: the game sets
    that palette in code); advance = glyph width, no gap; space 6 px;
  - the 8x16 message font (d_2d_mario_3Dfont_PAL_ncg), 1 bit: the lobby's names'
    brown 824118, and its A / B button glyphs;
  - the heads (d_2d_btm_icon, 24 px) and the VS minimap's caps
    (arc0.narc, d_2d_battle_btm_icon), each in its character's palette row;
  - the lobby's antenna (d_2d_battle_cmn_icon, 0-3 bars): 3 bars in the
    capture's colours; 0-1 bar in cee 10's row 8 (red/orange, cream unlit
    bars), as mods/extra/coop_net.cpp recolours them;
  - the bottom screen's scroll arrows (d_2d_btm_icon).
"""
import base64, io, json, os, struct, sys
from PIL import Image
import numpy as np

HOME = os.path.expanduser('~')
FILES = sys.argv[1] if len(sys.argv) > 1 else HOME + '/Projets/sm64ds-deps/decomp/extracted/dsd/files'
CAP = sys.argv[2] if len(sys.argv) > 2 else HOME + '/youtube/drafts/capl/lobby-caps-fixed.png'
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'assets.js')


def lz10(d):
    if d[0] != 0x10:
        return d
    n = d[1] | d[2] << 8 | d[3] << 16; o = bytearray(); i = 4
    while len(o) < n:
        f = d[i]; i += 1
        for b in range(8):
            if len(o) >= n: break
            if f & (0x80 >> b):
                x = d[i] << 8 | d[i + 1]; i += 2
                for _ in range((x >> 12) + 3): o.append(o[-((x & 0xfff) + 1)])
            else:
                o.append(d[i]); i += 1
    return bytes(o)


def narc(p):
    d = open(p, 'rb').read(); off = 16
    sz, n = struct.unpack_from('<4xII', d, off)
    fat = [struct.unpack_from('<II', d, off + 12 + 8 * i) for i in range(n)]; off += sz
    fsz = struct.unpack_from('<I', d, off + 4)[0]; fnt = d[off + 8:off + fsz]; img = off + fsz + 8
    out = []
    def walk(did, pre):
        so, first, _ = struct.unpack_from('<IHH', fnt, (did & 0xfff) * 8); i = so; fid = first
        while fnt[i]:
            l = fnt[i]; nm = fnt[i + 1:i + 1 + (l & 0x7f)].decode(); i += 1 + (l & 0x7f)
            if l & 0x80:
                walk(struct.unpack_from('<H', fnt, i)[0], pre + nm + '/'); i += 2
            else:
                a, b = fat[fid]; out.append((pre + nm, d[img + a:img + b])); fid += 1
    walk(0xf000, '')
    return out


ARC = {}
for a in ('c2d', 'cee', 'arc0'):
    for nm, b in narc(f'{FILES}/ARCHIVE/{a}.narc'):
        ARC[nm.split('/')[-1]] = b
ARC['#cee10'] = narc(f'{FILES}/ARCHIVE/cee.narc')[10][1]


def load(n):
    p = f'{FILES}/data/2D_cad/{n}'
    return open(p, 'rb').read() if os.path.exists(p) else ARC[n]


def pal(b):
    b = lz10(b)
    return [((v & 31) * 255 // 31, (v >> 5 & 31) * 255 // 31, (v >> 10 & 31) * 255 // 31) for v in struct.unpack(f'<{len(b) // 2}H', b)]


def sheet(ncg, tw=32):
    """4 bpp tiles, 2D mapping: an index image tw tiles wide"""
    d = lz10(load(ncg)); n = len(d) // 32; th = (n + tw - 1) // tw
    a = np.zeros((th * 8, tw * 8), np.uint8)
    for t in range(n):
        px = np.frombuffer(d[t * 32:(t + 1) * 32], np.uint8)
        px = np.stack([px & 15, px >> 4], 1).reshape(8, 8)
        a[(t // tw) * 8:(t // tw) * 8 + 8, (t % tw) * 8:(t % tw) * 8 + 8] = px
    return a


def png(idx, colours):
    """index image + {index: rgb} -> PNG data URI (index 0 and unlisted: clear)"""
    h, w = idx.shape; im = np.zeros((h, w, 4), np.uint8)
    for k, c in colours.items():
        m = idx == k; im[m, :3] = c; im[m, 3] = 255
    return uri(Image.fromarray(im, 'RGBA'))


def uri(im):
    b = io.BytesIO(); im.save(b, 'PNG', optimize=True)
    return 'data:image/png;base64,' + base64.b64encode(b.getvalue()).decode()


def crop_box(idx):
    ys, xs = np.nonzero(idx)
    return idx[ys.min():ys.max() + 1, xs.min():xs.max() + 1]


A = {}
# --- the capture: P1's DS, 2x -> 1x
cap = np.array(Image.open(CAP).convert('RGB'))[140:908:2, 40:552:2]
A['top'] = uri(Image.fromarray(cap[:192]))
btm = cap[192:]
tile = np.zeros((32, 32, 3), np.uint8); seen = np.zeros((32, 32), bool)
for y in range(42, 148):                      # rows clear of the title and the button,
    for x in list(range(0, 68)) + list(range(190, 256)):   # columns clear of the names' box
        if not seen[y % 32, x % 32]:
            tile[y % 32, x % 32] = btm[y, x]; seen[y % 32, x % 32] = True
assert seen.all()
A['parch'] = uri(Image.fromarray(tile))
A['lobbyBottom'] = uri(Image.fromarray(btm))

# --- 16x16 font: 16 glyphs a row
f16 = sheet('d_2d_mario_3Dfont_16_16_PAL_ncg.bin')
BLUE = {1: (0, 0, 0), 2: (0xe3, 0xe3, 0xfb), 3: (0xaa, 0xaa, 0xfb), 4: (0x8a, 0x8a, 0xfb), 5: (0x61, 0x69, 0xfb), 6: (0x41, 0x49, 0xfb)}
ORDER16 = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ,,?!~.'
w16 = {}
for i, ch in enumerate(ORDER16):
    if ch in w16 or ch == '~': continue
    g = f16[(i // 16) * 16:(i // 16) * 16 + 16, (i % 16) * 16:(i % 16) * 16 + 16]
    w16[ch] = [i, int(np.nonzero(g.any(0))[0].max() + 1)]
A['font16'] = {'img': png(f16, BLUE), 'glyphs': w16, 'space': 6}

# --- 8x16 font: 32 glyphs a row, 1 bit (index 15)
f8 = sheet('d_2d_mario_3Dfont_PAL_ncg.bin')
w8 = {}
ORDER8 = '0123456789ABCDEFGHIJKLMNOPQRSTUV' + 'WXYZ'
for i, ch in enumerate(ORDER8):
    g = f8[(i // 32) * 16:(i // 32) * 16 + 16, (i % 32) * 8:(i % 32) * 8 + 8]
    w8[ch] = [(i % 32) * 8, (i // 32) * 16, int(np.nonzero(g.any(0))[0].max() + 1)]
w8['/'] = [14 * 8, 32, 5]
A['font8'] = {'img': png(f8, {15: (255, 255, 255)}), 'glyphs': w8, 'space': 4, 'brown': '#824118',
              'btnA': [162, 112, 14, 16], 'btnB': [178, 112, 14, 16]}

# --- sprites
S = {}
bt = sheet('d_2d_btm_icon_ncg.bin'); bp = pal(load('d_2d_btm_icon_ncl.bin'))
row = lambda P, r: {k: P[r * 16 + k] for k in range(1, 16)}
for nm, (x0, x1, r) in {'mario': (4, 27, 1), 'luigi': (38, 58, 2), 'wario': (67, 92, 3), 'yoshi': (102, 121, 4)}.items():
    S['head_' + nm] = png(crop_box(bt[36:60, x0:x1]), row(bp, r))
S['arrows_ud_red'] = png(crop_box(bt[5:27, 193:208]), row(bp, 1))
S['arrows_ud_white'] = png(crop_box(bt[5:27, 209:224]), row(bp, 1))
S['frame'] = png(crop_box(bt[0:48, 225:256]), row(bp, 1))
for nm, x0, x1 in (('arrow_l_red', 160, 186), ('arrow_r_red', 186, 208), ('arrow_l_white', 208, 232), ('arrow_r_white', 232, 256)):
    S[nm] = png(crop_box(bt[50:64, x0:x1]), row(bp, 1))
bb = sheet('d_2d_battle_btm_icon_ncg.bin')
caps = bb[32:64, 0:128]
cols = np.nonzero(caps.any(0))[0]
runs = []; s = cols[0]
for a, b in zip(cols, cols[1:]):
    if b != a + 1: runs.append((s, a + 1)); s = b
runs.append((s, cols[-1] + 1))
for nm, (k, r) in {'mario': (0, 1), 'luigi': (0, 2), 'wario': (0, 3), 'yoshi': (3, 4)}.items():
    x0, x1 = runs[k]; S['cap_' + nm] = png(crop_box(caps[:, x0:x1]), row(bp, r))   # (the btm icons' rows: red, green, yellow)
cm = sheet('d_2d_battle_cmn_icon_E_ncg.bin')
P10 = pal(ARC['#cee10'])[8 * 16:9 * 16]
LIT3 = {15: (0, 0, 0), 5: (0xfb, 0xfb, 0xfb), 11: (0x38, 0xb2, 0x49)}
LOW = {15: (0, 0, 0), 5: P10[11], 6: P10[12], 4: P10[6], 1: P10[4]}
S['signal0'] = png(cm[32:48, 160:176], LOW)
S['signal1'] = png(cm[32:48, 176:192], LOW)
S['signal2'] = png(cm[32:48, 192:208], {**LIT3, 6: P10[12]})
S['signal3'] = png(cm[32:48, 224:240], LIT3)
A['sprites'] = S

open(OUT, 'w').write('/* generated by extract_assets.py: retail graphics, not in git */\nwindow.ROOM_ASSETS = ' + json.dumps(A) + ';\n')
print(OUT, os.path.getsize(OUT), 'bytes')
