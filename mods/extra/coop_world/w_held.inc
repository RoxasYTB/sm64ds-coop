/* coop_world.cpp's part (classes.inc includes it): G5, the grab token. What a
   player holds, carries or throws, with no lockstep (include/coop_world.h,
   its "held" part).

   The holder's console decides: its player grabs at once (retail code, no
   wait), and the grab goes out (COOP_WH_GRAB); the others put the object in
   the holder's puppet's hands by playing that grab here, as the puppet's
   (its collider marked DCC_GRAB by the puppet after our collision pass: the
   object's own code then asks the puppet's try_grab, which says yes for
   the token's holder only, and enters its carried state with the puppet as
   its carrier). The puppet's hands carry it from there (update_carry: the
   puppet's bones), until its holder lets it go (COOP_WH_REL | how: thrown,
   dropped, put down...): where and toward where it went, played here by
   the puppet's own release, so it flies from the same spot the same way.
   A thrown object is its thrower's till it lands (its snapshots only).

   Two grabs at once (each console's own player took it before the other's
   grab came): the level authority settles it, the first it knew holds
   (COOP_WH_GRAB with the ruling bit, and the object given to the winner);
   the loser's console lets it go (COOP_WH_REL | COOP_WH_HOW_LOST), and the
   object goes to the winner's puppet's hands there. Each record's own
   heldWid (what its player holds, coop_world_out) is the slow net: a
   token that says otherwise for a second is put right.

   A Bob-omb its holder (or thrower) has going off: where, out
   (COOP_WH_BOOM); every other console's goes off there, its own fuse's
   last frames (the blast's collider, then explode()).

   A push block is its pusher's while pushed (our player's wall push,
   TerrainContactEvent::notify_wall_pushed: ours, its snapshots), and its
   last place goes out once the push is over (COOP_WH_PUSHED).

   The events are COOP_WEV_CLASS ones (arg[0] its code, 0xf0..0xff: the
   token's), played by the class line's event (COOP_WCLASS_HELD) or by a
   package's own class event that hands them to coop_world_held_event. */
#include "engine/model/model_dual_anim.h"
#include "engine/file/shared_file_ref.h"
#include "game/actors/enemy/bob_omb.h"
#include "game/actors/object/push_block.h"
#include "engine/collision/terrain_query_actor.h"
#include "engine/collision/surface_hit.h"

extern daPly_c::MachineState st_walk, st_hold_light, st_hold_heavy, st_swing_player, st_throw;
extern daPly_c::MachineState st_punch_kick, st_swim, st_dive, st_yoshi_power;
extern SharedFileRef *const g_player_anim_files[];

u32 g_coop_held_st[20];
#define HST(i) (g_coop_held_st[i]++)

#define COOP_WH_N 8          /* objects tracked at once */
#define COOP_WH_TRIES 12     /* frames a grab is played again till the object takes it */
#define COOP_WH_NET 30       /* frames a record's heldWid must say otherwise before it is followed */
#define COOP_WH_STILL 8      /* frames a thrown object stays put: landed */
#define COOP_WH_FLY 300      /* frames a thrown object is its thrower's at most */
#define COOP_WH_OFF_NONE 0xffff
#define COOP_WH_LIFT_FRAME 6 /* the lift's frame where retail sets ACTOR_FLAG_CARRIED */
#define COOP_WH_ANIM_CARRY_START 0x2f /* PLAYER_ANIM_CARRY_START, _N_ (0x86), _H_ (0x8e) */
#define COOP_WH_ANIM_N_CARRY_START 0x86
#define COOP_WH_ANIM_H_CARRY_START 0x8e
#define COOP_WH_SWIM_STEP_GRAB 7      /* PLAYER_SWIM_STEP_GRAB: its end writes m_held_obj unchecked */
#define COOP_WH_CARRY_POSE_FILE (0x31 * 4)   /* PLAYER_ANIM_CARRY_POSE * 4 files */
#define COOP_WH_N_CARRY_POSE_FILE (0x89 * 4) /* PLAYER_ANIM_N_CARRY_POSE * 4 */
#define COOP_WH_WARIO 2
#define COOP_WH_BMB_BOOM 4    /* BMB_FUSE_EXPLODE_FRAMES: a Bob-omb's fuse this short is going off */
#define COOP_WH_BMB_RESPAWN 5 /* daBmb_c's STATE_RESPAWN: gone off, back home */
#define COOP_WH_PUSH_END 8    /* frames with no push from our player: its push is over */
#define COOP_WH_HFLAGS (ACTOR_FLAG_CARRIED | ACTOR_FLAG_HELD | ACTOR_FLAG_THROWN | ACTOR_FLAG_DROPPED | \
                        ACTOR_FLAG_SWUNG | ACTOR_FLAG_LET_GO)

enum { COOP_WH_FREE = 0, COOP_WH_HELD = 1, COOP_WH_FLYING = 2 };
struct CoopWhTok {
    u16 wid;      /* COOP_WID_NONE: an empty slot */
    u8 holder;    /* its holder's aid (FLYING: its thrower's) */
    u8 st;        /* COOP_WH_* */
    u16 off;      /* its collider the holder's grab met (COOP_WH_OFF_NONE: not known) */
    u8 tries;     /* plays of the grab left (a puppet's hands) */
    u8 rel;       /* a release to play at the puppet (its how + 1; 0: none) */
    s16 rx, ry, rz; /* where it was let go (units) */
    s16 ang;      /* its holder's angle then */
    u8 still;     /* frames it has not moved (FLYING) */
    u8 boom;      /* 1: its going off sent (a Bob-omb ours) */
    s32 F;        /* our frame of its last change */
};
static struct {
    CoopWhTok t[COOP_WH_N];
    s8 level, lossDue;    /* lossDue: our player lost tok lossWid, let go when it may (1) */
    u16 lossWid;
    u16 seen[4];          /* each member's heldWid as last seen, and for how long */
    u16 seenFor[4];
    u32 grabF[4];         /* (lab) each holder's grab frame here, for the latency */
} s_wh = {{{0}}, -2};

static u8 coop_wh_me(void) { return (u8)(s_w.s.me & 3); }
static CoopWhTok *coop_wh_tok(CoopWid w) {
    int k;
    if (w >= COOP_WID_DIDS)
        return 0;
    for (k = 0; k < COOP_WH_N; k++)
        if (s_wh.t[k].wid == w)
            return &s_wh.t[k];
    return 0;
}
static CoopWhTok *coop_wh_new(CoopWid w) {
    CoopWhTok *t = coop_wh_tok(w), *old = 0;
    int k;
    if (t != 0 || w >= COOP_WID_DIDS)
        return t;
    for (k = 0; k < COOP_WH_N; k++) { /* an empty slot, else the oldest free one, else the oldest flying */
        CoopWhTok *c = &s_wh.t[k];
        if (c->wid == COOP_WID_NONE) {
            old = c;
            break;
        }
        if (c->st != COOP_WH_HELD && (old == 0 || old->st > c->st || (old->st == c->st && c->F - old->F < 0)))
            old = c;
    }
    if (old == 0)
        return 0; /* (all held: one more is not followed) */
    MI_CpuClear8(old, sizeof(*old));
    old->wid = w;
    old->holder = COOP_AID_NONE;
    old->off = COOP_WH_OFF_NONE;
    old->F = s_w.s.F;
    return old;
}
static void coop_wh_level(void) {
    int k;
    for (k = 0; k < COOP_WH_N; k++) {
        MI_CpuClear8(&s_wh.t[k], sizeof(s_wh.t[k]));
        s_wh.t[k].wid = COOP_WID_NONE;
    }
    s_wh.lossDue = 0;
    for (k = 0; k < 4; k++) {
        s_wh.seen[k] = COOP_WID_NONE;
        s_wh.seenFor[k] = 0;
    }
}

/* ---- the puppets' hands (their own code never runs: nothing here changes their state) ---- */
/* start_holding, for a puppet: the object in its hands, and the carry pose
   its hands take (the state and its animation are its owner's truth) */
static void coop_wh_puppet_take(daPly_c *p, dActor_c *a) {
    int file = COOP_WH_CARRY_POSE_FILE;
    int ch = (int)(p->create_param & 3);
    dExtAnm2Model_c *m;
    p->m_held_obj = a;
    a->m_flags &= ~(ACTOR_FLAG_THROWN | ACTOR_FLAG_DROPPED);
    a->m_flags |= ACTOR_FLAG_HELD;
    if (a->m_flags & ACTOR_FLAG_CARRY_HIGH) {
        file = COOP_WH_N_CARRY_POSE_FILE;
        if (ch == COOP_WH_WARIO && a->actor_id_value == PROFILE_BOMBHEI)
            file = COOP_WH_CARRY_POSE_FILE;
    }
    m = p->m_models.m_body_models[p->get_body_model_id(p->create_param & 0xff, 0)];
    if (m != 0 && g_player_anim_files[file + ch] != 0)
        m->set_other_anim((BCAFile *)g_player_anim_files[file + ch]->file_ptr, 0, FX32_ONE, 0);
}
/* a puppet lets go: the flags its holder's release set (THROWN, DROPPED,
   LET_GO, none; all: drop_actor) */
static void coop_wh_puppet_let(daPly_c *p, u32 clear, u32 set) {
    dActor_c *a = p->m_held_obj;
    if (a == 0)
        return;
    a->m_flags &= ~clear;
    a->m_flags |= set;
    p->m_held_obj = 0;
}
#define COOP_WH_LET_THROW  (ACTOR_FLAG_CARRIED | ACTOR_FLAG_HELD), ACTOR_FLAG_THROWN
#define COOP_WH_LET_DROP   (ACTOR_FLAG_CARRIED | ACTOR_FLAG_HELD), ACTOR_FLAG_DROPPED
#define COOP_WH_LET_LETGO  (ACTOR_FLAG_CARRIED | ACTOR_FLAG_HELD | ACTOR_FLAG_SWUNG), ACTOR_FLAG_LET_GO
#define COOP_WH_LET_REL    (ACTOR_FLAG_CARRIED | ACTOR_FLAG_HELD), 0
#define COOP_WH_LET_ALL    COOP_WH_HFLAGS, 0
static const u32 s_wh_let[COOP_WH_HOW_ALL + 1][2] = {
    {COOP_WH_LET_REL}, {COOP_WH_LET_THROW}, {COOP_WH_LET_DROP}, {COOP_WH_LET_LETGO}, {COOP_WH_LET_REL}, {COOP_WH_LET_ALL}};
static void coop_wh_puppet_let_how(daPly_c *p, int how) {
    const u32 *l = s_wh_let[(u32)how <= COOP_WH_HOW_ALL ? how : COOP_WH_HOW_REL];
    coop_wh_puppet_let(p, l[0], l[1]);
}
/* the player (ours or a puppet) that holds a here (0: none) */
static daPly_c *coop_wh_holder_here(const dActor_c *a) {
    int k;
    for (k = 0; k < 4; k++)
        if (g_players[k] != 0 && g_players[k]->m_held_obj == a)
            return g_players[k];
    return 0;
}

/* ---- out: our player's grabs and releases ---- */
static void coop_wh_send(CoopWid w, const u8 *arg) {
    CoopWorldEv e;
    e.type = COOP_WEV_CLASS;
    e.from = 0;
    e.wid = w;
    MI_CpuCopy8(arg, e.arg, 8);
    coop_world_send(&e);
}
/* the collider of a (w) that our player p's grab marked in the last collision
   pass: of those our player met (coop_world_met), the one marked DCC_GRAB by p */
static u16 coop_wh_grab_off(const daPly_c *p, dActor_c *a, CoopWid w) {
    u16 off[8];
    int k, n = coop_world_met(w, off, 8);
    for (k = 0; k < n; k++) {
        const dCc_c *cc;
        if (off[k] >= 0x800 || (off[k] & 3))
            continue;
        cc = (const dCc_c *)((u8 *)a + off[k]);
        if ((cc->hit_flags & DCC_GRAB) && cc->other_owner == p->unique_id)
            return off[k];
    }
    return COOP_WH_OFF_NONE;
}
static void coop_wh_send_grab(CoopWid w, u8 holder, int ruling, u16 off) {
    u8 arg[8];
    MI_CpuClear8(arg, sizeof(arg));
    arg[0] = COOP_WH_GRAB;
    arg[1] = holder;
    arg[2] = (u8)(ruling ? 1 : 0);
    coop_w_put16(arg + 3, off);
    coop_wh_send(w, arg);
}
/* code, then where a is (x, y, z in units), then b */
static void coop_wh_send_at(const dActor_c *a, CoopWid w, u8 code, u8 b) {
    u8 arg[8];
    arg[0] = code;
    coop_w_put16(arg + 1, (u32)(a->m_pos.x >> 12));
    coop_w_put16(arg + 3, (u32)(a->m_pos.y >> 12));
    coop_w_put16(arg + 5, (u32)(a->m_pos.z >> 12));
    arg[7] = b;
    coop_wh_send(w, arg);
}
static void coop_wh_send_rel(const dActor_c *a, CoopWid w, int how, s16 ang) {
    coop_wh_send_at(a, w, (u8)(COOP_WH_REL | how), (u8)((u16)ang >> 8));
}
/* our player took a (its try_grab said yes): ours, out to the others */
static void coop_wh_grabbed(const daPly_c *p, dActor_c *a) {
    CoopWid w = coop_world_wid(a);
    CoopWhTok *t;
    u16 off;
    if (!s_w.on || w == COOP_WID_NONE)
        return;
    off = coop_wh_grab_off(p, a, w);
    if (off == COOP_WH_OFF_NONE)
        HST(13);
    t = coop_wh_new(w);
    if (t != 0) {
        t->holder = coop_wh_me();
        t->st = COOP_WH_HELD;
        if (off != COOP_WH_OFF_NONE)
            t->off = off;
        t->rel = 0;
        t->tries = 0;
        t->F = s_w.s.F;
    }
    coop_world_claim(w); /* (first: at the authority, a ruling for the other then hands it on after it) */
    coop_wh_send_grab(w, coop_wh_me(), 0, off);
    HST(0);
}
/* our player let a go (how: COOP_WH_HOW_*) */
static void coop_wh_released(const daPly_c *p, dActor_c *a, int how) {
    CoopWid w = coop_world_wid(a);
    CoopWhTok *t;
    if (!s_w.on || w == COOP_WID_NONE)
        return;
    t = coop_wh_tok(w);
    if (t != 0 && how != COOP_WH_HOW_LOST) {
        t->holder = coop_wh_me();
        t->st = (how == COOP_WH_HOW_THROW || how == COOP_WH_HOW_DROP) ? COOP_WH_FLYING : COOP_WH_FREE;
        t->still = 0;
        t->rel = 0;
        t->F = s_w.s.F;
    }
    coop_wh_send_rel(a, w, how, p->m_angle.y);
    HST(1);
}
/* may our player take a? not when the token says another player holds it */
static int coop_wh_may_grab(const dActor_c *a) {
    const CoopWhTok *t = coop_wh_tok(coop_world_wid(a));
    if (t == 0 || t->st != COOP_WH_HELD || t->holder == coop_wh_me() || t->holder >= 4 || !coop_w_has(t->holder))
        return 1;
    HST(14);
    return 0;
}
/* our player lost a to another's grab (the authority's ruling): let go
   now, as drop_actor would but with no put-down, unless its state's end
   still writes to it (a swim grab's): then at the next frame it may */
static void coop_wh_lose_now(void) {
    daPly_c *p = g_players[0];
    dActor_c *a = coop_world_find(s_wh.lossWid);
    s_wh.lossDue = 0;
    if (p == 0 || a == 0 || p->m_held_obj != a)
        return;
    a->m_flags &= ~COOP_WH_HFLAGS;
    p->m_held_obj = 0; /* (its hold state's code sees it gone: st_walk, as when an object drops itself) */
    coop_wh_released(p, a, COOP_WH_HOW_LOST);
    HST(7);
}
static void coop_wh_lose(CoopWid w) {
    s_wh.lossWid = w;
    s_wh.lossDue = 1;
    if (!(g_players[0] != 0 && g_players[0]->m_state == &st_swim && g_players[0]->m_state_step == COOP_WH_SWIM_STEP_GRAB))
        coop_wh_lose_now();
}

/* ---- a Bob-omb going off ---- */
/* ours (we hold it, or threw it): once its fuse is in its last frames, where it is, out */
static void coop_wh_boom_out(CoopWhTok *t, const daBmb_c *b) {
    if (b->m_fuse == 0 || b->m_fuse > COOP_WH_BMB_BOOM || b->m_state == COOP_WH_BMB_RESPAWN) {
        t->boom = 0;
        return;
    }
    if (t->boom)
        return;
    t->boom = 1;
    coop_wh_send_at(b, t->wid, COOP_WH_BOOM, 0);
    HST(16);
}
/* another's: ours goes off there now (its fuse's last frames, as its own
   landing or hands would have it), unless it is gone off or going off */
static void coop_wh_boom_in(dActor_c *a, const CoopWorldEv *e) {
    daBmb_c *b = (daBmb_c *)a;
    daPly_c *q;
    if (a->actor_id_value != PROFILE_BOMBHEI || b->m_state == COOP_WH_BMB_RESPAWN ||
        (b->m_fuse != 0 && b->m_fuse <= COOP_WH_BMB_BOOM))
        return;
    q = coop_wh_holder_here(a);
    if (q != 0 && q == g_players[0])
        return; /* (in our player's hands: our fuse decides) */
    if (q == 0) { /* (in no hands here: where it went off, still) */
        a->m_pos.x = a->m_prev_pos.x = (s32)(s16)coop_w_get16(e->arg + 1) << 12;
        a->m_pos.y = a->m_prev_pos.y = (s32)(s16)coop_w_get16(e->arg + 3) << 12;
        a->m_pos.z = a->m_prev_pos.z = (s32)(s16)coop_w_get16(e->arg + 5) << 12;
        a->m_horz_speed = 0;
    }
    b->m_fuse = COOP_WH_BMB_BOOM; /* (daBmb_c::light_fuse) */
    a->m_flags &= ~ACTOR_MFLAG_CLIP_BEHAVIOR;
    HST(17);
}

/* ---- a push block ---- */
/* its model and its collider where it is now (a block moved by a snapshot or a push's end) */
static void coop_wh_block_moved(dActor_c *a) {
    daObjPushblock_c *b = (daObjPushblock_c *)a;
    b->update_model_pos_and_rot_y();
    b->update_clsn_pos_and_rot();
}
/* our player pushes a: ours while it does (claimed: its snapshots go out) */
static void coop_wh_pushed(dActor_c *a) {
    CoopWid w = coop_world_wid(a);
    CoopWhTok *t;
    if (w == COOP_WID_NONE)
        return;
    t = coop_wh_new(w);
    if (t == 0)
        return;
    if (t->st != COOP_WH_HELD || t->holder != coop_wh_me()) {
        t->holder = coop_wh_me();
        t->st = COOP_WH_HELD;
        t->rel = 0;
        t->off = COOP_WH_OFF_NONE;
        coop_world_claim(w);
    }
    t->F = s_w.s.F;
}
/* another's push over: its last place (not while ours pushes it) */
static void coop_wh_pushed_in(dActor_c *a, const CoopWorldEv *e) {
    const CoopWhTok *t = coop_wh_tok(e->wid);
    if (a->actor_id_value != PROFILE_PUSHBLOCK || (t != 0 && t->st == COOP_WH_HELD && t->holder == coop_wh_me()))
        return;
    a->m_pos.x = a->m_prev_pos.x = (s32)(s16)coop_w_get16(e->arg + 1) << 12;
    a->m_pos.y = a->m_prev_pos.y = (s32)(s16)coop_w_get16(e->arg + 3) << 12;
    a->m_pos.z = a->m_prev_pos.z = (s32)(s16)coop_w_get16(e->arg + 5) << 12;
    coop_wh_block_moved(a);
    HST(19);
}
/* its snapshot: toward its pusher's place (not while ours pushes it), its model and collider with it */
static void coop_wh_take_block(dActor_c *a, const u8 *d, s32 age) {
    const CoopWhTok *t = coop_wh_tok(coop_world_wid(a));
    if (t != 0 && t->st == COOP_WH_HELD && t->holder == coop_wh_me())
        return;
    coop_world_take_pos(a, d, age);
    coop_wh_block_moved(a);
}
/* TerrainContactEvent::notify_wall_pushed (mods/terrain_actor.cpp branches here): retail's,
   then a push block our player pushes is ours */
static int coop_wh_wall_pushed(dBgCh_Actr *clsn, dActor_c *other) {
    if (clsn->is_on_wall()) {
        dBgPi *hit = clsn->get_wall_result();
        if (hit->get_clsn_id() != (u32)-1) {
            dActor_c *owner = (dActor_c *)dActor_c::find_with_id(hit->get_clsn_id());
            if (owner != 0) {
                owner->on_pushed(*other);
                if (s_w.on && owner->actor_id_value == PROFILE_PUSHBLOCK && other == g_players[0])
                    coop_wh_pushed(owner);
                return 1;
            }
        }
    }
    return 0;
}

/* ---- in: the others' grabs and releases ---- */
extern "C" int coop_world_held_event(dActor_c *a, const CoopWorldEv *e) {
    u8 code = e->arg[0], me = coop_wh_me(), from = e->from;
    CoopWid w = e->wid;
    CoopWhTok *t;
    if (e->type != COOP_WEV_CLASS || code < COOP_WH_GRAB || w >= COOP_WID_DIDS)
        return 0;
    if (!s_w.on)
        return 1;
    if (code == COOP_WH_BOOM) {
        coop_wh_boom_in(a, e);
        return 1;
    }
    if (code == COOP_WH_PUSHED) {
        coop_wh_pushed_in(a, e);
        return 1;
    }
    if (code < COOP_WH_REL) { /* a grab (code COOP_WH_GRAB) */
        u8 holder = e->arg[2] & 1 ? e->arg[1] : from;
        u16 off = (u16)coop_w_get16(e->arg + 3);
        HST(2);
        if (holder >= 4 || !coop_w_has(holder))
            return 1;
        t = coop_wh_new(w);
        if (t == 0)
            return 1;
        if (!(e->arg[2] & 1) && t->st == COOP_WH_HELD && t->holder != holder && t->holder < 4 && coop_w_has(t->holder)) {
            /* two grabs at once: the authority's to settle (the first it knew holds) */
            if (coop_world_am_authority()) {
                coop_wh_send_grab(w, t->holder, 1, t->off);
                coop_world_give(w, t->holder);
                HST(6);
            }
            return 1; /* (the others: the one they knew first, till the ruling) */
        }
        if (t->holder != holder || t->st != COOP_WH_HELD) {
            t->F = s_w.s.F;
            s_wh.grabF[holder] = (u32)s_w.s.F;
        }
        t->holder = holder;
        t->st = COOP_WH_HELD;
        t->rel = 0;
        if (off != COOP_WH_OFF_NONE)
            t->off = off;
        t->tries = COOP_WH_TRIES;
        if (holder != me && g_players[0] != 0 && g_players[0]->m_held_obj == a)
            coop_wh_lose(w); /* (the ruling went the other's way: ours lets go) */
        return 1;
    }
    /* a release (code COOP_WH_REL | how) */
    HST(3);
    t = coop_wh_tok(w);
    if (t == 0 || t->holder != from || t->st != COOP_WH_HELD) {
        daPly_c *q = coop_world_player(from);
        if ((code & 7) != COOP_WH_HOW_LOST && q != 0 && q != g_players[0] && q->m_held_obj == a)
            coop_wh_puppet_let_how(q, code & 7); /* (a token we did not follow: its hands let go anyway) */
        return 1; /* (a loser's: the ruling says who holds it; or old news) */
    }
    if ((code & 7) == COOP_WH_HOW_LOST)
        return 1;
    t->st = ((code & 7) == COOP_WH_HOW_THROW || (code & 7) == COOP_WH_HOW_DROP) ? COOP_WH_FLYING : COOP_WH_FREE;
    t->rel = (u8)((code & 7) + 1);
    t->rx = (s16)coop_w_get16(e->arg + 1);
    t->ry = (s16)coop_w_get16(e->arg + 3);
    t->rz = (s16)coop_w_get16(e->arg + 5);
    t->ang = (s16)(e->arg[7] << 8);
    t->still = 0;
    t->F = s_w.s.F;
    return 1;
}
static void coop_wh_class_event(dActor_c *a, const CoopWorldEv *e) { coop_world_held_event(a, e); }

/* ---- each frame ---- */
/* the whole level's tokens, each frame (coop_world_pkg_frame, classes.inc):
   the flights' ends, our Bob-ombs going off, the records' heldWid */
static void coop_wh_frame(void) {
    int k, me = coop_wh_me();
    if (!s_w.on) {
        s_wh.level = -2; /* (the next session's first frame starts afresh) */
        return;
    }
    if (s_wh.level != s_w.s.level) {
        s_wh.level = s_w.s.level;
        coop_wh_level();
    }
    if (s_wh.lossDue && !(g_players[0] != 0 && g_players[0]->m_state == &st_swim &&
                          g_players[0]->m_state_step == COOP_WH_SWIM_STEP_GRAB))
        coop_wh_lose_now();
    for (k = 0; k < COOP_WH_N; k++) {
        CoopWhTok *t = &s_wh.t[k];
        dActor_c *a;
        if (t->wid == COOP_WID_NONE)
            continue;
        a = coop_world_find(t->wid);
        if (a == 0 || a->should_be_killed) {
            if (t->st != COOP_WH_HELD || s_w.s.F - t->F > COOP_WH_FLY) {
                t->wid = COOP_WID_NONE; /* (gone: broken, exploded, eaten) */
                continue;
            }
            continue;
        }
        if (a->actor_id_value == PROFILE_BOMBHEI && t->holder == me)
            coop_wh_boom_out(t, (const daBmb_c *)a);
        if (a->actor_id_value == PROFILE_PUSHBLOCK) {
            if (t->st == COOP_WH_HELD && t->holder == me && s_w.s.F - t->F > COOP_WH_PUSH_END) {
                t->st = COOP_WH_FREE; /* (our push is over: where it stopped, out) */
                coop_wh_send_at(a, t->wid, COOP_WH_PUSHED, 0);
                HST(18);
            }
            continue; /* (no hands, no flight) */
        }
        if (t->st == COOP_WH_HELD && t->holder < 4 && !coop_w_has(t->holder)) {
            daPly_c *q = coop_wh_holder_here(a);
            if (q != 0 && q != g_players[0])
                coop_wh_puppet_let(q, COOP_WH_LET_DROP); /* (its holder left: it falls) */
            t->st = COOP_WH_FREE;
        }
        if (t->st == COOP_WH_FLYING) {
            s32 d = coop_w_abs(a->m_pos.x - a->m_prev_pos.x) + coop_w_abs(a->m_pos.y - a->m_prev_pos.y) +
                    coop_w_abs(a->m_pos.z - a->m_prev_pos.z);
            t->still = d < (2 << 12) ? (u8)(t->still + 1) : 0;
            if (t->rel == 0 && (t->still >= COOP_WH_STILL || s_w.s.F - t->F > COOP_WH_FLY)) {
                t->st = COOP_WH_FREE; /* landed: anyone's again */
                HST(15);
            }
        }
    }
    /* the slow net: what each member's record says its player holds */
    for (k = 0; k < 4; k++) {
        CoopWid hw;
        CoopWhTok *t;
        if (k == me || !coop_w_has(k) || !((s_w.chOk >> k) & 1)) { /* (no block of its own yet: its heldWid is not one) */
            s_wh.seen[k] = COOP_WID_NONE;
            s_wh.seenFor[k] = 0;
            continue;
        }
        hw = s_w.pup[k].heldWid;
        if (hw != s_wh.seen[k]) {
            s_wh.seen[k] = hw;
            s_wh.seenFor[k] = 0;
        } else if (s_wh.seenFor[k] < 0xffff) {
            s_wh.seenFor[k]++;
        }
        if (s_wh.seenFor[k] != COOP_WH_NET)
            continue;
        if (hw < COOP_WID_DIDS) { /* it holds hw for a second now */
            t = coop_wh_new(hw);
            if (t != 0 && !(t->st == COOP_WH_HELD && t->holder == k) &&
                !(g_players[0] != 0 && g_players[0]->m_held_obj == coop_world_find(hw) && coop_world_find(hw) != 0)) {
                t->holder = (u8)k;
                t->st = COOP_WH_HELD;
                t->rel = 0;
                t->tries = COOP_WH_TRIES;
                t->F = s_w.s.F;
                HST(8);
            }
        }
        { /* and holds nothing else: what the token gave it is let go */
            int j;
            for (j = 0; j < COOP_WH_N; j++) {
                CoopWhTok *u = &s_wh.t[j];
                if (u->wid != COOP_WID_NONE && u->wid != hw && u->st == COOP_WH_HELD && u->holder == k) {
                    dActor_c *a = coop_world_find(u->wid);
                    daPly_c *q = coop_world_player(k);
                    if (a != 0 && q != 0 && q != g_players[0] && q->m_held_obj == a)
                        coop_wh_puppet_let(q, COOP_WH_LET_DROP);
                    u->st = COOP_WH_FREE;
                    u->F = s_w.s.F;
                    HST(8);
                }
            }
        }
    }
}
/* coop_puppet_behavior (actor_fixes.inc), each puppet each frame, its truth
   put on it: what its token says it holds, in its hands */
extern "C" void coop_world_held_puppet(daPly_c *p) {
    int k, aid;
    if (!s_w.on || p == 0 || p == g_players[0])
        return;
    aid = coop_world_aid_of(p);
    if (aid < 0)
        return;
    for (k = 0; k < COOP_WH_N; k++) {
        CoopWhTok *t = &s_wh.t[k];
        dActor_c *a;
        daPly_c *q;
        if (t->wid == COOP_WID_NONE || t->holder != aid)
            continue;
        a = coop_world_find(t->wid);
        if (a == 0 || a->should_be_killed)
            continue;
        if (t->rel != 0) { /* its release, from where and toward where its holder let go */
            int how = t->rel - 1;
            t->rel = 0;
            if (p->m_held_obj == a) {
                a->m_pos.x = a->m_prev_pos.x = (s32)t->rx << 12;
                a->m_pos.y = a->m_prev_pos.y = (s32)t->ry << 12;
                a->m_pos.z = a->m_prev_pos.z = (s32)t->rz << 12;
                a->m_angle.y = a->m_prev_angle.y = t->ang;
                p->m_angle.y = p->m_prev_angle.y = t->ang; /* (what the object reads of its carrier now) */
                coop_wh_puppet_let_how(p, how);
                HST(12);
            }
            continue;
        }
        if (t->st != COOP_WH_HELD)
            continue;
        if (p->m_held_obj == a) { /* in its hands: carried once the lift is past (retail: its frame 6) */
            u32 an = p->m_char_file_base >> 2;
            dExtAnm2Model_c *m = p->m_models.m_body_models[p->get_body_model_id(p->create_param & 0xff, 0)];
            u32 fr = m != 0 ? ((u32)m->curr_frame << 4) >> 16 : COOP_WH_LIFT_FRAME;
            if (!((an == COOP_WH_ANIM_CARRY_START || an == COOP_WH_ANIM_N_CARRY_START || an == COOP_WH_ANIM_H_CARRY_START) &&
                  fr < COOP_WH_LIFT_FRAME))
                a->m_flags |= ACTOR_FLAG_CARRIED;
            continue;
        }
        q = coop_wh_holder_here(a);
        if (q == g_players[0])
            continue; /* (ours too: two grabs at once, the ruling to come) */
        if (q != 0)
            coop_wh_puppet_let(q, COOP_WH_LET_ALL); /* (in another puppet's hands here: the token moved) */
        if (p->m_held_obj != 0)
            coop_wh_puppet_let(p, COOP_WH_LET_DROP); /* (something older there: its release lost) */
        if (t->tries == 0)
            continue;
        t->tries--;
        if (t->off == COOP_WH_OFF_NONE || !coop_world_replay_hit(t->wid, t->off, DCC_GRAB, (u8)aid))
            HST(13);
        else
            HST(5);
    }
}

/* the snapshot of a held class: none while in a player's hands (the hands
   say where), and only its thrower's while it flies */
static void coop_wh_take_pos(dActor_c *a, const u8 *d, s32 age) {
    CoopWid w = coop_world_wid(a);
    const CoopWhTok *t = coop_wh_tok(w);
    if (a->m_flags & (ACTOR_FLAG_HELD | ACTOR_FLAG_CARRIED))
        return;
    if (t != 0 && (t->st == COOP_WH_HELD || t->rel != 0 ||
                   (t->st == COOP_WH_FLYING && coop_world_owner(w) != t->holder)))
        return;
    coop_world_take_pos(a, d, age);
}
extern "C" int coop_world_held_by(CoopWid w) {
    const CoopWhTok *t = coop_wh_tok(w);
    return t != 0 && t->st == COOP_WH_HELD ? t->holder : -1;
}
extern "C" int coop_world_held_pinned(CoopWid w) {
    const CoopWhTok *t = coop_wh_tok(w);
    return t != 0 && t->st != COOP_WH_FREE ? t->holder : -1;
}

/* ---- the player's own (mods/player_states.cpp branches to the ARM entries at the end) ---- */
/* daPly_c::try_grab: ours as retail (refused if another player holds it),
   a puppet's only for its token */
static int coop_wh_try_grab(daPly_c *p, dActor_c *a) {
    if (coop_world_is_puppet(p)) {
        const CoopWhTok *t = coop_wh_tok(coop_world_wid(a));
        u32 d;
        if (t == 0 || t->st != COOP_WH_HELD || (int)t->holder != coop_world_aid_of(p) || !(a->m_flags & ACTOR_FLAG_GRABBABLE))
            return 0;
        if (p->m_held_obj != 0 && p->m_held_obj != a)
            coop_wh_puppet_let(p, COOP_WH_LET_DROP);
        coop_wh_puppet_take(p, a);
        HST(4);
        d = (u32)s_w.s.F - s_wh.grabF[t->holder & 3];
        g_coop_held_st[9] += d;
        if (d > g_coop_held_st[11])
            g_coop_held_st[11] = d;
        return 1;
    }
    if (p->m_held_obj != 0 || (a->m_flags & ACTOR_FLAG_GRABBABLE) == 0)
        return 0;
    if (s_w.on && !coop_wh_may_grab(a))
        return 0;
    if ((p->m_state == &st_punch_kick && p->m_punch_kick_step != 2) || p->m_state == &st_swim ||
        (a->actor_id_value != PROFILE_BOMBKING && a->actor_id_value != PROFILE_HOLHEI && p->m_state == &st_dive)) {
        p->start_holding(a);
        coop_wh_grabbed(p, a);
        return 1;
    }
    return 0;
}
/* the releases: retail's flags on the object (and a held player thrown,
   in retail's order: thrownBy 1 before the flags, 2 after), then out (ours) */
static int coop_wh_rel(daPly_c *p, u32 clear, u32 set, int how, int thrownBy) {
    dActor_c *a = p->m_held_obj;
    if (a == 0)
        return 0;
    if (coop_world_is_puppet(p)) { /* (the world let it go here: flags only, its owner decides its state) */
        coop_wh_puppet_let(p, clear, set);
        return 1;
    }
    if (thrownBy == 1 && a->actor_id_value == PROFILE_PLAYER)
        ((daPly_c *)a)->be_thrown(FX32_CONST(16), FX32_CONST(16), p->m_angle.y);
    a->m_flags &= ~clear;
    a->m_flags |= set;
    if (thrownBy == 2 && a->actor_id_value == PROFILE_PLAYER)
        ((daPly_c *)a)->be_thrown(FX32_CONST(48), FX32_CONST(16), p->m_angle.y);
    p->m_held_obj = 0;
    coop_wh_released(p, a, how);
    return 1;
}
/* daPly_c::drop_actor: let go of what it holds (a not throwable one put
   down by st_throw), else spit what is in its mouth */
static int coop_wh_drop_actor(daPly_c *p) {
    dActor_c *a = p->m_held_obj;
    if (a != 0) {
        if (coop_world_is_puppet(p))
            return coop_wh_rel(p, COOP_WH_LET_ALL, COOP_WH_HOW_ALL, 0);
        if (!(a->m_flags & ACTOR_FLAG_NOT_THROWABLE)) {
            coop_wh_rel(p, COOP_WH_LET_ALL, COOP_WH_HOW_ALL, 0);
            if (p->m_state == &st_hold_light || p->m_state == &st_hold_heavy || p->m_state == &st_swing_player)
                p->change_state(st_walk);
        } else {
            p->change_state(st_throw);
        }
        return 1;
    }
    if (p->m_obj_in_mouth == 0)
        return 0;
    if (!coop_world_is_puppet(p)) /* (a puppet's: its owner's console spits it) */
        p->change_state(st_yoshi_power);
    return 1;
}
/* the entries: ARM, so that mods/player_states.cpp's b reaches them */
#pragma thumb off
extern "C" int coop_ply_try_grab(daPly_c *p, dActor_c *a) { return coop_wh_try_grab(p, a); }
extern "C" int coop_ply_throw_held(daPly_c *p) { return coop_wh_rel(p, COOP_WH_LET_THROW, COOP_WH_HOW_THROW, 2); }
extern "C" int coop_ply_drop_held(daPly_c *p) { return coop_wh_rel(p, COOP_WH_LET_DROP, COOP_WH_HOW_DROP, 1); }
extern "C" int coop_ply_let_go(daPly_c *p) { return coop_wh_rel(p, COOP_WH_LET_LETGO, COOP_WH_HOW_LETGO, 0); }
extern "C" int coop_ply_release_held(daPly_c *p) { return coop_wh_rel(p, COOP_WH_LET_REL, COOP_WH_HOW_REL, 1); }
extern "C" int coop_ply_drop_actor(daPly_c *p) { return coop_wh_drop_actor(p); }
extern "C" int coop_wall_pushed(dBgCh_Actr *clsn, dActor_c *other) { return coop_wh_wall_pushed(clsn, other); }
#pragma thumb on
