/* coop_world.cpp's part (classes.inc includes it): WP-B2, the bosses to grab
   or to hit, with no lockstep (INVENTAIRE-1.4.md §4 WP-B2): King Bob-omb
   (BoB), King Whomp (WF), Goomboss (EXmb), Eyerok (SSLp), Wiggler (THIi).

   Each boss's own code runs on every console (its prediction: the puppets
   are players to it). The level authority decides it (no claim: its
   snapshots are the authority's: place, HP), except while a player holds
   King Bob-omb or he flies from that player's throw (G5's token: the
   holder's, given back to the authority once he is down).
   - A hit is decided where it happens: on our copy, by the retail code, for
     our player's doing or one of our own unshared objects' (a Goomba thrown
     at Goomboss, a Bob-omb's blast); the HP after it goes out (B2_HURT).
     The agreed HP is the least one any console decided: every copy is
     brought down to it by the boss's own damage path, once (a hit seen on
     two copies says the same HP: counted once). Nothing else takes HP away
     here: a puppet marks no object (cc.inc), our player's meetings with a
     boss do not go out as COOP_WEV_HIT (coop_b2_meet: played as the
     puppet's they would hit again, later), King Whomp's back ignores a
     puppet on it, and a remote throw's landing does not count (King
     Bob-omb's HP one more while he flies).
   - A boss's talk with a puppet does not open here (start_talk refuses a
     puppet: G7a; show_message would open our own box): the boss goes past
     its box, held where its talk ends until that player's console says its
     talk is over (B2_TALK: where the retail wait is a one-frame step, or
     reads a player we never froze), or a while.
   - King Bob-omb grabbing a player: the victim's console decides (B2_GRAB),
     the others put that puppet in his hands. A player grabbing him: G5's
     token (his class event hands G5's codes on), he goes into his held
     state with the holder's puppet; the release (G5) throws him from there.
   - Eyerok's body picks its attack pattern at the authority only
     (B2_PATTERN: its coin flip, the players' places); its hands, spawned
     with no death id, are its parts 1 and 2. */
#include "game/actors/boss/king_bob_omb.h"
#include "game/actors/enemy/whomp.h"
#include "game/actors/boss/goomboss.h"
#include "game/actors/boss/eyerok.h"
#include "game/actors/boss/wiggler.h"
#include "game/camera/camera.h"
#include "game/player/player_dialog_ids.h"
#include "menu/message/message_screen.h"
#include "audio/sound_player.h"
#include "audio/sound_ids.h"
#include "engine/particle/particle_engine.h"
#include "engine/particle/particle_effect_ids.h"
extern dCamera_c *g_camera;
extern void play_bank3_sound_at_position(unsigned int id, const FxVec3 *v);
extern "C" void sound_set_range0(void);

/* the events: COOP_WEV_CLASS on the boss's wid, arg[0] the code (G5's are 0xf0..0xff) */
#define B2_HURT    0xb0 /* arg[1] part (Eyerok's hands 1, 2; else 0), arg[2] its HP after (s8), arg[3] B2_HURT_* */
#define B2_TALK    0xb1 /* arg[1] B2_TALK_*, arg[2] 0 its talk began, 1 its talk is over (the sender's player talked) */
#define B2_GRAB    0xb2 /* King Bob-omb took the sender's player in his hands */
#define B2_PATTERN 0xb3 /* Eyerok's body: arg[1] s_fight_phase, arg[2] its body state (4..9: s_body_patternN_state) */
#define B2_HURT_HIT   0
#define B2_HURT_RESET 1 /* (King Bob-omb at home, alone long enough: retail's full HP back, the authority's) */
#define B2_TALK_INTRO  1
#define B2_TALK_DEFEAT 2
#define B2_TALK_DAMAGE 3

#define B2_SNAP 12      /* x, y, z (units) 0-5, angle 6-7, HP of parts 0..2 8-10, flags 11 */
#define B2_SNAP_INTRO 1 /* flags: its intro talk is over */
#define B2_N 1          /* bosses followed at once (one a level) */
#define B2_LOOK 16      /* frames between two looks for a boss not yet followed */
#define B2_HOLD_MAX 300 /* frames a talk of another console's may hold a boss here (then it goes on) */
#define B2_FAR (400 << 12) /* a snapshot this far off (fx32, |x|+|y|+|z|): put there at once */
#define B2_HOLD_SUB 0x40 /* (a sub-state none of their steps has: their update does nothing) */

enum { B2_KBO = 1, B2_KW, B2_KK, B2_EYE, B2_WIG };

/* what we follow of one boss (g_coop_b2: the lab reads it at the xMAP's address); resident: 28 bytes */
struct CoopB2 {
    u16 wid;            /* 0  COOP_WID_NONE: a free slot */
    u8 kind;            /* 2  B2_* */
    u8 bump;            /* 3  King Bob-omb: his HP one more for a remote throw's landing */
    u32 uid;            /* 4  its actor here */
    s8 hp[3];           /* 8  the agreed HP, by part (the least decided anywhere) */
    s8 bumpHp;          /* 11 (his HP while bumped) */
    u8 st;              /* 12 its state at our last look (King Bob-omb: k_kbo_st's index; Eyerok: k_eye_pat's,
                                 6 picking, 7 talking, 8 another; else its state) */
    u8 sub;             /* 13 its sub-state (or its step) */
    u8 holder;          /* 14 King Bob-omb: the aid holding him at our last look (COOP_AID_NONE) */
    u8 sent;            /* 15 B2_SENT_*: what of ours went out already */
    u8 talkEnd;         /* 16 B2_TALK_* its talker's console said (0: none yet) */
    u8 by;              /* 17 the last B2_HURT's sender */
    u8 eyeDecide;       /* 18 Eyerok: the authority's body was picking (its pick goes out) */
    u8 eyePend;         /* 19 Eyerok: the authority's pick not played yet (4..9; 0: none) */
    u8 eyePhase;        /* 20 (its s_fight_phase) */
    u8 pad;             /* 21 */
    u16 hold;           /* 22 frames a talk of another console's held it */
    u16 hold2;          /* 24 (Eyerok's body held picking; King Whomp off his back) */
#if COOP_DEBUG
    s8 here[3];         /* 26 its HP here at our last look (-1: not known) (the lab) */
    u8 pad2[3];         /* 29 */
    u32 addr;           /* 32 its actor (the lab) */
#endif
};
#define B2_SENT_INTRO      1
#define B2_SENT_INTRO_END  2
#define B2_SENT_GRAB       4
#define B2_SENT_DEFEAT     8
#define B2_SENT_DEFEAT_END 16

CoopB2 g_coop_b2[B2_N];
static s8 s_b2_level = -2;
static u8 s_b2_look;
#if COOP_DEBUG
/* the lab's: 0 events out 1 bosses followed 2 snapshots taken 3 events taken 4 copies brought down
   5 remote throws (bumped) 6 held by a remote player 7 talks of a puppet passed 8 grabs of a puppet
   9 intros of a puppet 10 patterns taken 11 snapshots put at once 12 hits out 13 tests */
u32 g_coop_b2_st[16];
#define B2ST(i) (g_coop_b2_st[i]++)
/* the lab's test word (lab cmd 6): cmd | part << 8: 1 a hit decided here, on the boss's part,
   by its own damage path (our player its author where it has one) */
u32 g_coop_b2_test;
#else
#define B2ST(i) ((void)0)
#endif

/* ---- the bosses' own (their overlays: read only while one of them lives) ---- */
extern "C" char s_inactive_state[], s_intro_talk_state[], s_activate_state[], s_bombking_chase_state[],
    s_throw_bomb_state[], s_held_by_player_state[], s_thrown_state[], s_bounce_off_hill_state[],
    s_return_home_state[], s_home_talk_state[], s_damaged_state[], s_knockback_state[], s_get_up_state[],
    s_grab_player_state[], s_carry_player_state[], s_throw_player_state[], s_walk_home_state[],
    s_defeated_state[];
extern "C" char s_body_decision_state[], s_body_talk_state[], s_body_pattern4_state[], s_body_pattern5_state[],
    s_body_pattern6_state[], s_body_pattern7_state[], s_body_pattern8_state[], s_body_pattern9_state[],
    s_hand_defeat_state[];
extern "C" unsigned char s_hands_alive, s_fight_phase, s_completion_count, s_hands_ready;
extern "C" int s_special_pattern_threshold;
extern "C" void coop_b2_kw_stood(dBgW *c, dActor_c *owner, dActor_c *other); /* (ARM, below) */

/* King Bob-omb (daBombking_c, ov078) */
#define B2_KBO_HP 3
#define B2_KBO_FLY 0         /* THROWN_STEP_FLY */
#define B2_KBO_LANDED 1      /* THROWN_STEP_LANDED, KNOCKBACK_STEP_LANDED */
#define B2_KBO_HOME_LANDED 2 /* RETURN_STEP_LANDED */
#define B2_KBO_ST_HELD 5     /* (k_kbo_st's s_held_by_player_state) */
/* King Whomp (daBtn_c) */
#define B2_KW_WAITING 0
#define B2_KW_KING_WALKING 2
#define B2_KW_GETTING_UP 6
#define B2_KW_DEFEATED 8
#define B2_KW_KING_BEATEN 9
#define B2_KW_LIE_IDLE 0
#define B2_KW_INTRO_WAIT_PLAYER 0
#define B2_KW_INTRO_WAIT_MSG_CLOSE 4
#define B2_KW_DEFEAT_START_TALK 0
#define B2_KW_DEFEAT_SPAWN_STAR 3
#define B2_KW_OFF_BACK 60 /* frames a remote pound waits for him to lie down here, then his HP at once */
/* Goomboss (daKuriKing_c, ov074) */
#define B2_KK_INTRO_TALK 0
#define B2_KK_INTRO_TALK_END 1
#define B2_KK_WALK 3
#define B2_KK_BEHIND 4
#define B2_KK_KNOCKBACK 5
#define B2_KK_DEFEAT 7
#define B2_KK_ANIM_DAMAGE_B 1
#define B2_KK_ANIM_DAMAGE_F 2
#define B2_KK_ANIM_WAIT_ONCE 12
#define B2_KK_KNOCKBACK_SPEED 0x190
#define B2_KK_DEFEAT_MESSAGE 0
#define B2_KK_DEFEAT_CLEAR 1
#define B2_KK_DEFEAT_WAIT_TALK_END 3
#define B2_KK_DEFEAT_SPAWN_KEY 4
#define B2_KK_DEFEAT_WAIT_FRAMES 15
#define B2_KK_INTRO_LATE 90 /* frames its intro waits on a puppet with no word from its console */
/* Eyerok (daIwante_c, ov066) */
#define B2_EYE_HAND_HP 3
#define B2_EYE_SPECIAL_PICKS 3 /* IWANTE_SPECIAL_PATTERN_PICKS */
#define B2_EYE_DECIDE_LATE 300 /* frames a body waits for the authority's pick, then picks itself */
/* Wiggler (daHanachan_c): 4 HP, its third stomp beats it */
#define B2_WIG_HP 3 /* m_health - 1 */
#define B2_WIG_DEMOCALL 1
#define B2_WIG_MOVE_STOP 2
#define B2_WIG_MOVE_START 3
#define B2_WIG_MOVE 4
#define B2_WIG_DAMAGE 5
#define B2_WIG_DAMAGETALK 6
#define B2_WIG_DEAD 7

static int coop_b2_kind(u16 profile) {
    switch (profile) {
    case PROFILE_BOMBKING: return B2_KBO;
    case PROFILE_BATANKING: return B2_KW;
    case PROFILE_KURIKING: return B2_KK;
    case PROFILE_IWANTE: return B2_EYE;
    case PROFILE_HANACHAN: return B2_WIG;
    }
    return 0;
}
static int coop_b2_puppet(const daPly_c *p) { return p != 0 && coop_world_is_puppet((const dActor_c *)p); }
static void coop_b2_send(CoopWid w, u8 code, u8 a1, u8 a2, u8 a3) {
    CoopWorldEv e;
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_CLASS;
    e.wid = w;
    e.arg[0] = code;
    e.arg[1] = a1;
    e.arg[2] = a2;
    e.arg[3] = a3;
    coop_world_send(&e);
    B2ST(0);
}
static s32 coop_b2_abs(s32 v) { return v < 0 ? -v : v; }
/* aid's player here, else ours (a boss's talker or author is never none) */
static daPly_c *coop_b2_ply(int aid) {
    daPly_c *q = coop_world_player(aid);
    return q != 0 ? q : g_players[0];
}

/* ---- what we follow ---- */
static CoopB2 *coop_b2_of(const dActor_c *a) {
    int k;
    for (k = 0; k < B2_N; k++)
        if (g_coop_b2[k].wid != COOP_WID_NONE && g_coop_b2[k].uid == a->unique_id)
            return &g_coop_b2[k];
    return 0;
}
static daIwante_c *coop_b2_eye_hand(daIwante_c *b, int part) {
    s32 id = part == 1 ? b->m_hand_unique_id1 : b->m_hand_unique_id2;
    daIwante_c *h = id != 0 ? (daIwante_c *)dActor_c::find_with_id((u32)id) : 0;
    return h != 0 && !h->should_be_killed && h->actor_id_value == PROFILE_IWANTE ? h : 0;
}
/* a boss's HP here, by part (-1: none, not known) */
static int coop_b2_hp_here(dActor_c *a, int kind, int part) {
    if (kind == B2_EYE) {
        daIwante_c *h;
        if (part == 0)
            return -1;
        if (!(s_hands_alive & part))
            return 0; /* (that hand beaten) */
        h = coop_b2_eye_hand((daIwante_c *)a, part);
        if (h == 0)
            return -1;
        return h->m_hit_points < 0 ? 0 : h->m_hit_points > B2_EYE_HAND_HP ? B2_EYE_HAND_HP : h->m_hit_points;
    }
    if (part != 0)
        return -1;
    switch (kind) {
    case B2_KBO: {
        s32 h = ((daBombking_c *)a)->m_health;
        return h < 0 ? 0 : h > B2_KBO_HP ? B2_KBO_HP : h;
    }
    case B2_KW: return ((daBtn_c *)a)->m_hit_points;
    case B2_KK: return ((daKuriKing_c *)a)->m_size_index;
    case B2_WIG: return ((daHanachan_c *)a)->m_health - 1;
    }
    return -1;
}
static CoopB2 *coop_b2_follow(dActor_c *a) {
    CoopB2 *s = coop_b2_of(a);
    CoopWid w;
    int k, kind = coop_b2_kind(a->actor_id_value);
    if (s != 0 || kind == 0 || a->should_be_killed)
        return s;
    w = coop_world_wid(a);
    if (w == COOP_WID_NONE)
        return 0; /* (an Eyerok hand: its body's) */
    for (k = 0; k < B2_N && s == 0; k++)
        if (g_coop_b2[k].wid == COOP_WID_NONE)
            s = &g_coop_b2[k];
    if (s == 0)
        return 0;
    MI_CpuClear8(s, sizeof(*s));
    s->wid = w;
    s->kind = (u8)kind;
    s->uid = a->unique_id;
#if COOP_DEBUG
    s->addr = (u32)a;
#endif
    s->holder = COOP_AID_NONE;
    s->by = (u8)coop_world_authority();
    for (k = 0; k < 3; k++) {
        int h = coop_b2_hp_here(a, kind, k);
        s->hp[k] = (s8)(h < 0 ? (kind == B2_EYE && k != 0 ? B2_EYE_HAND_HP : 0) : h);
    }
    B2ST(1);
    return s;
}

/* ---- King Bob-omb ---- */
#define KBO_IS(k, st) ((char *)(k)->m_state == (st))
static char *const k_kbo_st[18] = {s_inactive_state, s_intro_talk_state, s_activate_state, s_bombking_chase_state,
    s_throw_bomb_state, s_held_by_player_state, s_thrown_state, s_bounce_off_hill_state, s_return_home_state,
    s_home_talk_state, s_damaged_state, s_knockback_state, s_get_up_state, s_grab_player_state,
    s_carry_player_state, s_throw_player_state, s_walk_home_state, s_defeated_state};
static void coop_b2_kbo_set(daBombking_c *k, char *st) { k->king_bob_omb_set_state(st); }
/* on his feet, walking on his own: a hit lands there, a grab takes him */
static int coop_b2_kbo_free(daBombking_c *k) {
    return KBO_IS(k, s_bombking_chase_state) || KBO_IS(k, s_walk_home_state) || KBO_IS(k, s_throw_bomb_state) ||
           KBO_IS(k, s_activate_state) || KBO_IS(k, s_damaged_state) || KBO_IS(k, s_get_up_state);
}
/* down to hp by his own landing: a hop in place, his HP one more (the
   landing's sounds, dust, damage and, at 0, his defeat talk) */
static void coop_b2_kbo_force(daBombking_c *k, int hp) {
    if (KBO_IS(k, s_grab_player_state) || KBO_IS(k, s_carry_player_state) || KBO_IS(k, s_throw_player_state)) {
        if (hp > 0) /* (a player in his hands: no hop, his HP only) */
            k->m_health = hp;
        return;
    }
    if (!coop_b2_kbo_free(k) || !k->m_with_mesh_clsn.is_on_ground())
        return; /* (in the air, in hands, at home, beaten: later) */
    if (KBO_IS(k, s_damaged_state) && hp > 0) {
        k->m_health = hp; /* (his landing's damage plays already: a remote throw's, its verdict just after) */
        B2ST(4);
        return;
    }
    k->m_health = hp + 1;
    coop_b2_kbo_set(k, s_thrown_state);
    k->m_horz_speed = 0; /* (in place) */
    B2ST(4);
}
static void coop_b2_kbo(daBombking_c *k, CoopB2 *s) {
    u8 me = (u8)coop_world_me();
    daPly_c *ours = g_players[0];
    int j;
    /* a remote throw's landing is its thrower's to count */
    if (KBO_IS(k, s_thrown_state) && k->m_action_step == B2_KBO_FLY && !s->bump && s->st == B2_KBO_ST_HELD &&
        s->holder != me && k->m_health > 0) {
        k->m_health++;
        s->bump = 1;
        s->bumpHp = (s8)k->m_health;
        B2ST(5);
    }
    if (s->bump && !(KBO_IS(k, s_thrown_state) && k->m_action_step == B2_KBO_FLY)) {
        if (k->m_health == s->bumpHp)
            k->m_health--; /* (no landing on the arena: given back) */
        s->bump = 0;
    }
    if (s->bump && s->hp[0] < s->bumpHp - 1) { /* the thrower's verdict, before our landing: it lands at it */
        k->m_health = s->hp[0] + 1;
        s->bump = 0;
    }
    s->holder = COOP_AID_NONE;
    if (KBO_IS(k, s_held_by_player_state) && k->m_held_actor != 0) {
        int h = coop_world_aid_of((const dActor_c *)k->m_held_actor);
        s->holder = h >= 0 ? (u8)h : COOP_AID_NONE;
    }
    /* our player in his hands: ours to say (the victim decides) */
    if (KBO_IS(k, s_grab_player_state) && k->m_held_actor == ours && ours != 0) {
        if (!(s->sent & B2_SENT_GRAB)) {
            coop_b2_send(s->wid, B2_GRAB, 0, 0, 0);
            s->sent |= B2_SENT_GRAB;
        }
    } else if (!KBO_IS(k, s_grab_player_state) && !KBO_IS(k, s_carry_player_state) && !KBO_IS(k, s_throw_player_state)) {
        s->sent &= ~B2_SENT_GRAB;
    }
    /* his talks with our player: the others' copy waits on them */
    if (KBO_IS(k, s_intro_talk_state) && k->m_talking_player == ours && !(s->sent & B2_SENT_INTRO)) {
        coop_b2_send(s->wid, B2_TALK, B2_TALK_INTRO, 0, 0);
        s->sent |= B2_SENT_INTRO;
    }
    if (KBO_IS(k, s_inactive_state) && !k->m_intro_talked)
        s->sent &= ~B2_SENT_INTRO;
    if (KBO_IS(k, s_defeated_state) && k->m_talking_player == ours && !(s->sent & B2_SENT_DEFEAT)) {
        coop_b2_send(s->wid, B2_TALK, B2_TALK_DEFEAT, 0, 0);
        s->sent |= B2_SENT_DEFEAT;
    }
#ifdef COOP_WH_GRAB
    { /* in a remote player's hands (G5's token): his held state with its puppet */
        int h = coop_world_held_by(s->wid);
        daPly_c *q = h >= 0 && h != me ? coop_world_player(h) : 0;
        if (q != 0 && coop_b2_puppet(q) && !(KBO_IS(k, s_held_by_player_state) && k->m_held_actor == q) && coop_b2_kbo_free(k)) {
            k->m_flags |= ACTOR_FLAG_GRABBABLE;
            if (q->try_grab(*k)) {
                k->m_held_actor = q;
                k->m_horz_speed = 0;
                coop_b2_kbo_set(k, s_held_by_player_state);
                s->holder = (u8)h;
                B2ST(6);
            }
        }
    }
#endif
    if (!KBO_IS(k, s_inactive_state) && k->m_talking_player == 0) /* (his return home and his defeat read it unchecked) */
        k->m_talking_player = coop_b2_ply(coop_world_authority());
    /* his talks with a puppet: past its box, its talk's end awaited */
    if (coop_b2_puppet(k->m_talking_player) && k->m_with_mesh_clsn.is_on_ground()) {
        if (k->m_health <= 0 && s->hp[0] <= 0 &&
            ((KBO_IS(k, s_thrown_state) && k->m_action_step == B2_KBO_LANDED) || KBO_IS(k, s_knockback_state))) {
            /* (start_talk refuses the puppet: he waits there; its console's word, then his defeat,
               whose tick waits while that player talks) */
            if (s->talkEnd == B2_TALK_DEFEAT || ++s->hold > B2_HOLD_MAX) {
                coop_b2_kbo_set(k, s_defeated_state);
                s->hold = 0;
                B2ST(7);
            }
        } else if (KBO_IS(k, s_return_home_state) && k->m_action_step == B2_KBO_HOME_LANDED && k->m_blend_anm_model.finished()) {
            coop_b2_kbo_set(k, s_home_talk_state); /* (not its box: its tick waits while that player talks) */
            B2ST(7);
        }
    }
    /* his decider is the authority again once he is down (G5's claim made the holder his) */
    if (!KBO_IS(k, s_held_by_player_state) && !KBO_IS(k, s_thrown_state) && coop_world_owner(s->wid) == me &&
        !coop_world_am_authority()
#ifdef COOP_WH_GRAB
        && coop_world_held_pinned(s->wid) < 0
#endif
    )
        coop_world_give(s->wid, coop_world_authority());
    for (j = 0; j < 18 && (char *)k->m_state != k_kbo_st[j]; j++)
        ;
    s->st = (u8)j;
    s->sub = k->m_action_step;
}
static void coop_b2_kbo_event(daBombking_c *k, CoopB2 *s, const CoopWorldEv *e, daPly_c *q) {
    if (e->arg[0] == B2_GRAB) {
        if (KBO_IS(k, s_bombking_chase_state) || KBO_IS(k, s_walk_home_state) || KBO_IS(k, s_throw_bomb_state) ||
            KBO_IS(k, s_activate_state) || KBO_IS(k, s_get_up_state)) {
            k->m_held_actor = q;
            k->m_horz_speed = 0;
            coop_b2_kbo_set(k, s_grab_player_state);
            B2ST(8);
        }
        return;
    }
    if (e->arg[0] != B2_TALK || e->arg[2] != 0)
        return;
    if (e->arg[1] == B2_TALK_INTRO && KBO_IS(k, s_inactive_state) && !k->m_intro_talked) {
        k->m_talking_player = q;
        k->m_intro_talked = 1;
        coop_b2_kbo_set(k, s_intro_talk_state); /* (its tick waits while that player talks) */
        B2ST(9);
    }
    if (e->arg[1] == B2_TALK_DEFEAT)
        s->talkEnd = B2_TALK_DEFEAT;
}

/* ---- King Whomp ---- */
/* his back ignores a puppet: its pound and its coins are its own console's */
#pragma thumb off
extern "C" void coop_b2_kw_stood(dBgW *c, dActor_c *owner, dActor_c *other) {
    if (other != 0 && coop_world_is_puppet(other))
        return;
    daBtn_c::on_stood_upon(c, owner, other);
}
#pragma thumb on
static void coop_b2_kw(daBtn_c *b, CoopB2 *s) {
    daPly_c *ours = g_players[0];
    if (b->m_moving_mesh_collider.stood_on_callback == (on_stood_upon)daBtn_c::on_stood_upon)
        b->m_moving_mesh_collider.stood_on_callback = (on_stood_upon)coop_b2_kw_stood;
    /* his intro with our player: out when it begins and when he walks */
    if (b->m_state == B2_KW_WAITING && b->m_sub_state != B2_KW_INTRO_WAIT_PLAYER && b->m_sub_state != B2_HOLD_SUB &&
        !(s->sent & B2_SENT_INTRO) && ours != 0 && ours->m_talk_actor == (fBase_c *)b && ours->get_talk_state() != PLAYER_TALK_NONE) {
        coop_b2_send(s->wid, B2_TALK, B2_TALK_INTRO, 0, 0);
        s->sent |= B2_SENT_INTRO;
    }
    if (b->m_state != B2_KW_WAITING && (s->sent & B2_SENT_INTRO) && !(s->sent & B2_SENT_INTRO_END)) {
        coop_b2_send(s->wid, B2_TALK, B2_TALK_INTRO, 1, 0);
        s->sent |= B2_SENT_INTRO_END;
    }
    /* a puppet's intro: held where its box would be till its console says it is over */
    if (b->m_state == B2_KW_WAITING && b->m_sub_state == B2_HOLD_SUB && (s->talkEnd == B2_TALK_INTRO || ++s->hold > B2_HOLD_MAX)) {
        b->m_sub_state = B2_KW_INTRO_WAIT_MSG_CLOSE; /* (his music, the talk's end, then he walks) */
        s->hold = 0;
    }
    /* his defeat talk: ours out when it is over; a puppet's held past its box till then */
    if (b->m_state == B2_KW_DEFEATED) {
        if (b->m_pounder == 0)
            b->m_pounder = coop_b2_ply(s->by);
        if (b->m_pounder == ours && b->m_sub_state == B2_KW_DEFEAT_SPAWN_STAR && !(s->sent & B2_SENT_DEFEAT_END)) {
            coop_b2_send(s->wid, B2_TALK, B2_TALK_DEFEAT, 1, 0);
            s->sent |= B2_SENT_DEFEAT_END;
        }
        if (coop_b2_puppet(b->m_pounder) && b->m_sub_state == B2_KW_DEFEAT_START_TALK) {
            b->m_sub_state = B2_HOLD_SUB;
            s->hold = 0;
            B2ST(7);
        } else if (b->m_sub_state == B2_HOLD_SUB && (s->talkEnd == B2_TALK_DEFEAT || ++s->hold > B2_HOLD_MAX)) {
            b->m_sub_state = B2_KW_DEFEAT_SPAWN_STAR;
            s->hold = 0;
        }
    }
    s->st = (u8)b->m_state;
    s->sub = b->m_sub_state;
}
/* down to hp: his own pound while he lies on his face, else (a while off it) his HP at once */
static void coop_b2_kw_force(daBtn_c *b, CoopB2 *s, int hp, int aid) {
    if (b->m_hit_points <= hp || b->m_state == B2_KW_DEFEATED || b->m_state == B2_KW_KING_BEATEN ||
        b->m_state == B2_KW_WAITING)
        return;
    if (b->m_state == B2_KW_GETTING_UP && b->m_sub_state == B2_KW_LIE_IDLE) {
        b->m_hit_points = (u8)(hp + 1); /* (king_on_ground: its sound, its damage, at 0 his defeat) */
        b->m_pounded = 1;
        b->m_pounder = coop_b2_ply(aid);
        s->hold2 = 0;
        B2ST(4);
        return;
    }
    if (++s->hold2 < B2_KW_OFF_BACK)
        return; /* (not on his face here yet: a while for it) */
    s->hold2 = 0;
    b->m_hit_points = (u8)hp;
    if (hp == 0) {
        b->m_pounder = coop_b2_ply(aid);
        b->m_state = B2_KW_DEFEATED;
        b->m_sub_state = B2_KW_DEFEAT_START_TALK;
    }
    B2ST(4);
}
static void coop_b2_kw_event(daBtn_c *b, CoopB2 *s, const CoopWorldEv *e) {
    if (e->arg[0] != B2_TALK)
        return;
    if (e->arg[2] == 1) {
        s->talkEnd = e->arg[1];
        return;
    }
    if (e->arg[1] == B2_TALK_INTRO && b->m_state == B2_KW_WAITING && b->m_sub_state == B2_KW_INTRO_WAIT_PLAYER) {
        b->m_sub_state = B2_HOLD_SUB; /* (no box here: held, coop_b2_kw) */
        s->hold = 0;
        B2ST(9);
    }
}

/* ---- Goomboss ---- */
/* update_defeat's DEFEAT_STEP_WAIT_TALK_END, its talker a puppet whose talk is over (not what
   only a talk of ours did there: our camera's hold, our box) */
static void coop_b2_kk_vanish(daKuriKing_c *g) {
    FxVec3 v = g->m_pos;
    v.y += FX32_CONST(400);
    g->m_should_render = 0;
    ParticleFx::EffectSystem::new_simple(PTCL_GOOMBOSS_VANISH_A, v.x, v.y, v.z);
    ParticleFx::EffectSystem::new_simple(PTCL_GOOMBOSS_VANISH_B, v.x, v.y, v.z);
    play_bank3_sound_at_position(NCS_SE_SCT_KRK_DOWN, &g->m_cam_space_pos);
    g->set_other_copies_should_render(1);
    g->launch_vanish_copies();
    Audio::stop_loaded_music_layer3();
    sound_set_range0();
    Audio::change_music_volume(SOUND_VOLUME_MAX, FX32_CONST(21.4));
    g->m_no_shadow = 1;
    g->m_timer = B2_KK_DEFEAT_WAIT_FRAMES;
    g->m_sub_state = B2_KK_DEFEAT_SPAWN_KEY;
}
static void coop_b2_kk(daKuriKing_c *g, CoopB2 *s) {
    daPly_c *ours = g_players[0];
    /* his talks with our player: out */
    if (g->m_state == B2_KK_INTRO_TALK_END && g->m_talk_player == ours && !(s->sent & B2_SENT_INTRO)) {
        coop_b2_send(s->wid, B2_TALK, B2_TALK_INTRO, 0, 0);
        s->sent |= B2_SENT_INTRO;
    }
    if (g->m_state == B2_KK_DEFEAT && g->m_talk_player == ours && g->m_sub_state >= B2_KK_DEFEAT_CLEAR &&
        g->m_sub_state != B2_HOLD_SUB && !(s->sent & B2_SENT_DEFEAT_END)) { /* (its box closed: what follows it, alike) */
        coop_b2_send(s->wid, B2_TALK, B2_TALK_DEFEAT, 1, 0);
        s->sent |= B2_SENT_DEFEAT_END;
    }
    /* his intro with a puppet (start_talk refuses it): its talk's end awaited, not our box */
    if (g->m_state == B2_KK_INTRO_TALK && coop_b2_puppet(g->closest_player())) {
        if (s->talkEnd == B2_TALK_INTRO || ++s->hold > B2_KK_INTRO_LATE) {
            g->m_talk_player = g->closest_player();
            g->change_state(B2_KK_INTRO_TALK_END);
            s->hold = 0;
            B2ST(9);
        }
    } else if (g->m_state == B2_KK_INTRO_TALK) {
        s->hold = 0;
    }
    /* his defeat with a puppet the nearest: past its box */
    if (g->m_state == B2_KK_KNOCKBACK && g->m_size_index == 0 && g->m_walk_speed == 0 && g->m_anm_model.finished()) {
        daPly_c *p = g->closest_player();
        if (coop_b2_puppet(p)) {
            if (g->is_anim_playing(B2_KK_ANIM_DAMAGE_B) || g->is_anim_playing(B2_KK_ANIM_DAMAGE_F)) {
                g->play_anim(B2_KK_ANIM_WAIT_ONCE);
            } else {
                g->change_state(B2_KK_DEFEAT);
                g->m_talk_player = p;
                g->m_sub_state = B2_HOLD_SUB; /* (its box, not ours: held till that player's closes) */
                s->hold = 0;
                B2ST(7);
            }
        }
    }
    if (g->m_state == B2_KK_DEFEAT && coop_b2_puppet(g->m_talk_player)) {
        if (g->m_sub_state == B2_KK_DEFEAT_MESSAGE) {
            g->m_sub_state = B2_HOLD_SUB;
            s->hold = 0;
        } else if (g->m_sub_state == B2_HOLD_SUB && (s->talkEnd == B2_TALK_DEFEAT || ++s->hold > B2_HOLD_MAX)) {
            g->m_sub_state = B2_KK_DEFEAT_CLEAR; /* (its Goombas, its copies, its vanish: from its box's end, alike) */
            s->talkEnd = B2_TALK_DEFEAT; /* (no word: no second wait at its vanish) */
            s->hold = 0;
        } else if (g->m_sub_state == B2_KK_DEFEAT_WAIT_TALK_END && (s->talkEnd == B2_TALK_DEFEAT || ++s->hold > B2_HOLD_MAX)) {
            coop_b2_kk_vanish(g);
            s->hold = 0;
        }
    }
    s->st = (u8)g->m_state;
    s->sub = g->m_sub_state;
}
/* down to hp: his own knockback (front), one size down */
static void coop_b2_kk_force(daKuriKing_c *g, int hp) {
    if (g->m_size_index <= hp || (g->m_state != B2_KK_WALK && g->m_state != B2_KK_BEHIND))
        return; /* (where his hits count: later) */
    g->m_size_index = (u8)(hp + 1);
    g->play_anim(B2_KK_ANIM_DAMAGE_F);
    g->m_walk_speed = (s16)(g->m_direction * -B2_KK_KNOCKBACK_SPEED);
    g->change_state(B2_KK_KNOCKBACK);
    B2ST(4);
}
static void coop_b2_kk_event(daKuriKing_c *g, CoopB2 *s, const CoopWorldEv *e, daPly_c *q) {
    if (e->arg[0] != B2_TALK)
        return;
    if (e->arg[1] == B2_TALK_DEFEAT && e->arg[2] == 1)
        s->talkEnd = B2_TALK_DEFEAT;
    if (e->arg[1] == B2_TALK_INTRO && e->arg[2] == 0 && g->m_state == B2_KK_INTRO_TALK) {
        g->m_talk_player = q;
        g->change_state(B2_KK_INTRO_TALK_END); /* (its update waits while that player talks) */
        s->hold = 0;
        B2ST(9);
    }
}

/* ---- Eyerok ---- */
#define EYE_IS(b, st) ((char *)(b)->m_state == (st))
static char *const k_eye_pat[6] = {s_body_pattern4_state, s_body_pattern5_state, s_body_pattern6_state,
                                   s_body_pattern7_state, s_body_pattern8_state, s_body_pattern9_state};
static void coop_b2_eye(daIwante_c *b, CoopB2 *s) {
    int j;
    /* its attack pattern: the authority's pick (B2_PATTERN), the others' body held at its own */
    if (EYE_IS(b, s_body_decision_state) && s_hands_alive != 0) {
        if (coop_world_am_authority()) {
            s->eyeDecide = 1;
        } else if (s->eyePend) {
            s_completion_count = 0; /* (body_decision_execute's, at its pick) */
            s_hands_ready = 0;
            s_fight_phase = s->eyePhase;
            b->m_timer2 = 0;
            b->set_state(k_eye_pat[s->eyePend - 4]);
            s->eyePend = 0;
            s->hold2 = 0;
            B2ST(10);
        } else if (++s->hold2 < B2_EYE_DECIDE_LATE) {
            if (b->m_timer2 < 2)
                b->m_timer2 = 2; /* (its execute returns while it counts) */
        }
    } else if (s->eyeDecide) {
        s->eyeDecide = 0;
        for (j = 0; j < 6 && (char *)b->m_state != k_eye_pat[j]; j++)
            ;
        if (j < 6 && coop_world_am_authority())
            coop_b2_send(s->wid, B2_PATTERN, s_fight_phase, (u8)(4 + j), 0);
    }
    if (!EYE_IS(b, s_body_decision_state))
        s->hold2 = 0;
    /* its talk, the nearest a puppet: past its box (no freeze of that player, no box of ours),
       its end awaited (body_talk_execute waits while its talker talks) */
    if (EYE_IS(b, s_body_talk_state) && b->m_sub_state == 0 && b->m_timer2 <= 1) {
        daPly_c *p = b->closest_player();
        if (coop_b2_puppet(p)) {
            b->m_talk_player = p;
            b->m_sub_state = 1;
            b->m_state_work1 = 1;
            B2ST(7);
        }
    }
    for (j = 0; j < 6 && (char *)b->m_state != k_eye_pat[j]; j++)
        ;
    if (j == 6)
        j = EYE_IS(b, s_body_decision_state) ? 6 : EYE_IS(b, s_body_talk_state) ? 7 : 8;
    s->st = (u8)j;
    s->sub = (u8)b->m_sub_state;
}
/* a hand down to hp; at 0 check_attacked's hand beaten */
static void coop_b2_eye_force(daIwante_c *b, int part, int hp) {
    daIwante_c *h = coop_b2_eye_hand(b, part);
    if (h == 0 || h->m_hit_points <= hp || EYE_IS(h, s_hand_defeat_state) || !(s_hands_alive & part))
        return;
    h->m_hit_points = (s8)hp;
    if (hp <= 0) {
        s_hands_alive = (u8)(s_hands_alive & ~part);
        s_completion_count++;
        s_special_pattern_threshold = -B2_EYE_SPECIAL_PICKS;
        h->set_state(s_hand_defeat_state);
    }
    B2ST(4);
}
static void coop_b2_eye_event(daIwante_c *b, CoopB2 *s, const CoopWorldEv *e) {
    u32 j = (u32)e->arg[2] - 4;
    (void)b;
    if (e->arg[0] != B2_PATTERN || j >= 6 || coop_world_am_authority() || e->from != coop_world_authority())
        return;
    s->eyePend = (u8)(4 + j); /* (played once its body picks: coop_b2_eye) */
    s->eyePhase = e->arg[1];
}

/* ---- Wiggler ---- */
static void coop_b2_wig(daHanachan_c *g, CoopB2 *s) {
    daPly_c *ours = g_players[0];
    /* its talks with our player: their start (its intro: the others' may not have begun it) and their
       end out (its retail wait is a one-frame step) */
    if (g->m_state == B2_WIG_MOVE_STOP && s->st != B2_WIG_MOVE_STOP && g->m_player == ours && !(s->sent & B2_SENT_INTRO)) {
        coop_b2_send(s->wid, B2_TALK, B2_TALK_INTRO, 0, 0);
        s->sent |= B2_SENT_INTRO;
    }
    if ((s->st == B2_WIG_DAMAGETALK || s->st == B2_WIG_MOVE_STOP) && g->m_state != s->st && g->m_player == ours)
        coop_b2_send(s->wid, B2_TALK, s->st == B2_WIG_MOVE_STOP ? B2_TALK_INTRO : B2_TALK_DAMAGE, 1, 0);
    if (coop_b2_puppet(g->m_player)) {
        if (g->m_state == B2_WIG_DEMOCALL) { /* (its box would open on the puppet: ours) */
            g->set_state(B2_WIG_MOVE_STOP);
            s->hold = 0;
            B2ST(9);
        } else if (g->m_state == B2_WIG_MOVE_STOP && (s->talkEnd == B2_TALK_INTRO || ++s->hold > B2_HOLD_MAX)) {
            Audio::load_and_set_music_layer3(NCS_BGM_BOSS); /* (no box of ours: no end_talk) */
            g->set_state(B2_WIG_MOVE_START);
            s->hold = 0;
            s->talkEnd = 0;
        } else if (g->m_state == B2_WIG_DAMAGE && g->m_anm_models[0].finished()) {
            g->set_state(B2_WIG_DAMAGETALK); /* (start_talk refuses the puppet: past its box) */
            s->hold = 0;
            B2ST(7);
        } else if (g->m_state == B2_WIG_DAMAGETALK && (s->talkEnd == B2_TALK_DAMAGE || ++s->hold > B2_HOLD_MAX)) {
            g->set_state(g->m_health > 1 ? B2_WIG_MOVE_START : B2_WIG_DEAD);
            s->hold = 0;
            s->talkEnd = 0;
        }
    }
    s->st = (u8)g->m_state;
    s->sub = 0;
}
/* down to hp: its own damage, aid's player its stomper */
static void coop_b2_wig_force(daHanachan_c *g, CoopB2 *s, int hp, int aid) {
    if (g->m_health - 1 <= hp || g->m_state == B2_WIG_DAMAGE || g->m_state == B2_WIG_DAMAGETALK || g->m_state == B2_WIG_DEAD ||
        g->m_state == B2_WIG_DEMOCALL || g->m_state == B2_WIG_MOVE_STOP || g->m_state == 0 /* STATE_DEMOWAIT */)
        return; /* (mid-hit, mid-talk, before its fight: later) */
    g->m_player = coop_b2_ply(aid);
    g->m_health = (u8)(hp + 2); /* (state_damage_init takes one) */
    g->set_state(B2_WIG_DAMAGE);
    B2ST(4);
}
static void coop_b2_wig_event(daHanachan_c *g, CoopB2 *s, const CoopWorldEv *e, daPly_c *q) {
    if (e->arg[0] != B2_TALK)
        return;
    if (e->arg[1] == B2_TALK_INTRO && (g->m_state == 0 /* STATE_DEMOWAIT */ || g->m_state == B2_WIG_DEMOCALL)) {
        g->m_player = q; /* (its intro began there, not here yet: this player's, past its box) */
        g->set_state(B2_WIG_MOVE_STOP);
        s->hold = 0;
        B2ST(9);
    }
    if (e->arg[2] == 1 && q == g->m_player)
        s->talkEnd = e->arg[1];
}

/* ---- a copy above the agreed HP: down to it, by its own damage ---- */
static void coop_b2_down(dActor_c *a, CoopB2 *s) {
    int part;
    switch (s->kind) {
    case B2_KBO:
        if (!s->bump && ((daBombking_c *)a)->m_health > s->hp[0])
            coop_b2_kbo_force((daBombking_c *)a, s->hp[0]);
        break;
    case B2_KW: coop_b2_kw_force((daBtn_c *)a, s, s->hp[0], s->by); break;
    case B2_KK: coop_b2_kk_force((daKuriKing_c *)a, s->hp[0]); break;
    case B2_WIG: coop_b2_wig_force((daHanachan_c *)a, s, s->hp[0], s->by); break;
    case B2_EYE:
        for (part = 1; part <= 2; part++)
            coop_b2_eye_force((daIwante_c *)a, part, s->hp[part]);
        break;
    }
}

/* ---- the class: snapshots and events ---- */
static void coop_b2_put(const dActor_c *a, u8 *d) {
    CoopB2 *s = coop_b2_follow((dActor_c *)a);
    int kind = coop_b2_kind(a->actor_id_value), k;
    coop_w_put16(d + 0, (u32)(a->m_pos.x >> 12));
    coop_w_put16(d + 2, (u32)(a->m_pos.y >> 12));
    coop_w_put16(d + 4, (u32)(a->m_pos.z >> 12));
    coop_w_put16(d + 6, (u16)a->m_angle.y);
    for (k = 0; k < 3; k++)
        d[8 + k] = (u8)(s != 0 ? s->hp[k] : 0x7f); /* (0x7f: not known) */
    d[11] = 0;
    if (kind == B2_KBO && ((const daBombking_c *)a)->m_intro_talked)
        d[11] |= B2_SNAP_INTRO;
    if (kind == B2_KW && ((const daBtn_c *)a)->m_state != B2_KW_WAITING)
        d[11] |= B2_SNAP_INTRO;
}
/* toward its decider's place, while it walks on its own (not in hands, not flying) */
static void coop_b2_place(dActor_c *a, const u8 *d, int angle) {
    s32 ex = ((s32)(s16)coop_w_get16(d + 0) << 12) - a->m_pos.x;
    s32 ey = ((s32)(s16)coop_w_get16(d + 2) << 12) - a->m_pos.y;
    s32 ez = ((s32)(s16)coop_w_get16(d + 4) << 12) - a->m_pos.z;
    if (coop_b2_abs(ex) + coop_b2_abs(ey) + coop_b2_abs(ez) <= B2_FAR) {
        ex -= ex >> 2; /* (three quarters now) */
        ey -= ey >> 2;
        ez -= ez >> 2;
    } else {
        B2ST(11);
    }
    a->m_pos.x += ex;
    a->m_pos.y += ey;
    a->m_pos.z += ez;
    a->m_prev_pos.x += ex;
    a->m_prev_pos.y += ey;
    a->m_prev_pos.z += ez;
    if (angle)
        a->m_angle.y = a->m_prev_angle.y = (s16)coop_w_get16(d + 6);
}
static void coop_b2_take(dActor_c *a, const u8 *d, s32 age) {
    CoopB2 *s = coop_b2_follow(a);
    int k, low = 0;
    (void)age;
    if (s == 0)
        return;
    for (k = 0; k < 3; k++)
        if ((s8)d[8 + k] < s->hp[k]) {
            s->hp[k] = (s8)d[8 + k]; /* (its decider's: lower, never higher) */
            low = 1;
        }
    switch (s->kind) {
    case B2_KBO: {
        daBombking_c *g = (daBombking_c *)a;
        if (KBO_IS(g, s_bombking_chase_state) || KBO_IS(g, s_walk_home_state) || KBO_IS(g, s_inactive_state) ||
            KBO_IS(g, s_activate_state) || KBO_IS(g, s_throw_bomb_state))
            coop_b2_place(a, d, KBO_IS(g, s_bombking_chase_state) || KBO_IS(g, s_walk_home_state));
        if ((d[11] & B2_SNAP_INTRO) && KBO_IS(g, s_inactive_state) && !g->m_intro_talked)
            g->m_intro_talked = 1; /* (its intro was over before we came) */
        break;
    }
    case B2_KW: {
        daBtn_c *g = (daBtn_c *)a;
        if (g->m_state == B2_KW_KING_WALKING)
            coop_b2_place(a, d, 1);
        if ((d[11] & B2_SNAP_INTRO) && g->m_state == B2_KW_WAITING && g->m_sub_state == B2_KW_INTRO_WAIT_PLAYER)
            g->m_sub_state = B2_KW_INTRO_WAIT_MSG_CLOSE; /* (its intro was over before we came) */
        break;
    }
    case B2_KK: {
        daKuriKing_c *g = (daKuriKing_c *)a;
        if (g->m_state == B2_KK_WALK || g->m_state == B2_KK_BEHIND)
            coop_b2_place(a, d, 1);
        break;
    }
    case B2_WIG: {
        daHanachan_c *g = (daHanachan_c *)a;
        if (g->m_state == B2_WIG_MOVE || g->m_state == 0 /* STATE_DEMOWAIT */)
            coop_b2_place(a, d, 0);
        break;
    }
    default:
        break;
    }
    B2ST(2);
    if (low) {
        s->by = (u8)coop_world_authority();
        coop_b2_down(a, s);
    }
}
static void coop_b2_event(dActor_c *a, const CoopWorldEv *e) {
    CoopB2 *s;
    daPly_c *q;
#ifdef COOP_WH_GRAB
    if (e->arg[0] >= COOP_WH_GRAB) { /* G5's token (King Bob-omb in a player's hands) */
        coop_world_held_event(a, e);
        return;
    }
#endif
    s = coop_b2_follow(a);
    q = coop_world_player(e->from);
    if (s == 0 || q == 0 || q == g_players[0])
        return;
    B2ST(3);
    if (e->arg[0] == B2_HURT) {
        u32 part = e->arg[1];
        s8 hp = (s8)e->arg[2];
        if (part >= 3)
            return;
        if (e->arg[3] == B2_HURT_RESET) { /* (King Bob-omb's: the authority's, his own reset here) */
            if (s->kind == B2_KBO && e->from == coop_world_authority() && hp > s->hp[0]) {
                s->hp[0] = hp;
                if (((daBombking_c *)a)->m_health < hp)
                    ((daBombking_c *)a)->m_health = hp;
            }
            return;
        }
        if (hp < s->hp[part]) {
            s->hp[part] = hp;
            s->by = e->from;
            coop_b2_down(a, s);
        }
        return;
    }
    switch (s->kind) {
    case B2_KBO: coop_b2_kbo_event((daBombking_c *)a, s, e, q); break;
    case B2_KW: coop_b2_kw_event((daBtn_c *)a, s, e); break;
    case B2_KK: coop_b2_kk_event((daKuriKing_c *)a, s, e, q); break;
    case B2_EYE: coop_b2_eye_event((daIwante_c *)a, s, e); break;
    case B2_WIG: coop_b2_wig_event((daHanachan_c *)a, s, e, q); break;
    }
}

#if COOP_DEBUG
/* the lab's test word: a hit decided here, by the boss's own damage path */
static void coop_b2_test(dActor_c *a, CoopB2 *s, int part) {
    int me = coop_world_me(), here = coop_b2_hp_here(a, s->kind, part);
    if (here <= 0)
        return;
    B2ST(13);
    switch (s->kind) {
    case B2_KBO: coop_b2_kbo_force((daBombking_c *)a, here - 1); break;
    case B2_KW: {
        daBtn_c *b = (daBtn_c *)a;
        if (b->m_state == B2_KW_GETTING_UP && b->m_sub_state == B2_KW_LIE_IDLE) {
            b->m_pounded = 1;
            b->m_pounder = g_players[0];
        }
        break;
    }
    case B2_KK: coop_b2_kk_force((daKuriKing_c *)a, here - 1); break;
    case B2_WIG: coop_b2_wig_force((daHanachan_c *)a, s, here - 1, me); break;
    case B2_EYE: coop_b2_eye_force((daIwante_c *)a, part, here - 1); break;
    }
}
#endif

/* ---- each frame, before the stage runs (coop_world_pkg_frame) ---- */
static void coop_b2_look(void) {
    static const u16 k_prof[5] = {PROFILE_BOMBKING, PROFILE_BATANKING, PROFILE_KURIKING, PROFILE_IWANTE, PROFILE_HANACHAN};
    int j;
    for (j = 0; j < 5; j++) {
        dActor_c *a = 0;
        while ((a = dActor_c::find_with_actor_id(k_prof[j], a)) != 0)
            coop_b2_follow(a);
    }
}
extern "C" void coop_b2_frame(void) {
    int k;
    if (!coop_world_on() || s_b2_level != (s8)s_w.s.level) {
        for (k = 0; k < B2_N; k++)
            g_coop_b2[k].wid = COOP_WID_NONE;
        s_b2_level = coop_world_on() ? (s8)s_w.s.level : (s8)-2;
        s_b2_look = 0;
        if (!coop_world_on())
            return;
    }
    if (s_b2_look-- == 0) {
        s_b2_look = B2_LOOK;
        coop_b2_look();
    }
    for (k = 0; k < B2_N; k++) {
        CoopB2 *s = &g_coop_b2[k];
        dActor_c *a;
        int part;
        if (s->wid == COOP_WID_NONE)
            continue;
        a = (dActor_c *)dActor_c::find_with_id(s->uid);
        if (a == 0 || a->should_be_killed || coop_b2_kind(a->actor_id_value) != s->kind) {
            s->wid = COOP_WID_NONE; /* (beaten, or the level went) */
            continue;
        }
#if COOP_DEBUG
        if (g_coop_b2_test != 0 && k == 0) {
            u32 t = g_coop_b2_test;
            g_coop_b2_test = 0;
            if ((t & 0xff) == 1)
                coop_b2_test(a, s, (int)((t >> 8) & 3));
        }
#endif
        /* what our copy decided in its last update: its HP lower, out */
        for (part = 0; part < 3; part++) {
            int h = coop_b2_hp_here(a, s->kind, part);
#if COOP_DEBUG
            s->here[part] = (s8)h;
#endif
            if (h < 0 || (s->kind == B2_KBO && s->bump))
                continue; /* (not known; a remote throw's landing: its thrower's) */
            if (h < s->hp[part]) {
                s->hp[part] = (s8)h;
                coop_b2_send(s->wid, B2_HURT, (u8)part, (u8)h, B2_HURT_HIT);
                B2ST(12);
            } else if (h > s->hp[part] && s->kind == B2_KBO && h == B2_KBO_HP && coop_world_am_authority() &&
                       KBO_IS((daBombking_c *)a, s_inactive_state)) {
                s->hp[part] = (s8)h; /* (his retail reset at home, alone long enough: out as the authority's) */
                coop_b2_send(s->wid, B2_HURT, (u8)part, (u8)h, B2_HURT_RESET);
            }
        }
        switch (s->kind) {
        case B2_KBO: coop_b2_kbo((daBombking_c *)a, s); break;
        case B2_KW: coop_b2_kw((daBtn_c *)a, s); break;
        case B2_KK: coop_b2_kk((daKuriKing_c *)a, s); break;
        case B2_EYE: coop_b2_eye((daIwante_c *)a, s); break;
        case B2_WIG: coop_b2_wig((daHanachan_c *)a, s); break;
        }
        coop_b2_down(a, s); /* (a copy not down yet, it could not be then: again) */
    }
}
/* our player's meeting with a boss: not out as a COOP_WEV_HIT (its hits are B2_HURT) */
static int coop_b2_meet(const dActor_c *t) {
    return t != 0 && coop_b2_kind(t->actor_id_value) != 0;
}

/* the class line (classes.inc): the authority's snapshots, everywhere */
#define COOP_WCLASS_B2(p) {(p), B2_SNAP, COOP_WCF_ALWAYS, coop_b2_put, coop_b2_take, coop_b2_event, 0}
