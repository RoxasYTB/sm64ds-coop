/* coop_world's level packages' parts (B 28/12, the coordinator 12:26): the small fire piranha plants' fireballs
   (FIREPAKUN_S, daFPkn_c: THI's tiny island 1, Bowser in the Sky 2; THI's huge island's FIREPAKUN are G7a's,
   w_g7a_lv.inc). Each plant spat its own fireball at its own spit frame (fire_piranha_plant.cpp:404-427, variant 3:
   KEEPS_HEADING), aimed at its own console's closest player: a fireball on one screen alone, its burn there. Now
   the plant's decider makes it, the nearest player's console (the class here, its phase: G7a's, below); the others'
   spawn_fireball gives 0 (ONE: it tests its spawn, game_actor.cpp:796) and the core makes their copy at its place.
   The copy's born is G7a's (coop_lv24_g7a_fball): its speeds, its heading and pitch, its flight so far. The spit's
   sound is each console's own plant's (sfx 0). In each level's overlay: nothing const. Their packages: THI's tiny
   island's butterflies' (w_btfly.inc, coop_world.cpp's BTF_CLS and BTF_DYN_MORE), BitS's WP-L's (w_wpl.inc's
   WPL_CLS_MORE and WPL_TAB_MORE: WP-L's OK, 28/12) */
#include "game/actors/enemy/fire_piranha_plant.h"
#include "game/actors/enemy/piranha_fireball.h"
#define COOP_FPKN_MOUTH 0x5a /* (fire_piranha_plant.cpp's PKN_MOUTH_HEIGHT) */
#define COOP_FPKN_STEP 0x999 /* (piranha_fireball.cpp's FPKN_ACCEL_STEP) */
/* (G7a 28/12, B's OK) a plant's phase, the huge island's five too (w_g7a_lv.inc). Each console's came out on its own
   clock, 100 frames in (state_wait), from that console's own start, every player as near it on each: THI's tiny
   island's half a cycle apart for good (97 frames of 202), the huge island's second hit by Luigi under the ground at
   Mario's, dead there 3.1 s later (its KILL), the group's counts apart after (BOT-S5's s6k, l57lean). Its decider's
   state goes out, and its frames in it (2 bytes). A copy keeps that clock (its own coming out its link's few frames
   after its decider's, as its fireball's copy; retail's: its sound, its animation, its group's count, its aim),
   goes in as its decider's has been in a while (not before its own spit's end: its sound), and comes out as soon
   as it can once its decider's came out not long ago (before its fireball). Not while it spins (its death here:
   words from before the hit), nor out of its own as its decider's waits for a player in reach (a lone one out)
   or is beaten (its leader DEFEATED there, a hit lost here) */
#define COOP_FPKN_WAIT 1    /* (fire_piranha_plant.cpp's STATE_WAIT; SPIT 2) */
#define COOP_FPKN_OUT 100   /* (its PKN_RESPAWN_FRAMES: a waiting one's frames in, out at 101; past, it waits) */
#define COOP_FPKN_FIRE 0x3a /* (its PKN_FIRE_FRAME) */
#define COOP_FPKN_LATE 8    /* frames: a copy out as its decider's has been in that long goes in */
#define COOP_FPKN_PHASE(nn)                                                                                             \
    static void coop_lv##nn##_fpkn_put(const dActor_c *a, u8 *d) {                                                      \
        u32 n = ((const daFPkn_c *)a)->m_state_timer;                                                                   \
        d[0] = (u8)((const daFPkn_c *)a)->m_state;                                                                      \
        d[1] = (u8)(n > 0xff ? 0xff : n);                                                                               \
    }                                                                                                                   \
    static void coop_lv##nn##_fpkn_take(dActor_c *a, const u8 *d, s32 age) {                                            \
        daFPkn_c *p = (daFPkn_c *)a;                                                                                    \
        u32 s = (u32)p->m_state - COOP_FPKN_WAIT, t = d[0], n = d[1];                                                   \
        if (s > 1 || p->m_spin_count != 0)                                                                              \
            return;                                                                                                     \
        if (t != COOP_FPKN_WAIT + 1) { /* (its decider's in: WAIT, or beaten, DEFEATED, or new, INIT) */                \
            if (s != 0 && n < COOP_FPKN_LATE)                                                                           \
                return;                                                                                                 \
            p->m_state = COOP_FPKN_WAIT;                                                                                \
            p->m_state_timer = (u16)(t == COOP_FPKN_WAIT && n <= COOP_FPKN_OUT + 1 ? n : 0);                            \
        } else if (s == 0 && n < COOP_FPKN_FIRE) /* (out: SPIT) */                                                      \
            p->m_state_timer = COOP_FPKN_OUT + 1;                                                                       \
    }
/* the copy (made 1), spawned with no angle: as spawn_fireball and its plant gave the first one (G7a's, its words) */
#define COOP_FPKN_PKG(nn)                                                                                              \
    COOP_FPKN_PHASE(nn)                                                                                                 \
    static void coop_lv##nn##_fpkn_born(dActor_c *a, dActor_c *parent, int made) {                                    \
        s32 v = FX32_CONST(30), d = 0, w, path = 0;                                                                     \
        if (!made)                                                                                                      \
            return;                                                                                                     \
        a->m_angle.y = a->m_prev_angle.y;                                                                               \
        a->m_angle.x = a->m_prev_angle.x = (s16)DEG(22.5);                                                              \
        if (parent != 0 &&                                                                                              \
            (path = parent->m_pos.y + ((daFPkn_c *)parent)->m_max_scale * COOP_FPKN_MOUTH - a->m_pos.y) > 0) {         \
            if (path > FX32_CONST(600))                                                                                 \
                path = FX32_CONST(600);                                                                                 \
            path = path * 167 >> 6;                                                                                     \
            for (; v > FX32_CONST(10); v = w) {                                                                         \
                w = v - COOP_FPKN_STEP;                                                                                 \
                if (w < FX32_CONST(10))                                                                                 \
                    w = FX32_CONST(10);                                                                                 \
                if ((d += w) > path)                                                                                    \
                    break;                                                                                              \
            }                                                                                                           \
        } else                                                                                                          \
            path = 0;                                                                                                   \
        a->m_horz_speed = v;                                                                                            \
        ((daFPknBall_c *)a)->m_distance_flown = path;                                                                   \
        ((daFPknBall_c *)a)->m_target_speed = FX32_CONST(10);                                                           \
    }                                                                                                                   \
    static CoopWorldClass s_lv##nn##_fpkn_cls = {PROFILE_FIREPAKUN_S, 2, COOP_WCF_NEAREST, coop_lv##nn##_fpkn_put,      \
                                                 coop_lv##nn##_fpkn_take, 0};                                           \
    static const CoopWorldClass *coop_lv##nn##_fpkn_class(u16 profile) {                                               \
        return profile == PROFILE_FIREPAKUN_S ? &s_lv##nn##_fpkn_cls : 0;                                              \
    }
/* its fireball (spawn_fireball's param 3, the plants' alone): may outlive its decider's DESPAWN 8 frames, as G7a's */
#define COOP_FPKN_LINE(nn)                                                                                             \
    {PROFILE_FPAKUN_BALL, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE, 8, 0, coop_lv##nn##_fpkn_born, 0, 7, 3, 0, 0, 0, 0}

/* ======== 25 THI (tiny): its one plant (the butterflies' package: coop_world.cpp) ======== */
#pragma section coop_lv25 begin
COOP_FPKN_PKG(25)
#pragma section coop_lv25 end

/* ======== 39 BitS: its two plants (WP-L's package, w_wpl.inc) ======== */
#pragma section coop_lv39 begin
COOP_FPKN_PKG(39)
static CoopWorldDyn s_lv39_fpkn_dyn[] = {COOP_FPKN_LINE(39), {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
static CoopLvTab s_lv39_fpkn_tab = {s_lv39_fpkn_dyn};
#pragma section coop_lv39 end

/* (B 28/12, the coordinator 12:26) the piranha plants (PAKUN, daPkn_c: WF's 4 and the 3 its growing plants turn
   into, PAKUN2; the Goomboss's course's 6). A plant answers its own console's closest player and never writes a
   death bit (gone, it grows back once every player is 1200 away): no KILL ends a copy, and one whose replayed HIT
   missed it stood on, alive, where the plant was dead over there. Here its decider's state (the nearest player's
   console; ours once our player hits it: CLAIM) goes out, a byte: a copy dies as its decider's dies or shrinks
   (its own die(): its sound, its burst, its shrink; its blue coin its decider's, dyn.inc's BLUE_COIN line, ONE),
   and goes at once as its decider's is gone (one met in the level, no death played; no coin of its own after).
   A copy dying where its decider's is alive was killed here (our player's stomp: no CLAIM then): it becomes ours,
   so its death goes out. Its sleep, wake and bite stay each console's own, the same players near it on every
   console. A growing plant's (PAKUN2, fire_piranha_plant.cpp's state_grow) is its decider's to make, the nearest
   player's console (its class, no state), the others' spawn given 0 (ONE: it tests it and tries again); the copy
   comes at its place and takes over from our growing plant as retail's does (its lunge at its frame, the plant
   gone). Their code in each level's overlay: nothing const. WF's in the butterflies' package (coop_world.cpp's
   BTF_CLS and BTF_DYN_MORE), the Goomboss's course's in WP-L's (w_wpl.inc's WPL_CLS_MORE) */
#include "game/actors/enemy/piranha_plant.h"
#define COOP_PKN_DIE 5            /* (piranha_plant.cpp's STATE_DIE; then SHRINK 6, GONE 7, REGROW 8) */
#define COOP_PKN_GONE 7
#define COOP_PKN_BASE 0x10000000u /* (its PKN_FLAGS_BASE: off as it dies, its behavior()) */
#define COOP_PKN_PKG(nn)                                                                                               \
    static void coop_lv##nn##_pkn_put(const dActor_c *a, u8 *d) { d[0] = (u8)((const daPkn_c *)a)->m_state; }         \
    static void coop_lv##nn##_pkn_take(dActor_c *a, const u8 *d, s32 age) {                                            \
        daPkn_c *p = (daPkn_c *)a;                                                                                     \
        u32 s = (u32)p->m_state, t = d[0];                                                                             \
        if (s < COOP_PKN_DIE) {                                                                                        \
            if (t - COOP_PKN_DIE <= 1) {                                                                               \
                p->die();                                                                                              \
            } else if (t == COOP_PKN_GONE) {                                                                           \
                p->m_state = COOP_PKN_GONE;                                                                            \
                p->m_scale.x = p->m_scale.y = p->m_scale.z = 0;                                                        \
                p->m_coin_type = ENEMY_COIN_NONE;                                                                      \
            } else                                                                                                     \
                return;                                                                                                \
            p->m_state_timer = 0;                                                                                      \
            p->m_flags &= ~COOP_PKN_BASE;                                                                              \
        } else if (s - COOP_PKN_DIE <= 1 && t < COOP_PKN_DIE)                                                          \
            coop_world_claim(coop_world_wid(a));                                                                       \
    }                                                                                                                  \
    static CoopWorldClass s_lv##nn##_pkn_cls = {PROFILE_PAKUN, 1, COOP_WCF_NEAREST | COOP_WCF_CLAIM, coop_lv##nn##_pkn_put, \
                                                coop_lv##nn##_pkn_take, 0};
/* a level's growing plants (PAKUN2): the copy of the plant one turns into, and their classes */
#define COOP_PKN_GROW(nn)                                                                                              \
    static void coop_lv##nn##_pkn_born(dActor_c *a, dActor_c *parent, int made) {                                     \
        if (made && parent != 0 && parent->actor_id_value == PROFILE_PAKUN2) {                                        \
            ((daPkn_c *)a)->enter_lunge((u16)((u32)(((daFPkn_c *)parent)->m_anm_model.curr_frame << 4) >> 16));       \
            parent->mark_for_destruction();                                                                            \
        }                                                                                                              \
    }                                                                                                                  \
    static CoopWorldClass s_lv##nn##_pkn2_cls = {PROFILE_PAKUN2, 0, COOP_WCF_NEAREST, 0, 0, 0};                        \
    static const CoopWorldClass *coop_lv##nn##_pkn_class(u16 profile) {                                               \
        return profile == PROFILE_PAKUN ? &s_lv##nn##_pkn_cls : profile == PROFILE_PAKUN2 ? &s_lv##nn##_pkn2_cls : 0;  \
    }
/* the plant a growing one turns into (its spawn's param 0; a level's placed ones are not born) */
#define COOP_PKN_LINE(nn)                                                                                              \
    {PROFILE_PAKUN, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE, 0, 0, coop_lv##nn##_pkn_born, 0, 0xffff, 0, 0, 0, 0, 0}

/* ======== 07 WF: its 4 plants and its 3 growing ones (the butterflies' package: coop_world.cpp) ======== */
#pragma section coop_lv07 begin
COOP_PKN_PKG(07)
COOP_PKN_GROW(07)
#pragma section coop_lv07 end

/* ======== 44 the Goomboss's course: its 6 plants (WP-L's package, w_wpl.inc's WPL_CLS_MORE: WP-L's OK, 28/12) ======== */
#pragma section coop_lv44 begin
COOP_PKN_PKG(44)
static const CoopWorldClass *coop_lv44_pkn_class(u16 profile) { return profile == PROFILE_PAKUN ? &s_lv44_pkn_cls : 0; }
#pragma section coop_lv44 end
