"""Faster pyelftools for the build's ELF32 little-endian objects.

The link checks (initialized_boundaries, lcf_interior, relative_pins, ...) walk
the symbol tables of the ~1400 link objects many times; pyelftools parses every
section header and symbol through `construct`, ~100 s of a mod build. install()
replaces, for ELF32 little-endian files only, the header / symbol / string
parsing with struct.unpack on the file's bytes (read once per ELFFile), and
shares the ELFStructs of identical (class, endian, type, machine, osabi). The
returned objects are the same pyelftools types holding equal Containers (same
keys, order, values), so callers see no difference; `python3 tools/elf_fast.py
FILE...` checks that against stock pyelftools.
"""
import struct

from elftools.construct import Enum, ULInt8
from elftools.elf import enums as _E
from elftools.elf import elffile as _EF
from elftools.elf import sections as _S
from elftools.construct.lib.container import Container

_ORIG = {}
_SHDR = struct.Struct("<10I")
_SYM = struct.Struct("<IIIBBH")


def _dec(mapping):
    a = Enum(ULInt8("x"), **mapping)
    return lambda v, _d=a._decode: _d(v, None)


_BIND = _dec(_E.ENUM_ST_INFO_BIND)
_TYPE = _dec(_E.ENUM_ST_INFO_TYPE)
_LOCAL = _dec(_E.ENUM_ST_LOCAL)
_VIS = _dec(_E.ENUM_ST_VISIBILITY)
_SHNDX = _dec(_E.ENUM_ST_SHNDX)


def _fast(elf):
    return elf.elfclass == 32 and elf.little_endian


def _buf(elf):
    b = elf.__dict__.get("_fast_buf")
    if b is None:
        s = elf.stream
        if hasattr(s, "getvalue"):
            b = s.getvalue()
        else:
            pos = s.tell()
            s.seek(0)
            b = s.read()
            s.seek(pos)
        elf._fast_buf = b
    return b


_STRUCTS = {}


def _init(self, stream, stream_loader=None):
    self.stream = stream
    self.stream.seek(0, 2)
    self.stream_len = self.stream.tell()
    self._identify_file()
    key0 = (self.little_endian, self.elfclass)
    basic = _STRUCTS.get(key0)
    if basic is None:
        basic = _EF.ELFStructs(little_endian=self.little_endian, elfclass=self.elfclass)
        basic.create_basic_structs()
        _STRUCTS[key0] = basic
    self.structs = basic
    self.header = self._parse_elf_header()
    key = key0 + (self["e_type"], self["e_machine"], self["e_ident"]["EI_OSABI"])
    adv = _STRUCTS.get(key)
    if adv is None:
        adv = _EF.ELFStructs(little_endian=self.little_endian, elfclass=self.elfclass)
        adv.create_basic_structs()
        adv.create_advanced_structs(*key[2:])
        _STRUCTS[key] = adv
    self.structs = adv
    self.stream.seek(0)
    self.e_ident_raw = self.stream.read(16)
    self.stream_loader = stream_loader


def _get_section_header(self, n):
    if not _fast(self):
        return _ORIG["shdr"](self, n)
    cache = self.__dict__.setdefault("_fast_shdr", {})
    h = cache.get(n)
    if h is None:
        pos = self._section_offset(n)
        buf = _buf(self)
        if pos > self.stream_len or pos + 40 > len(buf):
            return _ORIG["shdr"](self, n)
        v = _SHDR.unpack_from(buf, pos)
        dec = self.__dict__.get("_fast_shtype")
        if dec is None:
            a = self.structs.Elf_Shdr.subcons[1]
            dec = self._fast_shtype = lambda x, _d=a._decode: _d(x, None)
        h = cache[n] = (v[0], dec(v[1])) + v[2:]
    return Container(sh_name=h[0], sh_type=h[1], sh_flags=h[2], sh_addr=h[3], sh_offset=h[4],
                     sh_size=h[5], sh_link=h[6], sh_info=h[7], sh_addralign=h[8], sh_entsize=h[9])


def _section_offset(self, n):
    if not _fast(self):
        return _ORIG["off"](self, n)
    ok = self.__dict__.get("_fast_offok")
    if ok is None:
        ok = self._fast_offok = (self["e_shentsize"], self["e_shoff"])
        _ORIG["off"](self, 0)  # the e_shentsize check, once
    return ok[1] + n * ok[0]


def _get_section(self, n, type=None):
    if not _fast(self) or type:
        return _ORIG["sec"](self, n, type)
    cache = self.__dict__.setdefault("_fast_sec", {})
    s = cache.get(n)
    if s is None:
        s = cache[n] = self._make_section(self._get_section_header(n))
    return s


def _get_string(self, offset):
    if not _fast(self.elffile):
        return _ORIG["str"](self, offset)
    buf = _buf(self.elffile)
    pos = self["sh_offset"] + offset
    if pos > len(buf):
        pos = len(buf)
    end = buf.find(b"\x00", pos)
    if end < 0:  # unterminated: parse_cstring_from_stream gives None -> ''
        return ""
    s = buf[pos:end]
    return s.decode("utf-8", errors="replace") if s else ""


def _sym_rows(self):
    rows = self.__dict__.get("_fast_rows")
    if rows is None:
        buf = _buf(self.elffile)
        off, n = self["sh_offset"], self.num_symbols()
        if self["sh_entsize"] != 16 or off + 16 * n > len(buf):
            return None
        rows = self._fast_rows = list(_SYM.iter_unpack(buf[off:off + 16 * n]))
    return rows


def _make_symbol(self, r):
    st_name, value, size, info, other, shndx = r
    entry = Container(
        st_name=st_name, st_value=value, st_size=size,
        st_info=Container(bind=_BIND(info >> 4), type=_TYPE(info & 15)),
        st_other=Container(local=_LOCAL(other >> 5), visibility=_VIS(other & 7)),
        st_shndx=_SHNDX(shndx),
    )
    return _S.Symbol(entry, self.stringtable.get_string(st_name))


def _symbols(self):
    """The table's Symbol objects, built once per section object (callers only read them)."""
    syms = self.__dict__.get("_fast_syms")
    if syms is None:
        rows = _sym_rows(self)
        if rows is None:
            return None
        syms = self._fast_syms = [_make_symbol(self, r) for r in rows]
    return syms


def _get_symbol(self, n):
    if not _fast(self.elffile):
        return _ORIG["sym"](self, n)
    syms = _symbols(self)
    if syms is None or not 0 <= n < len(syms):
        return _ORIG["sym"](self, n)
    return syms[n]


def _iter_symbols(self):
    syms = _symbols(self) if _fast(self.elffile) else None
    if syms is None:
        yield from _ORIG["iter"](self)
        return
    yield from syms


def share_parsed(modules):
    """In these modules, `ELFFile(io.BytesIO(raw))` returns one shared ELFFile
    per distinct content (the link checks re-parse the same ~1400 objects up to
    a dozen times). Returns the undo function; call it when the checks end."""
    import io
    cache = {}

    def ELFFile(stream, *a, **k):
        if a or k or type(stream) is not io.BytesIO:
            return _EF.ELFFile(stream, *a, **k)
        raw = stream.getvalue()
        elf = cache.get(raw)
        if elf is None:
            elf = cache[raw] = _EF.ELFFile(stream)
        return elf

    saved = [(m, m.ELFFile) for m in modules if getattr(m, "ELFFile", None) is _EF.ELFFile]
    for m, _ in saved:
        m.ELFFile = ELFFile

    def undo():
        for m, f in saved:
            m.ELFFile = f
        cache.clear()
    return undo


def install():
    if _ORIG:
        return
    _ORIG["init"] = _EF.ELFFile.__init__
    _ORIG["shdr"] = _EF.ELFFile._get_section_header
    _ORIG["off"] = _EF.ELFFile._section_offset
    _ORIG["sec"] = _EF.ELFFile.get_section
    _ORIG["str"] = _S.StringTableSection.get_string
    _ORIG["sym"] = _S.SymbolTableSection.get_symbol
    _ORIG["iter"] = _S.SymbolTableSection.iter_symbols
    _EF.ELFFile.__init__ = _init
    _EF.ELFFile._get_section_header = _get_section_header
    _EF.ELFFile._section_offset = _section_offset
    _EF.ELFFile.get_section = _get_section
    _S.StringTableSection.get_string = _get_string
    _S.SymbolTableSection.get_symbol = _get_symbol
    _S.SymbolTableSection.iter_symbols = _iter_symbols


def uninstall():
    if not _ORIG:
        return
    _EF.ELFFile.__init__ = _ORIG.pop("init")
    _EF.ELFFile._get_section_header = _ORIG.pop("shdr")
    _EF.ELFFile._section_offset = _ORIG.pop("off")
    _EF.ELFFile.get_section = _ORIG.pop("sec")
    _S.StringTableSection.get_string = _ORIG.pop("str")
    _S.SymbolTableSection.get_symbol = _ORIG.pop("sym")
    _S.SymbolTableSection.iter_symbols = _ORIG.pop("iter")
    _ORIG.clear()


def _dump(path):
    """Everything the fast paths produce, as plain data."""
    def c(x):
        return [(k, c(v)) for k, v in x.items()] if isinstance(x, Container) else (type(x).__name__, x)
    import io
    raw = open(path, "rb").read()
    out = []
    for elf in (_EF.ELFFile(io.BytesIO(raw)), _EF.ELFFile(open(path, "rb"))):
        out.append(("hdr", c(elf.header), elf.e_ident_raw, elf.num_sections()))
        for i, s in enumerate(elf.iter_sections()):
            out.append((i, type(s).__name__, s.name, c(s.header)))
            if isinstance(s, _S.SymbolTableSection):
                syms = list(s.iter_symbols())
                out.append([(x.name, c(x.entry)) for x in syms])
                out.append([(s.get_symbol(j).name, c(s.get_symbol(j).entry)) for j in range(s.num_symbols())])
        out.append(sorted(elf._section_name_map.items()))
        elf.stream.close() if not isinstance(elf.stream, io.BytesIO) else None
    return out


if __name__ == "__main__":
    import sys
    bad = 0
    for p in sys.argv[1:]:
        uninstall()
        a = _dump(p)
        install()
        b = _dump(p)
        if a != b:
            bad += 1
            print("DIFF", p)
    print(f"{len(sys.argv) - 1} file(s), {bad} difference(s)")
    sys.exit(1 if bad else 0)
