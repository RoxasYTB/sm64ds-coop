#!/usr/bin/env python3
"""Ultra-fast incremental mod builder for sm64ds-coop.

Skips re-hashing the 1,139 unchanged stock objects on /mnt/windata (NTFS):
1. Compiles only modified mods/*.cpp files whose mtime > build/mods/*.o (or include/coop.h).
2. Strips duplicate ancestor RTTI (_ZTI/_ZTS for dBase_c, fBase_c) from build/mods/*.o.
3. Links with mwldarm -> build/final_link.o.
4. Packages with dsd rom config + dsd rom build -> build/sm64ds-mod.nds.
"""
import io
import os
import pathlib
import struct
import subprocess
import sys
import time

from elftools.elf.elffile import ELFFile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import elf_fast  # noqa: E402  (pyelftools, same results, struct-based)

if os.environ.get("COOP_ELF_FAST", "1") == "1":
    elf_fast.install()

REPO = pathlib.Path(__file__).resolve().parent.parent
BUILD = REPO / "build"
DSD = REPO / "tools" / "bin" / "dsd.exe"
MW = REPO / "tools" / "mwccarm"
CC = MW / "2004" / "b56" / "mwccarm.exe"
LD = MW / "1.2" / "sp2p3" / "mwldarm.exe"
INCLUDE = REPO / "include"
CONFIG_YAML = REPO / "config" / "arm9" / "config.yaml"
ROM_OUT = BUILD / "sm64ds-mod.nds"

CFLAGS = (
    "-O4,p -enum int -lang c++ -char signed -interworking "
    "-proc arm946e -gccext,on -msgstyle gcc -Cpp_exceptions off"
).split()

def load_arm9_rtti_symbols():
    out = set()
    for line in (REPO / "config" / "arm9" / "symbols.txt").read_text(encoding="utf-8").splitlines():
        parts = line.split()
        if parts and parts[0].startswith(("_ZTI", "_ZTS")):
            out.add(parts[0])
    return out


DUP_RTTI = load_arm9_rtti_symbols() | {
    # mods/SharedFilePtr.cpp: structor variants the ROM does not carry
    "_ZN10ModelFileBD2Ev", "_ZN10ModelFileBC2Ej", "_ZN10TexSeqFileD2Ev", "_ZN10TexSeqFileC2Ej",
    "_ZN8AnimFileD2Ev", "_ZN8AnimFileC2Ej", "_ZN10ModelFileAD2Ev", "_ZN10ModelFileAC2Ej",
    "_ZN8ClsnFileD2Ev", "_ZN8ClsnFileC2Ej", "_ZN13SharedFilePtrD1Ev", "_ZN13SharedFilePtrC1Ej",
    "_ZN7Vector3D1Ev",  # owned by ARM9 0x020072c0
    "_ZN10dScEntry_c6icon_cC2Ev",  # C2 alias the retail object does not emit
    "_ZN12OamAnimationC2Ev",
    "_ZN8dScene_cD2Ev",
    "_ZN7dBase_cD2Ev",
    "_ZN7daPly_cC2Ev",
    "_ZN7daPly_cD2Ev",
    "_ZN7daPly_c6ModelsD1Ev",
    "_ZN9ColorRampC2Ev",
    "_ZN8daCoin_cD2Ev",  # aliases the retail objects do not emit
    "_ZN10dBgActor_cC1Ev",
    "_ZTI10dBgActor_c",  # ov002 gap objects own these
    "_ZTS10dBgActor_c",
    "_ZTV10dBgActor_c",
    "_ZTV5dCc_c",
    "_ZN15UnknownVsPlayerC2Ev", "_ZN15UnknownVsPlayerD2Ev", "_ZN9dEntObj_cD2Ev",  # mods/d_ent_obj.cpp aliases
    "_ZTV9dEntObj_c", "_ZTI9dEntObj_c", "_ZTS9dEntObj_c",  # ov075 gap objects own these
}

OWN_RTTI = {"d_actor.o": ("8dActor_c",)}


# COOP_RELOC=1: relocatable link -- no retail padding, every lcf pin made
# position-relative (tools/relative_pins.py); code may grow or shrink freely.
RELOC = os.environ.get("COOP_RELOC", "1") == "1"


def launcher():
    return os.environ.get("MWCCARM_LAUNCHER", "").split()


def entry_symbol():
    want = "addr:0x02004800"
    for line in (REPO / "config" / "arm9" / "symbols.txt").read_text(encoding="utf-8").splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[1].startswith("kind:function") and parts[-1] == want:
            return parts[0]
    sys.exit("fast_mod_build: entry symbol not found")


# mods whose retail TU puts some data in named sections (.data.foo): the
# manifest's routes, as tubuild applies them (tools/data_section_routes.py)
ROUTED_MODS = {"d_ent_obj.o": "config/tu_manifest.d/ov075/UnknownVsPlayer+dEntObj_c.json"}


def route_named_sections(obj_path: pathlib.Path):
    man = ROUTED_MODS.get(obj_path.name)
    if man is None:
        return False
    import json
    sys.path.insert(0, str(REPO / "tools"))
    import data_section_routes as DSR
    entry = json.loads((REPO / man).read_text(encoding="utf-8"))
    raw, report, errors = DSR.apply(obj_path.read_bytes(), entry)
    if errors:
        raise SystemExit(f"{obj_path.name}: section routes: {errors}")
    obj_path.write_bytes(raw)
    return True


def strip_dup_rtti(obj_path: pathlib.Path):
    raw = bytearray(obj_path.read_bytes())
    elf = ELFFile(io.BytesIO(raw))
    symtab = elf.get_section_by_name(".symtab")
    if symtab is None:
        return False
    e_shoff = elf.header["e_shoff"]
    e_shentsize = elf.header["e_shentsize"]
    sym_off = symtab["sh_offset"]
    sym_ent = symtab["sh_entsize"]
    drop_shndx = set()
    changed = False
    for idx, sym in enumerate(symtab.iter_symbols()):
        sh = sym["st_shndx"]
        # a TU that owns a class keeps that class's own RTTI (d_actor -> dActor_c)
        own = OWN_RTTI.get(obj_path.name, ())
        if isinstance(sh, int) and sym.name in DUP_RTTI and not any(c in sym.name for c in own):
            drop_shndx.add(sh)
            off = sym_off + idx * sym_ent
            struct.pack_into("<I", raw, off + 4, 0)
            struct.pack_into("<I", raw, off + 8, 0)
            struct.pack_into("<H", raw, off + 14, 0)
            changed = True
    if changed:
        for si, sec in enumerate(elf.iter_sections()):
            if si in drop_shndx or (
                sec["sh_type"] in ("SHT_REL", "SHT_RELA") and sec["sh_info"] in drop_shndx
            ):
                sh_off = e_shoff + si * e_shentsize
                struct.pack_into("<I", raw, sh_off + 20, 0)
        obj_path.write_bytes(raw)
    return changed


def check_itcm_obj(obj_path: pathlib.Path):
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


_T0 = time.time()


def start(cmd, what):
    """run() in the background: finish(start(...)) == run(...). Output goes to
    temporary files (a full pipe would stall a job nobody reads yet)."""
    import tempfile
    print(f"      [{time.time() - _T0:6.1f}s] {what}", flush=True)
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
    print(f"      [{time.time() - _T0:6.1f}s] {what}", flush=True)
    env = dict(os.environ, LM_LICENSE_FILE=str(MW / "license.dat"))
    r = subprocess.run(cmd, cwd=REPO, env=env, capture_output=True, text=True)
    return _checked(r, what)


def _checked(r, what):
    if r.returncode != 0:
        print(f"!! {what} failed (exit {r.returncode})")
        if r.stdout:
            print(r.stdout)
        if r.stderr:
            print(r.stderr)
        sys.exit(r.returncode)
    if "mwldarm" in what and "(.itcm) in file" in (r.stdout or "") + (r.stderr or ""):  # placed nowhere
        print(f"!! {what}: an input section is referenced but not placed by the lcf")
        print(r.stdout, r.stderr)
        sys.exit(1)
    return r


import re as _re_mod


def fix_boot_words():
    """The words the boot code reads raw, recomputed for the relocatable layout:
    the ARM9 module params (autoload list, autoload start, static bss range) and
    the main arena start in OS_GetInitArenaLo (the end of the highest overlay)."""
    syms = {}
    with open(BUILD / "final_link.o", "rb") as f:
        for sym in ELFFile(f).get_section_by_name(".symtab").iter_symbols():
            if sym.name:
                syms[sym.name] = sym["st_value"]
    arm9 = BUILD / "build" / "arm9.bin"
    b = bytearray(arm9.read_bytes())
    base = 0x02004000
    static_end = base + len(b)
    auto_size = (BUILD / "build" / "itcm.bin").stat().st_size + (BUILD / "build" / "dtcm.bin").stat().st_size
    i = b.find(struct.pack("<I", 0xDEC00621))
    if i < 0x1C:
        sys.exit("!! reloc: module params not found")
    p = i - 0x1C
    lst = static_end + auto_size
    struct.pack_into("<5I", b, p, lst, lst + 0x18, static_end, syms["ARM9_BSS_START"], syms["ARM9_BSS_END"])
    arena = max(v for k, v in syms.items() if k.startswith("OV") and k.endswith("_BSS_END"))
    arena = (arena + 31) & ~31
    itcm_lo = (syms["ITCM_BSS_END"] + 31) & ~31
    if itcm_lo > ITCM_END - ITCM_SLACK:
        sys.exit(f"!! itcm: ends 0x{itcm_lo:08x}, over 0x{ITCM_END - ITCM_SLACK:08x} "
                 f"({itcm_lo - (ITCM_END - ITCM_SLACK)} bytes; the top 0x{ITCM_SLACK:x} is the exception stack)")
    # the words the boot code reads the layout from: retail value -> new value. On the
    # tangosdev decomp they are raw literals in source-built code (no relocation); the
    # readable decomp spells them as link symbols (its tools/modbuild/lcfsyms.py), which
    # the relocatable link resolves: then the word holds the symbol's linked value, and
    # it is set to the same value as on tangosdev (the link symbol is the 4th column).
    for fname, old, new, link_sym in (
            ("OS_GetInitArenaLo", 0x0214EAA0, arena, "SDK_MAIN_ARENA_LO"),           # main arena start
            ("FS_LoadOverlay", 0x0214EAA0, arena, "SDK_MAIN_ARENA_LO"),              # overlay ceiling
            ("OS_GetInitArenaLo", 0x01FFDF40, itcm_lo, "SDK_SECTION_ARENA_ITCM_START"),  # ITCM arena start
            ("__call_static_initializers", 0x02086B60, syms["ARM9_CTOR_START"], "ARM9_CTOR_START"),
            # _start stores the IRQ handler's address (ldr r0, =0x1ffd97c) in
            # the DTCM IRQ vector: it moves down with ITCM_EVICT
            ("_start", 0x01FFD97C, syms["OS_IrqHandler"], "OS_IrqHandler"),
            # CARDi_IsInTcm (CARD_Rom.c) takes &_dadd as the ITCM's start on
            # tangosdev; _dadd is in main RAM now (ITCM_EVICT).
            # The readable decomp spells it ITCM_TEXT_START, already 0x01ff8000.
            ("CARDi_TryReadCardDma", syms["_dadd"], 0x01FF8000, "ITCM_TEXT_START")):
        fn = (syms[fname] & ~1) - base
        j = b.find(struct.pack("<I", old), fn, fn + 0x200)
        if j < 0 and link_sym in syms:
            j = b.find(struct.pack("<I", syms[link_sym]), fn, fn + 0x200)
        if j < 0:
            if old == new:
                continue
            sys.exit(f"!! reloc: literal 0x{old:08x} not found in {fname}")
        struct.pack_into("<I", b, j, new)
    if syms["ITCM_TEXT_START"] != 0x01FF8000:
        sys.exit(f"!! itcm: starts 0x{syms['ITCM_TEXT_START']:08x}, not 0x01ff8000 (CARDi_IsInTcm)")
    arm9.write_bytes(bytes(b))
    y = BUILD / "build" / "arm9.yaml"
    yt = _re_mod.sub(r"(?m)^overlay_signatures: \d+$", f"overlay_signatures: {syms['SDK_OVERLAY_DIGEST'] - base}", y.read_text())
    y.write_text(yt)
    print(f"      boot words: static end 0x{static_end:08x}, bss 0x{syms['ARM9_BSS_START']:08x}-0x{syms['ARM9_BSS_END']:08x}, "
          f"arena lo 0x{arena:08x} (retail 0x0214eaa0, {0x0214EAA0 - arena:+d} bytes), "
          f"itcm free {ITCM_END - itcm_lo} bytes ({ITCM_END - ITCM_SLACK - itcm_lo} usable), "
          f"irq handler 0x{syms['OS_IrqHandler']:08x}")


def main():
    t0 = time.time()
    force = "--force" in sys.argv
    coop_h = INCLUDE / "coop.h"
    coop_h_mtime = coop_h.stat().st_mtime if coop_h.is_file() else 0.0

    mod_srcs = sorted((REPO / "mods").glob("*.cpp")) + sorted((REPO / "mods" / "extra").glob("*.cpp"))
    (BUILD / "mods" / "extra").mkdir(parents=True, exist_ok=True)

    print(f"[1/4] Checking {len(mod_srcs)} mod source(s)...")
    todo = []
    for src in mod_srcs:
        obj = BUILD / "mods" / src.relative_to(REPO / "mods").with_suffix(".o")
        need = force or not obj.is_file()
        if not need:
            om = obj.stat().st_mtime
            if src.stat().st_mtime > om or coop_h_mtime > om:
                need = True
        if need:
            print(f"      compiling {src.relative_to(REPO)}...")
            todo.append((src, obj))
    # COOP_JOBS (default 3) compiles at once; each object is the same as alone
    jobs, n = [], max(1, int(os.environ.get("COOP_JOBS", "3")))
    for src, obj in todo:
        while sum(p.poll() is None for _, p in jobs) >= n:
            time.sleep(0.02)
        jobs.append(start([*launcher(), str(CC), *CFLAGS, "-i", str(INCLUDE), "-c", str(src), "-o", str(obj)],
                          f"mwccarm {src.name}"))
    for job in jobs:  # (failures reported in source order, as before)
        finish(job)
    for src in mod_srcs:
        obj = BUILD / "mods" / src.relative_to(REPO / "mods").with_suffix(".o")
        if strip_dup_rtti(obj):
            print(f"      stripped duplicate ancestor RTTI in {obj.name}")
        if route_named_sections(obj):
            print(f"      routed named data sections in {obj.name}")
        check_itcm_obj(obj)

    # Verify all mod .o files fit within their exact retail .text budgets
    retail_budgets = {
        "Link.o": 0x0504c,
        "d_s_dsmt.o": 0x00b2c,
        "d_a_ply_methods.o": 0x29f44,
        "d_map.o": 0x0219c,
        "d_meter.o": 0x02898,
        "RunBootJob.o": 0x000ec,
        "d_actor.o": 0x01ffc,
        "d_a_coin.o": 0x01c4c,
        "d_bg_actor.o": 0x00ef4,
        "d_cc.o": 0x00640,
        "wbt_context.o": 0x01938,
        "wbt_api.o": 0x00bdc,
        "SharedFilePtr.o": 0x005e4,
        # "d_ent_obj.o": 0x01bd8,
    }
    for name, limit in ({} if RELOC else retail_budgets).items():
        obj = BUILD / "mods" / name
        with open(obj, "rb") as f:
            elf = ELFFile(f)
            tsize = sum(s["sh_size"] for s in elf.iter_sections() if s.name == ".text")
        print(f"      budget {name}: .text=0x{tsize:05x} / 0x{limit:05x} (delta={tsize - limit:+d})")
        if tsize > limit:
            sys.exit(f"!! {name} .text exceeds retail budget by {tsize - limit} bytes!")

    print("[2/4] mwldarm link...")
    sys.path.insert(0, str(REPO / "tools"))
    import re as _re
    ldflags = [
        "-proc", "arm946e", "-nostdlib", "-interworking",
        "-m", entry_symbol(), "-map", "closure,unused",
        "-msgstyle", "gcc", "-nodead",
    ]
    cache = BUILD / "linkcache"
    # COOP_VARIANT=1: reuse the padded (retail-layout) lcf + map of the last full
    # build -- only the relocatable passes and the final link run (~35 s, not ~125 s).
    # Only valid while the objects are unchanged (relink tests, not code edits).
    if os.environ.get("COOP_VARIANT") == "1" and (cache / "arm9.lcf").is_file():
        import shutil
        shutil.copy(cache / "arm9.lcf", BUILD / "arm9.lcf")
        shutil.copy(cache / "final_link.o.xMAP", BUILD / "final_link.o.xMAP")
        add_extra_objects()
        (BUILD / "arm9.lcf").write_text(coopx_reference((BUILD / "arm9.lcf").read_text(encoding="utf-8")), encoding="utf-8")
        print("      variant: padded link taken from build/linkcache")
    else:
        full_padded_link(ldflags)
        cache.mkdir(exist_ok=True)
        import shutil
        shutil.copy(BUILD / "arm9.lcf", cache / "arm9.lcf")
        shutil.copy(BUILD / "final_link.o.xMAP", cache / "final_link.o.xMAP")
    relocatable_link(ldflags)

    print("[3/4] dsd rom config...")
    run([str(DSD), "rom", "config", "--elf", str(BUILD / "final_link.o"),
         "--config", str(CONFIG_YAML)], "dsd rom config")

    if RELOC:
        fix_boot_words()

    stage_rom_files()

    print("[4/4] dsd rom build...")
    run([str(DSD), "rom", "build", "--config", str(BUILD / "build" / "rom_config.yaml"),
         "--rom", str(ROM_OUT)], "dsd rom build")

    dt = time.time() - t0
    print(f"OK in {dt:.1f}s -> {ROM_OUT} ({ROM_OUT.stat().st_size:,} bytes)")


COOPX_SECS = (".text", ".rodata", ".data", ".bss", ".itcm")

# Hot code in the ARM9 ITCM (0x01ff8000..0x02000000, zero wait state, never
# misses). Final (relocatable) link only: the reference link keeps the retail
# layout. Appended AFTER the retail ITCM objects (less ITCM_EVICT: the ones left
# move down, fix_boot_words patches _start's raw OS_IrqHandler address). Whole
# .text contributions of ARM9 static objects; mods/extra code goes in with
# #pragma section ITCM. Room: the build prints "itcm free N bytes (M usable)".
ITCM_END = 0x02000000
ITCM_SLACK = 0x200  # OSi_ExceptionHandler's stack grows down from 0x02000000
ITCM_OBJS = (
    # small math, called by most actors every frame
    "Vec3_Dist.o", "Vec3_HorzDist.o",
    "Vec3_Sub.o", "Vec3_RotateYAndTranslate.o", "cstd_sqrt.o",
    "IRQ3.o",
    # per-actor view test (BeforeBehavior/Coop_NsCull, shadows) and matrices
    "d_clipper.o", "FX_mtx43.o",
    # in the room ITCM_EVICT gives: helpers most actors call every frame (approach /
    # turn, model matrices, FX_Div & co: atan2 above calls FX_Div), the per-bone
    # matrix loads of the model draw, the BCA channel sampling (every bone of every
    # animated model, at Behavior and again at Render)
    "FX_cp.o",
    "GX_g3imm.o", "GX_SendFifo48B.o", "BCA_SampleBone.o",
    # (2026-12-10: ApproachAngle, Matrix4x3, atan2, OS_Message and the small Vec3/angle
    # helpers went back to main RAM: least I-cache misses per byte in a 4P session; their
    # room went to the moving-mesh collision, the ground-probe memo, shadows, bones)
    # in the room the soft-float eviction gives (ITCM_EVICT): the static objects with the
    # most I-cache misses per byte in a 4-player session (lab LAB_CACHE profile, line
    # fills by code word): collision checkers, the memory copies, small helpers
    "d_bg_ch.o", "d_bg_ch_lin.o", "d_m3d_g_sph.o", "d_bg_ch_gnd.o", "DecIfAbove0_Byte.o",
    "DecIfAbove0_Short.o", "GetLevelPart.o", "SublevelToLevel.o", "CP_Context.o",
    "MI_Memory.o", "CP15.o",
)
# Retail ITCM objects sent to main RAM (final link only; the reference link keeps
# them in place): the soft-double routines, called by printf's %f (float2str,
# __num2dec, frexp, ldexp) and nothing per frame; no overlay calls them. Everything
# after them in ITCM moves down: fix_boot_words patches _start's raw IRQ handler
# address and CARDi_IsInTcm's ITCM start (&_dadd).
ITCM_EVICT = ("_dadd.o", "_ll_ufrom_d.o", "_dmul.o", "_dsub.o",
              # the soft-float / 64-bit division runtime and the soft-double blob: cold in
              # every level (lab LAB_CACHE profile: < 0.01 % of the DS's time together),
              # their 6.9 KB of ITCM is worth more to the per-actor code (ITCM_OBJS)
              "_fadd.o", "SoftFp_Compare3Way.o", "_ffix.o", "_ffltu.o", "_fflt.o", "_fsub.o",
              "_ll_udiv.o", "_ull_mod.o", "_ll_sdiv.o", "_u32_div_f.o", "_fp_init.o")
              # (_s32_div_f.o stays: __aeabi_idiv, hot; heat tools miss it under that alias)
_PIN_BACK = _re_mod.compile(r"^        [A-Za-z_.$@][\w.$@]* = \. - 0x[0-9a-fA-F]+;$")
_PIN_FWD = _re_mod.compile(r"^        [A-Za-z_.$@][\w.$@]* = \. \+ 0x[0-9a-fA-F]+;$")


def itcm_final(lcf_text):
    """Move ITCM_OBJS' .text (with the relative pins that follow each, the
    labels inside it) and the extra objects' .itcm to the end of .itcm."""
    lines = lcf_text.split("\n")
    a0 = lines.index("    .arm9 : {")
    a1 = next(i for i in range(a0, len(lines)) if lines[i].startswith("    } > ARM9"))
    moved = []
    for obj in ITCM_OBJS:
        key = f"        {obj}(.text)"
        hits = [i for i in range(a0, a1) if lines[i] == key]
        if len(hits) != 1:
            sys.exit(f"!! itcm: {key.strip()} found {len(hits)} time(s) in .arm9")
        i = j = hits[0]
        j += 1
        while j < a1 and _PIN_BACK.match(lines[j]):
            j += 1
        if j < a1 and _PIN_FWD.match(lines[j]):
            sys.exit(f"!! itcm: {obj} is followed by a forward pin ({lines[j].strip()}); leave it out")
        moved += lines[i:j]
        del lines[i:j]
        a1 -= j - i
    moved += [f"        {o.name}(.itcm)" for o in extra_objects()]
    # ITCM_EVICT: out of .itcm (with any relative pins after them), to the end of
    # the main .text
    i0 = lines.index("    .itcm : {")
    i1 = next(i for i in range(i0, len(lines)) if lines[i].startswith("    } > ITCM"))
    evicted = []
    for obj in ITCM_EVICT:
        key = f"        {obj}(.text)"
        hits = [i for i in range(i0, i1) if lines[i] == key]
        if len(hits) != 1:
            sys.exit(f"!! itcm: {key.strip()} found {len(hits)} time(s) in .itcm")
        i = j = hits[0]
        j += 1
        while j < i1 and _PIN_BACK.match(lines[j]):
            j += 1
        if j < i1 and _PIN_FWD.match(lines[j]):
            sys.exit(f"!! itcm: {obj} is followed by a forward pin ({lines[j].strip()}); leave it")
        evicted += lines[i:j]
        del lines[i:j]
        i1 -= j - i
    t = "\n".join(lines)
    marker = "        . = ALIGN(4);\n        ITCM_TEXT_END = .;"
    assert t.count(marker) == 1, "itcm: ITCM_TEXT_END marker"
    t = t.replace(marker, "\n".join(moved) + "\n" + marker, 1)
    if evicted:
        tmark = "        . = ALIGN(4);\n        ARM9_TEXT_END = .;"
        assert t.count(tmark) == 1, "itcm: ARM9_TEXT_END marker"
        t = t.replace(tmark, "        . = ALIGN(4);\n" + "\n".join(evicted) + "\n" + tmark, 1)
    return t


def stage_rom_files():
    """config/coop-rom-blank.txt: the ROM's files tree as hard links, with those
    files emptied (a NARC: an empty archive), and rom_config.yaml pointed at it."""
    import pathlib, shutil, struct
    root = pathlib.Path(__file__).resolve().parent.parent
    lst = root / "config" / "coop-rom-blank.txt"
    if not lst.is_file():
        return
    names = [l.split("#", 1)[0].strip() for l in lst.read_text(encoding="utf-8").splitlines()]
    names = [n for n in names if n]
    src = root / "extracted" / "dsd" / "files"
    dst = BUILD / "romfiles"
    if dst.exists():
        shutil.rmtree(dst)
    shutil.copytree(src, dst, copy_function=os.link)
    # (no files; the name table: the root directory, its empty listing)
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
    cfg = BUILD / "build" / "rom_config.yaml"
    t = cfg.read_text(encoding="utf-8")
    t2 = _re_mod.sub(r"^files_dir: .*$", "files_dir: ../romfiles", t, count=1, flags=_re_mod.M)
    assert t2 != t or "files_dir: ../romfiles" in t, "rom_config.yaml: files_dir"
    cfg.write_text(t2, encoding="utf-8")
    print(f"      rom: {len(names)} file(s) emptied ({freed:,} bytes)")


def drop_config():
    """config/coop-drop.txt: (objects to leave out, objects whose trailing hole goes)."""
    import pathlib
    f = pathlib.Path(__file__).resolve().parent.parent / "config" / "coop-drop.txt"
    objs, holes = set(), set()
    if f.is_file():
        for l in f.read_text(encoding="utf-8").splitlines():
            l = l.split("#", 1)[0].strip()
            if l.startswith("hole "):
                holes.add(l[5:].strip())
            elif l and not l.startswith("final "):
                objs.add(l)
    return objs, holes


def final_only():
    """config/coop-drop.txt `final X.o`: a mods/extra object of the final link
    only (it stands in for dropped retail code under the same names, which the
    reference links still hold)."""
    import pathlib
    f = pathlib.Path(__file__).resolve().parent.parent / "config" / "coop-drop.txt"
    out = set()
    if f.is_file():
        for l in f.read_text(encoding="utf-8").splitlines():
            l = l.split("#", 1)[0].split()
            if len(l) == 2 and l[0] == "final":
                out.add(l[1])
    return out



def drop_final(lcf_text):
    """Final link only: the dropped objects' sections (with the backward pins
    after each: their own labels) and the holes' forward pins + reservation."""
    import re as _re
    objs, holes = drop_config()
    if not objs and not holes:
        return lcf_text
    lines = lcf_text.split("\n")
    out, i, n_sec, n_hole, freed = [], 0, 0, 0, 0
    sec_re = _re.compile(r"^        ([\w.$@-]+\.o)\((\.[\w.]+)\)$")
    res_re = _re.compile(r"^        \. = \. \+ (0x[0-9a-fA-F]+|\d+);$")
    while i < len(lines):
        l = lines[i]
        m = sec_re.match(l)
        if m and m[1] in objs:
            i += 1
            while i < len(lines) and _PIN_BACK.match(lines[i]):
                i += 1
            if i < len(lines) and _PIN_FWD.match(lines[i]):
                sys.exit(f"!! drop: {m[1]}({m[2]}) is followed by a forward pin ({lines[i].strip()})")
            n_sec += 1
            continue
        out.append(l)
        i += 1
        if m and m[1] in holes and m[2] == ".text":
            while i < len(lines) and _PIN_BACK.match(lines[i]):
                out.append(lines[i]); i += 1
            j = i
            while j < len(lines) and _PIN_FWD.match(lines[j]) and not res_re.match(lines[j]):
                j += 1
            r = res_re.match(lines[j]) if j < len(lines) else None
            if not r:
                sys.exit(f"!! drop: no reservation after {m[1]}(.text)'s forward pins")
            freed += int(r[1], 0)
            i = j + 1
            n_hole += 1
    found = {sec_re.match(l)[1] for l in lines if sec_re.match(l)}
    missing = (objs | holes) - found
    if missing:
        sys.exit(f"!! drop: not in the lcf: {sorted(missing)}")
    print(f"      drop: {n_sec} section(s) of {len(objs)} object(s), {n_hole} hole(s) ({freed} bytes)")
    return "\n".join(out)


def final_objects():
    """objects.txt without the dropped objects (the relocatable links)."""
    objs, _ = drop_config()
    src = BUILD / "objects.txt"
    if not objs:
        return src
    import pathlib
    keep = [l for l in src.read_text(encoding="utf-8").splitlines() if pathlib.PurePath(l.strip()).name not in objs]
    keep += [str(o) for o in extra_objects(final=True) if o.name in final_only()]
    dst = BUILD / "objects_final.txt"
    dst.write_text("\n".join(keep) + "\n", encoding="utf-8")
    return dst


def extra_objects(final=False):
    """mods/extra/*.o: new code with no retail slot (native sync...); the
    final-only ones (final_only) with final=True."""
    fo = set() if final else final_only()
    return sorted(o for o in (BUILD / "mods" / "extra").glob("*.o") if o.name not in fo)


def add_extra_objects():
    t = (BUILD / "objects.txt").read_text(encoding="utf-8")
    lines = [l for l in t.splitlines() if "/mods/extra/" not in l.replace("\\", "/")]
    lines += [str(o) for o in extra_objects()]
    (BUILD / "objects.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")


def coopx_reference(lcf_text):
    """Reference (retail-layout) links: the extra objects in a region of their
    own above RAM, so they move nothing and need no budget."""
    if "COOPX" in lcf_text or not extra_objects():
        return lcf_text
    names = [o.name for o in extra_objects()]
    lcf_text = lcf_text.replace("MEMORY {\n", "MEMORY {\n    COOPX : ORIGIN = 0x02800000 > build/coopx.bin\n", 1)
    body = "".join(f"        {n}({s})\n" for s in COOPX_SECS for n in names)
    sec = "    .coopx : {\n        . = ALIGN(32);\n" + body + "        . = ALIGN(32);\n    } > COOPX\n\n"
    return lcf_text.replace("    .arm9 : {\n", sec + "    .arm9 : {\n", 1)


def coopx_final(lcf_text):
    """Final link: the extra objects inside ARM9 (code+rodata after main's
    text, data after its data, bss at the end of its bss)."""
    import re as _re
    if "COOPX" not in lcf_text:
        return lcf_text
    names = [o.name for o in extra_objects(final=True)]
    lcf_text = lcf_text.replace("    COOPX : ORIGIN = 0x02800000 > build/coopx.bin\n", "")
    lcf_text = _re.sub(r"    \.coopx : \{.*?\} > COOPX\n\n", "", lcf_text, count=1, flags=_re.S)
    def ins(marker, secs):
        nonlocal lcf_text
        add = "".join(f"        {n}({s})\n" for s in secs for n in names)
        assert marker in lcf_text, marker
        lcf_text = lcf_text.replace(marker, "        . = ALIGN(4);\n" + add + marker, 1)
    ins("        . = ALIGN(4);\n        ARM9_TEXT_END = .;", (".text", ".rodata"))
    ins("        . = ALIGN(32);\n        ARM9_DATA_END = .;", (".data",))
    ins("        . = ALIGN(32);\n        ARM9_BSS_END = .;", (".bss",))
    return lcf_text


def _define_in_section_fast(text, nl, section, name, address, what):
    r"""lcf_interior._define_in_section without a regex scan of the whole lcf
    per row (2800 rows): same matches (`^[ \t]*\.<section>[ \t]*:[ \t]*\{`,
    multiline), same result, same error."""
    needle, n, at = "." + section, len(text), []
    i = text.find(needle)
    while i >= 0:
        ls = text.rfind("\n", 0, i) + 1
        if not text[ls:i].strip(" \t"):
            j = i + len(needle)
            while j < n and text[j] in " \t":
                j += 1
            if j < n and text[j] == ":":
                j += 1
                while j < n and text[j] in " \t":
                    j += 1
                if j < n and text[j] == "{":
                    at.append(j + 1)
        i = text.find(needle, i + 1)
    if len(at) != 1:
        raise ValueError(f"{what} {name} requires exactly one .{section} "
                         "output section")
    return text[:at[0]] + f"{nl}        {name} = 0x{address:08x};" + text[at[0]:]


def link_check_speedups(IB, LI, TB):
    """Same link-check results, a fraction of the time (COOP_ELF_FAST=0: off):
    one parse per distinct object content, the configured census read once per
    config tree state, and the interior rows inserted without rescanning the lcf
    per row. Returns the undo function."""
    if os.environ.get("COOP_ELF_FAST", "1") != "1":
        return lambda: None
    undo_parse = elf_fast.share_parsed([IB, LI, TB])
    orig_pop, orig_def = IB.config_population, LI._define_in_section
    memo = {}

    def config_population(config_root):
        root = pathlib.Path(config_root)
        files = sorted(root.rglob("symbols.txt")) + sorted(root.rglob("relocs.txt"))
        key = (str(root.resolve()),) + tuple((str(p), s.st_mtime_ns, s.st_size) for p in files for s in (p.stat(),))
        if key not in memo:
            memo.clear()
            memo[key] = orig_pop(config_root)
        return memo[key]
    IB.config_population, LI._define_in_section = config_population, _define_in_section_fast

    def undo():
        undo_parse()
        IB.config_population, LI._define_in_section = orig_pop, orig_def
        for memo_name in ("_DEFINITIONS", "_MODULE_VIEWS"):  # (patches/decomp-readable.patch) free the parsed objects
            getattr(IB, memo_name, {}).clear()
    return undo


def lcf_syms(lcf_path):
    """The readable decomp's boot code reads the layout through link symbols that its
    own build adds to the lcf (tools/modbuild/lcfsyms.py: SDK_MAIN_ARENA_LO, the TCM
    arena starts). The reference link gets them at their retail values; the
    relocatable links keep them, and fix_boot_words sets the words they fill exactly as
    on tangosdev. (tangosdev: no such file, nothing to add.)"""
    f = REPO / "tools" / "modbuild" / "lcfsyms.py"
    if f.is_file():   # (by path: tools/modbuild/ also holds a relative_pins.py, not ours)
        import importlib.util
        spec = importlib.util.spec_from_file_location("lcfsyms", f)
        lcfsyms = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(lcfsyms)
        lcfsyms.apply(lcf_path)


def full_padded_link(ldflags):
    if (BUILD / "src_arm").is_dir():  # the reference link always uses the ARM objects
        import shutil
        for p in (BUILD / "src_arm").rglob("*.o"):
            dst = BUILD / "src" / p.relative_to(BUILD / "src_arm")
            if dst.exists() and dst.stat().st_size != p.stat().st_size or (dst.exists() and dst.read_bytes() != p.read_bytes()):
                shutil.copy2(p, dst)
    import rombuild as RB
    import rombuild as RB
    import initialized_boundaries as IB
    import lcf_interior as LI
    run([str(DSD), "delink", "-c", str(CONFIG_YAML)], "dsd delink")  # fresh gaps (halfword pass edits them)
    run([str(DSD), "lcf", "-c", str(CONFIG_YAML)], "dsd lcf")
    import tubuild as TB
    undo = link_check_speedups(IB, LI, TB)
    try:
        intact_tus = RB.intact_tu_policies()
        boundaries = IB.link_plan(list(intact_tus.values()), BUILD / "objects.txt",
                                  BUILD / "arm9.lcf", CONFIG_YAML.parent)
        defined_interior = LI.patch(BUILD / "arm9.lcf", BUILD / "objects.txt", CONFIG_YAML.parent,
                                    initialized_prefixes=boundaries["prefixes"])
    finally:
        undo()
    if defined_interior:
        print(f"      lcf: defined {len(defined_interior)} interior row(s)")
    # Pad each mod .text section in arm9.lcf to its EXACT retail end address so
    # zero retail symbols or overlays shift in RAM!
    # Pad EVERY section of each mod object to its exact retail end (from delinks),
    # so no retail symbol in ARM9 or any overlay moves.
    import re as _re, glob as _glob
    lcf_path = BUILD / "arm9.lcf"
    lcf_text = lcf_path.read_text(encoding="utf-8")
    for dl in [CONFIG_YAML.parent / "delinks.txt", *map(pathlib.Path, _glob.glob(str(CONFIG_YAML.parent / "overlays/*/delinks.txt")))]:
        cur = None
        for line in dl.read_text(encoding="utf-8").splitlines():
            m = _re.match(r"^(mods/\S+)\.(?:cpp|c):", line)
            if m:
                cur = pathlib.Path(m[1]).name + ".o"; continue
            if not line.strip():
                cur = None; continue
            m = _re.match(r"^\s+(\.\S+)\s+start:0x([0-9a-f]+)\s+end:0x([0-9a-f]+)", line)
            if cur and m:
                sec, end = m[1], int(m[3], 16)
                # whole lcf lines only: "Link.o(.text)" is also the end of "StartLink.o(.text)"
                pat = f"{cur}({sec})"
                line_of = lambda c: f"\n        {c}\n"
                if line_of(pat) not in lcf_text:
                    continue
                if sec.count(".") > 1 and cur not in ROUTED_MODS:  # named subsection: mod emits the plain base section
                    base = "." + sec.split(".")[1]
                    first = line_of(f"{cur}({base})") not in lcf_text
                    lcf_text = lcf_text.replace(line_of(pat), line_of(f"{cur}({base})") if first else "\n", 1)
                    if not first:  # move the pad to the latest subsection end
                        lcf_text = _re.sub(r"(\n        " + _re.escape(f"{cur}({base})") + r"\n        \. = 0x)[0-9a-f]{8};",
                                           lambda mm: f"{mm[1]}{end:08x};", lcf_text, count=1)
                    else:
                        lcf_text = lcf_text.replace(line_of(f"{cur}({base})"),
                                                    f"\n        {cur}({base})\n        . = 0x{end:08x};\n", 1)
                else:
                    lcf_text = lcf_text.replace(line_of(pat), f"\n        {pat}\n        . = 0x{end:08x};\n", 1)
    # Define interior symbols for TUs overridden under mods/ + LevelRng::~LevelRng()
    extra_defs = {  # name: (its module's output section, address)
        "_ZN8LevelRngD1Ev": (".arm9", 0x0201973c),
        "gDownloadPlayChildAcceptedFromAid1": (".arm9", 0x020a0f9d),
        "gDownloadPlayMacAddressesFromAid1": (".arm9", 0x020a0fbe),
        "gWfsWorkContext": (".arm9", 0x020a2400),
        "gWfsRecvMsgArgs": (".arm9", 0x020a2404),
        "gWfsRecvMsgPacketLows": (".arm9", 0x020a2408),
        "gWfsRecvMsgTailBytes": (".arm9", 0x020a2409),
        "sItemNodeSpritesAnimCount": (".ov007", 0x020ccb7d),
    }
    for k, (sec, v) in extra_defs.items():  # inside their module's output section, so they can be made relative
        if f"{k} =" in lcf_text:
            continue
        hdr = f"    {sec} : {{\n"
        lcf_text = lcf_text.replace(hdr, hdr + f"        {k} = 0x{v:08x};\n", 1)
    lcf_path.write_text(lcf_text, encoding="utf-8")
    import halfword_text as HT
    hw = HT.apply(BUILD / "arm9.lcf", BUILD / "objects.txt", CONFIG_YAML.parent)
    print(f"      halfword: {hw['patchedObjects']} contribution(s) extended")
    lcf_syms(lcf_path)
    add_extra_objects()
    lcf_path.write_text(coopx_reference(lcf_path.read_text(encoding="utf-8")), encoding="utf-8")
    global _REF_MARKED
    _REF_MARKED = None
    if RELOC and MERGED_REF:
        # one link for the reference layout AND relative_pins' markers: a
        # `__pinend_<line> = .;` after every contribution (a superset of the
        # holders relative_pins asks for) and `__padpre_<line> = .;` before
        # every padding row. Symbol rows move nothing: same layout, same xMAP
        # contributions as the plain reference link, which is not run.
        text = lcf_path.read_text(encoding="utf-8")
        marked = BUILD / "arm9.marked.lcf"
        marked.write_text(mark_all_contributions(text), encoding="utf-8")
        run([*launcher(), str(LD), *ldflags, f"@{BUILD / 'objects.txt'}",
             str(marked), "-o", str(BUILD / "pins_link.o")], "mwldarm (reference + pin markers)")
        import shutil
        shutil.copyfile(BUILD / "pins_link.o.xMAP", BUILD / "final_link.o.xMAP")
        _REF_MARKED = text
        return
    run([*launcher(), str(LD), *ldflags, f"@{BUILD / 'objects.txt'}",
         str(BUILD / "arm9.lcf"), "-o", str(BUILD / "final_link.o")], "mwldarm")


# COOP_MERGED_REF=0: the reference link and the pin-markers link as two links
MERGED_REF = os.environ.get("COOP_MERGED_REF", "1") == "1"
# COOP_SPEC_SHIFT=0: no speculative uniform-shift link next to the relocatable one
SPEC_SHIFT = os.environ.get("COOP_SPEC_SHIFT", "1") == "1"
_REF_MARKED = None  # the reference lcf text the merged link marked


def mark_all_contributions(text):
    """relative_pins.patch's markers lcf, with a marker after EVERY contribution
    of an output section (its holders are a subset of those lines)."""
    import relative_pins as RP
    lines = text.splitlines()
    holders, sec = set(), None
    for i, l in enumerate(lines):
        m = RP.SEC_HDR.match(l)
        if m:
            sec = m[1]
            continue
        m = RP.CONTRIB.match(l)
        if m and sec:
            holders.add(i)
    out = []
    for i, l in enumerate(lines):
        m = RP.PIN.match(l)
        if m and m[2] == ".":
            out.append(f"        __padpre_{i} = .;")
        out.append(l)
        if i in holders:
            out.append(f"        __pinend_{i} = .;")
    return "\n".join(out) + "\n"


def relocatable_link(ldflags):
    import re as _re
    if RELOC:
        import relative_pins as RP
        def link(lcf):
            out = BUILD / "pins_link.o"
            # the merged reference link already holds every marker, if it
            # marked this very lcf (COOP_VARIANT / COOP_MERGED_REF=0: link now)
            if _REF_MARKED is not None and _REF_MARKED == (BUILD / "arm9.lcf").read_text(encoding="utf-8"):
                print("      pin markers: taken from the reference link")
                return out
            run([*launcher(), str(LD), *ldflags, f"@{BUILD / 'objects.txt'}", str(lcf), "-o", str(out)],
                "mwldarm (pin markers)")
            return out
        mod_objs = {o.name for o in (BUILD / "mods").glob("*.o")}
        n, kept = RP.patch(BUILD / "arm9.lcf", BUILD / "final_link.o.xMAP", BUILD / "objects.txt", link, mod_objs)
        if kept:
            sys.exit(f"!! reloc: {len(kept)} pin(s) without a holder: {kept[:8]}")
        gap = os.environ.get("COOP_RELOC_GAP", "")  # debug: "obj.o(.sec)=0xN" inserts N bytes after it
        if gap:
            t = (BUILD / "arm9.lcf").read_text(encoding="utf-8")
            for g in gap.split(";"):
                where, n = g.split("=")
                assert where in t, where
                t = t.replace(f"        {where}\n", f"        {where}\n        . = . + {n};\n", 1)
            (BUILD / "arm9.lcf").write_text(t, encoding="utf-8")
        if os.environ.get("COOP_THUMB") == "1":
            swap_thumb_objects()
        (BUILD / "arm9.lcf").write_text(drop_final(itcm_final(coopx_final((BUILD / "arm9.lcf").read_text(encoding="utf-8")))), encoding="utf-8")
        print(f"      reloc: {n} pin(s) made relative, mod padding dropped, other padding kept as relative reservations")
        objs = final_objects()
        spec = start_spec_shift(ldflags, objs)
        try:
            run([*launcher(), str(LD), *ldflags, f"@{objs}",
                 str(BUILD / "arm9.lcf"), "-o", str(BUILD / "final_link.o")], "mwldarm (relocatable)")
            uniform_overlay_shift(ldflags, spec)
        finally:
            if spec and spec["job"][1].poll() is None:
                spec["job"][1].kill()
                spec["job"][1].wait()


def swap_thumb_objects():
    """COOP_THUMB: the padded (retail-layout) link and the pin offsets are made
    with the ARM objects; the relocatable link then takes the Thumb ones
    (build/src_thumb, made by tools/thumb_rebuild.py). Pins held inside a .text
    that changed would be wrong, so the build refuses those."""
    import shutil
    n = 0
    for p in (BUILD / "src_thumb").rglob("*.o"):
        dst = BUILD / "src" / p.relative_to(BUILD / "src_thumb")
        if dst.exists() and p.read_bytes() != dst.read_bytes():
            shutil.copy2(p, dst); n += 1
    print(f"      thumb: {n} object(s) swapped in")


def _ov_bases(elf):
    from elftools.elf.elffile import ELFFile
    out = {}
    with open(elf, "rb") as f:
        for sec in ELFFile(f).iter_sections():
            if sec.name.startswith("OV") and sec["sh_addr"]:
                out[sec.name] = sec["sh_addr"]
    return out


def _shifted_lcf(t, retail, d):
    import re as _re
    return _re.sub(r"^(    (OV\d{3}) : ORIGIN = )AFTER\([^)]*\)",
                   lambda m: f"{m[1]}0x{retail[m[2]] + d:08x}", t, flags=_re.M)


SPEC_DIR = BUILD / "spec"
SHIFT_CACHE = BUILD / "linkcache" / "overlay_shift.txt"


def start_spec_shift(ldflags, objs):
    """The uniform-shift link started next to the relocatable one, with the
    shift D of the last build: when the relocatable link gives the same D, its
    lcf is the very text uniform_overlay_shift writes and this link is taken
    (one link time instead of two). It links into build/spec/ (the lcf's
    `> build/*.bin` are relative to the output), so the relocatable link's files
    are untouched; a wrong guess is killed and costs nothing but a core."""
    if not SPEC_SHIFT or not SHIFT_CACHE.is_file():
        return None
    import shutil
    try:
        d = int(SHIFT_CACHE.read_text().strip(), 0)
    except ValueError:
        return None
    retail = _ov_bases(BUILD / "pins_link.o")
    text = _shifted_lcf((BUILD / "arm9.lcf").read_text(encoding="utf-8"), retail, d)
    shutil.rmtree(SPEC_DIR, ignore_errors=True)
    (SPEC_DIR / "build").mkdir(parents=True)
    (SPEC_DIR / "arm9.lcf").write_text(text, encoding="utf-8")
    shutil.copyfile(objs, SPEC_DIR / "objects.txt")  # final_objects() rewrites objs later
    job = start([*launcher(), str(LD), *ldflags, f"@{SPEC_DIR / 'objects.txt'}",
                 str(SPEC_DIR / "arm9.lcf"), "-o", str(SPEC_DIR / "final_link.o")],
                f"mwldarm (uniform overlay shift, speculative D {d:+#x})")
    return dict(d=d, text=text, objs=pathlib.Path(objs).read_text(encoding="utf-8"), job=job)


def uniform_overlay_shift(ldflags, spec=None):
    """Main code holds pointers into addresses several overlays share (actor
    spawn table: module:overlays(6,91) ...). One stored value can only be right
    for all of them if every overlay moved by the same amount, so each overlay
    gets ORIGIN = retail base + D, D = how far the first overlay moved."""
    import re as _re
    retail = _ov_bases(BUILD / "pins_link.o")  # retail layout (marker link)
    new = _ov_bases(BUILD / "final_link.o")
    d = new["OV000"] - retail["OV000"]
    lcf = BUILD / "arm9.lcf"
    t = lcf.read_text(encoding="utf-8")
    parents = dict(_re.findall(r"^    (OV\d{3}) : ORIGIN = AFTER\(([^)]*)\)", t, _re.M))
    t = _shifted_lcf(t, retail, d)
    lcf.write_text(t, encoding="utf-8")
    objs = final_objects()
    if spec and spec["d"] == d and spec["text"] == t and spec["objs"] == pathlib.Path(objs).read_text(encoding="utf-8"):
        # same lcf text, same objects: the speculative link IS this link
        finish(spec["job"])
        import shutil
        for f in (SPEC_DIR / "build").iterdir():
            os.replace(f, BUILD / "build" / f.name)
        os.replace(SPEC_DIR / "final_link.o", BUILD / "final_link.o")
        os.replace(SPEC_DIR / "final_link.o.xMAP", BUILD / "final_link.o.xMAP")
        print(f"      [{time.time() - _T0:6.1f}s] uniform overlay shift: speculative link taken (D {d:+#x})")
    else:
        if spec:
            spec["job"][1].kill()
            spec["job"][1].wait()
            print(f"      uniform overlay shift: speculative D {spec['d']:+#x} != {d:+#x}, linking")
        run([*launcher(), str(LD), *ldflags, f"@{objs}",
             str(lcf), "-o", str(BUILD / "final_link.o")], "mwldarm (uniform overlay shift)")
    SHIFT_CACHE.parent.mkdir(exist_ok=True)
    SHIFT_CACHE.write_text(f"{d:#x}\n")
    # an overlay that grew must not run into the ones placed after it
    from elftools.elf.elffile import ELFFile
    sym = {}
    with open(BUILD / "final_link.o", "rb") as f:
        for x in ELFFile(f).get_section_by_name(".symtab").iter_symbols():
            if x.name.startswith("OV") and x.name.endswith(("_TEXT_START", "_BSS_END")):
                sym[x.name] = x["st_value"]
    bad = []
    for child, ps in parents.items():
        for par in [q.strip() for q in ps.split(",")]:
            if par.startswith("OV") and sym.get(f"{par}_BSS_END", 0) > sym.get(f"{child}_TEXT_START", 1 << 32):
                bad.append(f"{par} ends 0x{sym[par + '_BSS_END']:08x} > {child} 0x{sym[child + '_TEXT_START']:08x}")
    if bad:
        sys.exit("!! overlay overlap after uniform shift: " + "; ".join(bad[:6]))
    print(f"      overlays: all shifted by {d:+#x}")


if __name__ == "__main__":
    main()
