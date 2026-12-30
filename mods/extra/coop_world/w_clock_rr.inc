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
   update; no rng, no player). At its gate the whole gap is jumped: the
   turntable's angle on by the gap times its speed, the flamethrower's
   state, flames and timer those of its tick then (its whole cycles alone
   left the rest, under 120 updates, to the replay, whose 48 a frame went
   to RR's others first: a member 70 s late saw its flames the other way
   round for 16 s, run32's g12o-rr70); its own update this frame after it
   (the turntable's model and collider: what stands on it turned with it
   once; the flamethrower's sound is one it plays again each update, its
   flames' colliders and particles those of each update). CAN: 1 for them (a gap up to
   COOP_WCLK_FF_FAR jumped, not copied). G6's platforms waiting for their
   passenger: their decider's phase at the take (WP-L's, w_clock.inc). The
   others are replayed as before.
   (G12 27/12, QA's rrcopy on l27lean) a carpet (RC_CARPET,
   dPathLiftActor_c) that returns when left counts 300 updates without its
   rider (m_after_clsn_ran, cleared by each update), then goes home: its
   rider's puppet gives it once a frame (its stood_on, G6's w_ride.inc), so
   a replay of 455 updates in 12 frames (a newcomer's copy of the carpet
   under W, put in 15 s after it was taken) ran its 300 out on the way and
   sent it home, W's puppet on it there, waiting for good. Each of its
   replay's updates (n more to come in this frame) has its rider's while a
   member here stands on it (its newest record's floor). */
#pragma push
#pragma thumb on
#if COOP_DEBUG
u32 g_coop_wclk_rr[3]; /* (the lab's) turntables jumped, flamethrowers jumped, their updates jumped */
#define COOP_WCLK_RRS(i, n) (g_coop_wclk_rr[i] += (u32)(n))
#else
#define COOP_WCLK_RRS(i, n) ((void)0)
#endif
static s32 coop_lv28_wclk_rr_clk(dActor_c *a, int op, s32 e, int n) {
    u32 p = a->actor_id_value;
    if (op == COOP_LV_CLK_SEE) {
        if (p == PROFILE_RC_CARPET && n > 0) { /* (one with a replay has a wid: its correction's) */
            int k;
            for (k = 0; k < 4; k++)
                if (s_w.pup[k].on && s_w.pup[k].floorWid == (CoopWid)a->m_death_table_id)
                    ((dPathLiftActor_c *)a)->m_after_clsn_ran = 1;
        }
        return 0;
    }
    if (op == COOP_LV_CLK_GATE && e <= 0)
        return 0;
    if (p == PROFILE_RC_KAITEN) {
        if (op == COOP_LV_CLK_CAN)
            return 1;
        a->m_prev_angle.y = (s16)(a->m_prev_angle.y + e * a->m_prev_angle.z);
        a->m_angle.y = a->m_prev_angle.y;
        COOP_WCLK_RRS(0, 1);
    } else {
        return coop_lv28_wclk_per_clk(a, op, e, n); /* (30/12, x219: its wings, swings, arms, lifts and flames, their whole
                                                         rounds: RR's others too now, the rest of a flame's not kept waiting) */
    }
    coop_wclk_tick_set(a, coop_wclk_tick(a) + (u32)e);
    COOP_WCLK_RRS(2, e);
    return e;
}
#pragma pop
