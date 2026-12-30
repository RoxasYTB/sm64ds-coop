/* coop_world.cpp's part (classes.inc includes it): the races (WP-R, INVENTAIRE-1.4.md §4).
   Koopa the Quick (BoB, THI) with his flag, the racing penguin (CCM's slide),
   the slide's own timer star (the Princess's Secret Slide) and the slide's
   jingle spot (CCM's slider manager).

   - The racer is its launcher's: the console whose player said yes claims it
     at the talk's start (coop_world_claim), its racer runs retail there, its
     snapshots go everywhere (COOP_WCF_ALWAYS). The others' racer runs retail
     too, as a prediction: started by the launcher's START at its path's
     start, then pulled to the launcher's (place, path point, speed).
   - Only our own player talks to a racer here (closest_player is ours while
     it waits): never a puppet. A racer someone else has (talking, racing,
     done) does not talk to us before its result; one that lost a claim says
     no to us.
   - Each player has his own timer (g_race_timer runs on each console for its
     own player): started at START, stopped at its own player's flag, or at
     the racer's end. Our player at the flag, or at the penguin's goal, before
     the racer is there on our screen: TOUCH, to the launcher's console, which
     decides the winner (its racer's end; a TOUCH that comes in before its
     result is shown still counts), then RESULT.
   - The star comes out on the launcher's console (retail, after the result)
     and goes out (STAR): the others put the same one, once (none if one of
     that id is out already). The slide's star (21 s): out where its player
     ended, the others get it (a COOP_WEV_LEVEL, key COOP_WR_K_SLIDE), and a
     second finisher under 21 s gets none while one is out.
   - A member who comes into the level: the launcher's console tells it the
     race again (OWN, START, TOUCH, RESULT): its racer goes on from there.
   - The slider manager is each player's own (its jingle at the spot); a
     KILL from another console while ours plays it puts the music back.

   Where it runs: each race in its own level's overlay (CORE-API.md §10,
   coop_world/w_race_lv.inc, one copy a level: Bob-omb Battlefield and the
   Tiny-Huge Island, Koopa; Cool, Cool Mountain's slide, the penguin and the
   slider manager; the Princess's Secret Slide, its star). Resident: what
   race_timer.inc calls at our player's goal on the slide (coop_wr_slide_star),
   the race's state (s_wr, 36 bytes) and the helpers the copies share. Its hooks: the racers' behavior (daRNk_c,
   daRFlag_c in ov062, daPgRcer_c in ov019) in each frame of their level, its
   first two words kept to run the retail body. Nothing in the ITCM. */
#include "game/actors/npc/koopa_the_quick.h"
#include "game/actors/npc/koopa_race_flag.h"
#include "game/actors/npc/racing_penguin.h"
#include "game/actors/trigger/ice_slide_manager.h"
#include "game/actors/item/power_star.h"
#include "game/actors/item/coin.h" /* (WP-C: the slide's blue coin, w_race_lv.inc; here, outside every level's section) */
#include "game/stage/course_timer.h"
#include "game/player/player_dialog_ids.h"
#include "engine/file/shared_file_ref.h"
#include "audio/sound_player.h"
#include "audio/sound_ids.h"
#include "nitro/os/os_cache_ops.h"
#include "game/stage/area_ids.h"

extern "C" {
extern daPly_c *g_closest_player_cache; /* closest_player's answer, this actor (0: none yet) */
extern u8 g_msg_choice_result;
extern u8 g_game_paused;
extern u8 g_show_race_timer;
extern CourseTimer g_race_timer;
extern s8 g_current_sublevel;
void coop_race_since(u32 frames); /* (coop_native/race_timer.inc) our timer, running, at that many frames */
}
extern AnimationFileRef g_r_nk_nokonoko_walk_st_animation_file; /* (ov062) Koopa's run start */
extern AnimationFileRef gda_r_nk_nokonoko_wait1_animation_file; /* (ov062) his idle (on_create's) */
void play_bank3_sound_at_position(u32 id, const FxVec3 *pos);

#define COOP_WR_C_START  0x30 /* (COOP_WEV_CLASS on the racer) its race began: arg[1] the launcher, arg[2..3] the clock then */
#define COOP_WR_C_TOUCH  0x31 /* arg[1]'s player at the end first (the flag, the goal): arg[2..3] the clock then */
#define COOP_WR_C_RESULT 0x32 /* its result, shown: arg[1] 1 the players won, 0 the racer */
#define COOP_WR_C_STAR   0x33 /* its star out: arg[1] its param, arg[2..7] x, y, z (units) */
#define COOP_WR_C_DROP   0x34 /* (B 28/12, Koopa) its launcher's race gone there (its level begun anew): over everywhere */
#define COOP_WR_C_END    0x35 /* (x114, Koopa) at his end on the decider's screen: arg[1] its console, arg[2..3] the race's frames */
#define COOP_WR_C_LAND   0x37 /* (x226, Koopa) his landing from a jump of the race, his decider's: its dust */
#define COOP_WR_C_ASK    0x36 /* (x148 Koopa, x187 the penguin) a console its race is not told to (its snapshot says
                                 launched): told again */
#define COOP_WR_K_SLIDE  0x38 /* (COOP_WEV_LEVEL key, HOOKS.md wpr-level) the slide's star out: arg[1] its param, arg[2..7] x, y, z */
#define COOP_WR_SLIDE_PARAM 0x42 /* the slide's star (daPly_c::check_ground_events) */

#define COOP_WR_NK_JUMP 3   /* ...RACE_STEP_JUMP */
#define COOP_WR_NK_RUN 2    /* daRNk_c state_race's steps: RACE_STEP_RUN */
#define COOP_WR_NK_TALK 2   /* state_show_init_text's INIT_TEXT_STEP_TALK (the answer read) */
#define COOP_WR_NK_RESULT_END 3 /* state_after_race's AFTER_RACE_STEP_WAIT_RESULT_END */
#define COOP_WR_NK_IDLE 4   /* ...AFTER_RACE_STEP_IDLE (the chats) */
#define COOP_WR_NK_CHAT (400 << 12) /* CHAT_DIST */
#define COOP_WR_PG_WAIT 0   /* daPgRcer_c's states (m_action) */
#define COOP_WR_PG_INIT_TEXT 1
#define COOP_WR_PG_RACE 3
#define COOP_WR_PG_FINISH 4
#define COOP_WR_PG_FINAL_TEXT 5
#define COOP_WR_PG_DONE 3   /* SHOW_FINAL_TEXT's step after the answer (no case: it stands) */

/* lab counters (/api/mem at the xMAP's address):
   0 events out 1 events lost (queue full) 2 events in 3 STARTs played here 4 TOUCH out
   5 TOUCH in 6 RESULT out 7 RESULT in 8 STAR out 9 STAR put here 10 STAR not put (one out)
   11 racer snapshots taken 12 ends put by a snapshot 13 answers turned to no 14 slide stars out
   15 slide stars put here 16 slide stars of ours left out (one out) 17 hooks in 18 claims
   19 handed back (a START over our claim) 20 told again (a member came in) 21 jingles ended (KILL) */
#if COOP_LOG
extern "C" u32 g_coop_race_st[24];
u32 g_coop_race_st[24];
#define WRST(i) (g_coop_race_st[i]++)
#else
#define WRST(i) ((void)0) /* (no journal, the release and lean: no counters, no resident buffer) */
#endif
#if COOP_LOG
/* the lab's probe: the racer here, by the level clock (its last 32 frames) */
extern "C" s32 g_coop_race_probe[32][4];
s32 g_coop_race_probe[32][4]; /* clock, state | step << 8 | path point << 16, x, z (units) */
/* 0: result | launched << 8 | applied << 9 | shared << 10 | meDone << 11 | starOut << 12 | decides << 13 |
      kind << 14 | launcher << 16 | the decider's state << 24
   1: its wid | the live stars of its id here << 16   2: our timer (frames) | running << 31   3: the clock */
extern "C" u32 g_coop_race_dbg[4];
u32 g_coop_race_dbg[4];
#endif

/* the racers' code (their actor overlays), the penguin's goal and start (ov019) */
extern "C" char _ZN7daRNk_c8behaviorEv[], _ZN9daRFlag_c8behaviorEv[], _ZN10daPgRcer_c8behaviorEv[];
extern FxVec3 s_race_goal_pos, s_race_talk_pos;
/* the retail bodies (a level copy's coop_wr_hook): a Thumb entry (bx pc; nop: on to ARM), the first two
   words, the jump back. This file is Thumb (coop_world.cpp) and a call to a known address is a bl,
   Thumb to Thumb: hence the entry, and the address with its Thumb bit for a call that interworks
   (lab 25/12: an UNDEFINED there) */
#define COOP_WR_THUMB_TO_ARM 0x46c04778u
#define COOP_WR_BODY(t) ((u32)(t) | 1)

/* ---- resident: what the level copies share, and the slide's star (race_timer.inc) ---- */
static void coop_wr_put_xyz(u8 *d, const FxVec3 *p) {
    coop_w_put16(d + 0, (u32)(p->x >> 12));
    coop_w_put16(d + 2, (u32)(p->y >> 12));
    coop_w_put16(d + 4, (u32)(p->z >> 12));
}
static void coop_wr_get_xyz(const u8 *d, FxVec3 *p) {
    p->x = (s32)(s16)coop_w_get16(d + 0) << 12;
    p->y = (s32)(s16)coop_w_get16(d + 2) << 12;
    p->z = (s32)(s16)coop_w_get16(d + 4) << 12;
}
/* a live star of that id with no id of its own (one put out in the game) */
static daStar_c *coop_wr_star_live(u8 id) {
    dActor_c *a;
    for (a = dActor_c::find_with_actor_id(PROFILE_STAR, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_STAR, a))
        if (((daStar_c *)a)->mStarID == (id & 15) && coop_world_wid(a) == COOP_WID_NONE && !a->should_be_killed)
            return (daStar_c *)a;
    return 0;
}
#if COOP_LOG
static u32 coop_wr_stars(u8 id) { /* (the lab's probe) how many */
    u32 n = 0;
    dActor_c *a;
    for (a = dActor_c::find_with_actor_id(PROFILE_STAR, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_STAR, a))
        if (((daStar_c *)a)->mStarID == (id & 15) && coop_world_wid(a) == COOP_WID_NONE && !a->should_be_killed)
            n++;
    return n;
}
#endif
static void coop_wr_slide_send(const FxVec3 *at) {
    CoopWorldEv e;
    e.type = COOP_WEV_LEVEL;
    e.from = 0;
    e.wid = COOP_WID_NONE;
    e.arg[0] = COOP_WR_K_SLIDE;
    e.arg[1] = COOP_WR_SLIDE_PARAM;
    coop_wr_put_xyz(e.arg + 2, at);
    if (coop_world_send(&e))
        WRST(0);
    else
        WRST(1);
}
/* our player at the slide's goal under 21 s (race_timer.inc): 1 ours comes out (the others get it),
   0 one is out here already (none of ours) */
extern "C" int coop_wr_slide_star(const FxVec3 *at) {
    if (!coop_world_on() || g_current_sublevel != SUBLEVEL_PEACH_SLIDER)
        return 1;
    if (coop_wr_star_live(COOP_WR_SLIDE_PARAM)) {
        WRST(16);
        return 0;
    }
    coop_wr_slide_send(at);
    WRST(14);
    coop_log(550, at->x >> 12, at->y >> 12, at->z >> 12);
    return 1;
}

/* the race here (the level copies'): a racer's first look (coop_wr_follow) starts it; unique ids are
   never used again, so the racer of a level left before is never the one here */
static struct {
    u32 id;          /* the racer we follow (unique_id; 0: none) */
    CoopWid wid;
    u8 kind;         /* 1 Koopa, 2 the penguin */
    u8 st, sp;       /* its state and step after its update here (their changes) */
    u8 launched;     /* its race began (ours, or a START) */
    u8 applied;      /* ...and our racer runs it */
    u8 launcher;     /* (aid) */
    u16 startClk;
    u8 meDone;       /* our player at the end (this race) */
    u8 shared;       /* a player at the end before the racer (players' side) */
    u8 result;       /* 0xff: none yet; 1 the players won, 0 the racer */
    u8 resultOut, starOut;
    u8 rst;          /* the decider's racer state (its last snapshot) */
    u8 choiceSet, choiceKeep;
    u8 meCheat;      /* (the penguin) our player took the shortcut or fell */
    s32 fall;        /* ...its fall, as check_fall_cheat counts it */
    u16 touchClk;    /* (x191, Koopa) the clock as the first player at the flag touched it (shared: 1) */
} s_wr;

static daPly_c *coop_wr_me(void) { return coop_world_player(coop_world_me()); }
static int coop_wr_is_player(const daPly_c *p) {
    int k;
    for (k = 0; k < 4; k++)
        if (p != 0 && g_players[k] == p)
            return 1;
    return 0;
}
static void coop_wr_send(u8 code, const u8 *pay, int n) {
    CoopWorldEv e;
    int k;
    if (s_wr.wid == COOP_WID_NONE)
        return;
    e.type = COOP_WEV_CLASS;
    e.from = 0;
    e.wid = s_wr.wid;
    e.arg[0] = code;
    for (k = 1; k < 8; k++)
        e.arg[k] = k - 1 < n ? pay[k - 1] : 0;
    if (coop_world_send(&e))
        WRST(0);
    else
        WRST(1);
}
static void coop_wr_send_clk(u8 code, u8 aid, u16 clk) {
    u8 p[3];
    p[0] = aid;
    coop_w_put16(p + 1, clk);
    coop_wr_send(code, p, 3);
}
/* a race starts over (ours or a START): nobody at the end yet */
static void coop_wr_race_new(u8 launcher, u16 clk) {
    s_wr.launched = 1;
    s_wr.launcher = launcher;
    s_wr.startClk = clk;
    s_wr.meDone = 0;
    s_wr.shared = 0;
    s_wr.result = 0xff;
    s_wr.resultOut = 0;
    s_wr.meCheat = 0;
    s_wr.fall = 0;
}
/* the racer we follow: a new one (a new visit, or the first look) starts clean */
static void coop_wr_follow(dActor_c *a, u8 kind) {
    if (a->unique_id == s_wr.id)
        return;
    s_wr.id = a->unique_id;
    s_wr.wid = coop_world_wid(a);
    s_wr.kind = kind;
    s_wr.st = s_wr.sp = 0;
    s_wr.launched = s_wr.applied = 0;
    s_wr.launcher = COOP_AID_NONE;
    s_wr.result = 0xff;
    s_wr.resultOut = s_wr.starOut = 0;
    s_wr.meDone = s_wr.shared = 0;
    s_wr.rst = 0;
    s_wr.choiceSet = 0;
    s_wr.meCheat = 0;
    s_wr.fall = 0;
}
/* someone else's racer here: talking with it (its snapshot says), or its race on or done */
static int coop_wr_busy(void) {
    u8 o = coop_world_owner(s_wr.wid), me = (u8)coop_world_me();
    if (s_wr.launched && s_wr.launcher != me)
        return 1;
    return o != COOP_AID_NONE && o != me && s_wr.rst != 0;
}
/* the racer's star from the decider: ours too, once (by the racer: its marker let go, as retail) */
static void coop_wr_star_in(dActor_c *r, const CoopWorldEv *e) {
    u8 param = e->arg[1];
    FxVec3 p;
    coop_wr_get_xyz(e->arg + 2, &p);
    s_wr.starOut = 1;
    if (coop_wr_star_live(param)) {
        WRST(10);
        return;
    }
    if (r != 0 && r->actor_id_value == PROFILE_RACE_NOKO)
        r->untrack_and_spawn_star(((daRNk_c *)r)->m_tracked_star, param & 15, p, (u8)(param >> 4));
    else if (r != 0 && r->actor_id_value == PROFILE_PENGUIN_RACER)
        r->untrack_and_spawn_star(((daPgRcer_c *)r)->m_star_slot, param & 15, p, (u8)(param >> 4));
    else
        dActor_c::spawn(PROFILE_STAR, param, p, 0, -1, -1);
    WRST(9);
    coop_log(540, param, p.x >> 12, p.z >> 12);
}
static void coop_wr_star_out(u8 param, const FxVec3 *p) {
    u8 d[7];
    d[0] = param;
    coop_wr_put_xyz(d + 1, p);
    coop_wr_send(COOP_WR_C_STAR, d, 7);
    s_wr.starOut = 1;
    WRST(8);
    coop_log(541, param, p->x >> 12, p->z >> 12);
}
/* the place only (its turns after the race are its own here: toward our player). Its walking heading kept too:
   take_pos sets it where it was the facing, and behavior() copies it back into m_angle (koopa_the_quick.cpp:251):
   turned to the other console's player till its next TURN step (G7b's review of d9ad403) */
static void coop_wr_take_place(dActor_c *a, const u8 *d, s32 age) {
    s16 y = a->m_angle.y, py = a->m_prev_angle.y;
    coop_world_take_pos(a, d, age);
    a->m_angle.y = y;
    a->m_prev_angle.y = py;
}
/* fn to `to` (ldr pc pair) once its first words are the retail ones w (its overlay there), the
   retail body in tramp (COOP_WR_THUMB_TO_ARM, w's first two, the jump back). A pair to another
   level's copy (its actor overlay kept over a level change, the copy gone): made again from w */
static void coop_wr_hook(void *fn, void *to, const u32 *w, u32 *tramp) {
    volatile u32 *f = (volatile u32 *)fn;
    int i;
    if (f[0] == COOP_ARM_LDR_PC_NEXT) {
        if (f[1] == (u32)to && tramp[0] == COOP_WR_THUMB_TO_ARM)
            return;
        for (i = 2; i < 4; i++)
            if (w[i] != 0 && f[i] != w[i])
                return;
    } else
        for (i = 0; i < 4; i++)
            if (w[i] != 0 && f[i] != w[i])
                return;
    tramp[0] = COOP_WR_THUMB_TO_ARM;
    tramp[1] = w[0];
    tramp[2] = w[1];
    tramp[3] = COOP_ARM_LDR_PC_NEXT;
    tramp[4] = (u32)fn + 8;
    DC_FlushRange(tramp, 20);
    IC_InvalidateRange(tramp, 20);
    f[1] = (u32)to;
    f[0] = COOP_ARM_LDR_PC_NEXT;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
    WRST(17);
}
/* a member came into the level: its race told again by its decider (OWN, START, TOUCH, RESULT) */
static void coop_wr_retell(void) {
    dActor_c *r = s_wr.id != 0 && s_wr.launched ? dActor_c::find_with_id(s_wr.id) : 0;
    if (r == 0 || !coop_world_decides(r))
        return;
    coop_world_give(s_wr.wid, (u8)coop_world_me());
    coop_wr_send_clk(COOP_WR_C_START, s_wr.launcher, s_wr.startClk);
    if (s_wr.shared)
        coop_wr_send_clk(COOP_WR_C_TOUCH, s_wr.launcher, s_wr.touchClk); /* (x191: its time, Koopa's race's) */
    if (s_wr.result != 0xff)
        coop_wr_send(COOP_WR_C_RESULT, &s_wr.result, 1);
    WRST(20);
}
#if COOP_LOG
/* the lab's probe (each frame of a race's level): the racer here, the slide's stars, our timer */
static void coop_wr_probe(void) {
    dActor_c *r = s_wr.id != 0 ? dActor_c::find_with_id(s_wr.id) : 0;
    s64 t;
    if (r != 0) {
        s32 *q = g_coop_race_probe[(u32)coop_world_clock() & 31];
        u32 sp;
        u8 id;
        if (s_wr.kind == 1) {
            daRNk_c *k = (daRNk_c *)r;
            sp = k->m_state | k->m_step << 8 | (k->m_cur_path_pt & 0xff) << 16;
            id = k->mStarID;
        } else {
            daPgRcer_c *p = (daPgRcer_c *)r;
            sp = p->m_action | p->m_action_step << 8 | (p->m_path_node_index & 0xff) << 16;
            id = (u8)((r->create_param >> 8) & 15);
        }
        q[0] = coop_world_clock();
        q[1] = (s32)sp;
        q[2] = r->m_pos.x >> 12;
        q[3] = r->m_pos.z >> 12;
        g_coop_race_dbg[0] = s_wr.result | s_wr.launched << 8 | s_wr.applied << 9 | s_wr.shared << 10 | s_wr.meDone << 11 |
                             s_wr.starOut << 12 | (coop_world_decides(r) ? 1u : 0u) << 13 | (u32)(s_wr.kind & 3) << 14 |
                             (u32)s_wr.launcher << 16 | (u32)s_wr.rst << 24;
        g_coop_race_dbg[1] = s_wr.wid | coop_wr_stars(id) << 16;
    } else
        g_coop_race_dbg[1] = COOP_WID_NONE | coop_wr_stars(COOP_WR_SLIDE_PARAM) << 16; /* (no racer: the slide's star) */
    t = g_race_timer.get_time();
    g_coop_race_dbg[2] = (u32)(t / 17506) | (g_race_timer.m_is_running ? 0x80000000u : 0);
    g_coop_race_dbg[3] = (u32)coop_world_clock();
}
#endif

/* ---- each race in its level's overlay (w_race_lv.inc; their lines in coop_world/lv_pkgs.inc) ----
   Koopa races in two levels (BoB, THI): his part is a copy in each one's overlay, or
   (COOP_WR_NK_RESIDENT 1) once, resident, their two packages pointing at it (both measured: wpr.md) */
#ifndef COOP_WR_NK_RESIDENT
#define COOP_WR_NK_RESIDENT 0
#endif
#if COOP_WR_NK_RESIDENT
#define WR_NS coop_wrnk
#define WR_LEVEL 0
#define WR_NK 1
#define WR_PG 0
#define WR_PSS 0
#define WR_NO_PKG 1
#include "coop_world/w_race_lv.inc"
#endif

#pragma section coop_lv06 begin
#if COOP_WR_NK_RESIDENT
CoopLvPkg coop_lv06_race = {COOP_LV_MAGIC, SUBLEVEL_BOMBHEI_MAP, {0, 0, 0}, coop_wrnk::coop_wr_cls, coop_wrnk::coop_wr_frame, 0, 0, 0, 0, 0};
#else
#define WR_NS coop_wr06
#define WR_PKG coop_lv06_race
#define WR_LEVEL SUBLEVEL_BOMBHEI_MAP
#define WR_NK 1
#define WR_PG 0
#define WR_PSS 0
#define WR_DROP 1 /* (B 28/12, WP-C) its race over everywhere at its racer's return (coop_wr_nk_drop), as in THI */
#include "coop_world/w_race_lv.inc"
#endif
#pragma section coop_lv06 end

#pragma section coop_lv11 begin
#define WR_NS coop_wr11
#define WR_PKG coop_lv11_race
#define WR_LEVEL SUBLEVEL_SNOW_SLIDER
#define WR_NK 0
#define WR_PG 1
#define WR_PSS 0
#define WR_DROP 1 /* (x193) its race over everywhere at its racer's return, as Koopa's */
#include "coop_world/w_race_lv.inc"
#pragma section coop_lv11 end

#pragma section coop_lv24 begin
#if COOP_WR_NK_RESIDENT
CoopLvPkg coop_lv24_race = {COOP_LV_MAGIC, SUBLEVEL_TIBI_DEKA_D, {0, 0, 0}, coop_wrnk::coop_wr_cls, coop_wrnk::coop_wr_frame, 0, 0, 0, 0, 0};
#else
#define WR_NS coop_wr24
#define WR_PKG coop_lv24_race
#define WR_LEVEL SUBLEVEL_TIBI_DEKA_D
#define WR_NK 1
#define WR_PG 0
#define WR_PSS 0
#define WR_DROP 1 /* (B 28/12) its race over everywhere at its racer's return (coop_wr_nk_drop); BoB's too (WP-C) */
#include "coop_world/w_race_lv.inc"
#endif
#pragma section coop_lv24 end

#pragma section coop_lv29 begin
#define WR_NS coop_wr29
#define WR_PKG coop_lv29_race
#define WR_LEVEL SUBLEVEL_PEACH_SLIDER
#define WR_NK 0
#define WR_PG 0
#define WR_PSS 1
#include "coop_world/w_race_lv.inc"
#pragma section coop_lv29 end
