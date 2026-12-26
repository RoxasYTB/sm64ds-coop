/* coop_world/w_clock_net.inc (G12): G2's net, a CLOCK actor's whole state
   from its decider (w_clock.inc: why, and its resident half: its state, the
   gaps that ask for it, its held actor). Included once, resident
   (COOP_WCLK_COPY 1: WCN(x) is coop_wclk_x), or once in each overlay of the
   levels that have it (COOP_WCLK_COPY 2, CORE-API.md §10: COOP_WCN_LV the
   level on two digits, COOP_WCN_NUM its number; WCN(x) coop_lvNN_wclk_x),
   each copy its own code, its class and its CoopLvPkg (nothing const). */
#if COOP_WCLK_COPY == 2
#define WCN_P(lv, x) coop_lv##lv##_wclk_##x
#define WCN_Q(lv, x) WCN_P(lv, x)
#define WCN(x) WCN_Q(COOP_WCN_LV, x)
#define WCN_H 0 /* (its level package's record: the core writes its header) */
#else
#define WCN(x) coop_wclk_##x
#define WCN_H 3 /* (wid COOP_WID_STREAM, its len) */
#endif
/* its words past m_pos (its heap block's size), 0: not copied */
static u32 WCN(size)(const dActor_c *a) {
    const u8 *p = (const u8 *)a;
    u32 s;
    if (*(const u16 *)(p - 16) != 21828) /* 'UD': a used expanded-heap block */
        return 0;
    s = *(const u32 *)(p - 12) & ~3u;
    return s > COOP_WCLK_OFS && s <= COOP_WCLK_OFS + 4 * COOP_WCLK_MAXW ? (s - COOP_WCLK_OFS) >> 2 : 0;
}
/* a word at off: 0 never copied (each console's own: its camera-space
   position, its clip result, view bits and tick, a mesh collider's place in
   this console's table, issue #6b), 1 always (dActor_c's plain values), 2
   unless it is a pointer or an actor's number on either console */
static int WCN(kind)(const dActor_c *a, u32 off) {
    if ((off >= 116 && off < 128) || (off >= 196 && off < 200))
        return 0;
    if (off >= 296 && off < 316 && *(const u32 *)((const u8 *)a + 292) == (u32)_ZTV10dBgW_KcMbg)
        return 0;
    return off < 208 && !(off >= 200 && off < 204) ? 1 : 2;
}
/* this console's pointers (heap, VRAM) and actors' numbers, now */
static void WCN(bands)(void) {
    dActor_c *x;
    u32 lo = 0xffffffffu;
    if (s_wc.heapLo == 0)
        s_wc.heapLo = OS_GetInitArenaLo(0);
    for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
        if (x->unique_id != 0 && x->unique_id < lo)
            lo = x->unique_id;
    s_wc.uLo = lo;
    s_wc.uHi = fBase_c::m_root_unique_id > lo ? fBase_c::m_root_unique_id : lo;
}
static int WCN(ptr)(u32 v) {
    dActor_c *x;
    if ((v & 3) == 0 && ((v >= s_wc.heapLo && v < COOP_RAM_END) || (v >> 24) == COOP_VRAM_BANK))
        return 1;
    if (v - s_wc.uLo >= s_wc.uHi - s_wc.uLo)
        return 0;
    for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x)) /* (in the band: a live actor's number?) */
        if (x->unique_id == v)
            return 1;
    return 0;
}
static int WCN(ev)(CoopWid w, u8 code) {
    CoopWorldEv e;
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_CLASS;
    e.wid = w;
    e.arg[0] = code;
    return coop_world_send(&e);
}
static void WCN(in_end)(int done) {
    if (!done)
        coop_wclk_need(s_wc.in.wid); /* (asked again later) */
    else {
        dActor_c *a = coop_world_find(s_wc.in.wid);
        if (a != 0 && s_wc.in.lagOk) /* (its replay from Tc to now: due now) */
            coop_wclk_set(coop_wclk_find(s_wc.in.wid), s_wc.in.wid, s_wc.in.lag);
        if (WCN(ev)(s_wc.in.wid, COOP_WCLK_EV_DONE))
            g_coop_wclk_st[11]++;
    }
    s_wc.in.st = 0;
    g_coop_wclk_cp = 0;
}
/* (CoopWorldClass.event) its decider: a copy asked (its state at its tick now,
   one at a time: another asks again), or taken (no more of it) */
static void WCN(event)(dActor_c *a, const CoopWorldEv *e) {
    u32 n, k, *b;
    const u32 *s = (const u32 *)((const u8 *)a + COOP_WCLK_OFS);
    if (e->type != COOP_WEV_CLASS || (e->arg[0] != COOP_WCLK_EV_COPY && e->arg[0] != COOP_WCLK_EV_DONE)) {
        coop_world_pkg_clock_ev(a, e); /* (not ours: classes.inc, G6's) */
        return;
    }
    if (e->arg[0] == COOP_WCLK_EV_DONE) {
        if (s_wc.out.buf != 0 && s_wc.out.wid == e->wid && (s_wc.out.mask &= (u8)~(1u << (e->from & 3))) == 0)
            coop_wclk_out_end(); /* (everyone has it) */
        return;
    }
    if (!coop_world_decides(a))
        return;
    if (s_wc.out.buf != 0) {
        if (s_wc.out.wid == e->wid) { /* (another member: it takes the records from now on, a whole round) */
            s_wc.out.mask |= (u8)(1u << (e->from & 3));
            s_wc.out.rounds = 0;
            s_wc.out.t0 = s_w.s.F;
        }
        return; /* (another actor's: asked again) */
    }
    if ((n = WCN(size)(a)) == 0)
        return;
    if ((b = (u32 *)coop_wclk_buf(4 * (n + (n + 31) / 32))) == 0)
        return;
    WCN(bands)();
    MI_CpuClear8(b + n, 4 * ((n + 31) / 32));
    for (k = 0; k < n; k++) {
        int kd = WCN(kind)(a, COOP_WCLK_OFS + 4 * k);
        b[k] = s[k];
        if (kd == 0 || (kd == 2 && WCN(ptr)(s[k])))
            b[n + (k >> 5)] |= 1u << (k & 31);
    }
    s_wc.out.buf = b;
    s_wc.out.wid = e->wid;
    s_wc.out.Tc = COOP_ACTOR_TICK(a);
    s_wc.out.nw = (u16)n;
    s_wc.out.next = 0;
    s_wc.out.rounds = 0;
    s_wc.out.mask = (u8)(1u << (e->from & 3));
    s_wc.out.t0 = s_w.s.F;
    g_coop_wclk_st[12]++;
}
/* (classes.inc's coop_world_pkg_stream_out, or its level package's) its next
   record, in the room left (WCN_H: our own header, the resident stream's) */
static int WCN(stream_out)(u8 *d, int room) {
    u32 k, n, j, m = 0, nw = s_wc.out.nw, *b = s_wc.out.buf;
    if (b == 0)
        return 0;
    s_wc.out.mask &= s_w.s.mask; /* (one who left takes it no more) */
    if (s_wc.out.mask == 0 || s_wc.out.rounds >= 8 || s_w.s.F - s_wc.out.t0 > 1800 || !s_w.on) {
        coop_wclk_out_end(); /* (taken or not: asked again) */
        return 0;
    }
    k = s_wc.out.next * COOP_WCLK_CW;
    n = nw - k < COOP_WCLK_CW ? nw - k : COOP_WCLK_CW;
    if (room < WCN_H + COOP_WCLK_CHDR + 4 * (int)n)
        return 0;
#if WCN_H
    coop_w_put16(d, COOP_WID_STREAM);
    d[2] = (u8)(COOP_WCLK_CHDR + 4 * n);
    d += WCN_H;
#endif
    coop_w_put16(d, s_wc.out.wid);
    coop_w_put16(d + 2, s_wc.out.Tc);
    d[4] = (u8)s_wc.out.next;
    for (j = 0; j < n; j++)
        m |= (b[nw + ((k + j) >> 5)] >> ((k + j) & 31) & 1) << j;
    d[5] = (u8)m;
    MI_CpuCopy8(b + k, d + 6, 4 * n);
    if (++s_wc.out.next * COOP_WCLK_CW >= nw) {
        s_wc.out.next = 0;
        s_wc.out.rounds++;
    }
    g_coop_wclk_st[13]++;
    return WCN_H + COOP_WCLK_CHDR + 4 * (int)n;
}
/* (classes.inc's coop_world_pkg_stream_in, or its level package's) a member's record: a part of the
   state we asked for, its plain words in */
static void WCN(stream_in)(int aid, const u8 *d, int len, s16 f) {
    dActor_c *a;
    u32 nw, c, n, j, k, Tc, *t;
    u8 o;
    (void)f;
    if (s_wc.in.st == 0 || len < COOP_WCLK_CHDR + 4 || (CoopWid)coop_w_get16(d) != s_wc.in.wid)
        return;
    a = coop_world_find(s_wc.in.wid);
    if (a == 0 || coop_world_decides(a) || (nw = WCN(size)(a)) == 0) {
        WCN(in_end)(0);
        return;
    }
    o = coop_world_owner(s_wc.in.wid);
    if (aid != (o == COOP_AID_NONE ? s_w.auth : o))
        return; /* (not its decider's) */
    Tc = coop_w_get16(d + 2);
    if (s_wc.in.st == 1 || Tc != s_wc.in.Tc) { /* (its first record, or a copy taken again there) */
        s_wc.in.st = 2;
        s_wc.in.Tc = (u16)Tc;
        s_wc.in.nc = (u16)((nw + COOP_WCLK_CW - 1) / COOP_WCLK_CW);
        MI_CpuClear8(s_wc.in.got, sizeof(s_wc.in.got));
        g_coop_wclk_cp = 1;
    }
    WCN(bands)();
    c = d[4];
    n = (u32)(len - COOP_WCLK_CHDR) / 4;
    t = (u32 *)((u8 *)a + COOP_WCLK_OFS);
    for (j = 0; j < n && j < COOP_WCLK_CW; j++) {
        u32 i = c * COOP_WCLK_CW + j, v;
        int kd;
        if (i >= nw || (d[5] >> j & 1))
            continue;
        kd = WCN(kind)(a, COOP_WCLK_OFS + 4 * i);
        if (kd == 0 || (kd == 2 && WCN(ptr)(t[i])))
            continue;
        MI_CpuCopy8(d + 6 + 4 * j, &v, 4);
        if (COOP_WCLK_OFS + 4 * i == 176) /* (m_flags: its view bits ours) */
            v = (v & ~(u32)ACTOR_MFLAG_NOT_VISIBLE) | (t[i] & ACTOR_MFLAG_NOT_VISIBLE);
        t[i] = v;
    }
    if (c < s_wc.in.nc)
        s_wc.in.got[c >> 5] |= 1u << (c & 31);
    s_wc.in.t = s_w.s.F;
    for (k = 0; k < s_wc.in.nc && (s_wc.in.got[k >> 5] >> (k & 31) & 1); k++)
        ;
    if (k == s_wc.in.nc) { /* all in: its tick is its decider's then, its replay brings it to now */
        COOP_ACTOR_TICK(a) = (u16)Tc;
        WCN(in_end)(1);
    }
}
/* the nearest level object whose gap asks for a copy: asked of its decider */
static void WCN(ask)(void) {
    const daPly_c *p = g_players[0];
    u32 best = 0xffffffffu;
    int k, bw = -1;
    for (k = 0; k < COOP_WID_DIDS; k++) {
        dActor_c *a;
        u32 d;
        if (!(s_wc.need[k >> 5] >> (k & 31) & 1))
            continue;
        a = coop_world_find((CoopWid)k);
        if (a == 0 || coop_world_decides(a)) {
            s_wc.need[k >> 5] &= ~(1u << (k & 31));
            s_wc.needN--;
            continue;
        }
        d = p == 0 ? 0 : (u32)coop_w_abs((a->m_pos.x - p->m_pos.x) >> 12) + (u32)coop_w_abs((a->m_pos.z - p->m_pos.z) >> 12);
        if (d < best) {
            best = d;
            bw = k;
        }
    }
    if (bw < 0 || !WCN(ev)((CoopWid)bw, COOP_WCLK_EV_COPY))
        return;
    s_wc.need[bw >> 5] &= ~(1u << (bw & 31));
    s_wc.needN--;
    if ((k = coop_wclk_find((CoopWid)bw)) < g_coop_wclk_n)
        coop_wclk_drop(k); /* (its state comes: no replay meanwhile) */
    s_wc.in.wid = (u16)bw;
    s_wc.in.st = 1;
    s_wc.in.lagOk = 0;
    s_wc.in.t = s_w.s.F;
    g_coop_wclk_st[10]++;
}
/* each frame: a copy asked with no answer, or whose records stopped, asked
   again later; the next one asked every 16 frames */
static void WCN(net_frame)(void) {
#if COOP_WCLK_COPY == 2
    s_wc.netF = s_w.s.F; /* (its level's net is here: take's long gaps go to it) */
#endif
    if (s_wc.in.st != 0 && s_w.s.F - s_wc.in.t > (s_wc.in.st == 1 ? 240 : 90))
        WCN(in_end)(0);
    if (s_wc.in.st == 0 && s_wc.needN != 0 && (s_w.s.F & 15) == 0)
        WCN(ask)();
}
#if COOP_WCLK_COPY == 2
/* its level's CLOCK class: the resident one's, with the net's event
   (coop_wclk_class asks for it, through coop_world_lv_class) */
static CoopWorldClass WCN(cls_) = {0, COOP_WCLK_LEN, COOP_WCF_TICK | COOP_WCF_ALWAYS, coop_wclk_put, coop_wclk_take, WCN(event), coop_wclk_want};
static const CoopWorldClass *WCN(cls)(u16 profile) {
    return coop_wclk_is(profile) ? &WCN(cls_) : 0;
}
CoopLvPkg WCN(pkg) = {COOP_LV_MAGIC, COOP_WCN_NUM, {0, 0, 0}, WCN(cls), WCN(net_frame), 0, 0, 0, WCN(stream_out), WCN(stream_in)};
#endif
#undef WCN_H
#undef WCN
