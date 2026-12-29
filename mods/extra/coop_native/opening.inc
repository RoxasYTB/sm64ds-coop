/* coop_native.cpp's part: the cutscenes' own players, and the opening of a new file
   (coop_intro_due, session.inc) with every player's Yoshi asleep on the castle roof.
   Included by coop_native.cpp in its place (one translation unit: not built alone). */
/* A cutscene's own player (CutsceneScript::spawn_script_player: Mario, Luigi
   and Wario of the opening, the ending's): its player number is a slot of the
   session's, it is no one's puppet, and what happens to it happens here (a
   stomp's bounce: coop_player_bounce). */
#define COOP_SCRIPT_PLAYERS 4 /* cutscene_script.cpp CS_NUM_SCRIPT_PLAYERS */
extern "C" u32 g_kuppa_script_player_i_ds[COOP_SCRIPT_PLAYERS];
extern "C" int coop_script_player(const daPly_c *p) { /* (mods/wireless_session.cpp too) */
    int i;
    for (i = 0; i < COOP_SCRIPT_PLAYERS; i++)
        if (g_kuppa_script_player_i_ds[i] == p->unique_id) /* (no actor's is 0) */
            return 1;
    return 0;
}
/* daPly_c::render draws a player of another number (m_player_no != 0) only while
   that number's console is in this level (coop_cannon_peer_gate): right for the
   session's players, not for a cutscene's, which retail always draws (the
   opening's Luigi and Wario, numbers 2 and 3, were not drawn in a 2-player
   session). Such a player is drawn as player 0 is: its number only gates that
   and picks a Yoshi's colours. The ending's cake has a Yoshi of the script
   where ours is not Yoshi: in a session its colours are set each frame there
   (coop_world's w_b1.inc, the castle grounds' package: coop_b1_cake_yoshi). */
/* The opening's first part (Peach's letter, Lakitu's flight, the pipes:
   s_cutscene_intro_peach_letter to s_cutscene_intro_peach_mario_appears) puts our
   Yoshi asleep on the castle roof on its frame 0 (set_pose_from_record), where its
   last shot finds it. Each console plays the opening alone, so the other players'
   Yoshis are not there: here every player of the session sleeps there, drawing
   only (no actor, no player of the session): our own player's models drawn once
   per player, in the same sleep, each at its place and in its colours. The places
   are one row along our Yoshi's side, centred on the game's spot, in aid order
   (the same row on every console), on the roof's floor there. They go with the
   fade that ends that part (the level loads again), and every player wakes on
   the ground (coop_spread_step). Each has the game's shadow under it, and the
   game's spot none (coop_roof_shadows, shadows_fx.inc). */
#include "engine/collision/terrain_query_ground.h"
extern u8 s_cutscene_intro_peach_letter[];
extern u8 s_cutscene_intro_peach_fly_to_pipe[];
extern u8 s_cutscene_intro_peach_mario_appears[];
extern u8 *g_running_kuppa_script;
#define COOP_ROOF_SPACING 100 /* units between two sleepers */
#define COOP_ROOF_PROBE 150   /* the floor probe starts that far above the game's spot */
#define COOP_YOSHI_PALETTE_STEP 2 /* m_vs_yoshi_material_param per colour (daPly_c::render) */
#define COOP_ACTOR_RENDER_SLOT 9 /* an actor's render() in its vtable */
typedef s32 (*CoopRenderFn)(daPly_c *);
extern "C" s32 _ZN7daPly_c6renderEv(daPly_c *); /* daPly_c::render */
static int coop_opening_on_roof(void) {
    const u8 *s = g_running_kuppa_script;
    return s == s_cutscene_intro_peach_letter || s == s_cutscene_intro_peach_fly_to_pipe ||
           s == s_cutscene_intro_peach_mario_appears;
}
/* a sleeper: us, or a player in the level with us (not a guest that joins:
   it waits in its lobby until the opening is over, coop_save.cpp) */
static int coop_opening_sleeper(const CoopRuntime *rt, int aid, int me) {
    return aid == me || ((rt->connectedMask & (1u << aid)) && (rt->peers[aid].flags & COOP_FLAG_IN_STAGE));
}
/* our Yoshi asleep on the roof in a session (0 when not) */
static daPly_c *coop_roof_yoshi(void) {
    const CoopRuntime *rt = COOP_RT;
    daPly_c *p = g_players[0];
    if (p == 0 || rt == 0 || !rt->active || !coop_intro_due() || !coop_opening_on_roof() ||
        (p->create_param & PLAYER_PARAM_CHAR_MASK) != PLAYER_CHAR_YOSHI)
        return 0;
    return p;
}
static int coop_roof_sleepers(int me) {
    int aid, n;
    for (aid = 0, n = 0; aid < COOP_MAX_PLAYERS; aid++)
        n += coop_opening_sleeper(COOP_RT, aid, me);
    return n;
}
/* the rank-th of n sleepers' place: along our Yoshi's side (its angle +90),
   centred on its spot, on the roof's floor there */
static void coop_roof_place(const daPly_c *p, const FxVec3 *home, int rank, int n, FxVec3 *at) {
    dBgCh_Gnd ground;
    u16 side = (u16)((u16)p->m_angle.y + DEG(90));
    s32 d = (2 * rank - (n - 1)) * FX32_CONST(COOP_ROOF_SPACING) / 2; /* (from the row's middle) */
    at->x = home->x + FX_MUL(FX_SinIdx(side >> 4), d);
    at->z = home->z + FX_MUL(FX_CosIdx(side >> 4), d);
    at->y = home->y + FX32_CONST(COOP_ROOF_PROBE);
    ground.set_obj_and_pos(*at, 0);
    at->y = ground.detect_clsn() ? ground.clsn_y : home->y;
}
static s32 coop_player_render(daPly_c *p) {
    const CoopRuntime *rt = COOP_RT;
    FxVec3 home;
    s32 colour;
    int aid, me, n, rank;
    s32 r = 1;
    if (p->m_player_no != 0 && coop_script_player(p)) {
        u8 no = p->m_player_no;
        p->m_player_no = 0;
        r = _ZN7daPly_c6renderEv(p);
        p->m_player_no = no;
        return r;
    }
    if (p != coop_roof_yoshi())
        return _ZN7daPly_c6renderEv(p);
    me = coop_get_local_aid() & (COOP_MAX_PLAYERS - 1);
    n = coop_roof_sleepers(me);
    home = p->m_pos;
    colour = p->m_vs_yoshi_material_param;
    for (aid = 0, rank = 0; aid < COOP_MAX_PLAYERS; aid++) {
        FxVec3 at;
        if (!coop_opening_sleeper(rt, aid, me))
            continue;
        coop_roof_place(p, &home, rank++, n, &at);
        p->m_pos = at;
        p->m_vs_yoshi_material_param = colour + (aid - me) * COOP_YOSHI_PALETTE_STEP; /* (render adds our aid's) */
        p->update_player_matrices();
        r = _ZN7daPly_c6renderEv(p);
    }
    p->m_pos = home;
    p->m_vs_yoshi_material_param = colour;
    p->update_player_matrices();
    return r;
}
/* The credits have Mario for every player, as retail's (its last star's taker always is: the endless stairs let no one else
   through): ours from the castle's end until the farewell, which has ours again. With another in his place each scene's Mario
   was one the script made, and what is there only near a player was not there for him: he fell through the top of Whomp's
   Fortress's tower and below Rainbow Ride's ship (issue #63: his death took this console out of its credits), our own stood
   at each level's entrance, and a Goomba wore Mario's cap in Tick Tock Clock (BOT-S6's x145, x188). Said by the file at a
   level's change, for its player's making (load_entrance_objects), and by nothing else: a save, or another console's list of
   who plays whom (coop_entry_frame), still has ours */
extern s8 g_next_sublevel;
extern u8 g_player_characters[];
static u8 s_own_char; /* ours */
static void coop_credits_mario(void) {
    u8 *c = &g_save_block.file.m_character;
    if (g_game_mode != GAME_MODE_CASTLE_FALL)
        s_own_char = *c;
    *c = s_own_char;
    if (g_game_mode == GAME_MODE_CASTLE_FALL && g_next_sublevel >= 0)
        *c = g_player_characters[0] = g_next_sublevel == SUBLEVEL_MAIN_CASTLE ? s_own_char : PLAYER_CHAR_MARIO;
}
/* each frame (coop_native_frame): daPly_c's vtable (ov002 .data, reloaded with it), or a package's copy of it. Only while
   that is what g_players[0] has: our player destroyed (the ending's cake, a level left) it is still there, in memory given
   back, with another actor's vtable or none. Its render kept from there for the players' (daPly_c::render is called by its
   name now), this console drew no player any more, its own included, until it was turned off (BOT-S6's x145: the credits
   and the farewell without the heroes, on three consoles out of four) */
static void coop_player_render_hook(void) {
    CoopRenderFn *vt;
    if (g_players[0] == 0)
        return;
    vt = *(CoopRenderFn **)(void *)g_players[0];
    if ((u32)vt >> 22 == 8 /* (in the 4 MB we may read) */ && vt[COOP_ACTOR_RENDER_SLOT] == _ZN7daPly_c6renderEv)
        vt[COOP_ACTOR_RENDER_SLOT] = coop_player_render;
}
