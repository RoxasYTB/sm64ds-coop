/* coop_world/w_clock_rr.inc (G12 27/12, G7a's RR report 02:14, WP-L's
   flamethrower 03:18): RR's mechanisms whose long gap is jumped, neither
   replayed nor copied, in RR's overlay (its net's package's clk:
   w_clock_net.inc's RR copy, COOP_WCN_CLK; HOOKS.md g12-clk; nothing
   resident, nothing const). RR has 58 CLOCK actors (star 1) for
   w_clock.inc's 32 corrections and 48 extra updates a frame: a member 70 s
   late is ~2100 updates behind on each; two of its four turntables never
   came into phase in 40 s (G7a's p3y). Past COOP_WCLK_COPY_AT (2 min) each
   is the net's copy, one at a time, its actor standing still meanwhile (the
   north turntable 17 s; the flamethrower did 90 ~15 s, then its phase
   jumped under WP-L's bot on its way: burnt 3 times out of 3). These two
   are a pure function of their tick: a turntable (RC_KAITEN,
   daObjKaitendai_c: each update turns its angle by its speed, nothing else
   of it changes) and a flamethrower (daObjFlamethrower_c: from its first
   update on, 60 updates on, 60 off, its flames one more or one less each
   update; no rng, no player). At its gate the turntable's whole gap is
   jumped (its angle on by the gap times its speed), the flamethrower's
   whole cycles (the rest, under 120 updates, replayed in a few frames),
   its own update this frame after it (the turntable's model and collider:
   what stands on it turned with it once). CAN: 1 for them (a gap up to
   COOP_WCLK_FF_FAR jumped, not copied). G6's platforms waiting for their
   passenger: their decider's phase at the take (WP-L's, w_clock.inc). The
   others are replayed as before. */
#pragma push
#pragma thumb on
#define COOP_WCLK_RR_FLAME 120 /* (daObjFlamethrower_c's cycle: PHASE_FRAMES on, as many off) */
#if COOP_DEBUG
u32 g_coop_wclk_rr[3]; /* (the lab's) turntables jumped, flamethrowers jumped, their updates jumped */
#define COOP_WCLK_RRS(i, n) (g_coop_wclk_rr[i] += (u32)(n))
#else
#define COOP_WCLK_RRS(i, n) ((void)0)
#endif
static s32 coop_lv28_wclk_rr_clk(dActor_c *a, int op, s32 e, int n) {
    u32 p = a->actor_id_value;
    (void)n;
    if (op == COOP_LV_CLK_SEE || (op == COOP_LV_CLK_GATE && e <= 0))
        return 0;
    if (p == PROFILE_RC_KAITEN) {
        if (op == COOP_LV_CLK_CAN)
            return 1;
        a->m_prev_angle.y = (s16)(a->m_prev_angle.y + e * a->m_prev_angle.z);
        a->m_angle.y = a->m_prev_angle.y;
        COOP_WCLK_RRS(0, 1);
    } else if (p == PROFILE_OBJ_FLAMETHROWER) {
        if (op == COOP_LV_CLK_CAN)
            return 1;
        if (coop_wclk_tick(a) == 0)
            return 0; /* (its first update not run yet: replayed first) */
        e -= e % COOP_WCLK_RR_FLAME;
        if (e <= 0)
            return 0;
        COOP_WCLK_RRS(1, 1);
    } else {
        return 0;
    }
    coop_wclk_tick_set(a, coop_wclk_tick(a) + (u32)e);
    COOP_WCLK_RRS(2, e);
    return e;
}
#undef COOP_WCLK_RR_FLAME
#pragma pop
