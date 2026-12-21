/* coop_native.cpp's part: the link: the whole blob, the radio's losses, the sends and the receive. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* The whole blob (Coop_BlobStep) in the bulk room whenever the world
   transfer does not use it: the other has it from one packet, not from ~46
   frames of echoH parts (those still go: the transfer's time, an old peer). */
typedef struct CoopBlobPk {
    u8 magic, ver, pad0, pad1; /* 'B', the blob's version (sBl.meVer) */
    u32 ctl;                   /* its control part (Coop_BlobCtl) */
    u8 d[93];                  /* sBl.me (COOP_BLOB_PARTS * 3) */
    u8 pad2[3];
    u32 sum;                   /* Coop_BlobSum: transfer bytes are never taken for one */
} CoopBlobPk;
typedef char CoopBlobPkFits[sizeof(CoopBlobPk) == 108 && sizeof(CoopBlobPk) <= COOP_BULK ? 1 : -1];
static CoopBlobPk sBlTx, sBlPk, sBlRx; /* ours, the other's last good one, the interrupt's scratch */
static volatile u8 sBlPkNew;
#if COOP_PERF
/* the radio's losses (logs 27/28, every 256 blob steps): the other's packets
   and the longest gap between two; MP exchanges done and failed (TIMEOUT,
   SEND_FAILED...), and the vcount range they end at (the slot's phase) */
static volatile u16 sRxPfN, sRxGap, sMpOk, sMpErr, sMpVc0 = 999, sMpVc1, sPcT;
static volatile u32 sRxT;
static void Coop_RadioPf(void) {
    OSIntrMode e;
    if (++sPcT < 256)
        return;
    sPcT = 0;
    Coop_Log(27, sRxPfN, sRxGap, sMpErr);
    Coop_Log(28, sMpOk, (sMpVc0 > 999 ? 999 : sMpVc0) * 1000 + sMpVc1, 0);
    e = OS_DisableInterrupts();
    sRxPfN = sRxGap = sMpOk = sMpErr = sMpVc1 = 0;
    sMpVc0 = 999;
    OS_RestoreInterrupts(e);
}
#endif
/* WM_StartMPEx's callback (Coop_OnStartMP in mods/Link.cpp jumps here) */
extern "C" void Coop_OnStartMPX(void *arg) {
    const WMStartMPCallback *cb = (const WMStartMPCallback *)arg;
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
#if COOP_PERF
    if (cb->state == WM_STATECODE_MPEND_IND || cb->state == WM_STATECODE_MP_IND) {
        u16 vc = REG_VCOUNT;
        if (cb->errcode != WM_ERRCODE_SUCCESS)
            sMpErr++;
        else
            sMpOk++;
        if (vc < sMpVc0)
            sMpVc0 = vc;
        if (vc > sMpVc1)
            sMpVc1 = vc;
    }
#endif
    if (rt == 0 || cb->errcode != WM_ERRCODE_SUCCESS)
        return;
    if (cb->state == WM_STATECODE_MP_START) {
        rt->sendBusy = 0;
        rt->wmState = COOP_WM_RUNNING;
        if (rt->isHost)
            rt->connectedMask |= 0x01;
        else if (rt->localAid < COOP_MAX_PLAYERS)
            rt->connectedMask |= (u8)(1u << rt->localAid);
    }
}
static u32 Coop_BlobSum(const CoopBlobPk *k) {
    const u32 *w = (const u32 *)(const void *)k;
    u32 s = COOP_SEED, i;
    for (i = 0; i < (sizeof(CoopBlobPk) - 4) / 4; i++)
        s = (s << 5 | s >> 27) + w[i];
    return s;
}
/* the link's sends: the parent's players[1] (an echo the child never
   reads), the child's tail */
extern "C" void Coop_TxEcho(const void *src, void *dst, unsigned int n) {
    if (sWxBulk)
        MI_CpuCopy8((const u8 *)&sWxTx + COOP_WX_EM, dst, COOP_BULK);
    else if (sBlTx.magic == 'B')
        MI_CpuCopy8(&sBlTx, dst, sizeof(sBlTx));
    else
        MI_CpuCopy8(src, dst, n);
}
extern "C" void Coop_TxTail(const void *src, void *dst, unsigned int n) {
    Coop_Cpy(src, dst, n);
    if (!sWxBulk && sBlTx.magic == 'B')
        Coop_Cpy(&sBlTx, (u8 *)dst + n, sizeof(sBlTx));
    else
        Coop_Cpy((const u8 *)&sWxTx + COOP_WX_EM, (u8 *)dst + n, COOP_BULK);
}
/* the link's receive (wireless interrupt): the other's 296 bytes kept whole,
   each packet's in the queue (a frame can bring two) */
extern "C" void Coop_Rx4(const WMPortRecvCallback *cb); /* (coop_four.cpp) */
static u32 sHoldRx;
extern "C" int Coop_AidIn(int aid);
extern "C" void Coop_OnPortRecvX(void *arg) {
    const WMPortRecvCallback *cb = (const WMPortRecvCallback *)arg;
    const void *em, *bulk;
    sRxN++;
    Coop_OnPortRecv(arg);
    if (cb->errcode != WM_ERRCODE_SUCCESS || cb->state != WM_STATECODE_PORT_RECV || cb->data == 0)
        return;
    if (cb->aid >= 1 && !Coop_AidIn(cb->aid))
        return; /* (a guest of another version, being disconnected: coop_four.cpp Coop_HostChildIn) */
#if COOP_STATS
    sRxTick[cb->aid & (COOP_MAX_PLAYERS - 1)] = (u32)OS_GetTick();
#endif
    if (Coop_Four()) { /* the 4-player packets (coop_four.cpp) */
        Coop_Rx4(cb);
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
    Coop_NetRx(); /* the link icon's counts (coop_net.cpp) */
#if COOP_PERF
    {   /* (log 27) packets of the other's in a session, the longest gap
           between two (vblanks, rounded: 1 every vblank, 2 one lost) */
        u32 t = (u32)OS_GetTick(), g = (t - sRxT + 4369) / 8738;
        sRxT = t;
        if (Coop_NativeRunning()) { /* (outside one: a packet a frame) */
            sRxPfN++;
            if (g > sRxGap && g < 600)
                sRxGap = (u16)g;
        }
    }
#endif
    {   /* its whole blob, when the bulk room is not the transfer's chunk */
        const u8 *e = (const u8 *)em;
        if (!(e[0] == 'W' && (e[6] | e[7] << 8) != 65535 && (e[14] | e[15] << 8) > COOP_WX_EM - COOP_WX_HDR) &&
            *(const u8 *)bulk == 'B') {
            Coop_Cpy(bulk, &sBlRx, sizeof(sBlRx));
            if (sBlRx.sum == Coop_BlobSum(&sBlRx)) {
                Coop_Cpy(&sBlRx, &sBlPk, sizeof(sBlPk));
                sBlPkNew = 1;
            }
        }
    }
    if ((u8)(sWxQw - sWxQr) >= COOP_WX_Q)
        sWxQr++; /* full: the oldest goes (the main thread moves it with interrupts off) */
    {
        CoopWx *d = &sWxQ[sWxQw & (COOP_WX_Q - 1)];
        Coop_Cpy(em, d, COOP_WX_EM);
        Coop_Cpy(bulk, (u8 *)d + COOP_WX_EM, COOP_BULK);
    }
    sWxQw++;
}
static int Coop_WxAcked(u16 k) {
    u16 d = (u16)(k - sWx.txAck);
    return d >= 32768 || (d != 0 && d <= 16 && ((sWx.txSack >> (d - 1)) & 1));
}
