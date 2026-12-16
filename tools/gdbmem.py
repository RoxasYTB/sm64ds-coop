#!/usr/bin/env python3
"""Minimal GDB remote client for melonDS's stub: read/write memory, regs, breakpoints.

  gdbmem.py PORT read ADDR LEN        hex dump (halts, reads, continues)
  gdbmem.py PORT regs                  r0-r15, cpsr
  gdbmem.py PORT break ADDR [TIMEOUT]  run to ADDR, print regs, remove bp, continue
  gdbmem.py PORT halt | cont
"""
import socket, sys, time

class G:
    def __init__(self, port):
        self.s = socket.create_connection(("127.0.0.1", port), timeout=5)
        self.buf = b""
    def _send(self, d):
        pkt = b"$" + d + b"#%02x" % (sum(d) & 0xff)
        self.s.sendall(pkt)
    def _recv(self, timeout=5):
        self.s.settimeout(timeout)
        while True:
            while self.buf[:1] in (b"+", b"-"):
                self.buf = self.buf[1:]
            if b"$" in self.buf and b"#" in self.buf[self.buf.index(b"$"):]:
                i = self.buf.index(b"$"); j = self.buf.index(b"#", i)
                if len(self.buf) >= j + 3:
                    d = self.buf[i + 1:j]; self.buf = self.buf[j + 3:]
                    self.s.sendall(b"+")
                    return d
            self.buf += self.s.recv(65536)
    def cmd(self, d, timeout=5):
        self._send(d); return self._recv(timeout)
    def halt(self):
        self.s.sendall(b"\x03")
        try: return self._recv(2)
        except socket.timeout: return b""
    def cont(self):
        self._send(b"c")
    def read(self, addr, n):
        out = b""
        while n > 0:
            k = min(n, 0x400)
            r = self.cmd(b"m%x,%x" % (addr, k))
            out += bytes.fromhex(r.decode()); addr += k; n -= k
        return out
    def write(self, addr, data):
        return self.cmd(b"M%x,%x:%s" % (addr, len(data), data.hex().encode()))
    def regs(self):
        r = bytes.fromhex(self.cmd(b"g").decode())
        return [int.from_bytes(r[i*4:i*4+4], "little") for i in range(len(r)//4)]

def main():
    port = int(sys.argv[1]); op = sys.argv[2]; g = G(port)
    if op == "read":
        a = int(sys.argv[3], 0); n = int(sys.argv[4], 0)
        g.halt(); d = g.read(a, n); g.cont()
        for i in range(0, len(d), 16):
            print("%08x: %s" % (a + i, d[i:i+16].hex(" ")))
    elif op == "write":
        a = int(sys.argv[3], 0); g.halt(); print(g.write(a, bytes.fromhex(sys.argv[4]))); g.cont()
    elif op == "regs":
        g.halt(); r = g.regs(); g.cont()
        print(" ".join("r%d=%08x" % (i, v) for i, v in enumerate(r[:16])), "cpsr=%08x" % r[16] if len(r) > 16 else "")
    elif op == "break":
        a = int(sys.argv[3], 0); t = float(sys.argv[4]) if len(sys.argv) > 4 else 30
        g.halt(); print(g.cmd(b"Z0,%x,4" % a)); g._send(b"c")
        try: print("stop", g._recv(t))
        except socket.timeout: print("timeout"); g.halt()
        r = g.regs(); print(" ".join("r%d=%08x" % (i, v) for i, v in enumerate(r[:16])))
        g.cmd(b"z0,%x,4" % a); g.cont()
    elif op == "halt":
        print(g.halt())
    elif op == "cont":
        g.cont()

if __name__ == "__main__":
    main()
