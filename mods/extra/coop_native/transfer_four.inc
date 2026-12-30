/* coop_native.cpp's part: the 4-player mode's transfer: one source, one newcomer. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
#if !COOP_NOLS
/* ---- the 4-player mode's transfer: one source, one newcomer, and the
   members who have the world already (role 4). Every other member takes
   each stream: the source's chunks are applied by all at the same frames,
   the newcomer's numbers let a role 4 put its own actors' numbers in them.
   A chunk counts as held once every member holds it. ---- */
/* a console's part (coop_four.cpp, the wireless interrupt) */
extern "C" void coop_transfer_in_4(int aid, const u8 *w, int len) {
    CoopTransfer *d;
    if (len < COOP_WX_HDR || len > (int)sizeof(CoopTransfer))
        return;
    if ((u8)(s_transfer_qw - s_transfer_qr) >= COOP_WX_Q)
        s_transfer_qr++; /* full: the oldest goes */
    d = &s_transfer_q[s_transfer_qw & (COOP_WX_Q - 1)];
    coop_copy(w, d, (u32)len);
    s_transfer_qa[s_transfer_qw & (COOP_WX_Q - 1)] = (u8)aid;
    s_transfer_qw++;
}
static int coop_transfer_held_by(int a, u16 k) {
    u16 d = (u16)(k - s_transfer.rAck[a]);
    return d >= 32768 || (d != 0 && d <= 16 && ((s_transfer.rSack[a] >> (d - 1)) & 1));
}
/* our stream's acks: what every member holds */
static void coop_transfer_ack_all(void) {
    u16 m = 65535, ack, sack = 0;
    int a, i;
    if (s_transfer.rcv == 0)
        return;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        u16 d;
        if (!((s_transfer.rcv >> a) & 1))
            continue;
        if (!((s_transfer.rHas >> a) & 1))
            return; /* (none of its yet) */
        d = (u16)(s_transfer.rAck[a] - s_transfer.txAck);
        if (d >= 32768)
            d = 0;
        if (d < m)
            m = d;
    }
    ack = (u16)(s_transfer.txAck + m);
    for (i = 0; i < 16; i++) {
        u16 k = (u16)(ack + 1 + i);
        int all = 1;
        for (a = 0; a < COOP_MAX_PLAYERS && all; a++)
            if ((s_transfer.rcv >> a) & 1)
                all = coop_transfer_held_by(a, k);
        if (all)
            sack |= (u16)(1u << i);
    }
    if (ack != s_transfer.txAck || sack != s_transfer.txSack)
        s_transfer.idle = 0;
    s_transfer.txAck = ack;
    s_transfer.txSack = sack;
}
/* a member left (coop_sync_drop): it takes no stream more; the source's or the
   newcomer's, the transfer cannot end (each alone, coop_sync_step) */
static void coop_transfer_drop_aid(int aid) {
    if (!s_four || !s_transfer.on || s_transfer.done)
        return;
    s_transfer.rcv &= (u8)~(1u << aid);
    if (aid == s_transfer.s_aid || aid == s_transfer.nAid)
        coop_transfer_end(1);
    else
        coop_transfer_ack_all();
}
/* the source's apply counts, from its record (coop_sync_merge_member) */
static void coop_transfer_command_4(int aid, const CoopLinkStep4X *x) {
    s32 L;
    int i;
    if (!s_transfer.on || s_transfer.done || aid != s_transfer.s_aid || (s_transfer.role != 2 && s_transfer.role != 4))
        return;
    L = coop_frame_from_16(x->cmdLast);
    for (i = 0; i < COOP_LS4_NCMD; i++) {
        s32 f = L - (COOP_LS4_NCMD - 1) + i;
        if (f == s_transfer.pcmdLast + 1) {
            s_transfer.pcmd[f & 31] = x->cmd[i];
            s_transfer.pcmdLast = f;
        }
    }
}
/* role 4: the newcomer's numbers for our objects (its fingerprint records) */
static void coop_transfer_map_man(const u8 *d, int len) {
    while (len >= COOP_WX_MAN_HEAD) {
        s16 id = (s16)(d[0] | d[1] << 8);
        u16 kind = (u16)(d[2] | d[3] << 8);
        u32 u = (u32)d[5] | (u32)d[6] << 8 | (u32)d[7] << 16 | (u32)d[8] << 24;
        int n = d[4], i;
        if (COOP_WX_MANREC(n) > len)
            break;
        i = coop_transfer_find_i(id, kind);
        if (i >= 0 && s_transfer.nMap < s_transfer_cap_m) {
            s_transfer_m->mapS[s_transfer.nMap] = s_transfer_m->idxU[i];
            s_transfer_m->mapD[s_transfer.nMap++] = u;
        }
        d += COOP_WX_MANREC(n);
        len -= COOP_WX_MANREC(n);
    }
}
/* role 4: a newcomer's number (in the source's chunks) as ours (else the value itself) */
static u32 coop_transfer_unmap(u32 v) {
    int lo = 0, hi = s_transfer.nMap - 1;
    if (hi < 0 || v < s_transfer_m->mapD[0] || v > s_transfer_m->mapD[hi])
        return v; /* (sorted: outside its band, none) */
    while (lo <= hi) {
        int m = (lo + hi) >> 1;
        u32 x = s_transfer_m->mapD[m];
        if (x == v)
            return s_transfer_m->mapS[m];
        if (x < v)
            lo = m + 1;
        else
            hi = m - 1;
    }
    return v;
}
static void coop_transfer_map_sort(void) { /* by the newcomer's number */
    int i, j;
    for (i = 1; i < s_transfer.nMap; i++) {
        u32 s0 = s_transfer_m->mapS[i], d0 = s_transfer_m->mapD[i];
        for (j = i; j > 0 && s_transfer_m->mapD[j - 1] > d0; j--) {
            s_transfer_m->mapS[j] = s_transfer_m->mapS[j - 1];
            s_transfer_m->mapD[j] = s_transfer_m->mapD[j - 1];
        }
        s_transfer_m->mapS[j] = s0;
        s_transfer_m->mapD[j] = d0;
    }
}
/* a chunk of a stream we take, in any order (rx: the source's / the newcomer's for the source) */
static void coop_transfer_recv_chunk(const CoopTransfer *p) {
    u16 d = (u16)(p->seq - s_transfer.rxNext), keep = s_transfer.role == 1 ? s_transfer.manDone : s_transfer.nApp;
    if (p->len <= s_transfer_room && d < COOP_WX_WIN && (u16)(p->seq - keep) < COOP_WX_RR && !((s_transfer.rxHeld >> d) & 1)) {
        int r = p->seq % COOP_WX_RR;
        coop_copy(p->data, COOP_WX_RX(r), p->len);
        s_transfer_m->rxl[r] = p->len;
        s_transfer.rxHeld |= 1u << d;
        s_transfer.recvs++;
        s_transfer.idle = 0;
        while (s_transfer.rxHeld & 1) {
            s_transfer.rxHeld >>= 1;
            s_transfer.rxNext++;
        }
    }
}
static void coop_transfer_merge_4(const CoopTransfer *p, int aid) {
    int prole = p->role;
    if (p->magic != 'W' || p->epoch != s_sync.epoch || (p->flags >> 3) != (s_sync_generate & 31) || aid >= COOP_MAX_PLAYERS ||
        ((p->flags >> 1) & 3) != (s_transfer_repair & 3) || !((s_transfer.rcv >> aid) & 1) || !s_transfer.on || s_transfer.done || s_transfer_m == 0)
        return;
    if ((aid == s_transfer.s_aid) != (prole == 1) || (aid == s_transfer.nAid) != (prole == 2))
        return; /* (it does not see the roles our way) */
    /* its acks of our stream */
    if (s_transfer.role == 1 || s_transfer.role == 2) {
        u16 ack = p->ack, sack = p->sack, d;
        int mine = prole == 4 || prole == 3 - s_transfer.role;
        if (prole == 4 && s_transfer.role == 2) { /* (a role 4's acks of the newcomer's stream) */
            ack = p->total;
            sack = (u16)p->cmdLast;
        }
        d = (u16)(ack - s_transfer.rAck[aid]);
        if (mine && (!((s_transfer.rHas >> aid) & 1) || (d < 32768 && (u16)(ack - s_transfer.txAck) <= (u16)(s_transfer.genN - s_transfer.txAck)))) {
            s_transfer.rAck[aid] = ack;
            s_transfer.rSack[aid] = sack;
            s_transfer.rHas |= (u8)(1u << aid);
            coop_transfer_ack_all();
        }
    }
    if (prole == 1 && (s_transfer.role == 2 || s_transfer.role == 4)) { /* the source's stream */
        if (s_transfer.role == 4 && !s_transfer.mapDone)
            return; /* (its chunks once our map is whole: unacknowledged till then) */
        if (p->flags & 1) {
            s_transfer.rxFin = 1;
            s_transfer.rxTotal = p->total;
        }
        if (p->seq != 65535 && p->len <= COOP_WX4_DATA)
            coop_transfer_recv_chunk(p);
    } else if (prole == 2 && s_transfer.role == 1) { /* the newcomer's fingerprints */
        if (p->flags & 1) {
            s_transfer.rxFin = 1;
            s_transfer.rxTotal = p->total;
        }
        if (p->seq != 65535 && p->len <= COOP_WX4_DATA)
            coop_transfer_recv_chunk(p);
        coop_transfer_man_step();
    } else if (prole == 2 && s_transfer.role == 4 && s_transfer.tab != 0) { /* ...its numbers, for us */
        if (p->flags & 1) {
            s_transfer.mFin = 1;
            s_transfer.mTotal = p->total;
        }
        if (p->seq != 65535 && p->len <= COOP_WX4_DATA) {
            u16 d = (u16)(p->seq - s_transfer.m_next);
            if (d < 32 && !((s_transfer.m_held >> d) & 1)) {
                coop_transfer_map_man(p->data, p->len);
                s_transfer.m_held |= 1u << d;
                s_transfer.idle = 0;
                while (s_transfer.m_held & 1) {
                    s_transfer.m_held >>= 1;
                    s_transfer.m_next++;
                }
            }
        }
        if (s_transfer.mFin && s_transfer.m_next == s_transfer.mTotal && !s_transfer.mapDone) {
            coop_transfer_map_sort();
            s_transfer.mapDone = 1;
            coop_log(94, s_transfer.m_next, s_transfer.nIdx, s_transfer.nMap);
        }
    }
}
static void coop_transfer_merge_1(void) {
    CoopTransfer *p = &s_transfer_in;
    if (p->magic != 'W' || p->epoch != s_sync.epoch || ((p->flags >> 1) & 3) != (s_transfer_repair & 3))
        return; /* (another transfer's: the one before a repair) */
    if (s_transfer.role == 0) { /* who has the world: the one there longer (the host on a tie) */
        u16 a = s_transfer.age, b = p->age;
        s_transfer.peerAge = b;
        if (a < 150 && b < 150 && a <= b + COOP_WX_SAME && b <= a + COOP_WX_SAME)
            s_transfer.role = 3; /* both just came, together: the same fresh level */
        else if (a > b + 30 || (a + 30 >= b && b + 30 >= a && coop_is_host()))
            s_transfer.role = 1;
        else
            s_transfer.role = 2;
        coop_log(93, s_transfer.role, s_transfer.age, b);
        if (s_transfer.role == 3) {
            s_transfer.done = 1;
            coop_transfer_free();
            return;
        }
    }
    {   /* its apply counts, frame by frame, in order (as its inputs: the same packets) */
        s32 L = coop_frame_from_16(p->cmdLast);
        int i;
        for (i = 0; i < COOP_WX_NCMD; i++) {
            s32 f = L - (COOP_WX_NCMD - 1) + i;
            if (f == s_transfer.pcmdLast + 1) {
                s_transfer.pcmd[f & 31] = p->cmd[i];
                s_transfer.pcmdLast = f;
            }
        }
    }
    if (!coop_transfer_live())
        return;
    if (p->role != 3 - s_transfer.role)
        return; /* (the other does not see it our way: its packets are no stream of ours) */
    {   /* what of ours it holds */
        u16 d = (u16)(p->ack - s_transfer.txAck);
        if (d < 32768 && d <= (u16)(s_transfer.genN - s_transfer.txAck)) {
            if (d != 0 || p->sack != s_transfer.txSack)
                s_transfer.idle = 0;
            s_transfer.txAck = p->ack;
            s_transfer.txSack = p->sack;
        }
    }
    if (p->flags & 1) {
        s_transfer.rxFin = 1;
        s_transfer.rxTotal = p->total;
    }
    if (p->seq != 65535 && p->len <= s_transfer_room) { /* a chunk of its stream, in any order */
        u16 d = (u16)(p->seq - s_transfer.rxNext), keep = s_transfer.role == 1 ? s_transfer.manDone : s_transfer.nApp;
        if (d < COOP_WX_WIN && (u16)(p->seq - keep) < COOP_WX_RR && !((s_transfer.rxHeld >> d) & 1)) {
            int r = p->seq % COOP_WX_RR;
            coop_copy(p->data, COOP_WX_RX(r), p->len);
            s_transfer_m->rxl[r] = p->len;
            s_transfer.rxHeld |= 1u << d;
            s_transfer.recvs++;
            s_transfer.idle = 0;
            while (s_transfer.rxHeld & 1) {
                s_transfer.rxHeld >>= 1;
                s_transfer.rxNext++;
            }
        }
    }
    coop_transfer_man_step();
}
#endif /* !COOP_NOLS (no world transfer: late_arrival.inc) */
