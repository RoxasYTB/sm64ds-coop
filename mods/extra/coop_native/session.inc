/* coop_native.cpp's part: the session: its members, the start, the records merged, the truths, its end. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* The 4-player mode: the session's number from the host's plan (CoopPlan:
   records of an older session in this level are not this one's), our role
   in its world transfer, and the last number we ran (never joined again). */
#define sFour COOP_HOT.four
/* Our input delay: 2 (67 ms) with one other console, its inputs one radio
   hop away; 3 (100 ms) with two or more, a child's reaching the other
   children through the host's relay. The host's own reach every child in
   one hop, but at 2 it kept no room for the others' late frames in a heavy
   level (4P sweep, host at 2: L21 24.7 -> 23.5 fps, holds 164 -> 216; L8,
   L14, L28, L30 alike): 3 for every console there. Each console files its
   own samples by frame (sLsW: a frame skipped or filled again when it
   changes), so the consoles need not use the same one. */
#if COOP_LOG
extern "C" u32 gCoopPerfAB; /* (the lab's A/B, cmd 5: bit 0x1000000 flips COOP_OPT_LS4_D2) */
#define COOP_LS4_D2_ON (COOP_OPT_LS4_D2 ^ (int)((gCoopPerfAB >> 24) & 1))
#else
#define COOP_LS4_D2_ON COOP_OPT_LS4_D2
#endif
#define COOP_LS_D() (!sFour || sNs.nm <= 1 || COOP_LS4_D2_ON ? COOP_LS_DELAY2 : COOP_LS_DELAY)
static u8 sNsGen, sNsRole, sNsGenDone;
static u8 sNsPend, sNsPendN; /* 4-player mode: a session given, waiting to see its members (Coop_NsPendStart) */
extern "C" int Coop_Four(void);
extern "C" void Coop_Rx4Diag(int F);
#if COOP_LOG
static void Coop_Diag4(void);
#else
#define Coop_Diag4() ((void)0)
#endif
extern "C" const CoopPlan *Coop_Plan4(void);
extern "C" const CoopLs *Coop_Rx4Ls(int aid);
extern "C" const CoopLs4X *Coop_Rx4X(int aid);
static u8 Coop_SessOn(void) { return (u8)(1 | sNsGen << 3); } /* our records' sess (1 in the 2-player mode) */
/* p is another console's player here: its g_players slot (1..3), else 0
   (the 2-player mode: g_players[1] alone) */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int Coop_OtherSlot(const void *p) {
    int s;
    if (p == 0)
        return 0;
    for (s = 1; s < COOP_MAX_PLAYERS; s++)
        if ((const void *)g_players[s] == p)
            return s;
    return 0;
}
#pragma section ITCM end
extern "C" int Coop_NsHasSlot(int slot);
/* g_players[i] when it plays in our session (the 4-player mode: a console out
   of it has a hidden puppet here at most, not on every member's console) */
/* (Coop_NsHasSlot inline, from COOP_HOT: every actor asks it for each slot 0-3) */
static inline daPly_c *Coop_SesPly(int i) {
    return !sFour || i == 0 || (COOP_HOT.run && COOP_HOT.mem[i] != 0) ? g_players[i] : 0;
}
extern "C" int Coop_SlotOfAid(int aid) {
    int local = COOP_RT != 0 ? (int)COOP_RT->localAid : 0; /* (Coop_GetLocalAid's own read, here: a door asks 4 a frame) */
    if (aid == local)
        return 0;
    return aid < local ? aid + 1 : aid;
}
/* A member's records and our run of its player, empty (a new session). */
static u8 sNsMrgAll = 1; /* (Coop_NsMerge) */
static void Coop_NsMemClear(CoopNsMem *pm, int aid, int slot) {
    int i;
    sNsMrgAll = 1;
    MI_CpuClear8(pm, sizeof(CoopNsMem));
    pm->aid = (u8)aid;
    pm->slot = (u8)slot;
    pm->last = COOP_LS_MEET - 1; /* (its records before the meeting are never read) */
    pm->ack = COOP_LS_MEET - 1;
    for (i = 0; i < 16; i++) {
        pm->hist[i].f = pm->rxr[i].f = pm->hv[i].f = pm->rxv[i].f = -1;
        pm->rngF[i] = -1;
    }
    pm->rx.f = -1;
    pm->rxDone = -1;
    pm->endF = -1;
}
/* The session's members: every other console, in aid order, its player in
   the g_players slot Coop_PuppetToAid gives it. (Two consoles: one member,
   slot 1.) */
static void Coop_HotMem(void);
static void Coop_NsMembers(void) {
    int k, slot;
    for (k = 0; k < COOP_MAX_PLAYERS; k++)
        COOP_HOT.scan[k] = sNs.scan[k] = (u8)Coop_SlotOfAid(k);
    sNs.nm = 0;
    for (k = 0; k < COOP_NS_MEMS; k++)
        Coop_NsMemClear(&sNs.m[k], 255, 255);
    if (sFour) { /* the 4-player mode: the consoles the plan gives our session's number */
        const CoopPlan *pl = Coop_Plan4();
        int me = Coop_GetLocalAid();
        for (k = 0; k < COOP_MAX_PLAYERS && sNs.nm < COOP_NS_MEMS; k++)
            if (k != me && (pl->pl[k] >> 3) == sNsGen) {
                Coop_NsMemClear(&sNs.m[sNs.nm], k, Coop_SlotOfAid(k));
                sNs.nm++;
            }
        Coop_HotMem();
        return;
    }
    for (slot = 1; slot < COOP_BC_PLAYERS && sNs.nm < COOP_NS_MEMS; slot++) {
        Coop_NsMemClear(&sNs.m[sNs.nm], Coop_PuppetToAid(slot), slot);
        sNs.nm++;
    }
    Coop_HotMem();
}
/* The member whose player is in g_players slot `slot` (0: none). Slots
   0-3 from COOP_HOT.mem, made again whenever the members change (only
   Coop_NsMembers and Coop_NsDrop change them). */
static void Coop_HotMem(void) {
    int k;
    for (k = 0; k < COOP_MAX_PLAYERS; k++)
        COOP_HOT.mem[k] = 0;
    for (k = sNs.nm - 1; k >= 0; k--)
        if (sNs.m[k].slot < COOP_MAX_PLAYERS)
            COOP_HOT.mem[sNs.m[k].slot] = (u8)(k + 1);
}
/* (out of ITCM: the per-actor askers read COOP_HOT.mem themselves) */
static CoopNsMem *Coop_NsMemOf(int slot) {
    int k;
    if ((u32)slot < COOP_MAX_PLAYERS)
        return COOP_HOT.mem[slot] != 0 ? &sNs.m[COOP_HOT.mem[slot] - 1] : 0;
    for (k = 0; k < sNs.nm; k++)
        if (sNs.m[k].slot == slot)
            return &sNs.m[k];
    return 0;
}
#if COOP_DEBUG
static void Coop_LabTpClear(void);
#else
#define Coop_LabTpClear() ((void)0)
#endif
static void Coop_NsReset(void) {
    int i;
    Coop_LabTpClear(); /* (a lab teleport still due: not into the next level) */
    sFour = (u8)(Coop_Four() != 0);
    if (!sFour)
        sNsGen = sNsRole = 0;
    sNs.phase = 1;
    Coop_HotRun();
    sNs.ordered = 255; /* a new session: the guest's order is set again */
    sCapFix = 0;
    sNs.epoch = (u8)g_current_sublevel; /* both consoles in this level meet on this key */
    sNs.desync = 0;
    sNs.keyOn = COOP_HOT.keySet = 0;
    COOP_HOT.F = sNs.F = 0;
    sLsW = COOP_LS_MEET - 1;
    sNs.stallMax = 0;
    MI_CpuClear8(sNs.loc, sizeof(sNs.loc));
    for (i = 0; i < 8; i++)
        sNs.hashF[i] = -1;
    sNs.hashOutF = -1;
    sNs.started = 0;
    sNs.me.f = sNs.mv.f = -1;
    sNs.holdN = sNs.alignN = 0;
    COOP_HOT.rngF = sNs.rngF = -1;
    sNs.paused = 0;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        sNs.slotPaused[i] = 0;
        sNs.lastSt[i] = 0;
        sNs.msgNow[i] = sNs.talkBase[i] = sNs.ansNow[i] = 0;
    }
    Coop_NsMembers();
    sNs.myMode = sNs.modeSet = g_controller_inputs[0].mode;
    sNs.healN = sNs.areaN = sNs.mouthN = sNs.rngBadN = sNs.animN = 0;
    sNs.rngBadF = -1;
    Coop_CrashLogOn();
    sNs.msgAns = 0;
    sNs.sx = sNs.sz = 0;
    sNs.segg = 0;
    {
        u32 go = ((CoopLs *)(void *)Coop_TxEnemies())->echoH; /* the last level change stays announced */
        MI_CpuClear8(Coop_TxEnemies(), sizeof(CoopEnemyBlock));
        ((CoopLs *)(void *)Coop_TxEnemies())->echoH = go;
    }
    Coop_Log(21, sNs.epoch, (u8)g_current_sublevel, (int)((u32)g_actor_rng >> 16));
    Coop_WxClear();
    sWxRep = sRepWant = sRepSeen = sRepJoin = 0;
    sRepHf = -1;
    MI_CpuFill8(sHm, 255, sizeof(sHm));
    sRepLast = -1000;
    sWxMF = COOP_LS_MEET + 2;
    Coop_WxReset();
}
/* The co-op adventure starts (both consoles, from the lobby): no new-file
   intro (the "Dear Mario" letter, Lakitu), and the two players a little
   apart on the castle grounds instead of one inside the other. */
#include "engine/save/save_section.h"
static u8 sSpread;
static int Coop_MyLevel(void);
extern "C" void start_file(s8 level_id, u8 entrance_id);
extern "C" void Coop_SvLend(int on); /* (coop_save.cpp) */
void Coop_StartFile(void) {
    /* a guest plays the host's file (and slot): never written here (issue #10) */
    Coop_SvLend(COOP_RT != 0 && COOP_RT->active && !COOP_RT->isHost);
    g_save_block.file.event_flags |= FILE_EVENT_INTRO_DONE;
    sSpread = 1;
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
   spots (kind 0) within 1000 units of E. The table is d_s_stage_methods.o's
   (a src file: its .bss stays as retail's), s_entrance_objs 0xc4 past
   g_current_entrance_id, s_num_entrance_objs 0x50 before it. */
#include "game/stage/course_overlay.h"
extern "C" u8 g_current_entrance_id;
static u8 sEntSpread;
static int Coop_EntSpread(daPly_c *p) {
    const LVLOverlay::CourseObject *t =
        *(LVLOverlay::CourseObject *const *)(const void *)((const u8 *)&g_current_entrance_id + 196);
    int n = *((const u8 *)&g_current_entrance_id - 80), e = g_current_entrance_id, aid = Coop_GetLocalAid() & 3, j;
    const LVLOverlay::CourseObject *e0, *ea;
    if (aid == 0 || (u32)t < HW_MAIN_MEM || (u32)t >= HW_MAIN_MEM_END || ((u32)t & 1) || n > 64 || e + aid >= n)
        return 0;
    e0 = &t[e];
    if ((p->m_pos.x >> 12) != e0->x || (p->m_pos.z >> 12) != e0->z)
        return 0; /* (not where E put it: not its spawn) */
    for (j = 1; j <= aid; j++) {
        const LVLOverlay::CourseObject *q = &t[e + j];
        s32 dx = q->x - e0->x, dz = q->z - e0->z;
        if (((q->param >> 7) & 15) != 0 || (dx == 0 && dz == 0) || (dx < 0 ? -dx : dx) + (dz < 0 ? -dz : dz) > 1000)
            return 0;
    }
    ea = &t[e + aid];
    p->m_pos.x = (s32)ea->x << 12;
    p->m_pos.z = (s32)ea->z << 12;
    if (ea->y > e0->y)
        p->m_pos.y += (s32)(ea->y - e0->y) << 12;
    p->m_prev_pos = p->m_pos;
    Coop_Log(200, e, aid, ea->x); /* 200 entrance, aid, x: our player on its spot */
    return 1;
}
static void Coop_SpreadStep(void) {
    daPly_c *p = g_players[0];
    s32 d;
    u16 side;
    if (sEntSpread && p != 0) {
        sEntSpread = 0;
        if (Coop_IsActive() && Coop_EntSpread(p))
            sSpread = 0; /* (the castle's own spots: no sideways step) */
    }
    if (!sSpread || p == 0 || Coop_MyLevel() != COOP_START_LEVEL)
        return;
    sSpread = 0;
    {   /* by aid: one body apart, the host's left of the first guest, then outward */
        static const s16 sSide[COOP_MAX_PLAYERS] = {-150, 150, -450, 450};
        d = (s32)sSide[Coop_GetLocalAid() & (COOP_MAX_PLAYERS - 1)] << 12;
    }
    side = (u16)((u16)p->m_angle.y + DEG(90));
    p->m_pos.x += FX_MUL(FX_SinIdx(side >> 4), d);
    p->m_pos.z += FX_MUL(FX_CosIdx(side >> 4), d);
    p->m_prev_pos = p->m_pos;
}
/* Player 0's init_resources: a level starts. Alone at once, no waiting: a
   session starts when both are in it (Coop_MeetNow). */
extern "C" void Coop_PgReset(void); /* coop_actors.cpp: the pictures' meshes due */
void Coop_NativeBegin(void) {
    Coop_EggReset(); /* the stage's palette VRAM starts over */
    Coop_PgReset();
    if (!Coop_Native())
        return;
    sNs.phase = 0;
    Coop_HotRun();
    sNsPend = 0;
    sNs.started = 0;
    sLvAge = 0;
    sBossGo = 0; /* (a boss arena's fight: a new visit, issue #12) */
    sBossBegun = 0;
    sBossPrev = sBossLast;
    gCoopBossHold = 0;
    sEntSpread = 1; /* (its first frame: Coop_EntSpread) */
    Coop_WxClear();
    ((CoopLs *)(void *)Coop_TxEnemies())->sess = 0;
    Coop_ShareReset();
    Coop_CrashLogOn();
    Coop_Log(21, 255, (u8)g_current_sublevel, 0);
}

/* The state fingerprint: the actors' random state, the level objects, the
   spawned ones, a part each (coop_spawn.cpp; not the players' random state,
   which only picks voice clips). */
extern "C" u32 Coop_SpHash(void);
extern "C" int Coop_SpParts(u32 x);
extern "C" void Coop_SpDumpArm(s32 F, s32 hf, int parts);
extern "C" void Coop_ErrorHostLost(void); /* (coop_error.cpp: the error screen, for good) */
#define COOP_HOST_GONE_SILENT 120 /* frames: a guest's lobby, the host linked but silent */
#define COOP_HOST_GONE_DOWN   1   /* the link to it down: at once (its list is packed again the next frame) */
extern "C" void Coop_SpDumpStep(s32 F);
extern "C" void Coop_SpTrace(s32 F, s32 did);
extern "C" void *sSpTrPly; /* (debug) the player Coop_SpTrace follows: lab trace id -100 - aid */
#if COOP_DEBUG
static s32 sLabTrDid = -1; /* (the lab's cmd 4: a level object traced, log 136) */
extern "C" s32 sLabTrF;
s32 sLabTrF = 128; /* (its frames traced one by one from there: coop_spawn.cpp) */
static u8 sTrDump;  /* (debug: the traced object's words, after its apply) */
#endif
#if COOP_LOG
extern "C" void Coop_SpRingF(s32 F);
#endif
static u32 Coop_NsHash(void) {
    return Coop_SpHash();
}

/* A member's newest lockstep record, as the link received it (the wireless
   IRQ writes it; read it whole with interrupts off). */
static const CoopLs *Coop_NsRxOf(const CoopNsMem *pm) {
    if (Coop_Four())
        return Coop_Rx4Ls(pm->aid); /* (its ack: what it holds of ours) */
    return (const CoopLs *)(const void *)Coop_RxEnemies();
}
/* The session as a whole, from its members. */
static s32 Coop_NsMinLast(void) { /* every member's input is here up to this frame */
    s32 m = S32_MAX;
    int k;
    for (k = 0; k < sNs.nm; k++) {
        const CoopNsMem *pm = &sNs.m[k];
        if (pm->endF >= 0 && pm->last >= pm->endF)
            continue; /* (it left: all of its frames are here) */
        if (pm->last < m)
            m = pm->last;
    }
    return m;
}
static int Coop_NsAnyGone(void) { /* the session ends (4-player mode: one left at a frame unknown) */
    int k;
    for (k = 0; k < sNs.nm; k++)
        if (sFour ? sNs.m[k].lost : sNs.m[k].gone)
            return 1;
    return 0;
}
static int Coop_NsHasAid(int aid) { /* aid is a member still playing */
    int k;
    for (k = 0; k < sNs.nm; k++)
        if (sNs.m[k].aid == aid && sNs.m[k].endF < 0)
            return 1;
    return 0;
}
static int Coop_NsAnyPaused(void) {
    int k;
    for (k = 0; k < sNs.nm; k++)
        if (sNs.m[k].paused)
            return 1;
    return 0;
}
static int Coop_NsAllSeen(void) {
    int k;
    for (k = 0; k < sNs.nm; k++)
        if (!sNs.m[k].seen && !sNs.m[k].pre)
            return 0;
    return 1;
}
static s32 Coop_NsMinAck(void) { /* every member holds our inputs up to this frame */
    s32 m = S32_MAX;
    int k;
    for (k = 0; k < sNs.nm; k++)
        if (sNs.m[k].ack < m)
            m = sNs.m[k].ack;
    return m;
}
/* A member started on other stars of this course than ours (other objects). */
static int Coop_NsOtherStar(void) {
    int k;
    for (k = 0; k < sNs.nm; k++)
        if (sNs.m[k].started && ((sNs.m[k].sch ^ sNs.sch) >> 2) != 0)
            return 1;
    return 0;
}
/* The newest of aid's input frames we hold, low byte (the 4-player
   packets' acks, coop_four.cpp; 0 for a console not in the session). */
extern "C" u8 Coop_NsAckOf(int aid) {
    int k;
    for (k = 0; k < sNs.nm; k++)
        if (sNs.m[k].aid == aid)
            return (u8)sNs.m[k].last;
    return 0;
}
/* Take whatever new frames a member's latest packet holds. */
static CoopLs sRxSnap;
static CoopLs4X sRxSnapX;
static void Coop_WxCmd4(int aid, const CoopLs4X *x);
static void Coop_NsMergeMem(CoopNsMem *pm) {
    const CoopLs *p = &sRxSnap;
    int k;
    {   /* one packet whole: the wireless IRQ overwrites the receive block,
           and fields of two packets mixed could put an input on a wrong frame */
        OSIntrMode e = OS_DisableInterrupts();
        Coop_Cpy(Coop_NsRxOf(pm), &sRxSnap, sizeof(CoopLs));
        if (sFour)
            Coop_Cpy(Coop_Rx4X(pm->aid), &sRxSnapX, sizeof(CoopLs4X));
        OS_RestoreInterrupts(e);
    }
    if (p->magic != 'L')
        return;
    if (p->epoch != sNs.epoch || p->sess != Coop_SessOn()) {
        if (sFour) {
            /* the 4-player mode: the others play on. Its last record says
               the frame it stopped at: every console runs its player up to
               there and lets it go after (Coop_NsDrop) */
            if (pm->endF < 0 && p->epoch == sNs.epoch && p->sess == (u8)(sNsGen << 3) && pm->seen) {
                for (k = 0; k < COOP_LS_N; k++) {
                    s32 f = Coop_Uf(p->last) - (COOP_LS_N - 1) + k;
                    if (f == pm->last + 1) {
                        pm->in[f & 31] = p->in[k];
                        pm->last = f;
                    }
                }
                if (pm->last >= Coop_Uf(p->last)) {
                    pm->endF = Coop_Uf(p->last);
                    pm->gone = 1;
                    Coop_Log(160, sNs.F, pm->aid, pm->endF);
                } else if (!pm->lost) {
                    pm->lost = 1; /* (frames of it missing: no common end) */
                    Coop_Log(161, sNs.F, pm->aid, pm->last);
                }
            } else if (pm->endF < 0 && pm->seen && !pm->lost && (p->epoch != sNs.epoch || COOP_GEN(p->sess) != sNsGen)) {
                pm->lost = 1; /* elsewhere already, its end never seen */
                Coop_Log(161, sNs.F, pm->aid, -1);
            }
            return;
        }
        if (pm->seen)
            pm->gone = 1; /* it was here and left: stop now, no waiting */
        return;
    }
    if (!pm->seen && (u16)p->last > 60 && sNs.F < 30) {
        pm->gone = 1;     /* it runs this level since long: its world is not ours */
        pm->lost = 1;
    }
    pm->seen = 1;
    pm->paused = p->sess == 2;
    if (Coop_Uf(p->own.f) < COOP_NS_VF && (p->sx != 0 || p->sz != 0)) { /* later: its speeds */
        pm->sx = p->sx; pm->sy = p->sy; pm->sz = p->sz; pm->sry = p->sry; pm->sch = p->sch;
        pm->egg = p->own.pad; /* its egg at the start (Coop_NsPublish) */
        pm->started = 1;
    }
    if (Coop_Uf(p->own.f) > Coop_Uf(pm->rx.f))
        pm->rx = p->own;
    if (Coop_Uf(p->own.f) >= 0) {
        pm->rxr[p->own.f & 15] = p->own;
        if (Coop_Uf(p->own.f) >= COOP_NS_VF) {
            CoopNsV *v = &pm->rxv[p->own.f & 15];
            v->f = p->own.f;
            v->h = p->sx;
            v->y = p->sy;
            v->xz = p->sz;
            v->tm = (u16)p->sry;
            v->step = p->sch;
        }
        pm->rng[p->own.f & 15] = p->rng;
        pm->rngF[p->own.f & 15] = p->own.f;
    }
    {   /* what it holds of ours (within a few frames of F) */
        s32 a = sNs.F + (s8)(u8)(p->ack - (u8)sNs.F);
        if (a > pm->ack) {
#if COOP_STATS
            if (pm->ack >= COOP_LS_MEET && a <= sLsW && sLsW - a < 48) {
                /* (4-player mode: the packet that moved its ack on, not the newest one, a resend) */
                u32 rt = (sFour ? Coop_AckTick(pm->aid) : sRxTick[pm->aid & (COOP_MAX_PLAYERS - 1)]) - sLsT[a & 63];
                if (rt < 523656u) { /* (under a second: a real one) */
                    sPgSum += rt;
                    sPgN++;
                }
            }
#endif
            pm->ack = a;
        }
    }
    for (k = 0; k < COOP_LS_N; k++) {
        s32 f = Coop_Uf(p->last) - (COOP_LS_N - 1) + k;
        if (f == pm->last + 1) {
            pm->in[f & 31] = p->in[k];
            pm->last = f;
        }
    }
    if (sFour)
        Coop_WxCmd4(pm->aid, &sRxSnapX); /* (the world's source: its apply counts, as its inputs) */
    if (Coop_Uf(p->hashFrame) >= 0) {
        s32 hf = Coop_Uf(p->hashFrame);
        int i = (hf / 30) & 7;
        if (sFour)
            Coop_HmPut(hf, pm->aid, p->hash);
        if (sNs.hashF[i] == hf && sNs.hash[i] != p->hash && !Coop_WxBusy() && hf > sWxEndF + 30) {
            /* (a fingerprint taken while the transfer still applied, on either console, is no desync: ours here, theirs is not sent) */
            int parts = Coop_SpParts(sNs.hash[i] ^ p->hash);
            sNs.hashF[i] = -1; /* once */
            if (sNs.desync < 255)
                sNs.desync++;
            /* the first: every object on both consoles at frame hf + 60 (log
               140-144, tools/coopdump.py); the first lines say what differs
               (parts: 1 random state, 2 level objects, 4 spawned ones) */
            if (sNs.desync == 1)
                Coop_SpDumpArm(sNs.F, hf, parts);
            if (sNs.desync <= 3)
                Coop_Log(20, hf, parts, sNs.desync);
            if (!sFour || Coop_IsHost()) {
                sRepWant = 1; /* (Coop_NsCapture: our next record asks for a repair) */
                sRepT = (u8)(Coop_IsHost() ? pm->aid : Coop_GetLocalAid());
                sRepHf = hf;
            }
        }
    }
}
/* (a merge again with no packet since, at the same frame and epoch, takes
   nothing new: the second of each frame, after the publish, mostly. sRxN is
   read before the copies; Coop_NsRxTouch marks the receive records written
   elsewhere, the clears mark ours) */
static volatile u32 sRxN; /* packets the interrupt took: the lockstep hold halts till one comes */
static u32 sNsMrgRx;
static s32 sNsMrgF;
static u8 sNsMrgEp, sNsMrgSe;
extern "C" void Coop_NsRxTouch(void) { sNsMrgAll = 1; }
static void Coop_NsMerge(void) {
    int k;
    u32 n = sRxN;
    if (n == sNsMrgRx && !sNsMrgAll && sNsMrgF == sNs.F && sNsMrgEp == (u8)sNs.epoch && sNsMrgSe == Coop_SessOn())
        return;
    sNsMrgRx = n;
    sNsMrgF = sNs.F;
    sNsMrgEp = (u8)sNs.epoch;
    sNsMrgSe = Coop_SessOn();
    sNsMrgAll = 0;
    for (k = 0; k < sNs.nm; k++)
        Coop_NsMergeMem(&sNs.m[k]);
}

static s32 sWxPubLast; /* the last frame of the inputs the packet carries (Coop_WxPublish) */
extern "C" u8 Coop_StarsOut(s32 F); /* (coop_door.cpp) */
static void Coop_NsPublish(void) {
    CoopLs *o = (CoopLs *)(void *)Coop_TxEnemies();
    s32 last = sLsW; /* (F + delay, or one less on a frame whose sample waits for its hold's end) */
    int k;
    /* the inputs from the first one the peer lacks: a few lost packets
       (a console held up by a load) cannot leave a hole no packet fills */
    if (Coop_NsMinAck() + COOP_LS_N < last)
        last = Coop_NsMinAck() + COOP_LS_N;
    o->magic = 'L';
    o->epoch = sNs.epoch;
    o->sess = Coop_SessOn();
    o->last = (s16)last;
    sWxPubLast = last;
    if (Coop_Uf(sNs.me.f) >= COOP_NS_VF && sNs.mv.f == sNs.me.f) { /* spawned by now: our speeds, state timer and step */
        o->sx = sNs.mv.h; o->sy = sNs.mv.y; o->sz = sNs.mv.xz;
        o->sry = (s16)sNs.mv.tm; o->sch = sNs.mv.step;
    } else {
        o->sx = sNs.sx; o->sy = sNs.sy; o->sz = sNs.sz;
        o->sry = sNs.sry; o->sch = sNs.sch;
    }
    o->hash = sNs.hashOut;
    o->hashFrame = (s16)sNs.hashOutF;
    o->own = sNs.me;
    /* the spare byte: our egg at the start, with the start state; then our
       star count (a door's, Coop_DoorStars) */
    o->own.pad = Coop_Uf(sNs.me.f) < COOP_NS_VF ? sNs.segg : Coop_StarsOut(sNs.F);
    o->rng = (u8)sNs.rngMine[sNs.me.f & 15];
    o->ack = (u8)sNs.m[0].last; /* (one member: its inputs held; several: one ack each, the link's) */
    for (k = 0; k < COOP_LS_N; k++) {
        s32 f = last - (COOP_LS_N - 1) + k;
        if (f >= 0)
            o->in[k] = sNs.loc[f & 31];
        else
            MI_CpuClear8(&o->in[k], sizeof(CoopLsIn));
    }
}

/* Player state, both ways. Each console runs only its own player; the other
   is a puppet of the state its owner sends every frame (position, angle,
   animation and its frame, state). The puppet's console sends back a
   checksum of what it actually showed for that frame, the owner compares it
   with its own: a mismatch (COOP 35) is a desync of the puppet. */
#include "engine/model/model_animated.h"
#include "engine/model/model_dual_anim.h"
static void Coop_NsTake(CoopLsOwn *o, daPly_c *p, s32 f) {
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
#if COOP_FIX_INVTIMER
    o->mouth |= (u16)((p->m_invincible_timer > 63 ? 63 : p->m_invincible_timer) << 9);
#endif
    o->area = p->m_area_id;
    o->pad = 0;
}
extern daPly_c::MachineState st_talk; /* st_talk */
/* In a talk the state timer means nothing: the field carries the head's
   pitch toward the one talked to (st_talk's turn_toward_state_target, mode 3),
   0x4000 | pitch >> 8, which only the talker's console computes (its
   target, its box): the other shows it on the held copy. Bits 8-13, and
   the step's bits 4-7, name the one talked to (coop_talk.cpp, Coop_TkId). */
static int Coop_NsTalkSt(u32 st) { return st == (u32)&st_talk; }
extern "C" u32 Coop_TkId(const daPly_c *p);
extern "C" int Coop_TkMeet(daPly_c *c, u32 st);
extern "C" void Coop_TkKoopaFree(void);
extern "C" void Coop_TkStep(daPly_c *q, u32 st, u8 step, u8 base);
static void Coop_NsTakeV(CoopNsV *v, daPly_c *p, s32 f) {
    dExtAnm2Model_c *body = p->m_models.m_body_models[p->get_body_model_id(p->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    u32 tm = p->m_state_timer > S16_MAX ? S16_MAX : p->m_state_timer;
    u32 tk = Coop_NsTalkSt((u32)p->m_state) ? Coop_TkId(p) : 0;
    v->f = (s16)f;
    v->h = p->m_horz_speed;
    v->y = p->m_speed.y;
    v->xz = (s32)(((u32)(u16)(s16)(p->m_speed.x >> 8) << 16) | (u16)(s16)(p->m_speed.z >> 8));
    /* where its state is: the sleep's stage and the time to the next one */
    if (Coop_NsTalkSt((u32)p->m_state))
        tm = 0x4000u | (tk & 0x3f) << 8 | (p->m_head_rot_mode == 3 ? (u8)(p->m_head_rot[0] >> 8) : 0);
    v->tm = (u16)(tm | (body != 0 && (body->num_frames_and_flags & ANIM_FLAG_MASK) ? 32768u : 0));
    v->step = (u8)(p->m_state_step | (tk >> 6) << 4); /* (a talk's steps: 0-8) */
}
static s32 Coop_NsVx(s32 xz) { return (s32)(s16)(u16)((u32)xz >> 16) * 256; }
static s32 Coop_NsVz(s32 xz) { return (s32)(s16)(u16)xz * 256; }
static s32 Coop_NsAbs(s32 v) { return v < 0 ? -v : v; }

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
#if COOP_MEET_ST
static int Coop_NsMeetTruths(void) {
    int k;
    for (k = 0; k < sNs.nm; k++) {
        const CoopNsMem *pm = &sNs.m[k];
        if (pm->started && Coop_Uf(pm->rxr[(COOP_LS_MEET - 1) & 15].f) != COOP_LS_MEET - 1)
            return 0;
    }
    return 1;
}
#endif
static int Coop_NsFreeState(u32 st) {
    return st == (u32)&st_walk || st == (u32)&daPly_c::s_state_wait ||
           st == (u32)&st_fall || st == (u32)&st_swim ||
           st == (u32)&st_crouch || st == (u32)&st_crawl;
}
/* The owner's step in a state whose step (m_state_step) is only where its
   animation is: the wait's idles and sleep stages, a crouch's, a crawl's,
   a ledge hang's. Sent from COOP_NS_VF; before, read off the animation
   (the wait's: Coop_AnimAdopt). -1: no such state, or not known. */
static int Coop_NsStepOf(u32 st, const CoopNsV *tv, int sp, u32 anim) {
    if (st != (u32)&daPly_c::s_state_wait && st != (u32)&st_crouch &&
        st != (u32)&st_crawl && st != (u32)&st_ledge_hang)
        return -1;
    if (sp)
        return tv->step;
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
static void Coop_NsStepIn(daPly_c *q, int step) {
    q->m_state_step = (u8)step;
    if (q->m_state == &daPly_c::s_state_wait) {
        q->m_sleep_stage = step == 3 ? 1 : step == 4 ? 2 : 0;
        if (step == 4)
            q->m_state_arg = 1;
    }
}
/* an animation's frame (20.12) where Advance keeps it: round a loop, held
   at the ends of one that plays once */
static fx32 Coop_NsFrameIn(const dExtAnm2Model_c *b, fx32 fr) {
    s32 len = (s32)(b->num_frames_and_flags & ANIM_FRAME_COUNT_MASK);
    if (len <= 0)
        return fr;
    if ((b->num_frames_and_flags & ANIM_FLAG_MASK) == 0) {
        fr %= len;
        return fr < 0 ? fr + len : fr;
    }
    return fr < 0 ? 0 : fr >= len ? len - 1 : fr;
}
/* the animation taken plays once or loops as the owner's (bit 15 of tm):
   set_anim's flags are its state's, a loop by default here */
static void Coop_NsOnce(daPly_c *q, u32 tm) {
    dExtAnm2Model_c *b = q->m_models.m_body_models[q->get_body_model_id(q->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    if (b != 0 && ((b->num_frames_and_flags & ANIM_FLAG_MASK) != 0) != ((tm >> 15) & 1))
        b->num_frames_and_flags = (b->num_frames_and_flags & ANIM_FRAME_COUNT_MASK) | (tm & 0x8000 ? (u32)ANIM_PLAY_ONCE : 0);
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
static u16 sCrW[8]; /* corrections by cause (log 182) */
static int Coop_CrC(int i) { return sCrW[i] > 999 ? 999 : sCrW[i]; }
#endif
void Coop_AnimAdopt(daPly_c *q, u32 st, u16 anim, u16 afr, s32 lag); /* coop_head.cpp */
void Coop_HeadHeld(daPly_c *p, u32 st, u16 aid, u16 afr, s32 lag);
extern "C" int Coop_TkTruth(daPly_c *q, u32 st, u16 tm, u8 step, s32 tf, u8 base); /* coop_talk.cpp */
static void Coop_NsFix(CoopNsMem *pm, s32 F, const CoopLsOwn *t, s32 tf) {
    daPly_c *q = g_players[pm->slot];
    CoopLsOwn *h = &pm->hist[t->f & 15];
    const CoopNsV *tv = &pm->rxv[t->f & 15];
    CoopNsV *hv = &pm->hv[t->f & 15];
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
    step = Coop_NsStepOf(t->st, tv, sp, t->anim);
    meet = tf < COOP_LS_MEET + COOP_NS_MEETW;
    if (t->st != h->st && (pm->stBad++ & 31) == 0)
        Coop_Log(37, t->f, (int)(t->st & U16_MAX), (int)(h->st & U16_MAX)); /* states differ */
    healed = 0;
    if (t->st != h->st && (u32)q->m_state == h->st && Coop_NsFreeState(t->st) && q->m_eating_player == 0) {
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
        q->change_state(*(daPly_c::MachineState *)t->st);
        g_active_player_slot = slot;
        if ((u32)q->m_state == t->st) {
            healed = 1;
            /* the owner entered it at t->f, ours only now: its timer (the
               wait's 900 frames to the yawn) as far along as the owner's
               (the owner's own from COOP_NS_VF, below) */
            if (lag > 0 && q->m_state_timer > (u32)lag)
                q->m_state_timer = (u16)(q->m_state_timer - lag);
            if ((sNs.healN++ & 15) == 0)
                Coop_Log(44, t->f, (int)(t->st & U16_MAX), (int)(h->st & U16_MAX));
        }
    }
    /* the owner began a talk ours did not: ours begins it too, with the
       same NPC (its box's count from the record at f: coop_talk.cpp) */
    if (sp && Coop_TkTruth(q, t->st, tv->tm, tv->step, tf, (u8)(pm->in[tf & 31].pad & 0x3f)))
        healed = 1;
    if (sp)
        Coop_TkStep(q, t->st, tv->step, (u8)(pm->in[tf & 31].pad & 0x3f)); /* (Bowser's box, a newcomer's copy) */
    hold = t->st != h->st && !healed && (u32)q->m_state != t->st && q->m_eating_player == 0;
    /* the same state at a step ours cannot take (its spawn's level entrance
       against the owner's), right after the meeting or while still held:
       held too, till they meet (Coop_NsStepOf's steps are taken instead) */
    if (!hold && !healed && sp && t->st == h->st && (u32)q->m_state == t->st && tv->step != hv->step &&
        step < 0 && !Coop_NsFreeState(t->st) && !Coop_NsTalkSt(t->st) && (meet || pm->stDiff >= 2) &&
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
#if COOP_FIX_INVTIMER
    /* its invincibility after a hit, as its owner's (a newcomer's copy came with none) */
    di = COOP_NS_INV(t->mouth) != COOP_NS_INV(h->mouth);
#endif
    dh = dvx = dvy = dvz = 0;
    if (sp) {
        dh = tv->h - hv->h;
        dvy = tv->y - hv->y;
        dvx = Coop_NsVx(tv->xz) - Coop_NsVx(hv->xz);
        dvz = Coop_NsVz(tv->xz) - Coop_NsVz(hv->xz);
    }
    if (t->area != h->area) {
        /* its room as its owner has it (a room trigger moves only the
           local player); same m_prev_area_id, so the mouth is not emptied */
        if ((sNs.areaN++ & 15) == 0)
            Coop_Log(45, t->f, t->area, h->area);
        q->m_area_id = t->area;
        q->m_prev_area_id = (u16)(s16)t->area;
    }
    if (dm != 0) {
        s32 m = (s32)q->m_mouth_hold_timer + dm;
        q->m_mouth_hold_timer = (u16)(m < 0 ? 0 : m);
        if ((sNs.mouthN++ & 15) == 0)
            Coop_Log(46, t->f, t->mouth & COOP_NS_MM, h->mouth & COOP_NS_MM);
    }
#if COOP_FIX_INVTIMER
    if (di) { /* (as far along as the owner's now: it counts down every frame, to 0) */
        s32 iv = COOP_NS_INV(t->mouth) - lag;
        q->m_invincible_timer = (u16)(iv < 0 ? 0 : iv);
        for (g = tf + 1; g < F; g++) {
            h = &pm->hist[g & 15];
            if (h->f == (s16)g) {
                s32 v = COOP_NS_INV(t->mouth) - (g - tf);
                h->mouth = (u16)((h->mouth & ~(0x3fu << 9)) | (u32)(v < 0 ? 0 : v) << 9);
            }
        }
        h = &pm->hist[t->f & 15];
        if ((sNs.mouthN++ & 15) == 0)
            Coop_Log(276, t->f, COOP_NS_INV(t->mouth), q->m_invincible_timer);
    }
#endif
    if (t->anim != h->anim && !hold && (sNs.animN++ & 15) == 0)
        Coop_Log(48, t->f, t->anim, h->anim); /* DESYNC: an animation the owner plays and our run does not */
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
            static u8 sCrT;
            sCrW[0]++;
            if ((sCrT++ & 3) == 0) { /* 221/222 (1 in 4) which copy, by how much (fx>>6), state */
                Coop_Log(221, t->f * 10 + pm->slot, dx >> 6, dz >> 6);
                Coop_Log(222, t->f * 10 + pm->slot, dy >> 6, da | (int)(hold ? 1 << 20 : 0) | (int)(t->st != h->st ? 1 << 21 : 0));
            }
        }
        if (dh | dvx | dvy | dvz) sCrW[1]++;
        if (dfr) sCrW[2]++;
        if (sp && ((tv->tm ^ hv->tm) & S16_MAX)) sCrW[3]++;
        if (step >= 0 && step != hv->step) sCrW[4]++;
        if (t->anim != h->anim || t->area != h->area || dm) sCrW[5]++;
        if (healed || hold) sCrW[6]++;
        if (adopt) sCrW[7]++;
    }
#endif
    if (adopt) /* (healed: the one its Init set is not the owner's either) */
        Coop_AnimAdopt(q, t->st, t->anim, t->afr, lag); /* at the owner's frame now (coop_head.cpp) */
    aligned = 0;
    if (!hold && (u32)q->m_state == t->st && (healed || t->st == h->st)) {
        /* the same state: its step and its timer the owner's, as far along
           as the owner's is now (unless ours moved on since f: that one's
           own, the next truth's) */
        if (step >= 0 && q->m_state_step != step && (healed || adopt || q->m_state_step == hv->step)) {
            Coop_NsStepIn(q, step);
            aligned = 1;
        }
        if (sp && (tv->tm & S16_MAX) != S16_MAX && !Coop_NsTalkSt(t->st)) {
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
        if (sp && Coop_NsTalkSt(t->st) && (tv->tm & 0x4000) && ((tv->tm ^ hv->tm) & U8_MAX) &&
            (tv->step & 15) >= 2 && q->m_state_step >= 2 && (u8)(q->m_head_rot[0] >> 8) != (u8)tv->tm) {
            /* both talking: the head's pitch its owner's (the box, the target are its console's).
               Both turned (past step 1: a talk begun late here turns later); one already
               there keeps its low bits (the talk's end eases it back: as many frames) */
            q->m_head_rot[0] = (s16)((s8)(u8)tv->tm << 8);
            q->m_head_rot_mode = 3;
        }
        if (sp && adopt)
            Coop_NsOnce(q, tv->tm);
        if (aligned && (sNs.alignN++ & 15) == 0) /* 31 f state step*100000+timer (ours now) */
            Coop_Log(31, t->f, (int)(t->st & U16_MAX), (int)q->m_state_step * 100000 + q->m_state_timer);
    }
    if (hold) {
        /* our run's own motion since f is not the owner's: the player goes
           where the truth is, carried on by its last step, at its speeds */
        const CoopLsOwn *p = &pm->rxr[(t->f - 1) & 15];
        s32 vx = 0, vy = 0, vz = 0, n = F - 1 - tf;
        if (p->f == (s16)(t->f - 1)) {
            vx = t->x - p->x; vy = t->y - p->y; vz = t->z - p->z;
            if (Coop_NsAbs(vx) + Coop_NsAbs(vy) + Coop_NsAbs(vz) > (128 << 12))
                vx = vy = vz = 0; /* a warp, not a step */
        }
        dx = t->x + vx * n - q->m_pos.x; dz = t->z + vz * n - q->m_pos.z; /* (log) */
        q->m_pos.x = t->x + vx * n; q->m_pos.y = t->y + vy * n; q->m_pos.z = t->z + vz * n;
        q->m_prev_pos.x = q->m_pos.x - vx; q->m_prev_pos.y = q->m_pos.y - vy; q->m_prev_pos.z = q->m_pos.z - vz;
        q->m_angle.y = q->m_prev_angle.y = t->ry;
        q->m_is_airborne = (u8)(t->mouth >> 15); /* (its owner's: the objects here read it as there) */
        if (sp) {
            q->m_horz_speed = tv->h;
            q->m_speed.x = Coop_NsVx(tv->xz); q->m_speed.y = tv->y; q->m_speed.z = Coop_NsVz(tv->xz);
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
        if ((sNs.holdN++ & 31) == 0)
            Coop_Log(50, t->f, (Coop_NsAbs(dx) + Coop_NsAbs(dz)) >> 12, (int)(t->st & U16_MAX));
        return;
    }
    q->m_pos.x += dx; q->m_pos.y += dy; q->m_pos.z += dz;
    q->m_prev_pos.x += dx; q->m_prev_pos.y += dy; q->m_prev_pos.z += dz;
    q->m_angle.y += da; q->m_prev_angle.y += da;
    if (dfr != 0) /* (dfr: no animation taken) */
        body->curr_frame = Coop_NsFrameIn(body, body->curr_frame + (fx32)(dfr << 8));
    if (healed && sp) { /* a new state: its speeds as the owner's had them */
        q->m_horz_speed = tv->h;
        q->m_speed.x = Coop_NsVx(tv->xz); q->m_speed.y = tv->y; q->m_speed.z = Coop_NsVz(tv->xz);
    } else {
        q->m_horz_speed += dh;
        q->m_speed.x += dvx; q->m_speed.y += dvy; q->m_speed.z += dvz;
    }
    for (g = tf + 1; g < F; g++) {
        CoopNsV *v = &pm->hv[g & 15];
        h = &pm->hist[g & 15];
        if (h->f == (s16)g) {
            h->x += dx; h->y += dy; h->z += dz; h->ry += da;
            if (h->anim == t->anim)
                h->afr = (u16)(alen > 0 ? ((s32)h->afr + dfr + alen) % alen : (s32)h->afr + dfr);
            else /* the animation taken: where Coop_AnimAdopt put it (its frame at f, a frame a frame on) */
                h->afr = (u16)(t->afr + (g - tf) * 16);
            h->anim = t->anim;
            if (healed)
                h->st = t->st;
            h->mouth = (u16)((h->mouth & ~COOP_NS_MM) | ((h->mouth + dm) & COOP_NS_MM));
            h->area = t->area;
        }
        if (v->f == (s16)g) { /* (x, z: >> 8 both sides, the difference stays exact) */
            v->h += dh; v->y += dvy;
            v->xz = (s32)(((u32)(u16)(s16)((Coop_NsVx(v->xz) + dvx) >> 8) << 16) |
                          (u16)(s16)((Coop_NsVz(v->xz) + dvz) >> 8));
            if (aligned & 1)
                v->step = (u8)step;
            if (aligned & 2) {
                s32 tm = (s32)(tv->tm & S16_MAX) - (g - tf);
                v->tm = (u16)((v->tm & 0x8000) | (tm < 0 ? 0 : tm));
            }
        }
    }
    if ((pm->corrN & 31) == 1)
        Coop_Log(32, t->f, (Coop_NsAbs(dx) + Coop_NsAbs(dz)) >> 12, da);
}
/* Every frame our run has reached and its truth is here, oldest first. */
static void Coop_NsCorrectMem(CoopNsMem *pm, s32 F) {
    s32 g;
    if (g_players[pm->slot] == 0)
        return;
    for (g = pm->rxDone + 1; g < F; g++) {
        const CoopLsOwn *t = &pm->rxr[g & 15];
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
        if (g > COOP_LS_MEET && pm->rngF[g & 15] == (s16)g && pm->rng[g & 15] != sNs.rngMine[g & 15]) {
            /* (before the meeting each drew alone: not a desync) */
            /* DESYNC: the two worlds drew differently from the random state
               (49: the first frame it happened, then every 64th frame) */
            if (sNs.rngBadF < 0) {
                sNs.rngBadF = g;
                Coop_Log(49, g, sNs.rngMine[g & 15], pm->rng[g & 15]);
            } else if ((sNs.rngBadN & 63) == 0) {
                Coop_Log(47, g, sNs.rngMine[g & 15], pm->rng[g & 15]);
            }
            sNs.rngBadN++;
        }
        Coop_NsFix(pm, F, t, g);
        pm->rxDone = g;
    }
}
static void Coop_NsCorrect(s32 F) {
    int k;
    for (k = 0; k < sNs.nm; k++)
        Coop_NsCorrectMem(&sNs.m[k], F);
}

/* The session ends (the other left, never came, or this console leaves the
   level): the next packets say so at once, so the other stops waiting too.
   From here the other player is a puppet of its sent state (Coop_PuppetBehavior). */
static void Coop_DoorsDrop(void);
/* A held copy (Coop_PuppetBehavior: it runs none of its own code) shows the
   objects its owner's state and step while the stage runs, as they are on
   the owner's console (Bowser's intro talk asks the player's state: a
   stale one said yes here only). Ours goes back before the link step reads
   it (its history, the next truth's check). */
static void Coop_PupOut(void) {
    int k;
    for (k = 0; k < sNs.nm; k++) {
        CoopNsMem *pm = &sNs.m[k];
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
static void Coop_PupIn(void) {
    int k;
    for (k = 0; k < sNs.nm; k++) {
        CoopNsMem *pm = &sNs.m[k];
        daPly_c *q = g_players[pm->slot];
        const CoopNsV *v = &pm->rxv[pm->rx.f & 15];
        if (q == 0 || pm->pupOn || !pm->started || pm->stDiff < 2 || sNs.F <= COOP_LS_MEET || Coop_Uf(pm->rx.f) < 0 || pm->rx.st == 0)
            continue;
        pm->pupOn = 1;
        pm->pupSt = (u32)q->m_state;
        pm->pupStep = q->m_state_step;
        q->m_state = (daPly_c::MachineState *)pm->rx.st;
        if (v->f == pm->rx.f)
            q->m_state_step = (u8)(v->step & 15);
    }
}
extern "C" int Coop_Dropped4(u8 sess, u8 epoch); /* coop_four.cpp */
/* A player leaves the level we stay in (a star, a death, an exit, a door to
   another level): what it collected here stays collected (the coins, red
   coins and silver stars are gone from the world on every console), so its
   counters come to ours instead of going with it. Without this, the red coin
   or silver star star could no longer appear (issue #16, #15) and the coin
   count dropped. Not when we are the one leaving (our next level counts anew). */
extern s8 g_next_sublevel;
static void Coop_FoldSlot(int slot) {
    if (slot <= 0 || slot >= COOP_MAX_PLAYERS || g_next_sublevel >= 0)
        return;
    Coop_Log(259, slot, g_num_coins[slot], g_num_red_coins[slot] * 10 + g_num_stage_stars[slot]);
    g_num_coins[0] = (short)(g_num_coins[0] + g_num_coins[slot] > 255 ? 255 : g_num_coins[0] + g_num_coins[slot]);
    g_num_red_coins[0] = (s8)(g_num_red_coins[0] + g_num_red_coins[slot]);
    g_num_stage_stars[0] = (s8)(g_num_stage_stars[0] + g_num_stage_stars[slot]);
}
static void Coop_NsEnd(int why) {
    CoopLs *o = (CoopLs *)(void *)Coop_TxEnemies();
    Coop_LabTpClear();
    if (sNs.phase != 0)
        Coop_Log(22, sNs.F, sNs.m[0].last, why);
    sNs.phase = 0;
    Coop_HotRun();
    sNsPend = 0;
    Coop_WxClear();
    Coop_DoorsDrop(); /* a door mid-swing for the other player: closed */
    Coop_PupOut();
    o->sess = (u8)(sNsGen << 3); /* (4-player mode: our last frame is o->last, the others run us up to there) */
    /* alone from here: the other player is not shown (Coop_PuppetBehavior
       hides it) and its counters no longer add to ours */
    g_num_players = 1;
    {
        int i;
        for (i = 1; i < COOP_MAX_PLAYERS; i++) {
            if (g_players[i] != 0 || g_num_coins[i] != 0 || g_num_red_coins[i] != 0 || g_num_stage_stars[i] != 0)
                Coop_FoldSlot(i);
            g_num_coins[i] = 0;
            g_num_red_coins[i] = 0;
            g_num_stage_stars[i] = 0;
        }
    }
}

/* The link step while the lockstep runs: returns 1 when it handled it. */
void Coop_NativeOrder(daPly_c *local);
extern "C" void Coop_CnnFrame(const u8 *paused); /* (coop_cannon.cpp) */
extern "C" void Coop_CnnPre(dActor_c *a);
extern "C" void Coop_CnnDebugWarp(void);
static void Coop_NsSpawn(CoopNsMem *pm);
static void Coop_BlobStep(void);
static int Coop_BlobReady(void);
static void Coop_HpSpawn(int slot);
static void Coop_HpStep(s32 F);
static int Coop_MeetNow(void);
static void Coop_MeetSync(void);
static void Coop_MeetCool(void);
static int Coop_InCourse(void);
void Coop_SetPeerCharOf(int slot, int c);
int Coop_CurStar(void);
static void Coop_CapHookIn(void);
static void Coop_UidBase(void);
extern "C" u16 OS_GetTickLo(void);
extern "C" void OS_SpinWait(u32 cycles);
