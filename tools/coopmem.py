#!/usr/bin/env python3
"""Snapshot SM64DS co-op state via melonDS GDB stub: interrupt, read, continue.
Usage: coopmem.py [port ...]"""
import socket, struct, sys, time
RT_PTR, SUBLEVEL, LINK = 0x020a0f60, 0x0209F2F8, 0x0209E64C

class Stub:
    def __init__(s, port):
        s.s = socket.create_connection(("127.0.0.1", port), timeout=3); s.buf = b""
    def _read_pkt(s):
        end = time.time() + 3
        while time.time() < end:
            i = s.buf.find(b"$")
            if i >= 0:
                j = s.buf.find(b"#", i)
                if j >= 0 and len(s.buf) >= j + 3:
                    d = s.buf[i + 1:j]; s.buf = s.buf[j + 3:]; s.s.sendall(b"+"); return d.decode()
            try:
                c = s.s.recv(65536)
            except socket.timeout:
                continue
            if not c: raise EOFError("stub closed")
            s.buf += c
        raise TimeoutError("no reply")
    def cmd(s, c):
        b = c.encode(); s.s.sendall(b"$" + b + b"#%02x" % (sum(b) & 0xff)); return s._read_pkt()
    def mem(s, a, n):
        out = b""
        while n:
            k = min(n, 0x100); out += bytes.fromhex(s.cmd(f"m{a:x},{k:x}")); a += k; n -= k
        return out

def snap(port):
    st = Stub(port)
    try:
        st.s.sendall(b"\x03"); st._read_pkt()          # halt -> stop reply
        rt = struct.unpack("<I", st.mem(RT_PTR, 4))[0]
        print(f"[{port}] rt=0x{rt:08x} sublevel={st.mem(SUBLEVEL,1)[0]} linkStarted={st.mem(LINK,1)[0]}")
        if rt:
            f = st.mem(rt + 0x1c80, 12)
            n = "active isHost wmState localAid connMask sendBusy scanCh green".split()
            print("   " + " ".join(f"{k}={f[i]}" for i, k in enumerate(n)), "seq=%d cool=%d" % struct.unpack_from("<HH", f, 8))
            for i in range(5):
                m, fl, lv, ar, x, y, z, ry, an = struct.unpack_from("<BBBBiiihH", st.mem(rt + 0x1c8c + 28 * i, 28))
                print("   " + ("local" if i == 0 else f"peer{i-1}"), f"magic={m:02x} fl={fl} lvl={lv} area={ar} pos=({x>>12},{y>>12},{z>>12}) anim={an}")
    finally:
        try: st.s.sendall(b"$c#63")                      # always resume
        except OSError: pass
        st.s.close()

for p in (sys.argv[1:] or ["3333"]):
    try: snap(int(p))
    except Exception as e: print(f"[{p}] error: {e}")
