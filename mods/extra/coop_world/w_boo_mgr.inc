/* coop_world/w_boo_mgr.inc: the merry-go-round's turn and the tilting floor's tilt, in a level's
   overlay. w_boo.inc includes it in the section of each level that has them (Big Boo's Haunt, Luigi's
   course); B3P(name) names its functions for that section (nothing const: CORE-API.md §10).
   - The merry-go-round (MERRYGOROUND, daTrsTrap_c's TRAP_MERRY_GO_ROUND) turns MERRY_GO_ROUND_SPIN a frame
     from its level's load, so each console would have its own turn. Its turn is the level clock's (the
     authority's frames, coop_world_clock), set before its update adds its spin: the same on every console,
     its riders carried by that spin as alone; alone too (no jump when a session begins). Where the clock
     jumps (a member's, longer here, becoming the authority), its angle eases there if it is seen or ridden,
     else it is set at once. Once stopped (m_state 1: its Big Boo's defeat,
     award_star_and_arm_trap, played on each console) it is its own.
   - The tilting floor (TERESAPIT, TRAP_TILTING) tilts toward its riders (stood_on: a puppet's too, TERESAPIT
     being among w_ride.inc's plain bearers, s_wride_carry). Its tilt and its speed come from its decider
     (NEAREST: its rider's console), as the seesaws' (w_ride.inc): the others' copies, tilted meanwhile by
     their puppets, eased to it (three quarters of the gap a snapshot). */
#ifndef B3_MGR_SPIN
#define B3_MGR_SPIN 0x80 /* MERRY_GO_ROUND_SPIN: DEG(0.703125) */
#define B3_PIT_SNAP 4    /* its tilt, its tilt's speed (s16 each) */
#define B3_MGR_EASE 0x100  /* its catch-up a frame past its spin, where it is seen (a clock jump: a gap past 30 frames) */
#define B3_MGR_BACK 0x5555 /* further ahead than a third of a turn: round the way it turns */
#endif
static void B3P(mgr)(void) {
    daTrsTrap_c *m = (daTrsTrap_c *)dActor_c::find_with_actor_id(PROFILE_MERRYGOROUND, 0);
    s32 e;
    if (m == 0 || !B3_LIVE(m) || m->m_state != 0)
        return;
    e = (s16)(u16)((u32)coop_world_clock() * B3_MGR_SPIN - (u16)m->m_angle.y); /* (the short way round) */
    if (m->m_standing_actor != 0 || is_area_showing(m->m_area_id)) { /* seen, or ridden: eased (its riders with it) */
        if (e < -B3_MGR_BACK)
            e += 0x10000; /* (far ahead: round the way it turns, quicker than its wait) */
        if (e > B3_MGR_EASE)
            e = B3_MGR_EASE; /* (behind: up to three times its spin) */
        else if (e < -B3_MGR_SPIN)
            e = -B3_MGR_SPIN; /* (ahead: it waits) */
    }
    m->m_angle.y = (s16)(m->m_angle.y + e);
}
static void B3P(pit_put)(const dActor_c *a, u8 *d) {
    const daTrsTrap_c *s = (const daTrsTrap_c *)a;
    coop_w_put16(d, (u16)s->m_angle.x);
    coop_w_put16(d + 2, (u16)s->m_ang_vel_x);
}
static void B3P(pit_take)(dActor_c *a, const u8 *d, s32 age) {
    daTrsTrap_c *s = (daTrsTrap_c *)a;
    s32 v = (s16)coop_w_get16(d + 2);
    s32 e = (s16)((s32)(s16)coop_w_get16(d) + v * age - s->m_angle.x); /* (the short way round) */
    s->m_angle.x = (s16)(s->m_angle.x + e - (e >> 2));
    s->m_ang_vel_x = (s16)v;
}
static int B3P(pit_want)(const dActor_c *a) {
    const daTrsTrap_c *s = (const daTrsTrap_c *)a;
    return s->m_angle.x != 0 || s->m_ang_vel_x != 0; /* (at rest: its own return is the same everywhere) */
}
