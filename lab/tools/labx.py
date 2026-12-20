"""labx.py: helpers for the issue tests (lakitu11.py, whomp13.py, lobby9.py): the lab on
port XP (env, default 8200), symbols from the build's final_link.o.xMAP (env XMAP).
poke() is the debug ROM's mailbox cmd 6."""
import json, os, struct, sys, time, urllib.request
P = int(os.environ.get('XP', '8200'))
def H(): return 'http://127.0.0.1:%d' % P
def set_port(p):
    global P; P = p
def get(path, t=8, raw=False):
    for k in range(4):
        try:
            with urllib.request.urlopen(H() + path, timeout=t) as r:
                b = r.read()
                return b if raw else json.loads(b)
        except Exception as e:
            err = e; time.sleep(0.5)
    return None
def post(path, t=8):
    try:
        urllib.request.urlopen(urllib.request.Request(H() + path, data=b'', method='POST'), timeout=t).read()
    except Exception:
        pass
def st(acts=False):
    for _ in range(6):
        s = get('/api/state' + ('' if acts else '?acts=0'))
        if s and 'inst' in s: return s['inst']
        time.sleep(1)
    return []
def press(i, keys='', frames=6, gap=0, tx=None, ty=None):
    q = '/api/press?i=%d&frames=%d&gap=%d' % (i, frames, gap)
    if keys: q += '&keys=' + keys
    if tx is not None: q += '&tx=%d&ty=%d' % (tx, ty)
    post(q)
def place(i, x, y, z, ang=None):
    q = '/api/lab?i=%d&cmd=2&x=%g&y=%g&z=%g' % (i, x, y, z)
    if ang is not None: q += '&arg=%d' % (ang & 0xffff)
    post(q)
def place_sync(i, x, y, z, ang=None, ahead=20):
    """console i's player to (x, y, z) on every console of its session at once (cmd 7, session frame F + ahead)"""
    I = st(); me = I[i]
    mates = [m for m in I if m.get('level') == me.get('level') and m.get('phase') == 1]
    if ang is None: ang = int(me['pl'][0]['ry'])
    tf = max(int(m['F']) for m in mates) + ahead
    arg = (tf & 0xffff) | (int(me['aid']) & 3) << 16 | ((ang & 0xffff) >> 4) << 18
    for m in mates:
        post('/api/lab?i=%d&cmd=7&x=%g&y=%g&z=%g&arg=%d' % (int(m['i']), x, y, z, arg))
    t0 = time.time()
    while time.time() - t0 < 6 and int(st()[i].get('F', 0)) <= tf: time.sleep(0.2)
def warp(level, star=0, ent=0, i=None):
    a = level | ent << 8 | (star + 1) << 16
    post('/api/lab?%s&cmd=1&arg=%d' % ('all=1' if i is None else 'i=%d' % i, a))
def poke(addr, orv, andm=0, i=None):
    """*(u32*)addr = (old & andm) | orv, on console i (None: all)"""
    def f(v):
        v &= 0xffffffff
        if v >= 1 << 31: v -= 1 << 32
        return v / 4096.0
    post('/api/lab?%s&cmd=6&arg=%d&x=%.10f&y=%.10f' % ('all=1' if i is None else 'i=%d' % i, addr, f(orv), f(andm)))
def mem(i, addr, n):
    return get('/api/mem?i=%d&addr=%d&len=%d' % (i, addr, n), raw=True)
def r32(i, a): return struct.unpack('<I', mem(i, a, 4))[0]
def sym(name, xmap=None):
    xmap = xmap or os.environ.get('XMAP')
    for line in open(xmap, errors='replace'):
        if line.startswith('#>') and (' %s ' % name) in line + ' ':
            return int(line[2:].split()[0], 16)
        p = line.split()
        if len(p) >= 4 and p[3] == name:
            try: return int(p[0], 16)
            except ValueError: pass
    return None
def actors(i, actlist):
    out = []; node = r32(i, actlist); g = 0
    while 0x02000000 <= node < 0x02400000 and g < 1500:
        b = mem(i, node, 12); a = struct.unpack('<I', b[8:12])[0]; node = struct.unpack('<I', b[4:8])[0]; g += 1
        if not (0x02000000 <= a < 0x02400000): continue
        h = mem(i, a, 0x10)
        out.append((a, struct.unpack('<H', h[12:14])[0]))
    return out
def logs(i, after=0, coop=True):
    r = get('/api/log?i=%d&coop=%d&after=%d&max=5000' % (i, 1 if coop else 0, after)) or []
    return r
def brief(I):
    return ' | '.join('P%d L%s a%s ph%s nm%s F%s %s' % (int(x['i']) + 1, x.get('level'), x.get('area'), x.get('phase'), x.get('nm'), x.get('F'),
                      'CRASH' if x.get('crash') else '') for x in I)
def shot(i, path):
    b = get('/api/shot?i=%d' % i, raw=True, t=15)
    open(path, 'wb').write(b)
def alllogs(i, coop=True):
    out = []; after = 0
    while True:
        r = logs(i, after, coop)
        if not r: break
        out += r; after = r[-1][0]
        if len(r) < 5000: break
    return out
