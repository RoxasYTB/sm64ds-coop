/* coop_world's level packages' parts (B 28/12, the coordinator 12:26 and 12:57, G7a's OK 12:56): the Monty Moles'
   rocks (CHORO_ROCK, monty_mole.cpp), in their two levels: HMC's (WP-W's package, coop_lv13_wpw: its tab, here) and
   TTM's (G7a's, coop_lv22_g7a: its table, w_g7a_lv.inc). A mole up throws one (update_throw_rock, :176-184: param 0,
   30 a frame along its heading plus 5.6 degrees, up by its nearest player's distance, 600 at most); one that lands
   breaks in two (:578-599: param 1, each its own way by g_actor_rng, 15 a frame, 5 up) and goes. Each console's mole
   threw its own (a copy throws on its decider's word, G7a's coop_g7a_mole_do, a latency on) and broke it its own way.
   Now the mole's decider's alone, the others' born dead (DEAD: both call sites write in theirs), their copy at its
   place, its way (PLACE), its speeds below; a shard its big rock's decider's alone too. No class: their flight is
   their own code's on each console, as their decider's, and their hit on a player each console's own player's (a
   puppet takes none). In each level's overlay: nothing const */
extern daPly_c *g_closest_player_cache; /* (closest_player's answer, this actor) */
/* the copy (made 1), spawned with no angle: its speeds as its call site gave the first one */
#define COOP_ROCK_PKG(nn)                                                                                              \
    static void coop_lv##nn##_rock_born(dActor_c *a, dActor_c *parent, int made) {                                    \
        s32 d = FX32_CONST(600);                                                                                        \
        if (!made)                                                                                                      \
            return;                                                                                                     \
        if (a->create_param & 1) { /* (a shard: half its big rock's 30) */                                              \
            a->m_horz_speed = FX32_CONST(15);                                                                           \
            a->m_speed.y = FX32_CONST(5);                                                                               \
            return;                                                                                                     \
        }                                                                                                               \
        a->m_angle.y = a->m_prev_angle.y; /* (its model's turn: its way) */                                             \
        g_closest_player_cache = 0;       /* (the mole's nearest player, fresh: here, the copy of its own mole) */      \
        if (parent != 0 && (d = parent->dist_to_c_player()) > FX32_CONST(600))                                         \
            d = FX32_CONST(600);                                                                                        \
        a->m_horz_speed = FX32_CONST(30);                                                                               \
        a->m_speed.y = (d << 2) / 100 + 0x4000; /* (CHOROPU_ROCK_RANGE_DIV, CHOROPU_ROCK_LIFT) */                       \
    }
/* any param: a rock, a shard */
#define COOP_ROCK_LINE(nn)                                                                                             \
    {PROFILE_CHORO_ROCK, COOP_WDF_MAKE | COOP_WDF_DEAD | COOP_WDF_PLACE, 0, 0, coop_lv##nn##_rock_born, 0, 0, 0, 0, 0, 0, 0}

/* ======== 13 HMC: WP-W's package (w_wpw.inc), its table ======== */
#pragma section coop_lv13 begin
COOP_ROCK_PKG(13)
static CoopWorldDyn s_lv13_rock_dyn[] = {COOP_ROCK_LINE(13), {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
static CoopLvTab s_lv13_rock_tab = {s_lv13_rock_dyn};
#pragma section coop_lv13 end

/* ======== 22 TTM: G7a's package (w_g7a_lv.inc), a line in its table ======== */
#pragma section coop_lv22 begin
COOP_ROCK_PKG(22)
#pragma section coop_lv22 end
