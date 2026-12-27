/* coop_world/w_dyn.inc's lines (B, CORE-API.md §11.4, lots/b-dyn.md): the children born in play that every
   console shares, resident (a level's own go in its package's table, CoopLvPkg.tab). One line each
   (CoopWorldDyn, coop_world.h); the first line of a profile whose param matches holds. */
static const CoopWorldDyn s_coop_world_dyn[] = {
    /* BoB's water bombs (WATERBOMB 1). Their dropper (WATERBOMB 0, placed, no model) drops one on the player
       nearest it every 5 s, its call site writing in it at once (DEAD): only its decider's runs (HOLD), the
       others get the bomb and the drop's sound on its word; its bursts on a player go by the HIT replayed (its two
       droppers in BoB have their wid: 177, 178. The bombs a player meets on the way to the Chomp are the water
       bomb cannons' (WATERBOMB 3, cannon.cpp): their aim, coop_cannon_seed) */
    {PROFILE_WATERBOMB, COOP_WDF_MAKE | COOP_WDF_DEAD | COOP_WDF_PLACE | COOP_WDF_HOLD, 30, 0, 0, 0, 0xf, 1,
     PROFILE_WATERBOMB, 0, NCS_SE_SCT_WAT_FALL, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
