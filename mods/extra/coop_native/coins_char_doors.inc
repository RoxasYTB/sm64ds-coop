/* coop_native.cpp's part: the coin magnet and the character doors. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
extern "C" fx32 coop_coin_mag(const VecFx32 *cs) {
    const dActor_c *a = (const dActor_c *)(const void *)((const u8 *)cs - 116); /* m_cam_space_pos */
#if COOP_OPT_COIN_SNAP
    const s32 *q;
    int i;
    if (!coop_native_running())
        return VEC_Mag(cs);
    if (COOP_HOT.hotF != COOP_HOT.F || COOP_AB_OFF(16384))
        return coop_coin_mag_live(a);
    /* the frame's start positions (coop_hot_frame), the same tests */
    for (q = COOP_HOT.pp[0], i = COOP_HOT.ppN; i > 0; i--, q += 3) {
        s32 dx = a->m_pos.x - q[0], dy = a->m_pos.y - q[1], dz = a->m_pos.z - q[2];
        if ((u32)(dx + (COOP_COIN_NEAR - 1)) >= 2u * COOP_COIN_NEAR - 1 || (u32)(dy + (COOP_COIN_NEAR - 1)) >= 2u * COOP_COIN_NEAR - 1 ||
            (u32)(dz + (COOP_COIN_NEAR - 1)) >= 2u * COOP_COIN_NEAR - 1)
            continue; /* (|d| >= 800 units on one axis) */
        if ((u64)((s64)dx * dx + (s64)dy * dy + (s64)dz * dz) < COOP_COIN_NEAR_SQ)
            return 0;
    }
    return S32_MAX;
#else
    if (!coop_native_running())
        return VEC_Mag(cs);
    return coop_coin_mag_live(a);
#endif
}
#if !COOP_LOG
#pragma section ITCM end
#endif
/* the live players (out of ITCM with COOP_OPT_COIN_SNAP) */
#if !COOP_OPT_COIN_SNAP
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
#endif
static fx32 coop_coin_mag_live(const dActor_c *a) {
    s32 best = S32_MAX;
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        const daPly_c *p = coop_session_player(i);
        s32 dx, dy, dz;
        if (p == 0)
            continue;
        dx = a->m_pos.x - p->m_pos.x;
        dy = a->m_pos.y - p->m_pos.y;
        dz = a->m_pos.z - p->m_pos.z;
        if (dx >= COOP_COIN_NEAR || dx <= -COOP_COIN_NEAR || dy >= COOP_COIN_NEAR || dy <= -COOP_COIN_NEAR ||
            dz >= COOP_COIN_NEAR || dz <= -COOP_COIN_NEAR)
            continue; /* (800 units on one axis: farther than the test, no root) */
        /* Both callers ask < COOP_COIN_MAG_NEAR only: round(sqrt(sq)) <
           COOP_COIN_NEAR, i.e. sq < COOP_COIN_NEAR_SQ. The first one that
           near answers, no root (L8 4P: 0.75 % of the DS time) */
        if ((u64)((s64)dx * dx + (s64)dy * dy + (s64)dz * dz) < COOP_COIN_NEAR_SQ)
            return 0;
    }
    return best;
}
#if !COOP_OPT_COIN_SNAP
#pragma section ITCM end
#endif
/* the character doors (key models 1..3) are the castle's: a course has none,
   and its every link step need not walk the actor list for them */
/* A character door whose character another player is (really) now acts as
   the white door: no change, the Mamma mia (every other console, by its
   state: several Yoshis are fine, Yoshi has no door). Doors mid-swing are
   left alone. (coop_char_doors in mods/Link.cpp, for any number.) */
#include "game/actors/object/door.h"
extern "C" char s_char_change_state[], s_open_close_state[];
/* (issue #48) A player still in a door's sequence (st_no_control: the push,
   the swap, the walk out) keeps the door it went through as it was: a Mario
   who became Yoshi at Mario's door, with another Mario in the session, came
   out in front of a door now white, whose locked message (no rabbit key)
   opened on a player that could not talk: stuck behind the door for good.
   Alone, the door it came out of stays its own character's. */
extern daPly_c::MachineState st_no_control;
#define COOP_DOOR_PASSING(p) ((u32)(p)->m_state == (u32)&st_no_control)
static int coop_doors_giving(const daDoor_c *d); /* (doors.inc) */
/* (issue #54) Each player's character in its record for this frame, by aid
   (frame.inc; 0xff: no player in the level): the same on every console,
   whatever each one's run of the others. A character door gives only what no
   other record holds (coop_door_claim, before the swap: else the empty room).
   Should two records hold one of the three all the same (two consoles'
   swaps within a record's delay, neither one's record in yet; a join
   meanwhile), the lowest aid keeps it, every console alike: the other one's
   own console puts its player back, as the empty room would have left it. */
static u8 s_rec_char[COOP_MAX_PLAYERS];
static u8 s_rec_mine = 3, s_rec_prev = 3; /* our records' character, the one before it */
static void coop_door_claim(daDoor_c *d, const daPly_c *pl) {
    int me = coop_get_local_aid() & (COOP_MAX_PLAYERS - 1), c = d->m_key_model_idx - 1, a, aid;
    if (c < 0 || c > 2 || d->create_param == 13 || pl == 0 || !coop_native_running() || s_sync.F <= COOP_LS_MEET)
        return;
    if (pl->m_character == c)
        return; /* (its own door makes it Yoshi: never taken) */
    aid = pl->m_player_no == 0 ? me : pl->m_player_no <= me ? pl->m_player_no - 1 : pl->m_player_no; /* (coop_slot_of_aid's inverse) */
    for (a = 0; a < COOP_MAX_PLAYERS; a++)
        if (a != aid && s_rec_char[a] == c) {
            d->create_param = 13;
            coop_log(73, s_sync.F, 7, c);
            return;
        }
}
static void coop_rec_chars_end(int me, s32 F) {
    daPly_c *p = g_players[0];
    int c = s_rec_char[me], a, k, b;
    if (F <= COOP_LS_MEET)
        s_rec_mine = s_rec_prev = 3; /* (a new session: what came before it is its own) */
    if (c <= 3 && c != s_rec_mine) {
        s_rec_prev = s_rec_mine;
        s_rec_mine = (u8)c;
    }
    if (c > 2 || p == 0 || p->m_character != c || F <= COOP_LS_MEET)
        return;
    for (a = 0; a < me; a++)
        if (s_rec_char[a] == c) {
            b = s_rec_prev;
            for (k = 0; k < COOP_MAX_PLAYERS; k++)
                if (k != me && s_rec_char[k] == b)
                    b = 3; /* (taken meanwhile: Yoshi) */
            p->set_real_character((u32)b);
            coop_log(73, F, 8, b);
            return;
        }
}
static int coop_char_taken(const CoopRuntime *rt, int c) {
    int a;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopPlayerState *o = &rt->peers[a];
        if (a != rt->localAid && o->magic != 0 && (o->flags & COOP_FLAG_IN_STAGE) && (o->character & 3) == c)
            return 1;
    }
    return 0;
}
extern "C" void coop_char_doors_x(CoopRuntime *rt) {
    dActor_c *a = 0;
    int mine, c, idx, giving;
    static u8 s_turn;
    if (coop_in_course() || g_players[0] == 0 || (s_turn++ & 3) != 0 || COOP_DOOR_PASSING(g_players[0]))
        return; /* (a whole actor-list walk: a tick in 4 is soon enough for a door) */
    mine = ((dActor_c *)(void *)g_players[0])->create_param & 3;
    giving = coop_doors_giving(0); /* (issue #54: a door giving its character: taken too) */
    while ((a = dActor_c::find_with_actor_id(353 /* DOOR */, a)) != 0) {
        daDoor_c *d = (daDoor_c *)a;
        idx = d->m_key_model_idx;
        if (idx < 1 || idx > 3 || d->m_state == s_char_change_state || d->m_state == s_open_close_state)
            continue;
        c = idx - 1; /* the character behind it (s_key_model_characters) */
        a->create_param = (c != mine && (coop_char_taken(rt, c) || (giving >> c & 1) != 0)) ? 13 : (u32)(idx + 8);
    }
}
/* A character door goes (its level's end) with its own create_param back:
   daDoor_c::cleanup_resources unloads the key models of create_param - 7,
   the ones its init loaded from the level's (idx + 8). Left white (13), it
   unloaded kind 6 instead: the character's key (player_key, ~3.7-4.1 KB on
   the root heap) stayed loaded, then lost when the next level's load reset
   its file refs: each level left there, a block per door whose character
   another player is (a Yoshi with Mario, Luigi and Wario: ~12 KB), till the
   heap ran out. dActor_c::before_cleanup_resources' body (mods/game_actor.cpp). */
extern "C" int coop_actor_before_cleanup(dActor_c *a) {
#if COOP_NOLS
    if (a->m_death_table_id < -1)
        coop_world_dyn_end(a); /* (a born one: ours, its DESPAWN, coop_world/w_dyn.inc) */
#endif
    if (a->actor_id_value == 353 /* DOOR */) {
        int idx = ((daDoor_c *)a)->m_key_model_idx;
        if (idx >= 1 && idx <= 3)
            a->create_param = (u32)(idx + 8);
    }
    return a->fBase_c::before_cleanup_resources() != 0;
}
