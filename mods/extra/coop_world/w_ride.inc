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
      by its step on it, the gap eased out), and the collider's stood_on
      callback is called with the puppet as the rider, as its own floor
      query would (coop_world_ride_puppet, from coop_puppet_behavior);
    - landing on an object of a COOP_WCF_FOOT class sends a COOP_WEV_STATE
      (key COOP_WSTATE_FOOT): its trigger is not lost with the records of a
      short stay (a block that falls, a lost radio burst); the others call
      the callback once if the truth never showed the puppet there.
   What the object then does is decided as for any object (CORE-API.md):
   every console runs the retail callback as a prediction, the object's
   decider corrects with its snapshots (the seesaws below). What the
   callback does to its rider (a conveyor's push) is undone: the rider's
   own console decides for it. */
#include "engine/collision/terrain_world.h"
#include "engine/collision/terrain_mesh_moving.h"
#include "engine/collision/surface_hit.h"
#include "engine/collision/terrain_query_actor.h"
#include "game/actors/platform/seesaw.h"
#include "engine/math/matrix_stack.h"

/* lab counters (/api/mem at the xMAP's address): 0 ride snapshots out, 1 in,
   2 stood_on calls for a puppet (its truth), 3 ...for a FOOT whose truth never
   showed it there, 4 FOOT out, 5 FOOT in, 6 frames a puppet was put on its
   floor, 7 gaps put at once (past COOP_WR_SNAP), 8 floors not found here,
   9 seesaw snapshots taken, 10 the largest gap eased (units), 11 frames a
   puppet's floor moved after it (carried on once); at that largest gap:
   12 its frames carried on (n), 13 its cause (1 onto a floor, 2 off it,
   3 onto another), 14 its y (units, low half) and base - core (high half),
   15 its x (low half) and z (high half) */
extern "C" u32 g_coop_wride_st[16];
u32 g_coop_wride_st[16];
#define WRST(i) (g_coop_wride_st[i]++)

#define COOP_WR_LEAD 2              /* frames a place is carried on at once, along the floor (nols.inc's COOP_NOLS_LEAD) */
#define COOP_WR_XMAX 6              /* frames a truth is carried on (nols.inc's COOP_NOLS_XMAX) */
#define COOP_WR_SNAP (500 << 12)    /* a gap past this is put at once (a warp, a door) */
#define COOP_WR_STEP (128 << 12)    /* a step on the floor past this: a new place, not a step */
#define COOP_WR_RANGE (30000 << 12) /* a place on the floor past this does not fit the snapshot */
#define COOP_WR_BACK 256            /* a record this far before the last place: frames counted from 0 again */
#define COOP_WR_FOOT_OLD 150        /* a landing told this many level clock frames late is not played (its
                                       block may have stood again since: a fall is 4 + 90 frames) */

/* the collider our player's floor query hit last (0: none, the level's own
   ground, or not a collider of an object): what d_bg_s_ride_call_back
   called back, d_bg_s_chk_poly_safe's test */
static dBgW *coop_wr_floor_of(const daPly_c *p, dActor_c **owner) {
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
/* a collider's name in its object: its offset >> 2, low 8 bits (an object
   with more than one: Dorrie, a Whomp, Bowser's arena) */
static u8 coop_wr_cid(const dActor_c *a, const dBgW *w) {
    return (u8)(((u32)((const u8 *)w - (const u8 *)a)) >> 2);
}
/* a moving collider (dBgW_KcMbg: its frame is its mat): the only kind whose
   transform_pos carries a rider (dBgW's says 0) */
static int coop_wr_moving(dBgW *w) {
    FxVec3 o, t;
    o.x = o.y = o.z = 0;
    return w->transform_pos(o, t) != 0;
}
/* the object's collider of that name here (any of its own if none has it:
   cid 0xff), enabled (in g_active_mesh_colliders: in range of a player) */
static dBgW *coop_wr_collider(const dActor_c *a, u8 cid) {
    dBgW *any = 0;
    int k;
    for (k = 0; k < NUM_MESH_COLLIDERS; k++) {
        dBgW *w = g_active_mesh_colliders[k];
        if (w == 0 || w->owner != a || w->owner_unique_id != (s32)a->unique_id)
            continue;
        if (coop_wr_cid(a, w) == cid)
            return w;
        if (any == 0)
            any = w;
    }
    return any;
}

/* ---- ours, out ---- */
static struct {
    s32 at;          /* the session frame it was looked at (once a frame) */
    u8 atOk, rel;    /* rel: rx..rz hold our place on it */
    u8 cid, pad;
    CoopWid floor;   /* what our player stands on (COOP_WID_NONE: the level's ground, the air) */
    CoopWid last;    /* ...at the last look (a landing: a new one) */
    s16 rx, ry, rz;  /* our player on it (units, its collider's frame) */
} s_wr;
static CoopWid coop_world_ride_floor(void) {
    const daPly_c *p = g_players[0];
    dActor_c *a = 0;
    dBgW *w;
    if (s_wr.atOk && s_wr.at == s_w.s.F)
        return s_wr.floor;
    s_wr.at = s_w.s.F;
    s_wr.atOk = 1;
    s_wr.floor = COOP_WID_NONE;
    s_wr.rel = 0;
    w = s_w.on && p != 0 ? coop_wr_floor_of(p, &a) : 0;
    if (w != 0)
        s_wr.floor = coop_world_wid(a);
    if (s_wr.floor != COOP_WID_NONE) {
        s_wr.cid = coop_wr_cid(a, w);
        if (coop_wr_moving(w)) { /* where on it: in its frame, so its copy elsewhere carries the puppet */
            const dBgW_KcMbg *m = (const dBgW_KcMbg *)w;
            FxVec3 d, r;
            d.x = p->m_pos.x - m->mat.t.x;
            d.y = p->m_pos.y - m->mat.t.y;
            d.z = p->m_pos.z - m->mat.t.z;
            MTX_MultVec43(&d, &m->inv_rot_mat, &r);
            if (coop_w_abs(r.x) < COOP_WR_RANGE && coop_w_abs(r.y) < COOP_WR_RANGE && coop_w_abs(r.z) < COOP_WR_RANGE) {
                s_wr.rx = (s16)(r.x >> 12);
                s_wr.ry = (s16)(r.y >> 12);
                s_wr.rz = (s16)(r.z >> 12);
                s_wr.rel = 1;
            }
        }
    }
    if (s_wr.floor != s_wr.last) {
        const CoopWorldClass *c = s_wr.floor != COOP_WID_NONE ? coop_world_class(a->actor_id_value) : 0;
        if (c != 0 && (c->flags & COOP_WCF_FOOT)) { /* a landing on a trigger: sure to reach the others */
            CoopWorldEv e;
            MI_CpuClear8(&e, sizeof(e));
            e.type = COOP_WEV_STATE;
            e.wid = s_wr.floor;
            e.arg[0] = COOP_WSTATE_FOOT;
            e.arg[1] = s_wr.cid;
            coop_w_put16(e.arg + 2, (u32)s_w.clock); /* (when: the level clock) */
            if (coop_world_send(&e))
                WRST(4);
        }
        s_wr.last = s_wr.floor;
    }
    return s_wr.floor;
}
static int coop_world_ride_out(u8 *d, int room) {
    coop_world_ride_floor();
    if (!s_wr.rel || room < 3 + COOP_WRIDE_LEN)
        return 0;
    coop_w_put16(d, COOP_WID_RIDE);
    d[2] = COOP_WRIDE_LEN;
    d[3] = s_wr.cid;
    coop_w_put16(d + 4, (u16)s_wr.rx);
    coop_w_put16(d + 6, (u16)s_wr.ry);
    coop_w_put16(d + 8, (u16)s_wr.rz);
    WRST(0);
    return 3 + COOP_WRIDE_LEN;
}

/* ---- theirs: each puppet on its floor ---- */
static struct CoopWrPup {
    CoopWid floor;      /* the floor its place is on (COOP_WID_NONE: none) */
    u8 cid, ok;         /* ok: rx..rz hold a place on it */
    s16 f;              /* its record's frame */
    u8 mode, shownOk;   /* mode 1: shown on its floor last frame; shownOk: shown at all */
    CoopWid shownFloor; /* the floor it was shown on */
    s32 rx, ry, rz;     /* its place (fx32, the collider's frame) */
    s32 vx, vy, vz;     /* its step on it per frame */
    s32 ex, ey, ez;     /* shown - base: eased out */
    FxVec3 shown;       /* where it showed last frame */
    dActor_c *a;        /* its floor's object here (found once) */
    u32 auid;
    CoopWid aw;
    u16 pad;
} s_wr_pup[4];
static void coop_world_ride_in(int aid, const u8 *d, int len, s16 f) {
    struct CoopWrPup *P = &s_wr_pup[aid & 3];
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
        if (df <= 0 && df > -COOP_WR_BACK)
            return; /* (not newer; far older: its frames counted again, a new level) */
        if (df <= COOP_WR_XMAX) {
            P->vx = (rx - P->rx) / df;
            P->vy = (ry - P->ry) / df;
            P->vz = (rz - P->rz) / df;
            if (coop_w_abs(P->vx) + coop_w_abs(P->vy) + coop_w_abs(P->vz) > COOP_WR_STEP)
                P->vx = P->vy = P->vz = 0;
        }
    }
    P->floor = floor;
    P->cid = d[0];
    P->ok = 1;
    P->f = f;
    P->rx = rx; P->ry = ry; P->rz = rz;
    WRST(1);
}
/* the floor's object here, found once and kept while it lives (a dead one
   has no collider left in g_active_mesh_colliders: never used) */
static dActor_c *coop_wr_object(struct CoopWrPup *P, CoopWid w) {
    if (P->a != 0 && P->aw == w && P->a->unique_id == P->auid && P->a->m_death_table_id == (s16)w && !P->a->should_be_killed)
        return P->a;
    P->a = coop_world_find(w);
    P->aw = w;
    P->auid = P->a != 0 ? P->a->unique_id : 0;
    return P->a;
}
/* its stood_on callback with the puppet q as the rider, as q's own floor
   query would call it: what it does to the object is played; what it does
   to q (a conveyor's push) is undone (q's own console decides that) */
static int coop_wr_stood(dBgW *w, dActor_c *a, daPly_c *q) {
    on_stood_upon fn = w->stood_on_callback;
    FxVec3 pos, prev, sp;
    Vector316 ang;
    fx32 hs;
    if (fn == 0)
        return 0;
    pos = q->m_pos; prev = q->m_prev_pos; sp = q->m_speed; ang = q->m_angle; hs = q->m_horz_speed;
    fn(w, a, q);
    q->m_pos = pos; q->m_prev_pos = prev; q->m_speed = sp; q->m_angle = ang; q->m_horz_speed = hs;
    return 1;
}
/* coop_puppet_behavior (actor_fixes.inc), each frame, once its truth is put
   (nols.inc) and before its colliders: on its floor, and the floor told */
extern "C" void coop_world_ride_puppet(daPly_c *p) {
    const CoopPuppet *pp = coop_world_puppet(p);
    struct CoopWrPup *P;
    dActor_c *a = 0;
    dBgW *w = 0;
    FxVec3 base, step;
    int mode = 0, aid, why = 0;
    s32 nn = -1;
    if (pp == 0)
        return;
    aid = pp->aid & 3;
    P = &s_wr_pup[aid];
    if (!pp->on) {
        P->shownOk = 0;
        P->mode = 0;
        return;
    }
    if (pp->floorWid == COOP_WID_NONE)
        P->ok = 0; /* (off it: its last place there is forgotten, not carried to its next stay) */
    if (pp->floorWid != COOP_WID_NONE && pp->age <= COOP_WR_XMAX) {
        int mine = P->ok && P->floor == pp->floorWid;
        a = coop_wr_object(P, pp->floorWid);
        w = a != 0 ? coop_wr_collider(a, mine ? P->cid : 0xff) : 0;
        if (w == 0)
            WRST(8);
        else if (mine && coop_wr_moving(w)) { /* its place on the collider as it is here */
            s32 late = (s16)(s_w.lastF[aid] - P->f); /* (records since its place came: none if it keeps coming) */
            s32 n = (s32)pp->age + COOP_WR_LEAD + late, ny;
            FxVec3 r;
            if (n > COOP_WR_XMAX)
                n = COOP_WR_XMAX;
            if (n < 0 || late > COOP_WR_XMAX)
                n = 0; /* (a place that stopped coming: where it was, not carried on further) */
            ny = n > COOP_WR_LEAD ? n - COOP_WR_LEAD : 0; /* (its height on it without the lead, as the core's y) */
            nn = n;
            r.x = P->rx + P->vx * n;
            r.y = P->ry + P->vy * ny;
            r.z = P->rz + P->vz * n;
            MTX_MultVec43(&r, &((dBgW_KcMbg *)w)->mat, &base);
            if (a->manager.behavior_node.current_priority > p->manager.behavior_node.current_priority) {
                FxVec3 t = base; /* (its object moves after the puppet this frame: carried on once, as its rider will be) */
                w->transform_pos(t, base);
                WRST(11);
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
        why = mode != P->mode ? (mode == 1 ? 1 : 2) : 3;
        if (P->shownOk) { /* from where it showed, on its way (no jump) */
            P->ex = P->shown.x + step.x - base.x;
            P->ey = P->shown.y + step.y - base.y;
            P->ez = P->shown.z + step.z - base.z;
        } else {
            P->ex = P->ey = P->ez = 0;
        }
    }
    if (coop_w_abs(P->ex) + coop_w_abs(P->ey) + coop_w_abs(P->ez) > COOP_WR_SNAP) {
        if (P->ex | P->ey | P->ez)
            WRST(7);
        P->ex = P->ey = P->ez = 0;
    } else {
        u32 g = (u32)((coop_w_abs(P->ex) + coop_w_abs(P->ey) + coop_w_abs(P->ez)) >> 12);
        if (g > g_coop_wride_st[10]) {
            u32 bc = (u32)((coop_w_abs(base.x - p->m_pos.x) + coop_w_abs(base.y - p->m_pos.y) + coop_w_abs(base.z - p->m_pos.z)) >> 12);
            g_coop_wride_st[10] = g;
            g_coop_wride_st[12] = (u32)nn;
            g_coop_wride_st[13] = (u32)why;
            g_coop_wride_st[14] = ((u32)(P->ey >> 12) & 0xffff) | bc << 16;
            g_coop_wride_st[15] = ((u32)(P->ex >> 12) & 0xffff) | (u32)(P->ez >> 12) << 16;
        }
    }
    if (mode == 1 || (P->ex | P->ey | P->ez)) {
        s32 dx = base.x + P->ex - p->m_pos.x, dy = base.y + P->ey - p->m_pos.y, dz = base.z + P->ez - p->m_pos.z;
        p->m_pos.x += dx; p->m_pos.y += dy; p->m_pos.z += dz;
        p->m_prev_pos.x += dx; p->m_prev_pos.y += dy; p->m_prev_pos.z += dz;
        P->ex /= 2; P->ey /= 2; P->ez /= 2;
        if (mode == 1)
            WRST(6);
    }
    P->mode = (u8)mode;
    P->shownFloor = mode == 1 ? pp->floorWid : COOP_WID_NONE;
    P->shown = p->m_pos;
    P->shownOk = 1;
    if (w != 0 && coop_wr_stood(w, a, p))
        WRST(2);
}
/* a COOP_WCF_FOOT class's events (its own handler calls this one first):
   a landing whose truth never showed its puppet there (lost records, a
   short stay) is played once now, the puppet at the object's place */
extern "C" int coop_world_ride_foot_ev(dActor_c *a, const CoopWorldEv *e) {
    daPly_c *q;
    dBgW *w;
    FxVec3 pos;
    if (e->type != COOP_WEV_STATE || e->arg[0] != COOP_WSTATE_FOOT)
        return 0;
    WRST(5);
    if (s_w.pup[e->from & 3].floorWid == e->wid)
        return 1; /* (its truth stands there: its puppet's own update calls it) */
    if ((s16)(u16)((u32)s_w.clock - coop_w_get16(e->arg + 2)) > COOP_WR_FOOT_OLD)
        return 1; /* (long ago: a burst lost a while, the block since back where it was) */
    q = coop_world_player(e->from);
    w = q != 0 && q != g_players[0] ? coop_wr_collider(a, e->arg[1]) : 0;
    if (w == 0)
        return 1;
    pos = q->m_pos;
    q->m_pos = a->m_pos;
    if (coop_wr_stood(w, a, q))
        WRST(3);
    q->m_pos = pos;
    return 1;
}
static void coop_wr_foot_only_ev(dActor_c *a, const CoopWorldEv *e) { coop_world_ride_foot_ev(a, e); }

/* ---- the seesaws (daObjSeesaw_c): their tilt and its speed from their
   decider (the nearest player's console: the one on it), the riders' own
   pushes (stood_on) played everywhere in the meantime ---- */
#define COOP_WR_SEESAW_SNAP 4
static void coop_wr_seesaw_put(const dActor_c *a, u8 *d) {
    const daObjSeesaw_c *s = (const daObjSeesaw_c *)a;
    coop_w_put16(d, (u16)s->m_angle.x);
    coop_w_put16(d + 2, (u16)s->m_angle_x_speed);
}
static void coop_wr_seesaw_take(dActor_c *a, const u8 *d, s32 age) {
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
    WRST(9);
}
