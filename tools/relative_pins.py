"""Turn the absolute symbol pins of arm9.lcf into position-relative ones.

The generated linker command file defines thousands of labels as
`name = 0x<retail address>;` (labels inside source-built or gap objects that no
object exports). Those only stay right while every object keeps its retail
address. To let code grow or shrink, each pin is re-expressed against the end
of the object contribution that holds it:

        obj.o(.sec)
        name = . - 0x<end - addr>;

so the label follows its object wherever the linker puts it.

`patch(lcf, map_path, objects_txt)` needs the xMAP of a link of the SAME lcf
made with retail addresses (the padded link): that map tells which contribution
holds each address. Returns (converted, kept) counts. Pins whose holder cannot be
found stay absolute and are listed in `kept`.
"""
import bisect
import pathlib
import re

from elftools.elf.elffile import ELFFile

PIN = re.compile(r"^(\s+)([A-Za-z_.$@][\w.$@]*) = 0x([0-9a-fA-F]{8});\s*$")
SEC_HDR = re.compile(r"^    (\.[A-Za-z0-9_]+) : \{")
CONTRIB = re.compile(r"^\s+([^\s()]+\.o)\((\.[A-Za-z0-9_.]+)\)\s*$")
MAP_LINE = re.compile(r"^  ([0-9A-F]{8}) [0-9A-F]{8} (\.\S+)\s+(\S+)\t\((\S+\.o)\)")


def _section_sizes(objects_txt):
    sizes = {}
    for line in pathlib.Path(objects_txt).read_text(encoding="utf-8").splitlines():
        p = line.strip()
        if not p:
            continue
        path = pathlib.Path(p)
        try:
            with open(path, "rb") as f:
                e = ELFFile(f)
                for s in e.iter_sections():
                    if s.name.startswith("."):
                        sizes[(path.name, s.name)] = sizes.get((path.name, s.name), 0) + s["sh_size"]
        except (OSError, Exception):
            continue
    return sizes


def _contributions(map_path):
    """{output_section: sorted [(start, obj, sec)]} from the xMAP."""
    out, cur, prev = {}, None, None
    for line in pathlib.Path(map_path).read_text(encoding="latin-1").splitlines():
        if line.startswith("# ."):
            cur = line[2:].strip()
            out.setdefault(cur, [])
            prev = None
            continue
        m = MAP_LINE.match(line)
        if m and cur:
            key = (m[4], m[2])
            if key != prev:  # a new contribution starts at its first listed row
                out[cur].append((int(m[1], 16), m[4], m[2]))
                prev = key
    for v in out.values():
        v.sort()
    return out


def patch(lcf, map_path, objects_txt, link, mod_objs=()):
    """`link(lcf_path) -> elf_path` links a scratch copy, used to read the real
    end of each holder contribution through marker symbols."""
    lcf = pathlib.Path(lcf)
    lines = lcf.read_text(encoding="utf-8").splitlines()
    contribs = _contributions(map_path)
    where, sec = {}, None
    for i, l in enumerate(lines):
        m = SEC_HDR.match(l)
        if m:
            sec = m[1]
            continue
        m = CONTRIB.match(l)
        if m and sec:
            where[(sec, m[1], m[2])] = i
    pins, kept, sec = [], [], None  # (line, name, addr, holder line)
    for i, l in enumerate(lines):
        m = SEC_HDR.match(l)
        if m:
            sec = m[1]
            continue
        m = PIN.match(l)
        if not m or sec is None or m[2] == ".":
            continue
        name, addr = m[2], int(m[3], 16)
        lst = [c for c in contribs.get(sec, []) if (sec, c[1], c[2]) in where]
        k = bisect.bisect_right([c[0] for c in lst], addr) - 1
        if k < 0:
            kept.append(name)
            continue
        pins.append((i, name, addr, where[(sec, lst[k][1], lst[k][2])]))
    holders = sorted({p[3] for p in pins})
    # the `. = 0x<addr>;` padding: after a mod object it only keeps retail
    # addresses (dropped); anywhere else it reserves memory no object provides
    # (bss tails, gaps), so it becomes a relative reservation of the same size
    import os
    keep_secs = [x for x in os.environ.get("COOP_RELOC_KEEP_SECS", "").split(",") if x]  # debug bisection
    pads, last, lastsec = {}, None, None
    for i, l in enumerate(lines):
        m = CONTRIB.match(l)
        if m:
            last, lastsec = m[1], m[2]
        m = PIN.match(l)
        if m and m[2] == ".":
            only = os.environ.get("COOP_RELOC_ONLY", "")  # debug bisection: drop only these mods' padding
            dropme = last in mod_objs and not any(lastsec.startswith(k) for k in keep_secs)
            if only:
                dropme = dropme and f"{last}({lastsec})" in only.split(",")
            pads[i] = (int(m[3], 16), dropme)
    # pass 1: markers after each holder, link with the retail layout, read them
    tmp = lcf.with_suffix(".markers.lcf")
    out = []
    for i, l in enumerate(lines):
        out.append(l)
        if i in holders:
            out.append(f"        __pinend_{i} = .;")
    out = []
    for i, l in enumerate(lines):
        if i in pads:
            out.append(f"        __padpre_{i} = .;")
        out.append(l)
        if i in holders:
            out.append(f"        __pinend_{i} = .;")
    tmp.write_text("\n".join(out) + "\n", encoding="utf-8")
    elf = link(tmp)
    ends = {}
    with open(elf, "rb") as f:
        for sym in ELFFile(f).get_section_by_name(".symtab").iter_symbols():
            if sym.name.startswith("__pinend_"):
                ends[int(sym.name[9:])] = sym["st_value"]
            elif sym.name.startswith("__padpre_"):
                ends[-int(sym.name[9:]) - 1] = sym["st_value"]
    # pass 2: the pins, relative to those ends
    drop, inserts = set(), {}
    for i, name, addr, h in pins:
        if h not in ends:
            kept.append(name)
            continue
        d = ends[h] - addr
        expr = f". - 0x{d:x}" if d >= 0 else f". + 0x{-d:x}"
        inserts.setdefault(h, []).append(f"        {name} = {expr};")
        drop.add(i)
    reserved = 0
    pin_addrs = sorted(p[2] for p in pins)
    for i, (to, is_mod) in pads.items():
        drop.add(i)
        pre = ends[-i - 1]
        k = bisect.bisect_left(pin_addrs, pre)
        holds_pin = k < len(pin_addrs) and pin_addrs[k] < to
        if not is_mod or holds_pin:
            inserts.setdefault(i, []).append(f"        . = . + 0x{to - pre:x};")
            reserved += 1
    out = []
    for i, l in enumerate(lines):
        if i in drop:
            out.extend(inserts.get(i, ()))
            continue
        out.append(l)
        out.extend(inserts.get(i, ()))
    lcf.write_text("\n".join(out) + "\n", encoding="utf-8")
    print(f"      reloc: {reserved} padding run(s) kept as reservations, {len(pads) - reserved} dropped")
    return len(drop), kept


if __name__ == "__main__":
    import sys
    sys.path.insert(0, str(pathlib.Path(__file__).parent))
    import fast_mod_build as F
    def link(p):
        ld = ["-proc", "arm946e", "-nostdlib", "-interworking", "-m", F.entry_symbol(), "-map", "closure,unused",
              "-msgstyle", "gcc", "-nodead"]
        o = F.BUILD / "pins_link.o"
        F.run([*F.launcher(), str(F.LD), *ld, f"@{F.BUILD / 'objects.txt'}", str(p), "-o", str(o)], "mwldarm pins")
        return o
    n, kept = patch(sys.argv[1], sys.argv[2], sys.argv[3], link)
    print(f"converted {n}, kept {len(kept)}")
    for k in kept[:40]:
        print("  kept", k)
