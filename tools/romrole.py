#!/usr/bin/env python3
"""romrole.py ROM host|guest|none: the test role of a ROM copy (Coop_AutoRole).

Byte 0x15 of the cartridge header (reserved, 0 on a real card) = 1 host,
2 guest, 0 none; the header CRC (0x15E, over 0x000..0x15D) is redone.
A host copy goes through the title screens, takes VS (co-op) with file 1 and
starts the lobby once the guest is in; a guest copy takes Join."""
import sys

def crc16(data):
    c = 0xFFFF
    for b in data:
        c ^= b
        for _ in range(8):
            c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
    return c

path, role = sys.argv[1], sys.argv[2]
v = {"none": 0, "host": 1, "guest": 2}[role]
with open(path, "r+b") as f:
    h = bytearray(f.read(0x160))
    h[0x15] = v
    h[0x15E:0x160] = crc16(h[:0x15E]).to_bytes(2, "little")
    f.seek(0)
    f.write(h)
print(f"{path}: role {role}")
