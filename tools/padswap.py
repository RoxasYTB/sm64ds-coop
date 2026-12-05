#!/usr/bin/env python3
"""One gamepad, two melonDS. The real pad is grabbed and cloned into two virtual
pads ("Coop pad p1"/"Coop pad p2", same buttons/axes, so the same mapping works).
Events go to one clone: L2 -> p1, R2 -> p2. melonDS p1 uses clone 1, p2 clone 2
(JoystickID set by coopplay.sh). Needs rw on /dev/uinput (group input)."""
import array, fcntl, glob, os, struct, sys, time

EV_SYN, EV_KEY, EV_ABS = 0, 1, 3
BTN_TL2, BTN_TR2 = 0x138, 0x139
def IOC(d, t, nr, size): return (d << 30) | (size << 16) | (ord(t) << 8) | nr
EVIOCGRAB = IOC(1, 'E', 0x90, 4)
EVIOCGID = IOC(2, 'E', 0x02, 8)
def EVIOCGBIT(ev, n): return IOC(2, 'E', 0x20 + ev, n)
def EVIOCGABS(a): return IOC(2, 'E', 0x40 + a, 24)
UI_SET_EVBIT, UI_SET_KEYBIT, UI_SET_ABSBIT = IOC(1, 'U', 100, 4), IOC(1, 'U', 101, 4), IOC(1, 'U', 103, 4)
UI_DEV_CREATE = IOC(0, 'U', 1, 0)

def find_pad():
    for n in sorted(glob.glob("/sys/class/input/event*/device/name")):
        name = open(n).read().strip().lower()
        if "coop pad" in name: continue
        if ("controller" in name or "gamepad" in name) and not ("motion" in name or "touchpad" in name):
            return "/dev/input/" + n.split("/")[4]

def bits(fd, ev, n):
    b = array.array('B', [0] * n); fcntl.ioctl(fd, EVIOCGBIT(ev, n), b)
    return [i for i in range(n * 8) if b[i // 8] >> (i % 8) & 1]

def clone(fd, name):
    keys, axes = bits(fd, EV_KEY, 96), bits(fd, EV_ABS, 8)
    bid = array.array('H', [0] * 4); fcntl.ioctl(fd, EVIOCGID, bid)
    u = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
    for ev in (EV_KEY, EV_ABS): fcntl.ioctl(u, UI_SET_EVBIT, ev)
    for k in keys: fcntl.ioctl(u, UI_SET_KEYBIT, k)
    mx, mn, fz, fl = [0] * 64, [0] * 64, [0] * 64, [0] * 64
    for a in axes:
        ai = array.array('i', [0] * 6); fcntl.ioctl(fd, EVIOCGABS(a), ai)
        fcntl.ioctl(u, UI_SET_ABSBIT, a); mn[a], mx[a], fz[a], fl[a] = ai[1], ai[2], ai[3], ai[4]
    os.write(u, struct.pack("80s4HI64i64i64i64i", name.encode(), *bid, 0, *mx, *mn, *fz, *fl))
    fcntl.ioctl(u, UI_DEV_CREATE)
    return u, {a: (mn[a] + mx[a]) // 2 for a in axes}, keys

def emit(u, t, c, v):
    os.write(u, struct.pack("llHHi", 0, 0, t, c, v) + struct.pack("llHHi", 0, 0, EV_SYN, 0, 0))

def release(u, mid, keys):  # nothing stays held on the clone we leave
    for k in keys: emit(u, EV_KEY, k, 0)
    for a, m in mid.items():
        if a not in (2, 5): emit(u, EV_ABS, a, m)   # sticks back to centre
        else: emit(u, EV_ABS, a, 0)                 # triggers released

def sync(fd, pad):  # the clone we switch to takes the real sticks where they are now
    u, mid, _ = pad
    for a in mid:
        if a in (2, 5): continue
        ai = array.array('i', [0] * 6); fcntl.ioctl(fd, EVIOCGABS(a), ai)
        emit(u, EV_ABS, a, ai[0])

while True:
    dev = find_pad()
    if not dev:
        time.sleep(2); continue
    try:
        fd = os.open(dev, os.O_RDONLY)
        pads = [clone(fd, "Coop pad p1"), clone(fd, "Coop pad p2")]
        time.sleep(0.2)
        for pd in pads:
            release(*pd)                # a new uinput axis reads 0 (= full up-left), not centre
        fcntl.ioctl(fd, EVIOCGRAB, 1)   # melonDS no longer sees the real pad
        cur = 0
        sync(fd, pads[cur])
        print("pad:", dev, "-> Coop pad p1/p2, now p1", flush=True)
        while ev := os.read(fd, 24):
            _, _, t, c, v = struct.unpack("llHHi", ev)
            if t == EV_KEY and c in (BTN_TL2, BTN_TR2):
                if v == 1:
                    new = 0 if c == BTN_TL2 else 1
                    if new != cur:
                        release(*pads[cur]); cur = new; sync(fd, pads[cur]); print("now p%d" % (cur + 1), flush=True)
                continue
            if t == EV_ABS and c in (2, 5): continue  # L2/R2 analog part
            if t in (EV_KEY, EV_ABS): emit(pads[cur][0], t, c, v)
    except OSError as e:
        print("pad lost:", e, flush=True)
        for u, _, _ in locals().get("pads", []):
            try: os.close(u)
            except OSError: pass
        pads = []
        time.sleep(2)
