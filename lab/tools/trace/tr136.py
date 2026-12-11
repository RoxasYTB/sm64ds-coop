# tr136.py logdir [n]: the dumped actor's words (log 136) by frame and offset, where the consoles differ
import sys
D=sys.argv[1]; N=[int(x) for x in sys.argv[2].split(',')] if len(sys.argv)>2 else [1,2,3,4]; LV=int(sys.argv[3]) if len(sys.argv)>3 else None
def rd(p):
    out={}; keep=None; on=True
    for l in open('%s/p%d.log'%(D,p),errors='replace'):
        f=l.split()
        if len(f)>=7 and f[0]=='COOP':
            if f[3]=='53':
                if LV is None or int(f[4])==LV: out={}; on=True
                else:
                    on=False
            if not on: continue
            if f[3]=='136':
                try: out[(int(f[4])//1000,(int(f[4])%1000)*4)]=(int(f[5])&0xffff)|((int(f[6])&0xffff)<<16)
                except ValueError: pass
    return out
W=[rd(p) for p in N]
for k in sorted(set().union(*W)):
    v=[w.get(k) for w in W]
    if len(set(v))>1: print('did %d off 0x%03x'%(k[0],k[1]),[('%08x'%x) if x is not None else None for x in v])
