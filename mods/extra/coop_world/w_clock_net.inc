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
#if COOP_WCN_NUM == 14
/* (LLL, WP-S's) the puzzle pieces' own words past dActor_c (daObjFl_Puzzle_c:
   its step, shake, timer, state, type, flags), the rest of the block derived
   from its place or this console's (its coins' manager's number, its script) */
static u16 WCN(fl_puzzle)[4] = {0x328, 0x330, 0x334, 0x338}; /* (nothing const in a level's section) */
#endif
/* (for the 1.4) a looping sound's registry number (Audio::play_long's: each
   console's own counter) and a particle's (the tornado's) are never copied:
   the decider's would be another sound or effect live here, moved to this
   actor and kept alive. The classes of this level that keep one (its course's
   objects in decomp-readable's course/*.cpp), one word each, its profile above
   its offset, compared with constants (no table: 52 B at most in a level's
   overlay); the tornado's three words in one range */
#ifndef WCN_K
/* (G12 27/12, WP-L's R3) the copy as it comes (WCN(ibuf), nw its words): its words, then their bits (each one come,
   not skipped by its decider); none in its actor before all are in (its records' bits: s_wc.in.got) */
#define WCN_BW(nw) ((nw) + ((nw) + 31) / 32)
#define WCN_K(p, o) ((u32)(p) << 16 | (o))
#define WCN_TORNADO(k) ((k) - WCN_K(PROFILE_TORNADO, 0x364) <= 8) /* (0x364, 0x368: its particles; 0x36c: its sound) */
#endif
#undef WCN_SND
#if COOP_WCN_NUM == 7
#define WCN_SND(k) ((k) == WCN_K(PROFILE_BK_ROTEBAR, 0x320) || (k) == WCN_K(PROFILE_UPDOWN_LIFT, 0x378) || (k) == WCN_K(PROFILE_BK_LIFT01, 0x38c))
#elif COOP_WCN_NUM == 14
#define WCN_SND(k) ((k) == WCN_K(PROFILE_PATH_LIFT, 0x4a8))
#elif COOP_WCN_NUM == 16
#define WCN_SND(k)                                                                                                         \
    ((k) == WCN_K(PROFILE_PATH_LIFT, 0x4a8) || (k) == WCN_K(PROFILE_HS_UPDOWN_LIFT, 0x378) || (k) == WCN_K(PROFILE_CT_MECHA04S, 0x398) \
     || WCN_TORNADO(k))
#elif COOP_WCN_NUM == 17 || COOP_WCN_NUM == 21
#define WCN_SND(k) ((k) == WCN_K(PROFILE_BIRIKYU, 0x428))
#elif COOP_WCN_NUM == 27
#define WCN_SND(k) ((k) == WCN_K(PROFILE_CT_MECHA04L, 0x398) || (k) == WCN_K(PROFILE_CT_MECHA04S, 0x398) || (k) == WCN_K(PROFILE_BIRIKYU, 0x428))
#elif COOP_WCN_NUM == 28 || COOP_WCN_NUM == 35 || COOP_WCN_NUM == 37 || COOP_WCN_NUM == 39
#define WCN_SND(k) ((k) == WCN_K(PROFILE_BIRIKYU, 0x428) || (k) == WCN_K(PROFILE_OBJ_FLAMETHROWER, 0x468))
#elif COOP_WCLK_COPY == 1
#define WCN_SND(k) /* (the resident net: every class) */                                                                    \
    ((k) == WCN_K(PROFILE_CT_MECHA04L, 0x398) || (k) == WCN_K(PROFILE_CT_MECHA04S, 0x398) || (k) == WCN_K(PROFILE_PATH_LIFT, 0x4a8)    \
     || (k) == WCN_K(PROFILE_UPDOWN_LIFT, 0x378) || (k) == WCN_K(PROFILE_HS_UPDOWN_LIFT, 0x378)                                     \
     || (k) == WCN_K(PROFILE_SL_ICEBLOCK, 0x328) || (k) == WCN_K(PROFILE_BK_ROTEBAR, 0x320) || (k) == WCN_K(PROFILE_BIRIKYU, 0x428)  \
     || (k) == WCN_K(PROFILE_SLIDE_BOX, 0x4f0) || (k) == WCN_K(PROFILE_OBJ_FLAMETHROWER, 0x468)                                     \
     || (k) == WCN_K(PROFILE_BK_LIFT01, 0x38c) || WCN_TORNADO(k))
#endif
static int WCN(kind)(const dActor_c *a, u32 off) {
    if ((off >= 116 && off < 128) || (off >= 196 && off < 200))
        return 0;
#ifdef WCN_SND
    {
        const u32 key = WCN_K(a->actor_id_value, off);
        if (WCN_SND(key))
            return 0;
    }
#endif
#if COOP_WCN_NUM == 14
    if (a->actor_id_value == PROFILE_FL_PUZZLE && off >= 212) {
        int k;
        for (k = 0; k < 4; k++)
            if (off == WCN(fl_puzzle)[k])
                return 1;
        return 0;
    }
#endif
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
/* (G12 27/12, WP-L's R3) the copy under way as it comes, a block from where the sender's comes (coop_wclk_buf: the
   ARM7 arena's heap, the sound heap's room, the actors' heap with 8 KB kept): in this overlay's bss (0 at each load),
   its level's alone; given back before its level goes (net_frame), never in another load: a stage gone in the middle
   of a copy (no frame of its net between) would leave it taken for good, none frees itself (G7b) */
static u32 *WCN(ibuf);
#define WCN_RIDES(w) (s_wc.rid1 == (u16)((w) + 1)) /* our player on it, or in the air since it last stood on it (w_clock.inc) */
static void WCN(in_free)(void) {
    if (WCN(ibuf) != 0)
        coop_wclk_buf_free(WCN(ibuf)); /* (in its actor already, or never: one stopped halfway leaves it as it was) */
    WCN(ibuf) = 0;
}
static void WCN(in_end)(int done) {
    WCN(in_free)();
    if (!done)
        coop_wclk_need(s_wc.in.wid); /* (asked again later) */
    else {
        dActor_c *a = coop_world_find(s_wc.in.wid);
        int k = coop_wclk_find(s_wc.in.wid);
        if (k < g_coop_wclk_n) /* (G6: a correction set meanwhile, a coop_wclk_shift too, is not the copy's) */
            coop_wclk_drop(k);
        if (a != 0 && s_wc.in.lagOk) /* (its replay from Tc to now: due now) */
            coop_wclk_set(coop_wclk_find(s_wc.in.wid), s_wc.in.wid, s_wc.in.lag, !(COOP_ACTOR_TICK_HI(a) & 1));
        if (WCN(ev)(s_wc.in.wid, COOP_WCLK_EV_DONE))
            g_coop_wclk_st[11]++;
    }
    s_wc.in.st = 0;
    g_coop_wclk_cp = 0;
}
/* all its records in: its plain words in at once, its tick its decider's then (Tc), its replay brings it to
   now (in_end). (G12 27/12, WP-L 06:04) not while our player stands on it (stream_in, st 3): the pyramid's lift
   that a late member, back by the top, stood on, its own still up there, went down to its decider's at once,
   from under it (a fall of ~4 700 units). It runs meanwhile, ours, under our player (its puppet elsewhere on its
   decider's). Once our player stands on something else (a jump from it is still on it, WCN_RIDES): in, within 3 s
   of its last record, else asked again (net_frame); 60 s on, in all the same (the lift's ride down is 16 s; a copy
   at a time) */
static void WCN(apply)(dActor_c *a) {
    u32 nw = WCN(size)(a), k, *b = WCN(ibuf), *p, *t;
    if (b == 0 || (nw + COOP_WCLK_CW - 1) / COOP_WCLK_CW != s_wc.in.nc) {
        WCN(in_end)(0);
        return;
    }
    p = b + nw; /* (its words' bits) */
    WCN(bands)();
    t = (u32 *)((u8 *)a + COOP_WCLK_OFS);
    for (k = 0; k < nw; k++) {
        u32 v = b[k];
        int kd;
        if (!(p[k >> 5] >> (k & 31) & 1))
            continue;
        kd = WCN(kind)(a, COOP_WCLK_OFS + 4 * k);
        if (kd == 0 || (kd == 2 && WCN(ptr)(t[k])))
            continue;
        if (COOP_WCLK_OFS + 4 * k == 176) /* (m_flags: its view bits ours) */
            v = (v & ~(u32)ACTOR_MFLAG_NOT_VISIBLE) | (t[k] & ACTOR_MFLAG_NOT_VISIBLE);
        t[k] = v;
    }
    coop_wclk_tick_set(a, (u32)s_wc.in.TcHi << 16 | s_wc.in.Tc);
    WCN(in_end)(1);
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
    s_wc.out.TcHi = (u8)(COOP_ACTOR_TICK_HI(a) >> 3);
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
#if COOP_WCLK_COPY == 1
    coop_wclk_burst_out(d, room); /* (the resident stream's: the burst's that went in, w_clock.inc) */
#endif
    if (b == 0)
        return 0;
    s_wc.out.mask &= s_w.s.mask; /* (one who left takes it no more) */
    if (s_wc.out.mask == 0 || s_wc.out.rounds >= 8 || (u32)(s_w.s.F - s_wc.out.t0) > 1800u || !s_w.on) {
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
    d[5] = (u8)(m | s_wc.out.TcHi << 2); /* (its skip bits, Tc's bits 16-20) */
    MI_CpuCopy8(b + k, d + 6, 4 * n);
    if (++s_wc.out.next * COOP_WCLK_CW >= nw) {
        s_wc.out.next = 0;
        s_wc.out.rounds++;
    }
    g_coop_wclk_st[13]++;
    return WCN_H + COOP_WCLK_CHDR + 4 * (int)n;
}
/* (classes.inc's coop_world_pkg_stream_in, or its level package's) a member's record: a part of the
   state we asked for, kept; all in, its plain words in its actor at once (G12 27/12, WP-L's R3: each
   record went in as it came, and a copy stopped halfway, its decider gone, its records late or a
   newcomer's session at F 0, left its actor half copied: RR's carpet up in the air, waiting, out of
   the late member's reach) */
static void WCN(stream_in)(int aid, const u8 *d, int len, s16 f) {
    dActor_c *a;
    u32 nw, c, n, j, k, Tc, *b, *p;
    u8 o;
    (void)f;
    if (s_wc.in.st == 0 || s_wc.in.st == 3 || len < COOP_WCLK_CHDR + 4 || (CoopWid)coop_w_get16(d) != s_wc.in.wid)
        return; /* (st 3: all in already) */
    a = coop_world_find(s_wc.in.wid);
    if (a == 0 || coop_world_decides(a) || (nw = WCN(size)(a)) == 0) {
        WCN(in_end)(0);
        return;
    }
    o = coop_world_owner(s_wc.in.wid);
    if (aid != (o == COOP_AID_NONE ? s_w.auth : o))
        return; /* (not its decider's) */
    if (s_wc.in.st == 2 && WCN(ibuf) == 0) { /* (its records kept in another load of this level: gone with its heap) */
        WCN(in_end)(0);
        return;
    }
    Tc = coop_w_get16(d + 2) | (u32)(d[5] >> 2 & 31) << 16;
    if (s_wc.in.st == 1 || Tc != ((u32)s_wc.in.TcHi << 16 | s_wc.in.Tc)) { /* (its first record, or a copy taken again there) */
        if (s_wc.in.st == 1) { /* (its block, nw words and their bits; none: asked again later) */
            WCN(in_free)();
            if ((WCN(ibuf) = (u32 *)coop_wclk_buf(4 * WCN_BW(nw))) == 0) {
                WCN(in_end)(0);
                return;
            }
        }
        s_wc.in.st = 2;
        s_wc.in.Tc = (u16)Tc;
        s_wc.in.TcHi = (u8)(Tc >> 16);
        s_wc.in.nc = (u16)((nw + COOP_WCLK_CW - 1) / COOP_WCLK_CW);
        MI_CpuClear8(s_wc.in.got, sizeof(s_wc.in.got));
        MI_CpuClear8(WCN(ibuf) + nw, 4 * (WCN_BW(nw) - nw));
        g_coop_wclk_cp = 1;
    }
    b = WCN(ibuf);
    p = b + nw; /* (its words' bits) */
    c = d[4];
    n = (u32)(len - COOP_WCLK_CHDR) / 4;
    for (j = 0; j < n && j < COOP_WCLK_CW; j++) {
        u32 i = c * COOP_WCLK_CW + j;
        if (i >= nw || (d[5] >> j & 1))
            continue;
        MI_CpuCopy8(d + 6 + 4 * j, b + i, 4);
        p[i >> 5] |= 1u << (i & 31);
    }
    if (c < s_wc.in.nc)
        s_wc.in.got[c >> 5] |= 1u << (c & 31);
    s_wc.in.t = s_w.s.F;
    for (k = 0; k < s_wc.in.nc && (s_wc.in.got[k >> 5] >> (k & 31) & 1); k++)
        ;
    if (k < s_wc.in.nc)
        return;
    if (WCN_RIDES(s_wc.in.wid)) { /* all in, our player on it (or jumping from it): its words once it is off (net_frame) */
        (void)WCN(ev)(s_wc.in.wid, COOP_WCLK_EV_DONE); /* (its decider's records stop: we have them all) */
        s_wc.in.st = 3;
        s_wc.in.t = s_w.s.F;
        g_coop_wclk_cp = 0; /* (it runs meanwhile, under our player: not held) */
        return;
    }
    WCN(apply)(a);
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
#if COOP_WCN_NUM == 27
/* (TTC's net alone, this overlay's bss: 0 at each load) our arrival looked
   at; a band come once our mechanisms ran; the band come (for
   coop_wclk_ttc_band); the frames they stood for its band */
static u8 s_ttc_go, s_ttc_late, s_ttc_band;
static u16 s_ttc_wait;
#include "game/game_mode.h" /* (GAME_MODE_CASTLE_FALL: the ending and its credits) */
extern unsigned char g_game_mode;
/* (TTC's net alone) the belts' behavior (daObjCtMecha04_c, CT_MECHA04L and
   04S: slot 6 of its class's vtable, in ov065's .data, loaded and unloaded
   with this overlay, TTC's: our frame sets it again at each load). Out of
   the players' view retail's skips its logic (clockwork_conveyor_belt.cpp
   :176), the random band's draws and the timer of its way among it, while
   its tick counts on (its profile's 0x02: never stopped): its state was its
   view's past, not its tick's (a replay from tick 0, or a console that saw it
   cross a view's edge a few frames apart, drew at other ticks). With the
   link up its logic runs as in view, its sound unheard as retail's out of
   view (play_long out of reach), its view bit back after (the drawing reads
   CamBits, not this bit): its tick's alone in every band, as it comes, in a
   replay or at a view's edge (coordinator 26/12 10:16) */
typedef s32 (*CoopWclkBehavior)(dActor_c *);
extern "C" CoopWclkBehavior _ZTV16daObjCtMecha04_c[]; /* (ov065: its class's vtable) */
#define COOP_WCLK_BELT_SLOT 6                          /* (an actor's behavior() in its vtable) */
static CoopWclkBehavior s_ttc_belt;                    /* (retail's) */
static s32 coop_wclk_belt(dActor_c *a) {
    FxVec3 cs;
    s32 r;
    if (!(a->m_flags & ACTOR_MFLAG_OFF_SCREEN) || !coop_native())
        return s_ttc_belt(a);
    cs = a->m_cam_space_pos;
    a->m_cam_space_pos.x = a->m_cam_space_pos.y = a->m_cam_space_pos.z = S32_MAX; /* (its sound: unheard) */
    a->m_flags &= ~ACTOR_MFLAG_OFF_SCREEN;
    r = s_ttc_belt(a);
    a->m_flags |= ACTOR_MFLAG_OFF_SCREEN;
    a->m_cam_space_pos = cs;
    return r;
}
/* each frame (coop_native/clock.inc: our mechanisms stand from the level
   change on, g_coop_wclk_bh 1): at our arrival, nobody whose band can be
   TTC's, they go; else at the band's coming (coop_wclk_ttc_take), or once we
   are the authority (every member known), nobody is left to wait for, or
   after COOP_WCLK_BAND_WAIT frames (ours: a band later asks for their states) */
static void coop_wclk_ttc_wait(void) {
    if (g_next_sublevel >= 0) { /* (a level comes, TTC again too) */
        s_ttc_go = 0;
        s_ttc_wait = 0;
        return;
    }
    if (!s_ttc_go) {
        s_ttc_go = 1;
        /* (the credits' scene there: each console plays it by itself from its first frame, its band the same for all,
           coop_fin_cast; a guest waited 3 s, its mechanisms that late behind the host's till the scene's end, x202) */
        if (g_coop_wclk_bh == 1 && (g_game_mode == GAME_MODE_CASTLE_FALL || !(coop_native() && coop_wclk_band_others(1))))
            g_coop_wclk_bh = 0;
    }
    if (g_coop_wclk_bh == 1 && (++s_ttc_wait > COOP_WCLK_BAND_WAIT || (s_w.on && s_w.authMask != 0xff && s_w.auth == (s_w.s.me & 3)) ||
                                !coop_wclk_band_others(s_ttc_wait < COOP_WAUTH_TIE + 32)))
        g_coop_wclk_bh = 0;
    if (g_coop_wclk_bh == 0 && s_ttc_wait != 0) {
        g_coop_wclk_st[14] = s_ttc_wait; /* (the lab's) */
        s_ttc_wait = 0;
    }
}
/* (TTC's class's take) a snapshot's band (d[3], its decider's), another
   than ours: kept for coop_wclk_ttc_band, which gives it to WP-W (the take's
   own coop_wpw_band_in not in TTC: s_wc.bandT set first); our mechanisms
   still stand (g_coop_wclk_bh 2), or they ran (s_ttc_late). Ours the same
   while they stand: they go */
static void coop_wclk_ttc_take(dActor_c *a, const u8 *d, s32 age) {
    u8 b = (u8)(d[3] & 3); /* (its bits 2-6: the lag's) */
    if (b != coop_wpw_band_out()) {
        if (s_wc.bandT == 0) {
            s_ttc_band = b;
            s_wc.bandT = 60;
            g_coop_wclk_st[6]++;
            if (g_coop_wclk_bh == 1)
                g_coop_wclk_bh = 2;
            else
                s_ttc_late = 1;
        }
    } else if (g_coop_wclk_bh == 1) {
        g_coop_wclk_bh = 0;
    }
    coop_wclk_take(a, d, age);
}
#define COOP_WCN_TAKE coop_wclk_ttc_take
/* (TTC's net alone) TTC's band come from its authority (coop_wclk_ttc_take),
   given to WP-W once: its TTC part (coop_lv27_wpw_frame) sets the mechanisms
   again with it, as their start would have, and brings back to tick 0 or asks
   the whole state of one that ran (coordinator 26/12 09:55: WP-W owns their
   state at the band's coming, G12 the clock: when it comes, when it is set).
   Ours that still stand (g_coop_wclk_bh 2) stand one frame more (3), so that
   WP-W's part ran before they go, whatever the packages' order */
static void coop_wclk_ttc_band(void) {
    if (g_coop_wclk_bh == 3) {
        g_coop_wclk_bh = 0;
        return;
    }
    coop_wpw_band_in(s_ttc_band);
    g_coop_wclk_st[s_ttc_late ? 16 : 15]++;
    s_ttc_late = 0;
    if (g_coop_wclk_bh == 2)
        g_coop_wclk_bh = 3;
}
#endif
/* each frame: a copy asked with no answer, or whose records stopped, asked
   again later; the next one asked every 16 frames */
static void WCN(net_frame)(void) {
#if COOP_WCLK_COPY == 2
    s_wc.netF = s_w.s.F; /* (its level's net is here: take's long gaps go to it) */
#endif
#if COOP_WCN_NUM == 27
    if (_ZTV16daObjCtMecha04_c[COOP_WCLK_BELT_SLOT] != coop_wclk_belt) { /* (TTC loaded: retail's vtable again) */
        s_ttc_belt = _ZTV16daObjCtMecha04_c[COOP_WCLK_BELT_SLOT];
        _ZTV16daObjCtMecha04_c[COOP_WCLK_BELT_SLOT] = coop_wclk_belt;
    }
    if (g_coop_wclk_bh >= 2 || s_ttc_late)
        coop_wclk_ttc_band(); /* (TTC: its band come) */
    coop_wclk_ttc_wait();
#endif
#if COOP_WCLK_COPY == 2
#define WCN_GOING (g_next_sublevel >= 0) /* (a level comes: this overlay goes) */
#else
#define WCN_GOING 0
#endif
    if (WCN(ibuf) != 0 && (s_wc.in.st == 0 || WCN_GOING)) { /* (a copy stopped by the session's change,
            coop_wclk_frame, or by its level's coming: its block back while its heap is, its actor left as it was) */
        WCN(in_free)();
        s_wc.in.st = 0;
        g_coop_wclk_cp = 0;
    }
    if (WCN_GOING && s_wc.out.buf != 0)
        coop_wclk_out_end(); /* (ours going out, the same: back to its heap before the level goes, WP-L) */
#undef WCN_GOING
    /* (elapsed times unsigned, here and in stream_out: F is 0 again at a newcomer's coop_sync_reset) */
    if (g_players[0] != 0 && (g_players[0]->m_mesh_clsn.m_flags & BGCH_ACTR_ON_GROUND))
        s_wc.rid1 = (u16)(coop_world_pkg_floor() + 1); /* (in the air: the last, a jump from it; coop_wclk_fix's too) */
    if (s_wc.in.st == 3) { /* (all in, our player on it when they came: in once it stands on something else, or 60 s on) */
        dActor_c *a = coop_world_find(s_wc.in.wid);
        u32 dt = (u32)(s_w.s.F - s_wc.in.t);
        if (a == 0 || coop_world_decides(a))
            WCN(in_end)(0);
        else if (dt > 1800u)
            WCN(apply)(a);
        else if (!WCN_RIDES(s_wc.in.wid)) {
            if (dt > 90u)
                WCN(in_end)(0); /* (G7b: words of long ago, and a replay blind to its decider's passengers: a fresh copy) */
            else
                WCN(apply)(a);
        }
    } else if (s_wc.in.st != 0 && (u32)(s_w.s.F - s_wc.in.t) > (s_wc.in.st == 1 ? 240u : 90u))
        WCN(in_end)(0);
    if (s_wc.in.st == 0 && s_wc.needN != 0 && (s_w.s.F & 15) == 0)
        WCN(ask)();
}
#if COOP_WCLK_COPY == 2
/* its level's CLOCK class: the resident one's, with the net's event
   (coop_wclk_class asks for it, through coop_world_lv_class) */
#ifndef COOP_WCN_TAKE
#define COOP_WCN_TAKE coop_wclk_take
#endif
static CoopWorldClass WCN(cls_) = {0, COOP_WCLK_LEN, COOP_WCF_TICK | COOP_WCF_ALWAYS, coop_wclk_put, COOP_WCN_TAKE, WCN(event), coop_wclk_want};
static const CoopWorldClass *WCN(cls)(u16 profile) {
    return coop_wclk_is(profile) ? &WCN(cls_) : 0;
}
#ifndef COOP_WCN_CLK
#define COOP_WCN_CLK 0 /* (its level's fast-forward, CoopLvPkg.clk: RR's, w_clock_rr.inc) */
#endif
CoopLvPkg WCN(pkg) = {COOP_LV_MAGIC, COOP_WCN_NUM, {0, 0, 0}, WCN(cls), WCN(net_frame), 0, 0, 0, WCN(stream_out), WCN(stream_in), COOP_WCN_CLK};
#endif
#undef COOP_WCN_CLK
#undef COOP_WCN_TAKE
#undef WCN_H
#undef WCN
