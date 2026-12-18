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
    readable_port.py rebase [--decomp DIR] [--tangos DIR] [--apply] [--merge]
        each mods/*.cpp on the readable version of the decomp file it replaces: the
        names replayed, and a moved file takes its new name (mods/func_0201a2f8.cpp ->
        mods/RunBootJob.cpp, git mv). The table it prints: names replaced, how many
        lines the readable file changed besides its names (comments, enums), and the
        conflicts a three-way merge would have. --merge takes those changes too (base:
        the tangosdev file with the names replayed, ours: the mods file with the names
        replayed, theirs: the readable file; ours wins a conflict); without it the mods
        file still builds on tangosdev (build.sh), which the merge would break (the
        readable headers' new enums).
    readable_port.py check [--decomp DIR] FILE...     list the old names left in FILEs
    readable_port.py stats [--decomp DIR]             what the registers hold
    readable_port.py export FILE...                   config/readable-names.tsv: the rows
        whose new names FILEs use (the build on tangosdev needs only those)
    readable_port.py tangos [--table T] FILE...       config/readable-names.tsv backwards:
        FILEs (copies in a tangosdev checkout) in the tangosdev names, a moved mods file
        renamed back, mtimes kept (build.sh does it)
    readable_port.py readable [--table T] FILE...     the table forwards, without the
        decomp (build.sh: a tangosdev link map in the readable names)

Replaying is idempotent: every old name goes to its final name, and no final name is an
old name, so a second run changes nothing. Newer registers or a newer co-op tree: run
`names` again on the files, then `export`.

How a register row is replayed (the same rules as the decomp's tools/readable/rename.py):
  * a symbol: its exact old spelling (mangled C++ included) becomes the new one, and its
    source identifier (the leaf of the mangled name) is renamed as a whole word,
    comments included, but not inside a path or a file name;
  * rows that chain (A -> B in one register, B -> C later) are composed per address, so
    every old name goes straight to its final one, in one pass (no rename is applied
    twice);
  * a type or member: the word, and the length-prefixed component of mangled names;
  * a move: the path (any extension of the same stem: .c, .cpp, .o), and the bare file
    name or object name (func_0204547c.o) when it names only that file.
The decomp's own symbols.txt is the check: every final name must be the name the
readable decomp gives that address (`stats` prints the count).
"""
import argparse
import collections
import os
import pathlib
import re
import subprocess
import sys

REPO = pathlib.Path(__file__).resolve().parent.parent
DEFAULT_DECOMP = REPO.parent / "sm64ds-deps" / "decomp-readable"
DEFAULT_TANGOS = REPO.parent / "sm64ds-deps" / "decomp"
TANGOS_PIN = "d26f276caeaccad3985a2b30b7bfa8ca252616db"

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
    """The renames, from the decomp's registers (Registers(decomp)) or from rows
    (Registers(rows=..., reverse=True): config/readable-names.tsv read backwards)."""
    def __init__(self, decomp=None, rows=None, reverse=False):
        self.decomp = pathlib.Path(decomp) if decomp else None
        if rows is None:
            rows = read_rows(sorted((self.decomp / "symbols" / "renames").glob("*.tsv")))
            if not rows:
                sys.exit(f"!! no registers in {self.decomp}/symbols/renames")
        if reverse:
            rows = [[p[0], p[1], p[3], p[2], *p[4:]] for p in rows]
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
        # one row per renamed thing, first name -> final name (config/readable-names.tsv)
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
        for m in WORD.finditer(text):
            w = m.group(0)
            if w in self.words or w in self.symbols:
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


# ---- the mods/*.cpp rebase ------------------------------------------------------------

def tangos_sources(tangos):
    """{basename stem: path} of the tangosdev sources at the pin."""
    out = git(tangos, "ls-tree", "-r", "--name-only", TANGOS_PIN, "--", "src").split()
    return out


def git(repo, *args, check=True, input=None):
    r = subprocess.run(["git", "-C", str(repo), *args], capture_output=True, text=True, input=input)
    if check and r.returncode:
        sys.exit(f"!! git {' '.join(args)}: {r.stderr.strip()}")
    return r.stdout


def mods_originals(tangos):
    """{mods/X.cpp: tangosdev source it replaces}: the delinks entries patches/decomp.patch
    points at mods/ (a .c original became a .cpp mod)."""
    out = {}
    patch = (REPO / "patches" / "decomp.patch").read_text(encoding="utf-8")
    cur_minus = None
    for line in patch.splitlines():
        m = re.match(r"^-(src/\S+):$", line)
        if m:
            cur_minus = m[1]
            continue
        m = re.match(r"^\+(mods/\S+):$", line)
        if m and cur_minus:
            out[m[1]] = cur_minus
        cur_minus = None if not line.startswith("-") else cur_minus
    return out


def rebase(reg, tangos, apply, merge=False):
    origs = mods_originals(tangos)
    report = []
    for mod, orig in sorted(origs.items()):
        new_path = reg.moves.get(orig, orig)
        mod_new = f"mods/{pathlib.PurePosixPath(new_path).stem}.cpp"
        base = git(tangos, "show", f"{TANGOS_PIN}:{orig}")
        theirs_p = reg.decomp / new_path
        theirs = theirs_p.read_text(encoding="utf-8")
        if not (REPO / mod).exists() and (REPO / mod_new).exists():
            mod = mod_new          # already rebased once: replaying is idempotent
        ours = (REPO / mod).read_text(encoding="utf-8")
        base_r, _ = reg.rewrite(base)
        ours_r, hits = reg.rewrite(ours)
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            d = pathlib.Path(d)
            (d / "ours").write_text(ours_r, encoding="utf-8")
            (d / "base").write_text(base_r, encoding="utf-8")
            (d / "theirs").write_text(theirs, encoding="utf-8")
            r = subprocess.run(["git", "merge-file", "-p", "--ours", str(d / "ours"), str(d / "base"), str(d / "theirs")],
                               capture_output=True, text=True)
            merged = r.stdout
            r2 = subprocess.run(["git", "merge-file", "-p", str(d / "ours"), str(d / "base"), str(d / "theirs")],
                                capture_output=True, text=True)
            conflicts = max(r2.returncode, 0) if r2.returncode < 128 else -1
        # what the readable file changed beyond the replayed names
        theirs_delta = sum(1 for l in difflines(base_r, theirs))
        report.append((mod, mod_new, orig, new_path, sum(hits.values()), theirs_delta, conflicts))
        if apply:
            if mod_new != mod:
                git(REPO, "mv", mod, mod_new)
            (REPO / mod_new).write_text(merged if merge else ours_r, encoding="utf-8")
    print(f"{'mods file':32} {'now':28} {'names':>6} {'readable delta':>14} {'conflicts (ours)':>16}")
    for mod, mod_new, orig, new_path, n, delta, c in report:
        print(f"{mod:32} {mod_new:28} {n:6d} {delta:14d} {c:16d}")
    return report


def difflines(a, b):
    import difflib
    return [l for l in difflib.unified_diff(a.splitlines(), b.splitlines(), lineterm="", n=0)
            if l[:1] in "+-" and not l.startswith(("+++", "---"))]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=("names", "rebase", "check", "stats", "export", "tangos", "readable"))
    ap.add_argument("files", nargs="*")
    ap.add_argument("--decomp", default=str(DEFAULT_DECOMP))
    ap.add_argument("--tangos", default=str(DEFAULT_TANGOS), help="a tangosdev checkout holding the pin")
    ap.add_argument("--apply", action="store_true", help="rebase: write the merged files")
    ap.add_argument("--merge", action="store_true",
                    help="rebase: also take the readable file's other changes (three-way merge)")
    ap.add_argument("--table", default=str(REPO / "config" / "readable-names.tsv"))
    ap.add_argument("--dry-run", action="store_true")
    a = ap.parse_args()
    reg = Registers(a.decomp) if a.cmd not in ("tangos", "readable") else None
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
    elif a.cmd == "rebase":
        rebase(reg, a.tangos, a.apply, a.merge)
    elif a.cmd == "export":
        rows = used_rows(reg, a.files)
        out = REPO / "config" / "readable-names.tsv"
        head = ("# The readable decomp's names the co-op's files use, with the tangosdev name each\n"
                "# replaces (rows of the decomp's symbols/renames registers, chains composed).\n"
                "# Written by tools/readable_port.py export; read backwards by build.sh to build\n"
                "# on a tangosdev checkout (tools/readable_port.py tangos).\n"
                "module\taddr\told\tnew\n")
        out.write_text(head + "".join("\t".join(r) + "\n" for r in rows), encoding="utf-8")
        print(f"{out.relative_to(REPO)}: {len(rows)} row(s)")
    elif a.cmd in ("tangos", "readable"):
        rev = Registers(rows=read_rows([a.table]), reverse=a.cmd == "tangos")
        changed, hits, moved = 0, collections.Counter(), 0
        for f in a.files:
            p = pathlib.Path(f)
            st = p.stat()
            try:
                txt = p.read_text(encoding="utf-8")
            except UnicodeDecodeError:
                continue
            t2, h = rev.rewrite(txt)
            hits.update(h)
            stem = rev.stems.get(p.stem) if a.cmd == "tangos" else None
            dst = p.with_name(stem + p.suffix) if stem and p.suffix in (".c", ".cpp") else p
            if t2 != txt or dst != p:
                changed += 1
                dst.write_text(t2, encoding="utf-8")
                if dst != p:
                    p.unlink()
                    moved += 1
                os.utime(dst, ns=(st.st_atime_ns, st.st_mtime_ns))   # incremental builds stay incremental
        print(f"{a.cmd} names: {changed} file(s), {sum(hits.values())} use(s), {moved} file(s) renamed")


def used_rows(reg, files):
    """The final rows whose new name the files spell (symbol, its source name, a type or
    member, a moved file's path or name)."""
    tokens = set()
    for f in files:
        try:
            txt = pathlib.Path(f).read_text(encoding="utf-8")
        except (UnicodeDecodeError, IsADirectoryError):
            continue
        tokens.update(WORD.findall(txt))
        tokens.update(re.findall(r"[A-Za-z0-9_./]+", txt))
        tokens.update(re.findall(r"[A-Za-z0-9_.]+", txt))
    out = []
    for r in reg.final_rows:
        new = r[3]
        if r[0] == "move":
            q = pathlib.PurePosixPath(new)
            hit = any(x in tokens for x in (new, str(q.with_suffix("")), q.stem + ".o", q.name))
        else:
            hit = new in tokens or (r[0] != "type" and leaf(new) in tokens)
        if hit:
            out.append(r)
    return out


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
