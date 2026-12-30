/* coop_world/w_talk.inc: WP-T, the NPCs' talks and rewards with no lockstep
   (1.4). A part of classes.inc (coop_world.cpp, Thumb).

   A talk is its talker's console's: its player talks at once (retail code,
   no wait), its box and its camera are its own. The others see the NPC
   busy: turned toward the talker's puppet, in its talk pose where it has
   one, and no talk of their own with it while it lasts (their player's
   touch is dropped, its forced talks wait). The reward (a star, the cannon
   open, the mother's baby taken) comes out on the talker's console as
   retail has it and goes out as an event; the others put it out from that
   event, once (a reward already out here stays as it is: a star with the
   same number near it, the cannon open). Two talks at once (both started
   before either knew): each runs on its own console to its end, nobody's
   box is cut (no player frozen); the level authority says whom the NPC
   shows talking elsewhere (the first it knew: a RULE), and the reward still
   comes out once everywhere.

   A puppet never talks here: its touch on an NPC (a HIT played after the
   collision pass) is dropped before the NPC's update, and the snowman's
   forced talks (its body, its head) look for our player only (their
   closest player here is ours: the others' consoles have their own).

   Classes: Toad (KINOPIO) and the Bob-omb buddy (RED_BOMBHEI), resident (a
   line each, classes.inc; coop_wtalk_npc and coop_wtalk_after around their
   update). The mother penguin (PENGUIN_MOTHER) and the big snowman's body
   (BIG_SNOWMAN_BODY) are Cool, Cool Mountain's only: their code is in its
   overlay (coop_lv10_wpt below, CORE-API.md §10: their class, its event
   for the others' events and, called with a local code by coop_wtalk_npc and
   coop_wtalk_after, around their update). The snowman's head has no id
   (BIG_SNOWMAN spawns it): its events ride on its body's (arg[1] bit 7).
   The baby penguin is G5's (held): the mother's drop_actor at the talk's
   end goes out as its release. Peach (PEACH_PRINCESS) is placed in no level
   (the ending's only), the castle grounds' Lakitu (C_JUGEM) is each
   console's own (coop_jugem_pre, issue #11): neither needs one.

   The events are COOP_WEV_CLASS ones on the NPC's wid (the head's: its
   body's), codes 0x30..0x3f; arg[1]: bit 7 the head, bits 0-6 the code's:
     0x30 START  its sender's player talks to it
     0x31 END    that talk is over (arg[2..3]: the level clock it went at)
     0x32 RULE   (the authority) arg[1] & 3: the aid it shows talking
     0x33 STAR   a star out: arg[1] its param (& 0x7f), arg[2..7] x, y, z (units)
     0x34 CANNON the cannon open, its shutter opening
     0x35 BITS   the mother's: arg[1] m_gave_star | m_holding_baby << 1
     0x36 JUMP   the body's way at its path's end: arg[1] & 1, 1 onto its head, 0 off
     0x3e, 0x3f  (local, from COOP_AID_NONE, never sent) the overlay's NPC before, after its update
   Per NPC each console keeps who talks to it (a bit per aid), whom it shows
   (shown), whether its reward is out here. */
#include "game/actors/npc/toad.h"
#include "game/actors/npc/bob_omb_buddy.h"
#include "game/actors/npc/mother_penguin.h"
#include "game/actors/npc/big_snowman_body.h"
#include "game/actors/npc/big_snowman_head.h"
#include "game/actors/object/cannon_shutter.h"
#include "game/actors/item/power_star.h"
#include "game/stage/area_ids.h"
#include "engine/math/approach.h"
#include "engine/math/vector3.h"

extern daPly_c *g_closest_player_cache; /* closest_player's answer, this actor (coop_sync_cull: 0 before each) */
extern "C" {
int is_cannon_open_in_cur_level(void);
void open_cannon_in_cur_level(void);
}

#if COOP_LOG
u32 g_wtalk_st[12]; /* lab: 0 START out 1 END out 2 START in 3 END in 4 RULE out 5 RULE in
                       6 reward out 7 reward in (put out) 8 reward in (already out) 9 puppet touch dropped
                       10 busy frames 11 safety ends */
#define WTALK_ST(i) (g_wtalk_st[i]++)
s32 g_wtalk_f[4]; /* lab: the level clock (coop_world_clock) at the last START out, START in, reward out, reward in */
#define WTALK_F(i) (g_wtalk_f[i] = coop_world_clock())
#else
#define WTALK_ST(i) ((void)0) /* (lean, release: no counters) */
#define WTALK_F(i) ((void)0)
#endif

#define WTALK_N 8
#define WTALK_HEAD 0x8000 /* (a record's key: the head of the body of this wid) */
#define WTALK_START 0x30
#define WTALK_END 0x31
#define WTALK_RULE 0x32
#define WTALK_STAR 0x33
#define WTALK_CANNON 0x34
#define WTALK_BITS 0x35
#define WTALK_JUMP 0x36
#define WTALK_PRE 0x3e  /* (local, never sent: the overlay's NPC right before its update, coop_wtalk_lv) */
#define WTALK_POST 0x3f /* (local: right after it) */
#define WTALK_SAFE 3600 /* frames a talk shown here lasts at most with no END (its talker gone mid-way) */
#define WTALK_STAR_NEAR 600 /* units: a star of the same number this near is the same */
enum { WTALK_KIND_NONE, WTALK_KIND_TOAD, WTALK_KIND_BUDDY, WTALK_KIND_MOTHER, WTALK_KIND_BODY, WTALK_KIND_HEAD };
/* retail's own numbers (the NPCs' .cpp) */
#define WTALK_TOAD_WAIT 0
#define WTALK_TOAD_TALK 1
#define WTALK_TOAD_STAR_FLAG 0x20 /* KINOPIO_STAR_PARAM_FLAG */
#define WTALK_BUDDY_IDLE 0
#define WTALK_BUDDY_OPEN_SHUTTER 1 /* CANNON_STEP_OPEN_SHUTTER */
#define WTALK_BUDDY_WAIT_SHUTTER 2
#define WTALK_SHUTTER_PARAM_MASK 0xff /* RED_BOMBHEI_SHUTTER_PARAM_MASK */
#define WTALK_MTHR_TALK 1 /* the mother's STATE_TALK */
#define WTALK_MTHR_COOLDOWN 3 /* TALK_STEP_COOLDOWN */
#define WTALK_MTHR_TIMER 60 /* PG_MTHR_STATE_TALK_ENTER_TALK_TIMER_FRAMES */
#define WTALK_MTHR_TURN 0x400
#define WTALK_STAR_NO_MARKER 0x40 /* the mother's and the head's (PG_MTHR_STAR_PARAM_NO_MARKER, SNM_HED_STAR_PARAM_FLAG) */
#define WTALK_BDY_WAIT 0
#define WTALK_BDY_TALK 1
#define WTALK_BDY_ROLL 2
#define WTALK_BDY_JUMP 3
#define WTALK_BDY_OFF 4
#define WTALK_BDY_TALK_WAIT 21 /* SNM_BDY_TALK_WAIT */
#define WTALK_HED_CRY 0
#define WTALK_HED_TALK 1
#define WTALK_HED_GIVE 3
#define WTALK_HED_TALK_WAIT 150 /* SNM_HED_TALK_WAIT */
#define WTALK_HED_DONE 3 /* GIVE_STAR's substate past its star */

typedef struct CoopWtalkRec {
    u16 key;      /* the NPC's wid (| WTALK_HEAD: its head); COOP_WID_NONE: free */
    u8 talkers;   /* the aids whose talk with it is on, as we know (ours: our player's) */
    u8 first;     /* the first of them we knew (the authority's ruling), COOP_AID_NONE: none */
    u8 shown;     /* the aid it shows talking here (COOP_AID_NONE: none) */
    u8 ruled;     /* 1: shown is the authority's ruling */
    u8 mine;      /* 1: our player talks to it (START out) */
    u8 busy;      /* 1: put busy here for shown's talk */
    u8 out;       /* its rewards out here: 1 the star, 2 the cannon */
    u8 lag;       /* the body: frames its talker's END took to come (its roll from that talker's frame) */
    u16 age;      /* frames its shown talk has gone on */
    u8 pre[4];    /* its fields before its update (what its update gave) */
} CoopWtalkRec;
static struct {
    CoopWtalkRec r[WTALK_N];
    s8 level;
    u8 ses;
    dActor_c *cur;   /* the NPC whose update runs now (coop_wtalk_npc → coop_wtalk_after) */
    CoopWtalkRec *curR;
    u32 curUid;
} s_wtalk = {{{COOP_WID_NONE}}, -2};

static int coop_wtalk_kind(u16 id) {
    switch (id) {
    case PROFILE_KINOPIO: return WTALK_KIND_TOAD;
    case PROFILE_RED_BOMBHEI: return WTALK_KIND_BUDDY;
    case PROFILE_PENGUIN_MOTHER: return WTALK_KIND_MOTHER; /* (these three: their code in the overlay, coop_wtalk_lv) */
    case PROFILE_BIG_SNOWMAN_BODY: return WTALK_KIND_BODY;
    case PROFILE_BIG_SNOWMAN_HEAD: return WTALK_KIND_HEAD;
    }
    return WTALK_KIND_NONE;
}
static void coop_wtalk_reset(void) {
    int k;
    MI_CpuClear8(s_wtalk.r, sizeof(s_wtalk.r));
    for (k = 0; k < WTALK_N; k++) {
        s_wtalk.r[k].key = COOP_WID_NONE;
        s_wtalk.r[k].first = s_wtalk.r[k].shown = COOP_AID_NONE;
    }
    s_wtalk.cur = 0;
    s_wtalk.curR = 0;
}
/* a new level or session: all anew (before any use: an event may come before the frame's call) */
static void coop_wtalk_sync(void) {
    if (s_wtalk.level != s_w.s.level || s_wtalk.ses != s_w.on) {
        s_wtalk.level = s_w.s.level;
        s_wtalk.ses = s_w.on;
        coop_wtalk_reset();
    }
}
static CoopWtalkRec *coop_wtalk_rec(u16 key, int make) {
    CoopWtalkRec *f = 0;
    int k;
    coop_wtalk_sync();
    for (k = 0; k < WTALK_N; k++) {
        if (s_wtalk.r[k].key == key)
            return &s_wtalk.r[k];
        if (f == 0 && s_wtalk.r[k].key == COOP_WID_NONE)
            f = &s_wtalk.r[k];
    }
    if (!make || f == 0)
        return 0;
    f->key = key;
    return f;
}
static void coop_wtalk_send(u16 key, u8 code, u8 a1, const FxVec3 *p) {
    CoopWorldEv e;
    if (!s_w.on || (s_w.s.mask & ~(1u << (s_w.s.me & 3))) == 0)
        return; /* (alone: nobody to tell) */
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_CLASS;
    e.wid = (CoopWid)(key & ~WTALK_HEAD);
    e.arg[0] = code;
    e.arg[1] = (u8)((key & WTALK_HEAD ? 0x80 : 0) | (a1 & 0x7f));
    if (p != 0) {
        coop_w_put16(e.arg + 2, (u32)(p->x >> 12));
        coop_w_put16(e.arg + 4, (u32)(p->y >> 12));
        coop_w_put16(e.arg + 6, (u32)(p->z >> 12));
    } else
        coop_w_put16(e.arg + 2, (u32)coop_world_clock()); /* (no place: the level clock it went at) */
    coop_world_send(&e);
}

/* ---- Toad, the buddy: is our player its talker, its talker's player, its fields ---- */
static daPly_c *coop_wtalk_talker(dActor_c *a, int kind) {
    switch (kind) {
    case WTALK_KIND_TOAD: return ((daKinopio_c *)a)->m_talk_player;
    case WTALK_KIND_BUDDY: return ((daRedBombhei_c *)a)->m_talk_player;
    }
    return 0;
}
/* 1: our player's talk with it is on (its box, or the scene it holds our player in) */
static int coop_wtalk_ours(dActor_c *a, int kind) {
    daPly_c *me = g_players[0];
    if (me == 0 || coop_wtalk_talker(a, kind) != me)
        return 0;
    switch (kind) {
    case WTALK_KIND_TOAD: return ((daKinopio_c *)a)->m_state == WTALK_TOAD_TALK;
    case WTALK_KIND_BUDDY: return ((daRedBombhei_c *)a)->m_state != WTALK_BUDDY_IDLE;
    }
    return 0;
}
static void coop_wtalk_keep(dActor_c *a, int kind, u8 *pre) {
    switch (kind) {
    case WTALK_KIND_TOAD: pre[0] = ((daKinopio_c *)a)->m_talk_finished; pre[1] = (u8)((daKinopio_c *)a)->mMessageID; break;
    case WTALK_KIND_BUDDY: pre[0] = ((daRedBombhei_c *)a)->m_cutscene_step; pre[1] = ((daRedBombhei_c *)a)->m_cannon_opened; break;
    }
}
static dCc_c *coop_wtalk_cc(dActor_c *a, int kind) {
    switch (kind) {
    case WTALK_KIND_TOAD: return &((daKinopio_c *)a)->m_collider;
    case WTALK_KIND_BUDDY: return &((daRedBombhei_c *)a)->md_cc_ac_c;
    }
    return 0;
}
/* the touch of a puppet on an NPC's collider: its console's, never a talk here (all: ours too, put busy) */
static void coop_wtalk_untouch(dCc_c *cc, int all) {
    dActor_c *o;
    if (cc == 0 || !(cc->hit_flags & DCC_TOUCHED))
        return;
    if (!all && ((o = dActor_c::find_with_id(cc->other_owner)) == 0 || !coop_world_is_puppet(o)))
        return;
    cc->hit_flags &= ~DCC_TOUCHED;
    WTALK_ST(9);
}

/* ---- a star out (ours, or a STAR of another) ---- */
static int coop_wtalk_star_near(u8 id, const FxVec3 *p) {
    dActor_c *s;
    for (s = dActor_c::find_with_actor_id(PROFILE_STAR, 0); s != 0; s = dActor_c::find_with_actor_id(PROFILE_STAR, s)) {
        s32 dx = (s->m_pos.x - p->x) >> 12, dz = (s->m_pos.z - p->z) >> 12;
        if (((daStar_c *)s)->mStarID == id && !s->should_be_killed && dx * dx + dz * dz < WTALK_STAR_NEAR * WTALK_STAR_NEAR)
            return 1;
    }
    return 0;
}

/* ---- busy here, for the shown talker's talk (the NPC's own code goes on, harmless) ---- */
static void coop_wtalk_face(dActor_c *a, daPly_c *t, s16 step) {
    FxVec3 tp = t->m_pos;
    approach_linear(a->m_angle.y, vec3_horz_angle(&a->m_pos, &tp), step);
}
static void coop_wtalk_busy(dActor_c *a, int kind, CoopWtalkRec *r, daPly_c *t) {
    int first = !r->busy;
    r->busy = 1;
    WTALK_ST(10);
    coop_wtalk_untouch(coop_wtalk_cc(a, kind), 1); /* (no talk of ours while it lasts) */
    switch (kind) {
    case WTALK_KIND_TOAD: {
        daKinopio_c *k = (daKinopio_c *)a;
        if (first) {
            k->set_state(WTALK_TOAD_TALK); /* its talk pose (st_talk_init)... */
            k->m_state = WTALK_TOAD_WAIT;  /* ...its idle's code (nothing with no touch): no box, no star, no music here */
        }
        k->m_talk_player = t;
        coop_wtalk_face(a, t, DEG(11.25));
        break;
    }
    case WTALK_KIND_BUDDY: {
        daRedBombhei_c *b = (daRedBombhei_c *)a;
        if (b->m_state != WTALK_BUDDY_IDLE)
            break; /* (a scene of ours: never here, coop_wtalk_ours) */
        b->m_talk_player = t;
        coop_wtalk_face(a, t, DEG(11.25));
        break;
    }
    }
}
static void coop_wtalk_unbusy(dActor_c *a, int kind, CoopWtalkRec *r) {
    r->busy = 0;
    if (kind == WTALK_KIND_TOAD)
        ((daKinopio_c *)a)->set_state(WTALK_TOAD_WAIT);
}

/* ---- who it shows: the talks we know of ---- */
static void coop_wtalk_pick(CoopWtalkRec *r) {
    int k, me = s_w.s.me & 3;
    if (r->shown != COOP_AID_NONE && r->shown != me && (r->talkers >> r->shown & 1))
        return;
    r->shown = COOP_AID_NONE;
    r->ruled = 0;
    r->age = 0;
    if (r->first != COOP_AID_NONE && r->first != me && (r->talkers >> r->first & 1)) {
        r->shown = r->first;
        return;
    }
    for (k = 0; k < 4; k++)
        if (k != me && (r->talkers >> k & 1)) {
            r->shown = (u8)k;
            return;
        }
}
static void coop_wtalk_talk_on(CoopWtalkRec *r, int aid) {
    int had = r->talkers;
    if (r->talkers == 0)
        r->first = (u8)aid;
    r->talkers |= (u8)(1 << aid);
    /* two talks at once: the authority's ruling, the first it knew */
    if (coop_world_am_authority() && (had & ~(1 << aid)) != 0 && r->first != (u8)aid && r->first != COOP_AID_NONE) {
        coop_wtalk_send(r->key, WTALK_RULE, r->first, 0);
        WTALK_ST(4);
        r->shown = r->first;
        r->ruled = 1;
    }
    coop_wtalk_pick(r);
}
static void coop_wtalk_talk_off(CoopWtalkRec *r, int aid) {
    r->talkers &= (u8)~(1 << aid);
    if (r->talkers == 0)
        r->first = COOP_AID_NONE;
    else if (r->first == (u8)aid) {
        int k;
        for (k = 0; k < 4; k++)
            if (r->talkers >> k & 1) {
                r->first = (u8)k;
                break;
            }
    }
    if (r->shown == (u8)aid)
        r->shown = COOP_AID_NONE;
    coop_wtalk_pick(r);
}
/* the talk it shows, before its update: its talker's player (0: none; a talker gone, its talk too) */
static daPly_c *coop_wtalk_shown(CoopWtalkRec *r) {
    while (r->shown != COOP_AID_NONE) {
        daPly_c *t = coop_world_player(r->shown);
        if (t != 0 && (s_w.s.mask >> r->shown & 1) && ++r->age <= WTALK_SAFE)
            return t;
        WTALK_ST(11);
        coop_wtalk_talk_off(r, r->shown);
    }
    return 0;
}
/* our player's talk with it, after its update: START out as it starts, END as it ends (and,
   between, what the update gave: gave, the NPC's) */
static void coop_wtalk_mine(CoopWtalkRec *r, int kind, int ours, int talker_ours, dActor_c *a,
                         void (*gave)(dActor_c *a, int kind, CoopWtalkRec *r)) {
    int me = s_w.s.me & 3;
    if (ours && !r->mine) {
        r->mine = 1;
        coop_wtalk_send(r->key, WTALK_START, 0, 0);
        WTALK_ST(0);
        WTALK_F(0);
        coop_wtalk_talk_on(r, me);
        coop_log(471, kind, r->key, r->talkers);
    }
    if (r->mine || talker_ours)
        gave(a, kind, r);
    if (!ours && r->mine) {
        r->mine = 0;
        coop_wtalk_send(r->key, WTALK_END, 0, 0);
        WTALK_ST(1);
        coop_wtalk_talk_off(r, me);
        coop_log(472, kind, r->key, r->talkers);
    }
}

/* ---- rewards: ours out (what the NPC's update gave), theirs put out here ---- */
/* a STAR of another's: 1 the first here, or one put out again (the caller sets its NPC's fields then). The
   mother penguin's or the snowman head's after the first (one baby, one body: never two gives at once), none of its
   number near (its star taken long ago): given again, its giver back in the level with a world of its own: out here
   too (WP-S, for G5's CCM 2). Toad's stays once everywhere (two talks at once) */
static int coop_wtalk_star_in(dActor_c *a, int kind, CoopWtalkRec *r, const CoopWorldEv *e) {
    FxVec3 p;
    u8 param = (u8)(e->arg[1] & 0x7f);
    int first = !(r->out & 1);
    if (!first && kind < WTALK_KIND_MOTHER) {
        WTALK_ST(8);
        return 0;
    }
    r->out |= 1;
    if (kind == WTALK_KIND_TOAD) {
        daKinopio_c *k = (daKinopio_c *)a;
        k->m_talk_finished = 1; /* (its own talk gives none now) */
        k->mMessageID++;        /* (its words after the star, as its talker's Toad) */
    }
    p.x = (s32)(s16)coop_w_get16(e->arg + 2) << 12;
    p.y = (s32)(s16)coop_w_get16(e->arg + 4) << 12;
    p.z = (s32)(s16)coop_w_get16(e->arg + 6) << 12;
    if (coop_wtalk_star_near((u8)(param & 15), &p)) {
        WTALK_ST(8);
        return first;
    }
    dActor_c::spawn(PROFILE_STAR, param, p, 0, a->m_area_id, -1);
    WTALK_ST(7);
    WTALK_F(3);
    coop_log(470, kind, param, p.x >> 12);
    return 1;
}
static void coop_wtalk_cannon_in(dActor_c *a, CoopWtalkRec *r) {
    dActor_c *s;
    ((daRedBombhei_c *)a)->m_cannon_opened = 1;
    for (s = dActor_c::find_with_actor_id(PROFILE_CANNON_SHUTTER, 0); s != 0; s = dActor_c::find_with_actor_id(PROFILE_CANNON_SHUTTER, s)) {
        daObjCannonShutter_c *sh = (daObjCannonShutter_c *)s;
        if ((s->create_param & WTALK_SHUTTER_PARAM_MASK) == 1 && sh->m_cannon_open == 0 && sh->m_opening == 0)
            sh->start_opening(); /* (as its talker's buddy's scene opens it there) */
    }
    if (!is_cannon_open_in_cur_level())
        open_cannon_in_cur_level();
    if (!(r->out & 2)) {
        WTALK_ST(7);
        WTALK_F(3);
    }
    r->out |= 2;
}
/* a star of ours out (its NPC's update gave it), once */
static void coop_wtalk_star_out(CoopWtalkRec *r, u8 param, const FxVec3 *p) {
    if (r->out & 1)
        return; /* (out already: another's came first) */
    r->out |= 1;
    coop_wtalk_send(r->key, WTALK_STAR, param, p);
    WTALK_ST(6);
    WTALK_F(2);
}
/* after its update, our player its talker: what it gave goes out */
static void coop_wtalk_gave(dActor_c *a, int kind, CoopWtalkRec *r) {
    const u8 *pre = r->pre;
    if (kind == WTALK_KIND_TOAD) {
        daKinopio_c *k = (daKinopio_c *)a;
        if (pre[0] == 0 && k->m_talk_finished != 0 && (u8)k->mMessageID != pre[1] && k->mStarID != 0xff) {
            FxVec3 p = a->m_pos;
            p.y += FX32_CONST(200);
            coop_wtalk_star_out(r, (u8)(k->mStarID | WTALK_TOAD_STAR_FLAG), &p);
        }
    } else {
        daRedBombhei_c *b = (daRedBombhei_c *)a;
        if (!(r->out & 2) && ((pre[0] == WTALK_BUDDY_OPEN_SHUTTER && b->m_cutscene_step == WTALK_BUDDY_WAIT_SHUTTER && b->m_state == 2) ||
                              (pre[1] == 0 && b->m_cannon_opened != 0))) { /* (once: the shutter's start, or its scene's end) */
            r->out |= 2;
            coop_wtalk_send(r->key, WTALK_CANNON, 0, 0);
            WTALK_ST(6);
            WTALK_F(2);
        }
    }
}

/* ---- the hooks: before and after an NPC's update (coop_talk_npc, coop_talk_after) ---- */
/* the mother penguin, the snowman's body and head: their code is in Cool, Cool Mountain's overlay
   (coop_lv10_wpt, below): their class's event (the core's answer, asked each time: none kept),
   here with a local code (WTALK_PRE, WTALK_POST) from no aid; the head's, its body's class.
   0: not loaded (out of its level) */
static int coop_wtalk_lv(dActor_c *a, int kind, u8 code) {
    const CoopWorldClass *c = coop_world_class(kind == WTALK_KIND_HEAD ? (u16)PROFILE_BIG_SNOWMAN_BODY : a->actor_id_value);
    CoopWorldEv e;
    if (c == 0 || c->event == 0)
        return 0;
    e.type = COOP_WEV_CLASS;
    e.from = COOP_AID_NONE;
    e.wid = COOP_WID_NONE;
    e.arg[0] = code;
    c->event(a, &e);
    return 1;
}
/* coop_talk_npc (coop_talk.cpp), before the update of an actor of ours: 1 coop_wtalk_after after it,
   0 nothing more, -1 not one of its NPCs */
extern "C" int coop_wtalk_npc(dActor_c *a) {
    int kind = coop_wtalk_kind(a->actor_id_value);
    CoopWtalkRec *r;
    daPly_c *t;
    s_wtalk.cur = 0;
    if (kind == WTALK_KIND_NONE)
        return -1; /* (not one of WP-T's: coop_talk_npc's own) */
    if (!s_w.on)
        return 0;
    if (kind >= WTALK_KIND_MOTHER) {
        s_wtalk.curR = 0;
        (void)coop_wtalk_lv(a, kind, WTALK_PRE); /* (its record, if it has one: s_wtalk.curR) */
        r = s_wtalk.curR;
    } else {
        u16 key = coop_world_wid(a);
        coop_wtalk_untouch(coop_wtalk_cc(a, kind), 0);
        if (key == COOP_WID_NONE || (r = coop_wtalk_rec(key, 1)) == 0)
            return 0;
        if (coop_wtalk_ours(a, kind)) {
            r->busy = 0; /* (our talk with it: its own code, untouched) */
            g_closest_player_cache = g_players[0]; /* (it faces its talker: a puppet as near turned it away) */
        } else if ((t = coop_wtalk_shown(r)) != 0) {
            coop_wtalk_busy(a, kind, r, t);
            g_closest_player_cache = t; /* (the Toad's head, the Bob-omb's turn: to the talker shown) */
        } else if (r->busy)
            coop_wtalk_unbusy(a, kind, r);
        coop_wtalk_keep(a, kind, r->pre);
    }
    if (r == 0)
        return 0;
    s_wtalk.cur = a;
    s_wtalk.curR = r;
    s_wtalk.curUid = a->unique_id;
    return 1;
}
/* coop_talk_after: right after its update */
extern "C" void coop_wtalk_after(void) {
    dActor_c *a = s_wtalk.cur;
    CoopWtalkRec *r = s_wtalk.curR;
    int kind;
    s_wtalk.cur = 0;
    if (a == 0 || r == 0 || a->unique_id != s_wtalk.curUid || !s_w.on)
        return;
    kind = coop_wtalk_kind(a->actor_id_value);
    if (kind >= WTALK_KIND_MOTHER)
        (void)coop_wtalk_lv(a, kind, WTALK_POST);
    else
        coop_wtalk_mine(r, kind, coop_wtalk_ours(a, kind), coop_wtalk_talker(a, kind) == g_players[0], a, coop_wtalk_gave);
}

/* ---- its events (its class's event: COOP_WEV_CLASS on its wid) ---- */
/* an event's record (0: not one of WP-T's, its NPC not here, or no room) */
static CoopWtalkRec *coop_wtalk_ev_rec(dActor_c *a, const CoopWorldEv *e) {
    if (a == 0 || e->type != COOP_WEV_CLASS || e->arg[0] < WTALK_START || e->arg[0] > WTALK_JUMP || e->from > 3)
        return 0;
    return coop_wtalk_rec((u16)(e->wid | (e->arg[1] & 0x80 ? WTALK_HEAD : 0)), 1);
}
/* START, END, RULE: every NPC's */
static void coop_wtalk_ev_talk(CoopWtalkRec *r, int kind, const CoopWorldEv *e) {
    switch (e->arg[0]) {
    case WTALK_START:
        WTALK_ST(2);
        WTALK_F(1);
        coop_wtalk_talk_on(r, e->from);
        coop_log(473, kind, e->from, r->shown);
        break;
    case WTALK_END:
        WTALK_ST(3);
        coop_wtalk_talk_off(r, e->from);
        coop_log(474, kind, e->from, r->shown);
        break;
    case WTALK_RULE: {
        int w = e->arg[1] & 3;
        WTALK_ST(5);
        r->first = (u8)w;
        if (r->talkers >> w & 1 && w != (s_w.s.me & 3)) {
            r->shown = (u8)w;
            r->ruled = 1;
            r->age = 0;
        }
        break;
    }
    }
}
static void coop_wtalk_class_event(dActor_c *a, const CoopWorldEv *e) {
    CoopWtalkRec *r;
    int kind;
    if ((e->arg[1] & 0x80) || (r = coop_wtalk_ev_rec(a, e)) == 0)
        return;
    kind = coop_wtalk_kind(a->actor_id_value);
    coop_wtalk_ev_talk(r, kind, e);
    if (e->arg[0] == WTALK_STAR)
        (void)coop_wtalk_star_in(a, kind, r, e);
    else if (e->arg[0] == WTALK_CANNON && kind == WTALK_KIND_BUDDY)
        coop_wtalk_cannon_in(a, r);
}

/* each frame (coop_world_pkg_frame): a new level or session, all anew */
static void coop_wtalk_frame(void) { coop_wtalk_sync(); }

/* ---- the mother penguin, the big snowman: Cool, Cool Mountain's only, in its overlay (SNOW_MT's,
   CORE-API.md §10): their class (cls) and its event: the others' events, and (local, from no aid:
   coop_wtalk_lv) right before and right after their update what coop_wtalk_npc and coop_wtalk_after do
   for Toad. Nothing const here (.rodata is resident), no switch (no table). ---- */
extern CoopLvPkg coop_lv10_wpt;
#pragma section coop_lv10 begin /* (declared in coop_world.h) */
static u16 s_wtalk_lv10_body1; /* the snowman body's wid + 1, the key of its head's events (0: none yet; 0 at each load) */
static u8 s_wtalk_lv10_held; /* 1: its head held past its star for another's talk, none out yet (coop_wtalk_lv10_frame) */
static daPly_c *coop_wtalk_lv10_talker(dActor_c *a, int kind) {
    if (kind == WTALK_KIND_MOTHER)
        return ((daPgMthr_c *)a)->m_player;
    if (kind == WTALK_KIND_BODY)
        return ((daBgSnmBdy_c *)a)->m_talk_player;
    return ((daBgSnmHed_c *)a)->m_talk_player;
}
/* 1: our player's talk with it is on (its box, its star's scene) */
static int coop_wtalk_lv10_ours(dActor_c *a, int kind) {
    if (g_players[0] == 0 || coop_wtalk_lv10_talker(a, kind) != g_players[0])
        return 0;
    if (kind == WTALK_KIND_MOTHER) {
        daPgMthr_c *m = (daPgMthr_c *)a;
        return m->m_current_state_id == WTALK_MTHR_TALK && m->m_talk_step >= 1 && m->m_talk_step < WTALK_MTHR_COOLDOWN;
    }
    if (kind == WTALK_KIND_BODY) {
        daBgSnmBdy_c *b = (daBgSnmBdy_c *)a;
        return b->m_state_value == WTALK_BDY_TALK && b->m_substate < 2;
    }
    {
        daBgSnmHed_c *h = (daBgSnmHed_c *)a;
        return h->m_state_value == WTALK_HED_TALK || (h->m_state_value == WTALK_HED_GIVE && h->m_substate >= 1 && h->m_substate < WTALK_HED_DONE);
    }
}
static void coop_wtalk_lv10_keep(dActor_c *a, int kind, u8 *pre) {
    if (kind == WTALK_KIND_MOTHER) {
        pre[0] = ((daPgMthr_c *)a)->m_gave_star;
        pre[1] = ((daPgMthr_c *)a)->m_holding_baby;
    } else if (kind == WTALK_KIND_BODY)
        pre[0] = (u8)((daBgSnmBdy_c *)a)->m_state_value;
    else {
        pre[0] = (u8)((daBgSnmHed_c *)a)->m_state_value;
        pre[1] = ((daBgSnmHed_c *)a)->m_substate;
    }
}
static void coop_wtalk_lv10_busy(dActor_c *a, int kind, CoopWtalkRec *r, daPly_c *t) {
    int first = !r->busy;
    r->busy = 1;
    WTALK_ST(10);
    if (kind == WTALK_KIND_MOTHER) {
        daPgMthr_c *m = (daPgMthr_c *)a;
        coop_wtalk_untouch(&m->md_cc_ac_c, 1); /* (no talk of ours while it lasts) */
        if (m->m_current_state_id != WTALK_MTHR_TALK) {
            m->m_player = t;
            m->change_state(WTALK_MTHR_TALK);
        }
        m->m_player = t; /* (its head looks at it: state_talk_update) */
        m->m_talk_step = WTALK_MTHR_COOLDOWN; /* its cooldown's code, held: no talk, no star, no drop here */
        m->m_talk_timer = WTALK_MTHR_TIMER;
        coop_wtalk_face(a, t, WTALK_MTHR_TURN);
    } else if (kind == WTALK_KIND_BODY) {
        daBgSnmBdy_c *b = (daBgSnmBdy_c *)a;
        if (first && b->m_state_value != WTALK_BDY_TALK) {
            if (b->m_state_value != WTALK_BDY_WAIT) { /* (its roll here not over yet: home, as its respawn) */
                b->m_pos = b->m_home_pos;
                b->m_angle.x = b->m_prev_angle.x = b->m_home_angle_x;
                b->m_angle.y = b->m_prev_angle.y = b->m_home_angle_y;
                b->m_angle.z = b->m_prev_angle.z = b->m_home_angle_z;
                b->set_state(WTALK_BDY_WAIT);
            }
            b->set_state(WTALK_BDY_TALK);
        }
        b->m_talk_player = t;
        if (b->m_state_value == WTALK_BDY_TALK) {
            b->m_substate = 2; /* the wait after its box, held: it rolls WTALK_BDY_TALK_WAIT frames after END, as there */
            b->m_state_timer = WTALK_BDY_TALK_WAIT;
        }
    } else {
        daBgSnmHed_c *h = (daBgSnmHed_c *)a;
        if (h->m_state_value == WTALK_HED_CRY)
            h->m_state_timer = WTALK_HED_TALK_WAIT; /* (its next talk waits) */
        else if (h->m_state_value == WTALK_HED_GIVE && h->m_substate == 0) {
            h->m_substate = WTALK_HED_DONE; /* (its star is the talker's: STAR) */
            s_wtalk_lv10_held = 1;
        }
    }
}
static void coop_wtalk_lv10_unbusy(dActor_c *a, int kind, CoopWtalkRec *r) {
    r->busy = 0;
    if (kind == WTALK_KIND_BODY) {
        daBgSnmBdy_c *b = (daBgSnmBdy_c *)a;
        /* its wait after the box from its talker's frame on: it rolls at the frame
           it rolls there (a 2-3 frame late start was 100-200 units behind all the way) */
        if (b->m_state_value == WTALK_BDY_TALK && b->m_substate == 2 && r->lag != 0)
            b->m_state_timer = (s16)(r->lag < WTALK_BDY_TALK_WAIT ? WTALK_BDY_TALK_WAIT + 1 - r->lag : 1);
        r->lag = 0;
    } else if (kind == WTALK_KIND_HEAD) {
        daBgSnmHed_c *h = (daBgSnmHed_c *)a;
        if (h->m_state_value == WTALK_HED_GIVE && h->m_substate == WTALK_HED_DONE && !(r->out & 1))
            h->m_substate = 0; /* (no star came: ours may talk) */
        s_wtalk_lv10_held = 0;
    } /* (the mother's cooldown runs out on its own, as there: its stand clears m_player) */
}
/* what its update gave our player's talk: out */
static void coop_wtalk_lv10_gave(dActor_c *a, int kind, CoopWtalkRec *r) {
    const u8 *pre = r->pre;
    if (kind == WTALK_KIND_MOTHER) {
        daPgMthr_c *m = (daPgMthr_c *)a;
        if (pre[0] == 0 && m->m_gave_star != 0)
            coop_wtalk_star_out(r, (u8)((a->create_param & 15) | WTALK_STAR_NO_MARKER), &a->m_pos);
        if (pre[1] == 0 && m->m_holding_baby != 0)
            coop_wtalk_send(r->key, WTALK_BITS, (u8)(m->m_gave_star | m->m_holding_baby << 1), 0);
    } else if (kind == WTALK_KIND_BODY) {
        daBgSnmBdy_c *b = (daBgSnmBdy_c *)a;
        if ((pre[0] == WTALK_BDY_ROLL || pre[0] == WTALK_BDY_OFF) && b->m_state_value == WTALK_BDY_JUMP)
            coop_wtalk_send(r->key, WTALK_JUMP, 1, 0);
        else if (pre[0] == WTALK_BDY_ROLL && b->m_state_value == WTALK_BDY_OFF)
            coop_wtalk_send(r->key, WTALK_JUMP, 0, 0);
    } else {
        daBgSnmHed_c *h = (daBgSnmHed_c *)a;
        if (h->m_state_value == WTALK_HED_GIVE && pre[0] == WTALK_HED_GIVE && pre[1] == 2 && h->m_substate == WTALK_HED_DONE)
            coop_wtalk_star_out(r, (u8)((a->create_param & 15) | WTALK_STAR_NO_MARKER), &a->m_pos);
    }
}
/* right before its update (coop_wtalk_npc): its record in s_wtalk.curR (0: none) */
static void coop_wtalk_lv10_pre(dActor_c *a, int kind) {
    CoopWtalkRec *r;
    daPly_c *t;
    u16 key;
    if (kind == WTALK_KIND_MOTHER) {
        coop_wtalk_untouch(&((daPgMthr_c *)a)->md_cc_ac_c, 0);
        key = coop_world_wid(a);
    } else {
        g_closest_player_cache = g_players[0]; /* (its forced talks: our player's only, theirs on their consoles) */
        if (kind == WTALK_KIND_BODY) {
            key = coop_world_wid(a);
            s_wtalk_lv10_body1 = (u16)(key + 1);
        } else
            key = s_wtalk_lv10_body1 != 0 ? (u16)((s_wtalk_lv10_body1 - 1) | WTALK_HEAD) : COOP_WID_NONE;
    }
    if (key == COOP_WID_NONE || (r = coop_wtalk_rec(key, 1)) == 0)
        return;
    if (coop_wtalk_lv10_ours(a, kind))
        r->busy = 0; /* (our talk with it: its own code, untouched) */
    else if ((t = coop_wtalk_shown(r)) != 0)
        coop_wtalk_lv10_busy(a, kind, r, t);
    else if (r->busy)
        coop_wtalk_lv10_unbusy(a, kind, r);
    if (kind == WTALK_KIND_BODY) {
        /* its way at its path's end is its talker's (JUMP): one shown here never reaches it */
        daBgSnmBdy_c *b = (daBgSnmBdy_c *)a;
        if (b->m_talk_player != g_players[0] && b->m_state_value == WTALK_BDY_ROLL)
            b->m_player_reached_path = 0;
    } else if (kind == WTALK_KIND_HEAD && (r->out & 1) && ((daBgSnmHed_c *)a)->m_state_value == WTALK_HED_GIVE) {
        ((daBgSnmHed_c *)a)->m_substate = WTALK_HED_DONE; /* (a star of another's out here, none of its own) */
        s_wtalk_lv10_held = 0;
    }
    coop_wtalk_lv10_keep(a, kind, r->pre);
    s_wtalk.curR = r;
}
static void coop_wtalk_lv10_event(dActor_c *a, const CoopWorldEv *e) {
    CoopWtalkRec *r;
    int kind;
    if (e->from == COOP_AID_NONE) { /* (local: around its update, coop_wtalk_lv) */
        kind = coop_wtalk_kind(a->actor_id_value);
        if (e->arg[0] == WTALK_PRE)
            coop_wtalk_lv10_pre(a, kind);
        else if (e->arg[0] == WTALK_POST && s_wtalk.curR != 0)
            coop_wtalk_mine(s_wtalk.curR, kind, coop_wtalk_lv10_ours(a, kind), coop_wtalk_lv10_talker(a, kind) == g_players[0], a, coop_wtalk_lv10_gave);
        return;
    }
    if (e->arg[1] & 0x80)
        a = dActor_c::find_with_actor_id(PROFILE_BIG_SNOWMAN_HEAD, 0); /* (the head's: on its body's id) */
    if ((r = coop_wtalk_ev_rec(a, e)) == 0)
        return;
    kind = coop_wtalk_kind(a->actor_id_value);
    coop_wtalk_ev_talk(r, kind, e);
    if (e->arg[0] == WTALK_END && kind == WTALK_KIND_BODY) {
        s32 lag = (s16)(u16)(coop_world_clock() - (s32)coop_w_get16(e->arg + 2));
        r->lag = (u8)(lag <= 0 ? 1 : lag > 60 ? 60 : lag);
    } else if (e->arg[0] == WTALK_STAR) {
        if (!coop_wtalk_star_in(a, kind, r, e))
            return;
        if (kind == WTALK_KIND_MOTHER)
            ((daPgMthr_c *)a)->m_gave_star = 1;
        else if (kind == WTALK_KIND_HEAD && ((daBgSnmHed_c *)a)->m_state_value == WTALK_HED_GIVE) {
            ((daBgSnmHed_c *)a)->m_substate = WTALK_HED_DONE;
            s_wtalk_lv10_held = 0;
        }
    } else if (e->arg[0] == WTALK_BITS && kind == WTALK_KIND_MOTHER) {
        ((daPgMthr_c *)a)->m_gave_star |= (u8)(e->arg[1] & 1);
        ((daPgMthr_c *)a)->m_holding_baby |= (u8)(e->arg[1] >> 1 & 1);
    } else if (e->arg[0] == WTALK_JUMP && kind == WTALK_KIND_BODY) {
        daBgSnmBdy_c *b = (daBgSnmBdy_c *)a;
        if (b->m_talk_player == g_players[0] && b->m_state_value != WTALK_BDY_WAIT)
            return; /* (its roll is ours: our way) */
        if ((e->arg[1] & 1) && (b->m_state_value == WTALK_BDY_ROLL || b->m_state_value == WTALK_BDY_OFF))
            b->set_state(WTALK_BDY_JUMP); /* (it heads for its landing from where it is: lands there exactly) */
        else if (!(e->arg[1] & 1) && b->m_state_value == WTALK_BDY_ROLL)
            b->set_state(WTALK_BDY_OFF);
    }
}
/* their classes (the core asks each time: none kept out of the overlay) */
static CoopWorldClass s_wtalk_lv10_cls[2] = {
    {PROFILE_PENGUIN_MOTHER, 0, 0, 0, 0, coop_wtalk_lv10_event, 0},
    {PROFILE_BIG_SNOWMAN_BODY, 0, 0, 0, 0, coop_wtalk_lv10_event, 0}};
static const CoopWorldClass *coop_wtalk_lv10_cls(u16 profile) {
    return profile == PROFILE_PENGUIN_MOTHER ? &s_wtalk_lv10_cls[0] : profile == PROFILE_BIG_SNOWMAN_BODY ? &s_wtalk_lv10_cls[1] : 0;
}
static void coop_lv10_g7a_frame(void); /* (G7a: the slide's star, w_g7a_lv.inc; declared in this section: its code in it) */
static int coop_lv10_g7a_level_in(const CoopWorldEv *e); /* (G7a's key 0x5a: the slide's star where it landed) */
/* each frame (the package's): a head held for another's talk when the world went off before its star (that
   talker gone, or we left them) let go, as unbusy does, for our player's talk; none held alone (WP-S 29/12,
   x152, WP-C's found: at 2 players its star never came again for the visit) */
static void coop_wtalk_lv10_frame(void) {
    if (s_wtalk_lv10_held && !coop_world_on()) {
        daBgSnmHed_c *h = (daBgSnmHed_c *)dActor_c::find_with_actor_id(PROFILE_BIG_SNOWMAN_HEAD, 0);
        s_wtalk_lv10_held = 0;
        if (h != 0 && h->m_state_value == WTALK_HED_GIVE && h->m_substate == WTALK_HED_DONE)
            h->m_substate = 0; /* (no star came: ours may talk) */
    }
    coop_lv10_g7a_frame();
}
CoopLvPkg coop_lv10_wpt = {COOP_LV_MAGIC, SUBLEVEL_SNOW_MT, {0, 0, 0}, coop_wtalk_lv10_cls, coop_wtalk_lv10_frame, 0,
                           coop_lv10_g7a_level_in, 0, 0, 0};
#pragma section coop_lv10 end
