#!/usr/bin/env python3
"""hexcount.py [dir...]: the raw hex literals left in the co-op's code (comments and
strings left out), per file and in all. Default: mods/ and include/coop*.h.
  --top N   the N most frequent values; --file F  one file's literals with line numbers."""
import pathlib, re, sys, collections

HEX = re.compile(r"\b0[xX][0-9a-fA-F]+[uUlL]*\b")
TOK = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)

def code_only(text):
    # comments and string/char literals blanked, line breaks kept
    return TOK.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)

def main(argv):
    top = 0; one = None; roots = []
    it = iter(argv)
    for a in it:
        if a == "--top": top = int(next(it))
        elif a == "--file": one = next(it)
        else: roots.append(a)
    repo = pathlib.Path(__file__).resolve().parent.parent
    if not roots:
        roots = [repo / "mods", repo / "include" / "coop.h", repo / "include" / "coop_rt.h"]
    files = []
    for r in map(pathlib.Path, roots):
        files += sorted(r.rglob("*")) if r.is_dir() else [r]
    files = [f for f in files if f.suffix in (".c", ".cpp", ".h", ".hpp", ".inc")]
    total = 0; vals = collections.Counter(); per = []
    for f in files:
        code = code_only(f.read_text(errors="replace"))
        if one and not str(f).endswith(one):
            continue
        hits = [(code.count("\n", 0, m.start()) + 1, m.group(0)) for m in HEX.finditer(code)]
        if one:
            for ln, v in hits: print(f"{ln}: {v}")
        per.append((len(hits), f)); total += len(hits)
        vals.update(v.lower().rstrip("ul") for _, v in hits)
    for n, f in sorted(per, reverse=True):
        if n: print(f"{n:6d}  {f.relative_to(repo) if f.is_relative_to(repo) else f}")
    print(f"{total:6d}  TOTAL raw hex literals in code")
    for v, n in vals.most_common(top): print(f"   {n:5d} {v}")

main(sys.argv[1:])
