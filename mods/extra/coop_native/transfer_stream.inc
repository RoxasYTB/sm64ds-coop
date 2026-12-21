/* coop_native.cpp's part: the world's transfer while the players play: its stream and chunks. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* the stream runs while the two play: the newcomer's once its fingerprints
   are taken, the first one's once it has them all */
static int Coop_WxLive(void) {
    return sWx.on && !sWx.done && sWxM != 0 && (sWx.role == 1 || sWx.role == 2) && sWx.tab != 0;
}
/* make the next chunks of our stream, kept as made (and, the first one's,
   until both have applied them) */
extern "C" int Coop_SpFill(u8 *out, int room, int first);
extern "C" int Coop_SpLeft(void);
#define COOP_WX_GEN 2 /* chunks made per call at most: what goes out (two a frame), not a window's worth
                         at once (a whole window freed by one ack: 30 % of a frame, L13 4P) */
static void Coop_WxGen(void) {
    int made = 0;
    while (!sWx.txFin && made < COOP_WX_GEN && (u16)(sWx.genN - sWx.txAck) < COOP_WX_WIN &&
           (sWx.role != 1 || (u16)(sWx.genN - sWx.nApp) < COOP_WX_WIN)) { /* (the first one keeps its raw copies till applied) */
        u16 c = sWx.cs[sWx.genN % COOP_WX_R], end;
        int len, r = sWx.genN % COOP_WX_R;
        if (sWx.role == 1) {
            if (!sWx.inDone)
                return; /* the fingerprints first: the numbers to send are known then */
            if (c == sWx.nChg && !sWx.spOut && !sWxLtDone &&
                (len = Coop_WxFillLate(COOP_WX_CH(r), COOP_WX_RW(r), &sWxM->rawl[r], &sWx.cut[r])) > 0) {
                end = c; /* (the late rocks: Coop_WxFillLate) */
            } else if (c == sWx.nChg && sWx.spOut && !Coop_SpLeft()) { /* the queue and the section are out: the end */
                sWx.txFin = 1;
                sWx.txTotal = sWx.genN;
                return;
            } else if (c == sWx.nChg) { /* the spawned actors' section: the same bytes applied on both */
                len = Coop_SpFill(COOP_WX_CH(r), sWxRoom, !sWx.spOut);
                sWx.spOut = 1;
                Coop_Cpy(COOP_WX_CH(r), COOP_WX_RW(r), (u32)len);
                sWxM->rawl[r] = (u16)len;
                sWx.cut[r] = 0;
                end = c;
            } else {
                len = Coop_WxFillData(c, COOP_WX_CH(r), COOP_WX_RW(r), &sWxM->rawl[r], &end, &sWx.cut[r]);
            }
        } else {
            if (c >= sWx.fpCur) {
                if (sWx.tab == 2) {
                    sWx.txFin = 1;
                    sWx.txTotal = sWx.genN;
                }
                return; /* (the rest is not fingerprinted yet) */
            }
            len = Coop_WxFillMan(c, COOP_WX_CH(r), &end);
        }
#if COOP_DEBUG
        if (sWx.role == 1)
            Coop_Log(210, sWx.genN, (int)c | (int)end << 16, sWx.cut[r] | len << 8);
#endif
        sWxM->clen[r] = (u16)len;
        sWx.cs[(sWx.genN + 1) % COOP_WX_R] = end;
        sWx.sentAt[r] = 65535;
        sWx.genN++;
        made++;
    }
}
/* the chunk to send now: a new one first, then the oldest not acknowledged for a while */
static int Coop_WxPick(void) {
    u16 k, n = (u16)(sWx.genN - sWx.txAck), i;
    for (i = 0; i < n; i++) {
        k = (u16)(sWx.txAck + i);
        if (!Coop_WxAcked(k) && sWx.sentAt[k % COOP_WX_R] == 65535)
            return k;
    }
    for (i = 0; i < n; i++) {
        k = (u16)(sWx.txAck + i);
        if (!Coop_WxAcked(k) && (u16)(sWx.sends - sWx.sentAt[k % COOP_WX_R]) >= COOP_WX_RESEND)
            return k;
    }
    return -1;
}
extern "C" int Coop_PaceBFate(void);
static void Coop_WxPublish(void) {
    u8 *em = Coop_WxOut();
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    CoopWx *o = &sWxTx;
    int k = -1, len = 0, i;
    if (em == 0 || (sFour && !sWxForB))
        return; /* (4-player mode: the parts go in the frame's second packet only) */
    if (sWxBk >= 0) { /* the last second packet: its chunk did not go after all, it goes first again */
        int st = Coop_PaceBFate();
        if (st != 1) {
            if (st == 3 && sWx.sentAt[sWxBk % COOP_WX_R] == sWxBAt)
                sWx.sentAt[sWxBk % COOP_WX_R] = 65535;
            sWxBk = -1;
        }
    }
    o->magic = sWx.on ? 'W' : 0;
    o->epoch = sNs.epoch;
    o->age = sWx.age;
    o->role = sWx.role;
    o->ack = sWx.rxNext;
    o->sack = (u16)(sWx.rxHeld >> 1);
    o->cmdLast = (s16)sWxPubLast; /* the apply counts ride along the inputs, frame by frame */
    for (i = 0; i < COOP_WX_NCMD; i++)
        o->cmd[i] = sWx.cmd[(sWxPubLast - (COOP_WX_NCMD - 1) + i) & 31];
    if (Coop_WxLive() && rt != 0 && (!rt->sendBusy || sWxForB)) { /* (a busy radio would not take it) */
        Coop_WxGen();
        k = Coop_WxPick();
        sWx.sends++; /* every packet: a lost last chunk goes again too */
    }
    o->flags = (u8)((sWx.txFin ? 1 : 0) | (sWxRep & 3) << 1);
    o->total = sWx.txTotal;
    if (k >= 0) {
        int r = k % COOP_WX_R;
        len = sWxM->clen[r];
        Coop_Cpy(COOP_WX_CH(r), o->data, (u32)len);
        sWx.sentAt[r] = sWx.sends;
    }
    o->seq = k >= 0 ? (u16)k : 65535;
    o->len = (u16)len;
    sWxBulk = len > COOP_WX_EM - COOP_WX_HDR;
    Coop_Cpy(o, em, COOP_WX_EM);
}
/* The frame's second packet (coop_pace.cpp sends it once the radio took the
   frame's, within its vblank): the next chunk, the rest (the lockstep
   record) as the frame's packet had it. Built while that one is on the
   radio. Its length, or 0: no new chunk (the frame's packet goes again). */
extern "C" int Coop_Wx4Pack(u8 *b, const u8 *w, int len);
extern "C" int Coop_Wx4Pending(void);
extern "C" int Coop_Wx4Append(u8 *b, int at, const u8 *w, int len);
#define COOP_WX4_PART 176 /* (coop_four.cpp: a part's head + data, COOP_C4 - 4) */
extern "C" int Coop_WxBuildB(u8 *b) {
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
    Coop_WxGapCheck();
    if (rt != 0 && rt->four) { /* our part (acks too: every member's), the host's with the others' */
        int mine = sFour && Coop_NativeRunning() && sWx.on && !sWx.done && sWx.role != 3 && sWxM != 0 &&
                   Coop_WxOut() != 0;
        if (!mine)
            return rt->isHost && Coop_Wx4Pending() ? Coop_Wx4Pack(b, 0, 0) : 0;
        sWxForB = 1;
        Coop_WxPublish();
        sWxForB = 0;
        sWxTx.flags = (u8)((sWxTx.flags & 7) | (sNsGen & 31) << 3);
        if (sWx.role == 4) { /* (no stream of its own: its acks of the newcomer's in total, cmdLast) */
            sWxTx.total = sWx.m_next;
            sWxTx.cmdLast = (s16)(sWx.m_held >> 1);
        }
        if (sWxTx.seq != 65535) {
            sWxBk = sWxTx.seq;
            sWxBAt = sWx.sentAt[sWxTx.seq % COOP_WX_R];
        }
        {
            int at = Coop_Wx4Pack(b, (const u8 *)&sWxTx, COOP_WX_HDR + sWxTx.len);
            /* the host: a second chunk of its stream when the packet has room
               (a source's world, a newcomer's fingerprints: twice as fast) */
            if (rt->isHost && at != 0 && sWxTx.seq != 65535 && (sWx.role == 1 || sWx.role == 2) &&
                at + 2 + COOP_WX4_PART <= COOP_P4) {
                sWxForB = 1;
                Coop_WxPublish();
                sWxForB = 0;
                sWxTx.flags = (u8)((sWxTx.flags & 7) | (sNsGen & 31) << 3);
                if (sWxTx.seq != 65535)
                    at = Coop_Wx4Append(b, at, (const u8 *)&sWxTx, COOP_WX_HDR + sWxTx.len);
            }
            return at;
        }
    }
    if (!Coop_WxLive() || rt == 0 || Coop_WxOut() == 0)
        return 0;
    sWxForB = 1;
    Coop_WxPublish();
    sWxForB = 0;
    if (sWxTx.seq == 65535)
        return 0;
    sWxBk = sWxTx.seq;
    sWxBAt = sWx.sentAt[sWxTx.seq % COOP_WX_R];
    if (rt->isHost) {
        CoopParentBroadcast *o = (CoopParentBroadcast *)(void *)b;
        Coop_Cpy(&rt->broadcast, o, sizeof(CoopParentBroadcast));
        Coop_Cpy(&rt->localState, &o->players[0], sizeof(CoopPlayerState));
        Coop_TxEcho(&rt->peers[1], &o->players[1], sizeof(CoopPlayerState) * (COOP_BC_PLAYERS - 1));
        return sizeof(CoopParentBroadcast);
    }
    Coop_Cpy(&rt->localState, b, sizeof(CoopPlayerState));
    Coop_TxTail(&rt->txEnemies, b + sizeof(CoopPlayerState), sizeof(CoopEnemyBlock));
    return sizeof(CoopChildPacket);
}
extern "C" s32 Coop_WxEndFrame(void) { return sWxEndF; }
static void Coop_WxEnd(int fail) {
    if (sWx.done && sWxM == 0)
        return;
    sWxEndF = sNs.F;
    /* An arrival's second pass: the objects were compared at one frame and
       written at a later one; one alike then and moved in between by one that
       differed (two Goombas: the source's real one pushed the other, the
       newcomer's not) went on differing. The source asks at once for one more
       pass over every object's blocks (a repair's machinery), as a VM's
       migration does its dirty pages: by then all is alike but what moved. */
    if (!fail && sWx.role == 1 && sWxRep == 0 && sWxM != 0) {
        sRepWant = 1;
        sRepJoin = 1;
        sRepT = sFour ? sWx.nAid : sNs.nm > 0 ? sNs.m[0].aid : sRepT;
    }
    sWx.done = 1;
    sWx.fail = (u8)fail;
    sWxBulk = 0;
    sWxTx.seq = 65535; /* no chunk left in the particle area either */
    sWxTx.len = 0;
    Coop_Log(95, sWx.t, (int)sWx.bytes, sWx.role * 10 + fail);
    Coop_Log(97, sWx.nApplied, sWx.recvs, sWx.sends);
    Coop_WxFree();
}
/* the first one: the newcomer's chunks, taken once our own fingerprints are all here */
static void Coop_WxManStep(void) {
    if (sWx.role != 1 || sWx.tab != 2 || sWxM == 0)
        return;
    while (sWx.manDone != sWx.rxNext) {
        int r = sWx.manDone % COOP_WX_RR;
        Coop_WxTakeMan(COOP_WX_RX(r), sWxM->rxl[r]);
        sWx.manDone++;
    }
    if (sWx.rxFin && sWx.manDone == sWx.rxTotal && !sWx.inDone) {
        int i, j;
        sWx.inDone = 1; /* all the fingerprints: the rest of our stream is known */
        /* ours the newcomer never named, a level object (death id): made there
           (a character's Bob-omb Buddy, made by a load whose only player was
           not that character: L7 COOP 20 every second, log 147) */
        for (i = 0; i < sWx.nIdx && sWx.nMake < COOP_WX_MAKE; i++)
            if (!((sWx.seen[i >> 5] >> (i & 31)) & 1) && Coop_WxAlive(i) &&
                (sWxM->idx[i]->m_death_table_id >= 0 || Coop_WxMakeKind(sWxM->idx[i]->actor_id_value)) && Coop_WxMakeOk(sWxM->idx[i])) {
                int b;
                sWx.makeI[sWx.nMake++] = (u16)i;
                for (b = 0; b < sWxM->fN[i]; b++)
                    Coop_WxPush(i, b); /* its blocks too: made from its position alone it runs
                                          from its init (a rock mid-roll made at rest there:
                                          L13 4P, COOP 20 at the next fingerprint) */
            }
        {   /* a Pokey's parts it lacks (one grown while a player was near,
               the newcomer's Pokey fresh from its load: SSL 2P, COOP 20 every
               repair): made there under the same one, head first down */
            u32 last = 0;
            int first = 1;
            while (sWx.nMake < COOP_WX_MAKE) {
                int bi = -1, b;
                u32 bk = U32_MAX;
                for (i = 0; i < sWx.nIdx; i++) {
                    u32 k;
                    if (((sWx.seen[i >> 5] >> (i & 31)) & 1) || !Coop_WxAlive(i) || sWxM->idx[i]->actor_id_value != PROFILE_SANBO_BODY ||
                        Coop_WxSanboPrev(sWxM->idx[i]) == 0)
                        continue;
                    k = Coop_WxSanboKey(sWxM->idx[i]);
                    if ((first || k > last) && k < bk) {
                        bk = k;
                        bi = i;
                    }
                }
                if (bi < 0)
                    break;
                first = 0;
                last = bk;
                sWx.makeI[sWx.nMake++] = (u16)bi;
                for (b = 0; b < sWxM->fN[bi]; b++)
                    Coop_WxPush(bi, b);
            }
        }
        sWx.nChg = (u16)(sWx.nKill + sWx.nMake + sWx.nFp); /* (its items: the kills, the makes, then every fingerprinted block) */
        {   /* late rocks (Coop_WxFillLate) only when a rolling-rock spawner
               differs here: one alike since before the index (a repair, the
               spawner sent with the first pass) made the same rocks on every
               console, and a late rock's record, packed now and applied a few
               seconds later, put a rolling rock back where it was then (L13 4P) */
            int sp = sWx.nLost != 0, b;
            for (i = 0; i < sWx.nIdx && !sp; i++) {
                const dActor_c *x = sWxM->idx[i];
                if (!Coop_WxAlive(i) || x->actor_id_value != PROFILE_GORO_ROCK || x->m_death_table_id < 0 || (x->create_param & 0xf) >= 2)
                    continue;
                if (!((sWx.seen[i >> 5] >> (i & 31)) & 1))
                    sp = 1;
                for (b = 0; b < sWxM->fN[i] && !sp; b++) {
                    u32 g = (u32)sWxM->fOff[i] + (u32)b;
                    if (g < sWx.nFp && g < (u32)sWxCapC * 32u && ((sWxM->dirty[g >> 5] >> (g & 31)) & 1))
                        sp = 1;
                }
            }
            if (!sp)
                sWxLtDone = 1;
            Coop_Log(253, sWxRep, sp, sWx.nLost);
        }
        for (i = 1; i < sWx.nMap; i++) { /* the numbers, in order (Coop_WxMapUid) */
            u32 s = sWxM->mapS[i], dd = sWxM->mapD[i];
            for (j = i; j > 0 && sWxM->mapS[j - 1] > s; j--) {
                sWxM->mapS[j] = sWxM->mapS[j - 1];
                sWxM->mapD[j] = sWxM->mapD[j - 1];
            }
            sWxM->mapS[j] = s;
            sWxM->mapD[j] = dd;
        }
        Coop_Log(94, sWx.manDone, sWx.nIdx, sWx.nChg);
        {   /* what the transfer leaves as it is (log 146, 147): ours that the
               newcomer never named (it lacks them, or could not fingerprint
               them), its own we lack, blocks the full queue dropped, tables full */
            int k = 0;
            for (i = 0; i < sWx.nIdx; i++)
                if (!((sWx.seen[i >> 5] >> (i & 31)) & 1) && Coop_WxAlive(i) && k++ < 6)
                    Coop_Log(147, 2, sWxM->idxD[i], sWxM->idxK[i]);
            Coop_Log(146, sWx.nNew, k, sWx.nLost * 10 + sWx.full);
            Coop_Log(176, sWx.chgPk, sWxCapC, sWx.nChg);
        }
    }
}
static void Coop_WxMerge1(void);
static void Coop_WxMerge4(const CoopWx *p, int aid);
static void Coop_WxMerge(void) { /* the other's parts since the last time, in order */
    Coop_WxGapCheck();
    while (sWx.on) { /* (kept until the transfer is on) */
        OSIntrMode e = OS_DisableInterrupts();
        int aid;
        if (sWxQr == sWxQw) {
            OS_RestoreInterrupts(e);
            return;
        }
        Coop_Cpy(&sWxQ[sWxQr & (COOP_WX_Q - 1)], &sWxIn, sizeof(CoopWx));
        aid = sWxQA[sWxQr & (COOP_WX_Q - 1)];
        sWxQr++;
        OS_RestoreInterrupts(e);
        if (sFour)
            Coop_WxMerge4(&sWxIn, aid);
        else
            Coop_WxMerge1();
    }
}
