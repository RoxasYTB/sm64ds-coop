/* coop_world/w_star_rings.inc: WP-S's water rings, in the overlay of a level
   that has them (CORE-API.md §10, a CoopLvPkg): w_star.inc includes it once a
   level, inside that level's section, with
     COOP_WPR(n)     its names (coop_lvNN_n),
     COOP_WPR_LEVEL  its SUBLEVEL_*,
     COOP_WPR_MANTA  1: the level has a manta ray (DDD), 0: jets only (JRB).
   Our player's pass goes out (COOP_WPS_C_RING); the others pass the same ring
   (the nearest live one of its type where it was: its spawner counts it). The
   star a spawner gives comes out everywhere, once (BORN, 0x40 | its id): here,
   as that spawner puts it; our spawners give none any more after one.
   Nothing const here (CodeWarrior puts it in .rodata, resident), no switch
   (its table too). Its BSS is cleared at each load of the overlay; a new
   stage in the same overlay clears it too (our player's unique_id). */
#ifndef COOP_WPS_C_RING
#define COOP_WPS_C_RING  0x23 /* a water ring passed: arg[1] its type, arg[2..7] x, z, y (units) */
#define COOP_WPS_RINGS 8
#define COOP_WPS_RING_NEAR 400 /* units */
#endif
static struct {
    u32 plyId;                /* our player's unique_id: another one, another stage */
    u16 ring[COOP_WPS_RINGS]; /* rings passed here, ours sent or theirs played (unique_id & 0xffff) */
    u32 spId[2];              /* the ring spawners (the manta, a jet: unique_id) */
    s8 spCount[2];            /* their count a frame ago */
    u8 ringN, spForced;       /* (spForced: bits) */
} COOP_WPR(s);

static int COOP_WPR(has)(u32 v) {
    int n = COOP_WPS_RINGS;
    while (n-- > 0)
        if (COOP_WPR(s).ring[n] == (u16)v)
            return 1;
    return 0;
}
static void COOP_WPR(ring_frame)(daWater_Ring_c *r) {
    CoopWorldEv e;
    if (r->m_state != &s_passed_state || COOP_WPR(has)(r->unique_id))
        return;
    COOP_WPR(s).ring[COOP_WPR(s).ringN++ & (COOP_WPS_RINGS - 1)] = (u16)r->unique_id; /* ours: a puppet never passes one here */
    if (!coop_world_on())
        return; /* (kept all the same: a session that starts later never gets it) */
    e.arg[0] = COOP_WPS_C_RING;
    e.arg[1] = (u8)r->m_ring_type;
    coop_wps_put_pos(e.arg + 2, &r->m_pos);
    if (coop_wps_send(&e, COOP_WID_NONE))
        WST(11);
}
static void COOP_WPR(ring_in)(const CoopWorldEv *e) {
    FxVec3 p;
    dActor_c *a;
    daWater_Ring_c *best = 0;
    s32 bd = COOP_WPS_RING_NEAR * COOP_WPS_RING_NEAR, d, dy;
    coop_wps_get_pos(e->arg + 2, &p);
    for (a = dActor_c::find_with_actor_id(PROFILE_WATER_RING, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_WATER_RING, a)) {
        daWater_Ring_c *r = (daWater_Ring_c *)a;
        if (r->m_state != &s_active_state || r->m_ring_type != e->arg[1] || a->should_be_killed)
            continue;
        dy = (a->m_pos.y - p.y) >> 12;
        if ((d = coop_wps_dist2(&a->m_pos, p.x, p.z) + dy * dy) < bd) {
            bd = d;
            best = r;
        }
    }
    if (best == 0) {
        WST(13);
        return;
    }
    COOP_WPR(s).ring[COOP_WPR(s).ringN++ & (COOP_WPS_RINGS - 1)] = (u16)best->unique_id;
    best->set_state(&s_passed_state); /* (its spawner counts it: m_hit_ring, m_passed_ring) */
    WST(12);
}
/* the manta's and a jet's count: its star out here from our count (not a
   BORN's) goes out where it came (the spawner's place: the manta's, the
   jet's 100 below) */
static void COOP_WPR(spawner_frame)(dActor_c *a) {
    int k, manta = COOP_WPR_MANTA && a->actor_id_value == PROFILE_MANTA;
    s32 n, id;
    for (k = 0; k < 2 && COOP_WPR(s).spId[k] != a->unique_id && COOP_WPR(s).spId[k] != 0; k++)
        ;
    if (k == 2)
        return;
    if (COOP_WPR(s).spId[k] != a->unique_id) {
        COOP_WPR(s).spId[k] = a->unique_id;
        COOP_WPR(s).spForced &= (u8)~(1u << k);
        COOP_WPR(s).spCount[k] = 0;
    }
#if COOP_WPR_MANTA
    if (manta) {
        n = ((daManta_c *)a)->m_ring_count;
        id = ((daManta_c *)a)->mStarID;
    } else
#endif
    {
        n = ((daWater_Hakidasi_c *)a)->m_rings_passed;
        id = ((daWater_Hakidasi_c *)a)->mStarID;
    }
    if (COOP_WPR(s).spCount[k] == 5 && n == (manta ? 10 : 6) && !(COOP_WPR(s).spForced >> k & 1)) {
        FxVec3 p = a->m_pos;
        if (!manta)
            p.y -= FX32_CONST(100);
        coop_wps_born_out(COOP_WPS_C_BORN, (id & 15) | 0x40, &p);
    }
    COOP_WPR(s).spCount[k] = (s8)n;
}
/* a ring star's BORN: our spawners give none any more; the last one (its angle, its area) */
static dActor_c *COOP_WPR(done)(void) {
    dActor_c *sp = 0, *a;
    int k;
    for (k = 0; k < 2; k++) {
        if (COOP_WPR(s).spId[k] == 0 || (a = dActor_c::find_with_id(COOP_WPR(s).spId[k])) == 0)
            continue;
        sp = a;
#if COOP_WPR_MANTA
        if (a->actor_id_value == PROFILE_MANTA)
            ((daManta_c *)a)->m_ring_count = 10; /* (RAY_STAR_SPAWNED) */
        else
#endif
            ((daWater_Hakidasi_c *)a)->m_rings_passed = 6; /* (past WATER_HAKIDASI_RINGS_NEEDED: done) */
        COOP_WPR(s).spForced |= (u8)(1u << k);
    }
    return sp;
}

/* ---- its hooks (CoopLvPkg) ---- */
static void COOP_WPR(frame)(void) {
    daPly_c *me = g_players[0];
    dActor_c *a;
    if (me == 0)
        return;
    if (me->unique_id != COOP_WPR(s).plyId) {
        MI_CpuClear8(&COOP_WPR(s), sizeof(COOP_WPR(s)));
        COOP_WPR(s).plyId = me->unique_id;
    }
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        u16 p = a->actor_id_value;
        if (p == PROFILE_WATER_RING)
            COOP_WPR(ring_frame)((daWater_Ring_c *)a);
        else if (p == PROFILE_WATER_HAKIDASI || (COOP_WPR_MANTA && p == PROFILE_MANTA))
            COOP_WPR(spawner_frame)(a);
    }
}
/* a COOP_WEV_LEVEL (WP-S's keys: its rings; a ring star's BORN, after
   w_star.inc's: put here, or its spawners done when it came as it stands) */
static int COOP_WPR(level_in)(const CoopWorldEv *e) {
    u32 c = e->arg[0], param = e->arg[1];
    if (c == COOP_WPS_C_RING) {
        COOP_WPR(ring_in)(e);
        return 1;
    }
    if ((c == COOP_WPS_C_BORN || c == COOP_WPS_C_BORN_OLD) && (param & 0xf0) == 0x40) {
        dActor_c *sp = COOP_WPR(done)();
        FxVec3 p;
        if (c == COOP_WPS_C_BORN && coop_wps_taken_of(param & 15) == 0 && coop_wps_star_near(param & 15, 0) == 0) {
            coop_wps_get_pos(e->arg + 2, &p);
            if (dActor_c::spawn(PROFILE_STAR, param, p, sp != 0 ? &sp->m_angle : 0, sp != 0 ? sp->m_area_id : -1, -1) != 0)
                WST(10);
        }
    }
    return 0;
}
CoopLvPkg COOP_WPR(wps) = {COOP_LV_MAGIC, COOP_WPR_LEVEL, {0, 0, 0}, 0, COOP_WPR(frame), 0, COOP_WPR(level_in), 0, 0, 0};
