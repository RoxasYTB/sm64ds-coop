/* coop_native.cpp's part: Lakitu, the per-actor reads, the key rabbit, water, Yoshi's mouth, the puppet. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- the castle grounds' Lakitu (issue #11) ----
   C_JUGEM variant 1 is each console's own (out of the fingerprint and the
   transfer: coop_spawn_level_view, coop_transfer_make_ok): the locked main door's message
   sets "Lakitu, come" (event_flags 0x10000) on the reader's console only
   (coop_flags_mask). Retail binds the rest to closest_player(): state_hidden
   freezes the nearest player once it is past the bridge, StateFlyToPlayer
   flies to whoever is nearest then and talks to it. With another player
   nearer, the door's reader got no message while Lakitu hovered talking to
   the other's copy (its box never opens on a copy), or the frozen reader
   stayed frozen for good when the other stepped onto the bridge as Lakitu
   came down. Here its nearest player is this console's own, always. */
#include "game/actors/npc/camera_lakitu.h"
static void coop_jugem_pre(dActor_c *a) {
    if (((daC_Jugem_c *)a)->m_variant == 1 && g_players[0] != 0)
        g_closest_player_cache = g_players[0];
}
/* ---- a wing feather (G5 29/12, x83, with WP-K's w_cap.inc) ----
   Mario's alone (question_block.cpp: a power flower for the others). Retail's behavior puffs it when its closest
   player is not Mario and ends it at any player's touch: in a session another player nearer than Mario puffed it,
   and a touch by one who is not Mario, or by another's copy, ended it here. From coop_world_dyn_hold (own, in a
   session only: alone and in VS, retail's): its closest player ours if Mario, else another's Mario here, else
   ours (its puff, as alone); a touch kept only if our Mario's (another's: on its own console, its GONE here) */
#include "game/actors/item/wing_feather.h"
extern "C" void coop_feather_pre(dActor_c *a) {
    daPly_c *m = g_players[0];
    u32 keep = 0;
    int s;
    if (m == 0 || g_game_mode == GAME_MODE_VS)
        return;
    if (m->create_param == PLAYER_CHAR_MARIO)
        keep = m->unique_id;
    else
        for (s = 1; s < COOP_MAX_PLAYERS; s++) /* (a copy: its console's player in this level) */
            if (g_players[s] != 0 && g_players[s]->create_param == PLAYER_CHAR_MARIO)
                m = g_players[s];
    g_closest_player_cache = m;
    if (((daFeather_c *)a)->md_cc_ac_c.other_owner != keep)
        ((daFeather_c *)a)->md_cc_ac_c.other_owner = 0;
}
/* ---- Dire, Dire Docks' whirlpool (issue #31) ----
   daWater_Tatumaki_c's drag reads closest_player() every frame (whoever is
   nearest is dragged) and calls kill_player() at the bottom: this console's
   own player dies, whoever was dragged, so every console lost its player to
   the one the whirlpool caught. Here the drag keeps the player it caught
   first (its unique_id in m_unused_word, which init_state_drag clears), and
   only that player's own console has it die (its copies: m_player_killed,
   as if done). Retail's drag never ends (its catch dies, the level loads
   again): here, once another console's catch has left the level, it spins
   again, free to catch ours.
   No lockstep (SYNC-FX, l67): ours only. Its spin draws in and catches our
   player alone, its drag drags and kills ours alone; another's copy is where
   its truth is, dragged on its owner's console by that console's whirlpool.
   Before, here, a copy nearer than ours was drawn in, caught and dragged on
   this console's own course (where its owner was not), and ours, in reach,
   was left alone. A drag whose catch is not ours (a state come from another
   console): it spins again. */
#include "game/actors/object/whirlpool.h"
extern daWater_Tatumaki_c::MachineState s_drag_state, s_spin_state;
#if COOP_NOLS
/* (SYNC-FX 29/12, l69) ours alone: in DDD's overlay now, its package's fx (coop_world/w_fx_lv.inc, COOP_LVFX_WHIRL),
   as the jet stream's (COOP_LVFX_JET, x70) */
#else
extern "C++" s8 g_current_area_id;
#define COOP_WHIRL_NOBODY 1 /* m_unused_word: a drag that caught nobody (0: not looked yet) */
static void coop_whirlpool_pre(dActor_c *a) {
    daWater_Tatumaki_c *w = (daWater_Tatumaki_c *)a;
    daPly_c *p;
    if (w->m_state != &s_drag_state || g_players[0] == 0)
        return;
    if (w->m_unused_word == 0) {
        p = w->closest_player();
        w->m_unused_word = p != 0 ? (s32)p->unique_id : COOP_WHIRL_NOBODY;
    }
    p = (daPly_c *)dActor_c::find_with_id((u32)w->m_unused_word);
    if (p != g_players[0] && (p == 0 || !coop_is_peer_in_stage(p->m_player_no, (u8)g_current_sublevel, g_current_area_id))) {
        w->m_player_killed = 0;
        w->m_unused_word = 0;
        w->set_state(&s_spin_state);
        return;
    }
    g_closest_player_cache = p; /* (the drag's closest_player) */
    if (p != g_players[0])
        w->m_player_killed = 1;
}
#endif
/* Actor IDs with a case of their own in coop_sync_cull: the cap 0x10d, Whomps
   0xa4/0xa5, the chomp 0xdb, MIP 0xbb, the star 0xb2, players 0xbf, the
   closet 0xb6, MIP's key 0xe5, the race NPCs 0xbc/0x103, the bosses
   (coop_is_boss), the door 0x161, the star gate 0x162, the door key 0x11a
   (coop_with_other), the talkers 0xb5/0xb7/0xb8/0xb9/0xbd (coop_talk_npc), the
   cannon 0xcf (coop_cannon_pre), Lakitu 0xeb (coop_jugem_pre), the jet stream
   0xf5 (no lockstep) and the whirlpool 0xf6 (coop_whirlpool_pre; no lockstep: their levels' packages, w_fx_lv.inc),
   the flower 0x132 (coop_flower_gate, FIXES.md
   FLOWER), the star switch 0x0c (coop_star_switch_pre), the wing feather 0x159
   (coop_feather_pre, from coop_world_dyn_hold). Every other actor
   skips those tests at one lookup; their code is out of ITCM. */
static const u32 s_sync_own[12] = {1u << PROFILE_STAR_SWITCH, 0, 0, 0, 0, 3152281648u, 135692288u | 1u << (PROFILE_KURIBO & 31), 2080u | 1u << (PROFILE_WATER_TATUMAKI & 31) | (u32)COOP_NOLS << (PROFILE_WATER_HAKIDASI & 31),
                               75505672u, 1u << (PROFILE_POWER_UP_ITEM & 31), 1u << (PROFILE_FEATHER & 31), 6u};
static void coop_hot_own(void) { /* (out of ITCM: once) */
    int i;
    for (i = 0; i < 12; i++)
        COOP_HOT.own[i] = s_sync_own[i];
#if COOP_NOLS
    /* WP-T's NPCs past 189 (coop_talk_npc): PENGUIN_MOTHER, BIG_SNOWMAN_HEAD, BIG_SNOWMAN_BODY */
    COOP_HOT.own[PROFILE_PENGUIN_MOTHER >> 5] |= 1u << (PROFILE_PENGUIN_MOTHER & 31);
    COOP_HOT.own[PROFILE_BIG_SNOWMAN_HEAD >> 5] |= 1u << (PROFILE_BIG_SNOWMAN_HEAD & 31);
    COOP_HOT.own[PROFILE_BIG_SNOWMAN_BODY >> 5] |= 1u << (PROFILE_BIG_SNOWMAN_BODY & 31);
    coop_world_dyn_hold_mask(COOP_HOT.own); /* (the launchers another console may decide: coop_world/w_dyn.inc) */
#endif
    COOP_HOT.ownOk = 1;
}
static void coop_sync_pre(dActor_c *a);
static int coop_sync_own_run(dActor_c *a);
static void coop_star_switch_pre(dActor_c *a);
static void coop_star_save_other(daStar_c *s);
static int coop_mips_pre(dActor_c *a);
struct daMip_c;
static u32 coop_other_camera(dActor_c *a);
static int coop_other_far(dActor_c *a);
static s32 coop_near_d(dActor_c *a);
static int coop_sync_own_end(dActor_c *a, int boss);
static void coop_fx_hide(dActor_c *a, int boss);
static void coop_room_water_frame(void);
#ifndef COOP_DTH4
#define COOP_DTH4 10 /* 3-4 players: the drawing's reach, in 16ths of retail's (16: retail's) */
#endif
#ifndef COOP_LTH4
#define COOP_LTH4 10 /* 3-4 players: the logic view's reach, in 16ths of retail's (16: retail's) */
#endif
/* The per-actor reads' values for the frame about to run (F + 1), taken
   once at the end of its step (coop_sync_step), the same on every console:
   - reach: the logic's view (and the drawing's, never farther: nothing drawn
     stands still) in 16ths of retail's, from the session's player count
     (the plan's members, s_sync.nm: not g_players[], a hidden puppet on some);
   - areas: is_area_showing of the eight areas (the drawing only: a door that
     shows a room during the frame is seen from the next one, as retail's
     actors ahead of it in the list see it);
   - pp[]: the session's players' positions (coop_coin_mag's near test). */
static void coop_hot_frame(s32 F) {
    int i, n = 0;
#if COOP_LOG
    COOP_HOT.ab = (u8)(g_coop_perf_ab >> 12);
#endif
#if COOP_OPT_REACH
    if (COOP_AB_OFF(4096))
        COOP_HOT.reach = (u8)(s_four && s_sync.nm >= 2 ? COOP_LTH4 : 16); /* (v1.3's) */
    else
        COOP_HOT.reach = (u8)(s_sync.nm >= 2 ? COOP_REACH4 : s_sync.nm == 1 ? COOP_REACH2 : 16);
#endif
#if COOP_OPT_AREA_SNAP
    {
        u32 m = 0;
        for (i = 0; i < 8; i++)
            if (is_area_showing(i))
                m |= 1u << i;
        COOP_HOT.areas = (u8)m;
    }
#endif
#if COOP_OPT_COIN_SNAP
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        const daPly_c *p = coop_session_player(i);
        if (p != 0) {
            COOP_HOT.pp[n][0] = p->m_pos.x;
            COOP_HOT.pp[n][1] = p->m_pos.y;
            COOP_HOT.pp[n][2] = p->m_pos.z;
            n++;
        }
    }
    COOP_HOT.ppN = (u8)n;
#endif
    (void)n;
    (void)i;
    coop_room_water_frame();
    COOP_HOT.hotF = F + 1;
}
/* An actor with a death id (or a spawned school fish: each console's own,
   out of the fingerprint (coop_spawn_own_view)) draws from a stream of its own
   during its update, seeded by its id and the frame, off the shared one
   (put back by COOP_RNG_BACK at the next actor). */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
static void coop_sync_rng(const dActor_c *a) {
    u32 h = (u32)COOP_HOT.F * COOP_HASH_GOLDEN ^ (a->m_death_table_id >= 0 ? (u32)(u16)a->m_death_table_id : a->unique_id) * COOP_HASH_MIX1 ^ a->actor_id_value;
    h ^= h >> 16;
    h *= COOP_HASH_LOWBIAS1;
    h ^= h >> 15;
    h *= COOP_HASH_LOWBIAS2;
    s_rng_keep = g_actor_rng;
    s_rng_own = 1;
    g_actor_rng = (s32)(h ^ h >> 16);
}
#define COOP_AB_CAP_FIX 0x10000 /* g_coop_perf_ab (the lab's): this one off */
#pragma section ITCM end
extern "C" void coop_water_height_in(dActor_c *a); /* (each player's water height, below) */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
extern "C" int coop_sync_cull(dActor_c *a) {
    u32 cam = 0, logic = 0, id = a->actor_id_value;
    s32 thresh, lth, far, d, me = S32_MAX;
    int own, boss = 0;
#if COOP_OPT_REACH
    int reach;
#endif
#if COOP_OPT_RNG_LATE
    int rk;
#endif
    g_closest_player_cache = 0; /* (before_behavior's: closest_player's answer, fresh) */
    if (COOP_ACTOR_CINE(a) | g_coop_cine_ctx)
        coop_cine_in(a); /* (WP-S: another player's cinematic, cine.inc) */
    if (!COOP_HOT.ownOk)
        coop_hot_own();
    own = id < 384 && (COOP_HOT.own[id >> 5] >> (id & 31) & 1);
#if COOP_PERF
    s_actors_t_0 = OS_GetTickLo();
    s_actors_current = a;
#endif
    coop_answer_restore();
    COOP_RNG_BACK();
    if (s_star_puppet != 0 && a->unique_id == s_star_puppet)
        return coop_star_puppet((daStar_c *)a);
    if (own)
        coop_sync_pre(a); /* the cap, Whomps, the chomp */
    if (id == PROFILE_PLAYER || id == PROFILE_CAMERA || COOP_HOT.water != 0) /* a player, the camera: its own water height; any actor of a room with its own water (coop_water_height_in) */
        coop_water_height_in(a);
    if (!coop_native_running()) {
        s_sync_current = a; /* (once stopped too: coop_death_stays) */
#if COOP_NOLS
        /* a door still showing another one's swing as the session stopped (its player gone, ours
           alone here): on to shut, ours (coop_door_step, doors_nols.inc), not the retail's swing,
           which would end it on our player (the camera behind ours, its rooms); held by our pause
           as the retail's gate holds it */
        if (id == PROFILE_DOOR && ((daDoor_c *)a)->pad_146[0] != 0 && !g_game_paused && coop_door_step(a) == 2)
            return 2;
#endif
        return 0;
    }
#if COOP_OPT_RNG_LATE
    /* (its own seed only once it runs: an actor the logic's view stops
       below draws nothing; one of ours, or a cap to fix, takes it here) */
    rk = (a->m_death_table_id >= 0 && id != PROFILE_PLAYER) || (id == PROFILE_FISH && a->m_death_table_id < 0);
    if (rk && (own || s_cap_fix != 0 || COOP_AB_OFF(COOP_AB_CAP_FIX))) {
        coop_sync_rng(a);
        rk = 0;
    }
#else
    if ((a->m_death_table_id >= 0 && a->actor_id_value != PROFILE_PLAYER) || (a->actor_id_value == PROFILE_FISH && a->m_death_table_id < 0))
        coop_sync_rng(a);
#endif
    if (s_cap_fix != 0)
        coop_cap_fix(a);
    s_sync_current = a;
    if (own && coop_sync_own_run(a))
        return 2;
    thresh = lth = a->m_clip_distance; /* (the logic's: the same on both consoles) */
    far = a->m_far_distance;
#if COOP_OPT_REACH
    if (own)
        boss = coop_is_boss(id); /* (a boss keeps retail's reach, as players: its fight never stops) */
    reach = (u32)COOP_HOT.reach - 1 < 15u && id != PROFILE_PLAYER && !boss; /* (0 before the first step, 16: retail's) */
    if (reach) { /* the session's reach (coop_hot_frame): the logic's view nearer, players' kept */
        u32 k = COOP_HOT.reach;
        lth = (lth >> 4) * (s32)k; /* (no overflow: a clip distance is fx32 >> 3) */
        far = (far >> 4) * (s32)k;
    }
#elif COOP_LTH4 < 16
    if (s_four && s_sync.nm >= 2 && id != PROFILE_PLAYER) { /* 3-4 players in the session (the plan's members, the same on
                                                 every member: not g_players[2], a hidden puppet on some): the logic's view nearer (COOP_LTH4/16) */
        lth = lth * COOP_LTH4 >> 4;
        far = far * COOP_LTH4 >> 4;
    }
#endif

    if (g_in_cannon_view)
        thresh <<= 1; /* this console's cannon view: its camera only */
#if COOP_OPT_REACH
    else if (reach) /* drawn no farther than the logic runs */
        thresh = (thresh >> 4) * (s32)COOP_HOT.reach;
#elif COOP_DTH4 < 16
    else if (s_four && s_sync.nm >= 2 && id != PROFILE_PLAYER) /* 3-4 players: drawn nearer (COOP_DTH4/16 of retail's reach) */
        thresh = thresh * COOP_DTH4 >> 4;
#endif
    /* the camera's view (drawing only); the other player is drawn in any room
       (retail hides whatever stands in a room not shown: one room, ours) */
#if COOP_OPT_AREA_SNAP
    /* (the frame's start flags, coop_hot_frame: no call to main RAM per actor) */
#define coop_area_shown(i)                                                                                    \
    ((u32)(i) < 8u && COOP_HOT.hotF == COOP_HOT.F && !COOP_AB_OFF(32768) ? (COOP_HOT.areas >> (i)) & 1    \
                                                                           : is_area_showing(i))
#else
#define coop_area_shown(i) is_area_showing(i)
#endif
    if (a->m_area_id >= 0 && !coop_area_shown(a->m_area_id) && !(own && coop_with_other(a))) {
        cam = 56;
        a->m_cam_space_pos.x = a->m_cam_space_pos.y = a->m_cam_space_pos.z = S32_MAX;
    } else {
        FxVec3 cs;
        if (a->m_clip_radius != 0) {
            coop_camera_spawn(a, &g_view_mtx, &cs); /* (MTX_MultVec43 of the 1/8 position, into cs and m_cam_space_pos) */
        } else {
            cs = a->m_cam_space_pos;
        }
        if (a->m_flags & (ACTOR_MFLAG_CLIP_BEHAVIOR | ACTOR_MFLAG_CLIP_RENDER | ACTOR_MFLAG_NO_FORCE_THINK)) {
            int r = coop_clip_c(&g_clipper, &cs, a->m_clip_radius, &a->m_clip_result);
            if (r > thresh)
                cam = 24;
            else if (r > a->m_far_distance)
                cam = 16;
            if (id == PROFILE_PLAYER && a != (dActor_c *)g_players[0] && coop_other_far(a))
                cam = 56; /* (players take this branch: the far rule here too) */
        } else if (id == PROFILE_PLAYER && a != (dActor_c *)g_players[0]) {
            cam = coop_other_camera(a);
        }
    }
    CamBits(a) = (u8)(cam >> 3);
    /* the logic's view: retail's, from both players' virtual cameras; players
       and bosses from the nearest player, as before */
#if !COOP_OPT_REACH
    if (own)
        boss = coop_is_boss(id);
#endif
    if (a->m_flags & (ACTOR_MFLAG_CLIP_BEHAVIOR | ACTOR_MFLAG_CLIP_RENDER | ACTOR_MFLAG_NO_FORCE_THINK)) {
        d = (id != PROFILE_PLAYER && !boss) ? coop_view_r(a, &me, far < lth ? far : lth) : coop_near_d(a);
        if (d > lth)
            logic = 24;
        else if (d > far)
            logic = 16;
        if (COOP_HOT.pre)
            logic = a->m_flags & ACTOR_MFLAG_NOT_VISIBLE; /* (coop_view_frame) */
    }
    a->m_flags = (a->m_flags & ~ACTOR_MFLAG_NOT_VISIBLE) | logic;
    if (logic == 24 && (a->m_flags & ACTOR_MFLAG_NO_FORCE_THINK))
        return 2;
    /* retail's other gate, which before_behavior skips under native sync (as
       in VS): off screen with the profile's 0x01, no update. From the
       players' view above it is the same on every console. */
    if ((a->m_flags & 9) == 9)
        return 2;
#if COOP_OPT_RNG_LATE
    if (rk)
        coop_sync_rng(a);
#endif
    /* an update for the other player alone: a room not shown here, or out of
       this camera and either retail would not run it here (0x10000 / 0x01)
       or our player's view does not hold it. Its new particles go
       (drawing only, coop_fx_hide). */
    if (cam == 56 || ((cam & 8) && ((a->m_flags & (ACTOR_MFLAG_CLIP_BEHAVIOR | ACTOR_MFLAG_NO_FORCE_THINK)) || me > lth)))
        coop_fx_hide(a, boss);
    if (own && coop_sync_own_end(a, boss) == 2) /* the bosses' view, the door */
        return 2;
    /* before_behavior's tail (retail's gate under native sync: the pause runs
       on, the exit screens stop it), here: 3 = run */
    if (((g_level_clear_screen_active | g_vs_exit_screen_active) & U8_MAX) != 0)
        return 2;
    a->m_prev_pos = a->m_pos;
    return 3;
}
#pragma section ITCM end
/* ---- the key rabbit and its key in a session (issues #3, #4, log 254) ----
   Retail binds both to closest_player(), right with one player only: the
   rabbit a Yoshi swallows talks to (and freezes, m_state_flags 0x800) its
   nearest player, not the eater (d_a_mip.cpp Behavior, m_talking_player); its
   key flies to the nearest player 10 frames after the spit (state_loose) and
   unfreezes only that one (finish_conversation). With another player closer,
   that one took the key and the catcher stayed frozen for good (#3); and a
   rabbit swallowed again after its key was taken froze its eater while the
   second key flew to the first player (#4). Here, the same on every console
   (lockstep state only): the eater talks, the key goes to the rabbit's
   talker (the catcher), and a catcher still frozen once the rabbit is free
   and no key of it is left is let go. (out of ITCM) */
#include "game/actors/npc/mips.h"
#include "game/actors/item/rabbit_key.h"
extern RabbitKeyState s_mip_key_loose_state; /* the key loose (state_loose) */
extern "C" char s_released_state[]; /* the rabbit released (its MipStatePair) */
static daPly_c *s_mips_catcher;
static u32 s_mips_uid;
static int coop_mips_is_player(daPly_c *p) {
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS; i++)
        if (p != 0 && g_players[i] == p)
            return 1;
    return 0;
}
/* ---- each player's water height (issue #22) ----
   g_water_height is the water surface a player's probe found last (the probe
   from 300 above it: deeper, it finds none and keeps the old one), and what
   st_swim and the other water states compare the player to. Alone, the
   player's own. Here every player's probe wrote it and every player read
   it: in Jolly Roger Bay the cave's water (its own surface at -2947) found
   by one player put every player swimming in the bay above -2847 "out of
   the water" (is_water_below_surface: st_fall), and a player deep under the
   surface never finds the sea again (its probe ends below it): it walked on
   the sea floor for good. And on the first frame on one console only: the
   players update in another order on each console (ours first), a COOP 20.
   Here each player (by slot) has its own, put in place for its update
   (coop_sync_cull: before_behavior; coop_after_behavior: taken back, always
   called); a value written by anything else (the water level of Wet-Dry
   World, a star in the water, a level's load) goes to every player, as it
   went to the only one. Between the players' updates the level's objects
   read the session's lowest aid player's (the same on every console); the
   camera (its water line) reads our player's.
   No lockstep (COOP_NOLS): the objects read our player's too, as alone. The
   others' copies run none of their code (coop_puppet_behavior): their slots
   keep the last value written for every player (a level's load:
   WATER_HEIGHT_NONE), and on every console but the lowest aid's the objects
   near our player (ours to run) saw no water. */
s32 s_water_height_player[COOP_MAX_PLAYERS]; /* each slot's (and each particle emitter's, by the player who asks
                                                for it: mods/particle_tracker_contents.cpp) */
static s32 s_water_height_world;                 /* the value left between the players' updates */
static u8 s_water_height_ok;
u8 s_water_height_save;                          /* (1: the actor below is a player; the emitters read both) */
void *s_water_height_current;                    /* the actor whose update has its value in place */
extern int g_water_height;
#if COOP_NOLS
#define coop_water_height_low_slot() 0 /* (ours) */
#else
static int coop_water_height_low_slot(void) { /* the slot of the session's lowest aid (0: ours, or no session) */
    int k, best = coop_get_local_aid(), bs = 0;
    if (!coop_native_running())
        return 0;
    for (k = 0; k < s_sync.nm; k++)
        if (s_sync.m[k].aid < best && s_sync.m[k].slot < COOP_MAX_PLAYERS && g_players[s_sync.m[k].slot] != 0)
            best = s_sync.m[k].aid, bs = s_sync.m[k].slot;
    return bs;
}
#endif
extern "C" void coop_water_height_out(void) {
    if (s_water_height_save) {
        u32 k = ((daPly_c *)s_water_height_current)->m_player_no & 3;
        s_water_height_player[k] = g_water_height;
        if (k == (u32)coop_water_height_low_slot() || s_water_height_world == (s32)0x80000000)
            s_water_height_world = g_water_height; /* (WATER_HEIGHT_NONE, none found yet: the first one found) */
    }
    g_water_height = s_water_height_world;
    s_water_height_current = 0;
}
/* ---- Wet-Dry World's two waters in a session (issue #53) ----
   Wet-Dry World has a water in each of its two rooms (WC_MIZU: the pool's,
   room 0, at the painting's band and its crystals' heights; the town's, room
   1, at -560 and its own crystals'), and each one writes g_water_height at
   every update. Alone, only the room shown runs (an actor of a hidden room
   skips its update): g_water_height was the water of the player's room. In a
   session every actor runs, the hidden town's water too: its -560 came after
   the pool's every frame, and went to every player (above: written by
   another) and to every object of the pool. A player deep in the pool walked
   on its floor (its own probe looks 300 above it, no higher), a swimmer
   rising to the surface fell back to the floor (st_swim's
   is_water_below_surface: out of the water), the rafts and the Skeeters lay
   on their floors. Here, in a session, each actor of a room with a water of
   its own updates with that water's height of the frame's start (its
   m_water_height, taken with the step: the same on every console, whatever
   the order of the updates): a player by the room it is in (m_area_id), the
   water itself by its own room (m_true_area_id: its m_area_id is each
   console's own, from the rooms shown), and its write goes nowhere else.
   Every other actor (no room, a room with no water) keeps the world's. */
#include "game/actors/object/wet_dry_water.h"
static s32 s_room_water[8]; /* by room: its water's height (COOP_HOT.water's bits) */
/* (WP-C 28/12, l62) And each water's wave: it bobs 15 up and down over 128 updates (its m_phase_angle, 2.8125
   degrees an update from 0 at its load), each console's from its own load. Two consoles in the level 2 s apart had
   their waves half a period apart, their surfaces up to 30 apart: a Skeeter over a shallow floor was on the water
   at one, its legs' ripples there (effect 234), and stood on the floor at the other, none (BOT-S4's WDW 1 in 4P on
   l59, 0.8 s). Here, in a session, each water's phase goes to the session frame's (F x 2.8125 degrees, the same on
   every console to a few frames), at most a step a frame faster or slower: no jump when F starts again at a member's
   arrival, every console there in 64 frames at most. */
static void coop_room_water_frame(void) { /* (coop_hot_frame: for the frame that runs next) */
    dActor_c *w = 0;
    u32 m = 0, r;
    if (coop_native_running() && g_current_sublevel == SUBLEVEL_WATER_CITY)
        while ((w = dActor_c::find_with_actor_id(PROFILE_WC_MIZU, w)) != 0) {
            daObjWc_Mizu_c *z = (daObjWc_Mizu_c *)w;
            s32 d = (s16)((COOP_HOT.F << 9) - z->m_phase_angle); /* (its wave behind F's or ahead: above) */
            z->m_phase_angle += (s16)(d > 512 ? 512 : d < -512 ? -512 : d);
            r = (u32)(s32)z->m_true_area_id;
            if (r < 8) {
                s_room_water[r] = z->m_water_height;
                m |= 1u << r;
            }
        }
    COOP_HOT.water = (u8)m;
}
extern "C" void coop_water_height_in(dActor_c *a) {
    int k;
    u32 id = a->actor_id_value, r;
    if (s_water_height_current != 0)
        coop_water_height_out(); /* (an update with no end call: never, but kept whole) */
    if (!coop_native_running())
        COOP_HOT.water = 0; /* (the session is over: alone again) */
    if (!s_water_height_ok || g_water_height != s_water_height_world) { /* written by another: everyone's, as alone */
        for (k = 0; k < COOP_MAX_PLAYERS; k++)
            s_water_height_player[k] = g_water_height;
        s_water_height_world = g_water_height;
        s_water_height_ok = 1;
    }
    r = (u32)(s32)(id == PROFILE_WC_MIZU ? ((daObjWc_Mizu_c *)a)->m_true_area_id : a->m_area_id);
    if (r >= 8 || !(COOP_HOT.water >> r & 1))
        r = 8; /* its room has no water of its own */
    s_water_height_save = id == PROFILE_PLAYER;
    if (s_water_height_save || id == PROFILE_CAMERA)
        g_water_height = s_water_height_player[s_water_height_save ? ((daPly_c *)a)->m_player_no & 3 : 0];
    else if (r == 8)
        return; /* (another actor: here only with COOP_HOT.water) the world's */
    if (id != PROFILE_CAMERA && r != 8)
        g_water_height = s_room_water[r];
    s_water_height_current = a;
}

/* ---- a player left in a Yoshi's mouth (issue #7, log 256) ----
   st_in_yoshi_mouth step 0 waits for its eater's swallow (hide_in_yoshi_mouth at
   st_yoshi_power frame 0xa) with no timeout; step 1 already spits it out when
   the eater's mouth holds something else. In a session each console decides
   a lick on its own: a Yoshi copy licking our player here while its owner
   missed is set back by the owner's truth (its st_yoshi_power cleanup empties
   the mouth, no spit), and the player stayed in the mouth for good: frozen,
   no collision, only the level's exit worked. Here (steps 0 and 1): an eater
   whose mouth does not hold it spits it out, as step 1 does.
   The eater gone (report of 25/12: a data abort in st_in_yoshi_mouth_main,
   step 1 with no eater): a session's end parks the other players' copies
   (coop_puppet_behavior), a member's drop parks its copy; one held in a
   parked Yoshi stayed hidden for good (its eater frozen: no hold timer, no
   spit), one parked in our Yoshi's mouth was spat later from under the
   level. Now, as the game's own escape does (st_in_yoshi_mouth_main: out
   with a jump, the mouth empty): at the parting on every console
   (coop_mouth_part), and for one whose eater is no more (0) or parked: before
   each player's update in a session (coop_mips_pre), ours at the link step
   out of one (coop_sync_step; no room left in ITCM for coop_sync_pre). */
#define COOP_FAR_BELOW (-0x20000000) /* (y: below any level, out of every view: coop_puppet_behavior's parking) */
extern daPly_c::MachineState st_in_yoshi_mouth; /* st_in_yoshi_mouth */
extern daPly_c::MachineState st_jump, st_yoshi_power; /* st_jump, st_yoshi_power */
/* a player to a state with its own buttons (the inits read the active slot's,
   st_walk_init its stick: the same on every console in a session) */
static void coop_mouth_state(daPly_c *q, daPly_c::MachineState &s) {
    u8 slot = g_active_player_slot;
    g_active_player_slot = q->m_player_no;
    q->change_state(s);
    g_active_player_slot = slot;
}
/* a Yoshi's mouth empty of the player it held: off its tongue's work first
   (its steps read the mouthful; their end: st_fall in the air, else st_walk,
   as its tongue's rewind), then the mouth at rest and nothing to come back to */
static void coop_mouth_empty(daPly_c *y, daPly_c *p) {
    if ((u32)y->m_state == (u32)&st_yoshi_power)
        coop_mouth_state(y, y->m_is_airborne ? st_fall : st_walk); /* (its cleanup lets go of one mid-swallow) */
    if (y->m_obj_in_mouth == (dActor_c *)p)
        y->clear_mouth_object();
    y->m_state_flags &= ~2; /* (try_resume_mouthful: a mouthful hidden) */
    y->m_mouth_hold_timer = 0;
}
/* the player held comes out where it is (at its eater's, step 1 follows it),
   seen and free again (st_in_yoshi_mouth's cleanup: its collision, its
   opacity); jump 0: quiet (a copy about to be parked) */
static void coop_mouth_out(daPly_c *p, int jump) {
    int k;
    for (k = 0; k < COOP_MAX_PLAYERS; k++)
        if (g_players[k] != 0 && g_players[k] != p && g_players[k]->m_obj_in_mouth == (dActor_c *)p)
            coop_mouth_empty(g_players[k], p);
    p->m_flags &= ~(ACTOR_FLAG_IN_MOUTH | MFLAG_YOSHI_MOUTH_B);
    p->m_eating_player = 0;
    if ((u32)p->m_state == (u32)&st_in_yoshi_mouth && p->m_state_step <= 1) /* (spat, an egg: they end alone) */
        coop_mouth_state(p, jump ? st_jump : st_walk);
}
/* its state's code runs this frame (coop_puppet_behavior): ours always, a copy
   in a session once met and not held (a held one shows its owner's state) */
static int coop_mouth_runs(daPly_c *p) {
    CoopSyncMember *pm;
    if (p->m_player_no == 0)
        return 1;
    pm = coop_sync_member_of(p->m_player_no);
    return coop_native_running() && s_sync.F > COOP_LS_MEET && pm != 0 && pm->stDiff < 2;
}
static void coop_mouth_free(daPly_c *p) {
    daPly_c *e;
    if ((u32)p->m_state != (u32)&st_in_yoshi_mouth || p->m_state_step > 1)
        return;
    e = p->m_eating_player;
    if (e != 0 && e->m_obj_in_mouth == (dActor_c *)p && e->m_pos.y != COOP_FAR_BELOW)
        return;
    if (!coop_mouth_runs(p))
        return;
    coop_log(256, s_sync.F, p->m_player_no, e == 0 ? 0 : e->m_pos.y == COOP_FAR_BELOW ? 2 : 1);
    if (e != 0 && e->m_pos.y != COOP_FAR_BELOW) { /* its eater holds another: spat out (issue #7) */
        p->m_flags &= ~ACTOR_FLAG_IN_MOUTH;
        if (p->be_spit_out())
            return;
    }
    coop_mouth_out(p, 1);
}
/* the copy of a player that goes (parked from here): what it held comes out,
   as it does on its owner's console (the same frame on every member at a
   drop: coop_sync_drop), and it leaves any mouth it was in */
static void coop_mouth_part(daPly_c *g) {
    int k;
    if (g == 0)
        return;
    for (k = 0; k < COOP_MAX_PLAYERS; k++)
        if (g_players[k] != 0 && g_players[k] != g && g_players[k]->m_eating_player == g)
            coop_mouth_out(g_players[k], 1);
    if (g->m_eating_player != 0 || ((u32)g->m_state == (u32)&st_in_yoshi_mouth && g->m_state_step <= 1))
        coop_mouth_out(g, 0);
    if (g->m_obj_in_mouth != 0 && g->m_obj_in_mouth->actor_id_value == PROFILE_PLAYER)
        coop_mouth_empty(g, (daPly_c *)g->m_obj_in_mouth); /* (one already out) */
}
/* the session ends (coop_sync_end): every copy goes */
extern "C" u8 g_scene_alive;
static void coop_mouth_part_all(void) {
    int k;
    if (g_scene_alive == 0)
        return; /* (the scene gone: its players with it) */
    for (k = 1; k < COOP_MAX_PLAYERS; k++)
        coop_mouth_part(g_players[k]);
}
/* The old puppet events (EATEN, HIDE, EGG, SPIT, ESCAPE, BOUNCE) stand down in
   the native build: in a session every console runs every player, out of one the
   others are parked. They used to go on in a session, where none is read, and
   were played once it ended, on a state long gone (the report of 25/12: the HIDE
   of a lick hid the player again after its spit, with no eater; a SPIT spat one
   from a parked copy, under the level). wireless_session.cpp asks here: what our
   player does to another is never forwarded (coop_player_fwd), and no event of
   another console is played (coop_player_publish_fx). */
extern "C" int coop_player_runs_itself(const daPly_c *p) {
    return COOP_NATIVE || coop_script_player(p);
}
const CoopFx *coop_peer_events(int slot) {
    return COOP_NATIVE ? 0 : coop_peer_fx(slot);
}
/* ---- the rabbits' music on the other consoles (issue #29) ----
   A rabbit's catch starts its jingle (play_sub NCS_BGM_USAGI_1) on every
   console, and fades it out when the message box closes: the local box, so
   on the consoles of the players who did not catch it the jingle played on
   for good, the level's music ducked. Then a talk to a rabbit there waits
   for play_sub(NCS_BGM_USAGI_0) to take, which it never does while another
   sub music plays: that player stayed frozen before the talk (a softlock).
   Here, once no rabbit talks for COOP_MIPS_QUIET frames, a rabbit's music
   left fades out as the rabbit's own end does; and a rabbit's talk that waits
   on a catch's jingle stops it at once. */
#include "audio/sound_player.h"
#include "audio/sound_ids.h"
#include "nnsys/snd/nns_sound_player.h"
#include "game/player/player_dialog_ids.h"
extern int g_sub_sound_id;
extern NNSSndHandle s_sub_handle;
extern "C" char s_mip_talk_state[], s_save_talk_state[], s_caught_state[]; /* (their MipStatePair) */
#define COOP_MIPS_QUIET 30          /* frames with no rabbit talk before its music goes */
#define COOP_MIPS_FADE_BACK 0x7444  /* mips.cpp's MIP_MUSIC_FADE_RESTORE */
static u8 s_mips_quiet;
static int coop_mips_sub(void) {
    return g_sub_sound_id == NCS_BGM_USAGI_0 || g_sub_sound_id == NCS_BGM_USAGI_1;
}
static void coop_mips_music(daMip_c *m) {
    u32 st = (u32)m->m_state;
    if (m->m_talking_player == 0 && st != (u32)s_mip_talk_state && st != (u32)s_save_talk_state && st != (u32)s_caught_state)
        return;
    s_mips_quiet = 0; /* a rabbit talks */
    /* (issue #46) A glowing rabbit caught asks its catcher to save
       (state_save_talk: the box, then the choice, g_msg_choice_result). On
       the other consoles the catcher is a copy: its box opens nowhere and the
       choice never comes, so there the rabbit asked for good, its catcher
       held in the talk, the rabbit's music on. There, once the question is
       asked (past its first step), it ends as a "no" does, without the box:
       the catcher's console does the save. */
    if (st == (u32)s_save_talk_state && m->m_action_step != 0 && m->m_save_talk_player != g_players[0]) {
        m->m_save_talk_player->m_state_flags &= ~PLAYER_SF_HELD_BY_MESSAGE;
        m->set_state(s_released_state);
        coop_log(288, s_sync.F, m->m_save_talk_player->m_player_no, 2);
        return;
    }
    if (st == (u32)s_mip_talk_state && g_sub_sound_id == NCS_BGM_USAGI_1 && m->m_save_talk_player != 0 &&
        m->m_save_talk_player->get_talk_state() == PLAYER_TALK_STARTING) {
        coop_log(288, s_sync.F, m->m_save_talk_player->m_player_no, 1);
        NNS_SndPlayerStopSeq(&s_sub_handle, 0);
        g_sub_sound_id = -1; /* (sound_update's own end of it) */
    }
}
/* each frame of a session (frame.inc) */
static void coop_mips_music_step(void) {
    if (!coop_mips_sub()) {
        s_mips_quiet = 0;
        return;
    }
    if (s_mips_quiet < COOP_MIPS_QUIET) {
        s_mips_quiet++;
        return;
    }
    if (s_mips_quiet == COOP_MIPS_QUIET) {
        s_mips_quiet++;
        coop_log(288, s_sync.F, g_sub_sound_id, 0);
    }
    Audio::play_sub((u32)g_sub_sound_id, SOUND_VOLUME_MAX, 0, COOP_MIPS_FADE_BACK, 0);
}
/* ---- the rabbits' colours (issue #37) ----
   A rabbit's colour is its model's first texture parameter at its init plus
   two per colour (init_resources: m_material_color), from the model all the
   rabbits share, whose parameter each render overwrites with its rabbit's
   colour. Alone, the rabbits of a room are all made before the first render.
   A rabbit made later (a newcomer's arrival, the world transfer) started from
   the colour the last render left and was shifted twice: yellow to brown,
   green to orange.
   That parameter is also where the model's texture sits in this console's
   VRAM, not the same on every console (what each one loaded before, its
   character's models), and the world transfer copies the colour as a plain
   value: a newcomer's rabbits took the colour of the console that sent them,
   another texture here (1.3.7, three players: the last one in saw a blue
   rabbit). So the base is our own: the model's parameter as loaded, kept at
   the init that loaded it (coop_mips_init, before any render), and each
   rabbit's colour is that base plus its shift. */
extern SharedFileRef g_mip_model_file; /* (mips.cpp: the rabbits' shared model) */
static s32 s_mips_base;
static void *s_mips_base_file; /* the model whose own parameter s_mips_base is */
#define COOP_MIPS_COLOR_SHIFT 1 /* mips.cpp: m_color_variant << 1 */
static void coop_mips_color(daMip_c *m) {
    s32 c = s_mips_base + (m->m_color_variant << COOP_MIPS_COLOR_SHIFT);
    if (s_mips_base_file == 0 || s_mips_base_file != g_mip_model_file.file_ptr || m->m_material_color == c)
        return;
    coop_log(289, (int)(m->unique_id & COOP_LOG_LOW24), m->m_material_color - (m->m_color_variant << COOP_MIPS_COLOR_SHIFT), s_mips_base);
    m->m_material_color = c;
}
/* ---- every played character's rabbits, for everyone ----
   Alone, a rabbit (its character in its param) is made only when the
   player is of its character (outside the playroom: create's nearest
   player), and in the playroom it sleeps while the nearest player is
   another one. In co-op the rabbits of every character a connected console
   plays come out on every console, the set the same everywhere: our player's
   and each peer's, wherever it is (its state: a lockstep record is only
   its level's; kept until it leaves the session), taken at the room's
   load (a join or a change shows at the next load, never midway). A rabbit's
   nearest player is the nearest of its own character (it flees, talks and
   gives its key to that one), only that character catches it
   (coop_mips_refuse), and with none of it in this level it waits where it
   is (in a session's first second too, on every console: the others'
   copies get their characters then). The key rabbit (Lakitu's) stays everyone's. */
#define COOP_MIPS_CHAR_MASK 0xf000 /* mips.cpp: MIP_PARAM_CHARACTER_MASK */
#define COOP_MIPS_CHAR_SHIFT 12
#define COOP_MIPS_NO_CHAR 0xf      /* (Mario's) */
#define COOP_MIPS_ID_MASK 0xf00    /* mips.cpp: MIP_PARAM_RABBIT_ID_MASK */
#define COOP_MIPS_ID_SHIFT 8
#define COOP_MIPS_KEY_ID 7         /* mips.cpp: MIP_KEY_RABBIT_ID */
#define COOP_MIPS_PLAYROOM SUBLEVEL_PLAYROOM
#define COOP_MIPS_SETTLE 30        /* a session's first frames: a copy just spawned has no character yet (all wait, as everywhere) */
static u8 s_mips_peer_char[COOP_MAX_PLAYERS]; /* by aid: its character + 1 (0: not known) */
static u8 s_mips_on;                          /* the characters whose rabbits are out, this visit */
static u16 s_mips_on_visit;
static int coop_mips_char(const daMip_c *m) {
    int c = (int)((m->create_param & COOP_MIPS_CHAR_MASK) >> COOP_MIPS_CHAR_SHIFT);
    return c == COOP_MIPS_NO_CHAR ? PLAYER_CHAR_MARIO : c;
}
static int coop_mips_is_key(const daMip_c *m) {
    return ((m->create_param & COOP_MIPS_ID_MASK) >> COOP_MIPS_ID_SHIFT) == COOP_MIPS_KEY_ID;
}
/* the characters played now: ours, this session's players', each connected peer's newest record's */
extern "C" int coop_peer_state_whole(int aid); /* (coop_four.cpp) */
#if COOP_LOG
static u32 s_mips_dbg; /* (log 291: each peer state's magic, in stage, whole, character) */
#endif
static u32 coop_mips_chars_now(void) {
    const CoopRuntime *rt = COOP_RT;
    int a, i, me = coop_get_local_aid(), two = coop_puppet_to_aid(1);
    u32 m = 0;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        const daPly_c *p = i == 0 ? g_players[0] : coop_session_player(i);
        if (p != 0)
            m |= 1u << (p->m_character & COOP_IN_CHAR_MASK);
    }
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopPlayerState *o;
        if (a == me)
            continue;
        if (rt == 0 || !(rt->connectedMask & (1u << a)) || (!s_four && a != two)) {
            s_mips_peer_char[a] = 0;
            continue;
        }
        o = &rt->peers[a]; /* (its state, sent from any level: hatCharacter is its player's m_character) */
#if COOP_LOG
        s_mips_dbg = s_mips_dbg << 8 | (o->magic != 0) | ((o->flags & COOP_FLAG_IN_STAGE) ? 2 : 0) |
                     (coop_peer_state_whole(a) ? 4 : 0) | (o->hatCharacter & COOP_IN_CHAR_MASK) << 4;
#endif
        if (o->magic != 0 && (o->flags & COOP_FLAG_IN_STAGE) && coop_peer_state_whole(a))
            s_mips_peer_char[a] = (u8)((o->hatCharacter & COOP_IN_CHAR_MASK) + 1);
        if (s_mips_peer_char[a] != 0)
            m |= 1u << (s_mips_peer_char[a] - 1);
    }
    return m;
}
static u32 coop_mips_chars(void) {
    if (s_mips_on_visit != s_level_visit || s_mips_on == 0) {
        s_mips_on_visit = s_level_visit;
        s_mips_on = (u8)coop_mips_chars_now();
#if COOP_LOG
        coop_log(291, s_level_visit, s_mips_on, (int)s_mips_dbg);
        s_mips_dbg = 0;
#endif
    }
    return s_mips_on;
}
static int coop_mips_aid_of(int slot) {
    CoopSyncMember *pm;
    if (slot == 0)
        return coop_get_local_aid();
    pm = coop_sync_member_of(slot);
    return pm != 0 ? pm->aid : COOP_MAX_PLAYERS;
}
/* this session's nearest player of the character (the same on every console: a tie to the lower aid), or 0 */
static daPly_c *coop_mips_target(const dActor_c *a, int c) {
    u64 best = ~0ull;
    daPly_c *t = 0;
    int i, ta = COOP_MAX_PLAYERS;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = i == 0 ? g_players[0] : coop_session_player(i);
        if (p != 0 && p->m_character == c) {
            s32 dx = a->m_pos.x - p->m_pos.x, dy = a->m_pos.y - p->m_pos.y, dz = a->m_pos.z - p->m_pos.z;
            u64 q = (u64)((s64)dx * dx + (s64)dy * dy + (s64)dz * dz);
            int pa = coop_mips_aid_of(i);
            if (q < best || (q == best && pa < ta)) {
                best = q;
                t = p;
                ta = pa;
            }
        }
    }
    return t;
}
static int coop_mips_shared(void) { /* a peer connected: the rabbits of the session's characters */
    const CoopRuntime *rt = COOP_RT;
    return coop_native() && rt != 0 && (rt->connectedMask & COOP_AID_MASK & ~(1u << coop_get_local_aid())) != 0;
}
/* daMip_c's init_resources (its vtable's first slot, in its overlay's .data:
   set again at each load, from the first rabbit's before_init_resources) */
typedef s32 (*MipInitFn)(daMip_c *);
#define COOP_ACTOR_INIT_SLOT 0     /* an actor's init_resources() in its vtable */
#define COOP_ACTOR_BEHAVIOR_SLOT 6 /* its behavior() */
static MipInitFn s_mips_init_original, s_mips_behavior_original;
static s32 coop_mips_behavior(daMip_c *m);
static s32 coop_mips_init_as(daMip_c *m) {
    MipInitFn orig = s_mips_init_original;
    daPly_c *p, *q;
    s32 r;
    int c = coop_mips_char(m);
    u8 keepChar;
    u32 keepParam;
    if (coop_mips_is_key(m) || !coop_mips_shared() || !(coop_mips_chars() & (1u << c)))
        return orig(m); /* (as alone) */
    p = coop_mips_target(m, c);
    if (p != 0) {
        g_closest_player_cache = p; /* create's nearest player: one of its character */
        r = orig(m);
        g_closest_player_cache = 0;
        return r;
    }
    q = g_players[0]; /* none here: create reads only its character (the gate, the glow's caught test) */
    if (q == 0)
        return orig(m);
    keepChar = q->m_character;
    keepParam = q->create_param;
    q->m_character = (u8)c;
    q->create_param = (u32)c;
    g_closest_player_cache = q;
    r = orig(m);
    g_closest_player_cache = 0;
    q->m_character = keepChar;
    q->create_param = keepParam;
    return r;
}
/* (issue #37) the init that loads the shared model: its parameter, before any
   render, is this console's base (coop_mips_color) */
static s32 coop_mips_init(daMip_c *m) {
    void *had = g_mip_model_file.file_ptr;
    s32 r = coop_mips_init_as(m);
    if (had == 0 && g_mip_model_file.file_ptr != 0) {
        s_mips_base_file = g_mip_model_file.file_ptr;
        s_mips_base = (s32)m->m_anm_model.data.materials->tex_image_param;
    }
    return r;
}
static void coop_mips_hook(daMip_c *m) {
    MipInitFn *vt = *(MipInitFn **)(void *)m;
    if (vt[COOP_ACTOR_INIT_SLOT] != coop_mips_init) {
        s_mips_init_original = vt[COOP_ACTOR_INIT_SLOT];
        vt[COOP_ACTOR_INIT_SLOT] = coop_mips_init;
    }
    if (vt[COOP_ACTOR_BEHAVIOR_SLOT] != coop_mips_behavior) {
        s_mips_behavior_original = vt[COOP_ACTOR_BEHAVIOR_SLOT];
        vt[COOP_ACTOR_BEHAVIOR_SLOT] = coop_mips_behavior;
    }
}
/* dActor_c::before_init_resources (game_actor.cpp branches here): retail's, and
   the rabbits' init hooked */
#if COOP_NOLS
extern int s_loaded_level_overlay;      /* (stage_scene.cpp) the level overlay loaded now (-1: none) */
extern const int s_level_overlay_ids[]; /* (stage_scene.cpp) each level's overlay (one a level: DDD's, DDD alone) */
extern "C" void coop_lv18_ddd_init(dActor_c *a); /* (x172, health_objects.inc: DDD's overlay) */
#endif
extern "C" bool coop_before_init(dActor_c *a) {
#if COOP_NOLS
    if (g_coop_wdyn_dead) { /* (coop_spawn: another console makes it, our copy comes on its word: born dead
                               here as one killed before, its call site writing in it safely, w_dyn.inc) */
        g_coop_wdyn_dead = 0;
        a->mark_for_destruction();
        return true;
    }
#endif
    if ((!(a->m_flags & ACTOR_FLAG_SPAWN_IF_DEAD) && a->get_bit_in_death_table() != 0)
#if COOP_NOLS
        /* (x200, the user 29/12) Tall, Tall Mountain's butterflies: none, on any console. Each drew its own, one
           screen's by its player for 23 s and not on the other's; its overlay has no room for w_btfly.inc's. */
        || (a->actor_id_value == PROFILE_BUTTERFLY && s_loaded_level_overlay == s_level_overlay_ids[SUBLEVEL_HIGH_MT])
#endif
    ) {
        a->mark_for_destruction();
        return true;
    }
    if (!a->fBase_c::before_init_resources())
        return false;
#if COOP_NOLS
    if (s_loaded_level_overlay == s_level_overlay_ids[SUBLEVEL_WATER_LAND]) /* (in DDD, its overlay loaded: nothing
                                                                                resident calls into it otherwise) */
        coop_lv18_ddd_init(a); /* (x172) the sub's actors take the state DDD's members loaded */
#endif
    coop_cine_born(a); /* (WP-S: a star, a key born in another player's cinematic, cine.inc) */
    if (a->actor_id_value == PROFILE_MIP)
        coop_mips_hook((daMip_c *)a);
    return true;
}
/* (WP-C, DESYNC.md §2) A pink Bob-omb with a cap hint (param 0xb26-0xb28: "red,
   green, yellow caps seen around here") is not made, in retail, for that cap's own
   character, nor when the player's cap is lost: its init_resources reads
   closest_player()'s character and has_player_lost_cap() (bob_omb_buddy.cpp). A
   level loads with the session ended (coop_sync_pre_scene), our player alone in
   g_players, so each console read its own: WF's and JRB's Mario hint was on the
   others' consoles, not on Mario's. In co-op (the room up: every console of it,
   a late one too) that test is not made: the Bob-omb is there for every player,
   its words those of the talker's character (as in retail); alone, the retail
   test. Its call in mods/bob_omb_buddy.cpp: this one. */
extern "C" int coop_rb_hint(dActor_c *a) {
    return !coop_native() && a->create_param - 0xb26u < 3u; /* (is_character_specific) */
}
/* before a rabbit's update: its nearest player, one of its character; 1: none here, it waits */
static int coop_mips_own(daMip_c *m) {
    daPly_c *p;
    int c = coop_mips_char(m);
    if (coop_mips_is_key(m) || !coop_mips_shared())
        return 0;
    p = coop_native_running() && s_sync.F < COOP_LS_MEET + COOP_MIPS_SETTLE ? 0 : coop_mips_target(m, c);
    if (p != 0) {
        g_closest_player_cache = p;
        return 0;
    }
    if (g_current_sublevel == COOP_MIPS_PLAYROOM) /* (the playroom's gate: out once Lakitu talked, its character played) */
        m->m_is_disabled = (u8)(!(g_save_block.file.event_flags & FILE_EVENT_LAKITU_TALK_DONE) || !(coop_mips_chars() & (1u << c)));
    return 1;
}
/* daMip_c's behavior (its vtable's, hooked as its init): a rabbit that waits
   only plays its animation where it is; before_behavior ran whole (the
   camera's flags: it is drawn) */
#if COOP_NOLS /* (no lockstep, WP-M: coop_world/w_mips.inc) */
extern "C" int coop_wmips_pre(daMip_c *m);
extern "C" void coop_wmips_post(daMip_c *m);
extern "C" void coop_wmips_key(dActor_c *a);
#endif
static s32 coop_mips_behavior(daMip_c *m) {
    if (coop_mips_own(m)) {
        m->m_anm_model.dExtFrameCtrl_c::advance();
        m->update_matrix_and_shadow();
        return 1;
    }
#if COOP_NOLS
    if (coop_wmips_pre(m))
        return 1; /* in a puppet's hands (or mouth): its catcher's console plays its catch */
    {
        s32 r = s_mips_behavior_original(m);
        coop_wmips_post(m); /* our player's catch and its end out, who decides it */
        return r;
    }
#else
    return s_mips_behavior_original(m);
#endif
}
/* a pair's touch: a rabbit and a player of another character pass through (coop_collision_touch) */
static dActor_c *coop_mips_cc_owner(dCc_c *c);
static int coop_mips_refuse(dCc_c *x, dCc_c *y) {
    dActor_c *a = coop_mips_cc_owner(x), *b = coop_mips_cc_owner(y);
    if (a == 0 || b == 0)
        return 0;
    if (b->actor_id_value == PROFILE_MIP) {
        dActor_c *t = a;
        a = b;
        b = t;
    }
    if (a->actor_id_value != PROFILE_MIP || b->actor_id_value != PROFILE_PLAYER || coop_mips_is_key((daMip_c *)a) || !coop_mips_shared())
        return 0;
    return ((daPly_c *)b)->m_character != coop_mips_char((daMip_c *)a);
}
static int coop_mips_pre(dActor_c *a) {
    if (a->actor_id_value == PROFILE_PLAYER) {
        coop_mouth_free((daPly_c *)a);
        return 0;
    }
    if (a->actor_id_value == PROFILE_MIP) { /* MIP: out when the records say, not this console's talk */
        daMip_c *m = (daMip_c *)a;
        coop_mips_music(m);
        coop_mips_color(m);
        s_sync.keyKeep = g_save_block.file.event_flags;
        COOP_HOT.keySet = 1;
        g_save_block.file.event_flags = (g_save_block.file.event_flags & ~FILE_EVENT_LAKITU_TALK_DONE) | (s_sync.keyOn ? (u32)FILE_EVENT_LAKITU_TALK_DONE : 0);
        if ((a->m_flags & MFLAG_YOSHI_MOUTH_B) && m->m_talk_state == 0 && coop_mips_is_player(a->m_eating_player) &&
            m->m_talking_player != a->m_eating_player) {
            m->m_talking_player = a->m_eating_player; /* in a Yoshi's mouth: the eater talks */
            coop_log(254, s_sync.F, 1, (int)(a->unique_id & COOP_LOG_LOW24));
        }
        if (m->m_talking_player != 0) {
            s_mips_catcher = m->m_talking_player;
            s_mips_uid = a->unique_id;
        } else if (s_mips_catcher != 0 && s_mips_uid == a->unique_id && (u32)m->m_state == (u32)s_released_state &&
                   !(a->m_flags & MFLAG_YOSHI_MOUTH_B)) {
            dActor_c *k = 0;
            while ((k = dActor_c::find_with_actor_id(229, k)) != 0)
                if (((daObj_Mip_Key_c *)k)->m_mip_unique_id == (s32)s_mips_uid)
                    break;
            if (k == 0) { /* free, no key of it left: its catcher's freeze ends (finish_conversation's) */
                if (coop_mips_is_player(s_mips_catcher) && (s_mips_catcher->m_state_flags & PLAYER_SF_HELD_BY_MESSAGE) &&
                    s_mips_catcher->get_talk_state() == -1) {
                    s_mips_catcher->m_state_flags &= ~PLAYER_SF_HELD_BY_MESSAGE;
                    coop_log(254, s_sync.F, 3, (int)(a->unique_id & COOP_LOG_LOW24));
                }
                s_mips_catcher = 0;
            }
        }
        return 0; /* (its wait: coop_mips_behavior, after the flags) */
    }
    { /* OBJ_MIP_KEY loose: to the rabbit's catcher (state_loose reads closest_player) */
        daObj_Mip_Key_c *k = (daObj_Mip_Key_c *)a;
#if COOP_NOLS
        coop_wmips_key(a); /* taken: its decider's reward out; a rewarded copy ours now: gone (coop_world/w_mips.inc) */
#endif
        if (k->m_state == &s_mip_key_loose_state && s_mips_catcher != 0 && k->m_mip_unique_id == (s32)s_mips_uid &&
            coop_mips_is_player(s_mips_catcher)) {
            g_closest_player_cache = s_mips_catcher;
            if (k->m_state_timer == 1)
                coop_log(254, s_sync.F, 2, (int)(a->unique_id & COOP_LOG_LOW24));
        }
    }
    return 0;
}
/* coop_sync_cull's cases for its own actor IDs (s_sync_own), in its order. */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static void coop_sync_pre(dActor_c *a) {
    if (a->actor_id_value == PROFILE_OBJ_MARIO_CAP) /* OBJ_MARIO_CAP: who may take it (coop_cap_gate) */
        coop_cap_gate(a);
    if (a->actor_id_value == PROFILE_BATAN || a->actor_id_value == PROFILE_BATANKING) /* BATAN, BATANKING */
        coop_whomp_players(a);
    if (a->actor_id_value == PROFILE_WANWAN && (g_players[1] != 0 || s_four)) /* WANWAN: frees the one it locked */
        coop_chomp_pin(a);
    if (a->actor_id_value == PROFILE_CANNON) /* CANNON: solid while taken, stowed after a shot (coop_cannon.cpp) */
        coop_cannon_pre(a);
    if (a->actor_id_value == PROFILE_C_JUGEM) /* C_JUGEM: the castle grounds' Lakitu, ours only (issue #11) */
        coop_jugem_pre(a);
    if (a->actor_id_value == PROFILE_POWER_UP_ITEM) /* POWER_UP_ITEM: the mirror room's, Luigi's only (issue #24) */
        coop_flower_gate(a);
#if COOP_NOLS
    {   /* WATER_HAKIDASI, WATER_TATUMAKI: ours alone (x70, issue #31), by their levels' packages (coop_world/w_fx_lv.inc) */
        u32 k = (u32)(a->actor_id_value - PROFILE_WATER_HAKIDASI);
        if (k <= 1)
            coop_world_lv_fx(a, k + COOP_LVFX_JET); /* (COOP_LVFX_JET, COOP_LVFX_WHIRL) */
    }
#else
    if (a->actor_id_value == PROFILE_WATER_TATUMAKI) /* WATER_TATUMAKI: drags and kills its catch only (issue #31) */
        coop_whirlpool_pre(a);
#endif
#if COOP_DEBUG_LEVEL >= 0
    if (a == (dActor_c *)g_players[0]) /* DEBUG: to Whomp's Fortress (coop_cannon.cpp) */
        coop_cannon_debug_warp();
#endif
}
#pragma section ITCM end
/* 1: no update */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
#if COOP_NOLS
extern "C" void coop_cannon_seed(dActor_c *a); /* (coop_cannon.cpp: a water bomb cannon's aim) */
#endif
static int coop_sync_own_run(dActor_c *a) {
    daPly_c *q1 = g_players[1];
#if COOP_NOLS
    if (coop_world_dyn_hold(a))
        return 1; /* (HOLD: a launcher another console decides, what it makes comes on its word, w_dyn.inc) */
    if (a->actor_id_value == PROFILE_CANNON && s_rng_own)
        coop_cannon_seed(a); /* (its aim the same on every console: coop_cannon.cpp) */
#endif
    if (q1 == 0)
        q1 = g_players[2] != 0 ? g_players[2] : g_players[3]; /* (any other player: the talks find which) */
    if (a->actor_id_value == 187 || a->actor_id_value == 229 || a->actor_id_value == PROFILE_PLAYER) /* MIP (the key rabbit), OBJ_MIP_KEY, players (coop_mips_pre) */
        if (coop_mips_pre(a))
            return 1; /* (a rabbit whose character is elsewhere: it waits) */
    if (a->actor_id_value == PROFILE_STAR && coop_star_other((daStar_c *)a)) /* ACTOR_STAR */
        return 1;
    if (a->actor_id_value == PROFILE_STAR) /* ACTOR_STAR: the other's, its save prompt (issue #39) */
        coop_star_save_other((daStar_c *)a);
    if (a->actor_id_value == PROFILE_STAR_SWITCH) /* STAR_SWITCH: its star gone (issue #39) */
        coop_star_switch_pre(a);
    if (a == (dActor_c *)(void *)g_players[0])
        coop_lock_player(); /* a lock here: ours reads the neutral record, as on the other console */
    /* A player whose console is in its pause menu stands still, on every
       console at the same frame (the flag rides in the lockstep input);
       the world and the other player go on (before_behavior ignores the
       pause under native sync). */
    if (a->actor_id_value == PROFILE_PLAYER && ((daPly_c *)a)->m_player_no < COOP_MAX_PLAYERS && s_sync.slotPaused[((daPly_c *)a)->m_player_no]) {
        daPly_c *pl = (daPly_c *)a;
        pl->md_cc_ac_pos_c.clear();     /* untouchable while paused, and no hit kept for later */
        pl->m_attack_clsn.clear();
        pl->update_player_matrices();   /* its model and shadow still placed for the drawing */
        return 1;
    }
    /* the other's message: its outcome on its console (coop_other_talk acts
       on the other player, the closet and MIP's key only) */
    if (q1 != 0 && (coop_other_slot(a) || a->actor_id_value == 182 || a->actor_id_value == 229) && coop_other_talk(a))
        return 1;
    if (q1 != 0 && (a->actor_id_value == 188 || a->actor_id_value == 259))
        coop_other_answer(a); /* a race NPC reads the other's answer */
#if COOP_NOLS
    if (coop_talk_npc(a)) /* (it picks its NPCs itself: 181..189 and WP-T's) */
#else
    if (a->actor_id_value >= 181 && a->actor_id_value <= 189 && coop_talk_npc(a))
#endif
        coop_talk_later(); /* an NPC's talk with the other player (coop_talk.cpp): undone after its update */
    return 0;
}
#pragma section ITCM end
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int coop_sync_own_end(dActor_c *a, int boss) {
    if (boss)
        coop_boss_view(a);
    /* DOOR, STAR_GATE (the own IDs from 353 up: coop_door_step, which sends
       a gate to coop_door.cpp's coop_gate_step). One test, not two: ITCM's
       bytes. */
    if (a->actor_id_value >= 353)
        return coop_door_step(a);
    return 1;
}
#pragma section ITCM end
/* players and bosses: the logic's distance from the nearest player (with
   COOP_OPT_NEARD_SQ out of ITCM: a few calls a frame, one root each) */
#include "msl/msl_core.h"
#if !COOP_OPT_NEARD_SQ
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
#endif
static s32 coop_near_d(dActor_c *a) {
    s32 d = S32_MAX;
    int i;
#if COOP_OPT_NEARD_SQ
    /* vec3_dist is cstd::sqrt of the square (the same s32 differences, the
       same 64-bit sum: coop_square), a rounding root that never goes down as the
       square goes up: the least root is the least square's. One root. */
    if (!COOP_AB_OFF(8192)) {
        u64 best = ~0ull; /* (no square reaches it: each is under 2^60) */
        for (i = 0; i < COOP_MAX_PLAYERS; i++) {
            daPly_c *p = coop_session_player(i);
            if (p != 0) {
                s32 dx = a->m_pos.x - p->m_pos.x, dy = a->m_pos.y - p->m_pos.y, dz = a->m_pos.z - p->m_pos.z;
                u64 q = (u64)((s64)dx * dx + (s64)dy * dy + (s64)dz * dz);
                if (q < best)
                    best = q;
            }
        }
        return best != ~0ull ? CoreLib::sqrt(best) >> 3 : d;
    }
#endif
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = coop_session_player(i);
        if (p != 0) {
            s32 e = vec3_dist(&a->m_pos, &p->m_pos) >> 3;
            if (e < d)
                d = e;
        }
    }
    return d;
}
#if !COOP_OPT_NEARD_SQ
#pragma section ITCM end
#endif
/* The other player beyond COOP_FAR_ON units (fx32 >> 12; Mario is 150 tall)
   from ours is not drawn on this console (0x38, CamBits 7): its model, its
   shadow, what it holds (coop_far_held), its new particles. Its logic runs
   as before (Render only draws: player Behavior places bones, matrices and
   the shadow) and the minimap still shows it. Back under COOP_FAR_OFF (no
   flicker at the edge). Not in this console's cannon view (it looks far).
   (perf build: log 78 F far dist at each change) */
#define COOP_FAR_ON 6000
#define COOP_FAR_OFF 5500
static int coop_other_far(dActor_c *a) {
    daPly_c *me = g_players[0];
    s32 lim = (CamBits(a) & 4) ? COOP_FAR_OFF : COOP_FAR_ON;
    if (me != 0 && !g_in_cannon_view && vec3_dist(&a->m_pos, &me->m_pos) > (lim << 12)) {
#if COOP_PERF
        if (!(CamBits(a) & 4))
            coop_log(78, s_sync.F, 1, vec3_dist(&a->m_pos, &me->m_pos) >> 12);
#endif
        return 1;
    }
#if COOP_PERF
    if (CamBits(a) & 4)
        coop_log(78, s_sync.F, 0, me != 0 ? vec3_dist(&a->m_pos, &me->m_pos) >> 12 : -1);
#endif
    return 0;
}
static u32 coop_other_camera(dActor_c *a) {
    FxVec3 sp, vp;
    if (coop_other_far(a))
        return 56;
    /* retail never clips a player (it is the camera's), this one may well
       be out of view (drawing only) */
    sp.x = a->m_pos.x >> 3;
    sp.y = (a->m_pos.y + FX32_CONST(96)) >> 3;
    sp.z = a->m_pos.z >> 3;
    MTX_MultVec43(&sp, &g_view_mtx, &vp);
    if (g_clipper.clip_sphere(vp, FX32_CONST(64), 0) == S32_MAX)
        return 24;
    return 0;
}

static void coop_egg_colour(dActor_c *a);
static int coop_far_held(dActor_c *a);
#if COOP_PERF
static u16 s_fx_n, s_shadow_off; /* updates with their particles held, shadows left out (log 79) */
#endif
/* the first draw of the frame: the logic is done (once a frame: out of ITCM) */
static void coop_first_draw(void) {
    COOP_RNG_BACK();
    COOP_HOT.rngF = s_sync.rngF = s_sync.F;
    s_sync.rng_a = g_actor_rng;
    s_sync.rngB = g_minigame_rng;
    /* the other Yoshi's Behavior wrote its own egg there too (after ours on the host) */
    g_carried_yoshi_egg_params = coop_egg_of(g_players[0]);
    {
        int k;
        COOP_HOT.farAny = 0;
        COOP_HOT.farN = 0;
        for (k = 1; k < COOP_MAX_PLAYERS; k++) {
            daPly_c *q = g_players[k];
            if (q != 0 && (CamBits((dActor_c *)q) & 4)) {
                dActor_c **f = &COOP_HOT.farP[3 * COOP_HOT.farN++];
                COOP_HOT.farAny = 1;
                f[0] = (dActor_c *)(void *)q;
                f[1] = (dActor_c *)(void *)q->m_riding_shell;
                f[2] = q->m_held_obj;
            }
        }
    }
#if COOP_PERF
    if ((s_sync.F & 255) == 0) {
        coop_log(79, s_sync.F, s_fx_n, s_shadow_off);
        s_fx_n = s_shadow_off = 0;
    }
#endif
}
/* coop_far_held from the far players coop_first_draw kept (DTCM: the players'
   own lines are out of the data cache by then, every actor drawn read them);
   the frame's drawing alone (the updates are done: what they hold is set) */
#include "game/actors/item/yoshi_egg.h"
#ifndef COOP_FH_VERIFY
#define COOP_FH_VERIFY 0 /* 1: compared with coop_far_held (log 243, lab) */
#endif
#if COOP_FH_VERIFY
static u16 s_far_held_bad, s_far_held_n;
#endif
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
static int coop_far_held_c(dActor_c *a) {
    dActor_c *const *f = COOP_HOT.farP;
    int k, r = 0;
    u32 id = a->actor_id_value;
    for (k = COOP_HOT.farN; k > 0; k--, f += 3)
        if (a == f[0] || a == f[1] ||
            (id == 9 ? ((daYegg_c *)a)->m_player == (daPly_c *)(void *)f[0] : a == f[2] && (id == PROFILE_BOMBHEI || id == PROFILE_PENGUIN_BABY))) {
            r = 1;
            break;
        }
#if COOP_FH_VERIFY
    s_far_held_n++;
    if (r != coop_far_held(a))
        s_far_held_bad++;
    if (s_far_held_n >= 4096) {
        coop_log(243, s_sync.F, s_far_held_bad, s_far_held_n);
        s_far_held_n = s_far_held_bad = 0;
    }
#endif
    return r;
}
extern "C" u32 coop_sync_render_flags(dActor_c *a) {
#if COOP_PERF
    s_actors_r_0 = OS_GetTickLo();
    s_actors_r_current = a;
#endif
    coop_answer_restore();
    if (a->actor_id_value == 9) /* a Yoshi egg: the red Yoshi's are red */
        coop_egg_colour(a);
    if (!coop_native_running())
        return a->m_flags;
    if (COOP_HOT.rngF != COOP_HOT.F) /* (s_sync.rngF != s_sync.F, from the DTCM) */
        coop_first_draw();
    /* a few move themselves (or their collision) in Render: drawn on every
       console alike, whatever this camera sees (King Bob-omb and Chuckya
       carrying, a sign held; the Hazy basket, an ice block shot, the key;
       the Fly Guy, whose fireball leaves from its mouth's bone, set in Render;
       Dorrie, whose back and head (platforms, cap) are her bones') */
    switch (a->actor_id_value) {
    case 189: case 190: case 184:
        if (!(a->m_flags & ACTOR_FLAG_CARRIED))
            break;
    case 103: case 93: case 229: case 236: case 168:
        return 0;
    }
    /* what the far other player holds, carries or rides goes with it
       (farAny: some other player is far, coop_far_held's own first test).
       before_render reads 0x20, and 0x08 with the profile's 0x02: only
       CamBits 3 (0x18) needs m_flags, the rest is the bits alone. */
    if (COOP_HOT.farAny && coop_far_held_c(a))
        return 56u;
    {
        u32 cb = CamBits(a);
        if ((cb & 5) != 1)
            return cb << 3;
        return (a->m_flags & ~ACTOR_MFLAG_NOT_VISIBLE) | (cb << 3);
    }
}
#pragma section ITCM end

/* The other player as a puppet (daPly_c::behavior, any slot but 0): it shows
   its owner's state as sent every frame, position, angle, animation and its
   frame, and never runs its own logic, so a sign it reads, a dialog or a
   pause stay on its owner's console. Under native sync the world still runs
   in lockstep around it. Returns 1 when the update was handled. */
void coop_player_apply_fx(daPly_c *p);
#if COOP_NOLS
#define COOP_G7A_FREE(p) coop_g7a_free(p) /* (its own code runs: its own calls go through, G7a) */
/* sm64ds-coop (1.4): a copy's leaves as it climbs or slides down a tree, as its owner's (st_climb_main's
   spawn_climb_slide_particle, each frame it moves in its hold step: a tree, above its quarter). No session pass
   offers it a climb (coop_cc_mark: a copy marks no object), so its tree is the one at its owner's place
   (st_climb_main puts it there, Wario 16 off), from the trees' own lists (tree.cpp, ov002 as the player's code:
   the colliders' list holds none yet, the trees run after the players), its collider lent to it for that call.
   And the leaves of the frames after it takes a tree above its quarter (st_climb_init's m_jump_combo_timer, 15
   frames from its grab's PLAYER_ANIM_TREE_START: its first 15, a headstand's climb none, as retail's). SL 5 2P
   (BOT-NAV, l66): its grab's snow (186) at its owner's console alone, 0.5 s (x79) */
#include "engine/collision/hitbox_position.h"
struct CoopTreeNode { /* (tree.cpp's TreeNode) */
    FxVec3 pos;
    dCcPos_c clsn;
    CoopTreeNode *next;
};
typedef char CoopTreeNodeSize[sizeof(CoopTreeNode) == 0x4c ? 1 : -1];
extern CoopTreeNode *s_tree_list_by_variant[5]; /* (tree.cpp: its trees, by variant) */
extern daPly_c::MachineState st_climb;
static void coop_echo_leaves(daPly_c *p, const CoopLinkStepOwn *t) {
    CoopTreeNode **l, *n;
    if (t->st != (u32)&st_climb)
        return;
    if (t->anim == PLAYER_ANIM_TREE_START) { /* (its grab step: its leaves in its first 15 frames, x79) */
        if (t->afr >= 15 << 4)
            return;
    } else if (p->m_speed.y == 0) /* (then its moves) */
        return;
    for (l = s_tree_list_by_variant; l != s_tree_list_by_variant + 5; l++)
        for (n = *l; n != 0; n = n->next)
            if ((((u32)(n->clsn.pos.x - t->x + FX32_CONST(32))) | (u32)(n->clsn.pos.z - t->z + FX32_CONST(32))) >> 18 == 0) {
                p->m_climb_clsn = &n->clsn;
                p->m_attach_offset_y = t->y - n->clsn.pos.y;
                p->spawn_climb_slide_particle();
                p->m_climb_clsn = 0;
                return;
            }
}
#if COOP_NOLS
/* sm64ds-coop (1.4): the others' sticks under our cutscene script (d16). The stage's check_input, before the actors,
   zeroes every controller while a script runs with no message box: the copies' too, whose owners play on (the
   script is ours alone), and their echoes with them, which read their slots (a run's dust, a landing's, a swim's
   pitch: BOT-S3's l50s, a copy at its speed with no dust). Once a frame, at the first copy's echoes (the players run
   by aid, ours not always first: coop_native_order), check_input again as with no script: their sticks and buttons
   as their owners' consoles make them; ours put back as the script left it (its stick, put after check_input) */
extern "C" void _ZN10dScStage_c11check_inputEv(void *); /* (its this unused) */
typedef struct { u32 w[6]; } CoopPadWords; /* (a PadInputState's 24 bytes, in words: g_controller_inputs 8-aligned) */
static s32 s_cut_f;
static void coop_cut_sticks(void) {
    u8 *s = g_running_kuppa_script;
    CoopPadWords k;
    if (s_cut_f == s_sync.F)
        return;
    s_cut_f = s_sync.F;
    if (s == 0 || g_msg_box_open != 0)
        return;
    k = *(const CoopPadWords *)g_controller_inputs;
    g_running_kuppa_script = 0;
    _ZN10dScStage_c11check_inputEv(0);
    g_running_kuppa_script = s;
    *(CoopPadWords *)g_controller_inputs = k;
}
#endif
/* sm64ds-coop (1.4): a copy's swim pitch, as its owner's. st_swim_main's update_swim_pitch runs on it while its truth
   is st_swim, by its owner's stick as it came (frame.inc puts it in its slot, as coop_fx_echo's update_run_dust; slot
   0 after it, as behavior leaves it): its m_prev_angle.x toward it, its m_angle.x, its model's offsets
   (update_swim_tilt there: no floor nor wall in a copy's m_clsn_flags, its m_angle.z left at 0). Its own were 0
   always: drawn flat, and its head (its bubbles' test and place) not where its owner's is: at the surface it stayed
   under the water, bubbles its owner, its head out, never made (the aquarium, DDD's). Flat again out of st_swim
   (its m_prev_angle.x says it: only this puts one on a copy), as change_state leaves a player (a balloon's height:
   coop_g7a_powers puts it back after, in coop_fx_echo). Not flat in st_swim_main's entry step: at most 15 frames
   into the water, its pitch ahead of its owner's that much */
extern daPly_c::MachineState st_swim, st_land, st_fly;
extern daPly_c::MachineState st_grabbed, st_thrown, st_cannon, st_squish;
extern daPly_c::MachineState st_butt_slide, st_stomach_slide, st_no_control;
extern "C" void coop_echo_state_fx(daPly_c *p, u32 aid, u32 st, u32 step); /* (mods/particle_tracker_contents.cpp) */
#include "engine/particle/particle_engine.h"
#include "engine/particle/particle_effect_ids.h"
/* sm64ds-coop (1.4): player_states.cpp's running dust (coop_dust_at: all of a player's 218 but a mega's) and landing
   puff (spawn_mega_landing_puff's, 179): ours made and marked for our copies elsewhere (s_fxev, coop_sync_take), a
   copy's echo's none (s_echo: its owner's, coop_puppet_behavior) */
extern "C" void coop_fx_mark(u32 bits) { /* (after the effect: coop_dust_mine's, coop_mega_dive_mine's, wbt_interface.cpp's
                                          coop_hurt_mine, coop_splash_mine, coop_dive_mine and coop_flow_mine) */
    /* (x156) our running dust only in a frame it made a grain: a console's one emitter of it for every player's, half
       a grain a call (218's rate), its count carried from frame to frame (simpleCallback_c's value: the last frame's
       all this one) over all its calls, ours and our copies'. Its copies make one each (coop_puppet_behavior). BBH 3
       2P and 4P, SL 1 4P (BOT-NAV, l63 to l69): a player's 218 on some consoles alone, 0.5 s */
    if (bits == COOP_FXEV_DUST && g_particle_control->m_running_sliding_dust_callback.value < 0x800)
        return;
    if (s_echo == 0 && g_active_player_slot == 0) /* (ours: not a copy's own code, the credits' players') */
        s_fxev |= (u8)bits;
}
static u8 s_stuck; /* (coop_echo_stuck: bit aid, gone in; bit aid + 4, popped out) */
extern daPly_c::MachineState st_stuck_in_ground;
static u8 s_mwAir; /* (coop_echo_metal: bit aid, in the air there last frame) */
#pragma section coop_ov002 begin /* (l69: its one caller is player_states.cpp, OV002's) */
extern "C" void coop_dust_mine(fx32 x, fx32 y, fx32 z) {
    if (s_echo)
        return;
    ParticleFx::running_sliding_dust_at(x, y, z);
    coop_fx_mark(COOP_FXEV_DUST);
}
/* (30/12, x209) our hurt stars wherever our camera looks: one by an actor out of it (its update for the others alone,
   coop_fx_hide) made no particle here, its mark all the same: seen on every console but the hurt one's. JRB 5 2J,
   Mario hit on the ship's deck, his stars on Luigi's screen alone, 0.5 s (BOT-NAV, l73 and l75) */
extern "C" int coop_fx_hid_swap(int v);
extern "C++" void coop_hurt_mine(u32 pid, fx32 x, fx32 y, fx32 z);
extern "C++" void coop_hurt_seen(u32 pid, fx32 x, fx32 y, fx32 z) {
    int h = coop_fx_hid_swap(0);
    coop_hurt_mine(pid, x, y, z);
    coop_fx_hid_swap(h);
}
/* (30/12, x207: JRB 7 2J, metal Wario down on the wreck's net, 1.2 s at his console alone) a copy's metal (or mega)
   landing under water, st_metal_water_water_main's puff: its owner in the air there last frame, on the ground now. Its
   sound: its owner's own (coop_b0) */
extern daPly_c::MachineState st_metal_water_ground, st_metal_water_water;
static void coop_echo_metal(daPly_c *p, u32 aid, u32 st) {
    u32 b = 1u << (aid & 3), w = st == (u32)&st_metal_water_water, air = s_mwAir;
    s_mwAir = (u8)(w && p->m_is_airborne ? air | b : air & ~b);
    if ((air & b) && !p->m_is_airborne && (w || st == (u32)&st_metal_water_ground)) {
        int m = p->m_is_mega != 0;
        ParticleFx::EffectSystem::new_simple(m ? PTCL_MEGA_GROUND_PUFF_WATER : PTCL_METAL_LAND_PUFF,
            p->m_pos.x, p->m_pos.y + (m ? FX32_CONST(25) : FX32_CONST(50)), p->m_pos.z);
    }
}
/* (30/12, x215: CCM 4 and SSL 4 2J) a copy stuck in the snow or the sand (st_stuck_in_ground): its burst as it goes in
   and as it pops out (st_stuck_in_ground_main's, its end animation at s_stuck_in_ground_pop_out_frames), its owner's
   console alone made them. Its kind its level's, as its owner's m_state_arg there. Its sounds: its owner's own */
static void coop_echo_stuck(daPly_c *p, u32 aid, const CoopLinkStepOwn *t) {
    u32 b = 1u << (aid & 3), s = s_stuck, was = s, an = t->anim, arg;
    if (t->st != (u32)&st_stuck_in_ground) {
        s_stuck = (u8)(s & ~(b | b << 4));
        return;
    }
    s |= b;
    if ((an == PLAYER_ANIM_SDROP_LEG_END && t->afr >= 40 << 4) || (an == PLAYER_ANIM_SDROP_HEAD_END && t->afr >= 30 << 4) ||
        (an == PLAYER_ANIM_SDROP_HIP_END && t->afr >= 36 << 4))
        s |= b << 4;
    if (s == was)
        return;
    s_stuck = (u8)s;
    arg = p->m_state_arg;
    p->m_state_arg = g_current_sublevel == SUBLEVEL_DESERT_LAND ? 1 : g_current_sublevel == SUBLEVEL_RAINBOW_MARIO ? 2 : 0;
    p->spawn_stuck_in_ground_particles();
    p->m_state_arg = (u8)arg;
}
#pragma section coop_ov002 end
extern "C" void coop_puff_mine(daPly_c *p, int raycast) {
    if (s_echo)
        return;
    if (p == g_players[0])
        s_fxev |= COOP_FXEV_PUFF;
    p->spawn_ground_puff_here(raycast);
}
/* (x80) spawn_water_splash's, a mega's: its big dive's sound, its dive marked with it (its big splash unmarked, as a
   mega's dive was). Its copies' spawn_water_splash by its word, a mega's there too: coop_fx_echo's in st_swim,
   coop_puppet_behavior's out of it (x16) */
extern "C" void coop_mega_dive_mine(u32 id, const FxVec3 &v) {
    Audio::play_bank0(id, v);
    coop_fx_mark(COOP_FXEV_DIVE);
}
/* sm64ds-coop (1.4): st_swim_main's bubbles (196, its head 30 under its water: player_states.cpp's coop_new_bubble,
   wbt_interface.cpp's as a session sends no CoopFx), ours marked; a copy's by its owner's word (coop_fx_echo). The
   three in Thumb, as wbt_interface.cpp's coop_new_bubble was: player_states.cpp's calls by BLX, no veneer */
extern "C++" u32 coop_bubble_mine(const FxVec3 &v) {
    /* (30/12, x216) marked only in a call that made one, as the dust's (x156): its emitter's count goes from call to call,
       every swimmer's here in it, so a short dive's one bubble came at its owner's alone (JRB 7 2J, Sunshine 2J) */
    dPa_c *pa = g_particle_control;
    s16 was = pa->m_bubble_callback.value;
    u32 id = ParticleFx::EffectSystem::new_bubble(v.x, v.y, v.z);
    dPa_c::level_c::LevelEmitter *em = pa->m_level.find_emitter(id);
    if (g_active_player_slot == 0 && em != 0 && em->m_emitter->callback_value <= was) /* (ours: not a copy's own code, the
                                                                                         credits' players') */
        s_fxev |= COOP_FXEV_BUBBLE;
    return id;
}
/* (a copy's bubble, its owner's word: coop_fx_echo's) At its head, 30 under its water at least, as its owner's head
   was. Its head here a little higher than its owner's near the surface (each console's own lead and bob) put it out
   of the water: its callback killed it at once. DDD 6 4P and COTMC 1 2P (BOT-NAV, l66): a bubble 2 to 20 under the
   surface on one console, none on the other (x2) */
extern "C" void coop_echo_bubble(const VecFx32 *v) {
    fx32 y = g_water_height - FX32_CONST(30); /* (its slot's, in place for its update: coop_water_height_in) */
    if (v->y < y)
        y = v->y;
    {   /* (x216) one, whatever the count here, the count left as it was */
        dPa_c *pa = g_particle_control;
        dPa_c::level_c::LevelEmitter *em = pa->m_level.find_emitter(pa->m_bubble_system_id);
        s16 was = pa->m_bubble_callback.value, c = em != 0 ? em->m_emitter->callback_value : 0;
        pa->m_bubble_callback.value = 0xfff;
        ParticleFx::EffectSystem::new_bubble(v->x, y, v->z);
        pa->m_bubble_callback.value = was;
        if (em != 0)
            em->m_emitter->callback_value = c;
    }
}
static inline void coop_echo_swim(daPly_c *p, u32 slot, u32 st) { /* (slot: its m_player_no, its pm->slot) */
    u16 *a = (u16 *)&p->m_angle; /* (x, then m_prev_angle's x 6 bytes on: game_actor.h) */
    u8 *s = &g_active_player_slot;
    if (st == (u32)&st_fly) { /* sm64ds-coop (1.4): a copy's flight trail (BOT-S6's Rainbow 2P, 209 on its owner's
                                 console alone): st_fly_main's PTCL_FLY_BODY, in its m_particle1, each frame its speed
                                 is 40 or more, update_fly_motion's from its speeds as its truth's carry them (its
                                 vertical and horizontal ones its speed by its pitch); not its direction (no pitch) */
        s32 h = p->m_horz_speed >> 8, v = p->m_speed.y >> 8;
        if (h * h + v * v >= 640 * 640)
            p->m_particle1 = ParticleFx::EffectSystem::New(p->m_particle1, PTCL_FLY_BODY, p->m_pos.x, p->m_pos.y,
                                                           p->m_pos.z, 0, 0);
    }
    if (st == (u32)&st_swim) {
        *s = (u8)slot;
        p->update_swim_pitch();
        *s = 0;
        s_fx_hid = 0; /* (its bubbles, out of view here, rise into it: coop_fx_hide's off for its echo, next) */
        return;
    }
    if (st == (u32)&st_land) {
        *s = (u8)slot;
        p->spawn_landing_run_dust(); /* (st_land_main's, each frame: its dust, its stick held) */
        *s = 0;
    }
    if (a[3] != 0) {
        s32 *o = &p->m_model_offset_y; /* (its y, then its z: player_actor.h) */
        a[3] = 0;
        a[0] = 0;
        o[0] = 0;
        o[1] = 0;
    }
}
/* sm64ds-coop (1.4): a copy's sleep bubble (Yoshi's), as its owner's. st_wait_main's lying step
   (PLAYER_WAIT_STEP_LYING, its animation PLAYER_ANIM_LIE_WAIT: the step's only one, and only that step's) grows and
   shrinks it on its animation's frames (update_sleep_bubble), from 0 the frame it lies down, a little more at each
   loop's end (m_state_arg 1), drawn from then (m_sleep_stage 2: has_sleep_bubble). A copy runs none of it, and a
   session sends no CoopFx (COOP_FX_HEAD_SLEEP_BUBBLE, coop_player_apply_fx's: before one): its stage 0 always, no
   bubble ever (QA, JRB 1 4P). Here by its truth's animation, on its owner's frames (coop_head_held, above); out of
   it its stage and its bubble 0, as its owner's when it lies down again. As its owner wakes (the lying step's
   PLAYER_ANIM_LIE_END, set there only), its bubble's pop, sound and voice (play_yoshi_wake_up_effect: Yoshi's, out
   of shallow water), not its bubble just gone (G7b) */
/* sm64ds-coop (1.4): Yoshi's fire as its owner breathes it (BOT-NAV's SL 3 2P, l64: 316 and 317 at Yoshi's console
   alone), st_yoshi_power_main's PLAYER_YOSHI_STEP_BREATHE_FIRE: each frame its timer runs, its animation held at its
   frame 4 (its own return before advance_anims), 64 ahead of it and 55 up, its way, in its m_particle1 and 2. By its
   truth's step and timer (its record's speeds, that frame's), its frame 4 on: the frame its animation comes to 4 one
   early (that frame's advance after its test) */
static void coop_echo_fire(daPly_c *p, const CoopLinkStepOwn *t, const CoopSyncV *v) {
    if (t->st != (u32)&st_yoshi_power || v->step != PLAYER_YOSHI_STEP_BREATHE_FIRE || !(v->tm << 17) ||
        t->afr < 4 << 4)
        return; /* (v: its truth's frame's, coop_puppet_behavior; its timer: tm's 15 low bits) */
    const s16 *sc = &FX_SinCosTable_[((u16)p->m_angle.y >> 4) * 2];
    Vector316f d;
    s32 *h = &p->m_particle1;
    u32 id = PTCL_YOSHI_FIRE_A;
    d.x = sc[0], d.y = 0, d.z = sc[1];
    for (; id <= PTCL_YOSHI_FIRE_B; id++, h++)
        *h = (s32)ParticleFx::EffectSystem::New(*h, id, p->m_pos.x + (d.x << 6), p->m_pos.y + FX32_CONST(55),
            p->m_pos.z + (d.z << 6), &d, 0);
}
/* sm64ds-coop (1.4.1, 31/12) a copy's body as its owner's: how flat (issue #70: its m_scale.y in 16ths, in its step,
   coop_sync_take_v; refresh_scale_anim's width, st_squish's own), and its lean (issue #69: the hands that held it
   left theirs on it, for good after a throw): st_thrown_main's in the air, by its speeds; none out of the hands and of
   the water (coop_echo_swim's) */
#pragma section coop_ov002 begin
#pragma push
#pragma thumb on
#pragma dont_inline on
static void coop_echo_flat(daPly_c *p, const CoopLinkStepOwn *t, const CoopSyncV *v) {
    s32 y = FX32_ONE, a = 0;
    if (!p->m_is_mega) {
        if ((v->step & COOP_STEP_FLAT) && t->st != (u32)&st_talk)
            y = (v->step & 0x78) << 5;
        p->m_scale.y = y;
        p->m_scale.x = p->m_scale.z = t->st == (u32)&st_squish ? FX32_ONE : FX32_CONST(1.5) - y / 2;
    }
    if (t->st == (u32)&st_grabbed || t->st == (u32)&st_swim || t->st == (u32)&st_cannon)
        return;
    if (t->mouth & 0x8000) {
        if (t->st == (u32)&st_thrown || t->st == (u32)&st_stomach_slide) {
            a = (s16)(CoreLib::atan2(v->h, v->y) - DEG(90));
            if (a > 12288)
                a = 12288;
            if (a < 0 && t->st != (u32)&st_thrown)
                a = 0;
        }
    } else if ((t->st == (u32)&st_butt_slide && t->anim != PLAYER_ANIM_SLIPED) ||
               (t->st == (u32)&st_stomach_slide && t->anim != PLAYER_ANIM_LOST)) {
        /* (1.4.1, issue #74) sliding on the ground: along the floor here, as its own code does (tilt_to_floor) */
        p->m_angle.x = (s16)-p->get_slope_angle(0);
        p->m_angle.z = (s16)-p->get_slope_angle(-DEG(90));
        return;
    }
    p->m_angle.x = (s16)a;
    p->m_angle.z = 0;
}
#pragma dont_inline reset
#pragma pop
#pragma section coop_ov002 end
static inline void coop_echo_sleep(daPly_c *p, u32 anim, u32 afr) {
    if (anim == PLAYER_ANIM_LIE_WAIT) {
        /* one step of its bubble a frame of its truth's, at its truth's frame (no lag: coop_puppet_behavior), as its
           owner's: none for a frame its truth repeats, those it skipped there, none after a gap (8 on), from there
           on; the loop's end in it (59 to 0: 5, on frames 0 to 3, no steps). A step more at each loop's end grew it
           to 0x4000 (QA's bubble2, l58lean: 0x1a10 there) */
        u32 f = afr >> 4, n = (f - p->m_state_arg) & 63;
        if (p->m_sleep_stage != 2)
            n = 1; /* (its first frame there) */
        p->m_sleep_stage = 2;
        p->m_state_arg = (u8)f; /* (its owner's 1 there: not 0 at the pop's frame, 59; a walk's back at its entry:
                                   coop_fx_echo) */
        if (n - 1 < 8)
            do
                p->update_sleep_bubble();
            while (--n != 0);
    } else {
        if (anim == PLAYER_ANIM_LIE_END && p->m_sleep_stage != 0)
            p->play_yoshi_wake_up_effect(); /* (its stage's 2 the frame before: the wake's first frame) */
        p->m_sleep_stage = 0;
        p->m_sleep_bubble_scale.x = 0;
    }
}
#else
#define COOP_G7A_FREE(p) 0
#endif
int coop_puppet_behavior(daPly_c *p) {
#if !COOP_NATIVE
    s16 ry;
    u16 aid, afr;
    s8 localArea;
    dExtAnm2Model_c *body;
#endif
    CoopSyncMember *pm = coop_sync_member_of(p->m_player_no); /* its console in the session (0: none) */
    if (coop_script_player(p)) {
        /* (issue #63) its health is its number's slot: our copy of another
           player's (health_objects.inc), where retail has it full
           (set_player_globals). Ours too: the credits start on it */
        if (g_game_mode == GAME_MODE_CASTLE_FALL) {
            g_player_health[0] = 2176;
            g_player_health[p->m_player_no] = 2176;
        }
        return COOP_G7A_FREE(p); /* (the cutscene runs it) */
    }
    if (!coop_is_active() || g_game_mode == GAME_MODE_VS || (!COOP_NOLS && coop_native_running() && s_sync.F > COOP_LS_MEET && pm != 0 && pm->stDiff < 2))
        return COOP_G7A_FREE(p); /* in a session: the other player runs its real code (VS), from
                     its spawn frame (a hidden one from before stays hidden till then) */
#if COOP_NOLS /* (x86: one in the session we start over from too, from frame 0, below) */
    if (coop_native_running() && pm != 0 && (s_sync.F > COOP_LS_MEET || pm->pre == 1)) {
#else
    if (coop_native_running() && s_sync.F > COOP_LS_MEET && pm != 0) {
#endif
        /* held (coop_sync_fix): a state our run cannot take (a ledge, a pole,
           a door, met mid-action): no logic of its own till the states meet
           again, where NsFix put it, the owner's animation at its frame
           (its own state's animation showed: a ledge grab stood) */
        /* (the frame this update runs is s_sync.F - 1: the owner's pose after it,
           else the newest one carried on; its head and spine as that
           animation has them, coop_head.cpp) */
        s32 run = s_sync.F - 1;
        const CoopLinkStepOwn *t = &pm->rxr[COOP_NS_AT(run)];
        FxVec3 off;
#if COOP_NOLS
        (void)run;
        t = &pm->rx; /* (no lockstep: its newest truth, carried on by its age: nols.inc) */
        if (t->st == 0 || s_sync.F <= COOP_LS_MEET) { /* none yet: not shown (x97: its f, 16 bits, is below 0 from 32768
                                                          on, 18 min) */
            /* (x86) but one shown in the session we start over from (a newcomer came, 3 and 4 players), its truth
               not here again yet: as it was (its pose, its animation, its place, its eggs, what it holds), drawn,
               none of its code, not parked. One hidden then: not shown, a newcomer's way (pre 2, players.inc) */
            if (pm->pre == 1 && s_sync.F < COOP_PEER_SHOWN && !(p->m_flags & ACTOR_MFLAG_NOT_VISIBLE)) {
                p->prepare_draw(); /* (its matrices and shadow as they were) */
            } else {
                if (pm->pre)
                    pm->pre = 2;
                p->m_flags |= ACTOR_MFLAG_NOT_VISIBLE;
            }
            p->md_cc_ac_pos_c.clear();
            p->m_attack_clsn.clear();
            return 1;
        }
        p->m_flags &= ~ACTOR_MFLAG_NOT_VISIBLE;
        coop_head_held(p, t->st, t->anim, t->afr, t->anim == PLAYER_ANIM_LIE_WAIT ? 0 : coop_nols_lag(pm->aid)); /* (asleep:
                                                                     at its truth's frame, its bubble's steps by it) */
        coop_world_held_puppet(p); /* what its holder's console says it holds, in its hands (coop_world/w_held.inc) */
#else
        if (t->f != (s16)run)
            t = &pm->rx;
        coop_head_held(p, t->st, t->anim, t->afr, (s16)((s16)run - t->f));
#endif
        const CoopSyncV *v = &pm->rxv[COOP_NS_AT(t->f)]; /* (its speeds' record of its truth's frame, if it came: v->f) */
        if (coop_sync_talk_stats(t->st) && v->f == t->f && (v->tm & COOP_TM_TALK)) {
            /* its look up (or down) at the one it talks to, as its owner has it */
            p->m_head_rot[0] = (s16)((s8)(u8)v->tm << 8);
            p->m_head_rot[1] = p->m_head_rot[2] = 0;
            p->m_head_rot_mode = 3;
        }
        if (v->f == t->f) {
            coop_sync_once(p, v->tm); /* (what its state's code will find on its way back) */
#if COOP_NOLS
            coop_echo_fire(p, t, v); /* (Yoshi's fire) */
            coop_echo_flat(p, t, v); /* (flattened, thrown) */
#endif
        }
#if COOP_NOLS /* what the world reads of a player, its owner's (G7a: coop_world/w_g7a.inc) */
        coop_cut_sticks(); /* (the copies' sticks under our cutscene, once a frame: before their echoes read them) */
        {   /* sm64ds-coop (1.4): its running dust (218), its landing puff (179) and its bubbles (196) as its owner made
               them, when it made them: its records' word (coop_sync_take), none of its echoes' own. BBH 1, its punches
               at a Boo (BOT-NAV's all45 on l62): its kick's landing puff, st_walk one frame, never seen here; dust its
               echo made alone, BBH 3's too (Luigi's, Yoshi's: its stick from its touch, not its owner's), SL 1's landing
               of one frame. (x17) Those that flipped in its newest record since the one its last frame took (pm->fxev:
               that one's word, its frame's low byte up; coop_sync_merge_member), once: those of records never seen here
               too, a burst's (the link keeps a member's newest alone), two in a frame. THI 3 4P, JRB 5 2P (BOT-NAV, l68,
               l69): a hurt's stars and its puff at its owner's console alone, 0.5 s */
            u32 w = pm->wind;
            s_echo = (u8)(((w ^ pm->fxev) & COOP_FXEV_FLIP) | 1); /* (its echoes' running dust and landing puff none: its
                owner's, below; its bubbles at its head, its hurt stars, its splash and its dive by its owner's word,
                coop_fx_echo) */
            pm->fxev = (u16)(t->f << 8 | w);
        }
        {
            u32 e;
            coop_echo_swim(p, pm->slot, t->st); /* (its swim pitch) */
            coop_echo_sleep(p, t->anim, t->afr); /* (its sleep bubble) */
            coop_echo_state_fx(p, pm->aid | coop_world_lv_fx((dActor_c *)p, COOP_LVFX_FLOW | pm->wind) << 2, t->st,
                               v->step); /* (its stars at a wall, its flame, its sparks; bit 2: its wind's flow, coop_sync_take,
                                            up: not its level's wind floor's, x65, coop_world/w_fx_lv.inc) */
            {   /* (coop_g7a_expose, then its own effects from what its truth shows: wbt_interface.cpp) Its height its
                   truth's there: is_head_underwater's test (a swimmer's rings while its head is out), its water's and
                   floor's probes. COTMC 1 2P (BOT-NAV, l66): a swimmer's rings on the other's console alone, its head
                   out there a little before or after its owner's (x50). Its rings' kind by its horizontal speed, its
                   owner's (tv->h): 0 when its owner's m_prev_vert_speed is (update_swim_water_surface's: its swim
                   speed, split by its pitch). Not by its vertical one, which is neither: 1.5 up as it rises still
                   under the surface (get_water_idle_vert_speed), 0 as it swims along it (update_swim_water_surface
                   pins it). DDD 6 4P (BOT-NAV, l67): moving rings (232) on a still floater's copy, 5.2 s, still ones
                   (233) on a swimmer's, 4.1 s (x50) */
                fx32 y = p->m_pos.y;
                p->m_pos.y = t->y;
                coop_fx_echo(p, pm->aid, t->st, t->afr);
                p->m_pos.y = y;
            }
            coop_echo_metal(p, pm->aid, t->st);
            coop_echo_stuck(p, pm->aid, t); /* (its burst in and out of the snow or the sand) */
            coop_echo_leaves(p, t); /* (its leaves down a tree) */
            e = s_echo; /* (its owner's, again) */
            s_fx_hid = 0; /* (30/12, x217) these by its owner's word wherever our camera looks (coop_fx_hide's off, till its
                update's end): a copy out of it came into view with none of its run's dust, 1.5 s with our own player
                thrown (BoB 4 2J, 218, BOT-NAV, l75 and l76) */
            /* (where its owner made them, its truth's place: the same on every console. Not its copy's, each its own
               lead: BoB 2 4P, Wario's puff around his copy at Luigi's, his copy ahead at Yoshi's, x22) */
            if (e & COOP_FXEV_DUST) {
                /* (x156) a grain, as its owner's made one (coop_fx_mark), whatever this console's count, and the count
                   left as it was: ours by our own calls alone. Not forced and left (G7b): two copies' grains in turn,
                   3P and 4P, every frame ended on one, ours none or two a frame */
                dPa_c *pa = g_particle_control;
                dPa_c::level_c::LevelEmitter *em = pa->m_level.find_emitter(pa->m_running_sliding_dust_system_id);
                s16 v = pa->m_running_sliding_dust_callback.value, c = em != 0 ? em->m_emitter->callback_value : 0;
                pa->m_running_sliding_dust_callback.value = 0x800;
                ParticleFx::running_sliding_dust_at(t->x, t->y, t->z);
                pa->m_running_sliding_dust_callback.value = v;
                if (em != 0)
                    em->m_emitter->callback_value = c;
            }
            if (e & COOP_FXEV_PUFF) {
                FxVec3 q;
                q.x = t->x, q.y = t->y, q.z = t->z; /* (spawn_ground_puff moves it) */
                p->spawn_ground_puff(&q, 0);
            }
            /* (its owner's way into the water out of st_swim: metal, check_water_entry's st_metal_water_ground, or a
               no-control landing; coop_fx_echo's in st_swim alone. JRB 7 2P (BOT-NAV, l64 to l66): metal Wario's dive,
               its splash on his console alone, x16) */
            if ((e & COOP_FXEV_DIVE) && t->st != (u32)&st_swim)
                p->spawn_water_splash(); /* (s_echo still set: its big splash's mark not ours, coop_fx_mark) */
            s_echo = 0; /* (nothing kept across its echoes) */
        }
#endif
        /* (no coop_player_apply_fx: a session sends no CoopFx, the one here is from
           before it: its cap, power-ups, eggs, cylinders) Its body still meets
           the world as its owner's does there (a Goomba into a sleeper),
           where Behavior puts it (below a ledge, above a pole's top), and no
           hit kept for its state's code when it runs again */
#if COOP_NOLS
        coop_world_ride_puppet(p); /* on what its truth stands on, that told as of a rider (G6: coop_world/w_ride.inc) */
#endif
        off.x = off.y = off.z = 0;
        if (t->st == (u32)&st_ledge_hang)
            off.y = p->m_is_mega ? -FX32_CONST(300) : -FX32_CONST(100);
        else if (t->st == (u32)&st_headstand)
            off.y = FX32_CONST(100);
        p->md_cc_ac_pos_c.set_pos_relative_to_actor(off);
        p->md_cc_ac_pos_c.clear();
        p->m_attack_clsn.clear();
        if (p->m_is_body_clsn_enabled) /* (no lockstep: it marks no object here, coop_world/cc.inc) */
            p->md_cc_ac_pos_c.refresh_frame();
#if COOP_NOLS
        /* (1.4.1, issue #72) through a door its animation's own walk is in its place already (start_enter_door's and
           start_unlock_key_door's m_root_motion_mode, at its owner's): taken out of its model here, or it walks twice
           as far, then jumps back. 1: only out of the model (2 would move it) */
        p->m_root_motion_mode = t->st == (u32)&st_no_control && (t->anim == PLAYER_ANIM_DOOR_PUSH ||
                                t->anim == PLAYER_ANIM_DOOR_PULL || t->anim == PLAYER_ANIM_KEY_OPEN);
#endif
        p->prepare_draw(); /* its model, shadow, and what it carries in its hands */
        {   /* Yoshi's tongue cut where its probe met a wall (coop_head_held) or a player (coop_fx_echo's,
               minus), as daPly_c::behavior's after its prepare_draw, which poses the head's bones from
               its animation: at most that long, its rewind shorter (its owner's end_tongue drops its cut,
               the copy's stays till its eat animation ends: held, it stood out at the wall) */
            s32 d = p->m_tongue_hit_dist;
            if (d != 0) {
                fx32 *z = &p->m_models.m_head_models[(p->m_use_alt_body_model << 2) + 3]->data.transforms[3].t.z;
                if (d < 0)
                    d = -d;
                if (*z > (d >>= 3))
                    *z = d;
            }
        }
        return 1;
    }
#if COOP_NATIVE /* (G7a, 27/12: coop_native() is coop_is_active() here, true since the first test: the
                    replication's copy below it never ran) */
    if (p->m_pos.y != COOP_FAR_BELOW) /* no session: no puppet either, the other is not here */
        coop_parked_release(p); /* (parked from here: what it held let go) */
    p->m_pos.y = COOP_FAR_BELOW;
    p->m_flags |= ACTOR_MFLAG_NOT_VISIBLE;
    p->md_cc_ac_pos_c.clear();
    coop_eggs_drop(p); /* nor its eggs (its owner keeps them: they come back at the next meeting) */
    return 1;
#else
    if (coop_native()) { /* no session: no puppet either, the other is not here */
        if (p->m_pos.y != COOP_FAR_BELOW)
            coop_parked_release(p); /* (parked from here: what it held let go) */
        p->m_pos.y = COOP_FAR_BELOW;
        p->m_flags |= ACTOR_MFLAG_NOT_VISIBLE;
        p->md_cc_ac_pos_c.clear();
        coop_eggs_drop(p); /* nor its eggs (its owner keeps them: they come back at the next meeting) */
        return 1;
    }
    if (p->m_opacity == 0)
        p->m_opacity = 31; /* spawned by the session, never faded in */
    localArea = g_players[0] ? g_players[0]->m_area_id : p->m_area_id;
    if (coop_native_running() && pm != 0 && coop_frame_from_16(pm->rx.f) >= 0) {   /* the lockstep's own copy, by frame */
        p->m_pos.x = pm->rx.x; p->m_pos.y = pm->rx.y; p->m_pos.z = pm->rx.z;
        ry = pm->rx.ry; aid = pm->rx.anim; afr = pm->rx.afr;
    } else if (!coop_read_puppet_state(p->m_player_no, (u8)g_current_sublevel, localArea, &p->m_pos.x, &ry, &aid, &afr)) {
        p->m_pos.y = COOP_FAR_BELOW;
        return 1;
    }
    p->m_angle.y = ry;
    p->m_prev_angle.y = ry;
    /* No area: an actor whose area is hidden skips its update, so a puppet
       tagged with the room it was in froze there after a door. */
    p->m_area_id = -1;
    p->m_flags &= ~ACTOR_MFLAG_NOT_VISIBLE;
    if ((u32)(aid << 2) != p->m_char_file_base && aid < 256)
        p->set_anim(aid, 0, FX32_ONE, 0);
    body = p->m_models.m_body_models[p->get_body_model_id(p->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    body->curr_frame = (fx32)((u32)afr << 8);
    coop_player_apply_fx(p);
    p->prepare_draw();
    return 1;
#endif
}

/* Talking (st_talk) under native sync. The message box is this console's
   own: it opens only for its own player, and the camera follows only it.
   When the box closes the talker goes on, but at the same frame everywhere:
   each console counts its closed boxes into its lockstep input, and a
   talker waits for its own slot's count to change. */
int coop_talk_local(daPly_c *p) {
    return !coop_native_running() || p->m_player_no == 0;
}
extern "C" u8 coop_talk_base(daPly_c *p, u8 now); /* (a talk begun late here: its owner's count, coop_talk.cpp) */
void coop_talk_opened(daPly_c *p) {
    if (p->m_player_no < COOP_MAX_PLAYERS)
        s_sync.talkBase[p->m_player_no] = coop_talk_base(p, s_sync.msgNow[p->m_player_no]);
}
/* coop_talk.cpp: a scene step its talker's console ended (the Buddy's camera
   pans) goes out as a closed box, and each console reads a slot's count */
extern "C" void coop_talk_bump(void) { s_sync.msgSeq++; }
extern "C" int coop_talk_message_now(int slot) { return s_sync.msgNow[slot & (COOP_MAX_PLAYERS - 1)]; }
#if !COOP_NOLS /* (no lockstep: coop_talk_step's only, itself lockstep only) */
extern "C" void coop_talk_set_base(int slot, u8 b) { s_sync.talkBase[slot & (COOP_MAX_PLAYERS - 1)] = b; }
#endif
int coop_talk_waiting(daPly_c *p) {
    if (!coop_native_running() || p->m_player_no >= COOP_MAX_PLAYERS)
        return g_msg_box_open != 0;
    return s_sync.msgNow[p->m_player_no] == s_sync.talkBase[p->m_player_no];
}
/* Whose buttons start a talk: under native sync the talker's own record
   (a sign runs its update outside the players', with slot 0 = this console). */
int coop_input_slot(daPly_c *p, int active) {
    return coop_native_running() ? p->m_player_no : active;
}

/* The owl: its message and the camera's carry follow only its own player;
   a camera's transition never times a player in a session. */
#include "game/camera/camera.h"
extern dCamera_c *g_camera;
#include "menu/message/message_screen.h"
int coop_camera_wait(void) {
    return !coop_native_running() && (g_camera->m_flags & CAMERA_FLAG_TALK_RESTORE) != 0;
}
/* The ground pound's camera shake (st_ground_pound_main): retail shakes only
   when the pound lands within `strength` of the camera. In a session the
   other player's pound also shakes ours, as strongly as our own pound would
   (measured from our player, which our camera follows). Render-only. */
void coop_pound_shake(dCamera_c *cam, const FxVec3 *point, int strength) {
#if COOP_NOLS
    coop_fx_mark(COOP_FXEV_POUND); /* (ours: its copies' sound and dust, wbt_interface.cpp's coop_echo_pound) */
#endif
    cam->shake_from_point(point, strength);
    if (coop_native_running() && g_players[0] != 0 && point != &g_players[0]->m_pos &&
        coop_other_slot((const u8 *)point - ((const u8 *)&g_players[0]->m_pos - (const u8 *)g_players[0])))
        cam->shake_from_point(&g_players[0]->m_pos, strength);
}
void coop_owl_message(daPly_c *p) {
    coop_talk_opened(p);
    if (!coop_talk_local(p))
        return;
    DialogMessage::open_message(163);
    g_camera->set_look_target_state(p->m_player_no, 0);
}
void coop_owl_carry(daPly_c *p) {
    if (coop_talk_local(p))
        g_camera->set_carried_state(p->m_player_no);
}

#include "menu/core/menu_work.h"
extern "C" void coop_set_save_select_green(int enabled);
static int coop_menu_no_solo(int result); /* (the end of this file) */
extern "C" void coop_four_menu(void); /* (coop_four.cpp) */
extern "C" int coop_my_lobby_char(void);
