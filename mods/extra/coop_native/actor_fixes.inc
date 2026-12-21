/* coop_native.cpp's part: Lakitu, the per-actor reads, the key rabbit, water, Yoshi's mouth, the puppet. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- the castle grounds' Lakitu (issue #11) ----
   C_JUGEM variant 1 is each console's own (out of the fingerprint and the
   transfer: Coop_SpLvView, Coop_WxMakeOk): the locked main door's message
   sets "Lakitu, come" (event_flags 0x10000) on the reader's console only
   (Coop_FlagsMask). Retail binds the rest to closest_player(): state_hidden
   freezes the nearest player once it is past the bridge, StateFlyToPlayer
   flies to whoever is nearest then and talks to it. With another player
   nearer, the door's reader got no message while Lakitu hovered talking to
   the other's copy (its box never opens on a copy), or the frozen reader
   stayed frozen for good when the other stepped onto the bridge as Lakitu
   came down. Here its nearest player is this console's own, always. */
#include "game/actors/npc/camera_lakitu.h"
static void Coop_JugemPre(dActor_c *a) {
    if (((daC_Jugem_c *)a)->m_variant == 1 && g_players[0] != 0)
        g_closest_player_cache = g_players[0];
}
/* Actor IDs with a case of their own in Coop_NsCull: the cap 0x10d, Whomps
   0xa4/0xa5, the chomp 0xdb, MIP 0xbb, the star 0xb2, players 0xbf, the
   closet 0xb6, MIP's key 0xe5, the race NPCs 0xbc/0x103, the bosses
   (Coop_IsBoss), the door 0x161, the star gate 0x162, the door key 0x11a
   (Coop_WithOther), the talkers 0xb5/0xb7/0xb8/0xb9/0xbd (Coop_TkNpc), the
   cannon 0xcf (Coop_CnnPre), Lakitu 0xeb (Coop_JugemPre), the flower 0x132
   (Coop_FlowerGate, COOP_FIX_FLOWER). Every other actor
   skips those tests at one lookup; their code is out of ITCM. */
static const u32 sNsOwn[12] = {0, 0, 0, 0, 0, 3152281648u, 135692288u, 2080u,
                               75505672u, COOP_FIX_FLOWER ? 1u << (PROFILE_POWER_UP_ITEM & 31) : 0, 0, 6u};
static void Coop_HotOwn(void) { /* (out of ITCM: once) */
    int i;
    for (i = 0; i < 12; i++)
        COOP_HOT.own[i] = sNsOwn[i];
    COOP_HOT.ownOk = 1;
}
static void Coop_NsPre(dActor_c *a);
static int Coop_NsOwnRun(dActor_c *a);
static void Coop_MipPre(dActor_c *a);
static u32 Coop_OtherCam(dActor_c *a);
static int Coop_OtherFar(dActor_c *a);
static s32 Coop_NearD(dActor_c *a);
static int Coop_NsOwnEnd(dActor_c *a, int boss);
static void Coop_FxHide(dActor_c *a, int boss);
#ifndef COOP_DTH4
#define COOP_DTH4 10 /* 3-4 players: the drawing's reach, in 16ths of retail's (16: retail's) */
#endif
#ifndef COOP_LTH4
#define COOP_LTH4 10 /* 3-4 players: the logic view's reach, in 16ths of retail's (16: retail's) */
#endif
/* The per-actor reads' values for the frame about to run (F + 1), taken
   once at the end of its step (Coop_NsStep), the same on every console:
   - reach: the logic's view (and the drawing's, never farther: nothing drawn
     stands still) in 16ths of retail's, from the session's player count
     (the plan's members, sNs.nm: not g_players[], a hidden puppet on some);
   - areas: is_area_showing of the eight areas (the drawing only: a door that
     shows a room during the frame is seen from the next one, as retail's
     actors ahead of it in the list see it);
   - pp[]: the session's players' positions (Coop_CoinMag's near test). */
static void Coop_HotFrame(s32 F) {
    int i, n = 0;
#if COOP_LOG
    COOP_HOT.ab = (u8)(gCoopPerfAB >> 12);
#endif
#if COOP_OPT_REACH
    if (COOP_AB_OFF(4096))
        COOP_HOT.reach = (u8)(sFour && sNs.nm >= 2 ? COOP_LTH4 : 16); /* (v1.3's) */
    else
        COOP_HOT.reach = (u8)(sNs.nm >= 2 ? COOP_REACH4 : sNs.nm == 1 ? COOP_REACH2 : 16);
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
        const daPly_c *p = Coop_SesPly(i);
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
    COOP_HOT.hotF = F + 1;
}
/* An actor with a death id (or a spawned school fish: each console's own,
   out of the fingerprint (Coop_SpOwnView)) draws from a stream of its own
   during its update, seeded by its id and the frame, off the shared one
   (put back by COOP_RNG_BACK at the next actor). */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
static void Coop_NsRng(const dActor_c *a) {
    u32 h = (u32)COOP_HOT.F * COOP_HASH_GOLDEN ^ (a->m_death_table_id >= 0 ? (u32)(u16)a->m_death_table_id : a->unique_id) * COOP_HASH_MIX1 ^ a->actor_id_value;
    h ^= h >> 16;
    h *= COOP_HASH_LOWBIAS1;
    h ^= h >> 15;
    h *= COOP_HASH_LOWBIAS2;
    sRngKeep = g_actor_rng;
    sRngOwn = 1;
    g_actor_rng = (s32)(h ^ h >> 16);
}
#pragma section ITCM end
#if COOP_FIX_WATERH
extern "C" void Coop_WhIn(dActor_c *a); /* (each player's water height, below) */
#endif
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
extern "C" int Coop_NsCull(dActor_c *a) {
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
    if (!COOP_HOT.ownOk)
        Coop_HotOwn();
    own = id < 384 && (COOP_HOT.own[id >> 5] >> (id & 31) & 1);
#if COOP_PERF
    sAcT0 = OS_GetTickLo();
    sAcCur = a;
#endif
    Coop_AnsRestore();
    COOP_RNG_BACK();
    if (sStarPup != 0 && a->unique_id == sStarPup)
        return Coop_StarPup((daStar_c *)a);
    if (own)
        Coop_NsPre(a); /* the cap, Whomps, the chomp */
#if COOP_FIX_WATERH
    if (id == PROFILE_PLAYER || id == PROFILE_CAMERA) /* a player, the camera: its own water height (Coop_WhIn) */
        Coop_WhIn(a);
#endif
    if (!Coop_NativeRunning())
        return 0;
#if COOP_OPT_RNG_LATE
    /* (its own seed only once it runs: an actor the logic's view stops
       below draws nothing; one of ours, or a cap to fix, takes it here) */
    rk = (a->m_death_table_id >= 0 && id != PROFILE_PLAYER) || (id == PROFILE_FISH && a->m_death_table_id < 0);
    if (rk && (own || sCapFix != 0 || COOP_AB_OFF(0x10000))) {
        Coop_NsRng(a);
        rk = 0;
    }
#else
    if ((a->m_death_table_id >= 0 && a->actor_id_value != PROFILE_PLAYER) || (a->actor_id_value == PROFILE_FISH && a->m_death_table_id < 0))
        Coop_NsRng(a);
#endif
    if (sCapFix != 0)
        Coop_CapFix(a);
    sNsCur = a;
    if (own && Coop_NsOwnRun(a))
        return 2;
    thresh = lth = a->m_clip_distance; /* (the logic's: the same on both consoles) */
    far = a->m_far_distance;
#if COOP_OPT_REACH
    if (own)
        boss = Coop_IsBoss(id); /* (a boss keeps retail's reach, as players: its fight never stops) */
    reach = (u32)COOP_HOT.reach - 1 < 15u && id != PROFILE_PLAYER && !boss; /* (0 before the first step, 16: retail's) */
    if (reach) { /* the session's reach (Coop_HotFrame): the logic's view nearer, players' kept */
        u32 k = COOP_HOT.reach;
        lth = (lth >> 4) * (s32)k; /* (no overflow: a clip distance is fx32 >> 3) */
        far = (far >> 4) * (s32)k;
    }
#elif COOP_LTH4 < 16
    if (sFour && sNs.nm >= 2 && id != PROFILE_PLAYER) { /* 3-4 players in the session (the plan's members, the same on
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
    else if (sFour && sNs.nm >= 2 && id != PROFILE_PLAYER) /* 3-4 players: drawn nearer (COOP_DTH4/16 of retail's reach) */
        thresh = thresh * COOP_DTH4 >> 4;
#endif
    /* the camera's view (drawing only); the other player is drawn in any room
       (retail hides whatever stands in a room not shown: one room, ours) */
#if COOP_OPT_AREA_SNAP
    /* (the frame's start flags, Coop_HotFrame: no call to main RAM per actor) */
#define Coop_AreaShown(i)                                                                                    \
    ((u32)(i) < 8u && COOP_HOT.hotF == COOP_HOT.F && !COOP_AB_OFF(32768) ? (COOP_HOT.areas >> (i)) & 1    \
                                                                           : is_area_showing(i))
#else
#define Coop_AreaShown(i) is_area_showing(i)
#endif
    if (a->m_area_id >= 0 && !Coop_AreaShown(a->m_area_id) && !(own && Coop_WithOther(a))) {
        cam = 56;
        a->m_cam_space_pos.x = a->m_cam_space_pos.y = a->m_cam_space_pos.z = S32_MAX;
    } else {
        FxVec3 cs;
        if (a->m_clip_radius != 0) {
            Coop_CamSp(a, &g_view_mtx, &cs); /* (MTX_MultVec43 of the 1/8 position, into cs and m_cam_space_pos) */
        } else {
            cs = a->m_cam_space_pos;
        }
        if (a->m_flags & (ACTOR_MFLAG_CLIP_BEHAVIOR | ACTOR_MFLAG_CLIP_RENDER | ACTOR_MFLAG_NO_FORCE_THINK)) {
            int r = Coop_ClipC(&g_clipper, &cs, a->m_clip_radius, &a->m_clip_result);
            if (r > thresh)
                cam = 24;
            else if (r > a->m_far_distance)
                cam = 16;
            if (id == PROFILE_PLAYER && a != (dActor_c *)g_players[0] && Coop_OtherFar(a))
                cam = 56; /* (players take this branch: the far rule here too) */
        } else if (id == PROFILE_PLAYER && a != (dActor_c *)g_players[0]) {
            cam = Coop_OtherCam(a);
        }
    }
    CamBits(a) = (u8)(cam >> 3);
    /* the logic's view: retail's, from both players' virtual cameras; players
       and bosses from the nearest player, as before */
#if !COOP_OPT_REACH
    if (own)
        boss = Coop_IsBoss(id);
#endif
    if (a->m_flags & (ACTOR_MFLAG_CLIP_BEHAVIOR | ACTOR_MFLAG_CLIP_RENDER | ACTOR_MFLAG_NO_FORCE_THINK)) {
        d = (id != PROFILE_PLAYER && !boss) ? Coop_ViewR(a, &me, far < lth ? far : lth) : Coop_NearD(a);
        if (d > lth)
            logic = 24;
        else if (d > far)
            logic = 16;
        if (COOP_HOT.pre)
            logic = a->m_flags & ACTOR_MFLAG_NOT_VISIBLE; /* (Coop_ViewFrame) */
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
        Coop_NsRng(a);
#endif
    /* an update for the other player alone: a room not shown here, or out of
       this camera and either retail would not run it here (0x10000 / 0x01)
       or our player's view does not hold it. Its new particles go
       (drawing only, Coop_FxHide). */
    if (cam == 56 || ((cam & 8) && ((a->m_flags & (ACTOR_MFLAG_CLIP_BEHAVIOR | ACTOR_MFLAG_NO_FORCE_THINK)) || me > lth)))
        Coop_FxHide(a, boss);
    if (own && Coop_NsOwnEnd(a, boss) == 2) /* the bosses' view, the door */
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
static daPly_c *sMipCatcher;
static u32 sMipUid;
static int Coop_MipIsPlayer(daPly_c *p) {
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
   (Coop_NsCull: before_behavior; Coop_AfterBehavior: taken back, always
   called); a value written by anything else (the water level of Wet-Dry
   World, a star in the water, a level's load) goes to every player, as it
   went to the only one. Between the players' updates the level's objects
   read the session's lowest aid player's (the same on every console); the
   camera (its water line) reads our player's. */
static s32 sWhPly[COOP_MAX_PLAYERS]; /* each slot's */
static s32 sWhWorld;                 /* the value left between the players' updates */
static u8 sWhOk, sWhSave;
static void *sWhCur;                 /* the actor whose update has its value in place */
extern int g_water_height;
static int Coop_WhLowSlot(void) { /* the slot of the session's lowest aid (0: ours, or no session) */
    int k, best = Coop_GetLocalAid(), bs = 0;
    if (!Coop_NativeRunning())
        return 0;
    for (k = 0; k < sNs.nm; k++)
        if (sNs.m[k].aid < best && sNs.m[k].slot < COOP_MAX_PLAYERS && g_players[sNs.m[k].slot] != 0)
            best = sNs.m[k].aid, bs = sNs.m[k].slot;
    return bs;
}
extern "C" void Coop_WhOut(void) {
    if (sWhSave)
        sWhPly[((daPly_c *)sWhCur)->m_player_no & 3] = g_water_height;
    if (sWhSave && (((daPly_c *)sWhCur)->m_player_no & 3) == Coop_WhLowSlot())
        sWhWorld = g_water_height;
    g_water_height = sWhWorld;
    sWhCur = 0;
}
extern "C" void Coop_WhIn(dActor_c *a) {
    int k;
    if (sWhCur != 0)
        Coop_WhOut(); /* (an update with no end call: never, but kept whole) */
    if (!sWhOk || g_water_height != sWhWorld) { /* written by another: everyone's, as alone */
        for (k = 0; k < COOP_MAX_PLAYERS; k++)
            sWhPly[k] = g_water_height;
        sWhWorld = g_water_height;
        sWhOk = 1;
    }
    sWhSave = a->actor_id_value == PROFILE_PLAYER;
    g_water_height = sWhPly[sWhSave ? ((daPly_c *)a)->m_player_no & 3 : 0];
    sWhCur = a;
}

/* ---- a player left in a Yoshi's mouth (issue #7, log 256) ----
   st_in_yoshi_mouth step 0 waits for its eater's swallow (hide_in_yoshi_mouth at
   st_yoshi_power frame 0xa) with no timeout; step 1 already spits it out when
   the eater's mouth holds something else. In a session each console decides
   a lick on its own: a Yoshi copy licking our player here while its owner
   missed is set back by the owner's truth (its st_yoshi_power cleanup empties
   the mouth, no spit), and the player stayed in the mouth for good: frozen,
   no collision, only the level's exit worked. Here (steps 0 and 1): an eater
   whose mouth does not hold it spits it out, as step 1 does. */
extern daPly_c::MachineState st_in_yoshi_mouth; /* st_in_yoshi_mouth */
static void Coop_MouthFree(daPly_c *p) {
    daPly_c *e;
    if ((u32)p->m_state != (u32)&st_in_yoshi_mouth || p->m_state_step > 1)
        return;
    e = p->m_eating_player;
    if (e != 0 && e->m_obj_in_mouth == (dActor_c *)p)
        return;
    Coop_Log(256, sNs.F, p->m_player_no, e != 0 ? 1 : 0);
    p->m_flags &= ~ACTOR_FLAG_IN_MOUTH;
    if (e != 0 && p->be_spit_out())
        return;
    p->m_eating_player = 0;
    p->change_state(st_walk); /* (st_walk: its cleanup gives the collision back) */
}
static void Coop_MipPre(dActor_c *a) {
    if (a->actor_id_value == PROFILE_PLAYER) {
        Coop_MouthFree((daPly_c *)a);
        return;
    }
    if (a->actor_id_value == 187) { /* MIP: out when the records say, not this console's talk */
        daMip_c *m = (daMip_c *)a;
        sNs.keyKeep = g_save_block.file.event_flags;
        COOP_HOT.keySet = 1;
        g_save_block.file.event_flags = (g_save_block.file.event_flags & ~FILE_EVENT_LAKITU_TALK_DONE) | (sNs.keyOn ? 0x20000u : 0);
        if ((a->m_flags & MFLAG_YOSHI_MOUTH_B) && m->m_talk_state == 0 && Coop_MipIsPlayer(a->m_eating_player) &&
            m->m_talking_player != a->m_eating_player) {
            m->m_talking_player = a->m_eating_player; /* in a Yoshi's mouth: the eater talks */
            Coop_Log(254, sNs.F, 1, (int)(a->unique_id & 0xffffff));
        }
        if (m->m_talking_player != 0) {
            sMipCatcher = m->m_talking_player;
            sMipUid = a->unique_id;
        } else if (sMipCatcher != 0 && sMipUid == a->unique_id && (u32)m->m_state == (u32)s_released_state &&
                   !(a->m_flags & MFLAG_YOSHI_MOUTH_B)) {
            dActor_c *k = 0;
            while ((k = dActor_c::find_with_actor_id(229, k)) != 0)
                if (((daObj_Mip_Key_c *)k)->m_mip_unique_id == (s32)sMipUid)
                    break;
            if (k == 0) { /* free, no key of it left: its catcher's freeze ends (finish_conversation's) */
                if (Coop_MipIsPlayer(sMipCatcher) && (sMipCatcher->m_state_flags & PLAYER_SF_HELD_BY_MESSAGE) &&
                    sMipCatcher->get_talk_state() == -1) {
                    sMipCatcher->m_state_flags &= ~PLAYER_SF_HELD_BY_MESSAGE;
                    Coop_Log(254, sNs.F, 3, (int)(a->unique_id & 0xffffff));
                }
                sMipCatcher = 0;
            }
        }
        return;
    }
    { /* OBJ_MIP_KEY loose: to the rabbit's catcher (state_loose reads closest_player) */
        daObj_Mip_Key_c *k = (daObj_Mip_Key_c *)a;
        if (k->m_state == &s_mip_key_loose_state && sMipCatcher != 0 && k->m_mip_unique_id == (s32)sMipUid &&
            Coop_MipIsPlayer(sMipCatcher)) {
            g_closest_player_cache = sMipCatcher;
            if (k->m_state_timer == 1)
                Coop_Log(254, sNs.F, 2, (int)(a->unique_id & 0xffffff));
        }
    }
}
/* Coop_NsCull's cases for its own actor IDs (sNsOwn), in its order. */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static void Coop_NsPre(dActor_c *a) {
    if (a->actor_id_value == PROFILE_OBJ_MARIO_CAP) /* OBJ_MARIO_CAP: who may take it (Coop_CapGate) */
        Coop_CapGate(a);
    if (a->actor_id_value == PROFILE_BATAN || a->actor_id_value == PROFILE_BATANKING) /* BATAN, BATANKING */
        Coop_WhompPlayers(a);
    if (a->actor_id_value == PROFILE_WANWAN && (g_players[1] != 0 || sFour)) /* WANWAN: frees the one it locked */
        Coop_ChompPin(a);
    if (a->actor_id_value == PROFILE_CANNON) /* CANNON: solid while taken, stowed after a shot (coop_cannon.cpp) */
        Coop_CnnPre(a);
    if (a->actor_id_value == PROFILE_C_JUGEM) /* C_JUGEM: the castle grounds' Lakitu, ours only (issue #11) */
        Coop_JugemPre(a);
#if COOP_FIX_FLOWER
    if (a->actor_id_value == PROFILE_POWER_UP_ITEM) /* POWER_UP_ITEM: the mirror room's, Luigi's only (issue #24) */
        Coop_FlowerGate(a);
#endif
#if COOP_DEBUG_LEVEL >= 0
    if (a == (dActor_c *)g_players[0]) /* DEBUG: to Whomp's Fortress (coop_cannon.cpp) */
        Coop_CnnDebugWarp();
#endif
}
#pragma section ITCM end
/* 1: no update */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int Coop_NsOwnRun(dActor_c *a) {
    daPly_c *q1 = g_players[1];
    if (q1 == 0)
        q1 = g_players[2] != 0 ? g_players[2] : g_players[3]; /* (any other player: the talks find which) */
    if (a->actor_id_value == 187 || a->actor_id_value == 229 || a->actor_id_value == PROFILE_PLAYER) /* MIP (the key rabbit), OBJ_MIP_KEY, players (Coop_MipPre) */
        Coop_MipPre(a);
    if (a->actor_id_value == PROFILE_STAR && Coop_StarOther((daStar_c *)a)) /* ACTOR_STAR */
        return 1;
    if (a == (dActor_c *)(void *)g_players[0])
        Coop_LockPly(); /* a lock here: ours reads the neutral record, as on the other console */
    /* A player whose console is in its pause menu stands still, on every
       console at the same frame (the flag rides in the lockstep input);
       the world and the other player go on (before_behavior ignores the
       pause under native sync). */
    if (a->actor_id_value == PROFILE_PLAYER && ((daPly_c *)a)->m_player_no < COOP_MAX_PLAYERS && sNs.slotPaused[((daPly_c *)a)->m_player_no]) {
        daPly_c *pl = (daPly_c *)a;
        pl->md_cc_ac_pos_c.clear();     /* untouchable while paused, and no hit kept for later */
        pl->m_attack_clsn.clear();
        pl->update_player_matrices();   /* its model and shadow still placed for the drawing */
        return 1;
    }
    /* the other's message: its outcome on its console (Coop_OtherTalk acts
       on the other player, the closet and MIP's key only) */
    if (q1 != 0 && (Coop_OtherSlot(a) || a->actor_id_value == 182 || a->actor_id_value == 229) && Coop_OtherTalk(a))
        return 1;
    if (q1 != 0 && (a->actor_id_value == 188 || a->actor_id_value == 259))
        Coop_OtherAnswer(a); /* a race NPC reads the other's answer */
    if (a->actor_id_value >= 181 && a->actor_id_value <= 189 && Coop_TkNpc(a))
        Coop_TkLater(); /* an NPC's talk with the other player (coop_talk.cpp): undone after its update */
    return 0;
}
#pragma section ITCM end
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int Coop_NsOwnEnd(dActor_c *a, int boss) {
    if (boss)
        Coop_BossView(a);
    if (a->actor_id_value == 353) /* DOOR: whichever player reaches it (Coop_DoorStep) */
        return Coop_DoorStep(a);
    if (a->actor_id_value == 354) /* STAR_GATE: the same (coop_door.cpp) */
        return Coop_GateStep(a);
    return 1;
}
#pragma section ITCM end
/* players and bosses: the logic's distance from the nearest player (with
   COOP_OPT_NEARD_SQ out of ITCM: a few calls a frame, one root each) */
#include "msl/msl_core.h"
#if !COOP_OPT_NEARD_SQ
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
#endif
static s32 Coop_NearD(dActor_c *a) {
    s32 d = S32_MAX;
    int i;
#if COOP_OPT_NEARD_SQ
    /* vec3_dist is cstd::sqrt of the square (the same s32 differences, the
       same 64-bit sum: Coop_Sq), a rounding root that never goes down as the
       square goes up: the least root is the least square's. One root. */
    if (!COOP_AB_OFF(8192)) {
        u64 best = ~0ull; /* (no square reaches it: each is under 2^60) */
        for (i = 0; i < COOP_MAX_PLAYERS; i++) {
            daPly_c *p = Coop_SesPly(i);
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
        daPly_c *p = Coop_SesPly(i);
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
   shadow, what it holds (Coop_FarHeld), its new particles. Its logic runs
   as before (Render only draws: player Behavior places bones, matrices and
   the shadow) and the minimap still shows it. Back under COOP_FAR_OFF (no
   flicker at the edge). Not in this console's cannon view (it looks far).
   (perf build: log 78 F far dist at each change) */
#define COOP_FAR_ON 6000
#define COOP_FAR_OFF 5500
static int Coop_OtherFar(dActor_c *a) {
    daPly_c *me = g_players[0];
    s32 lim = (CamBits(a) & 4) ? COOP_FAR_OFF : COOP_FAR_ON;
    if (me != 0 && !g_in_cannon_view && vec3_dist(&a->m_pos, &me->m_pos) > (lim << 12)) {
#if COOP_PERF
        if (!(CamBits(a) & 4))
            Coop_Log(78, sNs.F, 1, vec3_dist(&a->m_pos, &me->m_pos) >> 12);
#endif
        return 1;
    }
#if COOP_PERF
    if (CamBits(a) & 4)
        Coop_Log(78, sNs.F, 0, me != 0 ? vec3_dist(&a->m_pos, &me->m_pos) >> 12 : -1);
#endif
    return 0;
}
static u32 Coop_OtherCam(dActor_c *a) {
    FxVec3 sp, vp;
    if (Coop_OtherFar(a))
        return 56;
    /* retail never clips a player (it is the camera's), this one may well
       be out of view (drawing only) */
    sp.x = a->m_pos.x >> 3;
    sp.y = (a->m_pos.y + FX32_CONST(96)) >> 3;
    sp.z = a->m_pos.z >> 3;
    MTX_MultVec43(&sp, &g_view_mtx, &vp);
    if (g_clipper.clip_sphere(vp, 0x40000, 0) == S32_MAX)
        return 24;
    return 0;
}

static void Coop_EggColour(dActor_c *a);
static int Coop_FarHeld(dActor_c *a);
#if COOP_PERF
static u16 sFxN, sShOff; /* updates with their particles held, shadows left out (log 79) */
#endif
/* the first draw of the frame: the logic is done (once a frame: out of ITCM) */
static void Coop_FirstDraw(void) {
    COOP_RNG_BACK();
    COOP_HOT.rngF = sNs.rngF = sNs.F;
    sNs.rng_a = g_actor_rng;
    sNs.rngB = g_minigame_rng;
    /* the other Yoshi's Behavior wrote its own egg there too (after ours on the host) */
    g_carried_yoshi_egg_params = Coop_EggOf(g_players[0]);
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
    if ((sNs.F & 255) == 0) {
        Coop_Log(79, sNs.F, sFxN, sShOff);
        sFxN = sShOff = 0;
    }
#endif
}
/* Coop_FarHeld from the far players Coop_FirstDraw kept (DTCM: the players'
   own lines are out of the data cache by then, every actor drawn read them);
   the frame's drawing alone (the updates are done: what they hold is set) */
#include "game/actors/item/yoshi_egg.h"
#ifndef COOP_FH_VERIFY
#define COOP_FH_VERIFY 0 /* 1: compared with Coop_FarHeld (log 243, lab) */
#endif
#if COOP_FH_VERIFY
static u16 sFhBad, sFhN;
#endif
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
static int Coop_FarHeldC(dActor_c *a) {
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
    sFhN++;
    if (r != Coop_FarHeld(a))
        sFhBad++;
    if (sFhN >= 4096) {
        Coop_Log(243, sNs.F, sFhBad, sFhN);
        sFhN = sFhBad = 0;
    }
#endif
    return r;
}
extern "C" u32 Coop_NsRenderFlags(dActor_c *a) {
#if COOP_PERF
    sAcR0 = OS_GetTickLo();
    sAcRCur = a;
#endif
    Coop_AnsRestore();
    if (a->actor_id_value == 9) /* a Yoshi egg: the red Yoshi's are red */
        Coop_EggColour(a);
    if (!Coop_NativeRunning())
        return a->m_flags;
    if (COOP_HOT.rngF != COOP_HOT.F) /* (sNs.rngF != sNs.F, from the DTCM) */
        Coop_FirstDraw();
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
       (farAny: some other player is far, Coop_FarHeld's own first test).
       before_render reads 0x20, and 0x08 with the profile's 0x02: only
       CamBits 3 (0x18) needs m_flags, the rest is the bits alone. */
    if (COOP_HOT.farAny && Coop_FarHeldC(a))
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
extern "C" unsigned char g_game_mode;
void Coop_PlyApplyFx(daPly_c *p);
int Coop_PuppetBehavior(daPly_c *p) {
    s16 ry;
    u16 aid, afr;
    s8 localArea;
    dExtAnm2Model_c *body;
    CoopNsMem *pm = Coop_NsMemOf(p->m_player_no); /* its console in the session (0: none) */
    if (!Coop_IsActive() || g_game_mode == 1 || (Coop_NativeRunning() && sNs.F > COOP_LS_MEET && pm != 0 && pm->stDiff < 2))
        return 0; /* in a session: the other player runs its real code (VS), from
                     its spawn frame (a hidden one from before stays hidden till then) */
    if (Coop_NativeRunning() && sNs.F > COOP_LS_MEET && pm != 0) {
        /* held (Coop_NsFix): a state our run cannot take (a ledge, a pole,
           a door, met mid-action): no logic of its own till the states meet
           again, where NsFix put it, the owner's animation at its frame
           (its own state's animation showed: a ledge grab stood) */
        /* (the frame this update runs is sNs.F - 1: the owner's pose after it,
           else the newest one carried on; its head and spine as that
           animation has them, coop_head.cpp) */
        s32 run = sNs.F - 1;
        const CoopLsOwn *t = &pm->rxr[run & 15];
        FxVec3 off;
        if (t->f != (s16)run)
            t = &pm->rx;
        Coop_HeadHeld(p, t->st, t->anim, t->afr, (s16)((s16)run - t->f));
        if (Coop_NsTalkSt(t->st) && pm->rxv[t->f & 15].f == t->f && (pm->rxv[t->f & 15].tm & 0x4000)) {
            /* its look up (or down) at the one it talks to, as its owner has it */
            p->m_head_rot[0] = (s16)((s8)(u8)pm->rxv[t->f & 15].tm << 8);
            p->m_head_rot[1] = p->m_head_rot[2] = 0;
            p->m_head_rot_mode = 3;
        }
        if (pm->rxv[t->f & 15].f == t->f)
            Coop_NsOnce(p, pm->rxv[t->f & 15].tm); /* (what its state's code will find on its way back) */
        /* (no Coop_PlyApplyFx: a session sends no CoopFx, the one here is from
           before it: its cap, power-ups, eggs, cylinders) Its body still meets
           the world as its owner's does there (a Goomba into a sleeper),
           where Behavior puts it (below a ledge, above a pole's top), and no
           hit kept for its state's code when it runs again */
        off.x = off.y = off.z = 0;
        if (t->st == (u32)&st_ledge_hang)
            off.y = p->m_is_mega ? -FX32_CONST(300) : -FX32_CONST(100);
        else if (t->st == (u32)&st_headstand)
            off.y = FX32_CONST(100);
        p->md_cc_ac_pos_c.set_pos_relative_to_actor(off);
        p->md_cc_ac_pos_c.clear();
        p->m_attack_clsn.clear();
        if (p->m_is_body_clsn_enabled)
            p->md_cc_ac_pos_c.refresh_frame();
        p->prepare_draw(); /* its model, shadow, and what it carries in its hands */
        return 1;
    }
    if (Coop_Native()) { /* no session: no puppet either, the other is not here */
        p->m_pos.y = -0x20000000;
        p->m_flags |= ACTOR_MFLAG_NOT_VISIBLE;
        p->md_cc_ac_pos_c.clear();
        Coop_EggsDrop(p); /* nor its eggs (its owner keeps them: they come back at the next meeting) */
        return 1;
    }
    if (p->m_opacity == 0)
        p->m_opacity = 31; /* spawned by the session, never faded in */
    localArea = g_players[0] ? g_players[0]->m_area_id : p->m_area_id;
    if (Coop_NativeRunning() && pm != 0 && Coop_Uf(pm->rx.f) >= 0) {   /* the lockstep's own copy, by frame */
        p->m_pos.x = pm->rx.x; p->m_pos.y = pm->rx.y; p->m_pos.z = pm->rx.z;
        ry = pm->rx.ry; aid = pm->rx.anim; afr = pm->rx.afr;
    } else if (!Coop_ReadPuppetState(p->m_player_no, (u8)g_current_sublevel, localArea, &p->m_pos.x, &ry, &aid, &afr)) {
        p->m_pos.y = -0x20000000;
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
    Coop_PlyApplyFx(p);
    p->prepare_draw();
    return 1;
}

/* Talking (st_talk) under native sync. The message box is this console's
   own: it opens only for its own player, and the camera follows only it.
   When the box closes the talker goes on, but at the same frame everywhere:
   each console counts its closed boxes into its lockstep input, and a
   talker waits for its own slot's count to change. */
int Coop_TalkLocal(daPly_c *p) {
    return !Coop_NativeRunning() || p->m_player_no == 0;
}
extern "C" u8 Coop_TkBase(daPly_c *p, u8 now); /* (a talk begun late here: its owner's count, coop_talk.cpp) */
void Coop_TalkOpened(daPly_c *p) {
    if (p->m_player_no < COOP_MAX_PLAYERS)
        sNs.talkBase[p->m_player_no] = Coop_TkBase(p, sNs.msgNow[p->m_player_no]);
}
/* coop_talk.cpp: a scene step its talker's console ended (the Buddy's camera
   pans) goes out as a closed box, and each console reads a slot's count */
extern "C" void Coop_TkBump(void) { sNs.msgSeq++; }
extern "C" int Coop_TkMsgNow(int slot) { return sNs.msgNow[slot & (COOP_MAX_PLAYERS - 1)]; }
extern "C" void Coop_TkSetBase(int slot, u8 b) { sNs.talkBase[slot & (COOP_MAX_PLAYERS - 1)] = b; }
int Coop_TalkWaiting(daPly_c *p) {
    if (!Coop_NativeRunning() || p->m_player_no >= COOP_MAX_PLAYERS)
        return g_msg_box_open != 0;
    return sNs.msgNow[p->m_player_no] == sNs.talkBase[p->m_player_no];
}
/* Whose buttons start a talk: under native sync the talker's own record
   (a sign runs its update outside the players', with slot 0 = this console). */
int Coop_InputSlot(daPly_c *p, int active) {
    return Coop_NativeRunning() ? p->m_player_no : active;
}

/* The owl: its message and the camera's carry follow only its own player;
   a camera's transition never times a player in a session. */
#include "game/camera/camera.h"
extern dCamera_c *g_camera;
#include "menu/message/message_screen.h"
int Coop_CamWait(void) {
    return !Coop_NativeRunning() && (g_camera->m_flags & CAMERA_FLAG_TALK_RESTORE) != 0;
}
/* The ground pound's camera shake (st_ground_pound_main): retail shakes only
   when the pound lands within `strength` of the camera. In a session the
   other player's pound also shakes ours, as strongly as our own pound would
   (measured from our player, which our camera follows). Render-only. */
void Coop_PoundShake(dCamera_c *cam, const FxVec3 *point, int strength) {
    cam->shake_from_point(point, strength);
    if (Coop_NativeRunning() && g_players[0] != 0 && point != &g_players[0]->m_pos &&
        Coop_OtherSlot((const u8 *)point - ((const u8 *)&g_players[0]->m_pos - (const u8 *)g_players[0])))
        cam->shake_from_point(&g_players[0]->m_pos, strength);
}
void Coop_OwlMsg(daPly_c *p) {
    Coop_TalkOpened(p);
    if (!Coop_TalkLocal(p))
        return;
    DialogMessage::open_message(163);
    g_camera->set_look_target_state(p->m_player_no, 0);
}
void Coop_OwlCarry(daPly_c *p) {
    if (Coop_TalkLocal(p))
        g_camera->set_carried_state(p->m_player_no);
}

#include "menu/core/menu_work.h"
extern "C" void Coop_SetSaveSelectGreen(int enabled);
static int Coop_MenuNoSolo(int result); /* (the end of this file) */
extern "C" void Coop_FourMenu(void); /* (coop_four.cpp) */
extern "C" int Coop_MyLobbyChar(void);
