/* coop_world/w_mount.inc: WP-H, the mounts and the carriers with no lockstep
   (1.4): Hoot (OWL), Dorrie (DOSSY), the cage's Ukiki (MONKEY_STAR) and, by
   it, its cage (HM_BASKET). A part of classes.inc (coop_world.cpp, Thumb: s_w and
   G6's w_ride.inc are in reach; one function in ARM, coop_wph_release_owl,
   for mods/player_states.cpp's branch).

   The rule: what carries a player is that player's console's (A): its rider
   steers it, the others' copies follow.

   Hoot. Its rider hangs from it (st_owl: the player's own state flies, the
   owl only follows its hands, follow_rider_matrix). Its rider's record says
   it holds the owl (heldWid, the world block's bytes 8-9): each other
   console puts its copy in that puppet's hands (the puppet's m_held_obj, so
   its draw makes the hands' matrix the owl reads, and get_owl_grip_state
   answers from the truth's state) and sets it carrying that puppet; when
   the record says otherwise, the puppet's hands let it go and the copy goes
   home by itself (retail: its grip gone). A puppet never lets go here at a
   wall (coop_wph_release_owl: its own console's update does). Two players
   hanging from it at once (each grabbed before the other's record came):
   its decider's holds (the first claim, the authority's ruling), else the
   lower aid's; the other lets go. Its wake (a climber at its tree) is its
   waker's: out with its anchor (COOP_WPH_OWL_WAKE), the copies elsewhere
   wake there, the waker's puppet the one they wait on to talk (G7a: a
   puppet never talks here). Asleep, it takes the height of its nearest
   player if climbing (update_dormant), and a puppet never climbs here: a
   climber's console claims it, and asleep its snapshots go out too, a
   player near it or not (COOP_WCF_ALWAYS: CCM's is 8,000 units from its
   trees), so every console has its decider's height (G12's scanner, CCM
   4P, 27/12: 67.6 s at two heights, unseen, its wake then from there).
   Its talk is its talker's console's (the owner from then, a claim); the
   others show it turned to the talker's puppet. Its hover (a random wander)
   comes from its decider's snapshots (its last claimer's: a touch, a wake,
   a talk, a grab; no COOP_WCF_NEAREST handover, or its talker's talk went
   to the nearest player's console), each wander's next way drawn alike everywhere
   between them (G7a's shared seed: the wander it had, the same everywhere), its way
   home is the same everywhere.

   Dorrie: Hazy Maze Cave's only (its code in that level's overlay,
   coop_lv13_wph: CORE-API.md §10). A platform its rider steers (it swims
   the way its rider faces; G6 carries the puppets on it everywhere, with
   no stood_on call: it is not one of G6's pure carriers, 1f0beb9, so a
   copy sees no puppet on its head or back and its decider's snapshots say
   it all): ours while our player stands on it and its decider's does
   not, and ours too when our player stands on its lowered head and its
   decider's player is not there (the lift is its head rider's: its no
   control and its end are its own console's). Its decider sends its state
   every frame while anyone rides it (x, z, angle, speed, turn, its state
   and step, its animation's frame), every 8 frames otherwise, a player
   near it or not (COOP_WCF_ALWAYS, l7: its lake is seen from far off,
   and a copy out of phase, a member's come late from its spawn, was put
   in place only once a player came within COOP_WNEAR of its decider's);
   the others ease to it, their copy never raising its head on its own
   (its decider does), and never touched while their own player is the
   one it lifts
   (a forced state there would leave that player in its no control: a
   softlock). The Wario cap on its head (star 1, DOSSY_CAP): our player's
   to take here (a puppet's touch is its own console's); taken, it is gone
   everywhere (COOP_WPH_DSY_CAP, and a bit of the snapshot for a member come
   late); the cap it leaves, and the taker's new form, are WP-K's.

   The cage's Ukiki: Tall, Tall Mountain's only (that level's overlay,
   coop_lv22_wph). Grabbed and held by G5 (the grab token, its holder's);
   its holder's yes to its question (or Yoshi's) sends it to the cage
   (COOP_WPH_MKY_CAGE, its place): every copy runs its path from there. Its
   talk at the cage is its talker's (the closest player there: G7a, a
   puppet never talks); its end goes out (COOP_WPH_MKY_TALKED), the copies
   still waiting for a talk jump onto the cage then. Each copy pushes its
   own cage off and its own star comes out of it (WP-S: one star for all,
   by its number: the cage has no line of its own). Our player's talk there
   ends by our player even when a puppet comes nearer meanwhile (retail asks
   its closest player each frame: our player's box would wait for good).
   The camera rule (user 26/12, coop_native/cine.inc): the star the cage lets
   out when it lands flies with retail's cinematic (the camera on it, the
   players held) on its talker's console only, the one whose talk sent Ukiki
   onto it; each copy of the cage carries that player (COOP_ACTOR_CINE, ours
   at our talk's end, the sender's at its TALKED), its star born in its
   update takes it.

   The events are COOP_WEV_CLASS ones, each class's own codes (0x50..0x5f;
   0xf0.. are G5's, on any class):
     0x50 WAKE   (owl) arg[1..6] its anchor (x, y, z: units)
     0x51 CAP    (Dorrie) the Wario cap on its head taken (touched, or eaten by Yoshi)
     0x58 CAGE   (Ukiki) its holder said yes: arg[1..6] where (x, y, z)
     0x59 TALKED (Ukiki) its talk at the cage over: arg[1..6] where, arg[7] its angle >> 8
   Codes 0xf0.. on Ukiki's id are G5's (coop_world_held_event). */
#include "game/actors/npc/hoot.h"
#include "game/actors/npc/dorrie.h"
#include "game/actors/npc/dorrie_cap.h"
#include "game/actors/enemy/ukiki.h"
#include "game/actors/enemy/klepto_condor.h" /* (the Klepto: SSL's package, at the end) */
#include "engine/file/shared_file_ref.h"
#include "engine/math/vector3.h"
#include "game/player/player_dialog_ids.h" /* (PLAYER_TALK_HELD) */

extern daPly_c::MachineState st_fall;
extern daPly_c::MachineState st_talk;
extern daPly_c *g_closest_player_cache; /* closest_player's answer, this actor (coop_sync_cull: 0 before each) */

#if COOP_LOG
/* lab counters: 0 owl wakes out 1 in 2 owl carries put on a puppet here 3 puppets' hands let go
   4 our player let go (two at once) 5 owl snapshots taken 6 owl copies woken by a snapshot
   7 Dorrie claims (rider) 8 Dorrie claims (head) 9 Dorrie snapshots out (ridden) 10 taken
   11 taken while our player is lifted (state kept) 12-16 none (the cage's Ukiki's, out of Tall, Tall
   Mountain's overlay, full since the camera rule's cage mark: its state and step say it in RAM,
   daMky_c 0x3b4 and 0x3c7) 17 Dorrie gives 18 owl talks claimed 19 Dorrie's cap taken here (out) */
u32 g_coop_wph_st[20];
#define WPH_ST(i) (g_coop_wph_st[i]++)
#else
#define WPH_ST(i) ((void)0) /* (lean, release: no counters) */
#endif

#define COOP_WPH_OWL_WAKE    0x50
#define COOP_WPH_MKY_CAGE    0x58
#define COOP_WPH_MKY_TALKED  0x59
#define COOP_WPH_SCAN        32  /* frames between two looks for our objects (each frame: the ones found) */

static void coop_wph_sync(void); /* (the level's lines put right: below) */

/* ---- our objects, found again only when gone ---- */
typedef struct CoopWphRef {
    dActor_c *a;
    u32 uid;
} CoopWphRef;
static dActor_c *coop_wph_ref(CoopWphRef *r) {
    if (r->a != 0 && (r->a->unique_id != r->uid || r->a->should_be_killed))
        r->a = 0;
    return r->a;
}
static void coop_wph_ref_set(CoopWphRef *r, dActor_c *a) {
    r->a = a;
    r->uid = a != 0 ? a->unique_id : 0;
}
/* a member's puppet here (0: none, or our own player) */
static daPly_c *coop_wph_pup(int k) {
    return (u32)k < 4 && k != (s_w.s.me & 3) && s_w.pup[k].on ? coop_world_player(k) : 0; /* (the core's: a member here) */
}
static void coop_wph_put_xyz(u8 *d, const FxVec3 *v) {
    coop_w_put16(d, (u32)(v->x >> 12));
    coop_w_put16(d + 2, (u32)(v->y >> 12));
    coop_w_put16(d + 4, (u32)(v->z >> 12));
}
static void coop_wph_send(CoopWid w, u8 code, const u8 *arg, int n) {
    CoopWorldEv e;
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_CLASS;
    e.wid = w;
    e.arg[0] = code;
    if (n > 7)
        n = 7;
    if (n > 0)
        MI_CpuCopy8(arg, e.arg + 1, (u32)n);
    coop_world_send(&e);
}

/* ======== Hoot (daOwl_c) ======== */
extern daOwl_c::MachineState s_dormant_state;
extern daOwl_c::MachineState s_owl_hover_state;
extern daOwl_c::MachineState s_owl_talk_state;
extern daOwl_c::MachineState s_carrying_state;
extern daOwl_c::MachineState s_owl_return_state;
#define COOP_WPH_OWL_SNAP    13 /* x, y, z (s16 units), its angle y, its wander's >> 8, state | talk << 3, opacity, timer, bob >> 8 */
#define COOP_WPH_OWL_EVERY   8  /* frames between two snapshots while it hovers or sleeps (and one at each change) */
#define COOP_WPH_OWL_OPAQUE  0x1f
#define COOP_WPH_OWL_DONE    2  /* its talk over (hoot.cpp's TALK_DONE): any player may grab it */
#define COOP_WPH_OWL_STEP    5  /* units a frame it hovers (update_hover) */
#define COOP_WPH_OWL_HOLD    50   /* hoot.cpp's OWL_UPDATE_HOVER_STATE_TIMER_FRAMES: a wander's frames at least */
#define COOP_WPH_OWL_NEAR    1536 /* units: the players it talks to (retail's, its waker, is by its tree: its anchor 894 from
                                     the tree's foot, its wander 400 round it) */
enum { COOP_WPH_OS_DORMANT, COOP_WPH_OS_HOVER, COOP_WPH_OS_TALK, COOP_WPH_OS_CARRY, COOP_WPH_OS_RETURN, COOP_WPH_OS_NONE };
typedef struct CoopWphOwl {
    CoopWid w;          /* its id (COOP_WID_NONE: a free line) */
    u8 st;              /* its state at our last look (COOP_WPH_OS_*) */
    u8 rider;           /* whose player hangs from it here (COOP_AID_NONE: nobody) */
    u8 anchorOk;        /* ax..az: its anchor, from its wake */
    u8 told;            /* the members its wake went to (a bit an aid) */
    u8 snapSt, climbed; /* its state | talk in our last snapshot; asleep, our player followed (its climb claimed it) */
    s16 ax, ay, az;     /* its anchor (units) */
    s32 snapF;          /* our last snapshot's frame */
    CoopWphRef ref;
} CoopWphOwl;
static struct {
    s8 level;
    u8 on;
    s32 scanF;
    CoopWphOwl owl; /* (one a level in retail: a second one runs on each console alone) */
} s_wph = {-2};
static int coop_wph_owl_st(const daOwl_c *o) {
    const daOwl_c::MachineState *s = o->m_current_state;
    if (s == &s_owl_hover_state)
        return COOP_WPH_OS_HOVER;
    if (s == &s_owl_talk_state)
        return COOP_WPH_OS_TALK;
    if (s == &s_carrying_state)
        return COOP_WPH_OS_CARRY;
    if (s == &s_owl_return_state)
        return COOP_WPH_OS_RETURN;
    if (s == &s_dormant_state)
        return COOP_WPH_OS_DORMANT;
    return COOP_WPH_OS_NONE;
}
static CoopWphOwl *coop_wph_owl_rec(CoopWid w, int make) {
    CoopWphOwl *r = &s_wph.owl;
    if (w == COOP_WID_NONE)
        return 0;
    if (r->w == w)
        return r;
    if (!make || r->w != COOP_WID_NONE)
        return 0; /* (a second owl: each console runs it alone) */
    MI_CpuClear8(r, sizeof(*r));
    r->w = w;
    r->st = COOP_WPH_OS_NONE;
    r->rider = COOP_AID_NONE;
    return r;
}
/* its decider's aid (its owner, else the authority) */
static u8 coop_wph_decider(CoopWid w) {
    u8 o = coop_world_owner(w);
    return o == COOP_AID_NONE ? s_w.auth : o;
}
static void coop_wph_owl_anchor(daOwl_c *o, const CoopWphOwl *r) {
    o->m_anchor.x = (s32)r->ax << 12;
    o->m_anchor.y = (s32)r->ay << 12;
    o->m_anchor.z = (s32)r->az << 12;
}
/* wake it here, at its waker's anchor (as update_dormant did there) */
static void coop_wph_owl_wake(daOwl_c *o, const CoopWphOwl *r, daPly_c *by) {
    coop_wph_owl_anchor(o, r);
    o->m_pos.y = o->m_anchor.y;
    o->m_prev_pos.y = o->m_pos.y;
    o->m_prev_angle.y = vec3_horz_angle(&o->m_pos, &o->m_anchor);
    o->m_angle.y = o->m_prev_angle.y;
    o->m_talk_target = by;
    o->change_state(&s_owl_hover_state);
}
static void coop_wph_owl_tell(CoopWphOwl *r) {
    u8 arg[6];
    coop_w_put16(arg, (u16)r->ax);
    coop_w_put16(arg + 2, (u16)r->ay);
    coop_w_put16(arg + 4, (u16)r->az);
    coop_wph_send(r->w, COOP_WPH_OWL_WAKE, arg, 6);
    r->told = (u8)(s_w.s.mask & 15);
    WPH_ST(0);
}
static void coop_wph_owl_put(const dActor_c *a, u8 *d) {
    const daOwl_c *o = (const daOwl_c *)a;
    CoopWphOwl *r = coop_wph_owl_rec(coop_world_wid(a), 0);
    coop_wph_put_xyz(d, &o->m_pos);
    coop_w_put16(d + 6, (u16)o->m_prev_angle.y);
    d[8] = (u8)((u16)o->m_wander_angle_y >> 8);
    d[9] = (u8)(coop_wph_owl_st(o) | (o->m_talk_state & 3) << 3);
    d[10] = o->m_opacity;
    d[11] = (u8)(o->m_state_timer > 255 ? 255 : o->m_state_timer);
    d[12] = (u8)((u32)o->m_owl_scratch >> 8);
    if (r != 0) {
        r->snapF = s_w.s.F;
        r->snapSt = d[9];
    }
}
static int coop_wph_owl_want(const dActor_c *a) {
    const daOwl_c *o = (const daOwl_c *)a;
    CoopWphOwl *r = coop_wph_owl_rec(coop_world_wid(a), 0);
    int st = coop_wph_owl_st(o);
    if (st > COOP_WPH_OS_TALK)
        return 0; /* (asleep, hovering, talking: sent; carrying: its rider's records; going home: the same everywhere) */
    return r == 0 || (u8)(st | (o->m_talk_state & 3) << 3) != r->snapSt || (u32)(s_w.s.F - r->snapF) >= COOP_WPH_OWL_EVERY;
}
static void coop_wph_owl_take(dActor_c *a, const u8 *d, s32 age) {
    daOwl_c *o = (daOwl_c *)a;
    CoopWid w = coop_world_wid(a);
    CoopWphOwl *r = (coop_wph_sync(), coop_wph_owl_rec(w, 1));
    daPly_c *p0 = g_players[0], *talker = coop_wph_pup(coop_wph_decider(w));
    int st = coop_wph_owl_st(o), sst = d[9] & 7, stalk = (d[9] >> 3) & 3;
    u8 p[COOP_WSNAP_POS];
    if (r == 0 || st == COOP_WPH_OS_CARRY || st == COOP_WPH_OS_NONE)
        return; /* (in its rider's hands: the records say where) */
    if (sst > COOP_WPH_OS_TALK || (sst == COOP_WPH_OS_DORMANT && st != COOP_WPH_OS_DORMANT))
        return; /* (carrying, going home, or asleep there and awake here: nothing to take; asleep at both: on below, its place) */
    if (st == COOP_WPH_OS_DORMANT && sst != COOP_WPH_OS_DORMANT) { /* awake there, asleep here (a wake not seen: a member come late) */
        if (!r->anchorOk) {
            r->ax = (s16)coop_w_get16(d);
            r->ay = (s16)coop_w_get16(d + 2);
            r->az = (s16)coop_w_get16(d + 4);
            r->anchorOk = 1;
        }
        coop_wph_owl_wake(o, r, talker);
        st = COOP_WPH_OS_HOVER;
        WPH_ST(6);
    }
    if (st == COOP_WPH_OS_RETURN)
        return; /* (its own way home, the same everywhere) */
    if (p0 != 0 && o->m_talk_target == p0) {
        if (stalk > o->m_talk_state)
            o->m_talk_state = (u8)stalk; /* (our own player's talk: never undone here) */
    } else {
        o->m_talk_state = (u8)stalk;
    }
    if (sst == COOP_WPH_OS_TALK && st == COOP_WPH_OS_HOVER && talker != 0) {
        o->m_talk_target = talker; /* (its talker's puppet: turned to it till that talk's truth is over) */
        o->change_state(&s_owl_talk_state);
    } else if (sst == COOP_WPH_OS_HOVER && st == COOP_WPH_OS_TALK && (p0 == 0 || o->m_talk_target != p0)) {
        o->change_state(&s_owl_hover_state);
    }
    MI_CpuCopy8(d, p, 8); /* (x, y, z, its angle: the core's position snapshot, its step below) */
    p[8] = p[9] = p[10] = 0;
    if (sst == COOP_WPH_OS_HOVER) { /* carried on by its step for age frames */
        u32 i = (u16)coop_w_get16(d + 6) >> 4;
        p[8] = (u8)(s8)((FX_SinIdx(i) * COOP_WPH_OWL_STEP) >> 12);
        p[10] = (u8)(s8)((FX_CosIdx(i) * COOP_WPH_OWL_STEP) >> 12);
        o->m_owl_scratch = (s32)((u32)d[12] << 8) + 0x200 * age; /* (its bob's phase: update_hover's step) */
    }
    coop_world_take_pos(a, p, age);
    o->m_prev_angle.y = (s16)coop_w_get16(d + 6);
    o->m_wander_angle_y = (s16)((u32)d[8] << 8);
    {   /* its timer 2 at least: a take comes after this frame's coop_wph_owl_frame (frame.inc's merges are after the
           packages' frame), so a 0 or 1 here left update_hover its own draw at this frame's stage, from this console's
           own stream (s40, the free flight: 3 of each copy's 19 draws, just after a snapshot sent as its decider's
           timer ran out); at 2 our next frame draws it, from the wander just taken, as its decider did */
        s32 tm = (s32)d[11] - age;
        o->m_state_timer = (u16)(tm > 1 ? tm : 2);
    }
    o->m_opacity = d[10];
    WPH_ST(5);
}
static void coop_wph_owl_ev(dActor_c *a, const CoopWorldEv *e) {
    daOwl_c *o = (daOwl_c *)a;
    CoopWphOwl *r;
    if (e->type != COOP_WEV_CLASS || e->arg[0] != COOP_WPH_OWL_WAKE)
        return;
    coop_wph_sync();
    r = coop_wph_owl_rec(e->wid, 1);
    if (r == 0)
        return;
    r->ax = (s16)coop_w_get16(e->arg + 1);
    r->ay = (s16)coop_w_get16(e->arg + 3);
    r->az = (s16)coop_w_get16(e->arg + 5);
    r->anchorOk = 1;
    WPH_ST(1);
    if (coop_wph_owl_st(o) == COOP_WPH_OS_DORMANT)
        coop_wph_owl_wake(o, r, coop_wph_pup(e->from));
    else if (coop_wph_owl_st(o) != COOP_WPH_OS_CARRY)
        coop_wph_owl_anchor(o, r); /* (awake here already: its anchor is its waker's) */
}
/* each frame, before the stage: who hangs from it, by the records */
static void coop_wph_owl_frame(CoopWphOwl *r, daOwl_c *o) {
    int me = s_w.s.me & 3, k, st = coop_wph_owl_st(o), theirs = -1, ours;
    daPly_c *p0 = g_players[0], *q;
    CoopWid w = r->w;
    u8 dec = coop_wph_decider(w), here;
    ours = p0 != 0 && p0->m_held_obj == (dActor_c *)o && p0->is_state(daPly_c::s_state_owl);
    if (st == COOP_WPH_OS_DORMANT) { /* asleep: our player up a tree, its nearest (update_dormant's): one claim a climb */
        here = p0 != 0 && o->m_talk_target == p0; /* (followed at the last stage: set there each frame, cleared here) */
        if (here) {
            if (!r->climbed)
                coop_world_claim(w); /* (once a climb: two climbing at once, settled for that climb) */
            o->m_talk_target = 0;
        }
        r->climbed = here;
    }
    if (st == COOP_WPH_OS_HOVER && o->m_state_timer <= 1) {
        /* its wander's next way, drawn here as update_hover would at this frame's stage (behavior() steps its timer
           to 0 first), alike on every console (G7a's shared seed, as WP-C's fish): seeded by the wander it had (its
           decider's, in each snapshot), never by a console's own stream. Its low 4 bits count the draws (32 draws
           before a wander comes back, 15 ways of 16 in 48), the others a new way; its time as update_hover's, from
           the same draw (its bits 16 to 21: 0 to 63 frames more, +1 as behavior() steps it first). With it above 0,
           update_hover draws no more: each console drew from its own stream there (s37, the free flight at 58-60
           i/s: copies up to 205 units apart till its decider's next snapshot) */
        u32 b = (u16)o->m_wander_angle_y >> 8; /* (no pointer kept across the draw: 4 bytes less) */
        int s = (int)b;
        u32 v = (u32)random_int_internal(&s);
        o->m_wander_angle_y = (s16)((b + 1 + (v >> 12 << 4)) << 8); /* (its top byte: v's bits 12 to 15 its way) */
        o->m_state_timer = (u16)((v << 10 >> 26) + COOP_WPH_OWL_HOLD + 1);
    }
    for (k = 0; k < 4; k++)
        if (coop_wph_pup(k) != 0 && s_w.pup[k].heldWid == w && (theirs < 0 || k == dec))
            theirs = k;
    if (r->st == COOP_WPH_OS_DORMANT && st == COOP_WPH_OS_HOVER && p0 != 0 && o->m_talk_target == p0) {
        r->ax = (s16)(o->m_anchor.x >> 12); /* our player woke it: ours, its wake out */
        r->ay = (s16)(o->m_anchor.y >> 12);
        r->az = (s16)(o->m_anchor.z >> 12);
        r->anchorOk = 1;
        coop_world_claim(w);
        coop_wph_owl_tell(r);
    }
    if (r->st != COOP_WPH_OS_TALK && st == COOP_WPH_OS_TALK && p0 != 0 && o->m_talk_target == p0) {
        coop_world_claim(w); /* our player's talk: its pose and its end from here */
        WPH_ST(18);
    }
    if (ours) {
        if (r->rider != me) {
            coop_world_claim(w);
            r->rider = (u8)me;
        }
        if (theirs >= 0 && dec != me && (theirs == dec || theirs < me)) { /* two at once: its decider's holds, else the lower aid's */
            p0->release_owl();
            r->rider = COOP_AID_NONE;
            theirs = -1;
            WPH_ST(4);
        }
    } else if (theirs >= 0) {
        q = coop_wph_pup(theirs);
        if (q->m_held_obj != (dActor_c *)o) { /* in its hands first: its draw makes the hands' matrix */
            q->m_held_obj = o;
            if (q->m_carry_matrix == 0)
                q->m_carry_matrix = &q->m_held_obj_matrix;
        } else if (st != COOP_WPH_OS_CARRY || o->m_rider != q) { /* then it carries it, as try_pick_up_rider does */
            o->m_rider = q;
            o->m_talk_state = COOP_WPH_OWL_DONE;
            o->m_speed.x = o->m_speed.y = o->m_speed.z = 0;
            o->m_opacity = COOP_WPH_OWL_OPAQUE;
            o->m_anm_model.apply_opacity(COOP_WPH_OWL_OPAQUE, 1);
            o->change_state(&s_carrying_state);
            WPH_ST(2);
        }
        r->rider = (u8)theirs;
    } else {
        r->rider = COOP_AID_NONE;
    }
    for (k = 0; k < 4; k++) { /* a puppet that let go (its record says so): out of its hands, the owl goes home */
        q = coop_wph_pup(k);
        if (q != 0 && k != theirs && q->m_held_obj == (dActor_c *)o) {
#ifdef COOP_WH_GRAB
            coop_world_held_let(q, COOP_WH_HOW_ALL); /* (G5's token for what it held: its flags cleared) */
#endif
            q->m_held_obj = 0;
            WPH_ST(3);
        }
    }
    here = 0; /* a member new here while it is awake and ours: its wake told again */
    for (k = 0; k < 4; k++)
        if (coop_wph_pup(k) != 0)
            here |= (u8)(1u << k);
    r->told &= (u8)(here | 1u << me); /* (one gone from here: told again when back, its copy asleep there) */
    if ((here & ~r->told) && r->anchorOk && dec == me && st != COOP_WPH_OS_DORMANT)
        coop_wph_owl_tell(r);
    k = coop_wph_owl_st(o);
    ours = coop_world_decides((const dActor_c *)o); /* (from here: we decide it) */
    if (k == COOP_WPH_OS_HOVER && o->m_talk_state == 0) {
        /* its talk (none yet): its decider's player's, him near it, else nobody's; our player near it and its decider's
           far or gone, ours (claimed: ours at our next frame). Retail talks to its target at any range, its waker by its
           tree. (x38, l64lean SL 5 2J: Mario woke it, fell in the lake and came back; its talk Luigi's puppet on Mario's
           console, Mario's puppet on Luigi's: no player could talk to it, nor ride it. G7b: its decider's player alone
           froze in its talk anywhere in the level) */
        o->m_talk_target = 0;
        if (p0 != 0 && vec3_dist(&o->m_pos, &p0->m_pos) < COOP_WPH_OWL_NEAR << 12) {
            if (ours)
                o->m_talk_target = p0;
            else if ((q = coop_world_player(dec)) == 0 || vec3_dist(&o->m_pos, &q->m_pos) >= COOP_WPH_OWL_NEAR << 12)
                coop_world_claim(w);
        }
    }
    if (ours) {
        if ((r->st == COOP_WPH_OS_TALK) != (k == COOP_WPH_OS_TALK)
            || (k == COOP_WPH_OS_HOVER && (u32)(s_w.s.F - r->snapF) >= COOP_WPH_OWL_EVERY)) {
            /* its talk begun or over here: its snapshot first in this frame's record, not at its scan's next pass
               (s47, the host talking: its copy 0.75 s on its way first, the host's pass long, two picks a frame; the
               claim above is read before it there, the events first). Hovering, every COOP_WPH_OWL_EVERY frames too
               (x38: Luigi deciding the whole level, his scan back at the owl only every 1.6 to 2.0 s, each copy's
               wander drawn from its own place meanwhile, 544 and 758 units apart) */
            u8 d[COOP_WPH_OWL_SNAP];
            coop_wph_owl_put((const dActor_c *)o, d);
            coop_world_snap_now(w, d, COOP_WPH_OWL_SNAP);
        }
    }
    r->st = (u8)k;
}

/* ======== the cage's Ukiki (daMky_c): its cage follows it on each console; Tall, Tall Mountain's overlay ======== */
extern AnimationFileRef g_monkey_run_animation_file;
extern AnimationFileRef g_monkey_wait3_animation_file;
#define COOP_WPH_MKY_KEEP_AWAY    1  /* ukiki.cpp's STATE_* */
#define COOP_WPH_MKY_STAR_GRABBED 4
#define COOP_WPH_MKY_STAR_EATEN   6
#define COOP_WPH_MKY_LEAVE_MOUTH  7
#define COOP_WPH_MKY_PUSH_CAGE    8
#define COOP_WPH_MKY_WAIT         9
#define COOP_WPH_PUSH_TURN_TO_PLAYER 1 /* ukiki.cpp's PUSH_STEP_* */
#define COOP_WPH_PUSH_TALK        2
#define COOP_WPH_PUSH_WAIT_TALK   3
#define COOP_WPH_PUSH_TURN_TO_CAGE 4
#define COOP_WPH_MKY_MSG          0xbd /* MKY_MSG_ST_PUSH_CAGE_MAIN */
#pragma section coop_lv22 begin
/* the cage's talker (aid + 1): its star's cinematic that player's (coop_native/cine.inc; the cage
   itself never holds the star cutscene nor asks for its nearest player: its byte is that alone) */
static void coop_wph_cage_mark(int t) {
    dActor_c *c = dActor_c::find_with_actor_id(PROFILE_HM_BASKET, 0);
    if (c != 0)
        COOP_ACTOR_CINE(c) = (u8)t;
}
static struct {
    CoopWphRef mky;
    s32 mkySt;           /* its state and step at our last look (0 at the level's start: none of those below) */
    s32 findF;
    u8 mkySub, forced;   /* forced: its talk's end played from an event (not ours to tell) */
    u8 sentCage, sentTalk;
    u8 on;               /* a session's (0: its lines from before put right at the next look) */
    u8 pad[3];
} s_wph_mky; /* (the overlay's bss: 0 at each entry in the level) */
/* (dead, l45) its code, from here to coop_wph_mky_frame, in OV094, bank 5's first, TTM's (stage_scene.cpp
   s_level_actor_banks: loaded and dropped with TTM's overlay; tools/fast_mod_build.py OV_SECTIONS), not in
   TTM's overlay: its room in the level slot. Code only: its data, above and below, stays in TTM's */
#pragma section coop_lv22 end
#pragma define_section coop_ov094 ".coop_ov094" ".coop_ov094_bss" RWX
#pragma section coop_ov094 begin
/* a session begun since our last look: what an earlier one told forgotten */
static void coop_wph_mky_sync(void) {
    if (!s_wph_mky.on) {
        MI_CpuClear8(&s_wph_mky, sizeof(s_wph_mky));
        s_wph_mky.findF = s_w.s.F - COOP_WPH_SCAN;
        s_wph_mky.on = 1;
    }
}
static void coop_wph_get_xyz(FxVec3 *v, const u8 *d) {
    int k;
    for (k = 0; k < 3; k++)
        (&v->x)[k] = (s32)(s16)coop_w_get16(d + 2 * k) << 12;
}
static void coop_wph_mky_take(dActor_c *a, const u8 *d, s32 age) {
    daMky_c *m = (daMky_c *)a;
    if (a->m_flags & (ACTOR_FLAG_HELD | ACTOR_FLAG_CARRIED))
        return; /* (in a player's hands: the hands say where) */
    if (m->m_state == COOP_WPH_MKY_STAR_GRABBED || m->m_state == COOP_WPH_MKY_STAR_EATEN || m->m_state == COOP_WPH_MKY_LEAVE_MOUTH)
        return;
    if (m->m_state == COOP_WPH_MKY_PUSH_CAGE && m->m_sub_state > COOP_WPH_PUSH_TURN_TO_PLAYER)
        return; /* (its jump onto the cage and its push: its own, the same everywhere) */
    coop_world_take_pos(a, d, age);
}
/* off any hands here, then on its way to the cage from where its holder let it go */
static void coop_wph_mky_to_cage(daMky_c *m, const u8 *at) {
    int k;
    for (k = 0; k < 4; k++) {
        daPly_c *q = coop_wph_pup(k);
        if (q != 0 && q->m_held_obj == (dActor_c *)m) {
#ifdef COOP_WH_GRAB
            coop_world_held_let(q, COOP_WH_HOW_ALL);
#endif
            if (q->m_held_obj == (dActor_c *)m)
                q->m_held_obj = 0;
        }
    }
    m->m_flags &= ~(ACTOR_FLAG_HELD | ACTOR_FLAG_CARRIED | ACTOR_FLAG_THROWN | ACTOR_FLAG_DROPPED);
    if (at != 0) {
        coop_wph_get_xyz(&m->m_pos, at);
        m->m_prev_pos = m->m_pos;
    }
    m->m_speed.x = m->m_speed.y = m->m_speed.z = 0;
    m->m_player = 0;
    m->change_state(COOP_WPH_MKY_PUSH_CAGE);
}
static int coop_wph_mky_ours_talk(const daMky_c *m) {
    const daPly_c *p0 = g_players[0];
    return p0 != 0 && ((daPly_c *)p0)->is_state(st_talk) && p0->m_talk_actor == (const fBase_c *)m;
}
static void coop_wph_mky_ev(dActor_c *a, const CoopWorldEv *e) {
    daMky_c *m = (daMky_c *)a;
#ifdef COOP_WH_GRAB
    if (coop_world_held_event(a, e))
        return; /* (the grab token's: G5) */
#endif
    if (e->type != COOP_WEV_CLASS)
        return;
    coop_wph_mky_sync();
    if (e->arg[0] == COOP_WPH_MKY_CAGE) {
        if (m->m_state != COOP_WPH_MKY_PUSH_CAGE)
            coop_wph_mky_to_cage(m, e->arg + 1);
        s_wph_mky.sentCage = 1; /* (told: never again) */
    } else if (e->arg[0] == COOP_WPH_MKY_TALKED) {
        if (m->m_state != COOP_WPH_MKY_PUSH_CAGE)
            coop_wph_mky_to_cage(m, 0);
        if (m->m_sub_state <= COOP_WPH_PUSH_WAIT_TALK && !coop_wph_mky_ours_talk(m)) {
            coop_wph_get_xyz(&m->m_pos, e->arg + 1); /* (at its path's end, its talk over there) */
            m->m_prev_pos = m->m_pos;
            m->m_angle.y = m->m_prev_angle.y = (s16)((u32)e->arg[7] << 8);
            m->m_horz_speed = 0;
            m->m_anm_model.set_anim((BCAFile *)g_monkey_run_animation_file.file_ptr, ANIM_LOOP, FX32_ONE, 0);
            m->m_sub_state = COOP_WPH_PUSH_TURN_TO_CAGE;
            s_wph_mky.forced = 1;
            coop_wph_cage_mark(e->from + 1); /* (its talker's cinematic) */
        }
    }
}
/* (x175) held by one gone (its console off; at 2 the world's end): G5's let-go (w_held.inc: its holder left, it
   falls) left its own end to st_star_grabbed_main, a line from its holder's hands to it (detect_raycast_clsn), from
   a parked body (y COOP_FAR_BELOW): at 2, l69lean, it met the mountain's inside 1 090 under the summit, WAIT there,
   gone 3 s, then home on its perch (xmky2-l69lean-s52). Its end here as retail's but with no line, where it was
   held (G5's baby penguin's way); its flags off too, or its contact would grab it again with no player */
static void coop_wph_mky_let(daMky_c *m) {
    daPly_c *q = m->m_player;
    if (m->m_state != COOP_WPH_MKY_STAR_GRABBED || q == 0 || q == g_players[0] || coop_world_aid_of(q) >= 0)
        return; /* (ours, or a member's: its own end, retail's) */
    if (q->m_held_obj == (dActor_c *)m)
        q->m_held_obj = 0;
    m->m_flags &= ~(ACTOR_FLAG_HELD | ACTOR_FLAG_CARRIED | ACTOR_FLAG_THROWN | ACTOR_FLAG_DROPPED);
    m->change_state(vec3_dist(&m->m_perch_pos, &m->m_pos) < FX32_CONST(1300) &&
                    m->m_pos.y > m->m_perch_pos.y - FX32_CONST(300) ? COOP_WPH_MKY_KEEP_AWAY : COOP_WPH_MKY_WAIT);
    m->m_player = 0;
}
static void coop_wph_mky_frame(void) {
    daMky_c *m;
    daPly_c *p0 = g_players[0];
    u8 arg[7];
    if (!s_w.on) {
        if (s_wph_mky.on && (m = (daMky_c *)coop_wph_ref(&s_wph_mky.mky)) != 0)
            coop_wph_mky_let(m); /* (x175: the world's end, G5's let-go this frame) */
        s_wph_mky.on = 0;
        return;
    }
    coop_wph_mky_sync();
    m = (daMky_c *)coop_wph_ref(&s_wph_mky.mky);
    if (m == 0 && (u32)(s_w.s.F - s_wph_mky.findF) >= COOP_WPH_SCAN) {
        s_wph_mky.findF = s_w.s.F;
        m = (daMky_c *)dActor_c::find_with_actor_id(PROFILE_MONKEY_STAR, 0);
        coop_wph_ref_set(&s_wph_mky.mky, m);
    }
    if (m != 0)
        coop_wph_mky_let(m); /* (x175: a member gone at 3-4, G5's let-go this frame) */
    if (m != 0) {
        s32 st = m->m_state, sub = m->m_sub_state;
        CoopWid w = coop_world_wid(m);
        if (st == COOP_WPH_MKY_PUSH_CAGE && !s_wph_mky.sentCage &&
            (s_wph_mky.mkySt == COOP_WPH_MKY_STAR_GRABBED || s_wph_mky.mkySt == COOP_WPH_MKY_STAR_EATEN ||
             s_wph_mky.mkySt == COOP_WPH_MKY_LEAVE_MOUTH) && p0 != 0 && m->m_player == p0) {
            coop_wph_put_xyz(arg, &m->m_pos); /* our player's yes: it runs to the cage everywhere */
            coop_wph_send(w, COOP_WPH_MKY_CAGE, arg, 6);
            s_wph_mky.sentCage = 1;
        }
        if (st == COOP_WPH_MKY_PUSH_CAGE && p0 != 0 && coop_wph_mky_ours_talk(m) &&
            (sub == COOP_WPH_PUSH_TALK || sub == COOP_WPH_PUSH_WAIT_TALK)) {
            daPly_c *near = m->closest_player(); /* (its own update asks it again: the cache is cleared before) */
            g_closest_player_cache = 0;
            if (near != p0) { /* a puppet nearer: its step played with our player, ours never waits for good */
                if (sub == COOP_WPH_PUSH_TALK) {
                    FxVec3 sp = m->m_pos;
                    sp.y += FX32_CONST(80);
                    if (p0->show_message(*m, COOP_WPH_MKY_MSG, &sp, 1, 0) != 0) {
                        m->m_anm_model.set_anim((BCAFile *)g_monkey_wait3_animation_file.file_ptr, ANIM_LOOP, FX32_ONE, 0);
                        m->m_sub_state = COOP_WPH_PUSH_WAIT_TALK;
                    }
                } else if (p0->get_talk_state() == PLAYER_TALK_HELD) {
                    p0->has_finished_talking();
                    m->m_anm_model.set_anim((BCAFile *)g_monkey_run_animation_file.file_ptr, ANIM_LOOP, FX32_ONE, 0);
                    m->m_sub_state = COOP_WPH_PUSH_TURN_TO_CAGE;
                }
                sub = m->m_sub_state;
            }
        }
        if (st == COOP_WPH_MKY_PUSH_CAGE && s_wph_mky.mkySt == COOP_WPH_MKY_PUSH_CAGE && sub >= COOP_WPH_PUSH_TURN_TO_CAGE &&
            s_wph_mky.mkySub <= COOP_WPH_PUSH_WAIT_TALK && s_wph_mky.mkySub >= COOP_WPH_PUSH_TALK && !s_wph_mky.forced &&
            !s_wph_mky.sentTalk) {
            coop_wph_put_xyz(arg, &m->m_pos); /* our player's talk over: theirs jump onto the cage too */
            arg[6] = (u8)((u16)m->m_angle.y >> 8);
            coop_wph_send(w, COOP_WPH_MKY_TALKED, arg, 7);
            coop_wph_cage_mark(coop_world_me() + 1); /* (ours) */
            s_wph_mky.sentTalk = 1;
        }
        s_wph_mky.mkySt = st;
        s_wph_mky.mkySub = (u8)sub;
    }
}
#pragma section coop_ov094 end
#pragma section coop_lv22 begin
static CoopWorldClass s_wph_mky_class = {PROFILE_MONKEY_STAR, COOP_WSNAP_POS, COOP_WCF_NEAREST | COOP_WCF_CLAIM,
                                         coop_world_put_pos, coop_wph_mky_take, coop_wph_mky_ev, 0};
static const CoopWorldClass *coop_wph_mky_cls(u16 profile) {
    return profile == PROFILE_MONKEY_STAR ? &s_wph_mky_class : 0;
}
CoopLvPkg coop_lv22_wph = {COOP_LV_MAGIC, SUBLEVEL_HIGH_MT, {0, 0, 0}, coop_wph_mky_cls, coop_wph_mky_frame, 0, 0, 0, 0, 0};
#pragma section coop_lv22 end

/* ======== each frame, before the stage (classes.inc's coop_world_pkg_frame) ======== */
static void coop_wph_level(void) {
    s_wph.level = (s8)s_w.s.level;
    s_wph.on = s_w.on;
    s_wph.scanF = s_w.s.F - COOP_WPH_SCAN;
    s_wph.owl.w = COOP_WID_NONE;
}
/* (the records' snapshots and events come before our frame: the level's lines put right first) */
static void coop_wph_sync(void) {
    if (!s_wph.on || s_wph.level != s_w.s.level)
        coop_wph_level();
}
static void coop_wph_scan(void) {
    dActor_c *a = dActor_c::find_with_actor_id(PROFILE_OWL, 0);
    CoopWphOwl *r;
    if (a != 0 && (r = coop_wph_owl_rec(coop_world_wid(a), 1)) != 0 && coop_wph_ref(&r->ref) == 0) {
        coop_wph_ref_set(&r->ref, a);
        r->st = (u8)coop_wph_owl_st((daOwl_c *)a);
    }
}
static void coop_wph_frame(void) {
    CoopWphOwl *r = &s_wph.owl;
    daOwl_c *o;
    if (!s_w.on) {
        if (s_wph.on && (o = (daOwl_c *)dActor_c::find_with_actor_id(PROFILE_OWL, 0)) != 0
            && o->m_current_state == &s_owl_hover_state && o->m_talk_state == 0)
            o->m_talk_state = COOP_WPH_OWL_DONE;
            /* (x153, WP-C's: at 2, its waker gone before its talk, the world over at once. Our frame below sets its
               talk to nobody each frame, retail sets it at its wake alone (hoot.cpp update_dormant), its ride after
               its talk alone: no talk, no ride the whole visit. Its ride free now, its talk skipped: its waker's) */
        s_wph.on = 0; /* (once, at the world's end: the owl of this frame's list, found here) */
        return;
    }
    coop_wph_sync();
    if ((u32)(s_w.s.F - s_wph.scanF) >= COOP_WPH_SCAN) {
        s_wph.scanF = s_w.s.F;
        coop_wph_scan();
    }
    o = r->w != COOP_WID_NONE ? (daOwl_c *)coop_wph_ref(&r->ref) : 0;
    if (o != 0)
        coop_wph_owl_frame(r, o);
}

/* daPly_c::release_owl (mods/player_states.cpp's asm B branches here, so ARM:
   push / thumb off / pop, HOOKS.md « thumb »): retail's, but a puppet does not
   let go here (its own console does: its owl follows it till its record says
   it let go) */
#pragma push
#pragma thumb off
extern "C" int coop_wph_release_owl(daPly_c *p) {
    if (coop_world_is_puppet(p))
        return 0;
    if (!p->is_state(daPly_c::s_state_owl))
        return 0;
    p->st_owl_cleanup();
    p->change_state(st_fall);
    return 1;
}
#pragma pop

/* ======== Dorrie (daDossy_c): Hazy Maze Cave's overlay ======== */
extern AnimationFileRef g_dossy_head_down_animation_file;
extern AnimationFileRef g_dossy_head_up_animation_file;
extern AnimationFileRef g_dossy_swim_animation_file;
#define COOP_WPH_DSY_SNAP      10 /* x, z (s16 units), angle y, speed >> 10, turn >> 2, state | step << 2 | anim << 4 | rider << 6 | cap gone << 7, frame */
#define COOP_WPH_DSY_EVERY     8  /* frames between two snapshots while nobody rides it */
#define COOP_WPH_DSY_SWIM      0  /* dorrie.cpp's STATE_SWIM, HEAD_DOWN, HEAD_UP */
#define COOP_WPH_DSY_HEAD_DOWN 1
#define COOP_WPH_DSY_HEAD_UP   2
#define COOP_WPH_DSY_HEAD      2  /* its head's platform (DOSSY_HEAD_PLATFORM) */
#define COOP_WPH_DSY_OFF       60 /* frames our player is off it (a jump on its back is not a leave) before it goes to a rider */
#define COOP_WPH_DSY_CAP       0x51
#define COOP_WPH_DSY_CAP_REAL  0x02 /* its cap's icon flag (daDossyCap_c::is_real_cap: shown, to take) */
#define COOP_WPH_DSY_CAP_CHAR  2    /* Wario's (its init's attach_to) */
#pragma section coop_lv13 begin
static struct {
    CoopWphRef ref;
    s32 snapF;
    s32 findF;
    s32 onF;           /* the last frame our player stood on it */
    u8 ridden;         /* someone stood on it at our last look */
    u8 capSeen;        /* the Wario cap on its head (star 1) seen there, to take */
    u8 capGone;        /* taken: here, or told */
    u8 pad;
} s_wph_dsy;
/* the cap on its head taken elsewhere: gone here too, as release_cap_if_touched leaves it (its cap, the taker's) */
static void coop_wph_dsy_cap_off(daDossy_c *y) {
    daDossyCap_c *c = y->m_cap;
    s_wph_dsy.capGone = 1;
    if (c != 0 && (c->m_cap_icon.m_flags & COOP_WPH_DSY_CAP_REAL)) {
        c->m_cap_icon.unlink();
        c->m_cap_icon.attach_to(c, COOP_WPH_DSY_CAP_CHAR, 0, 0);
    }
}
static void coop_wph_dsy_ev(dActor_c *a, const CoopWorldEv *e) {
    if (e->type == COOP_WEV_CLASS && e->arg[0] == COOP_WPH_DSY_CAP)
        coop_wph_dsy_cap_off((daDossy_c *)a);
}
static daDossy_c *coop_wph_dsy_get(void) {
    dActor_c *a = coop_wph_ref(&s_wph_dsy.ref);
    if (a == 0 && (u32)(s_w.s.F - s_wph_dsy.findF) >= COOP_WPH_SCAN) {
        s_wph_dsy.findF = s_w.s.F;
        a = dActor_c::find_with_actor_id(PROFILE_DOSSY, 0);
        coop_wph_ref_set(&s_wph_dsy.ref, a);
    }
    return (daDossy_c *)a;
}
static int coop_wph_dsy_anim(const daDossy_c *y) {
    const void *f = y->m_anm_model.file;
    if (f == g_dossy_head_down_animation_file.file_ptr)
        return 1;
    if (f == g_dossy_head_up_animation_file.file_ptr)
        return 2;
    return 0;
}
static void coop_wph_dsy_put(const dActor_c *a, u8 *d) {
    const daDossy_c *y = (const daDossy_c *)a;
    u32 fr = (u32)y->m_anm_model.curr_frame >> 12;
    coop_w_put16(d, (u32)(y->m_pos.x >> 12));
    coop_w_put16(d + 2, (u32)(y->m_pos.z >> 12));
    coop_w_put16(d + 4, (u16)y->m_angle.y);
    d[6] = (u8)((u32)y->m_horz_speed >> 10 > 255 ? 255 : (u32)y->m_horz_speed >> 10);
    d[7] = (u8)(s8)(y->m_ang_vel_y >> 2);
    d[8] = (u8)((y->m_state & 3) | (y->m_state_state & 3) << 2 | coop_wph_dsy_anim(y) << 4 | (y->m_rider != 0) << 6 |
                s_wph_dsy.capGone << 7);
    d[9] = (u8)(fr > 255 ? 255 : fr);
    s_wph_dsy.snapF = s_w.s.F;
}
static int coop_wph_dsy_want(const dActor_c *a) {
    (void)a;
    return !s_wph_dsy.ridden && (u32)(s_w.s.F - s_wph_dsy.snapF) >= COOP_WPH_DSY_EVERY; /* (ridden: each frame, ours) */
}
/* its push down by its head's frames (update_head_down: 10 a frame to 100, then 5 back to 0) */
static s32 coop_wph_dsy_push(s32 n) {
    if (n < 10)
        return FX32_CONST(10) * (n + 1);
    if (n < 30)
        return FX32_CONST(100) - FX32_CONST(5) * (n - 9);
    return 0;
}
static void coop_wph_dsy_take(dActor_c *a, const u8 *d, s32 age) {
    daDossy_c *y = (daDossy_c *)a;
    daPly_c *p0 = g_players[0];
    s32 sp = (s32)d[6] << 10, ang = (s16)coop_w_get16(d + 4), av = (s32)(s8)d[7] << 2;
    s32 st = d[8] & 3, sst = (d[8] >> 2) & 3, an = (d[8] >> 4) & 3, fr = d[9] + age;
    s32 ea;
    BCAFile *file;
    u32 i;
    u8 p[COOP_WSNAP_POS];
    if (age < 0)
        age = 0;
    ang += av * age;
    i = (u16)ang >> 4;
    ea = (s16)(ang - y->m_angle.y);
    p[0] = d[0]; p[1] = d[1]; /* (the core's position snapshot: x, its own y, z, its angle eased, its swim's step) */
    coop_w_put16(p + 2, (u32)((y->m_pos.y + 0x800) >> 12));
    p[4] = d[2]; p[5] = d[3];
    coop_w_put16(p + 6, (u16)(y->m_angle.y + ea - (ea >> 2)));
    p[8] = (u8)(s8)((sp * FX_SinIdx(i)) >> 24); /* (speed < 64 units, 32 bits) */
    p[9] = 0;
    p[10] = (u8)(s8)((sp * FX_CosIdx(i)) >> 24);
    coop_world_take_pos(a, p, age);
    y->m_prev_angle.y = y->m_angle.y;
    y->m_horz_speed = sp;
    y->m_ang_vel_y = (s16)av;
    WPH_ST(10);
    if (d[8] & 0x80)
        coop_wph_dsy_cap_off(y); /* (a member come late: the cap taken before) */
    if (p0 != 0 && y->m_rider == p0) {
        WPH_ST(11); /* (our player on its head's lift here: its steps its own till that lift is over) */
        return;
    }
    file = (BCAFile *)(an == 1 ? g_dossy_head_down_animation_file.file_ptr
                               : an == 2 ? g_dossy_head_up_animation_file.file_ptr : g_dossy_swim_animation_file.file_ptr);
    if (st != y->m_state || an != coop_wph_dsy_anim(y)) {
        y->m_state = (u8)st;
        y->m_state_state = (u8)sst;
        y->m_state_timer = 0;
        y->m_anm_model.set_anim(file, an == 0 ? ANIM_LOOP : ANIM_PLAY_ONCE, FX32_ONE, 0);
        if ((u32)fr >= y->m_anm_model.get_frame_count())
            fr = (s32)y->m_anm_model.get_frame_count() - 1;
        y->m_anm_model.curr_frame = fr << 12;
        if (st == COOP_WPH_DSY_HEAD_DOWN) {
            y->m_push_down_height = sst >= 2 ? 0 : coop_wph_dsy_push(fr);
            y->m_horz_speed = 0;
            y->m_ang_vel_y = 0;
        } else {
            y->m_push_down_height = 0;
        }
        if (st != COOP_WPH_DSY_HEAD_UP)
            y->m_rider = 0;
    } else {
        s32 df = fr - ((s32)y->m_anm_model.curr_frame >> 12);
        if (df > 3 || df < -3) {
            if ((u32)fr >= y->m_anm_model.get_frame_count())
                fr = (s32)y->m_anm_model.get_frame_count() - 1;
            y->m_anm_model.curr_frame = fr << 12;
        }
        if (sst > y->m_state_state)
            y->m_state_state = (u8)sst;
    }
    if (y->m_state == COOP_WPH_DSY_HEAD_DOWN)
        y->m_state_timer = 0; /* (its head goes up by its decider's word, not by this copy's count) */
}
/* each frame, before the stage: whose it is, and its state out while it is ridden */
static void coop_wph_dsy_frame(void) {
    daDossy_c *y;
    daPly_c *p0 = g_players[0];
    CoopWid w;
    dActor_c *fo = 0;
    dBgW *fw;
    int me = s_w.s.me & 3, k, mine, mineHead, any, decRides = 0, decHead = 0;
    u8 dec, headCid;
    if (!s_w.on || (y = coop_wph_dsy_get()) == 0)
        return;
    w = coop_world_wid(y);
    if (w == COOP_WID_NONE)
        return;
    if (y->m_cap != 0) { /* its cap: our player's to take here (a puppet's touch is its own console's), its loss told */
        daDossyCap_c *c = y->m_cap;
        if (c->m_cap_icon.m_flags & COOP_WPH_DSY_CAP_REAL) {
            if (s_wph_dsy.capGone)
                coop_wph_dsy_cap_off(y); /* (told before it was there) */
            s_wph_dsy.capSeen = 1;
            if (c->md_cc_ac_c.other_owner != 0 && (p0 == 0 || c->md_cc_ac_c.other_owner != p0->unique_id))
                c->md_cc_ac_c.other_owner = 0;
        } else if (s_wph_dsy.capSeen && !s_wph_dsy.capGone) {
            s_wph_dsy.capGone = 1; /* taken by our player (or eaten by our Yoshi) */
            coop_wph_send(w, COOP_WPH_DSY_CAP, 0, 0);
            WPH_ST(19);
        }
    }
    dec = coop_wph_decider(w);
    fw = p0 != 0 ? coop_wride_floor_of(p0, &fo) : 0;
    mine = fo == (dActor_c *)y;
    mineHead = mine && fw == &y->m_platforms[COOP_WPH_DSY_HEAD].m_clsn;
    headCid = coop_wride_cid(y, &y->m_platforms[COOP_WPH_DSY_HEAD].m_clsn);
    any = mine;
    if (mine)
        s_wph_dsy.onF = s_w.s.F;
    if (dec == me)
        decRides = mine, decHead = mineHead;
    for (k = 0; k < 4; k++) {
        if (coop_wph_pup(k) == 0 || s_w.pup[k].floorWid != w)
            continue;
        any = 1;
        if (k == dec) {
            decRides = 1;
            decHead = s_wride_pup[k].ok && s_wride_pup[k].floor == w && s_wride_pup[k].cid == headCid;
        }
    }
    s_wph_dsy.ridden = (u8)any;
    if (dec != me) {
        if (mine && !decRides) {
            coop_world_claim(w); /* (ours while our player steers it and its decider's does not) */
            WPH_ST(7);
        } else if ((mineHead && y->m_state == COOP_WPH_DSY_HEAD_DOWN && !decHead) || (p0 != 0 && y->m_rider == p0)) {
            coop_world_claim(w); /* (its lift is its head rider's) */
            WPH_ST(8);
        }
    } else if (!mine && (u32)(s_w.s.F - s_wph_dsy.onF) > COOP_WPH_DSY_OFF) {
        for (k = 0; k < 4; k++)
            if (coop_wph_pup(k) != 0 && s_w.pup[k].floorWid == w) {
                coop_world_give(w, (u8)k); /* (our player off it: to one who stands on it) */
                WPH_ST(17);
                break;
            }
    }
    if (any && coop_world_decides(y)) {
        u8 d[COOP_WPH_DSY_SNAP];
        coop_wph_dsy_put(y, d);
        if (coop_world_snap_now(w, d, COOP_WPH_DSY_SNAP))
            WPH_ST(9);
    }
}
static CoopWorldClass s_wph_dsy_class = {PROFILE_DOSSY, COOP_WPH_DSY_SNAP, COOP_WCF_ALWAYS, coop_wph_dsy_put,
                                         coop_wph_dsy_take, coop_wph_dsy_ev, coop_wph_dsy_want};
static const CoopWorldClass *coop_wph_dsy_cls(u16 profile) {
    return profile == PROFILE_DOSSY ? &s_wph_dsy_class : 0;
}
CoopLvPkg coop_lv13_wph = {COOP_LV_MAGIC, SUBLEVEL_CAVE, {0, 0, 0}, coop_wph_dsy_cls, coop_wph_dsy_frame, 0, 0, 0, 0, 0};
#pragma section coop_lv13 end

/* ======== the Klepto (daJango_c, w_wpg's FLYER): its decider's state and path node; Shifting Sand Land's overlay ========
   (28/12, BOT-S3's ssl.21 on l50s and l50i: its copies 796 apart for 1.2 s, 939 for 1.3 s, 5,000 to 7,500 from the
   players) its place alone was shared: each copy chose its next node (change_target: the one nearest its nearest
   player, or one at random) and its circle's end (a random timer) on its own, so between two of its decider's places
   each flew its own way. Its decider's state and node go out as they change, and every 90 frames (a member come):
   COOP_WEV_LEVEL 0x60 (HOOKS.md wph-level), arg[1] its state (1 fly_path, 2 circle, 3 swoop, 4 hurt), arg[2] its
   node, arg[3] its rise to the far node, arg[4] the node its circle is at, arg[5..6] a swoop's turn (m_state_param).
   A copy takes its state (never into or out of a hurt: the core's hits play those on each copy) and its node; one
   circling leaves only at its decider's word (its timer held, no pick of its own), one flying while its decider
   circles flies to that node first. Its place stays the class's (the snapshots: the circle has no centre to share).
   Its star (its first star's act), the tiny island's Klepto's too: w_jng_star.inc (x72). */
#define COOP_WJNG_KEY   0x60
#define COOP_WJNG_AGAIN 90 /* frames between two words of the same state (a member come since) */
extern u8 s_fly_path_state[], s_circle_state[], s_swoop_state[], s_hurt_state[]; /* (klepto_condor.cpp's records, OV062) */
#pragma section coop_lv16 begin
static struct {
    CoopWphRef ref;      /* the Klepto */
    s32 findF, tellF;    /* the session's frame at our last look for it, at our last word (its decider) */
    u8 st, node, told;   /* (its decider) its state and node at our last word; told: 1 since it is ours */
    u8 heard, hnode;     /* (a copy) its decider's state and node at its last word (heard 0: none yet) */
    u8 cnode;            /* the node ours flew to last */
    u8 mm, pad[1];       /* (WP-S 29/12, x143) the world's members at our last look */
} s_wjng; /* (the overlay's bss: 0 at each entry in the level) */
static dActor_c *coop_wjng_find(int now) {
    dActor_c *k = coop_wph_ref(&s_wjng.ref);
    if (k == 0 && (now || (u32)(s_w.s.F - s_wjng.findF) >= COOP_WPH_SCAN)) {
        s_wjng.findF = s_w.s.F;
        k = dActor_c::find_with_actor_id(PROFILE_JANGO, 0);
        coop_wph_ref_set(&s_wjng.ref, k);
        s_wjng.cnode = 0xff; /* (no node flown to yet) */
    }
    return k;
}
static void *coop_wjng_rec(int c) {
    if (c == 1)
        return s_fly_path_state;
    if (c == 2)
        return s_circle_state;
    if (c == 3)
        return s_swoop_state;
    return s_hurt_state;
}
static int coop_wjng_code(const daJango_c *k) {
    int c;
    for (c = 1; c <= 4; c++)
        if (k->m_state == coop_wjng_rec(c))
            return c;
    return 0; /* (none of those: its rise is never entered) */
}
/* the node its circle is at (m_path_node_pos: the node it reached, as it is) */
static u8 coop_wjng_reach(const daJango_c *k) {
    PathRef path;
    FxVec3 n;
    int i;
    path.from_id(k->mPathId);
    for (i = 0; i < 4; i++) {
        path.get_node(n, i);
        if (n.x == k->m_path_node_pos.x && n.z == k->m_path_node_pos.z)
            return (u8)i;
    }
    return (u8)k->m_path_node_index;
}
#define WJS_LV 16
#include "coop_world/w_jng_star.inc" /* (its star: dropped at every console, its end its decider's; x72) */
#undef WJS_LV
static void coop_wjng_frame(void) {
    daJango_c *k;
    int c;
    CoopWorldEv e;
    coop_lv16_wjs_frame();
    if (!s_w.on) {
        s_wjng.told = s_wjng.heard = 0;
        return;
    }
    if (s_w.s.mask & ~s_wjng.mm)
        s_wjng.told = 0; /* (x143, as its star's word: a member come, once in the world's members, told at once, not 90
                            frames on, its copy there flying its own way till then) */
    s_wjng.mm = (u8)s_w.s.mask;
    k = (daJango_c *)coop_wjng_find(0);
    if (k == 0)
        return;
    c = coop_wjng_code(k);
    if (c == 1)
        s_wjng.cnode = (u8)k->m_path_node_index;
    if (coop_world_decides((const dActor_c *)k)) {
        s_wjng.heard = 0;
        if (s_wjng.told && c == s_wjng.st && (u8)k->m_path_node_index == s_wjng.node &&
            (u32)(s_w.s.F - s_wjng.tellF) < COOP_WJNG_AGAIN)
            return;
        MI_CpuClear8(&e, sizeof(e));
        e.type = COOP_WEV_LEVEL;
        e.wid = coop_world_wid(k);
        e.arg[0] = COOP_WJNG_KEY;
        e.arg[1] = (u8)c;
        e.arg[2] = (u8)k->m_path_node_index;
        e.arg[3] = k->m_rise_to_far_node;
        e.arg[4] = coop_wjng_reach(k);
        e.arg[5] = (u8)k->m_state_param;
        e.arg[6] = (u8)(k->m_state_param >> 8);
        if (coop_world_send(&e)) {
            s_wjng.st = (u8)c;
            s_wjng.node = e.arg[2];
            s_wjng.told = 1;
            s_wjng.tellF = s_w.s.F;
        }
        return;
    }
    s_wjng.told = 0;
    if (s_wjng.heard == 0 || c != 2)
        return;
    if (s_wjng.heard == 1 && s_wjng.cnode != s_wjng.hnode) {
        k->m_path_node_index = s_wjng.hnode; /* (ours circling elsewhere than its decider's way: there) */
        k->m_rise_to_far_node = 0;
        k->change_state(s_fly_path_state);
        return;
    }
    if (k->m_state_timer < 2)
        k->m_state_timer = 2; /* (its circle left at its decider's word alone) */
    k->m_path_pick_tick = 1;  /* (change_target: no pick of its own) */
}
static int coop_wjng_level_in(const CoopWorldEv *e) {
    daJango_c *k;
    int c, h;
    if (e->arg[0] != COOP_WJNG_KEY)
        return coop_lv16_wjs_level_in(e);
    k = (daJango_c *)coop_wjng_find(1);
    if (k == 0 || coop_world_wid(k) != e->wid || coop_world_decides((const dActor_c *)k))
        return 1;
    h = e->arg[1];
    c = coop_wjng_code(k);
    s_wjng.heard = (u8)h;
    s_wjng.hnode = e->arg[2];
    if (h < 1 || h > 3 || c < 1 || c > 3)
        return 1; /* (a hurt: the core's hits play it on each copy) */
    if (h == 2 && c == 1) {
        k->m_path_node_index = e->arg[4]; /* (its decider circling: ours flies to that node first) */
        return 1;
    }
    if (h == 1 && c == 2 && s_wjng.cnode == e->arg[2])
        return 1; /* (ours there first: it waits for its decider, circling) */
    k->m_path_node_index = e->arg[2];
    if (h != c) {
        k->m_rise_to_far_node = e->arg[3]; /* (read by its fly_path's entry; mid-flight, its rise is its own) */
        k->change_state(coop_wjng_rec(h));
        if (h == 3)
            k->m_state_param = (s16)(e->arg[5] | e->arg[6] << 8); /* (its decider's turn, not ours at random) */
    }
    return 1;
}
CoopLvPkg coop_lv16_wph = {COOP_LV_MAGIC, SUBLEVEL_DESERT_LAND, {0, 0, 0}, 0, coop_wjng_frame, 0, coop_wjng_level_in, 0, 0, 0};
#pragma section coop_lv16 end

/* ======== the tiny island's Klepto: its star (w_jng_star.inc; x72), its overlay's ======== */
#pragma section coop_lv25 begin
#define WJS_LV 25
#include "coop_world/w_jng_star.inc"
#undef WJS_LV
CoopLvPkg coop_lv25_wph = {COOP_LV_MAGIC, SUBLEVEL_TIBI_DEKA_T, {0, 0, 0}, 0, coop_lv25_wjs_frame, 0, coop_lv25_wjs_level_in, 0, 0, 0};
#pragma section coop_lv25 end
