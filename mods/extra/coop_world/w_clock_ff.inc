/* coop_world/w_clock_ff.inc (G12 26/12 l7): a long gap's fast-forward of
   TTC's mechanisms, all of it in TTC's overlay (w_clock.inc includes it in
   section coop_lv27; its package coop_lv27_wclk_ff, lv_pkgs.inc; its hook
   CoopLvPkg.clk, HOOKS.md g12-clk; nothing const: plain data, loaded with
   the overlay). A copy behind its decider replays its gap (coop_native/
   clock.inc's extra updates): 70 s behind is 2100 updates each, 27 us each,
   more than the fade's hold has. A mechanism of TTC in a band without
   randomness runs a cycle: its state (its fields below) is the same again
   every lam updates, but for its drifts (an angle that turns on, Δ more a
   cycle; an s16 that turns with it, compared as their difference). None of
   its updates reads a drift but by such a difference (approach_linear's
   short diff: the same steps from any angle), so k·lam updates on from any
   tick are its state with k·Δ more on each drift, its tick k·lam on. A copy
   COOP_WCLK_FF_MIN updates behind or more looks for its lam as it replays
   (Brent's, its drifts left out: each of its states seen, at its gate and
   after its update and each extra one; the lam its profile's first had,
   looked at first), sees one more cycle the same (each drift Δ on again),
   then jumps all the whole cycles of its gap left at once, the rest
   replayed (one update at least after: its model's matrices and colliders
   its own again): ~300 updates each at 70 s. Not seen again (a band's
   change), it looks again; a cycle longer than COOP_WCLK_FF_LMAX, or the
   random band: replayed. The random band's fade in too (coop_lv27_wclk_hold,
   in the package's frame: nothing of it resident), and a newcomer's asks past
   the session's burst, its fade in held on for them (coop_lv27_wclk_re). */
#include "nitro/os/os_irq_vblank.h" /* (OS_GetVBlankCount: the fade's count, coop_lv27_wclk_hold) */
#pragma push
#pragma thumb on
#define COOP_WCLK_FF_MIN  400  /* updates (13 s): a gap from this on is fast-forwarded */
#define COOP_WCLK_FF_LMAX 1024 /* updates: no longer cycle looked for */
#define COOP_WCLK_FFN     4    /* actors fast-forwarded at once */
#define COOP_WCLK_FFV     12   /* halfwords of a state at most */
#define COOP_TTC_RANDOM   2    /* (g_level_entry_band: TTC's random band, its mechanisms' draws: no cycle) */
#define COOP_WCLK_FF_PROF(a) ((u32)(a)->actor_id_value - 108 < 15u) /* (CT_MECHA01-12S: TTC's) */
#define COOP_WCLK_FF_HOLD 60   /* vblanks: coop_native/clock.inc's COOP_WCLK_HOLD (the fade in's 1 s from our session's
                                  start; its 2 s bound from the level's first frame) */
#define COOP_WCLK_RE   2       /* (l13, coop_lv27_wclk_re) asked ones the authority sends again a frame */
#define COOP_WCLK_REF  8       /* frames: one sent again no sooner than this after (its snapshot on its way) */
#define COOP_WCLK_REN  32      /* those kept (sent again, or seen asked again in the burst) */
#define COOP_WCLK_REA  192     /* session frames (6 s): none sent again past this (no fade in waits so long) */
struct CoopWClkFfF { /* a field: kind 0 n halfwords as they are, 1 a drift (n 1: an s16, 2: an s32), 2 an s16 that
                        turns with the drift before it (their difference as it is) */
    u16 off;
    u8 kind, n;
};
struct CoopWClkFf {
    dActor_c *a;
    u32 uid, t, tl;     /* its actor's unique id; the tick of the state kept (v); the last tick seen */
    u16 pw, lam;        /* Brent's power; its cycle (0: not seen yet) */
    u8 st, f, band, fr; /* 0 free, 1 looking, 2 a cycle seen (the next looked at), 3 seen twice: its jump; its
                           first field; the band; the frame it was last seen (s_wff.F) */
    s32 dl[2];          /* its drifts' Δ a cycle */
    u16 v[COOP_WCLK_FFV];
};
static struct { /* (one place: Thumb's literals; the overlay's bss: none at TTC's load) */
    u8 F, band;  /* frames (their low byte); the band of the cycles kept */
    u16 lam[15]; /* the cycle of the first one of each of TTC's profiles (108-122) seen twice */
    u16 no;      /* (G7b's review of 7429b99) the profiles given up in this band (no cycle within COOP_WCLK_FF_LMAX):
                    CAN 0 for them, the net's copy past COOP_WCLK_COPY_AT as before l7, not 30000 updates replayed */
    u8 hh, hd;   /* (l10, coop_lv27_wclk_hold) the stage's fade in: 0 not held (or let go), 1 held, our session not here
                    yet, 2 begun (hd: the vblanks coop_wclk_hold_frame took off its count then), 3 held, not ours */
    u16 v0;      /* (its low half) OS_GetVBlankCount at the level's first frame: coop_wclk_hold_frame's count from it */
    u8 ri;       /* (l13, coop_lv27_wclk_re) the authority's: the next place in rw */
    u8 rf[COOP_WCLK_REN];  /* their frames' low byte */
    u8 rs[COOP_WCLK_REN];  /* 1 sent again then, 0 seen asked again then (in the burst: sent again COOP_WCLK_REF frames on) */
    u16 rw[COOP_WCLK_REN]; /* the asked ones (their wid + 1) */
    CoopWClkFf c[COOP_WCLK_FFN];
} s_wff;
#if COOP_DEBUG
extern "C" {
u32 g_coop_wclk_ff[8]; /* (the lab's, in TTC's overlay: its load clears them) fast-forwards: 0 begun, 1 cycles seen, 2
                          seen twice, 3 updates jumped, 4 not seen again (looked for again), 5 the last cycle seen
                          twice, 6 its profile, 7 given up (no cycle within COOP_WCLK_FF_LMAX: its profile left to the
                          net's copy in this band) */
u32 g_coop_wclk_re[4]; /* (the lab's, l13: coop_lv27_wclk_re) 0 asked ones sent again (the authority), 1 asks sent past
                          the burst (a newcomer), 2 frames its fade in was held on for those in view, 3 the last
                          frame's ones in view without their phase */
}
#define COOP_WCLK_FFS(i, n) (g_coop_wclk_ff[i] += (n))
#define COOP_WCLK_RES(i, n) (g_coop_wclk_re[i] += (n))
#else
#define COOP_WCLK_FFS(i, n) ((void)0)
#define COOP_WCLK_RES(i, n) ((void)0)
#endif
#define COOP_WCLK_FP(o, n) {o, 0, n}
#define COOP_WCLK_FD(o, n) {o, 1, n}
#define COOP_WCLK_FR(o) {o, 2, 1}
static CoopWClkFfF s_wclk_ff_f[] = {
    {0, 0, 0},
    /* 1: CT_MECHA01-02, the rotating blocks: m_angle.z, m_target_angle_z with it; m_offset_y, m_wait_timer, m_state
       (m_variant); m_speed.y */
    COOP_WCLK_FD(0x90, 1), COOP_WCLK_FR(0x378), COOP_WCLK_FP(0x370, 4), COOP_WCLK_FP(0xa8, 2), {0, 0, 0},
    /* 6: CT_MECHA03, the pendulum: its swing's dir, accel, angle, speed, sound and pause timers (m_angle.z its angle) */
    COOP_WCLK_FP(0x31e, 6), {0, 0, 0},
    /* 8: CT_MECHA04L-S, the belts: m_belt_speed, m_direction_timer (their texture's place, drawn alone: left out) */
    COOP_WCLK_FP(0x38c, 2), COOP_WCLK_FP(0x39c, 1), {0, 0, 0},
    /* 11: CT_MECHA05, the bar: m_pos.x, z (its travel's, along its angle); m_travel, m_prev_travel, m_state_timer,
       m_state; m_horz_speed */
    COOP_WCLK_FD(0x5c, 2), COOP_WCLK_FD(0x64, 2), COOP_WCLK_FP(0x32c, 6), COOP_WCLK_FP(0x98, 2), {0, 0, 0},
    /* 16: CT_MECHA06-07, the cogs: m_prev_angle.y, m_angle.y with it; m_prev_angle.z their speed */
    COOP_WCLK_FD(0x94, 1), COOP_WCLK_FR(0x8e), COOP_WCLK_FP(0x96, 1), {0, 0, 0},
    /* 20: CT_MECHA08A-B, the lifts: m_pos.y, m_speed.y, m_move_timer, m_move_dir */
    COOP_WCLK_FP(0x60, 2), COOP_WCLK_FP(0xa8, 2), COOP_WCLK_FP(0x32c, 2), {0, 0, 0},
    /* 24: CT_MECHA09, the elevator: m_pos.y, m_direction, m_leg_timer, m_leg_length */
    COOP_WCLK_FP(0x60, 2), COOP_WCLK_FP(0x328, 3), {0, 0, 0},
    /* 27: CT_MECHA10, 12L-S, the hands: m_angle.y, m_target_angle_y with it; m_step_timer, m_dir_timer,
       m_angle_y_step */
    COOP_WCLK_FD(0x8e, 1), COOP_WCLK_FR(0x322), COOP_WCLK_FP(0x31e, 2), COOP_WCLK_FP(0x324, 1), {0, 0, 0},
    /* 32: CT_MECHA11, the spinner: m_angle.x; m_prev_angle.x its speed; its random direction and timers */
    COOP_WCLK_FD(0x8c, 1), COOP_WCLK_FP(0x92, 1), COOP_WCLK_FP(0x31e, 3), {0, 0, 0},
};
static u8 s_wclk_ff_p[15] = {1, 1, 6, 8, 8, 11, 16, 16, 20, 20, 24, 27, 32, 27, 27}; /* (profiles 108-122) */
static CoopWClkFf *coop_wclk_ff_find(const dActor_c *a) {
    CoopWClkFf *c;
    for (c = s_wff.c; c < s_wff.c + COOP_WCLK_FFN; c++)
        if (c->st != 0 && c->a == a && c->uid == a->unique_id)
            return c;
    return 0;
}
/* over its state's fields: mode 0 kept, 1 the same as kept (k > 0: each drift
   k·Δ on too), 2 its drifts' Δ from kept, 3 each drift k·Δ on */
static int coop_wclk_ff_walk(dActor_c *a, CoopWClkFf *c, int mode, s32 k) {
    const CoopWClkFfF *f = &s_wclk_ff_f[c->f];
    u16 *v = c->v;
    s32 *dl = c->dl, an = 0, av = 0;
    for (; f->n != 0; f++) {
        u8 *p = (u8 *)a + f->off;
        int i;
        if (f->kind == 0) {
            for (i = 0; i < f->n; i++, v++) {
                u16 x = ((const u16 *)p)[i];
                if (mode == 0)
                    *v = x;
                else if (mode == 1 && x != *v)
                    return 0;
            }
            continue;
        }
        {
            int w = f->n == 2;
            s32 x = w ? *(s32 *)p : *(s16 *)p, o = w ? (s32)(v[0] | (u32)v[1] << 16) : (s16)v[0], y = o + k * *dl;
            if (f->kind == 1) {
                an = x;
                av = o;
            }
            if (mode == 0) {
                v[0] = (u16)x;
                if (w)
                    v[1] = (u16)((u32)x >> 16);
            } else if (mode == 1) {
                if ((f->kind == 2 && (s16)(x - an) != (s16)(o - av)) || (k != 0 && (w ? x != y : (s16)x != (s16)y)))
                    return 0;
            } else if (mode == 2) {
                *dl = w ? x - o : (s16)(x - o);
            } else if (w) {
                *(s32 *)p = x + k * *dl;
            } else {
                *(s16 *)p = (s16)(x + k * *dl);
            }
            v += f->n;
            dl++;
        }
    }
    return 1;
}
/* its state at its tick now: Brent's, a cycle seen once then again */
static void coop_wclk_ff_see(dActor_c *a, CoopWClkFf *c) {
    u32 t, d;
    if (c == 0)
        return;
    c->fr = s_wff.F; /* (seen: kept, its jump to come too; G7b's review of 7429b99) */
    if (c->st == 3)
        return;
    t = coop_wclk_tick(a);
    if (t == c->tl)
        return; /* (seen: no update since) */
    c->tl = t;
    d = (t - c->t) & ((1u << COOP_WCLK_TICK_BITS) - 1);
    if (c->band != g_level_entry_band) { /* (another band: other cycles) */
        c->band = g_level_entry_band;
        c->st = c->band == COOP_TTC_RANDOM ? 0 : 1;
        c->lam = 0;
        c->pw = 1;
    } else if (c->st == 2) { /* a cycle seen: the next the same, its drifts Δ on again? */
        if (d < c->lam)
            return;
        if (d == c->lam && coop_wclk_ff_walk(a, c, 1, 1)) {
            c->st = 3;
            s_wff.lam[a->actor_id_value - 108] = c->lam;
            COOP_WCLK_FFS(2, 1);
#if COOP_DEBUG
            g_coop_wclk_ff[5] = c->lam;
            g_coop_wclk_ff[6] = a->actor_id_value;
#endif
            return;
        }
        c->st = 1; /* (not: looked for again from here) */
        c->lam = 0;
        c->pw = 1;
        COOP_WCLK_FFS(4, 1);
    } else if (coop_wclk_ff_walk(a, c, 1, 0) && (c->lam == 0 || d == c->lam)) { /* the state kept again: a cycle */
        coop_wclk_ff_walk(a, c, 2, 0);
        c->lam = (u16)d;
        c->st = 2;
        COOP_WCLK_FFS(1, 1);
    } else if (d < (c->lam != 0 ? c->lam : c->pw)) {
        return;
    } else if (c->lam != 0) { /* (its profile's first one's cycle is not its: Brent's from here) */
        c->lam = 0;
        c->pw = 1;
    } else if ((c->pw <<= 1) > COOP_WCLK_FF_LMAX) {
        c->st = 0; /* (none: replayed, its profile given up in this band) */
        s_wff.no |= (u16)(1u << (a->actor_id_value - 108));
        COOP_WCLK_FFS(7, 1);
        return;
    }
    coop_wclk_ff_walk(a, c, 0, 0); /* (Brent's tortoise here; or the cycle's first state) */
    c->t = t;
}
/* its whole cycles within its gap e jumped, one update at least left after
   (what it draws and shows comes from its state): the updates jumped */
static s32 coop_wclk_ff_jump(dActor_c *a, CoopWClkFf *c, s32 e) {
    s32 k = (e - 1) / c->lam;
    u32 t;
    c->st = 0;
    if (k <= 0 || c->band != g_level_entry_band)
        return 0;
    coop_wclk_ff_walk(a, c, 3, k);
    k *= c->lam;
    t = coop_wclk_tick(a) + (u32)k;
    COOP_ACTOR_TICK(a) = (u16)t;
    COOP_ACTOR_TICK_HI(a) = (u8)((COOP_ACTOR_TICK_HI(a) & 7) | (t >> 16 & 31) << 3);
    COOP_WCLK_FFS(3, (u32)k);
    return k;
}
/* (CoopLvPkg.clk, HOOKS.md g12-clk; coop_native/clock.inc's gate and extra
   updates, w_clock.inc's take) one of TTC's mechanisms e updates behind (n
   its extra updates now, then those left): SEE its state seen (n > 0: its
   jump, if seen twice); GATE, after coop_wclk_fix: one begun from
   COOP_WCLK_FF_MIN on, given up below half of it, its jump (its update
   follows); CAN, 1: the random band is not ours. The updates jumped */
#pragma push
#undef COOP_WCN_LV
#define COOP_WCN_LV 27
#include "coop_world/w_clock_dsn.inc"
#undef COOP_WCN_LV
#pragma pop
static s32 coop_lv27_wclk_ff_clk(dActor_c *a, int op, s32 e, int n) {
    CoopWClkFf *c;
    if (a->actor_id_value == PROFILE_DOSUN)
        return coop_lv27_wclk_dsn_clk(a, op, e); /* (x222: its own, in the random band too) */
    if (!COOP_WCLK_FF_PROF(a))
        return 0;
    if (op == COOP_LV_CLK_CAN)
        return g_level_entry_band != COOP_TTC_RANDOM && !(s_wff.no >> (a->actor_id_value - 108) & 1);
    c = coop_wclk_ff_find(a);
    if (op == COOP_LV_CLK_SEE) {
        coop_wclk_ff_see(a, c);
        return c != 0 && c->st == 3 && n > 0 ? coop_wclk_ff_jump(a, c, e) : 0;
    }
    if (c != 0 && c->st != 3 && e < COOP_WCLK_FF_MIN / 2) {
        c->st = 0; /* (its gap replayed: none to jump) */
        return 0;
    }
    if (c != 0)
        return c->st == 3 ? coop_wclk_ff_jump(a, c, e) : 0;
    if (n <= 0 || e < COOP_WCLK_FF_MIN || g_level_entry_band == COOP_TTC_RANDOM || (s_wff.no >> (a->actor_id_value - 108) & 1))
        return 0;
    for (c = s_wff.c; c->st != 0;)
        if (++c == s_wff.c + COOP_WCLK_FFN)
            return 0; /* (all under way: replayed meanwhile) */
    c->a = a;
    c->uid = a->unique_id;
    c->f = s_wclk_ff_p[a->actor_id_value - 108];
    c->band = g_level_entry_band;
    c->st = 1;
    c->pw = 1;
    c->lam = s_wff.lam[a->actor_id_value - 108];
    c->fr = s_wff.F;
    c->t = c->tl = coop_wclk_tick(a);
    coop_wclk_ff_walk(a, c, 0, 0);
    COOP_WCLK_FFS(0, 1);
    return 0;
}
/* (l13, the coordinator 27/12 02:12: the asks first, then the hold; none
   of it resident) a newcomer's CLOCK actors in its view without their phase
   (w_clock.inc's coop_wclk_unready: its asks, COOP_WCLK_ASK) were sent only
   by the session's burst, F 2-63, each once a round: one lost, or taken
   while its corrections were all in use (coop_wclk_set: out of phase, asked
   again), waited for the scan's next look, 64 frames on. 4J TTC (run29 27/12,
   the burst's second round cut at F 64): 3 of 8 in view out of phase at its
   first frame shown, theirs at F 55-115. Here the newcomer asks on past F 64
   while its fade in waits, and the authority sends one asked again at once
   (its burst's sent it this round, or is done), COOP_WCLK_RE a frame, not
   one sent again COOP_WCLK_REF frames before (its snapshot on its way). A
   lost ask or snapshot breaks nothing: the next frame's asks again, the
   burst and the scan as before. */
static int coop_lv27_wclk_re_at(CoopWid w) { /* its place in rw, -1 none */
    int i;
    for (i = 0; i < COOP_WCLK_REN; i++)
        if (s_wff.rw[i] == w + 1)
            return i;
    return -1;
}
static void coop_lv27_wclk_ask_on(void) { /* (a newcomer past the burst: w_clock.inc's coop_wclk_ask_out, past F 64) */
    u8 b[COOP_WSNAP_MAX];
    const u8 *m = (const u8 *)s_wc.ask;
    int i, j, n = 0;
    for (i = 0; i < COOP_WID_DIDS / 8 && m[(s_wc.askAt + i) % (COOP_WID_DIDS / 8)] == 0; i++)
        ;
    if (i == COOP_WID_DIDS / 8)
        return;
    i = (s_wc.askAt + i) % (COOP_WID_DIDS / 8);
    b[0] = COOP_WCLK_ASK;
    b[1] = (u8)i;
    for (j = 0; j < COOP_WSNAP_MAX - 2 && i + j < COOP_WID_DIDS / 8; j++)
        if ((b[2 + j] = m[i + j]) != 0)
            n = j + 1;
    s_wc.askAt = (u8)((i + n) % (COOP_WID_DIDS / 8));
    if (coop_world_snap_now(COOP_WID_STREAM, b, 2 + n))
        COOP_WCLK_RES(1, 1);
}
static void coop_lv27_wclk_re(void) {
    u32 F = (u32)s_w.s.F;
    u8 *m = (u8 *)s_wc.ask, d[COOP_WCLK_LEN];
    int i, b, k, burst, n = 0;
    if (!s_w.on || F - 2 >= COOP_WCLK_REA - 2)
        return;
    if (!coop_world_am_authority()) {
        if (F >= COOP_WCLK_BURST && g_coop_fade_hold != 0)
            coop_lv27_wclk_ask_on();
        return;
    }
    burst = F < COOP_WCLK_BURST && s_wc.bround < 2;
    for (i = 0; i < COOP_WID_DIDS / 8 && n < COOP_WCLK_RE; i++)
        for (b = 0; m[i] != 0 && b < 8 && n < COOP_WCLK_RE; b++) {
            CoopWid w = (CoopWid)(i * 8 + b);
            dActor_c *a;
            int seen;
            if (!(m[i] >> b & 1) || (burst && !(s_wc.sent[w >> 5] >> (w & 31) & 1)))
                continue; /* (the burst's to send first) */
            k = coop_lv27_wclk_re_at(w);
            if (k >= 0 && (u8)(F - s_wff.rf[k]) < COOP_WCLK_REF) {
                if (s_wff.rs[k] == 0)
                    m[i] &= (u8)~(1u << b); /* (seen asked again a moment ago: those asks were on their way) */
                continue;                   /* (sent again a moment ago: its snapshot on its way, still asked) */
            }
            m[i] &= (u8)~(1u << b); /* (asked again next frame if it does not come) */
            seen = k >= 0 && s_wff.rs[k] == 0; /* (seen asked again COOP_WCLK_REF frames ago, and still: lost) */
            if (k < 0) {
                k = s_wff.ri;
                s_wff.ri = (u8)((s_wff.ri + 1) % COOP_WCLK_REN);
                s_wff.rw[k] = (u16)(w + 1);
            }
            s_wff.rf[k] = (u8)F;
            s_wff.rs[k] = 0;
            if (burst && !seen)
                continue; /* (in the burst, its snapshot just sent: asked on past COOP_WCLK_REF frames, sent again) */
            a = coop_world_find(w);
            if (a == 0 || a->should_be_killed || !coop_wclk_is(a->actor_id_value))
                continue;
            coop_wclk_put(a, d);
            if (!coop_world_snap_now(w, d, COOP_WCLK_LEN))
                return;
            s_wff.rs[k] = 1;
            n++;
            COOP_WCLK_RES(0, 1);
        }
}
/* (l13, the hold's bound, the coordinator 02:12) our CLOCK actors in our
   view without their phase (coop_wclk_unready: asked for, its correction
   due, or its snapshot not come) */
static int coop_lv27_wclk_unseen_n(void) {
    dActor_c *a;
    int n = 0;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
        if (!a->should_be_killed && coop_wclk_is(a->actor_id_value) && !(COOP_ACTOR_TICK_HI(a) & 1) && coop_wclk_unready(a))
            n++;
    return n;
}
/* (l10, the coordinator 26/12 22:1x and 27/12 00:42: none of it resident)
   TTC's random band: no cycle to jump, a copy's whole gap replayed (70 s
   behind: 4 of 8 in view out of phase up to 5 s after 1 s, k7clk 26/12),
   so the stage's fade in may wait 2 s from the level's first frame (coop_
   native/clock.inc's bound), not 1 s from our session's start. coop_wclk_
   hold_frame runs before this (classes.inc's coop_world_pkg_frame: the
   level's packages last) and takes its count to 1 s at our session's
   start, each frame it is past it; here it is put back to the level's
   count in the random band, and kept to that 1 s in the others (a band
   that comes after our session's start, the authority's, too). Let go (0:
   in phase, or counted down), it stays so. */
static void coop_lv27_wclk_hold(void) {
    u8 v = g_coop_fade_hold;
    u16 k = (u16)OS_GetVBlankCount();
    int t, i;
    if (v == 0) {
        s_wff.hh = 0; /* (none held, or let go: the next one's at a level's first frame) */
        return;
    }
    if (s_wff.hh == 0) { /* (one begun: coop_wclk_hold_frame's count from the level's first frame, whole till our session) */
        s_wff.hh = v > COOP_WCLK_FF_HOLD ? 1 : 3;
        s_wff.v0 = (u16)(k - (2 * COOP_WCLK_FF_HOLD - v));
        return;
    }
    if (s_wff.hh == 3 || !coop_world_on())
        return;
    t = 2 * COOP_WCLK_FF_HOLD - (u16)(k - s_wff.v0); /* (the level's count: 2 s from its first frame) */
    if (s_wff.hh == 1) { /* (our session's start here: coop_wclk_hold_frame's 1 s from now) */
        s_wff.hd = t > COOP_WCLK_FF_HOLD ? (u8)(t - COOP_WCLK_FF_HOLD) : 0;
        s_wff.hh = 2;
    }
    if (g_level_entry_band != COOP_TTC_RANDOM)
        t -= s_wff.hd; /* (1 s from our session's start) */
    if (t + COOP_WCLK_FF_HOLD > 0 && (i = coop_lv27_wclk_unseen_n()) != 0) {
        /* (l13: one in view still without its phase: held on, its bound's 1 s more at most; above 1 s left, coop_wclk_
           hold_frame's count of frames held stays 0 there, so it lets it go in phase, or here at that bound) */
        t += COOP_WCLK_FF_HOLD;
        if (t > v) {
            g_coop_fade_hold = (u8)(t > 255 ? 255 : t);
            COOP_WCLK_RES(2, 1);
        }
#if COOP_DEBUG
        g_coop_wclk_re[3] = (u32)i;
#endif
        return;
    }
    if (t < 0)
        t = 0;
    if (g_level_entry_band == COOP_TTC_RANDOM ? t > v : t < v)
        g_coop_fade_hold = (u8)t;
}
/* (CoopLvPkg.frame) one whose gate has not come by for 2 frames given up
   (its actor gone, or no correction due); another band, other cycles */
static void coop_lv27_wclk_ff_frame(void) {
    CoopWClkFf *c;
    coop_lv27_wclk_hold();
    coop_lv27_wclk_re();
    s_wff.F++;
    for (c = s_wff.c; c < s_wff.c + COOP_WCLK_FFN; c++)
        if (c->st != 0 && (u8)(s_wff.F - c->fr) > 2)
            c->st = 0;
    if (s_wff.band != g_level_entry_band) {
        s_wff.band = g_level_entry_band;
        MI_CpuClear8(s_wff.lam, sizeof(s_wff.lam));
        s_wff.no = 0;
    }
}
CoopLvPkg coop_lv27_wclk_ff = {COOP_LV_MAGIC, 27 /* SUBLEVEL_CLOCK_TOWER */, {0, 0, 0}, 0, coop_lv27_wclk_ff_frame, 0, 0, 0,
                               0, 0, coop_lv27_wclk_ff_clk};
#pragma pop
