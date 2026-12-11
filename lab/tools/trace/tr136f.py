# tr136f.py logdir n1,n2 level [frames]: the tracked actor's whole state (log 136 deltas) rebuilt per frame; diff per frame
import sys
TAG=__import__('os').environ.get('TAG','136'); D=sys.argv[1]; N=[int(x) for x in sys.argv[2].split(',')]; LV=int(sys.argv[3]); FR=[int(x) for x in sys.argv[4].split(',')] if len(sys.argv)>4 else None
def rd(p):
    ev={}; on=False
    for l in open('%s/p%d.log'%(D,p),errors='replace'):
        f=l.split()
        if len(f)>=7 and f[0]=='COOP':
            if f[3]=='53': on=int(f[4])==LV; ev={} if on else ev
            if on and f[3]==TAG:
                F=int(f[4])//1000; o=(int(f[4])%1000)*4; v=(int(f[5])&0xffff)|((int(f[6])&0xffff)<<16)
                ev.setdefault(F,{})[o]=v
    st={}; out={}
    for F in sorted(ev): st.update(ev[F]); out[F]=dict(st)
    return out
W=[rd(p) for p in N]
Fs=sorted(set(W[0])&set(W[1]))
def at(w,F):
    k=[x for x in w if x<=F]; return w[max(k)] if k else {}
for F in (FR or Fs):
    a=at(W[0],F); b=at(W[1],F)
    d=[o for o in sorted(set(a)|set(b)) if a.get(o,0)!=b.get(o,0) and not (0x74<=o<=0x7c)]
    if FR or F<12 or F%25==0: print(F, ' '.join('%03x:%08x/%08x'%(o,a.get(o,0),b.get(o,0)) for o in d))
