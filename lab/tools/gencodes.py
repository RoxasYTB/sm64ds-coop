#!/usr/bin/env python3
"""web/codes.json: what each COOP log code means, for the lab's log view.
From docs/coop-debug-codes.html (code, fields, text) and every Coop_Log(code, a, b, c)
of the mod's source (argument expressions, the comment above, file:line)."""
import re, json, html, sys, os, glob
REPO = sys.argv[1] if len(sys.argv) > 1 else '/home/yohan/Projets/sm64ds-coop'
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), '..', 'web', 'codes.json')

def text(s):
    s = re.sub(r'<[^>]+>', '', s)
    return html.unescape(s).replace('‑', '-').strip()

codes = {}
doc = open(os.path.join(REPO, 'docs/coop-debug-codes.html'), encoding='utf-8').read()
for m in re.finditer(r'<tr><td[^>]*>(\d+)</td><td class="f">(.*?)</td><td>(.*?)</td></tr>', doc, re.S):
    c, f, d = int(m.group(1)), text(m.group(2)), text(m.group(3))
    d = re.sub(r'^(changé|nouveau|nouvelle)\s*', '', d)
    e = codes.setdefault(c, {'sites': []})
    e['fields'] = f
    e['doc'] = d

def args_of(src, i):
    # i: index just after "Coop_Log(" ; split the call's arguments (balanced)
    depth, cur, out = 0, '', []
    while i < len(src):
        ch = src[i]
        if ch in '([{': depth += 1
        elif ch in ')]}':
            if depth == 0:
                out.append(cur.strip()); return out
            depth -= 1
        if ch == ',' and depth == 0:
            out.append(cur.strip()); cur = ''
        else:
            cur += ch
        i += 1
    return out

for path in sorted(glob.glob(os.path.join(REPO, 'mods/**/*.cpp'), recursive=True) +
                   glob.glob(os.path.join(REPO, 'include/*.h'))):
    src = open(path, encoding='utf-8', errors='replace').read()
    lines = src.split('\n')
    rel = os.path.relpath(path, REPO)
    for m in re.finditer(r'\bCoop_Log\(\s*(\d+)\s*,', src):
        c = int(m.group(1))
        a = args_of(src, m.start() + len('Coop_Log('))
        ln = src.count('\n', 0, m.start())
        # the comment nearest above (or on the line)
        com = ''
        cur = lines[ln]
        mm = re.search(r'/\*(.*?)(\*/|$)|//(.*)$', cur)
        if mm: com = (mm.group(1) or mm.group(3) or '').strip()
        k = ln - 1
        while not com and k >= max(0, ln - 4):
            t = lines[k].strip()
            mm = re.search(r'/\*(.*?)(\*/|$)|//(.*)$', t)
            if mm and (t.startswith('/*') or t.startswith('//') or t.startswith('*')):
                com = (mm.group(1) or mm.group(3) or '').strip()
            elif t.startswith('*'):
                com = t.lstrip('* ').rstrip('*/ ').strip()
            k -= 1
        # the function it is in
        fn = ''
        for k in range(ln, max(0, ln - 400), -1):
            mm = re.match(r'^(?:extern "C" )?(?:static )?(?:inline )?[\w\s\*]+?\b(\w+)\s*\([^;]*$', lines[k])
            if mm and not lines[k].startswith(' ') and mm.group(1) not in ('if', 'for', 'while', 'switch'):
                fn = mm.group(1); break
        e = codes.setdefault(c, {'sites': []})
        e['sites'].append({'at': f'{rel}:{ln+1}', 'fn': fn, 'args': a[1:4], 'note': com[:160]})

json.dump({str(k): v for k, v in sorted(codes.items())}, open(OUT, 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
print(len(codes), 'codes ->', OUT)
