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
