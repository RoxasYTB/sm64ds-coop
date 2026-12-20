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
    readable_port.py port [--base REV] [--decomp DIR] FILE...
                                                      the later registers (R*.tsv), once
    readable_port.py follow [--base REV] [--decomp DIR] FILE...
                                                      a later decomp commit (U*.tsv on),
                                                      from config/readable-names.txt's

`port` replays the registers R1-R9 of the rewrite (file moves, snake_case names): by name,
each register a renaming of all its names at once, so it runs once per decomp commit
(config/readable-names.txt). The link names the registers miss (a type renamed in every
signature) are found by address, from the symbol tables of --base. mods/*.cpp are
decomp units and are renamed as the decomp's own files were; in our own files the words
that may be ours are kept (RTables.rewrite_c); in comments, only the words that name code.

`follow` takes our files from that commit to the checkout's, for the registers written
after it (U1, U2: names of locals and members by file and function, which no rule
replays alone). A decomp unit (mods/<stem>.cpp) takes its decomp file's renames token by
token where it still has the decomp's tokens, and in the code we added, the names renamed
at every use in the same function (or the whole unit); our own code takes the registers'
`token` and `symbol` rows, link names by address, moved headers, and the headers' renamed
members only as members (x.w, x->w) and only those our files do not declare.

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
import subprocess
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
        rows = read_rows(sorted(f for f in (self.decomp / "symbols" / "renames").glob("*.tsv")
                                if not f.name.startswith(("R", "U"))))   # R*: RTables, U*: follow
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


# ---- the R passes: own tree, own build, the naming convention -----------------------

R_SYMBOLS = ("R3", "R5", "R6", "R7", "R9")             # link names, in the order applied
R_TOKENS = ("R3-tokens", "R5-tokens", "R7-tokens", "R9-tokens")   # source identifiers
C_SUFFIXES = (".c", ".cpp", ".h", ".hpp", ".inc")
# the decomp's tools/readable/convention.py token scanner: comments, strings and characters apart
C_TOKEN = re.compile(r"""
    (?P<com>//[^\n]*|/\*.*?\*/)
  | (?P<str>"(?:\\.|[^"\\\n])*")
  | (?P<chr>'(?:\\.|[^'\\\n])*')
  | (?P<id>[A-Za-z_$][A-Za-z0-9_$]*)
  | (?P<num>\.?[0-9](?:[0-9A-Za-z_.]|[eEpP][+-])*)
  | (?P<other>.)
""", re.S | re.X)
# a word of a comment that names code: an underscore, a digit or a capital after the first
# letter (m_pos, Matrix4x3, CheckInput), not an English word (run, Release) or an acronym
CODE_WORD = re.compile(r"[A-Za-z_$][A-Za-z0-9_$]*")
def code_like(w):
    return "_" in w or any(ch.isdigit() for ch in w) or (
        any(ch.isupper() for ch in w[1:]) and not w.isupper())
REGISTER = re.compile(r"r(?:[0-9]|1[0-5])|sp|lr|pc|ip")
DIRECTIVE = re.compile(r"(?m)^[ \t]*#[ \t]*(include|pragma)\b[^\n]*")
# the decomp commit our files' names follow: `port` takes files from the one before
# (2ebebfb: N1-N15) to this one, once. A register is a simultaneous renaming (R7 has
# Release -> release and release -> release_value), so a second run would be wrong.
STAMP = REPO / "config" / "readable-names.txt"


def _sequential(tables, ambiguous=None):
    """[{old: new}], each a simultaneous renaming, applied one after the other ->
    {name: final name}. ambiguous (a set): the names that went through a swap, an old
    name of a table that is also one of its new names (R7: Release -> release and
    release -> release_value)."""
    keys = set()
    for t in tables:
        keys |= set(t)
    swaps = [set(t) & set(t.values()) for t in tables]
    out = {}
    for k in keys:
        v = k
        for t, sw in zip(tables, swaps):
            if v in sw and ambiguous is not None:
                ambiguous.add(k)
            v = t.get(v, v)
        if v != k:
            out[k] = v
    return out


class RTables:
    """The registers of the rewrite (R1-R9): rows `kind old new` (R9.tsv: `old new`),
    by name, no address. R1 moves the files; R3/R5/R6/R7/R9 rename link names; the
    *-tokens maps rename source identifiers, the same way everywhere (the decomp's
    convention.py: strings, characters, #include and #pragma lines left alone). A row
    with a scope (R9: "particle level_c only") is not applied: the compiler points out
    the few uses, if any."""
    def __init__(self, decomp, prior_moves=None, git_from=None):
        d = pathlib.Path(decomp) / "symbols" / "renames"
        self.scoped_rows = []

        def table(name, kinds):
            f = d / f"{name}.tsv"
            out = {}
            if not f.is_file():
                return out
            for line in f.read_text(encoding="utf-8").splitlines()[1:]:
                p = line.split("\t")
                if len(p) == 2:
                    out[p[0]] = p[1]
                elif len(p) == 3 and p[0] in kinds:
                    out[p[1]] = p[2]
                elif len(p) >= 4 and p[0] in kinds:
                    self.scoped_rows.append((name, p[1], p[2], p[3]))
            return out
        if not (d / "R1.tsv").is_file():
            sys.exit(f"!! no R registers in {d}")
        self.moves = table("R1", ("move",))
        self.symbols = _sequential([table(n, ("symbol",)) for n in R_SYMBOLS])
        self.ambiguous = set()
        self.tokens = _sequential([table(n, ("token",)) for n in R_TOKENS], self.ambiguous)
        # #include "X" -> the moved header, spelled from include/: the N registers' moves
        # first (an #include line never went through them: `names` rewrites full paths)
        heads = {o: self.moves.get(n, n) for o, n in (prior_moves or {}).items()}
        heads.update({o: n for o, n in self.moves.items() if o not in heads})
        # headers moved by a commit that left no register row (include/private/
        # watchdog_alarm.h -> include/system/watchdog.h): git's rename detection from
        # the commit our names followed, last resort for a header that is gone
        self.git_from = git_from
        if git_from:
            # up to the tree R1 moved (the commit before R1.tsv's first), then R1
            def git(*args):
                return subprocess.run(["git", "-C", str(decomp), *args], capture_output=True,
                                      text=True).stdout
            r1 = git("log", "--format=%H", "--diff-filter=A", "--", "symbols/renames/R1.tsv").split()
            mid = f"{r1[-1]}^" if r1 else "HEAD"
            for line in git("diff", "-M25%", "--name-status", "--diff-filter=R", git_from, mid,
                            "--", "include").splitlines():
                p = line.split("\t")
                if len(p) == 3 and p[1] not in heads:
                    heads[p[1]] = self.moves.get(p[2], p[2])
        self.headers = {o[len("include/"):]: n[len("include/"):] for o, n in heads.items()
                        if o.startswith("include/") and n.startswith("include/") and o != n}
        stems = collections.defaultdict(set)
        for o, n in self.moves.items():     # bare file and object names: the sources'
            if o.startswith("src/"):        # (include/CP15.h and src/.../CP15.c part ways)
                stems[pathlib.PurePosixPath(o).stem].add(pathlib.PurePosixPath(n).stem)
        self.stems = {o: next(iter(n)) for o, n in stems.items() if len(n) == 1 and o != next(iter(n))}
        self.paths = {Registers._stem_path(o): (Registers._stem_path(n), o, n)
                      for o, n in self.moves.items() if o != n}

    def load_link_names(self, decomp, base):
        """Link names by address: a name of the base commit's symbol tables -> the name
        the decomp gives that module and address now. The registers miss some mangled
        names (a type renamed in a later pass: Matrix4x3 -> Mat4x3 in every signature),
        the addresses do not."""
        def git(*args):
            return subprocess.run(["git", "-C", str(decomp), *args], capture_output=True,
                                  text=True).stdout
        sym = re.compile(r"^(\S+)\s+kind:(\w+)\S*\s+addr:0x([0-9a-fA-F]+)")
        old = {}
        for f in git("ls-tree", "-r", "--name-only", base, "config/arm9").split():
            if not f.endswith("/symbols.txt"):
                continue
            parts = f.split("/")
            mod = parts[-2] if parts[-2] in ("itcm", "dtcm") or parts[-2].startswith("ov") else "main"
            for line in git("show", f"{base}:{f}").splitlines():
                m = sym.match(line)
                if m:
                    old.setdefault(m[1], set()).add((mod, int(m[3], 16), m[2]))
        new, self.final_names = {}, set()
        for f in sorted((pathlib.Path(decomp) / "config" / "rom").glob("*/labels.txt")):
            for line in f.read_text(encoding="utf-8").splitlines():
                m = sym.match(line)
                if m:
                    new.setdefault((f.parent.name, int(m[3], 16)), []).append((m[1], m[2]))
                    self.final_names.add(m[1])
        skel = lambda s: re.sub(r"\d+[A-Za-z_]\w*", "N", s)
        self.by_address = {}
        for name, places in old.items():
            if len(places) != 1 or name in self.final_names:
                continue
            (mod, addr, kind), = places
            cands = [n for n, k in new.get((mod, addr), []) if k == kind] or \
                [n for n, _ in new.get((mod, addr), [])]
            if not cands:
                continue
            guess = self._table_name(name)
            pick = guess if guess in cands else None
            if pick is None:
                same = [c for c in cands if skel(c) == skel(name)]
                pick = same[0] if len(same) == 1 else (cands[0] if len(cands) == 1 else None)
            if pick and pick != name:
                self.by_address[name] = pick

    def _table_name(self, w):
        if w in self.symbols:
            return self.symbols[w]
        return swap_components(w, self.tokens) if w.startswith("_Z") else self.tokens.get(w, w)

    def _mangled(self, w, hits):
        if w in self.symbols:
            hits[w] += 1
            return self.symbols[w]
        new = swap_components(w, self.tokens)
        if new != w:
            hits[w] += 1
        return new

    def rewrite_c(self, text, hits=None, own=False):
        """Our C/C++ files: the decomp's own token renaming, plus link names. In a
        comment, only the words that name code. In our own files (own: mods/extra,
        include/coop*.h, not a decomp unit), a token row whose old name went through a
        swap (R7: Release -> release beside release -> release_value) or is all
        lowercase (sig, cstd) only next to a member or scope operator (x.behavior,
        x->sig, cstd::), and only if our own files never use it alone (scan_own): then
        it is ours (a local, a field of ours)."""
        hits = hits if hits is not None else collections.Counter()
        self._own = own
        out, last = [], 0
        for m in DIRECTIVE.finditer(text):      # directives: only an #include's path
            out.append(self._c_tokens(text[last:m.start()], hits))
            line = m.group(0)
            if m.group(1) == "include":
                line = re.sub(r'(#\s*include\s*")([^"]+)(")',
                              lambda mm: mm[1] + self._header(mm[2], hits) + mm[3], line)
            out.append(line)
            last = m.end()
        out.append(self._c_tokens(text[last:], hits))
        return "".join(out), hits

    def _header(self, h, hits):
        if h in self.headers:
            hits[h] += 1
            return self.headers[h]
        return h

    def _word(self, w, hits, own, member, comment):
        # own: our file; member: after . -> :: or before ::
        if w.startswith("_Z"):
            return self._mangled(w, hits)
        if comment and not code_like(w):
            return w
        if w in self.tokens:
            if own and (w in self.ambiguous or re.fullmatch(r"[a-z]+", w)) and \
                    (not member or w in getattr(self, "own_bare", ())):
                return w
            hits[w] += 1
            return self.tokens[w]
        if w in self.symbols:
            hits[w] += 1
            return self.symbols[w]
        return w

    @staticmethod
    def _is_member(text, m):
        """After . -> or ::, or before :: (cstd::sqrt)."""
        i = m.start()
        while i and text[i - 1] in " \t\n":
            i -= 1
        j = m.end()
        while j < len(text) and text[j] in " \t":
            j += 1
        return text[max(0, i - 2):i] in ("->", "::") or text[i - 1:i] == "." or \
            text[j:j + 2] == "::"

    def scan_own(self, texts):
        """The words our own files use alone (not as x.w, x->w, w::): ours, declared by
        us (a local, a field of our structs), so a member of that name is ours too."""
        self.own_bare = set()
        for text in texts:
            for m in C_TOKEN.finditer(text):
                if m.group("id") and not self._is_member(text, m):
                    self.own_bare.add(m.group("id"))

    def _c_tokens(self, text, hits):
        own = getattr(self, "_own", False)
        def tok(m):
            if m.group("com") is not None:
                c = m.group(0)      # a word after :: or -> is code too (Heap_t::Allocate)
                return CODE_WORD.sub(lambda mm: self._word(
                    mm[0], hits, own, False, c[max(0, mm.start() - 2):mm.start()] not in ("::", "->")), c)
            w = m.group("id")
            if w is None:
                return m.group(0)
            return self._word(w, hits, own, self._is_member(text, m), False)
        return C_TOKEN.sub(tok, text)

    def rewrite_tool(self, text, hits=None):
        """Our tools, lab and config: link names (strings included) and file paths only;
        their own identifiers (Python, melonDS) are not the decomp's."""
        hits = hits if hits is not None else collections.Counter()
        def path(m):
            new_stem, old, new = self.paths[m.group(1)]
            ext = m.group(2) or ""
            if ext and ext == pathlib.PurePosixPath(old).suffix:
                ext = pathlib.PurePosixPath(new).suffix
            hits[old] += 1
            return new_stem + ext
        alt = "|".join(re.escape(p) for p in sorted(self.paths, key=len, reverse=True))
        text = re.sub(r"(?<![A-Za-z0-9_/])(" + alt + r")(\.(?:cpp|c|h|o|s))?(?![A-Za-z0-9_])", path, text)
        def bare(m):
            stem, ext = m.group(1), m.group(2)
            if stem not in self.stems:
                return m.group(0)
            hits[stem + ext] += 1
            return self.stems[stem] + ext
        text = re.sub(r"(?<![A-Za-z0-9_/])([A-Za-z_][A-Za-z0-9_]*)(\.(?:cpp|c|o))(?![A-Za-z0-9_])", bare, text)
        def word(m):
            w = m.group(0)
            if w.startswith("_Z"):
                return self._mangled(w, hits)
            if w in self.symbols:
                hits[w] += 1
                return self.symbols[w]
            return w
        return WORD.sub(word, text), hits


def is_c_file(path):
    """mods/, include/coop*.h: code built against the decomp's headers."""
    p = pathlib.Path(path).resolve()
    try:
        rel = p.relative_to(REPO)
    except ValueError:
        rel = p
    return p.suffix in C_SUFFIXES and rel.parts[0] in ("mods", "include")


def is_own_file(path):
    """Code that is ours alone (mods/extra, include/coop*.h), not a decomp unit."""
    rel = pathlib.Path(path).resolve()
    try:
        rel = rel.relative_to(REPO)
    except ValueError:
        pass
    return rel.parts[:2] == ("mods", "extra") or rel.parts[0] == "include"


def port_files(reg, rt, files, dry=False):
    """N registers then R registers, once per file (see STAMP)."""
    total = collections.Counter()
    changed = 0
    rt.scan_own(pathlib.Path(f).read_text(encoding="utf-8") for f in files
                if is_c_file(f) and is_own_file(f))
    for f in files:
        p = pathlib.Path(f)
        try:
            t = p.read_text(encoding="utf-8")
        except (UnicodeDecodeError, IsADirectoryError):
            continue
        c = is_c_file(p)
        # link names known by address first, as placeholders the passes leave alone
        # (in C, the mangled ones: a plain C name is a source identifier there)
        held = []
        def hold(m):
            w = m.group(0)
            new = getattr(rt, "by_address", {}).get(w)
            if new is None or (c and not w.startswith("_Z")):
                return w
            held.append(new)
            return f"COOPHELD{len(held) - 1}X"
        t2 = WORD.sub(hold, t)
        t2, hits = reg.rewrite(t2) if c else (t2, collections.Counter())
        if c:
            t2, hits = rt.rewrite_c(t2, hits, own=is_own_file(p))
        else:
            t2, hits = rt.rewrite_tool(t2, hits)
        t2 = re.sub(r"COOPHELD(\d+)X", lambda m: held[int(m[1])], t2)
        hits["(by address)"] += len(held)
        total.update(hits)
        if t2 != t:
            changed += 1
            if not dry:
                p.write_text(t2, encoding="utf-8")
    return changed, total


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


# ---- follow: a later decomp commit, from the one our names follow (STAMP) -----------

def _git(decomp, *args):
    return subprocess.run(["git", "-C", str(decomp), *args], capture_output=True,
                          text=True).stdout


def _tokens(text):
    """[(kind, text)] of a C file, the decomp's convention.py scanner (whitespace: 'other')."""
    out = []
    for m in C_TOKEN.finditer(text):
        kind = m.lastgroup
        out.append((kind, m.group(0)))
    return out


def _significant(toks):
    return [i for i, (k, t) in enumerate(toks) if not (k == "other" and t.isspace())]


def _opcodes(a, b):
    """Opcodes (difflib's form) of two token lists, from git's histogram diff, one token
    a line: difflib's matcher is quadratic on a unit of 100k tokens."""
    import tempfile
    with tempfile.TemporaryDirectory() as d:
        fa, fb = pathlib.Path(d, "a"), pathlib.Path(d, "b")
        enc = lambda toks: "".join(t.replace("\\", "\\\\").replace("\n", "\\n") + "\n" for t in toks)
        fa.write_text(enc(a), encoding="utf-8")
        fb.write_text(enc(b), encoding="utf-8")
        out = subprocess.run(["git", "diff", "--no-index", "--histogram", "-U0", "--no-color",
                              str(fa), str(fb)], capture_output=True, text=True).stdout
    ops, i, j = [], 0, 0
    for m in re.finditer(r"(?m)^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@", out):
        la, na, lb, nb = int(m[1]), int(m[2] or 1), int(m[3]), int(m[4] or 1)
        i1 = la if na == 0 else la - 1
        j1 = lb if nb == 0 else lb - 1
        if i1 > i:
            ops.append(("equal", i, i1, j, j + i1 - i))
        ops.append(("replace" if na and nb else "delete" if na else "insert", i1, i1 + na, j1, j1 + nb))
        i, j = i1 + na, j1 + nb
    if i < len(a):
        ops.append(("equal", i, len(a), j, len(b)))
    return ops


def _pairs(old_text, new_text):
    """The tokens of old_text that new_text replaces one for one ({index: new text},
    indices into _tokens(old_text)), and the hunks that are not one for one."""
    a, b = _tokens(old_text), _tokens(new_text)
    ia, ib = _significant(a), _significant(b)
    repl, other = {}, []
    for op, i1, i2, j1, j2 in _opcodes([a[i][1] for i in ia], [b[i][1] for i in ib]):
        if op == "equal":
            continue
        if op == "replace" and i2 - i1 == j2 - j1 and all(
                a[ia[i]][0] == b[ib[j]][0] and a[ia[i]][0] in ("id", "com")
                for i, j in zip(range(i1, i2), range(j1, j2))):
            for i, j in zip(range(i1, i2), range(j1, j2)):
                repl[ia[i]] = b[ib[j]][1]
        else:
            other.append(" ".join(a[ia[i]][1] for i in range(i1, i2))[:80] + " -> " +
                         " ".join(b[ib[j]][1] for j in range(j1, j2))[:80])
    return a, repl, other


def _word_map(toks, repl, new_text):
    """{old identifier: new} of the one-for-one renames, when every renamed use of the old
    name went the same way and the old name is gone from the new text."""
    ways = collections.defaultdict(set)
    for i, new in repl.items():
        if toks[i][0] == "id":
            ways[toks[i][1]].add(new)
    gone = {t for k, t in _tokens(new_text) if k == "id"}
    return {o: next(iter(n)) for o, n in ways.items() if len(n) == 1 and o not in gone}


class Follow:
    """From the decomp commit our names follow (base) to the checkout's (head):
      * a decomp unit (mods/<stem>.cpp): the renames of its own decomp file, token by
        token, where our file still has the decomp's tokens; in the code we added, the
        names the unit renamed everywhere;
      * our own code (mods/extra, include/coop*.h): the names the decomp's headers
        renamed one for one, everywhere the same way, the registers added since base
        (`symbol` and `token` rows, `move` for #include), in comments only the words that
        name code;
      * tools, lab, config: link names, by module and address (config/rom/*/labels.txt),
        and moved paths."""
    def __init__(self, decomp, base):
        self.decomp, self.base = pathlib.Path(decomp), base
        self.report = []
        d = "symbols/renames/"
        added = _git(decomp, "diff", "--name-only", "--diff-filter=A", base, "HEAD", "--", d).split()
        self.registers = [f for f in added if f.endswith(".tsv")]
        self.tokens, self.symbols, self.moves = {}, {}, {}
        for f in self.registers:
            for line in (self.decomp / f).read_text(encoding="utf-8").splitlines()[1:]:
                p = line.split("\t")
                if p[0] == "token" and len(p) >= 3:
                    self.tokens[p[1]] = p[2]
                elif p[0] == "symbol" and len(p) >= 4:
                    self.symbols[p[2]] = p[3]
                elif p[0] == "move" and len(p) >= 4:
                    self.moves[p[2]] = p[3]
        # the headers' one-for-one renames
        ways = collections.defaultdict(set)
        for h in _git(decomp, "diff", "--name-only", "-M", base, "HEAD", "--", "include").split():
            old = _git(decomp, "show", f"{base}:{self._old_path(h)}")
            new = (self.decomp / h).read_text(encoding="utf-8") if (self.decomp / h).is_file() else ""
            if not old or not new:
                continue
            toks, repl, other = _pairs(old, new)
            for i, n in repl.items():
                if toks[i][0] == "id":
                    ways[toks[i][1]].add(n)
            self.report += [f"{h}: {o}" for o in other]
        heads = set()
        for h in (self.decomp / "include").rglob("*.h"):
            heads |= {t for k, t in _tokens(h.read_text(encoding="utf-8", errors="replace")) if k == "id"}
        # a header's word, renamed the same way everywhere: in our code only as a member
        # (x.w, x->w, w::), and not one our own files declare (scan_own)
        self.header_words = {o: next(iter(n)) for o, n in ways.items()
                             if len(n) == 1 and o not in heads}
        # the registers' tokens and the symbols' source names: everywhere, as in the decomp
        # (a leaf renamed two ways, state0 of many classes, is left to the link names)
        leaves = collections.defaultdict(set)
        for o, n in self.symbols.items():
            lo, ln = leaf(o), leaf(n)
            if lo and ln and lo != ln:
                leaves[lo].add(ln)
        self.words = {o: next(iter(n)) for o, n in leaves.items() if len(n) == 1}
        self.words.update(self.tokens)
        self.own_bare = set()
        self.headers = {o[len("include/"):]: n[len("include/"):] for o, n in self.moves.items()
                        if o.startswith("include/") and n.startswith("include/")}
        self.link = self._link_names()

    def _old_path(self, new):
        for o, n in self.moves.items():
            if n == new:
                return o
        return new

    def _link_names(self):
        sym = re.compile(r"^(\S+)\s+kind:(\w+)\S*\s+addr:0x([0-9a-fA-F]+)")
        def table(rev):
            out = collections.defaultdict(list)
            for f in _git(self.decomp, "ls-tree", "-r", "--name-only", rev, "config/rom").split():
                if f.endswith("/labels.txt"):
                    for line in _git(self.decomp, "show", f"{rev}:{f}").splitlines():
                        m = sym.match(line)
                        if m:
                            out[(f.split("/")[-2], int(m[3], 16), m[2])].append(m[1])
            return out
        old, new = table(self.base), table("HEAD")
        names = collections.Counter(n for v in old.values() for n in v)
        finals = {n for v in new.values() for n in v}
        out = dict(self.symbols)
        for key, olds in old.items():
            news = new.get(key, [])
            if len(olds) == 1 and len(news) == 1 and olds[0] != news[0] and \
                    names[olds[0]] == 1 and olds[0] not in finals:
                out[olds[0]] = news[0]
        return out

    def scan_own(self, texts):
        """The words our own files use alone (a local, a field of ours): ours."""
        for text in texts:
            for m in C_TOKEN.finditer(text):
                if m.group("id") and not RTables._is_member(text, m):
                    self.own_bare.add(m.group("id"))

    def _c_word(self, w, comment, local=None, member=False):
        if w.startswith("_Z"):
            if w in self.link:
                return self.link[w]
            return swap_components(w, {**self.header_words, **self.words})
        if comment and not code_like(w):
            return w
        if REGISTER.fullmatch(w):       # inline asm: r4, sp, lr
            return w
        if local and w in local:
            return local[w]
        if w in self.words:
            return self.words[w]
        if member and not comment and w in self.header_words and w not in self.own_bare:
            return self.header_words[w]
        return w

    def _include(self, line):
        return re.sub(r'(#\s*include\s*")([^"]+)(")',
                      lambda m: m[1] + self.headers.get(m[2], m[2]) + m[3], line)

    def _rename(self, toks, skip={}, local=None):
        """Our tokens (not those at the indices in skip) through the maps."""
        out, sig = [], _significant(toks)
        pos = {i: n for n, i in enumerate(sig)}
        tok = lambda n: toks[sig[n]][1] if 0 <= n < len(sig) else ""
        for i, (k, t) in enumerate(toks):
            if i in skip:
                out.append(skip[i])
            elif k == "id":
                n = pos[i]
                member = tok(n - 1) == "." or (tok(n - 2), tok(n - 1)) in (("-", ">"), (":", ":")) \
                    or (tok(n + 1), tok(n + 2)) == (":", ":")
                out.append(self._c_word(t, False, local, member))
            elif k == "com":
                out.append(CODE_WORD.sub(lambda m: self._c_word(m[0], True, local), t))
            else:
                out.append(t)
        text = "".join(out)
        return DIRECTIVE.sub(lambda m: self._include(m[0]) if m[1] == "include" else m[0], text)

    def unit(self, path, text):
        """A decomp unit of ours: mods/<stem>.c/.cpp."""
        stem = pathlib.Path(path).stem
        rx = re.compile(r"(^|/)" + re.escape(stem) + r"\.(c|cpp)$")
        old = [f for f in _git(self.decomp, "ls-tree", "-r", "--name-only", self.base, "src").split() if rx.search(f)]
        new = [f for f in _git(self.decomp, "ls-tree", "-r", "--name-only", "HEAD", "src").split() if rx.search(f)]
        if len(old) != 1 or len(new) != 1:
            self.report.append(f"{path}: {len(old)}/{len(new)} decomp units named {stem}")
            return self._rename(_tokens(text))
        b_text = _git(self.decomp, "show", f"{self.base}:{old[0]}")
        n_text = (self.decomp / new[0]).read_text(encoding="utf-8")
        b_toks, repl, other = _pairs(b_text, n_text)
        self.report += [f"{path} (decomp {new[0]}): {o}" for o in other]
        local = _word_map(b_toks, repl, n_text)
        o_toks = _tokens(text)
        io, ib = _significant(o_toks), _significant(b_toks)
        # the decomp's function bodies (top-level braces): a name renamed at every one
        # of its uses in a function is renamed in the code we added to that function
        body, depth, n_body = {}, 0, -1
        for j in ib:
            t = b_toks[j][1]
            if t == "{":
                depth += 1
                if depth == 1:
                    n_body += 1
            body[j] = n_body if depth else None
            if t == "}":
                depth = max(0, depth - 1)
        uses, ways = collections.Counter(), collections.defaultdict(set)
        for j in ib:
            if b_toks[j][0] == "id" and body[j] is not None:
                uses[(body[j], b_toks[j][1])] += 1
                if j in repl:
                    ways[(body[j], b_toks[j][1])].add(repl[j])
        in_body = {k: next(iter(n)) for k, n in ways.items()
                   if len(n) == 1 and sum(1 for j in ib if body[j] == k[0] and b_toks[j][1] == k[1]
                                         and j in repl) == uses[k]}
        fixed, where = {}, {}
        for op, i1, i2, j1, j2 in _opcodes([o_toks[i][1] for i in io], [b_toks[i][1] for i in ib]):
            if op == "equal":
                for i, j in zip(range(i1, i2), range(j1, j2)):
                    fixed[io[i]] = repl.get(ib[j], o_toks[io[i]][1])
                    where[i] = body[ib[j]]
        cur = None
        for n, i in enumerate(io):
            if n in where:
                cur = where[n]
            elif o_toks[i][0] == "id" and (cur, o_toks[i][1]) in in_body:
                fixed[i] = in_body[(cur, o_toks[i][1])]
            elif o_toks[i][0] == "com" and cur is not None:
                fixed[i] = CODE_WORD.sub(lambda m: in_body.get(
                    (cur, m[0]), self._c_word(m[0], True, local)), o_toks[i][1])
        return self._rename(o_toks, fixed, local)

    def tool(self, text):
        """Tools, lab, config: link names (any spelling) and moved paths."""
        for o, n in sorted(self.moves.items(), key=lambda p: -len(p[0])):
            text = re.sub(r"(?<![A-Za-z0-9_/])" + re.escape(o) + r"(?![A-Za-z0-9_])", n, text)
        return WORD.sub(lambda m: self.link.get(m[0], m[0]), text)


def follow_files(fl, files, dry=False):
    changed = []
    fl.scan_own(pathlib.Path(f).read_text(encoding="utf-8") for f in files
                if is_c_file(f) and is_own_file(f))
    for f in files:
        p = pathlib.Path(f)
        try:
            t = p.read_text(encoding="utf-8")
        except (UnicodeDecodeError, IsADirectoryError):
            continue
        if is_c_file(p):
            t2 = fl._rename(_tokens(t)) if is_own_file(p) else fl.unit(f, t)
        else:
            t2 = fl.tool(t)
        if t2 != t:
            changed.append(f)
            if not dry:
                p.write_text(t2, encoding="utf-8")
    return changed


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=("names", "check", "stats", "port", "follow"))
    ap.add_argument("files", nargs="*")
    ap.add_argument("--decomp", default=str(DEFAULT_DECOMP))
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--base", help="port: the decomp commit our names follow (default: config/readable-names.txt)")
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
    elif a.cmd == "port":
        head = subprocess.run(["git", "-C", a.decomp, "rev-parse", "HEAD"], capture_output=True,
                              text=True).stdout.strip()
        if not a.dry_run and STAMP.is_file() and STAMP.read_text().split()[0] == head:
            sys.exit(f"!! our files already follow {head[:8]} ({STAMP.name}): port runs once")
        base = a.base or (STAMP.read_text().split()[0] if STAMP.is_file() else None)
        rt = RTables(a.decomp, reg.moves, base)
        if base:
            rt.load_link_names(a.decomp, base)
            print(f"{len(rt.by_address)} link names mapped by address from {base[:8]}")
        changed, hits = port_files(reg, rt, a.files, a.dry_run)
        print(f"{changed} file(s) changed, {sum(hits.values())} use(s) of {len(hits)} name(s) replaced")
        if not a.dry_run:
            STAMP.write_text(f"{head}\n# the readable decomp commit whose names our files use "
                             "(tools/readable_port.py port)\n")
    elif a.cmd == "follow":
        head = subprocess.run(["git", "-C", a.decomp, "rev-parse", "HEAD"], capture_output=True,
                              text=True).stdout.strip()
        base = a.base or STAMP.read_text().split()[0]
        if base == head:
            sys.exit(f"!! our files already follow {head[:8]} ({STAMP.name})")
        fl = Follow(a.decomp, base)
        changed = follow_files(fl, a.files, a.dry_run)
        print(f"{base[:8]} -> {head[:8]}: registers {', '.join(pathlib.Path(r).stem for r in fl.registers) or '-'}; "
              f"{len(fl.header_words)} header/register names, {len(fl.link)} link names; "
              f"{len(changed)} file(s) changed")
        for r in fl.report:
            print(f"   not one for one: {r}")
        if not a.dry_run:
            STAMP.write_text(f"{head}\n# the readable decomp commit whose names our files use "
                             "(tools/readable_port.py port, then follow)\n")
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
