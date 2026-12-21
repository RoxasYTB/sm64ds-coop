#!/usr/bin/env python3
"""hexcount.py [dir...]: the raw hex literals left in the co-op's code (comments and
strings left out), per file and in all. Default: mods/ and include/coop*.h.
The second column leaves out the literals that are a name's own value (the right-hand
side of a #define or of an enumerator): those are named constants, not magic numbers;
the immediates of the ARM assembly functions (asm ... { }), machine code; and the
initializers of const arrays (= { ... }): data tables (machine words, glyphs, palettes).
  --top N   the N most frequent values; --file F  one file's literals with line numbers;
  --free    with --file: only those outside named definitions."""
import pathlib, re, sys, collections

HEX = re.compile(r"\b0[xX][0-9a-fA-F]+[uUlL]*\b")
TOK = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)

def code_only(text):
    # comments and string/char literals blanked, line breaks kept
    return TOK.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)

DEFLINE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+\w+(?:\([^)]*\))?[^\n]*$", re.M)
ENUMBODY = re.compile(r"\benum\b[^{;()]*\{[^{}]*\}", re.S)

ASM = re.compile(r"\basm\b[^{;]*\{")

def asm_bodies(code):
    """spans of the ARM assembly functions (asm ... { }): their immediates are machine code"""
    out = []
    for m in ASM.finditer(code):
        d = 0
        for i in range(m.end() - 1, len(code)):
            if code[i] == "{": d += 1
            elif code[i] == "}":
                d -= 1
                if d == 0: out.append((m.start(), i)); break
    return out

ARRAY = re.compile(r"\bconst\b[^;={}()]*\[[^\]]*\](?:\s*\[[^\]]*\])*\s*=\s*\{")

def array_bodies(code):
    """spans of the const arrays' initializers: data, not magic numbers"""
    out = []
    for m in ARRAY.finditer(code):
        d = 0
        for i in range(m.end() - 1, len(code)):
            if code[i] == "{": d += 1
            elif code[i] == "}":
                d -= 1
                if d == 0: out.append((m.start(), i)); break
    return out

def in_definitions(code):
    """spans of #define lines and enum bodies"""
    return [m.span() for m in DEFLINE.finditer(code)] + [m.span() for m in ENUMBODY.finditer(code)]

def main(argv):
    top = 0; one = None; roots = []; only_free = False
    it = iter(argv)
    for a in it:
        if a == "--top": top = int(next(it))
        elif a == "--file": one = next(it)
        elif a == "--free": only_free = True
        else: roots.append(a)
    repo = pathlib.Path(__file__).resolve().parent.parent
    if not roots:
        roots = [repo / "mods"] + sorted((repo / "include").glob("coop*.h"))
    files = []
    for r in map(pathlib.Path, roots):
        files += sorted(r.rglob("*")) if r.is_dir() else [r]
    files = [f for f in files if f.suffix in (".c", ".cpp", ".h", ".hpp", ".inc")]
    total = 0; total_free = 0; vals = collections.Counter(); per = []
    for f in files:
        code = code_only(f.read_text(errors="replace"))
        if one and not str(f).endswith(one):
            continue
        hits = [(code.count("\n", 0, m.start()) + 1, m.group(0)) for m in HEX.finditer(code)]
        spans = in_definitions(code) + asm_bodies(code) + array_bodies(code)
        free = [m for m in HEX.finditer(code) if not any(a <= m.start() < b for a, b in spans)]
        if one:
            for m in (free if only_free else HEX.finditer(code)):
                print(f"{code.count(chr(10), 0, m.start()) + 1}: {m.group(0)}")
        per.append((len(hits), len(free), f)); total += len(hits); total_free += len(free)
        vals.update(v.lower().rstrip("ul") for _, v in hits)
    for n, nf, f in sorted(per, key=lambda x: (x[1], x[0]), reverse=True):
        if n: print(f"{n:6d} {nf:6d}  {f.relative_to(repo) if f.is_relative_to(repo) else f}")
    print(f"{total:6d} {total_free:6d}  TOTAL raw hex literals in code (all / outside named definitions)")
    for v, n in vals.most_common(top): print(f"   {n:5d} {v}")

main(sys.argv[1:])
