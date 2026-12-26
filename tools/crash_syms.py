#!/usr/bin/env python3
"""crash_syms.py XMAP ROM: the crash screen's symbol table into the ROM.

The co-op's crash screen (mods/extra/coop_crash.cpp) names the functions it
shows (PC, LR, the calls under them). The names come from the link map
(final_link.o.xMAP) and go into the ROM's padding, after the last file and the
download play signature, where the cartridge is blank (0xff): no file of the
ROM's file system moves, and the game never reads there. The crash screen reads
it with the card's CPU reads (CARDi_ReadRom, no DMA, no interrupt).

Where: SYM_OFF = the header's used ROM size (0x80) + the signature (0x88 bytes),
rounded up to a card page (0x200). The table (little endian):

  header  "CSYM", u16 version (2), u16 regions, u32 tokens' offset, u32 their
          size, u16 the build's co-op version (COOP_PROTO, include/coop.h:
          0x0135 is v1.3.5), u16 0
  region  u16 overlay id (OV_MAIN: the ARM9 binary, OV_ITCM), u16 0,
          u32 start, u32 end, u32 the overlay file's ROM offset (0 for the
          ARM9 and the ITCM), u32 its symbols' offset, u32 their count
  symbol  u32 address, u32 prefix token offset (NONE: none), u32 leaf token
          offset, sorted by address in a region; a leaf NONE ends the symbol
          before (data or padding up to the next one: no name there)
  tokens  NUL-terminated names: "daPly_c::update_swim_turn" is the prefix
          "daPly_c" and the leaf "update_swim_turn" (a class's methods share
          their prefix)

A table past the end of a 16 MB card (128 Mbit): the ROM grows to a 256 Mbit
card's 32 MB, blank (0xff) up to its end as a real card, before the table goes
in; the header's device capacity (0x14) becomes 8 and its CRC (0x15e) is set
again. SYM_OFF still follows the header's used size: the game reads the table
with the card's 32-bit addresses, nothing changes there.

Offsets are from the table's start. A region whose overlays share addresses
is told apart at crash time by the overlay file the game loaded there
(_ISDbgLib_RegistOverlayInfo gives its ROM offset). Run again on the same
ROM, it writes the same bytes.
"""
import os
import re
import struct
import sys

MAGIC = b"CSYM"
VERSION = 2
OV_MAIN = 0xFFFF
OV_ITCM = 0xFFFE
NONE = 0xFFFFFFFF
HDR_USED_SIZE = 0x80     # the ROM header's used size
HDR_FAT = 0x48           # FAT offset, size
HDR_OVT9 = 0x50          # ARM9 overlay table offset, size
SIGNATURE = 0x88         # the download play signature after the used size
PAGE = 0x200
OVT_ENTRY = 32           # id, ram, ram size, bss, sinit start, end, file id, flags
BLANK = 0xFF
HDR_CAPACITY = 0x14      # the device capacity: 128 KB << n (7: 16 MB, 8: 32 MB)
CARD_256MBIT = 8
HDR_CRC = 0x15E          # the CRC-16 of the header's bytes before it
HEADER = struct.Struct("<4sHHIIHH")
REGION = struct.Struct("<HHIIIII")
SYMBOL = struct.Struct("<III")

LINE = re.compile(r"^  ([0-9A-F]{8}) ([0-9A-F]{8}) \.(?:text|itcm)\s+(.+?)\t")
SECTION = re.compile(r"^# \.(arm9|itcm|ov(\d{3}))\s*$")
MEMMAP = re.compile(r"^  ([0-9A-F]{8}) [0-9A-F]{8} ([0-9A-F]{8}) (ARM9|ITCM|OV(\d{3}))\s*$")


def sym_offset(rom):
    used = struct.unpack_from("<I", rom, HDR_USED_SIZE)[0]
    return (used + SIGNATURE + PAGE - 1) & ~(PAGE - 1)


def header_crc(rom):
    """the header's CRC-16 (0xffff, polynomial 0xa001: ndstool's and the BIOS's), of its bytes 0x000-0x15d"""
    crc = 0xFFFF
    for b in rom[:HDR_CRC]:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc


def short_name(name):
    """the name without its parameters: "f(int)" -> "f" (and "operator()")"""
    if name.startswith("operator()"):
        return name
    i = name.find("(")
    return name if i < 0 else name[:i]


def read_map(path):
    """{section: [(addr, size, name)]}, {section: (start, end)}"""
    syms, ranges, sec = {}, {}, None
    for line in open(path, encoding="latin-1"):
        m = SECTION.match(line)
        if m:
            sec = "main" if m.group(1) == "arm9" else ("itcm" if m.group(1) == "itcm" else int(m.group(2)))
            continue
        m = MEMMAP.match(line)
        if m:
            start, size = int(m.group(1), 16), int(m.group(2), 16)
            key = "main" if m.group(3) == "ARM9" else ("itcm" if m.group(3) == "ITCM" else int(m.group(4)))
            ranges[key] = (start, start + size)
            continue
        m = LINE.match(line)
        if m and sec is not None and int(m.group(2), 16) != 0:
            name = short_name(m.group(3).strip())
            if name and not name.startswith("$"):
                syms.setdefault(sec, []).append((int(m.group(1), 16), int(m.group(2), 16), name))
    return syms, ranges


def coop_proto(coop_h=None):
    """COOP_PROTO from include/coop.h (next to tools/, here and in the decomp's copy)"""
    path = coop_h or os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "include", "coop.h")
    m = re.search(r"^#define COOP_PROTO\s+(0x[0-9A-Fa-f]+)", open(path).read(), re.M)
    if not m:
        sys.exit(f"!! crash_syms: no COOP_PROTO in {path}")
    return int(m.group(1), 16)


def proto_name(proto):
    """0x0135 -> "v1.3.5" (a digit a nibble, as the game shows it)"""
    return f"v{(proto >> 8) & 15}.{(proto >> 4) & 15}.{proto & 15}"


def overlay_files(rom):
    """{overlay id: its file's ROM offset}"""
    fat, _ = struct.unpack_from("<II", rom, HDR_FAT)
    ovt, ovt_len = struct.unpack_from("<II", rom, HDR_OVT9)
    out = {}
    for i in range(ovt_len // OVT_ENTRY):
        ov_id = struct.unpack_from("<I", rom, ovt + i * OVT_ENTRY)[0]
        file_id = struct.unpack_from("<I", rom, ovt + i * OVT_ENTRY + 24)[0]
        out[ov_id] = struct.unpack_from("<I", rom, fat + file_id * 8)[0]
    return out


def build(syms, ranges, ov_files, proto):
    tokens, token_off = bytearray(), {}

    def tok(s):
        if s not in token_off:
            token_off[s] = len(tokens)
            tokens.extend(s.encode("latin-1", "replace") + b"\0")
        return token_off[s]

    keys = ["main", "itcm"] + sorted(k for k in syms if isinstance(k, int))
    regions, entries = [], []
    for k in keys:
        if k not in syms or k not in ranges:
            continue
        rows = sorted(set(syms[k]))
        first, end = len(entries), 0
        for i, (addr, size, name) in enumerate(rows):
            end = max(end, addr + size)
            if entries[first:] and entries[-1][0] == addr:
                continue  # (two names at one address: the first)
            pre, _, leaf = name.rpartition("::")
            entries.append((addr, tok(pre) if pre else NONE, tok(leaf)))
            if i + 1 == len(rows) or rows[i + 1][0] > end:
                entries.append((end, NONE, NONE))
        ov = OV_MAIN if k == "main" else OV_ITCM if k == "itcm" else k
        regions.append((ov, ranges[k][0], ranges[k][1], 0 if isinstance(k, str) else ov_files[k], first, len(entries) - first))
    syms_at = HEADER.size + REGION.size * len(regions)
    tokens_at = syms_at + SYMBOL.size * len(entries)
    out = bytearray(HEADER.pack(MAGIC, VERSION, len(regions), tokens_at, len(tokens), proto, 0))
    for ov, start, end, rom_off, first, n in regions:
        out += REGION.pack(ov, 0, start, end, rom_off, syms_at + first * SYMBOL.size, n)
    for e in entries:
        out += SYMBOL.pack(*e)
    return bytes(out + tokens)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__.split("\n")[0])
    xmap, rom_path = sys.argv[1:]
    rom = bytearray(open(rom_path, "rb").read())
    syms, ranges = read_map(xmap)
    proto = coop_proto()
    blob = build(syms, ranges, overlay_files(rom), proto)
    at = sym_offset(rom)
    big = 0x20000 << CARD_256MBIT
    if at + len(blob) > len(rom) and len(rom) < big and at + len(blob) <= big:
        # (coordinator 26/12 10:10, B 10:12: a 256 Mbit card, blank as a real one up to its 32 MB, then the table)
        rom.extend(bytes([BLANK]) * (big - len(rom)))
        rom[HDR_CAPACITY] = max(rom[HDR_CAPACITY], CARD_256MBIT)
        struct.pack_into("<H", rom, HDR_CRC, header_crc(rom))
        print(f"crash_syms: the ROM grown to {big >> 20} MB (header capacity {rom[HDR_CAPACITY]}, its CRC 0x{header_crc(rom):04x})")
    if at + len(blob) > len(rom):
        sys.exit(f"!! crash_syms: {len(blob)} bytes do not fit after 0x{at:x} (ROM {len(rom)})")
    if any(b != BLANK for b in rom[at:]) and rom[at:at + 4] != MAGIC:
        sys.exit(f"!! crash_syms: the ROM is not blank at 0x{at:x}")
    rom[at:] = blob + bytes([BLANK]) * (len(rom) - at - len(blob))
    open(rom_path, "wb").write(rom)
    print(f"crash_syms: {proto_name(proto)}, {len(blob) // 1024} KB at 0x{at:x}, {len(rom) - at - len(blob)} bytes left")


if __name__ == "__main__":
    main()
