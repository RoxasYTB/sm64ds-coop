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

/* BFS: tilting platforms, the lift on its line */
#pragma section coop_lv37 begin
#define WPL_SFX _lv37
#define WPL_LEVEL SUBLEVEL_KOOPA2_MAP
#define WPL_PKG coop_lv37_wpl
#define WPL_HAS_GURA
#define WPL_HAS_LINE
#include "coop_world/w_wpl_lv.inc"
#pragma section coop_lv37 end

/* BS: the lift on its line */
#pragma section coop_lv39 begin
#define WPL_SFX _lv39
#define WPL_LEVEL SUBLEVEL_KOOPA3_MAP
#define WPL_PKG coop_lv39_wpl
#define WPL_HAS_LINE
#include "coop_world/w_wpl_lv.inc"
#pragma section coop_lv39 end

/* the Goomboss's course: tilting platforms */
#pragma section coop_lv44 begin
#define WPL_SFX _lv44
#define WPL_LEVEL SUBLEVEL_EX_M_MAP
#define WPL_PKG coop_lv44_wpl
#define WPL_HAS_GURA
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
