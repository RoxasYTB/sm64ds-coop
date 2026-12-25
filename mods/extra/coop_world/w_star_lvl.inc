/* coop_world/w_star_lvl.inc: WP-S's parts that only a few levels have (a part
   of w_star.inc, its hooks coop_wps_lvl_*):
   - secret coins: a replayed pass never plays on a collider already off (the
     leader's, counted twice). A console arriving gets the ones passed and the
     leader's count.
   - water rings (DDD's manta ray, JRB's and DDD's jets): our player's pass
     goes out, the others pass the same ring (the nearest live one where it
     was); the star they give comes out everywhere (BORN), once.
   - star switches: our press goes out, the others press theirs.
   COOP_WPS_LVL 0: none of it (for a level's overlay to have it instead). */
#ifndef COOP_WPS_LVL
#define COOP_WPS_LVL 1
#endif
#if COOP_WPS_LVL
#include "game/actors/trigger/secret_spot.h"
#include "game/actors/object/water_ring.h"
#include "game/actors/object/manta_ray.h"
#include "game/actors/object/jet_stream.h"
#include "game/actors/object/star_switch.h"
extern daWater_Ring_c::MachineState s_passed_state;
extern daWater_Ring_c::MachineState s_active_state;

#define COOP_WPS_C_SCOIN 0x22 /* secret coins passed: arg[1] the leader's count, arg[2..7] three wids (none: 0xffff) */
#define COOP_WPS_C_RING  0x23 /* a water ring passed: arg[1] its type, arg[2..7] x, z, y (units) */
#define COOP_WPS_C_PRESS 0x24 /* a star switch pressed (the event's wid: the switch) */
#define COOP_WPS_SCS   8
#define COOP_WPS_RINGS 8
#define COOP_WPS_SWS   4
#define COOP_WPS_RING_NEAR 400 /* units */
static struct {
    u16 sc[COOP_WPS_SCS];     /* the secret coins gone (passed: their wids) */
    u16 scSeen[COOP_WPS_SCS]; /* the level's secret coins with an id (COOP_WID_NONE: no more) */
    u16 ring[COOP_WPS_RINGS]; /* rings passed here, ours sent or theirs played (unique_id & 0xffff) */
    u16 swId[COOP_WPS_SWS];   /* the star switches (unique_id & 0xffff) */
    u32 spId[2];              /* the ring spawners (the manta, a jet: unique_id) */
    s8 spCount[2];            /* their count a frame ago */
    s8 swSt[COOP_WPS_SWS];    /* their state a frame ago */
    u8 nSc, scCount, ringN, alive, swForced, spForced; /* (alive, swForced, spForced: bits) */
} s_wpl;

static void coop_wps_lvl_clear(void) {
    MI_CpuClear8(&s_wpl, sizeof(s_wpl));
    MI_CpuFill8(s_wpl.scSeen, 0xff, sizeof(s_wpl.scSeen)); /* (COOP_WID_NONE) */
}
static int coop_wps_u16_has(const u16 *l, int n, u32 v) {
    while (n-- > 0)
        if (l[n] == (u16)v)
            return 1;
    return 0;
}

/* ---- secret coins ---- */
static void coop_wps_scoin_frame(daSCoin_c *c) {
    CoopWid w = coop_world_wid(c);
    int k;
    if ((c->md_cc_ac_c.flags & DCC_DISABLED) && c->md_cc_ac_c.other_owner != 0) {
        c->md_cc_ac_c.other_owner = 0; /* (a replayed pass on a collider off: the leader's, taken already) */
        c->md_cc_ac_c.hit_flags = 0;
    }
    if (c->m_group_role == 1 && c->m_collected_count > s_wpl.scCount && c->m_collected_count <= 5)
        s_wpl.scCount = (u8)c->m_collected_count;
    if (w == COOP_WID_NONE)
        return;
    for (k = 0; k < COOP_WPS_SCS && s_wpl.scSeen[k] != w && s_wpl.scSeen[k] != COOP_WID_NONE; k++)
        ;
    if (k == COOP_WPS_SCS)
        return;
    s_wpl.scSeen[k] = w;
    if (!(c->md_cc_ac_c.flags & DCC_DISABLED) && !c->should_be_killed)
        s_wpl.alive |= (u8)(1u << k);
}
static void coop_wps_scoin_gone(u32 w) {
    if (!coop_wps_u16_has(s_wpl.sc, s_wpl.nSc, w) && s_wpl.nSc < COOP_WPS_SCS)
        s_wpl.sc[s_wpl.nSc++] = (u16)w;
}
static void coop_wps_scoin_in(const CoopWorldEv *e) { /* what a console there had passed: passed here */
    dActor_c *a;
    int k;
    for (k = 0; k < 3; k++) {
        CoopWid w = (CoopWid)(e->arg[2 + 2 * k] | e->arg[3 + 2 * k] << 8);
        daSCoin_c *c = w != COOP_WID_NONE ? (daSCoin_c *)coop_world_find(w) : 0;
        if (c == 0 || c->actor_id_value != PROFILE_SECRET_COIN || (c->md_cc_ac_c.flags & DCC_DISABLED))
            continue;
        coop_wps_scoin_gone(w);
        c->md_cc_ac_c.flags |= DCC_DISABLED;
        if (c->m_group_role != 1)
            c->mark_for_destruction();
    }
    if (e->arg[1] != 0 && e->arg[1] < 5) /* the leader's count */
        for (a = dActor_c::find_with_actor_id(PROFILE_SECRET_COIN, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_SECRET_COIN, a))
            if (((daSCoin_c *)a)->m_group_role == 1 && ((daSCoin_c *)a)->m_collected_count < e->arg[1])
                ((daSCoin_c *)a)->m_collected_count = e->arg[1];
}
/* to a console arriving: the k-th three passed (1 sent, 0 the queue full, -1 no more) */
static int coop_wps_lvl_resend(int k) {
    CoopWorldEv e;
    int j;
    if (k * 3 >= s_wpl.nSc)
        return -1;
    e.arg[0] = COOP_WPS_C_SCOIN;
    e.arg[1] = s_wpl.scCount;
    for (j = 0; j < 3; j++)
        coop_wps_put16(e.arg + 2 + 2 * j, k * 3 + j < s_wpl.nSc ? s_wpl.sc[k * 3 + j] : COOP_WID_NONE);
    return coop_wps_send(&e, COOP_WID_NONE);
}

/* ---- water rings ---- */
static void coop_wps_ring_frame(daWater_Ring_c *r) {
    CoopWorldEv e;
    if (r->m_state != &s_passed_state || coop_wps_u16_has(s_wpl.ring, COOP_WPS_RINGS, r->unique_id))
        return;
    s_wpl.ring[s_wpl.ringN++ & (COOP_WPS_RINGS - 1)] = (u16)r->unique_id; /* ours: a puppet never passes one here */
    e.arg[0] = COOP_WPS_C_RING;
    e.arg[1] = (u8)r->m_ring_type;
    coop_wps_put_pos(e.arg + 2, &r->m_pos);
    if (coop_wps_send(&e, COOP_WID_NONE))
        WST(11);
}
static void coop_wps_ring_in(const CoopWorldEv *e) {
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
    s_wpl.ring[s_wpl.ringN++ & (COOP_WPS_RINGS - 1)] = (u16)best->unique_id;
    best->set_state(&s_passed_state); /* (its spawner counts it: m_hit_ring, m_passed_ring) */
    WST(12);
}
/* the manta's and a jet's count: its star out here from our count (not a
   BORN's) goes out where it came (the spawner's place: the manta's, the
   jet's 100 below) */
static void coop_wps_spawner_frame(dActor_c *a) {
    int k, manta = a->actor_id_value == PROFILE_MANTA;
    s32 n;
    for (k = 0; k < 2 && s_wpl.spId[k] != a->unique_id && s_wpl.spId[k] != 0; k++)
        ;
    if (k == 2)
        return;
    if (s_wpl.spId[k] != a->unique_id) {
        s_wpl.spId[k] = a->unique_id;
        s_wpl.spForced &= (u8)~(1u << k);
        s_wpl.spCount[k] = 0;
    }
    n = manta ? ((daManta_c *)a)->m_ring_count : ((daWater_Hakidasi_c *)a)->m_rings_passed;
    if (s_wpl.spCount[k] == 5 && n == (manta ? 10 : 6) && !(s_wpl.spForced >> k & 1)) {
        FxVec3 p = a->m_pos;
        if (!manta)
            p.y -= FX32_CONST(100);
        coop_wps_born_out(COOP_WPS_C_BORN, ((manta ? ((daManta_c *)a)->mStarID : ((daWater_Hakidasi_c *)a)->mStarID) & 15) | 0x40, &p);
    }
    s_wpl.spCount[k] = (s8)n;
}
/* a ring star's BORN: our spawners give none any more; the last one (its angle, its area) */
static dActor_c *coop_wps_lvl_born(void) {
    dActor_c *sp = 0, *a;
    int k;
    for (k = 0; k < 2; k++) {
        if (s_wpl.spId[k] == 0 || (a = dActor_c::find_with_id(s_wpl.spId[k])) == 0)
            continue;
        sp = a;
        if (a->actor_id_value == PROFILE_MANTA)
            ((daManta_c *)a)->m_ring_count = 10; /* (RAY_STAR_SPAWNED) */
        else
            ((daWater_Hakidasi_c *)a)->m_rings_passed = 6; /* (past WATER_HAKIDASI_RINGS_NEEDED: done) */
        s_wpl.spForced |= (u8)(1u << k);
    }
    return sp;
}

/* ---- star switches ---- */
static void coop_wps_switch_frame(daObjSwitch_c *w) {
    int k, f = -1;
    for (k = 0; k < COOP_WPS_SWS; k++) {
        if (s_wpl.swId[k] == (u16)w->unique_id)
            break;
        if (s_wpl.swId[k] == 0 && f < 0)
            f = k;
    }
    if (k == COOP_WPS_SWS) {
        if (f >= 0) {
            s_wpl.swId[f] = (u16)w->unique_id;
            s_wpl.swSt[f] = (s8)w->m_state;
        }
        return;
    }
    if (s_wpl.swSt[k] == 0 && w->m_state == 1) { /* (SWITCH_STATE_IDLE to _PRESSED) */
        CoopWorldEv e;
        CoopWid id = coop_world_wid(w);
        MI_CpuClear8(e.arg, sizeof(e.arg));
        e.arg[0] = COOP_WPS_C_PRESS;
        if (!(s_wpl.swForced >> k & 1) && id != COOP_WID_NONE && coop_wps_send(&e, id))
            WST(14);
        s_wpl.swForced &= (u8)~(1u << k);
    }
    s_wpl.swSt[k] = (s8)w->m_state;
}
static void coop_wps_press_in(dActor_c *a) {
    int k;
    if (a == 0 || a->actor_id_value != PROFILE_STAR_SWITCH || ((daObjSwitch_c *)a)->m_state != 0)
        return;
    for (k = 0; k < COOP_WPS_SWS; k++)
        if (s_wpl.swId[k] == (u16)a->unique_id)
            s_wpl.swForced |= (u8)(1u << k);
    ((daObjSwitch_c *)a)->set_state(1); /* (on_ground_pounded's) */
    WSTN(14, 1 << 8);
}

/* ---- the hooks (w_star.inc) ---- */
static void coop_wps_lvl_actor(dActor_c *a) {
    switch (a->actor_id_value) {
    case PROFILE_SECRET_COIN:
        coop_wps_scoin_frame((daSCoin_c *)a);
        break;
    case PROFILE_WATER_RING:
        coop_wps_ring_frame((daWater_Ring_c *)a);
        break;
    case PROFILE_MANTA:
    case PROFILE_WATER_HAKIDASI:
        coop_wps_spawner_frame(a);
        break;
    case PROFILE_STAR_SWITCH:
        coop_wps_switch_frame((daObjSwitch_c *)a);
        break;
    }
}
static void coop_wps_lvl_frame_end(void) { /* the secret coins gone this frame */
    int k;
    for (k = 0; k < COOP_WPS_SCS && s_wpl.scSeen[k] != COOP_WID_NONE; k++)
        if (!(s_wpl.alive >> k & 1))
            coop_wps_scoin_gone(s_wpl.scSeen[k]);
    s_wpl.alive = 0;
}
static void coop_wps_lvl_ev(dActor_c *a, const CoopWorldEv *e) {
    switch (e->arg[0]) {
    case COOP_WPS_C_SCOIN:
        coop_wps_scoin_in(e);
        break;
    case COOP_WPS_C_RING:
        coop_wps_ring_in(e);
        break;
    case COOP_WPS_C_PRESS:
        coop_wps_press_in(a);
        break;
    }
}
#else
static void coop_wps_lvl_clear(void) {}
static void coop_wps_lvl_actor(dActor_c *a) { (void)a; }
static void coop_wps_lvl_frame_end(void) {}
static void coop_wps_lvl_ev(dActor_c *a, const CoopWorldEv *e) { (void)a; (void)e; }
static int coop_wps_lvl_resend(int k) { (void)k; return -1; }
static dActor_c *coop_wps_lvl_born(void) { return 0; }
#endif
