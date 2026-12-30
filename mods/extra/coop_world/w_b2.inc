/* coop_world.cpp's part (classes.inc includes it): WP-B2, the bosses to grab
   or to hit, with no lockstep (INVENTAIRE-1.4.md §4 WP-B2): King Bob-omb
   (BoB), King Whomp (WF), Goomboss (EXmb), Eyerok (SSLp), Wiggler (THIi).
   What they share is resident (the frame's driver, the agreed HP, the
   snapshots and events); each boss's own is in its level's overlay
   (CORE-API.md §10: its section, its CoopLvPkg, its class, its state in
   that overlay's bss), run only while that level is loaded.

   Each boss's own code runs on every console (its prediction: the puppets
   are players to it). The level authority decides it (no claim: its
   snapshots are the authority's: place, HP), except while a player holds
   King Bob-omb or he flies from that player's throw (G5's token: the
   holder's, given back to the authority once he is down).
   - A hit is decided where it happens: on our copy, by the retail code, for
     our player's doing or one of our own unshared objects' (a Goomba thrown
     at Goomboss, a Bob-omb's blast: our player's Bob-omb only, the one he
     carried, kicked or that chases him); the HP after it goes out (B2_HURT).
     The agreed HP is the least one any console decided: every copy is
     brought down to it by the boss's own damage path, once (a hit seen on
     two copies says the same HP: counted once). Nothing else takes HP away
     here: a puppet marks no object (cc.inc), our player's meetings with a
     boss do not go out as COOP_WEV_HIT (its level's meet hook: played as
     the puppet's they would hit again, later), King Whomp's back ignores a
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
#include "game/actors/enemy/bob_omb.h"
#include "game/actors/enemy/whomp.h"
#include "game/actors/boss/goomboss.h"
#include "msl/msl_core.h"
#include "game/actors/boss/eyerok.h"
#include "game/actors/boss/wiggler.h"
#include "game/camera/camera.h"
#include "game/player/player_dialog_ids.h"
#include "menu/message/message_screen.h"
#include "audio/sound_player.h"
#include "audio/sound_ids.h"
#include "engine/particle/particle_engine.h"
#include "engine/particle/particle_effect_ids.h"
#include "game/stage/area_ids.h"
extern dCamera_c *g_camera;
extern void play_bank3_sound_at_position(unsigned int id, const FxVec3 *v);
extern "C" void sound_set_range0(void);
extern "C" void sound_set_range2(void);

/* the events: COOP_WEV_CLASS on the boss's wid, arg[0] the code (G5's are 0xf0..0xff) */
#define B2_HURT    0xb0 /* arg[1] part (Eyerok's hands 1, 2; else 0), arg[2] its HP after (s8), arg[3] B2_HURT_* */
#define B2_TALK    0xb1 /* arg[1] B2_TALK_*, arg[2] 0 its talk began, 1 its talk is over (the sender's player talked) */
#define B2_GRAB    0xb2 /* King Bob-omb took the sender's player in his hands */
#define B2_PATTERN 0xb3 /* Eyerok's body: arg[1] s_fight_phase, arg[2] its body state (4..9: s_body_patternN_state) */
#define B2_KNOCK   0xb4 /* his knockback, its hit's console's (after its B2_HURT): the Goomboss's, arg[1] B2_KNOCK_*, arg[2]
                           his size after (his HP); King Bob-omb's (a blast), arg[2] his HP after */
#define B2_KNOCK_BACK 1 /* hit from behind (retail: ANIM_DAMAGE_B, knocked on along his walk; else from the front, back) */
#define B2_KNOCK_DIR  2 /* his m_direction +1 (else -1) */
#define B2_KNOCK_ON   0x80 /* (CoopB2.knock: one came; bits 2-3 the HP it is for) */
#define B2_STOP    0xb5 /* the Wiggler's stop where its head hurt a player, its console's: arg[1] its HP (m_health - 1) */
#define B2_STEP    0xb6 /* (x220) King Whomp's step at his decider: arg[1] his walk's frame there */
#define B2_HURT_HIT   0
#define B2_HURT_RESET 1 /* (King Bob-omb at home, alone long enough: retail's full HP back, the authority's) */
#define B2_TALK_INTRO  1
#define B2_TALK_DEFEAT 2
#define B2_TALK_DAMAGE 3

#define B2_SNAP 12      /* x, y, z (units) 0-5, angle 6-7, HP of parts 0..2 8-10, flags 11 */
#define B2_SNAP_INTRO 1 /* flags: its intro talk is over (Eyerok: its body awake) */
#define B2_LOOK 16      /* frames between two looks for a boss not yet followed */
#define B2_KINGS 3 /* the kings in the build, each once the lab has tried him: 1 King Bob-omb (BoB), 2 King Whomp
                       (WF), 3 both. King Whomp in for the lab's bot (the routes package's wf.tower, 5c877cf) */
#define B2_HOLD_MAX 300 /* frames a talk of another console's may hold a boss here (then it goes on) */
#define B2_FAR (400 << 12) /* a snapshot this far off (fx32, |x|+|y|+|z|): put there at once */
#define B2_HOLD_SUB 0x40 /* (a sub-state none of their steps has: their update does nothing) */

enum { B2_KBO = 1, B2_KW, B2_KK, B2_EYE, B2_WIG };

/* what we follow of a level's boss (its level part's g_coop_b2_NN, in that overlay's bss: 0 at each
   load; the lab reads it at the xMAP's address while that level runs): 32 bytes (29 used), 40 in debug builds */
struct CoopB2 {
    u16 wid;            /* 0  (kind 0: none followed) */
    u8 kind;            /* 2  B2_* (0: none) */
    u8 bump;            /* 3  King Bob-omb: his HP one more for a remote throw's landing */
    u32 uid;            /* 4  its actor here */
    s8 hp[3];           /* 8  the agreed HP, by part (the least decided anywhere) */
    s8 bumpHp;          /* 11 (his HP while bumped) */
    u8 st;              /* 12 its state at our last look (King Bob-omb: k_b2_kbo_st's index; Eyerok: k_b2_eye_pat's,
                                 6 picking, 7 talking, 8 another, 9 dormant; else its state) */
    u8 sub;             /* 13 its sub-state (or its step) */
    u8 holder;          /* 14 King Bob-omb: the aid holding him at our last look (COOP_AID_NONE) */
    u8 sent;            /* 15 B2_SENT_*: what of ours went out already */
    u8 talkEnd;         /* 16 B2_TALK_* its talker's console said (0: none yet); Eyerok: 1 once its puppet
                                 talker's talk showed, 2 once our player's did */
    u8 by;              /* 17 the last hit's decider (its B2_HURT's sender, ours too; two to one HP: the lower aid) */
    u8 eyeDecide;       /* 18 Eyerok: the authority's body was picking (its pick goes out) */
    u8 eyePend;         /* 19 Eyerok: the authority's pick not played yet (4..9; 0: none) */
    u8 eyePhase;        /* 20 (its s_fight_phase) */
    u8 look;            /* 21 frames till we look for it again (none followed) */
    u16 hold;           /* 22 frames a talk of another console's held it */
    u16 hold2;          /* 24 (Eyerok's body held picking; King Whomp off his back) */
#if COOP_DEBUG
    s8 here[3];         /* 26 its HP here at our last look (-1: not known) (the lab) */
    u8 dbg[3];          /* 29 (the lab, the Wiggler: its talker's aid, the last talk end taken (from << 4 | its
                                 state then), that end's HP) */
    u32 addr;           /* 32 its actor (the lab) */
#endif
    u8 cine;            /* 26 (36 in debug builds) the camera rule: its cinematic's trigger, aid + 1 (0: none), its mark
                                 for its next update (coop_b2_cine_put) */
    u8 waker;           /* 27 (37) Eyerok: its wake's trigger, aid + 1 (0: asleep; two wakes: the lower aid's) */
    u8 age;             /* 29 (39) its snapshot's age, for its take */
    u8 knock;           /* 28 (38) his last knockback as its hit's console played it (B2_KNOCK: B2_KNOCK_ON, the HP it is
                                 for in bits 2-3; the Goomboss: its side, his direction (B2_KNOCK_*); 0: none came) */
    u8 beatN;           /* 30 (40) (coop_b2_gone's count) */
    s8 slot;            /* 31 (41) its star's marker on the map + 1 (0: none) */
    u16 beat;           /* 32 (42) the boss seen with no HP left, its did + 1 (0: none) */
};
#define B2_SENT_INTRO      1
#define B2_SENT_INTRO_END  2
#define B2_SENT_GRAB       4
#define B2_SENT_DEFEAT     8
#define B2_SENT_DEFEAT_END 16
#define B2_TOOK            32 /* (the Wiggler: a snapshot of its decider's taken here) */


#if COOP_DEBUG
/* the lab's: 0 events out 1 bosses followed 2 snapshots taken 3 events taken 4 copies brought down
   5 remote throws (bumped) 6 held by a remote player 7 talks of a puppet passed 8 grabs of a puppet
   9 intros of a puppet 10 patterns taken 11 snapshots put at once 12 hits out 13 tests
   14 blasts on King Bob-omb not his hit here (another player's Bob-omb) 15 the Wiggler's stops taken (B2_STOP) */
u32 g_coop_b2_st[16];
#define B2ST(i) (g_coop_b2_st[i]++)
/* the lab's test word (lab cmd 6): cmd | part << 8: 1 a hit decided here, on the boss's part,
   by its own damage path (our player its author where it has one) */
u32 g_coop_b2_test;
#define B2_TEST(f) f
#else
#define B2ST(i) ((void)0)
#define B2_TEST(f) 0
#endif

/* ---- the bosses' own (their overlays: read only while one of them lives) ---- */
extern "C" char s_inactive_state[], s_intro_talk_state[], s_activate_state[], s_bombking_chase_state[],
    s_throw_bomb_state[], s_held_by_player_state[], s_thrown_state[], s_bounce_off_hill_state[],
    s_return_home_state[], s_home_talk_state[], s_damaged_state[], s_knockback_state[], s_get_up_state[],
    s_grab_player_state[], s_carry_player_state[], s_throw_player_state[], s_walk_home_state[],
    s_defeated_state[];
extern "C" char s_body_dormant_state[], s_body_decision_state[], s_body_talk_state[], s_body_pattern4_state[],
    s_body_pattern5_state[], s_body_pattern6_state[], s_body_pattern7_state[], s_body_pattern8_state[],
    s_body_pattern9_state[], s_hand_waiting_state[], s_hand_defeat_state[];
extern "C" unsigned char s_hands_alive, s_fight_phase, s_completion_count, s_hands_ready;
extern "C" int s_special_pattern_threshold;
extern "C" void coop_b2_kw_stood(dBgW *c, dActor_c *owner, dActor_c *other); /* (ARM, below) */

/* King Bob-omb (daBombking_c, ov078) */
#define B2_KBO_HP 3
#define B2_KBO_FLY 0         /* THROWN_STEP_FLY */
#define B2_KBO_LANDED 1      /* THROWN_STEP_LANDED, KNOCKBACK_STEP_LANDED */
#define B2_KBO_HOME_LANDED 2 /* RETURN_STEP_LANDED */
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
#define B2_KW_HP 3        /* BATTAN_KING_HIT_POINTS (his face's texture-pattern at 0 there, a frame on per pound) */
#define B2_KW_LEANING_IN 3
#define B2_KW_FALLING_ON_FACE 4
#define B2_KW_SLAMMING_DOWN 5
#define B2_KW_LIE_HURT 10    /* LIE_STEP_HURT_DONE (under it: lying, his rise his timer's or a squashed player's) */
#define B2_KW_WARM 30        /* BTN_CHASE_WARMUP_FRAMES (his walk's frames before his chase, his fall) */
#define B2_KW_NEAR FX32_CONST(500) /* a copy's walk held off his chase within it: past his lean's 400 (update_king_walking's)
                                      by more than a frame's run of both (x52, G7b: 600 had it walk 200 while its decider ran) */
/* (x52) his fall's clock, in updates since his lean began: LEANING_IN's 0-13 (his lean anim at that + 1, BTN_LEAN_TIP_FRAME
   15 at 13's), then FALLING_ON_FACE's (its timer + B2_KW_LEAN_N: its hop at 0, its tip from BTN_FALL_HOP_FRAMES on) */
#define B2_KW_LEAN_N 14
#define B2_KW_AGE 2          /* a snapshot's frames since it was taken (coop_w_snap_in's age, the link's) */
#define B2_KW_CLOCK_MAX 15   /* (the timer's nibble in his snapshot's flags: FALLING_ON_FACE's 15 still below its slam) */
#define B2_KW_TOPPLING 0x2000000 /* BTN_ACTOR_FLAG_TOPPLING (update_leaning_in's at his tip) */
#define B2_KW_HOP_V 0x46000  /* s_fall_speed_by_kind[1], the king's */
#define B2_KW_HOP_FRAMES 8   /* BTN_FALL_HOP_FRAMES */
#define B2_KW_TIP_STEP 304   /* DEG(1.67): his pitch speed's step a frame */
#define B2_KW_TIP_SLOPE 0x15 /* BTN_KING_TIP_LIFT_SLOPE */
extern AnimationFileRef g_battan_king_attack01_animation_file; /* (his fall's start: retail's s_battan_animation_files[5]) */
extern AnimationFileRef g_battan_king_walk_animation_file; /* (his walk's, looped: s_battan_animation_files[8 + 3]) */
extern AnimationFileRef g_battan_king_attack02_animation_file; /* (his slam's, lying: s_battan_animation_files[6]) */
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
#define B2_EYE_TALK_LATE B2_HOLD_MAX /* frames a body waits for its puppet talker's box to close (B2_TALK 1, its
    console's), past its hands' rise; its intro's ends too at the authority's first pick (a console that came in the
    fight: that box closed before it came). (x102) Its box never shows here: a puppet's state is its owner's only while
    the stage runs (coop_puppet_in), not in this frame hook, so 90 here began the fight 3 s after the hands rose on
    every screen but the talker's, the talker still reading, and its star 3 s into the last box (WP-C's night review,
    29/12) */
#define B2_EYE_WAKE 3 /* s_completion_count past IWANTE_NUM_HANDS: body_dormant_execute wakes it */
#define B2_EYE_BOTH 3 /* HANDS_BOTH (s_hands_alive, s_hands_ready: part 1 | part 2) */
/* Wiggler (daHanachan_c): 4 HP, its third stomp beats it */
#define B2_WIG_HP 3 /* m_health - 1 */
#define B2_WIG_DEMOCALL 1
#define B2_WIG_MOVE_STOP 2
#define B2_WIG_MOVE_START 3
#define B2_WIG_MOVE 4
#define B2_WIG_DAMAGE 5
#define B2_WIG_DAMAGETALK 6
#define B2_WIG_DEAD 7
#define B2_WIG_DAMAGE_STOP 8 /* (its head hurt a player: 8 stop, 9 its 90 frames' wait, 10 its walk again) */
#define B2_WIG_DAMAGE_START 10
#define B2_WIG_PLACED (1u << 0 | 1u << B2_WIG_MOVE_START | 1u << B2_WIG_MOVE | 1u << B2_WIG_DAMAGE | 1u << B2_WIG_DAMAGETALK | \
                       1u << B2_WIG_DAMAGE_STOP | 1u << 9 | 1u << B2_WIG_DAMAGE_START) /* (its states its snapshots place) */
#define B2_WIG_START_MAX 30 /* frames its walk start may wait for a puppet's held step (retail: ~18 for its talker) */
#define B2_WIG_AIM_HOLD 30 /* frames a copy's own turn pick waits after a snapshot (its decider's aim meanwhile) */
#define B2_WIG_CALL_WAIT 16 /* frames a call held here waits past its decider's first snapshot, per aid + 1 (its call's B2_TALK first) */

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

/* ---- resident: what every level's part shares ---- */
/* a level's part, for the driver below (plain data in that overlay: passed on each call, kept nowhere) */
typedef struct CoopB2Ops {
    u16 profile; /* its boss's */
    u8 kind;     /* B2_* */
    u8 cine;     /* 1: its step gives it its camera rule mark (s->cine) each frame */
    int (*hp)(dActor_c *a, int part);                       /* its HP here, by part (-1: none, not known) */
    void (*step)(dActor_c *a, CoopB2 *s);                   /* its own, each frame (its talks, its holds) */
    void (*down)(dActor_c *a, CoopB2 *s);                   /* a copy above the agreed HP: down, by its own damage */
    void (*event)(dActor_c *a, CoopB2 *s, const CoopWorldEv *e, daPly_c *q); /* its own codes (and B2_HURT_RESET) */
    void (*take)(dActor_c *a, CoopB2 *s, const u8 *d);      /* its place from its decider's snapshot (0: none) */
    u8 (*flags)(const dActor_c *a);                         /* its snapshot's flags (0: none) */
    void (*test)(dActor_c *a, CoopB2 *s, int part, int hp); /* (debug builds: the lab's test word, its hit to hp) */
    u16 track; /* (x228) its star's marker on the map: its field's offset (0: a key, none) */
} CoopB2Ops;
#define B2_TRACK(T, f) ((u16)(u32)&((T *)0)->f)
static CoopB2 *coop_b2_follow_with(dActor_c *a, CoopB2 *s, const CoopB2Ops *o) {
    CoopWid w;
    int k;
    if (s->kind != 0)
        return s->uid == a->unique_id ? s : 0;
    if (a->should_be_killed || a->actor_id_value != o->profile)
        return 0;
    w = coop_world_wid(a);
    if (w == COOP_WID_NONE)
        return 0; /* (an Eyerok hand: its body's) */
    MI_CpuClear8(s, sizeof(*s));
    s->wid = w;
    s->kind = o->kind;
    s->uid = a->unique_id;
    s->holder = COOP_AID_NONE;
    s->by = (u8)coop_world_authority();
    for (k = 0; k < 3; k++) {
        int h = o->hp(a, k);
        s->hp[k] = (s8)(h < 0 ? (o->kind == B2_EYE && k != 0 ? B2_EYE_HAND_HP : 0) : h);
    }
#if COOP_DEBUG
    s->addr = (u32)a;
#endif
    B2ST(1);
    return s;
}
static void coop_b2_put_with(const dActor_c *a, u8 *d, CoopB2 *s, const CoopB2Ops *o) {
    int k;
    s = coop_b2_follow_with((dActor_c *)a, s, o);
    coop_w_put16(d + 0, (u32)(a->m_pos.x >> 12));
    coop_w_put16(d + 2, (u32)(a->m_pos.y >> 12));
    coop_w_put16(d + 4, (u32)(a->m_pos.z >> 12));
    coop_w_put16(d + 6, (u16)a->m_angle.y);
    for (k = 0; k < 3; k++)
        d[8 + k] = (u8)(s != 0 ? s->hp[k] : 0x7f); /* (0x7f: not known) */
    d[11] = o->flags != 0 ? o->flags(a) : 0;
}
static void coop_b2_take_with(dActor_c *a, const u8 *d, CoopB2 *s, const CoopB2Ops *o) {
    int k, low = 0;
    s = coop_b2_follow_with(a, s, o);
    if (s == 0)
        return;
    for (k = 0; k < 3; k++)
        if ((s8)d[8 + k] < s->hp[k]) {
            s->hp[k] = (s8)d[8 + k]; /* (its decider's: lower, never higher) */
            low = 1;
        }
    if (o->take != 0)
        o->take(a, s, d);
    B2ST(2);
    if (low) {
        s->by = (u8)coop_world_authority();
        o->down(a, s);
    }
}
static void coop_b2_event_with(dActor_c *a, const CoopWorldEv *e, CoopB2 *s, const CoopB2Ops *o) {
    daPly_c *q;
#ifdef COOP_WH_GRAB
    if (e->arg[0] >= COOP_WH_GRAB) { /* G5's token (King Bob-omb in a player's hands) */
        coop_world_held_event(a, e);
        return;
    }
#endif
    s = coop_b2_follow_with(a, s, o);
    q = coop_world_player(e->from);
    if (s == 0 || q == 0 || q == g_players[0])
        return;
    B2ST(3);
    if (e->arg[0] == B2_HURT && e->arg[3] == B2_HURT_HIT) {
        u32 part = e->arg[1];
        s8 hp = (s8)e->arg[2];
        if (part < 3 && hp < s->hp[part]) {
            s->hp[part] = hp;
            s->by = e->from;
            o->down(a, s);
        } else if (part < 3 && hp == s->hp[part] && e->from < s->by) {
            s->by = e->from; /* (two hits to that HP, decided apart: the lower aid's, alike everywhere) */
        }
        return;
    }
    o->event(a, s, e, q);
}
extern daPly_c *g_closest_player_cache; /* closest_player's answer, its actor's update (0: none yet) */
/* the camera rule (user 26/12: a cinematic takes the camera and the controls of its trigger only; WP-S's
   coop_native/cine.inc): p's mark, aid + 1 (ours: me1) */
static u8 coop_b2_tag(const daPly_c *p, u8 me1) {
    return coop_b2_puppet(p) ? (u8)(coop_world_aid_of((const dActor_c *)p) + 1) : me1;
}
/* the mark its step gave it (s->cine), for its update this frame. Another player's: our camera as that update
   found it, its nearest player that player's puppet (no talk, no lock of ours: the puppet branches below);
   ours: as retail (our player its talker, the steps' own where a puppet is nearer). A star or a key born in
   that update takes it (Goomboss's key, Eyerok's and the Wiggler's star) */
static void coop_b2_cine_put(dActor_c *a, const CoopB2 *s) {
    u8 t = s->cine;
    if (t != 0 && t != (u8)(coop_world_me() + 1))
        t |= COOP_CINE_NEAR;
    COOP_ACTOR_CINE(a) = (u8)((COOP_ACTOR_CINE(a) & COOP_CINE_HOLD) | t);
}
void death_table_set_bit(int id); /* (retail, stage_scene.cpp: the current level's death row) */
/* (x228, 30/12) a boss beaten and gone: its death bit, that retail never sets (mark_for_destruction alone, its course
   left with its star; the bullies' and the Boos' own words say theirs). A player back in the course before the star was
   taken, or the first to join one who beat it alone, had it up again, whole, beside its star, at that console alone
   (Luigi back 8 s after King Whomp's end, WF 1 2J, BOT-NAV on l81). Every B2_LOOK frames, in a session or alone: its
   defeat's talk and end outlast that; a level left in the fight has it with its HP, nothing set */
static void coop_b2_gone(CoopB2 *s, const CoopB2Ops *o) {
    dActor_c *a = 0;
    if ((++s->beatN & (B2_LOOK - 1)) != 0)
        return;
    while ((a = dActor_c::find_with_actor_id(o->profile, a)) != 0 && a->m_death_table_id < 0)
        ; /* (an Eyerok hand: its body's) */
    if (a != 0 && !a->should_be_killed) {
        s->beat = o->hp(a, 0) == 0 || (o->hp(a, 1) == 0 && o->hp(a, 2) == 0) ? (u16)(a->m_death_table_id + 1) : 0;
        s->slot = o->track != 0 ? (s8)(*((s8 *)a + o->track) + 1) : 0;
    } else {
        if (s->beat != 0)
            death_table_set_bit(s->beat - 1);
        else if (s->slot > 0) { /* (a newcomer's, gone by that bit, not beaten here: its marker with it, else a second
                                   star on the map beside the one out) */
            s->slot--;
            g_players[0]->untrack_star(s->slot);
        }
        s->beat = 0;
        s->slot = 0;
    }
}
/* each frame, from its level's frame hook (after the core's, before the stage runs) */
static void coop_b2_frame_with(CoopB2 *s, const CoopB2Ops *o) {
    dActor_c *a;
    int part;
    coop_b2_gone(s, o);
    if (!coop_world_on()) {
        s->kind = 0;
        return;
    }
    if (s->kind == 0) {
        if (s->look != 0) {
            s->look--;
            return;
        }
        s->look = B2_LOOK;
        for (a = 0; (a = dActor_c::find_with_actor_id(o->profile, a)) != 0 && coop_b2_follow_with(a, s, o) == 0;)
            ;
        if (s->kind == 0)
            return;
    }
    a = (dActor_c *)dActor_c::find_with_id(s->uid);
    if (a == 0 || a->should_be_killed || a->actor_id_value != o->profile) {
        s->kind = 0; /* (beaten, or the level went) */
        return;
    }
#if COOP_DEBUG
    if (g_coop_b2_test != 0) {
        u32 t = g_coop_b2_test;
        int p = (int)((t >> 8) & 3), h = o->hp(a, p);
        g_coop_b2_test = 0;
        if ((t & 0xff) == 1 && o->test != 0 && h > 0) {
            B2ST(13);
            o->test(a, s, p, h - 1);
        }
    }
#endif
    /* what our copy decided in its last update: its HP lower, out */
    for (part = 0; part < 3; part++) {
        int h = o->hp(a, part);
#if COOP_DEBUG
        s->here[part] = (s8)h;
#endif
        if (h < 0 || s->bump)
            continue; /* (not known; a remote throw's landing: its thrower's) */
        if (h < s->hp[part]) {
            s->hp[part] = (s8)h;
            s->by = (u8)coop_world_me(); /* (ours: what that hit sets off, ours) */
            coop_b2_send(s->wid, B2_HURT, (u8)part, (u8)h, B2_HURT_HIT);
            B2ST(12);
        }
    }
    g_closest_player_cache = 0; /* (its own nearest player: the cache held the last update's, another actor's) */
    o->step(a, s);
    o->down(a, s); /* (a copy not down yet, it could not be then: again) */
    if (o->cine)
        coop_b2_cine_put(a, s);
    g_closest_player_cache = 0;
}

/* a level's part: its boss's state (that overlay's bss), its class (asked again each use: coop_world_class),
   its hooks (called only while its overlay is loaded), its CoopLvPkg (its line in lv_pkgs.inc); its frame fw
   (coop_b2_frame_with, or its level part's own before it: the Wiggler's) */
#define B2_TAB 0 /* (its level's data lines, a CoopLvTab: 0 none; BoB's, below) */
#define B2_LEVEL(nn, sub, prof, ops) B2_LEVEL_FW(nn, sub, prof, ops, coop_b2_frame_with)
#define B2_LEVEL_FW(nn, sub, prof, ops, fw)                                                              \
    extern "C" CoopB2 g_coop_b2_##nn;                                                                    \
    CoopB2 g_coop_b2_##nn;                                                                               \
    static void coop_lv##nn##_b2_cput(const dActor_c *a, u8 *d) { coop_b2_put_with(a, d, &g_coop_b2_##nn, &ops); } \
    static void coop_lv##nn##_b2_ctake(dActor_c *a, const u8 *d, s32 age) {                                  \
        g_coop_b2_##nn.age = (u8)age;                                                                    \
        coop_b2_take_with(a, d, &g_coop_b2_##nn, &ops);                                                  \
    }                                                                                                    \
    static void coop_lv##nn##_b2_cevent(dActor_c *a, const CoopWorldEv *e) { coop_b2_event_with(a, e, &g_coop_b2_##nn, &ops); } \
    static CoopWorldClass s_lv##nn##_b2_cls = {(prof), B2_SNAP, COOP_WCF_ALWAYS, coop_lv##nn##_b2_cput,      \
                                               coop_lv##nn##_b2_ctake, coop_lv##nn##_b2_cevent, 0};              \
    static const CoopWorldClass *coop_lv##nn##_b2_cls(u16 profile) { return profile == (prof) ? &s_lv##nn##_b2_cls : 0; } \
    static void coop_lv##nn##_b2_frame(void) { fw(&g_coop_b2_##nn, &ops); }                               \
    static int coop_lv##nn##_b2_meet(dCc_c *cc, dActor_c *t, CoopWid w, u32 flags, int kind) {              \
        (void)cc; (void)w; (void)flags; /* (our player's meeting with it: not a COOP_WEV_HIT, B2_HURT) */  \
        return kind != 2 && t != 0 && t->actor_id_value == (prof);                                       \
    }                                                                                                    \
    CoopLvPkg coop_lv##nn##_b2 = {COOP_LV_MAGIC, (sub), {0, 0, 0}, coop_lv##nn##_b2_cls, coop_lv##nn##_b2_frame, \
                                  0, 0, coop_lv##nn##_b2_meet, 0, 0, 0, B2_TAB};

/* ---- the level parts (one boss each, its level's overlay) ---- */
#if B2_KINGS & 1 /* King Bob-omb (without: BoB as with the core alone) */
#pragma section coop_lv06 begin
/* ---- King Bob-omb ---- */
/* his states, by their index in k_b2_kbo_st (one look a call, small compares: his part fits OV014) */
enum {
    B2_KST_INACTIVE, B2_KST_INTRO_TALK, B2_KST_ACTIVATE, B2_KST_CHASE, B2_KST_THROW_BOMB, B2_KST_HELD, B2_KST_THROWN, B2_KST_BOUNCE,
    B2_KST_RETURN_HOME, B2_KST_HOME_TALK, B2_KST_DAMAGED, B2_KST_KNOCKBACK, B2_KST_GET_UP, B2_KST_GRAB_PLAYER, B2_KST_CARRY_PLAYER,
    B2_KST_THROW_PLAYER, B2_KST_WALK_HOME, B2_KST_DEFEATED, B2_KST_N
};
static char *k_b2_kbo_st[B2_KST_N] = {s_inactive_state, s_intro_talk_state, s_activate_state, s_bombking_chase_state,
    s_throw_bomb_state, s_held_by_player_state, s_thrown_state, s_bounce_off_hill_state, s_return_home_state,
    s_home_talk_state, s_damaged_state, s_knockback_state, s_get_up_state, s_grab_player_state,
    s_carry_player_state, s_throw_player_state, s_walk_home_state, s_defeated_state};
#define B2_KM(n) (1u << B2_KST_##n)
#define B2_KBO_IN(st, m) ((1u << (st)) & (m))
/* on his feet, walking on his own: a hit lands there, a grab takes him */
#define B2_KBO_FREE (B2_KM(CHASE) | B2_KM(WALK_HOME) | B2_KM(THROW_BOMB) | B2_KM(ACTIVATE) | B2_KM(DAMAGED) | B2_KM(GET_UP))
#define B2_KBO_HANDS (B2_KM(GRAB_PLAYER) | B2_KM(CARRY_PLAYER) | B2_KM(THROW_PLAYER)) /* (a player in his hands) */
/* (dead, l45) his code, from here to coop_lv06_b2_test, in OV078, his own bank, BoB's (stage_scene.cpp
   s_level_actor_banks: loaded and dropped with BoB's overlay; tools/fast_mod_build.py OV_SECTIONS), not in
   BoB's overlay: its room in the level slot. Code only: his data, above and below, stays in BoB's */
#pragma section coop_lv06 end
#pragma define_section coop_ov078 ".coop_ov078" ".coop_ov078_bss" RWX
#pragma section coop_ov078 begin
static int coop_b2_kbo_st(daBombking_c *k) { /* (B2_KST_N: none of them) */
    int j;
    for (j = 0; j < B2_KST_N && (char *)k->m_state != k_b2_kbo_st[j]; j++)
        ;
    return j;
}
/* his state set by our code. (G5 29/12, x39 ter) Retail ends his bomb throw at its release (tick_throw_bomb) or by a
   knockback (its check_knockback_hit: detonate_spawned_bombs), never with its Bob-omb still in his hand; ours (a
   remote player's grab of him or his of one, a remote throw's landing) left it there: INERT on his hand's matrix
   (update_hand_matrix), its fuse unburnt (update_inert_variant), never thrown nor gone off, and his next throws
   waited for its slot (tick_chase). BoB 1 2J, BOT-NAV's l67lean 051321: Mario's King with it 43 s, unlit; Luigi's
   copy, thrown there, went off at its first unlit snapshot (coop_wh_take_pos), alone. Now let go as at its release
   (lit, after its nearest player): it falls from his hand, its decider's place and end its copies'. A remote blast's
   knockback (B2_KNOCK) in his chase, his throw or with a player in his hands does what his own does there (tick_chase,
   tick_throw_bomb, the hands' ticks: detonate_spawned_bombs): his Bob-ombs off, hurting none, on every console as at
   the blast's (its own tick's). Before, there only in his throw: a console late in its throw set its copies off while
   his decider, chasing already, kept them (dead's review) */
static void coop_b2_kbo_set(daBombking_c *k, int st) {
    int i = k->m_spawn_slot, cur = coop_b2_kbo_st(k);
    daBmb_c *b;
    if (st == B2_KST_KNOCKBACK && B2_KBO_IN(cur, B2_KBO_HANDS | B2_KM(CHASE) | B2_KM(THROW_BOMB)))
        k->detonate_spawned_bombs();
    else if (cur == B2_KST_THROW_BOMB && k->m_spawned_thrown[i] == 0 &&
             (b = (daBmb_c *)dActor_c::find_with_id((u32)k->m_spawned_id[i])) != 0) {
        b->chase_closest_player();
        b->m_carry_matrix = 0;
        k->m_spawned_thrown[i] = 1;
    }
    k->king_bob_omb_set_state(k_b2_kbo_st[st]);
}
/* down to hp by his own landing: a hop in place, his HP one more (the
   landing's sounds, dust, damage and, at 0, his defeat talk); by a blast (its console's B2_KNOCK for that HP
   came): retail's knockback, its hops at that console's place (coop_lv06_b2_take). Just landed from a remote
   throw (its verdict just after his landing): no hop, his HP only; at 0, landed there as at retail's landing at 0 */
static void coop_b2_kbo_force(daBombking_c *k, CoopB2 *s, int hp) {
    int st = coop_b2_kbo_st(k);
    int knock = (s->knock & B2_KNOCK_ON) && ((s->knock >> 2) & 3) == hp;
    if (B2_KBO_IN(st, B2_KBO_HANDS)) {
        if (!knock) {
            if (hp > 0) /* (a player in his hands: no hop, his HP only) */
                k->m_health = hp;
            return;
        }
        /* a blast's knockback (its B2_KNOCK, coop_lv06_b2_event) in his hands: retail's (tick_grab_player's), the
           player let go. Without, a grab of our player here as the blast knocked him back at his decider's: his
           throw here, his hops there, 870 apart 4.2 s, his dust (177, 27) at one console alone (BoB 1 2J, x20) */
        if (k->m_held_actor != 0) {
            k->m_held_actor->be_thrown(0, FX32_CONST(80), k->m_angle.y);
            k->m_talking_player = k->m_held_actor;
            k->m_held_actor = 0;
        }
    } else if (!B2_KBO_IN(st, B2_KBO_FREE) || !k->m_with_mesh_clsn.is_on_ground())
        return; /* (in the air, at home, beaten: later) */
    if (st == B2_KST_DAMAGED && (hp > 0 || !knock)) {
        k->m_health = hp; /* (his landing's damage plays already: a remote throw's, its verdict just after) */
        if (hp <= 0) {
            /* (that verdict his last: landed at 0 where he is, as his thrower's copy, not a hop more (b2-s39: 380 up,
               his defeat a second after its console's); retail's landing at 0 waits there for his talker, a puppet:
               its console's word, then his defeat (coop_lv06_b2_step). enter_thrown: not grabbable at 0) */
            coop_b2_kbo_set(k, B2_KST_THROWN);
            k->m_action_step = B2_KBO_LANDED;
            k->m_speed.y = 0;
            k->m_horz_speed = 0;
        }
        B2ST(4);
        return;
    }
    k->m_health = hp + 1;
    if (knock) {
        /* (set from the frame hook, before his update: his tick_knockback, before update_pos, would see last frame's
           ground and land at once; enter_thrown clears it, enter_knockback does not) */
        k->m_with_mesh_clsn.clear_ground_flag();
        coop_b2_kbo_set(k, B2_KST_KNOCKBACK); /* (enter_knockback: his HP one less, his first hop) */
        B2ST(4);
        return;
    }
    coop_b2_kbo_set(k, B2_KST_THROWN);
    k->m_horz_speed = 0; /* (in place) */
    B2ST(4);
}
/* his Bob-ombs: his decider's King's alone, every console's (s_lv06_b2_dyn, G5 29/12, x39; each console's King
   threw his own before, at its nearest player). A blast is his hit at the console that decides its Bob-omb only:
   one hit a blast (retail's check_knockback_hit takes any) */
/* (x223, 30/12) his heavy landing (boss dust, 27) seen in his update just before: at the end of a throw (tick_thrown,
   gone on to his next state in the same update), off the summit and at his bounce there, home again */
#define B2_KBO_DUST_T 45 /* frames (1.5 s): one of ours as recent is the same landing's */
static int coop_b2_kbo_landed(const daBombking_c *k, const CoopB2 *s, int st) {
    int sub = k->m_action_step;
    if (s->st == B2_KST_THROWN && s->sub == B2_KBO_FLY)
        return st == B2_KST_THROWN ? sub == B2_KBO_LANDED : B2_KBO_IN(st, B2_KM(DAMAGED) | B2_KM(DEFEATED) | B2_KM(BOUNCE));
    if (st == B2_KST_BOUNCE)
        return s->st != B2_KST_BOUNCE || s->sub != sub;
    return st == B2_KST_RETURN_HOME && s->st == B2_KST_RETURN_HOME && sub == B2_KBO_HOME_LANDED && s->sub != sub;
}
/* (x51) of two grabs at once, aid a's over aid b's: the authority's player first, else the lower aid's. The same at
   every console: one player in his hands on every screen. (x227: not his owner's, each victim claims him) */
static int coop_b2_kbo_first(int a, int b) {
    int d = coop_world_authority();
    return a == d || (b != d && a < b);
}
/* aid from's player q in his hands there: here too; 0: not from his state here */
#define B2_KBO_GRAB_T 45 /* frames a grab waits for that */
static int coop_b2_kbo_take(daBombking_c *k, CoopB2 *s, int from, daPly_c *q) {
    /* (x51) a grab there while another player is in his hands here (two grabs at once, each console's King his
       own player): the first by coop_b2_kbo_first his here too, ours let go as retail lets go at a blast (x20's).
       Without, a player in his hands on one screen, another on the other (BoB 1 2J) */
    int st = coop_b2_kbo_st(k);
    daPly_c *h = k->m_held_actor;
    int swap = B2_KBO_IN(st, B2_KBO_HANDS) && h != 0 && h != q &&
               coop_b2_kbo_first(from, coop_world_aid_of((const dActor_c *)h));
    if (!B2_KBO_IN(st, B2_KBO_FREE & ~B2_KM(DAMAGED)) && !swap)
        return B2_KBO_IN(st, B2_KBO_HANDS);
    if (swap && h == g_players[0])
        h->be_thrown(0, FX32_CONST(80), k->m_angle.y);
    k->m_held_actor = q;
    k->m_horz_speed = 0;
    coop_b2_kbo_set(k, B2_KST_GRAB_PLAYER);
    B2ST(8);
    return 1;
}
static void coop_lv06_b2_step(dActor_c *a, CoopB2 *s) {
    daBombking_c *k = (daBombking_c *)a;
    u8 me = (u8)coop_world_me();
    daPly_c *ours = g_players[0];
    int st = coop_b2_kbo_st(k);
    int fly = st == B2_KST_THROWN && k->m_action_step == B2_KBO_FLY;
    int i;
    /* (x223) told by his decider; a copy with none of its own by then (its verdict first, its state put on by our code
       past its landing) makes it at that word (coop_lv06_b2_event): at Mario's alone, 0.63 s (BoB 4 2J, l78) */
    if (s->hold2 != 0)
        s->hold2--;
    if (s->eyePend != 0) { /* (x225) */
        daPly_c *q = coop_world_player(s->eyePend - 1);
        if (s->eyeDecide-- == 0 || !coop_b2_puppet(q) || coop_b2_kbo_take(k, s, s->eyePend - 1, q))
            s->eyePend = 0;
        st = coop_b2_kbo_st(k);
    }
    if (coop_b2_kbo_landed(k, s, st)) {
        s->hold2 = B2_KBO_DUST_T;
        if (coop_world_decides(a))
            coop_b2_send(s->wid, B2_STEP, 0, 0, 0);
    }
    if ((k->m_hurt_clsn.hit_flags & DCC_EXPLOSION) && k->m_hurt_clsn.other_owner != 0) {
        dActor_c *b = dActor_c::find_with_id(k->m_hurt_clsn.other_owner);
        if (b != 0 && b->actor_id_value == PROFILE_BOMBHEI && !coop_world_decides(b)) {
            k->m_hurt_clsn.hit_flags &= ~DCC_EXPLOSION;
            B2ST(14);
        }
    }
    /* not his decider here: no throw of his own (his sweep of his slots waits with it). His decider's Bob-omb come
       (marked 2) is his to throw while he chases (enter_throw_bomb's spawn, a free slot's: his decider's, none
       here), after the throw he is in (its Bob-omb his till its release: one a slot); else it goes on without him */
    if (!coop_world_decides(a)) {
        k->m_throw_cooldown = 2;
        for (i = 0; i < 2; i++)
            if (k->m_spawned_thrown[i] == 2 && st != B2_KST_THROW_BOMB) {
                k->m_spawned_thrown[i] = st != B2_KST_CHASE;
                if (st == B2_KST_CHASE) {
                    k->m_spawn_slot = i;
                    coop_world_parent_set(a);
                    coop_b2_kbo_set(k, st = B2_KST_THROW_BOMB);
                    coop_world_parent_set(0);
                }
            }
    }
    /* his retail reset at home, alone long enough (full HP, his intro again): out as the authority's */
    if (st == B2_KST_INACTIVE && k->m_health == B2_KBO_HP && s->hp[0] < B2_KBO_HP && coop_world_am_authority()) {
        s->hp[0] = B2_KBO_HP;
        s->knock = 0; /* (a knockback of before: none of these HP) */
        coop_b2_send(s->wid, B2_HURT, 0, B2_KBO_HP, B2_HURT_RESET);
    }
    /* a remote throw's landing is its thrower's to count */
    if (fly && !s->bump && s->st == B2_KST_HELD && s->holder != me && k->m_health > 0) {
        k->m_health++;
        s->bump = 1;
        s->bumpHp = (s8)k->m_health;
        B2ST(5);
    }
    if (s->bump && !fly) {
        if (k->m_health == s->bumpHp)
            k->m_health--; /* (no landing on the arena: given back) */
        s->bump = 0;
    }
    if (s->bump && s->hp[0] < s->bumpHp - 1) { /* the thrower's verdict, before our landing: it lands at it */
        k->m_health = s->hp[0] + 1;
        s->bump = 0;
    }
    s->holder = COOP_AID_NONE;
    if (st == B2_KST_HELD && k->m_held_actor != 0) {
        int h = coop_world_aid_of((const dActor_c *)k->m_held_actor);
        s->holder = h >= 0 ? (u8)h : COOP_AID_NONE;
        /* his talker his last holder, as retail makes it the last player he threw: his defeat's talk, then his
           star, that of the player whose throw beat him (the lab, b2-s32: Luigi's from the intro, Mario's throw,
           Luigi's console took the star's camera) */
        k->m_talking_player = k->m_held_actor;
    }
    /* our player in his hands: ours to say (the victim decides) */
    if (st == B2_KST_GRAB_PLAYER && k->m_held_actor == ours && ours != 0) {
        if (!(s->sent & B2_SENT_GRAB)) {
            coop_world_claim(s->wid); /* (x227: his place and his swing ours while he holds us, as a Chuckya's) */
            coop_b2_send(s->wid, B2_GRAB, 0, 0, 0);
            s->sent |= B2_SENT_GRAB;
        }
    } else if (!B2_KBO_IN(st, B2_KBO_HANDS)) {
        s->sent &= ~B2_SENT_GRAB;
    } else if (coop_b2_puppet(k->m_held_actor)) {
        coop_wg_pose(k->m_held_actor, a)
    }
    /* his talks with our player: the others' copy waits on them */
    if (st == B2_KST_INTRO_TALK && k->m_talking_player == ours && !(s->sent & B2_SENT_INTRO)) {
        coop_b2_send(s->wid, B2_TALK, B2_TALK_INTRO, 0, 0);
        s->sent |= B2_SENT_INTRO;
    }
    if (st == B2_KST_INACTIVE && !k->m_intro_talked)
        s->sent &= ~B2_SENT_INTRO;
    if (st == B2_KST_DEFEATED && k->m_talking_player == ours && !(s->sent & B2_SENT_DEFEAT)) {
        coop_b2_send(s->wid, B2_TALK, B2_TALK_DEFEAT, 0, 0);
        s->sent |= B2_SENT_DEFEAT;
    }
#ifdef COOP_WH_GRAB
    { /* in a remote player's hands (G5's token): his held state with its puppet */
        int h = coop_world_held_by(s->wid);
        daPly_c *q = h >= 0 && h != me ? coop_world_player(h) : 0;
        if (q != 0 && coop_b2_puppet(q) && !(st == B2_KST_HELD && k->m_held_actor == q) && B2_KBO_IN(st, B2_KBO_FREE)) {
            k->m_flags |= ACTOR_FLAG_GRABBABLE;
            if (q->try_grab(*k)) {
                k->m_held_actor = q;
                k->m_horz_speed = 0;
                coop_b2_kbo_set(k, st = B2_KST_HELD);
                s->holder = (u8)h;
                B2ST(6);
            }
        }
    }
#endif
    /* (his return home and his defeat read it unchecked) none, or gone: the authority's player. (x113) Gone is a
       member's body parked here, never run again (not ours, no puppet): his last holder had left, then his return
       home (thrown off the summit) showed his message on that body (king_bob_omb.cpp:713-718) and his home talk held
       our camera on him for good, his talk never over (583-612) (WP-C's night review, 29/12) */
    if (st != B2_KST_INACTIVE && (k->m_talking_player == 0 ||
                                  (k->m_talking_player != ours && !coop_b2_puppet(k->m_talking_player))))
        k->m_talking_player = coop_b2_ply(coop_world_authority());
    /* his talks with a puppet: past its box, its talk's end awaited */
    if (coop_b2_puppet(k->m_talking_player) && k->m_with_mesh_clsn.is_on_ground()) {
        if (k->m_health <= 0 && s->hp[0] <= 0 &&
            ((st == B2_KST_THROWN && k->m_action_step == B2_KBO_LANDED) || st == B2_KST_KNOCKBACK)) {
            /* (start_talk refuses the puppet: he waits there; its console's word, then his defeat,
               whose tick waits while that player talks) */
            if (s->talkEnd == B2_TALK_DEFEAT || ++s->hold > B2_HOLD_MAX) {
                coop_b2_kbo_set(k, st = B2_KST_DEFEATED);
                s->hold = 0;
                B2ST(7);
            }
        } else if (st == B2_KST_RETURN_HOME && k->m_action_step == B2_KBO_HOME_LANDED && k->m_blend_anm_model.finished()) {
            coop_b2_kbo_set(k, st = B2_KST_HOME_TALK); /* (not its box: its tick waits while that player talks) */
            B2ST(7);
        }
    }
    /* his decider is the authority again once he is down (G5's claim made the holder his; a blast of ours, us
       till he is up) */
    if (st != B2_KST_HELD && st != B2_KST_THROWN && st != B2_KST_KNOCKBACK &&
        !(B2_KBO_IN(st, B2_KBO_HANDS) && k->m_held_actor == ours) && coop_world_owner(s->wid) == me &&
        !coop_world_am_authority()
#ifdef COOP_WH_GRAB
        && coop_world_held_pinned(s->wid) < 0
#endif
    )
        coop_world_give(s->wid, coop_world_authority());
    /* the camera rule: his star (born in his update, tick_defeated once his talker's talk is over) his talker's
       (retail: his last holder; another's: our camera as his update found it) */
    st = coop_b2_kbo_st(k); /* (as he is now: an enter of his may have moved him on) */
    /* his knockback by our blast (its B2_HURT out just now): his copies hop it too, at our place, ours to decide
       till he is up (retail's hops turn at random near the arena's centre, each console its own; the lab, b2-s32:
       knocked back here, in place there, 850 apart for 7 s) */
    if (st == B2_KST_KNOCKBACK && s->st != B2_KST_KNOCKBACK && s->by == me) {
        /* (x182) beaten by a blast: his defeat talk and his star his nearest player's, the one at him (arg[1], its
           aid, the same on every console). A blast's console is its Bob-omb's decider, his own Bob-ombs' his own
           decider's: ours took his talk wherever our player was, a box out of nowhere at the host still at the
           start, the guest who beat him at the summit waiting on it for his star (BOT-S2, BoB 1 2J, l68 and l69).
           His nearest fresh: the frame hook emptied the cache for his step (coop_b2_frame_with); a body parked
           here is no puppet: ours, as before */
        daPly_c *c = k->closest_player();
        int t = coop_b2_puppet(c) ? coop_world_aid_of((const dActor_c *)c) : me;
        coop_b2_send(s->wid, B2_KNOCK, (u8)t, (u8)(k->m_health < 0 ? 0 : k->m_health), 0);
        if (k->m_health <= 0)
            k->m_talking_player = coop_b2_ply(t);
        if (!coop_world_am_authority())
            coop_world_claim(s->wid);
    }
    s->cine = st == B2_KST_DEFEATED ? coop_b2_tag(k->m_talking_player, (u8)(coop_world_me() + 1)) : 0;
    s->st = (u8)st;
    s->sub = k->m_action_step;
}
static void coop_lv06_b2_event(dActor_c *a, CoopB2 *s, const CoopWorldEv *e, daPly_c *q) {
    daBombking_c *k = (daBombking_c *)a;
    int st = coop_b2_kbo_st(k);
    if (e->arg[0] == B2_HURT) { /* (B2_HURT_RESET: the authority's, his own reset there) */
        s8 hp = (s8)e->arg[2];
        if (e->from == coop_world_authority() && hp > s->hp[0] && hp <= B2_KBO_HP) {
            s->hp[0] = hp;
            s->knock = 0;
            if (k->m_health < hp)
                k->m_health = hp;
        }
        return;
    }
    if (e->arg[0] == B2_STEP) { /* (x223) */
        if (s->hold2 == 0 && !(st == B2_KST_THROWN && k->m_action_step == B2_KBO_FLY)) { /* (in the air: his own to come) */
            s->hold2 = B2_KBO_DUST_T;
            k->spawn_boss_landing_dust_here(1);
        }
        return;
    }
    if (e->arg[0] == B2_KNOCK) { /* (its blast's console's, after its B2_HURT) */
        s8 hp = (s8)e->arg[2];
        s->eyePend = 0; /* (let go there) */
        s->knock = (u8)(B2_KNOCK_ON | (hp & 3) << 2);
        if (B2_KBO_IN(st, B2_KBO_HANDS) && s->hp[0] == hp)
            coop_b2_kbo_force(k, s, hp); /* (its B2_HURT: his HP only, in his hands; now that knockback) */
        if (hp == 0)
            k->m_talking_player = coop_b2_ply(e->arg[1]); /* (beaten by that blast: his talk and his star its nearest
                                                               player's there, x182) */
        if (st == B2_KST_THROWN && k->m_horz_speed == 0 && k->m_health == hp + 1 && s->hp[0] == hp) {
            coop_b2_kbo_set(k, B2_KST_KNOCKBACK); /* (its B2_HURT's hop in place begun here: that knockback instead) */
            B2ST(4);
        }
        return;
    }
    if (e->arg[0] == B2_GRAB) {
        /* (x225, 30/12) his state here not one it can begin from (his get-up, a throw of his, not here yet): kept for a
           while (coop_lv06_b2_step), not dropped: Luigi in his hands at Luigi's alone 1.0 s (BoB 1 2J, l79) */
        s->eyePend = coop_b2_kbo_take(k, s, e->from, q) ? 0 : (u8)(e->from + 1);
        s->eyeDecide = B2_KBO_GRAB_T;
        return;
    }
    if (e->arg[0] != B2_TALK || e->arg[2] != 0)
        return;
    if (e->arg[1] == B2_TALK_INTRO && st == B2_KST_INACTIVE && !k->m_intro_talked) {
        k->m_talking_player = q;
        k->m_intro_talked = 1;
        coop_b2_kbo_set(k, B2_KST_INTRO_TALK); /* (its tick waits while that player talks) */
        B2ST(9);
    }
    if (e->arg[1] == B2_TALK_DEFEAT)
        s->talkEnd = B2_TALK_DEFEAT;
}

static int coop_lv06_b2_hp(dActor_c *a, int part) {
    s32 h = ((daBombking_c *)a)->m_health;
    if (part != 0)
        return -1;
    return h < 0 ? 0 : h > B2_KBO_HP ? B2_KBO_HP : h;
}
static void coop_lv06_b2_down(dActor_c *a, CoopB2 *s) {
    if (!s->bump && ((daBombking_c *)a)->m_health > s->hp[0])
        coop_b2_kbo_force((daBombking_c *)a, s, s->hp[0]);
}
/* (x138) his fight's music, his m_music_layer3 (king_bob_omb.cpp: 1 from his first activation, his music begun at his
   intro talk's end, till his defeat or his reset at home), in his snapshot's flags; his reset's clock and its flags */
extern u8 g_current_star_id;
#define B2_SNAP_MUSIC 2
#define B2_SNAP_SWING 4 /* (x227) swinging a player round on the spot (tick_carry_player, out of star 1) */
#define B2_KBO_ALONE 200            /* BK_INACTIVE_MUSIC_FRAMES (tick_inactive: past it, his reset) */
#define B2_KBO_AWAKE 0x10000002     /* BK_FLAGS_BASE | BK_FLAG_CLIP_RENDER (enter_activate's: his update off screen too) */
/* toward his decider's place while he walks on his own (not in hands, not flying), and in a blast's knockback
   (its console's then: its hops, its turns). (x138) At home, his fight's music his decider's: a player come while
   it plays had the level's for the whole fight (his music begins at his intro talk's end alone, tick_intro_talk;
   BoB 1 2J, BOT-S1's s1snd.2 on the l69: Luigi come 25 s in, the level's 43 s, till the King was beaten), now his
   from his first snapshot, his clock on as at the end of a fight (his update off screen too); his reset at his
   decider's, not before (our clock held: a reset of ours first, then a snapshot of before his decider's, gave the
   music again), ours just after it (his next update: the music off, his HP, his intro again) */
static void coop_lv06_b2_take(dActor_c *a, CoopB2 *s, const u8 *d) {
    daBombking_c *g = (daBombking_c *)a;
    int st = coop_b2_kbo_st(g);
    if (B2_KBO_IN(st, B2_KM(CHASE) | B2_KM(WALK_HOME) | B2_KM(INACTIVE) | B2_KM(ACTIVATE) | B2_KM(THROW_BOMB) | B2_KM(KNOCKBACK)) ||
        (B2_KBO_IN(st, B2_KBO_HANDS) && g->m_held_actor != g_players[0]))
        coop_b2_place(a, d, B2_KBO_IN(st, B2_KM(CHASE) | B2_KM(WALK_HOME) | B2_KM(KNOCKBACK) | B2_KBO_HANDS));
    if (st == B2_KST_CARRY_PLAYER && (d[11] & B2_SNAP_SWING) && g->m_held_actor != g_players[0])
        a->m_angle.y = a->m_prev_angle.y = (s16)(a->m_angle.y + DEG(22.5) * s->age); /* (where his swing is now) */
    if (st == B2_KST_KNOCKBACK)
        g->m_target_ang_y = g->m_angle.y; /* (his next hops that way, not his own random turn) */
    if (st != B2_KST_INACTIVE)
        return;
    if ((d[11] & B2_SNAP_INTRO) && !g->m_intro_talked)
        g->m_intro_talked = 1; /* (its intro was over before we came) */
    if (!(d[11] & B2_SNAP_MUSIC)) {
        if (g->m_music_layer3 == 1)
            g->m_music_layer3_timer = B2_KBO_ALONE;
        return;
    }
    g->m_music_layer3_timer = 0;
    if (g->m_music_layer3 == 0) {
        sound_set_range2();
        Audio::load_and_set_music_layer3(NCS_BGM_BOSS);
        g->m_music_layer3 = 1;
        g->m_flags = B2_KBO_AWAKE;
    }
}
static u8 coop_lv06_b2_flags(const dActor_c *a) {
    const daBombking_c *k = (const daBombking_c *)a;
    return (u8)((k->m_intro_talked ? B2_SNAP_INTRO : 0) | (k->m_music_layer3 == 1 ? B2_SNAP_MUSIC : 0) |
                (coop_b2_kbo_st((daBombking_c *)k) == B2_KST_CARRY_PLAYER && g_current_star_id != 1 ? B2_SNAP_SWING : 0));
}
#if COOP_DEBUG
static void coop_lv06_b2_test(dActor_c *a, CoopB2 *s, int part, int hp) {
    (void)part;
    coop_b2_kbo_force((daBombking_c *)a, s, hp);
}
#endif
/* (G5 29/12, x39) one of his Bob-ombs come from his decider: his here, in a slot of his that is free (0, or its
   Bob-omb gone: his own sweep of them waits for his throws, held off here), marked 2: not thrown yet, his throw to
   start (coop_lv06_b2_step). His decider's: its spawn set it */
static void coop_lv06_b2_bmb_born(dActor_c *a, dActor_c *parent, int made) {
    daBombking_c *k = (daBombking_c *)parent;
    int i;
    if (!made || k == 0 || k->actor_id_value != PROFILE_BOMBKING)
        return;
    for (i = 0; i < 2; i++)
        if (k->m_spawned_id[i] == 0 || dActor_c::find_with_id((u32)k->m_spawned_id[i]) == 0) {
            k->m_spawned_id[i] = (s32)a->unique_id;
            k->m_spawned_thrown[i] = 2;
            return;
        }
}
/* (G5 29/12, x39) its maker's gone (its blast there): ours goes off now, where it is, its fuse's last frames as a
   blast another's hands sent (coop_wh_boom_in), its own blast first if that came (wait 1). It stood lit by Luigi
   1.0 s after Mario's was gone (BOT-NAV's l66 031116: a copy's 30 frames, then gone with no blast), its fuse lit
   later than its maker's (its throw here, or its first snapshot's). One on a Yoshi's tongue or in his mouth is left
   to its own end, its blast emptying the mouth first (bob_omb.cpp's explode): his m_obj_in_mouth is no m_held_obj,
   coop_wdyn_end_copy's test, no destruction under it (G7a 29/12) */
static void coop_lv06_b2_bmb_gone(dActor_c *a) {
    if (!(a->m_flags & 0xe0000u)) /* (bob_omb.cpp's BMB_FLAGS_YOSHI_MOUTH) */
        ((daBmb_c *)a)->light_fuse(COOP_WH_BMB_BOOM);
}
#pragma section coop_ov078 end
#pragma section coop_lv06 begin
/* (G5 29/12, x39) his Bob-ombs (BOMBHEI 2, king_bob_omb.cpp's enter_throw_bomb: its call site tests 0), born at
   his decider's alone (B's born children, dyn.inc): each console's King threw his own, each its smoke (25), its
   blasts (21-24) and its carry (19) on one screen alone (BoB 1 2J, BOT-NAV's l64lean 001508). Their walk and their
   fuse by their class (G5's BOMBHEI line), their grab by G5's token */
static CoopWorldDyn s_lv06_b2_dyn[] = {
    {PROFILE_BOMBHEI, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE, 1, 0, coop_lv06_b2_bmb_born, coop_lv06_b2_bmb_gone,
     0xffff, 2, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
static CoopLvTab s_lv06_b2_tab = {s_lv06_b2_dyn};
static CoopB2Ops s_lv06_b2_ops = {PROFILE_BOMBKING, B2_KBO, 1, coop_lv06_b2_hp, coop_lv06_b2_step, coop_lv06_b2_down,
                               coop_lv06_b2_event, coop_lv06_b2_take, coop_lv06_b2_flags, B2_TEST(coop_lv06_b2_test),
                               B2_TRACK(daBombking_c, m_star_tracked)};
#undef B2_TAB
#define B2_TAB &s_lv06_b2_tab
/* (x113) the last other member gone (no session: coop_b2_frame_with goes at once, no step), our first frame alone:
   his talker gone (that member's body parked here, never run again) is our player, as his step does in a session
   (WP-H's review: in 2P the session ends with that member) */
static void coop_lv06_b2_fw(CoopB2 *s, const CoopB2Ops *o) {
    daBombking_c *k;
    if (s->kind != 0 && !coop_world_on() && (k = (daBombking_c *)dActor_c::find_with_id(s->uid)) != 0 &&
        k->actor_id_value == PROFILE_BOMBKING && coop_b2_kbo_st(k) != B2_KST_INACTIVE &&
        k->m_talking_player != g_players[0])
        k->m_talking_player = g_players[0];
    coop_b2_frame_with(s, o);
}
B2_LEVEL_FW(06, SUBLEVEL_BOMBHEI_MAP, PROFILE_BOMBKING, s_lv06_b2_ops, coop_lv06_b2_fw)
#undef B2_TAB
#define B2_TAB 0
#pragma section coop_lv06 end
#endif /* B2_KINGS & 1 */
#if B2_KINGS & 2 /* King Whomp (without: WF as with the core alone) */

#pragma section coop_lv07 begin
/* ---- King Whomp ---- */
/* (l67) his code, from here to coop_lv07_b2_test, in OV094, a bank WF loads (stage_scene.cpp s_level_actor_banks:
   WF's bank 5 at 1, TTM's too, its Ukiki's code there, w_mount.inc's section) and drops with it, not in WF's
   overlay: its room in the level slot (0 o left in lean, x21). Code only: his ops and his package stay in WF's */
#pragma section coop_lv07 end
#pragma section coop_ov094 begin
/* his back ignores a puppet: its pound and its coins are its own console's */
#pragma push
#pragma thumb off /* (ARM: the game's code calls it through its collider's stood_on_callback) */
extern "C" void coop_b2_kw_stood(dBgW *c, dActor_c *owner, dActor_c *other) {
    if (other != 0 && coop_world_is_puppet(other))
        return;
    daBtn_c::on_stood_upon(c, owner, other);
}
#pragma pop
static void coop_lv07_b2_cput(const dActor_c *a, u8 *d); /* (his class's put: B2_LEVEL, below) */
static void coop_b2_kw(daBtn_c *b, CoopB2 *s) {
    daPly_c *ours = g_players[0];
    if (b->m_moving_mesh_collider.stood_on_callback == (on_stood_upon)daBtn_c::on_stood_upon)
        b->m_moving_mesh_collider.stood_on_callback = (on_stood_upon)coop_b2_kw_stood;
    /* back at his start (every player 895 below him, whomp.cpp's walk: his intro anew): its words anew. (x103)
       Kept, the second intro went out nowhere: a copy whose nearest player was a puppet stood there for good (its
       start_talk refused), its snapshots pulling the talker's King back; a stale INTRO end let a third one walk at
       once (WP-C's night review, 29/12) */
    if (b->m_state == B2_KW_WAITING && s->st != B2_KW_WAITING) {
        s->sent &= (u8)~(B2_SENT_INTRO | B2_SENT_INTRO_END);
        s->talkEnd = 0;
    }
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
    /* a puppet's intro: held where its box would be till its console says it is over. (x132) Or is gone (its end
       never coming: B2_HOLD_MAX here, 10 s with him frozen) */
    if (b->m_state == B2_KW_WAITING && b->m_sub_state == B2_HOLD_SUB &&
        (s->talkEnd == B2_TALK_INTRO || coop_world_player(s->holder) == 0 || ++s->hold > B2_HOLD_MAX)) {
        b->m_sub_state = B2_KW_INTRO_WAIT_MSG_CLOSE; /* (his music, the talk's end, then he walks) */
        s->hold = 0;
    }
    /* his defeat talk: ours out when it is over; a puppet's held past its box till then */
    if (b->m_state == B2_KW_DEFEATED) {
        if (b->m_pounder == 0)
            b->m_pounder = coop_b2_ply(s->by);
        /* (x132) gone (a member's body parked here, never run again: not ours, no puppet): the authority's player
           (his star's camera), his talk over now (its end never coming: 10 s frozen, held; else his talk with that
           body, x113's) */
        if (b->m_pounder != ours && !coop_b2_puppet(b->m_pounder)) {
            b->m_pounder = coop_b2_ply(coop_world_authority());
            b->m_sub_state = B2_KW_DEFEAT_SPAWN_STAR;
        }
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
    /* a copy's falls and rises its decider's (coop_lv07_b2_take: his state in its snapshots), none of its own: his
       chase (his fall at 400 from his front player) held under its warm-up within B2_KW_NEAR. Without, a newcomer's
       (Luigi back after a fall) fell 2.9 s after Mario's each time, his boss dust (27) at one console alone 2.2-2.4 s
       (BOT-NAV's wf1 2J, l64lean; x21) */
    if (!coop_world_decides((const dActor_c *)b) && b->m_state == B2_KW_KING_WALKING &&
        b->m_front_dist < B2_KW_NEAR && b->m_state_timer > B2_KW_WARM)
        b->m_state_timer = B2_KW_WARM; /* (behavior counts it after his update: 30 there, no chase) */
    /* (x220, 30/12) his steps (sound, quake, dust) his decider's, a copy's at its word (coop_b2_kw_event), none of its
       own: 2 frames on of him (x213), it took one he never did, his lean begun right before it (178 at Luigi's alone,
       0.73 s, WF 1 2J, BOT-NAV, l77). m_step_played: 2 told, or a copy's (retail asks 0 or not) */
    if (b->m_state == B2_KW_KING_WALKING) {
        if (b->m_step_played == 1 && coop_world_decides((const dActor_c *)b))
            coop_b2_send(s->wid, B2_STEP, (u8)(b->m_anm_model.curr_frame >> 12), 0, 0);
        if (b->m_step_played == 1 || !coop_world_decides((const dActor_c *)b))
            b->m_step_played = 2;
    }
    /* (x52) his lean's first word out now, first in our record, not at the scan's turn of WF's actors (its 14 frames
       could pass by: its copies' falls began from a late one): theirs 2 frames after his (coop_lv07_b2_take) */
    if (b->m_state == B2_KW_LEANING_IN && s->st != B2_KW_LEANING_IN && coop_world_decides((const dActor_c *)b)) {
        u8 d[B2_SNAP];
        coop_lv07_b2_cput((const dActor_c *)b, d);
        coop_world_snap_now(s->wid, d, B2_SNAP);
    }
    /* the camera rule: his star (born in his update, DEFEAT_SPAWN_STAR) his pounder's (another's: our camera as
       his update found it) */
    s->cine = b->m_state == B2_KW_DEFEATED ? coop_b2_tag(b->m_pounder, (u8)(coop_world_me() + 1)) : 0;
    s->st = (u8)b->m_state;
    s->sub = b->m_sub_state;
}
/* (x74) on his face at once, as his slam left him (update_slamming_down's end, its anim's last frame; no slam of its
   own: its dust and its quake were his decider's, long before), his lying's steps from their start, pounds taken
   (its stood-on hook: a newcomer's, never slammed here, had none) */
static void coop_b2_kw_lie(daBtn_c *g) {
    g->m_anm_model.set_anim((BCAFile *)g_battan_king_attack02_animation_file.file_ptr, ANIM_PLAY_ONCE, FX32_ONE, 0);
    g->m_anm_model.curr_frame = (s32)(g->m_anm_model.num_frames_and_flags & ANIM_FRAME_COUNT_MASK) - FX32_ONE;
    g->m_angle.x = 0x4000; /* (DEG(90)) */
    g->m_tip_lift = FX32_CONST(83);
    g->m_pitch_speed = 0;
    g->m_horz_speed = 0;
    g->m_speed.y = 0;
    g->m_flags |= B2_KW_TOPPLING;
    g->m_moving_mesh_collider.stood_on_callback = (on_stood_upon)coop_b2_kw_stood;
    g->m_state = B2_KW_GETTING_UP;
    g->m_sub_state = B2_KW_LIE_IDLE;
    g->m_state_timer = 0;
}
/* (x74) his HP at hp, his face as his pounds left it (king_on_ground's advance, one a pound, his last's none): his
   face's frame, a newcomer's at 0, was a frame behind his decider's for each pound not played here */
static void coop_b2_kw_hp(daBtn_c *g, int hp) {
    int k;
    g->m_hit_points = (u8)hp;
    g->m_texture_sequence.curr_frame = 0;
    for (k = hp; k < B2_KW_HP; k++)
        g->m_texture_sequence.advance();
}
/* down to hp: his own pound while he lies on his face, else (a while off it) his HP at once. (x60) Beaten there,
   ours up (walking, or waiting: a newcomer's, his intro not played here) is beaten at once: a Luigi back in WF just
   as Mario's third pound came had his King walk on 5.47 s after Mario's was gone, his star out, his dust at Luigi's
   alone (BOT-NAV's hop54.wf1 2J on l66s2). (x74) On his face first, then that pound as king_on_ground plays it (its
   sound, its effect, his damage, his defeat; his talk held by our step before his update starts it): put straight
   in his defeat, he stood frozen through Mario's talk there, up to B2_HOLD_MAX (G7b's review of x60) */
static void coop_b2_kw_force(daBtn_c *b, CoopB2 *s, int hp, int aid) {
    if (b->m_state == B2_KW_WAITING && hp != 0 && b->m_hit_points > hp)
        coop_b2_kw_hp(b, hp); /* (x74) his pounds there before his fight here (a newcomer's, at his first snapshot, in
                                 his intro): at once, unheard. Left to his lying, one of them played there again (its
                                 sound, its effect at its pounder's, his damage, long after it; G7b's review) */
    if (b->m_hit_points <= hp || b->m_state == B2_KW_DEFEATED || b->m_state == B2_KW_KING_BEATEN) {
        s->hold2 = 0; /* (ours took him there first: the next one's wait from its start) */
        return;
    }
    if (b->m_state != B2_KW_GETTING_UP || b->m_sub_state != B2_KW_LIE_IDLE) {
        if ((hp != 0 || b->m_state > B2_KW_KING_WALKING) && ++s->hold2 < B2_KW_OFF_BACK)
            return; /* (not on his face here yet: a while for it) */
        s->hold2 = 0;
        if (hp != 0) {
            coop_b2_kw_hp(b, hp);
            B2ST(4);
            return;
        }
        coop_b2_kw_lie(b);
    }
    coop_b2_kw_hp(b, hp + 1); /* (king_on_ground: its sound, its damage, at 0 his defeat) */
    b->m_pounded = 1;
    b->m_pounder = coop_b2_ply(aid);
    s->hold2 = 0;
    B2ST(4);
}
static void coop_b2_kw_event(daBtn_c *b, CoopB2 *s, const CoopWorldEv *e) {
    if (e->arg[0] == B2_STEP) { /* (x220) as his walk plays it there, whatever ours is at now (his lean) */
        BCAFile *f = b->m_anm_model.file;
        s32 c = b->m_anm_model.curr_frame, h = b->m_horz_speed;
        b->m_anm_model.file = (BCAFile *)g_battan_king_walk_animation_file.file_ptr;
        b->m_anm_model.curr_frame = e->arg[1] < 15 ? 0 : 0x1e << 12; /* (BTN_WALK_HALT_*: its foot) */
        b->m_step_played = 0;
        b->play_sfx_from_pound_animation();
        b->m_step_played = 2;
        b->m_anm_model.file = f;
        b->m_anm_model.curr_frame = c;
        b->m_horz_speed = h;
        return;
    }
    if (e->arg[0] != B2_TALK)
        return;
    if (e->arg[2] == 1) {
        s->talkEnd = e->arg[1];
        return;
    }
    if (e->arg[1] == B2_TALK_INTRO && b->m_state == B2_KW_WAITING && b->m_sub_state == B2_KW_INTRO_WAIT_PLAYER) {
        b->m_sub_state = B2_HOLD_SUB; /* (no box here: held, coop_b2_kw) */
        s->hold = 0;
        s->holder = e->from; /* (x132: its talker's console) */
        B2ST(9);
    }
}

static int coop_lv07_b2_hp(dActor_c *a, int part) { return part != 0 ? -1 : ((daBtn_c *)a)->m_hit_points; }
static void coop_lv07_b2_step(dActor_c *a, CoopB2 *s) { coop_b2_kw((daBtn_c *)a, s); }
static void coop_lv07_b2_down(dActor_c *a, CoopB2 *s) { coop_b2_kw_force((daBtn_c *)a, s, s->hp[0], s->by); }
static void coop_lv07_b2_event(dActor_c *a, CoopB2 *s, const CoopWorldEv *e, daPly_c *q) {
    (void)q;
    coop_b2_kw_event((daBtn_c *)a, s, e);
}
/* (x52) his fall begun at his decider's, c updates ago there (its word's clock and age): here from that point, as his
   updates there had it, update_king_walking's lean, update_leaning_in's tip, update_falling_on_face's hop and tip
   (y: his ground's, his walk's, under it). Without, a copy's fall began at its lean at the word, late by its clock and
   its age: a late word's (its decider in its fall already) more than its lean's 14 frames behind (G7b, x21's) */
static void coop_b2_kw_fall(daBtn_c *g, int c, s32 y) {
    s32 f;
    int k, n;
    g->m_anm_model.set_anim((BCAFile *)g_battan_king_attack01_animation_file.file_ptr, ANIM_PLAY_ONCE, FX32_ONE, 0);
    if (c < B2_KW_LEAN_N) {
        f = c + 1; /* (a frame short of his tip at most: its will_hit_frame at 15 sees it) */
        g->m_state = B2_KW_LEANING_IN;
    } else {
        k = c - B2_KW_LEAN_N; /* (FALLING_ON_FACE's timer, at his next update) */
        if (k > B2_KW_CLOCK_MAX)
            k = B2_KW_CLOCK_MAX; /* (his slam near: no terminal speed in his hop yet) */
        f = B2_KW_LEAN_N + 1 + k;
        g->m_state = B2_KW_FALLING_ON_FACE;
        g->m_state_timer = (u16)k;
        g->m_sub_state = 0;
        g->m_horz_speed = 0;
        g->m_flags |= B2_KW_TOPPLING;
        if (k > 0) { /* (his hop k - 1 updates ago: its speed and its height now) */
            k--;
            g->m_speed.y = B2_KW_HOP_V + k * g->m_vert_accel;
            y += k * B2_KW_HOP_V + g->m_vert_accel * (k * (k + 1) >> 1) - g->m_pos.y;
            g->m_pos.y += y;
            g->m_prev_pos.y += y;
            n = k + 1 - B2_KW_HOP_FRAMES; /* (his tip's steps) */
            if (n > 0) {
                g->m_pitch_speed = n * B2_KW_TIP_STEP;
                g->m_angle.x = (s16)(B2_KW_TIP_STEP * (n * (n + 1) >> 1)); /* (under 90: k under 17) */
                g->m_tip_lift = g->m_angle.x * B2_KW_TIP_SLOPE; /* (under its 83 there) */
            }
        }
    }
    f <<= 12;
    if (f >= (s32)(g->m_anm_model.num_frames_and_flags & ANIM_FRAME_COUNT_MASK))
        f = (s32)(g->m_anm_model.num_frames_and_flags & ANIM_FRAME_COUNT_MASK) - FX32_ONE;
    g->m_anm_model.curr_frame = f;
}
static void coop_lv07_b2_take(dActor_c *a, CoopB2 *s, const u8 *d) {
    daBtn_c *g = (daBtn_c *)a;
    u32 st = d[11] & 15, t = d[11] >> 4; /* (his decider's state, its timer in his fall: coop_lv07_b2_flags) */
    (void)s;
    if (g->m_state == B2_KW_KING_WALKING) {
        s32 y = g->m_pos.y;
        coop_b2_place(a, d, 1);
        if (st - B2_KW_LEANING_IN <= B2_KW_FALLING_ON_FACE - B2_KW_LEANING_IN)
            coop_b2_kw_fall(g, (st == B2_KW_FALLING_ON_FACE ? B2_KW_LEAN_N : 0) + (int)t + B2_KW_AGE, y);
        else if (st == B2_KW_KING_WALKING && t != 0 &&
                 g->m_anm_model.file == (BCAFile *)g_battan_king_walk_animation_file.file_ptr) {
            /* (x213, 30/12) his walk's frame his decider's: his steps, each its dust and its halt, were his copies' own.
               The last before his lean at his decider's alone, 178 0.73 s, WF 1 2J. Left within a unit of it */
            s32 f = (s32)(t - 1) * (4 << 12) + (4 << 12), n = f - g->m_anm_model.curr_frame; /* (its unit's middle, its
                                                                                      age's 2 on) */
            s32 all = (s32)(g->m_anm_model.num_frames_and_flags & ANIM_FRAME_COUNT_MASK);
            if (n > all >> 1)
                n -= all;
            if (n < -(all >> 1))
                n += all;
            if (n > 4 << 12 || n < -(4 << 12))
                g->m_anm_model.curr_frame = f < all ? f : f - all;
        } else if (st == B2_KW_GETTING_UP && g->m_state_timer >= B2_KW_WARM)
            coop_b2_kw_lie(g); /* (x74) on his face there (up: KING_WALKING, coop_lv07_b2_flags), ours walking past its
                                  warm-up (a newcomer's: his intro over, his fall long before): lying too */
    } else if (g->m_state == B2_KW_GETTING_UP && g->m_sub_state < B2_KW_LIE_HURT) {
        /* lying: up once his decider is, past BTN_MIN_LIE_FRAMES (retail's flag his decider's: our own player's
           squash under him here undone at the next snapshot, long before them). His decider up, in his walk or his
           next fall already (its word late: x52) */
        g->m_player_squashed = st - B2_KW_KING_WALKING <= B2_KW_FALLING_ON_FACE - B2_KW_KING_WALKING;
    }
    if (st != B2_KW_WAITING && g->m_state == B2_KW_WAITING && g->m_sub_state == B2_KW_INTRO_WAIT_PLAYER)
        g->m_sub_state = B2_KW_INTRO_WAIT_MSG_CLOSE; /* (its intro was over before we came) */
}
/* his snapshot's flags: his state (his intro over past WAITING), KING_WALKING while he gets up or a player
   squashed under him has him up (BTN_MIN_LIE_FRAMES): a copy's rise. In his fall its timer too, bits 4-7 (x52:
   SLAMMING_DOWN as FALLING_ON_FACE's end, its slam a frame or two on) */
static u8 coop_lv07_b2_flags(const dActor_c *a) {
    const daBtn_c *b = (const daBtn_c *)a;
    u32 st = b->m_state, t = b->m_state_timer;
    if (st == B2_KW_GETTING_UP && (b->m_sub_state > B2_KW_LIE_HURT || b->m_player_squashed))
        st = B2_KW_KING_WALKING;
    if (st == B2_KW_SLAMMING_DOWN) {
        st = B2_KW_FALLING_ON_FACE;
        t = B2_KW_CLOCK_MAX;
    }
    if (st - B2_KW_LEANING_IN > B2_KW_FALLING_ON_FACE - B2_KW_LEANING_IN) {
        t = 0;
        if (b->m_state == B2_KW_KING_WALKING &&
            b->m_anm_model.file == (BCAFile *)g_battan_king_walk_animation_file.file_ptr)
            t = 1 + ((u32)b->m_anm_model.curr_frame >> 14); /* (x213: his walk's frame, 4 a unit) */
    }
    if (t > B2_KW_CLOCK_MAX)
        t = B2_KW_CLOCK_MAX;
    return (u8)(st | t << 4);
}
#if COOP_DEBUG
static void coop_lv07_b2_test(dActor_c *a, CoopB2 *s, int part, int hp) { /* (his own pound by our player, lying) */
    daBtn_c *b = (daBtn_c *)a;
    (void)s; (void)part; (void)hp;
    if (b->m_state == B2_KW_GETTING_UP && b->m_sub_state == B2_KW_LIE_IDLE) {
        b->m_pounded = 1;
        b->m_pounder = g_players[0];
    }
}
#endif
/* (x132) the last other member gone (no session: coop_b2_frame_with goes at once, no step), our first frame alone:
   his talker gone is our player, his wait for that member's talk over, as his step does in a session (x113's) */
static void coop_lv07_b2_fw(CoopB2 *s, const CoopB2Ops *o) {
    daBtn_c *b;
    if (s->kind != 0 && !coop_world_on() && (b = (daBtn_c *)dActor_c::find_with_id(s->uid)) != 0 &&
        b->actor_id_value == PROFILE_BATANKING) {
        if (b->m_pounder != 0)
            b->m_pounder = g_players[0];
        if (b->m_sub_state == B2_HOLD_SUB) /* (WAITING's or DEFEATED's alone) */
            b->m_sub_state = b->m_state == B2_KW_DEFEATED ? B2_KW_DEFEAT_SPAWN_STAR : B2_KW_INTRO_WAIT_MSG_CLOSE;
    }
    coop_b2_frame_with(s, o);
}
#pragma section coop_ov094 end
#pragma section coop_lv07 begin
static CoopB2Ops s_lv07_b2_ops = {PROFILE_BATANKING, B2_KW, 1, coop_lv07_b2_hp, coop_lv07_b2_step, coop_lv07_b2_down,
                               coop_lv07_b2_event, coop_lv07_b2_take, coop_lv07_b2_flags, B2_TEST(coop_lv07_b2_test),
                               B2_TRACK(daBtn_c, m_track_star_id)};
B2_LEVEL_FW(07, SUBLEVEL_BATTAN_KING_MAP, PROFILE_BATANKING, s_lv07_b2_ops, coop_lv07_b2_fw)
#pragma section coop_lv07 end
#endif /* B2_KINGS & 2 */

#pragma section coop_lv17 begin
static daIwante_c *coop_b2_eye_hand(daIwante_c *b, int part) {
    s32 id = part == 1 ? b->m_hand_unique_id1 : b->m_hand_unique_id2;
    daIwante_c *h = id != 0 ? (daIwante_c *)dActor_c::find_with_id((u32)id) : 0;
    return h != 0 && !h->should_be_killed && h->actor_id_value == PROFILE_IWANTE ? h : 0;
}
/* ---- Eyerok ---- */
#define B2_EYE_IS(b, st) ((char *)(b)->m_state == (st))
static char *k_b2_eye_pat[6] = {s_body_pattern4_state, s_body_pattern5_state, s_body_pattern6_state,
                                   s_body_pattern7_state, s_body_pattern8_state, s_body_pattern9_state};
/* its body's pattern: k_b2_eye_pat's index, 6 if none */
static int coop_b2_eye_pat(const daIwante_c *b) {
    int j;
    for (j = 0; j < 6 && (char *)b->m_state != k_b2_eye_pat[j]; j++)
        ;
    return j;
}
/* its hands back in their waiting state (follow_phase: from there a hand takes the next pattern; past one it
   waits on till s_fight_phase leaves that one, so the same pick at once would hold it there for good) */
static int coop_b2_eye_hands_waiting(daIwante_c *b) {
    int part;
    for (part = 1; part <= 2; part++) {
        daIwante_c *h = coop_b2_eye_hand(b, part);
        if ((s_hands_alive & part) && h != 0 && !B2_EYE_IS(h, s_hand_waiting_state))
            return 0;
    }
    return 1;
}
static void coop_b2_eye(daIwante_c *b, CoopB2 *s) {
    int j;
    u8 me1 = (u8)(coop_world_me() + 1), t;
    daPly_c *tp;
    /* its attack pattern: the authority's pick (B2_PATTERN), the others' body held at its own */
    if (B2_EYE_IS(b, s_body_decision_state) && s_hands_alive != 0) {
        if (coop_world_am_authority()) {
            s->eyeDecide = 1;
        } else if (s->eyePend && b->m_timer2 <= 1 && coop_b2_eye_hands_waiting(b)) {
            s_completion_count = 0; /* (body_decision_execute's, at its pick: once its own delay ran out) */
            s_hands_ready = 0;
            s_fight_phase = s->eyePhase;
            b->m_timer2 = 0;
            b->set_state(k_b2_eye_pat[s->eyePend - 4]);
            s->eyePend = 0;
            s->hold2 = 0;
            B2ST(10);
        } else if (++s->hold2 < B2_EYE_DECIDE_LATE) {
            if (b->m_timer2 < 2)
                b->m_timer2 = 2; /* (its execute returns while it counts) */
        }
    } else if (s->eyeDecide) {
        s->eyeDecide = 0;
        j = coop_b2_eye_pat(b);
        if (j < 6 && coop_world_am_authority())
            coop_b2_send(s->wid, B2_PATTERN, s_fight_phase, (u8)(4 + j), 0);
    }
    if (!B2_EYE_IS(b, s_body_decision_state))
        s->hold2 = 0;
    if (!B2_EYE_IS(b, s_body_talk_state))
        s->talkEnd = 0;
    /* its talk's player (the camera rule): who woke it (two wakes: the lower aid's), who beat its last hand;
       none known, the nearest */
    t = s_hands_alive == 0 ? (u8)(s->by + 1) : s->waker;
    tp = t != 0 ? coop_b2_ply(t - 1) : b->closest_player();
    /* its talk, that player a puppet: past its box (no freeze of that player, no box of ours) */
    if (B2_EYE_IS(b, s_body_talk_state) && b->m_sub_state == 0 && b->m_timer2 <= 1) {
        if (coop_b2_puppet(tp)) {
            b->m_talk_player = tp;
            b->m_sub_state = 1;
            b->m_state_work1 = 1;
            s->hold = 0;
            s->talkEnd = 0;
            B2ST(7);
        } else if (coop_b2_puppet(b->closest_player()) && g_players[0] != 0 && g_camera != 0) {
            g_camera->hold_for_script(); /* (ours, a puppet nearer: its first step for our player, its update's
                                            would freeze that puppet) */
            b->m_talk_player = g_players[0];
            g_players[0]->set_no_control_state(PLAYER_NOCTRL_WATCH_EVENT, -1, 0);
            b->m_sub_state = 1;
        }
    }
    /* ...then held (its execute returns while m_timer2 counts) till that puppet's talk shows, and while it
       lasts: body_talk_execute ends at once on a puppet not talking yet (its console opens its box once its
       hands rose, like ours), and eases our camera to it each frame it runs. Late (no box there once our
       hands rose, a long one, the puppet gone): its end on our player, not talking */
    if (B2_EYE_IS(b, s_body_talk_state) && b->m_state_work1 == 1 && b->m_talk_player != g_players[0] &&
        g_players[0] != 0) {
        daPly_c *p = b->m_talk_player;
        int on = coop_b2_puppet(p) && p->get_talk_state() >= 0;
        if (on)
            s->talkEnd = 1;
        if (!coop_b2_puppet(p) || (s->eyePend != 0 && s_hands_alive == B2_EYE_BOTH) ||
            ((s->talkEnd || s_hands_alive != B2_EYE_BOTH || s_hands_ready == B2_EYE_BOTH) &&
             ++s->hold >= (s->talkEnd ? B2_HOLD_MAX : B2_EYE_TALK_LATE)))
            b->m_talk_player = g_players[0];
        else if ((on || !s->talkEnd) && b->m_timer2 < 2)
            b->m_timer2 = 2;
    }
    /* our player's talk with it, seen, now over (body_talk_execute ends it this frame): out, the copies
       holding it for our puppet end theirs now (our puppet's state comes ~17 frames later) */
    if (B2_EYE_IS(b, s_body_talk_state) && b->m_state_work1 == 1 && b->m_talk_player == g_players[0] &&
        g_players[0] != 0) {
        if (g_players[0]->get_talk_state() >= 0) {
            s->talkEnd = 2;
        } else if (s->talkEnd == 2) {
            s->talkEnd = 0;
            coop_b2_send(s->wid, B2_TALK, s_hands_alive == 0 ? B2_TALK_DEFEAT : B2_TALK_INTRO, 1, 0);
        }
    }
    j = coop_b2_eye_pat(b);
    if (j == 6)
        j = B2_EYE_IS(b, s_body_decision_state) ? 6 : B2_EYE_IS(b, s_body_talk_state) ? 7
          : B2_EYE_IS(b, s_body_dormant_state) ? 9 : 8;
    /* its wake here (a player in its room, its body on our screen): out, every copy wakes (one Eyerok; a
       copy off its console's screen would sleep on, its authority's picks with it) */
    if (s->st == 9 && j != 9 && !(s->sent & B2_SENT_INTRO)) {
        s->sent |= B2_SENT_INTRO;
        if (s->waker == 0)
            s->waker = me1;
        coop_b2_send(s->wid, B2_TALK, B2_TALK_INTRO, 0, 0);
    }
    /* the camera rule: its talks (their lock, their box, the star after the last) its talk's player's (another's:
       our camera as its update found it) */
    s->cine = j == 7 ? coop_b2_tag(tp, me1) : 0;
    s->st = (u8)j;
    s->sub = (u8)b->m_sub_state;
}
/* a hand down to hp; at 0 check_attacked's hand beaten (no hand, its bit still on: one gone here unseen while its
   end waited, coop_lv17_b2_down's: its end counted, no defeat of its own) */
static void coop_b2_eye_force(daIwante_c *b, int part, int hp) {
    daIwante_c *h = coop_b2_eye_hand(b, part);
    if ((h == 0 ? hp > 0 : (h->m_hit_points <= hp || B2_EYE_IS(h, s_hand_defeat_state))) || !(s_hands_alive & part))
        return;
    if (h != 0)
        h->m_hit_points = (s8)hp;
    if (hp <= 0) {
        s_hands_alive = (u8)(s_hands_alive & ~part);
        s_completion_count++;
        s_special_pattern_threshold = -B2_EYE_SPECIAL_PICKS;
        if (h != 0)
            h->set_state(s_hand_defeat_state);
        if (b->m_sub_state == 0 && coop_b2_eye_pat(b) < 6)
            s_hands_ready = (u8)(s_hands_ready | part); /* (its body waits in a pattern for both hands ready,
                                                           wait_for_hands_ready: this one never will; retail
                                                           beats a hand only once a pattern runs) */
    }
    B2ST(4);
}
/* another copy's wake (its event, its authority's snapshot): ours too, past its dormant state; aid its
   trigger (two wakes: the lower aid's, while its talk here has not begun) */
static void coop_b2_eye_wake(daIwante_c *b, CoopB2 *s, int aid) {
    s->sent |= B2_SENT_INTRO; /* (not ours to send) */
    if (s->waker == 0 || ((u8)(aid + 1) < s->waker && !(B2_EYE_IS(b, s_body_talk_state) && b->m_sub_state != 0)))
        s->waker = (u8)(aid + 1);
    if (B2_EYE_IS(b, s_body_dormant_state))
        s_completion_count = B2_EYE_WAKE;
}
static void coop_b2_eye_event(daIwante_c *b, CoopB2 *s, const CoopWorldEv *e, daPly_c *q) {
    u32 j = (u32)e->arg[2] - 4;
    if (e->arg[0] == B2_TALK && e->arg[2] == 1) {
        /* its talker's box closed there: our hold for that puppet ends (its talk, the same one) */
        if (B2_EYE_IS(b, s_body_talk_state) && b->m_state_work1 == 1 && b->m_talk_player == q && g_players[0] != 0 &&
            (e->arg[1] == B2_TALK_DEFEAT) == (s_hands_alive == 0))
            b->m_talk_player = g_players[0];
        return;
    }
    if (e->arg[0] == B2_TALK && e->arg[1] == B2_TALK_INTRO) {
        coop_b2_eye_wake(b, s, e->from);
        return;
    }
    if (e->arg[0] != B2_PATTERN || j >= 6 || coop_world_am_authority() || e->from != coop_world_authority())
        return;
    s->eyePend = (u8)(4 + j); /* (played once its body picks: coop_b2_eye) */
    s->eyePhase = e->arg[1];
}

static int coop_lv17_b2_hp(dActor_c *a, int part) { /* (its hands: parts 1, 2) */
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
static void coop_lv17_b2_step(dActor_c *a, CoopB2 *s) { coop_b2_eye((daIwante_c *)a, s); }
static void coop_lv17_b2_down(dActor_c *a, CoopB2 *s) {
    daIwante_c *b = (daIwante_c *)a, *h;
    int part;
    /* (x122) one hand beaten there, ours not past its intro (a console that came in the fight, its copy woken by
       the snapshot): that hand's end waits for its talk's end here (then this, each frame). body_talk_execute
       ends a talk with a hand down as its defeat (eyerok.cpp: its star, its body gone): our Eyerok went and its
       star came out here while the others fought on. Both beaten: at once, as before (its defeat's talk next).
       (x123) That hand meanwhile gone here at once, unseen and silent (no defeat state: no poof, no sound; never
       touched), its bit still on for our talk's end and its ready bit set for its wait (body_talk_execute's for
       both hands risen, hand_rise_execute's bit); its end counted with no hand once our intro is over
       (coop_b2_eye_force). It stood there with our intro, then went in smoke unhit (WP-H's review of x122) */
    if ((s->hp[1] > 0 || s->hp[2] > 0) &&
        (B2_EYE_IS(b, s_body_dormant_state) || (B2_EYE_IS(b, s_body_talk_state) && s_hands_alive == B2_EYE_BOTH))) {
        for (part = 1; part <= 2; part++)
            if (s->hp[part] <= 0) {
                if ((h = coop_b2_eye_hand(b, part)) != 0)
                    h->mark_for_destruction();
                s_hands_ready = (u8)(s_hands_ready | part);
            }
        return;
    }
    for (part = 1; part <= 2; part++)
        coop_b2_eye_force(b, part, s->hp[part]);
}
static void coop_lv17_b2_event(dActor_c *a, CoopB2 *s, const CoopWorldEv *e, daPly_c *q) {
    coop_b2_eye_event((daIwante_c *)a, s, e, q);
}
static void coop_lv17_b2_take(dActor_c *a, CoopB2 *s, const u8 *d) {
    if (d[11] & B2_SNAP_INTRO)
        coop_b2_eye_wake((daIwante_c *)a, s, coop_world_authority()); /* (its fight began before we came) */
}
static u8 coop_lv17_b2_flags(const dActor_c *a) {
    return (char *)((const daIwante_c *)a)->m_state != s_body_dormant_state ? B2_SNAP_INTRO : 0;
}
#if COOP_DEBUG
static void coop_lv17_b2_test(dActor_c *a, CoopB2 *s, int part, int hp) {
    (void)s;
    coop_b2_eye_force((daIwante_c *)a, part, hp);
}
#endif
static CoopB2Ops s_lv17_b2_ops = {PROFILE_IWANTE, B2_EYE, 1, coop_lv17_b2_hp, coop_lv17_b2_step, coop_lv17_b2_down,
                               coop_lv17_b2_event, coop_lv17_b2_take, coop_lv17_b2_flags, B2_TEST(coop_lv17_b2_test),
                               B2_TRACK(daIwante_c, m_star_tracked)};
B2_LEVEL(17, SUBLEVEL_DESERT_PY, PROFILE_IWANTE, s_lv17_b2_ops)
#pragma section coop_lv17 end

#pragma section coop_lv26 begin
/* ---- Wiggler ---- */
/* its talk with another console's player (m_player not ours): past its box, that console's end awaited. (x130) Its
   talker gone (a member's body parked here, never run again: no puppet; out of a session: none is), that end now,
   the authority's player in its place if a puppet (x113's: the camera rule). Ours could not be: its retail waits
   (MOVE_STOP's, DAMAGETALK's, MOVE_START's) would read our talk, never begun; a puppet's are passed by here. Without,
   it stood for good where that member's talk had held it, its waits on that body (wiggler.cpp:290, 449, 527) */
static void coop_b2_wig_held(daHanachan_c *g, CoopB2 *s) {
    daPly_c *p;
    if (!coop_b2_puppet(g->m_player)) {
        if (g->m_state == B2_WIG_DAMAGE)
            g->set_state(B2_WIG_DAMAGETALK); /* (its start_talk never asked of that body, nor of a stand-in) */
        if (g->m_state == B2_WIG_MOVE_STOP)
            s->talkEnd = B2_TALK_INTRO;
        else if (g->m_state == B2_WIG_DAMAGETALK)
            s->talkEnd = B2_TALK_DAMAGE;
        if (coop_b2_puppet(p = coop_world_player(coop_world_authority())))
            g->m_player = p;
    }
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
    } else if (g->m_state == B2_WIG_MOVE_START && ++s->hold > B2_WIG_START_MAX) {
        g->set_state(B2_WIG_MOVE); /* (its retail wait lets the puppet's held step go: often past already) */
        s->hold = 0;
    }
}
static void coop_b2_wig(daHanachan_c *g, CoopB2 *s) {
    daPly_c *ours = g_players[0];
    int me = coop_world_me();
    g->m_angle.y = g->m_segment_rot[0].y; /* (its heading in its snapshots: retail moves it along m_segment_rot[0].y,
                                             its m_angle.y unused past its creation) */
    /* its stomp here (its B2_HURT out just now): its copies slide where it slid here, ours to decide till it walks
       again (retail's slide turns toward each console's nearest player: the lab, b2-s35, 217 apart for its talk) */
    if (g->m_state == B2_WIG_DAMAGE && s->st != B2_WIG_DAMAGE && s->by == me && !coop_world_am_authority())
        coop_world_claim(s->wid);
    else if (g->m_state == B2_WIG_MOVE && coop_world_owner(s->wid) == me && !coop_world_am_authority())
        coop_world_give(s->wid, coop_world_authority());
    /* its stop where its head hurt a player here: its copies stop too (retail: each console its own; the lab,
       b2-s35: stopped here 2.5 s, walking on there, 760 apart) */
    if (g->m_state == B2_WIG_DAMAGE_STOP && s->st != B2_WIG_DAMAGE_STOP)
        coop_b2_send(s->wid, B2_STOP, (u8)(g->m_health - 1), 0, 0);
    /* its talks with our player: their start (its intro: the others' may not have begun it) and their
       end out (its retail wait is a one-frame step), with its HP (the hit that talk was for) */
    if (g->m_state == B2_WIG_MOVE_STOP && s->st != B2_WIG_MOVE_STOP && g->m_player == ours && !(s->sent & B2_SENT_INTRO)) {
        coop_b2_send(s->wid, B2_TALK, B2_TALK_INTRO, 0, 0);
        s->sent |= B2_SENT_INTRO;
    }
    if ((s->st == B2_WIG_DAMAGETALK || s->st == B2_WIG_MOVE_STOP) && g->m_state != s->st && g->m_player == ours)
        coop_b2_send(s->wid, B2_TALK, s->st == B2_WIG_MOVE_STOP ? B2_TALK_INTRO : B2_TALK_DAMAGE, 1, (u8)(g->m_health - 1));
    if (g->m_state != s->st) {
        s->hold = 0; /* (a state its retail update took: its wait from now) */
        if (s->st == B2_WIG_DAMAGETALK || s->st == B2_WIG_MOVE_STOP)
            s->talkEnd = 0; /* (an end taken after our last look, its talk left since by the retail wait: not the next one's) */
    }
    if (g->m_player != 0 && g->m_player != ours)
        coop_b2_wig_held(g, s);
    /* the camera rule: its talks its talker's (its intro's caller, its stomper; its caller here was the
       nearest, the first word from elsewhere took it from a puppet's or our box not open yet), its star its
       last stomper's (another's: our camera as its update found it) */
    s->cine = g->m_player != 0 ? coop_b2_tag(g->m_player, (u8)(coop_world_me() + 1)) : 0;
    s->st = (u8)g->m_state;
    s->sub = 0;
    /* its call here (our player's box) held while another console may have its talk: we are not the authority (or
       it is not picked yet), till its decider's first snapshot (coop_lv26_b2_take: its fight on there, or beaten)
       and B2_WIG_CALL_WAIT frames more per aid (its decider's own call first, a lower aid's next: its B2_TALK, our copy
       its puppet's), B2_HOLD_MAX at most. Without, Luigi's box opened at each arrival of his, his copy at full HP and
       at home 12.7 and 16.5 s while Mario's walked, its head's 106 there alone (BOT-NAV's thi6 2J, l64lean; x19) */
    if (g->m_state == B2_WIG_DEMOCALL && (!coop_world_am_authority() || !coop_world_auth_final()) &&
        (!(s->sent & B2_TOOK) || ++s->hold2 < (me + 1) * B2_WIG_CALL_WAIT) && ++s->hold < B2_HOLD_MAX)
        g->m_state = 0; /* (STATE_DEMOWAIT, not its init: its update calls again, its caller its nearest again) */
#if COOP_DEBUG
    s->dbg[0] = (u8)coop_world_aid_of((const dActor_c *)g->m_player);
#endif
}
/* down to hp: its own damage, aid's player its stomper */
static void coop_b2_wig_force(daHanachan_c *g, CoopB2 *s, int hp, int aid) {
    if (g->m_health - 1 <= hp || ((1u << g->m_state) & ~(1u << B2_WIG_MOVE) & 0xff))
        return; /* (before its fight, mid-talk, its talker not let go yet (its walk start: a hit there would keep
                   our player talking for good), mid-hit: later; its staggers 8..10 take it) */
    g->m_player = coop_b2_ply(aid);
    g->m_health = (u8)(hp + 2); /* (state_damage_init takes one) */
    g->set_state(B2_WIG_DAMAGE);
    B2ST(4);
}
static void coop_b2_wig_event(daHanachan_c *g, CoopB2 *s, const CoopWorldEv *e, daPly_c *q) {
    if (e->arg[0] == B2_STOP) { /* (its head hurt a player there) */
        if (g->m_state == B2_WIG_MOVE && (s8)e->arg[1] == g->m_health - 1) {
            g->set_state(B2_WIG_DAMAGE_STOP);
            s->st = B2_WIG_DAMAGE_STOP; /* (not ours to send on) */
            B2ST(15);
        }
        return;
    }
    if (e->arg[0] != B2_TALK)
        return;
    if (e->arg[1] == B2_TALK_INTRO && (g->m_state == 0 /* STATE_DEMOWAIT */ || g->m_state == B2_WIG_DEMOCALL)) {
        g->m_player = q; /* (its intro began there, not here yet: this player's, past its box) */
        g->set_state(B2_WIG_MOVE_STOP);
        s->hold = 0;
        B2ST(9);
    }
    /* an end only for the talk ours still holds, at that hit's HP: past it (its retail wait saw the puppet's
       held step), or another hit's, it would end the next talk at its start */
    if (e->arg[2] == 1 && q == g->m_player && (s8)e->arg[3] == g->m_health - 1 &&
        (g->m_state == B2_WIG_DAMAGE || g->m_state == B2_WIG_DAMAGETALK || g->m_state == B2_WIG_MOVE_STOP)) {
        s->talkEnd = e->arg[1];
#if COOP_DEBUG
        s->dbg[1] = (u8)(e->from << 4 | (g->m_state & 15));
        s->dbg[2] = e->arg[3];
#endif
    }
}

static int coop_lv26_b2_hp(dActor_c *a, int part) { return part != 0 ? -1 : ((daHanachan_c *)a)->m_health - 1; }
static void coop_lv26_b2_step(dActor_c *a, CoopB2 *s) { coop_b2_wig((daHanachan_c *)a, s); }
static void coop_lv26_b2_down(dActor_c *a, CoopB2 *s) { coop_b2_wig_force((daHanachan_c *)a, s, s->hp[0], s->by); }
static void coop_lv26_b2_event(dActor_c *a, CoopB2 *s, const CoopWorldEv *e, daPly_c *q) {
    coop_b2_wig_event((daHanachan_c *)a, s, e, q);
}
/* its snapshot's flags: B2_SNAP_INTRO its fight on (its intro talk over: its walk start on; never once it is beaten,
   m_defeated: its death and the small one's walk after, where a newcomer's fresh copy would fight again at 1 HP, and
   its jump on it give a second star: G7b 27/12; a beaten one's is told by its HP, 0), and where it turns to
   (m_target_angle_y, its 7 high bits). Retail
   picks that on each console from that console's g_actor_rng and nearest player, and turns its head toward it at its
   speed's rate: the lab (b2-s37) saw its copies 18 degrees apart for good once walking, up to 160 before its first
   stomp */
#define B2_WIG_AIM 0xfe
static u8 coop_lv26_b2_flags(const dActor_c *a) {
    const daHanachan_c *g = (const daHanachan_c *)a;
    return (u8)(((u32)(u16)g->m_target_angle_y + 0x100) >> 9 << 1 |
                (g->m_state >= B2_WIG_MOVE_START && !g->m_defeated ? B2_SNAP_INTRO : 0));
}
/* toward its decider's place: walking, stomped (its stomper's then: its slide, its talk), stopped by its head.
   Walking (its wait before its fight, its walk start, its walk): its heading and where it turns to, its decider's;
   its own pick held while snapshots come (its timer: the frames to its next one, but in its walk start) */
static void coop_lv26_b2_take(dActor_c *a, CoopB2 *s, const u8 *d) {
    daHanachan_c *g = (daHanachan_c *)a;
    int walk;
    s->sent |= B2_TOOK;
    if (g->m_state <= B2_WIG_DEMOCALL && s->hp[0] == 0) {
        /* beaten there (its agreed HP 0: its last stomp's): a newcomer's fresh copy the small one at once, as its death
           left it there (its segments half as far apart, half their size), walking: no talk, no fight, no death and
           no star of its own (its star there, WP-S's) */
        for (walk = 0; walk < 5; walk++) {
            g->m_segment_spacing[walk] >>= 1;
            g->m_segment_scale[walk].x = g->m_segment_scale[walk].y = g->m_segment_scale[walk].z = FX32_CONST(0.5);
        }
        g->m_health = 1;
        g->m_defeated = g->m_intro_done = 1;
        g->set_state(B2_WIG_MOVE);
    } else if ((d[11] & B2_SNAP_INTRO) &&
        (g->m_state <= B2_WIG_DEMOCALL || (g->m_state == B2_WIG_MOVE_STOP && coop_b2_puppet(g->m_player)))) {
        /* a newcomer (DESYNC.md's THI Wiggler rows: its copy fresh, its fight on there; s4 and s5, 18 s): no intro
           talk of its player here (the camera rule: its intro its talker's, long over), nor a wait for that one's
           end (coop_b2_wig: its walk start next). Its HP as low as there (no stagger); before its intro, its walk
           at once, as after its intro (the fight's music, its angry face; its walk start would wait for a talker's
           end: none) */
        if (s->hp[0] < g->m_health - 1)
            g->m_health = (u8)(s->hp[0] + 1);
        if (g->m_state == B2_WIG_MOVE_STOP) {
            s->talkEnd = B2_TALK_INTRO;
        } else {
            Audio::load_and_set_music_layer3(NCS_BGM_BOSS);
            g->m_intro_done = 1; /* (its angry face at full HP, its head's particles: its intro talk's) */
            g->set_state(B2_WIG_MOVE);
            s->hold = 0;
        }
    }
    walk = g->m_state == 0 /* STATE_DEMOWAIT */ || g->m_state == B2_WIG_MOVE_START || g->m_state == B2_WIG_MOVE;
    if ((u32)g->m_state > 15 || !((1u << g->m_state) & B2_WIG_PLACED))
        return;
    coop_b2_place(a, d, 0);
    if (walk || g->m_state == B2_WIG_DAMAGE || g->m_state == B2_WIG_DAMAGETALK)
        g->m_segment_rot[0].y = g->m_prev_angle.y = (s16)coop_w_get16(d + 6); /* (its heading there) */
    if (walk) {
        g->m_target_angle_y = (s16)((d[11] & B2_WIG_AIM) << 8);
        if (g->m_state != B2_WIG_MOVE_START)
            g->m_state_timer = B2_WIG_AIM_HOLD;
    }
}
#if COOP_DEBUG
static void coop_lv26_b2_test(dActor_c *a, CoopB2 *s, int part, int hp) {
    (void)part;
    coop_b2_wig_force((daHanachan_c *)a, s, hp, coop_world_me());
}
#endif
static CoopB2Ops s_lv26_b2_ops = {PROFILE_HANACHAN, B2_WIG, 1, coop_lv26_b2_hp, coop_lv26_b2_step, coop_lv26_b2_down,
                               coop_lv26_b2_event, coop_lv26_b2_take, coop_lv26_b2_flags, B2_TEST(coop_lv26_b2_test),
                               B2_TRACK(daHanachan_c, m_star_track_id)};
extern "C" int coop_b2_peer_here(void); /* (boss_arena.inc: in this overlay too) */
/* its call held too while our session here is not on yet (or its follow not begun), another console's player here
   on our star (its control part), B2_HOLD_MAX at most (s->hold2: its follow clears it); coop_b2_wig's wait then (its
   decider's word). Without, at Luigi's arrival his box opened before his session came (x19). Till l66 the fade's
   hold held it (g_coop_fade_hold): let go once no CLOCK actor in view is out of phase, before that session may come.
   Luigi back from his death in THI 6 2J had his box open 14.6 s, his Wiggler yellow at home while Mario's fought
   (BOT-NAV, l66s2; x19 again) */
static void coop_lv26_b2_frame_with(CoopB2 *s, const CoopB2Ops *o) {
    daHanachan_c *g;
    if (s->kind == 0 && s->hold2 < B2_HOLD_MAX && coop_b2_peer_here() &&
        (g = (daHanachan_c *)dActor_c::find_with_actor_id(PROFILE_HANACHAN, 0)) != 0 && g->m_state == B2_WIG_DEMOCALL) {
        g->m_state = 0; /* (STATE_DEMOWAIT, not its init: as coop_b2_wig's) */
        s->hold2++;
    }
    /* (x130) no session (the last other member gone: coop_b2_frame_with goes at once, no step): a talker not ours is
       gone, its talk over as coop_b2_wig_held has it, each frame till it walks (its MOVE_START's) */
    if (!coop_world_on() && (g = (daHanachan_c *)dActor_c::find_with_actor_id(PROFILE_HANACHAN, 0)) != 0 &&
        g->m_player != 0 && g->m_player != g_players[0])
        coop_b2_wig_held(g, s);
    coop_b2_frame_with(s, o);
}
B2_LEVEL_FW(26, SUBLEVEL_TIBI_DEKA_IN, PROFILE_HANACHAN, s_lv26_b2_ops, coop_lv26_b2_frame_with)
#pragma section coop_lv26 end

#pragma section coop_lv45 begin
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
/* (x131) his talker p now, in a gone one's place: ours, his defeat talk over (its box never ours: MESSAGE would
   wait on our talk for good, HOLD_SUB on that member's end, never coming); a puppet's, held as its own till its
   console's end (out at once there: coop_b2_kk) */
static void coop_b2_kk_gone(daKuriKing_c *g, daPly_c *p) {
    g->m_talk_player = p;
    if (p == g_players[0] && g->m_state == B2_KK_DEFEAT &&
        (g->m_sub_state == B2_KK_DEFEAT_MESSAGE || g->m_sub_state == B2_HOLD_SUB))
        g->m_sub_state = B2_KK_DEFEAT_CLEAR;
}
static void coop_b2_kk(daKuriKing_c *g, CoopB2 *s) {
    daPly_c *ours = g_players[0], *p;
    u8 me1 = (u8)(coop_world_me() + 1), was = s->cine;
    /* (x131) his talker gone (a member's body parked here, never run again: not ours, no puppet): the authority's
       player (x113's). Held for that member's box, he stood beaten for good, no key */
    if (g->m_talk_player != 0 && g->m_talk_player != ours && !coop_b2_puppet(g->m_talk_player)) {
        coop_b2_kk_gone(g, coop_b2_ply(coop_world_authority()));
        s->hold = 0;
    }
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
    /* his defeat: his last hit's player talks to him (the camera rule), a puppet past its box; ours with a
       puppet nearer: retail's start for our player (his update's asks that puppet: refused) */
    if (g->m_state == B2_KK_KNOCKBACK && g->m_size_index == 0 && g->m_walk_speed == 0 && g->m_anm_model.finished()) {
        p = coop_world_player(s->by);
        if (p == 0) /* (x131) its console gone: the authority's (else ours, on every console: each its own talk) */
            p = coop_b2_ply(coop_world_authority());
        if (coop_b2_puppet(p))
            ;
        else if (ours != 0 && coop_b2_puppet(g->closest_player()) && ours->start_talk(*g, 1))
            DialogMessage::prepare_talk();
        else
            p = 0; /* (ours the nearest: his update's own; ours not ready yet: again) */
        if (p != 0) {
            if (g->is_anim_playing(B2_KK_ANIM_DAMAGE_B) || g->is_anim_playing(B2_KK_ANIM_DAMAGE_F)) {
                g->play_anim(B2_KK_ANIM_WAIT_ONCE);
            } else {
                g->change_state(B2_KK_DEFEAT);
                g->m_talk_player = p;
                if (p != ours) {
                    g->m_sub_state = B2_HOLD_SUB; /* (its box, not ours: held till that player's closes) */
                    s->hold = 0;
                    B2ST(7);
                }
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
    /* the camera rule: his intro its nearest player's (another's: our camera as his update found it, our view
       his update held while ours was the nearest let go), his defeat (his talk, his key) his last hit's */
    if (g->m_state == B2_KK_INTRO_TALK) {
        s->cine = coop_b2_tag(g->closest_player(), me1);
        if (was == me1 && s->cine != me1 && g_camera != 0)
            g_camera->m_flags &= ~CAMERA_FLAG_SCRIPT_HOLD;
    } else if (g->m_state == B2_KK_DEFEAT) {
        s->cine = coop_b2_tag(g->m_talk_player, me1);
    } else {
        s->cine = g->m_state == B2_KK_KNOCKBACK && g->m_size_index == 0 ? coop_b2_tag(coop_b2_ply(s->by), me1) : 0;
    }
    /* his knockback by our hit (its B2_HURT out just now, from the frame above): its side and his direction, for
       his copies (their own hit code never ran: from the front, maybe the wrong way round) */
    if (g->m_state == B2_KK_KNOCKBACK && s->st != B2_KK_KNOCKBACK && s->by == (u8)coop_world_me()) {
        coop_b2_send(s->wid, B2_KNOCK,
                     (u8)((g->is_anim_playing(B2_KK_ANIM_DAMAGE_B) ? B2_KNOCK_BACK : 0) | (g->m_direction > 0 ? B2_KNOCK_DIR : 0)),
                     g->m_size_index, 0);
    }
    s->st = (u8)g->m_state;
    s->sub = g->m_sub_state;
}
/* his knockback as its hit's console played it (k: B2_KNOCK_*), at that speed along the ring: retail's
   handle_cylinder_hits, hit from the front back along his walk, from behind on along it */
static void coop_b2_kk_knock(daKuriKing_c *g, u8 k, s32 speed) {
    g->m_direction = (k & B2_KNOCK_DIR) ? 1 : -1;
    g->play_anim((k & B2_KNOCK_BACK) ? B2_KK_ANIM_DAMAGE_B : B2_KK_ANIM_DAMAGE_F);
    g->m_walk_speed = (s16)(((k & B2_KNOCK_BACK) ? speed : -speed) * g->m_direction);
}
/* down to hp: his knockback, one size down; its side and his direction its hit's console's when its B2_KNOCK
   came (the lab, b2-s32: hit from behind there, from the front here, his two copies knocked 900 apart), else
   from the front till it comes (coop_b2_kk_event) */
static void coop_b2_kk_force(daKuriKing_c *g, CoopB2 *s, int hp) {
    u8 k = s->knock;
    if (g->m_size_index <= hp || (g->m_state != B2_KK_WALK && g->m_state != B2_KK_BEHIND))
        return; /* (where his hits count: later) */
    g->m_size_index = (u8)(hp + 1);
    if (!(k & B2_KNOCK_ON) || ((k >> 2) & 3) != hp)
        k = g->m_direction > 0 ? B2_KNOCK_DIR : 0;
    coop_b2_kk_knock(g, k, B2_KK_KNOCKBACK_SPEED);
    g->change_state(B2_KK_KNOCKBACK);
    B2ST(4);
}
static void coop_b2_kk_event(daKuriKing_c *g, CoopB2 *s, const CoopWorldEv *e, daPly_c *q) {
    if (e->arg[0] == B2_KNOCK) {
        u8 k = (u8)(B2_KNOCK_ON | (e->arg[2] & 3) << 2 | (e->arg[1] & (B2_KNOCK_BACK | B2_KNOCK_DIR)));
        if (s->by == (u8)coop_world_me())
            return; /* (two hits at that size, here and there in the latency: ours held (the lowest aid,
                       coop_b2_event_with), its knockback ours; the other console takes ours) */
        s->knock = k;
        /* its B2_HURT played here already, from the front (that order on the link; an authority's snapshot first):
           set right where it differs, at the speed he is at */
        if (g->m_state == B2_KK_KNOCKBACK && g->m_size_index == e->arg[2] &&
            ((g->is_anim_playing(B2_KK_ANIM_DAMAGE_B) != 0) != ((k & B2_KNOCK_BACK) != 0) ||
             (g->m_direction > 0) != ((k & B2_KNOCK_DIR) != 0))) {
            s32 v = g->m_walk_speed;
            coop_b2_kk_knock(g, k, v < 0 ? -v : v);
            B2ST(4);
        }
        return;
    }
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

static int coop_lv45_b2_hp(dActor_c *a, int part) { return part != 0 ? -1 : ((daKuriKing_c *)a)->m_size_index; }
static void coop_lv45_b2_step(dActor_c *a, CoopB2 *s) { coop_b2_kk((daKuriKing_c *)a, s); }
static void coop_lv45_b2_down(dActor_c *a, CoopB2 *s) { coop_b2_kk_force((daKuriKing_c *)a, s, s->hp[0]); }
static void coop_lv45_b2_event(dActor_c *a, CoopB2 *s, const CoopWorldEv *e, daPly_c *q) {
    coop_b2_kk_event((daKuriKing_c *)a, s, e, q);
}
static void coop_lv45_b2_take(dActor_c *a, CoopB2 *s, const u8 *d) {
    daKuriKing_c *g = (daKuriKing_c *)a;
    (void)s;
    if (g->m_state == B2_KK_WALK || g->m_state == B2_KK_BEHIND) {
        coop_b2_place(a, d, 1);
        /* his place on the ring is his walk angle's: walk_along_ring puts him there each frame he is on the
           ground, so the place above held for one frame only (the lab, b2-s32: his two copies 1400 apart once
           their nearest players differed). That angle from the place, his next step on from it */
        g->m_walk_angle = CoreLib::atan2(g->m_pos.x, g->m_pos.z);
    }
}
#if COOP_DEBUG
static void coop_lv45_b2_test(dActor_c *a, CoopB2 *s, int part, int hp) {
    (void)part;
    coop_b2_kk_force((daKuriKing_c *)a, s, hp);
}
#endif
static CoopB2Ops s_lv45_b2_ops = {PROFILE_KURIKING, B2_KK, 1, coop_lv45_b2_hp, coop_lv45_b2_step, coop_lv45_b2_down,
                               coop_lv45_b2_event, coop_lv45_b2_take, 0, B2_TEST(coop_lv45_b2_test)};
/* (x131) the last other member gone (no session: coop_b2_frame_with goes at once, no step), our first frame alone:
   his talker gone is our player, his defeat talk over, as his step does in a session (x113's) */
static void coop_lv45_b2_fw(CoopB2 *s, const CoopB2Ops *o) {
    daKuriKing_c *g;
    if (s->kind != 0 && !coop_world_on() && (g = (daKuriKing_c *)dActor_c::find_with_id(s->uid)) != 0 &&
        g->actor_id_value == PROFILE_KURIKING && g->m_talk_player != 0 && g->m_talk_player != g_players[0])
        coop_b2_kk_gone(g, g_players[0]);
    coop_b2_frame_with(s, o);
}
B2_LEVEL_FW(45, SUBLEVEL_EX_MARIO, PROFILE_KURIKING, s_lv45_b2_ops, coop_lv45_b2_fw)
#pragma section coop_lv45 end
