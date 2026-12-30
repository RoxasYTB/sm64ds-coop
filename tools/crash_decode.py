#!/usr/bin/env python3
"""crash_decode.py CODE [--rom ROM | --map XMAP]: a crash screen's code, read back.

The co-op's crash and freeze screens (mods/extra/coop_crash.cpp) end with a
code of 36 characters in groups of four (34 in v1.3.5), for a photo or a bug
report: the version, the kind, PC, LR, the address the access went to, the
actor, the level, the overlays PC and LR were in and (from v1.3.6) the scene
and the session, then a CRC-8. This prints them; with
the ROM (its symbol table, tools/crash_syms.py) or the link map, the names of
PC and LR as well.

  python3 tools/crash_decode.py 6606-4000-008A-HCR6-0BZZ-ZZZZ-ZZZ6-5ZZZ-XR
  python3 tools/crash_decode.py "6606 4000 008A ..." --rom build/sm64ds-mod.nds
  python3 tools/crash_decode.py 66064000008AHCR6... --map build/final_link.o.xMAP

The names must come from the same build: the code carries its co-op version,
and the ROM's table its own (crash_syms.py); another version's names would be
wrong ones, so they are refused (--force: shown anyway, marked). A link map
is checked against the include/coop.h of its tree when there is one.

Base 32 without G I L O: G reads as 6, I and L as 1, O as 0; case and
separators ignored.
"""
import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import crash_syms  # noqa: E402  (the table's layout, the map's reader)

B32 = "0123456789ABCDEFHJKMNPQRSTUVWXYZ"  # (mods/extra/coop_crash.cpp s_crash_b_32)
B32_ALIASES = {"G": "6", "I": "1", "L": "1", "O": "0"}
CODE_BYTES = 22      # (21 in v1.3.5: no scene and session byte)
CODE_BYTES_135 = 21
CRC_POLY = 0x07
KINDS = {1: "DATA ABORT", 2: "PREFETCH ABORT", 3: "UNDEFINED", 4: "FREEZE", 5: "TERMINATE"}
NO_OV = 0xFF
NO_ADDR = 0xFFFFFFFF
NO_ACTOR = 0xFFFF
FIELDS = struct.Struct("<HBIIIHBBBB")  # version, kind, pc, lr, addr, actor, level, ov pc, ov lr, where
FIELDS_135 = struct.Struct("<HBIIIHBBB")
# where: the scene in the low 4 bits (mods/extra/coop_crash.cpp s_crash_scene_names), in a
# session 0x10, the host 0x20, the console's aid in the top 2 bits
SCENES = ["BOOT", "TITLE AND MENUS", "TITLE", "LEVEL", "STAR SELECT", "MINIGAMES", "LOBBY", "RESULT",
          "GAME OVER", "DOWNLOAD PLAY", "MINIGAME", "?", "?", "?", "START-UP", "OTHER"]
SCENE_MASK, IN_SESSION, IN_HOST, AID_SHIFT = 0x0F, 0x10, 0x20, 6


def crc8(data):
    crc = 0
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = ((crc << 1) ^ CRC_POLY) & 0xFF if crc & 0x80 else (crc << 1) & 0xFF
    return crc


def unbase32(code):
    acc, bits, out = 0, 0, bytearray()
    for c in code:
        acc = (acc << 5) | B32.index(c)
        bits += 5
        if bits >= 8:
            bits -= 8
            out.append((acc >> bits) & 0xFF)
    return bytes(out)


def parse(text):
    code = "".join(B32_ALIASES.get(c, c) for c in text.upper() if c.isalnum())
    bad = sorted(set(c for c in code if c not in B32))
    if bad:
        sys.exit(f"not a crash code: {''.join(bad)}")
    data = unbase32(code)
    if len(data) < CODE_BYTES_135:
        sys.exit(f"too short: {len(code)} characters, the screen shows 36 (34 in v1.3.5)")
    n = CODE_BYTES if len(data) >= CODE_BYTES else CODE_BYTES_135
    data = data[:n]
    if crc8(data[:-1]) != data[-1]:
        print("!! the CRC does not match: a character misread? (the fields below may be wrong)")
    if n == CODE_BYTES_135:
        return FIELDS_135.unpack(data[:-1]) + (None,)
    return FIELDS.unpack(data[:-1])


class RomSymbols:
    """the table crash_syms.py put in the ROM"""

    def __init__(self, path):
        self.rom = open(path, "rb").read()
        self.at = crash_syms.sym_offset(self.rom)
        magic, table_version, n, self.tokens, _, self.proto, _ = crash_syms.HEADER.unpack_from(self.rom, self.at)
        if magic != crash_syms.MAGIC:
            sys.exit(f"{path}: no crash symbol table at 0x{self.at:x} (tools/crash_syms.py)")
        if table_version != crash_syms.VERSION:
            sys.exit(f"{path}: a crash symbol table of format {table_version}, not {crash_syms.VERSION}: "
                     "a build before v1.3.5, or this tool is older than the ROM")
        self.regions = []
        for i in range(n):
            self.regions.append(crash_syms.REGION.unpack_from(self.rom, self.at + crash_syms.HEADER.size + i * crash_syms.REGION.size))

    def token(self, off):
        a = self.at + self.tokens + off
        return self.rom[a:self.rom.index(b"\0", a)].decode("latin-1")

    def name(self, addr, ov):
        for r_ov, _, start, end, _, syms, n in self.regions:
            in_ov = r_ov == ov if ov != NO_OV else r_ov in (crash_syms.OV_MAIN, crash_syms.OV_ITCM)
            if not in_ov or not start <= addr < end:
                continue
            best = None
            for i in range(n):
                s = crash_syms.SYMBOL.unpack_from(self.rom, self.at + syms + i * crash_syms.SYMBOL.size)
                if s[0] > addr:
                    break
                best = s
            if best is None or best[2] == crash_syms.NONE:
                return None
            pre = self.token(best[1]) + "::" if best[1] != crash_syms.NONE else ""
            return f"{pre}{self.token(best[2])}+{addr - best[0]:X}"
        return None


class MapSymbols:
    """the link map itself"""

    def __init__(self, path):
        self.syms, self.ranges = crash_syms.read_map(path)
        coop_h = os.path.join(os.path.dirname(os.path.abspath(path)), "..", "include", "coop.h")
        self.proto = crash_syms.coop_proto(coop_h) if os.path.exists(coop_h) else None

    def name(self, addr, ov):
        keys = [ov] if ov != NO_OV else ["main", "itcm"]
        for k in keys:
            if k not in self.ranges or not self.ranges[k][0] <= addr < self.ranges[k][1]:
                continue
            best = None
            for a, size, name in sorted(self.syms.get(k, [])):
                if a > addr:
                    break
                if addr < a + size:
                    best = (a, name)
            return f"{best[1]}+{addr - best[0]:X}" if best else None
        return None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("code", nargs="+", help="the code (groups may be separate arguments)")
    src = ap.add_mutually_exclusive_group()
    src.add_argument("--rom", help="the co-op ROM it came from (its symbol table)")
    src.add_argument("--map", help="that build's final_link.o.xMAP")
    ap.add_argument("--force", action="store_true", help="names from another version's symbols anyway (marked)")
    a = ap.parse_args()
    version, kind, pc, lr, addr, actor, level, ov_pc, ov_lr, where = parse("".join(a.code))
    names = RomSymbols(a.rom) if a.rom else MapSymbols(a.map) if a.map else None
    mark, refused = "", False
    if names is not None and names.proto is None:
        print("!! the map's version is unknown (no include/coop.h next to its build/): "
              f"use the map of a {crash_syms.proto_name(version)} build")
    elif names is not None and names.proto != version:
        what = f"the code is from {crash_syms.proto_name(version)}, the symbols from {crash_syms.proto_name(names.proto)}"
        if not a.force:
            print(f"!! {what}: their names would be wrong ones. Give that version's ROM or map (or --force).")
            names, refused = None, True
        else:
            print(f"!! {what}: names shown anyway (marked ?)")
            mark = "?"

    def at(label, v, ov):
        where = f"  (overlay {ov})" if ov != NO_OV else ""
        name = names.name(v & ~1, ov) if names else None
        print(f"{label:<8}{v:08X}{where}" + (f"  {mark}{name}" if name else ""))

    print(f"version {crash_syms.proto_name(version)}")
    print(f"kind    {KINDS.get(kind, kind)}")
    at("PC", pc, ov_pc)
    at("LR", lr, ov_lr)
    print(f"address {'-' if addr == NO_ADDR else f'{addr:08X}'}")
    print(f"actor   {'-' if actor == NO_ACTOR else f'{actor:04X}'}")
    if where is None or where & SCENE_MASK == SCENES.index("LEVEL"):
        print(f"level   {level}")
    if where is not None:
        print(f"scene   {SCENES[where & SCENE_MASK]}")
        print(f"session P{(where >> AID_SHIFT) + 1} {'HOST' if where & IN_HOST else 'GUEST'}" if where & IN_SESSION else "session none")
    if refused:
        sys.exit(2)


if __name__ == "__main__":
    main()
