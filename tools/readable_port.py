#!/usr/bin/env python3
"""The co-op's files on the readable decomp: its rename registers replayed on our files.

The readable decomp (sm64ds-decomp-readable) is tangosdev/sm64ds-decomp d26f276 with its
placeholders renamed. Every rename is a row of a register, symbols/renames/Nk.tsv:

    MODULE  ADDR  OLD  NEW  EVIDENCE      a symbol, by module and address
    type    -     OLD  NEW  EVIDENCE      a type or a struct member
    move    -     OLD  NEW                a source file moved (path to path)

This tool reads those registers and applies them to files that are not in the decomp:
mods/, mods/extra/, include/coop*.h, config/, tools/, lab/. Nothing is renamed by hand.

    readable_port.py names [--decomp DIR] FILE...     rewrite FILEs in place
    readable_port.py check [--decomp DIR] FILE...     list the old names left in FILEs
    readable_port.py stats [--decomp DIR]             what the registers hold

The co-op builds on the readable decomp only: mods/*.cpp are its files with our changes
(their tangosdev originals were merged with the readable ones once, in the port). A
branch still written in the tangosdev names (one started before the port) is brought
over with `names` on its files, before or after the merge.

Replaying is idempotent: every old name goes to its final name, and no final name is an
old name, so a second run changes nothing. Newer registers or a newer co-op tree: run
`names` again on the files.

How a register row is replayed (the same rules as the decomp's tools/readable/rename.py):
  * a symbol: its exact old spelling (mangled C++ included) becomes the new one, and its
    source identifier (the leaf of the mangled name) is renamed as a whole word,
    comments included, but not inside a path or a file name;
  * rows that chain (A -> B in one register, B -> C later) are composed per address, so
    every old name goes straight to its final one, in one pass (no rename is applied
    twice);
  * a type or member: the word, and the length-prefixed component of mangled names;
  * a member registered with its class (daPly_c::unk_6ee): the bare member, only in a
    file that defines methods of that class (the same placeholder is in several classes,
    each renamed its own way; a file defining two that disagree keeps it);
  * a move: the path (any extension of the same stem: .c, .cpp, .o), and the bare file
    name or object name (func_0204547c.o) when it names only that file.
The decomp's own symbols.txt is the check: every final name must be the name the
readable decomp gives that address (`stats` prints the count).
"""
import argparse
import collections
import pathlib
import re
import sys

REPO = pathlib.Path(__file__).resolve().parent.parent
DEFAULT_DECOMP = REPO.parent / "sm64ds-deps" / "decomp-readable"

IDENT = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
WORD = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
SRC_EXT = (".cpp", ".c", ".h", ".o", ".s")


# ---- Itanium mangling: the length-prefixed source names of a symbol -----------------

def components(mangled):
    """[(start, end, name)] of the length-prefixed identifiers of a mangled symbol."""
    out, i, n = [], 0, len(mangled)
    while i < n:
        if mangled[i].isdigit() and (i == 0 or not mangled[i - 1].isdigit()):
            j = i
            while j < n and mangled[j].isdigit():
                j += 1
            ln = int(mangled[i:j])
            if 0 < ln <= n - j:
                name = mangled[j:j + ln]
                if IDENT.fullmatch(name):
                    out.append((i, j + ln, name))
                    i = j + ln
                    continue
        i += 1
    return out


def leaf(symbol):
    """The source identifier a symbol is spelled by (rename.py's leaf_identifier)."""
    base = symbol.split("$", 1)[0]
    if not base.startswith("_Z"):
        return base
    if base.startswith("_ZN"):
        i = 3
        while i < len(base) and base[i] in "rVK":
            i += 1
        last = None
        while i < len(base) and base[i] != "E":
            if base[i].isdigit():
                j = i
                while base[j].isdigit():
                    j += 1
                ln = int(base[i:j])
                last = base[j:j + ln]
                i = j + ln
            elif base[i:i + 2] in ("St", "Sa", "Sb", "Ss"):
                i += 2
            else:   # a constructor, destructor, template or operator: no leaf to rename
                return None
        return last
    i = 3 if base.startswith("_ZL") else 2
    m = re.match(r"(\d+)", base[i:])
    if not m:
        return None
    return base[i + len(m[1]):i + len(m[1]) + int(m[1])]


def swap_components(mangled, words):
    """Every component of `mangled` found in `words` replaced (length prefix redone)."""
    comps = components(mangled)
    if not any(c[2] in words for c in comps):
        return mangled
    out, last = [], 0
    for start, end, name in comps:
        if name in words:
            new = words[name]
            out.append(mangled[last:start] + f"{len(new)}{new}")
            last = end
    out.append(mangled[last:])
    return "".join(out)


# ---- the registers ------------------------------------------------------------------

def read_rows(files):
    rows = []
    for f in files:
        for line in pathlib.Path(f).read_text(encoding="utf-8").splitlines():
            p = line.split("\t")
            if len(p) >= 4 and not line.startswith(("#", "module\t")):
                rows.append(p)
    return rows


class Registers:
    """The renames, from the decomp's registers."""
    def __init__(self, decomp):
        self.decomp = pathlib.Path(decomp)
        rows = read_rows(sorted((self.decomp / "symbols" / "renames").glob("*.tsv")))
        if not rows:
            sys.exit(f"!! no registers in {self.decomp}/symbols/renames")
        self.rows = rows
        # symbols: per (module, address), compose the chain old -> ... -> final
        by_key = collections.defaultdict(list)
        types, moves = [], []
        for p in rows:
            if p[0] == "move":
                moves.append((p[2], p[3]))
            elif p[0] == "type":
                types.append((p[2], p[3]))
            else:
                mod = "main" if p[0] == "arm9" else p[0]
                by_key[(mod, int(p[1], 16))].append((p[2], p[3]))
        self.symbols = {}          # exact old symbol -> final symbol
        self.key_of = {}           # final symbol -> (module, address)
        for key, chain in by_key.items():
            for old, new in self._compose(chain).items():
                if old != new:
                    self.symbols[old] = new
                    self.key_of[new] = key
        self.types = self._compose(types)
        self.moves = self._compose(moves)
        # one row per renamed thing, first name -> final name
        self.final_rows = []
        for (mod, addr), chain in sorted(by_key.items()):
            news = {n for _, n in chain}
            comp = self._compose(chain)
            for old in [o for o, _ in chain if o not in news]:
                if comp[old] != old:
                    self.final_rows.append([mod, f"0x{addr:08x}", old, comp[old]])
        for kind, pairs, comp in (("type", types, self.types), ("move", moves, self.moves)):
            news = {n for _, n in pairs}
            for old in dict.fromkeys(o for o, _ in pairs if o not in news):
                if comp[old] != old:
                    self.final_rows.append([kind, "-", old, comp[old]])
        # source identifiers (leaves) of the symbols, then the types/members
        self.words = {}
        for old, new in self.symbols.items():
            lo, ln = leaf(old), leaf(new)
            if lo and ln and lo != ln:
                if self.words.get(lo, ln) != ln:
                    sys.exit(f"!! {lo} renamed two ways: {self.words[lo]} and {ln}")
                self.words[lo] = ln
        self.type_words = {o: n for o, n in self.types.items() if o != n}
        # members registered with their class (Class::unk_6ee): the same placeholder can be
        # in several classes, each renamed its own way, so the bare member is renamed only
        # in a file that defines methods of that class (and of no other class renaming it
        # another way)
        self.scoped = collections.defaultdict(dict)
        for o, n in self.type_words.items():
            if "::" in o and "::" not in n:
                cls, mem = o.rsplit("::", 1)
                self.scoped[cls.replace("__", "::")][mem] = n
        # file stems: a bare file/object name maps when its stem names one moved file
        stems = collections.defaultdict(set)
        for old, new in self.moves.items():
            stems[pathlib.PurePosixPath(old).stem].add(pathlib.PurePosixPath(new).stem)
        self.stems = {o: next(iter(n)) for o, n in stems.items() if len(n) == 1 and o != next(iter(n))}
        self.paths = {self._stem_path(o): (self._stem_path(n), o, n)
                      for o, n in self.moves.items() if o != n}

    @staticmethod
    def _stem_path(p):
        q = pathlib.PurePosixPath(p)
        return str(q.with_suffix("")) if q.suffix in SRC_EXT else p

    @staticmethod
    def _compose(pairs):
        """[(old, new)] in register order -> {first name: final name} for every name."""
        nxt = {}
        for old, new in pairs:
            nxt[old] = new
        out = {}
        for start in nxt:
            seen, cur = {start}, nxt[start]
            while cur in nxt and nxt[cur] not in seen:
                seen.add(cur)
                cur = nxt[cur]
            out[start] = cur
        return out

    # ---- one text -------------------------------------------------------------------
    def rewrite(self, text):
        """(new text, {old: count}) with every register row applied once."""
        hits = collections.Counter()
        text = self._rewrite_paths(text, hits)
        words = dict(self.type_words)
        words.update(self._scoped_words(text))
        words.update(self.words)

        def token(m):
            w = m.group(0)
            s, e = m.span()
            before = text[s - 1] if s else ""
            if before and (before.isalnum() or before in "_/$"):
                return w
            after = text[e:e + 5]
            if re.match(r"\.(?:c|cpp|h|o|s)\b", after):
                return w
            if w in self.symbols and w.startswith("_Z"):
                hits[w] += 1
                return self.symbols[w]
            if w.startswith("_Z"):
                new = swap_components(w, words)
                if new != w:
                    hits[w] += 1
                return new
            if w in words:
                hits[w] += 1
                return words[w]
            return w

        return WORD.sub(token, text), hits

    def _scoped_words(self, text):
        """{member: new} of the classes whose methods text defines (one way only)."""
        out, bad = {}, set()
        for cls, mems in self.scoped.items():
            if not re.search(r"(?m)^[^\n;]*\b" + re.escape(cls) + r"::~?[A-Za-z_]\w*\s*\(", text):
                continue
            for m, n in mems.items():
                if out.get(m, n) != n:
                    bad.add(m)
                out[m] = n
        return {m: n for m, n in out.items() if m not in bad}

    def _rewrite_paths(self, text, hits):
        if not self.paths and not self.stems:
            return text
        # full paths first (src/unnamed/arm9/0201/func_02018aa4.c, .o, ...)
        def path(m):
            old_stem, ext = m.group(1), m.group(2) or ""
            new_stem, old, new = self.paths[old_stem]
            if ext and ext == pathlib.PurePosixPath(old).suffix:
                ext = pathlib.PurePosixPath(new).suffix
            hits[old] += 1
            return new_stem + ext
        if self.paths:
            alt = "|".join(re.escape(p) for p in sorted(self.paths, key=len, reverse=True))
            text = re.sub(r"(?<![A-Za-z0-9_])(" + alt + r")(\.(?:cpp|c|h|o|s))?(?![A-Za-z0-9_])", path, text)

        # bare names: func_0204547c.o, func_0201a2f8.cpp (after a / too: mods/...)
        def bare(m):
            stem, ext = m.group(1), m.group(2)
            if stem not in self.stems:
                return m.group(0)
            hits[stem + ext] += 1
            return self.stems[stem] + ext
        return re.sub(r"(?<![A-Za-z0-9_])([A-Za-z_][A-Za-z0-9_]*)(\.(?:cpp|c|o))(?![A-Za-z0-9_])", bare, text)

    def leftovers(self, text):
        """Old names (symbols, members, files) still spelled in text."""
        left = collections.Counter()
        scoped = self._scoped_words(text)
        for m in WORD.finditer(text):
            w = m.group(0)
            if w in self.words or w in self.symbols or w in scoped:
                left[w] += 1
        return left


def rewrite_files(reg, files, dry=False):
    total = collections.Counter()
    changed = 0
    for f in files:
        p = pathlib.Path(f)
        try:
            t = p.read_text(encoding="utf-8")
        except (UnicodeDecodeError, IsADirectoryError):
            continue
        t2, hits = reg.rewrite(t)
        total.update(hits)
        if t2 != t:
            changed += 1
            if not dry:
                p.write_text(t2, encoding="utf-8")
    return changed, total


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=("names", "check", "stats"))
    ap.add_argument("files", nargs="*")
    ap.add_argument("--decomp", default=str(DEFAULT_DECOMP))
    ap.add_argument("--dry-run", action="store_true")
    a = ap.parse_args()
    reg = Registers(a.decomp)
    if a.cmd == "stats":
        sym_ok = check_symbols(reg)
        print(f"register rows {len(reg.rows)}: {len(reg.symbols)} symbols ({len(reg.words)} source names), "
              f"{len(reg.type_words)} types/members, {len(reg.paths)} moves; "
              f"final names = readable symbols.txt: {sym_ok}")
    elif a.cmd == "names":
        changed, hits = rewrite_files(reg, a.files, a.dry_run)
        print(f"{changed} file(s) changed, {sum(hits.values())} use(s) of {len(hits)} name(s) replaced")
    elif a.cmd == "check":
        bad = 0
        for f in a.files:
            try:
                left = reg.leftovers(pathlib.Path(f).read_text(encoding="utf-8"))
            except (UnicodeDecodeError, IsADirectoryError):
                continue
            for w, n in left.items():
                print(f"{f}: {w} x{n}")
                bad += 1
        sys.exit(1 if bad else 0)


def check_symbols(reg):
    """Every final name is the readable decomp's name at that module and address."""
    names = set()
    cfg = reg.decomp / "config" / "arm9"
    for f in [cfg / "symbols.txt", cfg / "itcm" / "symbols.txt", cfg / "dtcm" / "symbols.txt",
              *sorted((cfg / "overlays").glob("ov*/symbols.txt"))]:
        for line in f.read_text(encoding="utf-8").splitlines():
            if line.strip():
                names.add(line.split()[0])
    missing = [n for n in reg.symbols.values() if n not in names]
    if missing:
        return f"NO ({len(missing)} missing, e.g. {missing[:3]})"
    return f"yes ({len(reg.symbols)}/{len(reg.symbols)})"


if __name__ == "__main__":
    main()
