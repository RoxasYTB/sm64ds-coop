/* coop_native.cpp's part: frame F: the frame's step, the local sample, the session's start. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* Frame F, both consoles at the same point (the end of the link step, before
   the stage runs F): the chunks the first one's record for F counts are
   written in, on both (the first one's own values, as they were when it
   made the chunk: both hold the same from here); then the fingerprints. */
#define COOP_REP_GAP 150 /* frames from one repair to the next at least */
static const CoopLsIn *Coop_RecOfAid(int aid, s32 F) {
    int slot = Coop_SlotOfAid(aid);
    const CoopNsMem *pm;
    if (aid == Coop_GetLocalAid())
        return &sNs.loc[F & 31];
    pm = Coop_NsMemOf(slot);
    return pm != 0 && pm->aid == aid ? &pm->in[F & 31] : 0;
}
static void Coop_WxRepair(s32 F) {
    int aid, k, me = Coop_GetLocalAid(), T = -1, S = -1;
    u8 all = (u8)(1u << me);
    if (F - sRepLast < COOP_REP_GAP || F < COOP_LS_MEET + 60)
        return; /* (the same test on all: frames and records only) */
    for (k = 0; k < sNs.nm; k++)
        all |= (u8)(1u << sNs.m[k].aid);
    for (aid = 0; aid < COOP_MAX_PLAYERS && T < 0; aid++) { /* the first ask, by aid */
        const CoopLsIn *r = (all >> aid) & 1 ? Coop_RecOfAid(aid, F) : 0;
        if (r != 0 && (r->keys & 0x8000)) {
            T = ((r->keys >> 12) & 1) | ((r->keys >> 13) & 2);
            if (!((all >> T) & 1))
                T = -1;
        }
    }
    for (aid = 0; aid < COOP_MAX_PLAYERS && S < 0; aid++) /* the world's: the lowest other */
        if (((all >> aid) & 1) && aid != T)
            S = aid;
    if (T < 0 || S < 0)
        return;
    sRepLast = F;
    sRepWant = 0;
    if (sRepJoin)
        Coop_Log(237, F, T, S);
    sRepJoin = 0;
    sRepLastT = (u8)T;
    sWxRep++;
    sNs.desync = 0; /* (the next one dumped and logged again) */
    Coop_WxReset();
    sWx.done = 0;
    sWx.sAid = (u8)S;
    sWx.nAid = (u8)T;
    sWx.rcv = (u8)(all & ~(1u << me));
    sWx.role = me == S ? 1 : me == T ? 2 : 4;
    /* (the apply counts of frames up to F + delay went out before this: none
       applies there, the first chunk cannot be acknowledged that soon) */
    sWx.pcmdLast = F + COOP_LS_DELAY + 2;
    sWxMF = F + 2;
    Coop_Log(199, F, sWxRep * 10 + T, S * 10 + sWx.role);
}
static void Coop_WxApplyAt(s32 F) {
    u8 tgt;
    if (!sWx.on || sWx.done || (sWx.role != 1 && sWx.role != 2 && sWx.role != 4))
        return;
    if (sWxM == 0) { /* (the tables come with the indexing, frame MF) */
        Coop_WxFpStep(F);
        return;
    }
    tgt = sWx.role == 1 ? sWx.cmd[F & 31] : sWx.pcmd[F & 31];
#if COOP_PERF
    u32 pw0 = OS_GetTickLo(), pw1, pw2;
    u16 pwn = sWx.nApp;
#endif
    while ((u8)sWx.nApp != tgt && (u8)(tgt - (u8)sWx.nApp) < 128) {
        if (sWx.role == 1) {
            int r = sWx.nApp % COOP_WX_R;
            if (sWx.nApp == sWx.genN)
                break;
            Coop_WxTakeData(COOP_WX_RW(r), sWxM->rawl[r]);
        } else {
            int r = sWx.nApp % COOP_WX_RR;
            if (sWx.nApp == sWx.rxNext)
                break; /* (not here: the record cannot say so, but never trust it) */
            Coop_WxTakeData(COOP_WX_RX(r), sWxM->rxl[r]);
        }
        sWx.nApp++;
    }
#if COOP_PERF
    pw1 = OS_GetTickLo();
#endif
    Coop_WxFpStep(F);
#if COOP_PERF
    pw2 = OS_GetTickLo();
#endif
    Coop_WxManStep();
#if COOP_PERF
    sPfW[0] = (u16)(sWx.nApp - pwn);
    sPfW[1] = pw1 - pw0;
    sPfW[2] = pw2 - pw1;
    sPfW[3] = OS_GetTickLo() - pw2;
#endif
    if ((sWx.role == 1 && sWx.txFin && sWx.nApp == sWx.txTotal) ||
        ((sWx.role == 2 || sWx.role == 4) && sWx.rxFin && sWx.nApp == sWx.rxTotal))
        Coop_WxEnd(0);
}
/* once per frame */
static void Coop_WxTick(void) {
    Coop_WxGapCheck();
    if (!sWx.on || sWx.done)
        return;
    if (sWx.idle < 65535)
        sWx.idle++;
    if (sWx.t < 65535)
        sWx.t++;
    if (sWx.t % 60 == 0)
        Coop_Log(96, sWx.rxNext, sWx.txAck, sWx.nApp); /* progress, every 2 s */
    if (sWx.t > 900)
        Coop_WxEnd(1); /* 30 s: given up (the session ends, Coop_NsStep) */
}
/* a transfer under way: the two worlds still differ (no desync line) */
static int Coop_WxBusy(void) {
    return sWx.on && !sWx.done && sWx.role != 3;
}
/* x->wxf's bit 0 (the host's plan starts no arrival while it is set): a
   transfer runs here, or one ended under 8 frames ago, or an arrival's
   second pass is asked and not begun (60 frames at most: an ask none
   takes stops no arrival). The host reads its own live (Coop_NsPlanMake):
   its record is a frame old, and it is the source. */
static int Coop_WxfNow(void) {
    return Coop_NativeRunning() &&
           (Coop_WxBusy() || sNs.F - sWxEndF < 8 || (sRepWant && sRepJoin && sNs.F - sWxEndF < 60));
}
static void Coop_ViewFrame(void);
static void Coop_HotFrame(s32 F);
/* frame pacing and the frame's send (coop_pace.cpp): timing only */
extern "C" void Coop_PaceTick(int lead, int calm);
extern "C" u32 Coop_PaceLate(void);
extern "C" void Coop_PacePf(s32 F, int held, u32 late);
extern "C" void Coop_PaceHere(void);
extern "C" void Coop_PaceHold(void);
extern "C" void Coop_PaceBTake(int *a, int *b, int *c);
extern "C" void Coop_PaceHoldEnd(void);
extern "C" int Coop_PaceLateTake(void);
#if COOP_LOG
static s64 sHoldT0;
static u8 sHoldWhy; /* (log 184) */
static u32 sHoldN, sHoldMs, sHoldMax; /* (log 181) holds, their time, the longest */
#endif
extern "C" u32 Coop_PaceCatchN(void);
#include "nitro/pad/pad_input.h"
extern s8 g_next_sublevel;
extern daPly_c::MachineState st_no_control; /* st_no_control (a star dance, a cutscene) */
static int Coop_PeerLeft(void);
extern "C" void Coop_FlagsLakitu(void); /* mods/extra/coop_flags.cpp */
static u16 sLateN, sLateTx; /* frames whose sample waited for the hold's end, of them sent at once (log 98) */
/* this console's input locks (mods/extra/coop_lock.cpp) */
extern "C" void Coop_LockIn(CoopLsIn *cur, s32 F, s32 lo, s32 hi);
extern "C" void Coop_LockOut(s32 F, InputLogRecord *r);
extern "C" void Coop_LockPly(void);
/* The 4-player mode: members that left go after their last frame, on every
   console at the same frame (their player is hidden from there: Coop_PuppetBehavior).
   Returns how many went. */
static void Coop_WxDropAid(int aid);
static void Coop_DoorsDropSlot(int slot);
extern "C" void Coop_GatesDropSlot(s32 F, int slot); /* (coop_door.cpp) */
static int Coop_NsDrop(s32 F) {
    int k = 0, n = 0, j;
    while (k < sNs.nm) {
        CoopNsMem *pm = &sNs.m[k];
        int slot = pm->slot & (COOP_MAX_PLAYERS - 1);
        if (pm->endF < 0 || F <= pm->endF) {
            k++;
            continue;
        }
        Coop_Log(162, F, pm->aid, slot);
        Coop_WxDropAid(pm->aid);
        Coop_DoorsDropSlot(slot); /* a door mid-swing for it: closed */
        Coop_GatesDropSlot(F, slot);
        Coop_FoldSlot(slot);
        g_num_coins[slot] = 0;
        g_num_red_coins[slot] = 0;
        g_num_stage_stars[slot] = 0;
        sNs.slotPaused[slot] = 0;
        sNs.msgNow[slot] = sNs.ansNow[slot] = 0;
        for (j = k; j + 1 < sNs.nm; j++)
            sNs.m[j] = sNs.m[j + 1];
        sNs.nm--;
        Coop_NsMemClear(&sNs.m[sNs.nm], 255, 255);
        n++;
    }
    if (n)
        Coop_HotMem();
    return n;
}
/* This frame's local sample, filed under frame F + delay: every frame after
   the last written up to there, once (sLsW). */
static void Coop_NsCapture(s32 F) {
    CoopLsIn cur;
    u8 cmd;
    s32 f, want = F + COOP_LS_D();
    cur.keys = g_local_input_record.keys;
    cur.yaw = g_local_input_record.input_yaw;
    cur.tx = (u8)g_local_input_record.touch.x;
    cur.ty = (u8)g_local_input_record.touch.y;
    /* bit 7: this console's pause menu is open (its player stands still) */
    if (g_controller_inputs[0].mode != sNs.modeSet)
        sNs.myMode = g_controller_inputs[0].mode; /* changed in the pause menu */
    cur.touch = (u8)((g_local_input_record.touch.touch & 1) | ((sNs.myMode & 3) << 1) | (g_game_paused ? 128 : 0) |
                     (g_players[0] != 0 ? 0x20 | ((g_players[0]->m_character & 3) << 3) : 0) |
                     ((g_save_block.file.event_flags & FILE_EVENT_LAKITU_TALK_DONE) ? 64 : 0)); /* 0x40: Lakitu's talk done here */
    if (sNs.msgWas && !g_msg_box_open) {
        sNs.msgSeq++; /* a local message box closed: its talker may go on */
        sNs.msgAns = g_msg_choice_result & 3; /* with its choice, still held after the box */
    }
    sNs.msgWas = g_msg_box_open;
    cur.pad = (u8)((sNs.msgSeq & 0x3f) | sNs.msgAns << 6);
    Coop_LockIn(&cur, F, sLsW + 1, want); /* a lock here: no input out (coop_lock.cpp) */
    if (sRepWant && sFour && !sRepJoin) { /* (whom: from all the fingerprints held now) */
        u8 t = Coop_RepPick(Coop_GetLocalAid() & (COOP_MAX_PLAYERS - 1));
        if (t == 255)
            sRepWant = 0;
        else
            sRepT = t;
    }
    if (sRepWant) /* a repair asked, of aid sRepT (no buttons: PAD_ALL_MASK 0x2fff; past the lock) */
        cur.keys |= (u16)(0x8000 | (sRepT & 1) << 12 | (sRepT & 2) << 13);
    else if (Coop_BossAsk(F))
        cur.keys |= 0x4000; /* a boss arena's intro waits (issue #12, Coop_BossSess) */
    /* before the other player is here (frame COOP_LS_MEET) our own runs
       only on this console: it keeps its live input, no gap at a meeting
       (the other never reads our records before MEET) */
    if (F < COOP_LS_MEET)
        sNs.loc[F & 31] = cur;
    /* the world's chunks both apply at frame F + delay: the first one's
       acknowledged count (the newcomer holds them by then), back to the end
       of an object: one whole at one frame, never half of it run a frame
       with the other half the console's own (a Grindel's position from its
       old speed: the two apart for good). A window nearly full of one big
       actor's: as acknowledged. */
    if (sWx.on && sWx.role == 1) {
        for (; sWx.okScan != sWx.txAck; sWx.okScan++)
            if (!sWx.cut[sWx.okScan % COOP_WX_R])
                sWx.okAck = (u16)(sWx.okScan + 1);
        if ((u16)(sWx.txAck - sWx.okAck) >= COOP_WX_WIN - 2) {
#if COOP_DEBUG
            Coop_Log(209, sNs.F, sWx.okAck, sWx.txAck);
#endif
            sWx.okAck = sWx.txAck;
        }
#if COOP_DEBUG
        {
            static u16 lastOk;
            if (sWx.okAck != lastOk)
                Coop_Log(211, sNs.F, sWx.okAck, sWx.txAck);
            lastOk = sWx.okAck;
        }
#endif
    }
    cmd = (u8)(sWx.on && sWx.role == 1 ? sWx.okAck : sWx.nApp);
    for (f = sLsW + 1; f <= want; f++) {
        sNs.loc[f & 31] = cur;
        sWx.cmd[f & 31] = cmd;
#if COOP_STATS
        sLsT[f & 63] = (u32)OS_GetTick();
#endif
    }
    if (want > sLsW)
        sLsW = want;
}
#if COOP_DEBUG
static void Coop_TrY(int tag) { /* (probe) the traced object's y, here; after the transfer's apply, every word (141) */
    dActor_c *x;
    if (sLabTrDid >= 0 && sTrDump > 0 && (tag == 3 || tag == 0)) {
        for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
            if (x->m_death_table_id == sLabTrDid && x->actor_id_value != PROFILE_PLAYER) {
                u32 o, z = Coop_WxSize(x);
                for (o = 64; o + 4 <= z; o += 4)
                    Coop_Log(141, sNs.F * 10 + tag, (int)o, (int)*(const u32 *)((const u8 *)x + o));
                break;
            }
        sTrDump--;
    }
    if (sLabTrDid < 0 || sNs.F < sLabTrF - 2 || sNs.F > sLabTrF + 18)
        return;
    for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
        if (x->m_death_table_id == sLabTrDid && x->actor_id_value != PROFILE_PLAYER) {
            Coop_Log(216, sNs.F * 10 + tag, (int)x->m_pos.y, (int)(u32)x);
            break;
        }
}
#else
#define Coop_TrY(t)
#endif
static int Coop_CanMeet(void);
static void Coop_NsStartState(void) { /* our start state, sent with every packet */
    if (g_players[0] == 0)
        return;
    sNs.sx = g_players[0]->m_pos.x; sNs.sy = g_players[0]->m_pos.y; sNs.sz = g_players[0]->m_pos.z;
    sNs.sry = g_players[0]->m_angle.y;
    sNs.sch = (u8)((((dActor_c *)(void *)g_players[0])->create_param & 3) | (((Coop_CurStar() + 1) & 15) << 2));
    sNs.segg = Coop_EggOf(g_players[0]);
    Coop_GetSync()->dc[6] = (u16)(u32)g_players[0]; /* spawned: no entrance snap when the session ends */
    if (sNs.sx == 0 && sNs.sz == 0)
        sNs.sx = 1;
    sNs.started = 1;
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
static void Coop_NsPendPub(void) {
    Coop_NsStartState();
    sNs.started = 0; /* (taken again at our frame 0) */
    Coop_NsPublish();
}
static int Coop_NsPendStart(void) { /* Coop_MeetNow4 said yes: 1 begin now */
    Coop_NsMerge();
    if (Coop_NsAllSeen())
        return 1;
    sNs.phase = 0;
    Coop_HotRun();
    sNsPend = 1;
    sNsPendN = 0;
    Coop_NsPendPub();
    return 0;
}
static int Coop_NsPendStep(void) { /* each frame while pending: 1 begin now */
    const CoopPlan *pl = Coop_Plan4();
    u8 me = pl->pl[Coop_GetLocalAid() & (COOP_MAX_PLAYERS - 1)];
    Coop_NsMerge();
    if ((me >> 3) != sNsGen || !Coop_CanMeet() || g_next_sublevel >= 0 || Coop_NsAnyGone() || ++sNsPendN > COOP_NS_PEND_MAX) {
        Coop_Log(240, sNsPendN, me, Coop_NsAnyGone());
        sNsPend = 0;
        sNs.phase = 1;
        Coop_HotRun();
        Coop_NsEnd(12);
        Coop_MeetCool();
        return 0;
    }
    if (Coop_NsAllSeen()) {
        Coop_Log(241, sNsPendN, sNsGen, sNs.nm);
        sNsPend = 0;
        sNs.phase = 1;
        Coop_HotRun();
        return 1;
    }
    Coop_NsPendPub();
    return 0;
}
#if COOP_DEBUG
/* (debug) the lab's cmd 7: a player put somewhere at session frame F on
   every console (Coop_LabTick), the same frame everywhere. cmd 2 moves our
   own player alone, at once: its copies follow a truth later, and what they
   passed meanwhile (a door, a room's objects) ran apart, a divergence of the
   test bench's own (the warp sweep's doors). */
static s32 sLabTpF = -1, sLabTpX, sLabTpY, sLabTpZ;
static u8 sLabTpAid;
static s16 sLabTpRy;
static void Coop_LabTpClear(void) { sLabTpF = -1; }
static void Coop_LabTp(s32 F) {
    daPly_c *p;
    if (sLabTpF < 0 || (F & U16_MAX) != sLabTpF)
        return;
    sLabTpF = -1;
    p = g_players[Coop_SlotOfAid(sLabTpAid)];
    if (p == 0)
        return;
    p->m_pos.x = p->m_prev_pos.x = sLabTpX;
    p->m_pos.y = p->m_prev_pos.y = sLabTpY;
    p->m_pos.z = p->m_prev_pos.z = sLabTpZ;
    p->m_speed.x = p->m_speed.y = p->m_speed.z = 0;
    p->m_horz_speed = 0;
    p->m_angle.y = p->m_prev_angle.y = sLabTpRy;
    Coop_Log(262, F, sLabTpAid, sLabTpX >> 12);
}
#endif
#if COOP_LOG
extern "C" u32 gCoopPerfAB; /* (coop_memo.cpp: the lab's A/B, log 272) */
#endif
extern "C" int Coop_NsStep(void) {

    s32 F;
    int slot, waited = 0, held = 0, late, bossAsk;
    u16 vt, vt0;
    Coop_HotRun();
    Coop_TrY(0);
    Coop_PupOut(); /* (a held copy: its own state back, Coop_PupIn) */
    Coop_TrY(1);
    if (Coop_IsActive())
        Coop_UidBase();
    Coop_NetFrame(); /* the link icon: the last frame's counts (coop_net.cpp) */
#if COOP_LOG || !COOP_OPT_NATIVE_DIRECT
    Coop_Rx4Diag(sLvAge); /* (debug: log 167-172) */
#endif
    Coop_Diag4();         /* (debug: log 173-174) */
    Coop_AnsRestore();
#if COOP_PERF
    Coop_PerfFrame();
    Coop_AcFrame();
    sPfNs0 = OS_GetTickLo();
    sPfS[0] = sPfNs0;
    sPfW[0] = sPfW[1] = sPfW[2] = sPfW[3] = 0;
    sPfK[0] = sPfK[1] = sPfK[2] = sPfK[3] = 0;
    sPfB[0] = sPfB[1] = sPfB[2] = sPfB[3] = 0;
#endif
    Coop_CapHookIn();
    Coop_SpreadStep();
    if (Coop_MyLevel() != COOP_NO_LEVEL && sLvAge < 65535)
        sLvAge++;
    Coop_BlobStep(); /* the level, counters and objects gone, both ways */
    Coop_BossStep(); /* a boss arena's intro: wait for the players on their way (issue #12) */
#if COOP_PERF
    sPfS[1] = OS_GetTickLo();
#endif

    if (!Coop_NativeRunning()) {
        if (sNsPend) {
            if (!Coop_NsPendStep())
                return 0;
        } else if (!Coop_MeetNow() || (sFour && !Coop_NsPendStart())) {
            return 0;
        }
    }
    F = sNs.F;
    COOP_RNG_BACK();
    if (sNs.rngF == F) { /* whatever the last drawing drew from the random states is undone */
        g_actor_rng = sNs.rng_a;
        g_minigame_rng = sNs.rngB;
        COOP_HOT.rngF = sNs.rngF = -1;
    }
    if (sFour && sNsGen != 0) {
        /* the host's plan: this session starts over at frame fr with a
           newcomer (every member at the same frame: our worlds stay one) */
        const CoopPlan *pl = Coop_Plan4();
        u8 me = pl->pl[Coop_GetLocalAid() & (COOP_MAX_PLAYERS - 1)];
        if (pl->frOld == sNsGen && (me >> 3) != 0 && (me >> 3) != sNsGen) {
            if (F == pl->fr) {
                /* (the members of this one start the new one at this same
                   frame: no wait for their first records at its frame 0) */
                int k, old = 0;
                for (k = 0; k < sNs.nm; k++)
                    if (!sNs.m[k].gone && !sNs.m[k].lost && sNs.m[k].endF < 0)
                        old |= 1 << sNs.m[k].aid;
                Coop_Log(163, F, me >> 3, me & 7);
                Coop_NsEnd(10);
                sNsGenDone = sNsGen;
                sNsGen = (u8)(me >> 3);
                sNsRole = (u8)(me & 7);
                Coop_NsReset();
                for (k = 0; k < sNs.nm; k++)
                    sNs.m[k].pre = (u8)((old >> sNs.m[k].aid) & 1);
                F = 0;
            } else if (F > pl->fr) { /* too late for it: alone (the others go on without us) */
                Coop_Log(164, F, pl->fr, 0);
                Coop_NsEnd(8);
                Coop_MeetCool();
                return 0;
            }
        }
    }
    if (F < 5)
        Coop_Log(33, F, g_players[0] != 0, g_players[1] != 0); /* start trace */
    /* what came since the last frame first (merged again after the send):
       the acks we send, the inputs' and the transfer's, and txAck (cmd) are
       a frame fresher; the logic below still sees every merge up to the hold */
    Coop_NsMerge();
    Coop_WxMerge();
    /* A frame that is going to wait for the other's record takes our sample
       when the wait ends: our player gets an input that much fresher, and
       the other (behind) needs it only a delay later. No deadlock: the
       other can only wait for a record of a frame <= its own < F + delay,
       all written in earlier frames (both ways, the transfer's count too). */
    late = F > COOP_NS_VF && !g_game_paused && !Coop_NsAnyGone() &&
           (Coop_NsMinLast() < F || (sWx.on && (sWx.role == 2 || sWx.role == 4) && !sWx.done && sWx.pcmdLast < F));
    if (!late)
        Coop_NsCapture(F);
    if (!sNs.started)
        Coop_NsStartState();
    if (g_players[0] != 0)
        Coop_NativeOrder(g_players[0]); /* here, outside the execute loop */
    if (F > 0)
        sNs.rngMine[(F - 1) & 15] = (u8)g_actor_rng; /* 8 bits travel */
    if (F > 0 && g_players[0] != 0) {
        Coop_NsTake(&sNs.me, g_players[0], F - 1);
        Coop_NsTakeV(&sNs.mv, g_players[0], F - 1);
    }
    if (F > 0) {
        int k;
        for (k = 0; k < sNs.nm; k++) {
            CoopNsMem *pm = &sNs.m[k];
            daPly_c *q = g_players[pm->slot];
            if (q == 0)
                continue;
            Coop_NsTake(&pm->hist[(F - 1) & 15], q, F - 1);
            Coop_NsTakeV(&pm->hv[(F - 1) & 15], q, F - 1);
        }
    }
#if COOP_PERF
    sPfS[2] = OS_GetTickLo();
#endif
    if (F % 30 == 0 && (sFour ? sNs.nm > 0 : g_players[1] != 0)) {
        int i = (F / 30) & 7;
        int aid;
        for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
            daPly_c *q = g_players[Coop_SlotOfAid(aid)];
            if (q != 0)
                Coop_Log(25, F * 10 + aid, q->m_pos.x, q->m_pos.z); /* (F: the consoles line up; fx32) */
        }
#if COOP_LOG
        Coop_SpRingF(F);
#endif
        sNs.hash[i] = Coop_NsHash();
        if (sFour)
            Coop_HmPut(F, Coop_GetLocalAid(), sNs.hash[i]);
        if (sNs.dump)
            sNs.dump--;
        sNs.hashF[i] = F;
        sNs.hashOut = sNs.hash[i];
#if COOP_LOG
        if (gCoopPerfAB & 0x100)
            Coop_Log(272, F, (int)sNs.hash[i], (int)gCoopPerfAB);
#endif
        /* one taken while our transfer still applies goes to no one: we skip
           theirs then, but in 4-player mode a third console, out of it, would
           compare it (L30 4P: the two others saw a desync at the arrival) */
        sNs.hashOutF = !Coop_WxBusy() && F > sWxEndF + 30 ? F : -1;
    }
    Coop_SpDumpStep(F); /* a mismatch's dump, due here on both (the fingerprint's point) */
#if COOP_PROBE
    if (sLabTrDid < 0) { /* (probe) HMC: Dorrie traced (its blocks every 5 frames, 136; the transfer's 207/208) */
        dActor_c *x;
        for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
            if (x->actor_id_value == PROFILE_DOSSY && x->m_death_table_id >= 0 && !x->should_be_killed) {
                sLabTrDid = x->m_death_table_id;
                sLabTrF = 5000;
            }
    }
#endif
#if COOP_DEBUG
    {
        int ta = -100 - sLabTrDid;
        sSpTrPly = ta >= 0 && ta < COOP_MAX_PLAYERS ? (void *)g_players[sNs.scan[ta]] : 0;
    }
    Coop_SpTrace(F, sLabTrDid);
    Coop_TrY(5);
#endif
#if COOP_PERF
    sPfS[3] = OS_GetTickLo();
#endif
    Coop_NsPublish();
#if COOP_PERF
    sPfM[1] = OS_GetTickLo();
#endif
    Coop_WxPublish();
#if COOP_PERF
    sPfM[2] = OS_GetTickLo();
#endif
    {   /* the frame's send. Its pacing wants the other's frame, from its
           newest packet peeked (not merged: rx and the merges stay where
           the logic has them) */
        const daPly_c *me = g_players[0];
        int lead = -128, calm, k;
        /* (several: the least ahead of us; only the console behind them all catches up) */
        int any = 0;
        for (k = 0; k < sNs.nm && F > COOP_NS_VF && !Coop_NsAnyPaused(); k++) {
            const CoopLs *p = Coop_NsRxOf(&sNs.m[k]);
            int l;
            if (sNs.m[k].endF >= 0)
                continue; /* (it left: its last frames only) */
            if (sFour && !Coop_IsHost() && sNs.m[k].aid != 0 && Coop_NsHasAid(0))
                continue; /* (a guest paces on the host's record, which comes direct: the others'
                             come relayed, a vblank or two older, and would never let it catch up) */
            if (p->magic != 'L' || p->epoch != sNs.epoch || p->sess != Coop_SessOn()) {
                lead = -128;
                break;
            }
            l = Coop_Uf(p->own.f) + 1 - F; /* (own.f: the frame before the one it sent at) */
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
        Coop_PaceTick(lead, calm); /* = Coop_Tick, + a resend / an early wake */
    }
#if COOP_PERF
    sPfM[3] = OS_GetTickLo();
#endif
    Coop_NsMerge();
#if COOP_PERF
    sPfM[4] = OS_GetTickLo();
#endif
    Coop_WxMerge();
    Coop_WxTick();
    Coop_KillStep();
    if (sWx.fail == 1 || sWx.fail == 2) { /* the world could not come (2: no room for its tables): each plays alone */
        if (sWx.fail == 2) { /* (the same again at each try: none here till we leave, no freezes in a loop) */
            sNoRoomLv = (u8)Coop_MyLevel();
            Coop_Log(178, sNoRoomLv, (int)(sWxSz >> 10), (int)(Memory::root_heap_ptr->v_max_allocatable_size() >> 10));
        }
        Coop_NsEnd(7);
        Coop_MeetCool();
        return 0;
    }
    /* the peer's input for F not here yet: hold the game (the picture stays) */
    if (Coop_NsAnyGone()) {
        Coop_NsEnd(1);
        return 0;
    }
    if (sFour && Coop_Dropped4(Coop_SessOn(), sNs.epoch)) { /* the host heard nothing of ours: let go (coop_four.cpp) */
        Coop_Log(246, F, sNs.epoch, 0);
        Coop_NsEnd(13);
        Coop_MeetCool();
        return 0;
    }
    /* At the start the other's counters come too (its blob, Coop_BlobStep):
       both consoles add the same two players' coins from the first frame. */
#if COOP_PERF
    sPfS[4] = OS_GetTickLo();
#endif
    vt = vt0 = OS_GetTickLo();
#if COOP_DEBUG
    if (F <= 6) /* (probe, log 249) a session's first frames: start time (64 ticks = 0.12 ms), inputs and truths there */
        Coop_Log(249, F, (int)((u32)(OS_GetTick() >> 6) % 1000000u), Coop_NsMinLast() * 10 + (F == COOP_LS_MEET ? Coop_NsMeetTruths() : 9));
#endif
#if COOP_PERF
    s64 sPfW0 = OS_GetTick();
#endif
    /* (the newcomer: the first one's apply count for F comes with its input)
       (4-player mode: no wait for the blobs at MEET: they come a part a
       record, never whole by then, and every meeting froze its 10 vblanks
       for nothing, log 184) */
    /* (frame 0: the first to start waits for the other's first packet, so
       the two begin together, not 1-3 vblanks apart: the input delay's
       slack is whole for the session) */
    while (Coop_NsMinLast() < F || (F == COOP_LS_MEET && !sFour && !Coop_BlobReady() && waited < 10 && sWx.role != 3) ||
#if COOP_MEET_ST
           (F == COOP_LS_MEET && !Coop_NsMeetTruths() && waited < 10) ||
#endif
           (sWx.on && (sWx.role == 2 || sWx.role == 4) && !sWx.done && F >= COOP_LS_MEET && sWx.pcmdLast < F) ||
           (F == 0 && !Coop_NsAllSeen() && waited < 30)) {
#if COOP_LOG
        sHoldWhy |= (u8)((Coop_NsMinLast() < F ? 1 : 0) | (F == COOP_LS_MEET && !sFour && !Coop_BlobReady() && waited < 10 && sWx.role != 3 ? 2 : 0) |
                         (sWx.on && (sWx.role == 2 || sWx.role == 4) && !sWx.done && F >= COOP_LS_MEET && sWx.pcmdLast < F ? 4 : 0) |
                         (F == 0 && !Coop_NsAllSeen() && waited < 30 ? 8 : 0) | (sWx.on && !sWx.done ? 16 : 0));
#endif
        if (!held) {
            held = 1;
            Coop_PaceHold();
#if COOP_LOG
            sHoldT0 = OS_GetTick();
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
            if (sRxN == sHoldRx)
                OS_Halt();
            sHoldRx = sRxN;
            (void)OS_RestoreInterrupts(e);
            Coop_NsMerge();
            Coop_WxMerge();
            continue;
        }
        vt = OS_GetTickLo();
        if (!Coop_NsAnyPaused()) {
            ++waited; /* a pause holds us as long as it lasts */
            if (waited % 60 == 0)
                Coop_Log(34, F, Coop_NsMinLast(), waited); /* still waiting */
        }
        Coop_NetHold(waited, Coop_NsAnyPaused()); /* the link icon on the still picture */
        /* its level is no more this one (a level change queued: a star, a
           death, a door): it will not come back, no need to wait for its
           scene's end to say so (sess 0) */
        if (!sFour && !sNs.m[0].gone && Coop_PeerLeft()) {
            sNs.m[0].gone = 1;
            Coop_Log(99, F, sNs.m[0].last, waited);
        }
        /* a meeting: the other begins within a few frames, or not at all (1 s) */
        if (Coop_WxSrcGone()) {
            Coop_Log(177, F, sWx.sAid, waited);
            Coop_NsEnd(11); /* the world's source left: each alone at once */
            Coop_MeetCool();
            return 0;
        }
        if (sFour && !((const CoopRuntime *)g_mb_segment_buffer)->isHost &&
            ((const CoopRuntime *)g_mb_segment_buffer)->rxAge > (COOP_FIX_HOSTLOAD && !Coop_NsHasAid(0) ? COOP_HOST_LOAD_VB : 30)) {
            Coop_Log(247, F, ((const CoopRuntime *)g_mb_segment_buffer)->rxAge, waited); /* the host silent (off, out of range): no one relays, each alone */
            Coop_NsEnd(14);
            Coop_MeetCool();
            return 0;
        }
        if (sFour && Coop_Dropped4(Coop_SessOn(), sNs.epoch)) {
            Coop_Log(246, F, sNs.epoch, waited);
            Coop_NsEnd(13);
            Coop_MeetCool();
            return 0;
        }
        if (Coop_NsAnyGone() || (!Coop_NsAllSeen() && waited > 60) || waited > 300 || !Coop_IsActive()) {
            Coop_NsEnd(Coop_NsAnyGone() ? 1 : 2);
            Coop_MeetCool();
            return 0;
        }
        Coop_BlobStep();
        if (((const CoopRuntime *)g_mb_segment_buffer)->sendBusy) {
            Coop_Tick(); /* (its own count: a send whose end never came is dropped) */
        } else {
            Coop_NsPublish(); /* from what it holds now */
            Coop_WxPublish();
            Coop_Tick();
        }
        Coop_NsMerge();
        Coop_WxMerge();
    }
#if COOP_FIX_HOSTLOAD
    if (sFour && waited > 30 && !Coop_IsHost() && !Coop_NsHasAid(0))
        Coop_Log(278, F, waited, ((const CoopRuntime *)g_mb_segment_buffer)->rxAge); /* a hold through the host's silence (its load) */
#endif
#if COOP_LOG
    Coop_PaceHoldEnd();
    if (held) { /* (log 181) */
        u32 ms = (u32)((OS_GetTick() - sHoldT0) / 524);
        sHoldN++;
        sHoldMs += ms;
        if (ms > sHoldMax)
            sHoldMax = ms;
        if (ms >= 40) /* 184 a long hold: frame, why (1 inputs 2 blob 4 apply counts 8 not all seen 16 a transfer runs)*1000+vblanks, ms */
            Coop_Log(184, F, sHoldWhy * 1000 + (waited > 999 ? 999 : waited), (int)ms);
    }
    sHoldWhy = 0;
#endif
    Coop_NetHeld(held, F > COOP_NS_VF && !Coop_NsAnyPaused() && !g_game_paused && !Coop_WxBusy());
#if COOP_PERF
    { u32 d = (u32)(OS_GetTick() - sPfW0); sPfWaitNow = d > 30 ? d : 0; } /* 30 ticks: no wait */
    sPfNs += (u16)(vt0 - sPfNs0);
    sPfS[5] = OS_GetTickLo();
    Coop_PacePf(F, held, Coop_PaceLate()); /* (log 82-88) */
#endif
    if (late) { /* the wait is over: our sample now (the buttons; touch stays the link step's) */
        g_local_input_record.keys = PAD_Read();
        Coop_NsCapture(F);
        sLateN++;
        /* out at once only while the radio is free and still in the wake's
           vblank: it then goes in the next vblank's exchange, done before
           our next wake, whose send must find the radio free. Else the
           next frame's packet carries it (the other, behind, has time; and
           no transfer chunk is picked for a packet that does not go). */
        if (Coop_PaceLate() == 0 && !((const CoopRuntime *)g_mb_segment_buffer)->sendBusy) {
            Coop_NsPublish();
            Coop_WxPublish();
            Coop_Tick();
            sLateTx++;
        }
    }
    if ((F & 255) == 255) { /* 98 late-sampled-frames sent-at-once catch-up-wakes (per 256 frames) */
        Coop_Log(98, sLateN, sLateTx, (int)Coop_PaceCatchN());
        sLateN = sLateTx = 0;
#if COOP_LOG
        /* 181 late-frames(in-hold*1000+in-work) holds hold-ms*1000+longest-ms (per 256 frames) */
        Coop_Log(181, Coop_PaceLateTake(), (int)sHoldN, (int)(sHoldMs * 1000 + (sHoldMax > 999 ? 999 : sHoldMax)));
        { /* 185 second packets: not tried (frame's done*1000+out of its vblank), armed, went*1000+lost */
            int a, b, c;
            Coop_PaceBTake(&a, &b, &c);
            Coop_Log(185, a, b, c);
        }
        /* 182 corrections by cause: position*1000+speed animframe*1000+timer step*1000+anim/area/mouth
           183 state-taken-or-held*1000+animation-adopted */
        Coop_Log(182, Coop_CrC(0) * 1000 + Coop_CrC(1), Coop_CrC(2) * 1000 + Coop_CrC(3), Coop_CrC(4) * 1000 + Coop_CrC(5));
        Coop_Log(183, Coop_CrC(6) * 1000 + Coop_CrC(7), 0, 0);
        MI_CpuClear8(sCrW, sizeof(sCrW));
        sHoldN = 0;
        sHoldMs = sHoldMax = 0;
#endif
    }
    if (F == 0) {
        if (held)
            Coop_PaceHere(); /* the next wake two vblanks from the other's first packet, as its own */
        Coop_Log(89, waited, held, Coop_IsHost()); /* the meeting's wait (periods) */
    }
    /* a stall: a hold of a period or more, or a shorter one that ran past
       the wake's vblank (that cost a vblank too, before the pacing hook) */
    if (F != 0 && (waited || (held && Coop_PaceLate() != 0))) {
        sNs.stall++;
        if (waited > sNs.stallMax)
            sNs.stallMax = (u16)waited;
    }
    if ((F & 255) == 255)
        Coop_Log(23, sNs.stall, sNs.stallMax, sNs.desync);
    if ((F & 255) == 255)
        Coop_Log(36, F, sNs.m[0].corrOk, sNs.m[0].corrN); /* the other player: truths matched, corrected */
    if (sFour && Coop_NsDrop(F) && sNs.nm == 0) {
        Coop_NsEnd(9); /* the last other one left: alone */
        return 0;
    }
    if (F == COOP_LS_MEET && Coop_NsOtherStar() && Coop_InCourse()) {
        Coop_NsEnd(6); /* the same course, other stars (other objects): each alone */
        Coop_MeetCool();
        return 0;
    }
#if COOP_PERF
    sPfS[6] = OS_GetTickLo();
#endif
    Coop_NsCorrect(F);
    Coop_HpStep(F); /* the other's health: its owner's (blob byte 74) */
    if (F == COOP_LS_MEET) {
        int k;
        for (k = 0; k < sNs.nm; k++)
            if (sNs.m[k].started)
                Coop_NsSpawn(&sNs.m[k]);
    }
    if (F == COOP_LS_MEET) {
#if COOP_PERF
        u32 mt0 = OS_GetTickLo();
#endif
        Coop_MeetSync(); /* after the spawn: whatever it drew does not matter */
#if COOP_PERF
        Coop_Log(203, F, Coop_PfT((u16)(OS_GetTickLo() - mt0)), 0); /* 203 the meeting's sync */
#endif
    }
#if COOP_PERF
    sPfS[7] = OS_GetTickLo();
#endif
    Coop_CnnFrame(sNs.slotPaused); /* the cannon aims after F - 1 (coop_cannon.cpp) */
    /* every player's record for frame F, slot by slot */
    bossAsk = 0;
    for (slot = 0; slot < COOP_MAX_PLAYERS; slot++) {
        const CoopNsMem *pm = slot == 0 ? 0 : Coop_NsMemOf(slot);
        const CoopLsIn *in;
        InputLogRecord *r = &g_player_input_records[slot];
        if (slot != 0 && pm == 0)
            continue; /* (no console's player in that slot) */
        in = slot == 0 ? &sNs.loc[F & 31] : &pm->in[F & 31];
        r->frame = F;
        if (in->keys & 0x8000)
            sRepSeen = 1;
        else if (in->keys & 0x4000)
            bossAsk = 1; /* (a boss arena's intro waits: Coop_BossSess) */
        r->keys = in->keys & 0x2fff;
        r->input_yaw = in->yaw;
        sNs.camYaw[slot] = in->yaw; /* (kept: a pause puts the live yaw in the record) */
        r->touch.x = in->tx;
        r->touch.y = in->ty;
        r->touch.touch = in->touch & 1;
        /* Our own player stops the frame our pause menu opens and goes on
           the frame it closes; the other console learns it COOP_LS_DELAY
           frames later (its run of us is then put back by the corrections).
           A frame recorded during a pause carries no buttons: the menu's
           own presses (the one that closes it too) never reach the player. */
        sNs.slotPaused[slot] = slot == 0 ? (g_game_paused != 0) : (u8)(in->touch >> 7);
        if (in->touch & 0x80) {
            r->keys = 0;
            r->touch.touch = 0;
        }
        r->touch.validity = 0;
        sNs.msgNow[slot] = in->pad & 0x3f;
        sNs.ansNow[slot] = in->pad >> 6;
        /* the other one went through a character door on its console */
        if (slot != 0 && (in->touch & 0x20) && g_players[slot] != 0 && g_players[slot]->m_character != ((in->touch >> 3) & 3) &&
            F - sPeerCharFs[slot] > COOP_LS_DELAY + 1) /* (a door here just changed it: these records predate it; its delay, at most this) */
            Coop_SetPeerCharOf(slot, (in->touch >> 3) & 3);
        /* Lakitu talked to one of them (on its console only): the key rabbit
           comes out on both at this frame (Coop_NsCull, the rabbit's flag) */
        if ((in->touch & 0x40) && (F >= COOP_LS_MEET || slot == 0) && !sNs.keyOn) {
            sNs.keyOn = 1;
            g_save_block.file.event_flags |= FILE_EVENT_LAKITU_TALK_DONE; /* (the key on the map too) */
            Coop_FlagsLakitu(); /* a hidden Lakitu here goes before this frame runs */
        }
        /* each player's buttons read through its owner's controller mode */
        g_controller_inputs[slot].mode = (u8)((in->touch >> 1) & 3);
        if (slot == 0)
            sNs.modeSet = g_controller_inputs[slot].mode;
    }
    Coop_BossSess(F, bossAsk);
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
    Coop_LabTp(F); /* (the lab's cmd 7) */
#endif
    Coop_ViewFrame(); /* the logic culling's cameras for frame F */
    Coop_LockOut(F, &g_player_input_records[0]); /* a lock on: our menus read our real pad (coop_lock.cpp) */
    {   /* Issue #11: a player's talk (st_talk_main) sets the 0x800000 bit of
           g_next_actor_update_mask on every console running that player, and the
           stage opens its pause menu only with the mask clear: nobody could
           pause during another player's message. Our START with no box of ours
           open: the bit is hidden from the stage's check and put back before
           the first actor runs (Coop_AnsSlow), the actors' gates as on every
           console. */
        extern unsigned int g_next_actor_update_mask;
        if (!g_game_paused && !g_msg_box_open && g_next_actor_update_mask == 0x800000 && (g_player_input_records[0].keys & 8)) {
            g_next_actor_update_mask = 0;
            COOP_HOT.ansSet |= 4;
            Coop_Log(260, F, 0, 0);
        }
    }
    if (g_game_paused && sNs.slotPaused[0]) {
        /* our player stands still: the pause menu reads the live input (no delay) */
        g_player_input_records[0].keys = g_local_input_record.keys;
        g_player_input_records[0].touch = g_local_input_record.touch;
        g_player_input_records[0].input_yaw = g_local_input_record.input_yaw;
    }
    Coop_TkKoopaFree(); /* the players Bowser's intro talk left (coop_talk.cpp) */
    {   /* every player's state change, by aid: both consoles' logs line up by frame */
        int aid;
        for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
            daPly_c *q = g_players[sNs.scan[aid]];
            u32 st = q ? (u32)q->m_state : 0;
            if (q != 0 && st != sNs.lastSt[aid]) {
                sNs.lastSt[aid] = st;
                Coop_Log(38, F, aid * 100000 + (int)(st & U16_MAX),
                         (int)(g_controller_inputs[sNs.scan[aid]].held & U16_MAX) * 100 + (q->m_obj_in_mouth ? 1 : 0) * 10 + (q->m_mouth_hold_timer > 0));
            }
        }
    }
    {   /* the puppet events (Coop_PlyPublishFx) stand down in a session: mark them
           seen, so none is replayed when the session ends */
        const CoopFx *pf = Coop_PeerFx(1);
        if (pf != 0)
            *Coop_SeenEv(1) = pf->evSeq;
    }
#if COOP_PERF
    sPfS[8] = OS_GetTickLo();
#endif
    if (sRepSeen) {
        sRepSeen = 0;
        Coop_WxRepair(F);
    }
    Coop_TrY(2);
    Coop_WxApplyAt(F); /* the world's chunks due at F, on both (before the stage runs F) */
    Coop_TrY(3);
#if COOP_PERF
    sPfS[9] = OS_GetTickLo();
#endif
    Coop_PupIn();
    Coop_TrY(4);
    COOP_PF_STEPEND(); /* perf build: the link step's end (spike log 100-103) */
    g_num_players = 2;
    if (sFour) { /* (every member's slot: the stage's loops by g_num_players reach them all) */
        int k;
        for (k = 0; k < sNs.nm; k++)
            if (sNs.m[k].slot + 1 > g_num_players && sNs.m[k].slot < COOP_MAX_PLAYERS)
                g_num_players = (u8)(sNs.m[k].slot + 1);
    }
    Coop_HotFrame(F); /* the per-actor reads' values for the frame that runs next */
    COOP_HOT.F = sNs.F = F + 1;
    return 1;
}
