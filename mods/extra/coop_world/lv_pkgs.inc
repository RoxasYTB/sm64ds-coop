/* The level packages (include/coop_world.h, CoopLvPkg; CORE-API.md §10): one line a package,
       COOP_LV(level, name, evbits)
   level: its SUBLEVEL_* (its code in that level's overlay: #pragma section coop_lvNN), name: its
   CoopLvPkg (defined in its .coop_lvNN section), evbits: the s_event_flags bits it owns (0: none;
   resident, read even out of its level: coop_world_pkg_evbits). In level order; several packages
   may share a level (at most COOP_LV_MAX loaded at once). */
#if COOP_LV_TEST
COOP_LV(SUBLEVEL_BOMBHEI_MAP, coop_lv06_test, 0) /* (lv_test.inc: the mechanism's own test, never in a release) */
#endif
COOP_LV(SUBLEVEL_BOMBHEI_MAP, coop_lv06_race, 0)  /* WP-R: Koopa the Quick (w_race.inc) */
COOP_LV(SUBLEVEL_SNOW_SLIDER, coop_lv11_race, 0)  /* WP-R: the racing penguin, the slider manager */
COOP_LV(SUBLEVEL_TIBI_DEKA_D, coop_lv24_race, 0)  /* WP-R: Koopa the Quick */
COOP_LV(SUBLEVEL_PEACH_SLIDER, coop_lv29_race, 0) /* WP-R: the slide's star */
