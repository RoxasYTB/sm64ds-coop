/* coop_world.cpp's part: the players' effects one level's own geometry or objects make, in that level's overlay
   (SYNC-FX 29/12, l69, the coordinator: an effect of some levels only is never resident). Each a CoopLvPkg with its
   fx alone (CoopLvFxTab; coop_world_lv_fx, classes.inc: its level's first package; op & 1 back out of them):
     COOP_LVFX_JET   (coop_sync_pre, ITCM) a jet stream, before its update (x70): JRB, DDD (ov064's: their jets);
     COOP_LVFX_WHIRL (the same) the whirlpool (issue #31): DDD's (its class in DDD's own overlay, ov026);
     COOP_LVFX_FLOW  (coop_puppet_behavior) a copy's wind flow on a wind floor (x65): the levels whose CLPS has a
                     SURFACE_TYPE_CURRENT (decomp extracted overlays, 29/12): SL 19, THI 24, RR 28, BitS 39, 48.
   Their lines in lv_pkgs.inc. A copy elsewhere: the wind carry's flow, up (as before). */
#include "engine/collision/terrain_query_ground.h"
#include "engine/collision/surface_params.h"
#include "game/actors/object/whirlpool.h"
#if COOP_NOLS
extern daWater_Tatumaki_c::MachineState s_drag_state, s_spin_state;
extern daPly_c::MachineState st_dead_pit;            /* (die(9)'s, enter_whirlpool) */
extern daPly_c *g_closest_player_cache;              /* (closest_player.inc) */
extern "C" int g_closest_player_dist;                /* (dist_to_c_player's answer: closest_player.inc) */
#define COOP_FXL_JET_REACH FX32_CONST(1000) /* (daWater_Hakidasi_c::update_blow: it pushes its nearest player nearer) */
#define FXL_LV 08
#define FXL_NUM SUBLEVEL_KAIZOKU_IRIE /* JRB: its jet stream (its 6) */
#define FXL_OPS 1
#pragma section coop_lv08 begin
#include "coop_world/w_fx_lv_one.inc"
#pragma section coop_lv08 end
#undef FXL_LV
#undef FXL_NUM
#undef FXL_OPS
#define FXL_LV 18
#define FXL_NUM SUBLEVEL_WATER_LAND /* DDD: its jet stream (its 4), its whirlpool */
#define FXL_OPS 3
#pragma section coop_lv18 begin
#include "coop_world/w_fx_lv_one.inc"
#pragma section coop_lv18 end
#undef FXL_LV
#undef FXL_NUM
#undef FXL_OPS
#define FXL_LV 19
#define FXL_NUM SUBLEVEL_SNOW_LAND /* SL: its wind floors */
#define FXL_OPS 4
#pragma section coop_lv19 begin
#include "coop_world/w_fx_lv_one.inc"
#pragma section coop_lv19 end
#undef FXL_LV
#undef FXL_NUM
#undef FXL_OPS
#define FXL_LV 24
#define FXL_NUM SUBLEVEL_TIBI_DEKA_D /* THI: its wind floors */
#define FXL_OPS 4
#pragma section coop_lv24 begin
#include "coop_world/w_fx_lv_one.inc"
#pragma section coop_lv24 end
#undef FXL_LV
#undef FXL_NUM
#undef FXL_OPS
#define FXL_LV 28
#define FXL_NUM SUBLEVEL_RAINBOW_CRUISE /* RR: its wind floors */
#define FXL_OPS 4
#pragma section coop_lv28 begin
#include "coop_world/w_fx_lv_one.inc"
#pragma section coop_lv28 end
#undef FXL_LV
#undef FXL_NUM
#undef FXL_OPS
#define FXL_LV 39
#define FXL_NUM SUBLEVEL_KOOPA3_MAP /* BitS: its wind floors */
#define FXL_OPS 4
#pragma section coop_lv39 begin
#include "coop_world/w_fx_lv_one.inc"
#pragma section coop_lv39 end
#undef FXL_LV
#undef FXL_NUM
#undef FXL_OPS
#define FXL_LV 48
#define FXL_NUM SUBLEVEL_EX_W_MAP /* its wind floors */
#define FXL_OPS 4
#pragma section coop_lv48 begin
#include "coop_world/w_fx_lv_one.inc"
#pragma section coop_lv48 end
#undef FXL_LV
#undef FXL_NUM
#undef FXL_OPS
#endif
