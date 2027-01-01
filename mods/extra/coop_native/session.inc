/* coop_native.cpp's part: the session: its members, the start, the records merged, the truths, its end. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* The 4-player mode: the session's number from the host's plan (CoopPlan:
   records of an older session in this level are not this one's), our role
   in its world transfer, and the last number we ran (never joined again). */
#define s_four COOP_HOT.four
/* Our input delay: 2 (67 ms) with one other console, its inputs one radio
   hop away; 3 (100 ms) with two or more, a child's reaching the other
   children through the host's relay. The host's own reach every child in
   one hop, but at 2 it kept no room for the others' late frames in a heavy
   level (4P sweep, host at 2: L21 24.7 -> 23.5 fps, holds 164 -> 216; L8,
   L14, L28, L30 alike): 3 for every console there. Each console files its
   own samples by frame (s_link_step_w: a frame skipped or filled again when it
   changes), so the consoles need not use the same one. */
#if COOP_LOG
extern "C" u32 g_coop_perf_ab; /* (the lab's A/B, cmd 5: bit 0x1000000 flips COOP_OPT_LS4_D2) */
#define COOP_LS4_D2_ON (COOP_OPT_LS4_D2 ^ (int)((g_coop_perf_ab >> 24) & 1))
#else
#define COOP_LS4_D2_ON COOP_OPT_LS4_D2
#endif
#define COOP_LS_D() (!s_four || s_sync.nm <= 1 || COOP_LS4_D2_ON ? COOP_LS_DELAY2 : COOP_LS_DELAY)
#if COOP_NOLS
static void coop_nols_gone_in(int aid, const CoopLinkStep *p); /* (nols.inc) */
static void coop_nols_gone_out(CoopLinkStep *o);
static void coop_nols_reset(void);
extern "C" u32 g_coop_nols_st[12];
#endif
static u8 s_sync_generate, s_sync_role, s_sync_generate_done;
static u8 s_sync_pending, s_sync_pending_n; /* 4-player mode: a session given, waiting to see its members (coop_sync_pending_start) */
static u8 s_sync_ahead; /* (no lockstep) by aid: the members gone over before us to the start over the host's plan gives us too */
struct CoopSnd { /* voice.inc's coop_vo, coop_b0, coop_b0p, coop_lps, wbt_interface.cpp's coop_lpp (asm: these
                    offsets; not static, for the last) */
    const FxVec3 *me; /* our player's place (its m_cam_space_pos) at our last record: a sound there is ours */
    u32 se;           /* its newest sound since that record (0: none) */
    u32 vo;           /* ...and voice, + 1 (0: none) */
    u8 vw, pad;       /* our record's 4X: its voice (bits 0-5) and a count (6-7), in cmd[0]; */
    u16 sw;           /* its sound (bits 1-9; bit 0: a step, by its speed) and a count (10-15), in cmdLast */
    u32 sp, lp;       /* its newest step (by its speed) and its loop (its slip) since our last record (0: none) */
    u8 ll, lh;        /* (x179) the loop our last record told (0: none), and the records it is told in yet at least */
    s32 lq;           /* the pitch of its newest loop kept with one (coop_lpp: a pole's slide, the wings) */
} s_snd;
extern "C" int coop_four(void);
extern "C" void coop_recv_4_diag(int F);
#if COOP_LOG
static void coop_diag_4(void);
#else
#define coop_diag_4() ((void)0)
#endif
extern "C" const CoopPlan *coop_plan_4(void);
extern "C" const CoopLinkStep *coop_recv_4_link_step(int aid);
extern "C" const CoopLinkStep4X *coop_recv_4_x(int aid);
static u8 coop_session_on(void) { return (u8)(1 | s_sync_generate << 3); } /* our records' sess (1 in the 2-player mode) */
#define COOP_SESS_KEEPS 4 /* sess bit 2 of a 4-player mode's last record: its counters stay with it, the others park them (coop_counters_leave, issue #52) */
/* p is another console's player here: its g_players slot (1..3), else 0
   (the 2-player mode: g_players[1] alone) */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int coop_other_slot(const void *p) {
    int s;
    if (p == 0)
        return 0;
    for (s = 1; s < COOP_MAX_PLAYERS; s++)
        if ((const void *)g_players[s] == p)
            return s;
    return 0;
}
#pragma section ITCM end
extern "C" int coop_sync_has_slot(int slot);
/* g_players[i] when it plays in our session (the 4-player mode: a console out
   of it has a hidden puppet here at most, not on every member's console) */
/* (coop_sync_has_slot inline, from COOP_HOT: every actor asks it for each slot 0-3) */
static inline daPly_c *coop_session_player(int i) {
    return !s_four || i == 0 || (COOP_HOT.run && COOP_HOT.mem[i] != 0) ? g_players[i] : 0;
}
extern "C" int coop_slot_of_aid(int aid) {
    int local = COOP_RT != 0 ? (int)COOP_RT->localAid : 0; /* (coop_get_local_aid's own read, here: a door asks 4 a frame) */
    if (aid == local)
        return 0;
    return aid < local ? aid + 1 : aid;
}
/* A member's records and our run of its player, empty (a new session). */
static u8 s_sync_merge_all = 1; /* (coop_sync_merge) */
/* sm64ds-coop (1.4): our wind's flow (231), our running dust (218), our landing puff (179), our bubbles (196), our hurt
   stars (203 and 204, 201 and 202), our splash (223) and our dive's (206, 207, 221) this frame, for our copies
   elsewhere (the record's rng, coop_sync_take): theirs as we made them, when we made them, theirs of their echoes
   none (s_echo, coop_puppet_behavior: coop_dust_mine, coop_puff_mine, coop_bubble_mine, coop_hurt_mine,
   coop_splash_mine, coop_dive_mine, coop_flow_mine; a copy's bubbles, stars and splashes in coop_fx_echo). The flow
   kept from its newest record till the next (pm->wind), the others once (COOP_FXEV_*: coop.h) */
extern "C" u8 g_coop_fx[4]; /* (one address for both in coop_dust_mine, coop_puff_mine: G7b; [1] wbt_interface.cpp's too) */
u8 g_coop_fx[4];
#define s_fxev g_coop_fx[0]
static u8 s_fxl[2]; /* (x210) the bits flipped in our last two records (coop_sync_take) */
#define s_echo g_coop_fx[1] /* (in its copy's echoes its owner's effects, and bit 0: coop_puppet_behavior) */
#define s_fxo1 g_coop_fx[2] /* (x17) our effects' flips (COOP_FXEV_FLIP: coop_sync_take) */
static void coop_sync_member_clear(CoopSyncMember *pm, int aid, int slot) {
    int i;
    s_sync_merge_all = 1;
    MI_CpuClear8(pm, sizeof(CoopSyncMember));
    pm->aid = (u8)aid;
    pm->slot = (u8)slot;
    pm->last = COOP_LS_MEET - 1; /* (its records before the meeting are never read) */
    pm->ack = COOP_LS_MEET - 1;
    for (i = 0; i < COOP_NS_RING; i++) {
#if COOP_NOLS
        pm->rxr[i].f = pm->rxv[i].f = -1;
#else
        pm->hist[i].f = pm->rxr[i].f = pm->hv[i].f = pm->rxv[i].f = -1;
        pm->rngF[i] = -1;
#endif
    }
    pm->rx.f = -1;
    pm->rxDone = -1;
    pm->endF = -1;
}
/* The session's members: every other console, in aid order, its player in
   the g_players slot coop_puppet_to_aid gives it. (Two consoles: one member,
   slot 1.) */
static void coop_hot_member(void);
static void coop_sync_members(void) {
    int k, slot;
    for (k = 0; k < COOP_MAX_PLAYERS; k++)
        COOP_HOT.scan[k] = s_sync.scan[k] = (u8)coop_slot_of_aid(k);
    s_sync.nm = 0;
    for (k = 0; k < COOP_NS_MEMS; k++)
        coop_sync_member_clear(&s_sync.m[k], 255, 255);
    if (s_four) { /* the 4-player mode: the consoles the plan gives our session's number */
        const CoopPlan *pl = coop_plan_4();
        int me = coop_get_local_aid();
        for (k = 0; k < COOP_MAX_PLAYERS && s_sync.nm < COOP_NS_MEMS; k++)
            if (k != me && (pl->pl[k] >> 3) == s_sync_generate) {
                coop_sync_member_clear(&s_sync.m[s_sync.nm], k, coop_slot_of_aid(k));
                s_sync.nm++;
            }
        coop_hot_member();
        return;
    }
    for (slot = 1; slot < COOP_BC_PLAYERS && s_sync.nm < COOP_NS_MEMS; slot++) {
        coop_sync_member_clear(&s_sync.m[s_sync.nm], coop_puppet_to_aid(slot), slot);
        s_sync.nm++;
    }
    coop_hot_member();
}
/* The member whose player is in g_players slot `slot` (0: none). Slots
   0-3 from COOP_HOT.mem, made again whenever the members change (only
   coop_sync_members and coop_sync_drop change them). */
static void coop_hot_member(void) {
    int k;
    for (k = 0; k < COOP_MAX_PLAYERS; k++)
        COOP_HOT.mem[k] = 0;
    for (k = s_sync.nm - 1; k >= 0; k--)
        if (s_sync.m[k].slot < COOP_MAX_PLAYERS)
            COOP_HOT.mem[s_sync.m[k].slot] = (u8)(k + 1);
}
/* (out of ITCM: the per-actor askers read COOP_HOT.mem themselves) */
static CoopSyncMember *coop_sync_member_of(int slot) {
    int k;
    if ((u32)slot < COOP_MAX_PLAYERS)
        return COOP_HOT.mem[slot] != 0 ? &s_sync.m[COOP_HOT.mem[slot] - 1] : 0;
    for (k = 0; k < s_sync.nm; k++)
        if (s_sync.m[k].slot == slot)
            return &s_sync.m[k];
    return 0;
}
#if COOP_DEBUG
static void coop_lab_warp_clear(void);
#else
#define coop_lab_warp_clear() ((void)0)
#endif
static u8 s_folded; /* (issue #52, x118) by aid: the leavers this session whose counters we folded (coop_fold_slot);
                       x->wxf's bits 4-7, its leaver's proof (coop_give_step) */
static void coop_sync_reset(void) {
    int i;
    coop_lab_warp_clear(); /* (a lab teleport still due: not into the next level) */
    s_folded = 0;
    s_four = (u8)(coop_four() != 0);
    if (!s_four)
        s_sync_generate = s_sync_role = 0;
    s_sync.phase = 1;
    coop_hot_run();
    s_sync.ordered = 255; /* a new session: the guest's order is set again */
    s_cap_fix = 0;
    s_sync.epoch = (u8)g_current_sublevel; /* both consoles in this level meet on this key */
    s_sync.desync = 0;
    s_sync.keyOn = COOP_HOT.keySet = 0;
    COOP_HOT.F = s_sync.F = 0;
#if COOP_NOLS
    s_fxev = s_fxo1 = 0; /* (ours of before the session, none in its first records: G7b; x17: its members' 0, cleared) */
#endif
    s_link_step_w = COOP_LS_MEET - 1;
    s_sync.stallMax = 0;
    MI_CpuClear8(s_sync.loc, sizeof(s_sync.loc));
#if !COOP_NOLS
    for (i = 0; i < 8; i++)
        s_sync.hashF[i] = -1;
#endif
    s_sync.hashOutF = -1;
    s_sync.started = 0;
    s_sync_ahead = 0;
    s_sync.me.f = s_sync.mv.f = -1;
    s_sync.holdN = s_sync.alignN = 0;
    COOP_HOT.rngF = s_sync.rngF = -1;
    s_sync.paused = 0;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        s_sync.slotPaused[i] = 0;
        s_sync.lastSt[i] = 0;
        s_sync.msgNow[i] = s_sync.talkBase[i] = s_sync.ansNow[i] = 0;
    }
#if COOP_NOLS
    /* (a session may begin with our player's box open: coop_can_meet) its talk
       waits for that box to close, from our count now (0 would let it go on at
       once, the box still up: a boss waiting for its talker held, Wiggler's) */
    s_sync.msgNow[0] = s_sync.talkBase[0] = (u8)(s_sync.msgSeq & COOP_IN_MSG_SEQ);
#endif
    coop_sync_members();
    s_sync.myMode = s_sync.modeSet = g_controller_inputs[0].mode;
    s_sync.healN = s_sync.areaN = s_sync.mouthN = s_sync.rngBadN = s_sync.animN = 0;
    s_sync.rngBadF = -1;
    coop_crash_log_on();
    s_sync.msgAns = 0;
    s_sync.sx = s_sync.sz = 0;
    s_sync.segg = 0;
    {
        u32 go = ((CoopLinkStep *)(void *)coop_send_enemies())->echoH; /* the last level change stays announced */
        MI_CpuClear8(coop_send_enemies(), sizeof(CoopEnemyBlock));
        ((CoopLinkStep *)(void *)coop_send_enemies())->echoH = go;
    }
    coop_log(21, s_sync.epoch, (u8)g_current_sublevel, (int)((u32)g_actor_rng >> 16));
#if !COOP_NOLS /* (no lockstep: no transfer, no repair, no fingerprints) */
    coop_transfer_clear();
    s_transfer_repair = s_repair_want = s_repair_seen = s_repair_join = 0;
    s_repair_hash_frame = -1;
    MI_CpuFill8(s_fingerprints, 255, sizeof(s_fingerprints));
    s_repair_last = -1000;
    s_transfer_mf = COOP_LS_MEET + 2;
#endif
    coop_transfer_reset();
#if COOP_NOLS
    coop_nols_reset();
#endif
}
/* The co-op adventure starts (every console, from the lobby): the players a
   little apart on the castle grounds instead of one inside the other. A new
   file plays the game's opening first (coop_intro_due). */
#include "engine/save/save_section.h"
#include "game/game_mode.h"
#include "game/stage/area_ids.h"
static u8 s_spread;
/* The opening of a new file (Peach's letter, Lakitu's flight, the wake-up on
   the castle roof) still to come or running: Lakitu sets
   FILE_EVENT_INTRO_DONE when it hands the player its control
   (camera_lakitu.cpp state_intro_main). Each console plays it alone, the
   same frames everywhere (no input reaches a cutscene: dScStage_c::check_input),
   and meets the others once it is over (coop_can_meet): the cutscene's own
   players, Mario, Luigi and Wario, take player numbers 1 to 3
   (CutsceneScript::spawn_script_player), the ones the session gives the
   other players. */
extern "C" unsigned char g_game_mode;
static int coop_intro_due(void) {
    return g_game_mode == GAME_MODE_ADVENTURE && !(g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE);
}
extern "C" int coop_opening_running(void) { return coop_intro_due(); } /* (coop_net.cpp: no link icon in it) */
static int coop_my_level(void);
extern "C" void start_file(s8 level_id, u8 entrance_id);
#define COOP_CHAR_UNLOCK_BITS 15 /* event_flags 1 << character (SaveImage::is_character_unlocked) */
extern "C" void coop_save_lend(int on); /* (coop_save.cpp) */
#include "engine/save/save_file.h"
void coop_start_file(void) {
    u8 c = g_save_block.file.m_character;
    /* a guest plays the host's file (and slot): never written here (issue #10) */
    coop_save_lend(COOP_RT != 0 && COOP_RT->active && !COOP_RT->isHost);
    /* (issue #36) a character this file has not unlocked, or none (a file the
       save overwrite of 1.3.2 cloned kept another's byte: everyone a Mario):
       Yoshi, the one every file has */
    if (c > PLAYER_CHAR_YOSHI || (c != PLAYER_CHAR_YOSHI && !SaveImage::is_character_unlocked(c))) {
        coop_log(290, c, g_save_block.file.event_flags & COOP_CHAR_UNLOCK_BITS, 0);
        g_save_block.file.m_character = PLAYER_CHAR_YOSHI;
    }
    if (COOP_START_LEVEL != SUBLEVEL_MAIN_CASTLE)
        g_save_block.file.event_flags |= FILE_EVENT_INTRO_DONE; /* (the opening is the castle grounds': none elsewhere) */
    s_spread = 1;
    start_file(COOP_START_LEVEL, 0); /* (debug build: inside the castle, coop.h) */
}
/* A level's entrance comes as a block of 4 records in a level made for it:
   player i of load_entrance_objects (g_num_players of them) stands on record
   E + i (castle grounds 0..3, Tall Tall Mountain's 1..3 beside its drop-in
   point 0). Each console here loads the level alone (g_num_players 1), so
   every player came out of record E, inside the others: their pushes then
   resolved differently on each console (the tie's side by list order, the
   copies a few frames behind) and both walked off together, off the
   mountain. Each console's own player goes to its aid's record of the
   block instead, on its first frame in the level, where the game's own
   4-player table has it; kept on E's way in (its drop, its door, its
   camera). Only a block that is one: records E+1..E+aid players' standing
   spots (kind 0) within 1000 units of E, COOP_ENTRANCE_DY in height. The table is d_s_stage_methods.o's
   (a src file: its .bss stays as retail's), s_entrance_objs 0xc4 past
   g_current_entrance_id, s_num_entrance_objs 0x50 before it. */
#include "game/stage/course_overlay.h"
extern "C" u8 g_current_entrance_id;
static u8 s_entrance_spread;
#define COOP_ENTRANCE_DY 200 /* a block's spots: this near in height */
static int coop_entrance_spread(daPly_c *p) {
    const LVLOverlay::CourseObject *t =
        *(LVLOverlay::CourseObject *const *)(const void *)((const u8 *)&g_current_entrance_id + 196);
    int n = *((const u8 *)&g_current_entrance_id - 80), e = g_current_entrance_id, aid = coop_get_local_aid() & 3, j;
    const LVLOverlay::CourseObject *e0, *ea;
    if (aid == 0 || (u32)t < HW_MAIN_MEM || (u32)t >= HW_MAIN_MEM_END || ((u32)t & 1) || n > 64 || e + aid >= n)
        return 0;
    e0 = &t[e];
    if ((p->m_pos.x >> 12) != e0->x || (p->m_pos.z >> 12) != e0->z)
        return 0; /* (not where E put it: not its spawn) */
    for (j = 1; j <= aid; j++) {
        const LVLOverlay::CourseObject *q = &t[e + j];
        s32 dx = q->x - e0->x, dz = q->z - e0->z;
        if (((q->param >> 7) & 15) != 0 || (dx == 0 && dz == 0) || (dx < 0 ? -dx : dx) + (dz < 0 ? -dz : dz) > 1000 ||
            q->y - e0->y > COOP_ENTRANCE_DY || e0->y - q->y > COOP_ENTRANCE_DY)
            return 0; /* (not one standing spot's block: Dire, Dire Docks' E+1 is the bottom, under the whirlpool, issue #31) */
    }
    ea = &t[e + aid];
    p->m_pos.x = (s32)ea->x << 12;
    p->m_pos.z = (s32)ea->z << 12;
    if (ea->y > e0->y)
        p->m_pos.y += (s32)(ea->y - e0->y) << 12;
    p->m_prev_pos = p->m_pos;
    coop_log(200, e, aid, ea->x); /* 200 entrance, aid, x: our player on its spot */
    return 1;
}
/* Our player's first frame in a level (coop_sync_world, mods/wireless_session.cpp):
   load_entrance_objects puts player i on entrance record id + i (the scrapped
   4-player story's spawns); alone, every console's player came out of record
   id. It goes to its aid's record when that one is the same spot (within
   COOP_ENTRANCE_NEAR on x and z, not another door), and only from near record
   id: a cutscene that put it elsewhere on its frame 0 keeps it there (the
   opening's sleep on the castle roof, set_pose_from_record). */
#define COOP_ENTRANCE_NEAR 400
extern "C" void *s_entrance_objs;
extern "C" u8 s_num_entrance_objs;
static int coop_entrance_near(s32 dx, s32 dz) {
    return dx > -COOP_ENTRANCE_NEAR && dx < COOP_ENTRANCE_NEAR && dz > -COOP_ENTRANCE_NEAR && dz < COOP_ENTRANCE_NEAR;
}
/* An aid with no spot at its entrance (no block, no record of its own near
   id's: BoB's aids 1 and 2, DDD's 2 and 3, the castle's 2nd floor, the boss
   arenas) stood on record id inside the others, who were pushed off one
   another's late copies, together (BoB 26/12: aids 0-2 on one spot 8 s,
   then off +500 in x with no input). From its spawn it is set COOP_PLACE_D
   from id by aid, in id's facing: aid 1 to the left, 2 ahead right, 3
   ahead left (out of each other's bodies, in the camera's view; at least
   107 from any other aid's spot over every level's entrances, B's
   e3check.py, 26/12: aids 2 and 3 to the side fell within 50 of WF's,
   CCM's and RCT's row, 9 in SL's igloo), onto a floor
   one stands on as on id's, by the player's own probe at both
   (probe_surfaces): one there, COOP_PLACE_DY from id's in height, not lava,
   a death floor or quicksand (types 1, 4-9, 19: check_ground_events,
   update_quicksand) nor a slippery class (3-5: floor_is_slippery), water
   over it only as over id's, no wall between them 80 above the floors. Else it
   stays on id, as before. Each console sets its own player by the same
   rule: one spot on all 4. */
#define COOP_PLACE_D 150
#define COOP_PLACE_DY 50
#define COOP_NO_FLOOR ((s32)0x80000000) /* (the probe's PLY_NO_FLOOR_Y) */
static const u16 s_place_ang[3] = {0x4000, 0xe000, 0x2000}; /* aid 1, 2, 3: off id's facing */
static void coop_own_place(daPly_c *p, const LVLOverlay::CourseObject *e0, int aid) {
    FxVec3 o = p->m_pos, a;
    s32 g0, gy, w0;
    u16 t = (u16)(e0->rot.y + s_place_ang[aid - 1]);
    if ((o.x >> 12) != e0->x || (o.z >> 12) != e0->z)
        return; /* (not on its spawn: set already) */
    p->probe_surfaces();
    g0 = p->m_probed_ground_y;
    w0 = p->m_water_surface_y > g0; /* (water over id's floor) */
    p->m_pos.x += FX_SinIdx(t >> 4) * COOP_PLACE_D;
    p->m_pos.z += FX_CosIdx(t >> 4) * COOP_PLACE_D;
    p->probe_surfaces();
    gy = p->m_probed_ground_y;
    a = p->m_pos;
    a.y = (s32)((u32)gy + FX32_CONST(80));
    o.y = (s32)((u32)g0 + FX32_CONST(80));
    if (g0 == COOP_NO_FLOOR || gy == COOP_NO_FLOOR || ((0x803f2u >> (p->m_surface_type & 31)) & 1) ||
        p->m_floor_class >= 3 || (p->m_water_surface_y > gy) != w0 || gy - g0 > FX32_CONST(COOP_PLACE_DY) || g0 - gy > FX32_CONST(COOP_PLACE_DY) || p->detect_raycast_clsn(o, a, false)) {
        p->m_pos.x = o.x; /* (stays on id) */
        p->m_pos.z = o.z;
        p->probe_surfaces(); /* (its own floor again: the spot's till its next ground step) */
    } else if (gy > g0)
        p->m_pos.y += gy - g0;
    p->m_prev_pos = p->m_pos;
    coop_log(336, aid, p->m_pos.x != o.x || p->m_pos.z != o.z, g0 == COOP_NO_FLOOR || gy == COOP_NO_FLOOR ? -524288 : (gy - g0) >> 12);
    /* 336 place: aid, set (0: on id), the spot's floor above id's (-524288: no floor at one) */
}
void coop_own_entrance(void) {
    const LVLOverlay::CourseObject *e = (const LVLOverlay::CourseObject *)s_entrance_objs;
    daPly_c *p = g_players[0];
    int id = g_current_entrance_id, aid = coop_get_local_aid() & 3, k = id + aid;
    s32 dx, dz;
    if (aid == 0 || e == 0 || p == 0 || id >= s_num_entrance_objs)
        return; /* (aid 0: the game's own spawn on record id, its way in already played. Set again on id's record,
                    the stand's ground probe was undone: the playroom's entrance 4, the minigames' way back, is 50
                    under its floor, and the player fell through it, the life lost; 1.4, since 724948d) */
    if (!coop_entrance_near((p->m_pos.x >> 12) - e[id].x, (p->m_pos.z >> 12) - e[id].z))
        return; /* (far from its entrance: a cutscene's spot) */
    if (k < s_num_entrance_objs) {
        dx = e[k].x - e[id].x;
        dz = e[k].z - e[id].z;
        coop_log(12, k, dx, dz); /* 12 entrance record, its offset from id's */
        if (coop_entrance_near(dx, dz)) {
            p->m_pos.x = (s32)e[k].x << 12;
            p->m_pos.y = (s32)e[k].y << 12;
            p->m_pos.z = (s32)e[k].z << 12;
            p->m_angle.y = e[k].rot.y;
            return;
        }
    }
    if (coop_entrance_spread(p))
        s_spread = 0; /* (its block's spot first, as coop_spread_step: no sideways step) */
    else
        coop_own_place(p, &e[id], aid); /* (no spot of its own: beside id) */
}
static void coop_spread_step(void) {
    daPly_c *p = g_players[0];
    s32 d;
    u16 side;
    if (s_entrance_spread && p != 0 && !coop_intro_due()) { /* (the opening wakes every console's player on the game's own spot) */
        s_entrance_spread = 0;
        if (coop_is_active() && coop_entrance_spread(p))
            s_spread = 0; /* (the castle's own spots: no sideways step) */
    }
    if (!s_spread || p == 0 || coop_my_level() != COOP_START_LEVEL || coop_intro_due())
        return; /* (after the opening: where it left the player) */
    s_spread = 0;
    {   /* by aid: one body apart, the host's left of the first guest, then outward */
        static const s16 s_side[COOP_MAX_PLAYERS] = {-150, 150, -450, 450};
        d = (s32)s_side[coop_get_local_aid() & (COOP_MAX_PLAYERS - 1)] << 12;
    }
    side = (u16)((u16)p->m_angle.y + DEG(90));
    p->m_pos.x += FX_MUL(FX_SinIdx(side >> 4), d);
    p->m_pos.z += FX_MUL(FX_CosIdx(side >> 4), d);
    p->m_prev_pos = p->m_pos;
}
/* Player 0's init_resources: a level starts. Alone at once, no waiting: a
   session starts when both are in it (coop_meet_now). */
extern "C" void coop_ping_reset(void); /* coop_actors.cpp: the pictures' meshes due */
#pragma section coop_ov002 begin /* (dead, l65: its one caller is player_states.cpp, OV002's) */
void coop_native_begin(void) {
    if (g_mb_segment_buffer != 0) /* (alone: no runtime) */
        coop_get_sync()->dc[6] = 0; /* a new player: its own entrance due (coop_own_entrance). The marker alone never
                                       saw one after the first level: every level's heap puts our player at one
                                       address (0x021af578 in BitS and BoB, 26/12), the 4 on record id's spot */
    coop_egg_reset(); /* the stage's palette VRAM starts over */
    coop_ping_reset();
    if (!coop_native())
        return;
    s_sync.phase = 0;
    coop_hot_run();
    s_sync_pending = 0;
    s_sync.started = 0;
    s_level_age = 0;
    s_level_visit++; /* (the counters parked: another visit's) */
    s_boss_go = 0; /* (a boss arena's fight: a new visit, issue #12) */
    s_boss_begun = 0;
    s_boss_prev = s_boss_last;
    g_coop_boss_hold = 0;
    s_entrance_spread = 1; /* (its first frame: coop_entrance_spread) */
#if !COOP_NOLS
    coop_transfer_clear();
#endif
    ((CoopLinkStep *)(void *)coop_send_enemies())->sess = 0;
    coop_share_reset();
    coop_crash_log_on();
    coop_log(21, 255, (u8)g_current_sublevel, 0);
}
#pragma section coop_ov002 end

/* The state fingerprint: the actors' random state, the level objects, the
   spawned ones, a part each (coop_spawn.cpp; not the players' random state,
   which only picks voice clips). */
#if !COOP_NOLS /* (no lockstep: no fingerprints, no desync dump) */
extern "C" u32 coop_spawn_hash(void);
extern "C" int coop_spawn_parts(u32 x);
extern "C" void coop_spawn_dump_arm(s32 F, s32 hf, int parts);
#endif
extern "C" void coop_error_host_lost(void); /* (coop_error.cpp: the error screen, for good) */
#define COOP_HOST_GONE_SILENT 120 /* frames: a guest's lobby, the host linked but silent */
#define COOP_HOST_GONE_DOWN   1   /* the link to it down: at once (its list is packed again the next frame) */
#if !COOP_NOLS
extern "C" void coop_spawn_dump_step(s32 F);
#endif
extern "C" void coop_spawn_trace(s32 F, s32 did);
extern "C" void *s_spawn_trace_player; /* (debug) the player coop_spawn_trace follows: lab trace id -100 - aid */
#if COOP_DEBUG
static s32 s_lab_trace_did = -1; /* (the lab's cmd 4: a level object traced, log 136) */
extern "C" s32 s_lab_trace_f;
s32 s_lab_trace_f = 128; /* (its frames traced one by one from there: coop_spawn.cpp) */
#if !COOP_NOLS
static u8 s_trace_dump;  /* (debug: the traced object's words, after its apply) */
#endif
#endif
#if COOP_LOG && !COOP_NOLS
extern "C" void coop_spawn_ring_f(s32 F);
#endif
#if !COOP_NOLS
static u32 coop_sync_hash(void) {
    return coop_spawn_hash();
}
#endif

/* A member's newest lockstep record, as the link received it (the wireless
   IRQ writes it; read it whole with interrupts off). */
static const CoopLinkStep *coop_sync_recv_of(const CoopSyncMember *pm) {
    if (coop_four())
        return coop_recv_4_link_step(pm->aid); /* (its ack: what it holds of ours) */
    return (const CoopLinkStep *)(const void *)coop_recv_enemies();
}
/* The session as a whole, from its members. */
#if !COOP_NOLS /* (no lockstep: nobody waits for the inputs) */
static s32 coop_sync_min_last(void) { /* every member's input is here up to this frame */
    s32 m = S32_MAX;
    int k;
    for (k = 0; k < s_sync.nm; k++) {
        const CoopSyncMember *pm = &s_sync.m[k];
        if (pm->endF >= 0 && pm->last >= pm->endF)
            continue; /* (it left: all of its frames are here) */
        if (pm->last < m)
            m = pm->last;
    }
    return m;
}
#endif
static int coop_sync_any_gone(void) { /* the session ends (4-player mode: one left at a frame unknown) */
    int k;
#if COOP_NOLS
    if (s_four) { /* (no lockstep: one lost goes now, the others play on: coop_sync_drop) */
        CoopSyncMember *pm;
        /* (B 29/12, night review) one never seen here by our 91st frame goes alone too (frame.inc's end of all is the
           2-player mode's now). It ended the session of all: a newcomer that never came (a pipe or a door in its pending start,
           off), every member apart 6 s. One of ours that left as we went over (pre: counted as seen) stayed for good,
           never seen nor lost (its records not this session's): its ack held our records' last at 8, and the level's
           others were never in a session with us till we left it (the plan wants two runners or none). Its counters
           parked (keeps, 0 here till now: a last record's alone sets it, with endF): back with it, never folded */
        for (pm = s_sync.m; pm < s_sync.m + s_sync.nm; pm++)
            if ((pm->lost || (!pm->seen && s_sync.F > 90)) && pm->endF < 0) {
                pm->keeps = (u8)!pm->lost;
                pm->endF = pm->last;
                g_coop_nols_st[6]++;
            }
        return 0;
    }
#endif
    for (k = 0; k < s_sync.nm; k++)
        if (s_four ? s_sync.m[k].lost : s_sync.m[k].gone)
            return 1;
    return 0;
}
static int coop_sync_has_aid(int aid) { /* aid is a member still playing */
    int k;
    for (k = 0; k < s_sync.nm; k++)
        if (s_sync.m[k].aid == aid && s_sync.m[k].endF < 0)
            return 1;
    return 0;
}
static int coop_sync_any_paused(void) {
    int k;
    for (k = 0; k < s_sync.nm; k++)
        if (s_sync.m[k].paused)
            return 1;
    return 0;
}
static int coop_sync_all_seen(void) {
    int k;
    for (k = 0; k < s_sync.nm; k++)
        if (!s_sync.m[k].seen && !s_sync.m[k].pre)
            return 0;
    return 1;
}
static s32 coop_sync_min_ack(void) { /* every member holds our inputs up to this frame */
    s32 m = S32_MAX;
    int k;
    for (k = 0; k < s_sync.nm; k++)
        if (s_sync.m[k].ack < m)
            m = s_sync.m[k].ack;
    return m;
}
/* A member started on other stars of this course than ours (other objects). */
static int coop_sync_other_star(void) {
    int k;
    for (k = 0; k < s_sync.nm; k++)
        if (s_sync.m[k].started && ((s_sync.m[k].sch ^ s_sync.sch) >> 2) != 0)
            return 1;
    return 0;
}
/* The newest of aid's input frames we hold, low byte (the 4-player
   packets' acks, coop_four.cpp; 0 for a console not in the session). */
extern "C" u8 coop_sync_ack_of(int aid) {
    int k;
    for (k = 0; k < s_sync.nm; k++)
        if (s_sync.m[k].aid == aid)
            return (u8)s_sync.m[k].last;
    return 0;
}
#if COOP_NOLS
/* (no lockstep) a member's frame came to the host's start over before ours (our frames behind: lag frames, a load):
   its last record, or one of the session it went to, the one the plan gives us too. We go over at once (frame.inc),
   it one of that session's members with us (pre): never lost here, nor taken for one whose world is not ours there.
   1: so (its bit in s_sync_ahead) */
#pragma dont_inline on
static int coop_sync_gone_ahead(const CoopSyncMember *pm, const CoopLinkStep *p) {
    const CoopPlan *pl = coop_plan_4();
    u8 to = (u8)(pl->pl[coop_get_local_aid() & (COOP_MAX_PLAYERS - 1)] >> 3), g = COOP_GEN(p->sess);
    if (!pm->seen || pm->endF >= 0 || p->epoch != s_sync.epoch || pl->frOld != s_sync_generate || to == 0 ||
        to == s_sync_generate || (u8)(pl->pl[pm->aid & (COOP_MAX_PLAYERS - 1)] >> 3) != to || (g != to && g != s_sync_generate))
        return 0;
    s_sync_ahead |= (u8)(1u << (pm->aid & (COOP_MAX_PLAYERS - 1)));
    return 1;
}
#pragma dont_inline reset
#endif
/* Take whatever new frames a member's latest packet holds. */
static CoopLinkStep s_recv_snap;
#if !COOP_NOLS
static CoopLinkStep4X s_recv_snap_x;
static void coop_transfer_command_4(int aid, const CoopLinkStep4X *x);
#endif
static void coop_sync_merge_member(CoopSyncMember *pm) {
    const CoopLinkStep *p = &s_recv_snap;
    int k;
    {   /* one packet whole: the wireless IRQ overwrites the receive block,
           and fields of two packets mixed could put an input on a wrong frame */
        OSIntrMode e = OS_DisableInterrupts();
        coop_copy(coop_sync_recv_of(pm), &s_recv_snap, sizeof(CoopLinkStep));
#if !COOP_NOLS
        if (s_four)
            coop_copy(coop_recv_4_x(pm->aid), &s_recv_snap_x, sizeof(CoopLinkStep4X));
#endif
        OS_RestoreInterrupts(e);
    }
    if (p->magic != 'L')
        return;
    if (p->epoch != s_sync.epoch || p->sess != coop_session_on()) {
        if (s_four) {
            /* the 4-player mode: the others play on. Its last record says
               the frame it stopped at: every console runs its player up to
               there and lets it go after (coop_sync_drop) */
#if COOP_NOLS
            int ahead = coop_sync_gone_ahead(pm, p);
#else
            const int ahead = 0;
#endif
            if (pm->endF < 0 && p->epoch == s_sync.epoch && (u8)(p->sess & ~COOP_SESS_KEEPS) == (u8)(s_sync_generate << 3) && pm->seen) {
                for (k = 0; k < COOP_LS_N; k++) {
                    s32 f = coop_frame_from_16(p->last) - (COOP_LS_N - 1) + k;
                    if (f == pm->last + 1) {
                        pm->in[COOP_NS_IN_AT(f)] = p->in[k];
                        pm->last = f;
                    }
                }
                if (pm->last >= coop_frame_from_16(p->last)) {
                    pm->endF = coop_frame_from_16(p->last);
                    pm->gone = 1;
                    pm->keeps = (u8)((p->sess & COOP_SESS_KEEPS) != 0);
                    coop_log(160, s_sync.F, pm->aid, pm->endF);
                } else if (!pm->lost && !ahead) {
                    pm->lost = 1; /* (frames of it missing: no common end) */
                    coop_log(161, s_sync.F, pm->aid, pm->last);
                }
            } else if (pm->endF < 0 && pm->seen && !pm->lost && !ahead && (p->epoch != s_sync.epoch || COOP_GEN(p->sess) != s_sync_generate)) {
                pm->lost = 1; /* elsewhere already, its end never seen */
                coop_log(161, s_sync.F, pm->aid, -1);
            }
            return;
        }
        if (pm->seen)
            pm->gone = 1; /* it was here and left: stop now, no waiting */
        return;
    }
    if (!pm->seen && !pm->pre && (u16)p->last > 60 && s_sync.F < 30) {
        /* (not one of the session we start over from, pre: a member's join, the same world going on, its frame
           ahead of ours by more than 60 when its frames drifted apart there, lag frames) */
        pm->gone = 1;     /* it runs this level since long: its world is not ours */
        pm->lost = 1;
    }
    pm->seen = 1;
    pm->paused = p->sess == 2;
#if COOP_NOLS
    if (!pm->lost) /* (one lost, its world not ours (above), on its way out: none of its world, a run of the level
                      not ours, applied here; it is dropped at once, coop_sync_any_gone and coop_sync_drop) */
        coop_nols_gone_in(pm->aid, p); /* what its level lost: gone here too, now */
#endif
    if (coop_frame_from_16(p->own.f) < COOP_NS_VF && (p->sx != 0 || p->sz != 0)) { /* later: its speeds */
        pm->sx = p->sx; pm->sy = p->sy; pm->sz = p->sz; pm->sry = p->sry; pm->sch = p->sch;
        pm->egg = p->own.pad; /* its egg at the start (coop_sync_publish) */
        pm->started = 1;
    }
#if COOP_NOLS
    else if (!pm->started && p->own.st != 0 && coop_frame_from_16(p->own.f) >= COOP_NS_VF) {
        /* (B 29/12, x125) none of its start records came (its first COOP_NS_VF frames', 0.33 s: its link's hiccup at
           its arrival, its level's load there): never started, no puppet of it here the whole visit, nor in the world's
           session (coop_nols_world). Now from its truth: where it stands, its form its real character (its newest
           input's, as its spawn's), G7a's form once its world block comes; no egg. Its star ours (sch's bits 2-5):
           0 there, another star's, coop_sync_other_star at F == MEET cut the session, the meeting's cool-down after
           (WP-H's 2J proof, the coordinator's find); one on another star cuts it itself, it has our records */
        u32 t = p->in[COOP_LS_N - 1].touch;
        pm->sx = p->own.x; pm->sy = p->own.y; pm->sz = p->own.z; pm->sry = p->own.ry;
        pm->sch = (u8)((s_sync.sch & ~3u) | ((t & COOP_IN_HAS_PLAYER) ? (t >> COOP_IN_CHAR_SHIFT) & COOP_IN_CHAR_MASK : 0));
        pm->started = 1;
    }
#endif
    if (coop_frame_from_16(p->own.f) > coop_frame_from_16(pm->rx.f)) {
        pm->rx = p->own;
#if COOP_NOLS
        pm->wind = p->rng; /* (its newest record's word: its flow, its effects' flips; the record's spare byte,
                              coop_sync_publish) */
        if ((u8)(p->own.f - (pm->fxev >> 8)) >= COOP_FX_AGE) /* (x17) the record its copy's last frame took half a
                second back or more (not shown meanwhile, a wait, a new member's 0): its flips from this one on */
            pm->fxev = (u16)(p->own.f << 8 | p->rng);
#endif
    }
    if (coop_frame_from_16(p->own.f) >= 0) {
        pm->rxr[COOP_NS_AT(p->own.f)] = p->own;
        if (coop_frame_from_16(p->own.f) >= COOP_NS_VF) {
            CoopSyncV *v = &pm->rxv[COOP_NS_AT(p->own.f)];
            v->f = p->own.f;
            v->h = p->sx;
            v->y = p->sy;
            v->xz = p->sz;
            v->tm = (u16)p->sry;
            v->step = p->sch;
        }
#if !COOP_NOLS
        pm->rng[p->own.f & 15] = p->rng;
        pm->rngF[p->own.f & 15] = p->own.f;
#endif
    }
    {   /* what it holds of ours (within a few frames of F) */
        s32 a = s_sync.F + (s8)(u8)(p->ack - (u8)s_sync.F);
        if (a > pm->ack) {
#if COOP_STATS
            if (pm->ack >= COOP_LS_MEET && a <= s_link_step_w && s_link_step_w - a < 48) {
                /* (4-player mode: the packet that moved its ack on, not the newest one, a resend) */
                u32 rt = (s_four ? coop_ack_tick(pm->aid) : s_recv_tick[pm->aid & (COOP_MAX_PLAYERS - 1)]) - s_link_step_t[a & 63];
                if (rt < 523656u) { /* (under a second: a real one) */
                    s_ping_sum += rt;
                    s_ping_n++;
                }
            }
#endif
            pm->ack = a;
        }
    }
    for (k = 0; k < COOP_LS_N; k++) {
        s32 f = coop_frame_from_16(p->last) - (COOP_LS_N - 1) + k;
        if (f == pm->last + 1) {
            pm->in[COOP_NS_IN_AT(f)] = p->in[k];
            pm->last = f;
        }
    }
#if !COOP_NOLS /* (no lockstep: those bytes are the world's, nols.inc) */
    if (s_four)
        coop_transfer_command_4(pm->aid, &s_recv_snap_x); /* (the world's source: its apply counts, as its inputs) */
    if (coop_frame_from_16(p->hashFrame) >= 0) {
        s32 hf = coop_frame_from_16(p->hashFrame);
        int i = (hf / 30) & 7;
        if (s_four)
            coop_fingerprints_put(hf, pm->aid, p->hash);
        if (s_sync.hashF[i] == hf && s_sync.hash[i] != p->hash && !coop_transfer_busy() && hf > s_transfer_end_f + 30) {
            /* (a fingerprint taken while the transfer still applied, on either console, is no desync: ours here, theirs is not sent) */
            int parts = coop_spawn_parts(s_sync.hash[i] ^ p->hash);
            s_sync.hashF[i] = -1; /* once */
            if (s_sync.desync < 255)
                s_sync.desync++;
            /* the first: every object on both consoles at frame hf + 60 (log
               140-144, tools/coopdump.py); the first lines say what differs
               (parts: 1 random state, 2 level objects, 4 spawned ones) */
            if (s_sync.desync == 1)
                coop_spawn_dump_arm(s_sync.F, hf, parts);
            if (s_sync.desync <= 3)
                coop_log(20, hf, parts, s_sync.desync);
            if (!s_four || coop_is_host()) {
                s_repair_want = 1; /* (coop_sync_capture: our next record asks for a repair) */
                s_repair_t = (u8)(coop_is_host() ? pm->aid : coop_get_local_aid());
                s_repair_hash_frame = hf;
            }
        }
    }
#endif
}
/* (a merge again with no packet since, at the same frame and epoch, takes
   nothing new: the second of each frame, after the publish, mostly. s_recv_n is
   read before the copies; coop_sync_recv_touch marks the receive records written
   elsewhere, the clears mark ours) */
static volatile u32 s_recv_n; /* packets the interrupt took: the lockstep hold halts till one comes */
static u32 s_sync_merge_recv;
static s32 s_sync_merge_f;
static u8 s_sync_merge_ep, s_sync_merge_sound_effect;
extern "C" void coop_sync_recv_touch(void) { s_sync_merge_all = 1; }
static void coop_sync_merge(void) {
    int k;
    u32 n = s_recv_n;
    if (n == s_sync_merge_recv && !s_sync_merge_all && s_sync_merge_f == s_sync.F && s_sync_merge_ep == (u8)s_sync.epoch && s_sync_merge_sound_effect == coop_session_on())
        return;
    s_sync_merge_recv = n;
    s_sync_merge_f = s_sync.F;
    s_sync_merge_ep = (u8)s_sync.epoch;
    s_sync_merge_sound_effect = coop_session_on();
    s_sync_merge_all = 0;
    for (k = 0; k < s_sync.nm; k++)
        coop_sync_merge_member(&s_sync.m[k]);
}

#if !COOP_NOLS
static s32 s_transfer_publish_last; /* the last frame of the inputs the packet carries (coop_transfer_publish) */
#endif
extern "C" u8 coop_stars_out(s32 F); /* (coop_door.cpp) */
static void coop_sync_publish(void) {
    CoopLinkStep *o = (CoopLinkStep *)(void *)coop_send_enemies();
    s32 last = s_link_step_w; /* (F + delay, or one less on a frame whose sample waits for its hold's end) */
    int k;
    /* the inputs from the first one the peer lacks: a few lost packets
       (a console held up by a load) cannot leave a hole no packet fills */
    if (coop_sync_min_ack() + COOP_LS_N < last)
        last = coop_sync_min_ack() + COOP_LS_N;
    o->magic = 'L';
    o->epoch = s_sync.epoch;
    o->sess = coop_session_on();
    o->last = (s16)last;
#if !COOP_NOLS
    s_transfer_publish_last = last;
#endif
    if (coop_frame_from_16(s_sync.me.f) >= COOP_NS_VF && s_sync.mv.f == s_sync.me.f) { /* spawned by now: our speeds, state timer and step */
        o->sx = s_sync.mv.h; o->sy = s_sync.mv.y; o->sz = s_sync.mv.xz;
        o->sry = (s16)s_sync.mv.tm; o->sch = s_sync.mv.step;
    } else {
        o->sx = s_sync.sx; o->sy = s_sync.sy; o->sz = s_sync.sz;
        o->sry = s_sync.sry; o->sch = s_sync.sch;
    }
    o->hash = s_sync.hashOut;
    o->hashFrame = (s16)s_sync.hashOutF;
    o->own = s_sync.me;
    /* the spare byte: our egg at the start, with the start state; then our
       star count (a door's, coop_door_stars) */
    o->own.pad = coop_frame_from_16(s_sync.me.f) < COOP_NS_VF ? s_sync.segg : coop_stars_out(s_sync.F);
#if COOP_NOLS
    o->rng = s_sync.me.pad; /* (no lockstep: no random-state compare; the byte: our floor a wind, coop_sync_take) */
#else
    o->rng = (u8)s_sync.rngMine[s_sync.me.f & 15];
#endif
    o->ack = (u8)s_sync.m[0].last; /* (one member: its inputs held; several: one ack each, the link's) */
    for (k = 0; k < COOP_LS_N; k++) {
        s32 f = last - (COOP_LS_N - 1) + k;
        if (f >= 0)
            o->in[k] = s_sync.loc[f & 31];
        else
            MI_CpuClear8(&o->in[k], sizeof(CoopLinkStepIn));
    }
#if COOP_NOLS
    coop_nols_gone_out(o); /* (in[0..2]: the gone ring, nols.inc) */
#endif
}

/* Player state, both ways. Each console runs only its own player; the other
   is a puppet of the state its owner sends every frame (position, angle,
   animation and its frame, state). The puppet's console sends back a
   checksum of what it actually showed for that frame, the owner compares it
   with its own: a mismatch (COOP 35) is a desync of the puppet. */
#include "engine/model/model_animated.h"
#include "engine/model/model_dual_anim.h"
#include "engine/collision/surface_params.h" /* (SURFACE_TYPE_WIND: coop_sync_take) */
static void coop_sync_take(CoopLinkStepOwn *o, daPly_c *p, s32 f) {
    dExtAnm2Model_c *body = p->m_models.m_body_models[p->get_body_model_id(p->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    o->f = (s16)f;
    o->ry = p->m_angle.y;
    o->x = p->m_pos.x; o->y = p->m_pos.y; o->z = p->m_pos.z;
    o->anim = (u16)(p->m_char_file_base >> 2);
    o->afr = (u16)(body ? ((u32)body->curr_frame >> 8) : 0);
    o->st = (u32)p->m_state;
    /* bit 15: on the ground or not (m_is_airborne, which objects read: a Boo's
       climb, a bounce), for the held copy that runs none of its own code */
    o->mouth = (u16)((p->m_mouth_hold_timer & COOP_NS_MM) | (p->m_is_airborne != 0 ? 32768u : 0));
    o->mouth |= (u16)((p->m_invincible_timer > COOP_NS_INV_MASK ? COOP_NS_INV_MASK : p->m_invincible_timer) << COOP_NS_INV_SHIFT);
    o->area = p->m_area_id;
#if COOP_NOLS
    /* (d19) our effects since the last (s_fxev), the record's rng: bit 0 try_enter_wind_carry's flow up this frame
       (coop_flow_mine; its copies' by it, coop_echo_state_fx), out of st_wind_carry too (metal, mega, on the ground),
       none once out of the wind, still carried. Not our floor's type, as before: in a frame with no ground step
       (behavior's update_event, its goto past update_ground_collision) it stays a wind's with no flow of ours (BOT-NAV's
       THI 3 4P, l64: Yoshi's copy's flow on Wario's console alone, its owner's update run) */
    {   /* (x17) our effects as flips (COOP_FXEV_FLIP), the flow as it is */
        /* (30/12, x210) each bit once in 3 records at most, one sooner kept for later: two flips between two records
           taken there (the link keeps the newest alone, one in two frames at 4) are none. A run's dust and a slide's
           puffs, one every frame or two, none at all there (BoB 4 2J, 218 1.5 s; BBH 3 4J, 179 1.0 s) */
        u32 e = s_fxev, f = e & COOP_FXEV_FLIP & ~(u32)(s_fxl[0] | s_fxl[1]), t = s_fxo1 ^ f;
        o->pad = (u8)((e & COOP_FXEV_FLOW) | t);
        s_fxo1 = (u8)t;
        s_fxl[1] = s_fxl[0];
        s_fxl[0] = (u8)f;
        s_fxev = (u8)(e & COOP_FXEV_FLIP & ~f);
    }
#else
    o->pad = 0;
#endif
}
extern daPly_c::MachineState st_talk; /* st_talk */
/* In a talk the state timer means nothing: the field carries the head's
   pitch toward the one talked to (st_talk's turn_toward_state_target, mode 3),
   0x4000 | pitch >> 8, which only the talker's console computes (its
   target, its box): the other shows it on the held copy. Bits 8-13, and
   the step's bits 4-7, name the one talked to (coop_talk.cpp, coop_talk_id). */
static int coop_sync_talk_stats(u32 st) { return st == (u32)&st_talk; }
extern "C" u32 coop_talk_id(const daPly_c *p);
extern "C" int coop_talk_meet(daPly_c *c, u32 st);
extern "C" void coop_talk_koopa_free(void);
extern "C" void coop_talk_step(daPly_c *q, u32 st, u8 step, u8 base);
#define COOP_STEP_FLAT 0x80
static void coop_sync_take_v(CoopSyncV *v, daPly_c *p, s32 f) {
    dExtAnm2Model_c *body = p->m_models.m_body_models[p->get_body_model_id(p->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    u32 tm = p->m_state_timer > S16_MAX ? S16_MAX : p->m_state_timer;
    u32 tk = coop_sync_talk_stats((u32)p->m_state) ? coop_talk_id(p) : 0;
    v->f = (s16)f;
    v->h = p->m_horz_speed;
    v->y = p->m_speed.y;
    v->xz = (s32)(((u32)(u16)(s16)(p->m_speed.x >> 8) << 16) | (u16)(s16)(p->m_speed.z >> 8));
    /* where its state is: the sleep's stage and the time to the next one */
    if (coop_sync_talk_stats((u32)p->m_state))
        tm = COOP_TM_TALK | (tk & COOP_TM_TALK_ID) << COOP_TM_TALK_SHIFT | (p->m_head_rot_mode == 3 ? (u8)(p->m_head_rot[0] >> 8) : 0);
    v->tm = (u16)(tm | (body != 0 && (body->num_frames_and_flags & ANIM_FLAG_MASK) ? COOP_TM_ONCE : 0));
    v->step = (u8)(p->m_state_step | (tk >> 6) << 4); /* (a talk's steps: 0-8) */
    /* (31/12, issue #70) out of a talk, bit 7: it is flat (a stomp, a crush, a high fall; its x less than 1: a shrink of
       all of it, not told), its m_scale.y in 16ths in bits 3-6, its step in 0-2: its copy runs none of it
       (coop_echo_flat). A step past 7 goes alone (some states count past 15) */
    if (p->m_scale.y < FX32_ONE && p->m_scale.x >= FX32_ONE && v->step < 8)
        v->step = (u8)(COOP_STEP_FLAT | (p->m_scale.y >> 8) << 3 | v->step);
}
static s32 coop_sync_vx(s32 xz) { return (s32)(s16)(u16)((u32)xz >> 16) * 256; }
static s32 coop_sync_vz(s32 xz) { return (s32)(s16)(u16)xz * 256; }
static s32 coop_sync_abs(s32 v) { return v < 0 ? -v : v; }

/* States any other can hand over to (no object, no target, no animation
   to wait for): walking, standing (its idles and sleep are steps of it),
   falling, swimming, crouching and crawling (their step comes with them). */
extern daPly_c::MachineState st_walk, st_fall, st_swim;
extern daPly_c::MachineState st_crouch, st_crawl; /* st_crouch, st_crawl */
extern daPly_c::MachineState st_ledge_hang, st_headstand; /* st_ledge_hang, st_headstand */
extern daPly_c::MachineState st_no_control; /* st_no_control */
extern "C" u8 g_active_player_slot; /* the slot whose buttons a player's code reads */
#define COOP_MEET_ST 1 /* the copies spawned where and as their owners stood after MEET - 1 */
/* every member's truth for frame MEET - 1 held (its packet of frame MEET: the copies spawn
   from it, the same on every console; each sends its own while it waits, no deadlock) */
#if COOP_MEET_ST && !COOP_NOLS /* (no lockstep: no wait for them) */
static int coop_sync_meet_truths(void) {
    int k;
    for (k = 0; k < s_sync.nm; k++) {
        const CoopSyncMember *pm = &s_sync.m[k];
        if (pm->started && coop_frame_from_16(pm->rxr[(COOP_LS_MEET - 1) & 15].f) != COOP_LS_MEET - 1)
            return 0;
    }
    return 1;
}
#endif
static int coop_sync_free_state(u32 st) {
    return st == (u32)&st_walk || st == (u32)&daPly_c::s_state_wait ||
           st == (u32)&st_fall || st == (u32)&st_swim ||
           st == (u32)&st_crouch || st == (u32)&st_crawl;
}
#if !COOP_NOLS /* (no lockstep: coop_sync_fix's, below) */
/* The owner's step in a state whose step (m_state_step) is only where its
   animation is: the wait's idles and sleep stages, a crouch's, a crawl's,
   a ledge hang's. Sent from COOP_NS_VF; before, read off the animation
   (the wait's: coop_anim_adopt). -1: no such state, or not known. */
static int coop_sync_step_of(u32 st, const CoopSyncV *tv, int sp, u32 anim) {
    if (st != (u32)&daPly_c::s_state_wait && st != (u32)&st_crouch &&
        st != (u32)&st_crawl && st != (u32)&st_ledge_hang)
        return -1;
    if (sp)
        return (tv->step & COOP_STEP_FLAT) && !coop_sync_talk_stats(st) ? tv->step & 7 : tv->step;
    if (st == (u32)&daPly_c::s_state_wait)
        return -1;
    switch (anim) { /* (st_crouch_main, st_crawl_main, st_ledge_hang_main) */
    case 45: case 34: return 0;
    case 44: case 33: return 1;
    case 46: return 2;
    case 100: return 3;
    case 99: return 4;
    case 98: return 5;
    }
    return -1;
}
/* ours at the owner's step, the wait's sleep stage with it (st_wait_main's) */
static void coop_sync_step_in(daPly_c *q, int step) {
    q->m_state_step = (u8)step;
    if (q->m_state == &daPly_c::s_state_wait) {
        q->m_sleep_stage = step == 3 ? 1 : step == 4 ? 2 : 0;
        if (step == 4)
            q->m_state_arg = 1;
    }
}
/* an animation's frame (20.12) where Advance keeps it: round a loop, held
   at the ends of one that plays once */
static fx32 coop_sync_frame_in(const dExtAnm2Model_c *b, fx32 fr) {
    s32 len = (s32)(b->num_frames_and_flags & ANIM_FRAME_COUNT_MASK);
    if (len <= 0)
        return fr;
    if ((b->num_frames_and_flags & ANIM_FLAG_MASK) == 0) {
        fr %= len;
        return fr < 0 ? fr + len : fr;
    }
    return fr < 0 ? 0 : fr >= len ? len - 1 : fr;
}
#endif
/* the animation taken plays once or loops as the owner's (bit 15 of tm):
   set_anim's flags are its state's, a loop by default here */
static void coop_sync_once(daPly_c *q, u32 tm) {
    dExtAnm2Model_c *b = q->m_models.m_body_models[q->get_body_model_id(q->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    if (b != 0 && ((b->num_frames_and_flags & ANIM_FLAG_MASK) != 0) != ((tm >> 15) & 1))
        b->num_frames_and_flags = (b->num_frames_and_flags & ANIM_FRAME_COUNT_MASK) | (tm & COOP_TM_ONCE ? (u32)ANIM_PLAY_ONCE : 0);
}

/* The truth for frame f (the other player as its owner ran it) against our
   run of it at f: the difference goes onto the player now, and onto the
   later history so it is not counted twice. Its speeds too (from frame
   COOP_NS_VF): a position put back with the wrong speed drifts off again
   every frame (a meeting mid-run: our run of it starts standing). The
   animation too: when ours still plays the one we had at f, it takes the
   owner's (and its frame). Its state's step and timer too, in the same
   state (met asleep: ours sleeps, and wakes or lies down when the owner's
   does). A state our run cannot take (a door, a talk: an object that
   answered on its owner's console only) makes it a puppet of the truth
   until the states meet again: after two truths, or at once in the first
   second after the meeting. */
#define COOP_NS_MEETW 30
#if COOP_LOG
static u16 s_crash_w[8]; /* corrections by cause (log 182) */
static int coop_crash_c(int i) { return s_crash_w[i] > 999 ? 999 : s_crash_w[i]; }
#endif
void coop_anim_adopt(daPly_c *q, u32 st, u16 anim, u16 afr, s32 lag); /* coop_head.cpp */
void coop_head_held(daPly_c *p, u32 st, u16 aid, u16 afr, s32 lag);
extern "C" int coop_talk_truth(daPly_c *q, u32 st, u16 tm, u8 step, s32 tf, u8 base); /* coop_talk.cpp */
#if !COOP_NOLS /* (no lockstep: every other player a puppet of its newest truth, nols.inc coop_nols_drive) */
static void coop_sync_fix(CoopSyncMember *pm, s32 F, const CoopLinkStepOwn *t, s32 tf) {
    daPly_c *q = g_players[pm->slot];
    CoopLinkStepOwn *h = &pm->hist[t->f & 15];
    const CoopSyncV *tv = &pm->rxv[t->f & 15];
    CoopSyncV *hv = &pm->hv[t->f & 15];
    dExtAnm2Model_c *body;
    s32 dx, dy, dz, g, lag = F - 1 - tf;
    s32 dh, dvx, dvy, dvz, dfr, alen;
    s16 da;
    s16 dm;
    int healed, hold, sp, step, adopt, aligned, meet, di = 0;
    /* (frames tagged as s16: equal modulo 65536. Before the meeting ours is
       not here: one hidden since an earlier session has a history from
       under the level) */
    if (h->f != t->f || tf < COOP_LS_MEET)
        return;
    sp = tv->f == t->f && hv->f == t->f;
    step = coop_sync_step_of(t->st, tv, sp, t->anim);
    meet = tf < COOP_LS_MEET + COOP_NS_MEETW;
    if (t->st != h->st && (pm->stBad++ & 31) == 0)
        coop_log(37, t->f, (int)(t->st & U16_MAX), (int)(h->st & U16_MAX)); /* states differ */
    healed = 0;
    if (t->st != h->st && (u32)q->m_state == h->st && coop_sync_free_state(t->st) && q->m_eating_player == 0) {
        /* ours went (or stayed) elsewhere and the owner's is back to a plain
           one: take it, or ours can stay stuck (a hurt that waits for its
           animation, while the corrections play the owner's walk) */
        u8 slot = g_active_player_slot;
        if (q->m_held_obj != 0 && (t->st == (u32)&st_walk || t->st == (u32)&daPly_c::s_state_wait))
            q->release_held_actor(); /* its owner let go (a carry walks and waits in st_hold_light): here it
                                      falls (else change_state makes the walk a carry, started over each truth) */
        if ((u32)q->m_state == (u32)&st_no_control && q->m_no_ctrl_kind != 17)
            q->m_is_no_control = 0; /* (change_state leaves it only for a walk or a swim: held for good) */
        if (step >= 0)
            q->m_state_step = (u8)step; /* (a crouch's Init starts at it) */
        g_active_player_slot = q->m_player_no; /* its Init reads its own buttons (a walk's stick) */
        coop_cap_force(q); /* (and its own lost cap) */
        q->change_state(*(daPly_c::MachineState *)t->st);
        coop_cap_force(0);
        g_active_player_slot = slot;
        if ((u32)q->m_state == t->st) {
            healed = 1;
            /* the owner entered it at t->f, ours only now: its timer (the
               wait's 900 frames to the yawn) as far along as the owner's
               (the owner's own from COOP_NS_VF, below) */
            if (lag > 0 && q->m_state_timer > (u32)lag)
                q->m_state_timer = (u16)(q->m_state_timer - lag);
            if ((s_sync.healN++ & 15) == 0)
                coop_log(44, t->f, (int)(t->st & U16_MAX), (int)(h->st & U16_MAX));
        }
    }
    /* the owner began a talk ours did not: ours begins it too, with the
       same NPC (its box's count from the record at f: coop_talk.cpp) */
    if (sp && coop_talk_truth(q, t->st, tv->tm, tv->step, tf, (u8)(pm->in[tf & 31].pad & COOP_IN_MSG_SEQ)))
        healed = 1;
    if (sp)
        coop_talk_step(q, t->st, tv->step, (u8)(pm->in[tf & 31].pad & COOP_IN_MSG_SEQ)); /* (Bowser's box, a newcomer's copy) */
    hold = t->st != h->st && !healed && (u32)q->m_state != t->st && q->m_eating_player == 0;
    /* the same state at a step ours cannot take (its spawn's level entrance
       against the owner's), right after the meeting or while still held:
       held too, till they meet (coop_sync_step_of's steps are taken instead) */
    if (!hold && !healed && sp && t->st == h->st && (u32)q->m_state == t->st && tv->step != hv->step &&
        step < 0 && !coop_sync_free_state(t->st) && !coop_sync_talk_stats(t->st) && (meet || pm->stDiff >= 2) &&
        q->m_eating_player == 0)
        hold = 1; /* (a talk's steps meet at its box's close, the record's) */
    /* two truths in a row (a transition one frame apart is no reason); met
       mid-way, at once */
    if (!hold)
        pm->stDiff = 0;
    else if (meet && pm->stDiff < 2)
        pm->stDiff = 2;
    else if (pm->stDiff < 255)
        pm->stDiff++;
    hold = hold && pm->stDiff >= 2;
    dx = t->x - h->x; dy = t->y - h->y; dz = t->z - h->z;
    da = (s16)(t->ry - h->ry);
    dm = (s16)((t->mouth & COOP_NS_MM) - (h->mouth & COOP_NS_MM));
    /* its invincibility after a hit, as its owner's (a newcomer's copy came with none) */
    di = COOP_NS_INV(t->mouth) != COOP_NS_INV(h->mouth);
    dh = dvx = dvy = dvz = 0;
    if (sp) {
        dh = tv->h - hv->h;
        dvy = tv->y - hv->y;
        dvx = coop_sync_vx(tv->xz) - coop_sync_vx(hv->xz);
        dvz = coop_sync_vz(tv->xz) - coop_sync_vz(hv->xz);
    }
    if (t->area != h->area) {
        /* its room as its owner has it (a room trigger moves only the
           local player); same m_prev_area_id, so the mouth is not emptied */
        if ((s_sync.areaN++ & 15) == 0)
            coop_log(45, t->f, t->area, h->area);
        q->m_area_id = t->area;
        q->m_prev_area_id = (u16)(s16)t->area;
    }
    if (dm != 0) {
        s32 m = (s32)q->m_mouth_hold_timer + dm;
        q->m_mouth_hold_timer = (u16)(m < 0 ? 0 : m);
        if ((s_sync.mouthN++ & 15) == 0)
            coop_log(46, t->f, t->mouth & COOP_NS_MM, h->mouth & COOP_NS_MM);
    }
    if (di) { /* (as far along as the owner's now: it counts down every frame, to 0) */
        s32 iv = COOP_NS_INV(t->mouth) - lag;
        q->m_invincible_timer = (u16)(iv < 0 ? 0 : iv);
        for (g = tf + 1; g < F; g++) {
            h = &pm->hist[g & 15];
            if (h->f == (s16)g) {
                s32 v = COOP_NS_INV(t->mouth) - (g - tf);
                h->mouth = (u16)((h->mouth & ~((u32)COOP_NS_INV_MASK << COOP_NS_INV_SHIFT)) | (u32)(v < 0 ? 0 : v) << COOP_NS_INV_SHIFT);
            }
        }
        h = &pm->hist[t->f & 15];
        if ((s_sync.mouthN++ & 15) == 0)
            coop_log(276, t->f, COOP_NS_INV(t->mouth), q->m_invincible_timer);
    }
    if (t->anim != h->anim && !hold && (s_sync.animN++ & 15) == 0)
        coop_log(48, t->f, t->anim, h->anim); /* DESYNC: an animation the owner plays and our run does not */
    /* the same animation at another frame of it (a meeting mid-animation: an
       idle's, a sleep's phase): its frame moves by the difference too, in
       1/16 frames, a loop's the short way round. Within 1/16 is the rounding
       of a speed that is not whole (a walk's): left, or it dithers. */
    body = q->m_models.m_body_models[q->get_body_model_id(q->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    dfr = alen = 0;
    if (t->anim == h->anim && t->afr != h->afr && (u32)(t->anim << 2) == q->m_char_file_base && body != 0) {
        dfr = (s32)t->afr - (s32)h->afr;
        if ((body->num_frames_and_flags & ANIM_FLAG_MASK) == 0)
            alen = (s32)((body->num_frames_and_flags & ANIM_FRAME_COUNT_MASK) >> 8);
        if (alen > 0) {
            dfr %= alen;
            if (dfr > alen / 2)
                dfr -= alen;
            else if (dfr < -alen / 2)
                dfr += alen;
        }
        if (dfr >= -1 && dfr <= 1)
            dfr = 0;
    }
    adopt = t->anim != h->anim && t->anim < 256 && (healed || (u32)(h->anim << 2) == q->m_char_file_base);
    if ((dx | dy | dz | da | dm | dh | dvx | dvy | dvz | dfr) == 0 && t->anim == h->anim && t->area == h->area &&
        !healed && !hold && (step < 0 || step == hv->step) && !(sp && ((tv->tm ^ hv->tm) & S16_MAX)) && !di) {
        pm->corrOk++;
        return;
    }
    pm->corrN++;
#if COOP_LOG
    { /* (log 182: why, per 256 frames) */
        if (dx | dy | dz | da) {
            static u8 s_crash_t;
            s_crash_w[0]++;
            if ((s_crash_t++ & 3) == 0) { /* 221/222 (1 in 4) which copy, by how much (fx>>6), state */
                coop_log(221, t->f * 10 + pm->slot, dx >> 6, dz >> 6);
                coop_log(222, t->f * 10 + pm->slot, dy >> 6, da | (int)(hold ? 1 << 20 : 0) | (int)(t->st != h->st ? 1 << 21 : 0));
            }
        }
        if (dh | dvx | dvy | dvz) s_crash_w[1]++;
        if (dfr) s_crash_w[2]++;
        if (sp && ((tv->tm ^ hv->tm) & S16_MAX)) s_crash_w[3]++;
        if (step >= 0 && step != hv->step) s_crash_w[4]++;
        if (t->anim != h->anim || t->area != h->area || dm) s_crash_w[5]++;
        if (healed || hold) s_crash_w[6]++;
        if (adopt) s_crash_w[7]++;
    }
#endif
    if (adopt) /* (healed: the one its Init set is not the owner's either) */
        coop_anim_adopt(q, t->st, t->anim, t->afr, lag); /* at the owner's frame now (coop_head.cpp) */
    aligned = 0;
    if (!hold && (u32)q->m_state == t->st && (healed || t->st == h->st)) {
        /* the same state: its step and its timer the owner's, as far along
           as the owner's is now (unless ours moved on since f: that one's
           own, the next truth's) */
        if (step >= 0 && q->m_state_step != step && (healed || adopt || q->m_state_step == hv->step)) {
            coop_sync_step_in(q, step);
            aligned = 1;
        }
        if (sp && (tv->tm & S16_MAX) != S16_MAX && !coop_sync_talk_stats(t->st)) {
            s32 tt = (s32)(tv->tm & S16_MAX) - lag, ht = (s32)(hv->tm & S16_MAX) - lag;
            if (tt < 0)
                tt = 0;
            if (ht < 0)
                ht = 0;
            if (tt != (s32)q->m_state_timer && (healed || adopt || aligned || (s32)q->m_state_timer == ht)) {
                q->m_state_timer = (u16)tt;
                aligned |= 2;
            }
        }
        if (sp && coop_sync_talk_stats(t->st) && (tv->tm & COOP_TM_TALK) && ((tv->tm ^ hv->tm) & U8_MAX) &&
            (tv->step & 15) >= 2 && q->m_state_step >= 2 && (u8)(q->m_head_rot[0] >> 8) != (u8)tv->tm) {
            /* both talking: the head's pitch its owner's (the box, the target are its console's).
               Both turned (past step 1: a talk begun late here turns later); one already
               there keeps its low bits (the talk's end eases it back: as many frames) */
            q->m_head_rot[0] = (s16)((s8)(u8)tv->tm << 8);
            q->m_head_rot_mode = 3;
        }
        if (sp && adopt)
            coop_sync_once(q, tv->tm);
        if (aligned && (s_sync.alignN++ & 15) == 0) /* 31 f state step*100000+timer (ours now) */
            coop_log(31, t->f, (int)(t->st & U16_MAX), (int)q->m_state_step * 100000 + q->m_state_timer);
    }
    if (hold) {
        /* our run's own motion since f is not the owner's: the player goes
           where the truth is, carried on by its last step, at its speeds */
        const CoopLinkStepOwn *p = &pm->rxr[(t->f - 1) & 15];
        s32 vx = 0, vy = 0, vz = 0, n = F - 1 - tf;
        if (p->f == (s16)(t->f - 1)) {
            vx = t->x - p->x; vy = t->y - p->y; vz = t->z - p->z;
            if (coop_sync_abs(vx) + coop_sync_abs(vy) + coop_sync_abs(vz) > (128 << 12))
                vx = vy = vz = 0; /* a warp, not a step */
        }
        dx = t->x + vx * n - q->m_pos.x; dz = t->z + vz * n - q->m_pos.z; /* (log) */
        q->m_pos.x = t->x + vx * n; q->m_pos.y = t->y + vy * n; q->m_pos.z = t->z + vz * n;
        q->m_prev_pos.x = q->m_pos.x - vx; q->m_prev_pos.y = q->m_pos.y - vy; q->m_prev_pos.z = q->m_pos.z - vz;
        q->m_angle.y = q->m_prev_angle.y = t->ry;
        q->m_is_airborne = (u8)(t->mouth >> 15); /* (its owner's: the objects here read it as there) */
        if (sp) {
            q->m_horz_speed = tv->h;
            q->m_speed.x = coop_sync_vx(tv->xz); q->m_speed.y = tv->y; q->m_speed.z = coop_sync_vz(tv->xz);
        }
        for (g = tf + 1; g < F; g++) {
            h = &pm->hist[g & 15];
            if (h->f == (s16)g) {
                h->x = t->x + vx * (g - tf); h->y = t->y + vy * (g - tf); h->z = t->z + vz * (g - tf);
                h->ry = t->ry;
                h->anim = t->anim;
                h->mouth = (u16)((h->mouth & ~COOP_NS_MM) | ((h->mouth + dm) & COOP_NS_MM));
                h->area = t->area;
            }
            if (sp && pm->hv[g & 15].f == (s16)g) {
                u16 tm = pm->hv[g & 15].tm;
                u8 st = pm->hv[g & 15].step;
                pm->hv[g & 15] = *tv;
                pm->hv[g & 15].f = (s16)g;
                pm->hv[g & 15].tm = tm; /* (its timer and step: ours, held still) */
                pm->hv[g & 15].step = st;
            }
        }
        if ((s_sync.holdN++ & 31) == 0)
            coop_log(50, t->f, (coop_sync_abs(dx) + coop_sync_abs(dz)) >> 12, (int)(t->st & U16_MAX));
        return;
    }
    q->m_pos.x += dx; q->m_pos.y += dy; q->m_pos.z += dz;
    q->m_prev_pos.x += dx; q->m_prev_pos.y += dy; q->m_prev_pos.z += dz;
    q->m_angle.y += da; q->m_prev_angle.y += da;
    if (dfr != 0) /* (dfr: no animation taken) */
        body->curr_frame = coop_sync_frame_in(body, body->curr_frame + (fx32)(dfr << 8));
    if (healed && sp) { /* a new state: its speeds as the owner's had them */
        q->m_horz_speed = tv->h;
        q->m_speed.x = coop_sync_vx(tv->xz); q->m_speed.y = tv->y; q->m_speed.z = coop_sync_vz(tv->xz);
    } else {
        q->m_horz_speed += dh;
        q->m_speed.x += dvx; q->m_speed.y += dvy; q->m_speed.z += dvz;
    }
    for (g = tf + 1; g < F; g++) {
        CoopSyncV *v = &pm->hv[g & 15];
        h = &pm->hist[g & 15];
        if (h->f == (s16)g) {
            h->x += dx; h->y += dy; h->z += dz; h->ry += da;
            if (h->anim == t->anim)
                h->afr = (u16)(alen > 0 ? ((s32)h->afr + dfr + alen) % alen : (s32)h->afr + dfr);
            else /* the animation taken: where coop_anim_adopt put it (its frame at f, a frame a frame on) */
                h->afr = (u16)(t->afr + (g - tf) * 16);
            h->anim = t->anim;
            if (healed)
                h->st = t->st;
            h->mouth = (u16)((h->mouth & ~COOP_NS_MM) | ((h->mouth + dm) & COOP_NS_MM));
            h->area = t->area;
        }
        if (v->f == (s16)g) { /* (x, z: >> 8 both sides, the difference stays exact) */
            v->h += dh; v->y += dvy;
            v->xz = (s32)(((u32)(u16)(s16)((coop_sync_vx(v->xz) + dvx) >> 8) << 16) |
                          (u16)(s16)((coop_sync_vz(v->xz) + dvz) >> 8));
            if (aligned & 1)
                v->step = (u8)step;
            if (aligned & 2) {
                s32 tm = (s32)(tv->tm & S16_MAX) - (g - tf);
                v->tm = (u16)((v->tm & COOP_TM_ONCE) | (tm < 0 ? 0 : tm));
            }
        }
    }
    if ((pm->corrN & 31) == 1)
        coop_log(32, t->f, (coop_sync_abs(dx) + coop_sync_abs(dz)) >> 12, da);
}
/* Every frame our run has reached and its truth is here, oldest first. */
static void coop_sync_correct_member(CoopSyncMember *pm, s32 F) {
    s32 g;
    if (g_players[pm->slot] == 0)
        return;
    for (g = pm->rxDone + 1; g < F; g++) {
        const CoopLinkStepOwn *t = &pm->rxr[g & 15];
        if (g < F - 15) {
            pm->rxDone = g; /* too old: dropped */
            continue;
        }
        if (t->f != (s16)g) {
            if ((s16)(pm->rx.f - (s16)g) <= 0)
                break;    /* not here yet: next time */
            /* lost (a newer one is here, none for g will come): the next
               truth holds g's difference too. Waiting stopped every
               correction until g fell out of the ring (15 frames). */
            pm->rxDone = g;
            continue;
        }
        if (g > COOP_LS_MEET && pm->rngF[g & 15] == (s16)g && pm->rng[g & 15] != s_sync.rngMine[g & 15]) {
            /* (before the meeting each drew alone: not a desync) */
            /* DESYNC: the two worlds drew differently from the random state
               (49: the first frame it happened, then every 64th frame) */
            if (s_sync.rngBadF < 0) {
                s_sync.rngBadF = g;
                coop_log(49, g, s_sync.rngMine[g & 15], pm->rng[g & 15]);
            } else if ((s_sync.rngBadN & 63) == 0) {
                coop_log(47, g, s_sync.rngMine[g & 15], pm->rng[g & 15]);
            }
            s_sync.rngBadN++;
        }
        coop_sync_fix(pm, F, t, g);
        pm->rxDone = g;
    }
}
static void coop_sync_correct(s32 F) {
    int k;
    for (k = 0; k < s_sync.nm; k++)
        coop_sync_correct_member(&s_sync.m[k], F);
}
#endif

/* The session ends (the other left, never came, or this console leaves the
   level): the next packets say so at once, so the other stops waiting too.
   From here the other player is a puppet of its sent state (coop_puppet_behavior). */
static void coop_doors_drop(void);
/* A held copy (coop_puppet_behavior: it runs none of its own code) shows the
   objects its owner's state and step while the stage runs, as they are on
   the owner's console (Bowser's intro talk asks the player's state: a
   stale one said yes here only). Ours goes back before the link step reads
   it (its history, the next truth's check). */
static void coop_puppet_out(void) {
    int k;
    for (k = 0; k < s_sync.nm; k++) {
        CoopSyncMember *pm = &s_sync.m[k];
        daPly_c *q = g_players[pm->slot];
        if (!pm->pupOn)
            continue;
        pm->pupOn = 0;
        if (q != 0 && (u32)q->m_state == pm->rx.st) { /* (an object changed it meanwhile: as on the owner's) */
            q->m_state = (daPly_c::MachineState *)pm->pupSt;
            q->m_state_step = pm->pupStep;
        }
    }
}
static void coop_puppet_in(void) {
    int k;
    for (k = 0; k < s_sync.nm; k++) {
        CoopSyncMember *pm = &s_sync.m[k];
        daPly_c *q = g_players[pm->slot];
        const CoopSyncV *v = &pm->rxv[COOP_NS_AT(pm->rx.f)];
        if (q == 0 || pm->pupOn || !pm->started || pm->stDiff < 2 || s_sync.F <= COOP_LS_MEET || coop_frame_from_16(pm->rx.f) < 0 || pm->rx.st == 0)
            continue;
        pm->pupOn = 1;
        pm->pupSt = (u32)q->m_state;
        pm->pupStep = q->m_state_step;
        q->m_state = (daPly_c::MachineState *)pm->rx.st;
        if (v->f == pm->rx.f)
            q->m_state_step = (u8)(v->step & 15);
    }
}
extern "C" int coop_dropped_4(u8 sess, u8 epoch); /* coop_four.cpp */
/* A player leaves the level we stay in (a star, a death, an exit, a door to
   another level): what it collected here stays collected (the coins, red
   coins and silver stars are gone from the world on every console), so its
   counters come to ours instead of going with it. Without this, the red coin
   or silver star star could no longer appear (issue #16, #15) and the coin
   count dropped. Not when we are the one leaving to where our counters start
   over (our next level counts anew). */
extern s8 g_next_sublevel;
extern const signed char g_sublevel_level_table[];
extern u8 s_return_state; /* (stage_scene.cpp: the queued level change's return, LEVEL_RETURN_*) */
#define COOP_RETURN_DEATH 2 /* LEVEL_RETURN_DEATH */
#define COOP_RED_COINS 8    /* a level's red coins (the red coin star at 8; the game counts to 99) */
static int coop_arena_of(int lv); /* (boss_arena.inc: a boss fight's sublevel) */
/* The game keeps the counters from sublevel from to sublevel to as
   dScStage_c::init_resources does: the same course, not the castle, not a
   boss fight (Bowser's three, the three character fights: they start over
   there). A death goes to the castle. */
static int coop_course_keeps(int from, int to) {
    if ((u32)from > SUBLEVEL_VS_MAIN || (u32)to > SUBLEVEL_VS_MAIN)
        return 0;
    return g_sublevel_level_table[to] == g_sublevel_level_table[from] && g_sublevel_level_table[to] >= 0 &&
           g_sublevel_level_table[to] != COURSE_CASTLE && !coop_arena_of(to);
}
static int coop_counters_kept(void) { /* our level change, queued: our counters go with us */
    return g_next_sublevel >= 0 && s_return_state != COOP_RETURN_DEATH && coop_course_keeps(g_current_sublevel, g_next_sublevel);
}
/* (slot's counters onto slot to's: to is 0, ours, or the keeper's slot in a session) */
static void coop_fold_slot(int slot, int to) {
    if (slot <= 0 || slot >= COOP_MAX_PLAYERS || to < 0 || to >= COOP_MAX_PLAYERS || to == slot || (g_next_sublevel >= 0 && !coop_counters_kept()))
        return;
    coop_log(259, slot * 10 + to, g_num_coins[slot], g_num_red_coins[slot] * 10 + g_num_stage_stars[slot]);
    s_folded |= (u8)(1u << (coop_puppet_to_aid(slot) & (COOP_MAX_PLAYERS - 1)));
    g_num_coins[to] = (short)(g_num_coins[to] + g_num_coins[slot] > 255 ? 255 : g_num_coins[to] + g_num_coins[slot]);
    g_num_red_coins[to] = (s8)(g_num_red_coins[to] + g_num_red_coins[slot] > COOP_RED_COINS ? COOP_RED_COINS : g_num_red_coins[to] + g_num_red_coins[slot]);
    g_num_stage_stars[to] = (s8)(g_num_stage_stars[to] + g_num_stage_stars[slot]);
}
/* What one player collected goes to one console only (issue #25): every
   console added it to its own count, and once the session formed again each
   one's count came to the others, so the coins doubled at each departure or
   arrival. A leaver's counters go to the keeper's: the lowest aid still in
   the level. When a session ends, a player may stay: its counters wait here
   (by aid) until it is seen where its counters start over or gone (they go
   to the keeper) or back in a session with us (its own count comes with
   it). In another part of the same course it still has them (issue #52). */
struct CoopCoinPark { s16 coins; s8 red, stars; u8 on, wait; }; /* (wait: its frames on its way, coop_coin_park_step) */
static CoopCoinPark s_coin_park[COOP_MAX_PLAYERS];
static u16 s_coin_park_visit; /* s_level_visit at the park */
static int coop_coin_keeper(int gone);  /* (title.inc: from the blobs) */
static void coop_coin_park_step(void);  /* (title.inc, each frame) */
static void coop_give_step(void);       /* (title.inc, each frame) */
static void coop_coin_park(int slot) {
    int aid = coop_puppet_to_aid(slot) & (COOP_MAX_PLAYERS - 1);
    CoopCoinPark *k = &s_coin_park[aid];
    if (g_next_sublevel >= 0)
        return; /* (we leave: our next level counts anew) */
    if (s_coin_park_visit != s_level_visit) {
        MI_CpuClear8(s_coin_park, sizeof(s_coin_park));
        s_coin_park_visit = s_level_visit;
    }
    coop_log(286, aid, g_num_coins[slot], g_num_red_coins[slot] * 10 + g_num_stage_stars[slot]);
    if (!k->on) /* (B 29/12, night review) one given back (coop_peer_counters) or to its keeper is spent: none of it again.
                   Added to, every join's start over (coop_sync_end) put its count again over the last: a pipe to another
                   part of the course after two joins, its coins three times on our HUD, early the 100 coins' star */
        k->coins = k->red = k->stars = 0;
    k->coins = (s16)(k->coins + g_num_coins[slot]);
    k->red = (s8)(k->red + g_num_red_coins[slot]);
    k->stars = (s8)(k->stars + g_num_stage_stars[slot]);
    k->on = 1;
    k->wait = 0;
}
static void coop_mouth_part_all(void); /* (actor_fixes.inc) */
static int coop_counters_leave(void); /* (title.inc: our session ends, issue #52) */
static void coop_sync_end(int why) {
    CoopLinkStep *o = (CoopLinkStep *)(void *)coop_send_enemies();
    int was = s_sync.phase != 0;
    int keeps = was ? coop_counters_leave() : (o->sess & COOP_SESS_KEEPS) != 0; /* (before the members go; the scene change after: the same record) */
    coop_lab_warp_clear();
    if (was)
        coop_log(22, s_sync.F, s_sync.m[0].last, why);
    s_sync.phase = 0;
    coop_hot_run();
    s_sync_pending = 0;
#if !COOP_NOLS
    coop_transfer_clear();
#endif
    coop_doors_drop(); /* a door mid-swing for the other player: closed */
    coop_puppet_out();
    if (was)
        coop_mouth_part_all(); /* one held by a copy comes out, a copy held lets go (they are parked from here) */
    o->sess = (u8)(s_sync_generate << 3 | (keeps ? COOP_SESS_KEEPS : 0)); /* (4-player mode: our last frame is o->last, the others run us up to there) */
    /* its number is done, a start over's too: the plan still gives it to us
       a while, and with a leaver still seen here we met it again at once, a
       start that reset our last record before the leaver read it (#52) */
    s_sync_generate_done = s_sync_generate;
    /* alone from here: the other player is not shown (coop_puppet_behavior
       hides it) and its counters no longer add to ours */
    g_num_players = 1;
    {
        int i;
        for (i = 1; i < COOP_MAX_PLAYERS; i++) {
            if (g_num_coins[i] != 0 || g_num_red_coins[i] != 0 || g_num_stage_stars[i] != 0)
                coop_coin_park(i);
            g_num_coins[i] = 0;
            g_num_red_coins[i] = 0;
            g_num_stage_stars[i] = 0;
        }
    }
}

/* The link step while the lockstep runs: returns 1 when it handled it. */
void coop_native_order(daPly_c *local);
extern "C" void coop_cannon_frame(const u8 *paused); /* (coop_cannon.cpp) */
extern "C" void coop_cannon_pre(dActor_c *a);
extern "C" void coop_cannon_debug_warp(void);
static void coop_sync_spawn(CoopSyncMember *pm);
static void coop_blob_step(void);
static int coop_blob_ready(void);
static void coop_health_spawn(int slot);
static void coop_health_step(s32 F);
static int coop_meet_now(void);
static void coop_meet_sync(void);
static void coop_meet_cool(void);
static int coop_in_course(void);
void coop_set_peer_char_of(int slot, int c);
int coop_current_star(void);
static void coop_cap_hook_in(void);
static void coop_uid_base(void);
extern "C" u16 OS_GetTickLo(void);
extern "C" void OS_SpinWait(u32 cycles);
