/* coop_world/classes.inc's part (G6): what a player stands on, and its
   puppet standing there too. Included by classes.inc (one translation unit
   with coop_world.cpp: s_w is in reach).

   In the retail game a platform learns of its rider from the rider's own
   floor query: dBgCh_Actr::commit_floor_hit -> d_bg_s_ride_call_back ->
   the collider's stood_on callback (a seesaw's tilt, a block that falls, a
   switch, a lift that starts). A puppet runs none of its own code, so it
   stood on nothing: the others' platforms never saw it. Here:
    - our record says what our player stands on (coop_world_ride_floor: the
      world block's bytes 6-7, CoopPuppet.floorWid on the others) and where
      on it (coop_world_ride_out: a snapshot of wid COOP_WID_RIDE, the
      collider and the place in its frame), so a rider does not float by the
      phase gap between two copies of a moving platform (the core calls
      them through classes.inc's coop_world_pkg_floor, _ride_out, _ride_in);
    - each frame a puppet whose truth stands on an object is put on that
      object's collider here (its place in the collider's frame, carried on
      by its step on it, the gap eased out: coop_world_ride_puppet, from
      coop_puppet_behavior; not on one whose copy is coming, G12's
      coop_wclk_held: it stands where it was). Its stood_on callback is called with the
      puppet as the rider only where that callback just bears its
      passenger (s_wride_carry: the path lifts on their way, the up-down
      lifts, the seesaws); any other callback's effect (a switch, a coin, a
      fall, a trap, a departure) would play on every console that shows a
      puppet there, late and from where the puppet is put: it comes from
      the object's decider or from its rider's console's events;
    - landing on an object of a COOP_WCF_FOOT class sends a COOP_WEV_STATE
      (key COOP_WSTATE_FOOT): its trigger is not lost with the records of a
      short stay (a block that falls, a lift that latches its rider, a lost
      radio burst); the others call the callback once if the truth never
      showed the puppet there;
    - landing on an object of a COOP_WCF_RIDER class claims it: its rider's
      console decides (HMC's arrow lift, steered by the button it stands on).
   What the object then does is decided as for any object (CORE-API.md):
   its decider's snapshots (the seesaws below, whose callback every
   console runs for every rider's weight). What a callback does to its
   rider is undone: the rider's own console decides for it. */
#include "engine/collision/terrain_world.h"
#include "engine/collision/terrain_mesh_moving.h"
#include "engine/collision/surface_hit.h"
#include "engine/collision/terrain_query_actor.h"
#include "game/actors/platform/seesaw.h"
#include "game/actors/platform/work_elevator.h"
#include "game/actors/platform/donut_block.h"
#include "game/actors/platform/pyramid_lift.h"
#include "game/actors/platform/fire_sea_elevator.h"
#include "game/actors/platform/fortress_tower_step.h"
#include "game/actors/platform/ski_lift.h"
#include "game/actors/object/volcano_ring.h"
#include "game/actors/npc/dorrie.h"
#include "nitro/fx/fx_trigonometry.h"
#include "game/actor/path_platform.h"
#include "game/stage/area_ids.h"
#include "engine/math/matrix_stack.h"

/* lab counters (/api/mem at the xMAP's address): 0 ride snapshots out, 1 in,
   2 stood_on calls for a puppet (its truth on an s_wride_carry one), 3 ...for a
   FOOT landing (its event), 4 FOOT out, 5 FOOT in, 6 frames a puppet was put on its
   floor, 7 gaps put at once (past COOP_WRIDE_SNAP), 8 floors not found here,
   9 class snapshots taken (seesaws, the arrow lift, the ski lift, the
   volcano's ring), 10 the largest gap eased (units), 11 frames a puppet's
   floor moved after it (carried on once); an object that waits for a
   passenger (G12's tick): 12 departures told, 13 taken (left at a tell, or
   set on to an earlier one), 14 copies asked (too late to replay), 15
   updates set on (coop_wclk_shift) */
extern "C" u32 g_coop_wride_st[16];
u32 g_coop_wride_st[16];
#define WRIDE_ST(i) (g_coop_wride_st[i]++)

#define COOP_WRIDE_LEAD 2              /* frames a place is carried on at once, along the floor (nols.inc's COOP_NOLS_LEAD) */
#define COOP_WRIDE_XMAX 6              /* frames a truth is carried on (nols.inc's COOP_NOLS_XMAX) */
#define COOP_WRIDE_SNAP (500 << 12)    /* a gap past this is put at once (a warp, a door) */
#define COOP_WRIDE_STEP (128 << 12)    /* a step on the floor past this: a new place, not a step */
#define COOP_WRIDE_RANGE (30000 << 12) /* a place on the floor past this does not fit the snapshot */
#define COOP_WRIDE_FOOT_OLD 150        /* a landing told this many level clock frames late is not played (its
                                       block may have stood again since: a fall is 4 + 90 frames) */

/* the collider our player's floor query hit last (0: none, the level's own
   ground, or not a collider of an object): what d_bg_s_ride_call_back
   called back, d_bg_s_chk_poly_safe's test */
static dBgW *coop_wride_floor_of(const daPly_c *p, dActor_c **owner) {
    const dBgPi *fr = &p->m_mesh_clsn.m_sphere_clsn.m_clsn_result1;
    u32 idx = fr->collider_idx;
    dBgW *w;
    *owner = 0;
    if (!(p->m_mesh_clsn.m_flags & BGCH_ACTR_ON_GROUND) || idx >= NUM_MESH_COLLIDERS || fr->triangle_id == BGPI_NO_TRIANGLE)
        return 0;
    w = g_active_mesh_colliders[idx];
    if (w == 0 || w->owner == 0 || fr->collider != w || fr->owner != w->owner || fr->clsn_id != w->owner_unique_id)
        return 0;
    *owner = w->owner;
    return w;
}
/* a collider's name in its object (one with more than one: Dorrie, Eyerok,
   Bowser's arena, the staircase, the arrow lift): its offset >> 4, low 8
   bits. Every collider is a member of its owner (enable_for(this) in all of
   the game's calls) and at least 0x1c8 bytes long, so two names agree only
   4 KB apart: the one object with colliders over 4 KB is Dorrie (0x11b8),
   whose seven sit at 0x180 + i*0x200 (names 0x18..0xd8). */
typedef char CoopWrideCidFits[(u32)&((daDossy_c *)0)->m_platforms[6].m_clsn < 0xff0 ? 1 : -1];
static u8 coop_wride_cid(const dActor_c *a, const dBgW *w) {
    return (u8)(((u32)((const u8 *)w - (const u8 *)a)) >> 4);
}
/* a moving collider (dBgW_KcMbg: its frame is its mat): the only kind whose
   transform_pos carries a rider (dBgW's says 0) */
static int coop_wride_moving(dBgW *w) {
    FxVec3 o, t;
    o.x = o.y = o.z = 0;
    return w->transform_pos(o, t) != 0;
}
/* the object's collider of that name here (any of its own if none has it:
   cid 0xff), enabled (in g_active_mesh_colliders: in range of a player) */
static dBgW *coop_wride_collider(const dActor_c *a, u8 cid) {
    dBgW *any = 0;
    int k;
    for (k = 0; k < NUM_MESH_COLLIDERS; k++) {
        dBgW *w = g_active_mesh_colliders[k];
        if (w == 0 || w->owner != a || w->owner_unique_id != (s32)a->unique_id)
            continue;
        if (coop_wride_cid(a, w) == cid)
            return w;
        if (any == 0)
            any = w;
    }
    return any;
}

#ifdef COOP_ACTOR_TICK /* (with G12's CLOCK actors: an object that waits for a passenger leaves at its passenger's tick) */
static void coop_wride_go_look(dActor_c *a, CoopWid w);
static int coop_wride_go_st(dActor_c *a, s32 *since, int leave);
static void coop_wclk_tick_set(dActor_c *a, u32 t); /* (G12's, w_clock.inc) */
#endif

/* ---- ours, out ---- */
static struct {
    s32 at;          /* the session frame it was looked at (once a frame) */
    u8 atOk, rel;    /* rel: rx..rz hold our place on it */
    u8 cid, pad;
    CoopWid floor;   /* what our player stands on (COOP_WID_NONE: the level's ground, the air) */
    CoopWid last;    /* ...at the last look (a landing: a new one) */
    s16 rx, ry, rz;  /* our player on it (units, its collider's frame) */
} s_wride;
static CoopWid coop_world_ride_floor(void) {
    const daPly_c *p = g_players[0];
    dActor_c *a = 0;
    dBgW *w;
    if (s_wride.atOk && s_wride.at == s_w.s.F)
        return s_wride.floor;
    s_wride.at = s_w.s.F;
    s_wride.atOk = 1;
    s_wride.floor = COOP_WID_NONE;
    s_wride.rel = 0;
    w = s_w.on && p != 0 ? coop_wride_floor_of(p, &a) : 0;
    if (w != 0)
        s_wride.floor = coop_world_wid(a);
    if (s_wride.floor != COOP_WID_NONE) {
        s_wride.cid = coop_wride_cid(a, w);
        if (coop_wride_moving(w)) { /* where on it: in its frame, so its copy elsewhere carries the puppet */
            const dBgW_KcMbg *m = (const dBgW_KcMbg *)w;
            FxVec3 d, r;
            d.x = p->m_pos.x - m->mat.t.x;
            d.y = p->m_pos.y - m->mat.t.y;
            d.z = p->m_pos.z - m->mat.t.z;
            MTX_MultVec43(&d, &m->inv_rot_mat, &r);
            if (coop_w_abs(r.x) < COOP_WRIDE_RANGE && coop_w_abs(r.y) < COOP_WRIDE_RANGE && coop_w_abs(r.z) < COOP_WRIDE_RANGE) {
                s_wride.rx = (s16)(r.x >> 12);
                s_wride.ry = (s16)(r.y >> 12);
                s_wride.rz = (s16)(r.z >> 12);
                s_wride.rel = 1;
            }
        }
    }
#ifdef COOP_ACTOR_TICK
    coop_wride_go_look(s_wride.floor != COOP_WID_NONE ? a : 0, s_wride.floor);
#endif
    if (s_wride.floor != s_wride.last) {
        const CoopWorldClass *c = s_wride.floor != COOP_WID_NONE ? coop_world_class(a->actor_id_value) : 0;
        if (c != 0 && (c->flags & COOP_WCF_RIDER))
            coop_world_claim(s_wride.floor); /* (ours while our player steers it) */
        if (c != 0 && (c->flags & COOP_WCF_FOOT)) { /* a landing on a trigger: sure to reach the others */
            CoopWorldEv e;
            MI_CpuClear8(&e, sizeof(e));
            e.type = COOP_WEV_STATE;
            e.wid = s_wride.floor;
            e.arg[0] = COOP_WSTATE_FOOT;
            e.arg[1] = s_wride.cid;
            coop_w_put16(e.arg + 2, (u32)s_w.clock); /* (when: the level clock) */
            if (coop_world_send(&e))
                WRIDE_ST(4);
        }
        s_wride.last = s_wride.floor;
    }
    return s_wride.floor;
}
static int coop_world_ride_out(u8 *d, int room) {
    coop_world_ride_floor();
    if (!s_wride.rel || room < 3 + COOP_WRIDE_LEN)
        return 0;
    coop_w_put16(d, COOP_WID_RIDE);
    d[2] = COOP_WRIDE_LEN;
    d[3] = s_wride.cid;
    coop_w_put16(d + 4, (u16)s_wride.rx);
    coop_w_put16(d + 6, (u16)s_wride.ry);
    coop_w_put16(d + 8, (u16)s_wride.rz);
    WRIDE_ST(0);
    return 3 + COOP_WRIDE_LEN;
}

/* ---- theirs: each puppet on its floor ---- */
static struct CoopWridePup {
    CoopWid floor;      /* the floor its place is on (COOP_WID_NONE: none) */
    u8 cid, ok;         /* ok: rx..rz hold a place on it */
    s16 f;              /* its record's frame */
    u8 mode, shownOk;   /* mode 1: shown on its floor last frame; shownOk: shown at all */
    CoopWid shownFloor; /* the floor it was shown on */
    s32 rx, ry, rz;     /* its place (fx32, the collider's frame) */
    s32 vx, vy, vz;     /* its step on it per frame */
    s32 ex, ey, ez;     /* shown - base: eased out */
    VecFx32 shown;      /* where it showed last frame (VecFx32: an FxVec3, its empty constructor and destructor, made
                           s_wride_pup an object to construct, with a ctor, a dtor and an __arraydtor never called) */
    dActor_c *a;        /* its floor's object here (found once) */
    u32 auid;
    CoopWid aw;
    u16 pad;
} s_wride_pup[4];
static void coop_world_ride_in(int aid, const u8 *d, int len, s16 f) {
    struct CoopWridePup *P = &s_wride_pup[aid & 3];
    CoopWid floor = s_w.pup[aid & 3].floorWid; /* (its record's header, read just before: the core passes a newer record's only) */
    s32 rx, ry, rz;
    if (len != COOP_WRIDE_LEN || floor == COOP_WID_NONE)
        return;
    rx = (s32)(s16)coop_w_get16(d + 1) << 12;
    ry = (s32)(s16)coop_w_get16(d + 3) << 12;
    rz = (s32)(s16)coop_w_get16(d + 5) << 12;
    P->vx = P->vy = P->vz = 0;
    if (P->ok && P->floor == floor && P->cid == d[0]) {
        s32 df = (s16)(f - P->f);
        /* (G7a 29/12, x56) its step only from a newer place a few frames before. The core passes a newer record's
           only (coop_world_in, by its own last frame, forgotten at a session's end): one not newer here is a session
           begun again, its frames from 0 (coop_sync_reset), this place from the one before. Dropped as old (up to 256
           frames back), the puppet was put each frame at its last place of the session before, over its truth, till
           its frames passed that one: Mario at Luigi's on the Fire Sea arena's floor 2.5 s, his last place there at
           frame 77 (BOT-S6's s97, l66lean, 03:34:39), Luigi at Mario's 5.3 s (WP-B1's s95 fs38) */
        if (df > 0 && df <= COOP_WRIDE_XMAX) {
            P->vx = (rx - P->rx) / df;
            P->vy = (ry - P->ry) / df;
            P->vz = (rz - P->rz) / df;
            if (coop_w_abs(P->vx) + coop_w_abs(P->vy) + coop_w_abs(P->vz) > COOP_WRIDE_STEP)
                P->vx = P->vy = P->vz = 0;
        }
    }
    P->floor = floor;
    P->cid = d[0];
    P->ok = 1;
    P->f = f;
    P->rx = rx; P->ry = ry; P->rz = rz;
    WRIDE_ST(1);
}
/* the floor's object here, found once and kept while it lives (a dead one
   has no collider left in g_active_mesh_colliders: never used) */
static dActor_c *coop_wride_object(struct CoopWridePup *P, CoopWid w) {
    if (P->a != 0 && P->aw == w && P->a->unique_id == P->auid && P->a->m_death_table_id == (s16)w && !P->a->should_be_killed)
        return P->a;
    P->a = coop_world_find(w);
    P->aw = w;
    P->auid = P->a != 0 ? P->a->unique_id : 0;
    return P->a;
}
/* the objects whose stood_on callback a puppet calls each frame (the
   coordinator's rule, 26/12): those whose callback just bears its
   passenger, by profile (a callback's address is no name: the levels'
   overlays share theirs).
    - The path lifts on their way (on_path_lift_stood_on ->
      m_after_clsn_ran, its rider still on it: else one that returns when
      left counts 300 frames, then goes home under the rider's puppet).
      Their wait is not theirs: it is the departure, COOP_WSTATE_GO
      (coop_wride_stood leaves it alone).
    - The up-down lifts (latch_rider: m_rider, m_is_ridden cleared each
      update: else a copy at its foot sees its rider gone, and goes back
      alone; their landing comes by COOP_WSTATE_FOOT too).
    - The seesaws (on_stood_on: the rider's weight on the tilt; their
      decider, the nearest player's console, must have every rider's), and
      Big Boo's Haunt's tilting floor (TERESAPIT, daTrsTrap_c's
      TRAP_TILTING: m_standing_actor, the tilt toward its rider; B3's,
      NEAREST as the seesaws).
   No other: the switches (purple, blue coin, ?), the Whomps' backs, the
   other traps, Eyerok's hands, Dorrie, the falling floors, the lifts that a
   rider starts or steers (WP-L's, the arrow lift, the ones that wait:
   their decider, or COOP_WSTATE_FOOT and _GO), the ski lift's and the
   wobbling floors' tilt. */
static const u8 s_wride_carry[] = {
    PROFILE_PATH_LIFT, PROFILE_RC_CARPET, PROFILE_UDLIFT, PROFILE_UDLIFT_TERESA, PROFILE_RC_RIFT02,
    PROFILE_SEESAW, PROFILE_BOMB_SEESAW, PROFILE_RC_SEESAW, PROFILE_KM1_SEESAW, PROFILE_KM2_YOKOSEESAW,
    PROFILE_KM3_SEESAW, PROFILE_KM3_YOKOSEESAW, PROFILE_TERESAPIT}; /* (all under 256: u8) */
static int coop_wride_carries(const dActor_c *a) {
    u32 k;
    for (k = 0; k < sizeof(s_wride_carry); k++)
        if (a->actor_id_value == s_wride_carry[k])
            return 1;
    return 0;
}
/* its stood_on callback with the puppet q as the rider, as q's own floor
   query would call it. Those called here leave their rider alone (the path
   lifts', latch_rider, the seesaws', the falling floors' request_shake):
   q is its own console's to move */
static int coop_wride_stood(dBgW *w, dActor_c *a, daPly_c *q) {
    on_stood_upon fn = w->stood_on_callback;
    s32 since;
    if (fn == 0)
        return 0;
#ifdef COOP_ACTOR_TICK
    if (coop_wride_go_st(a, &since, 0) > 0)
        return 1; /* (its wait: it leaves at its passenger's tick, COOP_WSTATE_GO, not by the puppet's late steps) */
#endif
    fn(w, a, q);
    return 1;
}
/* coop_puppet_behavior (actor_fixes.inc), each frame, once its truth is put
   (nols.inc) and before its colliders: on its floor, and the floor told */
extern "C" void coop_world_ride_puppet(daPly_c *p) {
    const CoopPuppet *pp = coop_world_puppet(p);
    struct CoopWridePup *P;
    dActor_c *a = 0;
    dBgW *w = 0;
    FxVec3 base, step;
    int mode = 0, aid;
    if (pp == 0)
        return;
    aid = pp->aid & 3;
    P = &s_wride_pup[aid];
    if (!pp->on) {
        P->shownOk = 0;
        P->mode = 0;
        return;
    }
    if (pp->floorWid == COOP_WID_NONE)
        P->ok = 0; /* (off it: its last place there is forgotten, not carried to its next stay) */
    if (pp->floorWid != COOP_WID_NONE && pp->age <= COOP_WRIDE_XMAX) {
        int mine = P->ok && P->floor == pp->floorWid;
        a = coop_wride_object(P, pp->floorWid);
        w = a != 0 ? coop_wride_collider(a, mine ? P->cid : 0xff) : 0;
        if (w == 0)
            WRIDE_ST(8);
#ifdef COOP_ACTOR_TICK
        else if (coop_wclk_held(a))
            w = 0; /* (G12: its state is coming from its decider, it stands where it was; its rider stays where its truth is) */
#endif
        else if (mine && coop_wride_moving(w)) { /* its place on the collider as it is here */
            s32 late = (s16)(s_w.lastF[aid] - P->f); /* (records since its place came: none if it keeps coming) */
            s32 n = (s32)pp->age + COOP_WRIDE_LEAD + late, ny;
            FxVec3 r;
            if (n > COOP_WRIDE_XMAX)
                n = COOP_WRIDE_XMAX;
            if (n < 0 || late > COOP_WRIDE_XMAX)
                n = 0; /* (a place that stopped coming: where it was, not carried on further) */
            ny = n > COOP_WRIDE_LEAD ? n - COOP_WRIDE_LEAD : 0; /* (its height on it without the lead, as the core's y) */
            r.x = P->rx + P->vx * n;
            r.y = P->ry + P->vy * ny;
            r.z = P->rz + P->vz * n;
            MTX_MultVec43(&r, &((dBgW_KcMbg *)w)->mat, &base);
            if (a->manager.behavior_node.current_priority > p->manager.behavior_node.current_priority) {
                FxVec3 t = base; /* (its object moves after the puppet this frame: carried on once, as its rider will be) */
                w->transform_pos(t, base);
                WRIDE_ST(11);
            }
            mode = 1;
        }
    }
    if (mode == 0)
        base = p->m_pos; /* (the core's place) */
    step.x = p->m_pos.x - p->m_prev_pos.x;
    step.y = p->m_pos.y - p->m_prev_pos.y;
    step.z = p->m_pos.z - p->m_prev_pos.z;
    if (mode != P->mode || (mode == 1 && P->shownFloor != pp->floorWid)) {
        if (P->shownOk) { /* from where it showed, on its way (no jump) */
            P->ex = P->shown.x + step.x - base.x;
            P->ey = P->shown.y + step.y - base.y;
            P->ez = P->shown.z + step.z - base.z;
        } else {
            P->ex = P->ey = P->ez = 0;
        }
    }
    if (coop_w_abs(P->ex) + coop_w_abs(P->ey) + coop_w_abs(P->ez) > COOP_WRIDE_SNAP) {
        if (P->ex | P->ey | P->ez)
            WRIDE_ST(7);
        P->ex = P->ey = P->ez = 0;
    } else {
        u32 g = (u32)((coop_w_abs(P->ex) + coop_w_abs(P->ey) + coop_w_abs(P->ez)) >> 12);
        if (g > g_coop_wride_st[10])
            g_coop_wride_st[10] = g;
    }
    if (mode == 1 || (P->ex | P->ey | P->ez)) {
        s32 dx = base.x + P->ex - p->m_pos.x, dy = base.y + P->ey - p->m_pos.y, dz = base.z + P->ez - p->m_pos.z;
        p->m_pos.x += dx; p->m_pos.y += dy; p->m_pos.z += dz;
        p->m_prev_pos.x += dx; p->m_prev_pos.y += dy; p->m_prev_pos.z += dz;
        P->ex /= 2; P->ey /= 2; P->ez /= 2;
        if (mode == 1)
            WRIDE_ST(6);
    }
    P->mode = (u8)mode;
    P->shownFloor = mode == 1 ? pp->floorWid : COOP_WID_NONE;
    P->shown = p->m_pos;
    P->shownOk = 1;
    if (w != 0 && coop_wride_carries(a) && coop_wride_stood(w, a, p))
        WRIDE_ST(2);
}
/* a COOP_WCF_FOOT class's events (its own handler calls this one first):
   its rider's landing, played once now (a falling floor's only trigger
   here: its callback is not called for a puppet standing on it; an up-down
   lift's latch again, the same; neither looks at where its rider is) */
extern "C" int coop_world_ride_foot_ev(dActor_c *a, const CoopWorldEv *e) {
    daPly_c *q;
    dBgW *w;
    if (e->type != COOP_WEV_STATE || e->arg[0] != COOP_WSTATE_FOOT)
        return 0;
    WRIDE_ST(5);
    if ((s16)(u16)((u32)s_w.clock - coop_w_get16(e->arg + 2)) > COOP_WRIDE_FOOT_OLD)
        return 1; /* (long ago: a burst lost a while, the block since back where it was) */
    q = coop_world_player(e->from);
    w = q != 0 && q != g_players[0] ? coop_wride_collider(a, e->arg[1]) : 0;
    if (w == 0)
        return 1;
    if (coop_wride_stood(w, a, q))
        WRIDE_ST(3);
    return 1;
}
static void coop_wride_foot_only_ev(dActor_c *a, const CoopWorldEv *e) { coop_world_ride_foot_ev(a, e); }

/* ---- the seesaws (daObjSeesaw_c): their tilt and its speed from their
   decider (the nearest player's console: the one on it), the riders' own
   pushes (stood_on) played everywhere in the meantime ---- */
#define COOP_WRIDE_SEESAW_SNAP 4
static void coop_wride_seesaw_put(const dActor_c *a, u8 *d) {
    const daObjSeesaw_c *s = (const daObjSeesaw_c *)a;
    coop_w_put16(d, (u16)s->m_angle.x);
    coop_w_put16(d + 2, (u16)s->m_angle_x_speed);
}
static void coop_wride_seesaw_take(dActor_c *a, const u8 *d, s32 age) {
    daObjSeesaw_c *s = (daObjSeesaw_c *)a;
    s32 sp = (s16)coop_w_get16(d + 2);
    s32 t = (s32)(s16)coop_w_get16(d) + sp * age, e;
    if (t > 0x3fff) /* (its behavior clamps it further) */
        t = 0x3fff;
    if (t < -0x3fff)
        t = -0x3fff;
    e = t - s->m_angle.x;
    s->m_angle.x = (s16)(s->m_angle.x + e - (e >> 2)); /* three quarters of the gap now */
    s->m_angle_x_speed = (s16)sp;
    WRIDE_ST(9);
}

/* ---- HMC's arrow lift (daObjCvNewsLift_c): the button its rider stands on
   steers it, 5 units a frame (its walls bump it back: 60 frames of wobble,
   then the other way), and it goes home 300 frames after its last rider.
   Its rider's console decides (COOP_WCF_RIDER), 5 snapshots a second and one
   at each change of button or bump; the others' copies are eased to it (a
   puppet does not steer them: its callback is not called for one). Its
   tilt toward its rider stays each console's own (a look: its buttons'
   places do not change by it).
   HMC's alone: a level package, in its overlay (CORE-API.md §10: nothing
   const, its class asked each time by the core). ---- */
#define COOP_WRIDE_NEWS_SNAP 10 /* x, z (s16 units), its button (s8: -1 none), bumped, reset timer, wobble timer (u16) */
#define COOP_WRIDE_NEWS_EVERY 6 /* frames between two snapshots while it is not still at home (5 a second) */
#pragma section coop_lv13 begin
static u16 s_wride_news_yaw[4] = {0, 0x8000, 0x4000, 0xc000}; /* (work_elevator.cpp's s_news_lift_platform_yaws) */
static struct {
    s32 F;          /* the session frame of our last snapshot */
    s8 low;         /* its button then */
    u8 bump;
} s_wride_news;
static void coop_wride_news_put(const dActor_c *a, u8 *d) {
    const daObjCvNewsLift_c *n = (const daObjCvNewsLift_c *)a;
    coop_w_put16(d, (u16)(n->m_pos.x >> 12));
    coop_w_put16(d + 2, (u16)(n->m_pos.z >> 12));
    d[4] = (u8)n->m_lowered_platform;
    d[5] = n->m_bumped;
    coop_w_put16(d + 6, n->m_reset_timer);
    coop_w_put16(d + 8, n->m_wobble_timer);
    s_wride_news.F = s_w.s.F;
    s_wride_news.low = n->m_lowered_platform;
    s_wride_news.bump = n->m_bumped;
}
static int coop_wride_news_want(const dActor_c *a) {
    const daObjCvNewsLift_c *n = (const daObjCvNewsLift_c *)a;
    u32 since = (u32)(s_w.s.F - s_wride_news.F); /* (unsigned: a session begun again, its frame back to 0, makes it
                                                    due at once, not after the old count) */
    if (n->m_lowered_platform != s_wride_news.low || n->m_bumped != s_wride_news.bump)
        return 1; /* (a new button, a bump: now) */
    if (n->m_lowered_platform < 0 && n->m_reset_timer == 0)
        return since >= COOP_WRIDE_NEWS_EVERY * 10; /* (still at home: now and then) */
    return since >= COOP_WRIDE_NEWS_EVERY;
}
static void coop_wride_news_take(dActor_c *a, const u8 *d, s32 age) {
    daObjCvNewsLift_c *n = (daObjCvNewsLift_c *)a;
    s32 low = (s8)d[4], bump = d[5], rt = coop_w_get16(d + 6), wt = coop_w_get16(d + 8);
    s32 tx = (s32)(s16)coop_w_get16(d) << 12, tz = (s32)(s16)coop_w_get16(d + 2) << 12, ex, ez;
    if (age < 0)
        age = 0;
    if (age > 30)
        age = 30;
    if (low >= 0 && low < 4 && !bump && rt >= 270 + age) { /* (moving all along: carried on by its 5 a frame) */
        u32 i = s_wride_news_yaw[low] >> 4;
        tx += FX_SinIdx(i) * 5 * age;
        tz += FX_CosIdx(i) * 5 * age;
    }
    ex = tx - n->m_pos.x;
    ez = tz - n->m_pos.z;
    if (coop_w_abs(ex) + coop_w_abs(ez) > (400 << 12)) { /* (gone home, or far off: at once) */
        n->m_pos.x = tx;
        n->m_pos.z = tz;
    } else { /* three quarters of the gap now: its riders carried by its collider's step, as by its own move */
        n->m_pos.x += ex - (ex >> 2);
        n->m_pos.z += ez - (ez >> 2);
    }
    n->m_lowered_platform = (s8)low;
    n->m_bumped = (u8)bump;
    n->m_reset_timer = (u16)(rt > age ? rt - age : 0);
    n->m_wobble_timer = (u16)(wt > age ? wt - age : 0);
    WRIDE_ST(9);
}
static CoopWorldClass s_wride_news_class = {PROFILE_CV_NEWS_LIFT, COOP_WRIDE_NEWS_SNAP, COOP_WCF_RIDER, coop_wride_news_put,
                                         coop_wride_news_take, 0, coop_wride_news_want};
static const CoopWorldClass *coop_lv13_g6_cls(u16 profile) {
    return profile == PROFILE_CV_NEWS_LIFT ? &s_wride_news_class : 0;
}
CoopLvPkg coop_lv13_g6 = {COOP_LV_MAGIC, SUBLEVEL_CAVE, {0, 0, 0}, coop_lv13_g6_cls, 0, 0, 0, 0, 0, 0};
#pragma section coop_lv13 end

/* ---- CCM's ski lift (daObjSm_Lift_c): it runs its path by itself, 60
   frames still at each end, and at its base too when no player stands on it
   there; it tilts toward the one on it. Each console's copy runs from that
   console's own entry in the level, out of the others' phase: the nearest
   player's console decides (COOP_WCF_NEAREST: the one on it), its snapshots
   put the others' copies on its place, its way and its pause, their own
   steps carried on by the age in the meantime. Its tilt stays each console's
   own (from the one on it there: its puppet, 2-3 frames late). CCM's alone:
   a level package, in its overlay (CORE-API.md §10). ---- */
#define COOP_WRIDE_SKI_SNAP 10 /* x, y, z (s16 units), its node, moving | step > 0 << 1, its pause, its speed (1/8 unit) */
#pragma section coop_lv10 begin
static void coop_wride_ski_put(const dActor_c *a, u8 *d) {
    const daObjSm_Lift_c *s = (const daObjSm_Lift_c *)a;
    const s32 *p = &s->m_pos.x;
    int k;
    for (k = 0; k < 3; k++)
        coop_w_put16(d + 2 * k, (u32)(p[k] >> 12));
    d[6] = (u8)s->m_node_index;
    d[7] = (u8)((s->m_moving != 0) | (s->m_node_step > 0) << 1);
    d[8] = s->m_pause_timer;
    d[9] = (u8)(s->m_horz_speed >> 9); /* (10 units a frame at most: 80) */
}
static void coop_wride_ski_take(dActor_c *a, const u8 *d, s32 age) {
    daObjSm_Lift_c *s = (daObjSm_Lift_c *)a;
    s32 *p = &s->m_pos.x;
    const s32 *q = &s->m_prev_pos.x;
    s32 e[3], g = 0;
    int k;
    if (age < 0)
        age = 0;
    if (age > 30)
        age = 30;
    for (k = 0; k < 3; k++) { /* its place there, carried on by its last step here (its way, once the snapshot's way is its own) */
        e[k] = ((s32)(s16)coop_w_get16(d + 2 * k) << 12) + (p[k] - q[k]) * age - p[k];
        g += coop_w_abs(e[k]);
    }
    for (k = 0; k < 3; k++) /* (near: three quarters of the gap now, its riders carried by its collider's step; far: at once) */
        p[k] += g > (400 << 12) ? e[k] : e[k] - (e[k] >> 2);
    s->m_node_index = d[6];
    s->m_node_step = d[7] & 2 ? 1 : -1;
    s->m_moving = (u8)(d[7] & 1);
    s->m_pause_timer = (u8)(d[8] > age ? d[8] - age : 0);
    s->m_horz_speed = (s32)d[9] << 9;
    WRIDE_ST(9);
}
static CoopWorldClass s_wride_ski_class = {PROFILE_SM_LIFT, COOP_WRIDE_SKI_SNAP, COOP_WCF_NEAREST, coop_wride_ski_put,
                                        coop_wride_ski_take, 0, 0};
static const CoopWorldClass *coop_lv10_g6_cls(u16 profile) {
    return profile == PROFILE_SM_LIFT ? &s_wride_ski_class : 0;
}
CoopLvPkg coop_lv10_g6 = {COOP_LV_MAGIC, SUBLEVEL_SNOW_MT, {0, 0, 0}, coop_lv10_g6_cls, 0, 0, 0, 0, 0, 0};
#pragma section coop_lv10 end

/* ---- LLL's ring (daObjFl_Ring_c): it turns; a rider on it slows it to a
   stop, then 150 frames of the volcano's fire, then it turns again (and 150
   frames before a rider can stop it again). Each console's copy turns from
   that console's own entry in the level: the nearest player's console decides
   (COOP_WCF_NEAREST: the one on it), its snapshots put the others' copies on
   its turn, its spin, its state and its count; the fire each console spawns
   for its own copy (its own objects). LLL's alone: a level package. ---- */
#define COOP_WRIDE_RING_SNAP 7 /* its state, its count (u16), its spin and its turn (s16) */
#pragma section coop_lv14 begin
static void coop_wride_ring_put(const dActor_c *a, u8 *d) {
    const daObjFl_Ring_c *r = (const daObjFl_Ring_c *)a;
    d[0] = r->m_state;
    coop_w_put16(d + 1, r->m_cooldown);
    coop_w_put16(d + 3, (u16)r->m_prev_angle.z);
    coop_w_put16(d + 5, (u16)r->m_prev_angle.y);
}
static void coop_wride_ring_take(dActor_c *a, const u8 *d, s32 age) {
    daObjFl_Ring_c *r = (daObjFl_Ring_c *)a;
    s32 cd = coop_w_get16(d + 1), sp = (s16)coop_w_get16(d + 3), e;
    if (age < 0)
        age = 0;
    if (age > 30)
        age = 30;
    e = (s16)(u16)(coop_w_get16(d + 5) + sp * age - (u16)r->m_prev_angle.y); /* (its turn carried on at its spin) */
    r->m_prev_angle.y = (s16)(r->m_prev_angle.y + e - (e >> 2)); /* three quarters of the gap now: its riders carried by its collider's step */
    r->m_angle.y = r->m_prev_angle.y;
    r->m_prev_angle.z = (s16)sp;
    r->m_state = d[0];
    r->m_cooldown = (u16)(cd > age ? cd - age : 0);
    WRIDE_ST(9);
}
static CoopWorldClass s_wride_ring_class = {PROFILE_FL_RING, COOP_WRIDE_RING_SNAP, COOP_WCF_NEAREST, coop_wride_ring_put,
                                         coop_wride_ring_take, 0, 0};
static const CoopWorldClass *coop_lv14_g6_cls(u16 profile) {
    return profile == PROFILE_FL_RING ? &s_wride_ring_class : 0;
}
CoopLvPkg coop_lv14_g6 = {COOP_LV_MAGIC, SUBLEVEL_FIRE_LAND, {0, 0, 0}, coop_lv14_g6_cls, 0, 0, 0, 0, 0, 0};
#pragma section coop_lv14 end

#ifdef COOP_ACTOR_TICK
/* ---- the objects that wait for a passenger, then leave (G12's CLOCK
   actors: their copies in phase by their tick): PATH_LIFT and RR's carpets
   (dPathLiftActor_c: 24 frames of a rider), RR's donut blocks (RC_TIKUWA: 15
   frames in a row), the pyramid's lift (DP_LIFT), the fire sea's elevator
   (KM2_AGARU), WF's rising steps (BK_LIFT01 of kind 2). Each must leave at a
   tick every copy shares. Its passenger's console tells that tick
   (COOP_WSTATE_GO; again every 2 s while it travels and a member is new
   here; out of a session, in RR, LLL's volcano, WF, the pyramid and the fire
   sea, it looks all the same, its tell refused, so a member come meanwhile
   has it: COOP_WRIDE_GO_PKG, below); the others'
   puppets do not count in its wait (their steps come 2-3
   frames late), their copies leave at the event, set on by the updates they
   missed (G12's coop_wclk_shift: more updates, or a hold, the tick left
   alone). Two passengers at once: the earliest tick holds. A copy more than
   COOP_WRIDE_GO_MAX behind (a member come late): WF's rising step and the
   fire sea's elevator (their way needs their passenger again at their foot)
   ask their decider's whole state (G12's coop_wclk_copy, its net in their
   levels' overlays); the others replay their whole way, their passenger's
   puppet on them (the path lifts, the carpets: a lift that returns when left
   has its 300 again at each frame's first update from the puppet's stood_on;
   G12's copy takes an actor of up to 0x59c bytes, COOP_WCLK_OFS + 4 *
   COOP_WCLK_MAXW, in each level its net is in: HMC and the pyramid too
   since e5d3a66, the pyramid's lift, one-way, among them).
   Their behavior priorities (their profile ids, 31 to 140) are under the
   players' (191): each updates before every player in a frame. A departure
   in its passenger's step (the path lifts' after_clsn, the step's m_move)
   follows its update; one in its own update (from a flag its passenger's
   step set: the donut, the pyramid's lift, the elevator) comes the frame
   after that step. Either way the look between two frames sees it waiting
   under our player (or, our player's last step just taken, armed), then on
   its way: it left at its tick then, less the updates it has made on its way
   since (coop_wride_go_st's since: the step's rise, the others' own counts;
   0 but when G12's catch-up ran it more than once that frame). ---- */
#define COOP_WRIDE_GO_AGAIN 60        /* frames between two tells of a departure, while it travels and a member is new here */
#define COOP_WRIDE_GO_MAX   240       /* updates a copy may be set on by (under the 300 a lift that returns when left counts alone) */
#define COOP_WRIDE_TIKUWA_G 0x199     /* (donut_block.cpp's TIKUWA_GRAVITY: its fall's speed gained a frame, from still) */
#define COOP_WRIDE_BK_RISE  (10 << 12) /* (fortress_tower_step.cpp: its rise a frame) */
static struct {
    CoopWid look;   /* the waiting one our player stood on at the last look (kept one look on when it was armed) */
    s8 lv;          /* the level these are of (their wids: another's in the next) */
    u8 mine;        /* 1: wid is our player's departure, 0 one our copy follows (told by the authority alone) */
    CoopWid wid;    /* the departure we tell a member new here (COOP_WID_NONE: none) */
    u16 t0;         /* its tick then */
    s32 F;          /* our last tell of it */
    CoopWid inWid;  /* the departure our copy follows: its object, its tick */
    u16 inT0;
    CoopWid pend;   /* updates still to set it on by (coop_wclk_shift refused: again next frame) */
    s16 pendN;
} s_wride_go = {COOP_WID_NONE, -1, 0, COOP_WID_NONE, 0, 0, COOP_WID_NONE, 0, COOP_WID_NONE, 0};
/* how a waits for its passenger: 1 it waits, 2 it waits and leaves at its own
   next update (our player's step set its flag; the step: m_move, its
   countdown at its spawn the only wait), 0 it is on its way (since: its
   updates on it), -1 not one of these (or not a CLOCK actor: no shared tick).
   leave: our copy leaves now, its next update its first on its way */
static int coop_wride_go_st(dActor_c *a, s32 *since, int leave) {
    u8 *s = 0; /* its state byte (0 while it waits, 1 its first on its way) */
    s32 n = 0;
    int f = 0, st = -1; /* (f: its flag, 0 or 1) */
    if (coop_wclk_is(a->actor_id_value))
        switch (a->actor_id_value) {
        case PROFILE_PATH_LIFT:
        case PROFILE_RC_CARPET: { /* (it leaves in its passenger's step: after its update) */
            dPathLiftActor_c *L = (dPathLiftActor_c *)a;
            if (L->waits_for_rider()) {
                if (leave)
                    L->set_state(1 /* PATH_LIFT_STATE_PATH */);
                st = L->m_state == 0; /* (PATH_LIFT_STATE_WAIT) */
            }
            break;
        }
        case PROFILE_BK_LIFT01: { /* (OBJ_BK_LIFT_KIND_RISING only: the others never wait) */
            daObjBk_Lift_c *b = (daObjBk_Lift_c *)a;
            s32 dy = b->m_pos.y - b->m_min_pos_y;
            if ((a->create_param & 0xff) == 2) {
                st = dy != 0 ? 0 : 1 + b->m_move; /* (at its foot: still, or about to rise) */
                n = ((dy >> 13) * 205) >> 10; /* (its rises of 10 units: dy / (10 << 12), under 1024 of them) */
                if (leave)
                    b->m_move = 1;
            }
            break;
        }
        case PROFILE_RC_TIKUWA: { /* (TIKUWA_STATE_WAIT 0, FALL 1) */
            daObjRc_Tikuwa_c *t = (daObjRc_Tikuwa_c *)a;
            s = &t->m_state;
            f = t->m_had_clsn;
            n = (-t->m_speed.y * 161) >> 16; /* (its fall's frames, from still: -speed / 0x199, under 209 of them) */
            break;
        }
        case PROFILE_DP_LIFT: { /* (STATE_IDLE 0, SHAKE 1 from its first shake, SINK 2, SETTLE 3) */
            daDpLift_c *p = (daDpLift_c *)a;
            s = &p->m_state;
            f = p->m_had_clsn;
            n = p->m_shake_timer; /* (its shakes; on its sink, their 9 and its steps of 10 down from its top: units / 10
                                     as * 6554 >> 16, exact under 16380; settled, as many: its settling not counted, a
                                     copy set on by that many settled at the same place) */
            if (p->m_state >= 2)
                n = 9 + ((((p->m_base_pos.y - p->m_pos.y) >> 12) * 6554) >> 16);
            if (leave)
                p->m_shake_timer = 0;
            break;
        }
        case PROFILE_KM2_AGARU: { /* (STATE_WAIT_RIDER 0, RISE 1: its m_wait_timer 0 while it waits) */
            daObjKm2_Agaru_c *k = (daObjKm2_Agaru_c *)a;
            s = &k->m_state;
            f = k->m_stood_on;
            n = k->m_wait_timer;
            break;
        }
        }
    if (s != 0) {
        st = *s != 0 ? 0 : 1 + f;
        if (leave)
            *s = 1;
    }
    *since = n;
    return st;
}
static void coop_wride_go_tell(void) {
    CoopWorldEv e;
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_STATE;
    e.wid = s_wride_go.wid;
    e.arg[0] = COOP_WSTATE_GO;
    coop_w_put16(e.arg + 1, s_wride_go.t0);
    coop_world_send(&e); /* (it fails only out of a session: a full queue drops its oldest) */
    s_wride_go.F = s_w.s.F;
    WRIDE_ST(12);
}
/* n updates on (n < 0: |n| behind), COOP_WCLK_SHIFT_MAX at a time; what is
   refused, again next frame */
static void coop_wride_go_shift(dActor_c *a, CoopWid w, s32 n) {
    while (n != 0) {
        s32 k = n > COOP_WCLK_SHIFT_MAX ? COOP_WCLK_SHIFT_MAX : n;
        if (!coop_wclk_shift(a, k))
            break;
        n -= k;
        g_coop_wride_st[15] += (u32)k;
    }
    s_wride_go.pend = n != 0 ? w : COOP_WID_NONE;
    s_wride_go.pendN = (s16)n;
}
/* once a frame (coop_world_ride_floor): a, w what our player stands on (0: nothing) */
static void coop_wride_go_look(dActor_c *a, CoopWid w) {
    dActor_c *b;
    s32 since;
    int st, k;
    if (s_wride_go.lv != s_w.s.level) { /* (a new level: ours forgotten, before any event of it: coop_world_frame, then
                                          our record (this look), then the members' (coop_sync_step)) */
        s_wride_go.lv = s_w.s.level;
        s_wride_go.look = s_wride_go.wid = s_wride_go.inWid = s_wride_go.pend = COOP_WID_NONE;
    }
    /* the one that waited under our player at the last look: on its way since, ours to tell */
    b = s_wride_go.look == COOP_WID_NONE ? 0 : s_wride_go.look == w ? a : coop_world_find(s_wride_go.look);
    st = b != 0 ? coop_wride_go_st(b, &since, 0) : -1;
    if (st < 0 && a != 0 && s_wride_go.inWid == COOP_WID_NONE && coop_wride_go_st(a, &since, 0) == 0 && since > 0) {
        b = a; /* (on its way under our player, no departure known in this level: it left with our player on it before
                  any look, a warp's entry onto it (the pyramid's lift): ours to tell, its tick less its updates on its
                  way; a path lift's since is 0, never told so) */
        st = 0;
        s_wride_go.look = w;
    }
    if (st == 0) {
        s_wride_go.wid = s_wride_go.inWid = s_wride_go.look; /* (the departure our copy follows: a tell of an earlier one sets it on) */
        s_wride_go.t0 = s_wride_go.inT0 = (u16)(COOP_ACTOR_TICK(b) - since);
        s_wride_go.mine = 1;
        coop_wride_go_tell();
    }
    if (a != 0 && coop_wride_go_st(a, &since, 0) > 0)
        s_wride_go.look = w; /* (it waits under our player) */
    else if (st != 2)
        s_wride_go.look = COOP_WID_NONE; /* (one our player just left armed: looked at once more, it leaves at its next update) */
    if (s_wride_go.wid != COOP_WID_NONE && (u32)(s_w.s.F - s_wride_go.F) >= COOP_WRIDE_GO_AGAIN) { /* (unsigned: a
           member's join begins the session again, its frame back to 0: due at once, not 18 s on) */
        b = coop_world_find(s_wride_go.wid);
        s_wride_go.F = s_w.s.F; /* (the next look in 2 s) */
        if (b == 0 || coop_wride_go_st(b, &since, 0) != 0)
            s_wride_go.wid = COOP_WID_NONE; /* (waiting again, or gone) */
        else if (s_wride_go.mine || s_w.auth == (s_w.s.me & 3)) /* (ours, or the authority's: one its teller left) */
            for (k = 0; k < 4; k++)
                if (k != (s_w.s.me & 3) && coop_w_has(k) && s_w.inL[k] < 600) {
                    coop_wride_go_tell(); /* (a member new here: its copy may not have it) */
                    break;
                }
    }
    if (s_wride_go.pend != COOP_WID_NONE) {
        b = coop_world_find(s_wride_go.pend);
        if (b != 0)
            coop_wride_go_shift(b, s_wride_go.pend, s_wride_go.pendN);
        else
            s_wride_go.pend = COOP_WID_NONE;
    }
}
/* (G12's coop_world_pkg_clock_ev, classes.inc) a COOP_WSTATE_GO: our copy
   leaves at that tick, or is set on to it if it left later here */
extern "C" void coop_world_ride_go_ev(dActor_c *a, const CoopWorldEv *e) {
    CoopWid w = e->wid;
    u16 t0 = coop_w_get16(e->arg + 1);
    s32 n, since;
    int st = coop_wride_go_st(a, &since, 0), cp;
    if (st < 0 || (w == s_wride_go.inWid && t0 == s_wride_go.inT0))
        return;
    cp = a->actor_id_value == PROFILE_BK_LIFT01 || a->actor_id_value == PROFILE_KM2_AGARU; /* (its whole state when too
                                                                                                late: the others replay) */
    if (st > 0) { /* (it waits here) */
        n = (s16)(u16)(COOP_ACTOR_TICK(a) - t0); /* (the updates since it left there) */
        if (n < -COOP_WCLK_SHIFT_MAX) { /* (our tick far behind: a copy still coming to its phase. Its wait's updates
                leave it as it is: its tick the departure's, it leaves now, its catch-up runs its way (coop_wclk_fix).
                The next tell found it no nearer: the catch-up's 48 a frame go to those in view first, RR's 58, and the
                tells to a member new here end with its 20 s. WP-L, BOT-S5's 4P RR on l46lean: carpet 1 35.7 s at its
                start at Yoshi's, come 60 s after Mario) */
            coop_wclk_tick_set(a, coop_wclk_tick(a) - (u32)n);
            n = 0;
        }
        if (n <= COOP_WRIDE_GO_MAX || !cp) {
            coop_wride_go_st(a, &since, 1); /* (it leaves) */
            if (s_wride_go.look == w)
                s_wride_go.look = COOP_WID_NONE; /* (our player on it: not its departure) */
        }
    } else if (w == s_wride_go.inWid && (s16)(u16)(s_wride_go.inT0 - t0) > 0) {
        n = (s16)(u16)(s_wride_go.inT0 - t0); /* (it left here later: by our own player, or by a later tell) */
    } else {
        return;
    }
    s_wride_go.inWid = w;
    s_wride_go.inT0 = t0; /* (this tell's again: not again) */
    /* (WP-L 29/12, x163, WP-C's found: RR 2P, Mario's carpet on its way with Luigi on it, Mario dead and back, the session
       again: his copy at its start the whole lap, Luigi still on it there; SSL's pyramid lift down here, up there for
       good) the departure our copy follows, the authority's to tell a member new here (coop_wride_go_look) when its
       teller is gone, its tick the earliest told (a later one of ours set on to it, as our copy) */
    if (s_wride_go.wid == COOP_WID_NONE) {
        s_wride_go.wid = w;
        s_wride_go.mine = 0;
    }
    if (s_wride_go.wid == w)
        s_wride_go.t0 = t0;
    if (n > COOP_WRIDE_GO_MAX && cp) {
        coop_wclk_copy(a); /* (too long to replay, still waiting or left that late here (a member come late, its
                              player on it before the tell): its decider's state) */
        WRIDE_ST(14);
        return;
    }
    coop_wride_go_shift(a, w, n);
    WRIDE_ST(13);
}
/* (the package of each level with such an object, its frame:
   coop_world_lv_frame, each frame, in a session or not) out of a session (our
   record's look, coop_world_ride_floor, none then): our waiting lift's
   departure looked at all the same, its tell refused but its tick kept, told
   to a member new here once one comes (the tells while it travels). A path
   lift's since is 0: its departure out of a session known no other way. Each
   level's in its own overlay: no resident byte but its line (a macro, not a
   function: its code in each one). RR's carpets (WP-L, BOT-S5's RR on
   l46lean, 2P and 4P: Mario alone on carpet 0, Luigi came 14 s on, the carpet
   23 s at its start on his screen, never told); then, as WP-L's audit of the
   ridden platforms found from the code (28/12), the volcano's two path lifts
   (their ways 17 s and 10 s long), WF's rising step, the pyramid's lift; the
   fire sea's elevator in WP-L's package there (w_wpl_lv.inc's WPL_HAS_GO: no
   line more) */
#define COOP_WRIDE_GO_ALONE() \
    do { \
        dActor_c *a_; \
        CoopWid w_; \
        if (!s_w.on && g_players[0] != 0) { \
            coop_wride_floor_of(g_players[0], &a_); \
            w_ = coop_world_wid(a_); /* (none: as coop_world_ride_floor's, no object) */ \
            coop_wride_go_look(w_ != COOP_WID_NONE ? a_ : 0, w_); \
        } \
    } while (0)
#define COOP_WRIDE_GO_PKG(nn, lv) \
    static void coop_lv##nn##_g6_frame(void) { COOP_WRIDE_GO_ALONE(); } \
    CoopLvPkg coop_lv##nn##_g6 = {COOP_LV_MAGIC, lv, {0, 0, 0}, 0, coop_lv##nn##_g6_frame, 0, 0, 0, 0, 0};
#pragma section coop_lv28 begin
COOP_WRIDE_GO_PKG(28, SUBLEVEL_RAINBOW_CRUISE)
#pragma section coop_lv28 end
#pragma section coop_lv15 begin
COOP_WRIDE_GO_PKG(15, SUBLEVEL_FIRE_MT)
#pragma section coop_lv15 end
#pragma section coop_lv07 begin
COOP_WRIDE_GO_PKG(07, SUBLEVEL_BATTAN_KING_MAP)
#pragma section coop_lv07 end
#pragma section coop_lv17 begin
COOP_WRIDE_GO_PKG(17, SUBLEVEL_DESERT_PY)
#pragma section coop_lv17 end
#endif
