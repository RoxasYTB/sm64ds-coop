/* coop_native.cpp's part: the 4-player mode's transfer: one source, one newcomer. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- the 4-player mode's transfer: one source, one newcomer, and the
   members who have the world already (role 4). Every other member takes
   each stream: the source's chunks are applied by all at the same frames,
   the newcomer's numbers let a role 4 put its own actors' numbers in them.
   A chunk counts as held once every member holds it. ---- */
/* a console's part (coop_four.cpp, the wireless interrupt) */
extern "C" void Coop_WxIn4(int aid, const u8 *w, int len) {
    CoopWx *d;
    if (len < COOP_WX_HDR || len > (int)sizeof(CoopWx))
        return;
    if ((u8)(sWxQw - sWxQr) >= COOP_WX_Q)
        sWxQr++; /* full: the oldest goes */
    d = &sWxQ[sWxQw & (COOP_WX_Q - 1)];
    Coop_Cpy(w, d, (u32)len);
    sWxQA[sWxQw & (COOP_WX_Q - 1)] = (u8)aid;
    sWxQw++;
}
static int Coop_WxHeldBy(int a, u16 k) {
    u16 d = (u16)(k - sWx.rAck[a]);
    return d >= 32768 || (d != 0 && d <= 16 && ((sWx.rSack[a] >> (d - 1)) & 1));
}
/* our stream's acks: what every member holds */
static void Coop_WxAckAll(void) {
    u16 m = 65535, ack, sack = 0;
    int a, i;
    if (sWx.rcv == 0)
        return;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        u16 d;
        if (!((sWx.rcv >> a) & 1))
            continue;
        if (!((sWx.rHas >> a) & 1))
            return; /* (none of its yet) */
        d = (u16)(sWx.rAck[a] - sWx.txAck);
        if (d >= 32768)
            d = 0;
        if (d < m)
            m = d;
    }
    ack = (u16)(sWx.txAck + m);
    for (i = 0; i < 16; i++) {
        u16 k = (u16)(ack + 1 + i);
        int all = 1;
        for (a = 0; a < COOP_MAX_PLAYERS && all; a++)
            if ((sWx.rcv >> a) & 1)
                all = Coop_WxHeldBy(a, k);
        if (all)
            sack |= (u16)(1u << i);
    }
    if (ack != sWx.txAck || sack != sWx.txSack)
        sWx.idle = 0;
    sWx.txAck = ack;
    sWx.txSack = sack;
}
/* a member left (Coop_NsDrop): it takes no stream more; the source's or the
   newcomer's, the transfer cannot end (each alone, Coop_NsStep) */
static void Coop_WxDropAid(int aid) {
    if (!sFour || !sWx.on || sWx.done)
        return;
    sWx.rcv &= (u8)~(1u << aid);
    if (aid == sWx.sAid || aid == sWx.nAid)
        Coop_WxEnd(1);
    else
        Coop_WxAckAll();
}
/* the source's apply counts, from its record (Coop_NsMergeMem) */
static void Coop_WxCmd4(int aid, const CoopLs4X *x) {
    s32 L;
    int i;
    if (!sWx.on || sWx.done || aid != sWx.sAid || (sWx.role != 2 && sWx.role != 4))
        return;
    L = Coop_Uf(x->cmdLast);
    for (i = 0; i < COOP_LS4_NCMD; i++) {
        s32 f = L - (COOP_LS4_NCMD - 1) + i;
        if (f == sWx.pcmdLast + 1) {
            sWx.pcmd[f & 31] = x->cmd[i];
            sWx.pcmdLast = f;
        }
    }
}
/* role 4: the newcomer's numbers for our objects (its fingerprint records) */
static void Coop_WxMapMan(const u8 *d, int len) {
    while (len >= COOP_WX_MAN_HEAD) {
        s16 id = (s16)(d[0] | d[1] << 8);
        u16 kind = (u16)(d[2] | d[3] << 8);
        u32 u = (u32)d[5] | (u32)d[6] << 8 | (u32)d[7] << 16 | (u32)d[8] << 24;
        int n = d[4], i;
        if (COOP_WX_MANREC(n) > len)
            break;
        i = Coop_WxFindI(id, kind);
        if (i >= 0 && sWx.nMap < sWxCapM) {
            sWxM->mapS[sWx.nMap] = sWxM->idxU[i];
            sWxM->mapD[sWx.nMap++] = u;
        }
        d += COOP_WX_MANREC(n);
        len -= COOP_WX_MANREC(n);
    }
}
/* role 4: a newcomer's number (in the source's chunks) as ours (else the value itself) */
static u32 Coop_WxUnmap(u32 v) {
    int lo = 0, hi = sWx.nMap - 1;
    if (hi < 0 || v < sWxM->mapD[0] || v > sWxM->mapD[hi])
        return v; /* (sorted: outside its band, none) */
    while (lo <= hi) {
        int m = (lo + hi) >> 1;
        u32 x = sWxM->mapD[m];
        if (x == v)
            return sWxM->mapS[m];
        if (x < v)
            lo = m + 1;
        else
            hi = m - 1;
    }
    return v;
}
static void Coop_WxMapSort(void) { /* by the newcomer's number */
    int i, j;
    for (i = 1; i < sWx.nMap; i++) {
        u32 s0 = sWxM->mapS[i], d0 = sWxM->mapD[i];
        for (j = i; j > 0 && sWxM->mapD[j - 1] > d0; j--) {
            sWxM->mapS[j] = sWxM->mapS[j - 1];
            sWxM->mapD[j] = sWxM->mapD[j - 1];
        }
        sWxM->mapS[j] = s0;
        sWxM->mapD[j] = d0;
    }
}
/* a chunk of a stream we take, in any order (rx: the source's / the newcomer's for the source) */
static void Coop_WxRxChunk(const CoopWx *p) {
    u16 d = (u16)(p->seq - sWx.rxNext), keep = sWx.role == 1 ? sWx.manDone : sWx.nApp;
    if (p->len <= sWxRoom && d < COOP_WX_WIN && (u16)(p->seq - keep) < COOP_WX_RR && !((sWx.rxHeld >> d) & 1)) {
        int r = p->seq % COOP_WX_RR;
        Coop_Cpy(p->data, COOP_WX_RX(r), p->len);
        sWxM->rxl[r] = p->len;
        sWx.rxHeld |= 1u << d;
        sWx.recvs++;
        sWx.idle = 0;
        while (sWx.rxHeld & 1) {
            sWx.rxHeld >>= 1;
            sWx.rxNext++;
        }
    }
}
static void Coop_WxMerge4(const CoopWx *p, int aid) {
    int prole = p->role;
    if (p->magic != 'W' || p->epoch != sNs.epoch || (p->flags >> 3) != (sNsGen & 31) || aid >= COOP_MAX_PLAYERS ||
        ((p->flags >> 1) & 3) != (sWxRep & 3) || !((sWx.rcv >> aid) & 1) || !sWx.on || sWx.done || sWxM == 0)
        return;
    if ((aid == sWx.sAid) != (prole == 1) || (aid == sWx.nAid) != (prole == 2))
        return; /* (it does not see the roles our way) */
    /* its acks of our stream */
    if (sWx.role == 1 || sWx.role == 2) {
        u16 ack = p->ack, sack = p->sack, d;
        int mine = prole == 4 || prole == 3 - sWx.role;
        if (prole == 4 && sWx.role == 2) { /* (a role 4's acks of the newcomer's stream) */
            ack = p->total;
            sack = (u16)p->cmdLast;
        }
        d = (u16)(ack - sWx.rAck[aid]);
        if (mine && (!((sWx.rHas >> aid) & 1) || (d < 32768 && (u16)(ack - sWx.txAck) <= (u16)(sWx.genN - sWx.txAck)))) {
            sWx.rAck[aid] = ack;
            sWx.rSack[aid] = sack;
            sWx.rHas |= (u8)(1u << aid);
            Coop_WxAckAll();
        }
    }
    if (prole == 1 && (sWx.role == 2 || sWx.role == 4)) { /* the source's stream */
        if (sWx.role == 4 && !sWx.mapDone)
            return; /* (its chunks once our map is whole: unacknowledged till then) */
        if (p->flags & 1) {
            sWx.rxFin = 1;
            sWx.rxTotal = p->total;
        }
        if (p->seq != 65535 && p->len <= COOP_WX4_DATA)
            Coop_WxRxChunk(p);
    } else if (prole == 2 && sWx.role == 1) { /* the newcomer's fingerprints */
        if (p->flags & 1) {
            sWx.rxFin = 1;
            sWx.rxTotal = p->total;
        }
        if (p->seq != 65535 && p->len <= COOP_WX4_DATA)
            Coop_WxRxChunk(p);
        Coop_WxManStep();
    } else if (prole == 2 && sWx.role == 4 && sWx.tab != 0) { /* ...its numbers, for us */
        if (p->flags & 1) {
            sWx.mFin = 1;
            sWx.mTotal = p->total;
        }
        if (p->seq != 65535 && p->len <= COOP_WX4_DATA) {
            u16 d = (u16)(p->seq - sWx.m_next);
            if (d < 32 && !((sWx.m_held >> d) & 1)) {
                Coop_WxMapMan(p->data, p->len);
                sWx.m_held |= 1u << d;
                sWx.idle = 0;
                while (sWx.m_held & 1) {
                    sWx.m_held >>= 1;
                    sWx.m_next++;
                }
            }
        }
        if (sWx.mFin && sWx.m_next == sWx.mTotal && !sWx.mapDone) {
            Coop_WxMapSort();
            sWx.mapDone = 1;
            Coop_Log(94, sWx.m_next, sWx.nIdx, sWx.nMap);
        }
    }
}
static void Coop_WxMerge1(void) {
    CoopWx *p = &sWxIn;
    if (p->magic != 'W' || p->epoch != sNs.epoch || ((p->flags >> 1) & 3) != (sWxRep & 3))
        return; /* (another transfer's: the one before a repair) */
    if (sWx.role == 0) { /* who has the world: the one there longer (the host on a tie) */
        u16 a = sWx.age, b = p->age;
        sWx.peerAge = b;
        if (a < 150 && b < 150 && a <= b + COOP_WX_SAME && b <= a + COOP_WX_SAME)
            sWx.role = 3; /* both just came, together: the same fresh level */
        else if (a > b + 30 || (a + 30 >= b && b + 30 >= a && Coop_IsHost()))
            sWx.role = 1;
        else
            sWx.role = 2;
        Coop_Log(93, sWx.role, sWx.age, b);
        if (sWx.role == 3) {
            sWx.done = 1;
            Coop_WxFree();
            return;
        }
    }
    {   /* its apply counts, frame by frame, in order (as its inputs: the same packets) */
        s32 L = Coop_Uf(p->cmdLast);
        int i;
        for (i = 0; i < COOP_WX_NCMD; i++) {
            s32 f = L - (COOP_WX_NCMD - 1) + i;
            if (f == sWx.pcmdLast + 1) {
                sWx.pcmd[f & 31] = p->cmd[i];
                sWx.pcmdLast = f;
            }
        }
    }
    if (!Coop_WxLive())
        return;
    if (p->role != 3 - sWx.role)
        return; /* (the other does not see it our way: its packets are no stream of ours) */
    {   /* what of ours it holds */
        u16 d = (u16)(p->ack - sWx.txAck);
        if (d < 32768 && d <= (u16)(sWx.genN - sWx.txAck)) {
            if (d != 0 || p->sack != sWx.txSack)
                sWx.idle = 0;
            sWx.txAck = p->ack;
            sWx.txSack = p->sack;
        }
    }
    if (p->flags & 1) {
        sWx.rxFin = 1;
        sWx.rxTotal = p->total;
    }
    if (p->seq != 65535 && p->len <= sWxRoom) { /* a chunk of its stream, in any order */
        u16 d = (u16)(p->seq - sWx.rxNext), keep = sWx.role == 1 ? sWx.manDone : sWx.nApp;
        if (d < COOP_WX_WIN && (u16)(p->seq - keep) < COOP_WX_RR && !((sWx.rxHeld >> d) & 1)) {
            int r = p->seq % COOP_WX_RR;
            Coop_Cpy(p->data, COOP_WX_RX(r), p->len);
            sWxM->rxl[r] = p->len;
            sWx.rxHeld |= 1u << d;
            sWx.recvs++;
            sWx.idle = 0;
            while (sWx.rxHeld & 1) {
                sWx.rxHeld >>= 1;
                sWx.rxNext++;
            }
        }
    }
    Coop_WxManStep();
}
