"""kcl.py: a stage's collision (KCL) out of the ROM, for the lab's bot (bot.py): the floor under a point.

  K = Kcl.from_ram(rom_path, ram)   the stage whose decompressed KCL is in that RAM dump (main RAM 4 MB)
  K = Kcl.load(rom_path, 'name')    by stage folder (data/stage/<name>/<name>.kcl)
  K.floor(x, z, y_top)              highest floor at (x, z) at or under y_top (game units), None: no floor

Same decoding as lab/wasm/src/lib.rs decode_kcl (prisms -> triangles, /64); the KCL's units
match the player's (game units = fx32 / 4096): checked against its own ground (m_ground_y), bot.py kclcheck."""
import struct
import numpy as np


def _u16(d, o): return struct.unpack_from('<H', d, o)[0]
def _u32(d, o): return struct.unpack_from('<I', d, o)[0]


def lz10(d, o=0):
    if d[o] != 0x10: return None
    n = d[o + 1] | d[o + 2] << 8 | d[o + 3] << 16
    out = bytearray(n); i = o + 4; p = 0
    while p < n:
        f = d[i]; i += 1
        for b in range(8):
            if p >= n: break
            if f & (0x80 >> b):
                x = d[i] << 8 | d[i + 1]; i += 2
                ln = (x >> 12) + 3; disp = (x & 0xfff) + 1
                for _ in range(min(ln, n - p)):
                    out[p] = out[p - disp]; p += 1
            else:
                out[p] = d[i]; i += 1; p += 1
    return bytes(out)


def unpack(d):
    if len(d) > 8 and d[:4] == b'LZ77':
        u = lz10(d, 4)
        if u is not None: return u
    return d


class Rom:
    """the NitroFS of a .nds: files by path"""
    def __init__(self, path):
        self.d = open(path, 'rb').read()
        d = self.d
        fnt, fat = _u32(d, 0x40), _u32(d, 0x48)
        self.files = {}
        def walk(did, path):
            o = fnt + (did & 0xfff) * 8
            sub, fid = _u32(d, fnt + (did & 0xfff) * 8), _u16(d, o + 4)
            p = fnt + sub
            while True:
                t = d[p]; p += 1
                if t == 0: break
                n = t & 0x7f; name = d[p:p + n].decode('latin-1'); p += n
                if t & 0x80:
                    sid = _u16(d, p); p += 2
                    walk(sid, path + name + '/')
                else:
                    s, e = _u32(d, fat + fid * 8), _u32(d, fat + fid * 8 + 4)
                    self.files[path + name] = (s, e); fid += 1
        walk(0xf000, '')

    def get(self, path):
        s, e = self.files[path]
        return unpack(self.d[s:e])

    def stages(self):
        out = set()
        for p in self.files:
            if p.startswith('data/stage/'):
                n = p.split('/')[2]
                if 'data/stage/%s/%s.kcl' % (n, n) in self.files: out.add(n)
        return sorted(out)


class Kcl:
    def __init__(self, raw, name=''):
        self.name = name
        d = raw
        po, no, pr, oc = _u32(d, 0), _u32(d, 4), _u32(d, 8) + 0x10, _u32(d, 12)
        n = (oc - pr) // 16 if oc > pr else 0
        pr_a = np.frombuffer(d, dtype='<i4,<u2,<u2,<u2,<u2,<u2,<u2', count=n, offset=pr)
        npts = (no - po) // 12
        pts = np.frombuffer(d, dtype='<i4', count=npts * 3, offset=po).reshape(-1, 3) / 64.0
        nn = (pr - no) // 6
        nrm = np.frombuffer(d, dtype='<i2', count=nn * 3, offset=no).reshape(-1, 3) / 1024.0
        ln = pr_a['f0'] / 65536.0
        P = pts[np.minimum(pr_a['f1'], npts - 1)]
        F = nrm[np.minimum(pr_a['f2'], nn - 1)]
        N1, N2, N3 = (nrm[np.minimum(pr_a[k], nn - 1)] for k in ('f3', 'f4', 'f5'))
        ca, cb = np.cross(N1, F), np.cross(N2, F)
        da, db = (ca * N3).sum(1), (cb * N3).sum(1)
        ok = (np.abs(da) > 1e-6) & (np.abs(db) > 1e-6)
        with np.errstate(divide='ignore', invalid='ignore'):
            V2 = P + cb * (ln / db)[:, None]
            V3 = P + ca * (ln / da)[:, None]
        ok &= np.isfinite(V2).all(1) & np.isfinite(V3).all(1) & (np.abs(V2) < 1e6).all(1) & (np.abs(V3) < 1e6).all(1)
        self.a, self.b, self.c, self.n = P[ok], V2[ok], V3[ok], F[ok]
        self.type = pr_a['f6'][ok]
        self.floors = self.n[:, 1] > 0.3       # walkable side up (the game's own floor test is similar)
        fa, fb, fc, fn = self.a[self.floors], self.b[self.floors], self.c[self.floors], self.n[self.floors]
        self.f_ax, self.f_az = fa[:, 0], fa[:, 2]
        self.f_e1 = (fb - fa)[:, [0, 2]]; self.f_e2 = (fc - fa)[:, [0, 2]]
        self.f_a, self.f_n = fa, fn
        self.f_min = np.minimum(np.minimum(fa, fb), fc); self.f_max = np.maximum(np.maximum(fa, fb), fc)

    @classmethod
    def load(cls, rom_path, name, rom=None):
        rom = rom or Rom(rom_path)
        return cls(rom.get('data/stage/%s/%s.kcl' % (name, name)), name)

    @classmethod
    def from_ram(cls, rom_path, ram):
        rom = Rom(rom_path)
        for n in rom.stages():
            d = rom.get('data/stage/%s/%s.kcl' % (n, n))
            if len(d) < 256: continue
            oa, ob = (len(d) // 3) & ~3, (len(d) * 2 // 3) & ~3
            if ram.find(d[oa:oa + 32]) >= 0 and ram.find(d[ob:ob + 32]) >= 0:
                return cls(d, n)
        return None

    def floor(self, x, z, y_top):
        """the highest floor at (x, z) not above y_top; None if there is none"""
        m = (self.f_min[:, 0] <= x) & (self.f_max[:, 0] >= x) & (self.f_min[:, 2] <= z) & (self.f_max[:, 2] >= z) & (self.f_min[:, 1] <= y_top)
        idx = np.nonzero(m)[0]
        if len(idx) == 0: return None
        px, pz = x - self.f_ax[idx], z - self.f_az[idx]
        e1, e2 = self.f_e1[idx], self.f_e2[idx]
        det = e1[:, 0] * e2[:, 1] - e1[:, 1] * e2[:, 0]
        with np.errstate(divide='ignore', invalid='ignore'):
            u = (px * e2[:, 1] - pz * e2[:, 0]) / det
            v = (e1[:, 0] * pz - e1[:, 1] * px) / det
        inside = (u >= -1e-4) & (v >= -1e-4) & (u + v <= 1 + 1e-4) & (np.abs(det) > 1e-9)
        if not inside.any(): return None
        a, n = self.f_a[idx[inside]], self.f_n[idx[inside]]
        # plane: n . (p - a) = 0  ->  y = a.y - (n.x (x - a.x) + n.z (z - a.z)) / n.y
        y = a[:, 1] - (n[:, 0] * (x - a[:, 0]) + n[:, 2] * (z - a[:, 2])) / n[:, 1]
        y = y[y <= y_top + 1e-3]
        return float(y.max()) if len(y) else None
