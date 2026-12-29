/* The level packages (include/coop_world.h, CoopLvPkg; CORE-API.md §10): one line a package,
       COOP_LV(level, name, evbits)
   level: its SUBLEVEL_* (its code in that level's overlay: #pragma section coop_lvNN), name: its
   CoopLvPkg (defined in its .coop_lvNN section), evbits: the s_event_flags bits it owns (0: none;
   resident, read even out of its level: coop_world_pkg_evbits). In level order; several packages
   may share a level (at most COOP_LV_MAX loaded at once). */
#if COOP_NOLS /* (SYNC-FX 29/12, l69: coop_world/w_fx_lv.inc) the players' effects of these levels only, their fx: FIRST,
                 before any other line of their levels (coop_world_lv_fx reads their first package's) */
COOP_LV(SUBLEVEL_KAIZOKU_IRIE, coop_lv08_fx, 0)   /* the jet stream pushes ours alone (x70) */
COOP_LV(SUBLEVEL_WATER_LAND, coop_lv18_fx, 0)     /* its jet stream, its whirlpool: ours alone (x70, issue #31) */
COOP_LV(SUBLEVEL_SNOW_LAND, coop_lv19_fx, 0)      /* a copy's wind floor flow (x65) */
COOP_LV(SUBLEVEL_TIBI_DEKA_D, coop_lv24_fx, 0)    /* (x65) */
COOP_LV(SUBLEVEL_RAINBOW_CRUISE, coop_lv28_fx, 0) /* (x65) */
COOP_LV(SUBLEVEL_KOOPA3_MAP, coop_lv39_fx, 0)     /* (x65) */
COOP_LV(SUBLEVEL_EX_W_MAP, coop_lv48_fx, 0)       /* (x65) */
#endif
COOP_LV(SUBLEVEL_CASTLE_1F, coop_lv02_trap, 0) /* WP-P: the castle's trapdoor (coop_world/w_trap.inc) */
COOP_LV(SUBLEVEL_CASTLE_1F, coop_lv02_fsh, 0)  /* WP-C (coop_cannon.cpp): the hall's aquarium, its schools born again as a member comes */
COOP_LV(SUBLEVEL_MAIN_GARDEN, coop_lv03_boo, 0) /* WP-B3 (w_boo.inc): the cage Boo */
#if COOP_LV_TEST
COOP_LV(SUBLEVEL_BOMBHEI_MAP, coop_lv06_test, 0) /* (lv_test.inc: the mechanism's own test, never in a release) */
#endif
COOP_LV(SUBLEVEL_WATER_CITY, coop_lv_push_lv21, 0) /* G5: its push blocks (w_push.inc) */
COOP_LV(SUBLEVEL_KOOPA3_MAP, coop_lv_push_lv39, 0) /* G5: its push blocks (w_push.inc) */
COOP_LV(SUBLEVEL_BOMBHEI_MAP, coop_lv06_race, 0)  /* WP-R: Koopa the Quick (w_race.inc) */
#if B2_KINGS & 1 /* (w_b2.inc's: each king once the lab has tried him) */
COOP_LV(SUBLEVEL_BOMBHEI_MAP, coop_lv06_b2, 0)     /* WP-B2: King Bob-omb (coop_world/w_b2.inc) */
#endif
#if B2_KINGS & 2
COOP_LV(SUBLEVEL_BATTAN_KING_MAP, coop_lv07_b2, 0) /* WP-B2: King Whomp */
#endif
COOP_LV(SUBLEVEL_BATTAN_KING_MAP, coop_lv07_wpd, 0) /* WP-D (w_wpd.inc): Whomp's Fortress' plank */
COOP_LV(SUBLEVEL_BOMBHEI_MAP, coop_lv06_wpd, 0)    /* WP-D (w_wpd.inc): the Chain Chomp's release, its post's pounds */
COOP_LV(SUBLEVEL_BOMBHEI_MAP, coop_lv06_wan, 0)    /* (B, w_wan.inc) the Chain Chomp's class, its landings its decider's */
COOP_LV(SUBLEVEL_KAIZOKU_IRIE, coop_lv08_wpl, 0) /* (WP-L, w_wpl.inc: JRB's floating board) */
COOP_LV(SUBLEVEL_SNOW_MT, coop_lv10_g6, 0) /* (G6, w_ride.inc: CCM's ski lift, its nearest player's) */
COOP_LV(SUBLEVEL_SNOW_MT, coop_lv10_wpt, 0) /* (w_talk.inc, WP-T: the mother penguin, the big snowman) */
COOP_LV(SUBLEVEL_SNOW_MT, coop_lv10_wpl, 0) /* (WP-L, w_wpl.inc: CCM's two Mr. Blizzards that hop along their path) */
COOP_LV(SUBLEVEL_SNOW_SLIDER, coop_lv11_race, 0)  /* WP-R: the racing penguin, the slider manager */
COOP_LV(SUBLEVEL_TERESA_HOUSE, coop_lv12_boo, 0) /* WP-B3 (w_boo.inc): the ghost hunt, the staircase, the bookshelf, Big Mr. I, the merry-go-round, the tilting floor */
COOP_LV(SUBLEVEL_CAVE, coop_lv13_g6, 0) /* (G6, w_ride.inc: HMC's arrow lift, its rider's) */
COOP_LV(SUBLEVEL_CAVE, coop_lv13_wph, 0) /* (WP-H, w_mount.inc: Dorrie, its rider's) */
COOP_LV(SUBLEVEL_FIRE_LAND, coop_lv14_g6, 0) /* (G6, w_ride.inc: LLL's ring, its nearest player's) */
COOP_LV(SUBLEVEL_FIRE_LAND, coop_lv14_wpl, 0) /* (WP-L: LLL's tilting platforms, net lifts, the raft that sinks, its log) */
COOP_LV(SUBLEVEL_FIRE_LAND, coop_lv14_b4, 0) /* (WP-B4, w_b4_lv.inc: the Big Bully and its three) */
COOP_LV(SUBLEVEL_DESERT_PY, coop_lv17_b2, 0)       /* WP-B2: Eyerok */
COOP_LV(SUBLEVEL_SNOW_LAND, coop_lv19_b4, 0) /* (WP-B4, w_b4_lv.inc: the Chill Bully) */
COOP_LV(SUBLEVEL_WATER_CITY, coop_lv21_wpl, 0) /* (WP-L: WDW's floating boards, arrow lifts, cage lifts) */
COOP_LV(SUBLEVEL_HIGH_MT, coop_lv22_wpl, 0) /* (WP-L: TTM's rolling log) */
COOP_LV(SUBLEVEL_HIGH_MT, coop_lv22_wph, 0) /* (WP-H, w_mount.inc: the cage's Ukiki, its way to the cage told) */
COOP_LV(SUBLEVEL_HIGH_MT, coop_lv22_g7a, 0) /* (G7a, w_g7a_lv.inc: TTM's iron balls, born shared) */
COOP_LV(SUBLEVEL_DESERT_LAND, coop_lv16_wph, 0) /* (WP-H, w_mount.inc: the Klepto, its decider's state and path node) */
COOP_LV(SUBLEVEL_TIBI_DEKA_D, coop_lv24_race, 0)  /* WP-R: Koopa the Quick */
COOP_LV(SUBLEVEL_TIBI_DEKA_T, coop_lv25_wph, 0) /* (WP-H, w_mount.inc and w_jng_star.inc: the Klepto's star, dropped at every console, its end its decider's) */
COOP_LV(SUBLEVEL_TIBI_DEKA_IN, coop_lv26_b2, 0)    /* WP-B2: Wiggler */
COOP_LV(SUBLEVEL_RAINBOW_CRUISE, coop_lv28_g7a, 0) /* (G7a, w_g7a_foes.inc: RR's Lakitu, its way round) */
#ifdef COOP_ACTOR_TICK
COOP_LV(SUBLEVEL_RAINBOW_CRUISE, coop_lv28_g6, 0) /* (G6, w_ride.inc: RR's carpets, a departure looked at out of a session; WP-L) */
COOP_LV(SUBLEVEL_FIRE_MT, coop_lv15_g6, 0) /* (G6, w_ride.inc: LLL's volcano, its path lifts, the same; WP-L) */
COOP_LV(SUBLEVEL_BATTAN_KING_MAP, coop_lv07_g6, 0) /* (G6, w_ride.inc: WF's rising step, the same; WP-L; WF's 6th line, COOP_LV_MAX) */
COOP_LV(SUBLEVEL_DESERT_PY, coop_lv17_g6, 0) /* (G6, w_ride.inc: the pyramid's lift, the same; WP-L) */
#endif
COOP_LV(SUBLEVEL_PEACH_SLIDER, coop_lv29_race, 0) /* WP-R: the slide's star */
COOP_LV(SUBLEVEL_KOOPA2_MAP, coop_lv37_wpl, 0) /* (WP-L: BFS's tilting platforms, its lift on a line) */
COOP_LV(SUBLEVEL_KOOPA3_MAP, coop_lv39_wpl, 0) /* (WP-L: BS's lift on a line) */
COOP_LV(SUBLEVEL_VS_CROSS, coop_lv42_b4, 0) /* (WP-B4, w_b4_lv.inc: the Secret of Battle Fort's iron balls, born shared) */
COOP_LV(SUBLEVEL_EX_M_MAP, coop_lv44_wpl, 0) /* (WP-L: the Goomboss's course's tilting platforms) */
COOP_LV(SUBLEVEL_EX_MARIO, coop_lv45_b2, 0)        /* WP-B2: Goomboss */
COOP_LV(SUBLEVEL_EX_W_MAP, coop_lv48_wpl, 0) /* (WP-L: Chief Chilly's course's tilting platforms, its net lift) */
COOP_LV(SUBLEVEL_EX_WARIO, coop_lv49_b4, 0) /* (WP-B4, w_b4_ex.inc: Chief Chilly, his arena's ice) */
#if COOP_WCLK_COPY == 2 /* (G12) G2's net, its code in each of these overlays (coop_world/w_clock.inc's end, the same list) */
COOP_LV(SUBLEVEL_BATTAN_KING_MAP, coop_lv07_wclk_pkg, 0)
COOP_LV(SUBLEVEL_FIRE_LAND, coop_lv14_wclk_pkg, 0)
COOP_LV(SUBLEVEL_DESERT_LAND, coop_lv16_wclk_pkg, 0)
COOP_LV(SUBLEVEL_DESERT_PY, coop_lv17_wclk_pkg, 0) /* (the pyramid's steps, Grindels and Spindel) */
COOP_LV(SUBLEVEL_WATER_LAND, coop_lv18_wclk_pkg, 0)
COOP_LV(SUBLEVEL_WATER_CITY, coop_lv21_wclk_pkg, 0)
COOP_LV(SUBLEVEL_CLOCK_TOWER, coop_lv27_wclk_pkg, 0)
COOP_LV(SUBLEVEL_RAINBOW_CRUISE, coop_lv28_wclk_pkg, 0)
COOP_LV(SUBLEVEL_KOOPA1_MAP, coop_lv35_wclk_pkg, 0)
COOP_LV(SUBLEVEL_KOOPA2_MAP, coop_lv37_wclk_pkg, 0)
COOP_LV(SUBLEVEL_KOOPA3_MAP, coop_lv39_wclk_pkg, 0)
#endif
COOP_LV(SUBLEVEL_CLOCK_TOWER, coop_lv27_wclk_ff, 0) /* (G12 l7, w_clock_ff.inc: its mechanisms' fast-forward over a long gap) */
COOP_LV(SUBLEVEL_KOOPA1_BOSS, coop_lv36_b1, 0) /* WP-B1 (w_b1.inc): Bowser's fights */
COOP_LV(SUBLEVEL_KOOPA2_BOSS, coop_lv38_b1, 0)
COOP_LV(SUBLEVEL_KOOPA3_BOSS, coop_lv40_b1, 0)
COOP_LV(SUBLEVEL_CASTLE_2F, coop_lv05_b1, 0) /* (WP-B1, w_b1.inc: the 80-star door, the endless stairs' music and fog, Mario's for every character) */
COOP_LV(SUBLEVEL_MAIN_CASTLE, coop_lv01_b1, 0) /* (WP-B1, w_b1.inc: the ending's flight lines of the animation table retail's again, for the ending's Yoshi) */
COOP_LV(SUBLEVEL_EX_L_MAP, coop_lv46_boo, 0) /* WP-B3 (w_boo.inc): the merry-go-round, the tilting floor */
COOP_LV(SUBLEVEL_EX_LUIGI, coop_lv47_boo, 0) /* WP-B3 (w_boo.inc): King Boo */
COOP_LV(SUBLEVEL_KAIZOKU_IRIE, coop_lv08_wps, 0) /* (WP-S: its chests) */
COOP_LV(SUBLEVEL_KAIZOKU_SHIP, coop_lv09_wps, 0) /* (WP-S: its chest) */
COOP_LV(SUBLEVEL_FIRE_LAND, coop_lv14_wps, 0)    /* (WP-S: its puzzle's reward, its pieces' hold) */
COOP_LV(SUBLEVEL_WATER_LAND, coop_lv18_wps, 0)   /* (WP-S: its manta ray's and its jet's water rings, its chests) */
/* WP-W (coop_world/w_wpw.inc): each level's part of the level's global states (evbits 0: the level's own, resident, s_wr.ev) */
COOP_LV(SUBLEVEL_MAIN_CASTLE, coop_lv01_wpw, 0)    /* the moat drained here too (the basement's save flag) */
COOP_LV(SUBLEVEL_CASTLE_B1, coop_lv04_wpw, 0)      /* the basement's pillars */
COOP_LV(SUBLEVEL_BOMBHEI_MAP, coop_lv06_wpw, 0)    /* its switches */
COOP_LV(SUBLEVEL_KAIZOKU_IRIE, coop_lv08_wpw, 0)   /* its switches */
COOP_LV(SUBLEVEL_KAIZOKU_SHIP, coop_lv09_wpw, 0)   /* the sunken ship's water */
COOP_LV(SUBLEVEL_CAVE, coop_lv13_wpw, 0)           /* its switches */
COOP_LV(SUBLEVEL_DESERT_LAND, coop_lv16_wpw, 0)    /* the pyramid's plates and top, its bit */
COOP_LV(SUBLEVEL_WATER_LAND, coop_lv18_wpw, 0)     /* its switches */
COOP_LV(SUBLEVEL_WATER_CITY, coop_lv21_wpw, 0)     /* WDW's switches and waters */
COOP_LV(SUBLEVEL_TIBI_DEKA_D, coop_lv24_wpw, 0)    /* THI's huge island: its cover and water, the bit */
COOP_LV(SUBLEVEL_TIBI_DEKA_T, coop_lv25_wpw, 0)    /* THI's tiny island: its switch, the cork, the bit */
COOP_LV(SUBLEVEL_CLOCK_TOWER, coop_lv27_wpw, 0)    /* TTC: the band's mechanisms */
COOP_LV(SUBLEVEL_RAINBOW_CRUISE, coop_lv28_wpw, 0) /* its switch */
COOP_LV(SUBLEVEL_HABATAKE, coop_lv31_wpw, 0)       /* the wing cap's switch pressed here too (its save flag) */
COOP_LV(SUBLEVEL_KOOPA1_MAP, coop_lv35_wpw, 0)     /* its switches */
COOP_LV(SUBLEVEL_KOOPA3_MAP, coop_lv39_wpw, 0)     /* its switch */
COOP_LV(SUBLEVEL_PLAYROOM, coop_lv50_wmips, 0) /* (w_mips.inc: the closet, a puppet's touch) */
COOP_LV(SUBLEVEL_BATTAN_KING_MAP, coop_lv07_cannon, 0) /* WP-C: the walls a cannon shot breaks (coop_cannon.cpp) */
COOP_LV(SUBLEVEL_KAIZOKU_IRIE, coop_lv08_fsh, 0) /* WP-C (coop_cannon.cpp): the fish's schools born again as a member comes */
COOP_LV(SUBLEVEL_WATER_LAND, coop_lv18_fsh, 0)   /* (WP-C) */
COOP_LV(SUBLEVEL_TIBI_DEKA_D, coop_lv24_fsh, 0)  /* (WP-C) */
COOP_LV(SUBLEVEL_TIBI_DEKA_T, coop_lv25_fsh, 0)  /* (WP-C) */
COOP_LV(SUBLEVEL_SUISOU, coop_lv30_fsh, 0)       /* (WP-C) */
COOP_LV(SUBLEVEL_CAVE, coop_lv13_snf, 0)         /* WP-C (coop_cannon.cpp): the Snufits, their shots born shared */
COOP_LV(SUBLEVEL_METAL_SWITCH, coop_lv33_snf, 0) /* (WP-C) */
COOP_LV(SUBLEVEL_WATER_LAND, coop_lv18_mnb, 0)    /* WP-C (coop_cannon.cpp): the Skeeters, their decider's heading */
COOP_LV(SUBLEVEL_WATER_CITY, coop_lv21_mnb, 0)    /* (WP-C) */
COOP_LV(SUBLEVEL_MAIN_CASTLE, coop_lv01_btf_pkg, 0)     /* (B, w_btfly.inc; WP-C) the castle grounds' butterflies, the 1-up they give */
COOP_LV(SUBLEVEL_BATTAN_KING_MAP, coop_lv07_btf_pkg, 0) /* (B, w_btfly.inc) the butterflies' draws, the 1-up they give */
COOP_LV(SUBLEVEL_TIBI_DEKA_T, coop_lv25_btf_pkg, 0)    /* (B, w_btfly.inc) the butterflies' draws, the 1-up they give */
COOP_LV(SUBLEVEL_VS_ISLAND, coop_lv43_g7a, 0) /* (G7a, w_g7a_lv.inc: the Sunshine Isles' Lakitus, their Spinies) */
