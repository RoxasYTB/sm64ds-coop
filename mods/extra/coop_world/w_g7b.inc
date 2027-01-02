/* coop_world.cpp's part (package G7b): the puppet as its player's hand, and
   player against player, with no lockstep.

   What our player does to an object (a stomp, a punch, a kick, a pound) is
   ours to decide: coop_cc_out sends the meeting (COOP_WEV_HIT), the others
   write it into the object's collider as their puppet's, and the object's
   own retail code plays it there. But that code also asks about the player
   (jumped_on_by_player: its fall and its height; the death's direction: its
   angle and place), and their puppet of us is some 100 ms late: a Goomba we
   stomp would hurt the puppet there, the small one vanish unstomped. So the
   meeting is held here for the frame its object reacts in (coop_g7b_meet,
   coop_g7b_frame), what the reaction asked of our player is noted (its
   verdicts, our pose when it died: coop_g7b_jumped_on, coop_g7b_bumped,
   coop_g7b_kill_by_attack), and the verdict goes out just before the HIT
   (COOP_G7B_ACT_VERDICT): there, the same questions get the same answers,
   and the death plays once, the same way, from the same place. A verdict
   sent is kept a few frames: a later answer that adds to it (a Goomba that
   hurt us, stomped from its hop the frame its verdict went out) sends it
   again at once with its HIT, and a lasting meeting held again (COOP_WHOLD)
   carries the last one, not an older one left there.

   Player against player, the attacker's console decides (as for objects):
    - its attack goes out as a COOP_WEV_PHIT, just after where it stood
      (COOP_G7B_ACT_PPOSE); the victim's console plays it on its own player
      with the base game's take_player_attack, the attacker's puppet put
      where it was, and no damage (VS's knockback: coop_g7b_take); a clash
      found there sends the attacker its half (COOP_G7B_ACT_PCLASH);
    - a stomp on a puppet's head is found here, with the base game's test,
      on the puppet's collider after the pass (coop_g7b_stomps): we bounce,
      and the victim's console plays its half (COOP_G7B_ACT_PSTOMP);
    - two players running at each other, each within 30 degrees of straight at the other: both are
      knocked back, with no damage, the opening's own knock_away (coop_g7b_bumps). The first console to
      see it plays its half and sends the other's (COOP_G7B_ACT_PBUMP); one that saw it too is in its
      knockback already, and takes nothing more;
    - two players on one pole: each console pushes its own (push_apart_climbing_players);
    - Yoshi's tongue: the base game's rule (only a Yoshi is swallowed), the
      eater's console decides, the eaten's plays it (coop_g7b_swallow, below);
    - Wario's grab: the victim's console decides it is taken (its state is its
      own), Wario's holds it; any letting go is played on the victim's console,
      from a safe place (below).
   The hooks' bodies that need no more than the player (the pole, Yoshi's
   mouth's hiding, the base game's contact, Wario's grab and throw) are in
   Thumb in retail's own room (mods/player_states.cpp): not in the arena.
   The others (a third console) play the sparks, dust and sounds. */
#include "audio/sound_player.h"
#include "audio/sound_ids.h"
#include "engine/particle/particle_effect_ids.h"
#include "engine/particle/particle_engine.h"
#include "engine/math/vector3.h"
#include "nitro/os/os_cache_ops.h"
#include "game/actor/enemy.h"

/* COOP_WEV_ACT's codes (arg[0]) */
#define COOP_G7B_ACT_VERDICT 1 /* wid: an object our player met: what its reaction asked (arg[1] COOP_G7B_V*, 2-3 our angle, 4-5 / 6-7 our x / z from it) */
#define COOP_G7B_ACT_PPOSE   2 /* wid: the aid our attack met: where we were (its PHIT comes next; arg[1] our m_attack_clashed, 2-3 angle, 4-7 x z from it) */
#define COOP_G7B_ACT_PSTOMP  3 /* wid: the aid we bounced on: its half (squashed) */
#define COOP_G7B_ACT_PBUMP   10 /* wid: the aid we ran head-on into: its half (arg[2..3] the angle from us to it) */
/* (the verdict's bits, COOP_G7B_V*: coop_world.h) */
/* two players running at each other (coop_g7b_bumps) */
#define COOP_G7B_BUMP_ANGLE DEG(30)         /* each one's facing, from straight at the other: 30 degrees each side */
#define COOP_G7B_BUMP_SPEED FX32_CONST(18)  /* each one's speed at least: a run, not a walk */
#define COOP_G7B_BUMP_REACH 150             /* units between them: two bodies, and the frame they close in */
#define COOP_G7B_BUMP_RISE  FX32_CONST(80)  /* their heights' difference at most */
#define COOP_G7B_BUMP_SHOWN 20              /* frames one's sparks are not played again here (both consoles may find it) */

#define COOP_G7B_OWN 6         /* our meetings held a frame (more: the core sends them at once) */
#define COOP_G7B_KEPT 4        /* our verdicts sent, kept for a later answer that adds to one (coop_g7b_frame) */
#define COOP_G7B_KEEP (COOP_WHOLD + 2) /* frames one is kept from its last send: a lasting meeting is held again
                                         COOP_WHOLD frames on, its verdict out at its age 2 (G7b's review of 6a3f637) */
#define COOP_G7B_GOT 4         /* the verdicts we got */
#define COOP_G7B_TTL 45        /* frames a verdict or a pose waits for its HIT or PHIT */
#define COOP_G7B_FLAG_DEATH 0x10000000u /* (dEnemyBase_c::kill_by_attack clears it twice) */
#define COOP_G7B_WARIO 2         /* PLAYER_CHAR_WARIO */
#define COOP_G7B_FAR FX32_CONST(1024) /* a let-go point this far from the last safe place: not a hold's (a body parked) */
#define COOP_G7B_LATE 8          /* frames after our Wario's grab met a puppet its GRAB still undoes a wall bonk (coop_g7b_late) */
#define COOP_G7B_REACH FX32_CONST(400) /* from us: the dive's grab, 40-280 ahead and 120 aside (set_stomach_slide_attack_clsn), a body, the bonk's way back */
#define COOP_G7B_HURT_WALL 0x20  /* st_hurt's source (HURT_SOURCE_MASK) from start_wall_bonk */
#define COOP_G7B_WARM 60         /* frames from a session's start: a member out of the world is not gone yet (coop_g7b_gone) */

/* lab counters (COOP_DEBUG, /api/mem at the xMAP's address):
   0 meetings held  1 verdicts out  2 verdicts in  3 stomp verdicts given  4 bump verdicts given
   5 deaths posed  6 poses out  7 attacks played on us  8 stomps found (we bounced)  9 stomps played on us
   10 clashes found (its half out)  11 clash halves played  12 meetings sent at once (none held: full)
   13 kill_by_attack hooked  14 our kills seen  15 sparks played for another
   16 a puppet's marks on us seen  17 ...with attack flags  18 attacks with no reaction here
   19 our body on a puppet's  20 ...the stomp test true  21 replayed meetings with no verdict here
   22 Yoshi's mouth: forwarded out  23 ...played on our player
   24 Wario's grab: we were taken  25 ...a puppet let go by our Wario (its THROW out)
   26 ...out of a puppet's hands by our own doing (its DROP out)  27 ...let go from where Wario stands (a wall, no floor;
   or far: its body parked; or no session any more: coop_g7b_alone)  28 a third console's Wario hold undone (its truth free 30 frames: a THROW or DROP before its
   GRAB; a Wario gone)  29 a GRAB after our Wario's dive met a wall: the grab first, the bonk undone (coop_g7b_late)
   30 a verdict of ours sent, added to by a later answer: out again at once, its HIT with it
   31 a meeting held again whose reaction asked nothing: our last verdict of it out with its HIT */
#if COOP_STATS /* (none in a lean or release build; G7ST: coop_world.h) */
u32 g_coop_g7b_st[32];
#endif

extern "C++" FxVec3 g_zero_vector3;
extern "C" {
extern daPly_c::MachineState st_hurt;
extern daPly_c::MachineState st_hurt_water;
extern daPly_c::MachineState st_in_yoshi_mouth;
extern daPly_c::MachineState st_walk;
extern daPly_c::MachineState st_grabbed;
extern char g_debug_settings[];
extern fBase_c *g_current_scene;
extern char _ZN12dEnemyBase_c14kill_by_attackEP8dActor_cP10dBgCh_Actr[];
u32 coop_truth_state(int slot); /* (coop_native/doors.inc) */
int coop_eat_refused(daPly_c *o); /* (coop_native/caps.inc: issue #19) */
}

typedef void (dEnemyBase_c::*CoopG7bDeathStart)(dActor_c *, dBgCh_Actr *);
extern CoopG7bDeathStart s_enemy_death_start_funcs[]; /* (enemy.cpp: by m_death_state - 1) */

/* (CoopG7bAt, CoopG7bPose: coop_world.h) */
/* our meeting: held (own: age its frames from 0), or sent with a verdict and kept (kept: left its frames to go,
   sent the bits that went out last, bits the answers since) */
struct CoopG7bOwn { u16 wid, off; u32 flags; u8 age, bits, sent, left; struct CoopG7bAt at; };
struct CoopG7bGot { u16 wid; u8 from, bits, ttl, pad; struct CoopG7bAt at; };
static struct {
    struct CoopG7bOwn own[COOP_G7B_OWN]; /* ours, held */
    struct CoopG7bOwn kept[COOP_G7B_KEPT]; /* ours sent with a verdict, for a later answer */
    struct CoopG7bGot got[COOP_G7B_GOT]; /* the others' verdicts, for their HIT here */
    u8 dim[4];                           /* by aid: 1 its body put off here, 2 hidden here; << 2: frames a third console's hold is free */
    FxVec3 at;                           /* our player's last place on its side of every wall and floor, 50 up (coop_g7b_frame) */
    s16 gang;                            /* our Wario's grab met puppet gaid, our facing gang, gttl frames ago (coop_g7b_late) */
    u8 gaid, gttl;
    u8 ownN;
    u8 hold;                             /* our player hidden in a puppet's mouth: its timer as counted here (0: not) */
    u8 bump;                             /* frames a head-on run's sparks are not played again here */
    u8 quiet;                            /* coop_player_fwd sends nothing (an ESCAPE played: hurt's spit) */
} s_g7b;
CoopG7bMouth g_coop_g7b_mouth[4];        /* (coop_world.h) by aid: a puppet held in a Yoshi's mouth */
CoopG7bPose g_coop_g7b_pose[4];          /* (coop_world.h) by attacker aid: where it was when its attack met us */


static s16 coop_g7b_units(s32 v) { /* fx32 to whole units, kept in an s16 */
    v >>= 12;
    return (s16)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
}
/* p: a's pose from t */
static void coop_g7b_at(struct CoopG7bAt *p, const dActor_c *a, const dActor_c *t) {
    p->ang = a->m_angle.y;
    p->dx = coop_g7b_units(a->m_pos.x - t->m_pos.x);
    p->dz = coop_g7b_units(a->m_pos.z - t->m_pos.z);
}
/* a put at its pose p from t */
extern "C" void coop_g7b_at_put(dActor_c *a, const dActor_c *t, const struct CoopG7bAt *p) {
    a->m_pos.x = t->m_pos.x + ((s32)p->dx << 12);
    a->m_pos.z = t->m_pos.z + ((s32)p->dz << 12);
    a->m_angle.y = p->ang;
}
/* out: in front of p (its angle ang), y up and 100 ahead */
static void coop_g7b_front(FxVec3 *out, const daPly_c *p, s16 ang, fx32 y) {
    FxVec3 tr;
    tr.x = 0;
    tr.y = y;
    tr.z = FX32_CONST(100);
    vec3_rotate_y_and_translate(out, &p->m_pos, ang, &tr);
}
/* frames left, each byte of n down to 0 */
static void coop_g7b_tick(u8 *p, int n, int step) {
    for (; n > 0; n--, p += step)
        if (*p != 0)
            (*p)--;
}
/* player a's console out of the session (a Wario's: its body parked here). Out of the world is not enough: a
   member's join starts the session over (F from 0), and each other member comes back in with its first record
   there (nols.inc's started), a frame or a few apart. One not back yet, a Wario holding us, is not gone */
static int coop_g7b_gone(const dActor_c *a) {
    return coop_world_aid_of(a) < 0 && s_w.s.F >= COOP_G7B_WARM;
}
/* a COOP_WEV_ACT, cleared */
extern "C" void coop_g7b_ev(int code, u16 wid, CoopWorldEv *e) {
    MI_CpuClear8(e, sizeof(*e));
    e->type = COOP_WEV_ACT;
    e->wid = wid;
    e->arg[0] = (u8)code;
}
static struct CoopG7bOwn *coop_g7b_kept(CoopWid w) {
    int k;
    for (k = 0; k < COOP_G7B_KEPT; k++)
        if (s_g7b.kept[k].left != 0 && s_g7b.kept[k].wid == w)
            return &s_g7b.kept[k];
    return 0;
}
/* where our player's answers to w's reaction go: its meeting held, else its verdict kept */
static struct CoopG7bOwn *coop_g7b_own(CoopWid w) {
    int k;
    for (k = 0; k < s_g7b.ownN; k++)
        if (s_g7b.own[k].wid == w && s_g7b.own[k].age < 2)
            return &s_g7b.own[k];
    return coop_g7b_kept(w);
}
static struct CoopG7bGot *coop_g7b_got(CoopWid w, int from) {
    int k;
    for (k = 0; k < COOP_G7B_GOT; k++)
        if (s_g7b.got[k].ttl != 0 && s_g7b.got[k].wid == w && s_g7b.got[k].from == (u8)from)
            return &s_g7b.got[k];
    return 0;
}

/* (classes.inc's coop_world_pkg_meet) our player met cc of t (w its id, or a
   puppet's aid for kind 2) with flags: 1, ours to send later */
static int coop_g7b_meet(dCc_c *cc, dActor_c *t, CoopWid w, u32 flags, int kind) {
    daPly_c *me = g_players[0];
    struct CoopG7bOwn *o;
    if (me == 0 || !coop_world_on())
        return 0;
    if (kind == 2) { /* a puppet: where we stand, then the core's PHIT */
        CoopWorldEv e;
        struct CoopG7bAt at;
        if ((flags & COOP_G7B_PATK & (me->create_param == COOP_G7B_WARIO ? ~0u : ~DCC_GRAB)) == 0)
            return 1; /* (no attack its console plays: Yoshi's tongue is try_swallow_player's, a grab only Wario's) */
        if (flags & DCC_GRAB) { /* (a Wario's GRAB comes back, coop_g7b_grab's: coop_g7b_late) */
            s_g7b.gang = me->m_angle.y;
            s_g7b.gaid = (u8)w;
            s_g7b.gttl = COOP_G7B_LATE;
        }
        coop_g7b_ev(COOP_G7B_ACT_PPOSE, w, &e);
        e.arg[1] = me->m_attack_clashed;
        coop_g7b_at(&at, me, t);
        MI_CpuCopy8(&at, e.arg + 2, sizeof(at));
        if (coop_world_send(&e))
            G7ST(6);
        return 0;
    }
    for (o = s_g7b.own; o < s_g7b.own + s_g7b.ownN; o++)
        if (o->wid == w && o->off == (u16)((u8 *)cc - (u8 *)t)) {
            o->flags |= flags; /* (an attack's flags come in on a meeting still held: the union goes) */
            return 1;
        }
    if (s_g7b.ownN >= COOP_G7B_OWN) {
        G7ST(12);
        return 0; /* (the core sends it now) */
    }
    o = &s_g7b.own[s_g7b.ownN++];
    MI_CpuClear8(o, sizeof(*o));
    o->wid = w;
    o->off = (u16)((u8 *)cc - (u8 *)t);
    o->flags = flags;
    G7ST(0);
    return 1;
}

/* ---- what an object's reaction asks of the player ---- */
/* the base game's tests (mods/game_actor.cpp's, which branch here) */
extern "C" int coop_g7b_jumped_retail(const dActor_c *self, const dCc_c *clsn, const daPly_c *player) {
    s32 vel = player->m_speed.y;
    if (clsn->flags & 6)
        return vel < 0 && player->m_is_airborne != 0 && self->m_pos.y < player->m_pos.y - FX32_CONST(10);
    return vel < 0 && clsn->pushback.y < 0 && clsn->pushback.y > vel;
}
extern "C" int coop_g7b_bumped_retail(const dActor_c *self, const daPly_c *player) {
    return player->m_is_airborne != 0 && player->m_speed.y > 0 && player->m_pos.y < self->m_pos.y;
}
/* the reaction of self (an object) asked one of them of player (its answer r):
   noted for our held meeting (or our verdict kept); for a puppet's replayed one, its console's
   answer (ask: COOP_G7B_VJ_ASKED or COOP_G7B_VB_ASKED, its YES bit the next) */
extern "C" int coop_g7b_ask(const dActor_c *self, const daPly_c *player, int r, u32 ask) {
    CoopWid w;
    if (!coop_world_on() || (w = coop_world_wid(self)) == COOP_WID_NONE)
        return r;
    if (player == g_players[0]) {
        struct CoopG7bOwn *o = coop_g7b_own(w);
        if (o != 0)
            o->bits = (u8)((o->bits & ~(ask << 1)) | ask | (r ? ask << 1 : 0));
    } else if (coop_world_is_puppet(player)) {
        struct CoopG7bGot *g = coop_g7b_got(w, coop_world_aid_of(player));
        if (g != 0 && (g->bits & ask)) {
            r = (g->bits & (ask << 1)) != 0;
            G7ST(ask == COOP_G7B_VJ_ASKED ? 3 : 4);
        } else
            G7ST(21);
    }
    return r;
}
/* dEnemyBase_c::kill_by_attack (hooked each stage: coop_g7b_hook), its whole
   retail body: our angle and place noted when we kill; a puppet put where
   its player was for the death it replays (its direction, its knockback) */
static void coop_g7b_kill_t(dEnemyBase_c *self, dActor_c *a, dBgCh_Actr *b) {
    daPly_c *pup = 0;
    s32 kx = 0, kz = 0;
    s16 ka = 0;
    if (self->m_death_state == 0)
        return;
    if (a != 0 && a->actor_id_value == PROFILE_PLAYER && coop_world_on()) {
        CoopWid w = coop_world_wid(self);
        if (w != COOP_WID_NONE) {
            if (a == g_players[0]) {
                struct CoopG7bOwn *o = coop_g7b_own(w);
                if (o != 0) {
                    o->bits |= COOP_G7B_VK_POSE;
                    coop_g7b_at(&o->at, a, self);
                    G7ST(14);
                }
            } else if (coop_world_is_puppet(a)) {
                struct CoopG7bGot *g = coop_g7b_got(w, coop_world_aid_of(a));
                if (g != 0 && (g->bits & COOP_G7B_VK_POSE)) {
                    pup = (daPly_c *)a;
                    kx = a->m_pos.x;
                    kz = a->m_pos.z;
                    ka = a->m_angle.y;
                    coop_g7b_at_put(a, self, &g->at);
                    g->bits &= ~COOP_G7B_VK_POSE;
                    G7ST(5);
                }
            }
        }
    }
    self->m_flags &= ~COOP_G7B_FLAG_DEATH;
    self->m_death_timer = 0;
    (self->*s_enemy_death_start_funcs[self->m_death_state - 1])(a, b);
    self->m_vert_accel = -FX32_CONST(2);
    self->m_flags &= ~COOP_G7B_FLAG_DEATH;
    if (pup != 0) {
        pup->m_pos.x = kx;
        pup->m_pos.z = kz;
        pup->m_angle.y = ka;
    }
}

extern "C" void coop_g7b_kill_by_attack(dEnemyBase_c *self, dActor_c *a, dBgCh_Actr *b); /* (ARM, below) */
/* in a stage (ov002 comes back with each level): kill_by_attack sent to ours */
static void coop_g7b_hook(void) {
    volatile u32 *f = (volatile u32 *)(void *)_ZN12dEnemyBase_c14kill_by_attackEP8dActor_cP10dBgCh_Actr;
    fBase_c *sc = g_current_scene;
    if (sc == 0 || sc->actor_id_value != 3)
        return;
    if (f[0] == COOP_ARM_LDR_PC_NEXT && f[1] == (u32)(void *)&coop_g7b_kill_by_attack)
        return;
    f[0] = COOP_ARM_LDR_PC_NEXT;
    f[1] = (u32)(void *)&coop_g7b_kill_by_attack;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
    G7ST(13);
}

/* ---- player against player ---- */
/* the victim's half of a stomp on its head (us: ours; a puppet: what shows) */
extern "C" void coop_g7b_pressed(daPly_c *v, int ours) {
    if (ours)
        v->start_scale_anim(0);
    ParticleFx::EffectSystem::new_simple(PTCL_LANDING_DUST, v->m_pos.x, v->m_pos.y + FX32_CONST(130), v->m_pos.z);
    Audio::play_bank0(NCS_SE_PT_PRESSED_PLAYER, v->m_cam_space_pos);
    Audio::play_char_voice(v->m_character, NCS_SE_VO_PRESSED, v->m_cam_space_pos);
}
/* the sparks of two attacks meeting, between a and b */
static void coop_g7b_clash_fx(const daPly_c *a, const daPly_c *b) {
    FxVec3 p;
    p.x = (a->m_pos.x + b->m_pos.x) >> 1;
    p.y = ((a->m_pos.y + b->m_pos.y) >> 1) + FX32_CONST(80);
    p.z = (a->m_pos.z + b->m_pos.z) >> 1;
    ParticleFx::EffectSystem::new_simple(PTCL_ATTACK_CLASH_A, p.x, p.y, p.z);
    ParticleFx::EffectSystem::new_simple(PTCL_ATTACK_CLASH_B, p.x, p.y, p.z);
}
/* our stomps on puppets' heads, after the pass (each puppet's collider marked
   by ours): the base game's test, its victim's conditions; we bounce, its
   console squashes it */
static void coop_g7b_stomps(void) {
    daPly_c *me = g_players[0];
    int k;
    if (me == 0)
        return;
    for (k = 1; k < 4; k++) {
        daPly_c *p = g_players[k];
        CoopWorldEv e;
        int aid;
        if (p == 0 || !coop_world_is_puppet(p) || (aid = coop_world_aid_of(p)) < 0)
            continue;
        if (p->md_cc_ac_pos_c.other_owner != me->unique_id || (p->md_cc_ac_pos_c.hit_flags & COOP_G7B_PATK) != 0)
            continue; /* (not met, or our attack: a PHIT went out) */
        G7ST(19);
        if (p->m_eating_player != 0 || p->m_is_body_clsn_enabled == 0 || p->m_is_no_control != 0)
            continue;
        if (!coop_g7b_jumped_retail(p, &p->md_cc_ac_pos_c, me))
            continue;
        G7ST(20);
        if (me->is_in_air() == 0)
            continue;
        G7ST(8);
        if (me->bounce_off_player() == 0)
            continue; /* (ground pounding: none) */
        coop_g7b_pressed(p, 0);
        coop_g7b_ev(COOP_G7B_ACT_PSTOMP, (u16)aid, &e);
        coop_world_send(&e);
    }
}
/* ang is towards the other, to COOP_G7B_BUMP_ANGLE */
static int coop_g7b_head_on(s16 face, s16 ang) {
    return (u16)(face - ang + COOP_G7B_BUMP_ANGLE) <= 2 * COOP_G7B_BUMP_ANGLE;
}
static void coop_g7b_bump_fx(const daPly_c *a, const daPly_c *b) {
    if (s_g7b.bump != 0)
        return;
    s_g7b.bump = COOP_G7B_BUMP_SHOWN;
    coop_g7b_clash_fx(a, b);
    Audio::play_bank0(NCS_SE_PT_WALL_HIT, a->m_cam_space_pos);
}
/* our player knocked back from the one at ang from it */
static void coop_g7b_bumped_back(daPly_c *me, s16 ang) {
    if (me->is_vulnerable())
        me->knock_away((u8 *)&ang, 0, 0);
}
/* our player and a puppet running at each other, a run each and nothing in their hands (st_walk) */
static void coop_g7b_bumps(void) {
    daPly_c *me = g_players[0];
    int k;
    if (me == 0 || !me->is_state(st_walk) || me->m_is_airborne != 0 || me->m_horz_speed < COOP_G7B_BUMP_SPEED ||
        !me->is_vulnerable())
        return;
    for (k = 1; k < 4; k++) {
        daPly_c *p = g_players[k];
        CoopWorldEv e;
        FxVec3 a, b;
        s16 ang;
        int aid;
        if (p == 0 || !coop_world_is_puppet(p) || (aid = coop_world_aid_of(p)) < 0)
            continue;
        if (p->m_horz_speed < COOP_G7B_BUMP_SPEED || p->m_is_airborne != 0 || p->m_area_id != me->m_area_id ||
            (u32)(p->m_pos.y - me->m_pos.y + COOP_G7B_BUMP_RISE) > 2u * COOP_G7B_BUMP_RISE)
            continue;
        if (vec3_horz_dist(&me->m_pos, &p->m_pos) > FX32_CONST(COOP_G7B_BUMP_REACH))
            continue;
        ang = vec3_horz_angle(&me->m_pos, &p->m_pos);
        if (!coop_g7b_head_on(me->m_angle.y, ang) || !coop_g7b_head_on(p->m_angle.y, (s16)(ang + 0x8000)))
            continue;
        if (p->m_invincible_timer != 0 || p->m_is_mega != 0 || p->m_is_vanish != 0 || coop_truth_state(k) != (u32)&st_walk)
            continue;
        a = me->m_pos;
        b = p->m_pos;
        a.y += FX32_CONST(50);
        b.y += FX32_CONST(50);
        if (me->detect_raycast_clsn(a, b, false))
            continue; /* (a wall between them) */
        coop_g7b_ev(COOP_G7B_ACT_PBUMP, (u16)aid, &e);
        coop_w_put16(e.arg + 2, (u16)ang);
        coop_world_send(&e);
        coop_g7b_bump_fx(me, p);
        coop_g7b_bumped_back(me, ang);
        return;
    }
}
/* another's attack (its PHIT) on our player: the base game's own reaction,
   its puppet put where it was, with no damage (VS's knockback) */
/* (coop_g7b_contact, update_player_contact's body: in Thumb in retail's room, mods/player_states.cpp) */
/* ---- Yoshi's mouth, player against player ----
   The base game's rule: Yoshi's tongue swallows a player whose own character
   is Yoshi (check_tongue_hit: its create_param), and takes the cap of one
   that wears another's (a Yoshi again); it only touches any other. The
   eater's console decides (try_swallow_player, the puppet's truth for its
   guard), and what the base game's code forwards to a puppet
   (coop_player_fwd: eaten, hidden, spat out, broken free) goes to its
   console as a COOP_G7B_ACT_FWD: there, the player's own code plays it
   with the eater's puppet as its Yoshi (coop_g7b_on_fwd). Here and on a
   third console, the puppet held is hidden and its body off as its eater
   decided (g_coop_g7b_mouth), till its truth shows the same (coop_g7b_mouths).
   A player is never laid as an egg in the base game (st_swallow_init sends
   a player in the mouth to st_yoshi_power): COOP_EV_EGG is not played. */
#define COOP_G7B_ACT_FWD 6 /* wid: the aid our player did it to: arg[1] a COOP_EV_* (wireless_session.cpp's) or COOP_G7B_EV_* */
#define COOP_G7B_EV_REFUSE 0x21 /* (to the eater) not eaten here after all: let go */
#define COOP_G7B_OPAQUE    31

/* the base game's guard (is_vulnerable), from a puppet's truth */
extern "C" int coop_g7b_open(const daPly_c *p) {
    return p->m_invincible_timer == 0 && p->m_is_mega == 0 && p->m_cap_flags == 0 && p->m_is_vanish == 0 &&
           p->m_is_taking_damage == 0 && p->m_is_no_control == 0;
}
/* what shows here of t (aid), held by eater: as its eater decided */
static void coop_g7b_note(daPly_c *t, int aid, int ev, daPly_c *eater) {
    struct CoopG7bMouth *m = &g_coop_g7b_mouth[aid & 3];
    switch (ev) {
    case COOP_EV_EATEN:
        m->eat = COOP_G7B_MOUTH_TTL;
        if (t->m_eating_player == 0)
            t->m_eating_player = eater;
        break;
    case COOP_EV_HIDE:
        m->hide = COOP_G7B_MOUTH_TTL;
        break;
    case COOP_EV_SPIT:
    case COOP_EV_ESCAPE:
    case COOP_G7B_EV_REFUSE:
        m->eat = m->hide = 0;
        if (ev != COOP_EV_SPIT)
            t->m_eating_player = 0;
        else if (t->m_eating_player == 0)
            t->m_eating_player = eater; /* (be_spit_out reads it next, and clears it: coop_g7b_mouths once its truth is out) */
        t->m_flags &= ~COOP_G7B_IN_MOUTH;
        t->m_is_taking_damage = 0; /* (a puppet's: its truth has its own, the base game's hurt there set ours) */
        break;
    }
}
/* coop_player_fwd (wireless_session.cpp branches here): our player's code
   did ev to t, a puppet: its console plays it */
extern "C" void coop_g7b_fwd_t(daPly_c *t, int ev) {
    CoopWorldEv e;
    int aid;
    daPly_c *me = g_players[0];
    if (t == 0 || !coop_world_on() || !coop_world_is_puppet(t) || (aid = coop_world_aid_of(t)) < 0)
        return;
    if (ev == COOP_EV_ESCAPE && me != 0 && me->m_eating_player == t && me->is_state(st_in_yoshi_mouth) && coop_g7b_open(t))
        me->be_spit_out(); /* (we broke free: the base game's hurt on our eater spat us out first, a puppet's is its console's) */
    coop_g7b_note(t, aid, ev, me);
    if (s_g7b.quiet)
        return;
    coop_g7b_ev(COOP_G7B_ACT_FWD, (u16)aid, &e);
    e.arg[1] = (u8)ev;
    if (coop_world_send(&e))
        G7ST(22);
}
/* (coop_g7b_swallow, try_swallow_player's body: in Thumb in retail's room, mods/player_states.cpp) */
/* each frame in the stage (our player's update_player_contact): the
   puppets held, as their eater decided till their truth shows it: hidden,
   no body */
#pragma section coop_ov002 begin /* (dead, l65: its one caller is player_states.cpp's update_player_contact, OV002's) */
extern "C" void coop_g7b_mouths(void) {
    int k;
    for (k = 1; k < 4; k++) {
        daPly_c *t = g_players[k];
        struct CoopG7bMouth *m;
        u8 *dm;
        int aid, in, step, held, hid;
        if (t == 0 || !coop_world_is_puppet(t) || (aid = coop_world_aid_of(t)) < 0)
            continue;
        m = &g_coop_g7b_mouth[aid & 3];
        dm = &s_g7b.dim[aid & 3];
        in = t->is_state(st_in_yoshi_mouth); /* (its truth's, while the stage runs) */
        step = in ? t->m_state_step : -1;
        if (in)
            m->eat = 0;
        if (in && step >= PLAYER_MOUTH_STEP_HIDDEN)
            m->hide = 0;
        if (!in && (m->eat | m->hide) == 0)
            t->m_eating_player = 0; /* (none holds it, its truth says: an end not heard of) */
        held = (in && step != PLAYER_MOUTH_STEP_SPAT_OUT) || (m->eat | m->hide) != 0;
        hid = step == PLAYER_MOUTH_STEP_HIDDEN || m->hide != 0;
        if (held)
            t->m_is_body_clsn_enabled = 0;
        else if (*dm & 1) {
            t->m_is_body_clsn_enabled = 1;
            t->m_is_taking_damage = 0; /* (be_spit_out's, here: its truth has its own) */
        }
        if (hid)
            t->m_opacity = 0;
        else if (*dm & 2)
            t->m_opacity = COOP_G7B_OPAQUE;
        *dm = (u8)((*dm & ~3u) | (held ? 1 : 0) | (hid ? 2 : 0));
        if (t->m_grabbed_by_actor != 0 && t->m_grabbed_by_actor->actor_id_value == PROFILE_PLAYER &&
            t->m_grabbed_by_actor != g_players[0]) {
            /* a third console's Wario hold (ACT GRAB; its Wario a puppet): its hands pose the puppet while its
               truth is held; undone once its truth is free for 30 frames (a THROW or DROP heard before the GRAB),
               at once for a Wario gone (its body parked here, below every level: its hands with it) */
            int gone = coop_g7b_gone(t->m_grabbed_by_actor);
            if (t->is_state(st_grabbed) && !gone) {
                t->m_flags |= ACTOR_FLAG_CARRIED;
                *dm &= 3;
            } else {
                t->m_flags &= ~ACTOR_FLAG_CARRIED;
                if ((*dm += 4) >= 30 * 4 || gone) {
                    coop_g7b_unhold((daPly_c *)t->m_grabbed_by_actor, t);
                    *dm &= 3;
                    G7ST(28);
                }
            }
        }
    }
}
#pragma section coop_ov002 end
/* a COOP_G7B_ACT_FWD from e->from: ours to play (wid: us), or what shows */
static void coop_g7b_on_fwd(const CoopWorldEv *e) {
    int me = coop_world_me(), ev = e->arg[1], held;
    daPly_c *src = coop_world_player(e->from), *p = g_players[0];
    if (src == 0 || p == 0 || e->from == me)
        return;
    if (e->wid != me) { /* a third console: what shows of them */
        daPly_c *t = coop_world_player(e->wid);
        if (ev == COOP_EV_ESCAPE || ev == COOP_G7B_EV_REFUSE)
            coop_g7b_note(src, e->from, ev, 0); /* (wid: its eater) */
        else if (t != 0 && coop_world_is_puppet(t))
            coop_g7b_note(t, e->wid, ev, src);
        return;
    }
    G7ST(23);
    held = p->is_state(st_in_yoshi_mouth) && p->m_eating_player == src; /* (else late: spat out, broken free, not eaten) */
    switch (ev) {
    case COOP_EV_EATEN:
        if (p->is_vulnerable() == 0 || p->m_obj_in_mouth != 0 || coop_eat_refused(p) || p->eaten_by_yoshi(src) == 0) {
            coop_g7b_fwd_t(src, COOP_G7B_EV_REFUSE);
            break;
        }
        src->m_obj_in_mouth = p; /* (our st_in_yoshi_mouth asks its eater holds us) */
        break;
    case COOP_EV_HIDE:
        p->m_flags &= ~COOP_G7B_IN_MOUTH;
        if (!held)
            break; /* (the base game's would send us walking) */
        src->m_mouth_hold_timer = 90;
        p->hide_in_yoshi_mouth();
        break;
    case COOP_EV_SPIT:
        src->m_obj_in_mouth = 0;
        if (held)
            p->be_spit_out(); /* (once: it clears our eater) */
        break;
    case COOP_EV_ESCAPE: /* the one we held broke free: the base game's hit on its eater, no damage */
    case COOP_G7B_EV_REFUSE: /* (the one we took was not eaten there: let go) */
        coop_g7b_note(src, e->from, ev, 0);
        if (p->m_obj_in_mouth != src)
            break; /* (spat out here first) */
        if (ev == COOP_EV_ESCAPE) {
            FxVec3 at;
            int *nd = (int *)(g_debug_settings + COOP_G7B_NO_DAMAGE), nd0 = *nd;
            coop_g7b_front(&at, p, p->m_angle.y, FX32_CONST(100));
            *nd = 1;
            s_g7b.quiet = 1; /* (hurt lets go of it as the base game does: no SPIT back, it is free there) */
            p->hurt(at, 1, 0, 0, (u8)(p->create_param + 1), 1);
            s_g7b.quiet = 0;
            *nd = nd0;
        }
        if (p->m_obj_in_mouth == src) { /* (a refusal, or not hurt: let go all the same) */
            src->m_flags &= ~COOP_G7B_IN_MOUTH;
            p->m_obj_in_mouth = 0;
        }
        break;
    case COOP_G7B_EV_CAP:
        p->set_new_hat_character(3, 0, 0); /* (PLAYER_CHAR_YOSHI: only Yoshi has the tongue) */
        break;
    }
}

/* ---- Wario's grab, player against player ----
   The base game: Wario's punch opens a grab (DCC_GRAB) that takes a player
   hurt or dizzy (try_grabbed_by_wario); Wario holds it (start_holding:
   st_hold_light, the swing), its hands pose it (update_grabbed_pose), and
   every letting go throws it from Wario's middle (be_thrown: Wario's throws
   and drops, the victim mashing free). Here the victim's console decides it
   is taken (its state is its own: coop_g7b_grab), Wario's console holds it
   (COOP_G7B_ACT_GRAB), and what one console's code does to the other's
   player goes to that console: Wario letting go (be_thrown on a puppet:
   COOP_G7B_ACT_THROW), the victim out of its hands by its own doing (mashed
   free: be_thrown; hurt, gone: st_grabbed_cleanup: COOP_G7B_ACT_DROP). A
   third console shows the hold (the hands pose the puppet there too). The
   victim let go starts on its last safe place's side of any wall or floor
   (coop_g7b_safe): held through a wall, it was let go beyond it (1.3.9's
   "Wario can send you to the void if he grabs you too close to a wall"). coop_g7b_grab, the throw, the hands and the way
   out are in mods/player_states.cpp (be_thrown's room). */
#define COOP_G7B_HOLD (ACTOR_FLAG_HELD | ACTOR_FLAG_CARRIED)

/* b within r of a on each axis */
#pragma dont_inline on
static int coop_g7b_near(const FxVec3 *a, const FxVec3 *b, fx32 r) {
    return (u32)(b->x - a->x + r) <= 2u * r && (u32)(b->y - a->y + r) <= 2u * r && (u32)(b->z - a->z + r) <= 2u * r;
}
#pragma dont_inline reset
/* our player p let go from *at (be_thrown: Wario's middle; out of its hands some other way: where they held
   it): if the line from its last safe place meets a wall or a floor, from just before it instead. A puppet
   shows where its truth says it goes, carried on by its last step (nols.inc): a Wario diving at a wall
   showed past its face, the hands with it, and the one let go started there, beyond the wall (all9, 3P).
   Far from that place, from the place itself: a Wario whose console went off is parked below every level
   (COOP_FAR_BELOW), the line from there met no floor, and the one it held fell out of the level (all13) */
extern "C" void coop_g7b_safe(daPly_c *p, FxVec3 *at) {
    if (!coop_world_on())
        return;
    if (!coop_g7b_near(&s_g7b.at, at, COOP_G7B_FAR))
        *at = s_g7b.at;
    else if (!p->detect_raycast_clsn(s_g7b.at, *at, true))
        return; /* (else *at: where the line met it, a unit before it) */
    G7ST(27);
}

/* the ARM entry points (mods/*.cpp's asm b lands on ARM): on to the Thumb bodies */
#pragma thumb off
#pragma dont_inline on
extern "C" void coop_g7b_kill_by_attack(dEnemyBase_c *self, dActor_c *a, dBgCh_Actr *b) { coop_g7b_kill_t(self, a, b); }
extern "C" void coop_g7b_fwd(daPly_c *t, int ev) { coop_g7b_fwd_t(t, ev); }
#pragma dont_inline reset
#pragma thumb on

/* The base game, on one console: the dive's grab stops Wario (start_holding: speed 0) before any wall. Here the
   victim's console decides, and its GRAB comes back a round trip later: a dive that met a wall meanwhile bonked
   (start_wall_bonk: st_hurt) and could not hold, the victim let go 2-3 frames in (all13: 7 dives at a wall of 9).
   Within COOP_G7B_LATE frames of our grab meeting that player, its puppet in reach (posed where its console
   sends it), the grab comes first: the bonk undone, our dive's facing back (1: our Wario holds it). Later, or
   out of reach: the bonk */
static int coop_g7b_late(daPly_c *v, daPly_c *by, const CoopWorldEv *e) {
    if (s_g7b.gttl == 0 || s_g7b.gaid != e->from || !v->is_state(st_hurt) ||
        (v->m_state_step & HURT_SOURCE_MASK) != COOP_G7B_HURT_WALL || !coop_g7b_near(&v->m_pos, &by->m_pos, COOP_G7B_REACH))
        return 0; /* (a bonk let go of what it held: take_damage's drop_held_obj) */
    v->m_is_taking_damage = 0; /* (st_hurt_init's) */
    v->m_angle.y = v->m_prev_angle.y = s_g7b.gang;
    G7ST(29);
    return 1;
}

/* ---- events ---- */
/* (classes.inc's coop_world_pkg_play) a COOP_WEV_ACT from e->from */
static void coop_g7b_play(const CoopWorldEv *e) {
    int me = coop_world_me(), k;
    daPly_c *by = coop_world_player(e->from), *v = coop_world_player(e->wid); /* (v: wid's player, an aid's events) */
    if (by == 0)
        return; /* (its player not here: nothing of it plays here) */
    switch (e->arg[0]) {
    case COOP_G7B_ACT_VERDICT: {
        struct CoopG7bGot *g = coop_g7b_got(e->wid, e->from);
        if (g == 0) { /* a free one (ttl 0), else the oldest: never a fresh one whose HIT has not played here yet (THI's big Goombas in 4P) */
            g = &s_g7b.got[0];
            for (k = 1; k < COOP_G7B_GOT; k++)
                if (s_g7b.got[k].ttl < g->ttl)
                    g = &s_g7b.got[k];
            if (g->ttl != 0)
                G7ST(24); /* (one still kept goes) */
        }
        g->wid = e->wid;
        g->from = e->from;
        g->bits = e->arg[1];
        MI_CpuCopy8(e->arg + 2, &g->at, sizeof(g->at));
        g->ttl = COOP_G7B_TTL;
        G7ST(2);
        break;
    }
    case COOP_G7B_ACT_PPOSE:
        if (e->wid == me) {
            struct CoopG7bPose *ps = &g_coop_g7b_pose[e->from & 3];
            ps->clashed = e->arg[1];
            MI_CpuCopy8(e->arg + 2, &ps->at, sizeof(ps->at));
            ps->ttl = COOP_G7B_TTL;
        }
        break;
    case COOP_G7B_ACT_PSTOMP: {
        if (v == 0)
            break;
        if (e->wid == me) {
            if (v->m_eating_player != 0 || v->m_is_body_clsn_enabled == 0 || v->m_is_no_control != 0)
                break;
            coop_g7b_pressed(v, 1);
            G7ST(9);
        } else
            coop_g7b_pressed(v, 0); /* (a third console: what shows) */
        break;
    }
    case COOP_G7B_ACT_PBUMP:
        if (v == 0)
            break;
        coop_g7b_bump_fx(v, by);
        if (e->wid == me)
            coop_g7b_bumped_back(v, (s16)(coop_w_get16(e->arg + 2) + 0x8000));
        break;
    case COOP_G7B_ACT_PCLASH: {
        if (v == 0)
            break;
        if (e->wid == me) { /* our half (clash_attacks' enemy's) */
            if (v->m_attack_clashed != 0)
                break; /* (ours found it too) */
            v->m_horz_speed = FX32_CONST(10);
            v->m_prev_angle.x = 0;
            v->m_prev_angle.y = (s16)(coop_w_get16(e->arg + 2) + 0x8000);
            v->m_prev_angle.z = 0;
            v->m_attack_clashed = 1;
            G7ST(11);
        }
        coop_g7b_clash_fx(v, by);
        break;
    }
    case COOP_G7B_ACT_FWD:
        coop_g7b_on_fwd(e);
        break;
    case COOP_G7B_ACT_GRAB: /* e->from taken by wid's Wario */
        if (v == 0 || e->from == me)
            break;
        by->m_grabbed_by_actor = v;
        by->m_state_target = g_zero_vector3; /* (its place in the hands: coop_g7b_grab) */
        by->m_flags |= COOP_G7B_HOLD;
        if (e->wid != me)
            v->m_held_obj = by; /* (a third console: what shows) */
        else if (v->create_param != COOP_G7B_WARIO || v->m_held_obj != 0 || v->m_is_no_control != 0 ||
                 (v->m_is_taking_damage != 0 && !coop_g7b_late(v, by, e)))
            by->be_thrown(FX32_CONST(16), FX32_CONST(16), v->m_angle.y); /* (our Wario cannot now: let go there) */
        else
            v->start_holding(by); /* (our Wario holds it, as the base game's: st_hold_light, speed 0; in the air, st_fall) */
        break;
    case COOP_G7B_ACT_THROW: /* wid let go by e->from's Wario */
        if (v == 0)
            break;
        if (e->wid == me) {
            if (v->is_state(st_grabbed) && v->m_grabbed_by_actor == by) /* (else free already) */
                v->be_thrown((s32)(s16)coop_w_get16(e->arg + 1) << 8, (s32)(s16)coop_w_get16(e->arg + 3) << 8,
                             (s16)coop_w_get16(e->arg + 5));
        } else
            coop_g7b_unhold(by, v);
        break;
    case COOP_G7B_ACT_DROP: /* e->from out of wid's Wario's hands */
        if (v == 0)
            break;
        if (e->wid == me && v->m_held_obj == by)
            v->drop_actor(); /* (the base game's: our Wario lets go) */
        coop_g7b_unhold(v, by);
        break;
    case COOP_G7B_ACT_PFX: {
        FxVec3 out;
        s16 keep;
        if (e->from == me)
            break;
        keep = by->m_angle.y;
        by->m_angle.y = (s16)coop_w_get16(e->arg + 2);
        coop_g7b_front(&out, by, by->m_angle.y, FX32_CONST(80));
        by->spawn_attack_hit_effect(&out);
        /* hurt()'s burst there too, a player's attack's (its 3: _A and _B, 80 above the feet): the streaks
           its console alone showed (SYNC-FX, the Chief Chilly clip: Wario's punch on Yoshi, 27/12) */
        ParticleFx::EffectSystem::new_simple(PTCL_PLAYER_HURT_A, by->m_pos.x, by->m_pos.y + FX32_CONST(80), by->m_pos.z);
        ParticleFx::EffectSystem::new_simple(PTCL_PLAYER_HURT_B, by->m_pos.x, by->m_pos.y + FX32_CONST(80), by->m_pos.z);
        by->play_landing_sound((u32)e->arg[4] | (u32)e->arg[5] << 8 | (u32)e->arg[6] << 16);
        by->m_angle.y = keep;
        G7ST(15);
        break;
    }
    default:
        break;
    }
}

/* no session any more (the last other one left: coop_sync_end, alone): out of one no copy holds anyone, as the
   core's coop_mouth_free lets ours out of a mouth whose eater is gone. Our player still held by a copy (parked
   from there, its hands gone) goes free as in one (coop_g7b_frame), from its last safe place: s_g7b.at, kept up
   to this first frame with no session, the line from it to us met nothing. Our Wario holding a copy lets go.
   A member's join takes coop_world_on() down a few frames while the session runs (coop_sync_reset): nothing
   let go there, the safe place kept. (all14 off15: 2 players, Wario's console off 15 frames after its grab;
   the session over at its drop, the one it held stayed held, frozen in the hands' last pose) */
extern void d_bg_ch_actr_set_actor_pos(dBgCh_Actr *, const FxVec3 *);
static void coop_g7b_alone(daPly_c *me) {
    dActor_c *g = me->m_grabbed_by_actor;
    if (g != 0 && g != me && g->actor_id_value == PROFILE_PLAYER && me->is_state(st_grabbed)) {
        FxVec3 c = s_g7b.at;
        if (c.x == 0 && c.y == 0 && c.z == 0)
            c = me->m_pos; /* (no safe place kept: from where it is) */
        me->be_thrown(FX32_CONST(16), FX32_CONST(16), me->m_angle.y); /* (from the copy's middle, parked: then) */
        d_bg_ch_actr_set_actor_pos(&me->m_mesh_clsn, &c);
        me->m_prev_pos = c;
        coop_g7b_unhold((daPly_c *)g, me);
        G7ST(27);
    }
    g = me->m_held_obj;
    if (g != 0 && g->actor_id_value == PROFILE_PLAYER) {
        me->drop_actor();
        coop_g7b_unhold(me, (daPly_c *)g);
    }
}

/* our meeting o out: its verdict first (verdict: its bits, our pose), then its HIT; 1: the HIT in the queue */
static int coop_g7b_out(const struct CoopG7bOwn *o, int verdict) {
    CoopWorldEv e;
    if (verdict) {
        coop_g7b_ev(COOP_G7B_ACT_VERDICT, o->wid, &e);
        e.arg[1] = o->bits;
        MI_CpuCopy8(&o->at, e.arg + 2, sizeof(o->at));
        if (coop_world_send(&e))
            G7ST(1);
    }
    coop_g7b_ev((u8)o->flags, o->wid, &e);
    e.type = COOP_WEV_HIT; /* (the core's: arg 0-3 the flags, 4-5 the collider's offset) */
    e.arg[1] = (u8)(o->flags >> 8);
    e.arg[2] = (u8)(o->flags >> 16);
    e.arg[3] = (u8)(o->flags >> 24);
    coop_w_put16(e.arg + 4, o->off);
    return coop_world_send(&e);
}
/* held meeting o, its verdict out: kept for a later answer (in its object's place, else the one closest to its end) */
static void coop_g7b_keep(const struct CoopG7bOwn *o) {
    struct CoopG7bOwn *q = coop_g7b_kept(o->wid);
    int k;
    if (q == 0) {
        q = &s_g7b.kept[0];
        for (k = 1; k < COOP_G7B_KEPT; k++)
            if (s_g7b.kept[k].left < q->left)
                q = &s_g7b.kept[k];
    }
    *q = *o;
    q->sent = o->bits;
    q->left = COOP_G7B_KEEP;
}

/* ---- each frame, before the stage runs ---- */
extern "C" void coop_g7b_frame(void) {
    int k;
    if (!coop_world_on()) {
        FxVec3 at = s_g7b.at;
        if (!coop_native_running() && g_players[0] != 0)
            coop_g7b_alone(g_players[0]);
        MI_CpuClear8(&s_g7b, sizeof(s_g7b));
        MI_CpuClear8(g_coop_g7b_mouth, sizeof(g_coop_g7b_mouth));
        MI_CpuClear8(g_coop_g7b_pose, sizeof(g_coop_g7b_pose));
        if (coop_native_running())
            s_g7b.at = at; /* (a member's join: the world down a few frames, the session on) */
        return;
    }
    coop_g7b_hook();
    {
        /* our player held by a Wario gone (its body parked here, its console out of the session): let go, from a
           safe place, as its own letting go would */
        daPly_c *me = g_players[0];
        dActor_c *g = me != 0 ? me->m_grabbed_by_actor : 0;
        if (g != 0 && g->actor_id_value == PROFILE_PLAYER && coop_g7b_gone(g) && me->is_state(st_grabbed))
            me->be_thrown(FX32_CONST(16), FX32_CONST(16), me->m_angle.y);
        /* our Wario holding one gone (its body parked here, below every level): let go, the base game's drop (as
           coop_mouth_part lets a parted one out of a Yoshi's mouth) */
        g = me != 0 ? me->m_held_obj : 0;
        if (g != 0 && g->actor_id_value == PROFILE_PLAYER && coop_g7b_gone(g)) {
            me->drop_actor();
            coop_g7b_unhold(me, (daPly_c *)g);
        }
        /* its safe place: its own while free; held, the hands' pose, while the line to it meets nothing (and
           is not far: a body parked). None yet (0: a session begun with us held): the hands' pose, else a let-go
           would start at the level's origin */
        if (me != 0) {
            FxVec3 v = me->m_pos;
            v.y += FX32_CONST(50);
            if (!me->is_state(st_grabbed) || (s_g7b.at.x | s_g7b.at.y | s_g7b.at.z) == 0 ||
                (coop_g7b_near(&s_g7b.at, &v, COOP_G7B_FAR) && !me->detect_raycast_clsn(s_g7b.at, v, false)))
                s_g7b.at = v;
        }
    }
    /* our verdicts out and kept, one a later answer adds to (a question asked the first time, a no become yes,
       our pose at the kill): out again at once, its HIT with it, for the same reaction to play it there (i3c: a
       Goomba hurt us, its meeting's verdict went out two frames on, and in that frame we stomped it from its hop;
       the stomp went nowhere, the others' Goomba died 2.4 s later, by the core's KILL). A no after a yes stays
       here: there, one verdict an object and a sender, played at the object's next reaction, it would take the
       place of a yes not played yet (the same record, after a loss), and an object stomped, bumped or killed has
       nothing to play for it (dying, or done). A yes taken back, then given again, goes again */
    for (k = 0; k < COOP_G7B_KEPT; k++) {
        struct CoopG7bOwn *q = &s_g7b.kept[k];
        if (q->left == 0)
            continue;
        q->left--;
        q->sent &= q->bits;
        if ((q->bits & ~q->sent) != 0 && coop_g7b_out(q, 1)) {
            ST(4);
            G7ST(30);
            q->sent = q->bits;
            q->left = COOP_G7B_KEEP;
        }
    }
    /* our held meetings, their object's reaction run: its verdict, then the HIT */
    for (k = 0; k < s_g7b.ownN;) {
        struct CoopG7bOwn *o = &s_g7b.own[k];
        if (++o->age < 2) {
            k++;
            continue;
        }
        if (o->age == 2) {
            const struct CoopG7bOwn *q = coop_g7b_kept(o->wid);
            if (o->bits == 0 && q != 0) { /* (a lasting meeting held again, its reaction asking nothing: our
                                             last verdict with it, not an older one left there) */
                o->bits = q->bits;
                o->at = q->at;
                G7ST(31);
            }
            if (o->bits != 0)
                coop_g7b_keep(o);
        }
        if (o->age > 2) { /* (its HIT waited for the queue: the answers since went to its verdict kept, which may go
                             out this frame; the same verdict in both, not an older one after it there) */
            const struct CoopG7bOwn *q = coop_g7b_kept(o->wid);
            if (q != 0) {
                o->bits = q->bits;
                o->at = q->at;
            }
        }
        if (!coop_g7b_out(o, o->bits != 0) && o->age < 8) { /* (a verdict again: the same one replaced there) */
            k++;
            continue; /* (the queue is full: again next frame) */
        }
        ST(4);
        s_g7b.ownN--;
        if (k < s_g7b.ownN)
            MI_CpuCopy8(&s_g7b.own[k + 1], o, sizeof(*o) * (s_g7b.ownN - k));
    }
    coop_g7b_tick(&s_g7b.got[0].ttl, COOP_G7B_GOT, sizeof(s_g7b.got[0]));
    coop_g7b_tick(&g_coop_g7b_pose[0].ttl, 4, sizeof(g_coop_g7b_pose[0]));
    if (s_g7b.gttl != 0)
        s_g7b.gttl--;
    coop_g7b_tick(&g_coop_g7b_mouth[0].eat, sizeof(g_coop_g7b_mouth), 1);
    coop_g7b_stomps();
    if (s_g7b.bump != 0)
        s_g7b.bump--;
    coop_g7b_bumps();
    { /* our player hidden in a puppet's mouth: its eater's mouth timer as the base game
         counts it, our mashes off it (st_in_yoshi_mouth_main): its truth's runs without them */
        daPly_c *me = g_players[0], *y;
        if (me != 0 && me->is_state(st_in_yoshi_mouth) && me->m_state_step == PLAYER_MOUTH_STEP_HIDDEN &&
            (y = me->m_eating_player) != 0 && coop_world_is_puppet(y)) {
            s32 t;
            if (s_g7b.hold == 0)
                s_g7b.hold = 91;
            if (s_g7b.hold > 1)
                s_g7b.hold--;
            t = (s32)s_g7b.hold - me->m_state_phase;
            y->m_mouth_hold_timer = (u16)(t < 0 ? 0 : t);
        } else
            s_g7b.hold = 0;
    }
}
