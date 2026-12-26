/* The level packages (include/coop_world.h, CoopLvPkg; CORE-API.md §10): one line a package,
       COOP_LV(level, name, evbits)
   level: its SUBLEVEL_* (its code in that level's overlay: #pragma section coop_lvNN), name: its
   CoopLvPkg (defined in its .coop_lvNN section), evbits: the s_event_flags bits it owns (0: none;
   resident, read even out of its level: coop_world_pkg_evbits). In level order; several packages
   may share a level (at most COOP_LV_MAX loaded at once). */
#if COOP_LV_TEST
COOP_LV(SUBLEVEL_BOMBHEI_MAP, coop_lv06_test, 0) /* (lv_test.inc: the mechanism's own test, never in a release) */
#endif
COOP_LV(SUBLEVEL_WATER_CITY, coop_lv_push_lv21, 0) /* G5: its push blocks (w_push.inc) */
COOP_LV(SUBLEVEL_KOOPA3_MAP, coop_lv_push_lv39, 0) /* G5: its push blocks (w_push.inc) */
