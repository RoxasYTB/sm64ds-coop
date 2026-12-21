/* coop_native.cpp's part: a boss arena's fight waits for the players on their way (issue #12). Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- A boss arena's fight waits for the players on their way (issue #12) ----
   In the six boss arenas (Bowser's three, Goomboss, King Boo, Chief Chilly)
   the boss starts its fight with his intro talk (daPly_c::start_talk(b_ 1):
   the box, then the layer 3 music). From then on that console could meet no
   one (Coop_CanMeet: a box, a boss), so two players who went in half a second
   apart each fought their own boss. Now the intro waits (start_talk refused,
   the boss asks again each frame) while another player is on its way: in
   this arena with its boss not let go, on its way into it (its control part
   names the arena it goes to), or still in the level we came from (it may
   follow, COOP_BOSS_FOLLOW). At most COOP_BOSS_WAIT frames after we came.
   The meeting then forms before any boss moved, and the fight runs once, in
   the session, on every console. Alone that is our own choice; in a session
   it must be the same frame everywhere: each member's record asks it (bit
   0x4000 of the keys, never with the repair's 0x8000) while it wants it, or
   while its session is young or its world transfer runs, and the boss waits
   while any member's record of the frame asks (frames and records only).
   Once let go (sBossGo) it never waits again in this visit: a player who
   comes after the fight began plays its own fight, as before (no meeting
   in the middle of a fight: the boss's state, the camera's and the music's
   would have to be copied). Logs 270 (held: F, members' ask, why). */
#define COOP_BOSS_WAIT 300   /* frames after our arrival (10 s) */
#define COOP_BOSS_FOLLOW 240 /* ...for one still in the level we came from (8 s: the next one through the pipe) */
#define COOP_BOSS_SETTLE (COOP_WX_MF + 4) /* a session's first frames: asked anyway */
static int Coop_ArenaOf(int lv) {
    switch (lv) {
    case 36: return 1; /* Bowser in the Dark World's fight */
    case 38: return 2; /* ...the Fire Sea's */
    case 40: return 3; /* ...the Sky's */
    case 45: return 4; /* Goomboss */
    case 47: return 5; /* King Boo */
    case 49: return 6; /* Chief Chilly */
    }
    return 0;
}
static u32 Coop_BossCtl(void) { /* bits 28-30: the arena our level change goes to; 31: our arena's fight begun */
    int lv = Coop_MyLevel();
    u32 c = g_next_sublevel >= 0 ? (u32)Coop_ArenaOf(g_next_sublevel) : 0;
    if (lv != COOP_NO_LEVEL && Coop_ArenaOf(lv) && sBossBegun)
        c |= 8;
    return c;
}
static int Coop_BossWant(void) {
    const CoopRuntime *rt = COOP_RT;
    int lv = Coop_MyLevel(), ar = Coop_ArenaOf(lv), a, me = Coop_GetLocalAid() & (COOP_MAX_PLAYERS - 1);
    if (sBossGo || lv == COOP_NO_LEVEL || ar == 0 || sLvAge > COOP_BOSS_WAIT || rt == 0 || !Coop_Native())
        return 0;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopBlPeer *pb = &sBlP[a];
        if (a == me || !(rt->connectedMask & (1u << a)) || !pb->pCtl || (Coop_NativeRunning() && Coop_NsHasAid(a)))
            continue;
        if (pb->pLevel == (u8)lv && !pb->pBossGo)
            return 1; /* here, its fight not begun: we meet first */
        if (pb->pLevel == COOP_NO_LEVEL && pb->pNextA == ar)
            return 2; /* on its way in */
        if (pb->pLevel == sBossPrev && sBossPrev != COOP_NO_LEVEL && sLvAge < COOP_BOSS_FOLLOW)
            return 3; /* where we came from: it may follow */
    }
    return 0;
}
/* A fight begun in this arena, ours or another's there (no session with
   it: Coop_CanMeet): no meeting then. A newcomer to a session in the middle
   of a fight (the 4-player start over) had its own boss's intro open its box
   before the start over's frame, never began, the session broke (log 22
   why 2) with the others in their intro: the boss's state is not copied. */
static int Coop_BossFight(void) {
    const CoopRuntime *rt = COOP_RT;
    int lv = Coop_MyLevel(), a, me = Coop_GetLocalAid() & (COOP_MAX_PLAYERS - 1);
    if (lv == COOP_NO_LEVEL || !Coop_ArenaOf(lv))
        return 0;
    if (sBossBegun)
        return 1;
    for (a = 0; rt != 0 && a < COOP_MAX_PLAYERS; a++)
        if (a != me && (rt->connectedMask & (1u << a)) && sBlP[a].pCtl && sBlP[a].pLevel == (u8)lv && sBlP[a].pBossGo)
            return 1;
    return 0;
}
/* every frame, before the session's step (Coop_NsStep) */
static void Coop_BossStep(void) {
    int lv = Coop_MyLevel();
    if (sBossGo && lv != COOP_NO_LEVEL && Coop_ArenaOf(lv) && (g_msg_box_open || Coop_BossOn()))
        sBossBegun = 1; /* (King Boo's begins once a player comes near: let go long before) */
    sBossW = (u8)Coop_BossWant();
    if (lv != COOP_NO_LEVEL)
        sBossLast = (u8)lv;
    if (Coop_NativeRunning())
        return; /* (the session's frame decides: Coop_BossSess) */
    gCoopBossHold = (u8)(sBossW != 0);
    if (!sBossW && lv != COOP_NO_LEVEL && Coop_ArenaOf(lv) && !Coop_Entering() && !sBossGo) {
        sBossGo = 1;
        Coop_Log(270, -1, 0, sLvAge);
    }
}
/* the session's frame F: held while any member's record asks (the same on all) */
static int Coop_BossAsk(s32 F) { /* our record's ask, filed for frame F + delay */
    return Coop_ArenaOf(g_current_sublevel) && !sBossGo && (sBossW || F < COOP_BOSS_SETTLE || Coop_WxfNow());
}
static void Coop_BossSess(s32 F, int ask) {
    int h;
    if (!Coop_ArenaOf(g_current_sublevel)) {
        gCoopBossHold = 0;
        return;
    }
    h = F < COOP_LS_MEET ? !sBossGo : ask; /* (before the meeting each its own world, the transfer after) */
    if (h != gCoopBossHold || (h && (F & 31) == 0))
        Coop_Log(270, F, h * 10 + ask, sBossW * 10 + sBossGo);
    gCoopBossHold = (u8)h;
    if (!h && F >= COOP_LS_MEET)
        sBossGo = 1;
}

/* Objects gone over there go here: at once what it had made gone before we
   came (or it came), ~1-1.5 s late what goes later (a session runs the same
   kills on both consoles: only a real difference is left by then). */
static void Coop_ShareReset(void) {
    int a;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        CoopBlPeer *pb = &sBlP[a];
        pb->shFirst = 1;
        pb->shT = 0;
        MI_CpuClear8(pb->shPend, sizeof(pb->shPend));
        MI_CpuClear8(pb->shOld, sizeof(pb->shOld));
    }
}
static void Coop_GoneApply(int w, u32 bits) {
    u32 *row = Coop_GoneRow();
    int i;
    bits &= ~row[w];
    for (i = 0; bits != 0; i++, bits >>= 1) {
        dActor_c *a;
        int id = w * 32 + i;
        if (!(bits & 1))
            continue;
        row[w] |= 1u << i; /* not spawned again here */
        a = Coop_ObjById(id);
        Coop_Log(59, id, a != 0 ? a->actor_id_value : -1, sNs.phase);
        if (a != 0 && (a->actor_id_value == PROFILE_ONEUPKINOKO || a->actor_id_value == PROFILE_SCALEUP_KINOKO) && ((da1up_c *)a)->m_mushroom_type == 9 && !a->should_be_killed) {
            /* a mushroom spawner (its first update makes its three mushrooms
               and kills it): ran there, not yet here (out of this camera
               alone). It makes them here too, then goes; the kill's alone
               left them on the other console only (Tiny-Huge Island's 1-ups) */
            ((da1up_c *)a)->update_spawner();
            continue;
        }
        if (a != 0 && a->actor_id_value != PROFILE_PILE) /* a PILE's bit is "its coins given": it stays (Coop_ObjFill) */
            Coop_SyncKill(a);
    }
}
static void Coop_ShareStep(void) {
    int w;
    sByIdN = 0; /* a new Coop_ObjById batch */
    if (!Coop_BlobReady() || !Coop_SameStar() || Coop_MyLevel() == COOP_NO_LEVEL || Coop_Bl1()->pLevel != (u8)g_current_sublevel) {
        if (Coop_MyLevel() != COOP_NO_LEVEL && Coop_Bl1()->pCtl && Coop_Bl1()->pLevel != (u8)g_current_sublevel && Coop_Bl1()->pLevel != COOP_NO_LEVEL)
            Coop_Bl1()->shFirst = 1; /* it is elsewhere: when it comes, at once again */
        return;
    }
    Coop_ObjStep(Coop_Bl1()->shFirst); /* object states, the same way */
    if (Coop_Bl1()->shFirst) {
        Coop_Bl1()->shFirst = 0;
        Coop_Bl1()->shVer = Coop_Bl1()->haveVer;
        for (w = 0; w < 16; w++) {
            Coop_Bl1()->shPrev[w] = Coop_HaveWord(w);
            Coop_GoneApply(w, Coop_Bl1()->shPrev[w]);
        }
        return;
    }
    if (Coop_Bl1()->shVer != Coop_Bl1()->haveVer) { /* a new blob: what went over there since */
        Coop_Bl1()->shVer = Coop_Bl1()->haveVer;
        for (w = 0; w < 16; w++) {
            u32 v = Coop_HaveWord(w);
            Coop_Bl1()->shPend[w] |= v & ~Coop_Bl1()->shPrev[w];
            Coop_Bl1()->shPrev[w] = v;
        }
    }
    if (++Coop_Bl1()->shT >= 45) {
        Coop_Bl1()->shT = 0;
        for (w = 0; w < 16; w++) {
            if (Coop_Bl1()->shOld[w])
                Coop_GoneApply(w, Coop_Bl1()->shOld[w] & Coop_Bl1()->shPrev[w]);
            Coop_Bl1()->shOld[w] = Coop_Bl1()->shPend[w];
            Coop_Bl1()->shPend[w] = 0;
        }
    }
}

/* A control part or a blob part of another console's (its record's echoH). */
static void Coop_BlobRx(CoopBlPeer *pb, const CoopLs *p) {
    u32 g;
    int idx;
    if (pb->ctlAge < 255)
        pb->ctlAge++;
    if (pb == Coop_Bl1())
        Coop_BlobTake(); /* (the 2-player mode's whole blobs) */
    if (p->magic != 'L')
        return;
    g = p->echoH;
    idx = (int)((g >> 3) & 31);
    if (idx == 31) {
        Coop_BlobCtlIn(pb, g);
    } else if (idx < COOP_BLOB_PARTS && (g & 7) != 0) {
        u8 *d = &pb->rx[idx * 3];
        if ((g & 7) != pb->rxVer) {
            pb->rxVer = (u8)(g & 7);
            pb->rxHave = 0;
        }
        d[0] = (u8)(g >> 8);
        d[1] = (u8)(g >> 16);
        d[2] = (u8)(g >> 24);
        pb->rxHave |= 1u << idx;
        if (pb->rxHave == (1u << COOP_BLOB_PARTS) - 1) {
            Coop_Cpy(pb->rx, pb->have, sizeof(pb->have));
            pb->haveVer = pb->rxVer;
            pb->haveOk = 1;
            pb->rxHave = 0;
        }
    }
}
extern "C" void Coop_FlagsStep(void); /* mods/extra/coop_flags.cpp */
static void Coop_BlobStep(void) {
    CoopLs *o;
    const CoopLs *p;
    u32 g;
    int idx;
    if (!Coop_Native())
        return;
    if (!Coop_NativeRunning())
        sFour = (u8)(Coop_Four() != 0); /* (a session keeps the mode it began in) */
    Coop_FlagsStep(); /* the save's trigger words, both ways in a session */
    /* Our exit is queued (a star, a death, a level door: the last frame's
       logic): the session ends here, not after the fade and the teardown
       (Coop_NsPreScene); this frame's packet says sess 0 and the other stops
       at once instead of holding for us. (Coop_NsStep's first call: no
       game logic runs in its hold, so its calls never find it new.) */
    if (g_next_sublevel >= 0 && Coop_NativeRunning()) {
        COOP_RNG_BACK();
        Coop_NsEnd(3);
    }
    o = (CoopLs *)(void *)Coop_TxEnemies();
    p = (const CoopLs *)(const void *)Coop_RxEnemies();
    {
        u8 b[COOP_BLOB_PARTS * 3];
        int i, diff = sBl.meVer == 0;
        Coop_BlobFill(b);
        for (i = 0; i < (int)sizeof(b) && !diff; i++)
            diff = b[i] != sBl.me[i];
        if (diff) {
            Coop_Cpy(b, sBl.me, sizeof(b));
            sBl.meVer = (u8)(sBl.meVer % 7 + 1);
        }
    }
    /* the whole of it for the bulk room (Coop_TxEcho / Coop_TxTail) */
    sBlTx.magic = 'B';
    sBlTx.ver = sBl.meVer;
    sBlTx.ctl = Coop_BlobCtl();
    Coop_Cpy(sBl.me, sBlTx.d, sizeof(sBlTx.d));
    sBlTx.sum = Coop_BlobSum(&sBlTx);
#if COOP_PERF
    Coop_RadioPf();
#endif
    /* one control part in 3: whatever rate the other receives at, both kinds come */
    if (++sBl.tick >= 3)
        sBl.tick = 0;
    if (sBl.tick == 0) {
        g = Coop_BlobCtl();
    } else {
        const u8 *d = &sBl.me[sBl.part * 3];
        g = sBl.meVer | (u32)sBl.part << 3 | ((u32)d[0] | (u32)d[1] << 8 | (u32)d[2] << 16) << 8;
        sBl.part = (u8)((sBl.part + 1) % COOP_BLOB_PARTS);
    }
    o->magic = 'L';
    o->echoH = g;
    if (sBl.cool)
        sBl.cool--;
    if (Coop_Four()) { /* every other console's, from its relayed record */
        int a;
        for (a = 0; a < COOP_MAX_PLAYERS; a++)
            if (a != Coop_GetLocalAid())
                Coop_BlobRx(&sBlP[a], Coop_Rx4Ls(a));
    } else {
        Coop_BlobRx(Coop_Bl1(), p);
        if (p->magic != 'L')
            return; /* (nothing of the other's yet) */
    }
    if (sFour) { /* (each console's blob in turn) */
        int a;
        for (a = 0; a < COOP_MAX_PLAYERS; a++)
            if (a != Coop_GetLocalAid()) {
                Coop_BlFor(a);
                Coop_ShareStep();
            }
        Coop_BlFor(-1);
    } else {
        Coop_ShareStep();
    }
    {   /* in a session the other's counters are its own console's: a coin
           only our world had (taken by our run of it) does not count for it */
        static u8 sCntVer;
        int k, nk = sFour ? sNs.nm : 1;
        for (k = 0; k < nk && Coop_NativeRunning() && sNs.F > COOP_LS_MEET; k++) {
            int slot = sFour ? sNs.m[k].slot : 1;
            u8 *cv = sFour ? &sBlP[sNs.m[k].aid & (COOP_MAX_PLAYERS - 1)].cntVer : &sCntVer;
            if (sFour)
                Coop_BlFor(sNs.m[k].aid);
            if (Coop_BlobReady() && *cv != Coop_Bl1()->haveVer) {
                *cv = Coop_Bl1()->haveVer;
                if (g_num_coins[slot] != (short)(Coop_Bl1()->have[1] | Coop_Bl1()->have[2] << 8) || g_num_red_coins[slot] != (s8)Coop_Bl1()->have[3])
                    Coop_Log(63, g_num_coins[slot], Coop_Bl1()->have[1] | Coop_Bl1()->have[2] << 8, g_num_red_coins[slot] * 10 + Coop_Bl1()->have[3]);
                Coop_PeerCounters(slot);
            }
        }
        Coop_BlFor(-1);
    }
}
/* Alone in a level the other is in too: start the session here, now. The
   guest begins first (the other free to meet); the host when it sees the
   guest waiting for it. Returns 1 when a session began. */
static int Coop_MeetNow4(void);
static int Coop_MeetNow(void) {
    const CoopLs *p = (const CoopLs *)(const void *)Coop_RxEnemies();
    int lv = Coop_MyLevel();
    if (Coop_Four())
        return Coop_MeetNow4();
#if COOP_DEBUG
    {   /* (debug) why no meeting yet, every 120 frames (238 bits ctlAge|pLevel<<8 sess|epoch<<8|magic<<16) */
        static u16 sMnT;
        if (Coop_Native() && lv != COOP_NO_LEVEL && g_players[0] != 0 && ++sMnT >= 120) {
            sMnT = 0;
            Coop_Log(238, Coop_CanMeet() | (Coop_Bl1()->pCtl != 0) << 1 | (Coop_Bl1()->pMeet != 0) << 2 | (Coop_PeerLinked() != 0) << 3 |
                              (Coop_InCourse() != 0) << 4 | (Coop_BlobReady() != 0) << 5 | (Coop_SameStar() != 0) << 6 | Coop_IsHost() << 7 | lv << 8,
                     Coop_Bl1()->ctlAge | Coop_Bl1()->pLevel << 8, p->sess | p->epoch << 8 | (p->magic == 'L') << 16);
#if COOP_LOG
            Coop_Log(239, Coop_CanMeetWhy(), sNs.nm, sNs.F);
#endif
        }
    }
#endif
    if (!Coop_CanMeet() || !Coop_Bl1()->pCtl || Coop_Bl1()->ctlAge > 12 || Coop_Bl1()->pLevel != (u8)lv || !Coop_Bl1()->pMeet || !Coop_PeerLinked())
        return 0;
    if (Coop_InCourse() && (!Coop_BlobReady() || !Coop_SameStar()))
        return 0; /* other stars, other objects: each alone (known first) */
    if (Coop_IsHost() && (p->magic != 'L' || p->sess != 1 || p->epoch != (u8)lv))
        return 0;
    Coop_NsReset();
    Coop_Log(53, lv, Coop_IsHost(), Coop_Bl1()->haveOk);
    return 1;
}
