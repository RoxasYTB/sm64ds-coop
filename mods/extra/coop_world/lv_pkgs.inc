/* The level packages (include/coop_world.h, CoopLvPkg; CORE-API.md §10): one line a package,
       COOP_LV(level, name, evbits)
   level: its SUBLEVEL_* (its code in that level's overlay: #pragma section coop_lvNN), name: its
   CoopLvPkg (defined in its .coop_lvNN section), evbits: the s_event_flags bits it owns (0: none;
   resident, read even out of its level: coop_world_pkg_evbits). In level order; several packages
   may share a level (at most COOP_LV_MAX loaded at once). */
#if COOP_LV_TEST
COOP_LV(SUBLEVEL_BOMBHEI_MAP, coop_lv06_test, 0) /* (lv_test.inc: the mechanism's own test, never in a release) */
#endif
COOP_LV(SUBLEVEL_FIRE_LAND, coop_lv14_b4, 0) /* (WP-B4, w_b4_lv.inc: the Big Bully and its three) */
COOP_LV(SUBLEVEL_SNOW_LAND, coop_lv19_b4, 0) /* (WP-B4, w_b4_lv.inc: the Chill Bully) */
COOP_LV(SUBLEVEL_EX_WARIO, coop_lv49_b4, 0) /* (WP-B4, w_b4_ex.inc: Chief Chilly, his arena's ice) */
