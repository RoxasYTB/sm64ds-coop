/* coop_native.cpp's part: the world's transfer while the players play: its stream and chunks. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
#if !COOP_NOLS
/* the stream runs while the two play: the newcomer's once its fingerprints
   are taken, the first one's once it has them all */
static int coop_transfer_live(void) {
    return s_transfer.on && !s_transfer.done && s_transfer_m != 0 && (s_transfer.role == 1 || s_transfer.role == 2) && s_transfer.tab != 0;
}
/* make the next chunks of our stream, kept as made (and, the first one's,
   until both have applied them) */
extern "C" int coop_spawn_fill(u8 *out, int room, int first);
extern "C" int coop_spawn_left(void);
#define COOP_WX_GEN 2 /* chunks made per call at most: what goes out (two a frame), not a window's worth
                         at once (a whole window freed by one ack: 30 % of a frame, L13 4P) */
static void coop_transfer_generate(void) {
    int made = 0;
    while (!s_transfer.txFin && made < COOP_WX_GEN && (u16)(s_transfer.genN - s_transfer.txAck) < COOP_WX_WIN &&
           (s_transfer.role != 1 || (u16)(s_transfer.genN - s_transfer.nApp) < COOP_WX_WIN)) { /* (the first one keeps its raw copies till applied) */
        u16 c = s_transfer.cs[s_transfer.genN % COOP_WX_R], end;
        int len, r = s_transfer.genN % COOP_WX_R;
        if (s_transfer.role == 1) {
            if (!s_transfer.inDone)
                return; /* the fingerprints first: the numbers to send are known then */
            if (!s_race.out) { /* the race timer's section first (race_timer.inc): applied on both at once, the same way */
                len = coop_race_fill(COOP_WX_CH(r));
                s_race.out = 1;
                coop_copy(COOP_WX_CH(r), COOP_WX_RW(r), (u32)len);
                s_transfer_m->rawl[r] = (u16)len;
                s_transfer.cut[r] = 0;
                end = c;
            } else if (c == s_transfer.nChg && !s_transfer.spOut && !s_transfer_late_done &&
                (len = coop_transfer_fill_late(COOP_WX_CH(r), COOP_WX_RW(r), &s_transfer_m->rawl[r], &s_transfer.cut[r])) > 0) {
                end = c; /* (the late rocks: coop_transfer_fill_late) */
            } else if (c == s_transfer.nChg && s_transfer.spOut && !coop_spawn_left()) { /* the queue and the section are out: the end */
                s_transfer.txFin = 1;
                s_transfer.txTotal = s_transfer.genN;
                return;
            } else if (c == s_transfer.nChg) { /* the spawned actors' section: the same bytes applied on both */
                len = coop_spawn_fill(COOP_WX_CH(r), s_transfer_room, !s_transfer.spOut);
                s_transfer.spOut = 1;
                coop_copy(COOP_WX_CH(r), COOP_WX_RW(r), (u32)len);
                s_transfer_m->rawl[r] = (u16)len;
                s_transfer.cut[r] = 0;
                end = c;
            } else {
                len = coop_transfer_fill_data(c, COOP_WX_CH(r), COOP_WX_RW(r), &s_transfer_m->rawl[r], &end, &s_transfer.cut[r]);
            }
        } else {
            if (c >= s_transfer.fpCur) {
                if (s_transfer.tab == 2) {
                    s_transfer.txFin = 1;
                    s_transfer.txTotal = s_transfer.genN;
                }
                return; /* (the rest is not fingerprinted yet) */
            }
            len = coop_transfer_fill_man(c, COOP_WX_CH(r), &end);
        }
#if COOP_DEBUG
        if (s_transfer.role == 1)
            coop_log(210, s_transfer.genN, (int)c | (int)end << 16, s_transfer.cut[r] | len << 8);
#endif
        s_transfer_m->clen[r] = (u16)len;
        s_transfer.cs[(s_transfer.genN + 1) % COOP_WX_R] = end;
        s_transfer.sentAt[r] = 65535;
        s_transfer.genN++;
        made++;
    }
}
/* the chunk to send now: a new one first, then the oldest not acknowledged for a while */
static int coop_transfer_pick(void) {
    u16 k, n = (u16)(s_transfer.genN - s_transfer.txAck), i;
    for (i = 0; i < n; i++) {
        k = (u16)(s_transfer.txAck + i);
        if (!coop_transfer_acked(k) && s_transfer.sentAt[k % COOP_WX_R] == 65535)
            return k;
    }
    for (i = 0; i < n; i++) {
        k = (u16)(s_transfer.txAck + i);
        if (!coop_transfer_acked(k) && (u16)(s_transfer.sends - s_transfer.sentAt[k % COOP_WX_R]) >= COOP_WX_RESEND)
            return k;
    }
    return -1;
}
extern "C" int coop_pace_b_fate(void);
static void coop_transfer_publish(void) {
    u8 *em = coop_transfer_out();
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    CoopTransfer *o = &s_transfer_send;
    int k = -1, len = 0, i;
    if (em == 0 || (s_four && !s_transfer_for_b))
        return; /* (4-player mode: the parts go in the frame's second packet only) */
    if (s_transfer_bk >= 0) { /* the last second packet: its chunk did not go after all, it goes first again */
        int st = coop_pace_b_fate();
        if (st != 1) {
            if (st == 3 && s_transfer.sentAt[s_transfer_bk % COOP_WX_R] == s_transfer_b_at)
                s_transfer.sentAt[s_transfer_bk % COOP_WX_R] = 65535;
            s_transfer_bk = -1;
        }
    }
    o->magic = s_transfer.on ? 'W' : 0;
    o->epoch = s_sync.epoch;
    o->age = s_transfer.age;
    o->role = s_transfer.role;
    o->ack = s_transfer.rxNext;
    o->sack = (u16)(s_transfer.rxHeld >> 1);
    o->cmdLast = (s16)s_transfer_publish_last; /* the apply counts ride along the inputs, frame by frame */
    for (i = 0; i < COOP_WX_NCMD; i++)
        o->cmd[i] = s_transfer.cmd[(s_transfer_publish_last - (COOP_WX_NCMD - 1) + i) & 31];
    if (coop_transfer_live() && rt != 0 && (!rt->sendBusy || s_transfer_for_b)) { /* (a busy radio would not take it) */
        coop_transfer_generate();
        k = coop_transfer_pick();
        s_transfer.sends++; /* every packet: a lost last chunk goes again too */
    }
    o->flags = (u8)((s_transfer.txFin ? 1 : 0) | (s_transfer_repair & 3) << 1);
    o->total = s_transfer.txTotal;
    if (k >= 0) {
        int r = k % COOP_WX_R;
        len = s_transfer_m->clen[r];
        coop_copy(COOP_WX_CH(r), o->data, (u32)len);
        s_transfer.sentAt[r] = s_transfer.sends;
    }
    o->seq = k >= 0 ? (u16)k : 65535;
    o->len = (u16)len;
    s_transfer_bulk = len > COOP_WX_EM - COOP_WX_HDR;
    coop_copy(o, em, COOP_WX_EM);
}
/* The frame's second packet (coop_pace.cpp sends it once the radio took the
   frame's, within its vblank): the next chunk, the rest (the lockstep
   record) as the frame's packet had it. Built while that one is on the
   radio. Its length, or 0: no new chunk (the frame's packet goes again). */
extern "C" int coop_transfer_4_pack(u8 *b, const u8 *w, int len);
extern "C" int coop_transfer_4_pending(void);
extern "C" int coop_transfer_4_append(u8 *b, int at, const u8 *w, int len);
#define COOP_WX4_PART 176 /* (coop_four.cpp: a part's head + data, COOP_C4 - 4) */
extern "C" int coop_transfer_build_b(u8 *b) {
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
    coop_transfer_gap_check();
    if (rt != 0 && rt->four) { /* our part (acks too: every member's), the host's with the others' */
        int mine = s_four && coop_native_running() && s_transfer.on && !s_transfer.done && s_transfer.role != 3 && s_transfer_m != 0 &&
                   coop_transfer_out() != 0;
        if (!mine)
            return rt->isHost && coop_transfer_4_pending() ? coop_transfer_4_pack(b, 0, 0) : 0;
        s_transfer_for_b = 1;
        coop_transfer_publish();
        s_transfer_for_b = 0;
        s_transfer_send.flags = (u8)((s_transfer_send.flags & 7) | (s_sync_generate & 31) << 3);
        if (s_transfer.role == 4) { /* (no stream of its own: its acks of the newcomer's in total, cmdLast) */
            s_transfer_send.total = s_transfer.m_next;
            s_transfer_send.cmdLast = (s16)(s_transfer.m_held >> 1);
        }
        if (s_transfer_send.seq != 65535) {
            s_transfer_bk = s_transfer_send.seq;
            s_transfer_b_at = s_transfer.sentAt[s_transfer_send.seq % COOP_WX_R];
        }
        {
            int at = coop_transfer_4_pack(b, (const u8 *)&s_transfer_send, COOP_WX_HDR + s_transfer_send.len);
            /* the host: a second chunk of its stream when the packet has room
               (a source's world, a newcomer's fingerprints: twice as fast) */
            if (rt->isHost && at != 0 && s_transfer_send.seq != 65535 && (s_transfer.role == 1 || s_transfer.role == 2) &&
                at + 2 + COOP_WX4_PART <= COOP_P4) {
                s_transfer_for_b = 1;
                coop_transfer_publish();
                s_transfer_for_b = 0;
                s_transfer_send.flags = (u8)((s_transfer_send.flags & 7) | (s_sync_generate & 31) << 3);
                if (s_transfer_send.seq != 65535)
                    at = coop_transfer_4_append(b, at, (const u8 *)&s_transfer_send, COOP_WX_HDR + s_transfer_send.len);
            }
            return at;
        }
    }
    if (!coop_transfer_live() || rt == 0 || coop_transfer_out() == 0)
        return 0;
    s_transfer_for_b = 1;
    coop_transfer_publish();
    s_transfer_for_b = 0;
    if (s_transfer_send.seq == 65535)
        return 0;
    s_transfer_bk = s_transfer_send.seq;
    s_transfer_b_at = s_transfer.sentAt[s_transfer_send.seq % COOP_WX_R];
    if (rt->isHost) {
        CoopParentBroadcast *o = (CoopParentBroadcast *)(void *)b;
        coop_copy(&rt->broadcast, o, sizeof(CoopParentBroadcast));
        coop_copy(&rt->localState, &o->players[0], sizeof(CoopPlayerState));
        coop_send_echo(&rt->peers[1], &o->players[1], sizeof(CoopPlayerState) * (COOP_BC_PLAYERS - 1));
        return sizeof(CoopParentBroadcast);
    }
    coop_copy(&rt->localState, b, sizeof(CoopPlayerState));
    coop_send_tail(&rt->txEnemies, b + sizeof(CoopPlayerState), sizeof(CoopEnemyBlock));
    return sizeof(CoopChildPacket);
}
extern "C" s32 coop_transfer_end_frame(void) { return s_transfer_end_f; }
static void coop_transfer_end(int fail) {
    if (s_transfer.done && s_transfer_m == 0)
        return;
    s_transfer_end_f = s_sync.F;
    /* An arrival's second pass: the objects were compared at one frame and
       written at a later one; one alike then and moved in between by one that
       differed (two Goombas: the source's real one pushed the other, the
       newcomer's not) went on differing. The source asks at once for one more
       pass over every object's blocks (a repair's machinery), as a VM's
       migration does its dirty pages: by then all is alike but what moved. */
    if (!fail && s_transfer.role == 1 && s_transfer_repair == 0 && s_transfer_m != 0) {
        s_repair_want = 1;
        s_repair_join = 1;
        s_repair_t = s_four ? s_transfer.nAid : s_sync.nm > 0 ? s_sync.m[0].aid : s_repair_t;
    }
    s_transfer.done = 1;
    s_transfer.fail = (u8)fail;
    s_transfer_bulk = 0;
    s_transfer_send.seq = 65535; /* no chunk left in the particle area either */
    s_transfer_send.len = 0;
    coop_log(95, s_transfer.t, (int)s_transfer.bytes, s_transfer.role * 10 + fail);
    coop_log(97, s_transfer.nApplied, s_transfer.recvs, s_transfer.sends);
    coop_transfer_free();
}
/* the first one: the newcomer's chunks, taken once our own fingerprints are all here */
static void coop_transfer_man_step(void) {
    if (s_transfer.role != 1 || s_transfer.tab != 2 || s_transfer_m == 0)
        return;
    while (s_transfer.manDone != s_transfer.rxNext) {
        int r = s_transfer.manDone % COOP_WX_RR;
        coop_transfer_take_man(COOP_WX_RX(r), s_transfer_m->rxl[r]);
        s_transfer.manDone++;
    }
    if (s_transfer.rxFin && s_transfer.manDone == s_transfer.rxTotal && !s_transfer.inDone) {
        int i, j;
        s_transfer.inDone = 1; /* all the fingerprints: the rest of our stream is known */
        /* ours the newcomer never named, a level object (death id): made there
           (a character's Bob-omb Buddy, made by a load whose only player was
           not that character: L7 COOP 20 every second, log 147) */
        for (i = 0; i < s_transfer.nIdx && s_transfer.nMake < COOP_WX_MAKE; i++)
            if (!((s_transfer.seen[i >> 5] >> (i & 31)) & 1) && coop_transfer_alive(i) &&
                (s_transfer_m->idx[i]->m_death_table_id >= 0 || coop_transfer_make_kind(s_transfer_m->idx[i]->actor_id_value)) && coop_transfer_make_ok(s_transfer_m->idx[i])) {
                int b;
                s_transfer.makeI[s_transfer.nMake++] = (u16)i;
                for (b = 0; b < s_transfer_m->fN[i]; b++)
                    coop_transfer_push(i, b); /* its blocks too: made from its position alone it runs
                                          from its init (a rock mid-roll made at rest there:
                                          L13 4P, COOP 20 at the next fingerprint) */
            }
        {   /* a Pokey's parts it lacks (one grown while a player was near,
               the newcomer's Pokey fresh from its load: SSL 2P, COOP 20 every
               repair): made there under the same one, head first down */
            u32 last = 0;
            int first = 1;
            while (s_transfer.nMake < COOP_WX_MAKE) {
                int bi = -1, b;
                u32 bk = U32_MAX;
                for (i = 0; i < s_transfer.nIdx; i++) {
                    u32 k;
                    if (((s_transfer.seen[i >> 5] >> (i & 31)) & 1) || !coop_transfer_alive(i) || s_transfer_m->idx[i]->actor_id_value != PROFILE_SANBO_BODY ||
                        coop_transfer_sanbo_prev(s_transfer_m->idx[i]) == 0)
                        continue;
                    k = coop_transfer_sanbo_key(s_transfer_m->idx[i]);
                    if ((first || k > last) && k < bk) {
                        bk = k;
                        bi = i;
                    }
                }
                if (bi < 0)
                    break;
                first = 0;
                last = bk;
                s_transfer.makeI[s_transfer.nMake++] = (u16)bi;
                for (b = 0; b < s_transfer_m->fN[bi]; b++)
                    coop_transfer_push(bi, b);
            }
        }
        s_transfer.nChg = (u16)(s_transfer.nKill + s_transfer.nMake + s_transfer.nFp); /* (its items: the kills, the makes, then every fingerprinted block) */
        {   /* late rocks (coop_transfer_fill_late) only when a rolling-rock spawner
               differs here: one alike since before the index (a repair, the
               spawner sent with the first pass) made the same rocks on every
               console, and a late rock's record, packed now and applied a few
               seconds later, put a rolling rock back where it was then (L13 4P) */
            int sp = s_transfer.nLost != 0, b;
            for (i = 0; i < s_transfer.nIdx && !sp; i++) {
                const dActor_c *x = s_transfer_m->idx[i];
                if (!coop_transfer_alive(i) || x->actor_id_value != PROFILE_GORO_ROCK || x->m_death_table_id < 0 || (x->create_param & 0xf) >= 2)
                    continue;
                if (!((s_transfer.seen[i >> 5] >> (i & 31)) & 1))
                    sp = 1;
                for (b = 0; b < s_transfer_m->fN[i] && !sp; b++) {
                    u32 g = (u32)s_transfer_m->fOff[i] + (u32)b;
                    if (g < s_transfer.nFp && g < (u32)s_transfer_cap_c * 32u && ((s_transfer_m->dirty[g >> 5] >> (g & 31)) & 1))
                        sp = 1;
                }
            }
            if (!sp)
                s_transfer_late_done = 1;
            coop_log(253, s_transfer_repair, sp, s_transfer.nLost);
        }
        for (i = 1; i < s_transfer.nMap; i++) { /* the numbers, in order (coop_transfer_map_uid) */
            u32 s = s_transfer_m->mapS[i], dd = s_transfer_m->mapD[i];
            for (j = i; j > 0 && s_transfer_m->mapS[j - 1] > s; j--) {
                s_transfer_m->mapS[j] = s_transfer_m->mapS[j - 1];
                s_transfer_m->mapD[j] = s_transfer_m->mapD[j - 1];
            }
            s_transfer_m->mapS[j] = s;
            s_transfer_m->mapD[j] = dd;
        }
        coop_log(94, s_transfer.manDone, s_transfer.nIdx, s_transfer.nChg);
        {   /* what the transfer leaves as it is (log 146, 147): ours that the
               newcomer never named (it lacks them, or could not fingerprint
               them), its own we lack, blocks the full queue dropped, tables full */
            int k = 0;
            for (i = 0; i < s_transfer.nIdx; i++)
                if (!((s_transfer.seen[i >> 5] >> (i & 31)) & 1) && coop_transfer_alive(i) && k++ < 6)
                    coop_log(147, 2, s_transfer_m->idxD[i], s_transfer_m->idxK[i]);
            coop_log(146, s_transfer.nNew, k, s_transfer.nLost * 10 + s_transfer.full);
            coop_log(176, s_transfer.chgPk, s_transfer_cap_c, s_transfer.nChg);
        }
    }
}
static void coop_transfer_merge_1(void);
static void coop_transfer_merge_4(const CoopTransfer *p, int aid);
static void coop_transfer_merge(void) { /* the other's parts since the last time, in order */
    coop_transfer_gap_check();
    while (s_transfer.on) { /* (kept until the transfer is on) */
        OSIntrMode e = OS_DisableInterrupts();
        int aid;
        if (s_transfer_qr == s_transfer_qw) {
            OS_RestoreInterrupts(e);
            return;
        }
        coop_copy(&s_transfer_q[s_transfer_qr & (COOP_WX_Q - 1)], &s_transfer_in, sizeof(CoopTransfer));
        aid = s_transfer_qa[s_transfer_qr & (COOP_WX_Q - 1)];
        s_transfer_qr++;
        OS_RestoreInterrupts(e);
        if (s_four)
            coop_transfer_merge_4(&s_transfer_in, aid);
        else
            coop_transfer_merge_1();
    }
}
#else /* COOP_NOLS: no world transfer (late_arrival.inc) */
#if COOP_LOG
extern "C" s32 coop_transfer_end_frame(void) { return -1000; } /* (coop_spawn.cpp's probe: no transfer ends) */
#endif
#endif /* COOP_NOLS */
