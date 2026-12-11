# dumpdiff.py a.log b.log: every dump (140..144) in both logs, paired in order of the level (log 53 a), diffed
import re,sys,collections
def blocks(fn):
    out=[]; lv=None; cur=None
    for l in open(fn,errors='replace'):
        m=re.match(r'COOP \d+ -?\d+ (\d+) (-?\d+) (-?\d+) (-?\d+)',l)
        if not m: continue
        t,a,b,c=map(int,m.groups())
        if t==53: lv=a
        elif t==140 and a>=0: cur={'lv':lv,'F':a,'hf':b,'parts':c,'lvl':{},'sp':collections.Counter()}
        elif t==142 and cur is not None: cur['lvl'][a]=(b,c)
        elif t==143 and cur is not None: cur['sp'][(a,b,c)]+=1
        elif t==144 and cur is not None: out.append(cur); cur=None
    return out
A=blocks(sys.argv[1]); B=blocks(sys.argv[2])
bl=collections.defaultdict(list)
for x in B: bl[(x['lv'],x['F'])].append(x)
for x in A:
    ys=bl.get((x['lv'],x['F']))
    if not ys: print('L%s F%d: no pair'%(x['lv'],x['F'])); continue
    y=ys.pop(0)
    dl=[k for k in set(x['lvl'])|set(y['lvl']) if x['lvl'].get(k)!=y['lvl'].get(k)]
    ds=(x['sp']-y['sp'])+(y['sp']-x['sp'])
    kinds=collections.Counter()
    for (aid,_,_),n in ds.items(): kinds[hex(aid)]+=n
    lk=collections.Counter(hex(k%1000) + ('p' if x['lvl'].get(k,(0,0))[0]!=y['lvl'].get(k,(0,0))[0] else 's') for k in dl)
    print('L%s F%d parts %d: level %s | spawned %s'%(x['lv'],x['F'],x['parts'],dict(lk),dict(kinds)))
