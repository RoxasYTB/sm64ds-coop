/* coop_native.cpp's part: frame F: the frame's step, the local sample, the session's start. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* Frame F, both consoles at the same point (the end of the link step, before
   the stage runs F): the chunks the first one's record for F counts are
   written in, on both (the first one's own values, as they were when it
   made the chunk: both hold the same from here); then the fingerprints. */
#if !COOP_NOLS /* (no lockstep: no world transfer, no repair, no fingerprints) */
#define COOP_REP_GAP 150 /* frames from one repair to the next at least */
static const CoopLinkStepIn *coop_rec_of_aid(int aid, s32 F) {
    int slot = coop_slot_of_aid(aid);
    const CoopSyncMember *pm;
    if (aid == coop_get_local_aid())
        return &s_sync.loc[F & 31];
    pm = coop_sync_member_of(slot);
    return pm != 0 && pm->aid == aid ? &pm->in[F & 31] : 0;
}
static void coop_transfer_repair(s32 F) {
    int aid, k, me = coop_get_local_aid(), T = -1, S = -1;
    u8 all = (u8)(1u << me);
    if (F - s_repair_last < COOP_REP_GAP || F < COOP_LS_MEET + 60)
        return; /* (the same test on all: frames and records only) */
    for (k = 0; k < s_sync.nm; k++)
        all |= (u8)(1u << s_sync.m[k].aid);
    for (aid = 0; aid < COOP_MAX_PLAYERS && T < 0; aid++) { /* the first ask, by aid */
        const CoopLinkStepIn *r = (all >> aid) & 1 ? coop_rec_of_aid(aid, F) : 0;
        if (r != 0 && (r->keys & COOP_IN_REPAIR)) {
            T = ((r->keys >> COOP_IN_REPAIR_LO) & 1) | ((r->keys >> COOP_IN_REPAIR_HI) & 2);
            if (!((all >> T) & 1))
                T = -1;
        }
    }
    for (aid = 0; aid < COOP_MAX_PLAYERS && S < 0; aid++) /* the world's: the lowest other */
        if (((all >> aid) & 1) && aid != T)
            S = aid;
    if (T < 0 || S < 0)
        return;
    s_repair_last = F;
    s_repair_want = 0;
    if (s_repair_join)
        coop_log(237, F, T, S);
    s_repair_join = 0;
    s_repair_last_t = (u8)T;
    s_transfer_repair++;
    s_sync.desync = 0; /* (the next one dumped and logged again) */
    coop_transfer_reset();
    s_transfer.done = 0;
    s_transfer.s_aid = (u8)S;
    s_transfer.nAid = (u8)T;
    s_transfer.rcv = (u8)(all & ~(1u << me));
    s_transfer.role = me == S ? 1 : me == T ? 2 : 4;
    /* (the apply counts of frames up to F + delay went out before this: none
       applies there, the first chunk cannot be acknowledged that soon) */
    s_transfer.pcmdLast = F + COOP_LS_DELAY + 2;
    s_transfer_mf = F + 2;
    coop_log(199, F, s_transfer_repair * 10 + T, S * 10 + s_transfer.role);
}
static void coop_transfer_apply_at(s32 F) {
    u8 tgt;
    if (!s_transfer.on || s_transfer.done || (s_transfer.role != 1 && s_transfer.role != 2 && s_transfer.role != 4))
        return;
    if (s_transfer_m == 0) { /* (the tables come with the indexing, frame MF) */
        coop_transfer_fingerprint_step(F);
        return;
    }
    tgt = s_transfer.role == 1 ? s_transfer.cmd[F & 31] : s_transfer.pcmd[F & 31];
#if COOP_PERF
    u32 pw0 = OS_GetTickLo(), pw1, pw2;
    u16 pwn = s_transfer.nApp;
#endif
    while ((u8)s_transfer.nApp != tgt && (u8)(tgt - (u8)s_transfer.nApp) < 128) {
        if (s_transfer.role == 1) {
            int r = s_transfer.nApp % COOP_WX_R;
            if (s_transfer.nApp == s_transfer.genN)
                break;
            coop_transfer_take_data(COOP_WX_RW(r), s_transfer_m->rawl[r]);
        } else {
            int r = s_transfer.nApp % COOP_WX_RR;
            if (s_transfer.nApp == s_transfer.rxNext)
                break; /* (not here: the record cannot say so, but never trust it) */
            coop_transfer_take_data(COOP_WX_RX(r), s_transfer_m->rxl[r]);
        }
        s_transfer.nApp++;
    }
#if COOP_PERF
    pw1 = OS_GetTickLo();
#endif
    coop_transfer_fingerprint_step(F);
#if COOP_PERF
    pw2 = OS_GetTickLo();
#endif
    coop_transfer_man_step();
#if COOP_PERF
    s_perf_w[0] = (u16)(s_transfer.nApp - pwn);
    s_perf_w[1] = pw1 - pw0;
    s_perf_w[2] = pw2 - pw1;
    s_perf_w[3] = OS_GetTickLo() - pw2;
#endif
    if ((s_transfer.role == 1 && s_transfer.txFin && s_transfer.nApp == s_transfer.txTotal) ||
        ((s_transfer.role == 2 || s_transfer.role == 4) && s_transfer.rxFin && s_transfer.nApp == s_transfer.rxTotal))
        coop_transfer_end(0);
}
/* once per frame */
static void coop_transfer_tick(void) {
    coop_transfer_gap_check();
    if (!s_transfer.on || s_transfer.done)
        return;
    if (s_transfer.idle < 65535)
        s_transfer.idle++;
    if (s_transfer.t < 65535)
        s_transfer.t++;
    if (s_transfer.t % 60 == 0)
        coop_log(96, s_transfer.rxNext, s_transfer.txAck, s_transfer.nApp); /* progress, every 2 s */
    if (s_transfer.t > 900)
        coop_transfer_end(1); /* 30 s: given up (the session ends, coop_sync_step) */
}
/* a transfer under way: the two worlds still differ (no desync line) */
static int coop_transfer_busy(void) {
    return s_transfer.on && !s_transfer.done && s_transfer.role != 3;
}
#endif
/* x->wxf's bit 0 (the host's plan starts no arrival while it is set): a
   transfer runs here, or one ended under 8 frames ago, or an arrival's
   second pass is asked and not begun (60 frames at most: an ask none
   takes stops no arrival). The host reads its own live (coop_sync_plan_make):
   its record is a frame old, and it is the source. */
#if COOP_NOLS
static int coop_transfer_busy(void) { return 0; } /* (no world transfer: never) */
static int coop_transfer_flag_now(void) { return 0; }
#else
static int coop_transfer_flag_now(void) {
    return coop_native_running() &&
           (coop_transfer_busy() || s_sync.F - s_transfer_end_f < 8 || (s_repair_want && s_repair_join && s_sync.F - s_transfer_end_f < 60));
}
#endif
static void coop_view_frame(void);
static void coop_hot_frame(s32 F);
/* frame pacing and the frame's send (coop_pace.cpp): timing only */
extern "C" void coop_pace_tick(int lead, int calm);
extern "C" u32 coop_pace_late(void);
extern "C" void coop_pace_perf(s32 F, int held, u32 late);
#if !COOP_NOLS
extern "C" void coop_pace_here(void);
extern "C" void coop_pace_hold(void);
extern "C" void coop_pace_hold_end(void);
#endif
extern "C" void coop_pace_b_take(int *a, int *b, int *c);
extern "C" int coop_pace_late_take(void);
#if COOP_LOG
#if !COOP_NOLS
static s64 s_hold_t_0;
static u8 s_hold_why; /* (log 184) */
#endif
static u32 s_hold_n, s_hold_ms, s_hold_max; /* (log 181) holds, their time, the longest */
#endif
#if !COOP_NOLS
extern "C" u32 coop_pace_catch_n(void);
#endif
#include "nitro/pad/pad_input.h"
extern s8 g_next_sublevel;
extern daPly_c::MachineState st_no_control; /* st_no_control (a star dance, a cutscene) */
static void coop_star_dance_free(s32 F); /* (players.inc) */
static void coop_silver_end(s32 F);
#if !COOP_NOLS
static int coop_peer_left(void);
#endif
extern "C" void coop_flags_lakitu(void); /* mods/extra/coop_flags.cpp */
#if !COOP_NOLS
static u16 s_late_n, s_late_send; /* frames whose sample waited for the hold's end, of them sent at once (log 98) */
#endif
/* this console's input locks (mods/extra/coop_lock.cpp) */
extern "C" void coop_lock_in(CoopLinkStepIn *cur, s32 F, s32 lo, s32 hi);
extern "C" void coop_lock_out(s32 F, InputLogRecord *r);
extern "C" void coop_lock_player(void);
/* The 4-player mode: members that left go after their last frame, on every
   console at the same frame (their player is hidden from there: coop_puppet_behavior).
   Returns how many went. */
#if !COOP_NOLS
static void coop_transfer_drop_aid(int aid);
#endif
static void coop_doors_drop_slot(int slot);
extern "C" void coop_gates_drop_slot(s32 F, int slot); /* (coop_door.cpp) */
static void coop_mips_music_step(void); /* (actor_fixes.inc) */
static void coop_mouth_part(daPly_c *g); /* (actor_fixes.inc) */
static void coop_mouth_free(daPly_c *p); /* (actor_fixes.inc) */
static int coop_sync_drop(s32 F) {
    int k = 0, n = 0, j;
    while (k < s_sync.nm) {
        CoopSyncMember *pm = &s_sync.m[k];
        int slot = pm->slot & (COOP_MAX_PLAYERS - 1);
        if (pm->endF < 0 || (!COOP_NOLS && F <= pm->endF)) {
            k++;
            continue;
        }
        coop_log(162, F, pm->aid, slot);
#if !COOP_NOLS
        coop_transfer_drop_aid(pm->aid);
#endif
        coop_doors_drop_slot(slot); /* a door mid-swing for it: closed */
        coop_gates_drop_slot(F, slot);
        coop_mouth_part(g_players[slot]); /* the one it held comes out, it leaves any mouth (parked from here) */
        {   /* the same keeper on every console (the members, in step): its slot */
            int keep = coop_get_local_aid(), to = 0;
            for (j = 0; j < s_sync.nm; j++)
                if (j != k && s_sync.m[j].endF < 0 && s_sync.m[j].aid < keep) {
                    keep = s_sync.m[j].aid;
                    to = s_sync.m[j].slot & (COOP_MAX_PLAYERS - 1);
                }
            if (pm->keeps)
                coop_coin_park(slot); /* its counters went with it: they come back with it (issue #52) */
            else
                coop_fold_slot(slot, to);
        }
        g_num_coins[slot] = 0;
        g_num_red_coins[slot] = 0;
        g_num_stage_stars[slot] = 0;
        s_sync.slotPaused[slot] = 0;
        s_sync.msgNow[slot] = s_sync.ansNow[slot] = 0;
        for (j = k; j + 1 < s_sync.nm; j++)
            s_sync.m[j] = s_sync.m[j + 1];
        s_sync.nm--;
        coop_sync_member_clear(&s_sync.m[s_sync.nm], 255, 255);
        n++;
    }
    if (n)
        coop_hot_member();
    return n;
}
/* This frame's local sample, filed under frame F + delay: every frame after
   the last written up to there, once (s_link_step_w). */
static void coop_sync_capture(s32 F) {
    CoopLinkStepIn cur;
#if !COOP_NOLS
    u8 cmd;
#endif
#if COOP_NOLS
    s32 f, want = F; /* (no lockstep: our player runs its pad of this frame) */
#else
    s32 f, want = F + COOP_LS_D();
#endif
    cur.keys = g_local_input_record.keys;
    cur.yaw = g_local_input_record.input_yaw;
    cur.tx = (u8)g_local_input_record.touch.x;
    cur.ty = (u8)g_local_input_record.touch.y;
    /* bit 7: this console's pause menu is open (its player stands still) */
    if (g_controller_inputs[0].mode != s_sync.modeSet)
        s_sync.myMode = g_controller_inputs[0].mode; /* changed in the pause menu */
    cur.touch = (u8)((g_local_input_record.touch.touch & 1) | ((s_sync.myMode & 3) << 1) | (g_game_paused ? COOP_IN_PAUSED : 0) |
                     (g_players[0] != 0 ? COOP_IN_HAS_PLAYER | ((g_players[0]->m_character & COOP_IN_CHAR_MASK) << COOP_IN_CHAR_SHIFT) : 0) |
                     ((g_save_block.file.event_flags & FILE_EVENT_LAKITU_TALK_DONE) ? COOP_IN_LAKITU_DONE : 0));
    if (s_sync.msgWas && !g_msg_box_open) {
        s_sync.msgSeq++; /* a local message box closed: its talker may go on */
        s_sync.msgAns = g_msg_choice_result & 3; /* with its choice, still held after the box */
    }
    s_sync.msgWas = g_msg_box_open;
    cur.pad = (u8)((s_sync.msgSeq & COOP_IN_MSG_SEQ) | s_sync.msgAns << COOP_IN_ANS_SHIFT);
    coop_lock_in(&cur, F, s_link_step_w + 1, want); /* a lock here: no input out (coop_lock.cpp) */
#if COOP_NOLS
    {   /* sm64ds-coop (1.4): out, the stick our check_input made, not our touch: its delta from its origin as it
           left it (dx, dy, unclamped), from (128, 96); none while it gave none (a touch's first 5 frames, the
           dead zone). A copy reads only its owner's newest record (COOP_NS_IN): a release or a touch of a frame
           or two it never saw, and its own origin, its 5 frames of a touch again (cnt) or of a new one (delay),
           at other frames than its owner's: a stick unlike its owner's while the finger stays (its run's dust,
           218: BOT-S3's l50s F436, Luigi's touch taken again, origin (158, 79), 1024 then 0; his copy's a new
           one, origin (128, 96), 3868). Each copy's origin is (128, 96) again every frame (the records' loop);
           ours reads its own touch there, and the lock's sample (coop_lock_in, above) is ours as it was. Its touch
           bit only while our check_input read a touch: a camera arrow held, the D-pad walks us, not the stick of
           our last touch (G7b) */
        const u16 *c = (const u16 *)g_controller_inputs; /* (ours: dx, dy, mag at 8; their low bytes) */
        u32 x = 128, y = 96;
        if (c[4] != 0)
            x += c[0], y += c[1];
        cur.tx = (u8)x;
        cur.ty = (u8)y;
        cur.touch &= ((const u8 *)c)[20] - 2u; /* (touching, 0 or 1: ~1 or ~0) */
    }
#endif
#if !COOP_NOLS /* (no lockstep: no repair) */
    if (s_repair_want && s_four && !s_repair_join) { /* (whom: from all the fingerprints held now) */
        u8 t = coop_repair_pick(coop_get_local_aid() & (COOP_MAX_PLAYERS - 1));
        if (t == 255)
            s_repair_want = 0;
        else
            s_repair_t = t;
    }
    if (s_repair_want) /* a repair asked, of aid s_repair_t (no buttons: PAD_ALL_MASK 0x2fff; past the lock) */
        cur.keys |= (u16)(COOP_IN_REPAIR | (s_repair_t & 1) << COOP_IN_REPAIR_LO | (s_repair_t & 2) << COOP_IN_REPAIR_HI);
    else
#endif
    if (coop_boss_ask(F))
        cur.keys |= COOP_IN_BOSS_WAIT; /* (issue #12) */
    /* before the other player is here (frame COOP_LS_MEET) our own runs
       only on this console: it keeps its live input, no gap at a meeting
       (the other never reads our records before MEET) */
    if (F < COOP_LS_MEET) {
        s_sync.loc[F & 31] = cur;
        coop_cap_put(&s_sync.loc[F & 31], F); /* (our lost cap's bit for that frame) */
    }
    /* the world's chunks both apply at frame F + delay: the first one's
       acknowledged count (the newcomer holds them by then), back to the end
       of an object: one whole at one frame, never half of it run a frame
       with the other half the console's own (a Grindel's position from its
       old speed: the two apart for good). A window nearly full of one big
       actor's: as acknowledged. */
#if !COOP_NOLS
    if (s_transfer.on && s_transfer.role == 1) {
        for (; s_transfer.okScan != s_transfer.txAck; s_transfer.okScan++)
            if (!s_transfer.cut[s_transfer.okScan % COOP_WX_R])
                s_transfer.okAck = (u16)(s_transfer.okScan + 1);
        if ((u16)(s_transfer.txAck - s_transfer.okAck) >= COOP_WX_WIN - 2) {
#if COOP_DEBUG
            coop_log(209, s_sync.F, s_transfer.okAck, s_transfer.txAck);
#endif
            s_transfer.okAck = s_transfer.txAck;
        }
#if COOP_DEBUG
        {
            static u16 lastOk;
            if (s_transfer.okAck != lastOk)
                coop_log(211, s_sync.F, s_transfer.okAck, s_transfer.txAck);
            lastOk = s_transfer.okAck;
        }
#endif
    }
    cmd = (u8)(s_transfer.on && s_transfer.role == 1 ? s_transfer.okAck : s_transfer.nApp);
#endif
    for (f = s_link_step_w + 1; f <= want; f++) {
        s_sync.loc[f & 31] = cur;
        coop_cap_put(&s_sync.loc[f & 31], f); /* (our lost cap's bit for that frame: cap_loss.inc) */
#if !COOP_NOLS
        s_transfer.cmd[f & 31] = cmd;
#endif
#if COOP_STATS
        s_link_step_t[f & 63] = (u32)OS_GetTick();
#endif
    }
    if (want > s_link_step_w)
        s_link_step_w = want;
}
#if COOP_DEBUG
static void coop_trace_y(int tag) { /* (probe) the traced object's y, here; after the transfer's apply, every word (141) */
    dActor_c *x;
#if !COOP_NOLS /* (no transfer: no apply to dump after) */
    if (s_lab_trace_did >= 0 && s_trace_dump > 0 && (tag == 3 || tag == 0)) {
        for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
            if (x->m_death_table_id == s_lab_trace_did && x->actor_id_value != PROFILE_PLAYER) {
                u32 o, z = coop_transfer_size(x);
                for (o = 64; o + 4 <= z; o += 4)
                    coop_log(141, s_sync.F * 10 + tag, (int)o, (int)*(const u32 *)((const u8 *)x + o));
                break;
            }
        s_trace_dump--;
    }
#endif
    if (s_lab_trace_did < 0 || s_sync.F < s_lab_trace_f - 2 || s_sync.F > s_lab_trace_f + 18)
        return;
    for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
        if (x->m_death_table_id == s_lab_trace_did && x->actor_id_value != PROFILE_PLAYER) {
            coop_log(216, s_sync.F * 10 + tag, (int)x->m_pos.y, (int)(u32)x);
            break;
        }
}
#else
#define coop_trace_y(t)
#endif
static int coop_can_meet(void);
#if COOP_LOG
static int coop_can_meet_why(void); /* (health_objects.inc) */
#endif
static void coop_sync_start_state(void) { /* our start state, sent with every packet */
    if (g_players[0] == 0)
        return;
    if (coop_get_sync()->dc[6] != (u16)(u32)g_players[0])
        coop_own_entrance(); /* (a session that starts in our player's level_enter, before coop_sync_world saw it: its
                                own entrance first, or every player stays on record id's spot, BitS 26/12) */
    s_sync.sx = g_players[0]->m_pos.x; s_sync.sy = g_players[0]->m_pos.y; s_sync.sz = g_players[0]->m_pos.z;
    s_sync.sry = g_players[0]->m_angle.y;
    s_sync.sch = (u8)((((dActor_c *)(void *)g_players[0])->create_param & 3) | (((coop_current_star() + 1) & 15) << 2));
    s_sync.segg = coop_egg_of(g_players[0]);
    coop_get_sync()->dc[6] = (u16)(u32)g_players[0]; /* spawned: no entrance snap when the session ends */
    if (s_sync.sx == 0 && s_sync.sz == 0)
        s_sync.sx = 1;
    s_sync.started = 1;
}
/* 4-player mode: a session given to us starts once every member is seen
   (its records here). Till then we play on alone, the session not running,
   and say we are in it: a record with our start state and no input (frames
   up to COOP_LS_MEET - 1 are never read). The last one in finds the others
   seen and begins at once, they a packet's way later: none waits at frame 0
   with a still picture (a hold of 40-75 ms at every meeting, log 184), and
   the delay's slack covers the rest (the first input read is frame
   COOP_LS_MEET's). */
#define COOP_NS_PEND_MAX 45 /* frames (1.5 s: a start over's COOP_PLAN_FR and the plan's way) */
static void coop_sync_pending_publish(void) {
    coop_sync_start_state();
    s_sync.started = 0; /* (taken again at our frame 0) */
    coop_sync_publish();
}
static int coop_sync_pending_start(void) { /* coop_meet_now_4 said yes: 1 begin now */
    coop_sync_merge();
    if (coop_sync_all_seen())
        return 1;
    s_sync.phase = 0;
    coop_hot_run();
    s_sync_pending = 1;
    s_sync_pending_n = 0;
    coop_sync_pending_publish();
    return 0;
}
static int coop_sync_pending_step(void) { /* each frame while pending: 1 begin now */
    const CoopPlan *pl = coop_plan_4();
    u8 me = pl->pl[coop_get_local_aid() & (COOP_MAX_PLAYERS - 1)];
    coop_sync_merge();
#if COOP_NOLS
    if ((me >> 3) != 0 && (me >> 3) != s_sync_generate && coop_can_meet() && g_next_sublevel < 0) {
        /* (no lockstep) the host's plan moved our start to another number: a start over of the one we
           were starting (a start counts as running it: coop_plan_info), another console come in the same frame.
           That one now, from its first frame. Before: our start broke (log 240 n 0), the others waited
           for us 45 frames, all cooled 180 (level 49 in 4P: each alone 6 s) */
        coop_log(327, s_sync_generate, me, s_sync_pending_n);
        s_sync_generate = (u8)(me >> 3);
        s_sync_role = (u8)(me & 7);
        s_sync_generate_done = s_sync_generate;
        coop_sync_reset();
        return coop_sync_pending_start();
    }
#endif
    if ((me >> 3) != s_sync_generate || !coop_can_meet() || g_next_sublevel >= 0 || coop_sync_any_gone() || ++s_sync_pending_n > COOP_NS_PEND_MAX) {
        coop_log(240, s_sync_pending_n, me, coop_sync_any_gone());
#if COOP_LOG
        coop_log(326, coop_can_meet_why(), g_next_sublevel, s_level_age); /* (which test broke it) */
#endif
        s_sync_pending = 0;
        s_sync.phase = 1;
        coop_hot_run();
        coop_sync_end(12);
        coop_meet_cool();
        return 0;
    }
    if (coop_sync_all_seen()) {
        coop_log(241, s_sync_pending_n, s_sync_generate, s_sync.nm);
        s_sync_pending = 0;
        s_sync.phase = 1;
        coop_hot_run();
        return 1;
    }
    coop_sync_pending_publish();
    return 0;
}
#if COOP_DEBUG
/* (debug) the lab's cmd 7: a player put somewhere at session frame F on
   every console (coop_lab_tick), the same frame everywhere. cmd 2 moves our
   own player alone, at once: its copies follow a truth later, and what they
   passed meanwhile (a door, a room's objects) ran apart, a divergence of the
   test bench's own (the warp sweep's doors). */
static s32 s_lab_warp_f = -1, s_lab_warp_x, s_lab_warp_y, s_lab_warp_z;
static u8 s_lab_warp_aid;
static s16 s_lab_warp_ry;
static void coop_lab_warp_clear(void) { s_lab_warp_f = -1; }
static void coop_lab_warp(s32 F) {
    daPly_c *p;
    if (s_lab_warp_f < 0 || (F & U16_MAX) != s_lab_warp_f)
        return;
    s_lab_warp_f = -1;
    p = g_players[coop_slot_of_aid(s_lab_warp_aid)];
    if (p == 0)
        return;
    p->m_pos.x = p->m_prev_pos.x = s_lab_warp_x;
    p->m_pos.y = p->m_prev_pos.y = s_lab_warp_y;
    p->m_pos.z = p->m_prev_pos.z = s_lab_warp_z;
    p->m_speed.x = p->m_speed.y = p->m_speed.z = 0;
    p->m_horz_speed = 0;
    p->m_angle.y = p->m_prev_angle.y = s_lab_warp_ry;
    coop_log(262, F, s_lab_warp_aid, s_lab_warp_x >> 12);
}
#endif
#if COOP_LOG
extern "C" u32 g_coop_perf_ab;
u32 g_coop_perf_ab; /* the lab's A/B (cmd 5): each bit set turns one optimization off; 0x100 log 272 */
#endif
static void coop_star_camera_release(void); /* (players.inc: a star the other took mid-cutscene, its camera) */
#if COOP_NOLS
static void coop_meet_watch(void); /* (four_sessions.inc) */
#endif
extern "C++" fBase_c *g_current_scene; /* (title.inc too) the root scene: the stage while g_players[0] is set */
extern "C" int coop_sync_step(void) {

    s32 F;
#if COOP_NOLS
    int slot, bossAsk;
#else
    int slot, waited = 0, held = 0, late, bossAsk;
#endif
    u16 vt, vt0;
    /* (G5 29/12, x145's family) the stage dying: its fade over, dScene_c::before_behavior marks it, its
       connect_proc makes it DYING and marks its actors (none goes before), their blocks go back, then its
       cleanup_resources clears g_players and g_camera, then g_scene_alive 0 (coop_sync_pre_scene ends the
       session there). Those frames g_players[k] and g_camera name freed blocks another may hold already:
       nothing below runs on them (coop_mouth_free, coop_star_camera_release, coop_puppet_out, the packages'
       frames, the session's take wrote or read there). The screen black, our last record sent again (coop_tick) */
    if (g_players[0] != 0 && g_current_scene->alive_state == FBASE_STATE_DYING)
        return 0;
    coop_hot_run();
    coop_star_camera_release();
    coop_trace_y(0);
    coop_puppet_out(); /* (a held copy: its own state back, coop_puppet_in) */
    coop_trace_y(1);
    if (!coop_native_running() && g_players[0] != 0)
        coop_mouth_free(g_players[0]); /* ours in a mouth whose eater is gone (in a session: coop_mips_pre) */
    if (coop_is_active())
        coop_uid_base();
    coop_net_frame(); /* the link icon: the last frame's counts (coop_net.cpp) */
#if COOP_LOG || !COOP_OPT_NATIVE_DIRECT
    coop_recv_4_diag(s_level_age); /* (debug: log 167-172) */
#endif
    coop_diag_4();         /* (debug: log 173-174) */
    coop_answer_restore();
#if COOP_PERF
    coop_perf_frame();
    coop_actors_frame();
    s_perf_sync_0 = OS_GetTickLo();
    s_perf_s[0] = s_perf_sync_0;
    s_perf_w[0] = s_perf_w[1] = s_perf_w[2] = s_perf_w[3] = 0;
    s_perf_k[0] = s_perf_k[1] = s_perf_k[2] = s_perf_k[3] = 0;
    s_perf_b[0] = s_perf_b[1] = s_perf_b[2] = s_perf_b[3] = 0;
#endif
    coop_cap_hook_in();
    coop_spread_step();
    coop_player_render_hook(); /* (the cutscenes' players, a new file's sleepers on the roof) */
    coop_credits_mario();
    if (coop_my_level() != COOP_NO_LEVEL && s_level_age < 65535 && !coop_intro_due())
        s_level_age++; /* (the opening's end is the level's start: the players meet there as newcomers do) */
    coop_give_step(); /* our counters, left with the players who stay: given once they took them (issue #52) */
    coop_coin_park_step(); /* a parked player's counters: to the keeper, or dropped (issue #25) */
    if (coop_native_running())
        coop_mips_music_step(); /* a rabbit's music left over from another's talk (issue #29) */
#if COOP_NOLS
    coop_nols_world(s_sync.F); /* (the world core's frame: coop_world.cpp) */
    coop_world_pkg_frame(); /* (the packages' frame, after the core's: classes.inc) */
    coop_nols_gone_scan(); /* what our level lost since the last frame: out in this frame's record */
#endif
    coop_blob_step(); /* the level, counters and objects gone, both ways */
    coop_boss_step(); /* a boss arena's intro: wait for the players on their way (issue #12) */
#if COOP_PERF
    s_perf_s[1] = OS_GetTickLo();
#endif

#if COOP_NOLS
    coop_meet_watch(); /* (no session for long with another member here: logged, nothing of ours keeps it off) */
#endif
    if (!coop_native_running()) {
        if (s_sync_pending) {
            if (!coop_sync_pending_step())
                return 0;
        } else if (!coop_meet_now() || (s_four && !coop_sync_pending_start())) {
            return 0;
        }
    }
    F = s_sync.F;
    COOP_RNG_BACK();
    if (s_sync.rngF == F) { /* whatever the last drawing drew from the random states is undone */
        g_actor_rng = s_sync.rng_a;
        g_minigame_rng = s_sync.rngB;
        COOP_HOT.rngF = s_sync.rngF = -1;
    }
    if (s_four && s_sync_generate != 0) {
        /* the host's plan: this session starts over at frame fr with a
           newcomer (every member at the same frame: our worlds stay one) */
        const CoopPlan *pl = coop_plan_4();
        u8 me = pl->pl[coop_get_local_aid() & (COOP_MAX_PLAYERS - 1)];
#if COOP_NOLS
        if (pl->frOld != 0 && pl->frOld != s_sync_generate && (me >> 3) != 0 && (me >> 3) != s_sync_generate) {
            /* (no lockstep) two sessions in this level, ours the smaller: the host gave us the other's start over
               (four_sessions.inc). Over now, as its members go at its frame (no frame in common: none is
               waited for, each member seen in its first 90 frames), our world's view new (coop_world_restart) */
            coop_log(324, F, s_sync_generate, me);
            coop_sync_end(15);
            s_sync_generate = (u8)(me >> 3);
            s_sync_role = (u8)(me & 7);
            coop_sync_reset();
            coop_world_restart();
            F = 0;
        } else
#endif
        if (pl->frOld == s_sync_generate && (me >> 3) != 0 && (me >> 3) != s_sync_generate) {
            if (COOP_NOLS ? F >= pl->fr || s_sync_ahead != 0 : F == pl->fr) {
                /* (the members of this one start the new one at this same
                   frame: no wait for their first records at its frame 0. No
                   lockstep: one of them there before us, our frames behind,
                   we go now, it one of its members with us, session.inc) */
                int k, old = s_sync_ahead;
                for (k = 0; k < s_sync.nm; k++)
                    if (!s_sync.m[k].gone && !s_sync.m[k].lost && s_sync.m[k].endF < 0)
                        old |= 1 << s_sync.m[k].aid;
                coop_log(163, F, me >> 3, me & 7);
                coop_sync_end(10); /* (the old number done there) */
                s_sync_generate = (u8)(me >> 3);
                s_sync_role = (u8)(me & 7);
                coop_sync_reset();
                for (k = 0; k < s_sync.nm; k++)
                    s_sync.m[k].pre = (u8)((old >> s_sync.m[k].aid) & 1);
                F = 0;
            } else if (F > pl->fr) { /* too late for it: alone (the others go on without us) */
                coop_log(164, F, pl->fr, 0);
                coop_sync_end(8);
                coop_meet_cool();
                return 0;
            }
        }
#if COOP_NOLS
        else
            s_sync_ahead = 0; /* (no start over of ours planned: none gone over to it) */
#endif
    }
    if (F < 5)
        coop_log(33, F, g_players[0] != 0, g_players[1] != 0); /* start trace */
    /* what came since the last frame first (merged again after the send):
       the acks we send, the inputs' and the transfer's, and txAck (cmd) are
       a frame fresher; the logic below still sees every merge up to the hold */
    coop_sync_merge();
#if COOP_NOLS
    coop_sync_capture(F); /* (no lockstep: no wait, our sample now) */
#else
    coop_transfer_merge();
    /* A frame that is going to wait for the other's record takes our sample
       when the wait ends: our player gets an input that much fresher, and
       the other (behind) needs it only a delay later. No deadlock: the
       other can only wait for a record of a frame <= its own < F + delay,
       all written in earlier frames (both ways, the transfer's count too). */
    late = F > COOP_NS_VF && !g_game_paused && !coop_sync_any_gone() &&
           (coop_sync_min_last() < F || (s_transfer.on && (s_transfer.role == 2 || s_transfer.role == 4) && !s_transfer.done && s_transfer.pcmdLast < F));
    if (!late)
        coop_sync_capture(F);
#endif
    if (!s_sync.started)
        coop_sync_start_state();
    if (g_players[0] != 0)
        coop_native_order(g_players[0]); /* here, outside the execute loop */
#if !COOP_NOLS
    if (F > 0)
        s_sync.rngMine[(F - 1) & 15] = (u8)g_actor_rng; /* 8 bits travel */
#endif
    if (F > 0 && g_players[0] != 0) {
        coop_sync_take(&s_sync.me, g_players[0], F - 1);
        coop_sync_take_v(&s_sync.mv, g_players[0], F - 1);
    }
#if !COOP_NOLS /* (no lockstep: our run of the others' players is never compared) */
    if (F > 0) {
        int k;
        for (k = 0; k < s_sync.nm; k++) {
            CoopSyncMember *pm = &s_sync.m[k];
            daPly_c *q = g_players[pm->slot];
            if (q == 0)
                continue;
            coop_sync_take(&pm->hist[(F - 1) & 15], q, F - 1);
            coop_sync_take_v(&pm->hv[(F - 1) & 15], q, F - 1);
        }
    }
#endif
#if COOP_PERF
    s_perf_s[2] = OS_GetTickLo();
#endif
    if (F % 30 == 0 && (s_four ? s_sync.nm > 0 : g_players[1] != 0)) {
#if !COOP_NOLS
        int i = (F / 30) & 7;
#endif
        int aid;
        for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
            daPly_c *q = g_players[coop_slot_of_aid(aid)];
            if (q != 0)
                coop_log(25, F * 10 + aid, q->m_pos.x, q->m_pos.z); /* (F: the consoles line up; fx32) */
        }
#if COOP_LOG && !COOP_NOLS
        coop_spawn_ring_f(F);
#endif
#if !COOP_NOLS /* (no lockstep: no fingerprints) */
        s_sync.hash[i] = coop_sync_hash();
        if (s_four)
            coop_fingerprints_put(F, coop_get_local_aid(), s_sync.hash[i]);
        if (s_sync.dump)
            s_sync.dump--;
        s_sync.hashF[i] = F;
        s_sync.hashOut = s_sync.hash[i];
#if COOP_LOG
#define COOP_AB_LOG_HASHES 0x100 /* g_coop_perf_ab (the lab's): log 272, each fingerprint */
        if (g_coop_perf_ab & COOP_AB_LOG_HASHES)
            coop_log(272, F, (int)s_sync.hash[i], (int)g_coop_perf_ab);
#endif
        /* one taken while our transfer still applies goes to no one: we skip
           theirs then, but in 4-player mode a third console, out of it, would
           compare it (L30 4P: the two others saw a desync at the arrival) */
        s_sync.hashOutF = !coop_transfer_busy() && F > s_transfer_end_f + 30 ? F : -1;
#endif
    }
#if !COOP_NOLS
    coop_spawn_dump_step(F); /* a mismatch's dump, due here on both (the fingerprint's point) */
#endif
#if COOP_PROBE
    if (s_lab_trace_did < 0) { /* (probe) HMC: Dorrie traced (its blocks every 5 frames, 136; the transfer's 207/208) */
        dActor_c *x;
        for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
            if (x->actor_id_value == PROFILE_DOSSY && x->m_death_table_id >= 0 && !x->should_be_killed) {
                s_lab_trace_did = x->m_death_table_id;
                s_lab_trace_f = 5000;
            }
    }
#endif
#if COOP_LOG /* (coop_spawn.cpp's trace: the journal's) */
    {
        int ta = -100 - s_lab_trace_did;
        s_spawn_trace_player = ta >= 0 && ta < COOP_MAX_PLAYERS ? (void *)g_players[s_sync.scan[ta]] : 0;
    }
    coop_spawn_trace(F, s_lab_trace_did);
    coop_trace_y(5);
#endif
#if COOP_PERF
    s_perf_s[3] = OS_GetTickLo();
#endif
    coop_sync_publish();
#if COOP_PERF
    s_perf_m[1] = OS_GetTickLo();
#endif
#if !COOP_NOLS
    coop_transfer_publish();
#endif
#if COOP_PERF
    s_perf_m[2] = OS_GetTickLo();
#endif
#if COOP_NOLS
    coop_pace_tick(-128, 0); /* = coop_tick, + a resend / an early wake (no lockstep: no catch-up) */
#else
    {   /* the frame's send. Its pacing wants the other's frame, from its
           newest packet peeked (not merged: rx and the merges stay where
           the logic has them) */
        const daPly_c *me = g_players[0];
        int lead = -128, calm, k;
        /* (several: the least ahead of us; only the console behind them all catches up) */
        int any = 0;
        for (k = 0; k < s_sync.nm && !COOP_NOLS && F > COOP_NS_VF && !coop_sync_any_paused(); k++) {
            const CoopLinkStep *p = coop_sync_recv_of(&s_sync.m[k]);
            int l;
            if (s_sync.m[k].endF >= 0)
                continue; /* (it left: its last frames only) */
            if (s_four && !coop_is_host() && s_sync.m[k].aid != 0 && coop_sync_has_aid(0))
                continue; /* (a guest paces on the host's record, which comes direct: the others'
                             come relayed, a vblank or two older, and would never let it catch up) */
            if (p->magic != 'L' || p->epoch != s_sync.epoch || p->sess != coop_session_on()) {
                lead = -128;
                break;
            }
            l = coop_frame_from_16(p->own.f) + 1 - F; /* (own.f: the frame before the one it sent at) */
            if (l < -100 || l > 100) {
                lead = -128;
                break;
            }
            if (!any || l < lead)
                lead = l;
            any = 1;
        }
        /* a still picture here: a 1-vblank frame (catch-up) does not show */
        calm = g_game_paused || g_msg_box_open || g_next_sublevel >= 0 ||
               (me != 0 && ((u32)me->m_state == (u32)&st_no_control || me->m_root_motion_mode != 0));
        coop_pace_tick(lead, calm); /* = coop_tick, + a resend / an early wake */
    }
#endif
#if COOP_PERF
    s_perf_m[3] = OS_GetTickLo();
#endif
    coop_sync_merge();
#if COOP_PERF
    s_perf_m[4] = OS_GetTickLo();
#endif
#if !COOP_NOLS
    coop_transfer_merge();
    coop_transfer_tick();
#endif
    coop_kill_step();
#if !COOP_NOLS
    if (s_transfer.fail == 1 || s_transfer.fail == 2) { /* the world could not come (2: no room for its tables): each plays alone */
        if (s_transfer.fail == 2) { /* (the same again at each try: none here till we leave, no freezes in a loop) */
            s_no_room_level = (u8)coop_my_level();
            coop_log(178, s_no_room_level, (int)(s_transfer_size >> 10), (int)(Memory::root_heap_ptr->v_max_allocatable_size() >> 10));
        }
        coop_sync_end(7);
        coop_meet_cool();
        return 0;
    }
#endif
    /* the peer's input for F not here yet: hold the game (the picture stays) */
    if (coop_sync_any_gone()) {
        coop_sync_end(1);
        return 0;
    }
    if (s_four && coop_dropped_4(coop_session_on(), s_sync.epoch)) { /* the host heard nothing of ours: let go (coop_four.cpp) */
        coop_log(246, F, s_sync.epoch, 0);
        coop_sync_end(13);
        coop_meet_cool();
        return 0;
    }
    /* At the start the other's counters come too (its blob, coop_blob_step):
       both consoles add the same two players' coins from the first frame. */
#if COOP_PERF
    s_perf_s[4] = OS_GetTickLo();
#endif
    vt = vt0 = OS_GetTickLo();
#if COOP_DEBUG && !COOP_NOLS
    if (F <= 6) /* (probe, log 249) a session's first frames: start time (64 ticks = 0.12 ms), inputs and truths there */
        coop_log(249, F, (int)((u32)(OS_GetTick() >> 6) % 1000000u), coop_sync_min_last() * 10 + (F == COOP_LS_MEET ? coop_sync_meet_truths() : 9));
#endif
#if COOP_PERF
    s64 s_perf_w_0 = OS_GetTick();
#endif
    /* (the newcomer: the first one's apply count for F comes with its input)
       (4-player mode: no wait for the blobs at MEET: they come a part a
       record, never whole by then, and every meeting froze its 10 vblanks
       for nothing, log 184) */
    /* (frame 0: the first to start waits for the other's first packet, so
       the two begin together, not 1-3 vblanks apart: the input delay's
       slack is whole for the session) */
#if COOP_NOLS
    /* No hold: what used to end a session in its hold is looked at here, once a
       frame, and nobody waits for it. The host silent (off, out of range): no one
       relays, each alone (2.5 s, not 1: a radio cut stops nobody now). */
    if (s_four && !((const CoopRuntime *)g_mb_segment_buffer)->isHost &&
        ((const CoopRuntime *)g_mb_segment_buffer)->rxAge > (!coop_sync_has_aid(0) ? COOP_HOST_LOAD_VB : 150)) {
        coop_sync_end(14);
        coop_meet_cool();
        return 0;
    }
    if (!coop_is_active() || (!s_four && !coop_sync_all_seen() && F > 90)) { /* (4-player mode: the unseen go alone,
                                                                                 coop_sync_any_gone, B 29/12) */
        coop_sync_end(2);
        coop_meet_cool();
        return 0;
    }
    (void)vt;
#else
    while (coop_sync_min_last() < F || (F == COOP_LS_MEET && !s_four && !coop_blob_ready() && waited < 10 && s_transfer.role != 3) ||
#if COOP_MEET_ST
           (F == COOP_LS_MEET && !coop_sync_meet_truths() && waited < 10) ||
#endif
           (s_transfer.on && (s_transfer.role == 2 || s_transfer.role == 4) && !s_transfer.done && F >= COOP_LS_MEET && s_transfer.pcmdLast < F) ||
           (F == 0 && !coop_sync_all_seen() && waited < 30)) {
#if COOP_LOG
        s_hold_why |= (u8)((coop_sync_min_last() < F ? 1 : 0) | (F == COOP_LS_MEET && !s_four && !coop_blob_ready() && waited < 10 && s_transfer.role != 3 ? 2 : 0) |
                         (s_transfer.on && (s_transfer.role == 2 || s_transfer.role == 4) && !s_transfer.done && F >= COOP_LS_MEET && s_transfer.pcmdLast < F ? 4 : 0) |
                         (F == 0 && !coop_sync_all_seen() && waited < 30 ? 8 : 0) | (s_transfer.on && !s_transfer.done ? 16 : 0));
#endif
        if (!held) {
            held = 1;
            coop_pace_hold();
#if COOP_LOG
            s_hold_t_0 = OS_GetTick();
#endif
        }
        /* Between vblanks, look again as soon as a packet comes in (the
           wireless interrupt): a whole vblank spent waiting for it cost a
           third of the frame on a real DS (30 -> 20 fps). The core halts
           till an interrupt (a packet, the vblank, a timer), interrupts off
           from the count's check to the halt so none is missed (it wakes on
           IE & IF whatever the I bit); spinning instead (OS_SpinWait) made
           melonDS emulate every cycle of every wait, a waiting instance
           taking the host's time from the one it waited for. */
        if ((u16)(OS_GetTickLo() - vt) < 8738) {
            OSIntrMode e = OS_DisableInterrupts();
            if (s_recv_n == s_hold_recv)
                OS_Halt();
            s_hold_recv = s_recv_n;
            (void)OS_RestoreInterrupts(e);
            coop_sync_merge();
            coop_transfer_merge();
            continue;
        }
        vt = OS_GetTickLo();
        if (!coop_sync_any_paused()) {
            ++waited; /* a pause holds us as long as it lasts */
            if (waited % 60 == 0)
                coop_log(34, F, coop_sync_min_last(), waited); /* still waiting */
        }
        coop_net_hold(waited, coop_sync_any_paused()); /* the link icon on the still picture */
        /* its level is no more this one (a level change queued: a star, a
           death, a door): it will not come back, no need to wait for its
           scene's end to say so (sess 0) */
        if (!s_four && !s_sync.m[0].gone && coop_peer_left()) {
            s_sync.m[0].gone = 1;
            coop_log(99, F, s_sync.m[0].last, waited);
        }
        /* a meeting: the other begins within a few frames, or not at all (1 s) */
        if (coop_transfer_src_gone()) {
            coop_log(177, F, s_transfer.s_aid, waited);
            coop_sync_end(11); /* the world's source left: each alone at once */
            coop_meet_cool();
            return 0;
        }
        if (s_four && !((const CoopRuntime *)g_mb_segment_buffer)->isHost &&
            ((const CoopRuntime *)g_mb_segment_buffer)->rxAge > (!coop_sync_has_aid(0) ? COOP_HOST_LOAD_VB : 30)) {
            coop_log(247, F, ((const CoopRuntime *)g_mb_segment_buffer)->rxAge, waited); /* the host silent (off, out of range): no one relays, each alone */
            coop_sync_end(14);
            coop_meet_cool();
            return 0;
        }
        if (s_four && coop_dropped_4(coop_session_on(), s_sync.epoch)) {
            coop_log(246, F, s_sync.epoch, waited);
            coop_sync_end(13);
            coop_meet_cool();
            return 0;
        }
        if (coop_sync_any_gone() || (!coop_sync_all_seen() && waited > 60) || waited > 300 || !coop_is_active()) {
            coop_sync_end(coop_sync_any_gone() ? 1 : 2);
            coop_meet_cool();
            return 0;
        }
        coop_blob_step();
        if (((const CoopRuntime *)g_mb_segment_buffer)->sendBusy) {
            coop_tick(); /* (its own count: a send whose end never came is dropped) */
        } else {
            coop_sync_publish(); /* from what it holds now */
            coop_transfer_publish();
            coop_tick();
        }
        coop_sync_merge();
        coop_transfer_merge();
    }
#endif
#if !COOP_NOLS
    if (s_four && waited > 30 && !coop_is_host() && !coop_sync_has_aid(0))
        coop_log(278, F, waited, ((const CoopRuntime *)g_mb_segment_buffer)->rxAge); /* a hold through the host's silence (its load) */
#endif
#if COOP_LOG && !COOP_NOLS
    coop_pace_hold_end();
    if (held) { /* (log 181) */
        u32 ms = (u32)((OS_GetTick() - s_hold_t_0) / 524);
        s_hold_n++;
        s_hold_ms += ms;
        if (ms > s_hold_max)
            s_hold_max = ms;
        if (ms >= 40) /* 184 a long hold: frame, why (1 inputs 2 blob 4 apply counts 8 not all seen 16 a transfer runs)*1000+vblanks, ms */
            coop_log(184, F, s_hold_why * 1000 + (waited > 999 ? 999 : waited), (int)ms);
    }
    s_hold_why = 0;
#endif
#if COOP_NOLS
    coop_net_held(0, F > COOP_NS_VF && !coop_sync_any_paused() && !g_game_paused); /* (no hold) */
#else
    coop_net_held(held, F > COOP_NS_VF && !coop_sync_any_paused() && !g_game_paused && !coop_transfer_busy());
#endif
#if COOP_PERF
    { u32 d = (u32)(OS_GetTick() - s_perf_w_0); s_perf_wait_now = d > 30 ? d : 0; } /* 30 ticks: no wait */
    s_perf_sync += (u16)(vt0 - s_perf_sync_0);
    s_perf_s[5] = OS_GetTickLo();
#if COOP_NOLS
    coop_pace_perf(F, 0, coop_pace_late()); /* (log 82-88) */
#else
    coop_pace_perf(F, held, coop_pace_late()); /* (log 82-88) */
#endif
#endif
#if !COOP_NOLS
    if (late) { /* the wait is over: our sample now (the buttons; touch stays the link step's) */
        g_local_input_record.keys = PAD_Read();
        coop_sync_capture(F);
        s_late_n++;
        /* out at once only while the radio is free and still in the wake's
           vblank: it then goes in the next vblank's exchange, done before
           our next wake, whose send must find the radio free. Else the
           next frame's packet carries it (the other, behind, has time; and
           no transfer chunk is picked for a packet that does not go). */
        if (coop_pace_late() == 0 && !((const CoopRuntime *)g_mb_segment_buffer)->sendBusy) {
            coop_sync_publish();
            coop_transfer_publish();
            coop_tick();
            s_late_send++;
        }
    }
#endif
    if ((F & 255) == 255) { /* 98 late-sampled-frames sent-at-once catch-up-wakes (per 256 frames) */
#if !COOP_NOLS
        coop_log(98, s_late_n, s_late_send, (int)coop_pace_catch_n());
        s_late_n = s_late_send = 0;
#endif
#if COOP_LOG
        /* 181 late-frames(in-hold*1000+in-work) holds hold-ms*1000+longest-ms (per 256 frames) */
        coop_log(181, coop_pace_late_take(), (int)s_hold_n, (int)(s_hold_ms * 1000 + (s_hold_max > 999 ? 999 : s_hold_max)));
        { /* 185 second packets: not tried (frame's done*1000+out of its vblank), armed, went*1000+lost */
            int a, b, c;
            coop_pace_b_take(&a, &b, &c);
            coop_log(185, a, b, c);
        }
        /* 182 corrections by cause: position*1000+speed animframe*1000+timer step*1000+anim/area/mouth
           183 state-taken-or-held*1000+animation-adopted */
        coop_log(182, coop_crash_c(0) * 1000 + coop_crash_c(1), coop_crash_c(2) * 1000 + coop_crash_c(3), coop_crash_c(4) * 1000 + coop_crash_c(5));
        coop_log(183, coop_crash_c(6) * 1000 + coop_crash_c(7), 0, 0);
        MI_CpuClear8(s_crash_w, sizeof(s_crash_w));
        s_hold_n = 0;
        s_hold_ms = s_hold_max = 0;
#endif
    }
#if COOP_NOLS
    if (F == 0)
        coop_log(89, 0, 0, coop_is_host()); /* the meeting (no lockstep: no wait) */
#else
    if (F == 0) {
        if (held)
            coop_pace_here(); /* the next wake two vblanks from the other's first packet, as its own */
        coop_log(89, waited, held, coop_is_host()); /* the meeting's wait (periods) */
    }
    /* a stall: a hold of a period or more, or a shorter one that ran past
       the wake's vblank (that cost a vblank too, before the pacing hook) */
    if (F != 0 && (waited || (held && coop_pace_late() != 0))) {
        s_sync.stall++;
        if (waited > s_sync.stallMax)
            s_sync.stallMax = (u16)waited;
    }
#endif
    if ((F & 255) == 255)
        coop_log(23, s_sync.stall, s_sync.stallMax, s_sync.desync);
    if ((F & 255) == 255)
        coop_log(36, F, s_sync.m[0].corrOk, s_sync.m[0].corrN); /* the other player: truths matched, corrected */
    if (s_four && coop_sync_drop(F) && s_sync.nm == 0) {
        coop_sync_end(9); /* the last other one left: alone */
        return 0;
    }
    if (F == COOP_LS_MEET && coop_sync_other_star() && coop_in_course()) {
        coop_sync_end(6); /* the same course, other stars (other objects): each alone */
        coop_meet_cool();
        return 0;
    }
#if COOP_PERF
    s_perf_s[6] = OS_GetTickLo();
#endif
#if COOP_NOLS
    coop_nols_drive(F); /* every other player: a puppet of its newest truth (nols.inc) */
#else
    coop_sync_correct(F);
#endif
    coop_health_step(F); /* the other's health: its owner's (blob byte 74) */
    if (F == COOP_LS_MEET && !COOP_NOLS) {
        int k;
        for (k = 0; k < s_sync.nm; k++)
            if (s_sync.m[k].started)
                coop_sync_spawn(&s_sync.m[k]);
    }
    if (F == COOP_LS_MEET) {
#if COOP_PERF
        u32 mt0 = OS_GetTickLo();
#endif
        coop_meet_sync(); /* after the spawn: whatever it drew does not matter */
#if COOP_PERF
        coop_log(203, F, coop_perf_t((u16)(OS_GetTickLo() - mt0)), 0); /* 203 the meeting's sync */
#endif
    }
#if COOP_PERF
    s_perf_s[7] = OS_GetTickLo();
#endif
    coop_cannon_frame(s_sync.slotPaused); /* the cannon aims after F - 1 (coop_cannon.cpp) */
    /* every player's record for frame F, slot by slot */
    bossAsk = 0;
    for (slot = 0; slot < COOP_MAX_PLAYERS; slot++)
        s_rec_char[slot] = 0xff;
    for (slot = 0; slot < COOP_MAX_PLAYERS; slot++) {
        const CoopSyncMember *pm = slot == 0 ? 0 : coop_sync_member_of(slot);
        const CoopLinkStepIn *in;
        InputLogRecord *r = &g_player_input_records[slot];
        if (slot != 0 && pm == 0)
            continue; /* (no console's player in that slot) */
#if COOP_NOLS
        in = slot == 0 ? &s_sync.loc[F & 31] : &pm->in[COOP_NS_IN_AT(pm->last)];
#else
        in = slot == 0 ? &s_sync.loc[F & 31] : &pm->in[F & 31];
#endif
        if (in->touch & COOP_IN_HAS_PLAYER) /* (issue #54: its character, by aid, coins_char_doors.inc) */
            s_rec_char[slot == 0 ? coop_get_local_aid() & (COOP_MAX_PLAYERS - 1) : pm->aid & (COOP_MAX_PLAYERS - 1)] =
                    (u8)((in->touch >> COOP_IN_CHAR_SHIFT) & COOP_IN_CHAR_MASK);
        r->frame = F;
#if !COOP_NOLS
        if (in->keys & COOP_IN_REPAIR)
            s_repair_seen = 1;
        else
#endif
        if (in->keys & COOP_IN_BOSS_WAIT)
            bossAsk = 1; /* (a boss arena's intro waits: coop_boss_session) */
        r->keys = in->keys & COOP_IN_KEYS;
        r->input_yaw = in->yaw;
        s_sync.camYaw[slot] = in->yaw; /* (kept: a pause puts the live yaw in the record) */
        r->touch.x = in->tx;
        r->touch.y = in->ty;
        r->touch.touch = in->touch & 1;
#if COOP_NOLS
        if (slot == 0) { /* (ours its own touch, raw: the bit out is check_input's touching, which this bit makes,
                             from 0 it never came back (G7b); the others' the stick their owners' made, coop_sync_capture) */
            const InputLogRecord *l = &g_local_input_record;
            u32 xy = *(const u32 *)&l->touch.x; /* (x, y) */
            u32 t = l->touch.touch;
            *(u32 *)&r->touch.x = xy;
            r->touch.touch = (u16)t;
        }
#endif
        /* Our own player stops the frame our pause menu opens and goes on
           the frame it closes; the other console learns it COOP_LS_DELAY
           frames later (its run of us is then put back by the corrections).
           A frame recorded during a pause carries no buttons: the menu's
           own presses (the one that closes it too) never reach the player. */
        s_sync.slotPaused[slot] = slot == 0 ? (g_game_paused != 0) : (u8)(in->touch >> COOP_IN_PAUSED_SHIFT);
        if (in->touch & COOP_IN_PAUSED) {
            r->keys = 0;
            r->touch.touch = 0;
        }
        r->touch.validity = 0;
        s_sync.msgNow[slot] = in->pad & COOP_IN_MSG_SEQ;
        s_sync.ansNow[slot] = in->pad >> COOP_IN_ANS_SHIFT;
        /* the other one went through a character door on its console */
        if (slot != 0 && (in->touch & COOP_IN_HAS_PLAYER) && g_players[slot] != 0 && g_players[slot]->m_character != ((in->touch >> COOP_IN_CHAR_SHIFT) & COOP_IN_CHAR_MASK) &&
            (u32)(F - s_peer_char_fs[slot]) > COOP_LS_DELAY + 1) /* (a door here just changed it: these records predate it; its delay, at most this.
                                                                     u32: a stamp from a session before, a later frame than ours now, holds nothing back) */
            coop_set_peer_char_of(slot, (in->touch >> COOP_IN_CHAR_SHIFT) & COOP_IN_CHAR_MASK);
        /* Lakitu talked to one of them (on its console only): the key rabbit
           comes out on both at this frame (coop_sync_cull, the rabbit's flag) */
        if ((in->touch & COOP_IN_LAKITU_DONE) && (F >= COOP_LS_MEET || slot == 0) && !s_sync.keyOn) {
            s_sync.keyOn = 1;
            g_save_block.file.event_flags |= FILE_EVENT_LAKITU_TALK_DONE; /* (the key on the map too) */
            coop_flags_lakitu(); /* a hidden Lakitu here goes before this frame runs */
        }
        /* each player's buttons read through its owner's controller mode */
        g_controller_inputs[slot].mode = (u8)((in->touch >> 1) & 3);
        if (slot == 0)
            s_sync.modeSet = g_controller_inputs[slot].mode;
#if COOP_NOLS
        else /* (its origin (128, 96) for check_input, no 5 frames of a touch again nor of a new one: its owner's
                stick as it came, coop_sync_capture) */
            *(u32 *)&g_controller_inputs[slot].tx = 128u | 96u << 8; /* (tx, ty; delay, cnt 0) */
#endif
        coop_cap_record(slot, F, in); /* its player's lost cap (cap_loss.inc) */
    }
    coop_rec_chars_end(coop_get_local_aid() & (COOP_MAX_PLAYERS - 1), F); /* (issue #54) */
    coop_cap_frame(F);
    coop_boss_session(F, bossAsk);
    /* The stage's check_camera_input starts every player's buttons from zero,
       but not while this console has a message box or its pause menu open:
       check_input then ORs this frame's onto the last, and the other player's
       presses would repeat on this console only. Under a session the reset
       is done here (before the stage runs) for every console alike. */
    if (((g_game_paused | g_level_clear_screen_active | g_vs_exit_screen_active) & U8_MAX) != 0 || g_msg_box_open != 0) {
        for (slot = 0; slot < COOP_MAX_PLAYERS; slot++) {
            g_controller_inputs[slot].pressed = 0;
            g_controller_inputs[slot].held = 0;
        }
    }
#if COOP_DEBUG
    coop_lab_warp(F); /* (the lab's cmd 7) */
#endif
    coop_view_frame(); /* the logic culling's cameras for frame F */
    coop_lock_out(F, &g_player_input_records[0]); /* a lock on: our menus read our real pad (coop_lock.cpp) */
#if !COOP_NOLS /* (B 29/12, x126) no lockstep: the copies run no state of their own (coop_nols_drive), so the bit is our own
                  talk's alone (player_states.cpp's event freeze), between its start and its box: no pause there in the
                  base game, our player out of control (is_pause_disabled). Hidden there, the stage's step cleaned every
                  shadow (stage_scene.cpp:4935, clean_all), the frozen actors' gone till the talk's end */
    {   /* Issue #11: a player's talk (st_talk_main) sets ACTOR_UPDATE_MASK_TALK in
           g_next_actor_update_mask on every console running that player, and the
           stage opens its pause menu only with the mask clear: nobody could
           pause during another player's message. Our START with no box of ours
           open: the bit is hidden from the stage's check and put back before
           the first actor runs (coop_answer_slow), the actors' gates as on every
           console. */
        extern unsigned int g_next_actor_update_mask;
        if (!g_game_paused && !g_msg_box_open && g_next_actor_update_mask == ACTOR_UPDATE_MASK_TALK && (g_player_input_records[0].keys & PAD_BUTTON_START)) {
            g_next_actor_update_mask = 0;
            COOP_HOT.ansSet |= 4;
            coop_log(260, F, 0, 0);
        }
    }
#endif
    if (g_game_paused && s_sync.slotPaused[0]) {
        /* our player stands still: the pause menu reads the live input (no delay) */
        g_player_input_records[0].keys = g_local_input_record.keys;
        g_player_input_records[0].touch = g_local_input_record.touch;
        g_player_input_records[0].input_yaw = g_local_input_record.input_yaw;
    }
    coop_talk_koopa_free(); /* the players Bowser's intro talk left (coop_talk.cpp) */
    coop_star_dance_free(F); /* our star dance that stays: no freeze of our own (issue #39) */
    coop_silver_end(F); /* a silver star taken that would never end */
    coop_race_frame(F); /* the slide's timer: frames under a session (issue #43) */
    {   /* every player's state change, by aid: both consoles' logs line up by frame */
        int aid;
        for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
            daPly_c *q = g_players[s_sync.scan[aid]];
            u32 st = q ? (u32)q->m_state : 0;
            if (q != 0 && st != s_sync.lastSt[aid]) {
                s_sync.lastSt[aid] = st;
                coop_log(38, F, aid * 100000 + (int)(st & U16_MAX),
                         (int)(g_controller_inputs[s_sync.scan[aid]].held & U16_MAX) * 100 + (q->m_obj_in_mouth ? 1 : 0) * 10 + (q->m_mouth_hold_timer > 0));
            }
        }
    }
#if COOP_PERF
    s_perf_s[8] = OS_GetTickLo();
#endif
#if !COOP_NOLS
    if (s_repair_seen) {
        s_repair_seen = 0;
        coop_transfer_repair(F);
    }
#endif
    coop_trace_y(2);
#if !COOP_NOLS
    coop_transfer_apply_at(F); /* the world's chunks due at F, on both (before the stage runs F) */
#endif
    coop_trace_y(3);
#if COOP_PERF
    s_perf_s[9] = OS_GetTickLo();
#endif
    coop_puppet_in();
    coop_trace_y(4);
    COOP_PF_STEPEND(); /* perf build: the link step's end (spike log 100-103) */
    g_num_players = 2;
    if (s_four) { /* (every member's slot: the stage's loops by g_num_players reach them all) */
        int k;
        for (k = 0; k < s_sync.nm; k++)
            if (s_sync.m[k].slot + 1 > g_num_players && s_sync.m[k].slot < COOP_MAX_PLAYERS)
                g_num_players = (u8)(s_sync.m[k].slot + 1);
    }
    coop_hot_frame(F); /* the per-actor reads' values for the frame that runs next */
    COOP_HOT.F = s_sync.F = F + 1;
    return 1;
}
