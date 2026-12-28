/* coop_world/classes.inc's part (WP-L): the platforms their rider steers,
   tilts or rolls (COUVERTURE.md §4 group 1, 13 classes). Included by
   classes.inc after G6's w_ride.inc (one translation unit with
   coop_world.cpp: s_w and G6's floor query are in reach).

   In the retail game each of these platforms reacts to its rider through
   its collider's stood_on callback; a puppet does not call it (G6 calls it
   only for the classes whose callback just bears their rider). Left alone,
   each console's copy reacts to its own player only, in the order its own
   actors run, from its own entry in the level: two copies soon have nothing
   in common, and the rider floats or falls through on the others' screens.
   Here its rider's console decides it and its snapshots ease the others'
   copies (w_wpl_core.inc says how).

   Its core is resident, once (w_wpl_core.inc: who decides, the wrapped
   callback, the snapshots' turn, the easing, the level's state); each level
   that has these platforms has its own copy of its classes in its overlay
   (w_wpl_lv.inc: their put, take and want, its table, its package). */
#include "game/actors/platform/wobbling_platform.h"
#include "game/actors/platform/floating_board.h"
#include "game/actors/platform/rolling_log.h"
#include "game/actors/platform/lava_raft.h"
#include "game/actors/platform/wet_dry_arrow_lift.h"
#include "game/actors/platform/wet_dry_cage_lift.h"
#include "game/actors/platform/metal_net_lift.h"
#include "game/actors/platform/line_lift.h"
#include "engine/math/quaternion_ops.h"
#include "engine/math/vector3.h"
#include "msl/msl_core.h"
#include "nitro/fx/fx_coprocessor.h"

#ifndef WPL_STATS
#define WPL_STATS COOP_LOG /* (the lab's counters, s_wpl_st: in the builds with the journal) */
#endif
#include "coop_world/w_wpl_core.inc" /* (resident) */

/* ---- the level packages (lv_pkgs.inc's lines): each level's copy, in its
   overlay (CORE-API.md §10) ---- */
/* JRB: its floating board */
#pragma section coop_lv08 begin
#define WPL_SFX _lv08
#define WPL_LEVEL SUBLEVEL_KAIZOKU_IRIE
#define WPL_PKG coop_lv08_wpl
#define WPL_HAS_FLOAT
#include "coop_world/w_wpl_lv.inc"
#pragma section coop_lv08 end

/* LLL: tilting platforms, net lifts, the raft that sinks, the rolling log */
#pragma section coop_lv14 begin
#define WPL_SFX _lv14
#define WPL_LEVEL SUBLEVEL_FIRE_LAND
#define WPL_PKG coop_lv14_wpl
#define WPL_HAS_GURA
#define WPL_HAS_AMI
#define WPL_HAS_BLOCK
#define WPL_HAS_LOG
#include "coop_world/w_wpl_lv.inc"
#pragma section coop_lv14 end

/* WDW: floating boards, arrow lifts, cage lifts */
#pragma section coop_lv21 begin
#define WPL_SFX _lv21
#define WPL_LEVEL SUBLEVEL_WATER_CITY
#define WPL_PKG coop_lv21_wpl
#define WPL_HAS_FLOAT
#define WPL_HAS_ARROW
#define WPL_HAS_CAGE
#include "coop_world/w_wpl_lv.inc"
#pragma section coop_lv21 end

/* TTM: its rolling log */
#pragma section coop_lv22 begin
#define WPL_SFX _lv22
#define WPL_LEVEL SUBLEVEL_HIGH_MT
#define WPL_PKG coop_lv22_wpl
#define WPL_HAS_HMLOG
#include "coop_world/w_wpl_lv.inc"
#pragma section coop_lv22 end

/* BFS: tilting platforms, the lift on its line; its elevator's departure out of a session (G6's, w_ride.inc) */
#pragma section coop_lv37 begin
#define WPL_SFX _lv37
#define WPL_LEVEL SUBLEVEL_KOOPA2_MAP
#define WPL_PKG coop_lv37_wpl
#define WPL_HAS_GURA
#define WPL_HAS_LINE
#define WPL_HAS_GO
#include "coop_world/w_wpl_lv.inc"
#pragma section coop_lv37 end

/* BS: the lift on its line */
#pragma section coop_lv39 begin
#define WPL_SFX _lv39
#define WPL_LEVEL SUBLEVEL_KOOPA3_MAP
#define WPL_PKG coop_lv39_wpl
#define WPL_HAS_LINE
#define WPL_CLS_MORE coop_lv39_fpkn_class /* (B 28/12, WP-L's OK: its two fire piranhas, w_fpkn.inc) */
#define WPL_TAB_MORE &s_lv39_fpkn_tab     /* (their fireballs' line) */
#include "coop_world/w_wpl_lv.inc"
#pragma section coop_lv39 end

/* the Goomboss's course: tilting platforms */
#pragma section coop_lv44 begin
#define WPL_SFX _lv44
#define WPL_LEVEL SUBLEVEL_EX_M_MAP
#define WPL_PKG coop_lv44_wpl
#define WPL_HAS_GURA
#define WPL_CLS_MORE coop_lv44_pkn_class /* (B 28/12, WP-L's OK: its six piranha plants, w_fpkn.inc) */
#include "coop_world/w_wpl_lv.inc"
#pragma section coop_lv44 end

/* Chief Chilly's course: tilting platforms, a net lift */
#pragma section coop_lv48 begin
#define WPL_SFX _lv48
#define WPL_LEVEL SUBLEVEL_EX_W_MAP
#define WPL_PKG coop_lv48_wpl
#define WPL_HAS_GURA
#define WPL_HAS_AMI
#include "coop_world/w_wpl_lv.inc"
#pragma section coop_lv48 end

/* CCM: its two Mr. Blizzards that hop along their path (daSnowman_c of type 0, did 8 and 9: paths 0
   and 3, two points 1 800 apart each). Their walk and their hops answer no player (mr_blizzard.cpp,
   state_walk_execute and state_hop_execute: a turn to the next point, 10 small steps, a hop of 10 a
   frame toward it till it lands), but each console's copy hopped from its own entry in the level, and
   their line (G7a's, resident: their place alone) sent nothing with no other player within COOP_WNEAR:
   two copies, each at another moment of the same hops (G12's scanner, l34lean 2J, 27/12: up to 529
   apart for 8 s, both players at the top, 7 000 away; a type 0 has no MFLAG_CLIP_RENDER: drawn from
   afar). The same state plays the same on every console: here its decider's whole state goes out,
   even far from every other player (COOP_WCF_ALWAYS), one scan visit in WSNOW_EVERY (a copy plays on
   alone between two), and a copy takes it as it is: its place from its home (1/8 of a unit: the point
   it lands on is within 10 of it, walk_enter's test; within that of the snapshot its own place stays,
   the finer), its heading, its rise or fall, its point of the path, its steps, its timer, hop or walk,
   its feet on the ground. A state not its own is set as its own code leaves it there, its animation
   with it (jump_st into a hop, jump_ed out of one), without its enter function (walk_enter would go on
   to the next point). Its decider's frames ahead of it: the link's. The others (types 1 to 3: SL's,
   CCM's third, the Wario course's) send nothing, as G7a's line had it (a yaw from their decider, a few
   frames old, would make a copy lag and fall dizzy first): no class in their levels, one with no
   snapshot here. ov081's states and animations: loaded wherever a Mr. Blizzard is. */
#include "game/actors/enemy/mr_blizzard.h"
#include "game/actor/enemy_defeat_ids.h"
#include "engine/collision/terrain_query_actor.h"
#include "engine/animation/frame_control.h"
#include "engine/file/shared_file_ref.h"
#pragma section coop_lv10 begin
#define WSNOW_SNAP 11
#define WSNOW_EVERY 4     /* scan visits (about 4 frames apart in CCM) a snapshot */
#define WSNOW_HOP 0x10    /* d[10]: in its hop */
#define WSNOW_ACC4 0x20   /* d[10]: it falls 4 a frame faster each frame (after its first jump; 2 before) */
#define WSNOW_GROUND 0x40 /* d[10]: on the ground (its last update's) */
extern daSnowman_c::MachineState s_snowman_walk_state, s_hop_state;
extern AnimationFileRef g_snowman_jump_st_animation_file, g_snowman_jump_ed_animation_file;
/* a hopper on its path (not dying, melting, nor in a Yoshi's mouth) */
static int wsnow_plays(const daSnowman_c *s) {
    return s->m_type == 0 && s->m_death_state == ENEMY_DEATH_NONE && !s->m_eaten_by_yoshi &&
           (s->m_state == &s_snowman_walk_state || s->m_state == &s_hop_state);
}
static void wsnow_put1(u8 *d, s32 v) { /* (from its home, 1/8 of a unit) */
    v >>= 9;
    coop_w_put16(d, (u32)(v > 32767 ? 32767 : v < -32767 ? -32767 : v));
}
static void wsnow_put(const dActor_c *a, u8 *d) {
    const daSnowman_c *s = (const daSnowman_c *)a;
    s32 v = s->m_speed.y >> 12;
    wsnow_put1(d, s->m_pos.x - s->m_home_pos.x);
    wsnow_put1(d + 2, s->m_pos.y - s->m_home_pos.y);
    wsnow_put1(d + 4, s->m_pos.z - s->m_home_pos.z);
    coop_w_put16(d + 6, (u16)s->m_prev_angle.y);
    d[8] = (u8)(s8)(v > 127 ? 127 : v < -127 ? -127 : v);
    d[9] = (u8)(s->m_path_node_index | s->m_step << 4);
    d[10] = (u8)((s->m_state_timer & 15) | (s->m_state == &s_hop_state ? WSNOW_HOP : 0) |
                 (s->m_vert_accel == -FX32_CONST(4) ? WSNOW_ACC4 : 0) |
                 (s->m_with_mesh_clsn.m_flags & BGCH_ACTR_ON_GROUND ? WSNOW_GROUND : 0));
}
static void wsnow_take(dActor_c *a, const u8 *d, s32 age) {
    daSnowman_c *s = (daSnowman_c *)a;
    daSnowman_c::MachineState *st = d[10] & WSNOW_HOP ? &s_hop_state : &s_snowman_walk_state;
    s32 k, e, v = (s8)d[8];
    (void)age;
    if (!wsnow_plays(s))
        return; /* (dying or melting here: its own code, its death by event) */
    for (k = 0; k < 3; k++) {
        e = (&s->m_home_pos.x)[k] + ((s32)(s16)coop_w_get16(d + 2 * k) << 9) - (&s->m_pos.x)[k];
        if (coop_w_abs(e) >= 1 << 9) {
            (&s->m_pos.x)[k] += e;
            (&s->m_prev_pos.x)[k] += e;
        }
    }
    s->m_prev_angle.y = s->m_angle.y = (s16)coop_w_get16(d + 6);
    if ((s->m_speed.y >> 12) != v)
        s->m_speed.y = v << 12;
    s->m_vert_accel = d[10] & WSNOW_ACC4 ? -FX32_CONST(4) : -FX32_CONST(2);
    s->m_path_node_index = d[9] & 15;
    s->m_step = d[9] >> 4;
    s->m_state_timer = (u16)(d[10] & 15);
    s->m_with_mesh_clsn.m_flags = (s->m_with_mesh_clsn.m_flags & ~(u32)BGCH_ACTR_ON_GROUND) |
                                  (d[10] & WSNOW_GROUND ? BGCH_ACTR_ON_GROUND : 0);
    if (s->m_state != st) { /* (a hop begun or ended there, not yet here or already: as its own code leaves it) */
        s->m_state = st;
        s->m_anm_model.set_anim((BCAFile *)(st == &s_hop_state ? &g_snowman_jump_st_animation_file
                                                                : &g_snowman_jump_ed_animation_file)->file_ptr,
                                ANIM_PLAY_ONCE, FX32_ONE, 0);
        WPL_ST(15);
    }
    WPL_ST(14);
}
static int wsnow_want(const dActor_c *a) {
    daSnowman_c *s = (daSnowman_c *)a; /* (its spare byte counts its visits: pad_428, no code of its own reads it) */
    if (!wsnow_plays(s) || ++s->pad_428[0] < WSNOW_EVERY)
        return 0;
    s->pad_428[0] = 0;
    return 1;
}
static CoopWorldClass s_wsnow_cls = {PROFILE_SNOWMAN, WSNOW_SNAP, COOP_WCF_NEAREST | COOP_WCF_CLAIM | COOP_WCF_ALWAYS,
                                     wsnow_put, wsnow_take, 0, wsnow_want};
static const CoopWorldClass *wsnow_cls(u16 profile) {
    return profile == PROFILE_SNOWMAN ? &s_wsnow_cls : 0;
}
CoopLvPkg coop_lv10_wpl = {COOP_LV_MAGIC, SUBLEVEL_SNOW_MT, {0, 0, 0}, wsnow_cls, 0, 0, 0, 0, 0, 0};
#undef WSNOW_SNAP
#undef WSNOW_EVERY
#undef WSNOW_HOP
#undef WSNOW_ACC4
#undef WSNOW_GROUND
#pragma section coop_lv10 end
