/* coop_world/w_dyn.inc's lines (B, CORE-API.md §11.4, lots/b-dyn.md): the children born in play that every
   console shares, resident (a level's own go in its package's table, CoopLvPkg.tab). One line each
   (CoopWorldDyn, coop_world.h); the first line of a profile whose param matches holds. */
/* (B 28/12) a flaming Chomp's fire: the copy made with no rotation (its m_angle 0) heads where its chase's first
   step puts its course back from (m_prev_angle.y = m_angle.y), so its PLACE's course goes in m_angle too (as G7a's
   fireball, w_g7a_lv.inc). Its maker's own: its spawn gave both the same */
static void coop_wdyn_krpa_born(dActor_c *a, dActor_c *, int) { a->m_angle.y = a->m_prev_angle.y; }
/* (B 28/12) a Mr. Blizzard's snowball: the copy its maker's here holds and throws, as its own spawn did (its id, ours
   gave 0). Its maker's own: its spawn set it */
static void coop_wdyn_snwb_born(dActor_c *a, dActor_c *parent, int made) {
    if (made && parent != 0)
        ((daSnowman_c *)parent)->m_snowball_id = a->unique_id;
}
/* (B 29/12, x1) a Bob-omb's copy blind from its birth: its fuse its decider's alone (G5's coop_wh_take_pos sets its eyes
   at each snapshot, lit or not). Till its first came, init_resources' 45 degrees let it see our player, light and run at
   him there alone, then go off alone at its decider's unlit snapshot (BoB 1 2J, BOT-NAV on l67: its blast at Luigi's
   alone, 0.93 s). Its maker's own sees: its spawn's chase lit it there */
static void coop_wdyn_bmb_born(dActor_c *a, dActor_c *, int made) {
    if (made)
        ((daBmb_c *)a)->m_notice_angle = 0;
}
static void coop_wdyn_item_born(dActor_c *a, dActor_c *p, int made); /* (WP-K 29/12, x136's point 3: coop_world.cpp) a
    retold item, made by a newcomer alone */
static const CoopWorldDyn s_coop_world_dyn[] = {
    /* BoB's water bombs (WATERBOMB 1). Their dropper (WATERBOMB 0, placed, no model) drops one on the player
       nearest it every 5 s, its call site writing in it at once (DEAD): only its decider's runs (HOLD), the
       others get the bomb and the drop's sound on its word; its bursts on a player go by the HIT replayed (its two
       droppers in BoB have their wid: 177, 178. The bombs a player meets on the way to the Chomp are the water
       bomb cannons' (WATERBOMB 3, cannon.cpp): their aim, coop_cannon_seed) */
    {PROFILE_WATERBOMB, COOP_WDF_MAKE | COOP_WDF_DEAD | COOP_WDF_PLACE | COOP_WDF_HOLD, 30, 0, 0, 0, 0xf, 1,
     PROFILE_WATERBOMB, 0, NCS_SE_SCT_WAT_FALL, 0},
    /* (WP-K, SYNC-COINS, 27/12) the yellow and blue coins born in play (a foe's, a box's, a block's: spawn_coins, a
       Piranha Plant's, a Pokey's, a Koopa's...): made by their launcher's decider, or the level's authority for a
       launcher each console has its own (AUTH: Bowser's flames, bowser_fire.cpp:338); the others' launcher makes
       none (ONE: every call site tests its spawn), their copy at its place, its flight by its class's snapshots
       (classes.inc, the common position one), its take by coop_world_take (mods/coin.cpp). Never
       one paid to a player (param 8, give_player_coins: it follows m_follow_target, written after its spawn): its copy
       had no player to follow, a data abort at its first update (#66, #68) */
    {PROFILE_COIN, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE | COOP_WDF_AUTH, 0, 0, coop_wdyn_item_born, 0, 8, 0, 0, 0, 0, 0},
    {PROFILE_BLUE_COIN, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE | COOP_WDF_AUTH, 0, 0, coop_wdyn_item_born, 0, 8, 0, 0, 0, 0, 0},
    /* (B 28/12, G7a's, the user's d8) the 1-ups born in play, param 0: a Monty Moles' group's (monty_mole.cpp:411,
       knock_underground: each console's count at 7 at the same hit, each its own 1-up, the one a player took still
       on the others), a '?' block's (question_block.cpp:794), an item tag's (block_item_tag.cpp:94), a butterfly's
       (butterfly.cpp:152: w_btfly.inc's level line after this one). Made by their maker's decider, the authority for
       a maker each console has its own (none of these call sites reads its spawn: ONE), their copy at its place;
       its take one player's (mods/extra_life_mushroom.cpp's coop_world_take): gone for all, the life the taker's */
    {PROFILE_ONEUPKINOKO, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE | COOP_WDF_AUTH, 0, 0, coop_wdyn_item_born, 0, 0xffff, 0, 0, 0, 0, 0},
    /* (WP-K, 27/12, DESYNC.md's BitS cap row) the cap a fire lets go for a Yoshi (type 0xb: Bowser's flames,
       KPA_FIRE_CAP_TYPE, bowser_fire.cpp; a Fire Piranha's fireballs, FPKN_CAP_SPAWN_KIND): the level's
       authority's (its fire a cap or a coin by its own closest player), a copy at its place on the others; its
       take is w_cap.inc's (coop_wcap_race, the TAKEN event: the taker's puppet puts it on) */
    {PROFILE_OBJ_MARIO_CAP, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE | COOP_WDF_AUTH, 0, 0, coop_wdyn_item_born, 0, 0xff, 0x0b, 0, 0, 0, 0},
    /* (WP-S 28/12, the coordinator, BOT-S6's g5mips on l50: the key at its catcher's alone, 11.8 s) a rabbit's key: made
       by its rabbit's decider, its catcher's console (w_mips.inc: the rabbit claimed at its catch), its flight and its
       taker's hands there; the others' copy at its place, held (HOLD, any param: no update where not decided, so no
       flight, no taking, no reward, talk or jingle there; drawn still, coop_sync_render_flags), its place its catcher's
       snapshots (classes.inc), gone 2 frames after its DESPAWN (its taker's talk over) */
    {PROFILE_OBJ_MIP_KEY, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE | COOP_WDF_HOLD, 2, 0, 0, 0, 0, 0, PROFILE_OBJ_MIP_KEY, 0, 0, 0},
    /* (B, 28/12, DESYNC.md's s67 row, BOT-S6) the Bob-omb an ENEMY_CREATE drops as its switch's Event bit rises
       (param 4, enemy_trigger_switch.cpp, the Secret of the Fort's walkway): each console's dropped its own. Now
       its decider's alone (a placed one, its did: the nearest player's console, classes.inc), the others' spawn
       gives 0 (ONE: its call site tests it before chase_closest_player), their copy at its place; its walk and its
       fuse by its class (G5's BOMBHEI line, coop_wh_bmb_want), its grab by G5's token. A block's prize Bob-omb too
       (param 4 as well, question_block.cpp's spawn_prize_bob_omb: a cap block with its cap lost, prize 7): its
       maker the block, the authority's, as its coins; its call site tests 0 before its chase and its fuse (G7b) */
    {PROFILE_BOMBHEI, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE, 0, 0, coop_wdyn_bmb_born, 0, 0xffff, 4, 0, 0, 0, 0},
    /* (B 28/12, the coordinator 12:26) a flaming Chomp's fire (param 0, flame_chomp.cpp's execute_spit; 29 Chomps:
       SSL, DDD, WDW, THI, TTC, RR, the moat's cave, BitFS, BitS): each console's Chomp spat its own, each fire chased
       its own console's closest player, two fires on screen and the burn in one. Now its Chomp's decider's alone
       (classes.inc), the others' spawn gives 0 (ONE: its result unused), their copy at its place and course; its
       chase each console's (no snapshot: its 105 frames end it everywhere alike), its burn our player's own, its
       swallow WP-Y's MOUTH. Its spit's sound comes from each console's own Chomp (sfx 0) */
    {PROFILE_KERONPA_FIRE, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE, 0, 0, coop_wdyn_krpa_born, 0, 0xffff, 0, 0, 0, 0, 0},
    /* (B 28/12, the coordinator 12:26) a Mr. Blizzard's snowball (param 0, mr_blizzard.cpp's state_spawn_snowball_enter;
       CCM, SL, Chief Chilly's course): each console's Mr. Blizzard made its own, held it and threw it at its own
       closest player. Now its decider's alone (CCM's: WP-L's class, the nearest player's; SL's and Chief Chilly's
       course: the authority's), the others' spawn gives 0 (ONE: its site tests it), their copy at its place, held
       and thrown by their own Mr. Blizzard (its born: its m_snowball_id), at its own throw frame. Its burst and its
       hurt each console's own */
    {PROFILE_SNOWBALL, COOP_WDF_MAKE | COOP_WDF_ONE, 0, 0, coop_wdyn_snwb_born, 0, 0xffff, 0, 0, 0, 0, 0},
    /* (WP-S 28/12, the coordinator: WP-H's st2, Sunshine Isles in 2P on l55lean, the silver star a hit made it drop
       at its taker's alone, 84.7 s) the silver star our player's hurt drops (daPly_c::drop_star, its param's bit 8:
       STAR_DROP_SILVER_SPAWN_PARAM there; the others' silver stars 0x10, a block's 0x10-0x1f): ours (OURS: our
       player's own, its hurter's code running under water), the others' copy at its place and course. Its bounces
       its own code's there, its place its class's snapshots (classes.inc: the common position one), its take
       coop_world_take's (mods/coin.cpp's coop_star_collect), a copy taken elsewhere gone by its TAKEN (w_star.inc).
       Past its DESPAWN (taken here: its maker's gone by our TAKEN) a copy here lives 254 frames: ours taking it
       ends by its own code, our count at its give 1-2 s on (state_collect_talk). Its fall in a pit: back on a free
       marker, the copy's its own (its born, w_star.inc), then on its maker's by its maker's snapshots */
    {PROFILE_SILVER_STAR, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE | COOP_WDF_OURS, 255, 0, coop_wps_sdrop_born, 0,
     0x100, 0x100, 0, 0, 0, 0},
    /* (WP-S 29/12, x73: BOT-NAV's bob3 2J on l66, the west plateau Goomba's silver star 1098 apart for 11.2 s, both
       moving) a silver star that bounces off on its own (param 0x10: a Goomba's pay_out_reward, Klepto's drop, an
       egg's): each console's own bounced its own way (on_bounce_land: away from its closest player). Its maker's
       decider's (a Goomba's: its decider's, as its death); the others' born dead (DEAD: their call sites write in it,
       a Goomba's jingle and marker there as retail's), their copy at its place and course, its place its class's
       snapshots, as the hurt's above; a free marker of its own (coop_wps_sbounce_born) */
    {PROFILE_SILVER_STAR, COOP_WDF_MAKE | COOP_WDF_DEAD | COOP_WDF_PLACE, 255, 0, coop_wps_sbounce_born, 0, 0xffff, 0x10,
     0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
