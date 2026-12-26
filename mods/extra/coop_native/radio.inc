/* coop_native.cpp's part: the link: the whole blob, the radio's losses, the sends and the receive. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* The whole blob (coop_blob_step) in the bulk room whenever the world
   transfer does not use it: the other has it from one packet, not from ~46
   frames of echoH parts (those still go: the transfer's time, an old peer). */
typedef struct CoopBlobPacket {
    u8 magic, ver, pad0, pad1; /* 'B', the blob's version (s_blob.meVer) */
    u32 ctl;                   /* its control part (coop_blob_control) */
    u8 d[93];                  /* s_blob.me (COOP_BLOB_PARTS * 3) */
    u8 pad2[3];
    u32 sum;                   /* coop_blob_sum: transfer bytes are never taken for one */
} CoopBlobPacket;
typedef char CoopBlobPacketFits[sizeof(CoopBlobPacket) == 108 && sizeof(CoopBlobPacket) <= COOP_BULK ? 1 : -1];
static CoopBlobPacket s_blob_send, s_blob_packet, s_blob_recv; /* ours, the other's last good one, the interrupt's scratch */
static volatile u8 s_blob_packet_new;
#if COOP_PERF
/* the radio's losses (logs 27/28, every 256 blob steps): the other's packets
   and the longest gap between two; MP exchanges done and failed (TIMEOUT,
   SEND_FAILED...), and the vcount range they end at (the slot's phase) */
static volatile u16 s_recv_perf_n, s_recv_gap, s_mp_ok, s_mp_err, s_mp_vcount_0 = 999, s_mp_vcount_1, s_pace_t;
static volatile u32 s_recv_t;
static void coop_radio_perf(void) {
    OSIntrMode e;
    if (++s_pace_t < 256)
        return;
    s_pace_t = 0;
    coop_log(27, s_recv_perf_n, s_recv_gap, s_mp_err);
    coop_log(28, s_mp_ok, (s_mp_vcount_0 > 999 ? 999 : s_mp_vcount_0) * 1000 + s_mp_vcount_1, 0);
    e = OS_DisableInterrupts();
    s_recv_perf_n = s_recv_gap = s_mp_ok = s_mp_err = s_mp_vcount_1 = 0;
    s_mp_vcount_0 = 999;
    OS_RestoreInterrupts(e);
}
#endif
/* WM_StartMPEx's callback (coop_on_start_mp in mods/Link.cpp jumps here) */
extern "C" void coop_on_start_mpx(void *arg) {
    const WMStartMPCallback *cb = (const WMStartMPCallback *)arg;
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
#if COOP_PERF
    if (cb->state == WM_STATECODE_MPEND_IND || cb->state == WM_STATECODE_MP_IND) {
        u16 vc = REG_VCOUNT;
        if (cb->errcode != WM_ERRCODE_SUCCESS)
            s_mp_err++;
        else
            s_mp_ok++;
        if (vc < s_mp_vcount_0)
            s_mp_vcount_0 = vc;
        if (vc > s_mp_vcount_1)
            s_mp_vcount_1 = vc;
    }
#endif
    if (rt == 0 || cb->errcode != WM_ERRCODE_SUCCESS)
        return;
    if (cb->state == WM_STATECODE_MP_START) {
        rt->sendBusy = 0;
        rt->wmState = COOP_WM_RUNNING;
        if (rt->isHost)
            rt->connectedMask |= COOP_HOST_BIT;
        else if (rt->localAid < COOP_MAX_PLAYERS)
            rt->connectedMask |= (u8)(1u << rt->localAid);
    }
}
static u32 coop_blob_sum(const CoopBlobPacket *k) {
    const u32 *w = (const u32 *)(const void *)k;
    u32 s = COOP_SEED, i;
    for (i = 0; i < (sizeof(CoopBlobPacket) - 4) / 4; i++)
        s = (s << 5 | s >> 27) + w[i];
    return s;
}
/* the link's sends: the parent's players[1] (an echo the child never
   reads), the child's tail */
extern "C" void coop_send_echo(const void *src, void *dst, unsigned int n) {
#if !COOP_NOLS
    if (s_transfer_bulk)
        MI_CpuCopy8((const u8 *)&s_transfer_send + COOP_WX_EM, dst, COOP_BULK);
    else
#endif
    if (s_blob_send.magic == 'B')
        MI_CpuCopy8(&s_blob_send, dst, sizeof(s_blob_send));
    else
        MI_CpuCopy8(src, dst, n);
}
extern "C" void coop_send_tail(const void *src, void *dst, unsigned int n) {
    coop_copy(src, dst, n);
#if COOP_NOLS /* (no transfer: the bulk room is the blob's, or zeros) */
    if (s_blob_send.magic == 'B')
        coop_copy(&s_blob_send, (u8 *)dst + n, sizeof(s_blob_send));
    else
        MI_CpuClear8((u8 *)dst + n, COOP_BULK);
#else
    if (!s_transfer_bulk && s_blob_send.magic == 'B')
        coop_copy(&s_blob_send, (u8 *)dst + n, sizeof(s_blob_send));
    else
        coop_copy((const u8 *)&s_transfer_send + COOP_WX_EM, (u8 *)dst + n, COOP_BULK);
#endif
}
/* the link's receive (wireless interrupt): the other's 296 bytes kept whole,
   each packet's in the queue (a frame can bring two) */
extern "C" void coop_recv_4(const WMPortRecvCallback *cb); /* (coop_four.cpp) */
#if !COOP_NOLS
static u32 s_hold_recv;
#endif
extern "C" int coop_aid_in(int aid);
extern "C" void coop_on_port_recv_x(void *arg) {
    const WMPortRecvCallback *cb = (const WMPortRecvCallback *)arg;
    const void *em, *bulk;
    s_recv_n++;
    coop_on_port_recv(arg);
    if (cb->errcode != WM_ERRCODE_SUCCESS || cb->state != WM_STATECODE_PORT_RECV || cb->data == 0)
        return;
    if (cb->aid >= 1 && !coop_aid_in(cb->aid))
        return; /* (a guest of another version, being disconnected: coop_four.cpp coop_host_child_in) */
#if COOP_STATS
    s_recv_tick[cb->aid & (COOP_MAX_PLAYERS - 1)] = (u32)OS_GetTick();
#endif
    if (coop_four()) { /* the 4-player packets (coop_four.cpp) */
        coop_recv_4(cb);
        return;
    }
    if (cb->aid >= 1) { /* from the child: we are the parent */
        const CoopChildPacket *k = (const CoopChildPacket *)(const void *)cb->data;
        if (cb->length < sizeof(CoopChildPacket) || k->st.magic != COOP_PKT_CHILD)
            return;
        em = k->st.em;
        bulk = k->bulk;
    } else {
        const CoopParentBroadcast *b = (const CoopParentBroadcast *)(const void *)cb->data;
        if (cb->length < sizeof(CoopParentBroadcast) || b->magic != COOP_PKT_PARENT)
            return;
        em = b->players[0].em;
        bulk = &b->players[1];
    }
    coop_net_recv(); /* the link icon's counts (coop_net.cpp) */
#if COOP_PERF
    {   /* (log 27) packets of the other's in a session, the longest gap
           between two (vblanks, rounded: 1 every vblank, 2 one lost) */
        u32 t = (u32)OS_GetTick(), g = (t - s_recv_t + 4369) / 8738;
        s_recv_t = t;
        if (coop_native_running()) { /* (outside one: a packet a frame) */
            s_recv_perf_n++;
            if (g > s_recv_gap && g < 600)
                s_recv_gap = (u16)g;
        }
    }
#endif
    {   /* its whole blob, when the bulk room is not the transfer's chunk */
#if COOP_NOLS /* (no lockstep: the bulk room never holds a transfer chunk) */
        if (*(const u8 *)bulk == 'B') {
#else
        const u8 *e = (const u8 *)em;
        if (!(e[0] == 'W' && (e[6] | e[7] << 8) != 65535 && (e[14] | e[15] << 8) > COOP_WX_EM - COOP_WX_HDR) &&
            *(const u8 *)bulk == 'B') {
#endif
            coop_copy(bulk, &s_blob_recv, sizeof(s_blob_recv));
            if (s_blob_recv.sum == coop_blob_sum(&s_blob_recv)) {
                coop_copy(&s_blob_recv, &s_blob_packet, sizeof(s_blob_packet));
                s_blob_packet_new = 1;
            }
        }
    }
#if !COOP_NOLS
    if ((u8)(s_transfer_qw - s_transfer_qr) >= COOP_WX_Q)
        s_transfer_qr++; /* full: the oldest goes (the main thread moves it with interrupts off) */
    {
        CoopTransfer *d = &s_transfer_q[s_transfer_qw & (COOP_WX_Q - 1)];
        coop_copy(em, d, COOP_WX_EM);
        coop_copy(bulk, (u8 *)d + COOP_WX_EM, COOP_BULK);
    }
    s_transfer_qw++;
#endif
}
#if !COOP_NOLS
static int coop_transfer_acked(u16 k) {
    u16 d = (u16)(k - s_transfer.txAck);
    return d >= 32768 || (d != 0 && d <= 16 && ((s_transfer.txSack >> (d - 1)) & 1));
}
#endif
