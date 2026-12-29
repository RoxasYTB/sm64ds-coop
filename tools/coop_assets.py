#!/usr/bin/env python3
"""The coop's changes to the ROM's files, from this repo's text patches.

    coop_assets.py            apply (build.sh, in the decomp checkout)
    coop_assets.py make DIR   write the patches from DIR/extracted (originals
                              and the modified files): for us, not for builds

What changes (extracted/dsd, the retail extraction):
  - data/message/msg_data_*.bin: tools/add_coop_messages.py (our texts);
  - data/sound_data.sdat: tools/add_coop_voices.py (Peach's calls, assets/voice/);
  - banner/banner.yaml: the titles (BANNER_TITLE below);
  - banner/bitmap.png, palette.png: the icon's pixels, assets/banner_*.patch;
  - data/DSMT/EUR/texBank_?.bmd: the HOST/JOIN title menu atlases,
    assets/texBank_?.patch (on the decompressed bank, LZ10 again after).
A patch holds the sha1 of the retail file and of the result, and the bytes
that differ (hex, by offset): no retail file is in this repo. The retail
files are kept in extracted/originals/ (backed up on the first run, checked
against the patch's sha1). A file already right is not written again (its
mtime: the build stays incremental).
"""
import hashlib, os, pathlib, shutil, struct, subprocess, sys, zlib

TOOLS = pathlib.Path(__file__).resolve().parent
REPO = TOOLS.parent
ASSETS = REPO / "coop_assets"          # (build.sh copies our assets/ there)
DSD = REPO / "extracted/dsd"
ORIG = REPO / "extracted/originals"
BANNER_TITLE = ("    Super Mario 64 DS\n    Nintendo\n", "    Super Mario 64 DS CO-OP\n    Nintendo & RoxasYTB\n")
PATCHED = ["banner/bitmap.png", "banner/palette.png"] + [f"data/DSMT/EUR/texBank_{l}.bmd" for l in "EFGIS"]
CHUNK = 32


def sha1(b): return hashlib.sha1(b).hexdigest()


def src_of(rel):  # extracted/dsd/<rel> or extracted/dsd/files/<rel>
    return DSD / rel if rel.startswith("banner/") else DSD / "files" / rel


def put(path, data):
    """write if different, through a new file (the ROM stage hard-links these)"""
    if path.is_file() and path.read_bytes() == data:
        return False
    tmp = path.with_name(path.name + ".part")
    tmp.write_bytes(data)
    os.replace(tmp, path)
    return True


def original(rel, want=None):
    o = ORIG / rel
    if not o.is_file():
        cur = src_of(rel).read_bytes()
        if want and sha1(cur) != want:
            sys.exit(f"!! {rel}: not the retail file (sha1 {sha1(cur)[:12]}), and no extracted/originals copy:"
                     " extract the ROM again (the decomp's setup)")
        o.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src_of(rel), o)
    b = o.read_bytes()
    if want and sha1(b) != want:
        sys.exit(f"!! extracted/originals/{rel}: sha1 {sha1(b)[:12]}, the retail one is {want[:12]}")
    return b


# ---- PNG (8-bit RGBA, as dsd writes them) ----
def png_read(b):
    assert b[:8] == b"\x89PNG\r\n\x1a\n"
    i, idat, w = 8, b"", 0
    while i < len(b):
        n, t = struct.unpack(">I4s", b[i:i + 8]); c = b[i + 8:i + 8 + n]; i += 12 + n
        if t == b"IHDR":
            w, h, bd, ct, _, _, il = struct.unpack(">IIBBBBB", c)
            assert (bd, ct, il) == (8, 6, 0), (bd, ct, il)
        elif t == b"IDAT":
            idat += c
    raw, bpp, st = zlib.decompress(idat), 4, w * 4
    out, prev, p = bytearray(), bytearray(st), 0
    for _ in range(h):
        f, line = raw[p], bytearray(raw[p + 1:p + 1 + st]); p += 1 + st
        for x in range(st):
            a = line[x - bpp] if x >= bpp else 0; up = prev[x]; c = prev[x - bpp] if x >= bpp else 0
            if f == 1: line[x] = (line[x] + a) & 255
            elif f == 2: line[x] = (line[x] + up) & 255
            elif f == 3: line[x] = (line[x] + (a + up) // 2) & 255
            elif f == 4:
                pa, pb, pc = abs(up - c), abs(a - c), abs(a + up - 2 * c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else up if pb <= pc else c)) & 255
        out += line; prev = line
    return w, h, bytes(out)


def png_write(w, h, px):
    def chunk(t, c): return struct.pack(">I", len(c)) + t + c + struct.pack(">I", zlib.crc32(t + c))
    raw = b"".join(b"\0" + px[y * w * 4:(y + 1) * w * 4] for y in range(h))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


# ---- LZ10 (the banks; the compressor is import_menu_atlas.py's, byte for byte) ----
def lz10_decomp(d):
    if d[:4] == b"LZ77": d = d[4:]
    size = d[1] | d[2] << 8 | d[3] << 16; o = bytearray(); i = 4
    while len(o) < size:
        f = d[i]; i += 1
        for b in range(8):
            if len(o) >= size: break
            if f & (0x80 >> b):
                v = d[i] << 8 | d[i + 1]; i += 2
                for _ in range((v >> 12) + 3): o.append(o[-((v & 0xfff) + 1)])
            else: o.append(d[i]); i += 1
    return bytes(o)


def lz10_comp(d):  # greedy LZ10, window 4096, "LZ77" head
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


# ---- the payload a patch is on: a PNG's pixels, a bank decompressed ----
def payload(rel, b):
    if rel.endswith(".png"):
        w, h, px = png_read(b)
        return struct.pack("<HH", w, h) + px
    if rel.endswith(".bmd"):
        return lz10_decomp(b)
    return b


def unpayload(rel, p):
    if rel.endswith(".png"):
        w, h = struct.unpack_from("<HH", p)
        return png_write(w, h, p[4:])
    if rel.endswith(".bmd"):
        return lz10_comp(p)
    return p


def patch_name(rel):
    return "banner_" + rel.split("/")[-1].split(".")[0] + ".patch" if rel.startswith("banner/") else rel.split("/")[-1].split(".")[0] + ".patch"


def make(top):
    out = REPO / "assets"
    out.mkdir(exist_ok=True)
    for rel in PATCHED:
        o = (top / "extracted/originals" / rel).read_bytes()
        m = ((top / "extracted/dsd") / rel if rel.startswith("banner/") else top / "extracted/dsd/files" / rel).read_bytes()
        po, pm = payload(rel, o), payload(rel, m)
        assert len(po) == len(pm), rel
        lines = [f"# {rel}: the coop's bytes (tools/coop_assets.py)", f"retail {sha1(o)}", f"result {sha1(m)}",
                 f"payload {len(pm)} {sha1(pm)}"]
        i = 0
        while i < len(pm):
            if po[i] == pm[i]:
                i += 1
                continue
            j = i
            while j < len(pm) and j - i < CHUNK and (po[j] != pm[j] or any(po[k] != pm[k] for k in range(j, min(j + 4, len(pm))))):
                j += 1
            lines.append(f"{i:x} {pm[i:j].hex()}")
            i = j
        (out / patch_name(rel)).write_text("\n".join(lines) + "\n")
        print(rel, len(lines) - 4, "runs")


def apply():
    changed = 0
    for rel in PATCHED:
        t = (ASSETS / patch_name(rel)).read_text().splitlines()
        retail = t[1].split()[1]; result = t[2].split()[1]; psize, psha = int(t[3].split()[1]), t[3].split()[2]
        dst = src_of(rel)
        o = original(rel, retail)
        if dst.is_file() and sha1(dst.read_bytes()) == result:
            continue
        p = bytearray(payload(rel, o))
        assert len(p) == psize, rel
        for line in t[4:]:
            off, hx = line.split()
            off = int(off, 16); bb = bytes.fromhex(hx)
            p[off:off + len(bb)] = bb
        if sha1(bytes(p)) != psha:
            sys.exit(f"!! {rel}: the patch does not give its payload")
        b = unpayload(rel, bytes(p))
        if rel.endswith(".bmd") and sha1(b) != result:
            sys.exit(f"!! {rel}: recompressed, not the expected bank")
        changed += put(dst, b)
    y = DSD / "banner/banner.yaml"
    o = original("banner/banner.yaml").decode("utf-8")
    assert o.count(BANNER_TITLE[0]) >= 5, "banner.yaml: the retail titles"
    changed += put(y, o.replace(BANNER_TITLE[0], BANNER_TITLE[1]).encode("utf-8"))
    r = subprocess.run([sys.executable, str(TOOLS / "add_coop_messages.py")], capture_output=True, text=True)
    if r.returncode:
        sys.exit("!! add_coop_messages.py:\n" + r.stdout + r.stderr)
    v = subprocess.run([sys.executable, str(TOOLS / "add_coop_voices.py")], capture_output=True, text=True)
    if v.returncode:
        sys.exit("!! add_coop_voices.py:\n" + v.stdout + v.stderr)
    print(f"coop assets: {changed} file(s) written; messages: {r.stdout.strip().count('written')} bank(s) written;"
          f" voices: {v.stdout.strip() or 'already there'}")


if __name__ == "__main__":
    if len(sys.argv) > 2 and sys.argv[1] == "make":
        make(pathlib.Path(sys.argv[2]))
    else:
        apply()
