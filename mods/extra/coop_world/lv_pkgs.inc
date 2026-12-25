/* The level packages (include/coop_world.h, CoopLvPkg; CORE-API.md §10): one line a package,
       COOP_LV(level, name, evbits)
   level: its SUBLEVEL_* (its code in that level's overlay: #pragma section coop_lvNN), name: its
   CoopLvPkg (defined in its .coop_lvNN section), evbits: the s_event_flags bits it owns (0: none;
   resident, read even out of its level: coop_world_pkg_evbits). In level order; several packages
   may share a level (at most COOP_LV_MAX loaded at once). */
COOP_LV(SUBLEVEL_MAIN_GARDEN, coop_lv03_boo, 0) /* WP-B3 (w_boo.inc): the cage Boo */
#if COOP_LV_TEST
COOP_LV(SUBLEVEL_BOMBHEI_MAP, coop_lv06_test, 0) /* (lv_test.inc: the mechanism's own test, never in a release) */
#endif
COOP_LV(SUBLEVEL_BOMBHEI_MAP, coop_lv06_race, 0)  /* WP-R: Koopa the Quick (w_race.inc) */
COOP_LV(SUBLEVEL_SNOW_SLIDER, coop_lv11_race, 0)  /* WP-R: the racing penguin, the slider manager */
COOP_LV(SUBLEVEL_TERESA_HOUSE, coop_lv12_boo, 0) /* WP-B3 (w_boo.inc): the ghost hunt, the staircase, the bookshelf, Big Mr. I, the merry-go-round, the tilting floor */
COOP_LV(SUBLEVEL_CAVE, coop_lv13_g6, 0) /* (G6, w_ride.inc: HMC's arrow lift, its rider's) */
COOP_LV(SUBLEVEL_TIBI_DEKA_D, coop_lv24_race, 0)  /* WP-R: Koopa the Quick */
COOP_LV(SUBLEVEL_PEACH_SLIDER, coop_lv29_race, 0) /* WP-R: the slide's star */
#if COOP_WCLK_COPY == 2 /* (G12) G2's net, its code in each of these overlays (coop_world/w_clock.inc's end, the same list) */
COOP_LV(SUBLEVEL_BATTAN_KING_MAP, coop_lv07_wclk_pkg, 0)
COOP_LV(SUBLEVEL_FIRE_LAND, coop_lv14_wclk_pkg, 0)
COOP_LV(SUBLEVEL_DESERT_LAND, coop_lv16_wclk_pkg, 0)
COOP_LV(SUBLEVEL_WATER_LAND, coop_lv18_wclk_pkg, 0)
COOP_LV(SUBLEVEL_WATER_CITY, coop_lv21_wclk_pkg, 0)
COOP_LV(SUBLEVEL_CLOCK_TOWER, coop_lv27_wclk_pkg, 0)
COOP_LV(SUBLEVEL_RAINBOW_CRUISE, coop_lv28_wclk_pkg, 0)
COOP_LV(SUBLEVEL_KOOPA1_MAP, coop_lv35_wclk_pkg, 0)
COOP_LV(SUBLEVEL_KOOPA2_MAP, coop_lv37_wclk_pkg, 0)
COOP_LV(SUBLEVEL_KOOPA3_MAP, coop_lv39_wclk_pkg, 0)
#endif
COOP_LV(SUBLEVEL_EX_L_MAP, coop_lv46_boo, 0) /* WP-B3 (w_boo.inc): the merry-go-round, the tilting floor */
COOP_LV(SUBLEVEL_EX_LUIGI, coop_lv47_boo, 0) /* WP-B3 (w_boo.inc): King Boo */
