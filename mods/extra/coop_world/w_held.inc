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
   token that says otherwise for a second is put right. Its token has no
   grab to play (a newcomer's: the grab went out before it came): the
   puppet takes it by its class's grab collider (s_wh_grab_cc), where it is.

   A holder that leaves (the session, or the level: a death's too) holding
   it, or with its release taken here but not played yet (taken the frame
   its puppet is parked), lets go here: its puppet, parked under the level,
   drops it, and a baby penguin's held state ends with it. The last other
   one gone ends the session here: its first frame without one still does
   that, in the level we stayed in. Not in a session's first two seconds:
   its members come in at their first record, one not in yet is not gone (a
   start over, 4J: Luigi's copy fell out of Mario's hands for 1.1 s).

   A Bob-omb its holder (or thrower) has going off: where, out
   (COOP_WH_BOOM); every other console's goes off there, its own fuse's
   last frames (the blast's collider, then explode()).

   A puppet on a shell (its truth's state st_shell): the shell here under it,
   as on its own console (the nearest idle one a player rides, at its ride's
   start: a spawned shell, a brick block's or a Koopa's, is each console's own,
   no id), ridden by the puppet: it follows it and puffs out when its truth
   gets off (daShl_c::st_ridden_main), as there.

   A thrown crate, sign or held shell (no snapshots: each console's copy
   flies on its own, and a wall's bounce makes the small odds big) lies
   where its thrower's came to rest: that goes out as it lands
   (COOP_WH_LAND), and the others' copy is put there once it lies still. A
   crate's break is no death (daObjBlockS_c::kill: STATE_BROKEN, back home,
   again there later): one followed here (a token) that breaks out of any
   hands goes out (COOP_WH_LAND, broken), and every copy breaks.

   A push block is its pusher's while pushed (our player's wall push,
   TerrainContactEvent::notify_wall_pushed: ours, its snapshots), and its
   last place goes out once the push is over (COOP_WH_PUSHED): a level
   package in each of its two levels (coop_world/w_push.inc), only the wall
   our player pushed is here (s_wh.pushed).

   The events are COOP_WEV_CLASS ones (arg[0] its code, 0xf0..0xff: the
   token's), played by the class line's event (COOP_WCLASS_HELD) or by a
   package's own class event that hands them to coop_world_held_event.

   The players' side is in mods/player_states.cpp (retail's grab and release
   functions, a puppet's hands: coop_world_held_let, _hands, _carry) and
   mods/terrain_actor.cpp (the wall push), in Thumb in retail's own room. */
#include "game/actors/enemy/bob_omb.h"
#include "game/actors/object/push_block.h"
#include "game/actors/item/koopa_shell.h"
#include "game/actors/object/crate.h"
#include "game/actors/npc/baby_penguin.h"
#include "game/actors/object/sign_post.h"

extern daPly_c::MachineState st_swim, st_shell;
extern "C" char s_shell_idle_state[], s_shell_ridden_state[]; /* (koopa_shell.cpp's ShlState records) */

u16 g_coop_held_st[24]; /* (lab) */
#define HST(i) (g_coop_held_st[i]++)

#define COOP_WH_N 8          /* objects tracked at once */
#define COOP_WH_TRIES 12     /* frames a grab is played again till the object takes it */
#define COOP_WH_NET 30       /* frames a record's heldWid must say otherwise before it is followed */
#define COOP_WH_STILL 8      /* frames a thrown object stays put: landed */
#define COOP_WH_FLY 300      /* frames a thrown object is its thrower's at most */
#define COOP_WH_LEDGE (64 << 12) /* a copy this far under its decider's snapshot: off a ledge it stands on */
#define COOP_WH_STAND (-(8 << 12)) /* a walker's speed y on level ground, pressed on its floor (daPgBby_c::update_floor_and_walls) */
/* (times are frames gone by, unsigned: (u32)(s_w.s.F - then). A member's arrival puts F back to 0
   (coop_sync_reset), and a time taken before it is then long past, not ahead) */
#define COOP_WH_OFF_NONE 0xffff
#define COOP_WH_SWIM_STEP_GRAB 7      /* PLAYER_SWIM_STEP_GRAB: its end writes m_held_obj unchecked */
#define COOP_WH_BMB_BOOM 4    /* BMB_FUSE_EXPLODE_FRAMES: a Bob-omb's fuse this short is going off */
#define COOP_WH_BMB_HOP 2     /* daBmb_c's STATE_NOTICE_HOP: it saw a player */
#define COOP_WH_BMB_RESPAWN 5 /* daBmb_c's STATE_RESPAWN: gone off, back home */
#define COOP_WH_BMB_BASE 0x10000000 /* bob_omb.cpp's BMB_FLAGS_BASE: off in begin_respawn, on again in state5 */
#define COOP_WH_PG_KEEP 0     /* daPgBby_c's STATE_KEEP_DISTANCE */
#define COOP_WH_PG_VOID (-(6144 << 12)) /* daPgBby_c::check_respawn's line: a baby penguin under it fell off the level */
#define COOP_WH_PUSH_END 8    /* frames with no push from our player: its push is over */
#define COOP_WH_RIDE_NEAR (300 << 12) /* a shell this near a puppet whose ride starts: the one it got on */
#define COOP_WH_RIDE_LOOK 30  /* frames from a puppet's ride's start a shell is looked for */
#define COOP_WH_HFLAGS (ACTOR_FLAG_CARRIED | ACTOR_FLAG_HELD | ACTOR_FLAG_THROWN | ACTOR_FLAG_DROPPED | \
                        ACTOR_FLAG_SWUNG | ACTOR_FLAG_LET_GO)

enum { COOP_WH_FREE = 0, COOP_WH_HELD = 1, COOP_WH_FLYING = 2 };
#define COOP_WH_BATTA 0x80 /* (cst) a crazed crate's token: none of a crate's states */
void death_table_set_bit(int id); /* (stage_scene.cpp: retail's, the current level's death row) */
struct CoopWhTok {
    u16 wid;      /* COOP_WID_NONE: an empty slot */
    u8 holder;    /* its holder's aid (FLYING: its thrower's) */
    u8 st;        /* COOP_WH_* */
    u16 off;      /* its collider the holder's grab met (COOP_WH_OFF_NONE: not known) */
    u8 tries;     /* plays of the grab left (a puppet's hands) */
    u8 rel;       /* a release to play at the puppet (its how + 1; 0: none) */
    u8 at[6];     /* where it was let go (x, y, z units, as the event says) */
    s16 ang;      /* its holder's angle then */
    u8 still;     /* frames it has not moved (FLYING) */
    u8 boom;      /* 1: its going off sent (ours) or come (another's) */
    u8 cst;       /* a crate's state last frame (0xff: not seen yet; COOP_WH_BATTA: a crazed crate's token) */
    u8 land;      /* 1: its thrower's landing place come (at), ours put there once it lies still */
    s32 F;        /* our frame of its last change */
};
static struct {
    CoopWhTok t[COOP_WH_N];
    s8 level, lossDue;    /* lossDue: our player lost tok lossWid, let go when it may (1) */
    u16 lossWid;
    u16 seen[4];          /* each member's heldWid as last seen, and for how long */
    u16 seenFor[4];
    u16 pushed;           /* the wall our player pushed in the last frame (coop_world_held_pushed): w_push.inc's */
    u32 rideUid[4];       /* each member's puppet's shell here (its unique_id, 0: none) */
    u8 rideLook[4];       /* its ride: 0xff none; else the frames left to look for its shell, from its start */
} s_wh = {{{0}}, -2};

static u8 coop_wh_me(void) { return (u8)(s_w.s.me & 3); }
/* (G5 29/12, x162 and x39) what the token follows: a level object (its death table id) or one born in play (B's,
   dyn.inc: the Bob-omb an ENEMY_CREATE or a block drops, the King's, w_b2.inc). The token came first (25/12), for
   the level's alone: a born Bob-omb in its holder's hands stayed where it was taken at the others', their puppet's
   hands empty, its grab refused there (BoB 1 2J, x145h's bob1: the King's on the ground by Mario's copy at Luigi's
   1.6 s; BoB 4 4J, BOT-NAV's l69s4 bob.4-4p-0-075525: at Mario's alone in his hands 3.0 s, an ENEMY_CREATE 1 011
   away, x162). One compare: coop_world_wid gives no wid between a level object's (0-511) and a born one's
   (0x8000-0xbfff), and COOP_WID_NONE is past them (COOP_W_SHARED's two cost 80 bytes at these four sites) */
#define COOP_WH_WID(w) ((u32)(w) < COOP_WID_DYN + 0x4000)
static CoopWhTok *coop_wh_tok(CoopWid w) {
    int k;
    if (!COOP_WH_WID(w))
        return 0;
    for (k = 0; k < COOP_WH_N; k++)
        if (s_wh.t[k].wid == w)
            return &s_wh.t[k];
    return 0;
}
static CoopWhTok *coop_wh_new(CoopWid w) {
    CoopWhTok *t = coop_wh_tok(w), *old = 0;
    int k;
    if (t != 0 || !COOP_WH_WID(w))
        return t;
    for (k = 0; k < COOP_WH_N; k++) { /* an empty slot, else the oldest free one, else the oldest flying */
        CoopWhTok *c = &s_wh.t[k];
        if (c->wid == COOP_WID_NONE) {
            old = c;
            break;
        }
        if (c->st != COOP_WH_HELD && (old == 0 || old->st > c->st ||
                                      (old->st == c->st && (u32)(s_w.s.F - c->F) > (u32)(s_w.s.F - old->F))))
            old = c;
    }
    if (old == 0)
        return 0; /* (all held: one more is not followed) */
    MI_CpuClear8(old, sizeof(*old));
    old->wid = w;
    old->holder = COOP_AID_NONE;
    old->off = COOP_WH_OFF_NONE;
    old->F = s_w.s.F;
    old->cst = 0xff;
    return old;
}
static void coop_wh_level(void) {
    MI_CpuFill8(s_wh.t, 0xff, sizeof(s_wh.t)); /* (each slot empty: wid COOP_WID_NONE; coop_wh_new clears the rest) */
    MI_CpuFill8(s_wh.seen, 0xff, sizeof(s_wh.seen));
    MI_CpuClear8(s_wh.seenFor, sizeof(s_wh.seenFor));
    s_wh.lossDue = 0;
    s_wh.pushed = COOP_WID_NONE; /* (another level's wall) */
    MI_CpuClear8(s_wh.rideUid, sizeof(s_wh.rideUid)); /* (the puppets are new: no shell, drawn at 0) */
    MI_CpuFill8(s_wh.rideLook, 0xff, sizeof(s_wh.rideLook));
}
/* a still where d says (x, y, z units) */
static void coop_wh_put_at(dActor_c *a, const u8 *d) {
    a->m_pos.x = a->m_prev_pos.x = (s32)(s16)coop_w_get16(d + 0) << 12;
    a->m_pos.y = a->m_prev_pos.y = (s32)(s16)coop_w_get16(d + 2) << 12;
    a->m_pos.z = a->m_prev_pos.z = (s32)(s16)coop_w_get16(d + 4) << 12;
}
/* our player in a swim grab (its end writes m_held_obj unchecked: a loss waits for it) */
static int coop_wh_swim_grab(void) {
    return g_players[0] != 0 && g_players[0]->m_state == &st_swim && g_players[0]->m_state_step == COOP_WH_SWIM_STEP_GRAB;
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
/* code, then where a is (x, y, z in units, the nearest), then b */
static void coop_wh_send_at(const dActor_c *a, CoopWid w, u8 code, u8 b) {
    u8 arg[8];
    arg[0] = code;
    coop_w_put16(arg + 1, (u32)((a->m_pos.x + 0x800) >> 12));
    coop_w_put16(arg + 3, (u32)((a->m_pos.y + 0x800) >> 12));
    coop_w_put16(arg + 5, (u32)((a->m_pos.z + 0x800) >> 12));
    arg[7] = b;
    coop_wh_send(w, arg);
}
/* ang: the object's own (it flies or bounces along it), in 256ths of a turn, the nearest */
static void coop_wh_send_rel(const dActor_c *a, CoopWid w, int how, s16 ang) {
    coop_wh_send_at(a, w, (u8)(COOP_WH_REL | how), (u8)(((u16)ang + 0x80) >> 8));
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
static void coop_wh_released(dActor_c *a, int how) {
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
    coop_wh_send_rel(a, w, how, a->m_angle.y); /* (not its player's: a hurt player turns to its hurt before it lets go) */
    HST(1);
}
/* may our player take a (daPly_c::try_grab)? not when the token says another player holds it */
extern "C" int coop_world_held_may(const dActor_c *a) {
    const CoopWhTok *t = coop_wh_tok(coop_world_wid(a));
    if (!s_w.on || t == 0 || t->st != COOP_WH_HELD || t->holder == coop_wh_me() || t->holder >= 4 || !coop_w_has(t->holder))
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
    coop_wh_released(a, COOP_WH_HOW_LOST);
    HST(7);
}
static void coop_wh_lose(CoopWid w) {
    s_wh.lossWid = w;
    s_wh.lossDue = 1;
    if (!coop_wh_swim_grab())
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
   landing or hands would have it), unless it is gone off */
static void coop_wh_boom_in(dActor_c *a, const CoopWorldEv *e) {
    daBmb_c *b = (daBmb_c *)a;
    daPly_c *q;
    CoopWhTok *t = coop_wh_tok(e->wid);
    if (a->actor_id_value != PROFILE_BOMBHEI || b->m_state == COOP_WH_BMB_RESPAWN)
        return;
    q = coop_world_held_hands(a);
    if (q != 0 && q == g_players[0])
        return; /* (in our player's hands: our fuse decides) */
    if (t != 0)
        t->boom = 1; /* (come: its fuse waits no more, coop_wh_boom_wait) */
    if (q == 0) { /* (in no hands here: where it went off, still) */
        coop_wh_put_at(a, e->arg + 1);
        a->m_horz_speed = 0;
    }
    b->light_fuse(COOP_WH_BMB_BOOM); /* (its fuse's last frames, and its behavior run off screen too) */
    HST(17);
}
/* another's in its holder's hands or flying from them: where and when it
   goes off are its holder's, so its fuse stays at its last frames' start
   till that comes (coop_wh_boom_in), its holder here; once it lands, as long
   as it stays its thrower's (COOP_WH_STILL frames) */
static void coop_wh_boom_wait(CoopWhTok *t, daBmb_c *b) {
    if (b->m_fuse == 0 || b->m_fuse > COOP_WH_BMB_BOOM || b->m_state == COOP_WH_BMB_RESPAWN) {
        t->boom = 0;
        return;
    }
    if (t->boom || t->st == COOP_WH_FREE || !coop_w_has(t->holder))
        return;
    b->m_fuse = COOP_WH_BMB_BOOM;
    HST(9);
}

/* ---- a throw's landing, a crate's break (COOP_WH_LAND) ---- */
static int coop_wh_crate(const dActor_c *a) { return a->actor_id_value == PROFILE_BLOCK_S; }
/* thrown, it lies where its thrower's came to rest (no snapshots: a crate, a sign, a held shell) */
static int coop_wh_lies(const dActor_c *a) {
    return a->actor_id_value == PROFILE_BLOCK_S || a->actor_id_value == PROFILE_TATEFUDA ||
           a->actor_id_value == PROFILE_SHELL;
}
/* another's word: broken (a crate: ours too, out of any hands or mouth), or where its throw came to
   rest (its thrower's: ours is put there once it lies still, coop_wh_frame) */
static void coop_wh_land_in(dActor_c *a, const CoopWorldEv *e) {
    CoopWhTok *t = coop_wh_tok(e->wid);
    if (e->arg[7] != 0) {
        s32 cs = ((daObjBlockS_c *)a)->m_state;
        if (!coop_wh_crate(a) || coop_world_held_hands(a) != 0 || (cs & 1) || cs > daObjBlockS_c::STATE_BOUNCING)
            return; /* (in hands, a mouth, spat out, or broken already: idle, thrown, bouncing only) */
        ((daObjBlockS_c *)a)->kill();
        if (t != 0) {
            t->cst = daObjBlockS_c::STATE_BROKEN; /* (no word back) */
            t->land = 0;
        }
        HST(22);
        return;
    }
    if (t == 0 || t->holder != e->from || t->st == COOP_WH_HELD || t->rel != 0)
        return; /* (not its thrower's word, or taken again) */
    MI_CpuCopy8(e->arg + 1, t->at, sizeof(t->at));
    t->land = 1;
}

/* ---- a push block (its packages: coop_world/w_push.inc) ---- */
/* TerrainContactEvent::notify_wall_pushed (mods/terrain_actor.cpp), once retail's on_pushed ran:
   the wall our player pushed, for the level's push block package (each frame, w_push_one.inc) */
extern "C" void coop_world_held_pushed(dActor_c *a, const dActor_c *by) {
    if (by == g_players[0])
        s_wh.pushed = coop_world_wid(a);
}

/* ---- in: the others' grabs and releases ---- */
extern "C" int coop_world_held_event(dActor_c *a, const CoopWorldEv *e) {
    u8 code = e->arg[0], me = coop_wh_me(), from = e->from;
    CoopWid w = e->wid;
    CoopWhTok *t;
    if (e->type != COOP_WEV_CLASS || code < COOP_WH_GRAB || !COOP_WH_WID(w))
        return 0;
    if (!s_w.on)
        return 1;
    if (code == COOP_WH_BOOM) {
        coop_wh_boom_in(a, e);
        return 1;
    }
    if (code == COOP_WH_LAND) {
        coop_wh_land_in(a, e);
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
        if (t->holder != holder || t->st != COOP_WH_HELD)
            t->F = s_w.s.F;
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
            coop_world_held_let(q, code & 7); /* (a token we did not follow: its hands let go anyway) */
        return 1; /* (a loser's: the ruling says who holds it; or old news) */
    }
    if ((code & 7) == COOP_WH_HOW_LOST)
        return 1;
    t->st = ((code & 7) == COOP_WH_HOW_THROW || (code & 7) == COOP_WH_HOW_DROP) ? COOP_WH_FLYING : COOP_WH_FREE;
    t->rel = (u8)((code & 7) + 1);
    MI_CpuCopy8(e->arg + 1, t->at, sizeof(t->at));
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
        k = s_wh.level;
        s_wh.level = -2; /* (the next session's first frame starts afresh) */
        if (k != s_w.s.level || s_w.s.F >= 0)
            return;
        /* no session running (a start over's runs from its frame 0, its members not in yet), we still in its
           level: what the gone held lets go (below), this once. Two players, the other's death with CCM's baby
           penguin: it stayed in its parked hands */
    } else if (s_wh.level != s_w.s.level) {
        s_wh.level = s_w.s.level;
        coop_wh_level();
    }
    if (s_wh.lossDue && !coop_wh_swim_grab())
        coop_wh_lose_now();
    for (k = 0; k < COOP_WH_N; k++) {
        CoopWhTok *t = &s_wh.t[k];
        dActor_c *a;
        int cs;
        if (t->wid == COOP_WID_NONE)
            continue;
        a = coop_world_find(t->wid);
        if (a == 0 || a->should_be_killed) {
            if (t->st != COOP_WH_HELD || (u32)(s_w.s.F - t->F) > COOP_WH_FLY) {
                if (t->cst == COOP_WH_BATTA && t->st != COOP_WH_HELD && t->wid < COOP_WID_DIDS)
                    death_table_set_bit(t->wid); /* (a crazed crate gone out of its holder's hands: broken, gone for
                        good as retail's for the level's visit, in the death row too, WP-D's way for its blocks,
                        w_wpd.inc. Its KILL and the blob take it to a console back in the level: its new copy at
                        home stood there alone, its holder dead with it in its hands, BOT-S3's ssl.21, 92.9 s.
                        Still held: a level's end, not a break. A level object's id only) */
                t->wid = COOP_WID_NONE; /* (gone: broken, exploded, eaten) */
                continue;
            }
            continue;
        }
        if (a->actor_id_value == PROFILE_PENGUIN_BABY && a->m_pos.y < COOP_WH_PG_VOID)
            a->m_pos = ((daPgBby_c *)a)->m_spawn_pos; /* (fallen off the level: home at once, as retail's check_respawn
                puts one under its line, but for its wait till its home is off screen: its decider's camera may face it
                for good. CCM 2 2J, BOT-S2's ccm.2-2p-0-145308 on l58lean: Mario, hurt over the pit, let it go there and
                died; at Luigi's, who decided it from then on and stood at the entry 2 080 from its home, it lay on the
                pit's floor at y -8000, and Mario's new copy, home, took that place from his return: lost to both. The
                parked hands of a holder gone with it too (y -131072): home before its keep_distance below. Held by
                one still alive under the line, falling to its death: its carry puts it back in its hands) */
        if (a->actor_id_value == PROFILE_BOMBHEI) {
            if (t->holder == me)
                coop_wh_boom_out(t, (const daBmb_c *)a);
            else
                coop_wh_boom_wait(t, (daBmb_c *)a);
        }
        cs = coop_wh_crate(a) ? (u8)((daObjBlockS_c *)a)->m_state : daObjBlockS_c::STATE_IDLE; /* (else: as an idle one) */
        if (cs == daObjBlockS_c::STATE_BROKEN) { /* (a crate broken here out of any hands: every copy breaks) */
            if (t->cst < daObjBlockS_c::STATE_BROKEN && t->st != COOP_WH_HELD) {
                coop_wh_send_at(a, t->wid, COOP_WH_LAND, 1);
                HST(11);
            }
            t->land = 0; /* (no landing place for it: back home, and again there later) */
        }
        t->cst = a->actor_id_value == PROFILE_BATTA_BLOCK ? COOP_WH_BATTA : (u8)cs; /* (a crazed crate's: known once gone) */
        /* its thrower's landing place: ours there once it lies still too (taken again: its holder's) */
        if (t->land && t->st != COOP_WH_FLYING && (t->st == COOP_WH_HELD || cs == daObjBlockS_c::STATE_IDLE)) {
            t->land = 0;
            if (t->st == COOP_WH_FREE) {
                coop_wh_put_at(a, t->at);
                a->m_horz_speed = 0;
                a->m_speed.y = 0;
                HST(21);
            }
        }
        if ((t->st == COOP_WH_HELD || t->rel != 0) && t->holder < 4 && !coop_w_has(t->holder) &&
            (u32)s_w.s.F >= 2 * COOP_WH_NET) { /* (F -1 past: no session, its end's frame) */
            daPly_c *q = coop_world_held_hands(a);
            if (q != 0 && q != g_players[0])
                coop_world_held_let(q, COOP_WH_HOW_DROP); /* (its holder left: it falls) */
            if (a->actor_id_value == PROFILE_PENGUIN_BABY) {
                /* its held state ends here, keep_distance where it is, as state_held_update ends it but with no
                   raycast from that parked carrier (from under the level). Its own update would not end it: one
                   lying off screen 2000 from every player only checks its respawn (daPgBby_c::behavior). k7wtb4
                   (WP-T, 4J): Luigi fell in CCM's pit with it; on the 3 other consoles check_respawn put it home
                   from his parked puppet's hands, and it stayed held there, by nobody, nobody's to take */
                ((daPgBby_c *)a)->m_carrier = 0;
                ((daPgBby_c *)a)->change_state(COOP_WH_PG_KEEP);
            }
            t->st = COOP_WH_FREE;
            t->rel = 0; /* (its release taken here, its puppet parked before it played it) */
        }
        if (t->st == COOP_WH_FLYING) {
            s32 d = coop_w_abs(a->m_pos.x - a->m_prev_pos.x) + coop_w_abs(a->m_pos.y - a->m_prev_pos.y) +
                    coop_w_abs(a->m_pos.z - a->m_prev_pos.z);
            t->still = d < (2 << 12) ? (u8)(t->still + 1) : 0;
            if (t->rel == 0 && (t->still >= COOP_WH_STILL || (u32)(s_w.s.F - t->F) > COOP_WH_FLY)) {
                t->st = COOP_WH_FREE; /* landed: anyone's again */
                if (t->holder == me && t->cst != daObjBlockS_c::STATE_BROKEN && coop_wh_lies(a)) {
                    coop_wh_send_at(a, t->wid, COOP_WH_LAND, 0); /* (our throw: where it lies) */
                    HST(20);
                }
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
        if (COOP_WH_WID(hw)) { /* it holds hw for a second now */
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
                        coop_world_held_let(q, COOP_WH_HOW_DROP);
                    u->st = COOP_WH_FREE;
                    u->F = s_w.s.F;
                    HST(8);
                }
            }
        }
    }
}
/* a puppet whose truth rides (st_shell, its state over the stage's run): the
   shell here under it, ridden as daShl_c::on_jumped_on has it (its carrier,
   its ridden state, never clipped), the puppet drawn on top as st_shell_main
   draws its rider (and at 0 after, as change_state has it). Off it: the shell
   here puffs out by itself (its carrier is on no shell: st_ridden_main), as
   its own console's did */
static void coop_wh_ride(daPly_c *p, int aid) {
    u32 *uid = &s_wh.rideUid[aid];
    u8 *look = &s_wh.rideLook[aid];
    daShl_c *sh;
    dActor_c *a = 0;
    s32 best = COOP_WH_RIDE_NEAR;
    if (p->m_state != &st_shell) {
        if (*look != 0xff) {
            *look = 0xff;
            *uid = 0;
            p->m_riding_shell = 0;
            p->m_model_offset_y = 0;
        }
        return;
    }
    if (*look == 0xff)
        *look = COOP_WH_RIDE_LOOK;
    p->m_model_offset_y = FX32_CONST(70);
    sh = *uid != 0 ? (daShl_c *)dActor_c::find_with_id(*uid) : 0;
    if (sh != 0 && sh->m_carrier == p)
        return;
    *uid = 0;
    p->m_riding_shell = 0;
    if (*look == 0)
        return; /* (none here at its ride's start: it rides none, a later one is not its) */
    (*look)--;
    sh = 0;
    while ((a = dActor_c::find_with_actor_id(PROFILE_SHELL, a)) != 0) {
        daShl_c *c = (daShl_c *)a;
        s32 d = coop_w_abs(a->m_pos.x - p->m_pos.x) + coop_w_abs(a->m_pos.z - p->m_pos.z);
        /* (idle, and the kind one rides: m_model_index and m_variant both 0) */
        if (c->m_state == (ShlState *)(void *)s_shell_idle_state && *(const u16 *)&c->m_model_index == 0 &&
            coop_w_abs(a->m_pos.y - p->m_pos.y) < COOP_WH_RIDE_NEAR && d < best) {
            best = d;
            sh = c;
        }
    }
    if (sh == 0)
        return;
    sh->m_carrier = p;
    sh->m_state = (ShlState *)(void *)s_shell_ridden_state;
    sh->m_flags &= ~(ACTOR_MFLAG_CLIP_BEHAVIOR | ACTOR_MFLAG_CLIP_RENDER);
    p->m_riding_shell = sh;
    *uid = sh->unique_id;
    *look = 0;
    HST(10);
}
/* each held class's grab collider, its one a grab can mark (what its tokens' off says), for a token with no grab to
   play: its profile id << 16 | its offset in it. Not from the colliders' list: the collision pass empties it each
   frame, and each object puts its own back in its behavior, after the players' for all but the sign (their
   profile ids are their run order) */
#define COOP_WH_CC(id, T, m) ((u32)(id) << 16 | (u16)(u32)(&((T *)0)->m)) /* (m's offset in T: no stddef here) */
static const u32 s_wh_grab_cc[] = {
    COOP_WH_CC(PROFILE_TATEFUDA, daObjTatefuda_c, md_cc_ac_c),
    COOP_WH_CC(PROFILE_BLOCK_S, daObjBlockS_c, m_body_clsn),
    COOP_WH_CC(PROFILE_BOMBHEI, daBmb_c, md_cc_c),
    COOP_WH_CC(PROFILE_PENGUIN_BABY, daPgBby_c, m_cyl_clsn),
};
/* coop_puppet_behavior (actor_fixes.inc), each puppet each frame, its truth
   put on it: what its token says it holds, in its hands; the shell it rides */
extern "C" void coop_world_held_puppet(daPly_c *p) {
    int k, aid;
    if (!s_w.on || p == 0 || p == g_players[0])
        return;
    aid = coop_world_aid_of(p);
    if (aid < 0)
        return;
    coop_wh_ride(p, aid & 3);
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
                coop_wh_put_at(a, t->at);
                a->m_angle.y = a->m_prev_angle.y = t->ang;
                p->m_angle.y = p->m_prev_angle.y = t->ang; /* (what the object reads of its carrier now) */
                coop_world_held_let(p, how);
                HST(12);
            }
            continue;
        }
        if (t->st != COOP_WH_HELD)
            continue;
        if (p->m_held_obj == a) { /* in its hands: carried once the lift is past */
            coop_world_held_carry(p);
            continue;
        }
        q = coop_world_held_hands(a);
        if (q == g_players[0])
            continue; /* (ours too: two grabs at once, the ruling to come) */
        if (q != 0)
            coop_world_held_let(q, COOP_WH_HOW_ALL); /* (in another puppet's hands here: the token moved) */
        if (p->m_held_obj != 0)
            coop_world_held_let(p, COOP_WH_HOW_DROP); /* (something older there: its release lost) */
        if (t->tries == 0)
            continue;
        t->tries--;
        { /* (its class's: a newcomer's token has none, its grab sent before it came) */
            int c;
            for (c = 0; c < 4; c++)
                if (s_wh_grab_cc[c] >> 16 == a->actor_id_value)
                    t->off = (u16)s_wh_grab_cc[c];
        }
        if (t->off == COOP_WH_OFF_NONE || !coop_world_replay_hit(t->wid, t->off, DCC_GRAB, (u8)aid))
            HST(13);
        else
            HST(5);
    }
}

/* a Bob-omb's chase: its decider's. Each console's copy saw a player alone (daBmb_c::notice_player: its nearest
   player within 400, in its 45 degrees), lit its fuse and ran at it there only: the fuse's smoke (effect 25) at
   Luigi's alone 4.0 s, Mario's copy walking by Mario with none (BoB 7 2J, BOT-S1's s1w 040156; at Mario's alone
   5.0 s in s1u; 4J, s1v 042201: at Luigi's, not Wario's, 4.8 s, and the dust of its hop, effect 179, 0.7 s). Now
   its decider's fuse comes with its place: its angle's low bit (a 65 536th of a turn; its own update sets its angle
   again), lit and not in its last frames (those a blast's, a fire's or an egg's, each console's own). A copy shown
   lights its own there (daBmb_c::light_fuse: its behavior run off screen too), its smoke and its blast as its
   decider's, blind (m_notice_angle 0, coop_wh_take_pos): it hops as its decider's does, its dust with it, told in
   its angle's next bit (x218). One coming back (RESPAWN, not shown) does not light there: its fuse
   would wait for its respawn, whose end stops its behavior off screen again, then smoke and go off by our player once
   seen (G7a). It comes out first, as state5 does, and lights then (coop_wh_take_pos). Its decider sees again before
   each of its own places (so the console it is handed to does). (The snapshot stays 11 bytes: two a world block, B.
   A session's end leaves a copy blind till the level is loaded again, nobody's places coming) */
#define COOP_WH_BMB_NOTICE 0x2000 /* (DEG(45): daBmb_c::init_resources' m_notice_angle; its low byte 0, as 0's) */
#define COOP_WH_BMB_FUSE (0x96 - 12) /* (BMB_FUSE_FRAMES, notice_player's, less a place's way here, the scan's turn
    and the link's: ours goes off first, where its decider's is, at most 0.4 s before. One lit later goes off when its
    decider's is out: coop_wh_take_pos) */
typedef char CoopWhBmbFields[(u32) & ((daBmb_c *)0)->m_notice_angle == (u32) & ((daBmb_c *)0)->m_fuse + 2 &&
                                     (u32) & ((daBmb_c *)0)->m_should_render == (u32) & ((daBmb_c *)0)->m_fuse + 9 &&
                                     (u32) & ((daBmb_c *)0)->pad_3f7 == (u32) & ((daBmb_c *)0)->m_fuse + 13
                                 ? 1
                                 : -1]; /* (one base for the four: f, below) */
static int coop_wh_bmb_want(const dActor_c *a) {
    u8 *f = (u8 *)&((daBmb_c *)a)->m_fuse;
    u16 *y = (u16 *)&a->m_angle.y;
    f[3] = COOP_WH_BMB_NOTICE >> 8; /* (m_notice_angle's high byte) */
    f[13] = 0; /* (ours deciding: no copy's lock left when it goes, coop_wh_take_pos) */
    *y = (u16)(*y >> 2 << 2 | (((daBmb_c *)a)->m_state == COOP_WH_BMB_HOP) << 1 |
               (u32)(COOP_WH_BMB_BOOM - *(u16 *)f) >> 31); /* (bit 1: in its hop, x218; bit 0: its fuse past its last frames) */
    return 1;
}
/* the snapshot of a held class: none while in a player's hands (the hands
   say where), and only its thrower's while it flies. A copy fallen off a
   ledge its decider's stands on is put there, standing: three quarters of the
   gap a snapshot (coop_world_take_pos) lift it into the ledge's wall, and it
   falls back before the next one, never up again (CCM's baby penguin at its
   platform's south edge: y 3160-3290 against 3398 for 5 s, g5w12; it fell
   there fleeing, before any grab, and after a release played 4-9 units past
   where its thrower's stopped). Only while its decider's keeps its height,
   on level ground: one on its way up is a hop, its copy kept smoothed, and
   one falling is above a copy falling with it, its snapshot frames old (a
   thrown one's coming down: |speed| x age past 64 units) */
static void coop_wh_take_pos(dActor_c *a, const u8 *d, s32 age) {
    CoopWid w = coop_world_wid(a);
    const CoopWhTok *t = coop_wh_tok(w);
    if (a->m_flags & (ACTOR_FLAG_HELD | ACTOR_FLAG_CARRIED))
        return;
    if (t != 0 && (t->st == COOP_WH_HELD || t->rel != 0 ||
                   (t->st == COOP_WH_FLYING && coop_world_owner(w) != t->holder)))
        return;
    /* a Bob-omb's chase and end: its decider's (coop_wh_bmb_want). Its snapshot says lit, not how long: a copy lit
       late burnt on past its decider's blast, and its decider's place from back home (RESPAWN) put it there, still
       burning, to go off there alone (SSL 2 4J: Wario's, 0.9 s after Luigi's, BOT-S3's l55q 12:37:34.756; effect 21
       at Wario's alone, 125 from that home, l50q). Its decider's out (its last frames, or gone off) and ours burning:
       ours goes off where it is, in its last frames. One gone off first came back at once (update_respawn: off screen,
       our player 2000 away) and its decider's next lit place lit it again there, a second blast 4.6 s on (l55q 44.74,
       did 9): pad_3f7 (0 from fBase_c::operator new) says lit from this fuse of its decider's, and one gone off since
       waits, blind, where its respawn put it, till its decider's is out */
    if (a->actor_id_value == PROFILE_BOMBHEI) {
        u8 *f = (u8 *)&((daBmb_c *)a)->m_fuse;
        u32 lit = d[6] & 1; /* (its decider's fuse burning, past its last frames) */
        if (*(u16 *)f != 0) {
            if (lit == 0) {
                ((daBmb_c *)a)->light_fuse(COOP_WH_BMB_BOOM);
                return;
            }
        } else if ((lit & f[13]) != 0) {
            f[3] = 0;
            return;
        }
        if (lit != 0 && ((daBmb_c *)a)->m_state == COOP_WH_BMB_RESPAWN) {
            /* its decider's out and burning, ours still back home, unseen: daBmb_c::state5 brings it out once our
               player is 2000 away and its home off screen, each console's own. Yoshi's console had its Bob-omb out,
               in Yoshi's mouth, its smoke there alone 1.97 s (BoB 7 4J, BOT-S1's l61lean 161406). Ours comes out as
               state5 does (BMB_FLAGS_BASE; its MFLAG_CLIP_BEHAVIOR cleared by light_fuse just below), where its
               decider's is, and lights */
            ((daBmb_c *)a)->begin_walk();
            a->m_flags |= COOP_WH_BMB_BASE;
            f[9] = 1;
        }
        lit &= f[9]; /* (and ours shown: m_should_render, 1 or 0) */
        f[13] = (u8)lit;
        f[3] = 0; /* (m_notice_angle: blind, its chase its decider's, next) */
        if (lit != 0) {
            /* (30/12, x218) lit: its decider's sees its player, hops, then runs at it. Ours hops as that does (d[6]'s
               bit 1), and runs after, never a hop of its own. Its own eyes before: one born here already lit (BoB's
               down the mountain) turned on, its player unseen, its angle put back at each place, 40 frames at a walk's
               5 in jerks, then hopped alone, its dust (179) with it, 0.5 s (BoB 4 2J, l76) */
            daBmb_c *b = (daBmb_c *)a;
            b->light_fuse(COOP_WH_BMB_FUSE);
            if (b->m_state < COOP_WH_BMB_HOP && b->m_chase_player == 0) { /* (once a chase) */
                b->m_state = 0; /* (STATE_WALK) */
                b->m_chase_player = b->closest_player();
                if ((d[6] & 2) != 0) {
                    b->m_state = COOP_WH_BMB_HOP;
                    b->m_horz_speed = 0;
                    b->m_speed.y = FX32_CONST(20);
                }
            }
        }
    }
    if (d[9] >= 0x80) /* (d[9]: its decider's height a frame, an s8, coop_world_put_pos; below 0 read as a u8, one Thumb
        load: no ldrsb's index) its decider's falling: where it goes
        from there is not foretold, in x, y or z (it may land, or stop by an edge): at age 0, coop_world_take_pos takes
        the snapshot's place, its speed unused. Our copy's own gravity and steps play the fall; foretold (two frames of
        the snapshot's speed), one taken as it lands put our copy under its floor, past the edge it stopped by (CCM's
        baby penguin set down at its platform's south edge: 46 under and 12 past the edge in a frame, g5w13; y alone not
        foretold, still 2 runs in 3, g5w15; G7b's review). (So is one going down any slope: coop_world_put_pos's >> 12
        makes any descent -1. Two frames behind at its walk's speed at most) */
        age = 0;
    else if (d[9] == 0 && ((s32)(s16)coop_w_get16(d + 2) << 12) - a->m_pos.y > COOP_WH_LEDGE) {
        coop_wh_put_at(a, d); /* (the snapshot's place: x, y, z its first 6 bytes, coop_world_put_pos) */
        a->m_horz_speed = 0;
        a->m_speed.y = COOP_WH_STAND; /* (standing, as its decider's: its own first step from there finds its floor,
            and its edge guard holds it, as its decider's (daPgBby_c::guard_step_height: on the ground only). At 0, a
            baby penguin fleeing Mario's puppet, its decider's 3.6 units from the edge, stepped 5 units from there, past it,
            in the air: put back every 22 frames, 15 times in 5 s, g5w15) */
        HST(23);
        age = 0; /* (and taken there at once: its decider's angle, no gap left to close. G5 adds no code to l12's, its
            arena where it was: at +16 bytes, l13's arena 32 further, HMC's heap lost a block of ~1 460 bytes on two
            consoles of 4 in heap4, coordinator 27/12 01:31, though none of this runs there) */
    }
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

/* ---- the player's own (mods/player_states.cpp: retail's grab and release functions call it) ---- */
/* our player took a (how < 0) or let it go (how: COOP_WH_HOW_*): out */
extern "C" void coop_world_held_out(daPly_c *p, dActor_c *a, int how) {
    if (how < 0)
        coop_wh_grabbed(p, a);
    else
        coop_wh_released(a, how);
}
