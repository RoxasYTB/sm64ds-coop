/* sm64ds-coop: the 4-player mode's link (host + up to 3 children). A
   mods/extra file (no retail slot).
   Every host makes this link (2 to 4 players): its own game id
   (COOP_GGID4_LO: a v1.1 host or build never pairs with it), maxEntry 3
   and compact packets.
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
#include "base_types.h"
#include "coop.h"
#include "coop_rt.h"
#include "nitro/os/os_interrupts.h"
#include "nitro/os/os_cpu_mode.h"
#include "nitro/wm/wm_internal_views.h"
#include "nitro/mi/mi_memory_ops.h"
#include "nitro/wm/wm_types.h"
#include "nitro/wm/wm_functions.h"
#include "nitro/pad/pad_input.h"
#include "engine/save/save_section.h"
#include "nitro/os/os_ticks.h"
/* MI_CpuCopy8 copies a byte a time; when both ends and the size are word
   aligned MIi_CpuCopy32 writes the same bytes (no copy here overlaps) */
static inline void Coop_Cpy(const void *s, void *d, u32 n) {
    if ((((u32)s | (u32)d | n) & 3) == 0)
        MIi_CpuCopy32(s, d, n);
    else
        MI_CpuCopy8(s, d, n);
}
extern "C" {
extern void *g_mb_segment_buffer; /* the link runtime */
void Coop_NsRxTouch(void); /* (coop_native.cpp) */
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
    u8 ai;        /* whose state << 4 | which slice (bytes idx * COOP_SL..); 0xff: none */
    u8 fl;        /* a save word's half, whole here (coop_flags.cpp): whose << 6 | half + 1 (1..24; 0 none) */
    u16 fv;       /* ...its 16 bits (half h: word h / 2 + 1, the high bits if h is odd) */
    u8 d[COOP_SL];
} CoopSlice;      /* 20 bytes */
typedef char CoopSlFits[COOP_SLN <= 15 ? 1 : -1];
#define COOP_SL_AID(sl) ((sl)->ai >> 4)
#define COOP_SL_IDX(sl) ((sl)->ai & 15)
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

#define COOP_RT ((CoopRuntime *)g_mb_segment_buffer)

/* every console's newest record, by aid (the wireless IRQ writes them) */
static CoopLs4 sRx4[COOP_MAX_PLAYERS];
static u8 sSlOut, sSlAid; /* the next slice we send: its index, whose (host: rotates over aids) */

/* ---- the mode ----
   One link for 2 to 4 players (the user's choice, 2026-12-07: one code to
   keep, not a 2-player one besides): every host makes this one. The
   2-player link's code is still there, unused, until it goes. */
extern "C" void Coop_FourMenu(void) {
}
extern "C" int Coop_WantFour(void) {
    return 1;
}
/* A host's beacon (Coop_OnScan): its protocol version (game id bytes 6-7) is
   ours, or the guest does not join it (and says so: coop_native.cpp
   Coop_VerSignal, the error screen). The solo game never scans. */
static u8 sVerBad;
static u16 sVerHost; /* (the host's, Coop_ErrorVersion) */
extern "C" u16 g_coop_proto_want;
u16 g_coop_proto_want = COOP_PROTO; /* (a variable: the lab's guest of another version pokes it) */
#define COOP_SSID_TAG0   'S'
#define COOP_SSID_TAG1   'M'
#define COOP_SSID_TAG2   'C'
#define COOP_SSID_TAG3   'P'
#define COOP_SSID_VER_LO 4
#define COOP_SSID_VER_HI 5
#define COOP_SSID_LEN    24 /* WM_SIZE_CHILD_SSID */
extern "C" u8 g_coop_child_ssid[];
extern "C" int Coop_HostVerOk(const u8 *gi) {
    if ((u16)(gi[6] | gi[7] << 8) == g_coop_proto_want) {
        g_coop_child_ssid[COOP_SSID_VER_LO] = (u8)(g_coop_proto_want & U8_MAX); /* (Coop_HostChildIn) */
        g_coop_child_ssid[COOP_SSID_VER_HI] = (u8)(g_coop_proto_want >> 8);
        sVerBad = 0;
        return 1;
    }
    if (!sVerBad)
        Coop_Log(280, gi[6] | gi[7] << 8, g_coop_proto_want, 0);
    sVerHost = (u16)(gi[6] | gi[7] << 8);
    sVerBad = 1;
    return 0;
}
extern "C" int Coop_VerBad(void) {
    return sVerBad;
}
extern "C" u16 Coop_VerHost(void) {
    return sVerHost;
}
/* The other way: a guest of another version that joins anyway (v1.3.2 and
   older check no version in the beacon; v1.3.3 joins a 0 only, so no
   v1.3.4 host). A guest of this build says its version as it connects (the
   connection's child SSID: our tag, then the version); the host lets in
   only a guest that says its own, and disconnects any other (old builds
   send 24 zero bytes) before it takes a seat: no seat in the lobby, none of
   its packets taken (Coop_AidIn). Log 284: the aid, the version it sent. */
extern "C" u8 g_coop_child_ssid[COOP_SSID_LEN];
u8 g_coop_child_ssid[COOP_SSID_LEN] = {COOP_SSID_TAG0, COOP_SSID_TAG1, COOP_SSID_TAG2, COOP_SSID_TAG3,
                                       COOP_PROTO & U8_MAX, COOP_PROTO >> 8};
typedef struct CoopParentCb { /* WMStartParentCallback (NitroSDK): its CONNECTED event */
    u16 apiid, errcode, wlCmdID, wlResult, state;
    u8 macAddress[6];
    u16 aid, reason;
    u8 ssid[COOP_SSID_LEN];
    u16 parentSize, childSize;
} CoopParentCb;
static u8 sVerRefused; /* the aids a guest of another version came in on (until one of ours does) */
extern "C" void Coop_WmEvent(int state, int aid);
extern "C" int Coop_AidIn(int aid) {
    return aid >= 1 && aid < COOP_MAX_PLAYERS && !(sVerRefused & (1 << aid));
}
extern "C" void Coop_HostChildIn(void *arg) { /* (WM callback) */
    const CoopParentCb *cb = (const CoopParentCb *)arg;
    CoopRuntime *rt = COOP_RT; /* (its caller checked it) */
    const u8 *v = cb->ssid;
    u16 ver = (u16)(v[COOP_SSID_VER_LO] | v[COOP_SSID_VER_HI] << 8);
    Coop_WmEvent(cb->state, cb->aid);
    if (rt == 0 || cb->aid < 1 || cb->aid >= COOP_MAX_PLAYERS) {
        WM_Disconnect(0, cb->aid);
        return;
    }
    if (v[0] != COOP_SSID_TAG0 || v[1] != COOP_SSID_TAG1 || v[2] != COOP_SSID_TAG2 || v[3] != COOP_SSID_TAG3 ||
        ver != g_coop_proto_want) {
        sVerRefused |= (u8)(1 << cb->aid);
        rt->connectedMask &= (u8)~(1 << cb->aid);
        Coop_Log(284, cb->aid, ver, 0);
        WM_Disconnect(0, cb->aid);
        return;
    }
    sVerRefused &= (u8)~(1 << cb->aid);
    rt->connectedMask |= (u8)(1u << cb->aid);
}
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
extern "C" int Coop_Four(void) {
    const CoopRuntime *rt = COOP_RT;
    return rt != 0 && rt->active && rt->four;
}
#pragma section ITCM end

/* ---- the lockstep records ---- */
/* aid's newest record, its ack ours (a member's: Coop_NsRxOf) */
extern "C" const CoopLs *Coop_Rx4Ls(int aid) {
    return &sRx4[aid & (COOP_MAX_PLAYERS - 1)].ls;
}
static void Coop_Ls4Out(CoopLs4 *o) {
    int a;
    /* our record where the link step writes it (Coop_TxEnemies: the host's
       is in its broadcast, a child's in txEnemies) */
    Coop_Cpy(Coop_TxEnemies(), &o->ls, sizeof(CoopLs));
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
#if COOP_STATS
/* when each console's ack of our inputs last moved on (the PING: its
   round trip ends there, not at a later copy of the same packet) */
static volatile u32 sAckTk[COOP_MAX_PLAYERS];
extern "C" u32 Coop_AckTick(int aid) {
    return sAckTk[aid & (COOP_MAX_PLAYERS - 1)];
}
#endif
/* ---- a console gone silent in a session (off, out of range) ----
   It sends a record every frame, waiting or not: none from it for
   COOP_GONE_TX of the host's sends while it ran our session, and the host
   lets it go as if it had left there. Its newest record, the frame it
   stopped at, goes on to everyone as its last one (sess 0, the same
   session's number): every console runs its player up to that frame and
   drops it after (Coop_NsDrop), the others play on. Children hear its
   records only through the host: none holds a frame of it past the
   host's. If it comes back still in that session, its records are not
   taken (the others have dropped it); it sees its own relayed record say
   it left and ends its session (Coop_Dropped4). Before: everyone waited
   10 s for its frame (log 34), then the session ended for all (3P L32). */
#define COOP_GONE_TX 20
static u8 sAge4[COOP_MAX_PLAYERS];  /* host: its sends since aid's last packet */
static u8 sDead4[COOP_MAX_PLAYERS], sDeadSess[COOP_MAX_PLAYERS], sDeadEp[COOP_MAX_PLAYERS];
static u8 sSelfMag, sSelfSess, sSelfEp; /* child: our own record as the host relays it */
#if COOP_DEBUG
static u8 sAgeMax4;
static u16 sAgeTk4;
#endif
static void Coop_Gone4Tick(void) { /* (host, each send: interrupts on) */
    const CoopRuntime *rt = COOP_RT;
    int a;
#if COOP_DEBUG
    if (++sAgeTk4 >= 600) { /* (probe, log 248: the longest silence of a live console, host sends) */
        Coop_Log(248, sAgeMax4, rt->connectedMask, 0);
        sAgeTk4 = 0;
        sAgeMax4 = 0;
    }
#endif
    for (a = 1; a < COOP_MAX_PLAYERS; a++) {
        CoopLs *r = &sRx4[a].ls;
        OSIntrMode e;
        if (!(rt->connectedMask & (1u << a)) || sDead4[a] || r->magic != 'L' || COOP_SESS(r->sess) != 1) {
            sAge4[a] = 0;
            continue;
        }
        e = OS_DisableInterrupts();
        if (sAge4[a] < 255)
            sAge4[a]++;
#if COOP_DEBUG
        if (sAge4[a] > sAgeMax4) /* (probe) the longest silence of a live console */
            sAgeMax4 = sAge4[a];
#endif
        if (sAge4[a] > COOP_GONE_TX) {
            sDead4[a] = 1;
            sDeadSess[a] = r->sess;
            sDeadEp[a] = r->epoch;
            r->sess = (u8)(r->sess & 0xf8); /* (left, its session's number kept) */
            OS_RestoreInterrupts(e);
            Coop_NsRxTouch(); /* (a receive record written here: Coop_NsMerge takes it) */
            Coop_Log(245, a, r->last, r->epoch);
            continue;
        }
        OS_RestoreInterrupts(e);
    }
}
/* we were let go (the host heard nothing of ours): our session ends here */
extern "C" int Coop_Dropped4(u8 sess, u8 epoch) {
    return !COOP_RT->isHost && sSelfMag == 'L' && sSelfEp == epoch && sSelfSess == (u8)(sess & 0xf8);
}
static void Coop_Ls4In(int aid, const CoopLs4 *in) {
    CoopLs4 *r = &sRx4[aid & (COOP_MAX_PLAYERS - 1)];
    u8 nack = in->ack[COOP_RT->localAid & (COOP_MAX_PLAYERS - 1)];
    if (COOP_RT->isHost && sDead4[aid & (COOP_MAX_PLAYERS - 1)]) {
        if (in->ls.magic == 'L' && in->ls.sess == sDeadSess[aid & (COOP_MAX_PLAYERS - 1)] && in->ls.epoch == sDeadEp[aid & (COOP_MAX_PLAYERS - 1)])
            return; /* (back, still in the session it was let go from: its last record stays) */
        sDead4[aid & (COOP_MAX_PLAYERS - 1)] = 0;
    }
#if COOP_STATS
    if ((u8)(nack - r->ls.ack) - 1u < 127u)
        sAckTk[aid & (COOP_MAX_PLAYERS - 1)] = (u32)OS_GetTick();
#endif
    Coop_Cpy(in, r, sizeof(CoopLs4));
    r->ls.ack = nack;
}

/* ---- the save's trigger words (coop_flags.cpp) ----
   The 2-player link sent them in the player state, word and number apart:
   here the state comes a slice at a time, and the two from different
   frames (or the lobby's name) ORed wrong bits into wrong words (stars,
   doors). Now a 16-bit half and its number, whole in the slice's head:
   each console sends its own in turn (24 halves); the host keeps every
   console's halves and relays them in turn with its own, one a packet.
   Taken in the interrupt into a queue; the frame ORs them into the file. */
#define COOP_FL_H 24
#define COOP_FLQ 16
static u16 sFlTab[COOP_MAX_PLAYERS][COOP_FL_H]; /* host: each console's halves as it sent them */
static u32 sFlHas[COOP_MAX_PLAYERS];             /* ...bit h: half h held */
static u8 sFlMine, sFlRel;                       /* our next half; the host's next (aid, half) relayed */
static volatile u8 sFlQw, sFlQr;
static u8 sFlQa[COOP_FLQ], sFlQh[COOP_FLQ];
static u16 sFlQv[COOP_FLQ];
#if COOP_LOG
static volatile u16 sFlRx, sFlDrop; /* (debug: log 179) halves taken, dropped (queue full) */
#endif
static int Coop_FlMineOk(void) { /* our file is the one played (not the lobby's name in the state) */
    return (COOP_RT->localState.flags & COOP_FLAG_IN_STAGE) != 0;
}
static u16 Coop_FlHalf(int h) {
    u32 v = ((const u32 *)&g_save_block.file)[h / 2 + 1];
    return (u16)((h & 1) ? v >> 16 : v);
}
static void Coop_FlOut(CoopSlice *sl) {
    const CoopRuntime *rt = COOP_RT;
    int k;
    sl->fl = 0;
    sl->fv = 0;
    if (!rt->isHost) {
        if (!Coop_FlMineOk())
            return;
        sFlMine = (u8)((sFlMine + 1) % COOP_FL_H);
        sl->fl = (u8)(rt->localAid << 6 | (sFlMine + 1));
        sl->fv = Coop_FlHalf(sFlMine);
        return;
    }
    for (k = 0; k < COOP_MAX_PLAYERS * COOP_FL_H; k++) {
        int a, h;
        sFlRel = (u8)((sFlRel + 1) % (COOP_MAX_PLAYERS * COOP_FL_H));
        a = sFlRel / COOP_FL_H;
        h = sFlRel % COOP_FL_H;
        if (a == rt->localAid) {
            if (!Coop_FlMineOk())
                continue;
            sl->fv = Coop_FlHalf(h);
        } else if (!(rt->connectedMask & (1u << a))) {
            sFlHas[a] = 0; /* (gone: a new console there sends its own) */
            continue;
        } else if (!((sFlHas[a] >> h) & 1)) {
            continue;
        } else {
            sl->fv = sFlTab[a][h];
        }
        sl->fl = (u8)(a << 6 | (h + 1));
        return;
    }
}
extern "C" void Coop_HostHalfIn(int h, u16 v);
static void Coop_FlIn(const CoopSlice *sl) { /* (wireless interrupt) */
    int h = (sl->fl & 63) - 1;
    u8 w = sFlQw;
    if (h < 0 || h >= COOP_FL_H || (sl->fl >> 6) == COOP_RT->localAid)
        return;
    if ((sl->fl >> 6) == 0) /* the host's own: a late guest's file (coop_save.cpp) */
        Coop_HostHalfIn(h, sl->fv);
    if ((u8)(w - sFlQr) >= COOP_FLQ) {
#if COOP_LOG
        sFlDrop++;
#endif
        return;
    }
    sFlQa[w % COOP_FLQ] = (u8)(sl->fl >> 6);
    sFlQh[w % COOP_FLQ] = (u8)h;
    sFlQv[w % COOP_FLQ] = sl->fv;
    sFlQw = (u8)(w + 1);
#if COOP_LOG
    sFlRx++;
#endif
}
/* the next half another console gave (1), 0: none. The host keeps it to relay. */
extern "C" int Coop_Flag4Take(int *aid, int *h, u16 *v) {
    OSIntrMode e = OS_DisableInterrupts();
    u8 r = sFlQr;
    if (r == sFlQw) {
        OS_RestoreInterrupts(e);
        return 0;
    }
    *aid = sFlQa[r % COOP_FLQ];
    *h = sFlQh[r % COOP_FLQ];
    *v = sFlQv[r % COOP_FLQ];
    sFlQr = (u8)(r + 1);
    OS_RestoreInterrupts(e);
    if (COOP_RT->isHost && *aid < COOP_MAX_PLAYERS) {
        sFlTab[*aid][*h] = *v;
        sFlHas[*aid] |= 1u << *h;
    }
    return 1;
}

/* ---- the player states ---- */
static void Coop_SliceOut(CoopSlice *sl, int aid) {
    const CoopRuntime *rt = COOP_RT;
    const u8 *st = aid == rt->localAid ? (const u8 *)&rt->localState : (const u8 *)&rt->peers[aid];
    u32 o = (u32)sSlOut * COOP_SL, n = sizeof(CoopPlayerState) - o;
    sl->ai = (u8)(aid << 4 | sSlOut);
    Coop_FlOut(sl);
    Coop_Cpy(st + o, sl->d, n < COOP_SL ? n : COOP_SL);
}
#if COOP_LOG
static volatile u16 sSlN[COOP_MAX_PLAYERS]; /* (debug: log 171) slices taken, by aid */
static volatile u16 sTx4N, sTx4Skip, sTx4Fail; /* (debug: log 172) */
#endif
/* the slices of each console's state taken since the title (or this lobby:
   Coop_HostFileWait): its state is whole once all are in (Coop_LobbyChar) */
volatile u16 gCoopSlGot[COOP_MAX_PLAYERS];
#define COOP_SL_ALL ((1u << COOP_SLN) - 1)
static int Coop_StateWhole(int aid) {
    return (gCoopSlGot[aid & (COOP_MAX_PLAYERS - 1)] & COOP_SL_ALL) == COOP_SL_ALL;
}
static void Coop_SliceIn(const CoopSlice *sl) {
    CoopRuntime *rt = COOP_RT;
    u32 o, n;
    int aid = COOP_SL_AID(sl), idx = COOP_SL_IDX(sl);
    Coop_FlIn(sl);
    if (sl->ai == 255 || aid >= COOP_MAX_PLAYERS || aid == rt->localAid || idx >= COOP_SLN)
        return;
#if COOP_LOG
    sSlN[aid]++;
#endif
    gCoopSlGot[aid] |= (u16)(1u << idx);
    o = (u32)idx * COOP_SL;
    n = sizeof(CoopPlayerState) - o;
    Coop_Cpy(sl->d, (u8 *)&rt->peers[aid] + o, n < COOP_SL ? n : COOP_SL);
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

/* The host's frame packet goes out a second time (coop_pace.cpp, in the
   send-done interrupt): the children's records as they are now, not as
   they were at the frame's start. A child's record that came in this
   exchange reaches the others one exchange sooner (a vblank of a relayed
   pair's margin back). (Wireless interrupt; the receive is one too.) */
extern "C" void Coop_Tx4Relay(void) {
    CoopRuntime *rt = COOP_RT;
    CoopPk4Parent *o = (CoopPk4Parent *)(void *)rt->txBuf;
    int a;
    if (!rt->four || !rt->isHost || o->magic != COOP_PKT4_PARENT)
        return;
    for (a = 1; a < COOP_MAX_PLAYERS; a++)
        if (rt->connectedMask & (1u << a))
            Coop_Cpy(&sRx4[a], &o->ls[a], sizeof(CoopLs4));
    DC_FlushRange(rt->txBuf, COOP_P4);
}

/* ---- the frame's send (Coop_Tick in mods/Link.cpp, the 4-player mode) ---- */
extern "C" int Coop_Tx4Len(void) {
    return COOP_RT->isHost ? COOP_P4 : COOP_C4;
}
static u16 sSeq4;
extern "C" void Coop_Wx4Tick(void);
extern "C" int Coop_Wx4Pending(void);
extern "C" int Coop_WxBuildB(u8 *b); /* coop_native.cpp: our transfer part, as a WXC packet */
extern "C" int Coop_PaceBDry(void);  /* coop_pace.cpp */
extern "C" void Coop_PaceBFed(void);
/* ---- WM events (log 186): a child linked or gone, from the WM callbacks.
   The 4th console that took aid 1 again was a MAC clash: melonDS's instance 1
   booted firmware.bin.2, a copy with its MAC already shifted, and shifted it
   again (by 1) onto instance 3's (tools/coopplay.sh sets those copies aside). */
static volatile u8 sWmEvW, sWmEvR;
static u16 sWmEv[8]; /* state << 8 | aid, from the WM callbacks */
extern "C" void Coop_WmEvent(int state, int aid) { /* (WM callback) */
    sWmEv[sWmEvW & 7] = (u16)((state & U8_MAX) << 8 | (aid & U8_MAX));
    sWmEvW++;
}
static void Coop_WmEvFlush(void) {
    while (sWmEvR != sWmEvW) {
        u16 e = sWmEv[sWmEvR & 7];
        sWmEvR++;
        Coop_Log(186, e >> 8, e & U8_MAX, COOP_RT->connectedMask * 10 + COOP_RT->isHost);
    }
}
static u8 sTx4IdleB; /* the last frame's packet was the parts (a host in no session) */
extern "C" void Coop_Tx4(void) {
    CoopRuntime *rt = COOP_RT;
    u16 mask;
    int len, idle, run;
    Coop_WmEvFlush();
    if (rt->isHost) {
        CoopPk4Parent *o = (CoopPk4Parent *)(void *)rt->txBuf;
        int a;
        mask = (u16)(rt->connectedMask & 0x0e);
        Coop_Gone4Tick();
        Coop_Wx4Tick();
        if (mask == 0) {
#if COOP_LOG
            sTx4Skip++;
#endif
            return;
        }
        /* (issue #18) a host in no session sends no second packet (coop_pace.cpp
           Coop_PaceTick is a session's), and sBDry stood still: the parts of two
           children's world transfer (a meeting of theirs, the host elsewhere) never
           went on, the meeting given up at F900 and made again, for good (lag, the
           coins out of step). It sends them in place of its record every other frame. */
        run = Coop_NativeRunning();
        idle = !run && Coop_Wx4Pending() && !sTx4IdleB;
        sTx4IdleB = 0;
        if ((run ? Coop_PaceBDry() >= 2 : idle) && (len = Coop_WxBuildB(rt->txBuf)) > 0) {
            /* (no second packet for 2 frames: the transfer's parts go as this one, as a
               child's do. The host's record went in the MP period after the one its send
               just missed, every frame, its end a vblank late: no room for the second.
               The records carry COOP_LS_N frames, the next one covers this.) */
            sTx4IdleB = (u8)idle;
            Coop_PaceBFed();
            DC_FlushRange(rt->txBuf, (u32)len);
            rt->sendBusy = 1;
#if COOP_LOG
            sTx4N++;
#endif
            if (WM_SetMPDataToPort(Coop_OnSendDoneX, (const u16 *)rt->txBuf, (u16)len, mask, COOP_PORT,
                                   WM_PRIORITY_NORMAL) != WM_ERRCODE_OPERATING) {
                rt->sendBusy = 0;
#if COOP_LOG
                sTx4Fail++;
#endif
            }
            return;
        }
        o->magic = COOP_PKT4_PARENT;
        o->mask = (u8)(rt->connectedMask | (rt->started << 7) | (rt->hostAsking << 6));
        o->seq = ++sSeq4;
        Coop_Ls4Out(&o->ls[0]);
        for (a = 1; a < COOP_MAX_PLAYERS; a++) {
            OSIntrMode e = OS_DisableInterrupts();
            if (rt->connectedMask & (1u << a))
                Coop_Cpy(&sRx4[a], &o->ls[a], sizeof(CoopLs4));
            else
                MI_CpuClear8(&o->ls[a], sizeof(CoopLs4));
            OS_RestoreInterrupts(e);
        }
        Coop_NsPlanMake(&sPlan4);
        Coop_Cpy(&sPlan4, &o->plan, sizeof(CoopPlan));
        Coop_SliceOut(&o->sl, Coop_SliceNext());
        len = COOP_P4;
    } else {
        CoopPk4Child *o = (CoopPk4Child *)(void *)rt->txBuf;
        rt->localState.magic = COOP_PKT_CHILD;
        rt->localState.flags |= COOP_FLAG_ACTIVE;
        mask = 1;
        if (Coop_PaceBDry() >= 2 && (len = Coop_WxBuildB(rt->txBuf)) > 0) {
            Coop_PaceBFed(); /* (no second packet for 2 frames: the part goes as this one, coop_pace.cpp) */
            len = COOP_C4;
        } else {
            o->magic = COOP_PKT4_CHILD;
            o->aid = rt->localAid;
            o->seq = ++sSeq4;
            Coop_Ls4Out(&o->ls);
            Coop_SliceOut(&o->sl, Coop_SliceNext());
            len = COOP_C4;
        }
    }
    DC_FlushRange(rt->txBuf, (u32)len);
    rt->sendBusy = 1;
#if COOP_LOG
    sTx4N++;
#endif
    if (WM_SetMPDataToPort(Coop_OnSendDoneX, (const u16 *)rt->txBuf, (u16)len, mask, COOP_PORT,
                           WM_PRIORITY_NORMAL) != WM_ERRCODE_OPERATING) {
        rt->sendBusy = 0;
#if COOP_LOG
        sTx4Fail++;
#endif
    }
}

/* ---- the world transfer's parts (the frame's second packet) ----
   The host keeps each child's newest part and sends them all on, with its
   own, in its second packet: a part's chunk once, its head (the acks, the
   end) every time, for a second after it came. */
#define COOP_WX4_KEEP 60
static u8 sWxR[COOP_MAX_PLAYERS][COOP_WX4_PART]; /* host: by aid, the newest part */
static u8 sWxRLen[COOP_MAX_PLAYERS], sWxRNew[COOP_MAX_PLAYERS];
static u8 sWxRAge[COOP_MAX_PLAYERS] = {255, 255, 255, 255};
static u16 sWxSeq;
static u16 Coop_Wx4Len(const u8 *w) { /* its data's length, from the head (CoopWx.len) */
    return (u16)(w[14] | w[15] << 8);
}
static void Coop_WxRelayIn(int aid, const u8 *w, int len) { /* (host, interrupt) */
    int n = COOP_WX4_HEAD + Coop_Wx4Len(w);
    if (n > len || n > COOP_WX4_PART)
        return;
    Coop_Cpy(w, sWxR[aid], (u32)n);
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
        Coop_Cpy(w, o->w, (u32)len);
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
            Coop_Cpy(w, b + at + 2, (u32)len);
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
                    Coop_Cpy(sWxR[a], b + at + 2, (u32)l);
                    if (l == COOP_WX4_HEAD) { /* (no chunk in it) */
                        b[at + 2 + 6] = b[at + 2 + 7] = 255; /* seq */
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
/* the host's second part of its own after the packet Coop_Wx4Pack made
   (at bytes): the parent packet has room for two of its chunks (a source's
   stream twice as fast) once the children's parts are in. Its length. */
extern "C" int Coop_Wx4Append(u8 *b, int at, const u8 *w, int len) {
    if (at < 4 || len < COOP_WX4_HEAD || len > COOP_WX4_PART || at + 2 + len > COOP_P4)
        return at;
    b[at] = 0;
    b[at + 1] = (u8)len;
    Coop_Cpy(w, b + at + 2, (u32)len);
    b[1]++;
    return at + 2 + len;
}
/* once a frame: the host's parts age */
extern "C" void Coop_Wx4Tick(void) {
    int a;
    for (a = 0; a < COOP_MAX_PLAYERS; a++)
        if (sWxRAge[a] < 255)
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
#if COOP_LOG
static volatile u16 sRx4Ok, sRx4Bad, sRx4BadLen, sRx4BadMag; /* (debug: log 167) */
#define COOP_RX4_BAD(cb, m) (sRx4Bad++, sRx4BadLen = (u16)(cb)->length, sRx4BadMag = (u16)(m))
#else
#define COOP_RX4_BAD(cb, m) ((void)0)
#endif
/* once a frame (debug): what came, every 128 frames */
extern "C" void Coop_Rx4Diag(int F) {
#if COOP_LOG
    if ((F & 127) == 0 && Coop_Four()) {
        Coop_Log(167, sRx4Ok, sRx4Bad, sRx4BadLen * 1000 + (sRx4BadMag & U8_MAX));
        Coop_Log(168, COOP_RT->connectedMask, COOP_RT->localAid, sPlan4.pl[0] * 1000 + sPlan4.pl[1]);
        Coop_Log(170, sPlan4.pl[2] * 1000 + sPlan4.pl[3], sPlan4.fr, sPlan4.frOld);
        Coop_Log(171, sSlN[0] * 1000 + sSlN[1], sSlN[2] * 1000 + sSlN[3], COOP_RT->isHost);
        Coop_Log(172, sTx4N, sTx4Skip, sTx4Fail);
        Coop_Log(179, sFlRx, sFlDrop, (int)(sFlHas[1] & 0xffffff) ^ (int)(sFlHas[2] & U8_MAX) << 24);
        sFlRx = sFlDrop = 0;
        sRx4Ok = sRx4Bad = 0;
        sSlN[0] = sSlN[1] = sSlN[2] = sSlN[3] = 0;
        sTx4N = sTx4Skip = sTx4Fail = 0;
    }
#else
    (void)F;
#endif
}
extern "C" void Coop_Rx4(const WMPortRecvCallback *cb) {
    CoopRuntime *rt = COOP_RT;
    if (rt->isHost) {
        const CoopPk4Child *k = (const CoopPk4Child *)(const void *)cb->data;
        if (cb->aid < 1 || cb->aid >= COOP_MAX_PLAYERS) {
            COOP_RX4_BAD(cb, 254);
            return;
        }
        sAge4[cb->aid] = 0;
        if (k->magic == COOP_PKT4_WXC && cb->length >= 4 + COOP_WX4_HEAD) {
            Coop_WxRelayIn(cb->aid, ((const CoopPk4WxC *)(const void *)k)->w, cb->length - 4);
            rt->rxAge = 0;
            Coop_NetRx();
            return;
        }
        if (cb->length < COOP_C4 || k->magic != COOP_PKT4_CHILD) {
            COOP_RX4_BAD(cb, k->magic);
            return;
        }
#if COOP_LOG
        sRx4Ok++;
#endif
        Coop_Ls4In(cb->aid, &k->ls);
        if (COOP_SL_AID(&k->sl) == cb->aid && (k->sl.fl == 0 || (k->sl.fl >> 6) == cb->aid)) /* (its own state and words only) */
            Coop_SliceIn(&k->sl);
        rt->peers[cb->aid].magic = COOP_PKT_CHILD;
        rt->connectedMask |= (u8)(1u << cb->aid);
        rt->rxAge = 0;
    } else {
        const CoopPk4Parent *b = (const CoopPk4Parent *)(const void *)cb->data;
        int a;
        if (cb->aid != 0) {
            COOP_RX4_BAD(cb, 253);
            return;
        }
        if (b->magic == COOP_PKT4_WXP) {
            Coop_WxPartsIn(cb->data, cb->length);
            rt->rxAge = 0;
            Coop_NetRx();
            return;
        }
        if (cb->length < COOP_P4 || b->magic != COOP_PKT4_PARENT) {
            COOP_RX4_BAD(cb, b->magic);
            return;
        }
#if COOP_LOG
        sRx4Ok++;
#endif
        rt->connectedMask = (u8)(b->mask & 0x3f);
        rt->hostAsking = (u8)((b->mask >> 6) & 1);
        rt->hostStarted = (u8)(b->mask >> 7);
        rt->rxAge = 0;
        for (a = 0; a < COOP_MAX_PLAYERS; a++)
            if (a != rt->localAid)
                Coop_Ls4In(a, &b->ls[a]);
        {
            const CoopLs *me = &b->ls[rt->localAid & (COOP_MAX_PLAYERS - 1)].ls;
            sSelfMag = me->magic;
            sSelfSess = me->sess;
            sSelfEp = me->epoch;
        }
        Coop_Cpy(&b->plan, &sPlan4, sizeof(CoopPlan));
        Coop_SliceIn(&b->sl);
    }
    Coop_NetRx(); /* the link icon's counts (coop_net.cpp) */
}

/* ---- each console's character in the host's save file ----
   0x41 the host's (the game's own); 0x43 the guests': aid 1 bit 7 (known)
   and bits 0-1, as in the 2-player mode; aid 2 bits 2-3 and aid 3 bits 4-5,
   stored ^ 3 so a file that never had them reads Yoshi (an unknown aid 1's
   default). The seats of the lobby go in aid order over the consoles here. */
#include "engine/save/save_section.h"
extern "C" int Coop_SavedCharOf(const u8 *f, int aid) {
    if (aid <= 0)
        return f[65] & 3;
    if (aid == 1)
        return (f[67] & 0x80) ? (f[67] & 3) : 3;
    return ((f[67] >> (2 * aid - 2)) & 3) ^ 3;
}
/* the guests' real characters (create_param), the host once they play */
extern "C" void Coop_SaveGuestChars(CoopRuntime *rt) {
    u8 *f = (u8 *)&g_save_block.file;
    u8 v = f[67];
    int a;
    if (rt->peers[1].flags & COOP_FLAG_IN_STAGE)
        v = (u8)((v & ~0x83) | 0x80 | (rt->peers[1].character & 3));
    for (a = 2; a < COOP_MAX_PLAYERS; a++)
        if ((rt->connectedMask & (1u << a)) && (rt->peers[a].flags & COOP_FLAG_IN_STAGE))
            v = (u8)((v & ~(3u << (2 * a - 2))) | (((rt->peers[a].character & 3) ^ 3u) << (2 * a - 2)));
    f[67] = v;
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
        f = (const u8 *)&g_save_block.file;
    else if (rt->peers[0].magic != 0 && !(rt->peers[0].flags & COOP_FLAG_IN_STAGE))
        f = (const u8 *)&rt->peers[0].fx; /* (a host in a stage sends no file: issue #18) */
    else
        return -1;
    return Coop_SavedCharOf(f, rt->localAid);
}

/* The lobby's figures (slot 0 the host, 1 the guest): their characters in the
   host's file, -1 while the guest has not got it yet. A guest joining a game
   already running (issue #21): a host in a stage sends no file (its fx there
   is its player's collisions and events), and their random bits gave the
   host's figure a character it may not have (Mario on a new file). There a
   console in a stage shows the character it plays (its state's), ours the
   Yoshi it starts with (Coop_GuestFile: the host's words on a blank file),
   and one not in yet stays unknown (the lobby's Yoshi). A figure is made
   once: a state taken only in part (its slices come one a packet, flags
   before the character) gave the host's figure a Mario it does not play,
   so the state must be whole first (Coop_StateWhole). */
extern "C" int Coop_LobbyChar(int slot) {
    const CoopRuntime *rt = COOP_RT;
    const u8 *f;
    if (rt == 0)
        return -1;
    if (rt->isHost)
        f = (const u8 *)&g_save_block.file;
    else if (rt->peers[0].magic != 0 && (!rt->four || Coop_StateWhole(0)))
        f = (const u8 *)&rt->peers[0].fx; /* (a state half in: its slices from two states, issue #21) */
    else
        return -1;
    slot = Coop_SeatAid(slot); /* (the seats in aid order) */
    if (slot < 0)
        return -1;
    if (!rt->isHost && (rt->peers[0].flags & COOP_FLAG_IN_STAGE)) {
        if (slot == rt->localAid)
            return 3;
        if (rt->peers[slot].magic != 0 && (rt->peers[slot].flags & COOP_FLAG_IN_STAGE) &&
            (!rt->four || Coop_StateWhole(slot)))
            return rt->peers[slot].character & 3;
        return -1;
    }
    return Coop_SavedCharOf(f, slot);
}

/* ---- the link taken down for good (issue #8, log 255) ----
   Coop_Stop (mods/Link.cpp, its body here) called WM_End, which only
   works from IDLE: from MP (parent or child) it failed and the radio stayed
   up, the library initialized. A Save & Quit to the title kept the co-op
   active too (nothing stopped it), so the next HOST or JOIN skipped its
   reset, the title faded out with no scene to go to (a white screen), or its
   WM_Initialize failed (WM_Init: ILLEGAL_STATE) and waited for good. Now:
   WM_Reset (any state to IDLE), then WM_End (IDLE to READY; on success
   wm_receive_fifo calls WM_Finish), from their callbacks (PXI interrupt). The
   others see us silent: the guests of a host that left get "Host
   disconnected", the host of a guest that left plays on. */
static volatile u8 sWmDown; /* 1: WM_Reset sent, 2: WM_End sent, 0: done */
static void Coop_DownEnd(void *arg) { /* (WM callback) WM_Finish follows */
    (void)arg;
    sWmDown = 0;
}
static void Coop_DownReset(void *arg) { /* (WM callback) */
    (void)arg;
    sWmDown = 2;
    if (WM_End(Coop_DownEnd) != WM_ERRCODE_OPERATING)
        sWmDown = 0;
}
static void Coop_WmDown(void) {
    (void)WM_SetPortCallback(COOP_PORT, 0, 0);
    sWmDown = 1;
    if (WM_Reset(Coop_DownReset) == WM_ERRCODE_OPERATING)
        return;
    sWmDown = 2; /* (already IDLE, or not initialized at all) */
    if (WM_End(Coop_DownEnd) != WM_ERRCODE_OPERATING)
        sWmDown = 0;
}
extern "C" u8 gCoopStopped; /* (coop_native.cpp: the next title clears the rest) */
/* (Coop_Stop) */
extern "C" void Coop_StopX(void) {
    CoopRuntime *rt = COOP_RT;
    if (rt == 0 || !rt->active)
        return;
    gCoopStopped = 1;
    rt->active = 0;
    rt->isHost = 0;
    rt->connectedMask = 0;
    rt->saveSelectGreen = 0;
    rt->wmState = COOP_WM_IDLE;
    Coop_WmDown();
}
/* 1 while the radio is still going down; waits up to `ms` for it (the WM
   callbacks come from the PXI interrupt, so they run meanwhile) */
extern "C" int Coop_WmDownWait(int ms) {
    u32 t0 = (u32)OS_GetTick();
    while (sWmDown != 0 && (u32)OS_GetTick() - t0 < (u32)ms * 33514u / 64u)
        ;
    return sWmDown != 0;
}
/* this file's link state as at boot (a new HOST or JOIN after a quit) */
extern "C" void Coop_FourReset(void) {
    int i;
    MI_CpuClear8(sRx4, sizeof(sRx4));
    sSlOut = sSlAid = 0;
    for (i = 0; i < COOP_MAX_PLAYERS; i++)
        gCoopSlGot[i] = 0;
    MI_CpuClear8(&sPlan4, sizeof(sPlan4));
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
#if COOP_STATS
        sAckTk[i] = 0;
#endif
        sAge4[i] = sDead4[i] = sDeadSess[i] = sDeadEp[i] = 0;
        sWxRLen[i] = sWxRNew[i] = 0;
        sWxRAge[i] = 255;
    }
    sSelfMag = sSelfSess = sSelfEp = 0;
#if COOP_DEBUG
    sAgeMax4 = 0;
    sAgeTk4 = 0;
#endif
    MI_CpuClear8(sFlTab, sizeof(sFlTab));
    MI_CpuClear8(sFlHas, sizeof(sFlHas));
    sFlMine = sFlRel = 0;
    sFlQw = sFlQr = 0;
    sWmEvW = sWmEvR = 0;
    sSeq4 = 0;
    sWxSeq = 0;
}
