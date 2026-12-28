/* coop_world's level packages' parts (B 28/12, the coordinator 12:26): the small fire piranha plants' fireballs
   (FIREPAKUN_S, daFPkn_c: THI's tiny island 1, Bowser in the Sky 2; THI's huge island's FIREPAKUN are G7a's,
   w_g7a_lv.inc). Each plant spat its own fireball at its own spit frame (fire_piranha_plant.cpp:404-427, variant 3:
   KEEPS_HEADING), aimed at its own console's closest player: a fireball on one screen alone, its burn there. Now
   the plant's decider makes it, the nearest player's console (the class here, no state); the others'
   spawn_fireball gives 0 (ONE: it tests its spawn, game_actor.cpp:796) and the core makes their copy at its place.
   The copy's born is G7a's (coop_lv24_g7a_fball): its speeds, its heading and pitch, its flight so far. The spit's
   sound is each console's own plant's (sfx 0). In each level's overlay: nothing const. Their packages: THI's tiny
   island's butterflies' (w_btfly.inc, coop_world.cpp's BTF_CLS and BTF_DYN_MORE), BitS's WP-L's (w_wpl.inc's
   WPL_CLS_MORE and WPL_TAB_MORE: WP-L's OK, 28/12) */
#include "game/actors/enemy/fire_piranha_plant.h"
#include "game/actors/enemy/piranha_fireball.h"
#define COOP_FPKN_MOUTH 0x5a /* (fire_piranha_plant.cpp's PKN_MOUTH_HEIGHT) */
#define COOP_FPKN_STEP 0x999 /* (piranha_fireball.cpp's FPKN_ACCEL_STEP) */
/* the copy (made 1), spawned with no angle: as spawn_fireball and its plant gave the first one (G7a's, its words) */
#define COOP_FPKN_PKG(nn)                                                                                              \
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
    static CoopWorldClass s_lv##nn##_fpkn_cls = {PROFILE_FIREPAKUN_S, 0, COOP_WCF_NEAREST, 0, 0, 0};                    \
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
