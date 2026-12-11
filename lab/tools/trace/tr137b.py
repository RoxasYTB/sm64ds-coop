# tr137b.py logdir [n]: per actor, the frames where the consoles agree (=) or not (x)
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
            if f[3]=='137':
                try: out[(int(f[4])//1000,int(f[4])%1000,int(f[6]))]=int(f[5])
                except ValueError: pass
    return out
W=[rd(p) for p in N]
keys=sorted(set((k[1],k[2]) for w in W for k in w))
Fs=sorted(set(k[0] for w in W for k in w))
print('F from',Fs[0],'to',Fs[-1])
for key in keys:
    line=''
    for F in Fs:
        v=[w.get((F,)+key) for w in W]
        line+= '.' if all(x is None for x in v) else ('=' if len(set(v))==1 else ('x' if None not in v else '?'))
    print('%4d %5s %s'%(key[0],hex(key[1]),line))
