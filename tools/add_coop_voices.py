#!/usr/bin/env python3
"""Append Peach's calls of the heroes by their names to the game's sound file.

At the ending with several players she calls each by his name: player 1 twice,
as "Yoshi!" in the game (when she wakes up, -1, and at the castle's door, -2),
and every hero before his kiss (-k; a Yoshi's: -k1 to -k4, one for each Yoshi).
assets/voice/<name>.adpcm: DS ADPCM, mono, 24 kHz (its 4-byte header, then the
data), SLOT - 12 bytes at most; a synthetic voice made for the mod, none of the
game's own. To change one, replace its file.

They go after sound_data.sdat's own end (its header's size, left as it is: the
sound library never sees them), one slot each, a wave as the DS's sound driver
reads it (SNDWaveData: 12 bytes, then the clip); mods/extra/coop_world/w_fin.inc
reads them there one at a time (coop_fin_clip; COOP_FIN_CLIP is SLOT).
Idempotent: the retail file is kept in extracted/originals/.
"""
import os, pathlib, shutil, struct

REPO = pathlib.Path(__file__).resolve().parent.parent
SDAT = REPO / "extracted/dsd/files/data/sound_data.sdat"
ORIG = REPO / "extracted/originals/data/sound_data.sdat"
CLIPS = REPO / "coop_assets/voice"     # (build.sh copies our assets/ there)
SLOT = 0x2400
RATE = 24000
NAMES = [f"{n}-{k}" for n in ("mario", "luigi", "wario") for k in ("1", "2", "k")] + [  # (by character number)
    f"yoshi-{k}" for k in ("1", "2", "k1", "k2", "k3", "k4")]


def main():
    if not ORIG.is_file():
        ORIG.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(SDAT, ORIG)
    raw = ORIG.read_bytes()
    assert raw[:4] == b"SDAT" and struct.unpack_from("<I", raw, 8)[0] == len(raw), "sound_data.sdat: not the retail file"
    out = bytearray(raw)
    for name in NAMES:
        clip = (CLIPS / f"{name}.adpcm").read_bytes()
        assert len(clip) % 4 == 0 and len(clip) <= SLOT - 12, f"{name}: {len(clip)} bytes"
        wave = struct.pack("<BBHHHI", 2, 0, RATE, 16756991 // RATE, 1, len(clip) // 4 - 1) + clip
        out += wave.ljust(SLOT, b"\0")
    if SDAT.read_bytes() == out:
        return  # (its mtime kept: the build stays incremental)
    tmp = SDAT.with_name(SDAT.name + ".part")
    tmp.write_bytes(out)
    os.replace(tmp, SDAT)  # (a new file: the ROM stage hard-links these)
    print(f"sound_data.sdat {len(raw)} -> {len(out)} written")


main()
