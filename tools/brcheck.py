#!/usr/bin/env python3
"""brcheck.py --elf build/final_link.o --rom build/sm64ds-mod.nds [--arm-list tools/arm_only.txt] [--arm SYM ...]
(or brcheck.py BUILDDIR: BUILDDIR/final_link.o and BUILDDIR/rom.nds): the ARM/Thumb check of a linked build, run by
tools/fast_mod_build.py after the ROM (HOOKS.md « thumb »). final_link.o carries the symbols, the mapping symbols
($a $t $d) and every relocation mwldarm applied, but no bytes (elf_fast): the bytes come from the ROM (its ARM9, the
ITCM and DTCM autoloads, the overlays). Exit 1 if:
  - an ARM B<cond> reaches Thumb code, an ARM BL Thumb code or a Thumb BL ARM code, or a BLX its own state (mwldarm
    makes a BL a BLX and puts a veneer on a B itself: what is left is a call it could not see as one, such as a BL
    to a data object cast to a function);
  - a Thumb BL lands in a data object (a code buffer, ARM words written at run time, called through a cast: the
    linker sees no function there, so the BL stays a BL and the ARM words run as Thumb; the caller stays ARM);
  - a word holds a Thumb function's address without its T bit, or an ARM function's with it;
  - an ARM function that Thumb code calls returns with a MOV PC (no state change on ARMv5);
  - a function of the ARM list (the targets of the B and BL our code writes into the game's at run time, and the
    code buffers) is Thumb code. A name with a leading '?' may be missing from the build (compiled out).
With the link map (final_link.o.xMAP, beside the ELF) and the sources (--src, the tree above tools/), also:
  - a hook site with room for one B: a function shorter than 8 bytes whose address mods/extra takes. coop_hook's
    ldr pc pair (a Thumb target, or HOOK_B off) overwrites the next function there (26/12: dCc_c::process with no
    lockstep, d_cc_c_start_player_climb lost its first word, the first climb froze). Fails unless the list names
    it with '!' (its hook checked: one B to an ARM target of the list);
  - a thread context's pc set by hand (pc_plus4 = a function, its CPSR ARM: COOP_CR_HOLD_CPSR): the function must
    be ARM code (a Thumb one runs as ARM: an undefined instruction);
  - mods/extra's ARM code (mods/extra builds Thumb: an unbalanced #pragma thumb off turns the rest of a file ARM,
    twice the bytes, and nothing else sees it): each ARM function the list does not name (as required, or with
    '+', ARM by choice: hot code, ITCM, asm; '+' takes a pattern) warns with its size, and their sum past
    --arm-slack bytes (256) fails."""
import bisect, fnmatch, os, re, struct, sys

R_ABS32, R_PC24, R_THM_CALL = 2, 1, 10


class Elf:
    def __init__(self, path):
        d = self.d = open(path, 'rb').read()
        shoff = struct.unpack_from('<I', d, 0x20)[0]
        shent, shnum, shstr = struct.unpack_from('<HHH', d, 0x2E)
        self.sh = [struct.unpack_from('<IIIIIIIIII', d, shoff + i * shent) for i in range(shnum)]
        self.names = [self.s(x[0], self.sh[shstr][4]) for x in self.sh]
        self.syms = []
        for x in self.sh:
            if x[1] == 2:
                st = self.sh[x[6]][4]
                for k in range(x[5] // 16):
                    n, v, sz, info, oth, ndx = struct.unpack_from('<IIIBBH', d, x[4] + k * 16)
                    self.syms.append((self.s(n, st), v, sz, info, ndx))

    def s(self, off, tab):
        e = self.d.index(b'\0', tab + off)
        return self.d[tab + off:e].decode('latin1')

    def relocs(self):
        for i, x in enumerate(self.sh):
            if x[1] != 4: continue
            for k in range(x[5] // 12):
                off, info, add = struct.unpack_from('<IIi', self.d, x[4] + k * 12)
                yield x[7], off, info & 0xFF, info >> 8, add


def blzd(data):
    w0, extra = struct.unpack_from('<II', data, len(data) - 8)
    clen = w0 & 0xFFFFFF; hlen = w0 >> 24
    keep = data[:len(data) - clen]
    comp = data[len(data) - clen: len(data) - hlen][::-1]
    target = clen + extra
    out = bytearray(); i = 0
    while len(out) < target and i < len(comp):
        flags = comp[i]; i += 1
        for _ in range(8):
            if len(out) >= target or i >= len(comp): break
            if flags & 0x80:
                info = comp[i] << 8 | comp[i + 1]; i += 2
                n = (info >> 12) + 3; disp = (info & 0xFFF) + 3
                for _ in range(n): out.append(out[-disp])
            else:
                out.append(comp[i]); i += 1
            flags = (flags << 1) & 0xFF
    return keep + bytes(out[::-1])


def images(rom_path, e, quiet=False):
    """section index -> (base address, bytes)"""
    rom = open(rom_path, 'rb').read()
    off, entry, load, size = struct.unpack_from('<IIII', rom, 0x20)
    img = rom[off:off + size]
    MAGIC = struct.pack('<II', 0xDEC00621, 0x2106C0DE)  # (the SDK's nitro code, big-endian word first)
    k = img.find(MAGIC)
    if k < 0:  # (the module's parameters themselves in the compressed part: the whole static image is)
        img = blzd(img); k = img.find(MAGIC)
        al, al_end, al_start, bss0, bss1, cend = struct.unpack_from('<6I', img, k - 0x1C)
    else:
        al, al_end, al_start, bss0, bss1, cend = struct.unpack_from('<6I', img, k - 0x1C)
        if cend:
            n = cend - load; img = blzd(img[:n]) + img[n:]
            k = img.find(MAGIC); al, al_end, al_start, bss0, bss1, cend = struct.unpack_from('<6I', img, k - 0x1C)
    assert k >= 0, 'no module parameters in the ARM9'
    if not quiet: print('ARM9 %#x, %d bytes; autoloads %#x-%#x from %#x' % (load, len(img), al, al_end, al_start))
    blocks = []; p = al_start - load
    for a in range(al - load, al_end - load, 12):
        addr, sz, bsz = struct.unpack_from('<III', img, a)
        blocks.append((addr, img[p:p + sz])); p += sz
    ovs = overlays(rom); out = {}
    for i, name in enumerate(e.names):
        addr = e.sh[i][3]
        if name == 'ARM9': out[i] = (load, img)
        elif name in ('ITCM', 'DTCM'):
            for ba, b in blocks:
                if ba == addr: out[i] = (ba, b); break
            else: print('no autoload block at %#x for %s: %s' % (addr, name, [(hex(x), len(y)) for x, y in blocks]))
        elif name.startswith('OV') and name[2:].isdigit() and int(name[2:]) in ovs:
            out[i] = ovs[int(name[2:])]
    return out


def overlays(rom):
    """the ROM's own overlays (build/arm9_ov*.bin are not this build's): id -> (address, bytes)"""
    fat, fsz = struct.unpack_from('<II', rom, 0x48)
    off, size = struct.unpack_from('<II', rom, 0x50)
    out = {}
    for k in range(size // 32):
        e = struct.unpack_from('<8I', rom, off + k * 32)
        a, b = struct.unpack_from('<II', rom, fat + e[6] * 8)
        data = rom[a:b]
        if e[7] >> 24 & 1: data = blzd(data[:e[7] & 0xFFFFFF])
        out[e[0]] = (e[1], data)
    return out


CODE = ('.text', '.itcm')  # (the link map's code sections)
MAPLINE = re.compile(r'\s+([0-9A-F]{8}) ([0-9A-F]{8}) (\.\w+)\s+(.*?)\t\((.*?)\)')


def xmap_entries(path):
    """the link map: block ('arm9', 'itcm', 'ov075'...) -> [(address, size, section, name, object, state)], the state
    ('a' 't' 'd', '?') from the object's own mapping symbols at or before the address (a line may come before its
    mapping symbol's)"""
    blocks, cur = {}, None
    for line in open(path, errors='replace'):
        if line.startswith('# .'): cur = line[3:].strip().lower(); continue
        r = MAPLINE.match(line)
        if r and cur: blocks.setdefault(cur, []).append((int(r.group(1), 16), int(r.group(2), 16), r.group(3), r.group(4), r.group(5)))
    out = {}
    for blk, ents in blocks.items():
        maps = {}
        for a, sz, sec, n, o in ents:
            if n in ('$a', '$t', '$d'): maps.setdefault(o, []).append((a, n[1]))
        for m in maps.values(): m.sort()
        for a, sz, sec, n, o in ents:
            if n.startswith('$'): continue
            m = maps.get(o, []); k = bisect.bisect_right(m, (a, '~')) - 1
            out.setdefault(blk, []).append((a, sz, sec, n, o, m[k][1] if k >= 0 else '?'))
    return out


def base_name(n):
    """a map name's function: 'coop_cc_out(dCc_c*, int)' -> 'coop_cc_out', 'dCc_c::process()' -> 'dCc_c::process'"""
    return n.split('(')[0].strip()


def is_mov_pc(w):
    """MOV/MVN pc, <op2> (cond not 15, outside the multiply and extra load/store space)"""
    return (w >> 28) != 15 and (w >> 26) & 3 == 0 and (w >> 12) & 15 == 15 and (w >> 21) & 15 in (13, 15) \
        and (w & 0x0E000090) != 0x00000090


def main():
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument('builddir', nargs='?')
    ap.add_argument('--elf'); ap.add_argument('--rom'); ap.add_argument('--arm-list')
    ap.add_argument('--arm', nargs='*', default=[])
    ap.add_argument('--src', help='the tree with mods/ and include/ (default: the one above tools/)')
    ap.add_argument('--arm-slack', type=int, default=256, help="mods/extra ARM bytes the list does not name, at most")
    a = args = ap.parse_args()  # (a: an address below)
    elf = a.elf or os.path.join(a.builddir, 'final_link.o'); rom = a.rom or os.path.join(a.builddir, 'rom.nds')
    arm_only = list(a.arm); arm_choice, one_b = [], []  # (required ARM; '+' ARM by choice; '!' one-B hook sites)
    if a.arm_list:
        for line in open(a.arm_list, encoding='utf-8'):
            line = line.split('#')[0].strip()
            if line.startswith('+'): arm_choice.append(line[1:].strip())
            elif line.startswith('!'): one_b.append(line[1:].strip())
            elif line: arm_only.append(line)
    e = Elf(elf); img = images(rom, e, quiet=bool(a.elf))
    maps, funcs = {}, {}
    for n, v, sz, info, ndx in e.syms:
        if n in ('$a', '$t', '$d') or n[:3] in ('$a.', '$t.', '$d.'): maps.setdefault(ndx, []).append((v, n[1]))
        elif info & 15 == 2: funcs.setdefault(ndx, {})[v & ~1] = (n, sz)
    for m in maps.values(): m.sort()
    fsorted = {i: sorted(f) for i, f in funcs.items()}
    objs = {}  # (the data objects: a code buffer is one)
    for nm, v, sz, info, ndx in e.syms:
        if info & 15 == 1 and sz > 0 and ndx: objs.setdefault(ndx, []).append((v, v + sz, nm))
    for m in objs.values(): m.sort()

    def obj_at(i, a):
        m = objs.get(i, []); k = bisect.bisect_right(m, (a, 0xFFFFFFFF, '~')) - 1
        return m[k][2] if k >= 0 and m[k][0] <= a < m[k][1] else None

    def state(i, a):
        m = maps.get(i, []); k = bisect.bisect_right(m, (a, '~')) - 1
        return m[k][1] if k >= 0 else '?'

    def fname(i, a):
        ks = fsorted.get(i, []); k = bisect.bisect_right(ks, a) - 1
        if k < 0: return '?'
        n, sz = funcs[i][ks[k]]
        return '%s+%#x' % (n, a - ks[k]) if a < ks[k] + max(sz, 1) else '%s+%#x?' % (n, a - ks[k])

    def word(i, a):
        b = img.get(i)
        if not b or not (b[0] <= a < b[0] + len(b[1]) - 3): return None
        return struct.unpack_from('<I', b[1], a - b[0])[0]

    def half(i, a):
        b = img.get(i)
        if not b or not (b[0] <= a < b[0] + len(b[1]) - 1): return None
        return struct.unpack_from('<H', b[1], a - b[0])[0]

    errs, warns = [], []
    n = dict(arm_b=0, arm_bl=0, arm_blx=0, th_bl=0, th_blx=0, th_bl_data=0, ptr_t=0, ptr_a=0, nobytes=0, mismatch=0)
    thumb_calls_arm = {}
    for sec, a, typ, si, add in e.relocs():
        sn, sv, ssz, sinfo, sndx = e.syms[si]
        if typ not in (R_ABS32, R_PC24, R_THM_CALL): continue
        tv = sv & ~1; ts = state(sndx, tv) if sndx else '?'
        if sinfo & 15 == 1: ts = 'a'  # (a data object, a code buffer: ARM words; not the state of the mapping symbol
        # before it, the code's that ends its block: a Thumb one there made coop_crash_test's ARM BL into its undefined
        # word an error, 27/12)
        who = '%#x %s' % (a, fname(sec, a))
        if typ == R_PC24:
            w = word(sec, a)
            if w is None: n['nobytes'] += 1; continue
            o = w & 0xFFFFFF; o = o - 0x1000000 if o & 0x800000 else o
            t = a + 8 + o * 4 + (((w >> 23) & 2) if w >> 28 == 15 else 0)
            if (w >> 25) & 7 != 5 or t != tv:
                n['mismatch'] += 1
                if n['mismatch'] <= 8: warns.append('bytes do not match: %s %#010x -> %#x, the relocation says %s %#x' % (who, w, t, sn, tv))
                continue
            if w >> 28 == 15:
                n['arm_blx'] += 1
                if ts != 't': errs.append('ARM BLX to %s code: %s -> %s' % (ts, who, sn))
            elif w & 0x01000000:
                n['arm_bl'] += 1
                if ts == 't': errs.append('ARM BL to Thumb code: %s -> %s' % (who, sn))
            else:
                n['arm_b'] += 1
                if ts == 't': errs.append('ARM B to Thumb code: %s -> %s' % (who, sn))
        elif typ == R_THM_CALL:
            h1, h2 = half(sec, a), half(sec, a + 2)
            if h2 is None: n['nobytes'] += 1; continue
            hi_ = h1 & 0x7FF; hi_ = hi_ - 0x800 if hi_ & 0x400 else hi_
            t = a + 4 + (hi_ << 12) + ((h2 & 0x7FF) << 1)
            if h2 >> 11 == 0x1D: t &= ~3
            if h1 >> 11 == 0x1E and h2 >> 11 == 0x1F:  # (before the bytes' check: a BL to a buffer + n as well)
                o = obj_at(sndx, t) if sndx else None
                o = o or obj_at(sec, t)
                if o:
                    n['th_bl_data'] += 1
                    errs.append('Thumb BL into the data object %s (a code buffer called through a cast: the caller '
                                'must stay ARM, HOOKS.md « thumb »): %s' % (o, who))
            if h1 >> 11 != 0x1E or h2 >> 11 not in (0x1F, 0x1D) or t != (tv & ~3 if h2 >> 11 == 0x1D else tv):
                n['mismatch'] += 1
                if n['mismatch'] <= 8: warns.append('bytes do not match: %s %#06x %#06x -> %#x, the relocation says %s %#x' % (who, h1, h2, t, sn, tv))
                continue
            if h2 >> 11 == 0x1D:
                n['th_blx'] += 1
                if ts != 'a': errs.append('Thumb BLX to %s code: %s -> %s' % (ts, who, sn))
                else: thumb_calls_arm[(sndx, tv)] = sn
            else:
                n['th_bl'] += 1
                if ts == 'a': errs.append('Thumb BL to ARM code: %s -> %s' % (who, sn))
        else:
            if not (sinfo & 15 == 2 and sndx): continue  # pointers to functions only
            w = word(sec, a)
            if w is None: n['nobytes'] += 1; continue
            if ts == 't':
                n['ptr_t'] += 1
                if not w & 1: errs.append('a pointer to the Thumb function %s without its T bit: at %s' % (sn, who))
            elif ts == 'a':
                n['ptr_a'] += 1
                if w & 1 and (w & ~1) == tv + (add & ~1): errs.append('a pointer to the ARM function %s with the T bit: at %s' % (sn, who))
    for (i, t), sn in sorted(thumb_calls_arm.items()):
        f = funcs.get(i, {}).get(t)
        if not f: continue
        for a in range(t, t + f[1], 4):
            if state(i, a) != 'a': continue
            w = word(i, a)
            if w is not None and is_mov_pc(w): errs.append('%s, called from Thumb, returns with a MOV PC at %#x (%#010x)' % (sn, a, w))
    movpc = 0
    for i, m in maps.items():
        if i not in img: continue
        b0, b = img[i]; bounds = m + [(b0 + len(b), 'end')]
        for k in range(len(m)):
            if m[k][1] != 'a': continue
            for a in range(max(m[k][0], b0) & ~3, min(bounds[k + 1][0], b0 + len(b)) & ~3, 4):
                w = word(i, a)
                if w is not None and is_mov_pc(w):
                    movpc += 1
                    if movpc <= 20: warns.append('MOV PC in ARM code: %#x %s %#010x' % (a, fname(i, a), w))
    byname = {}
    for nm, v, sz, info, ndx in e.syms:
        if info & 15 == 2: byname.setdefault(nm, []).append((ndx, v & ~1))
    for s in arm_only:
        opt = s.startswith('?'); s = s.lstrip('?')
        hits = [k for k in byname if k == s or k.startswith('_Z%d%s' % (len(s), s))]
        if not hits:
            if not opt: errs.append('ARM list: no function %s (a name with ? may be missing)' % s)
            continue
        for k in hits:
            for ndx, v in byname[k]:
                if state(ndx, v) != 'a': errs.append('%s must stay ARM (tools/arm_only.txt: the target of a B/BL written at run time, a code buffer, a context pc): it is %s code' % (k, state(ndx, v)))
    xm = elf + '.xMAP'
    if os.path.exists(xm):
        extra_checks(e, xm, args, arm_only, arm_choice, one_b, state, errs, warns)
    else:
        warns.append('no link map %s: the hook sites, context pcs and mods/extra ARM code are not checked' % xm)
    print('relocations checked: ARM B %(arm_b)d, ARM BL %(arm_bl)d, ARM BLX %(arm_blx)d, Thumb BL %(th_bl)d, '
          'Thumb BLX %(th_blx)d, Thumb BL into data %(th_bl_data)d; pointers to Thumb functions %(ptr_t)d, to ARM functions %(ptr_a)d; no bytes %(nobytes)d; bytes not matching the relocation %(mismatch)d' % n)
    print('ARM functions called from Thumb: %d; MOV PC in ARM code: %d; --arm symbols: %d' % (len(thumb_calls_arm), movpc, len(arm_only)))
    for w in warns: print('warn:', w)
    for x in errs: print('ERROR:', x)
    print('RESULT %s (%d errors)' % ('FAIL' if errs else 'ok', len(errs)))
    return 1 if errs else 0


def extra_checks(e, xm, a, arm_only, arm_choice, one_b, state, errs, warns):
    """the three checks the link map and the sources make (the docstring's last three)"""
    src = a.src or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    xdir = os.path.join(src, 'mods', 'extra')
    if not os.path.isdir(xdir):
        warns.append('no %s: the hook sites, context pcs and mods/extra ARM code are not checked' % xdir); return
    extra = {f[:-4] + '.o' for f in os.listdir(xdir) if f.endswith('.cpp')}
    ents = xmap_entries(xm)
    spans = {blk: sorted((x[0], x[0] + x[1], x[4]) for x in v if x[1] > 0) for blk, v in ents.items()}

    def obj_at(blk, addr):
        m = spans.get(blk, []); k = bisect.bisect_right(m, (addr, 0xFFFFFFFF, '~')) - 1
        for j in range(k, max(k - 8, -1), -1):  # (a function and the names inside it: the innermost that holds it)
            if m[j][0] <= addr < m[j][1]: return m[j][2]
        return None
    # 1. one-word hook sites
    small = {}
    for blk, v in ents.items():
        for addr, sz, sec, n, o, st in v:
            if sec in CODE and 0 < sz < 8 and o not in extra: small[(blk, addr)] = (base_name(n), sz, o)
    sites = {}
    for sec, addr, typ, si, add in e.relocs():
        if typ != R_ABS32: continue
        sn, sv, ssz, sinfo, sndx = e.syms[si]
        if not (sinfo & 15 == 2 and sndx): continue
        t = small.get((e.names[sndx].lower(), sv & ~1))
        if t and obj_at(e.names[sec].lower(), addr) in extra: sites.setdefault(t, set()).add(obj_at(e.names[sec].lower(), addr))
    listed = 0
    for (nm, sz, o), by in sorted(sites.items()):
        if any(fnmatch.fnmatchcase(nm, p) for p in one_b): listed += 1; continue
        errs.append('%s (%s) is %d bytes and %s takes its address: a hook there has room for one B only (coop_hook\'s '
                    'ldr pc pair overwrites the next function): make its hook one B to an ARM target of the list, then '
                    'name it with ! in tools/arm_only.txt' % (nm, o, sz, ', '.join(sorted(by))))
    # 2. thread contexts' pc
    pcs = {}
    for top in ('mods', 'include'):
        for dp, dn, fn in os.walk(os.path.join(src, top)):
            for f in fn:
                if not f.endswith(('.cpp', '.inc', '.h', '.c')): continue
                for k, line in enumerate(open(os.path.join(dp, f), encoding='utf-8', errors='replace')):
                    r = re.search(r'pc_plus4\s*=\s*\(\s*u32\s*\)\s*(?:\(\s*void\s*\*\s*\)\s*)?&?\s*([A-Za-z_]\w*)', line)
                    if r: pcs.setdefault(r.group(1), []).append('%s:%d' % (os.path.relpath(os.path.join(dp, f), src), k + 1))
    byname = {}
    for nm, v, sz, info, ndx in e.syms:
        if info & 15 == 2: byname.setdefault(nm, []).append((ndx, v & ~1))
    for f, where in sorted(pcs.items()):
        if any(f == x.lstrip('?') for x in arm_only): continue  # (the ARM list's own check above)
        hits = [k for k in byname if k == f or k.startswith('_Z%d%s' % (len(f), f))]
        for k in hits:
            for ndx, v in byname[k]:
                if state(ndx, v) != 'a':
                    errs.append('%s is a thread context\'s pc (%s, its CPSR ARM): it is %s code; it must stay ARM '
                                '(#pragma thumb off, and tools/arm_only.txt)' % (k, ', '.join(where), state(ndx, v)))
    # 3. mods/extra's ARM code
    def named(nm):
        return any(nm == s.lstrip('?') for s in arm_only) or any(fnmatch.fnmatchcase(nm, p) for p in arm_choice)
    arm = [(sz, base_name(n), o, blk, addr) for blk, v in ents.items() for addr, sz, sec, n, o, st in v
           if sec in CODE and st == 'a' and o in extra and sz > 0]
    loose = sorted((x for x in arm if not named(x[1])), reverse=True)
    nb = sum(x[0] for x in loose)
    for sz, nm, o, blk, addr in loose:
        warns.append('mods/extra ARM code the list does not name: %s (%s, %s %#x, %d bytes)' % (nm, o, blk, addr, sz))
    if nb > a.arm_slack:
        errs.append('%d bytes of mods/extra ARM code the list does not name (past --arm-slack %d: an unbalanced '
                    '#pragma thumb off? or name it in tools/arm_only.txt, + for ARM by choice)' % (nb, a.arm_slack))
    print('one-word hook sites: %d (%d named with !); context pcs: %d; mods/extra ARM code: %d functions, %d bytes '
          '(%d of them, %d bytes, not named)' % (len(sites), listed, len(pcs), len(arm), sum(x[0] for x in arm),
                                                 len(loose), nb))


if __name__ == '__main__':
    sys.exit(main())
