/* G5's push blocks (PROFILE_PUSHBLOCK: Wet-Dry World and Bowser in the Sky only, COUVERTURE.md):
   a level package in each of the two overlays (CORE-API.md §10), the same code twice (w_push_one.inc),
   their lines in coop_world/lv_pkgs.inc. After w_held.inc (its s_wh, coop_wh_put_at, _send_at). */
#include "game/stage/area_ids.h" /* (SUBLEVEL_*) */
#define COOP_PB_CAT2(a, b) a##b
#define COOP_PB_CAT(a, b) COOP_PB_CAT2(a, b)
#define COOP_PB(x) COOP_PB_CAT(x, COOP_PB_NN)

#define COOP_PB_NN _lv21
#define COOP_PB_LEVEL SUBLEVEL_WATER_CITY
#pragma section coop_lv21 begin
#include "coop_world/w_push_one.inc"
#pragma section coop_lv21 end
#undef COOP_PB_NN
#undef COOP_PB_LEVEL

#define COOP_PB_NN _lv39
#define COOP_PB_LEVEL SUBLEVEL_KOOPA3_MAP
#pragma section coop_lv39 begin
#include "coop_world/w_push_one.inc"
#pragma section coop_lv39 end
#undef COOP_PB_NN
#undef COOP_PB_LEVEL
