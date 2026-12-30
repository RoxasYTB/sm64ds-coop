#!/usr/bin/env python3
"""The USA patch's target: the co-op ROM with the USA game's texts, in English always. Usage: make_usa.py COOP USA OUT

COOP is a built co-op ROM, USA the USA (Rev 1) game. The code is COOP's to the byte: its header marked revision 1 (0x1E),
which link_init reads (mods/wireless_session.cpp: English whatever the DS's language), and the English messages the USA
game writes otherwise (its credits, a few spaces) taken from it. Our own messages stay."""
import pathlib, struct, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import message_bank as MB

BANK, USA_BANK = "data/message/msg_data_eng.bin", "data/message/msg_data_nes.bin"
OURS = {5, 6, 7, 8, 9, 10, 11, 21, 680}  # (add_coop_messages.py)

def files(rom):
    """path -> file id"""
    fnt = struct.unpack_from("<I", rom, 0x40)[0]
    out = {}
    def walk(d, pre):
        o, fid, _ = struct.unpack_from("<IHH", rom, fnt + 8 * (d & 0xFFF))
        q = fnt + o
        while rom[q]:
            n = rom[q]
            name = rom[q + 1:q + 1 + (n & 127)].decode("latin1")
            q += 1 + (n & 127)
            if n & 128:
                walk(struct.unpack_from("<H", rom, q)[0], pre + name + "/")
                q += 2
            else:
                out[pre + name] = fid
                fid += 1
    walk(0xF000, "")
    return out

def span(rom, fid): return struct.unpack_from("<2I", rom, struct.unpack_from("<I", rom, 0x48)[0] + 8 * fid)

def crc16(b):
    c = 0xFFFF
    for x in b:
        c ^= x
        for _ in range(8):
            c = c >> 1 ^ (0xA001 if c & 1 else 0)
    return c

def main():
    coop, usa = (pathlib.Path(p).read_bytes() for p in sys.argv[1:3])
    assert usa[0x0C:0x10] == b"ASME" and usa[0x1E] == 1, "not the USA Rev 1 game"
    fc, fu = files(coop), files(usa)
    a, b = span(coop, fc[BANK])
    ua, ub = span(usa, fu[USA_BANK])
    ours, theirs = MB.parse_bank(coop[a:b], "eng"), MB.parse_bank(usa[ua:ub], "nes")
    n = 0
    for m, u in zip(ours["messages"], theirs["messages"]):
        if m["index"] in OURS:
            continue
        if (m["text"], m["info_hex"]) != (u["text"], u["info_hex"]):
            m["text"], m["info_hex"] = u["text"], u["info_hex"]
            n += 1
    bank = MB.build_bank(ours)
    rom = bytearray(coop)
    room = min(s for s, e in (span(coop, i) for i in range(struct.unpack_from("<I", coop, 0x4C)[0] // 8)) if s >= b) - a
    assert len(bank) <= room, (len(bank), room)
    rom[a:a + room] = bank + b"\xFF" * (room - len(bank))
    struct.pack_into("<I", rom, struct.unpack_from("<I", coop, 0x48)[0] + 8 * fc[BANK] + 4, a + len(bank))
    rom[0x1E] = 1
    struct.pack_into("<H", rom, 0x15E, crc16(rom[:0x15E]))
    pathlib.Path(sys.argv[3]).write_bytes(rom)
    print(f"{n} messages from the USA game, bank {b - a} -> {len(bank)} (room {room})")

main()
