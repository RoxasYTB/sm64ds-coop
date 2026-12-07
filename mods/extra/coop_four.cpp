/* sm64ds-coop: the 4-player mode's link (host + up to 3 children). A
   mods/extra file (no retail slot).
   The host picks the mode: R held on its co-op save file. It then uses its
   own game id (COOP_GGID4_LO: a 2-player host or build never pairs with
   it), maxEntry 3 and compact packets; the 2-player mode keeps the v1.1
   link byte for byte (mods/unit0203d7b8.cpp, coop_native.cpp).
   Children hear only the host, so the host relays: every packet of its
   carries every console's lockstep record (CoopLs4, by aid), each with the
   newest input frame its console holds of every other (ack). A player
   state (CoopPlayerState, 200 bytes) travels in 48-byte slices, one per
   packet: a child sends its own in turn, the host relays everyone's (its
   own too) in turn, so rt->peers[aid] fills on every console (level, area,
   character, position for the minimap; a few frames late). The host's
   plan (CoopPlan, coop_native.cpp) says which consoles form a session.
     child  (COOP_C4 180): magic, aid, seq | CoopLs4 | slice
     parent (COOP_P4 512): magic, mask, seq | CoopLs4[4] | plan | slice
   While a world transfer runs, the frame's second packet carries its
   parts instead (CoopWx's 24-byte head and up to COOP_WX4_DATA bytes):
     child  WXC: magic, aid, seq | its part
     parent WXP: magic, n, seq | n x (aid, length, part): its own and the
                 newest of each child's (a chunk relayed once, heads always)
   Sizes: MP 330 + 4 (512 + 38) + 3 (112 + 4 (180 + 32)) = 5410 us of the
   5600; the parent's receive buffer 2 x ((8 + 3 (12 + 180) + 31) & ~31) =
   0x4c0, the runtime's. */
#include "types.h"
#include "coop.h"
#include "coop_rt.h"
#include "nitro/os/interrupt.h"
#include "nitro/os/system.h"
#include "private/wm_views.h"
#include "nitro/mi/memory.h"
#include "nitro/wm/wm.h"
#include "nitro/wm/wm_api.h"
#include "nitro/pad/pad.h"
extern "C" {
extern void *data_020a0f7c; /* the link runtime */
void Coop_OnSendDoneX(void *arg); /* coop_pace.cpp: every link send's end */
void DC_FlushRange(const void *startAddr, u32 nBytes);
u8 Coop_NsAckOf(int aid); /* coop_native.cpp: the newest input frame of aid's we hold (low byte) */
void Coop_NsLs4X(CoopLs4X *x);       /* ...what rides along our record */
void Coop_NsPlanMake(CoopPlan *pl);  /* ...the host's plan, this frame */
void Coop_WxIn4(int aid, const u8 *w, int len); /* ...a console's transfer part (wireless interrupt) */
}
#define COOP_SL 16 /* a slice's bytes */
#define COOP_SLN ((sizeof(CoopPlayerState) + COOP_SL - 1) / COOP_SL)
typedef struct CoopSlice {
    u8 aid;       /* whose state (0xff: none) */
    u8 idx;       /* which slice: bytes idx * COOP_SL.. */
    u8 pad[2];
    u8 d[COOP_SL];
} CoopSlice;      /* 20 bytes */
typedef struct CoopPk4Child {
    u8 magic;     /* COOP_PKT4_CHILD */
    u8 aid;
    u16 seq;
    CoopLs4 ls;
    CoopSlice sl;
    u8 spare[COOP_C4 - 4 - sizeof(CoopLs4) - sizeof(CoopSlice)];
} CoopPk4Child;
typedef struct CoopPk4Parent {
    u8 magic;     /* COOP_PKT4_PARENT */
    u8 mask;      /* connected aids, bit 6 the start prompt open, bit 7 started (the 2-player broadcast's) */
    u16 seq;
    CoopLs4 ls[COOP_MAX_PLAYERS];
    CoopPlan plan;
    CoopSlice sl;
} CoopPk4Parent;
#define COOP_WX4_HEAD 24
#define COOP_WX4_PART (COOP_C4 - 4) /* a part: head + data */
typedef struct CoopPk4WxC {
    u8 magic;     /* COOP_PKT4_WXC */
    u8 aid;
    u16 seq;
    u8 w[COOP_WX4_PART];
} CoopPk4WxC;
typedef char CoopPk4WxCOk[sizeof(CoopPk4WxC) == COOP_C4 ? 1 : -1];
typedef char CoopWx4DataOk[COOP_WX4_PART - COOP_WX4_HEAD == COOP_WX4_DATA ? 1 : -1];
typedef char CoopPk4ChildOk[sizeof(CoopPk4Child) == COOP_C4 ? 1 : -1];
typedef char CoopPk4ParentOk[sizeof(CoopPk4Parent) == COOP_P4 ? 1 : -1];
typedef char CoopPk4TxOk[COOP_P4 <= sizeof(((CoopRuntime *)0)->txBuf) ? 1 : -1];

#define COOP_RT ((CoopRuntime *)data_020a0f7c)

/* every console's newest record, by aid (the wireless IRQ writes them) */
static CoopLs4 sRx4[COOP_MAX_PLAYERS];
static u8 sSlOut, sSlAid; /* the next slice we send: its index, whose (host: rotates over aids) */

/* ---- the mode ---- */
static u8 sFourWant; /* R held on the co-op save select (Coop_FourMenu) */
extern "C" void Coop_FourMenu(void) {
    sFourWant = (PAD_Read() & PAD_BUTTON_R) != 0;
}
extern "C" int Coop_WantFour(void) {
    return sFourWant;
}
extern "C" int Coop_Four(void) {
    const CoopRuntime *rt = COOP_RT;
    return rt != 0 && rt->active && rt->four;
}

/* ---- the lockstep records ---- */
/* aid's newest record, its ack ours (a member's: Coop_NsRxOf) */
extern "C" const CoopLs *Coop_Rx4Ls(int aid) {
    return &sRx4[aid & (COOP_MAX_PLAYERS - 1)].ls;
}
static void Coop_Ls4Out(CoopLs4 *o) {
    int a;
    MI_CpuCopy8(&COOP_RT->txEnemies, &o->ls, sizeof(CoopLs));
    for (a = 0; a < COOP_MAX_PLAYERS; a++)
        o->ack[a] = Coop_NsAckOf(a);
    Coop_NsLs4X(&o->x);
}
/* what rides along aid's newest record (the transfer's apply counts, its age) */
extern "C" const CoopLs4X *Coop_Rx4X(int aid) {
    return &sRx4[aid & (COOP_MAX_PLAYERS - 1)].x;
}
/* ---- the host's plan (the host: made each send; a child: the host's newest) ---- */
static CoopPlan sPlan4;
extern "C" const CoopPlan *Coop_Plan4(void) {
    return &sPlan4;
}
static void Coop_Ls4In(int aid, const CoopLs4 *in) {
    CoopLs4 *r = &sRx4[aid & (COOP_MAX_PLAYERS - 1)];
    MI_CpuCopy8(in, r, sizeof(CoopLs4));
    r->ls.ack = in->ack[COOP_RT->localAid & (COOP_MAX_PLAYERS - 1)];
}

/* ---- the player states ---- */
static void Coop_SliceOut(CoopSlice *sl, int aid) {
    const CoopRuntime *rt = COOP_RT;
    const u8 *st = aid == rt->localAid ? (const u8 *)&rt->localState : (const u8 *)&rt->peers[aid];
    u32 o = (u32)sSlOut * COOP_SL, n = sizeof(CoopPlayerState) - o;
    sl->aid = (u8)aid;
    sl->idx = sSlOut;
    MI_CpuCopy8(st + o, sl->d, n < COOP_SL ? n : COOP_SL);
}
static void Coop_SliceIn(const CoopSlice *sl) {
    CoopRuntime *rt = COOP_RT;
    u32 o, n;
    if (sl->aid >= COOP_MAX_PLAYERS || sl->aid == rt->localAid || sl->idx >= COOP_SLN)
        return;
    o = (u32)sl->idx * COOP_SL;
    n = sizeof(CoopPlayerState) - o;
    MI_CpuCopy8(sl->d, (u8 *)&rt->peers[sl->aid] + o, n < COOP_SL ? n : COOP_SL);
}
/* the next slice: ours in turn (child); every connected console's in turn (host) */
static int Coop_SliceNext(void) {
    const CoopRuntime *rt = COOP_RT;
    int aid = rt->localAid;
    if (++sSlOut >= COOP_SLN) {
        sSlOut = 0;
        if (rt->isHost) {
            int k;
            for (k = 1; k <= COOP_MAX_PLAYERS; k++) {
                int a = (sSlAid + k) & (COOP_MAX_PLAYERS - 1);
                if (rt->connectedMask & (1u << a)) {
                    sSlAid = (u8)a;
                    break;
                }
            }
        }
    }
    if (rt->isHost)
        aid = sSlAid;
    return aid;
}

/* ---- the frame's send (Coop_Tick in mods/unit0203d7b8.cpp, the 4-player mode) ---- */
extern "C" int Coop_Tx4Len(void) {
    return COOP_RT->isHost ? COOP_P4 : COOP_C4;
}
static u16 sSeq4;
extern "C" void Coop_Wx4Tick(void);
extern "C" void Coop_Tx4(void) {
    CoopRuntime *rt = COOP_RT;
    u16 mask;
    int len;
    if (rt->isHost) {
        CoopPk4Parent *o = (CoopPk4Parent *)(void *)rt->txBuf;
        int a;
        mask = (u16)(rt->connectedMask & 0x0e);
        Coop_Wx4Tick();
        if (mask == 0)
            return;
        o->magic = COOP_PKT4_PARENT;
        o->mask = (u8)(rt->connectedMask | (rt->started << 7) | (rt->hostAsking << 6));
        o->seq = ++sSeq4;
        Coop_Ls4Out(&o->ls[0]);
        for (a = 1; a < COOP_MAX_PLAYERS; a++) {
            OSIntrMode e = OS_DisableInterrupts();
            if (rt->connectedMask & (1u << a))
                MI_CpuCopy8(&sRx4[a], &o->ls[a], sizeof(CoopLs4));
            else
                MI_CpuClear8(&o->ls[a], sizeof(CoopLs4));
            OS_RestoreInterrupts(e);
        }
        Coop_NsPlanMake(&sPlan4);
        MI_CpuCopy8(&sPlan4, &o->plan, sizeof(CoopPlan));
        Coop_SliceOut(&o->sl, Coop_SliceNext());
        len = COOP_P4;
    } else {
        CoopPk4Child *o = (CoopPk4Child *)(void *)rt->txBuf;
        rt->localState.magic = COOP_PKT_CHILD;
        rt->localState.flags |= COOP_FLAG_ACTIVE;
        mask = 0x0001;
        o->magic = COOP_PKT4_CHILD;
        o->aid = rt->localAid;
        o->seq = ++sSeq4;
        Coop_Ls4Out(&o->ls);
        Coop_SliceOut(&o->sl, Coop_SliceNext());
        len = COOP_C4;
    }
    DC_FlushRange(rt->txBuf, (u32)len);
    rt->sendBusy = 1;
    if (WM_SetMPDataToPort(Coop_OnSendDoneX, (const u16 *)rt->txBuf, (u16)len, mask, COOP_PORT,
                           WM_PRIORITY_NORMAL) != WM_ERRCODE_OPERATING)
        rt->sendBusy = 0;
}

/* ---- the world transfer's parts (the frame's second packet) ----
   The host keeps each child's newest part and sends them all on, with its
   own, in its second packet: a part's chunk once, its head (the acks, the
   end) every time, for a second after it came. */
#define COOP_WX4_KEEP 60
static u8 sWxR[COOP_MAX_PLAYERS][COOP_WX4_PART]; /* host: by aid, the newest part */
static u8 sWxRLen[COOP_MAX_PLAYERS], sWxRNew[COOP_MAX_PLAYERS];
static u8 sWxRAge[COOP_MAX_PLAYERS] = {0xff, 0xff, 0xff, 0xff};
static u16 sWxSeq;
static u16 Coop_Wx4Len(const u8 *w) { /* its data's length, from the head (CoopWx.len) */
    return (u16)(w[14] | w[15] << 8);
}
static void Coop_WxRelayIn(int aid, const u8 *w, int len) { /* (host, interrupt) */
    int n = COOP_WX4_HEAD + Coop_Wx4Len(w);
    if (n > len || n > COOP_WX4_PART)
        return;
    MI_CpuCopy8(w, sWxR[aid], (u32)n);
    sWxRLen[aid] = (u8)n;
    sWxRNew[aid] = 1;
    sWxRAge[aid] = 0;
    Coop_WxIn4(aid, w, n);
}
static void Coop_WxPartsIn(const void *data, int len) { /* (child, interrupt) */
    const u8 *d = (const u8 *)data;
    int at = 4, k, n = d[1];
    for (k = 0; k < n && at + 2 + COOP_WX4_HEAD <= len; k++) {
        int aid = d[at], l = d[at + 1];
        if (at + 2 + l > len || l < COOP_WX4_HEAD)
            return;
        if (aid < COOP_MAX_PLAYERS && aid != COOP_RT->localAid)
            Coop_WxIn4(aid, d + at + 2, l);
        at += 2 + l;
    }
}
/* the frame's second packet from our part (w: head + data, len bytes):
   its length (coop_native.cpp Coop_WxBuildB) */
extern "C" int Coop_Wx4Pack(u8 *b, const u8 *w, int len) {
    CoopRuntime *rt = COOP_RT;
    if (len > COOP_WX4_PART)
        len = COOP_WX4_HEAD;
    if (!rt->isHost) {
        CoopPk4WxC *o = (CoopPk4WxC *)(void *)b;
        o->magic = COOP_PKT4_WXC;
        o->aid = rt->localAid;
        o->seq = ++sWxSeq;
        MI_CpuCopy8(w, o->w, (u32)len);
        return 4 + len;
    }
    {
        int at = 4, a, n = 0;
        b[0] = COOP_PKT4_WXP;
        b[2] = (u8)++sWxSeq;
        b[3] = (u8)(sWxSeq >> 8);
        if (w != 0 && len >= COOP_WX4_HEAD) {
            b[at] = 0;
            b[at + 1] = (u8)len;
            MI_CpuCopy8(w, b + at + 2, (u32)len);
            at += 2 + len;
            n++;
        }
        for (a = 1; a < COOP_MAX_PLAYERS; a++) {
            OSIntrMode e = OS_DisableInterrupts();
            int l = sWxRLen[a];
            if (sWxRAge[a] < COOP_WX4_KEEP && (rt->connectedMask & (1u << a)) && l >= COOP_WX4_HEAD) {
                if (!sWxRNew[a] || at + 2 + l > COOP_P4)
                    l = COOP_WX4_HEAD; /* its chunk went before (or no room): the head */
                if (at + 2 + l <= COOP_P4) {
                    b[at] = (u8)a;
                    b[at + 1] = (u8)l;
                    MI_CpuCopy8(sWxR[a], b + at + 2, (u32)l);
                    if (l == COOP_WX4_HEAD) { /* (no chunk in it) */
                        b[at + 2 + 6] = b[at + 2 + 7] = 0xff; /* seq */
                        b[at + 2 + 14] = b[at + 2 + 15] = 0;  /* len */
                    } else {
                        sWxRNew[a] = 0;
                    }
                    at += 2 + l;
                    n++;
                }
            }
            OS_RestoreInterrupts(e);
        }
        b[1] = (u8)n;
        return n != 0 ? at : 0;
    }
}
/* once a frame: the host's parts age */
extern "C" void Coop_Wx4Tick(void) {
    int a;
    for (a = 0; a < COOP_MAX_PLAYERS; a++)
        if (sWxRAge[a] < 0xff)
            sWxRAge[a]++;
}
/* the host has a part to send on (its second packet is worth it) */
extern "C" int Coop_Wx4Pending(void) {
    int a;
    for (a = 1; a < COOP_MAX_PLAYERS; a++)
        if (sWxRAge[a] < COOP_WX4_KEEP && (COOP_RT->connectedMask & (1u << a)))
            return 1;
    return 0;
}

/* ---- the receive (Coop_OnPortRecvX, the wireless interrupt) ---- */
extern "C" void Coop_NetRx(void);
extern "C" void Coop_Rx4(const WMPortRecvCallback *cb) {
    CoopRuntime *rt = COOP_RT;
    if (rt->isHost) {
        const CoopPk4Child *k = (const CoopPk4Child *)(const void *)cb->data;
        if (cb->aid < 1 || cb->aid >= COOP_MAX_PLAYERS)
            return;
        if (k->magic == COOP_PKT4_WXC && cb->length >= 4 + COOP_WX4_HEAD) {
            Coop_WxRelayIn(cb->aid, ((const CoopPk4WxC *)(const void *)k)->w, cb->length - 4);
            rt->rxAge = 0;
            Coop_NetRx();
            return;
        }
        if (cb->length < COOP_C4 || k->magic != COOP_PKT4_CHILD)
            return;
        Coop_Ls4In(cb->aid, &k->ls);
        if (k->sl.aid == cb->aid) /* (its own state only) */
            Coop_SliceIn(&k->sl);
        rt->peers[cb->aid].magic = COOP_PKT_CHILD;
        rt->connectedMask |= (u8)(1u << cb->aid);
        rt->rxAge = 0;
    } else {
        const CoopPk4Parent *b = (const CoopPk4Parent *)(const void *)cb->data;
        int a;
        if (cb->aid != 0)
            return;
        if (b->magic == COOP_PKT4_WXP) {
            Coop_WxPartsIn(cb->data, cb->length);
            rt->rxAge = 0;
            Coop_NetRx();
            return;
        }
        if (cb->length < COOP_P4 || b->magic != COOP_PKT4_PARENT)
            return;
        rt->connectedMask = (u8)(b->mask & 0x3f);
        rt->hostAsking = (u8)((b->mask >> 6) & 1);
        rt->hostStarted = (u8)(b->mask >> 7);
        rt->rxAge = 0;
        for (a = 0; a < COOP_MAX_PLAYERS; a++)
            if (a != rt->localAid)
                Coop_Ls4In(a, &b->ls[a]);
        MI_CpuCopy8(&b->plan, &sPlan4, sizeof(CoopPlan));
        Coop_SliceIn(&b->sl);
    }
    Coop_NetRx(); /* the link icon's counts (coop_net.cpp) */
}

/* ---- each console's character in the host's save file ----
   0x41 the host's (the game's own); 0x43 the guests': aid 1 bit 7 (known)
   and bits 0-1, as in the 2-player mode; aid 2 bits 2-3 and aid 3 bits 4-5,
   stored ^ 3 so a file that never had them reads Yoshi (an unknown aid 1's
   default). The seats of the lobby go in aid order over the consoles here. */
#include "SaveBlock.h"
extern "C" int Coop_SavedCharOf(const u8 *f, int aid) {
    if (aid <= 0)
        return f[0x41] & 3;
    if (aid == 1)
        return (f[0x43] & 0x80) ? (f[0x43] & 3) : 3;
    return ((f[0x43] >> (2 * aid - 2)) & 3) ^ 3;
}
/* the guests' real characters (param1), the host once they play */
extern "C" void Coop_SaveGuestChars(CoopRuntime *rt) {
    u8 *f = (u8 *)&gSaveBlock.file;
    u8 v = f[0x43];
    int a;
    if (rt->peers[1].flags & COOP_FLAG_IN_STAGE)
        v = (u8)((v & ~0x83) | 0x80 | (rt->peers[1].character & 3));
    for (a = 2; a < COOP_MAX_PLAYERS; a++)
        if ((rt->connectedMask & (1u << a)) && (rt->peers[a].flags & COOP_FLAG_IN_STAGE))
            v = (u8)((v & ~(3u << (2 * a - 2))) | (((rt->peers[a].character & 3) ^ 3u) << (2 * a - 2)));
    f[0x43] = v;
}
/* the aid seated at lobby seat `seat` (-1: none) */
extern "C" int Coop_SeatAid(int seat) {
    const CoopRuntime *rt = COOP_RT;
    int a, n = 0;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        if (a != rt->localAid && !(rt->connectedMask & (1u << a)))
            continue;
        if (n == seat)
            return a;
        n++;
    }
    return -1;
}
/* this console's own saved character (the host's file: ours, or the one the
   host sent), -1 not known yet */
extern "C" int Coop_MyLobbyChar(void) {
    const CoopRuntime *rt = COOP_RT;
    const u8 *f;
    if (rt == 0)
        return -1;
    if (rt->isHost)
        f = (const u8 *)&gSaveBlock.file;
    else if (rt->peers[0].magic != 0)
        f = (const u8 *)&rt->peers[0].fx;
    else
        return -1;
    return Coop_SavedCharOf(f, rt->localAid);
}
