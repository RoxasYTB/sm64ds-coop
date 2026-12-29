/* coop_native.cpp's part: back at the title (issue #8). Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- back at the title (issue #8, log 255) ----
   A Save & Quit (or a game over) comes back to the title with the co-op
   still active, the link up and the lobby flags set: the next HOST or JOIN
   skipped its reset and the title faded out to a white screen. At each new
   title (not the "YOU ARE" pass through it, autoStart): the link down for
   good (coop_stop_x) and the runtime and link state as at boot, once the
   radio is down (before any HOST / JOIN result is used). */
extern "C" void coop_stop_x(void);
extern "C" int coop_wm_down_wait(int ms);
extern "C" void coop_four_reset(void);
extern "C++" fBase_c *g_current_scene;
static u32 s_title_uid;
static u8 s_title_clear;
static void coop_join_forget(void); /* (below, by s_join_scene) */
extern "C" u8 g_coop_stopped;
u8 g_coop_stopped; /* coop_stop_x ran (practice alone, a lost link, the lobby left): the next title clears */
#pragma section coop_ov007 begin /* (dead, l39: coop_title_quit to coop_menu_hook, OV007's alone: dScDSMT_c's
   behavior and init_resources call coop_menu_hook and coop_title_soft_reset, nothing else; their data above,
   resident: s_title_uid tells a new title from the last one) */
static void coop_title_quit(int result) {
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
    if (g_current_scene != 0 && g_current_scene->unique_id != s_title_uid) { /* a new title */
        s_title_uid = g_current_scene->unique_id;
        if (rt != 0 && rt->active && rt->autoStart == 0) {
            coop_log(255, 1, rt->isHost * 16 + rt->connectedMask, rt->wmState);
            coop_stop_x();
        }
        if (g_coop_stopped)
            s_title_clear = 1;
    }
    if (!s_title_clear)
        return;
    if (coop_wm_down_wait(((u32)(result - 3) <= 2 || result == 7) ? 500 : 0))
        return; /* (the radio not down yet: the next frame) */
    s_title_clear = 0;
    g_coop_stopped = 0;
    if (rt != 0)
        MI_CpuClear8(rt, sizeof(CoopRuntime)); /* (as coop_ensure_rt makes it) */
    coop_four_reset();
    coop_join_forget();
    coop_log(255, 2, 0, 0);
}
#pragma section coop_ov007 end
/* ---- the title after a soft reset ----
   The title's face alternates between Mario and Yoshi on each visit, and a
   soft reset (L+R+START+SELECT, or A on CONNECTION LOST) keeps that choice:
   it can open on Yoshi's face, whose files are the biggest. The co-op
   runtime leaves less heap than the retail game has, and on that path the
   title's blocks end up spread over the root heap's free space. About 50 s
   later the title's next scene needs about 263 KB in one block, gets only
   about 201 KB, and crashes (log 191). The fix starts the title on Mario's
   face, as at power-on. Called in place of clear_soft_reset by
   dScDSMT_c::init_resources (menu_scene.cpp), after the status is set.
   The same once the co-op has run (its runtime set up by a HOST or a JOIN):
   HOST or JOIN turned the face to Yoshi's, and BACK from the rooms screen or
   the host's lobby came back to a title on it. Its next scene then found the
   root heap split (its largest free block 265 KB, 440 KB after power-on) and
   the way back to the title stopped, out of memory, 30 to 90 s later. */
#include "menu/core/settings_screen.h"
extern MenuBootArgs g_dsmt_boot_args;
extern "C" void clear_soft_reset(void);
#pragma section coop_ov007 begin
extern "C" void coop_title_soft_reset(void) {
    if (g_dsmt_boot_args.status == BOOT_STATUS_SOFT_RESET || g_mb_segment_buffer != 0)
        g_dsmt_boot_args.boot_flags &= ~1; /* (next_figure_index: 0 = Mario) */
    clear_soft_reset();
}
int coop_menu_hook(int result) {
    coop_title_quit(result);
    result = coop_menu_no_solo(result);
    if ((u32)(result - 3) <= 2 || result == 7)
        coop_save_lend(0); /* one of our files becomes the current one (a file picked, JOIN's file A) */
    if (coop_is_save_select_green())
        coop_four_menu(); /* R held on the save file: the 4-player mode (coop_four.cpp) */
    if (g_menu_work->pending_choice == 6) { /* VS -> the save selector, co-op host */
        g_menu_work->pending_choice = 9;
        coop_set_save_select_green(1);
    }
    return result;
}
#pragma section coop_ov007 end

/* A view direction both consoles share, for logic that aims at "the camera"
   (a cap or feather popping out of a block): the camera yaw of the player
   nearest to `pos`, as its lockstep record carries it. */
extern "C" short get_angle_to_camera(int i);
static short coop_view_yaw_at(const FxVec3 *pos) {
    int i, best = 0;
    s32 bd = S32_MAX;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = coop_session_player(i);
        s32 dx, dz, d;
        if (p == 0)
            continue;
        dx = (p->m_pos.x - pos->x) >> 12;
        dz = (p->m_pos.z - pos->z) >> 12;
        d = dx * dx + dz * dz;
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return get_angle_to_camera(best);
}

/* dActor_c::spawn's hooks. The '?' block (ov102, fixed size) aims what pops
   out of it with the local camera: a feather gets rot.y = camera + 0x4000
   (fixed here before it spawns), a cap (param 0x12) gets heading = random +
   camera + 0x8000 written after the spawn (fixed at its first update,
   coop_sync_cull, by the difference). */
static s16 s_cap_camera;
static void coop_egg_hook(dActor_c *o); /* the red Yoshi's red shards (below) */
static void coop_silver_tag(dActor_c *o); /* a carried silver star's carrier (below) */
#if COOP_NOLS
/* (B 28/12) A Scuttlebug's death leaves its death id out of the table in retail (daSpd_c::kill_with_coins: a
   walking one destroyed, one of a ceiling back on it): a member coming later had it alive, its decider's console
   without it, none to send it, each newcomer's copy its own way (HMC's entrance, killed before the others came:
   BOT-S2's hmc.4, 13-26 s, 644 apart in 4J). In its own update (its kill, not the level's end: on_pending_destroy,
   daSpd_c's empty one, vtable slot 12 as eggs.inc's), its bit set: a KILL to those here, the blob's row for those
   to come. In a co-op game only, alone in it too (dead and G5, l69: one killed before the others came is that case):
   coop_sync_cull sets s_sync_current out of one as well, and out of the co-op (VS, a game of no co-op) a killed one
   comes back as retail's when its level part is loaded again in the same visit (game_actor.cpp's death bit test,
   the table cleared only at a new level), its coins with it */
void death_table_set_bit(int id); /* (retail, stage_scene.cpp: none for id < 0) */
static void coop_spd_pending_destroy(dActor_c *a) {
    if (s_sync_current == a && coop_is_active() && g_game_mode != GAME_MODE_VS) /* (actor_fixes.inc's test) */
        death_table_set_bit(a->m_death_table_id);
}
#endif
#if COOP_NOLS
extern "C" s16 coop_wcap_spawn_id(u32 profile, dActor_c *parent, u32 param, const FxVec3 *pos); /* (coop_world/w_cap.inc) */
extern "C" void coop_wcap_spawned(dActor_c *o);
#endif
struct SpawnArg { /* d_actor.cpp: the spawn position, its rotation, area and death id */
    void stage_next_spawn(const Vector316 *rot, s8 areaID, s16 death_table_id);
};
extern fBase_c *g_current_scene;
extern "C" dActor_c *coop_spawn(u32 actor_id_value, u32 spawn_param, const FxVec3 *pos,
                                const Vector316 *rot, s8 areaID, s16 death_table_id) {
    int cap = 0;
    dActor_c *o;
#if COOP_NOLS
    int dv;
    u16 dp = 0;
    if (death_table_id < -1)
        death_table_id = -1; /* (a born maker's own id passed on: never its wid, CORE-API.md §11.2) */
#endif
    if (coop_native_running() && g_camera != 0) {
        if (actor_id_value == PROFILE_FEATHER && rot != 0 && (u16)rot->y == (u16)(g_camera->m_angle_y + DEG(90)))
            ((Vector316 *)rot)->y = (s16)(coop_view_yaw_at(pos) + DEG(90));
        cap = actor_id_value == PROFILE_OBJ_MARIO_CAP && (spawn_param & U8_MAX) == 18;
    }
#if COOP_NOLS
    if ((actor_id_value == PROFILE_OBJ_MARIO_CAP || actor_id_value == PROFILE_POWER_UP_ITEM || actor_id_value == PROFILE_FEATHER ||
         actor_id_value - PROFILE_KURIBO < 3u) && death_table_id < 0)
        /* a cap's, a flower's, a feather's, a capped Goomba's copy's id: the same everywhere (coop_world/w_cap.inc) */
        death_table_id = coop_wcap_spawn_id(actor_id_value, COOP_HOT.nsCur, spawn_param, pos);
    dv = coop_world_dyn_spawn(actor_id_value, spawn_param, death_table_id, &dp); /* (a child every console shares:
        its maker's decider makes it, coop_world/w_dyn.inc) */
    if (dv == 1)
        return 0; /* (ONE: made there, our copy comes on its word) */
    g_coop_wdyn_dead = (u8)(dv == 2); /* (DEAD: born dead here, coop_before_init) */
#endif
    ((SpawnArg *)(void *)pos)->stage_next_spawn(rot, areaID, death_table_id);
    o = (dActor_c *)dBase_c::spawn(actor_id_value, g_current_scene, spawn_param, 2);
#if COOP_NOLS
    g_coop_wdyn_dead = 0;
    if (o != 0 && dv == 3)
        coop_world_dyn_new(o, spawn_param, dp); /* (ours: its wid, its word next frame) */
    if (o != 0 && actor_id_value == PROFILE_OBJ_MARIO_CAP)
        coop_wcap_spawned(o);
#endif
#if COOP_DEBUG
    if (o == 0) /* lab: a spawn that failed */
        coop_log(244, s_sync.F, (int)actor_id_value | (o != 0) << 16, pos->x >> 12);
#endif
    if (cap && o != 0) {
        s_cap_fix = o;
        s_cap_camera = g_camera->m_angle_y;
    }
    if (o != 0 && actor_id_value == 9) /* a Yoshi egg */
        coop_egg_hook(o);
#if COOP_NOLS
    if (o != 0 && actor_id_value == PROFILE_SPIDER)
        (*(void (***)(dActor_c *))(void *)o)[12] = coop_spd_pending_destroy; /* (its overlay's vtable, reloaded with it) */
#endif
    if (o != 0 && actor_id_value == PROFILE_SILVER_STAR && death_table_id < 0 && coop_native())
        coop_silver_tag(o); /* a silver star with no death id of its own */
    return o;
}
static void coop_cap_fix(dActor_c *a) {
    if (a != s_cap_fix)
        return;
    s_cap_fix = 0;
    if (a->actor_id_value == PROFILE_OBJ_MARIO_CAP)
        a->m_prev_angle.y = (s16)(a->m_prev_angle.y - s_cap_camera + coop_view_yaw_at(&a->m_pos));
}

/* Independent levels, one save. Each console plays the level it is in; when
   both are in the same one they run it in lockstep (the session), alone the
   other is not there at all. The progress is shared: the save (stars, flags:
   coop_sync_world) always, the counters in a session.

   Every console broadcasts its level state in echoH (a "blob", 3 bytes a
   part: ver 3 | part 5 | 24 bits), with a control part one frame in three
   (part 31: level, blob version, the version of the peer's blob held, can
   meet). The blob: level, coins, red coins, silver stars, star, the level's
   event flags and objects gone (its death table row).

   No reload, no wait at a level start: a console plays its level alone at
   once. When both are in the same level (one arrives where the other plays)
   the session starts there, mid-level (coop_meet_now): the guest begins and
   waits a few frames for the host, which begins as soon as it sees it. What
   one has made gone (collected, killed, broken: the death table) goes on the
   other's side too, the first time at once and then ~1 s late (both run the
   same kills in a session: only a real difference is applied). The arriving
   one takes the other's star when it loads. */
#include "game/scene/scene_base.h"
extern s8 g_next_sublevel, g_return_sublevel, g_checkpoint_sublevel;
extern u8 g_next_star_id, g_current_star_id;
extern s32 s_event_flags;
extern u32 s_actor_death_table[3][16];
s8 get_level_part(s32 level);
dActor_c *coop_find_object(int id);
static u32 *coop_gone_row(void) { /* this level's death table row */
    int part = g_current_sublevel >= 0 ? get_level_part(g_current_sublevel) : 0;
    return s_actor_death_table[part >= 0 && part < 3 ? part : 0];
}
int coop_current_star(void) { return g_current_star_id; }
extern const signed char g_sublevel_level_table[];
static int coop_is_course(int s) { /* a main course: its objects depend on the star */
    return s >= 0 && s < 52 && g_sublevel_level_table[s] >= 0 && g_sublevel_level_table[s] < 15;
}
static int coop_in_course(void) { return coop_is_course(g_current_sublevel); }

#define COOP_BLOB_PARTS 31        /* of 3 bytes (74: health, 75..92: object states); 31 is the control part's index */
static struct {
    u8 me[COOP_BLOB_PARTS * 3];   /* ours */
    u8 meVer, part, tick;
    u16 cool;     /* after a meeting failed: not again for a while (or until the other moves) */
    u8 coolLevel;
} s_blob;
/* Another console's blob, by aid (the 2-player mode: the one other, coop_blob_1). */
struct CoopBlobPeer {
    u8 rx[COOP_BLOB_PARTS * 3];   /* being put together */
    u8 rxVer;
    u32 rxHave;
    u8 have[COOP_BLOB_PARTS * 3]; /* whole */
    u8 haveVer, haveOk;
    u8 pLevel, pVer, pHeld, pHeldOk, pMeet, pCtl; /* its control part */
    u8 pStar;      /* ...its star + 1 (0: not said), with its level: known in a
                      packet or three, its whole blob some 45 later */
    u8 ctlAge;    /* frames since its last control part */
    u8 pNextA, pBossGo; /* (issue #12) the boss arena it goes to, its arena's fight begun (coop_boss_want) */
    /* gone-table sharing */
    u8 shFirst, shVer, shT, shLevel;
    u8 pDdd;         /* (x172) its control part's bits 0-2, COOP_DDD_* (its Dire, Dire Docks as loaded there): a pad byte */
    u32 shPrev[16];  /* its row last seen */
    u32 shPend[16];  /* newly gone over there, applied at the next tick... */
    u32 shOld[16];   /* ...these at this one */
    u8 cntVer;       /* its counters last taken (coop_blob_step) */
    s16 hpCur, hpWant; s32 hpAt; u16 hpN; /* its player's health here / its owner's (coop_health_step) */
};
static CoopBlobPeer s_blob_p[COOP_MAX_PLAYERS];
/* the other console of the 2-player mode; the 4-player mode's code sets the
   one it works for (s_blob_current, coop_blob_for) around the blob code */
static CoopBlobPeer *s_blob_current;
static CoopBlobPeer *coop_blob_1(void) {
    return s_blob_current != 0 ? s_blob_current : &s_blob_p[coop_puppet_to_aid(1) & (COOP_MAX_PLAYERS - 1)];
}
static void coop_blob_for(int aid) { s_blob_current = aid < 0 ? 0 : &s_blob_p[aid & (COOP_MAX_PLAYERS - 1)]; }
static int coop_my_level(void) {
    /* (issue #63) g_game_mode 2: the ending and its credits, from the castle's fall
       (ContinueIfNecessary) to the last script's end. Their levels (the castle
       grounds, then BoB, WF, ... one scene each) are no level of ours: a console
       there met our ending's Mario and ran a session with it. coop_entry_frame
       publishes no level either. */
    if (g_players[0] == 0 || g_next_sublevel >= 0 || g_current_sublevel < 0 || g_game_mode == 2)
        return COOP_NO_LEVEL; /* not playing a level (menus, star select, leaving, the ending) */
    return (u8)g_current_sublevel;
}
/* the other's newest control part says it is out of the session's level
   (0xff as soon as its level change is queued; the hold loop's test) */
static int coop_coin_keeper(int gone) {
    const CoopRuntime *rt = COOP_RT;
    int a, me = coop_get_local_aid(), lv = coop_my_level();
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        if (a == gone)
            continue;
        if (a == me)
            return a;
        if (rt != 0 && (rt->connectedMask & (1u << a)) && s_blob_p[a].pCtl && s_blob_p[a].pLevel == (u8)lv)
            return a;
    }
    return me;
}
static void coop_coin_park_step(void) {
    const CoopRuntime *rt = COOP_RT;
    int a, lv = coop_my_level();
    if (s_coin_park_visit != s_level_visit || lv == COOP_NO_LEVEL)
        return;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        CoopCoinPark *k = &s_coin_park[a];
        u8 at = s_blob_p[a].pLevel;
        if (!k->on)
            continue;
        if (at != COOP_NO_LEVEL)
            k->wait = 0;
        /* (still here, not said yet, on its way (some 8 seconds at most: else
           a menu, the title), or in another part of the course with its
           counters: issue #52) */
        if (rt != 0 && (rt->connectedMask & (1u << a)) && (!s_blob_p[a].pCtl || at == (u8)lv || (at == COOP_NO_LEVEL && ++k->wait != 0) || coop_course_keeps(lv, at)))
            continue;
        k->on = 0;
        coop_log(287, a, k->coins, coop_coin_keeper(a));
        if (coop_coin_keeper(a) != coop_get_local_aid())
            continue;
        g_num_coins[0] = (short)(g_num_coins[0] + k->coins > 255 ? 255 : g_num_coins[0] + k->coins);
        g_num_red_coins[0] = (s8)(g_num_red_coins[0] + k->red > COOP_RED_COINS ? COOP_RED_COINS : g_num_red_coins[0] + k->red);
        g_num_stage_stars[0] = (s8)(g_num_stage_stars[0] + k->stars);
    }
}
/* (B 28/12) the HUD's coins (mods/power_meter.cpp's render_coin_count, out of versus mode). A session's end
   (coop_sync_end) parks the others' counters and zeroes their slots (g_num_players 1). The next session's start
   takes them again from their blobs (fbf66b2); between the two, the HUD showed ours alone. In the Secret Aquarium
   4J (QA, BOT-S6 s69, l54lean), as Mario left with the star, Wario's 23 coins fell to his own 6 for ~3 s. The
   coins still parked now show with ours, in a session too. A counter is parked, its keeper's or back with its
   player (coop_peer_counters unparks it), so it never shows twice. (An int: no extension here, and the HUD's call
   the same code. The red coins as well cost 96 bytes of arena: WP-S's set has them, w_star.inc.) (G7b's review)
   Counted at the call, not at the step: a session's end parks and zeroes a slot at once (coop_sync_end), an arrival
   gives it back and unparks it at once (players.inc), each after this frame's step, so no frame shows a counter
   twice or not at all. The hundred-coin star reads it too (mods/coin.cpp: what the HUD shows brings it out, the
   coordinator and WP-S 28/12; its event bit still one a level here) */
short num_coins(void); /* (C++ names: d_s_stage_methods) */
extern "C" s32 num_vs_stars_obtained(void); /* (stage_scene.cpp) */
/* n and the parked counters' coins (stars 0) or silver stars (stars 1) */
#pragma dont_inline on
static int coop_hud_park(int n, int stars) {
    const CoopCoinPark *k;
    if (s_coin_park_visit == s_level_visit)
        for (k = s_coin_park; k < s_coin_park + COOP_MAX_PLAYERS; k++)
            if (k->on)
                n += stars ? k->stars : k->coins;
    return n;
}
#pragma dont_inline reset
extern "C" int coop_hud_coins(void) { return coop_hud_park(num_coins(), 0); }
/* (WP-S 29/12, x167, WP-C's found) the HUD's silver stars the same (render_silver_stars, and render_red_coins' row
   under them): every player's in the level and the ones still parked. A player gone, the count showed ours alone for
   1 to 3 s till its keeper's fold (at 3 or 4, as long as it was away). Their star's 5 counts what it counts (power_star.cpp) */
extern "C" int coop_hud_stars(void) { return coop_hud_park(num_vs_stars_obtained(), 1); }
/* Our session ends (issue #52). Staying in the level, our counters stay
   ours: the others park them (COOP_SESS_KEEPS in our last record), they come
   back with us when we meet. Leaving it, the game starts them over, or keeps
   them to another part of the same course (a pipe, a fall): kept, they
   counted twice once we met again, ours and the keeper's fold, more red
   coins than there are (one more past 8 froze both consoles, seen on real
   hardware). So they stay with the players who stay, as when we
   leave the course, and ours go once one of them says it folded them
   (its keeper took them there: coop_give_step); if no one is seen
   staying (all on their way out), they go with us. Returns COOP_SESS_KEEPS's
   bit. */
static struct {
    s16 coins;               /* our counters at our last record */
    s8 red, stars;
    u8 on, mask, epoch, gen; /* the players seen staying, by aid; the session */
} s_give;
static int coop_counters_leave(void) {
    const CoopRuntime *rt = COOP_RT;
    int j, mask = 0;
    if (!s_four || rt == 0)
        return 0; /* (the 2-player mode: no last record) */
    if (g_next_sublevel < 0)
        return 1;
    if (!coop_counters_kept())
        return 0; /* (ours start over: the others fold them) */
    for (j = 0; j < s_sync.nm; j++) {
        int a = s_sync.m[j].aid & (COOP_MAX_PLAYERS - 1);
        if (s_sync.m[j].endF < 0 && !s_sync.m[j].lost && (rt->connectedMask >> a & 1) && s_blob_p[a].pCtl && s_blob_p[a].pLevel == (u8)g_current_sublevel)
            mask |= 1 << a; /* (seen in our level, not on its way out) */
    }
    if (mask == 0)
        return 1;
    s_give.on = 1;
    s_give.mask = (u8)mask;
    s_give.epoch = s_sync.epoch;
    s_give.gen = s_sync_generate;
    s_give.coins = g_num_coins[0];
    s_give.red = g_num_red_coins[0];
    s_give.stars = g_num_stage_stars[0];
    return 0;
}
/* Each frame from there (our wipe, the next level): a player seen staying
   that folded ours into its keeper's says so (its records' x->wxf bit 4 +
   our aid, coop_fold_slot's s_folded; WP-S 29/12, x118: with no lockstep
   its frame was no proof, our F and its own 2 to 4 apart: one 2-player
   stayer, its F late, folded ours and ended its session at a frame under
   ours, we kept them too, twice on both HUDs once we met again, the 100
   coins' star early); one that left without, or went elsewhere, did not.
   Ours go at the first (what we had then: we may have met others since,
   another session's ends come and go), stay once none is left (all left
   with us: a fall of two at once), or once the game started them over (we
   went on to another course). */
static void coop_give_step(void) {
    const CoopRuntime *rt = COOP_RT;
    int a, lv;
    if (!s_give.on || rt == 0)
        return;
    lv = coop_my_level();
    if (lv != COOP_NO_LEVEL && lv != s_give.epoch && !coop_course_keeps(s_give.epoch, lv)) {
        s_give.on = 0;
        return;
    }
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopLinkStep *r;
        if (!(s_give.mask >> a & 1))
            continue;
        r = coop_recv_4_link_step(a);
        if (r->magic == 'L' && r->epoch == s_give.epoch && COOP_GEN(r->sess) == s_give.gen && (rt->connectedMask >> a & 1)) {
            if (coop_recv_4_x(a)->wxf >> 4 >> (coop_get_local_aid() & (COOP_MAX_PLAYERS - 1)) & 1) {
                coop_log(322, a, g_num_coins[0], g_num_red_coins[0] * 10 + g_num_stage_stars[0]);
                g_num_coins[0] = (short)(g_num_coins[0] > s_give.coins ? g_num_coins[0] - s_give.coins : 0);
                g_num_red_coins[0] = (s8)(g_num_red_coins[0] > s_give.red ? g_num_red_coins[0] - s_give.red : 0);
                g_num_stage_stars[0] = (s8)(g_num_stage_stars[0] > s_give.stars ? g_num_stage_stars[0] - s_give.stars : 0);
                s_give.on = 0;
                return;
            }
            if (r->sess & 3)
                continue; /* (in the session still, before that frame) */
        }
        s_give.mask &= (u8)~(1 << a);
    }
    if (s_give.mask == 0)
        s_give.on = 0;
}
#if !COOP_NOLS /* (no lockstep: its caller, the hold in frame.inc, is lockstep only) */
static int coop_peer_left(void) {
    return coop_blob_1()->pCtl && coop_blob_1()->pLevel != s_sync.epoch;
}
#endif
