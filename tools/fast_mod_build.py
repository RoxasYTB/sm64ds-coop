#!/usr/bin/env python3
"""The co-op ROM on the readable decomp's relocatable build.

Run inside the decomp checkout (build.sh copies our files there first). The decomp
links by position (`build.sh mod`: every ROM symbol is defined by the object that
holds it, overlays at retail + D), so the co-op only swaps objects:

1. stock: the decomp's own `build.sh mod` once per decomp state (its objects, gap
   objects and build/retail-ref/reloc.lcf; skipped while build/coop/stock.txt matches);
2. compile the changed mods/*.cpp and mods/extra/*.cpp (wibo, as before);
3. fit: mods/<stem>.cpp is the co-op's version of the unit whose file is <stem>.c/.cpp:
   cut by name like the decomp's `mod --opt` objects (trim.fit_relaxed), keeping our
   own code and data too; mods/extra/*.o are new objects, linked whole;
4. lcf: the stock relocatable lcf with the extra objects inside main
   (coopx_final), the hot code moved into the ITCM (ITCM_OBJS, ITCM_EVICT) and the
   dead retail objects left out (config/coop-drop.txt);
5. the decomp's modbuild steps: a link with the overlays chained, the overlays placed
   at retail + D, the final link and its checks, then dsd rom config / rom build with
   config/coop-rom-blank.txt's files emptied.

Outputs: build/sm64ds-mod.nds, build/final_link.o(.xMAP) (the lab's symbols),
build/coop/ (the intermediate links, the fitted objects, report.json).
"""
import hashlib
import io
import json
import os
import pathlib
import re
import shutil
import struct
import subprocess
import sys
import time

from elftools.elf.elffile import ELFFile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import elf_fast  # noqa: E402  (pyelftools, same results, struct-based)

if os.environ.get("COOP_ELF_FAST", "1") == "1":
    elf_fast.install()

REPO = pathlib.Path(__file__).resolve().parent.parent       # the decomp checkout
BUILD = REPO / "build"
COOP = BUILD / "coop"
DSD = REPO / "tools" / "bin" / "dsd.exe"
MW = REPO / "tools" / "mwccarm"
CC = MW / "2004" / "b56" / "mwccarm.exe"
INCLUDE = REPO / "include"
ROM_OUT = BUILD / "sm64ds-mod.nds"
for sub in ("build", "modbuild", "readable"):
    sys.path.insert(0, str(REPO / "tools" / sub))

CFLAGS = (
    "-O4,p -enum int -lang c++ -char signed -interworking "
    "-proc arm946e -gccext,on -msgstyle gcc -Cpp_exceptions off"
).split()


def rom_rtti_symbols():
    out = set()
    for f in sorted((REPO / "config" / "rom").glob("*/labels.txt")):
        for line in f.read_text(encoding="utf-8").splitlines():
            parts = line.split()
            if parts and parts[0].startswith(("_ZTI", "_ZTS")):
                out.add(parts[0])
    return out


# mods/extra objects: vague-linkage copies of what the ROM already holds
DUP_RTTI = rom_rtti_symbols() | {
    "_ZN13ModelFileRefBD2Ev", "_ZN13ModelFileRefBC2Ej", "_ZN17TexPatternFileRefD2Ev", "_ZN17TexPatternFileRefC2Ej",
    "_ZN16AnimationFileRefD2Ev", "_ZN16AnimationFileRefC2Ej", "_ZN13ModelFileRefAD2Ev", "_ZN13ModelFileRefAC2Ej",
    "_ZN16CollisionFileRefD2Ev", "_ZN16CollisionFileRefC2Ej", "_ZN13SharedFileRefD1Ev", "_ZN13SharedFileRefC1Ej",
    "_ZN6FxVec3D1Ev",
    "_ZN10dScEntry_c6icon_cC2Ev",
    "_ZN15SpriteAnimationC2Ev",
    "_ZN8dScene_cD2Ev",
    "_ZN7dBase_cD2Ev",
    "_ZN7daPly_cC2Ev",
    "_ZN7daPly_cD2Ev",
    "_ZN7daPly_c10BodyModelsD1Ev",
    "_ZN16blend_color_rampC2Ev",
    "_ZN8daCoin_cD2Ev",
    "_ZN10dBgActor_cC1Ev",
    "_ZTV10dBgActor_c",
    "_ZTV5dCc_c",
}


def launcher():
    return os.environ.get("MWCCARM_LAUNCHER", "").split()


_T0 = time.time()


def log(msg):
    print(f"      [{time.time() - _T0:6.1f}s] {msg}", flush=True)


def start(cmd, what):
    """run() in the background: finish(start(...)) == run(...). Output goes to
    temporary files (a full pipe would stall a job nobody reads yet)."""
    import tempfile
    log(what)
    env = dict(os.environ, LM_LICENSE_FILE=str(MW / "license.dat"))
    out, err = tempfile.TemporaryFile("w+"), tempfile.TemporaryFile("w+")
    p = subprocess.Popen(cmd, cwd=REPO, env=env, stdout=out, stderr=err, text=True)
    p.coop_out = (out, err)
    return what, p


def finish(job):
    what, p = job
    p.wait()
    texts = []
    for f in p.coop_out:
        f.seek(0)
        texts.append(f.read())
        f.close()
    return _checked(subprocess.CompletedProcess(p.args, p.returncode, *texts), what)


def run(cmd, what):
    log(what)
    env = dict(os.environ, LM_LICENSE_FILE=str(MW / "license.dat"))
    r = subprocess.run(cmd, cwd=REPO, env=env, capture_output=True, text=True)
    return _checked(r, what)


def _checked(r, what):
    if r.returncode != 0:
        print(f"!! {what} failed (exit {r.returncode})")
        if r.stdout:
            print(r.stdout[-6000:])
        if r.stderr:
            print(r.stderr[-6000:])
        sys.exit(r.returncode or 1)
    if "mwldarm" in what and "(.itcm) in file" in (r.stdout or "") + (r.stderr or ""):  # placed nowhere
        print(f"!! {what}: an input section is referenced but not placed by the lcf")
        print(r.stdout, r.stderr)
        sys.exit(1)
    return r


# ---- 1. the decomp's stock relocatable build ------------------------------------------

def stock_key():
    """The decomp state the stock build depends on: its commit and its own changes
    (our files under mods/, include/coop*.h and tools/ are not part of it)."""
    head = subprocess.run(["git", "-C", str(REPO), "rev-parse", "HEAD"], capture_output=True,
                          text=True).stdout.strip()
    diff = subprocess.run(["git", "-C", str(REPO), "diff", "HEAD", "--", "src", "include", "config"],
                          capture_output=True, text=True).stdout
    return f"{head} {hashlib.sha1(diff.encode()).hexdigest()}"


def ensure_stock():
    key, stamp = stock_key(), COOP / "stock.txt"
    need = [BUILD / "retail-ref" / "reloc.lcf", BUILD / "objects.txt", BUILD / "obj"]
    if stamp.is_file() and stamp.read_text().strip() == key and all(p.exists() for p in need):
        return
    log("stock: the decomp's build.sh mod (its objects and relocatable lcf)")
    shutil.rmtree(BUILD / "retail-ref", ignore_errors=True)
    r = subprocess.run(["bash", "build.sh", "mod"], cwd=REPO, capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-6000:], r.stderr[-3000:])
        sys.exit("!! the decomp's stock build failed")
    COOP.mkdir(parents=True, exist_ok=True)
    stamp.write_text(key + "\n")


# ---- 2. compile ---------------------------------------------------------------------

def extra_flags():
    """mods/extra's flags: Thumb (lot 2t, HOOKS.md « thumb »), about a third less code than ARM; mods/*.cpp stay
    ARM. COOP_XARM=1 builds mods/extra in ARM (to compare), COOP_XOPT replaces its -O4 option, COOP_XFLAGS adds
    flags. tools/brcheck.py checks the linked build's ARM/Thumb branches."""
    f = [os.environ.get("COOP_XOPT", "-O4,s") if x == "-O4,p" else x for x in CFLAGS]
    if os.environ.get("COOP_XARM", "") != "1":
        f.append("-thumb")
    return f + os.environ.get("COOP_XFLAGS", "").split()


def compile_mods(force):
    coop_h = INCLUDE / "coop.h"
    hdr_mtime = max((p.stat().st_mtime for p in (coop_h, INCLUDE / "coop_rt.h", INCLUDE / "coop_names.h", INCLUDE / "coop_world.h") if p.is_file()), default=0.0)
    srcs = sorted((REPO / "mods").glob("*.cpp")) + sorted((REPO / "mods" / "extra").glob("*.cpp"))
    (BUILD / "mods" / "extra").mkdir(parents=True, exist_ok=True)
    print(f"[1/5] {len(srcs)} mod source(s)")
    xflags = extra_flags(); xstamp = BUILD / "mods" / "extra" / "flags.txt"  # (other flags: mods/extra again)
    xnew = not xstamp.is_file() or xstamp.read_text() != " ".join(xflags)
    todo = []
    for src in srcs:
        obj = BUILD / "mods" / src.relative_to(REPO / "mods").with_suffix(".o")
        # (a source's parts, mods/extra/<stem>/*.inc, are in its translation unit)
        parts = [p.stat().st_mtime for p in sorted((src.parent / src.stem).glob("*.inc"))]
        if force or (xnew and src.parent.name == "extra") or not obj.is_file() or \
                max(src.stat().st_mtime, hdr_mtime, *parts) > obj.stat().st_mtime:
            todo.append((src, obj))
    jobs, n = [], max(1, int(os.environ.get("COOP_JOBS", "3")))
    for src, obj in todo:
        while sum(p.poll() is None for _, p in jobs) >= n:
            time.sleep(0.02)
        own = ["-i", str(src.parent)] if (src.parent / src.stem).is_dir() else []  # (its parts, after include/)
        flags = xflags if src.parent.name == "extra" else CFLAGS
        jobs.append(start([*launcher(), str(CC), *flags, "-i", str(INCLUDE), *own, "-c", str(src), "-o", str(obj)],
                          f"mwccarm {src.relative_to(REPO)}"))
    for job in jobs:
        finish(job)
    xstamp.write_text(" ".join(xflags))
    # objects of sources that are gone
    for obj in sorted((BUILD / "mods").rglob("*.o")):
        rel = obj.relative_to(BUILD / "mods").with_suffix(".cpp")
        if not (REPO / "mods" / rel).is_file():
            obj.unlink()
    return srcs


def strip_dup_rtti(obj_path):
    raw = bytearray(obj_path.read_bytes())
    elf = ELFFile(io.BytesIO(raw))
    symtab = elf.get_section_by_name(".symtab")
    if symtab is None:
        return False
    e_shoff, e_shentsize = elf.header["e_shoff"], elf.header["e_shentsize"]
    sym_off, sym_ent = symtab["sh_offset"], symtab["sh_entsize"]
    drop_shndx, changed = set(), False
    for idx, sym in enumerate(symtab.iter_symbols()):
        sh = sym["st_shndx"]
        if isinstance(sh, int) and sym.name in DUP_RTTI:
            drop_shndx.add(sh)
            off = sym_off + idx * sym_ent
            struct.pack_into("<I", raw, off + 4, 0)
            struct.pack_into("<I", raw, off + 8, 0)
            struct.pack_into("<H", raw, off + 14, 0)
            changed = True
    if changed:
        for si, sec in enumerate(elf.iter_sections()):
            if si in drop_shndx or (sec["sh_type"] in ("SHT_REL", "SHT_RELA") and sec["sh_info"] in drop_shndx):
                struct.pack_into("<I", raw, e_shoff + si * e_shentsize + 20, 0)
        obj_path.write_bytes(raw)
    return changed


def rom_vtable_at_point(name):
    """A vtable the ROM holds at its address point (a dsd gap object's: its header, 0 and the _ZTI, labelled apart):
    the word at its label is its first slot, a pointer the ROM relocates (a header's first word is a plain offset)."""
    import layout
    return any(layout.relocs(m).get(s.addr) is not None for m, s in layout.all_symbol_names().get(name, ()))


def defined_vtables(data):
    """The vtables an object defines (its _ZTV names in a section of its own): our compiler's, each its 8 bytes of
    header at its symbol, its address point (the vptr) at +8."""
    elf = ELFFile(io.BytesIO(data))
    symtab = elf.get_section_by_name(".symtab")
    if symtab is None:
        return set()
    return {s.name for s in symtab.iter_symbols() if s.name.startswith("_ZTV") and s["st_shndx"] != "SHN_UNDEF"}


def extra_vtables(obj_path, ours):
    """mods/extra has no stock object to learn from: its references to a vtable the ROM holds at its address point
    (rom_vtable_at_point) take our compiler's 8 bytes of header off here, as coop_fit's do (WP-B4 73cfd8b; B4, in
    coop_error.o: CoopErCallback's typeinfo vptr, and its base's vptr while `CoopErCallback cb` is built). Runs
    after strip_dup_rtti: a dropped duplicate's relocations are empty. In place, like strip_dup_rtti (the object
    is kept until its source changes). Returns {name: references moved}.
    ours: {name: the object} for the vtables one of our own objects defines and the link keeps (fit_mods): the ROM's
    stock table is not the one linked then, ours is, its header at its symbol: its +8 stays (the coordinator 29/12:
    player_states.cpp's _ZTV7daPly_c, whose +8 in coop_native.o went to +0, the first fix of x145 wrong for it).
    One at +0 there was moved by a build before this rule, its object kept since: its +8 back. Both in the log."""
    raw = bytearray(obj_path.read_bytes())
    elf = ELFFile(io.BytesIO(raw))
    symtab = elf.get_section_by_name(".symtab")
    if symtab is None:
        return {}
    point, moved, kept, back = {}, {}, {}, {}
    for sec in elf.iter_sections():
        if sec["sh_type"] not in ("SHT_REL", "SHT_RELA") or not sec["sh_size"]:
            continue
        ent = sec["sh_entsize"] or (12 if sec["sh_type"] == "SHT_RELA" else 8)
        for off in range(sec["sh_offset"], sec["sh_offset"] + sec["sh_size"], ent):
            r_offset, r_info = struct.unpack_from("<II", raw, off)
            if r_info & 0xff != 2:  # R_ARM_ABS32
                continue
            sym = symtab.get_symbol(r_info >> 8)
            if not sym.name.startswith("_ZTV") or sym["st_shndx"] != "SHN_UNDEF":
                continue
            if sec["sh_type"] == "SHT_REL":
                sys.exit(f"!! {obj_path.name}: a REL relocation to {sym.name} (extra_vtables reads RELA addends only)")
            addend = struct.unpack_from("<i", raw, off + 8)[0]
            if sym.name in ours:
                if addend == 0:
                    struct.pack_into("<i", raw, off + 8, 8)
                    back[sym.name] = back.get(sym.name, 0) + 1
                elif addend == 8:
                    kept[sym.name] = kept.get(sym.name, 0) + 1
                continue
            if addend < 8:
                continue
            if sym.name not in point:
                point[sym.name] = rom_vtable_at_point(sym.name)
            if not point[sym.name]:
                continue
            if addend != 8:  # (the object stays between builds: only our +8 moves, to +0, so twice is once)
                sys.exit(f"!! {obj_path.name}: {sym.name}{addend:+#x} refers into the slots of a vtable the ROM holds "
                         f"at its address point (extra_vtables moves the vptr, +0x8, only)")
            if os.environ.get("COOP_ZTV_LOG"):  # (each one moved, for a look)
                log(f"ztv {obj_path.name} {elf.get_section(sec['sh_info']).name}+{r_offset:#x} "
                    f"{sym.name}{addend:+#x} -> {addend - 8:+#x}")
            struct.pack_into("<i", raw, off + 8, addend - 8)
            moved[sym.name] = moved.get(sym.name, 0) + 1
    for name, k in sorted(kept.items()):
        log(f"{obj_path.name}: {k} reference(s) to {name}+0x8 kept (defined by our {ours[name]}, its header at its symbol)")
    for name, k in sorted(back.items()):
        log(f"{obj_path.name}: {k} reference(s) to {name}+0x0 back to +0x8 (defined by our {ours[name]}; moved by a build "
            f"before)")
    if moved or back:
        obj_path.write_bytes(raw)
    return moved


def check_itcm_obj(obj_path):
    """#pragma section ITCM may hold functions only: a variable inside the
    begin/end lands in .itcm/.itcm.bss, which the lcf does not zero or keep."""
    with open(obj_path, "rb") as f:
        elf = ELFFile(f)
        secs = list(elf.iter_sections())
        itcm = {i for i, s in enumerate(secs) if s.name == ".itcm"}
        if any(s.name == ".itcm.bss" and s["sh_size"] for s in secs):
            sys.exit(f"!! {obj_path.name}: variable(s) in .itcm.bss (move them outside #pragma section ITCM)")
        for sym in elf.get_section_by_name(".symtab").iter_symbols():
            if sym["st_shndx"] in itcm and sym["st_info"]["type"] == "STT_OBJECT":
                sys.exit(f"!! {obj_path.name}: data {sym.name} in .itcm (move it outside #pragma section ITCM)")


# ---- 3. fit -------------------------------------------------------------------------

def unit_for(stem):
    import layout
    hits = [u for u in layout.units() if pathlib.PurePosixPath(u.path).stem == stem]
    if len(hits) != 1:
        sys.exit(f"!! mods/{stem}.cpp: {len(hits)} decomp unit(s) named {stem}.c/.cpp")
    return hits[0]


def base_structor(name):
    """A base-object constructor or destructor (C2, D2: Itanium's _ZN<len><name>...C2E<args>, ...D2Ev), read
    component by component through the names' lengths: a name with "C2E" inside it is not one."""
    if not name.startswith("_ZN"):
        return False
    i = 5 if name.startswith("_ZNSt") else 3    # (std::)
    while i < len(name) and name[i].isdigit():
        j = i
        while j < len(name) and name[j].isdigit():
            j += 1
        i = j + int(name[i:j])
    return i > 5 and (name.startswith("C2E", i) or name[i:] == "D2Ev")


def coop_fit(raw, unit):
    """trim.fit_relaxed (the decomp's cut by name of an object compiled differently from
    the stock one), keeping our own code and data too, in the object's order: what
    the padded link took whole, less the copies of other units' symbols. Returns
    (bytes, the section kinds kept, the stock names it does not define)."""
    import elf
    import layout
    import trim
    stock = elf.Object.read((BUILD / "obj" / unit.path).with_suffix(".o").read_bytes())
    ztv_before = {id(r): (r.symbol.name, r.addend) for _, (_, _, rows) in stock.relocs.items() for r in rows
                  if r.type == trim.R_ARM_ABS32 and r.symbol is not None and r.symbol.name.startswith("_ZTV")}
    sfit = trim.Fit(stock, unit).run()
    sfit.unknown_names, sfit.bound = set(), {}
    trim.apply(stock, sfit)
    # the vtables the ROM holds at their address point (a gap object's, no header): trim.apply took the 8 bytes of
    # our compiler's header off the stock's references to them; ours need the same (WP-B4: Chief Chilly's vptr 8 bytes
    # on, his create slot read after_init_resources, he was never created and level 49 never began)
    ztv_point = {ztv_before[id(r)][0] for _, (_, _, rows) in stock.relocs.items() for r in rows
                 if id(r) in ztv_before and r.addend == ztv_before[id(r)][1] - 8}
    ztv_stock = {}  # each vtable the stock refers to: its references' addends, trimmed (the check below)
    for _, (_, _, rows) in stock.relocs.items():
        for r in rows:
            if id(r) in ztv_before:
                ztv_stock.setdefault(ztv_before[id(r)][0], set()).add(r.addend)
    ztv_moved, ztv_bad = {}, []
    where = {}
    for sym in stock.symbols:
        if sym.defined and sym.section is not None and sym.section.alloc and sym.name and \
                not trim.is_compiler_local(sym.name):
            where.setdefault(sym.name, (sfit.place[id(sym.section)] + sym.value, sym.section.name, sym))
    rom_names = layout.all_symbol_names()
    obj = elf.Object.read(raw)
    key, kind = {}, {}
    ranges = list(unit.ranges)

    def range_for(sec):
        if sec.name in unit.ranges:       # .init, .ctor (the static initializer's entry), ...
            return sec.name
        fam = trim.section_family(sec)
        return next((x for x in ranges if x.startswith(fam)), None) or \
            next((x for x in ranges if fam in (".data", ".rodata") and x.startswith((".data", ".rodata"))), None) \
            or fam
    for sec in obj.sections:
        if not sec.alloc or not sec.size:
            continue
        hits = [where[s.name] for s in trim.first_name(obj, sec) if s.name in where and s.defined]
        if hits:
            addr, k, _ = min(hits, key=lambda h: h[0])
            key[id(sec)], kind[id(sec)] = (addr, 0), k
    # ours: every other section too, as the whole object went in before, but for
    # the copies of what other units hold (vague linkage, DUP_RTTI's structor
    # variants): those names bind to the ROM's own
    for sec in obj.sections:
        if not sec.alloc or not sec.size or id(sec) in key or sec.name.startswith(".itcm"):
            continue
        names = [s for s in trim.first_name(obj, sec) if s.defined and not trim.is_compiler_local(s.name)]
        if any(s.name in DUP_RTTI or (s.name in rom_names and s.name not in where) for s in names):
            continue
        # a base-object structor (C2, D2) that the stock unit does not hold either (the retail calls C1, D1): no
        # root, kept below only if something kept calls it (WP-B4: in OV073, dead D2 copies grew chief_chilly and
        # chilly_arena_ice by 200 bytes, every retail address after them moved, and level 49 never started)
        if names and all(base_structor(s.name) and s.name not in where for s in names):
            continue
        key[id(sec)], kind[id(sec)] = (0xFFFFFFFF, sec.index), range_for(sec)
    queue = [sec for sec in obj.sections if id(sec) in key]
    while queue:
        sec = queue.pop(0)
        rows = obj.relocs.get(sec, (0, 0, []))[2]
        for n, r in enumerate(rows):
            t = r.symbol.section if r.symbol is not None else None
            if t is None or not t.alloc or id(t) in key or not t.size:
                continue
            if r.symbol.name and not trim.is_compiler_local(r.symbol.name) and r.symbol.bind != elf.STB_LOCAL \
                    and rom_names.get(r.symbol.name) and r.symbol.name not in where:
                continue
            key[id(t)], kind[id(t)] = (key[id(sec)][0], key[id(sec)][1] + 1 + n), range_for(t)
            queue.append(t)
    kept = [s for s in obj.sections if s.alloc and id(s) in key]
    kept_ids = {id(s) for s in kept}
    for s in kept:
        s.name = kind[id(s)]
    kept.sort(key=lambda s: s.index)      # the object's own order (the whole object's, before)
    obj.sections = [s for s in obj.sections if not s.alloc] + kept
    imports = {s.name: s for s in obj.symbols if not s.defined and s.name}
    for sec in list(obj.relocs):
        if id(sec) not in kept_ids:
            del obj.relocs[sec]
            continue
        for r in obj.relocs[sec][2]:
            sym = r.symbol
            if sym.section is not None and id(sym.section) in kept_ids:
                continue
            name = sfit.bound.get(sym.name, sym.name)
            if not name or trim.is_compiler_local(name):
                raise trim.FitError(f"{unit.path}: {sec.name}+{r.offset:#x} refers to a dropped local")
            if name not in imports:
                imports[name] = elf.Symbol(name, 0, 0, elf.STB_GLOBAL, elf.STT_NOTYPE, 0, None, elf.SHN_UNDEF)
            r.symbol = imports[name]
            if r.type == trim.R_ARM_ABS32 and name in ztv_point and r.addend >= 8:
                if os.environ.get("COOP_ZTV_LOG"):  # (each one moved, for a look)
                    log(f"ztv {unit.path} {sec.name}+{r.offset:#x} {name}{r.addend:+#x} -> {r.addend - 8:+#x}")
                r.addend -= 8
                ztv_moved[name] = ztv_moved.get(name, 0) + 1
            if r.type == trim.R_ARM_ABS32 and name.startswith("_ZTV"):
                # (the check) a vtable the ROM holds at its address point: ours must refer to it as the stock does,
                # trimmed; one the stock never refers to cannot be checked here (no stock reference to learn from):
                # stop if the ROM holds it at its address point (its first word a relocation: no header there)
                if name in ztv_point and r.addend not in ztv_stock[name]:
                    ztv_bad.append(f"{name}{r.addend:+#x} (the stock: {', '.join(f'{a:+#x}' for a in sorted(ztv_stock[name]))})")
                elif name not in ztv_stock and r.addend >= 8 and rom_vtable_at_point(name):
                    ztv_bad.append(f"{name}{r.addend:+#x} (held by the ROM at its address point, never referred to by the stock unit)")
    if ztv_bad:
        sys.exit(f"!! coop_fit {unit.path}: a reference to a vtable the ROM holds without its header, off the stock's "
                 f"(its vptr would be 8 bytes on, WP-B4 73cfd8b): " + "; ".join(ztv_bad))
    if ztv_moved:
        log(f"coop_fit {unit.path}: {sum(ztv_moved.values())} vtable reference(s) to the address point ("
            + ", ".join(f"{n} x{k}" for n, k in sorted(ztv_moved.items())) + ")")
    syms = [s for s in obj.symbols if s.section is None or not s.section.alloc or id(s.section) in kept_ids]
    syms = [s for s in syms if s.defined or s is imports.get(s.name)]
    defined = {s.name for s in syms if s.defined and s.name}
    syms += [s for n, s in imports.items() if s not in syms and n not in defined]
    by_first = {}
    for sec in kept:
        for s in trim.first_name(obj, sec):
            if s.name in where:
                by_first.setdefault(id(where[s.name][2].section), (sec, where[s.name][2].value - s.value))
    published = 0
    for name, (addr, k, ssym) in where.items():
        if name in defined:
            continue
        hit = by_first.get(id(ssym.section))
        if hit is None or hit[0].size != ssym.section.size:
            continue
        typ = ssym.type if ssym.type in (elf.STT_FUNC, elf.STT_OBJECT) else elf.STT_NOTYPE
        syms.append(elf.Symbol(name, ssym.value - hit[1], 0, elf.STB_GLOBAL, typ, 0, hit[0], 1))
        defined.add(name)
        published += 1
    local_def = {s.name: s for s in syms if s.defined and s.name}
    for sec in kept:
        for r in obj.relocs.get(sec, (0, 0, []))[2]:
            if not r.symbol.defined and r.symbol.name in local_def:
                r.symbol = local_def[r.symbol.name]
    obj.symbols = [s for s in syms if s.defined or s.name not in defined]
    # the names the unit's stock object defined and ours does not: the link resolves
    # them nowhere else (a retail function the co-op dropped must have no caller left)
    missing = sorted(n for n in where if n not in defined and not trim.is_compiler_local(n))
    return obj.write(), {kind[id(s)] for s in kept}, missing


def fit_mods(srcs):
    print("[2/5] fit")
    import layout
    fitted, extra_secs = {}, {}
    # (the coordinator 29/12) the units first, then mods/extra: the vtables our units define and the link keeps (in
    # the unit's object and in its fit: not a copy the fit drops for the ROM's own) known to extra_vtables
    extras, ours = [], {}
    for src in srcs:
        obj = BUILD / "mods" / src.relative_to(REPO / "mods").with_suffix(".o")
        check_itcm_obj(obj)
        if src.parent.name == "extra":
            if strip_dup_rtti(obj):
                log(f"stripped duplicate ancestor RTTI in {obj.name}")
            extras.append(obj)
            continue
        unit = unit_for(src.stem)
        out = (COOP / "src" / unit.path).with_suffix(".o")
        out.parent.mkdir(parents=True, exist_ok=True)
        raw = obj.read_bytes()
        data, kinds, missing = coop_fit(raw, unit)
        out.write_bytes(data)
        for name in defined_vtables(raw) & defined_vtables(data):
            ours.setdefault(name, obj.name)
        fitted[unit.path] = out
        new_kinds = sorted(k for k in kinds if k not in unit.ranges)
        if new_kinds:
            extra_secs[out.name] = (unit.module, new_kinds)
        log(f"{src.name} -> {unit.path} ({unit.module})"
            + (f", new sections {new_kinds}" if new_kinds else "")
            + (f", {len(missing)} stock name(s) not defined: {missing[:4]}" if missing else ""))
    # (an extra object's own vtables are its own classes', none the ROM holds: extra_vtables never moves them)
    for obj in extras:
        moved = extra_vtables(obj, ours)
        if moved:
            log(f"{obj.name}: {sum(moved.values())} vtable reference(s) to the address point ("
                + ", ".join(f"{n} x{k}" for n, k in sorted(moved.items())) + ")")
    return fitted, extra_secs


# ---- 4. objects and lcf -------------------------------------------------------------

COOPX_SECS = (".text", ".rodata", ".data", ".bss", ".itcm")
ITCM_END = 0x02000000
ITCM_SLACK = 0x200  # OSi_ExceptionHandler's stack grows down from 0x02000000
# Hot code in the ARM9 ITCM (0x01ff8000..0x02000000, zero wait state, never
# misses). The stock retail order is kept elsewhere.
# Appended AFTER the retail ITCM objects (less ITCM_EVICT: the ones left move
# down; the boot code reads OS_IrqHandler and ITCM_TEXT_START as link symbols). Whole
# .text contributions of ARM9 static objects; mods/extra code goes in with
# #pragma section ITCM. Room: the build prints "itcm free N bytes (M usable)".
ITCM_OBJS = (
    # small math, called by most actors every frame
    "vector3_distance.o", "vector3_distance_xz.o",
    "vector3_difference.o", "vector3_yaw_offset.o", "msl_square_root.o",
    "os_irq_enable.o",
    # per-actor view test (BeforeBehavior/coop_sync_cull, shadows) and matrices
    "view_culling.o", "fx_matrix43.o",
    # in the room ITCM_EVICT gives: helpers most actors call every frame (approach /
    # turn, model matrices, FX_Div & co: atan2 above calls FX_Div), the per-bone
    # matrix loads of the model draw, the BCA channel sampling (every bone of every
    # animated model, at Behavior and again at Render)
    "fx_coprocessor.o",
    "gx_3d_immediate.o", "gx_fifo_send.o", "bone_anim_sample.o",
    # (2026-12-10: approach_angle, Matrix4x3, atan2, OS_Message and the small Vec3/angle
    # helpers went back to main RAM: least I-cache misses per byte in a 4P session; their
    # room went to the moving-mesh collision, the ground-probe memo, shadows, bones)
    # in the room the soft-float eviction gives (ITCM_EVICT): the static objects with the
    # most I-cache misses per byte in a 4-player session (lab LAB_CACHE profile, line
    # fills by code word): collision checkers, the memory copies, small helpers
    "terrain_query.o", "terrain_query_ray.o", "geometry_sphere.o", "terrain_query_ground.o", "countdown_u8.o",
    "countdown_u16.o", "level_part_lookup.o", "area_to_course.o", "cp_state_save.o",
    "mi_memory_ops.o", "os_cp15_cache.o",
)
# Retail ITCM objects sent to main RAM (final link only; the reference link keeps
# them in place): the soft-double routines, called by printf's %f (float2str,
# __num2dec, frexp, ldexp) and nothing per frame; no overlay calls them. Everything
# after them in ITCM moves down: fix_boot_words patches _start's raw IRQ handler
# address and CARDi_IsInTcm's ITCM start (&_dadd).
ITCM_EVICT = ("softfp_double_add.o", "int64_from_double.o", "softfp_double_multiply.o", "softfp_double_subtract.o",
              # the soft-float / 64-bit division runtime and the soft-double blob: cold in
              # every level (lab LAB_CACHE profile: < 0.01 % of the DS's time together),
              # their 6.9 KB of ITCM is worth more to the per-actor code (ITCM_OBJS)
              "softfp_float_add.o", "softfp_compare.o", "softfp_float_to_int.o", "softfp_uint_to_float.o", "softfp_int_to_float.o", "softfp_float_subtract.o",
              "int64_unsigned_divide.o", "int64_unsigned_modulo.o", "int64_signed_divide.o", "int32_unsigned_divide.o", "softfp_setup.o")
              # (int32_signed_divide.o stays: __aeabi_idiv, hot; heat tools miss it under that alias)


def lcf_object_lines(lines, lo, hi, obj):
    """Indexes of `obj(.sec)` rows between lo and hi."""
    return [i for i in range(lo, hi) if lines[i].startswith(f"        {obj}(")]


def block(lines, head, tail_prefix):
    a0 = lines.index(head)
    a1 = next(i for i in range(a0, len(lines)) if lines[i].startswith(tail_prefix))
    return a0, a1


def itcm_final(text):
    """ITCM_OBJS' .text to the end of the ITCM (with the extra objects' .itcm), and
    ITCM_EVICT's out of it, to the end of main's .text."""
    lines = text.split("\n")
    a0, a1 = block(lines, "    .arm9 : {", "    } > ARM9")
    moved = []
    for obj in ITCM_OBJS:
        key = f"        {obj}(.text)"
        hits = [i for i in range(a0, a1) if lines[i] == key]
        if len(hits) != 1:
            sys.exit(f"!! itcm: {key.strip()} found {len(hits)} time(s) in .arm9")
        moved.append(lines.pop(hits[0]))
        a1 -= 1
    moved += [f"        {o.name}(.itcm)" for o in extra_objects()]
    i0, i1 = block(lines, "    .itcm : {", "    } > ITCM")
    evicted = []
    for obj in ITCM_EVICT:
        key = f"        {obj}(.text)"
        hits = [i for i in range(i0, i1) if lines[i] == key]
        if len(hits) != 1:
            sys.exit(f"!! itcm: {key.strip()} found {len(hits)} time(s) in .itcm")
        evicted.append(lines.pop(hits[0]))
        i1 -= 1
    t = "\n".join(lines)
    marker = "        . = ALIGN(4);\n        ITCM_TEXT_END = .;"
    assert t.count(marker) == 1, "itcm: ITCM_TEXT_END marker"
    t = t.replace(marker, "\n".join(moved) + "\n" + marker, 1)
    if evicted:
        tmark = "        . = ALIGN(4);\n        ARM9_TEXT_END = .;"
        assert t.count(tmark) == 1, "itcm: ARM9_TEXT_END marker"
        t = t.replace(tmark, "        . = ALIGN(4);\n" + "\n".join(evicted) + "\n" + tmark, 1)
    return t


def drop_config():
    """config/coop-drop.txt: the retail objects left out of the link (`final X.o`: a
    mods/extra object standing in for dropped code; `hole X.o` rows are from the
    padded link and mean nothing to a link by position)."""
    f = REPO / "config" / "coop-drop.txt"
    objs, final = set(), set()
    if f.is_file():
        for l in f.read_text(encoding="utf-8").splitlines():
            w = l.split("#", 1)[0].split()
            if len(w) == 2 and w[0] == "final":
                final.add(w[1])
            elif len(w) == 1:
                objs.add(w[0])
    return objs, final


def drop_final(text):
    objs, _ = drop_config()
    if not objs:
        return text
    sec_re = re.compile(r"^        ([\w.$@-]+\.o)\((\.[\w.]+)\)$")
    out, n, found = [], 0, set()
    for l in text.split("\n"):
        m = sec_re.match(l)
        if m:
            found.add(m[1])
            if m[1] in objs:
                n += 1
                continue
        out.append(l)
    missing = objs - found
    if missing:
        sys.exit(f"!! drop: not in the lcf: {sorted(missing)}")
    log(f"drop: {n} section(s) of {len(objs)} object(s)")
    return "\n".join(out)


def extra_objects(final=True):
    """mods/extra/*.o: new code with no retail slot (the native sync...)."""
    return sorted((BUILD / "mods" / "extra").glob("*.o"))


def coopx_final(text):
    """The extra objects inside main: code and rodata after its text, data after its
    data, bss at the end of its bss."""
    names = [o.name for o in extra_objects()]
    def ins(marker, secs):
        nonlocal text
        add = "".join(f"        {n}({s})\n" for s in secs for n in names)
        assert text.count(marker) == 1, marker
        text = text.replace(marker, "        . = ALIGN(4);\n" + add + marker, 1)
    ins("        . = ALIGN(4);\n        ARM9_TEXT_END = .;", (".text", ".rodata"))
    ins("        . = ALIGN(32);\n        ARM9_DATA_END = .;", (".data",))
    ins("        . = ALIGN(32);\n        ARM9_BSS_END = .;", (".bss",))
    return text


# Code and data of ours only the lobby scene's screen runs: in its overlay (ov075,
# loaded whenever that screen can be up, unloaded in a level), not resident.
# Sources put them there with `#pragma section coop_rmui` (rooms.inc).
# The same for code only one other overlay calls (dead, l39: move/movescan.py, every reference to it from
# that overlay's code, none from a table, a pointer or a hook of ours): coop_ov064 in OV064, the Bullies'
# bank (daOts_c's hooks, coop_world/w_b4.inc), coop_ov007 in OV007, the title (coop_native/title.inc,
# coop_four.cpp). Code only there: an overlay's data is new at each load (its .bss cleared), ours stays
# resident (ovsec_check stops the build on a section with data). Each stays below the biggest overlay
# its children are placed after (OV063, OV002): nothing after it moves (ovsec_check again).
# (dead, l45) And code only one level's own code calls, in a bank that level loads: load_level_overlays
# (stage_scene.cpp) loads a level's overlay, then its banks (s_level_actor_banks: s_actor_bank_overlay_ids),
# and unload_level_overlays drops them together; the core runs a level's code only while its overlay is
# the one loaded (s_loaded_level_overlay), so its banks are loaded then too (in VS mode no bank loads:
# co-op never runs there, IsVsMode). Its code in a bank frees its level's overlay (the slot they share)
# for no resident byte: coop_ov078 in OV078, bank 2's second (BoB's: King Bob-omb's, coop_world/w_b2.inc),
# coop_ov094 in OV094, bank 5's first (TTM's: the Ukiki's, coop_world/w_mount.inc), and LLL's Big Bully in
# coop_ov064 (bank 0's third, LLL's: coop_world/w_b4_lv.inc). Code only too: the level's data stays in it.
# (dead, l53) coop_ov090 in OV090, bank 4's second (DDD's and WDW's, the manta ray's own): DDD's water rings
# (coop_world/w_star_rings.inc).
# (CINÉ-FIN) coop_ov089 in OV089, bank 4's first (the castle grounds'): the ending with every player (coop_world/w_fin.inc).
# (dead, l65) coop_ov002 in OV002, the player's (mods/player_states.cpp): code only its own code calls. OV002 is the
# biggest of its group: the levels' slot after it sits at its retail place + D (640 bytes above OV002's end in l64,
# lean and rel), so OV002 grows into that gap and nothing moves; past it (ovsec_check says it), the slot and the arena
# move up as much, as for any byte of the resident code.
OV_SECTIONS = (("OV075", ".coop_rmui", "        . = ALIGN(32);\n        OV075_BSS_START = .;"),
               ("OV002", ".coop_ov002", "        . = ALIGN(32);\n        OV002_BSS_START = .;"),
               ("OV075", ".coop_rmui_bss", "        . = ALIGN(32);\n        OV075_BSS_END = .;"),
               ("OV064", ".coop_ov064", "        . = ALIGN(32);\n        OV064_BSS_START = .;"),
               ("OV007", ".coop_ov007", "        . = ALIGN(32);\n        OV007_BSS_START = .;"),
               ("OV078", ".coop_ov078", "        . = ALIGN(32);\n        OV078_BSS_START = .;"),
               ("OV089", ".coop_ov089", "        . = ALIGN(32);\n        OV089_BSS_START = .;"),
               ("OV090", ".coop_ov090", "        . = ALIGN(32);\n        OV090_BSS_START = .;"),
               ("OV094", ".coop_ov094", "        . = ALIGN(32);\n        OV094_BSS_START = .;"),
               ("OV062", ".coop_ov062", "        . = ALIGN(32);\n        OV062_BSS_START = .;"),  # (dead, l69: the Chuckya's)
               ("OV080", ".coop_ov080", "        . = ALIGN(32);\n        OV080_BSS_START = .;"))  # (the Monty Moles')


def ov075_final(text):
    for ov, sec, marker in OV_SECTIONS:
        names = []
        for o in extra_objects():
            with open(o, "rb") as f:
                elf = ELFFile(f)
                for i, x in enumerate(elf.iter_sections()):
                    if x.name == sec and x["sh_size"] > 0 and o.name not in names:
                        names.append(o.name)
                    if ov == "OV075" or x.name not in (sec, sec + "_bss") or x["sh_size"] == 0:
                        continue
                    sym = elf.get_section_by_name(".symtab")
                    objs = [y.name for y in (sym.iter_symbols() if sym else ())
                            if y["st_info"]["type"] == "STT_OBJECT" and y["st_shndx"] == i]
                    if x.name != sec or objs:
                        sys.exit(f"!! {o.name}: {x.name}, data in {ov}'s section {objs[:4]} (code only there: "
                                 f"an overlay's data is new at each load; fast_mod_build OV_SECTIONS)")
        if not names:
            continue
        assert text.count(marker) == 1, marker
        text = text.replace(marker, "        . = ALIGN(4);\n" + "".join(f"        {n}({sec})\n" for n in names) + marker, 1)
        log(f"lcf: {', '.join(names)} ({sec}) in {ov.lower()}")
    return text


def ovsec_check(ref, s, lcf_text):
    """(OV_SECTIONS) each overlay holding code of ours but ov075 (its child: the arena alone, far below) ends
    before the others its children are placed after: nothing after it moves. Past one, the build stops."""
    import modbuild as MB
    kids = {}
    for c, ps in MB.parents_of(lcf_text).items():
        for q in ps:
            kids.setdefault(q, []).append(ps)
    for ov in sorted({o for o, _, _ in OV_SECTIONS} - {"OV075"}):
        if f"{ov}@base" not in s or f"{ov}_BSS_END" not in s:
            continue
        grew = (s[f"{ov}_BSS_END"] - s[f"{ov}@base"]) - (ref[f"{ov}_BSS_END"] - ref[f"{ov}@base"])
        rooms = []
        for ps in kids.get(ov, []):
            top = [q for q in ps if q != ov and f"{q}_BSS_END" in s]
            if not top:
                sys.exit(f"!! {ov}: an overlay after it after nothing else (fast_mod_build OV_SECTIONS)")
            top = max(top, key=lambda q: s[f"{q}_BSS_END"])
            rooms.append((s[f"{top}_BSS_END"] - s[f"{ov}_BSS_END"], top))
        if not rooms:
            sys.exit(f"!! {ov}: no overlay after it (fast_mod_build OV_SECTIONS: where it ends is not checked)")
        room, top = min(rooms)
        if ov == "OV002" and room < 0:  # (the biggest of its group: its children at their retail place + D, not after it)
            dd, end = s["ARM9_BSS_END"] - ref["ARM9_BSS_END"], (s[f"{ov}_BSS_END"] + 31) & ~31
            kid = [c for c, ps in MB.parents_of(lcf_text).items() if ov in ps and f"{c}@base" in s]
            push = max([s[f"{c}@base"] - ref[f"{c}@base"] - dd for c in kid if s[f"{c}@base"] <= end] + [0])
            if push > 0:  # (as before coop_ov002: what OV002 grows past the gap moves the slot and the arena)
                log(f"overlays: !! {ov} {push:,} bytes past its place: the levels' slot and the arena moved up as much "
                    f"(fast_mod_build OV_SECTIONS)")
            room, top = min((s[f"{c}@base"] - s[f"{ov}_BSS_END"], c) for c in kid)
        if room < 0:
            sys.exit(f"!! {ov}: {-room:,} bytes past {top}, the biggest its children are placed after: they "
                     f"and the arena would move (less of ours in {ov}, fast_mod_build OV_SECTIONS)")
        log(f"overlays: {ov} {grew:+,} bytes, {room:,} left under {top}")


# Code and data of ours for one level only: in that level's own overlay (s_level_overlay_ids,
# stage_scene.cpp: OV008 + the level), loaded only while the level runs: no resident byte, up to
# that overlay's room in the slot all level overlays share (the biggest one's size: past it, every
# overlay after the slot and the arena move up; level_report says). Sources put them there with
# `#pragma define_section coop_lvNN ".coop_lvNN" ".coop_lvNN_bss" RWX` and
# `#pragma section coop_lvNN begin` (NN: the level, SUBLEVEL_*, two digits; include/coop_world.h).
LEVEL_OV0, LEVELS = 8, 52
LEVEL_SEC = re.compile(r"\.coop_lv(\d\d)(_bss)?")
# The slot all level overlays share is reserved whole: the biggest retail level overlay's size
# (OV030, 19,744 bytes) + LEVEL_SLOT_RESERVE (the coordinator, 26/12 06:40: 1,696 bytes, a slot of
# 21,440: TTM's own code, WP-L's 512 and WP-H's Ukiki 1,184, with WP-L's resident core).
# link_and_rom places the slot's children (OV061 and every overlay after it) and the arena past it,
# so they move up once by the reserve: as long as OV030 is the biggest, a byte of the reserve costs
# a byte of arena, as a resident one. A level overlay that grows into the reserve moves nothing.
# One past the slot fails the build (level_report). A later need raises it by multiples of 32.
LEVEL_SLOT_RESERVE = 1696
# The dbg build (the journal compiled in, COOP_LOG 1: its calls in every level's own code) has
# LEVEL_SLOT_RESERVE_LOG bytes more of slot, so of arena less (the coordinator, 28/12 01:47: l43's
# dbg had BoB 64 and LLL 32 bytes past the slot; l44 and l45 add BoB 248, BitFS and BitS 320).
# The lean (COOP_LOG 0) and the release keep LEVEL_SLOT_RESERVE: their layout does not change.
LEVEL_SLOT_RESERVE_LOG = 2048


def coop_log_build():
    """the journal compiled in (COOP_LOG 1), as include/coop.h sets it: -DCOOP_LOG= in COOP_XFLAGS,
    else a `#define COOP_LOG 0` line (the lean's), else COOP_LOG follows COOP_DEBUG (-DCOOP_DEBUG=,
    else its #define: 1 in the lean and the dbg, 0 in the release)"""
    xf = os.environ.get("COOP_XFLAGS", "")
    h = (INCLUDE / "coop.h").read_text(errors="replace")
    m = re.search(r"-DCOOP_LOG=(\d+)", xf) or re.search(r"^#define COOP_LOG (\d+)\s*$", h, re.M)
    if not m:
        m = re.search(r"-DCOOP_DEBUG=(\d+)", xf) or re.search(r"^#define COOP_DEBUG (\d+)\s*$", h, re.M)
    return bool(m) and m[1] != "0"


def level_slot_reserve():
    return LEVEL_SLOT_RESERVE + (LEVEL_SLOT_RESERVE_LOG if coop_log_build() else 0)


def level_slot(ref):
    """(the biggest retail level overlay, the slot's size: its size + level_slot_reserve())"""
    ovs = [f"OV{LEVEL_OV0 + k:03d}" for k in range(LEVELS)]
    big = max(ovs, key=lambda o: ref[f"{o}_BSS_END"] - ref[f"{o}@base"])
    return big, ref[f"{big}_BSS_END"] - ref[f"{big}@base"] + level_slot_reserve()


def level_sections():
    """{(level, bss): [the extra objects with that section]}"""
    out = {}
    for o in extra_objects():
        with open(o, "rb") as f:
            for x in ELFFile(f).iter_sections():
                m = LEVEL_SEC.fullmatch(x.name)
                if m and x["sh_size"] > 0:
                    if int(m[1]) >= LEVELS:
                        sys.exit(f"!! {o.name}: {x.name}, no level {m[1]} (00..{LEVELS - 1})")
                    out.setdefault((int(m[1]), bool(m[2])), []).append(o.name)
    return out


def level_final(text):
    for (lv, bss), names in sorted(level_sections().items()):
        ov = f"OV{LEVEL_OV0 + lv:03d}"
        sec = f".coop_lv{lv:02d}" + ("_bss" if bss else "")
        marker = f"        . = ALIGN(32);\n        {ov}_BSS_{'END' if bss else 'START'} = .;"
        assert text.count(marker) == 1, marker
        names = list(dict.fromkeys(names))  # (an object may have several sections of that name)
        text = text.replace(marker, "        . = ALIGN(4);\n" + "".join(f"        {n}({sec})\n" for n in names) + marker, 1)
        log(f"lcf: {', '.join(names)} ({sec}) in {ov}")
    return text


def level_report(ref, s):
    """each level overlay of ours: its growth and the room it has left in the levels' slot
    (level_slot: the biggest retail level overlay's size + the reserve). A level overlay past the
    slot fails the build: every overlay after the slot and the arena would move again"""
    ovs = [f"OV{LEVEL_OV0 + k:03d}" for k in range(LEVELS)]

    def size(q, o):
        return q[f"{o}_BSS_END"] - q[f"{o}@base"]
    big, slot = level_slot(ref)
    over = [(o, size(s, o) - slot) for o in ovs if size(s, o) > slot]
    if over:
        sys.exit(f"!! levels: past the slot ({slot:,} bytes: {big} + {level_slot_reserve():,}): "
                 + ", ".join(f"{o} {n:+,} bytes" for o, n in over)
                 + " (code of that level's own out of its overlay, or less of it)")
    rep = {}
    for lv in sorted({lv for lv, _ in level_sections()}):
        o = ovs[lv]
        rep[o] = {"level": lv, "grew": size(s, o) - size(ref, o), "room": slot - size(s, o)}
        log(f"levels: {o} (level {lv}) {rep[o]['grew']:+,} bytes, {rep[o]['room']:,} left in the slot")
    full = max(ovs, key=lambda o: size(s, o))
    log(f"levels: the slot {slot:,} bytes ({big} + {level_slot_reserve():,}), the fullest {full}: "
        f"{slot - size(s, full):,} left")
    return {"levelOverlays": rep, "levelSlot": slot, "levelSlotGrew": 0}


LV_LINE = re.compile(r"^\s*COOP_LV\(\s*(\w+)\s*,\s*(\w+)\s*,", re.M)


def level_check(s):
    """each level package's CoopLvPkg (a line of coop_world/lv_pkgs.inc) must sit in its own level's
    overlay: else its "#pragma section coop_lvNN begin" did not take (CodeWarrior ignores, without a
    word, a section not declared yet: the package's code went resident, HOOKS.md wpr-lvsec). From the
    final link's symbols: a package in any unit (WP-C's coop_cannon.cpp too). A line off (#if) links
    no CoopLvPkg: nothing to check."""
    pkgs = REPO / "mods" / "extra" / "coop_world" / "lv_pkgs.inc"
    ids = INCLUDE / "game" / "stage" / "area_ids.h"
    if not pkgs.is_file():
        return
    num = {m[1]: int(m[2]) for m in re.finditer(r"\b(SUBLEVEL_\w+)\s*=\s*(\d+)", ids.read_text(errors="replace"))}
    src = re.sub(r"/\*.*?\*/|//[^\n]*", "", pkgs.read_text(errors="replace"), flags=re.S)
    bad = []
    per = {}  # level -> its packages linked (a line off, #if, links none: it loads none)
    for lvname, name in LV_LINE.findall(src):
        lv = int(lvname) if lvname.isdigit() else num.get(lvname)
        if lv is None or not 0 <= lv < LEVELS:
            bad.append(f"{name}: no level {lvname}")
            continue
        if name not in s:
            continue
        ov = f"OV{LEVEL_OV0 + lv:03d}"
        if f"{ov}@base" not in s or f"{ov}_BSS_END" not in s:
            bad.append(f"{name}: {ov} not in the final link's symbols")
            continue
        lo, hi = s[f"{ov}@base"], s[f"{ov}_BSS_END"]
        if lo <= s[name] < hi:
            log(f"levels: {name} in {ov} (level {lv})")
            per.setdefault(lv, []).append(name)
        else:
            bad.append(f"{name} (level {lv}) at {s[name]:#010x}, not in {ov} ({lo:#010x}-{hi:#010x})")
    # at most COOP_LV_MAX of a level's packages are loaded at once (classes.inc): a level with more
    # would lose the last ones without a word, so the build stops (HOOKS.md, the integrator's)
    m = re.search(r"#define\s+COOP_LV_MAX\s+(\d+)", (REPO / "mods" / "extra" / "coop_world" / "classes.inc").read_text(errors="replace"))
    lvmax = int(m[1]) if m else 0
    lvname_of = {v: k for k, v in num.items()}
    over = [f"level {lv} ({lvname_of.get(lv, '?')}): {len(p)} packages ({', '.join(p)})" for lv, p in sorted(per.items()) if len(p) > lvmax]
    if over:
        sys.exit(f"!! levels: more packages in a level than COOP_LV_MAX ({lvmax}, coop_world/classes.inc) loads at once: " + "; ".join(over))
    if bad:
        sys.exit("!! levels: a package's CoopLvPkg is not in its level's overlay, its #pragma section did not "
                 "take (include coop_world.h, which declares every level's section, before the package's code): " + "; ".join(bad))


def new_unit_sections(text, extra_secs):
    """A unit of ours with a section kind its retail unit has not (a .bss of our own):
    its row at the end of that kind in the unit's module."""
    for obj, (mod, kinds) in sorted(extra_secs.items()):
        prefix = {"main": "ARM9", "itcm": "ITCM", "dtcm": "DTCM"}.get(mod, mod.upper())
        for k in kinds:
            m = re.search(r"\n(        \. = ALIGN\(\d+\);\n        " + prefix + "_" + k[1:].upper() + r"_END = \.;)", text)
            if not m:
                sys.exit(f"!! {obj}: no {k} in {mod} for its new section")
            text = text[:m.start(1)] + f"        {obj}({k})\n" + text[m.start(1):]
            log(f"lcf: {obj}({k}) added to {mod}")
    return text


def objects_list(fitted):
    """The stock link's objects with our units swapped in, the dropped ones out, the
    extra objects added."""
    objs, final = drop_config()
    swap = {str((BUILD / p).with_suffix(".o")): str(o) for p, o in fitted.items()}
    out, seen = [], set()
    for l in (BUILD / "objects.txt").read_text(encoding="utf-8").splitlines():
        l = l.strip()
        if not l:
            continue
        if pathlib.PurePath(l).name in objs:
            continue
        if l in swap:
            seen.add(l)
            l = swap[l]
        out.append(l)
    if seen != set(swap):
        sys.exit(f"!! objects.txt: units not found {sorted(set(swap) - seen)[:4]}")
    out += [str(o) for o in extra_objects()]
    dst = COOP / "objects.txt"
    dst.write_text("\n".join(out) + "\n", encoding="utf-8")
    return dst


# ---- 5. link and ROM ----------------------------------------------------------------

def stage_rom_files(rom_config):
    """config/coop-rom-blank.txt: the ROM's files tree as hard links, with those
    files emptied (a NARC: an empty archive), and rom_config.yaml pointed at it."""
    lst = REPO / "config" / "coop-rom-blank.txt"
    if not lst.is_file():
        return
    names = [l.split("#", 1)[0].strip() for l in lst.read_text(encoding="utf-8").splitlines()]
    names = [n for n in names if n]
    src = REPO / "extracted" / "dsd" / "files"
    dst = COOP / "romfiles"
    if dst.exists():
        shutil.rmtree(dst)
    shutil.copytree(src, dst, copy_function=os.link)
    narc = (b"NARC" + struct.pack("<HHIHH", 0xFFFE, 0x0100, 16 + 12 + 20 + 8, 16, 3)
            + b"BTAF" + struct.pack("<IHH", 12, 0, 0)
            + b"BTNF" + struct.pack("<IIHH", 20, 8, 0, 1) + b"\0\0\0\0"
            + b"GMIF" + struct.pack("<I", 8))
    assert len(narc) == 56
    freed = 0
    for n in names:
        f = dst / n
        if not f.is_file():
            sys.exit(f"!! rom blank: {n} not in the ROM's files")
        freed += f.stat().st_size
        f.unlink()  # (a hard link: the extracted original stays)
        f.write_bytes(narc if n.lower().endswith(".narc") else b"")
    t = rom_config.read_text(encoding="utf-8")
    t2 = re.sub(r"^files_dir: .*$", f"files_dir: {dst}", t, count=1, flags=re.M)
    assert t2 != t or f"files_dir: {dst}" in t, "rom_config.yaml: files_dir"
    rom_config.write_text(t2, encoding="utf-8")
    log(f"rom: {len(names)} file(s) emptied ({freed:,} bytes)")


def link_and_rom(lcf_text, objects_txt):
    import modbuild as MB
    import romfix as ROMFIX
    import config_tree
    report = {}
    lcf = COOP / "reloc.lcf"
    lcf.write_text(lcf_text, encoding="utf-8")
    print("[4/5] link with the overlays chained, overlays at retail + D, final link")
    first = MB.link(lcf, COOP / "chained" / "final.o", "mwldarm (relocatable, AFTER chain)",
                    objects_txt=objects_txt)
    ref, new = MB.symbols(BUILD / "retail-ref" / "final.o"), MB.symbols(first)
    ovs = MB.overlay_ids(lcf_text)
    groups = MB.ambiguity_groups(REPO / "config" / "rom", ovs)
    # the levels' slot reserved whole (level_slot): for the placement, the biggest retail level
    # overlay ends at its base + the slot. It then counts as grown: a pointer group holding it and an
    # overlay loaded after it would be split, its pointers left to the audit. None does today; if
    # one ever did, the build stops here rather than split it without a word.
    big, slot = level_slot(ref)
    MB.place_overlays(ref, new, lcf_text, groups)
    split0 = [sorted(g) for g in MB.place_overlays.split]
    seen = dict(new)
    seen[f"{big}_BSS_END"] = max(new[f"{big}_BSS_END"], new[f"{big}@base"] + slot)
    bases, d = MB.place_overlays(ref, seen, lcf_text, groups)
    more = [g for g in MB.place_overlays.split if sorted(g) not in split0]
    if more:
        sys.exit(f"!! levels: reserving the slot splits pointer group(s) {more} (fast_mod_build.level_slot)")
    log(f"levels: the slot reserved, {slot:,} bytes ({big} {new[big + '_BSS_END'] - new[big + '@base']:,} + the rest)")
    report["mainGrowth"] = new["ARM9_BSS_END"] - ref["ARM9_BSS_END"]
    report["overlayShift"] = {o: d[o] for o in ovs}
    report["groupsSplit"] = MB.place_overlays.split
    ds = sorted(set(d.values()))
    log(f"main grew {report['mainGrowth']:+#x}; overlay shift D "
        + ("uniform " if len(ds) == 1 else f"{len(ds)} values, ") + ", ".join(f"{x:+#x}" for x in ds[:8])
        + (f"; {len(MB.place_overlays.split)} group(s) split" if MB.place_overlays.split else ""))
    final_text = MB.fixed_origins(lcf_text, bases)
    (COOP / "arm9.lcf").write_text(final_text, encoding="utf-8")
    final = MB.link(COOP / "arm9.lcf", COOP / "final.o", "mwldarm (final)", objects_txt=objects_txt)
    s, itcm_lo = MB.check_layout(final, lcf_text)
    report.update(arenaLo=s["SDK_MAIN_ARENA_LO"], itcmFree=ITCM_END - itcm_lo,
                  itcmUsable=ITCM_END - ITCM_SLACK - itcm_lo)
    try:
        report.update(level_report(ref, s))
    except KeyError as e:
        log(f"levels: no report ({e} not in the links' symbols)")
    level_check(s)
    ovsec_check(ref, s, lcf_text)
    log(f"main arena from 0x{s['SDK_MAIN_ARENA_LO']:08x} (retail 0x0214eaa0), itcm free "
        f"{report['itcmFree']} bytes ({report['itcmUsable']} usable), no overlap")
    print("[5/5] ROM")
    config_yaml = config_tree.copy_for(COOP / "config", COOP)
    run([str(DSD), "rom", "config", "--elf", str(final), "--config", str(config_yaml)], "dsd rom config")
    ROMFIX.restore_overlay_signing(COOP / "build")
    y = COOP / "build" / "arm9.yaml"
    yt, n = re.subn(r"(?m)^overlay_signatures: \d+$",
                    f"overlay_signatures: {s['SDK_OVERLAY_DIGEST'] - s['ARM9@base']}", y.read_text())
    if n != 1:
        sys.exit("!! arm9.yaml: no overlay_signatures row")
    y.write_text(yt)
    stage_rom_files(COOP / "build" / "rom_config.yaml")
    run([str(DSD), "rom", "build", "--config", str(COOP / "build" / "rom_config.yaml"),
         "--rom", str(ROM_OUT), *ROMFIX.bios_args()], "dsd rom build")
    # the lab and the tools read the link map next to the ROM's build
    shutil.copyfile(final, BUILD / "final_link.o")
    shutil.copyfile(f"{final}.xMAP", BUILD / "final_link.o.xMAP")
    (COOP / "report.json").write_text(json.dumps(report, indent=1) + "\n", encoding="utf-8")


def main():
    t0 = time.time()
    force = "--force" in sys.argv
    ensure_stock()
    srcs = compile_mods(force)
    fitted, extra_secs = fit_mods(srcs)
    print("[3/5] objects and lcf")
    objects_txt = objects_list(fitted)
    text = (BUILD / "retail-ref" / "reloc.lcf").read_text(encoding="utf-8")
    text = drop_final(itcm_final(level_final(ov075_final(coopx_final(new_unit_sections(text, extra_secs))))))
    link_and_rom(text, objects_txt)
    here = pathlib.Path(__file__).resolve().parent
    r = subprocess.run([sys.executable, str(here / "brcheck.py"), "--elf", str(BUILD / "final_link.o"), "--rom", str(ROM_OUT),
                        "--arm-list", str(here / "arm_only.txt")])
    if r.returncode:
        sys.exit("!! brcheck: an ARM/Thumb branch, pointer or function is wrong (above; HOOKS.md « thumb »)")
    print(f"OK in {time.time() - t0:.1f}s -> {ROM_OUT} ({ROM_OUT.stat().st_size:,} bytes)")


if __name__ == "__main__":
    main()
