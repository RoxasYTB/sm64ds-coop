/* sm64ds-coop native sync (lockstep). A mods/extra file: no retail slot, the
   relocatable link places it (tools/fast_mod_build.py, coopx). */
#pragma define_section ITCM ".itcm" ".itcm.bss" abs32 RWX
#include "types.h"
#include "coop.h"
#include "daPly_c.h"
#include "dActor_c.h"
#include "private/player_input_record.h"
#include "nitro/mi/memory.h"
#include "private/controller_input.h"
/* MI_CpuCopy8 copies a byte a time; when both ends and the size are word
   aligned MIi_CpuCopy32 writes the same bytes (no copy here overlaps) */
static inline void Coop_Cpy(const void *s, void *d, u32 n) {
    if ((((u32)s | (u32)d | n) & 3) == 0)
        MIi_CpuCopy32(s, d, n);
    else
        MI_CpuCopy8(s, d, n);
}
extern "C" {
extern PlayerInputRecord gLocalInputRecord;
extern PlayerInputRecord gPlayerInputRecords[4];
extern signed char gCurrentSublevel;
extern ControllerInput gControllerInputs[];
extern u8 gGamePaused;
extern u8 gMsgBoxOpen; /* a message box is open */
extern u8 gMsgChoiceResult; /* the last message's choice (1 + its index) */
extern u8 gLevelClearScreenActive;
extern u8 gVsExitScreenActive;
extern daPly_c *gPlayers[];
int Coop_GetLocalAid(void);
}
extern "C" int Coop_PuppetToAid(int slot);
#include "nitro/fx/fx_trig.h"
#include "fManager_c.h"
/* ===================== Native sync (lockstep) =====================
   Every console runs every player with the real code from the same inputs,
   the way VS mode does: each frame this console's input record goes out
   tagged with its frame number, and frame F only runs once every player's
   input for F is here. The input runs COOP_LS_DELAY frames late on its own
   console too, so in a normal frame nothing waits; a late packet stalls the
   game for a frame instead of letting the consoles drift. Nothing is ever
   corrected: the same inputs give the same world. A fingerprint of the state
   every 30 frames catches a divergence (a bug to fix, logged as COOP 20). */
extern "C" int gActorRng, gMinigameRng, sPlayerRng;
extern "C" void SVC_WaitVBlankIntr(void);

extern "C" u8 gNumPlayers;
/* A kill the sync makes (the world transfer, an object gone over there) of
   an actor a player has: in Yoshi's mouth, in its hands, on its tongue, the
   one it rides or that holds it. Killed now, that player's pointer would
   dangle (the next frame reads it: a data abort). It goes once let go. */
#define COOP_KILL_N 8
static dActor_c *sKillA[COOP_KILL_N];
static u32 sKillU[COOP_KILL_N];
static int Coop_PlyHas(const dActor_c *a) {
    int s;
    if (a->mEatingPlayer != 0 || (a->mFlags & 0x60000))
        return 1;
    for (s = 0; s < 4; s++) {
        const daPly_c *q = gPlayers[s];
        if (q != 0 && ((const dActor_c *)q->mObjInMouth == a || (const dActor_c *)q->mHeldObj == a ||
                       (const dActor_c *)q->mAttachedActor == a || (const dActor_c *)q->mGrabbedByActor == a))
            return 1;
    }
    return 0;
}
#if COOP_FIX_SANBOKILL
static void Coop_SanboCut(dActor_c *a); /* (a Pokey's part out of its chain first) */
#else
#define Coop_SanboCut(a) ((void)0)
#endif
static void Coop_SyncKill(dActor_c *a) {
    int i;
    if (!Coop_PlyHas(a)) {
        Coop_SanboCut(a);
        a->MarkForDestruction();
        return;
    }
    for (i = 0; i < COOP_KILL_N; i++)
        if (sKillA[i] == 0 || sKillA[i] == a) {
            sKillA[i] = a;
            sKillU[i] = a->uniqueID;
            return;
        }
}
static void Coop_KillStep(void) { /* (every frame: those let go now go) */
    int i;
    for (i = 0; i < COOP_KILL_N; i++) {
        dActor_c *x;
        if (sKillA[i] == 0)
            continue;
        for (x = dActor_c::Next(0); x != 0 && x != sKillA[i]; x = dActor_c::Next(x))
            ;
        if (x != 0 && x->uniqueID == sKillU[i] && !x->shouldBeKilled) {
            if (Coop_PlyHas(x))
                continue;
            Coop_SanboCut(x);
            x->MarkForDestruction();
        }
        sKillA[i] = 0;
    }
}
extern short gNumCoins[];
extern short gPlayerHealth[]; /* by mPlayerNo: [0] our player, [1] our run of the other (its copy) */
extern s8 gNumRedCoins[];
extern s8 gNumStageStars[];
/* A player's speeds after frame f: mHorzSpeed, mSpeed.y, and mSpeed.x / .z
   (>> 8, two s16 in one word). From frame COOP_NS_VF on they ride in the
   packet's start-state words (sx, sy, sz), unused once the other is spawned
   (its start state goes out until then: the peer cannot be past frame
   COOP_LS_MEET + COOP_LS_DELAY + 1 before our spawn at COOP_LS_MEET; 10 as
   with the 3-frame delay, and it must be the same on both). The state's
   timer and step ride in sry and sch the same way (Coop_NsTakeV). */
#define COOP_NS_VF (2 * COOP_LS_MEET + 4)
struct CoopNsV {
        s16 f;          /* -1: none */
        u16 tm;         /* mStateTimer (15 bits), bit 15: the animation plays once */
        s32 h, y, xz;
        u8 step, pad[3]; /* mStateStep */
};
/* One other console of the session: its records and our run of its player.
   m[k] is the k-th other console in aid order; slot is its gPlayers slot. */
struct CoopNsMem {
        u8 aid, slot;        /* its link aid, its player's gPlayers / mPlayerNo slot */
        u8 started, seen;    /* its start state is here / its records were seen this session */
        u8 gone, paused;     /* it left (the session ends) / its player is paused */
        u8 sch, egg;         /* its character (and star) / its egg at the start */
        s32 last;            /* newest of its input frames we hold */
        s32 ack;             /* newest of our input frames it holds */
        CoopLsIn in[32];     /* its inputs, by frame */
        s32 sx, sy, sz;      /* its start state: position... */
        s16 sry;             /* ...and angle */
        u8 stDiff;           /* truths in a row whose state our run could not take */
        u8 pupOn, pupStep;   /* held: its owner's state shown over the stage's run (Coop_PupIn), ours put back after */
        u32 pupSt;
        u8 lost;             /* 4-player mode: it left, its last frame unknown (the session ends here) */
        u8 pre;              /* 4-player mode: in the session we start over from, at the same frame: seen as such */
        CoopLsOwn rx;        /* its own player, newest received: its puppet here */
        CoopLsOwn rxr[16];   /* every truth received, by frame (it can run ahead) */
        CoopLsOwn hist[16];  /* our run of its player, by frame */
        CoopNsV rxv[16];     /* its truth speeds, by frame */
        CoopNsV hv[16];      /* our run of its player's speeds, by frame */
        s32 rxDone;          /* last frame checked */
        u16 corrOk, corrN;   /* truths that matched / needed a correction */
        u16 stBad;           /* truths whose state differed (logged, not forced) */
        u16 rng[16];         /* its random state after each frame (low 16 bits)... */
        s16 rngF[16];        /* ...for this frame */
        s32 endF;            /* 4-player mode: it left after this frame (its last input), -1 not */
};
#define COOP_NS_MEMS (COOP_MAX_PLAYERS - 1)
struct CoopNs {
        u8 phase;       /* 0 off, 1 running */
        u8 epoch;       /* stage sessions started (both consoles count the same) */
        u8 desync;      /* fingerprint mismatches seen */
        u8 ordered;     /* epoch whose execute order is set */
        s32 F;          /* next frame to run */
        u16 stall, stallMax;
        CoopLsIn loc[32];
        u32 hash[8];
        s32 hashF[8];
        u32 hashOut;
        s32 hashOutF;
        u8 started, dump, nm, pad2; /* nm: the other consoles in the session (m[0..nm-1]) */
        s32 sx, sy, sz;
        s16 sry;
        u8 sch;
        u8 segg;             /* our egg at the start (its mParamHigh, 0: none), in own.pad */
        CoopLsOwn me;        /* our player after frame F-1, sent */
        s32 rngF;            /* frame tag of the random states saved at the first draw */
        s32 rngA, rngB;
        u8 msgSeq, msgWas;   /* local message boxes closed so far / one open last frame */
        u8 msgNow[COOP_MAX_PLAYERS];        /* each slot's closed-message count, from the lockstep record */
        u8 msgAns, ansNow[COOP_MAX_PLAYERS]; /* the choice of the last box closed: ours, each slot's (record) */
        u16 camYaw[COOP_MAX_PLAYERS];       /* each slot's camera yaw from the lockstep record (Coop_Seen) */
        u8 talkBase[COOP_MAX_PLAYERS];      /* ...when its talk opened its message */
        u8 paused;
        u8 slotPaused[COOP_MAX_PLAYERS];    /* each slot's player paused, from the lockstep record */
        u32 lastSt[COOP_MAX_PLAYERS];       /* each aid's state last frame (the transition log) */
        u8 myMode, modeSet;  /* our controller mode / the one the records last applied to slot 0 */
        u16 healN;           /* states put back on the owner's */
        u16 areaN, mouthN;   /* rooms / mouth timers put back on the owner's */
        u16 rngMine[16];     /* our random state after each frame (low 16 bits) */
        s32 rngBadF;         /* first frame the random states differed (-1: never) */
        u16 rngBadN, animN;
        u8 keyOn, keySet;    /* Lakitu's talk done (the key rabbit out), from the records / swapped in for a rabbit */
        u32 keyKeep;
        CoopNsV mv;          /* our player's speeds after frame me.f, sent */
        u16 holdN;           /* truths followed as a puppet (log 50) */
        u16 alignN;          /* steps / state timers taken from the truth (log 31) */
        CoopNsMem m[COOP_NS_MEMS]; /* the other consoles (aid order) */
        u8 scan[COOP_MAX_PLAYERS]; /* aid i's player is gPlayers[scan[i]] (every scan in aid order) */
};
static CoopNs sNs; /* own bss: an extra object has no retail budget */
/* the newest frame our records (loc, sWx.cmd) are written for: each frame
   once, never changed after (it may have gone out); a packet carries up to it */
static s32 sLsW;
/* the HUD's ping (coop_stats.cpp): when each of our input frames went out
   (its first publish), when each console's last packet came (wireless
   interrupt); a member's ack of frame f: one round trip */
#if COOP_STATS
#include "nitro/os/tick.h"
static u32 sLsT[64];
static volatile u32 sRxTick[COOP_MAX_PLAYERS];
#endif
static s32 sWxEndF = -1000; /* the session frame the transfer ended at (fingerprints before: not compared) */
/* A repair (2-player mode): a desync seen after the transfer asks for one
   through bit 15 of our input (a record both consoles run at the same frame,
   never lost); at that frame both start the transfer over (the host's world,
   indexed two frames on: sWxMF), its packets told apart by sWxRep (flags
   bits 1-2). The world the two run is made the same again, as at a meeting. */
static s32 sWxMF = COOP_LS_MEET + 2; /* the frame both index their level objects (COOP_WX_MF, a repair's) */
static u8 sWxRep, sRepWant, sRepSeen, sRepT, sRepJoin; /* sRepT: the aid to repair (the host asks for the one it differs from, a guest for itself) */
/* 4-player mode: the fingerprints of each console by fingerprint frame, for
   the host's choice of whom to repair: one not of the largest group (the
   host's on a tie), the next after the last repaired. Only the host asks
   (the one it differed from last was asked each time: L16, of three
   consoles one apart and one far apart, the far one never repaired). */
static struct { s32 f; u32 h[COOP_MAX_PLAYERS]; u8 got; } sHm[8];
static s32 sRepHf = -1;
static u8 sRepLastT;
static void Coop_HmPut(s32 hf, int aid, u32 h) {
    int i = (hf / 30) & 7;
    if (sHm[i].f != hf) {
        sHm[i].f = hf;
        sHm[i].got = 0;
    }
    sHm[i].h[aid & (COOP_MAX_PLAYERS - 1)] = h;
    sHm[i].got |= (u8)(1u << (aid & (COOP_MAX_PLAYERS - 1)));
}
/* 0xff: none apart (any more) */
static u8 Coop_RepPick(int me) {
    int i = (sRepHf / 30) & 7, a, b, k, best = -1, bc = 0;
    u8 g;
    if (sRepHf < 0 || sHm[i].f != sRepHf || !((sHm[i].got >> me) & 1))
        return sRepT;
    g = sHm[i].got;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        int c = 0;
        if (!((g >> a) & 1))
            continue;
        for (b = 0; b < COOP_MAX_PLAYERS; b++)
            c += ((g >> b) & 1) && sHm[i].h[b] == sHm[i].h[a];
        if (c > bc || (c == bc && sHm[i].h[a] == sHm[i].h[me])) {
            best = a;
            bc = c;
        }
    }
    for (k = 1; k <= COOP_MAX_PLAYERS && best >= 0; k++) {
        a = (sRepLastT + k) & (COOP_MAX_PLAYERS - 1);
        if (((g >> a) & 1) && sHm[i].h[a] != sHm[i].h[best])
            return (u8)a;
    }
    return 0xff;
}
static s32 sRepLast = -1000;
#if COOP_STATS
extern "C" u32 Coop_AckTick(int aid); /* coop_four.cpp */
static u32 sPgSum, sPgN;
extern "C" int Coop_PingTake(void) { /* the mean since the last call (ms), -1: none */
    u32 n = sPgN, t = sPgSum;
    sPgSum = sPgN = 0;
    return n == 0 ? -1 : (int)((u64)(t / n) * 1000u / 523656u); /* (OS ticks: 33.514 MHz / 64) */
}
#endif
/* A frame tag sent as s16 (the packet's room), back to 32 bits: the one
   nearest our frame. The two run within a few frames of each other, so a
   session of more than 32767 frames (18 min) goes on. A -1 ("none") stays
   -1 for the first 18 minutes, when it can still be there. */
static s32 Coop_Uf(s32 f16) {
    return sNs.F + (s16)((s16)f16 - (s16)sNs.F);
}
/* The state the per-actor hooks read (Coop_NsCull, Coop_ViewR,
   Coop_NsRenderFlags, Coop_AnsRestore, Coop_NativeRunning...), in the
   ARM9's DTCM: zero-wait and never a cache miss. Retail's main RAM globals
   cost a 46-cycle line fill nearly every actor on a real DS (the actors'
   own data keeps the 4 KB data cache full). The block sits low in the DTCM
   system stack's area (0x023c0020..0x023c3980, growing down from the top):
   after whole sweeps of every level the stack never went below 0x023c2000,
   so 0x023c0100..0x023c0400 is never touched by retail. _start clears the
   DTCM at boot: every field starts at 0. */
struct CoopHot {
    u8 run;     /* Coop_NativeRunning(): COOP_RT->active & sNs.phase (Coop_HotRun) */
    u8 four;    /* sFour */
    u8 fxHid;   /* sFxHid */
    u8 rngOwn;  /* sRngOwn */
    u8 ownOk;   /* own[] filled */
    u8 ansSet, msgSet, keySet;
    u8 farAny;  /* a far other player this frame's drawing (Coop_FirstDraw) */
    u8 mem[COOP_MAX_PLAYERS]; /* by gPlayers slot: 1 + the first sNs.m[] of that slot, 0 none (Coop_HotMem) */
    s32 rngKeep;
    dActor_c *capFix, *nsCur, *logic;
    u32 starPup;
    u32 own[12]; /* sNsOwn */
    struct CoopCv { s32 px, pz, cx, cz, sn, cs; u8 on; } cv[COOP_MAX_PLAYERS]; /* sCv */
    u8 lzOn;   /* gClosestPlayerDist still to take: cstd::sqrt(lzS) (Coop_Closest, Coop_DistToC) */
    u64 lzS;
    u8 farN;   /* the far other players this frame's drawing, farP[3k..3k+2] (Coop_FirstDraw) */
    dActor_c *farP[3 * (COOP_MAX_PLAYERS - 1)]; /* each: the player, its ridden shell, what it holds */
    u8 pre;    /* sNs.F < COOP_LS_MEET: the logic's view held (Coop_ViewFrame) */
    u8 reach;  /* the logic's and the drawing's reach this frame, 16ths of retail's (0, 16: retail's; Coop_HotFrame) */
    u8 areas;  /* IsAreaShowing(i) of the frame's start, bit i (Coop_HotFrame) */
    u8 ab;     /* gCoopPerfAB >> 12 (debug builds: the lab's A/B of COOP_OPT_REACH...) */
    u8 scan[COOP_MAX_PLAYERS]; /* sNs.scan, written with it (Coop_NsMembers): Coop_ClosestA */
    s32 F, rngF; /* sNs.F and sNs.rngF, written with them: the per-actor reads (Coop_NsCull, Coop_NsRenderFlags) */
    s32 hotF;  /* the frame areas and pp[] are of (F once the step is done: else the live reads) */
    u8 ppN, padP[3];
    s32 pp[COOP_MAX_PLAYERS][3]; /* the session's players' positions at the frame's start (Coop_CoinMag) */
};
#define COOP_HOT (*(CoopHot *)0x023c0100)
/* the DTCM block's map: 0x023c0100 COOP_HOT (<= 0x300), 0x023c0400 sCcF
   (Coop_CcProcess's flag and height snapshot, COOP_CC_N * 16 = 0xc00), up
   to 0x023c1000 (the stack's low water: 0x023c2000) */
typedef char CoopHot_fits[sizeof(CoopHot) <= 0x300 ? 1 : -1];
/* (the asm's offsets: Coop_ViewRA, Coop_ClosestA) */
#define COOP_OFS(t, f) ((u32)(&((t *)0)->f))
typedef char CoopHot_asm[COOP_OFS(CoopHot, run) == 0 && COOP_OFS(CoopHot, four) == 1 && COOP_OFS(CoopHot, mem) == 9 &&
                         COOP_OFS(CoopHot, lzOn) == 0xc4 && COOP_OFS(CoopHot, lzS) == 0xc8 && COOP_OFS(CoopHot, scan) == 0xfc &&
                         sizeof(CoopHot::CoopCv) == 0x1c && COOP_OFS(CoopHot::CoopCv, on) == 0x18 &&
                         COOP_OFS(CoopHot::CoopCv, cs) == 0x14 ? 1 : -1];
/* the lab's A/B (debug builds, cmd 5: gCoopPerfAB): bit b (>= 0x1000) set =
   that COOP_OPT_* off, read from the DTCM copy Coop_HotFrame takes. Release:
   always on. */
#if COOP_LOG
#define COOP_AB_OFF(b) (COOP_HOT.ab & ((b) >> 12))
#else
#define COOP_AB_OFF(b) 0
#endif
/* Coop_AnsRestore: inline, the three flags (ansSet, msgSet, keySet: bytes
   5-7, the word at ownOk without its low byte) in one read */
static void Coop_AnsSlow(void);
#define Coop_AnsRestore() do { COOP_HOT.logic = 0; if (*(const u32 *)&COOP_HOT.ownOk >> 8) Coop_AnsSlow(); } while (0)
#define sCapFix COOP_HOT.capFix /* a block's cap, its heading to fix (Coop_Spawn) */
static s32 sPeerCharFs[COOP_MAX_PLAYERS] = {-0x10000, -0x10000, -0x10000, -0x10000}; /* by slot: sNs.F when a character door here changed it (Coop_DoorChange) */
#define sPeerCharF sPeerCharFs[1]
extern "C" CoopEnemyBlock *Coop_TxEnemies(void);
extern "C" const CoopEnemyBlock *Coop_RxEnemies(void);
extern "C" void *gMbSegmentBuffer; /* the link runtime (coop_rt.h) */
#include "coop_rt.h"
#define COOP_RT ((const CoopRuntime *)gMbSegmentBuffer)
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
/* Coop_IsActive's test, read here: no hop to main RAM for every actor
   (active and sNs.phase are only ever 0 or 1: the rt block is cleared) */
int Coop_Native(void) { return COOP_NATIVE && COOP_RT != 0 ? COOP_RT->active : 0; }
#pragma section ITCM end
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
/* (COOP_HOT.run: refreshed by Coop_HotRun at every sNs.phase change and
   every frame; COOP_RT->active changes in the menus, outside sessions) */
static void Coop_HotRun(void) { COOP_HOT.run = COOP_NATIVE && COOP_RT != 0 ? COOP_RT->active & sNs.phase : 0; }
int Coop_NativeRunning(void) { return COOP_HOT.run; }
#pragma section ITCM end
#define Coop_NativeRunning() ((int)COOP_HOT.run) /* (here: the byte, no call) */
/* the old replication's "its owner's console does it" (an event): in a
   session every console runs both players, each does it itself */
extern "C" int Coop_ReplOn(void) { return Coop_IsActive() && !Coop_NativeRunning(); }

/* ---- crash and hang reports (log 39-43) ----
   An exception (data abort, undefined instruction) and a frozen game loop
   both leave the screen still. Both are logged with where the CPU was:
     39 pc_hi pc_lo cpsr     40 lr_hi lr_lo sp_lo     41 r0_hi r0_lo mode
     42 F main-loop-step n   43 pc_hi pc_lo thread_lo   (hang, from vblank)
   (Coop_Log prints at most 6 digits per value: addresses go in halves.) */
#include "nitro/os/exception.h"
#include "nitro/os/interrupt.h"
#include "nitro/os/thread.h"
#include "nitro/hw/mmap_tcm.h"
#include "nitro/os/system.h"
extern "C" {
void OS_SetUserExceptionHandler(OSExceptionHandler handler, void *arg);
extern void GameExceptionHandler(u32 context, void *arg);
extern s32 gGlobalTimer;
extern u32 gMainLoopStep; /* the main loop's current step */
}
#if COOP_LOG /* crash and hang reports, for the journal only */
static u8 sCrashIn, sCrashOn;
static OSIrqFunction sVbPrev;
static s32 sWdTimer;
static u16 sWdCount, sWdSaid;
static void Coop_ExHandler(u32 ctx, void *arg) {
    const u32 *c = (const u32 *)ctx;
    if (c != 0 && !sCrashIn) {
        sCrashIn = 1;
        Coop_Log(39, (int)(c[16] >> 16), (int)(c[16] & 0xffff), (int)(c[0] & 0xff));
        Coop_Log(40, (int)(c[15] >> 16), (int)(c[15] & 0xffff), (int)(c[14] & 0xffff));
        Coop_Log(41, (int)(c[1] >> 16), (int)(c[1] & 0xffff), (int)(c[29] & 0x1f));
        Coop_Log(42, (int)sNs.F, (int)(gMainLoopStep & 0xff), 0);
    }
    GameExceptionHandler(ctx, arg); /* the game's own: keep the context, stop */
}
/* VBlank: when the game loop has not moved for ~5.5 s (longer than the
   session's own 5 s wait), log where the CPU was interrupted (the BIOS
   frame at the top of the IRQ stack holds its return address) and where the
   main thread last stood, three times a second apart. */
static void Coop_VbWatch(void) {
    if (sVbPrev)
        sVbPrev();
    if (gGlobalTimer != sWdTimer) {
        sWdTimer = gGlobalTimer;
        sWdCount = 0;
        sWdSaid = 0;
        return;
    }
    if (++sWdCount >= 330 && sWdSaid < 3 && (sWdCount - 330) % 60 == 0) {
        u32 ipc = *(volatile u32 *)(HW_DTCM_IRQ_STACK_END - 4) - 4;
        const OSContext *m = &OSi_LauncherThread.context;
        sWdSaid++;
        Coop_Log(43, (int)(ipc >> 16), (int)(ipc & 0xffff), (int)((u32)OSi_ThreadInfo.current & 0xffff));
        Coop_Log(42, (int)sNs.F, (int)(gMainLoopStep & 0xff), sWdSaid);
        Coop_Log(40, (int)(m->pc_plus4 >> 16), (int)(m->pc_plus4 & 0xffff), (int)(m->lr & 0xffff));
    }
}
static void Coop_CrashLogOn(void) {
    if (sCrashOn)
        return;
    sCrashOn = 1;
    OS_SetUserExceptionHandler(Coop_ExHandler, &OSi_LauncherThread);
    {
        OSIntrMode e = OS_DisableInterrupts();
        sVbPrev = OS_GetIrqFunction(OS_IE_V_BLANK);
        OS_SetIrqFunction(OS_IE_V_BLANK, Coop_VbWatch);
        OS_RestoreInterrupts(e);
    }
}
#else
static inline void Coop_CrashLogOn(void) {}
#endif

/* Sessions start mid-level, when both consoles are in the same level: frame
   0 there, each player where it stands; the other player appears at frame
   COOP_LS_MEET, where both reseed the random states (Coop_MeetSync). */
static void Coop_EggReset(void);
static u8 Coop_EggOf(daPly_c *p);
static void Coop_EggsDrop(daPly_c *p);
static void Coop_EggsGive(daPly_c *p, u8 egg);
extern "C" u8 gCarriedYoshiEggParams; /* the egg Yoshi takes to the next level (player Behavior / InitResources) */
static void Coop_ShareReset(void);
/* A session starts (Coop_MeetNow): mid-level, wherever each player stands. */
static u16 sLvAge; /* frames in this level (Coop_WxReset) */
/* a boss arena's fight waits for the players on their way (issue #12, Coop_BossStep) */
extern "C" u8 gCoopBossHold; /* daPly_c::StartTalk: the boss's intro refused this frame */
u8 gCoopBossHold;
static u8 sBossGo;  /* this visit's boss let go */
static u8 sBossBegun; /* ...and its fight begun: its talk's box or its music seen (Coop_BossStep) */
static u8 sBossW;   /* a player is on its way (Coop_BossWant) */
static u8 sBossPrev, sBossLast = 0xff; /* the level we came from; the last one played */
static void Coop_BossStep(void);
static int Coop_BossAsk(s32 F);
static void Coop_BossSess(s32 F, int ask);
static void Coop_WxReset(void);
static void Coop_WxClear(void);
static int Coop_WxBusy(void);
static u32 Coop_WxUnmap(u32 v);
static void Coop_BlFor(int aid); /* the blob code's console (4-player mode; -1: the 2-player one's) */
/* Under a session each level object draws from its own random state, made
   from the frame and its death id: an object that differs between the two
   consoles (a world on its way) does not move the others' draws. The
   actors' state is the stream of all the rest (players, spawned things). */
#define sRngOwn COOP_HOT.rngOwn
#define sRngKeep COOP_HOT.rngKeep
/* (and the particle systems an update for the other player alone could not
   start: Coop_FxHide) */
#define sFxHid COOP_HOT.fxHid
#define COOP_RNG_BACK() do { if (sRngOwn) { gActorRng = sRngKeep; sRngOwn = 0; } sFxHid = 0; } while (0)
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
#define COOP_LS_D() (!sFour || sNs.nm <= 1 ? COOP_LS_DELAY2 : COOP_LS_DELAY)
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
/* p is another console's player here: its gPlayers slot (1..3), else 0
   (the 2-player mode: gPlayers[1] alone) */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int Coop_OtherSlot(const void *p) {
    int s;
    if (p == 0)
        return 0;
    for (s = 1; s < COOP_MAX_PLAYERS; s++)
        if ((const void *)gPlayers[s] == p)
            return s;
    return 0;
}
#pragma section ITCM end
extern "C" int Coop_NsHasSlot(int slot);
/* gPlayers[i] when it plays in our session (the 4-player mode: a console out
   of it has a hidden puppet here at most, not on every member's console) */
/* (Coop_NsHasSlot inline, from COOP_HOT: every actor asks it for each slot 0-3) */
static inline daPly_c *Coop_SesPly(int i) {
    return !sFour || i == 0 || (COOP_HOT.run && COOP_HOT.mem[i] != 0) ? gPlayers[i] : 0;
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
   the gPlayers slot Coop_PuppetToAid gives it. (Two consoles: one member,
   slot 1.) */
static void Coop_HotMem(void);
static void Coop_NsMembers(void) {
    int k, slot;
    for (k = 0; k < COOP_MAX_PLAYERS; k++)
        COOP_HOT.scan[k] = sNs.scan[k] = (u8)Coop_SlotOfAid(k);
    sNs.nm = 0;
    for (k = 0; k < COOP_NS_MEMS; k++)
        Coop_NsMemClear(&sNs.m[k], 0xff, 0xff);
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
/* The member whose player is in gPlayers slot `slot` (0: none). Slots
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
    sNs.ordered = 0xff; /* a new session: the guest's order is set again */
    sCapFix = 0;
    sNs.epoch = (u8)gCurrentSublevel; /* both consoles in this level meet on this key */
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
    sNs.myMode = sNs.modeSet = gControllerInputs[0].mode;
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
    Coop_Log(21, sNs.epoch, (u8)gCurrentSublevel, (int)((u32)gActorRng >> 16));
    Coop_WxClear();
    sWxRep = sRepWant = sRepSeen = sRepJoin = 0;
    sRepHf = -1;
    MI_CpuFill8(sHm, 0xff, sizeof(sHm));
    sRepLast = -1000;
    sWxMF = COOP_LS_MEET + 2;
    Coop_WxReset();
}
/* The co-op adventure starts (both consoles, from the lobby): no new-file
   intro (the "Dear Mario" letter, Lakitu), and the two players a little
   apart on the castle grounds instead of one inside the other. */
#include "SaveBlock.h"
static u8 sSpread;
static int Coop_MyLevel(void);
extern "C" void StartFile(s8 levelID, u8 entranceID);
extern "C" void Coop_SvLend(int on); /* (coop_save.cpp) */
void Coop_StartFile(void) {
    /* a guest plays the host's file (and slot): never written here (issue #10) */
    Coop_SvLend(COOP_RT != 0 && COOP_RT->active && !COOP_RT->isHost);
    gSaveBlock.file.flags2 |= FILE_FLAGS2_INTRO_DONE;
    sSpread = 1;
    StartFile(COOP_START_LEVEL, 0); /* (debug build: inside the castle, coop.h) */
}
/* A level's entrance comes as a block of 4 records in a level made for it:
   player i of LoadEntranceObjects (gNumPlayers of them) stands on record
   E + i (castle grounds 0..3, Tall Tall Mountain's 1..3 beside its drop-in
   point 0). Each console here loads the level alone (gNumPlayers 1), so
   every player came out of record E, inside the others: their pushes then
   resolved differently on each console (the tie's side by list order, the
   copies a few frames behind) and both walked off together, off the
   mountain. Each console's own player goes to its aid's record of the
   block instead, on its first frame in the level, where the game's own
   4-player table has it; kept on E's way in (its drop, its door, its
   camera). Only a block that is one: records E+1..E+aid players' standing
   spots (kind 0) within 1000 units of E. The table is d_s_stage_methods.o's
   (a src file: its .bss stays as retail's), sEntranceObjs 0xc4 past
   gCurrentEntranceId, sNumEntranceObjs 0x50 before it. */
#include "LVL_Overlay.h"
extern "C" u8 gCurrentEntranceId;
static u8 sEntSpread;
static int Coop_EntSpread(daPly_c *p) {
    const LVL_Overlay::StandardEntry *t =
        *(LVL_Overlay::StandardEntry *const *)(const void *)((const u8 *)&gCurrentEntranceId + 0xc4);
    int n = *((const u8 *)&gCurrentEntranceId - 0x50), e = gCurrentEntranceId, aid = Coop_GetLocalAid() & 3, j;
    const LVL_Overlay::StandardEntry *e0, *ea;
    if (aid == 0 || (u32)t < 0x02000000u || (u32)t >= 0x02400000u || ((u32)t & 1) || n > 64 || e + aid >= n)
        return 0;
    e0 = &t[e];
    if ((p->mPos.x >> 12) != e0->x || (p->mPos.z >> 12) != e0->z)
        return 0; /* (not where E put it: not its spawn) */
    for (j = 1; j <= aid; j++) {
        const LVL_Overlay::StandardEntry *q = &t[e + j];
        s32 dx = q->x - e0->x, dz = q->z - e0->z;
        if (((q->param >> 7) & 15) != 0 || (dx == 0 && dz == 0) || (dx < 0 ? -dx : dx) + (dz < 0 ? -dz : dz) > 1000)
            return 0;
    }
    ea = &t[e + aid];
    p->mPos.x = (s32)ea->x << 12;
    p->mPos.z = (s32)ea->z << 12;
    if (ea->y > e0->y)
        p->mPos.y += (s32)(ea->y - e0->y) << 12;
    p->mPrevPos = p->mPos;
    Coop_Log(200, e, aid, ea->x); /* 200 entrance, aid, x: our player on its spot */
    return 1;
}
static void Coop_SpreadStep(void) {
    daPly_c *p = gPlayers[0];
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
    side = (u16)((u16)p->mAngle.y + 0x4000);
    p->mPos.x += FX_MUL(FX_SinIdx(side >> 4), d);
    p->mPos.z += FX_MUL(FX_CosIdx(side >> 4), d);
    p->mPrevPos = p->mPos;
}
/* Player 0's InitResources: a level starts. Alone at once, no waiting: a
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
    Coop_Log(21, 0xff, (u8)gCurrentSublevel, 0);
}

/* The state fingerprint: the actors' random state, the level objects, the
   spawned ones, a part each (coop_spawn.cpp; not the players' random state,
   which only picks voice clips). */
extern "C" u32 Coop_SpHash(void);
extern "C" int Coop_SpParts(u32 x);
extern "C" void Coop_SpDumpArm(s32 F, s32 hf, int parts);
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
    s32 m = 0x7fffffff;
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
    s32 m = 0x7fffffff;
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
#include "dExtAnmModel_c.h"
#include "dExtAnm2Model_c.h"
static void Coop_NsTake(CoopLsOwn *o, daPly_c *p, s32 f) {
    dExtAnm2Model_c *body = p->mModels.mBodyModels[p->GetBodyModelID(p->param1 & 0xff, 0)];
    o->f = (s16)f;
    o->ry = p->mAngle.y;
    o->x = p->mPos.x; o->y = p->mPos.y; o->z = p->mPos.z;
    o->anim = (u16)(p->mCharFileBase >> 2);
    o->afr = (u16)(body ? ((u32)body->currFrame >> 8) : 0);
    o->st = (u32)p->mState;
    /* bit 15: on the ground or not (mIsAirborne, which objects read: a Boo's
       climb, a bounce), for the held copy that runs none of its own code */
    o->mouth = (u16)((p->mMouthHoldTimer & 0x7fff) | (p->mIsAirborne != 0 ? 0x8000u : 0));
    o->area = p->mAreaId;
    o->pad = 0;
}
extern daPly_c::State St_Talk; /* St_Talk */
/* In a talk the state timer means nothing: the field carries the head's
   pitch toward the one talked to (St_Talk's TurnTowardStateTarget, mode 3),
   0x4000 | pitch >> 8, which only the talker's console computes (its
   target, its box): the other shows it on the held copy. Bits 8-13, and
   the step's bits 4-7, name the one talked to (coop_talk.cpp, Coop_TkId). */
static int Coop_NsTalkSt(u32 st) { return st == (u32)&St_Talk; }
extern "C" u32 Coop_TkId(const daPly_c *p);
extern "C" int Coop_TkMeet(daPly_c *c, u32 st);
extern "C" void Coop_TkKoopaFree(void);
extern "C" void Coop_TkStep(daPly_c *q, u32 st, u8 step, u8 base);
static void Coop_NsTakeV(CoopNsV *v, daPly_c *p, s32 f) {
    dExtAnm2Model_c *body = p->mModels.mBodyModels[p->GetBodyModelID(p->param1 & 0xff, 0)];
    u32 tm = p->mStateTimer > 0x7fff ? 0x7fff : p->mStateTimer;
    u32 tk = Coop_NsTalkSt((u32)p->mState) ? Coop_TkId(p) : 0;
    v->f = (s16)f;
    v->h = p->mHorzSpeed;
    v->y = p->mSpeed.y;
    v->xz = (s32)(((u32)(u16)(s16)(p->mSpeed.x >> 8) << 16) | (u16)(s16)(p->mSpeed.z >> 8));
    /* where its state is: the sleep's stage and the time to the next one */
    if (Coop_NsTalkSt((u32)p->mState))
        tm = 0x4000u | (tk & 0x3f) << 8 | (p->mHeadRotMode == 3 ? (u8)(p->mHeadRot[0] >> 8) : 0);
    v->tm = (u16)(tm | (body != 0 && (body->numFramesAndFlags & 0xc0000000u) ? 0x8000u : 0));
    v->step = (u8)(p->mStateStep | (tk >> 6) << 4); /* (a talk's steps: 0-8) */
}
static s32 Coop_NsVx(s32 xz) { return (s32)(s16)(u16)((u32)xz >> 16) * 256; }
static s32 Coop_NsVz(s32 xz) { return (s32)(s16)(u16)xz * 256; }
static s32 Coop_NsAbs(s32 v) { return v < 0 ? -v : v; }

/* States any other can hand over to (no object, no target, no animation
   to wait for): walking, standing (its idles and sleep are steps of it),
   falling, swimming, crouching and crawling (their step comes with them). */
extern daPly_c::State St_Walk, St_Fall, St_Swim;
extern daPly_c::State St_Crouch, St_Crawl; /* St_Crouch, St_Crawl */
extern daPly_c::State St_LedgeHang, St_Headstand; /* St_LedgeHang, St_Headstand */
extern daPly_c::State St_NoControl; /* St_NoControl */
extern "C" u8 gActivePlayerSlot; /* the slot whose buttons a player's code reads */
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
    return st == (u32)&St_Walk || st == (u32)&daPly_c::ST_WAIT ||
           st == (u32)&St_Fall || st == (u32)&St_Swim ||
           st == (u32)&St_Crouch || st == (u32)&St_Crawl;
}
/* The owner's step in a state whose step (mStateStep) is only where its
   animation is: the wait's idles and sleep stages, a crouch's, a crawl's,
   a ledge hang's. Sent from COOP_NS_VF; before, read off the animation
   (the wait's: Coop_AnimAdopt). -1: no such state, or not known. */
static int Coop_NsStepOf(u32 st, const CoopNsV *tv, int sp, u32 anim) {
    if (st != (u32)&daPly_c::ST_WAIT && st != (u32)&St_Crouch &&
        st != (u32)&St_Crawl && st != (u32)&St_LedgeHang)
        return -1;
    if (sp)
        return tv->step;
    if (st == (u32)&daPly_c::ST_WAIT)
        return -1;
    switch (anim) { /* (St_Crouch_Main, St_Crawl_Main, St_LedgeHang_Main) */
    case 0x2d: case 0x22: return 0;
    case 0x2c: case 0x21: return 1;
    case 0x2e: return 2;
    case 0x64: return 3;
    case 0x63: return 4;
    case 0x62: return 5;
    }
    return -1;
}
/* ours at the owner's step, the wait's sleep stage with it (St_Wait_Main's) */
static void Coop_NsStepIn(daPly_c *q, int step) {
    q->mStateStep = (u8)step;
    if (q->mState == &daPly_c::ST_WAIT) {
        q->mSleepStage = step == 3 ? 1 : step == 4 ? 2 : 0;
        if (step == 4)
            q->mStateArg = 1;
    }
}
/* an animation's frame (20.12) where Advance keeps it: round a loop, held
   at the ends of one that plays once */
static fx32 Coop_NsFrameIn(const dExtAnm2Model_c *b, fx32 fr) {
    s32 len = (s32)(b->numFramesAndFlags & 0x3fffffffu);
    if (len <= 0)
        return fr;
    if ((b->numFramesAndFlags & 0xc0000000u) == 0) {
        fr %= len;
        return fr < 0 ? fr + len : fr;
    }
    return fr < 0 ? 0 : fr >= len ? len - 1 : fr;
}
/* the animation taken plays once or loops as the owner's (bit 15 of tm):
   SetAnim's flags are its state's, a loop by default here */
static void Coop_NsOnce(daPly_c *q, u32 tm) {
    dExtAnm2Model_c *b = q->mModels.mBodyModels[q->GetBodyModelID(q->param1 & 0xff, 0)];
    if (b != 0 && ((b->numFramesAndFlags & 0xc0000000u) != 0) != ((tm >> 15) & 1))
        b->numFramesAndFlags = (b->numFramesAndFlags & 0x3fffffffu) | (tm & 0x8000 ? 0x40000000u : 0);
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
    daPly_c *q = gPlayers[pm->slot];
    CoopLsOwn *h = &pm->hist[t->f & 15];
    const CoopNsV *tv = &pm->rxv[t->f & 15];
    CoopNsV *hv = &pm->hv[t->f & 15];
    dExtAnm2Model_c *body;
    s32 dx, dy, dz, g, lag = F - 1 - tf;
    s32 dh, dvx, dvy, dvz, dfr, alen;
    s16 da;
    s16 dm;
    int healed, hold, sp, step, adopt, aligned, meet;
    /* (frames tagged as s16: equal modulo 65536. Before the meeting ours is
       not here: one hidden since an earlier session has a history from
       under the level) */
    if (h->f != t->f || tf < COOP_LS_MEET)
        return;
    sp = tv->f == t->f && hv->f == t->f;
    step = Coop_NsStepOf(t->st, tv, sp, t->anim);
    meet = tf < COOP_LS_MEET + COOP_NS_MEETW;
    if (t->st != h->st && (pm->stBad++ & 31) == 0)
        Coop_Log(37, t->f, (int)(t->st & 0xffff), (int)(h->st & 0xffff)); /* states differ */
    healed = 0;
    if (t->st != h->st && (u32)q->mState == h->st && Coop_NsFreeState(t->st) && q->mEatingPlayer == 0) {
        /* ours went (or stayed) elsewhere and the owner's is back to a plain
           one: take it, or ours can stay stuck (a hurt that waits for its
           animation, while the corrections play the owner's walk) */
        u8 slot = gActivePlayerSlot;
        if (q->mHeldObj != 0 && (t->st == (u32)&St_Walk || t->st == (u32)&daPly_c::ST_WAIT))
            q->ReleaseHeldActor(); /* its owner let go (a carry walks and waits in St_HoldLight): here it
                                      falls (else ChangeState makes the walk a carry, started over each truth) */
        if ((u32)q->mState == (u32)&St_NoControl && q->mNoCtrlKind != 0x11)
            q->mIsNoControl = 0; /* (ChangeState leaves it only for a walk or a swim: held for good) */
        if (step >= 0)
            q->mStateStep = (u8)step; /* (a crouch's Init starts at it) */
        gActivePlayerSlot = q->mPlayerNo; /* its Init reads its own buttons (a walk's stick) */
        q->ChangeState(*(daPly_c::State *)t->st);
        gActivePlayerSlot = slot;
        if ((u32)q->mState == t->st) {
            healed = 1;
            /* the owner entered it at t->f, ours only now: its timer (the
               wait's 900 frames to the yawn) as far along as the owner's
               (the owner's own from COOP_NS_VF, below) */
            if (lag > 0 && q->mStateTimer > (u32)lag)
                q->mStateTimer = (u16)(q->mStateTimer - lag);
            if ((sNs.healN++ & 15) == 0)
                Coop_Log(44, t->f, (int)(t->st & 0xffff), (int)(h->st & 0xffff));
        }
    }
    /* the owner began a talk ours did not: ours begins it too, with the
       same NPC (its box's count from the record at f: coop_talk.cpp) */
    if (sp && Coop_TkTruth(q, t->st, tv->tm, tv->step, tf, (u8)(pm->in[tf & 31].pad & 0x3f)))
        healed = 1;
    if (sp)
        Coop_TkStep(q, t->st, tv->step, (u8)(pm->in[tf & 31].pad & 0x3f)); /* (Bowser's box, a newcomer's copy) */
    hold = t->st != h->st && !healed && (u32)q->mState != t->st && q->mEatingPlayer == 0;
    /* the same state at a step ours cannot take (its spawn's level entrance
       against the owner's), right after the meeting or while still held:
       held too, till they meet (Coop_NsStepOf's steps are taken instead) */
    if (!hold && !healed && sp && t->st == h->st && (u32)q->mState == t->st && tv->step != hv->step &&
        step < 0 && !Coop_NsFreeState(t->st) && !Coop_NsTalkSt(t->st) && (meet || pm->stDiff >= 2) &&
        q->mEatingPlayer == 0)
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
    dm = (s16)((t->mouth & 0x7fff) - (h->mouth & 0x7fff));
    dh = dvx = dvy = dvz = 0;
    if (sp) {
        dh = tv->h - hv->h;
        dvy = tv->y - hv->y;
        dvx = Coop_NsVx(tv->xz) - Coop_NsVx(hv->xz);
        dvz = Coop_NsVz(tv->xz) - Coop_NsVz(hv->xz);
    }
    if (t->area != h->area) {
        /* its room as its owner has it (a room trigger moves only the
           local player); same mPrevAreaId, so the mouth is not emptied */
        if ((sNs.areaN++ & 15) == 0)
            Coop_Log(45, t->f, t->area, h->area);
        q->mAreaId = t->area;
        q->mPrevAreaId = (u16)(s16)t->area;
    }
    if (dm != 0) {
        s32 m = (s32)q->mMouthHoldTimer + dm;
        q->mMouthHoldTimer = (u16)(m < 0 ? 0 : m);
        if ((sNs.mouthN++ & 15) == 0)
            Coop_Log(46, t->f, t->mouth & 0x7fff, h->mouth & 0x7fff);
    }
    if (t->anim != h->anim && !hold && (sNs.animN++ & 15) == 0)
        Coop_Log(48, t->f, t->anim, h->anim); /* DESYNC: an animation the owner plays and our run does not */
    /* the same animation at another frame of it (a meeting mid-animation: an
       idle's, a sleep's phase): its frame moves by the difference too, in
       1/16 frames, a loop's the short way round. Within 1/16 is the rounding
       of a speed that is not whole (a walk's): left, or it dithers. */
    body = q->mModels.mBodyModels[q->GetBodyModelID(q->param1 & 0xff, 0)];
    dfr = alen = 0;
    if (t->anim == h->anim && t->afr != h->afr && (u32)(t->anim << 2) == q->mCharFileBase && body != 0) {
        dfr = (s32)t->afr - (s32)h->afr;
        if ((body->numFramesAndFlags & 0xc0000000u) == 0)
            alen = (s32)((body->numFramesAndFlags & 0x3fffffffu) >> 8);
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
    adopt = t->anim != h->anim && t->anim < 0x100 && (healed || (u32)(h->anim << 2) == q->mCharFileBase);
    if ((dx | dy | dz | da | dm | dh | dvx | dvy | dvz | dfr) == 0 && t->anim == h->anim && t->area == h->area &&
        !healed && !hold && (step < 0 || step == hv->step) && !(sp && ((tv->tm ^ hv->tm) & 0x7fff))) {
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
        if (sp && ((tv->tm ^ hv->tm) & 0x7fff)) sCrW[3]++;
        if (step >= 0 && step != hv->step) sCrW[4]++;
        if (t->anim != h->anim || t->area != h->area || dm) sCrW[5]++;
        if (healed || hold) sCrW[6]++;
        if (adopt) sCrW[7]++;
    }
#endif
    if (adopt) /* (healed: the one its Init set is not the owner's either) */
        Coop_AnimAdopt(q, t->st, t->anim, t->afr, lag); /* at the owner's frame now (coop_head.cpp) */
    aligned = 0;
    if (!hold && (u32)q->mState == t->st && (healed || t->st == h->st)) {
        /* the same state: its step and its timer the owner's, as far along
           as the owner's is now (unless ours moved on since f: that one's
           own, the next truth's) */
        if (step >= 0 && q->mStateStep != step && (healed || adopt || q->mStateStep == hv->step)) {
            Coop_NsStepIn(q, step);
            aligned = 1;
        }
        if (sp && (tv->tm & 0x7fff) != 0x7fff && !Coop_NsTalkSt(t->st)) {
            s32 tt = (s32)(tv->tm & 0x7fff) - lag, ht = (s32)(hv->tm & 0x7fff) - lag;
            if (tt < 0)
                tt = 0;
            if (ht < 0)
                ht = 0;
            if (tt != (s32)q->mStateTimer && (healed || adopt || aligned || (s32)q->mStateTimer == ht)) {
                q->mStateTimer = (u16)tt;
                aligned |= 2;
            }
        }
        if (sp && Coop_NsTalkSt(t->st) && (tv->tm & 0x4000) && ((tv->tm ^ hv->tm) & 0xff) &&
            (tv->step & 15) >= 2 && q->mStateStep >= 2 && (u8)(q->mHeadRot[0] >> 8) != (u8)tv->tm) {
            /* both talking: the head's pitch its owner's (the box, the target are its console's).
               Both turned (past step 1: a talk begun late here turns later); one already
               there keeps its low bits (the talk's end eases it back: as many frames) */
            q->mHeadRot[0] = (s16)((s8)(u8)tv->tm << 8);
            q->mHeadRotMode = 3;
        }
        if (sp && adopt)
            Coop_NsOnce(q, tv->tm);
        if (aligned && (sNs.alignN++ & 15) == 0) /* 31 f state step*100000+timer (ours now) */
            Coop_Log(31, t->f, (int)(t->st & 0xffff), (int)q->mStateStep * 100000 + q->mStateTimer);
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
        dx = t->x + vx * n - q->mPos.x; dz = t->z + vz * n - q->mPos.z; /* (log) */
        q->mPos.x = t->x + vx * n; q->mPos.y = t->y + vy * n; q->mPos.z = t->z + vz * n;
        q->mPrevPos.x = q->mPos.x - vx; q->mPrevPos.y = q->mPos.y - vy; q->mPrevPos.z = q->mPos.z - vz;
        q->mAngle.y = q->mPrevAngle.y = t->ry;
        q->mIsAirborne = (u8)(t->mouth >> 15); /* (its owner's: the objects here read it as there) */
        if (sp) {
            q->mHorzSpeed = tv->h;
            q->mSpeed.x = Coop_NsVx(tv->xz); q->mSpeed.y = tv->y; q->mSpeed.z = Coop_NsVz(tv->xz);
        }
        for (g = tf + 1; g < F; g++) {
            h = &pm->hist[g & 15];
            if (h->f == (s16)g) {
                h->x = t->x + vx * (g - tf); h->y = t->y + vy * (g - tf); h->z = t->z + vz * (g - tf);
                h->ry = t->ry;
                h->anim = t->anim;
                h->mouth = (u16)((h->mouth & 0x8000) | ((h->mouth + dm) & 0x7fff));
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
            Coop_Log(50, t->f, (Coop_NsAbs(dx) + Coop_NsAbs(dz)) >> 12, (int)(t->st & 0xffff));
        return;
    }
    q->mPos.x += dx; q->mPos.y += dy; q->mPos.z += dz;
    q->mPrevPos.x += dx; q->mPrevPos.y += dy; q->mPrevPos.z += dz;
    q->mAngle.y += da; q->mPrevAngle.y += da;
    if (dfr != 0) /* (dfr: no animation taken) */
        body->currFrame = Coop_NsFrameIn(body, body->currFrame + (fx32)(dfr << 8));
    if (healed && sp) { /* a new state: its speeds as the owner's had them */
        q->mHorzSpeed = tv->h;
        q->mSpeed.x = Coop_NsVx(tv->xz); q->mSpeed.y = tv->y; q->mSpeed.z = Coop_NsVz(tv->xz);
    } else {
        q->mHorzSpeed += dh;
        q->mSpeed.x += dvx; q->mSpeed.y += dvy; q->mSpeed.z += dvz;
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
            h->mouth = (u16)((h->mouth & 0x8000) | ((h->mouth + dm) & 0x7fff));
            h->area = t->area;
        }
        if (v->f == (s16)g) { /* (x, z: >> 8 both sides, the difference stays exact) */
            v->h += dh; v->y += dvy;
            v->xz = (s32)(((u32)(u16)(s16)((Coop_NsVx(v->xz) + dvx) >> 8) << 16) |
                          (u16)(s16)((Coop_NsVz(v->xz) + dvz) >> 8));
            if (aligned & 1)
                v->step = (u8)step;
            if (aligned & 2) {
                s32 tm = (s32)(tv->tm & 0x7fff) - (g - tf);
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
    if (gPlayers[pm->slot] == 0)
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
        daPly_c *q = gPlayers[pm->slot];
        if (!pm->pupOn)
            continue;
        pm->pupOn = 0;
        if (q != 0 && (u32)q->mState == pm->rx.st) { /* (an object changed it meanwhile: as on the owner's) */
            q->mState = (daPly_c::State *)pm->pupSt;
            q->mStateStep = pm->pupStep;
        }
    }
}
static void Coop_PupIn(void) {
    int k;
    for (k = 0; k < sNs.nm; k++) {
        CoopNsMem *pm = &sNs.m[k];
        daPly_c *q = gPlayers[pm->slot];
        const CoopNsV *v = &pm->rxv[pm->rx.f & 15];
        if (q == 0 || pm->pupOn || !pm->started || pm->stDiff < 2 || sNs.F <= COOP_LS_MEET || Coop_Uf(pm->rx.f) < 0 || pm->rx.st == 0)
            continue;
        pm->pupOn = 1;
        pm->pupSt = (u32)q->mState;
        pm->pupStep = q->mStateStep;
        q->mState = (daPly_c::State *)pm->rx.st;
        if (v->f == pm->rx.f)
            q->mStateStep = (u8)(v->step & 15);
    }
}
extern "C" int Coop_Dropped4(u8 sess, u8 epoch); /* coop_four.cpp */
/* A player leaves the level we stay in (a star, a death, an exit, a door to
   another level): what it collected here stays collected (the coins, red
   coins and silver stars are gone from the world on every console), so its
   counters come to ours instead of going with it. Without this, the red coin
   or silver star star could no longer appear (issue #16, #15) and the coin
   count dropped. Not when we are the one leaving (our next level counts anew). */
extern s8 gNextSublevel;
static void Coop_FoldSlot(int slot) {
    if (slot <= 0 || slot >= COOP_MAX_PLAYERS || gNextSublevel >= 0)
        return;
    Coop_Log(259, slot, gNumCoins[slot], gNumRedCoins[slot] * 10 + gNumStageStars[slot]);
    gNumCoins[0] = (short)(gNumCoins[0] + gNumCoins[slot] > 255 ? 255 : gNumCoins[0] + gNumCoins[slot]);
    gNumRedCoins[0] = (s8)(gNumRedCoins[0] + gNumRedCoins[slot]);
    gNumStageStars[0] = (s8)(gNumStageStars[0] + gNumStageStars[slot]);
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
    gNumPlayers = 1;
    {
        int i;
        for (i = 1; i < COOP_MAX_PLAYERS; i++) {
            if (gPlayers[i] != 0 || gNumCoins[i] != 0 || gNumRedCoins[i] != 0 || gNumStageStars[i] != 0)
                Coop_FoldSlot(i);
            gNumCoins[i] = 0;
            gNumRedCoins[i] = 0;
            gNumStageStars[i] = 0;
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
#if COOP_PERF
#include "nitro/os/interrupt_vblank.h"
#include "nitro/os/tick.h"
#include "dCamera_c.h"
extern dCamera_c *gCamera;
#include "math/CalcLib.h"
#include "OAM.h"
/* Every 64 game frames (~2 s at 30 fps), on the bottom screen:
     row 1: vblanks lost in the window (a game frame is 2 vblanks; each one
            more is a dropped picture), the worst frame (vblanks), the mean
            and the worst wait for the other console (% of a 30 fps frame);
     row 2: logic and draw (mean, % of a 30 fps frame), the worst logic+draw
            frame (%), and the vblanks lost since the level began.
   All of it in 32 bits: a long hitch shows as long. */
#define COOP_PF_WIN 64
static u32 sPfVb, sPfLost, sPfLostAll, sPfVbMax, sPfN;
static u32 sPfWait, sPfWaitMax, sPfWaitNow;
static u16 sPfShow[8];
static u32 sPfE, sPfD, sPfNs, sPfEdMax;
static u8 sPfLv;
static u16 sPfNs0;
static u32 sPfCc, sPfSh, sPfShN, sPfShCut; /* touch pass, shadows: ticks; shadows queued, left out */
/* Spike log (100-103): a frame that took more than its 2 vblanks, or whose
   link step waited over COOP_PF_SPW ticks, gets one record, by session frame F
   (the same F on both consoles: host and guest records pair up), times in
   tenths of % of a 30 fps frame (17,455 ticks):
     100 F vblanks total       (F -1: the link step did not finish that frame)
     101 execute draw wait     (wait: the link step holding for the other's input)
     102 step loads gx         (step: the link step without its wait; loads:
                                Coop_LoadFile, any phase; gx: MI_SendGXCommand,
                                inside draw)
     103 other cdc dropped     (cdc: mainLoop's delete+create+connect; other:
                                total minus execute, draw, cdc, wait and step:
                                the vblank wait, input, sound, scene spawn, the
                                perf bookkeeping; dropped: records not written,
                                since boot)
   At most 4 records per 64 frames, at most 2 of them for a wait alone. A
   frame runs from one Coop_PerfFrame (the link step's start) to the next. */
#define COOP_PF_SPW 873 /* 5 % */
static u32 sPfT0, sPfTAc, sPfTStep, sPfFrE, sPfFrD, sPfFrC, sPfSpDrop;
static u32 sPfIx, sPfFp; /* (log 104) this frame's world-transfer indexing and fingerprints, ticks */
static u32 sPfS[10]; /* (log 212-214) the link step's sections, tick stamps */
static u32 sPfW[4]; /* (log 215) the apply's parts: chunks written, chunks, fingerprints, manager (ticks) */
static u32 sPfK[4]; /* (log 226) in the chunks: spawned section, makes, blocks (ticks), blocks written */
static u32 sPfB[4]; /* (log 228) in the blocks: setup ticks, word-loop ticks, words changed, uid searches */
static u32 sPfM[5]; /* (log 217) send..merge: publish, wx publish, pace, ns merge, wx merge+tick+kill (stamps) */
static s32 sPfStepF;
static u16 sPfSpWin;
static u8 sPfSpN, sPfSpWaitN;
extern "C" void Coop_ProfTake(u32 *ld, u32 *gx); /* coop_prof.cpp */
extern "C" void Coop_ProfFrame(void);
static int Coop_PfT(u32 t) { /* ticks -> tenths of % of a 30 fps frame */
    u32 v = t < 4000000u ? t * 1000u / 17455u : t / 17455u * 1000u;
    return (int)(v > 999999u ? 999999u : v);
}
static void Coop_PfSpike(u32 d, u32 now) {
    u32 tot = now - sPfT0, wait = sPfWaitNow, step = 0, ld, gx, sum, oth;
    s32 F = -1;
    Coop_ProfTake(&ld, &gx);
    if (sPfTStep != 0) {
        step = sPfTStep - sPfTAc;
        step = step > wait ? step - wait : 0;
        F = sPfStepF;
    }
    sum = sPfFrE + sPfFrD + sPfFrC + wait + step;
    oth = tot > sum ? tot - sum : 0;
    if (sPfT0 != 0 && d < 600 && (d > 2 || wait > COOP_PF_SPW)) {
        if (sPfSpN < 4 && (d > 2 || sPfSpWaitN < 2)) {
            sPfSpN++;
            if (d <= 2)
                sPfSpWaitN++;
            Coop_Log(100, F, (int)d, Coop_PfT(tot));
            Coop_Log(101, Coop_PfT(sPfFrE), Coop_PfT(sPfFrD), Coop_PfT(wait));
            Coop_Log(102, Coop_PfT(step), Coop_PfT(ld), Coop_PfT(gx));
            Coop_Log(103, Coop_PfT(oth), Coop_PfT(sPfFrC), (int)(sPfSpDrop % 1000000));
            Coop_Log(201, F, Coop_PfT(sPfIx), Coop_PfT(sPfFp)); /* 201 F index fingerprints */
            /* 212-214 the step's parts: blob, capture, hash | send+merge+tick, after-wait, players | meeting, records..repair, apply */
            Coop_Log(212, Coop_PfT((u16)(sPfS[1] - sPfS[0])), Coop_PfT((u16)(sPfS[2] - sPfS[1])), Coop_PfT((u16)(sPfS[3] - sPfS[2])));
            Coop_Log(213, Coop_PfT((u16)(sPfS[4] - sPfS[3])), Coop_PfT((u16)(sPfS[6] - sPfS[5])), 0);
            Coop_Log(214, Coop_PfT((u16)(sPfS[7] - sPfS[6])), Coop_PfT((u16)(sPfS[8] - sPfS[7])), Coop_PfT((u16)(sPfS[9] - sPfS[8])));
            Coop_Log(215, (int)sPfW[0] * 10000 + Coop_PfT(sPfW[1]), Coop_PfT(sPfW[2]), Coop_PfT(sPfW[3]));
            Coop_Log(226, Coop_PfT(sPfK[0]), Coop_PfT(sPfK[1]), (int)sPfK[3] * 10000 + Coop_PfT(sPfK[2]));
            Coop_Log(228, Coop_PfT(sPfB[0]) * 1000 + Coop_PfT(sPfB[1]), (int)sPfB[2], (int)sPfB[3]);
            Coop_Log(227, Coop_PfT((u16)(sPfM[1] - sPfS[3])) * 1000 + Coop_PfT((u16)(sPfM[2] - sPfM[1])),
                     Coop_PfT((u16)(sPfM[3] - sPfM[2])) * 1000 + Coop_PfT((u16)(sPfM[4] - sPfM[3])), Coop_PfT((u16)(sPfS[4] - sPfM[4])));
        } else {
            sPfSpDrop++;
        }
    }
    if (++sPfSpWin >= 64) {
        sPfSpWin = 0;
        sPfSpN = sPfSpWaitN = 0;
    }
    sPfT0 = now;
    sPfTStep = 0;
    sPfFrE = sPfFrD = sPfFrC = 0;
    sPfIx = sPfFp = 0;
}
/* Coop_NsStep's end (COOP_PF_STEPEND, before gNumPlayers = 2): the frame F it ran */
static void Coop_PfStepEnd(void) {
    sPfTStep = (u32)OS_GetTick() | 1;
    sPfStepF = sNs.F;
}
#define COOP_PF_STEPEND() Coop_PfStepEnd()
/* Two players (log 80, every 256 frames: 80 kind time n). Kinds 0-2:
   updates that ran 0 for the other player alone (Coop_FxHide's test: out of
   this camera and not kept by our view), 1 in a room neither player stands
   in, 2 of the other player; time in tenths of % of a frame (mean), n the
   updates per frame x10. Kinds 3-4: the other player's two bone passes
   (coop_two.cpp) 3 with its limbs left out, 4 whole; time in ticks per
   frame (mean, 1 tick = 64 cycles), n the frames. */
static const dActor_c *sPfOthA; /* the actor Coop_FxHide was asked for */
static u32 sPf2T[3], sPf2N[3];
extern "C" u32 gCoopLimbT[2];
extern "C" u16 gCoopLimbN[2];
static void Coop_PfTwo(const dActor_c *a, u16 t) {
    daPly_c *p0 = gPlayers[0], *p1 = gPlayers[1];
    if (a == sPfOthA) {
        sPf2T[0] += t;
        sPf2N[0]++;
    }
    if (a->mAreaId >= 0 && p0 != 0 && p1 != 0 && a->mAreaId != p0->mAreaId && a->mAreaId != p1->mAreaId) {
        sPf2T[1] += t;
        sPf2N[1]++;
    }
    if (a == (const dActor_c *)(void *)p1) {
        sPf2T[2] += t;
        sPf2N[2]++;
    }
}
static void Coop_PfTwoLog(void) {
    int k;
    if ((sPf2N[0] | sPf2N[1] | sPf2N[2] | gCoopLimbN[0] | gCoopLimbN[1]) != 0) {
        for (k = 0; k < 3; k++)
            Coop_Log(80, k, (int)(sPf2T[k] / 4474), (int)(sPf2N[k] * 10 / 256));
        for (k = 1; k >= 0; k--)
            Coop_Log(80, 4 - k, gCoopLimbN[k] ? (int)(gCoopLimbT[k] / gCoopLimbN[k]) : 0, gCoopLimbN[k]);
    }
    MI_CpuClear8(sPf2T, sizeof(sPf2T));
    MI_CpuClear8(sPf2N, sizeof(sPf2N));
    gCoopLimbT[0] = gCoopLimbT[1] = 0;
    gCoopLimbN[0] = gCoopLimbN[1] = 0;
}
/* per actor kind (actorID): Behavior and Render ticks over 256 frames */
#define COOP_ACN 512
static u32 sAcE[COOP_ACN], sAcD[COOP_ACN];
static u16 sAcN[COOP_ACN], sAcFr;
static u16 sAcT0, sAcR0;
static const void *sAcCur, *sAcRCur;
static void Coop_AcTop(u32 *t, int code) {
    int k, i, best;
    u32 all = 0;
    for (i = 0; i < COOP_ACN; i++)
        all += t[i];
    Coop_Log(code, -1, (int)(all / 4474), 0); /* tenths of % of a 30 fps frame */
    for (k = 0; k < 8; k++) {
        best = 0;
        for (i = 1; i < COOP_ACN; i++)
            if (t[i] > t[best])
                best = i;
        if (t[best] == 0)
            break;
        Coop_Log(code, best, (int)(t[best] / 4474), sAcN[best] >> 8);
        t[best] = 0;
    }
}
static void Coop_AcDump(void);
static void Coop_AcFrame(void) {
    if (++sAcFr >= 256) {
        sAcFr = 0;
        Coop_AcDump();
    }
    Coop_ProfFrame(); /* the sampler and the load/GX timers (coop_prof.cpp) */
    sPfTAc = (u32)OS_GetTick(); /* the frame's perf bookkeeping ends, the link step's time starts */
}
static void Coop_AcDump(void) {
    Coop_Log(19, (int)(sPfCc / 4474), (int)(sPfSh / 4474), (int)(sPfShCut * 1000 / (sPfShN + 1)));
    sPfCc = sPfSh = sPfShN = sPfShCut = 0;
    if (gCamera != 0 && gPlayers[0] != 0) { /* the real camera, for COOP_CAM_D */
        Vector3 *c = &gCamera->pos;
        daPly_c *q = gPlayers[0];
        s32 dx = (c->x - q->mPos.x) >> 12, dz = (c->z - q->mPos.z) >> 12;
        u32 n = (u32)(dx * dx + dz * dz), r = 0, bit = 1u << 30;
        while (bit > n)
            bit >>= 2;
        for (; bit != 0; bit >>= 2) { /* integer square root */
            if (n >= r + bit) {
                n -= r + bit;
                r = (r >> 1) + bit;
            } else
                r >>= 1;
        }
        Coop_Log(92, (int)r, (c->y - q->mPos.y) >> 12, (int)(s16)(Vec3_HorzAngle(&q->mPos, c) - (s16)sNs.camYaw[0]));
    }
    Coop_AcTop(sAcE, 90);
    Coop_AcTop(sAcD, 91);
    Coop_PfTwoLog();
    MI_CpuClear8(sAcE, sizeof(sAcE));
    MI_CpuClear8(sAcD, sizeof(sAcD));
    MI_CpuClear8(sAcN, sizeof(sAcN));
}
/* fManager_c::mainLoop again, timed: execute (the actors' logic) and draw. */
#include "fManager_c.h"
namespace ProcessTree {
struct Thing { /* as in fListNode.cpp */
    fBase_c::SceneNode *head;
    fBase_c::ProcessFunction callback;
    int RunCallbacks();
};
}
namespace Absorb02043fdc {
struct ProcessListDescriptor {
    void *RunEachNode();
};
}
extern "C" char _ZN10fManager_c8mainLoopEv[];
static void Coop_PerfMainLoop(void) {
    u32 ta, t0, t1, t2, tb; /* (32 bits: a long frame shows as long) */
    ta = (u32)OS_GetTick();
    fManager_c::m_nowLoopProc = fManager_c::DELETE;
    ((Absorb02043fdc::ProcessListDescriptor *)&fManager_c::m_deleteManage)->RunEachNode();
    fManager_c::m_nowLoopProc = fManager_c::CREATE;
    ((Absorb02043fdc::ProcessListDescriptor *)&fManager_c::m_createManage)->RunEachNode();
    fManager_c::m_nowLoopProc = fManager_c::EXECUTE;
    t0 = (u32)OS_GetTick();
    ((Absorb02043fdc::ProcessListDescriptor *)&fManager_c::m_executeManage)->RunEachNode();
    t1 = (u32)OS_GetTick();
    fManager_c::m_nowLoopProc = fManager_c::DRAW;
    ((Absorb02043fdc::ProcessListDescriptor *)&fManager_c::m_drawManage)->RunEachNode();
    t2 = (u32)OS_GetTick();
    fManager_c::m_nowLoopProc = fManager_c::CONNECT;
    fManager_c::m_connectManage.RunCallbacks();
    fManager_c::m_nowLoopProc = fManager_c::NONE;
    tb = (u32)OS_GetTick();
    sPfE += t1 - t0;
    sPfD += t2 - t1;
    if (t2 - t0 > sPfEdMax)
        sPfEdMax = t2 - t0;
    sPfFrE += t1 - t0; /* this frame's (spike log) */
    sPfFrD += t2 - t1;
    sPfFrC += (t0 - ta) + (tb - t2);
}
static void Coop_PerfFrame(void) {
    u32 vb = OS_GetVBlankCount(), d = vb - sPfVb;
    sPfVb = vb;
    Coop_PfSpike(d, (u32)OS_GetTick()); /* the frame that ended (before its wait is taken below) */
    if (d > 2 && d < 600) {
        sPfLost += d - 2;
        sPfLostAll += d - 2;
    }
    if (d < 600 && d > sPfVbMax)
        sPfVbMax = d;
    if ((u8)Coop_MyLevel() != sPfLv) { /* a new level: the total starts again */
        sPfLv = (u8)Coop_MyLevel();
        sPfLostAll = 0;
    }
    sPfWait += sPfWaitNow;
    if (sPfWaitNow > sPfWaitMax)
        sPfWaitMax = sPfWaitNow;
    sPfWaitNow = 0;
    if (++sPfN < COOP_PF_WIN)
        return;
#define COOP_PF_CAP(v) ((u16)((v) > 999 ? 999 : (v)))
    sPfShow[0] = COOP_PF_CAP(sPfLost);
    sPfShow[1] = COOP_PF_CAP(sPfVbMax);
    sPfShow[2] = COOP_PF_CAP(sPfWait / (COOP_PF_WIN * 175));
    sPfShow[3] = COOP_PF_CAP(sPfWaitMax / 175);
    sPfShow[4] = COOP_PF_CAP(sPfE / (COOP_PF_WIN * 175));
    sPfShow[5] = COOP_PF_CAP(sPfD / (COOP_PF_WIN * 175));
    sPfShow[6] = COOP_PF_CAP(sPfEdMax / 175);
    sPfShow[7] = COOP_PF_CAP(sPfLostAll);
    Coop_Log(17, sPfShow[0], sPfShow[1], sPfShow[2]); /* vblanks lost, worst frame, mean wait % */
    Coop_Log(18, sPfShow[4], sPfShow[5], sPfShow[6]); /* logic %, draw %, worst logic+draw % */
    Coop_Log(11, sPfShow[3], sPfShow[7], (int)(sPfNs / (COOP_PF_WIN * 17))); /* worst wait %, lost in the level, co-op step (tenths of %) */
    sPfE = sPfD = sPfNs = sPfEdMax = 0;
    sPfLost = sPfVbMax = sPfWait = sPfWaitMax = 0;
    sPfN = 0;
}
static void Coop_PerfNum(int v, int x, int y) {
    int k = 100, lead = 0;
    if (v > 999)
        v = 999;
    for (; k > 0; k /= 10) {
        int dg = v / k;
        v %= k;
        if (dg || lead || k == 1) {
            OAM::Render(true, OAM::NUMBERS[dg], x, y, -1, 1, 0);
            lead = 1;
        }
        x += 9;
    }
}
static void Coop_PerfDraw(void) {
    int i;
    for (i = 0; i < 8; i++)
        Coop_PerfNum(sPfShow[i], 56 + (i & 3) * 40, 26 + (i >> 2) * 18);
}
#else
#define COOP_PF_STEPEND() ((void)0)
#endif
/* ---- Late arrival: the world of the console that was there first ----
   A session that starts when one console has been in the level for a while
   would run two different worlds (the enemies moved over there). At the
   session's first common frame (COOP_LS_MEET) both hold, and the newcomer's
   level objects (death-table ids) take the state of the other's: the
   newcomer sends a fingerprint of each of its objects (per 64-byte block of
   the object, from mPos on), the other sends back the blocks that differ,
   and the newcomer writes them in. Only plain values travel: a word that
   points into the heap or VRAM (a model, a list link, another actor) on
   either console is left as it is here; a word holding another actor's
   uniqueID (each console numbers its actors itself) travels as the
   newcomer's number for that actor.
   Each packet carries 296 bytes of it: the player state's particle area
   (96, unused in native sync) and the packet's bulk room (200: the child's
   tail, the parent's players[1], which only echoed the child's own state).
   While it runs, a frame sends two packets with a chunk each (the frame's
   and a second one, coop_pace.cpp; a hold one a vblank), with selective
   acknowledgements: a lost chunk is sent again, the others are kept. Its tables live in the heap for the
   hold only. A transfer that fails ends the session (each plays alone). */
dActor_c *Coop_FindObj(int id);
extern "C" u32 OS_GetInitArenaLo(int id);
extern "C" void *gMbSegmentBuffer; /* the link runtime (coop_rt.h) */
#include "coop_rt.h"
#include "private/wm_views.h"
#include "nitro/wm/wm.h"
#include "Memory.h"
#define COOP_WX_OFS 0x5c
#define COOP_WX_BLK 64
#define COOP_WX_HDR 24
#define COOP_WX_EM 96 /* em[] + one[] */
#define COOP_WX_DATA (COOP_WX_EM - COOP_WX_HDR + COOP_BULK)
/* chunks in flight: 16 (the host sends two chunks a frame: 16 cover the round
   trip and the apply's delay); 4-player mode 32: its chunks are 152 bytes, and
   one object goes whole at one frame only if all its chunks are held at once
   (Dorrie, 70 blocks, about 20 of them there: by 16 cut in two, run a frame
   with half of it its own, COOP 20 every L13 4P arrival, log 209) */
#define COOP_WX_WMAX 32
static int sWxWin = 16;
#define COOP_WX_WIN sWxWin
#define COOP_WX_R (COOP_WX_WIN + 1)
#define COOP_WX_RR COOP_WX_WIN /* the other's chunks held until both apply them (>= WIN) */
#define COOP_WX_RAW (COOP_WX_DATA + 96) /* first one: a chunk as its own values (they pack longer) */
#define COOP_WX_MAXA 400
/* Both in a level under 150 frames have the same world only when they came
   within this many frames of each other: the level runs from its load, alone
   (a follower comes 2-5 frames after). Farther apart: a transfer. */
#define COOP_WX_SAME 15

#define COOP_WX_MAXB 6144 /* fingerprinted blocks */
#define COOP_WX_MAXU 640
#define COOP_WX_KILL 32   /* newcomer's level objects the first one has no more: sent to go (block 0xff) */
#define COOP_WX_MAKE 8    /* first one's level objects the newcomer never had: made there (block 0xfe) */
#define COOP_WX_RESEND 8 /* packets after which an unacknowledged chunk goes again (two a frame: 4 frames, past the round trip) */
#define COOP_WX_GONE 0x027ffffcu /* an actor only the first one has: a heap-looking word, kept as it is */
#define COOP_WX_MF (COOP_LS_MEET + 2) /* the frame both index their level objects */
#define COOP_WX_K 16     /* death ids fingerprinted per frame from there (the fingerprints' stream never waits for them).
                            48 cost 51-74 % of a frame on a DS (log 201: a meeting's and a repair's frames lost a vblank each) */
#define COOP_WX_NCMD 6
typedef struct CoopWx {
    u8 magic, epoch;
    u16 age;    /* frames this console had been in the level when the session began */
    u8 role, flags; /* flags: 1 my stream's total is known */
    u16 seq;    /* the chunk this packet carries (0xffff: none) */
    u16 total;  /* chunks in my stream (flags & 1) */
    u16 ack;    /* chunks of the other's stream held: all below this */
    u16 sack;   /* and bit i: chunk ack + 1 + i */
    u16 len;
    s16 cmdLast;               /* first one: the frame of cmd[NCMD - 1] (its inputs' last) */
    u8 cmd[COOP_WX_NCMD];      /* ...at each of these frames both apply its chunks below this (low 8 bits) */
    u8 data[COOP_WX_DATA];
} CoopWx;
typedef char CoopWxFits[sizeof(CoopWx) == COOP_WX_EM + COOP_BULK ? 1 : -1];
typedef char CoopWxEm[sizeof(((CoopPlayerState *)0)->em) + sizeof(((CoopPlayerState *)0)->one) == COOP_WX_EM ? 1 : -1];
typedef char CoopWxBulk[sizeof(CoopPlayerState) == COOP_BULK ? 1 : -1];
/* The transfer's tables (heap, for its time only), one block sized at the
   indexing to what this level has and this role uses (at most the MAX
   above): the arrays follow the struct in it. */
typedef struct CoopWxMem {
    dActor_c **idx; /* this console's level objects by death id (frame MF) */
    u32 *idxU;      /* ...their uniqueIDs (still that actor?), death ids, kinds */
    s16 *idxD;
    u16 *idxK;
    u16 *fOff;      /* ...their blocks' fingerprints: fp[fOff..] */
    u8 *fN;         /* ...how many (0: none taken) */
    u16 *fp;
    u32 *uid;       /* this console's actors' uniqueIDs, in order */
    u32 *mapS, *mapD; /* first one (role 4): its uniqueID -> the newcomer's */
    u32 *dirty;     /* first one: bit g, fingerprinted block g (fOff[i] + b) goes */
    u8 *raw;        /* first one: chunk k as our values (applied here at the same frame), COOP_WX_RW */
    u8 *chunk;      /* chunk k as made (k % R): sent again as it was, COOP_WX_CH */
    u8 *rxc;        /* the other's chunks, taken in order, COOP_WX_RX */
    u16 clen[COOP_WX_WMAX + 1], rawl[COOP_WX_WMAX + 1];
    u16 rxl[COOP_WX_WMAX];
} CoopWxMem;
/* (the chunk buffers at the chunk's real size: 4-player mode 152 bytes, not 272) */
#define COOP_WX_CH(r) (sWxM->chunk + (u32)(r) * (u32)sWxRoom)
#define COOP_WX_RX(r) (sWxM->rxc + (u32)(r) * (u32)sWxRoom)
#define COOP_WX_RW(r) (sWxM->raw + (u32)(r) * (u32)sWxRawRoom)
static struct {
    u8 on, role, done, fail, txFin, rxFin, inDone, tab; /* tab: 1 indexed, 2 all fingerprinted */
    u16 age, peerAge;
    u16 txAck, txSack, genN, txTotal;
    u16 nApp;              /* chunks applied (both, at the frames the first one's records say) */
    u16 manDone;           /* first one: the newcomer's chunks taken */
    u16 cs[COOP_WX_WMAX + 1];     /* chunk k's first record: cs[k % R] */
    u16 sentAt[COOP_WX_WMAX + 1]; /* chunk k last went out at packet count sentAt (0xffff: not yet) */
    u8 cut[COOP_WX_WMAX + 1];     /* first one: chunk k ends inside an object (its next blocks in k + 1) */
    u16 okAck, okScan;     /* first one: acknowledged chunks up to an object's end; the next to look at */
    u16 rxNext, rxTotal;
    u32 rxHeld;            /* bit i: chunk rxNext + i of the other's stream held */
    u16 idle, t, sends, recvs, nApplied, nMap;
    u16 nChg, nIdx, nUid, nFp, fpCur;
    s32 pcmdLast;          /* newcomer: the last frame whose apply count it holds */
    u8 cmd[32], pcmd[32];  /* by frame & 31: first one's apply counts, the newcomer's copy */
    u32 bytes;
    u8 spOut;              /* first one: the spawned actors' section begun (coop_spawn.cpp) */
    u8 full;               /* a table was full: 1 objects, 2 actor numbers, 4 fingerprints */
    u16 nLost, nNew;       /* first one: blocks the full queue dropped, newcomer's objects it lacks */
    u16 chgPk;             /* first one: the queue's fullest (log 176) */
    u8 nKill;              /* first one: those it sends to go (gone here, out of the death table) */
    s16 killId[COOP_WX_KILL];
    u16 killKind[COOP_WX_KILL];
    u8 nMake;              /* first one: its level objects the newcomer lacks (idx), made there */
    u16 makeI[COOP_WX_MAKE];
    u32 seen[(COOP_WX_MAXA + 31) / 32]; /* first one: idx[i] in the newcomer's fingerprints */
    /* the 4-player mode: role 4 a member who has the world already (it
       applies the source's chunks with them, its actors' numbers its own) */
    u8 sAid, nAid, rcv, rHas;    /* the source's aid, the newcomer's; who takes our stream; whose acks came */
    u16 rAck[COOP_MAX_PLAYERS], rSack[COOP_MAX_PLAYERS]; /* each one's acks of our stream */
    u16 mNext, mTotal;           /* role 4: the newcomer's stream (its numbers), as rxNext / rxTotal */
    u32 mHeld;
    u8 mFin, mapDone;            /* role 4: all of it, the map sorted by the newcomer's numbers */
} sWx;
static int sWxRoom = COOP_WX_DATA; /* a chunk's bytes (4-player mode: COOP_WX4_DATA) */
static int sWxRawRoom = COOP_WX_RAW; /* ...as our own values (they pack longer) */
static CoopWxMem *sWxM;
static u16 sWxCapA, sWxCapB, sWxCapC, sWxCapU, sWxCapM; /* its tables' lengths */
static u32 sWxSz;
static u8 sNoRoomLv = 0xff; /* the level whose transfer had no room: no meeting there till we leave */
/* 4-player mode: the transfer we wait for has lost its source (it ended,
   e.g. no room for its tables): no world will come, no 5 s hold for it */
static int Coop_WxSrcGone(void) {
    int k;
    if (!sFour || !sWx.on || sWx.done || (sWx.role != 2 && sWx.role != 4))
        return 0;
    for (k = 0; k < sNs.nm; k++)
        if (sNs.m[k].aid == sWx.sAid && (sNs.m[k].endF >= 0 || sNs.m[k].gone || sNs.m[k].lost))
            return 1;
    return 0;
}
static CoopWx sWxTx, sWxIn; /* ours, the other's (Coop_WxMerge's copy) */
#define COOP_WX_Q 8 /* the other's parts as they came (wireless interrupt): up to two a frame, merged once */
static CoopWx sWxQ[COOP_WX_Q];
static u8 sWxQA[COOP_WX_Q]; /* (4-player mode: whose) */
static volatile u8 sWxQw, sWxQr;
static u8 sWxForB;     /* Coop_WxBuildB: the busy radio is the frame's packet, this part goes after it */
static s32 sWxBk = -1; /* the chunk the second packet took, and its sentAt: put back if it did not go */
static u16 sWxBAt;
static u8 sWxBulk; /* sWxTx goes past the particle area: the bulk room carries it */
static u32 sWxHeapLo;
/* a pointer of this console's (heap, VRAM): word-aligned; two s16 halves
   (a pair of angles, 0x02yyxxxx) are mostly not and are plain values */
static inline int Coop_WxLocal(u32 v) {
    return (v & 3) == 0 && ((v >= sWxHeapLo && v < 0x02800000u) || (v >> 24) == 0x06);
}
static u32 Coop_WxSize(const dActor_c *a) {
    const u8 *p = (const u8 *)a;
    u32 s;
    if (*(const u16 *)(p - 16) != 0x5544) /* 'UD': a used expanded-heap block */
        return 0;
    s = *(const u32 *)(p - 12);
    return s > 0x1400 ? 0x1400 : s & ~3u;
}
extern "C" char _ZTV10dBgW_KcMbg[]; /* (mods/wbt_context.cpp Coop_IsBg: a dBgActor_c's vtable at +0x124) */
/* 0: never (the camera's view of it, per console; a coin's spin), 1: always
   (dActor_c's plain values), 2: unless it looks like a pointer on either
   console (a uniqueID: the newcomer's number) */
static inline int Coop_WxKind(const dActor_c *a, u32 off) {
    if (off < COOP_WX_OFS || (off >= 0x74 && off < 0x80) || (off >= 0xc4 && off < 0xc8))
        return 0;
    if (a->actorID >= 0x120 && a->actorID <= 0x122 && /* coins: their turn, its two model matrices */
        ((off >= 0x8c && off < 0x98) || (off >= 0xd8 && off < 0x178) || (off >= 0x368 && off < 0x398)))
        return 0;
    if (off < 0xd0 && !(off >= 0xc8 && off < 0xcc))
        return 1;
    if (off >= 0x128 && off < 0x13c && *(const u32 *)((const u8 *)a + 0x124) == (u32)_ZTV10dBgW_KcMbg)
        return 0; /* a dBgActor_c's mesh collider (+0x124) registration: owner, its uniqueID,
                     clip, slotIdx (+0x138, its gActiveMeshColliders entry): each console's own
                     table (a copied slot index cleared another object's entry or left an
                     enabled-looking collider out of the table: walked through, issue #6b) */
    if (a->actorID == 0xf8 && ((off >= 0x3cc && off < 0x478) || (off >= 0x6f8 && off < 0x708)))
        return 1; /* the Wiggler's segments (positions, scales, s16 angles, spacings, timers): plain,
                     an angle pair can look like a heap pointer (0x02yyxxxx) and stay ours (L26) */
    if (a->actorID == 0xa8 && (off == 0xe4 || (off >= 0x1180 && off < 0x118c) || (off >= 0x1194 && off < 0x11b8) ||
                               (off >= 0x150 && off < 0xf50 && ((off - 0x150) & 0x1ff) >= 0x1f8)))
        return 1; /* Dorrie's s16 fields (head, ring angle, its platforms' rotations), home and ring (L13) */
    return 2;
}
static int Coop_WxNBlk(u32 size) {
    return size > COOP_WX_OFS ? (int)((size - COOP_WX_OFS + COOP_WX_BLK - 1) / COOP_WX_BLK) : 0;
}
#define COOP_WX_UBM 8192 /* uid[]'s band as bits, when it is no wider (uid[] as it is: the same answers, no search) */
static u32 sWxUidBm[COOP_WX_UBM / 32];
static u8 sWxUidBmOn;
static void Coop_WxUidBmMake(void) {
    int i;
    sWxUidBmOn = 0;
    if (sWx.nUid == 0 || sWxM->uid[sWx.nUid - 1] - sWxM->uid[0] >= COOP_WX_UBM)
        return;
    MI_CpuClear8(sWxUidBm, sizeof(sWxUidBm));
    for (i = 0; i < sWx.nUid; i++) {
        u32 d = sWxM->uid[i] - sWxM->uid[0];
        sWxUidBm[d >> 5] |= 1u << (d & 31);
    }
    sWxUidBmOn = 1;
}
static int Coop_WxIsUid(u32 v) {
    int lo = 0, hi = sWx.nUid - 1;
    /* uid[] is sorted and uniqueIDs sit in a narrow band: small ints and
       positions fall outside it, without the search */
    if (sWxM == 0 || v == 0 || hi < 0 || v < sWxM->uid[0] || v > sWxM->uid[hi])
        return 0;
    if (sWxUidBmOn) {
        u32 d = v - sWxM->uid[0];
        return (sWxUidBm[d >> 5] >> (d & 31)) & 1;
    }
    while (lo <= hi) {
        int m = (lo + hi) >> 1;
        u32 x = sWxM->uid[m];
        if (x == v)
            return 1;
        if (x < v)
            lo = m + 1;
        else
            hi = m - 1;
    }
    return 0;
}
/* first one: its uniqueID as the newcomer numbers that actor */
static u32 Coop_WxMapUid(u32 v) {
    int lo = 0, hi = sWx.nMap - 1;
    while (lo <= hi) {
        int m = (lo + hi) >> 1;
        u32 x = sWxM->mapS[m];
        if (x == v)
            return sWxM->mapD[m];
        if (x < v)
            lo = m + 1;
        else
            hi = m - 1;
    }
    return COOP_WX_GONE;
}
static u32 Coop_WxHashRange(const dActor_c *a, u32 size, u32 from, u32 to) {
    u32 h = (u32)a->actorID * 0x9e3779b1u, off;
    for (off = from; off < to && off + 4 <= size; off += 4) {
        int k = Coop_WxKind(a, off);
        u32 v = *(const u32 *)((const u8 *)a + off);
        if (k == 0)
            continue;
        if (off == 0xb0)
            v &= ~0x38u; /* mFlags' culling bits: from the camera before the session */
        if (k == 2 && (Coop_WxLocal(v) || Coop_WxIsUid(v)))
            continue; /* (a uniqueID: numbered on each console, compared by the data) */
        h = h * 31u + v + off;
    }
    return h;
}
static u16 Coop_WxBlkHash(const dActor_c *a, u32 size, int b) {
    u32 o = COOP_WX_OFS + (u32)b * COOP_WX_BLK, h = Coop_WxHashRange(a, size, o, o + COOP_WX_BLK);
    return (u16)(h ^ h >> 16);
}
/* Its id in the transfer: a level object's death id; a spawned actor the
   level made alike on both consoles but each from its own random state
   (the courtyard's three Boos, their yaw drawn at the first frame): one
   past COOP_WX_SPID, its rank among those of its kind by number (made in
   the same order on both), from COOP_WX_SPID (below the level's: indexed
   and fingerprinted at the first frame, Coop_WxFpStep). -1: not sent. */
#define COOP_WX_SPID (-0x4000)
/* spawned actors the transfer copies, by kind and rank (uniqueID order): Boos
   (TERESA 0xd1), a Pokey's body parts (SANBO_BODY 0xf1, its head SANBO a level
   object: the head alone copied, its parts ran apart again, L16 4P repairs
   every 150 frames), Dorrie's cap (DOSSY_CAP 0xa9), Wet-Dry World's water
   (WC_MIZU 0x65: its wave phase, from its own load, and gWaterHeight from it),
   the butterflies a level's butterfly makes at its first frame (BUTTERFLY 0x150:
   each console's flew its own way before the meeting, and one near a player
   turns into a 1-up, Tiny-Huge Island), the mushrooms a spawner or a
   butterfly makes (ONEUPKINOKO 0x114, SCALEUP_KINOKO 0x115), the rocks a
   rolling-rock spawner makes on its random clock (GORO_ROCK 0xdd: each
   console's rolled before the meeting; those the newcomer lacks are made
   there, Coop_WxManStep), the Spinies a Lakitu throws (TOGEZO 0x104, from
   JUGEM 0x109, Sunshine Isles, issue #15: the newcomer had none of the
   first one's, so its Lakitu's CountSpinies() < 4 threw on another clock
   and the first one's Spinies drew from the shared random state alone
   (St_Walk_Init), COOP 20 every 150 frames, the throw period; made there
   as the rocks are; COOP_FIX_SPINY). The Lakitu's own state (its throw
   timer, state, throw animation's frame, bob) is in its body, copied with
   it; its target is the closest player each frame, it draws nothing. */
static int Coop_WxMakeKind(u32 k) { /* (its ranks made where they lack) */
    return k == 0xdd || (COOP_FIX_SPINY && k == 0x104);
}
static int Coop_WxSpKind(const dActor_c *a) {
    return (a->actorID == 0xd1 || a->actorID == 0xf1 || a->actorID == 0xa9 || a->actorID == 0x65 ||
            a->actorID == 0x150 || a->actorID == 0x114 || a->actorID == 0x115 || a->actorID == 0xdd ||
            (COOP_FIX_SPINY && a->actorID == 0x104)) && a->mDeathTableID < 0 && !a->shouldBeKilled && a->mEatingPlayer == 0 &&
           !(a->mFlags & 0x60000);
}
/* A Pokey's body part goes by its head (a level object: its death id) and
   its place under it, not by number: the heads made their parts when a
   player first came near, each console in its own order (Shifting Sand
   Land 2P: parts copied onto another Pokey's, COOP 20 every repair).
   A part off any head (falling): after those, by number. */
#include "daSanbo_c.h"
static u32 Coop_WxSanboKey(const dActor_c *a) {
    const daSanbo_c *s = (const daSanbo_c *)a;
    int k = 0;
    while (s != 0 && s->actorID == 0xf1 && k < 16) {
        s = s->mPrevSegment;
        k++;
    }
    if (s != 0 && s->actorID == 0xf0 && s->mDeathTableID >= 0 && k < 16)
        return (u32)s->mDeathTableID << 8 | (u32)k;
    return 0xff000000u | (a->uniqueID & 0xffffffu);
}
#if COOP_FIX_SANBOKILL
/* A body part removed here leaves its Pokey's chain as UnlinkSegment does
   (retail's knock-offs: the part above points past it, the one below hangs
   from the one above), only where the links still name it (a part already
   knocked off kept its own two). Its own pointers stay: it may run a last
   frame before it goes. */
static void Coop_SanboCut(dActor_c *a) {
    daSanbo_c *s = (daSanbo_c *)a, *p, *n;
    if (a->actorID != 0xf1 || a->shouldBeKilled)
        return;
    p = s->mPrevSegment;
    n = s->mNextSegment;
    if (p != 0 && p->mNextSegment == s)
        p->mNextSegment = n;
    if (n != 0 && n->mPrevSegment == s)
        n->mPrevSegment = p;
}
#endif
/* the part (or head) it hangs from, alive, else 0 */
static const dActor_c *Coop_WxSanboPrev(const dActor_c *a) {
    const daSanbo_c *p = ((const daSanbo_c *)a)->mPrevSegment;
    if (p == 0 || p->shouldBeKilled || (p->actorID != 0xf0 && p->actorID != 0xf1))
        return 0;
    return p;
}
/* its make's param: the one above it by its transfer id (here its number) */
#define COOP_WX_STOK 0xf4000000u
static s16 Coop_WxDid(const dActor_c *a) {
    const dActor_c *x;
    int n = 0;
    if (a->mDeathTableID >= 0)
        return a->mDeathTableID;
    if (!Coop_WxSpKind(a))
        return -1;
    if (a->actorID == 0xf1) {
        u32 ka = Coop_WxSanboKey(a);
        for (x = dActor_c::Next(0); x != 0; x = dActor_c::Next(x))
            if (x->actorID == 0xf1 && x != a && Coop_WxSpKind(x) && Coop_WxSanboKey(x) < ka)
                n++;
        return (s16)(COOP_WX_SPID + n);
    }
    for (x = dActor_c::Next(0); x != 0; x = dActor_c::Next(x))
        if (x->actorID == a->actorID && x->uniqueID < a->uniqueID && Coop_WxSpKind(x))
            n++;
    return (s16)(COOP_WX_SPID + n);
}
static int Coop_WxLevelObj(const dActor_c *a) {
    return a->actorID != 0xbf && !a->shouldBeKilled && Coop_WxDid(a) != -1;
}
#include "Heap.h"
extern "C" void Coop_AnimFlush(void); /* coop_anim.cpp */
/* No room in the root heap (Bob-omb Battlefield: ~21 KB at most, the host's
   tables ~19 KB + the margin): the tables go in a hole between the loaded
   overlays (Coop_GapAlloc, coop_anim.cpp). An overlay that comes over it: the
   transfer stops at once (Coop_WxGapCheck, each entry), nothing written there. */
extern "C" void *Coop_GapAlloc(u32 size, int align);
extern "C" mHeap::Heap_t *GAME_HEAP_PTR;
extern "C" mHeap::Heap_t *Coop_ExHeap(void); /* mods/extra/coop_anim.cpp: the ARM7 arena's heap */
extern "C" int Coop_GapFree(void *p);
extern "C" int Coop_GapOk(const void *p);
static u8 sWxGap; /* (sWxM a hole's, not the heap's) */
static void Coop_WxFree(void) {
    mHeap::Heap_t *ex = Coop_ExHeap();
    if (sWxM != 0 && sWxGap)
        Coop_GapFree(sWxM);
    else if (sWxM != 0 && ex != 0 && (u32)sWxM - (u32)ex->heapStart < ex->heapSize)
        ex->VDeallocate(sWxM);
    else if (sWxM != 0 && GAME_HEAP_PTR != 0 && (u32)sWxM - (u32)GAME_HEAP_PTR->heapStart < GAME_HEAP_PTR->heapSize)
        GAME_HEAP_PTR->VDeallocate(sWxM);
    else if (sWxM != 0)
        Memory::Deallocate(sWxM, Memory::rootHeapPtr);
    sWxM = 0;
    sWxGap = 0;
}
static void Coop_WxEnd(int fail);
static void Coop_WxGapCheck(void) {
    if (!sWxGap || sWxM == 0 || Coop_GapOk(sWxM))
        return;
    Coop_Log(188, (int)((u32)sWxM & 0xffffff), (int)sWxSz, 0);
    sWxM = 0; /* (an overlay's now: untouched) */
    sWxGap = 0;
    if (sWx.on && !sWx.done)
        Coop_WxEnd(1);
}
/* at the hold: this console's level objects by death id, and its actors' numbers */
static int Coop_WxIndex(void) {
    dActor_c *x;
    mHeap::Heap_t *ex;
    int i;
    if (sWxM == 0) {
        /* Never Memory::Allocate blind: a heap stops the game (OS_Terminate,
           both consoles frozen at the meeting) when it cannot, and the short
           form takes the current heap (in a level: the level's own, nearly
           full). The root heap, named; room asked first,
           the kept animation files let go if short (coop_anim.cpp); still short:
           no transfer (95), each alone as before. 155: KB free before, after, need */
        u32 nA = 0, nB = 0, nU = 0, src = sWx.role == 1, need, r0, r;
        for (x = dActor_c::Next(0); x != 0; x = dActor_c::Next(x)) { /* (the loop below, counted) */
            u32 z;
            if (x->uniqueID != 0)
                nU++;
            if (!Coop_WxLevelObj(x) || (z = Coop_WxSize(x)) == 0)
                continue;
            nA++;
            if ((z = (u32)Coop_WxNBlk(z)) <= 255)
                nB += z;
        }
        sWxCapU = (u16)(nU < COOP_WX_MAXU ? nU : COOP_WX_MAXU);
        sWxCapA = (u16)(nA < COOP_WX_MAXA ? nA : COOP_WX_MAXA);
        sWxCapB = sWx.role == 4 ? 0 : (u16)(nB < COOP_WX_MAXB ? nB : COOP_WX_MAXB);
        sWxCapM = sWx.role == 2 ? 0 : sWxCapA; /* (a map: the first one, role 4) */
        sWxCapC = !src ? 0 : (u16)((sWxCapB + 31) / 32); /* (words of the dirty bits: every block can go, none lost) */
        sWxRoom = sFour ? COOP_WX4_DATA : COOP_WX_DATA; sWxWin = sFour ? COOP_WX_WMAX : 16;
        sWxRawRoom = sWxRoom + (COOP_WX_RAW - COOP_WX_DATA);
        sWxSz = sizeof(CoopWxMem) + (u32)sWxRoom * (COOP_WX_R + COOP_WX_RR) + (src ? COOP_WX_R * (u32)sWxRawRoom : 0) +
                sWxCapA * (u32)(sizeof(dActor_c *) + 4 + 2 + 2 + 2 + 1) + sWxCapB * 2u + sWxCapU * 4u +
                sWxCapM * 8u + sWxCapC * 4u + 4;
        sWxSz = (sWxSz + 3) & ~3u;
        need = sWxSz + 0x2000;
        r0 = r = Memory::rootHeapPtr->VMaxAllocatableSize();
        if ((ex = Coop_ExHeap()) != 0 && ex->VMaxAllocatableSize() >= sWxSz &&
            (sWxM = (CoopWxMem *)ex->VAllocate(sWxSz, 4)) != 0) {
            /* (the ARM7 arena's heap first: the root stays the game's) */
            Coop_Log(187, (int)((u32)sWxM & 0xffffff), (int)sWxSz, -1);
        } else if (r < need && GAME_HEAP_PTR != 0 && GAME_HEAP_PTR->VMaxAllocatableSize() >= sWxSz + 0x1000 &&
            (sWxM = (CoopWxMem *)GAME_HEAP_PTR->VAllocate(sWxSz, 4)) != 0) {
            /* (the actors' heap: ~54 KB free in Bob-omb Battlefield with every
               actor there; freed through the root, Coop_AnHeapFree finds its heap) */
            Coop_Log(187, (int)((u32)sWxM & 0xffffff), (int)sWxSz, (int)(r >> 10));
        } else if (r < need && (sWxM = (CoopWxMem *)Coop_GapAlloc(sWxSz, 4)) != 0) {
            sWxGap = 1;
            Coop_Log(187, (int)((u32)sWxM & 0xffffff), (int)sWxSz, (int)(r >> 10));
        }
        if (sWxM == 0 && r < need) {
            Coop_AnimFlush();
            r = Memory::rootHeapPtr->VMaxAllocatableSize();
        }
        Coop_Log(155, (int)(r0 >> 10), (int)(r >> 10), (int)(need >> 10));
        Coop_Log(158, (int)nA, (int)nB, (int)nU);
        if (sWxM == 0 && r >= need)
            sWxM = (CoopWxMem *)Memory::Allocate(sWxSz, 4, Memory::rootHeapPtr);
        if (sWxM != 0) { /* the arrays after the struct: 4-byte ones, 2-byte, then bytes */
            u8 *p = (u8 *)(sWxM + 1);
            sWxM->chunk = p, p += (u32)sWxRoom * COOP_WX_R;
            sWxM->rxc = p, p += (u32)sWxRoom * COOP_WX_RR;
            sWxM->raw = p;
            p += src ? COOP_WX_R * (u32)sWxRawRoom : 0;
            sWxM->idx = (dActor_c **)p, p += sWxCapA * sizeof(dActor_c *);
            sWxM->idxU = (u32 *)p, p += sWxCapA * 4u;
            sWxM->uid = (u32 *)p, p += sWxCapU * 4u;
            sWxM->mapS = (u32 *)p, p += sWxCapM * 4u;
            sWxM->mapD = (u32 *)p, p += sWxCapM * 4u;
            sWxM->dirty = (u32 *)p, p += sWxCapC * 4u;
            sWxM->idxD = (s16 *)p, p += sWxCapA * 2u;
            sWxM->idxK = (u16 *)p, p += sWxCapA * 2u;
            sWxM->fOff = (u16 *)p, p += sWxCapA * 2u;
            sWxM->fp = (u16 *)p, p += sWxCapB * 2u;
            sWxM->fN = p;
            if (sWxCapC != 0)
                MI_CpuClear8(sWxM->dirty, sWxCapC * 4u);
        }
    }
    if (sWxM == 0)
        return 0;
    sWx.nIdx = sWx.nUid = 0;
    for (x = dActor_c::Next(0); x != 0; x = dActor_c::Next(x)) {
        u32 u = x->uniqueID;
        if (sWx.nUid < sWxCapU && u != 0) {
            for (i = sWx.nUid; i > 0 && sWxM->uid[i - 1] > u; i--)
                sWxM->uid[i] = sWxM->uid[i - 1];
            sWxM->uid[i] = u;
            sWx.nUid++;
        } else if (u != 0) {
            sWx.full |= 2; /* (its number would travel as a plain value: log 146) */
        }
        if (!Coop_WxLevelObj(x) || Coop_WxSize(x) == 0)
            continue;
        if (sWx.nIdx >= sWxCapA) {
            sWx.full |= 1; /* left out of the transfer */
            continue;
        }
        {
            s16 d = Coop_WxDid(x);
            for (i = sWx.nIdx; i > 0 && sWxM->idxD[i - 1] > d; i--) {
                sWxM->idx[i] = sWxM->idx[i - 1];
                sWxM->idxD[i] = sWxM->idxD[i - 1];
            }
            sWxM->idx[i] = x;
            sWxM->idxD[i] = d;
        }
        sWx.nIdx++;
    }
    for (i = 0; i < sWx.nIdx; i++) {
        /* its kind, and its rank among those of its death id and kind
           (uniqueID order) in bits 12-15: a death id is shared by what an
           object makes at its creation (an UPDOWN_LIFT's watcher and its two
           lifts, BoB: the first of them was paired with the first over
           there, the lifts never copied, apart for 270 frames) */
        int j, r = 0;
        for (j = i - 1; j >= 0 && sWxM->idxD[j] == sWxM->idxD[i]; j--)
            r += sWxM->idx[j]->actorID == sWxM->idx[i]->actorID && sWxM->idx[j]->uniqueID < sWxM->idx[i]->uniqueID;
        for (j = i + 1; j < sWx.nIdx && sWxM->idxD[j] == sWxM->idxD[i]; j++)
            r += sWxM->idx[j]->actorID == sWxM->idx[i]->actorID && sWxM->idx[j]->uniqueID < sWxM->idx[i]->uniqueID;
        sWxM->idxU[i] = sWxM->idx[i]->uniqueID;
        sWxM->idxK[i] = (u16)(sWxM->idx[i]->actorID | (r > 15 ? 15 : r) << 12);
        sWxM->fN[i] = 0;
    }
    Coop_WxUidBmMake();
    return 1;
}
/* the level object with this death id and kind: its place in idx[] (-1:
   none; a binary search, on the ids kept at the indexing: the actor may be
   gone since) */
static int Coop_WxFindI(s16 id, u16 kind) {
    int lo = 0, hi = sWx.nIdx - 1, m;
    while (lo <= hi) {
        m = (lo + hi) >> 1;
        if (sWxM->idxD[m] == id) {
            while (m > 0 && sWxM->idxD[m - 1] == id)
                m--; /* (a shared id: the one of this kind) */
            for (; m < sWx.nIdx && sWxM->idxD[m] == id; m++)
                if (sWxM->idxK[m] == kind)
                    return m;
            return -1;
        }
        if (sWxM->idxD[m] < id)
            lo = m + 1;
        else
            hi = m - 1;
    }
    return -1;
}
/* idx[i] is still the actor it was (the two play on while the world goes) */
static int Coop_WxAlive(int i) {
    dActor_c *a = sWxM->idx[i];
    return Coop_WxSize(a) != 0 && a->uniqueID == sWxM->idxU[i] && !a->shouldBeKilled;
}
/* Coop_WxAlive and still in the actor list, for a write or a kill: a dead
   one's heap block, merged into the free one before it, keeps its 'UD' and
   its number (L13 4P: a fallen rock indexed at the repair's start, written
   on three consoles of four, the star rock on the fourth: COOP 20). One
   search per actor and chunk (sWxLvI: the last one found, per TakeData). */
static int sWxLvI = -1;
static int Coop_WxIdxLive(int i) {
    if (!Coop_WxAlive(i))
        return 0;
    if (i == sWxLvI)
        return 1;
    if (dActor_c::FindWithID(sWxM->idxU[i]) != sWxM->idx[i])
        return 0;
    sWxLvI = i;
    return 1;
}
#define COOP_WX_MK 8
static dActor_c *sWxMkA[COOP_WX_MK]; /* the ones made here this transfer (not indexed: their blocks follow) */
static u32 sWxMkU[COOP_WX_MK];
static s16 sWxMkId[COOP_WX_MK];
static u16 sWxMkK[COOP_WX_MK];
static u8 sWxMkN;
static dActor_c *sWxLtA; /* the late rock being packed (Coop_WxFillLate) (0: the next to find) */
static u32 sWxLtU, sWxLtLast; /* its uniqueID; the last one packed */
static s16 sWxLtB;            /* its next block (-1: its make) */
static u8 sWxLtDone;
static void Coop_WxReset(void) {
    sNsMrgAll = 1;
    Coop_WxFree();
    MI_CpuClear8(&sWx, sizeof(sWx));
    sWxMkN = 0;
    sWxLtA = 0;
    sWxLtLast = 0;
    sWxLtDone = 0;
    sWx.on = 1;
    sWx.age = sLvAge;
    sWx.sentAt[0] = 0xffff;
    sWx.pcmdLast = COOP_LS_MEET - 1;
    sWxBulk = 0;
    {
        OSIntrMode e = OS_DisableInterrupts();
        sWxQr = sWxQw; /* nothing of an old session read as this one's */
        OS_RestoreInterrupts(e);
    }
    sWxBk = -1;
    if (sWxHeapLo == 0)
        sWxHeapLo = OS_GetInitArenaLo(0);
    sWxRoom = sFour ? COOP_WX4_DATA : COOP_WX_DATA; sWxWin = sFour ? COOP_WX_WMAX : 16;
    sWxRawRoom = sWxRoom + (COOP_WX_RAW - COOP_WX_DATA);
    if (sFour) { /* the host's plan says who has the world */
        static const u8 kRole[4] = {3, 1, 2, 4};
        const CoopPlan *pl = Coop_Plan4();
        int k;
        sWx.role = kRole[sNsRole & 3];
        sWx.sAid = sWx.nAid = 0xff;
        for (k = 0; k < COOP_MAX_PLAYERS; k++) {
            u8 v = pl->pl[k];
            if ((v >> 3) != sNsGen)
                continue;
            if ((v & 7) == 1)
                sWx.sAid = (u8)k;
            else if ((v & 7) == 2)
                sWx.nAid = (u8)k;
        }
        for (k = 0; k < sNs.nm; k++) /* (the source's stream and the newcomer's: every other member takes them) */
            sWx.rcv |= (u8)(1u << sNs.m[k].aid);
        Coop_Log(93, sWx.role, sWx.sAid, sWx.nAid * 100 + sWx.rcv);
        if (sWx.role == 3 || sWx.sAid == 0xff || sWx.nAid == 0xff) {
            sWx.role = 3; /* the same fresh level: nothing to send */
            sWx.done = 1;
        }
    }
}
/* Both consoles, at the same frames: index the level objects at frame MF,
   then fingerprint them by death id, COOP_WX_K ids a frame (each object at
   the frame its id says, the same frame on both: two objects with the same
   fingerprint then are the same, and stay so). */
static void Coop_WxFpStep(s32 F) {
    s32 lo, hi;
#if COOP_PERF
    u32 t0 = OS_GetTickLo(), t1;
#endif
    if (!sWx.on || sWx.done || sWx.role == 3 || F < sWxMF || sWx.tab == 2)
        return;
    if (sWx.tab == 0) {
        int ok = Coop_WxIndex();
#if COOP_PERF
        t1 = OS_GetTickLo();
        sPfIx += (u16)(t1 - t0);
        t0 = t1;
#endif
        if (!ok) {
            sWx.done = sWx.fail = 2; /* no room for the tables: as before the transfer, each alone */
            Coop_Log(95, 0, (int)sWxSz, sWx.role * 10 + 2);
            return;
        }
        sWx.tab = 1;
        if (sWx.role == 4) { /* (it has the world: no fingerprints, the index for the chunks) */
            sWx.tab = 2;
            return;
        }
    }
    lo = (F - sWxMF) * COOP_WX_K;
    hi = lo + COOP_WX_K;
    for (; sWx.fpCur < sWx.nIdx && sWxM->idxD[sWx.fpCur] < hi; sWx.fpCur++) {
        int i = sWx.fpCur, b, n;
        dActor_c *a = sWxM->idx[i];
        u32 size;
        if (!Coop_WxAlive(i))
            continue; /* (an id whose frame went by before the tables, a role known late: taken
                         now, not left out; a fingerprint of another frame than the other's) */
        size = Coop_WxSize(a);
        n = Coop_WxNBlk(size);
        if (n > 255 || sWx.nFp + n > sWxCapB) {
            sWx.full |= 4; /* not compared: never sent */
            continue;
        }
        sWxM->fOff[i] = sWx.nFp;
        for (b = 0; b < n; b++)
            sWxM->fp[sWx.nFp + b] = Coop_WxBlkHash(a, size, b);
        sWx.nFp = (u16)(sWx.nFp + n);
        sWxM->fN[i] = (u8)n;
    }
    if (sWx.fpCur >= sWx.nIdx)
        sWx.tab = 2;
#if COOP_PERF
    sPfFp += (u16)(OS_GetTickLo() - t0);
#endif
}
/* the newcomer's stream: its objects' fingerprints, records c.. (those taken) */
static int Coop_WxFillMan(u16 c, u8 *out, u16 *end) {
    int len = 0;
    for (; c < sWx.fpCur; c++) {
        int n = sWxM->fN[c], b;
        u32 u = sWxM->idxU[c];
        if (n == 0)
            continue;
        if (len + 9 + 2 * n > sWxRoom) {
            if (len == 0) { /* (one alone past a chunk: 4-player mode, a big actor, not compared) */
                sWx.full |= 4;
                continue;
            }
            break;
        }
        out[len++] = (u8)sWxM->idxD[c];
        out[len++] = (u8)(sWxM->idxD[c] >> 8);
        out[len++] = (u8)sWxM->idxK[c];
        out[len++] = (u8)(sWxM->idxK[c] >> 8);
        out[len++] = (u8)n;
        out[len++] = (u8)u;
        out[len++] = (u8)(u >> 8);
        out[len++] = (u8)(u >> 16);
        out[len++] = (u8)(u >> 24);
        for (b = 0; b < n; b++) {
            u16 h = sWxM->fp[sWxM->fOff[c] + b];
            out[len++] = (u8)h;
            out[len++] = (u8)(h >> 8);
        }
    }
    *end = c;
    return len;
}
/* first one: block b of idx[i] goes */
/* The stream, once all the newcomer's fingerprints are in (Coop_WxGen waits
   for that): items 0..nKill-1 the kill records, then nMake make records,
   then fingerprinted block g at item nKill + nMake + g if its dirty bit is set (in the indexes' order: fOff
   grows with i). Nothing can overflow (the old ring dropped blocks). */
static void Coop_WxPush(int i, int b) {
    u32 g;
    if (b == 0xff)
        return; /* (a kill: item i of killId[], counted by the caller) */
    g = (u32)sWxM->fOff[i] + (u32)b;
    if (g >= sWx.nFp || g >= (u32)sWxCapC * 32u) {
        sWx.nLost++;
        return;
    }
    if (!((sWxM->dirty[g >> 5] >> (g & 31)) & 1)) {
        sWxM->dirty[g >> 5] |= 1u << (g & 31);
        sWx.chgPk++; /* (blocks to send, log 176) */
    }
}
/* a record: death id, kind, block, which words, then each word in 1..4
   bytes (its sign-extended low bytes), 2 bits of length each */
/* An animation goes as its file: an animated model's BCA pointer (+0x60, a
   dExtAnm2Model_c's second one +0x64 too) is a heap address on each console,
   sent as COOP_WX_FTOK | its FAT id (Coop_FileId) and taken back as this
   console's copy of the file (Coop_FilePtr): else two consoles playing
   different animations of an object (Bowser's) stayed apart for good. */
#include "BCA_File.h"
#include "SharedFilePtr.h"
#include "nitro/os/cache.h"
#include "dExtSimpleModel_c.h"
int Coop_Models(dActor_c *a, dExtSimpleModel_c **out); /* mods/wbt_context.cpp */
int Coop_FileId(const void *ptr);
void *Coop_FilePtr(int id);
/* The loaded files' table (CoopSync, 128) is full in a big level (Bowser's
   arena: 120 held): every file a load takes is noted here too, 384 of them
   (Coop_LoadFile sent to Coop_LoadFileX once, Coop_CapHookIn). */
#define COOP_FILES_N 384
static SharedFilePtr *sFiles[COOP_FILES_N];
static u32 sLfTramp[4];
extern "C" void *Coop_LoadFile(SharedFilePtr *f);
extern "C" void *Coop_LoadFileX(SharedFilePtr *f) {
    void *p = ((void *(*)(SharedFilePtr *))(void *)sLfTramp)(f);
    int i, j = -1;
    if (p == 0)
        return p; /* (any time, any overlay's: Bowser's handles sit where the lobby's (ov075) were, and a
                     level's load before Coop_IsActive; an entry is checked when read, Coop_WxFileOk) */
    for (i = 0; i < COOP_FILES_N; i++) {
        SharedFilePtr *e = sFiles[i];
        if (e == f)
            return p;
        if (j < 0 && (e == 0 || e->numRefs == 0 || e->filePtr == 0))
            j = i;
    }
    if (j >= 0)
        sFiles[j] = f;
    return p;
}
static void Coop_LoadFileHook(void) {
    volatile u32 *f = (volatile u32 *)(void *)&Coop_LoadFile;
    if (sLfTramp[0] != 0)
        return;
#if COOP_PERF
    if (f[0] != 0xe51ff004u)
        return; /* (the profile's hook first, ours chained after it: coop_prof.cpp) */
#endif
    sLfTramp[0] = f[0];
    sLfTramp[1] = f[1];
    sLfTramp[2] = 0xe51ff004u; /* (an ldr pc, [pc, #-4] pair moved runs the same) */
    sLfTramp[3] = (u32)f + 8;
    DC_FlushRange(sLfTramp, 16);
    IC_InvalidateRange(sLfTramp, 16);
    f[1] = (u32)(void *)&Coop_LoadFileX;
    f[0] = 0xe51ff004u;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
/* an entry still a loaded file (its handle's overlay may be gone: its words anything) */
static int Coop_WxFileOk(const SharedFilePtr *e) {
    const u8 *q;
    if (e == 0 || e->numRefs == 0 || (u32)e->filePtr < sWxHeapLo || (u32)e->filePtr >= 0x02400000u || ((u32)e->filePtr & 3))
        return 0;
    q = (const u8 *)e->filePtr;
    return *(const u16 *)(q - 16) == 0x5544; /* ('UD': a used expanded-heap block) */
}
static int Coop_WxFileId(const void *ptr) {
    int i = Coop_FileId(ptr);
    if (i != 0 || ptr == 0)
        return i;
    for (i = 0; i < COOP_FILES_N; i++) {
        SharedFilePtr *e = sFiles[i];
        if (e != 0 && e->filePtr == ptr && Coop_WxFileOk(e))
            return e->fileID;
    }
    return 0;
}
static void *Coop_WxFilePtr(int id) {
    void *p = Coop_FilePtr(id);
    int i;
    for (i = 0; p == 0 && i < COOP_FILES_N; i++) {
        SharedFilePtr *e = sFiles[i];
        if (e != 0 && e->fileID == id && Coop_WxFileOk(e))
            p = e->filePtr;
    }
    return p;
}
extern "C" char _ZTV17dExtSimpleModel_c[];
extern "C" char _ZTV15dExtAnm2Model_c[];
#define COOP_WX_FTOK 0xf7000000u
/* A pointer to a player (a Goomba's mClosestPlayer 0x438, any enemy's
   target): each console's daPly_c is its own heap block, so the pointer goes
   as COOP_WX_PTOK | the player's aid and comes back as this console's player
   of that aid. Kept as ours, the newcomer's Goomba chased another player
   than everyone else's till its next ChooseTarget (L8 2P, COOP 20 after a
   rejoin). */
#define COOP_WX_PTOK 0xf6000000u
static int Coop_WxPlyAid(u32 v) {
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *q = gPlayers[sNs.scan[i]];
        if (q != 0 && (u32)q == v && Coop_SesPly(sNs.scan[i]) != 0)
            return i;
    }
    return -1;
}
/* its animated models (offsets) a block from o touches the playback of; two: bit k, a second file */
static dActor_c *sAmA; /* (Coop_WxTakeData: the last actor's models, found once for its blocks) */
static dExtSimpleModel_c *sAmMs[2];
static int sAmN;
static int Coop_WxAnimMods(dActor_c *a, u32 o, u32 *mo, u8 *two) {
    dExtSimpleModel_c *ms[2];
    int j, nm = 0, n = 0;
    if (o + COOP_WX_BLK > 0xd4 + 0x54) {
        if (a != sAmA) {
            sAmN = Coop_Models(a, sAmMs);
            sAmA = a;
        }
        n = sAmN;
        ms[0] = sAmMs[0];
        ms[1] = sAmMs[1];
    }
    *two = 0;
    for (j = 0; j < n; j++)
        if (*(u32 *)ms[j] != (u32)_ZTV17dExtSimpleModel_c) {
            if (*(u32 *)ms[j] == (u32)_ZTV15dExtAnm2Model_c)
                *two |= (u8)(1u << nm);
            mo[nm++] = (u32)((u8 *)ms[j] - (u8 *)a);
        }
    return nm;
}
static int Coop_WxIsFile(const u32 *mo, int nm, u8 two, u32 off) {
    int k;
    for (k = 0; k < nm; k++)
        if (off == mo[k] + 0x60 || (((two >> k) & 1) && off == mo[k] + 0x64))
            return 1;
    return 0;
}
/* A late rock's records (Coop_WxFillLate) go by its rank when packed, past
   COOP_WX_SPID + COOP_WX_LATE: an index's id is a rank at the index's frame,
   and the rock that had it then may be gone (fallen) or another one. */
#define COOP_WX_LATE 32
static u8 sWxPkLate;
static int Coop_WxIsLate(s16 id, u16 aid) {
    return (aid & 0xfff) == 0xdd && id >= COOP_WX_SPID + COOP_WX_LATE && id < COOP_WX_SPID + 64;
}
static int Coop_WxPack(u8 *out, const dActor_c *a, u16 kind, int blk, u16 mask, const u32 *w, int n, int room) {
    u8 tag[4] = {0, 0, 0, 0}, body[64];
    int bl = 0, i, len = 0, need;
    for (i = 0; i < n; i++) {
        s32 v = (s32)w[i];
        int nb = v == (s8)v ? 1 : v == (s16)v ? 2 : v == ((s32)((u32)v << 8) >> 8) ? 3 : 4, j;
        tag[i >> 2] |= (u8)((nb - 1) << ((i & 3) * 2));
        for (j = 0; j < nb; j++)
            body[bl++] = (u8)((u32)v >> (j * 8));
    }
    need = 7 + ((n + 3) >> 2) + bl;
    if (need > room)
        return -1;
    {
        s16 d = Coop_WxDid(a);
        if (sWxPkLate && d >= COOP_WX_SPID && d < COOP_WX_SPID + COOP_WX_LATE)
            d += COOP_WX_LATE; /* (a late rock: its rank now, never an index's) */
        out[len++] = (u8)d;
        out[len++] = (u8)(d >> 8);
    }
    out[len++] = (u8)kind; /* (with its rank: idxK) */
    out[len++] = (u8)(kind >> 8);
    out[len++] = (u8)blk;
    out[len++] = (u8)mask;
    out[len++] = (u8)(mask >> 8);
    Coop_Cpy(tag, out + len, (u32)((n + 3) >> 2));
    len += (n + 3) >> 2;
    Coop_Cpy(body, out + len, (u32)bl);
    return len + bl;
}
/* the first one's stream: the blocks the newcomer's differ in, records c..;
   raw: the same records with our own values (our uniqueIDs) */
/* Rolling rocks made by their spawner while the transfer runs (after the
   first one's indexing): the newcomer's spawner, apart till the transfer,
   made none then. At the stream's end (before the spawned actors' section)
   each goes whole: a make (no-op where it is) and all its blocks, applied on
   every console at one frame (one found by its kind and rank where it is not
   indexed: Coop_WxObj). L13 4P: a rock rolling on three consoles of four,
   COOP 20 at the next fingerprint. */
static dActor_c *Coop_WxObj(s16 id, u16 kind) {
    dActor_c *x;
    int n = 0;
    for (x = dActor_c::Next(0); x != 0; x = dActor_c::Next(x))
        if (x->actorID == (kind & 0xfff) && !x->shouldBeKilled && Coop_WxDid(x) == id && n++ == (kind >> 12))
            return x;
    return 0;
}
static int Coop_WxLateRock(const dActor_c *a) {
    s16 id;
    int i;
    if (a->actorID != 0xdd || !Coop_WxSpKind(a))
        return 0;
    id = Coop_WxDid(a);
    i = Coop_WxFindI(id, 0xdd);
    return !(i >= 0 && sWxM->idx[i] == a && Coop_WxAlive(i));
}
/* a block's words as FillData packs them: w the newcomer's, wr ours */
static int Coop_WxBlkWords(dActor_c *a, u32 size, u32 o, u32 *w, u32 *wr, u16 *maskOut) {
    u32 fmo[2], off;
    u8 ftwo;
    u16 mask = 0;
    int fnm = Coop_WxAnimMods(a, o, fmo, &ftwo), i, n = 0, pa;
    for (i = 0; i < 16; i++) {
        u32 v;
        int k;
        off = o + (u32)i * 4;
        if (off + 4 > size)
            break;
        k = Coop_WxKind(a, off);
        v = *(const u32 *)((const u8 *)a + off);
        if (fnm != 0 && v != 0 && Coop_WxIsFile(fmo, fnm, ftwo, off)) {
            int id = Coop_WxFileId((const void *)v);
            if (id != 0) {
                wr[n] = COOP_WX_FTOK | (u32)id;
                mask |= (u16)(1u << i);
                w[n++] = COOP_WX_FTOK | (u32)id;
            }
            continue;
        }
        if (k == 2 && Coop_WxLocal(v) && (pa = Coop_WxPlyAid(v)) >= 0) {
            wr[n] = COOP_WX_PTOK | (u32)pa; /* (both streams: each takes its own player back) */
            mask |= (u16)(1u << i);
            w[n++] = COOP_WX_PTOK | (u32)pa;
            continue;
        }
        if (k == 0 || v == 0 || (k == 2 && Coop_WxLocal(v)))
            continue;
        wr[n] = v;
        if (k == 2 && Coop_WxIsUid(v))
            v = Coop_WxMapUid(v);
        mask |= (u16)(1u << i);
        w[n++] = v;
    }
    *maskOut = mask;
    return n;
}
static int Coop_WxFillLate(u8 *out, u8 *raw, u16 *rawLen, u8 *cut) {
    int len = 0, rl = 0;
    *cut = 0;
    sAmA = 0;
    sWxPkLate = 1;
    while (!sWxLtDone) {
        dActor_c *a = sWxLtA;
        u32 size;
        int nb;
        if (a != 0 && (Coop_WxSize(a) == 0 || a->uniqueID != sWxLtU || a->shouldBeKilled ||
                       (COOP_FIX_WXDEAD && dActor_c::FindWithID(sWxLtU) != a))) {
            sWxLtLast = sWxLtU; /* (gone meanwhile: its records so far are no-ops there) */
            sWxLtA = a = 0;
        }
        if (a == 0) { /* the next late rock, by uniqueID */
            dActor_c *x, *best = 0;
            for (x = dActor_c::Next(0); x != 0; x = dActor_c::Next(x))
                if (x->uniqueID > sWxLtLast && (best == 0 || x->uniqueID < best->uniqueID) && Coop_WxLateRock(x))
                    best = x;
            if (best == 0) {
                sWxLtDone = 1;
                break;
            }
            sWxLtA = a = best;
            sWxLtU = best->uniqueID;
            sWxLtB = -1;
        }
        size = Coop_WxSize(a);
        nb = Coop_WxNBlk(size);
        if (sWxLtB < 0) {
            u32 mw[6];
            int ml;
            mw[0] = a->param1;
            mw[1] = (u32)a->mPos.x;
            mw[2] = (u32)a->mPos.y;
            mw[3] = (u32)a->mPos.z;
            mw[4] = (u32)(u16)a->mAngle.x | (u32)(u16)a->mAngle.y << 16;
            mw[5] = (u32)(u16)a->mAngle.z | (u32)(u8)a->mAreaId << 16;
            ml = Coop_WxPack(out + len, a, 0xdd, 0xfe, 0x3f, mw, 6, sWxRoom - len);
            if (ml < 0 || rl + ml > sWxRawRoom)
                break;
            Coop_Cpy(out + len, raw + rl, (u32)ml);
            len += ml;
            rl += ml;
            sWxLtB = 0;
            Coop_Log(230, (int)(sWxLtU & 0xffff), Coop_WxDid(a), nb);
        }
        while (sWxLtB < nb) {
            u32 w[16], wr[16];
            u16 mask;
            int n = Coop_WxBlkWords(a, size, COOP_WX_OFS + (u32)sWxLtB * COOP_WX_BLK, w, wr, &mask), l1, l2 = -1;
            l1 = Coop_WxPack(out + len, a, 0xdd, sWxLtB, mask, w, n, sWxRoom - len);
            if (l1 >= 0)
                l2 = Coop_WxPack(raw + rl, a, 0xdd, sWxLtB, mask, wr, n, sWxRawRoom - rl);
            if (l1 < 0 || l2 < 0) {
                *cut = 1; /* (its next blocks in the next chunk: applied with them) */
                break;
            }
            len += l1;
            rl += l2;
            sWxLtB++;
        }
        if (sWxLtB < nb)
            break;
        sWxLtLast = sWxLtU;
        sWxLtA = 0;
    }
    sWxPkLate = 0;
    *rawLen = (u16)rl;
    return len;
}
static int Coop_WxFillData(u16 c, u8 *out, u8 *raw, u16 *rawLen, u16 *end, u8 *cut) {
    int len = 0, rl = 0, ci = 0, lastAi = -1, lastBlk = 0;
    sAmA = 0; /* (Coop_WxAnimMods: found again) */
#if COOP_FIX_WXDEAD
    sWxLvI = -1; /* (Coop_WxIdxLive: found again, this chunk) */
#endif
    int oC = -1, oLen = 0, oRl = 0, oAi = -1, oBlk = 0; /* where the object being packed began in this chunk */
    for (; c < sWx.nChg; c++) {
        int ai, blk;
        dActor_c *a;
        if (c < sWx.nKill) {
            ai = c;
            blk = 0xff;
        } else if (c < sWx.nKill + sWx.nMake) {
            /* make: what the newcomer needs to make it as ours is (kind, death
               id, then param, position, angles, area) */
            u32 mw[6];
            int ml;
            ai = sWx.makeI[c - sWx.nKill];
            if (!(COOP_FIX_WXDEAD ? Coop_WxIdxLive(ai) : Coop_WxAlive(ai)))
                continue;
            a = sWxM->idx[ai];
            mw[0] = a->param1;
            if (a->actorID == 0xf1) {
                const dActor_c *pv = Coop_WxSanboPrev(a);
                s16 pid = pv != 0 ? Coop_WxDid(pv) : -1;
                if (pid == -1)
                    continue;
                mw[0] = COOP_WX_STOK | (u32)(pv->actorID & 0xff) << 16 | (u16)pid;
            }
            mw[1] = (u32)a->mPos.x;
            mw[2] = (u32)a->mPos.y;
            mw[3] = (u32)a->mPos.z;
            mw[4] = (u32)(u16)a->mAngle.x | (u32)(u16)a->mAngle.y << 16;
            mw[5] = (u32)(u16)a->mAngle.z | (u32)(u8)a->mAreaId << 16;
            ml = Coop_WxPack(out + len, a, sWxM->idxK[ai], 0xfe, 0x3f, mw, 6, sWxRoom - len);
#if COOP_DEBUG
            Coop_Log(224, sWxM->idxD[ai], sWxM->idxK[ai], ml);
#endif
            if (ml < 0 || rl + ml > sWxRawRoom)
                break;
            Coop_Cpy(out + len, raw + rl, (u32)ml);
            len += ml;
            rl += ml;
            lastAi = -1;
            continue;
        } else {
            u32 g = (u32)c - sWx.nKill - sWx.nMake;
            if ((g & 31) == 0 && g + 32 <= sWx.nFp && sWxM->dirty[g >> 5] == 0) {
                c = (u16)(c + 31); /* (32 clean blocks) */
                continue;
            }
            if (!((sWxM->dirty[g >> 5] >> (g & 31)) & 1))
                continue;
            while (ci < sWx.nIdx && (sWxM->fN[ci] == 0 || g >= (u32)sWxM->fOff[ci] + sWxM->fN[ci]))
                ci++;
            if (ci >= sWx.nIdx || g < sWxM->fOff[ci])
                continue;
            ai = ci;
            blk = (int)(g - sWxM->fOff[ci]);
        }
        u32 size, o = COOP_WX_OFS + (u32)blk * COOP_WX_BLK, off;
        u32 w[16], wr[16];
        u16 mask = 0;
        int n = 0, i, l1, l2 = 0, pa;
        if (blk == 0xff) { /* kill ai: the newcomer's object goes (a record of no words) */
            u8 r[7];
            r[0] = (u8)sWx.killId[ai];
            r[1] = (u8)(sWx.killId[ai] >> 8);
            r[2] = (u8)sWx.killKind[ai];
            r[3] = (u8)(sWx.killKind[ai] >> 8);
            r[4] = 0xff;
            r[5] = r[6] = 0;
            if (len + 7 > sWxRoom || rl + 7 > sWxRawRoom)
                break;
            Coop_Cpy(r, out + len, 7);
            Coop_Cpy(r, raw + rl, 7);
            len += 7;
            rl += 7;
            continue;
        }
        a = sWxM->idx[ai];
        if (!(COOP_FIX_WXDEAD ? Coop_WxIdxLive(ai) : Coop_WxAlive(ai)))
            continue; /* gone meanwhile (the gone rows take it there) */
        size = Coop_WxSize(a);
        {
            u32 fmo[2];
            u8 ftwo;
            int fnm = Coop_WxAnimMods(a, o, fmo, &ftwo);
        for (i = 0; i < 16; i++) {
            u32 v;
            int k;
            off = o + (u32)i * 4;
            if (off + 4 > size)
                break;
            k = Coop_WxKind(a, off);
            v = *(const u32 *)((const u8 *)a + off);
            if (fnm != 0 && v != 0 && Coop_WxIsFile(fmo, fnm, ftwo, off)) {
                int id = Coop_WxFileId((const void *)v);
                if (id != 0) { /* (both streams: the first one takes its own file back) */
                    wr[n] = COOP_WX_FTOK | (u32)id;
                    mask |= (u16)(1u << i);
                    w[n++] = COOP_WX_FTOK | (u32)id;
                }
                continue;
            }
            if (k == 2 && Coop_WxLocal(v) && (pa = Coop_WxPlyAid(v)) >= 0) {
                wr[n] = COOP_WX_PTOK | (u32)pa; /* (both streams: each takes its own player back) */
                mask |= (u16)(1u << i);
                w[n++] = COOP_WX_PTOK | (u32)pa;
                continue;
            }
            if (k == 0 || v == 0 || (k == 2 && Coop_WxLocal(v)))
                continue; /* (what the newcomer would not take) */
            wr[n] = v;
            if (k == 2 && Coop_WxIsUid(v))
                v = Coop_WxMapUid(v);
            mask |= (u16)(1u << i);
            w[n++] = v;
        }
        }
        if (ai != lastAi) { /* an object begins */
            oC = c;
            oLen = len;
            oRl = rl;
            oAi = lastAi;
            oBlk = lastBlk;
        }
        l1 = Coop_WxPack(out + len, a, sWxM->idxK[ai], blk, mask, w, n, sWxRoom - len);
        if (l1 >= 0)
            l2 = Coop_WxPack(raw + rl, a, sWxM->idxK[ai], blk, mask, wr, n, sWxRawRoom - rl);
        if (l1 < 0 || l2 < 0) {
            /* the chunk ends at an object's end: the next chunk takes this one
               whole (one that fills more than a chunk alone goes on over the
               next ones, its frame held for its last: Coop_NsCapture) */
            if (ai == lastAi && oC >= 0 && oLen > 0) {
                c = (u16)oC;
                len = oLen;
                rl = oRl;
                lastAi = oAi;
                lastBlk = oBlk;
            }
            break;
        }
        len += l1;
        rl += l2;
        lastAi = ai;
        lastBlk = blk;
    }
    *rawLen = (u16)rl;
    *end = c;
    *cut = (u8)(lastAi >= 0 && lastBlk + 1 < sWxM->fN[lastAi]); /* (an object's blocks all go: Coop_WxTakeMan) */
    return len;
}
/* a level object of ours with this death id and kind (any, indexed or not) */
static int Coop_WxHasObj(s16 id, u16 kind) {
    dActor_c *x;
    int n = 0;
    for (x = dActor_c::Next(0); x != 0; x = dActor_c::Next(x))
        if (x->actorID == (kind & 0xfff) && !x->shouldBeKilled && Coop_WxDid(x) == id && n++ == (kind >> 12))
            return 1; /* (kind's rank r: an r + 1th of them) */
    return 0;
}
/* the first one reads the newcomer's fingerprints (once its own are all taken) */
static void Coop_WxTakeMan(const u8 *d, int len) {
    while (len >= 9) {
        s16 id = (s16)(d[0] | d[1] << 8);
        u16 aid = (u16)(d[2] | d[3] << 8);
        u32 u = (u32)d[5] | (u32)d[6] << 8 | (u32)d[7] << 16 | (u32)d[8] << 24;
        int n = d[4], b, i, diff = 0;
        if (9 + 2 * n > len)
            break;
        i = Coop_WxFindI(id, aid);
        if (i >= 0 && sWx.nMap < sWxCapM) {
            sWxM->mapS[sWx.nMap] = sWxM->idxU[i]; /* (sorted once all are here) */
            sWxM->mapD[sWx.nMap++] = u;
        }
        if (i >= 0) {
            sWx.seen[i >> 5] |= 1u << (i & 31);
        } else {
            /* the newcomer has it, we have no more (gone with no death table
               bit: a block broken, a cap taken): it goes there too */
            if (sWx.nKill < COOP_WX_KILL && !Coop_WxHasObj(id, aid)) {
                sWx.killId[sWx.nKill] = id;
                sWx.killKind[sWx.nKill] = aid;
                Coop_WxPush(sWx.nKill++, 0xff);
            }
            if (sWx.nNew++ < 6)
                Coop_Log(147, 1, id, aid);
        }
        if (i >= 0 && sWxM->fN[i] != 0 && Coop_WxAlive(i)) {
            int mine = sWxM->fN[i];
            /* any object goes whole: what it is at one frame, all of it. The
               blocks were compared at the frame of its id, the values go at a
               later one: a block alike then may differ by then (a platform's
               timer-driven heading, the two a few frames apart: Shifting Sand
               Land's blocks and Grindels), far from the camera (0x10) too */
            for (b = 0; b < mine; b++)
                if (n != mine || sWxM->fp[sWxM->fOff[i] + b] != (u16)(d[9 + 2 * b] | d[10 + 2 * b] << 8))
                    diff++;
            for (b = 0; diff && b < mine; b++)
                Coop_WxPush(i, b);
#if COOP_DEBUG
            if (id == sLabTrDid)
                Coop_Log(207, sNs.F, diff, mine * 100 + n); /* (traced) its fingerprints compared: blocks apart, ours*100+its */
#endif
        }
#if COOP_DEBUG
        else if (id == sLabTrDid)
            Coop_Log(207, sNs.F, -1, i);
#endif
        d += 9 + 2 * n;
        len -= 9 + 2 * n;
    }
}
/* write a chunk's blocks in (the newcomer: the first one's; the first one:
   its own as they were, the same frame) */
extern "C" int Coop_SpTake(const u8 *d, int len);
/* An animated model's playback (dExtFrameCtrl_c at +0x50: frame count +0x54,
   frame +0x58) goes with its animation file (+0x60, a heap pointer: each
   console's own, never sent). The other's count and frame over our file
   played frames past its end (a Koopa's polygons all over): the count only
   when ours is the same animation's, the frame only within ours. */
struct dExtSimpleModel_c;
static int Coop_WxAnimKeep(const u32 *mo, int nm, u32 off, u32 src, const u8 *a) {
    int k;
    for (k = 0; k < nm; k++) {
        u32 m = mo[k];
        if (off == m + 0x54) {
            u32 cur = *(const u32 *)(a + off);
            return (src & 0x3fffffffu) != (cur & 0x3fffffffu);
        }
        if (off == m + 0x58) {
            u32 n = *(const u32 *)(a + m + 0x54) & 0x3fffffffu;
            return (s32)src < 0 || (src >> 12) >= n;
        }
    }
    return 0;
}
/* A level object fit to be made on another console from its kind, param,
   position and angles: not a player, nor one each console has its own way */
static int Coop_WxMakeOk(const dActor_c *a) {
    return a->actorID != 0xbf && a->actorID != 0xeb && a->actorID < 0x200;
}
/* The world's source's player here (its copy) */
static daPly_c *Coop_WxSrcPly(void) {
    int k;
    for (k = 0; k < sNs.nm; k++)
        if (!sFour || sNs.m[k].aid == sWx.sAid)
            return gPlayers[sNs.m[k].slot];
    return 0;
}
/* Make one of the first one's level objects here, with its death id. Its
   init runs now (runCreate), seeing the players as the source's load saw
   them: its player alone, its character the save's (a character's Bob-omb
   Buddy is made only when the closest player is another, ClosestPlayer over
   gPlayers[0..gNumPlayers)); everything put back right after. */
static dActor_c *Coop_WxMkFind(s16 id, u16 kind) {
    int i;
    for (i = 0; i < sWxMkN; i++)
        if (sWxMkId[i] == id && sWxMkK[i] == kind && Coop_WxSize(sWxMkA[i]) != 0 &&
            sWxMkA[i]->uniqueID == sWxMkU[i] && !sWxMkA[i]->shouldBeKilled)
            return sWxMkA[i];
    return 0;
}
static void Coop_WxMake(s16 id, u16 kind, const u32 *v) {
    Vector3 pos;
    Vector3_16 rot;
    dActor_c *a;
    daPly_c *src = Coop_WxSrcPly(), *p0 = gPlayers[0];
    u8 np = gNumPlayers, ch = gSaveBlock.file.mCharacter;
    pos.x = (s32)v[1];
    pos.y = (s32)v[2];
    pos.z = (s32)v[3];
    rot.x = (s16)v[4];
    rot.y = (s16)(v[4] >> 16);
    rot.z = (s16)v[5];
    if (src != 0) {
        gPlayers[0] = src;
        gNumPlayers = 1;
        gSaveBlock.file.mCharacter = src->mCharacter;
    }
    a = dActor_c::Spawn(kind & 0xfff, v[0], pos, &rot, (s8)(u8)(v[5] >> 16), id >= 0 ? id : -1); /* (a rank: none) */
    gPlayers[0] = p0;
    gNumPlayers = np;
    gSaveBlock.file.mCharacter = ch;
    if (a != 0 && !a->shouldBeKilled) {
        a->mPrevPos = a->mPos = pos; /* (an init that put it on the ground: the source's is where it is now) */
        a->mAngle = a->mPrevAngle = rot;
        if (sWxMkN < COOP_WX_MK) {
            sWxMkA[sWxMkN] = a;
            sWxMkU[sWxMkN] = a->uniqueID;
            sWxMkId[sWxMkN] = id;
            sWxMkK[sWxMkN++] = kind;
        }
    }
    Coop_Log(204, id, kind, a == 0 ? -1 : a->shouldBeKilled ? 0 : 1); /* made: death id, kind, 1 alive (0 its init said no) */
}
/* the actor a block record goes to: the indexed one, else one made here
   this transfer, else a rolling rock by its kind and rank (Coop_WxFillLate) */
static dActor_c *Coop_WxTarget(int ai, s16 id, u16 aid) {
    dActor_c *m;
    if (Coop_WxIsLate(id, aid)) { /* made here this transfer, else the one of that rank now */
        if (sWxMkN != 0 && (m = Coop_WxMkFind(id, aid)) != 0)
            return m;
        return Coop_WxObj((s16)(id - COOP_WX_LATE), aid);
    }
    if (ai >= 0 && Coop_WxIdxLive(ai))
        return sWxM->idx[ai];
    if (sWxMkN != 0 && (m = Coop_WxMkFind(id, aid)) != 0)
        return m;
    if ((Coop_WxMakeKind(aid & 0xfff) || (aid & 0xfff) == 0xf1) && id >= COOP_WX_SPID && id < COOP_WX_SPID + 64)
        return Coop_WxObj(id, aid);
    return 0;
}
static void Coop_WxTakeData(const u8 *d, int len) {
    sAmA = 0; /* (its models looked for again: a chunk's actors may be new ones) */
    sWxLvI = -1;
    while (len >= 4) {
        s16 id = (s16)(d[0] | d[1] << 8);
        u16 aid = (u16)(d[2] | d[3] << 8);
        int blk, i, n = 0, ai;
        dActor_c *a0;
        u16 mask;
        u32 vals[16];
        int rl, bl = 0, t = 0;
        if (id == -2) { /* the spawned actors' section (coop_spawn.cpp), after every block */
#if COOP_PERF
            u32 pk0 = OS_GetTickLo();
            rl = Coop_SpTake(d, len);
            sPfK[0] += OS_GetTickLo() - pk0;
#else
            rl = Coop_SpTake(d, len);
#endif
            if (rl < 0)
                break;
            sWx.bytes += rl;
            d += rl;
            len -= rl;
            continue;
        }
        if (len < 7)
            break;
        blk = d[4];
        mask = (u16)(d[5] | d[6] << 8);
        for (i = 0; i < 16; i++)
            n += (mask >> i) & 1;
        if (7 + ((n + 3) >> 2) > len)
            break;
        for (i = 0; i < n; i++)
            bl += ((d[7 + (i >> 2)] >> ((i & 3) * 2)) & 3) + 1;
        rl = 7 + ((n + 3) >> 2) + bl;
        if (rl > len)
            break;
        {   /* the packed words back to 32 bits (sign-extended) */
            const u8 *b = d + 7 + ((n + 3) >> 2);
            for (i = 0; i < n; i++) {
                int nb = ((d[7 + (i >> 2)] >> ((i & 3) * 2)) & 3) + 1, j;
                u32 v = 0;
                for (j = 0; j < nb; j++)
                    v |= (u32)b[j] << (j * 8);
                if (nb < 4)
                    v = (u32)((s32)(v << (32 - nb * 8)) >> (32 - nb * 8));
                vals[i] = v;
                b += nb;
            }
        }
        ai = Coop_WxFindI(id, aid);
        if (blk == 0xfe) { /* the first one's that we lack: made here (no-op where it is) */
#if COOP_DEBUG
            Coop_Log(225, id, aid, n * 10 + Coop_WxHasObj(id, aid));
#endif
            dActor_c *pv = 0;
            if (n == 6 && (aid & 0xfff) == 0xf1 && (vals[0] & 0xff000000u) == COOP_WX_STOK && id >= COOP_WX_SPID &&
                id < COOP_WX_SPID + 64 && !Coop_WxHasObj(id, aid)) {
                s16 pid = (s16)(vals[0] & 0xffff);
                u16 pk = (u16)(vals[0] >> 16 & 0xff);
                pv = Coop_WxTarget(Coop_WxFindI(pid, pk), pid, pk);
                if (pv != 0 && !pv->shouldBeKilled && (pv->actorID == 0xf0 || pv->actorID == 0xf1)) {
                    vals[0] = pv->uniqueID; /* (its init finds the one above by number) */
                    Coop_WxMake(id, aid, vals);
                    if (sWxMkN != 0 && sWxMkA[sWxMkN - 1]->actorID == 0xf1 && sWxMkId[sWxMkN - 1] == id &&
                        ((daSanbo_c *)pv)->mNextSegment == 0)
                        ((daSanbo_c *)pv)->mNextSegment = (daSanbo_c *)sWxMkA[sWxMkN - 1];
                }
            } else if (n == 6 && (id >= 0 || (Coop_WxMakeKind(aid & 0xfff) && id >= COOP_WX_SPID && id < COOP_WX_SPID + 64)) &&
                !Coop_WxHasObj(Coop_WxIsLate(id, aid) ? (s16)(id - COOP_WX_LATE) : id, aid)) {
#if COOP_PERF
                u32 pk0 = OS_GetTickLo();
                Coop_WxMake(id, aid, vals);
                sPfK[1] += OS_GetTickLo() - pk0;
#else
                Coop_WxMake(id, aid, vals);
#endif
            }
        } else if (blk == 0xff) { /* the first one has it no more: it goes (no-op there) */
            if (ai >= 0 && Coop_WxIdxLive(ai)) {
                Coop_Log(159, id, aid, sWx.role);
                Coop_SyncKill(sWxM->idx[ai]);
            }
        } else if ((a0 = Coop_WxTarget(ai, id, aid)) != 0) {
            dActor_c *a = a0;
#if COOP_DEBUG
            int nW251 = 0;
#endif
#if COOP_PERF
            u32 pk0 = OS_GetTickLo();
            sPfK[3]++;
#endif
#if COOP_DEBUG
            if (id == sLabTrDid)
                Coop_Log(208, sNs.F, blk, mask); /* (traced) a block of it written */
#endif
            u32 size = Coop_WxSize(a), o = COOP_WX_OFS + (u32)blk * COOP_WX_BLK, mo[2], sv[16];
            void *nf[2] = {0, 0};
            u8 two;
            int nm = Coop_WxAnimMods(a, o, mo, &two), k2;
            for (i = 0; i < 16; i++)
                sv[i] = (mask & (1u << i)) ? vals[t++] : 0;
            for (k2 = 0; k2 < nm; k2++) { /* a model's animation file in this block: ours of it */
                u32 fo = mo[k2] + 0x60;
                if (fo >= o && fo < o + COOP_WX_BLK && (sv[(fo - o) >> 2] & 0xff000000u) == COOP_WX_FTOK) {
                    void *f = Coop_WxFilePtr((int)(sv[(fo - o) >> 2] & 0xffff));
                    if (f != 0 && f != *(void **)((u8 *)a + fo))
                        nf[k2] = f; /* (another animation: its count and frame as the first one's) */
                }
            }
#if COOP_PERF
            u32 pk1 = OS_GetTickLo();
            sPfB[0] += pk1 - pk0;
#endif
            for (i = 0; i < 16; i++) {
                u32 off = o + (u32)i * 4, src = sv[i], *dst;
                int k = Coop_WxKind(a, off), keep = 0;
                if (off + 4 > size || k == 0)
                    continue;
                dst = (u32 *)((u8 *)a + off);
                if (nm != 0 && Coop_WxIsFile(mo, nm, two, off)) {
                    if ((src & 0xff000000u) == COOP_WX_FTOK) {
                        void *f = Coop_WxFilePtr((int)(src & 0xffff));
                        if (f != 0)
                            *dst = (u32)f;
                    }
                    continue; /* (no file id: ours stays) */
                }
                if (k == 2 && (src & 0xfffffffcu) == COOP_WX_PTOK) { /* a player: ours of its aid */
                    daPly_c *q = gPlayers[sNs.scan[src & 3]];
                    if (q != 0 && Coop_SesPly(sNs.scan[src & 3]) != 0)
                        *dst = (u32)q;
                    continue;
                }
                if (k == 2 && sWx.role == 4)
                    src = Coop_WxUnmap(src); /* (the newcomer's numbers: ours) */
                if (src == *dst)
                    continue; /* (written or not, the same: the tests below only choose that) */
                if (k == 2 && (Coop_WxLocal(src) || Coop_WxLocal(*dst)))
                    continue;
#if COOP_PERF
                sPfB[3] += k == 2 && *dst != 0;
#endif
                if (k == 2 && *dst != 0 && Coop_WxIsUid(src) && !Coop_WxIsUid(*dst))
                    continue; /* one of our actors' numbers, over a plain value here: not a reference */
                for (k2 = 0; k2 < nm; k2++)
                    if (nf[k2] != 0 && (off == mo[k2] + 0x54 || off == mo[k2] + 0x58))
                        keep = -1; /* (the new animation's: taken) */
                if (keep == 0 && nm != 0 && Coop_WxAnimKeep(mo, nm, off, src, (const u8 *)a))
                    continue; /* (another animation's count or frame) */
#if COOP_DEBUG
                if (id == sLabTrDid && (off == 0x60 || off == 0x378 || off == 0x6c))
                    Coop_Log(215, (int)off | sNs.F << 12, (int)*dst, (int)src);
                if (id == sLabTrDid)
                    sTrDump = 3; /* (probe: its words after this apply and the next frames, Coop_TrY) */
#endif
                *dst = src;
#if COOP_DEBUG
                nW251++;
#endif
#if COOP_PERF
                sPfB[2]++;
#endif
            }
#if COOP_PERF
            sPfB[1] += OS_GetTickLo() - pk1;
#endif
            for (k2 = 0; k2 < nm; k2++) { /* a new file whose count was in the block before: its own */
                u32 *cnt = (u32 *)((u8 *)a + mo[k2] + 0x54), *fr = cnt + 1;
                u32 nfr;
                if (nf[k2] == 0 || mo[k2] + 0x54 >= o)
                    continue;
                nfr = ((const BCA_File *)nf[k2])->numFrames;
                *cnt = (*cnt & 0xc0000000u) | nfr;
                if ((u32)*fr >> 12 >= nfr)
                    *fr = 0;
            }
#if COOP_DEBUG
            if ((aid & 0xfff) == 0xdd && id < 0) /* (debug) a rolling rock's block: frame*10+role, its number, block*1000+words written, branch */
                Coop_Log(251, sNs.F * 10 + sWx.role, (int)(a->uniqueID & 0xffff), blk * 1000 + nW251);
#endif
            sWx.bytes += rl;
            sWx.nApplied++;
#if COOP_PERF
            sPfK[2] += OS_GetTickLo() - pk0;
#endif
        }
#if COOP_DEBUG
        else if (blk != 0xff && blk != 0xfe && (aid & 0xfff) == 0xdd && id < 0)
            Coop_Log(252, sNs.F * 10 + sWx.role, id, blk); /* (debug) a rock's block with no target here */
#endif
        d += rl;
        len -= rl;
    }
}
static u8 *Coop_WxOut(void) {
    CoopPlayerState *st = Coop_GetLocalState();
    return st != 0 ? (u8 *)(void *)st->em : 0; /* em[], one[]: 96 bytes */
}
static void Coop_WxClear(void) { /* nothing of an old session read as this one's */
    sWxEndF = -1000;
    u8 *o = Coop_WxOut();
    if (o != 0)
        o[0] = 0;
    sWxTx.magic = 0;
    sWxBulk = 0;
    sWx.on = 0;
    Coop_WxFree();
}
#include "nitro/fx/fx_vec.h"
#include "math/CalcLib.h"
/* an off-screen coin still collides near the camera (retail: 800 units, in
   its view space): under native sync the camera is each console's own, the
   coin's collider would join the list on one console only; the nearer
   player stands for it, the same on both */
static fx32 Coop_CoinMagLive(const dActor_c *a);
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
extern "C" fx32 Coop_CoinMag(const VecFx32 *cs) {
    const dActor_c *a = (const dActor_c *)(const void *)((const u8 *)cs - 0x74); /* mCamSpacePos */
#if COOP_OPT_COIN_SNAP
    const s32 *q;
    int i;
    if (!Coop_NativeRunning())
        return VEC_Mag(cs);
    if (COOP_HOT.hotF != COOP_HOT.F || COOP_AB_OFF(0x4000))
        return Coop_CoinMagLive(a);
    /* the frame's start positions (Coop_HotFrame), the same tests */
    for (q = COOP_HOT.pp[0], i = COOP_HOT.ppN; i > 0; i--, q += 3) {
        s32 dx = a->mPos.x - q[0], dy = a->mPos.y - q[1], dz = a->mPos.z - q[2];
        if ((u32)(dx + 0x31ffff) >= 0x63ffffu || (u32)(dy + 0x31ffff) >= 0x63ffffu ||
            (u32)(dz + 0x31ffff) >= 0x63ffffu)
            continue; /* (|d| >= 800 units on one axis) */
        if ((u64)((s64)dx * dx + (s64)dy * dy + (s64)dz * dz) < 0x9c3ffce0001ull)
            return 0;
    }
    return 0x7fffffff;
#else
    if (!Coop_NativeRunning())
        return VEC_Mag(cs);
    return Coop_CoinMagLive(a);
#endif
}
#pragma section ITCM end
/* the live players (out of ITCM with COOP_OPT_COIN_SNAP) */
#if !COOP_OPT_COIN_SNAP
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
#endif
static fx32 Coop_CoinMagLive(const dActor_c *a) {
    s32 best = 0x7fffffff;
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        const daPly_c *p = Coop_SesPly(i);
        s32 dx, dy, dz;
        if (p == 0)
            continue;
        dx = a->mPos.x - p->mPos.x;
        dy = a->mPos.y - p->mPos.y;
        dz = a->mPos.z - p->mPos.z;
        if (dx >= 0x320000 || dx <= -0x320000 || dy >= 0x320000 || dy <= -0x320000 || dz >= 0x320000 ||
            dz <= -0x320000)
            continue; /* (800 units on one axis: farther than the test, no root) */
        /* Both callers ask < 0x64000 only: Vec3_Dist >> 3 < 0x64000, i.e.
           round(sqrt(sq)) < N = 0x320000 (cstd::sqrt rounds), i.e. sq < N^2 - N + 1. The first one that
           near answers, no root (L8 4P: 0.75 % of the DS time) */
        if ((u64)((s64)dx * dx + (s64)dy * dy + (s64)dz * dz) < 0x9c3ffce0001ull)
            return 0;
    }
    return best;
}
#if !COOP_OPT_COIN_SNAP
#pragma section ITCM end
#endif
/* the character doors (key models 1..3) are the castle's: a course has none,
   and its every link step need not walk the actor list for them */
/* A character door whose character another player is (really) now acts as
   the white door: no change, the Mamma mia (every other console, by its
   state: several Yoshis are fine, Yoshi has no door). Doors mid-swing are
   left alone. (Coop_CharDoors in mods/Link.cpp, for any number.) */
#include "daDoor_c.h"
extern "C" char sCharChangeState[], sOpenCloseState[];
static int Coop_CharTaken(const CoopRuntime *rt, int c) {
    int a;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopPlayerState *o = &rt->peers[a];
        if (a != rt->localAid && o->magic != 0 && (o->flags & COOP_FLAG_IN_STAGE) && (o->character & 3) == c)
            return 1;
    }
    return 0;
}
extern "C" void Coop_CharDoorsX(CoopRuntime *rt) {
    dActor_c *a = 0;
    int mine, c, idx;
    static u8 sTurn;
    if (Coop_InCourse() || gPlayers[0] == 0 || (sTurn++ & 3) != 0)
        return; /* (a whole actor-list walk: a tick in 4 is soon enough for a door) */
    mine = ((dActor_c *)(void *)gPlayers[0])->param1 & 3;
    while ((a = dActor_c::FindWithActorID(353 /* DOOR */, a)) != 0) {
        daDoor_c *d = (daDoor_c *)a;
        idx = d->mKeyModelIdx;
        if (idx < 1 || idx > 3 || d->mState == sCharChangeState || d->mState == sOpenCloseState)
            continue;
        c = idx - 1; /* the character behind it (sKeyModelCharacters) */
        a->param1 = (c != mine && Coop_CharTaken(rt, c)) ? 0xd : (u32)(idx + 8);
    }
}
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
    CoopRuntime *rt = (CoopRuntime *)gMbSegmentBuffer;
#if COOP_PERF
    if (cb->state == WM_STATECODE_MPEND_IND || cb->state == WM_STATECODE_MP_IND) {
        u16 vc = *(volatile u16 *)0x04000006;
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
    u32 s = 0x5eed, i;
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
extern "C" void Coop_OnPortRecvX(void *arg) {
    const WMPortRecvCallback *cb = (const WMPortRecvCallback *)arg;
    const void *em, *bulk;
    sRxN++;
    Coop_OnPortRecv(arg);
    if (cb->errcode != WM_ERRCODE_SUCCESS || cb->state != WM_STATECODE_PORT_RECV || cb->data == 0)
        return;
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
        if (!(e[0] == 'W' && (e[6] | e[7] << 8) != 0xffff && (e[14] | e[15] << 8) > COOP_WX_EM - COOP_WX_HDR) &&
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
    return d >= 0x8000 || (d != 0 && d <= 16 && ((sWx.txSack >> (d - 1)) & 1));
}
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
        sWx.sentAt[r] = 0xffff;
        sWx.genN++;
        made++;
    }
}
/* the chunk to send now: a new one first, then the oldest not acknowledged for a while */
static int Coop_WxPick(void) {
    u16 k, n = (u16)(sWx.genN - sWx.txAck), i;
    for (i = 0; i < n; i++) {
        k = (u16)(sWx.txAck + i);
        if (!Coop_WxAcked(k) && sWx.sentAt[k % COOP_WX_R] == 0xffff)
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
    const CoopRuntime *rt = (const CoopRuntime *)gMbSegmentBuffer;
    CoopWx *o = &sWxTx;
    int k = -1, len = 0, i;
    if (em == 0 || (sFour && !sWxForB))
        return; /* (4-player mode: the parts go in the frame's second packet only) */
    if (sWxBk >= 0) { /* the last second packet: its chunk did not go after all, it goes first again */
        int st = Coop_PaceBFate();
        if (st != 1) {
            if (st == 3 && sWx.sentAt[sWxBk % COOP_WX_R] == sWxBAt)
                sWx.sentAt[sWxBk % COOP_WX_R] = 0xffff;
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
    o->seq = k >= 0 ? (u16)k : 0xffff;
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
    CoopRuntime *rt = (CoopRuntime *)gMbSegmentBuffer;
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
            sWxTx.total = sWx.mNext;
            sWxTx.cmdLast = (s16)(sWx.mHeld >> 1);
        }
        if (sWxTx.seq != 0xffff) {
            sWxBk = sWxTx.seq;
            sWxBAt = sWx.sentAt[sWxTx.seq % COOP_WX_R];
        }
        {
            int at = Coop_Wx4Pack(b, (const u8 *)&sWxTx, COOP_WX_HDR + sWxTx.len);
            /* the host: a second chunk of its stream when the packet has room
               (a source's world, a newcomer's fingerprints: twice as fast) */
            if (rt->isHost && at != 0 && sWxTx.seq != 0xffff && (sWx.role == 1 || sWx.role == 2) &&
                at + 2 + COOP_WX4_PART <= COOP_P4) {
                sWxForB = 1;
                Coop_WxPublish();
                sWxForB = 0;
                sWxTx.flags = (u8)((sWxTx.flags & 7) | (sNsGen & 31) << 3);
                if (sWxTx.seq != 0xffff)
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
    if (sWxTx.seq == 0xffff)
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
    sWxTx.seq = 0xffff; /* no chunk left in the particle area either */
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
                (sWxM->idx[i]->mDeathTableID >= 0 || Coop_WxMakeKind(sWxM->idx[i]->actorID)) && Coop_WxMakeOk(sWxM->idx[i])) {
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
                u32 bk = 0xffffffffu;
                for (i = 0; i < sWx.nIdx; i++) {
                    u32 k;
                    if (((sWx.seen[i >> 5] >> (i & 31)) & 1) || !Coop_WxAlive(i) || sWxM->idx[i]->actorID != 0xf1 ||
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
                if (!Coop_WxAlive(i) || x->actorID != 0xdd || x->mDeathTableID < 0 || (x->param1 & 0xf) >= 2)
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
    return d >= 0x8000 || (d != 0 && d <= 16 && ((sWx.rSack[a] >> (d - 1)) & 1));
}
/* our stream's acks: what every member holds */
static void Coop_WxAckAll(void) {
    u16 m = 0xffff, ack, sack = 0;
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
        if (d >= 0x8000)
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
    while (len >= 9) {
        s16 id = (s16)(d[0] | d[1] << 8);
        u16 kind = (u16)(d[2] | d[3] << 8);
        u32 u = (u32)d[5] | (u32)d[6] << 8 | (u32)d[7] << 16 | (u32)d[8] << 24;
        int n = d[4], i;
        if (9 + 2 * n > len)
            break;
        i = Coop_WxFindI(id, kind);
        if (i >= 0 && sWx.nMap < sWxCapM) {
            sWxM->mapS[sWx.nMap] = sWxM->idxU[i];
            sWxM->mapD[sWx.nMap++] = u;
        }
        d += 9 + 2 * n;
        len -= 9 + 2 * n;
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
        if (mine && (!((sWx.rHas >> aid) & 1) || (d < 0x8000 && (u16)(ack - sWx.txAck) <= (u16)(sWx.genN - sWx.txAck)))) {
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
        if (p->seq != 0xffff && p->len <= COOP_WX4_DATA)
            Coop_WxRxChunk(p);
    } else if (prole == 2 && sWx.role == 1) { /* the newcomer's fingerprints */
        if (p->flags & 1) {
            sWx.rxFin = 1;
            sWx.rxTotal = p->total;
        }
        if (p->seq != 0xffff && p->len <= COOP_WX4_DATA)
            Coop_WxRxChunk(p);
        Coop_WxManStep();
    } else if (prole == 2 && sWx.role == 4 && sWx.tab != 0) { /* ...its numbers, for us */
        if (p->flags & 1) {
            sWx.mFin = 1;
            sWx.mTotal = p->total;
        }
        if (p->seq != 0xffff && p->len <= COOP_WX4_DATA) {
            u16 d = (u16)(p->seq - sWx.mNext);
            if (d < 32 && !((sWx.mHeld >> d) & 1)) {
                Coop_WxMapMan(p->data, p->len);
                sWx.mHeld |= 1u << d;
                sWx.idle = 0;
                while (sWx.mHeld & 1) {
                    sWx.mHeld >>= 1;
                    sWx.mNext++;
                }
            }
        }
        if (sWx.mFin && sWx.mNext == sWx.mTotal && !sWx.mapDone) {
            Coop_WxMapSort();
            sWx.mapDone = 1;
            Coop_Log(94, sWx.mNext, sWx.nIdx, sWx.nMap);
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
        if (d < 0x8000 && d <= (u16)(sWx.genN - sWx.txAck)) {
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
    if (p->seq != 0xffff && p->len <= sWxRoom) { /* a chunk of its stream, in any order */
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
/* Frame F, both consoles at the same point (the end of the link step, before
   the stage runs F): the chunks the first one's record for F counts are
   written in, on both (the first one's own values, as they were when it
   made the chunk: both hold the same from here); then the fingerprints. */
#define COOP_REP_GAP 150 /* frames from one repair to the next at least */
static const CoopLsIn *Coop_RecOfAid(int aid, s32 F) {
    int slot = Coop_SlotOfAid(aid);
    const CoopNsMem *pm;
    if (aid == Coop_GetLocalAid())
        return &sNs.loc[F & 31];
    pm = Coop_NsMemOf(slot);
    return pm != 0 && pm->aid == aid ? &pm->in[F & 31] : 0;
}
static void Coop_WxRepair(s32 F) {
    int aid, k, me = Coop_GetLocalAid(), T = -1, S = -1;
    u8 all = (u8)(1u << me);
    if (F - sRepLast < COOP_REP_GAP || F < COOP_LS_MEET + 60)
        return; /* (the same test on all: frames and records only) */
    for (k = 0; k < sNs.nm; k++)
        all |= (u8)(1u << sNs.m[k].aid);
    for (aid = 0; aid < COOP_MAX_PLAYERS && T < 0; aid++) { /* the first ask, by aid */
        const CoopLsIn *r = (all >> aid) & 1 ? Coop_RecOfAid(aid, F) : 0;
        if (r != 0 && (r->keys & 0x8000)) {
            T = ((r->keys >> 12) & 1) | ((r->keys >> 13) & 2);
            if (!((all >> T) & 1))
                T = -1;
        }
    }
    for (aid = 0; aid < COOP_MAX_PLAYERS && S < 0; aid++) /* the world's: the lowest other */
        if (((all >> aid) & 1) && aid != T)
            S = aid;
    if (T < 0 || S < 0)
        return;
    sRepLast = F;
    sRepWant = 0;
    if (sRepJoin)
        Coop_Log(237, F, T, S);
    sRepJoin = 0;
    sRepLastT = (u8)T;
    sWxRep++;
    sNs.desync = 0; /* (the next one dumped and logged again) */
    Coop_WxReset();
    sWx.done = 0;
    sWx.sAid = (u8)S;
    sWx.nAid = (u8)T;
    sWx.rcv = (u8)(all & ~(1u << me));
    sWx.role = me == S ? 1 : me == T ? 2 : 4;
    /* (the apply counts of frames up to F + delay went out before this: none
       applies there, the first chunk cannot be acknowledged that soon) */
    sWx.pcmdLast = F + COOP_LS_DELAY + 2;
    sWxMF = F + 2;
    Coop_Log(199, F, sWxRep * 10 + T, S * 10 + sWx.role);
}
static void Coop_WxApplyAt(s32 F) {
    u8 tgt;
    if (!sWx.on || sWx.done || (sWx.role != 1 && sWx.role != 2 && sWx.role != 4))
        return;
    if (sWxM == 0) { /* (the tables come with the indexing, frame MF) */
        Coop_WxFpStep(F);
        return;
    }
    tgt = sWx.role == 1 ? sWx.cmd[F & 31] : sWx.pcmd[F & 31];
#if COOP_PERF
    u32 pw0 = OS_GetTickLo(), pw1, pw2;
    u16 pwn = sWx.nApp;
#endif
    while ((u8)sWx.nApp != tgt && (u8)(tgt - (u8)sWx.nApp) < 128) {
        if (sWx.role == 1) {
            int r = sWx.nApp % COOP_WX_R;
            if (sWx.nApp == sWx.genN)
                break;
            Coop_WxTakeData(COOP_WX_RW(r), sWxM->rawl[r]);
        } else {
            int r = sWx.nApp % COOP_WX_RR;
            if (sWx.nApp == sWx.rxNext)
                break; /* (not here: the record cannot say so, but never trust it) */
            Coop_WxTakeData(COOP_WX_RX(r), sWxM->rxl[r]);
        }
        sWx.nApp++;
    }
#if COOP_PERF
    pw1 = OS_GetTickLo();
#endif
    Coop_WxFpStep(F);
#if COOP_PERF
    pw2 = OS_GetTickLo();
#endif
    Coop_WxManStep();
#if COOP_PERF
    sPfW[0] = (u16)(sWx.nApp - pwn);
    sPfW[1] = pw1 - pw0;
    sPfW[2] = pw2 - pw1;
    sPfW[3] = OS_GetTickLo() - pw2;
#endif
    if ((sWx.role == 1 && sWx.txFin && sWx.nApp == sWx.txTotal) ||
        ((sWx.role == 2 || sWx.role == 4) && sWx.rxFin && sWx.nApp == sWx.rxTotal))
        Coop_WxEnd(0);
}
/* once per frame */
static void Coop_WxTick(void) {
    Coop_WxGapCheck();
    if (!sWx.on || sWx.done)
        return;
    if (sWx.idle < 0xffff)
        sWx.idle++;
    if (sWx.t < 0xffff)
        sWx.t++;
    if (sWx.t % 60 == 0)
        Coop_Log(96, sWx.rxNext, sWx.txAck, sWx.nApp); /* progress, every 2 s */
    if (sWx.t > 900)
        Coop_WxEnd(1); /* 30 s: given up (the session ends, Coop_NsStep) */
}
/* a transfer under way: the two worlds still differ (no desync line) */
static int Coop_WxBusy(void) {
    return sWx.on && !sWx.done && sWx.role != 3;
}
/* x->wxf's bit 0 (the host's plan starts no arrival while it is set): a
   transfer runs here, or one ended under 8 frames ago, or an arrival's
   second pass is asked and not begun (60 frames at most: an ask none
   takes stops no arrival). The host reads its own live (Coop_NsPlanMake):
   its record is a frame old, and it is the source. */
static int Coop_WxfNow(void) {
    return Coop_NativeRunning() &&
           (Coop_WxBusy() || sNs.F - sWxEndF < 8 || (sRepWant && sRepJoin && sNs.F - sWxEndF < 60));
}
static void Coop_ViewFrame(void);
static void Coop_HotFrame(s32 F);
/* frame pacing and the frame's send (coop_pace.cpp): timing only */
extern "C" void Coop_PaceTick(int lead, int calm);
extern "C" u32 Coop_PaceLate(void);
extern "C" void Coop_PacePf(s32 F, int held, u32 late);
extern "C" void Coop_PaceHere(void);
extern "C" void Coop_PaceHold(void);
extern "C" void Coop_PaceBTake(int *a, int *b, int *c);
extern "C" void Coop_PaceHoldEnd(void);
extern "C" int Coop_PaceLateTake(void);
#if COOP_LOG
static s64 sHoldT0;
static u8 sHoldWhy; /* (log 184) */
static u32 sHoldN, sHoldMs, sHoldMax; /* (log 181) holds, their time, the longest */
#endif
extern "C" u32 Coop_PaceCatchN(void);
#include "nitro/pad/pad.h"
extern s8 gNextSublevel;
extern daPly_c::State St_NoControl; /* St_NoControl (a star dance, a cutscene) */
static int Coop_PeerLeft(void);
extern "C" void Coop_FlagsLakitu(void); /* mods/extra/coop_flags.cpp */
static u16 sLateN, sLateTx; /* frames whose sample waited for the hold's end, of them sent at once (log 98) */
/* this console's input locks (mods/extra/coop_lock.cpp) */
extern "C" void Coop_LockIn(CoopLsIn *cur, s32 F, s32 lo, s32 hi);
extern "C" void Coop_LockOut(s32 F, PlayerInputRecord *r);
extern "C" void Coop_LockPly(void);
/* The 4-player mode: members that left go after their last frame, on every
   console at the same frame (their player is hidden from there: Coop_PuppetBehavior).
   Returns how many went. */
static void Coop_WxDropAid(int aid);
static void Coop_DoorsDropSlot(int slot);
extern "C" void Coop_GatesDropSlot(s32 F, int slot); /* (coop_door.cpp) */
static int Coop_NsDrop(s32 F) {
    int k = 0, n = 0, j;
    while (k < sNs.nm) {
        CoopNsMem *pm = &sNs.m[k];
        int slot = pm->slot & (COOP_MAX_PLAYERS - 1);
        if (pm->endF < 0 || F <= pm->endF) {
            k++;
            continue;
        }
        Coop_Log(162, F, pm->aid, slot);
        Coop_WxDropAid(pm->aid);
        Coop_DoorsDropSlot(slot); /* a door mid-swing for it: closed */
        Coop_GatesDropSlot(F, slot);
        Coop_FoldSlot(slot);
        gNumCoins[slot] = 0;
        gNumRedCoins[slot] = 0;
        gNumStageStars[slot] = 0;
        sNs.slotPaused[slot] = 0;
        sNs.msgNow[slot] = sNs.ansNow[slot] = 0;
        for (j = k; j + 1 < sNs.nm; j++)
            sNs.m[j] = sNs.m[j + 1];
        sNs.nm--;
        Coop_NsMemClear(&sNs.m[sNs.nm], 0xff, 0xff);
        n++;
    }
    if (n)
        Coop_HotMem();
    return n;
}
/* This frame's local sample, filed under frame F + delay: every frame after
   the last written up to there, once (sLsW). */
static void Coop_NsCapture(s32 F) {
    CoopLsIn cur;
    u8 cmd;
    s32 f, want = F + COOP_LS_D();
    cur.keys = gLocalInputRecord.keys;
    cur.yaw = gLocalInputRecord.inputYaw;
    cur.tx = (u8)gLocalInputRecord.touch.x;
    cur.ty = (u8)gLocalInputRecord.touch.y;
    /* bit 7: this console's pause menu is open (its player stands still) */
    if (gControllerInputs[0].mode != sNs.modeSet)
        sNs.myMode = gControllerInputs[0].mode; /* changed in the pause menu */
    cur.touch = (u8)((gLocalInputRecord.touch.touch & 1) | ((sNs.myMode & 3) << 1) | (gGamePaused ? 0x80 : 0) |
                     (gPlayers[0] != 0 ? 0x20 | ((gPlayers[0]->mCharacter & 3) << 3) : 0) |
                     ((gSaveBlock.file.flags2 & 0x20000) ? 0x40 : 0)); /* 0x40: Lakitu's talk done here */
    if (sNs.msgWas && !gMsgBoxOpen) {
        sNs.msgSeq++; /* a local message box closed: its talker may go on */
        sNs.msgAns = gMsgChoiceResult & 3; /* with its choice, still held after the box */
    }
    sNs.msgWas = gMsgBoxOpen;
    cur.pad = (u8)((sNs.msgSeq & 0x3f) | sNs.msgAns << 6);
    Coop_LockIn(&cur, F, sLsW + 1, want); /* a lock here: no input out (coop_lock.cpp) */
    if (sRepWant && sFour && !sRepJoin) { /* (whom: from all the fingerprints held now) */
        u8 t = Coop_RepPick(Coop_GetLocalAid() & (COOP_MAX_PLAYERS - 1));
        if (t == 0xff)
            sRepWant = 0;
        else
            sRepT = t;
    }
    if (sRepWant) /* a repair asked, of aid sRepT (no buttons: PAD_ALL_MASK 0x2fff; past the lock) */
        cur.keys |= (u16)(0x8000 | (sRepT & 1) << 12 | (sRepT & 2) << 13);
    else if (Coop_BossAsk(F))
        cur.keys |= 0x4000; /* a boss arena's intro waits (issue #12, Coop_BossSess) */
    /* before the other player is here (frame COOP_LS_MEET) our own runs
       only on this console: it keeps its live input, no gap at a meeting
       (the other never reads our records before MEET) */
    if (F < COOP_LS_MEET)
        sNs.loc[F & 31] = cur;
    /* the world's chunks both apply at frame F + delay: the first one's
       acknowledged count (the newcomer holds them by then), back to the end
       of an object: one whole at one frame, never half of it run a frame
       with the other half the console's own (a Grindel's position from its
       old speed: the two apart for good). A window nearly full of one big
       actor's: as acknowledged. */
    if (sWx.on && sWx.role == 1) {
        for (; sWx.okScan != sWx.txAck; sWx.okScan++)
            if (!sWx.cut[sWx.okScan % COOP_WX_R])
                sWx.okAck = (u16)(sWx.okScan + 1);
        if ((u16)(sWx.txAck - sWx.okAck) >= COOP_WX_WIN - 2) {
#if COOP_DEBUG
            Coop_Log(209, sNs.F, sWx.okAck, sWx.txAck);
#endif
            sWx.okAck = sWx.txAck;
        }
#if COOP_DEBUG
        {
            static u16 lastOk;
            if (sWx.okAck != lastOk)
                Coop_Log(211, sNs.F, sWx.okAck, sWx.txAck);
            lastOk = sWx.okAck;
        }
#endif
    }
    cmd = (u8)(sWx.on && sWx.role == 1 ? sWx.okAck : sWx.nApp);
    for (f = sLsW + 1; f <= want; f++) {
        sNs.loc[f & 31] = cur;
        sWx.cmd[f & 31] = cmd;
#if COOP_STATS
        sLsT[f & 63] = (u32)OS_GetTick();
#endif
    }
    if (want > sLsW)
        sLsW = want;
}
#if COOP_DEBUG
static void Coop_TrY(int tag) { /* (probe) the traced object's y, here; after the transfer's apply, every word (141) */
    dActor_c *x;
    if (sLabTrDid >= 0 && sTrDump > 0 && (tag == 3 || tag == 0)) {
        for (x = dActor_c::Next(0); x != 0; x = dActor_c::Next(x))
            if (x->mDeathTableID == sLabTrDid && x->actorID != 0xbf) {
                u32 o, z = Coop_WxSize(x);
                for (o = 0x40; o + 4 <= z; o += 4)
                    Coop_Log(141, sNs.F * 10 + tag, (int)o, (int)*(const u32 *)((const u8 *)x + o));
                break;
            }
        sTrDump--;
    }
    if (sLabTrDid < 0 || sNs.F < sLabTrF - 2 || sNs.F > sLabTrF + 18)
        return;
    for (x = dActor_c::Next(0); x != 0; x = dActor_c::Next(x))
        if (x->mDeathTableID == sLabTrDid && x->actorID != 0xbf) {
            Coop_Log(216, sNs.F * 10 + tag, (int)x->mPos.y, (int)(u32)x);
            break;
        }
}
#else
#define Coop_TrY(t)
#endif
static int Coop_CanMeet(void);
static void Coop_NsStartState(void) { /* our start state, sent with every packet */
    if (gPlayers[0] == 0)
        return;
    sNs.sx = gPlayers[0]->mPos.x; sNs.sy = gPlayers[0]->mPos.y; sNs.sz = gPlayers[0]->mPos.z;
    sNs.sry = gPlayers[0]->mAngle.y;
    sNs.sch = (u8)((((dActor_c *)(void *)gPlayers[0])->param1 & 3) | (((Coop_CurStar() + 1) & 15) << 2));
    sNs.segg = Coop_EggOf(gPlayers[0]);
    Coop_GetSync()->dc[6] = (u16)(u32)gPlayers[0]; /* spawned: no entrance snap when the session ends */
    if (sNs.sx == 0 && sNs.sz == 0)
        sNs.sx = 1;
    sNs.started = 1;
}
/* 4-player mode: a session given to us starts once every member is seen
   (its records here). Till then we play on alone, the session not running,
   and say we are in it: a record with our start state and no input (frames
   up to COOP_LS_MEET - 1 are never read). The last one in finds the others
   seen and begins at once, they a packet's way later: none waits at frame 0
   with a still picture (a hold of 40-75 ms at every meeting, log 184), and
   the delay's slack covers the rest (the first input read is frame
   COOP_LS_MEET's). */
#define COOP_NS_PEND_MAX 45 /* frames (1.5 s: a start over's COOP_PLAN_FR and the plan's way) */
static void Coop_NsPendPub(void) {
    Coop_NsStartState();
    sNs.started = 0; /* (taken again at our frame 0) */
    Coop_NsPublish();
}
static int Coop_NsPendStart(void) { /* Coop_MeetNow4 said yes: 1 begin now */
    Coop_NsMerge();
    if (Coop_NsAllSeen())
        return 1;
    sNs.phase = 0;
    Coop_HotRun();
    sNsPend = 1;
    sNsPendN = 0;
    Coop_NsPendPub();
    return 0;
}
static int Coop_NsPendStep(void) { /* each frame while pending: 1 begin now */
    const CoopPlan *pl = Coop_Plan4();
    u8 me = pl->pl[Coop_GetLocalAid() & (COOP_MAX_PLAYERS - 1)];
    Coop_NsMerge();
    if ((me >> 3) != sNsGen || !Coop_CanMeet() || gNextSublevel >= 0 || Coop_NsAnyGone() || ++sNsPendN > COOP_NS_PEND_MAX) {
        Coop_Log(240, sNsPendN, me, Coop_NsAnyGone());
        sNsPend = 0;
        sNs.phase = 1;
        Coop_HotRun();
        Coop_NsEnd(12);
        Coop_MeetCool();
        return 0;
    }
    if (Coop_NsAllSeen()) {
        Coop_Log(241, sNsPendN, sNsGen, sNs.nm);
        sNsPend = 0;
        sNs.phase = 1;
        Coop_HotRun();
        return 1;
    }
    Coop_NsPendPub();
    return 0;
}
#if COOP_DEBUG
/* (debug) the lab's cmd 7: a player put somewhere at session frame F on
   every console (Coop_LabTick), the same frame everywhere. cmd 2 moves our
   own player alone, at once: its copies follow a truth later, and what they
   passed meanwhile (a door, a room's objects) ran apart, a divergence of the
   test bench's own (the warp sweep's doors). */
static s32 sLabTpF = -1, sLabTpX, sLabTpY, sLabTpZ;
static u8 sLabTpAid;
static s16 sLabTpRy;
static void Coop_LabTpClear(void) { sLabTpF = -1; }
static void Coop_LabTp(s32 F) {
    daPly_c *p;
    if (sLabTpF < 0 || (F & 0xffff) != sLabTpF)
        return;
    sLabTpF = -1;
    p = gPlayers[Coop_SlotOfAid(sLabTpAid)];
    if (p == 0)
        return;
    p->mPos.x = p->mPrevPos.x = sLabTpX;
    p->mPos.y = p->mPrevPos.y = sLabTpY;
    p->mPos.z = p->mPrevPos.z = sLabTpZ;
    p->mSpeed.x = p->mSpeed.y = p->mSpeed.z = 0;
    p->mHorzSpeed = 0;
    p->mAngle.y = p->mPrevAngle.y = sLabTpRy;
    Coop_Log(262, F, sLabTpAid, sLabTpX >> 12);
}
#endif
#if COOP_LOG
extern "C" u32 gCoopPerfAB; /* (coop_memo.cpp: the lab's A/B, log 272) */
#endif
extern "C" int Coop_NsStep(void) {

    s32 F;
    int slot, waited = 0, held = 0, late, bossAsk;
    u16 vt, vt0;
    Coop_HotRun();
    Coop_TrY(0);
    Coop_PupOut(); /* (a held copy: its own state back, Coop_PupIn) */
    Coop_TrY(1);
    if (Coop_IsActive())
        Coop_UidBase();
    Coop_NetFrame(); /* the link icon: the last frame's counts (coop_net.cpp) */
#if COOP_LOG || !COOP_OPT_NATIVE_DIRECT
    Coop_Rx4Diag(sLvAge); /* (debug: log 167-172) */
#endif
    Coop_Diag4();         /* (debug: log 173-174) */
    Coop_AnsRestore();
#if COOP_PERF
    Coop_PerfFrame();
    Coop_AcFrame();
    sPfNs0 = OS_GetTickLo();
    sPfS[0] = sPfNs0;
    sPfW[0] = sPfW[1] = sPfW[2] = sPfW[3] = 0;
    sPfK[0] = sPfK[1] = sPfK[2] = sPfK[3] = 0;
    sPfB[0] = sPfB[1] = sPfB[2] = sPfB[3] = 0;
#endif
    Coop_CapHookIn();
    Coop_SpreadStep();
    if (Coop_MyLevel() != 0xff && sLvAge < 0xffff)
        sLvAge++;
    Coop_BlobStep(); /* the level, counters and objects gone, both ways */
    Coop_BossStep(); /* a boss arena's intro: wait for the players on their way (issue #12) */
#if COOP_PERF
    sPfS[1] = OS_GetTickLo();
#endif

    if (!Coop_NativeRunning()) {
        if (sNsPend) {
            if (!Coop_NsPendStep())
                return 0;
        } else if (!Coop_MeetNow() || (sFour && !Coop_NsPendStart())) {
            return 0;
        }
    }
    F = sNs.F;
    COOP_RNG_BACK();
    if (sNs.rngF == F) { /* whatever the last drawing drew from the random states is undone */
        gActorRng = sNs.rngA;
        gMinigameRng = sNs.rngB;
        COOP_HOT.rngF = sNs.rngF = -1;
    }
    if (sFour && sNsGen != 0) {
        /* the host's plan: this session starts over at frame fr with a
           newcomer (every member at the same frame: our worlds stay one) */
        const CoopPlan *pl = Coop_Plan4();
        u8 me = pl->pl[Coop_GetLocalAid() & (COOP_MAX_PLAYERS - 1)];
        if (pl->frOld == sNsGen && (me >> 3) != 0 && (me >> 3) != sNsGen) {
            if (F == pl->fr) {
                /* (the members of this one start the new one at this same
                   frame: no wait for their first records at its frame 0) */
                int k, old = 0;
                for (k = 0; k < sNs.nm; k++)
                    if (!sNs.m[k].gone && !sNs.m[k].lost && sNs.m[k].endF < 0)
                        old |= 1 << sNs.m[k].aid;
                Coop_Log(163, F, me >> 3, me & 7);
                Coop_NsEnd(10);
                sNsGenDone = sNsGen;
                sNsGen = (u8)(me >> 3);
                sNsRole = (u8)(me & 7);
                Coop_NsReset();
                for (k = 0; k < sNs.nm; k++)
                    sNs.m[k].pre = (u8)((old >> sNs.m[k].aid) & 1);
                F = 0;
            } else if (F > pl->fr) { /* too late for it: alone (the others go on without us) */
                Coop_Log(164, F, pl->fr, 0);
                Coop_NsEnd(8);
                Coop_MeetCool();
                return 0;
            }
        }
    }
    if (F < 5)
        Coop_Log(33, F, gPlayers[0] != 0, gPlayers[1] != 0); /* start trace */
    /* what came since the last frame first (merged again after the send):
       the acks we send, the inputs' and the transfer's, and txAck (cmd) are
       a frame fresher; the logic below still sees every merge up to the hold */
    Coop_NsMerge();
    Coop_WxMerge();
    /* A frame that is going to wait for the other's record takes our sample
       when the wait ends: our player gets an input that much fresher, and
       the other (behind) needs it only a delay later. No deadlock: the
       other can only wait for a record of a frame <= its own < F + delay,
       all written in earlier frames (both ways, the transfer's count too). */
    late = F > COOP_NS_VF && !gGamePaused && !Coop_NsAnyGone() &&
           (Coop_NsMinLast() < F || (sWx.on && (sWx.role == 2 || sWx.role == 4) && !sWx.done && sWx.pcmdLast < F));
    if (!late)
        Coop_NsCapture(F);
    if (!sNs.started)
        Coop_NsStartState();
    if (gPlayers[0] != 0)
        Coop_NativeOrder(gPlayers[0]); /* here, outside the execute loop */
    if (F > 0)
        sNs.rngMine[(F - 1) & 15] = (u8)gActorRng; /* 8 bits travel */
    if (F > 0 && gPlayers[0] != 0) {
        Coop_NsTake(&sNs.me, gPlayers[0], F - 1);
        Coop_NsTakeV(&sNs.mv, gPlayers[0], F - 1);
    }
    if (F > 0) {
        int k;
        for (k = 0; k < sNs.nm; k++) {
            CoopNsMem *pm = &sNs.m[k];
            daPly_c *q = gPlayers[pm->slot];
            if (q == 0)
                continue;
            Coop_NsTake(&pm->hist[(F - 1) & 15], q, F - 1);
            Coop_NsTakeV(&pm->hv[(F - 1) & 15], q, F - 1);
        }
    }
#if COOP_PERF
    sPfS[2] = OS_GetTickLo();
#endif
    if (F % 30 == 0 && (sFour ? sNs.nm > 0 : gPlayers[1] != 0)) {
        int i = (F / 30) & 7;
        int aid;
        for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
            daPly_c *q = gPlayers[Coop_SlotOfAid(aid)];
            if (q != 0)
                Coop_Log(25, F * 10 + aid, q->mPos.x, q->mPos.z); /* (F: the consoles line up; fx32) */
        }
#if COOP_LOG
        Coop_SpRingF(F);
#endif
        sNs.hash[i] = Coop_NsHash();
        if (sFour)
            Coop_HmPut(F, Coop_GetLocalAid(), sNs.hash[i]);
        if (sNs.dump)
            sNs.dump--;
        sNs.hashF[i] = F;
        sNs.hashOut = sNs.hash[i];
#if COOP_LOG
        if (gCoopPerfAB & 0x100)
            Coop_Log(272, F, (int)sNs.hash[i], (int)gCoopPerfAB);
#endif
        /* one taken while our transfer still applies goes to no one: we skip
           theirs then, but in 4-player mode a third console, out of it, would
           compare it (L30 4P: the two others saw a desync at the arrival) */
        sNs.hashOutF = !Coop_WxBusy() && F > sWxEndF + 30 ? F : -1;
    }
    Coop_SpDumpStep(F); /* a mismatch's dump, due here on both (the fingerprint's point) */
#if COOP_PROBE
    if (sLabTrDid < 0) { /* (probe) HMC: Dorrie traced (its blocks every 5 frames, 136; the transfer's 207/208) */
        dActor_c *x;
        for (x = dActor_c::Next(0); x != 0; x = dActor_c::Next(x))
            if (x->actorID == 0xa8 && x->mDeathTableID >= 0 && !x->shouldBeKilled) {
                sLabTrDid = x->mDeathTableID;
                sLabTrF = 5000;
            }
    }
#endif
#if COOP_DEBUG
    {
        int ta = -100 - sLabTrDid;
        sSpTrPly = ta >= 0 && ta < COOP_MAX_PLAYERS ? (void *)gPlayers[sNs.scan[ta]] : 0;
    }
    Coop_SpTrace(F, sLabTrDid);
    Coop_TrY(5);
#endif
#if COOP_PERF
    sPfS[3] = OS_GetTickLo();
#endif
    Coop_NsPublish();
#if COOP_PERF
    sPfM[1] = OS_GetTickLo();
#endif
    Coop_WxPublish();
#if COOP_PERF
    sPfM[2] = OS_GetTickLo();
#endif
    {   /* the frame's send. Its pacing wants the other's frame, from its
           newest packet peeked (not merged: rx and the merges stay where
           the logic has them) */
        const daPly_c *me = gPlayers[0];
        int lead = -128, calm, k;
        /* (several: the least ahead of us; only the console behind them all catches up) */
        int any = 0;
        for (k = 0; k < sNs.nm && F > COOP_NS_VF && !Coop_NsAnyPaused(); k++) {
            const CoopLs *p = Coop_NsRxOf(&sNs.m[k]);
            int l;
            if (sNs.m[k].endF >= 0)
                continue; /* (it left: its last frames only) */
            if (sFour && !Coop_IsHost() && sNs.m[k].aid != 0 && Coop_NsHasAid(0))
                continue; /* (a guest paces on the host's record, which comes direct: the others'
                             come relayed, a vblank or two older, and would never let it catch up) */
            if (p->magic != 'L' || p->epoch != sNs.epoch || p->sess != Coop_SessOn()) {
                lead = -128;
                break;
            }
            l = Coop_Uf(p->own.f) + 1 - F; /* (own.f: the frame before the one it sent at) */
            if (l < -100 || l > 100) {
                lead = -128;
                break;
            }
            if (!any || l < lead)
                lead = l;
            any = 1;
        }
        /* a still picture here: a 1-vblank frame (catch-up) does not show */
        calm = gGamePaused || gMsgBoxOpen || gNextSublevel >= 0 ||
               (me != 0 && ((u32)me->mState == (u32)&St_NoControl || me->mRootMotionMode != 0));
        Coop_PaceTick(lead, calm); /* = Coop_Tick, + a resend / an early wake */
    }
#if COOP_PERF
    sPfM[3] = OS_GetTickLo();
#endif
    Coop_NsMerge();
#if COOP_PERF
    sPfM[4] = OS_GetTickLo();
#endif
    Coop_WxMerge();
    Coop_WxTick();
    Coop_KillStep();
    if (sWx.fail == 1 || sWx.fail == 2) { /* the world could not come (2: no room for its tables): each plays alone */
        if (sWx.fail == 2) { /* (the same again at each try: none here till we leave, no freezes in a loop) */
            sNoRoomLv = (u8)Coop_MyLevel();
            Coop_Log(178, sNoRoomLv, (int)(sWxSz >> 10), (int)(Memory::rootHeapPtr->VMaxAllocatableSize() >> 10));
        }
        Coop_NsEnd(7);
        Coop_MeetCool();
        return 0;
    }
    /* the peer's input for F not here yet: hold the game (the picture stays) */
    if (Coop_NsAnyGone()) {
        Coop_NsEnd(1);
        return 0;
    }
    if (sFour && Coop_Dropped4(Coop_SessOn(), sNs.epoch)) { /* the host heard nothing of ours: let go (coop_four.cpp) */
        Coop_Log(246, F, sNs.epoch, 0);
        Coop_NsEnd(13);
        Coop_MeetCool();
        return 0;
    }
    /* At the start the other's counters come too (its blob, Coop_BlobStep):
       both consoles add the same two players' coins from the first frame. */
#if COOP_PERF
    sPfS[4] = OS_GetTickLo();
#endif
    vt = vt0 = OS_GetTickLo();
#if COOP_DEBUG
    if (F <= 6) /* (probe, log 249) a session's first frames: start time (64 ticks = 0.12 ms), inputs and truths there */
        Coop_Log(249, F, (int)((u32)(OS_GetTick() >> 6) % 1000000u), Coop_NsMinLast() * 10 + (F == COOP_LS_MEET ? Coop_NsMeetTruths() : 9));
#endif
#if COOP_PERF
    s64 sPfW0 = OS_GetTick();
#endif
    /* (the newcomer: the first one's apply count for F comes with its input)
       (4-player mode: no wait for the blobs at MEET: they come a part a
       record, never whole by then, and every meeting froze its 10 vblanks
       for nothing, log 184) */
    /* (frame 0: the first to start waits for the other's first packet, so
       the two begin together, not 1-3 vblanks apart: the input delay's
       slack is whole for the session) */
    while (Coop_NsMinLast() < F || (F == COOP_LS_MEET && !sFour && !Coop_BlobReady() && waited < 10 && sWx.role != 3) ||
#if COOP_MEET_ST
           (F == COOP_LS_MEET && !Coop_NsMeetTruths() && waited < 10) ||
#endif
           (sWx.on && (sWx.role == 2 || sWx.role == 4) && !sWx.done && F >= COOP_LS_MEET && sWx.pcmdLast < F) ||
           (F == 0 && !Coop_NsAllSeen() && waited < 30)) {
#if COOP_LOG
        sHoldWhy |= (u8)((Coop_NsMinLast() < F ? 1 : 0) | (F == COOP_LS_MEET && !sFour && !Coop_BlobReady() && waited < 10 && sWx.role != 3 ? 2 : 0) |
                         (sWx.on && (sWx.role == 2 || sWx.role == 4) && !sWx.done && F >= COOP_LS_MEET && sWx.pcmdLast < F ? 4 : 0) |
                         (F == 0 && !Coop_NsAllSeen() && waited < 30 ? 8 : 0) | (sWx.on && !sWx.done ? 16 : 0));
#endif
        if (!held) {
            held = 1;
            Coop_PaceHold();
#if COOP_LOG
            sHoldT0 = OS_GetTick();
#endif
        }
        /* Between vblanks, look again as soon as a packet comes in (the
           wireless interrupt): a whole vblank spent waiting for it cost a
           third of the frame on a real DS (30 -> 20 fps). The core halts
           till an interrupt (a packet, the vblank, a timer), interrupts off
           from the count's check to the halt so none is missed (it wakes on
           IE & IF whatever the I bit); spinning instead (OS_SpinWait) made
           melonDS emulate every cycle of every wait, a waiting instance
           taking the host's time from the one it waited for. */
        if ((u16)(OS_GetTickLo() - vt) < 8738) {
            OSIntrMode e = OS_DisableInterrupts();
            if (sRxN == sHoldRx)
                OS_Halt();
            sHoldRx = sRxN;
            (void)OS_RestoreInterrupts(e);
            Coop_NsMerge();
            Coop_WxMerge();
            continue;
        }
        vt = OS_GetTickLo();
        if (!Coop_NsAnyPaused()) {
            ++waited; /* a pause holds us as long as it lasts */
            if (waited % 60 == 0)
                Coop_Log(34, F, Coop_NsMinLast(), waited); /* still waiting */
        }
        Coop_NetHold(waited, Coop_NsAnyPaused()); /* the link icon on the still picture */
        /* its level is no more this one (a level change queued: a star, a
           death, a door): it will not come back, no need to wait for its
           scene's end to say so (sess 0) */
        if (!sFour && !sNs.m[0].gone && Coop_PeerLeft()) {
            sNs.m[0].gone = 1;
            Coop_Log(99, F, sNs.m[0].last, waited);
        }
        /* a meeting: the other begins within a few frames, or not at all (1 s) */
        if (Coop_WxSrcGone()) {
            Coop_Log(177, F, sWx.sAid, waited);
            Coop_NsEnd(11); /* the world's source left: each alone at once */
            Coop_MeetCool();
            return 0;
        }
        if (sFour && !((const CoopRuntime *)gMbSegmentBuffer)->isHost && ((const CoopRuntime *)gMbSegmentBuffer)->rxAge > 30) {
            Coop_Log(247, F, ((const CoopRuntime *)gMbSegmentBuffer)->rxAge, waited); /* the host silent (off, out of range): no one relays, each alone */
            Coop_NsEnd(14);
            Coop_MeetCool();
            return 0;
        }
        if (sFour && Coop_Dropped4(Coop_SessOn(), sNs.epoch)) {
            Coop_Log(246, F, sNs.epoch, waited);
            Coop_NsEnd(13);
            Coop_MeetCool();
            return 0;
        }
        if (Coop_NsAnyGone() || (!Coop_NsAllSeen() && waited > 60) || waited > 300 || !Coop_IsActive()) {
            Coop_NsEnd(Coop_NsAnyGone() ? 1 : 2);
            Coop_MeetCool();
            return 0;
        }
        Coop_BlobStep();
        if (((const CoopRuntime *)gMbSegmentBuffer)->sendBusy) {
            Coop_Tick(); /* (its own count: a send whose end never came is dropped) */
        } else {
            Coop_NsPublish(); /* from what it holds now */
            Coop_WxPublish();
            Coop_Tick();
        }
        Coop_NsMerge();
        Coop_WxMerge();
    }
#if COOP_LOG
    Coop_PaceHoldEnd();
    if (held) { /* (log 181) */
        u32 ms = (u32)((OS_GetTick() - sHoldT0) / 524);
        sHoldN++;
        sHoldMs += ms;
        if (ms > sHoldMax)
            sHoldMax = ms;
        if (ms >= 40) /* 184 a long hold: frame, why (1 inputs 2 blob 4 apply counts 8 not all seen 16 a transfer runs)*1000+vblanks, ms */
            Coop_Log(184, F, sHoldWhy * 1000 + (waited > 999 ? 999 : waited), (int)ms);
    }
    sHoldWhy = 0;
#endif
    Coop_NetHeld(held, F > COOP_NS_VF && !Coop_NsAnyPaused() && !gGamePaused && !Coop_WxBusy());
#if COOP_PERF
    { u32 d = (u32)(OS_GetTick() - sPfW0); sPfWaitNow = d > 30 ? d : 0; } /* 30 ticks: no wait */
    sPfNs += (u16)(vt0 - sPfNs0);
    sPfS[5] = OS_GetTickLo();
    Coop_PacePf(F, held, Coop_PaceLate()); /* (log 82-88) */
#endif
    if (late) { /* the wait is over: our sample now (the buttons; touch stays the link step's) */
        gLocalInputRecord.keys = PAD_Read();
        Coop_NsCapture(F);
        sLateN++;
        /* out at once only while the radio is free and still in the wake's
           vblank: it then goes in the next vblank's exchange, done before
           our next wake, whose send must find the radio free. Else the
           next frame's packet carries it (the other, behind, has time; and
           no transfer chunk is picked for a packet that does not go). */
        if (Coop_PaceLate() == 0 && !((const CoopRuntime *)gMbSegmentBuffer)->sendBusy) {
            Coop_NsPublish();
            Coop_WxPublish();
            Coop_Tick();
            sLateTx++;
        }
    }
    if ((F & 255) == 255) { /* 98 late-sampled-frames sent-at-once catch-up-wakes (per 256 frames) */
        Coop_Log(98, sLateN, sLateTx, (int)Coop_PaceCatchN());
        sLateN = sLateTx = 0;
#if COOP_LOG
        /* 181 late-frames(in-hold*1000+in-work) holds hold-ms*1000+longest-ms (per 256 frames) */
        Coop_Log(181, Coop_PaceLateTake(), (int)sHoldN, (int)(sHoldMs * 1000 + (sHoldMax > 999 ? 999 : sHoldMax)));
        { /* 185 second packets: not tried (frame's done*1000+out of its vblank), armed, went*1000+lost */
            int a, b, c;
            Coop_PaceBTake(&a, &b, &c);
            Coop_Log(185, a, b, c);
        }
        /* 182 corrections by cause: position*1000+speed animframe*1000+timer step*1000+anim/area/mouth
           183 state-taken-or-held*1000+animation-adopted */
        Coop_Log(182, Coop_CrC(0) * 1000 + Coop_CrC(1), Coop_CrC(2) * 1000 + Coop_CrC(3), Coop_CrC(4) * 1000 + Coop_CrC(5));
        Coop_Log(183, Coop_CrC(6) * 1000 + Coop_CrC(7), 0, 0);
        MI_CpuClear8(sCrW, sizeof(sCrW));
        sHoldN = 0;
        sHoldMs = sHoldMax = 0;
#endif
    }
    if (F == 0) {
        if (held)
            Coop_PaceHere(); /* the next wake two vblanks from the other's first packet, as its own */
        Coop_Log(89, waited, held, Coop_IsHost()); /* the meeting's wait (periods) */
    }
    /* a stall: a hold of a period or more, or a shorter one that ran past
       the wake's vblank (that cost a vblank too, before the pacing hook) */
    if (F != 0 && (waited || (held && Coop_PaceLate() != 0))) {
        sNs.stall++;
        if (waited > sNs.stallMax)
            sNs.stallMax = (u16)waited;
    }
    if ((F & 255) == 255)
        Coop_Log(23, sNs.stall, sNs.stallMax, sNs.desync);
    if ((F & 255) == 255)
        Coop_Log(36, F, sNs.m[0].corrOk, sNs.m[0].corrN); /* the other player: truths matched, corrected */
    if (sFour && Coop_NsDrop(F) && sNs.nm == 0) {
        Coop_NsEnd(9); /* the last other one left: alone */
        return 0;
    }
    if (F == COOP_LS_MEET && Coop_NsOtherStar() && Coop_InCourse()) {
        Coop_NsEnd(6); /* the same course, other stars (other objects): each alone */
        Coop_MeetCool();
        return 0;
    }
#if COOP_PERF
    sPfS[6] = OS_GetTickLo();
#endif
    Coop_NsCorrect(F);
    Coop_HpStep(F); /* the other's health: its owner's (blob byte 74) */
    if (F == COOP_LS_MEET) {
        int k;
        for (k = 0; k < sNs.nm; k++)
            if (sNs.m[k].started)
                Coop_NsSpawn(&sNs.m[k]);
    }
    if (F == COOP_LS_MEET) {
#if COOP_PERF
        u32 mt0 = OS_GetTickLo();
#endif
        Coop_MeetSync(); /* after the spawn: whatever it drew does not matter */
#if COOP_PERF
        Coop_Log(203, F, Coop_PfT((u16)(OS_GetTickLo() - mt0)), 0); /* 203 the meeting's sync */
#endif
    }
#if COOP_PERF
    sPfS[7] = OS_GetTickLo();
#endif
    Coop_CnnFrame(sNs.slotPaused); /* the cannon aims after F - 1 (coop_cannon.cpp) */
    /* every player's record for frame F, slot by slot */
    bossAsk = 0;
    for (slot = 0; slot < COOP_MAX_PLAYERS; slot++) {
        const CoopNsMem *pm = slot == 0 ? 0 : Coop_NsMemOf(slot);
        const CoopLsIn *in;
        PlayerInputRecord *r = &gPlayerInputRecords[slot];
        if (slot != 0 && pm == 0)
            continue; /* (no console's player in that slot) */
        in = slot == 0 ? &sNs.loc[F & 31] : &pm->in[F & 31];
        r->frame = F;
        if (in->keys & 0x8000)
            sRepSeen = 1;
        else if (in->keys & 0x4000)
            bossAsk = 1; /* (a boss arena's intro waits: Coop_BossSess) */
        r->keys = in->keys & 0x2fff;
        r->inputYaw = in->yaw;
        sNs.camYaw[slot] = in->yaw; /* (kept: a pause puts the live yaw in the record) */
        r->touch.x = in->tx;
        r->touch.y = in->ty;
        r->touch.touch = in->touch & 1;
        /* Our own player stops the frame our pause menu opens and goes on
           the frame it closes; the other console learns it COOP_LS_DELAY
           frames later (its run of us is then put back by the corrections).
           A frame recorded during a pause carries no buttons: the menu's
           own presses (the one that closes it too) never reach the player. */
        sNs.slotPaused[slot] = slot == 0 ? (gGamePaused != 0) : (u8)(in->touch >> 7);
        if (in->touch & 0x80) {
            r->keys = 0;
            r->touch.touch = 0;
        }
        r->touch.validity = 0;
        sNs.msgNow[slot] = in->pad & 0x3f;
        sNs.ansNow[slot] = in->pad >> 6;
        /* the other one went through a character door on its console */
        if (slot != 0 && (in->touch & 0x20) && gPlayers[slot] != 0 && gPlayers[slot]->mCharacter != ((in->touch >> 3) & 3) &&
            F - sPeerCharFs[slot] > COOP_LS_DELAY + 1) /* (a door here just changed it: these records predate it; its delay, at most this) */
            Coop_SetPeerCharOf(slot, (in->touch >> 3) & 3);
        /* Lakitu talked to one of them (on its console only): the key rabbit
           comes out on both at this frame (Coop_NsCull, the rabbit's flag) */
        if ((in->touch & 0x40) && (F >= COOP_LS_MEET || slot == 0) && !sNs.keyOn) {
            sNs.keyOn = 1;
            gSaveBlock.file.flags2 |= 0x20000; /* (the key on the map too) */
            Coop_FlagsLakitu(); /* a hidden Lakitu here goes before this frame runs */
        }
        /* each player's buttons read through its owner's controller mode */
        gControllerInputs[slot].mode = (u8)((in->touch >> 1) & 3);
        if (slot == 0)
            sNs.modeSet = gControllerInputs[slot].mode;
    }
    Coop_BossSess(F, bossAsk);
    /* The stage's CheckCameraInput starts every player's buttons from zero,
       but not while this console has a message box or its pause menu open:
       CheckInput then ORs this frame's onto the last, and the other player's
       presses would repeat on this console only. Under a session the reset
       is done here (before the stage runs) for every console alike. */
    if (((gGamePaused | gLevelClearScreenActive | gVsExitScreenActive) & 0xff) != 0 || gMsgBoxOpen != 0) {
        for (slot = 0; slot < COOP_MAX_PLAYERS; slot++) {
            gControllerInputs[slot].pressed = 0;
            gControllerInputs[slot].held = 0;
        }
    }
#if COOP_DEBUG
    Coop_LabTp(F); /* (the lab's cmd 7) */
#endif
    Coop_ViewFrame(); /* the logic culling's cameras for frame F */
    Coop_LockOut(F, &gPlayerInputRecords[0]); /* a lock on: our menus read our real pad (coop_lock.cpp) */
    {   /* Issue #11: a player's talk (St_Talk_Main) sets the 0x800000 bit of
           gNextActorUpdateMask on every console running that player, and the
           stage opens its pause menu only with the mask clear: nobody could
           pause during another player's message. Our START with no box of ours
           open: the bit is hidden from the stage's check and put back before
           the first actor runs (Coop_AnsSlow), the actors' gates as on every
           console. */
        extern unsigned int gNextActorUpdateMask;
        if (!gGamePaused && !gMsgBoxOpen && gNextActorUpdateMask == 0x800000 && (gPlayerInputRecords[0].keys & 8)) {
            gNextActorUpdateMask = 0;
            COOP_HOT.ansSet |= 4;
            Coop_Log(260, F, 0, 0);
        }
    }
    if (gGamePaused && sNs.slotPaused[0]) {
        /* our player stands still: the pause menu reads the live input (no delay) */
        gPlayerInputRecords[0].keys = gLocalInputRecord.keys;
        gPlayerInputRecords[0].touch = gLocalInputRecord.touch;
        gPlayerInputRecords[0].inputYaw = gLocalInputRecord.inputYaw;
    }
    Coop_TkKoopaFree(); /* the players Bowser's intro talk left (coop_talk.cpp) */
    {   /* every player's state change, by aid: both consoles' logs line up by frame */
        int aid;
        for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
            daPly_c *q = gPlayers[sNs.scan[aid]];
            u32 st = q ? (u32)q->mState : 0;
            if (q != 0 && st != sNs.lastSt[aid]) {
                sNs.lastSt[aid] = st;
                Coop_Log(38, F, aid * 100000 + (int)(st & 0xffff),
                         (int)(gControllerInputs[sNs.scan[aid]].held & 0xffff) * 100 + (q->mObjInMouth ? 1 : 0) * 10 + (q->mMouthHoldTimer > 0));
            }
        }
    }
    {   /* the puppet events (Coop_PlyPublishFx) stand down in a session: mark them
           seen, so none is replayed when the session ends */
        const CoopFx *pf = Coop_PeerFx(1);
        if (pf != 0)
            *Coop_SeenEv(1) = pf->evSeq;
    }
#if COOP_PERF
    sPfS[8] = OS_GetTickLo();
#endif
    if (sRepSeen) {
        sRepSeen = 0;
        Coop_WxRepair(F);
    }
    Coop_TrY(2);
    Coop_WxApplyAt(F); /* the world's chunks due at F, on both (before the stage runs F) */
    Coop_TrY(3);
#if COOP_PERF
    sPfS[9] = OS_GetTickLo();
#endif
    Coop_PupIn();
    Coop_TrY(4);
    COOP_PF_STEPEND(); /* perf build: the link step's end (spike log 100-103) */
    gNumPlayers = 2;
    if (sFour) { /* (every member's slot: the stage's loops by gNumPlayers reach them all) */
        int k;
        for (k = 0; k < sNs.nm; k++)
            if (sNs.m[k].slot + 1 > gNumPlayers && sNs.m[k].slot < COOP_MAX_PLAYERS)
                gNumPlayers = (u8)(sNs.m[k].slot + 1);
    }
    Coop_HotFrame(F); /* the per-actor reads' values for the frame that runs next */
    COOP_HOT.F = sNs.F = F + 1;
    return 1;
}

/* The other player, spawned by the link step at frame COOP_LS_MEET on every
   console: by then each holds the other's start state (the packet with the
   other's input for that frame carries it). Players stand by aid: aid 0 where
   the host's player started, aid 1 one body to its side, both facing the
   host's way. Each console puts its own player on its aid's spot. */
static void Coop_PeerCounters(int slot);
static void Coop_VoiceSync(void);
static void Coop_RedPrep(void);
static void Coop_NsSpawn(CoopNsMem *pm) {
    daPly_c *me = gPlayers[0], *q = gPlayers[pm->slot];
    Vector3 other;
    Vector3_16 ang;
#if COOP_MEET_ST
    const CoopLsOwn *tr;
#endif
#if COOP_PERF
    u32 pt0 = OS_GetTickLo();
#endif
    if (me == 0)
        return;
    /* a meeting mid-level: each where it stands */
    other.x = pm->sx; other.y = pm->sy; other.z = pm->sz;
    ang.x = ang.z = 0;
    ang.y = pm->sry;
#if COOP_MEET_ST
    {   /* where it stood after frame MEET - 1 (its truth, the newest one up to there): the
           start state is its frame 0's, and it ran on alone since (a landing, a step) */
        int f;
        tr = 0;
        for (f = COOP_LS_MEET - 1; f >= 0 && tr == 0; f--)
            if (Coop_Uf(pm->rxr[f & 15].f) == f)
                tr = &pm->rxr[f & 15];
        if (tr != 0) {
            other.x = tr->x; other.y = tr->y; other.z = tr->z;
            ang.y = tr->ry;
        }
    }
#endif
    if (q != 0) { /* still here from a session before (hidden since): it comes back */
        q->mPos = other;
        q->mPrevPos = other;
        q->mAngle.y = ang.y;
        q->mPrevAngle.y = ang.y;
        q->mSpeed.x = q->mSpeed.y = q->mSpeed.z = 0;
        q->mFlags &= ~0x38;
        q->mAreaId = me->mAreaId;
        if ((q->param1 & 3) != (pm->sch & 3u)) {
            /* (issue #6a) the form its owner wears now: hidden since, it kept the
               cap form it had (its owner lost it, a death), the real character's
               animations played through that model. A fresh copy gets it at its
               Spawn (sch); here the cap change, quiet (log 257) */
            Coop_Log(257, sNs.F, q->param1 & 3, pm->sch & 3);
            q->SetNewHatCharacter(pm->sch & 3u, 0, 1);
        }
    } else {   /* its body: the form it wears (sch) and the one it really is (its record) */
        const CoopLsIn *r = &pm->in[COOP_LS_MEET & 31];
        u32 real = (r->touch & 0x20) ? (u32)((r->touch >> 3) & 3) : (u32)(pm->sch & 3);
        u8 keep = gCarriedYoshiEggParams;
        /* the egg carried in is our own Yoshi's: InitResources (run inside
           Spawn) would give it to any Yoshi it creates */
        gCarriedYoshiEggParams = 0;
        gPlayers[pm->slot] = (daPly_c *)dActor_c::Spawn(0xbf, ((u32)pm->slot << 6) | ((u32)(pm->sch & 3) << 3) | real, other, &ang, -1, -1);
        gCarriedYoshiEggParams = keep;
    }
#if COOP_PERF
    u32 pt1 = OS_GetTickLo();
#endif
#if COOP_MEET_ST
    {   /* its owner's state as its newest truth (a frame before the meeting) says: the heal
           (Coop_NsTruth) takes only those from COOP_LS_MEET on, a frame (newcomer) to four
           (4P residents, the host's relay) later; the copy ran its spawn state meanwhile and
           the objects reading players (Boos) parted (L3 4P) */
        daPly_c *c = gPlayers[pm->slot];
        u32 st = tr != 0 ? tr->st : 0;
        if (c != 0 && st != 0 && (u32)c->mState != st && Coop_NsFreeState(st) &&
            c->mEatingPlayer == 0) {
            u8 slot = gActivePlayerSlot;
            gActivePlayerSlot = c->mPlayerNo;
            c->ChangeState(*(daPly_c::State *)st);
            gActivePlayerSlot = slot;
        } else if (c != 0 && st != 0 && (u32)c->mState != st) {
            /* in Bowser's intro talk (coop_talk.cpp) */
            u8 slot = gActivePlayerSlot;
            gActivePlayerSlot = c->mPlayerNo;
            Coop_TkMeet(c, st);
            gActivePlayerSlot = slot;
        }
#if COOP_DEBUG
        Coop_Log(233, (tr != 0 ? Coop_Uf(tr->f) : -1) * 10 + pm->aid, (int)(st & 0xffff), c ? (int)((u32)c->mState & 0xffff) : -1);
#endif
    }
#endif
    Coop_EggsGive(gPlayers[pm->slot], pm->egg); /* its owner's egg, here as on its console */
    Coop_BlFor(sFour ? pm->aid : -1);
    Coop_HpSpawn(pm->slot); /* its owner's health, not what an earlier session left in its slot */
    Coop_PeerCounters(pm->slot);
    Coop_BlFor(-1);
#if COOP_PERF
    u32 pt2 = OS_GetTickLo();
#endif
    Coop_VoiceSync(); /* its character's voice, here too */
#if COOP_PERF
    u32 pt3 = OS_GetTickLo();
#endif
    Coop_RedPrep();
#if COOP_PERF
    /* 202 the meeting's spawn: body, the rest, voice, red coins (tenths of % of a frame) */
    Coop_Log(202, Coop_PfT((u16)(pt1 - pt0)), Coop_PfT((u16)(pt2 - pt1)) * 1000 + Coop_PfT((u16)(OS_GetTickLo() - pt3)) % 1000,
             Coop_PfT((u16)(pt3 - pt2)));
#endif
    Coop_Log(26, sNs.F, other.x >> 12, other.z >> 12);
}

/* The update order by aid too: on the guest its own player (created first
   by the level) moves behind the other one in the execute list, once that
   one is alive. Collisions between the two resolve the same way everywhere. */
struct Absorb0204405c { struct L { void InsertByPriority(void *); }; };
extern "C" int LinkedList_Remove(void *list, void *node);
void Coop_NativeOrder(daPly_c *local) {
    daPly_c *o = gPlayers[1];
    if (sFour) { /* every player of the session to the list's end, by aid, once all are alive */
        int k, aid;
        if (sNs.ordered == sNs.epoch || sNs.F <= COOP_LS_MEET)
            return;
        for (k = 0; k < sNs.nm; k++) {
            daPly_c *q = gPlayers[sNs.m[k].slot];
            if (q == 0 || q->aliveState != 1)
                return;
        }
        sNs.ordered = sNs.epoch;
        for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
            daPly_c *q = 0;
            if (aid == Coop_GetLocalAid())
                q = local;
            else
                for (k = 0; k < sNs.nm; k++)
                    if (sNs.m[k].aid == aid)
                        q = gPlayers[sNs.m[k].slot];
            if (q == 0)
                continue;
            LinkedList_Remove(&fManager_c::m_executeManage, &q->manager.behaviorNode);
            ((Absorb0204405c::L *)&fManager_c::m_executeManage)->InsertByPriority(&q->manager.behaviorNode);
        }
        Coop_Log(24, sNs.F, sNs.nm, 1);
        return;
    }
    if (Coop_GetLocalAid() == 0 || o == 0 || o->aliveState != 1 || sNs.ordered == sNs.epoch)
        return;
    sNs.ordered = sNs.epoch;
    LinkedList_Remove(&fManager_c::m_executeManage, &local->manager.behaviorNode);
    ((Absorb0204405c::L *)&fManager_c::m_executeManage)->InsertByPriority(&local->manager.behaviorNode);
    Coop_Log(24, sNs.F, 0, 0);
}

/* Every link step, any mode: a scene is about to be created (the old one is
   gone and the next is queued, dScene_c::SpawnIfNecessary runs next frame).
   Seed the random states there, so whatever the new scene's objects draw at
   their creation is the same on every console. */
extern "C" u16 gNextSceneId;
extern "C" u8 gSceneAlive;
static void Coop_CapEnemyHook(void);
extern "C" void Coop_SaveFrame(void); /* coop_save.cpp: the backup writer */
extern "C" void Coop_NsPreScene(void) {
    Coop_SaveFrame(); /* (its hooks before coop_prof's) */
    MI_CpuClear8(sKillA, sizeof(sKillA)); /* (the scene's actors go) */
    if (Coop_IsActive())
        Coop_CapEnemyHook(); /* (before the stage's enemies are made) */
    if (!Coop_Native() || gNextSceneId == 0x187 || gSceneAlive != 0)
        return;
    Coop_NsEnd(3); /* this console leaves the level */
    sNoRoomLv = 0xff; /* (a new level: its room is asked again) */
    Coop_Log(30, gNextSceneId, (int)(gActorRng & 0xffff), 0);
    gActorRng = 0x5eed1234;
    gMinigameRng = 0x0badcafe;
}

/* dActor_c::BeforeBehavior's culling under native sync. The game logic reads
   mFlags 0x08 (off screen), 0x10 (far) and 0x20 (area hidden); from the local
   camera they would differ between consoles, so for the logic they come from
   the distance to the nearest player, and nothing is skipped for being out
   of view (as in VS). The camera's own result is kept in the spare byte at
   0x0c5 for the drawing. Returns 0 when native sync is off (the normal
   culling runs), 1 to go on, 2 to skip the update. */
#include "dClipper.h"
extern "C++" u8 IsAreaShowing(int areaId);
extern "C++" Matrix4x3 gViewMtx;
extern "C++" dClipper gClipper;
extern "C++" u8 gInCannonView;
extern "C" void MTX_MultVec43(const Vector3 *v, const Matrix4x3 *m, Vector3 *out);
#include "math/CalcLib.h"
static inline u8 &CamBits(dActor_c *a) { return ((u8 *)a)[0xc5]; }
static void Coop_CapFix(dActor_c *a);
/* A Power Star the other player takes in a session (daStar_c::Collect, the
   touching player). Its console runs the star-get and leaves the level. Here
   the star is gone (Collect has counted it in this save) and the world goes
   on: what Collect started on this console (the cutscene freeze, event bits
   0x1e/0x1d) is undone, as FinishCollection would, and the star dies before
   its next update (no fanfare). The other player still dances here, in step
   with its console; its ExitLevel at the end is skipped (Coop_StarExitLevel)
   and the session ends when its console's scene changes. Only the dances that
   leave the level (talk kinds 0 and 3); silver (2) and message (1) stars stay
   in lockstep as before. */
#include "daStar_c.h"
#include "Event.h"
extern s8 gReturnSublevel;
extern u8 gReturnEntranceId;
extern unsigned int gNextActorUpdateMask, gActorUpdateMask;
void ExitLevel(void);
#define sNsCur COOP_HOT.nsCur /* the actor whose update runs (Coop_NsCull) */
static u16 sStarEp;   /* epoch + 1 of the session whose other player took a star */
static s8 sStarRet;   /* gReturnSublevel / gReturnEntranceId at that moment */
static u8 sStarRetE;
#define sStarPup COOP_HOT.starPup /* uniqueID of that star, held up here as a picture (Coop_StarPup) */
static u8 sStarPupK, sStarPupOn;
static u16 sStarPupT;
static int Coop_StarOther(daStar_c *s) {
    daPly_c *me = gPlayers[0];
    u8 k;
    if (s->mState != daStar_c::STATE_COLLECT_BEGIN || !Coop_OtherSlot(s->mPlayer))
        return 0;
    k = s->PickTalkState(); /* the kind Collect gave the collector */
    if (k != 0 && k != 3)
        return 0;
    sStarEp = (u16)(sNs.epoch + 1);
    sStarRet = gReturnSublevel;
    sStarRetE = gReturnEntranceId;
    s->mBits.visible = 0;
    s->UntrackStar(s->mMarkerSlot);
    s->TrackInDeathTable(); /* gone for good; until the dance ends, a picture on it */
    sStarPup = s->uniqueID;
    sStarPupK = k;
    sStarPupOn = 0;
    sStarPupT = 0;
    s->mFlags &= ~0x4000000u;
    if (me == 0 || (me->mFlags & 0x4000000u) == 0) { /* not in a cutscene of its own */
        gNextActorUpdateMask &= ~0x4000000u;
        gActorUpdateMask &= ~0x4000000u;
        Event::ClearBit(0x1e);
        Event::ClearBit(EVENT_COLLECTING_STAR);
    }
    Coop_Log(51, sNs.F, s->mStarID, k);
    return 1;
}
/* daPly_c::UpdateStarExit's ExitLevel (end of a star dance, kinds 0/3):
   from the other player after Coop_StarOther in this session, it does not
   take this console out (the dance's return level, written just before, is
   put back). */
void Coop_StarExitLevel(void) {
    if (Coop_NativeRunning() && Coop_OtherSlot(sNsCur) && sStarEp == (u16)(sNs.epoch + 1)) {
        sStarEp = 0;
        gReturnSublevel = sStarRet;
        gReturnEntranceId = sStarRetE;
        Coop_Log(52, sNs.F, 0, 0);
        return;
    }
    ExitLevel();
}
/* daPly_c's death states call KillPlayer / HitDeathPlane, which take this
   console out of the level whoever is dying. The other player's death in a
   session is its owner's: its console restarts and the session ends, and
   its copy here waits for that. */
extern "C" void KillPlayer(void);
void HitDeathPlane(int arg);
static int Coop_OtherDying(void) {
    return Coop_NativeRunning() && Coop_OtherSlot(sNsCur);
}
void Coop_KillPlayer(void) {
    if (Coop_OtherDying()) {
        Coop_Log(72, sNs.F, 0, 0);
        return;
    }
    KillPlayer();
}
void Coop_HitDeathPlane(int arg) {
    if (Coop_OtherDying()) {
        Coop_Log(72, sNs.F, 1, arg);
        return;
    }
    HitDeathPlane(arg);
}

static int Coop_DoorStep(dActor_c *a);
extern "C" int Coop_GateStep(dActor_c *a); /* (coop_door.cpp) */
static int Coop_OtherTalk(dActor_c *a);
static void Coop_CapGate(dActor_c *a);
static int Coop_StarPup(daStar_c *s);
/* The other player, and what its door unlock puts on it (the star, kind 8;
   the key): drawn in any room. (Out of ITCM: Coop_NsCull asks only for
   those actor IDs, sNsOwn.) */
static int Coop_WithOther(dActor_c *a) {
    int s;
    if (Coop_OtherSlot(a))
        return 1;
    if (!((a->actorID == 0xb2 && ((daStar_c *)a)->mKind == daStar_c::KIND_8) || a->actorID == 0x11a))
        return 0;
    for (s = 1; s < COOP_MAX_PLAYERS; s++) {
        daPly_c *q = Coop_SesPly(s);
        if (q != 0 && Vec3_Dist(&a->mPos, &q->mPos) < (400 << 12))
            return 1;
    }
    return 0;
}
static void Coop_OtherAnswer(dActor_c *a);
static void Coop_TkLater(void);
extern "C" int Coop_TkNpc(dActor_c *a);  /* (coop_talk.cpp) */
extern "C" void Coop_TkAfter(void);
static void Coop_BossView(dActor_c *a);
static int Coop_IsBoss(int id);
/* Could either player's camera see this actor? Retail runs what its camera
   does not see lighter (mFlags 0x18) or not at all (0x10000); a session ran
   everything near a player at full cost, two worlds' worth: 20 fps in BoB.
   The cameras themselves differ per console, so this one is made from the
   lockstep record alone, the same everywhere: each player's camera yaw
   (inputYaw, the direction from the player to its camera) puts a camera
   COOP_CAM_D behind it, and a wide wedge in front of that (~56 degrees each
   side, the DS shows ~30) plus a ring around the player count as seen. */
#define COOP_CAM_D 1000
/* (a macro: a call per test was 0.2 % of the DS's time; no side effects in its uses) */
#define Coop_Abs(v) ((s32)(v) < 0 ? -(s32)(v) : (s32)(v))
/* both players' virtual cameras for this frame, taken at its start (the same
   on every console whatever order the actors then run in) */
#define sCv COOP_HOT.cv
static void Coop_ViewFrame(void) {
    int i;
    /* Before a session's meeting no console has the others' records: their
       players stand where each console last put them and their yaws are
       stale, our own camera is ours alone. Cameras from those differ per
       console (a Goomba ran 3 frames on three of four, the fourth kept it
       still, a repair 600 frames later). Until COOP_LS_MEET each actor keeps
       the logic view it had, the same everywhere when the session began. */
    COOP_HOT.pre = sNs.F < COOP_LS_MEET;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = Coop_SesPly(i);
        sCv[i].on = p != 0;
        if (p == 0)
            continue;
        sCv[i].px = p->mPos.x >> 12; /* units */
        sCv[i].pz = p->mPos.z >> 12;
        sCv[i].sn = FX_SinIdx(sNs.camYaw[i] >> 4); /* toward the camera */
        sCv[i].cs = FX_CosIdx(sNs.camYaw[i] >> 4);
        sCv[i].cx = sCv[i].px + ((sCv[i].sn * COOP_CAM_D) >> 12);
        sCv[i].cz = sCv[i].pz + ((sCv[i].cs * COOP_CAM_D) >> 12);
#if COOP_DEBUG
        if (sLabTrDid >= 0 && sNs.F >= sLabTrF - 2 && sNs.F <= sLabTrF + 18) /* (probe) the logic's cameras */
            Coop_Log(219, sNs.F * 10 + i, sCv[i].px << 16 | (sCv[i].pz & 0xffff), (int)sNs.camYaw[i]);
#endif
    }
}
/* Retail's ClipSphere result from these cameras: the depth in front of the
   nearest one that has the actor in its view (in mClipDistance's units,
   units * 512), or 0x7fffffff when neither does. The view is a wedge of
   ~51 degrees each side (the DS shows ~38: the yaw is 3 frames old) plus
   the actor's radius; right around a player it counts as seen. `own`:
   our player's camera's alone (sCv[0]; Coop_FxHide). The answer is only
   compared with thresholds >= `stop` (Coop_NsCull: the far and clip
   distances): a camera at <= stop ends the scan (same comparisons). */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
/* (in ARM asm: the C's every step, its constants kept in registers, the
   camera's six words in one ldm, the near box as |v| < 300 (the same test as
   (u32)(v + 299) < 599 for every s32 v), depth < -m as depth + m < 0 (no
   wrap: |depth| <= 2^19, |m| <= 2^22 + 250), and no clamp to 0x3fffff:
   (-(s32)) >> 12 is < 2^19, the near depth 1000. c: sCv) */
extern "C" asm s32 Coop_ViewRA(const dActor_c *a, s32 *own, s32 stop, const CoopHot::CoopCv *c) {
    stmdb   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, lr}
    ldr     r4, [r0, #0x5c]
    ldr     r5, [r0, #0x64]
    ldr     r6, [r0, #0xb8]
    mvn     r0, #0x80000000
    mov     lr, #0
    mov     r4, r4, asr #12
    mov     r5, r5, asr #12
    mov     r6, r6, asr #9
    add     r6, r6, #250
VR_cam:
    cmp     lr, #1
    streq   r0, [r1]
    ldrb    r7, [r3, #0x18]
    cmp     r7, #0
    beq     VR_next
    ldmia   r3, {r7, r8, r9, r10, r11, r12}
    subs    r7, r4, r7
    rsbmi   r7, r7, #0
    cmp     r7, #300
    blo     VR_nearz
VR_far:
    sub     r9, r4, r9
    sub     r10, r5, r10
    mul     r7, r9, r12
    mul     r8, r10, r11
    sub     r7, r7, r8
    mul     r8, r9, r11
    mla     r8, r10, r12, r8
    rsb     r8, r8, #0
    mov     r8, r8, asr #12
    movs    r7, r7, asr #12
    rsbmi   r7, r7, #0
    cmn     r8, r6
    blt     VR_next
    add     r9, r8, r8, asr #2
    add     r9, r9, r6
    cmp     r7, r9
    bgt     VR_next
    cmp     r8, #0
    movlt   r8, #0
VR_have:
    mov     r8, r8, lsl #9
    cmp     r8, r0
    movlt   r0, r8
    cmp     r0, r2
    bgt     VR_next
    cmp     lr, #0
    streq   r0, [r1]
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, pc}
VR_nearz:
    subs    r8, r5, r8
    rsbmi   r8, r8, #0
    cmp     r8, #300
    bhs     VR_far
    mov     r8, #1000
    b       VR_have
VR_next:
    add     lr, lr, #1
    add     r3, r3, #0x1c
    cmp     lr, #4
    blt     VR_cam
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, pc}
}
#pragma section ITCM end
#define Coop_ViewR(a, own, stop) Coop_ViewRA(a, own, stop, sCv)
/* The retail cached-plane ClipSphere (dClipper::ClipSphere with a hint),
   step for step: depth = -v.z out of [mNearZ - r, mFarZ + r] is out; then
   the side planes from the hint's (*h & 3) round to it again, each
   (x * n.x + y * n.y + z * n.z + 0x800) >> 12 as a 64-bit sum (smull/smlal:
   the same sum mod 2^64 as retail's umull/mla sign-extended products, in
   any order), out when r < that (64-bit signed); a plane out other than
   the hint's own is the new hint. Same arguments as the member call. */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
extern "C" asm int Coop_ClipC(const dClipper *c, const Vector3 *v, s32 r, u8 *h) {
    stmdb   sp!, {r4, r5, r6, r7, r8, r9, r11, lr}
    ldr     r8, [r1, #8]
    add     r4, r0, #0x50
    ldmia   r4, {r4, r5}
    rsb     r12, r8, #0
    sub     r4, r4, r2
    cmp     r12, r4
    blt     CC_out
    add     r5, r5, r2
    cmp     r12, r5
    bgt     CC_out
    ldmia   r1, {r6, r7}
    ldrb    r9, [r3]
    and     r9, r9, #3
    mov     lr, r9
CC_plane:
    add     r11, lr, lr, lsl #1
    add     r11, r0, r11, lsl #2
    ldmib   r11, {r1, r4, r5}
    smull   r11, r12, r6, r1
    smlal   r11, r12, r7, r4
    smlal   r11, r12, r8, r5
    adds    r11, r11, #0x800
    adc     r12, r12, #0
    mov     r11, r11, lsr #12
    orr     r11, r11, r12, lsl #20
    mov     r12, r12, asr #12
    subs    r11, r2, r11
    rscs    r12, r12, r2, asr #31
    blt     CC_side
    add     lr, lr, #1
    and     lr, lr, #3
    cmp     lr, r9
    bne     CC_plane
    rsb     r0, r8, #0
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r11, pc}
CC_side:
    cmp     lr, r9
    strneb  lr, [r3]
CC_out:
    mvn     r0, #0x80000000
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r11, pc}
}
#pragma section ITCM end
/* NsCull's camera-space position: sp = (x >> 3, (y + mClipOffsetY) >> 3,
   z >> 3), then MTX_MultVec43(&sp, m, cs) inline, step for step: each
   component (sp.x * m[j] + sp.y * m[3 + j] + sp.z * m[6 + j]) as a 64-bit
   sum (smull/smlal, the same sum mod 2^64 in any order), its low word >> 12
   (lsr | high << 20), + m[9 + j]; written to cs and to a->mCamSpacePos (as
   the copy after the call did). The three components side by side: the
   matrix by rows in four ldm (a cached word read in sequence is cheaper than
   one ldr each). */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
extern "C" asm void Coop_CamSp(const dActor_c *a, const Matrix4x3 *m, Vector3 *cs) {
    stmdb   sp!, {r0, r2, r4, r5, r6, r7, r8, r9, r10, r11, lr}
    add     r12, r0, #0x5c
    ldmia   r12, {r3, r4, r6}
    ldr     r5, [r0, #0xb4]
    mov     r3, r3, asr #3
    add     r4, r4, r5
    mov     r4, r4, asr #3
    mov     r6, r6, asr #3
    ldmia   r1!, {r0, r2, r5}
    smull   r7, r8, r3, r0
    smull   r9, r10, r3, r2
    smull   r11, r12, r3, r5
    ldmia   r1!, {r0, r2, r5}
    smlal   r7, r8, r4, r0
    smlal   r9, r10, r4, r2
    smlal   r11, r12, r4, r5
    ldmia   r1!, {r0, r2, r5}
    smlal   r7, r8, r6, r0
    smlal   r9, r10, r6, r2
    smlal   r11, r12, r6, r5
    ldmia   r1, {r0, r2, r5}
    mov     r7, r7, lsr #12
    orr     r7, r7, r8, lsl #20
    add     r7, r7, r0
    mov     r9, r9, lsr #12
    orr     r9, r9, r10, lsl #20
    add     r9, r9, r2
    mov     r11, r11, lsr #12
    orr     r11, r11, r12, lsl #20
    add     r11, r11, r5
    ldmia   sp!, {r0, r2}
    stmia   r2, {r7, r9, r11}
    add     r0, r0, #0x74
    stmia   r0, {r7, r9, r11}
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, pc}
}
#pragma section ITCM end
#ifndef COOP_O1_VERIFY
#define COOP_O1_VERIFY 0 /* 1: Coop_ViewRA, Coop_ClipC, Coop_ClosestA and the DTCM copies checked
                            against the C / retail they replace (lab: log 250 k*100000+bad, n) */
#endif
#if COOP_O1_VERIFY
static u32 sO1N[6], sO1Bad[6];
static void Coop_O1Tick(int k, int bad) {
    sO1N[k]++;
    if (bad)
        sO1Bad[k]++;
    if (sO1N[k] >= 4096) {
        Coop_Log(250, sNs.F, k * 100000 + (int)sO1Bad[k], (int)sO1N[k]);
        sO1N[k] = sO1Bad[k] = 0;
    }
}
static s32 Coop_ViewRC(const dActor_c *a, s32 *own, s32 stop) {
    s32 best = 0x7fffffff, ax = a->mPos.x >> 12, az = a->mPos.z >> 12;
    s32 m = 250 + (a->mClipRadius >> 9);
    const CoopHot::CoopCv *c = sCv; /* (one pointer: the per-field induction pointers spilled) */
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS; i++, c++) {
        s32 vx, vz, depth, side;
        if (i == 1)
            *own = best;
        if (!c->on)
            continue;
        vx = ax - c->px;
        vz = az - c->pz;
        if ((u32)(vx + 299) < 599u && (u32)(vz + 299) < 599u) { /* |vx|, |vz| < 300 */
            depth = COOP_CAM_D;
        } else {
            s32 sn = c->sn, cs = c->cs;
            vx = ax - c->cx;
            vz = az - c->cz;
            depth = -(vx * sn + vz * cs) >> 12;
            side = Coop_Abs((vx * cs - vz * sn) >> 12);
            if (depth < -m || side > depth + (depth >> 2) + m)
                continue;
            if (depth < 0)
                depth = 0;
        }
        if (depth > 0x3fffff)
            depth = 0x3fffff;
        if ((depth << 9) < best)
            best = depth << 9;
        if (best <= stop) { /* (nearer than both thresholds: no other camera changes the answer) */
            if (i == 0)
                *own = best;
            break;
        }
    }
    return best;
}
static s32 Coop_O1ViewV(const dActor_c *a, s32 *own, s32 stop) {
    s32 o1 = 0x5a5a5a5a, o2 = 0x5a5a5a5a;
    s32 r1 = Coop_ViewRC(a, &o1, stop);
    s32 r2 = Coop_ViewRA(a, &o2, stop, sCv);
    Coop_O1Tick(1, r1 != r2 || o1 != o2);
    *own = o2;
    return r2;
}
static int Coop_O1ClipV(const dClipper *c, Vector3 *v, s32 r, u8 *h) {
    u8 h1 = *h;
    int r1 = ((dClipper *)c)->ClipSphere(*v, r, &h1);
    int r2 = Coop_ClipC(c, v, r, h);
    Coop_O1Tick(0, r1 != r2 || h1 != *h);
    return r2;
}
static void Coop_O1CamV(const dActor_c *a, const Matrix4x3 *m, Vector3 *cs) {
    Vector3 sp, ref;
    sp.x = a->mPos.x >> 3;
    sp.y = (a->mPos.y + a->mClipOffsetY) >> 3;
    sp.z = a->mPos.z >> 3;
    MTX_MultVec43(&sp, m, &ref);
    Coop_CamSp(a, m, cs);
    Coop_O1Tick(3, cs->x != ref.x || cs->y != ref.y || cs->z != ref.z || a->mCamSpacePos.x != ref.x ||
                       a->mCamSpacePos.y != ref.y || a->mCamSpacePos.z != ref.z);
}
#define Coop_CamSp(a, m, cs) Coop_O1CamV(a, m, cs)
#undef Coop_ViewR
#define Coop_ViewR(a, own, stop) Coop_O1ViewV(a, own, stop)
#define Coop_ClipC(c, v, r, h) Coop_O1ClipV(c, v, r, h)
#endif
static void Coop_WhompPlayers(dActor_c *a);
/* The Chain Chomp's release (daWanwan_c state 3): retail locks
   ClosestPlayer() at the start (no-control kind 4) and frees ClosestPlayer()
   at step 8 (EndWatchEvent(4)). With two players these differ once the chomp
   is at the gate and the other stands nearer: step 8 never ends (the one
   it locked stays locked) or it takes the other out of its own no-control
   (its star dance). Only the chomp asks for kind 4: in state 3 its nearest
   player is the one it locked (BeforeBehavior cleared the cache just before). */
extern daPly_c::State St_NoControl; /* St_NoControl */
extern daPly_c *gClosestPlayerCache;             /* ClosestPlayer's answer, this actor */
#include "daWanwan_c.h"
#include "da1up_c.h"
static void Coop_ChompPin(dActor_c *a) {
    daWanwan_c *w = (daWanwan_c *)a;
    int i, n = Coop_NativeRunning() ? (sFour ? COOP_MAX_PLAYERS : 2) : 1; /* after a session: ours only */
    if (w->mState != 3)
        return;
    for (i = 0; i < n; i++) {
        daPly_c *p = gPlayers[i];
        if (p != 0 && (u32)p->mState == (u32)&St_NoControl && p->mNoCtrlKind == 4 &&
            (i == 0 || !sFour || Coop_NsMemOf(i) != 0)) {
            gClosestPlayerCache = p;
            return;
        }
    }
    /* nobody locked here (a truth healed it): step 8 has nobody to free, end it */
    if (w->mReleaseStep == 8 && w->mActionTimer == 0) {
        w->mReleaseStep = 9;
        w->mActionTimer = 60;
        Coop_Log(74, sNs.F, a->uniqueID & 0xffff, 0);
    }
}
/* ---- the castle grounds' Lakitu (issue #11) ----
   C_JUGEM variant 1 is each console's own (out of the fingerprint and the
   transfer: Coop_SpLvView, Coop_WxMakeOk): the locked main door's message
   sets "Lakitu, come" (flags2 0x10000) on the reader's console only
   (Coop_FlagsMask). Retail binds the rest to ClosestPlayer(): StateHidden
   freezes the nearest player once it is past the bridge, StateFlyToPlayer
   flies to whoever is nearest then and talks to it. With another player
   nearer, the door's reader got no message while Lakitu hovered talking to
   the other's copy (its box never opens on a copy), or the frozen reader
   stayed frozen for good when the other stepped onto the bridge as Lakitu
   came down. Here its nearest player is this console's own, always. */
#include "daC_Jugem_c.h"
static void Coop_JugemPre(dActor_c *a) {
    if (((daC_Jugem_c *)a)->mVariant == 1 && gPlayers[0] != 0)
        gClosestPlayerCache = gPlayers[0];
}
/* Actor IDs with a case of their own in Coop_NsCull: the cap 0x10d, Whomps
   0xa4/0xa5, the chomp 0xdb, MIP 0xbb, the star 0xb2, players 0xbf, the
   closet 0xb6, MIP's key 0xe5, the race NPCs 0xbc/0x103, the bosses
   (Coop_IsBoss), the door 0x161, the star gate 0x162, the door key 0x11a
   (Coop_WithOther), the talkers 0xb5/0xb7/0xb8/0xb9/0xbd (Coop_TkNpc), the
   cannon 0xcf (Coop_CnnPre), Lakitu 0xeb (Coop_JugemPre). Every other actor
   skips those tests at one lookup; their code is out of ITCM. */
static const u32 sNsOwn[12] = {0, 0, 0, 0, 0, 0xbbe40030u, 0x08168000u, 0x00000820u,
                               0x04802008u, 0, 0, 0x00000006u};
static void Coop_HotOwn(void) { /* (out of ITCM: once) */
    int i;
    for (i = 0; i < 12; i++)
        COOP_HOT.own[i] = sNsOwn[i];
    COOP_HOT.ownOk = 1;
}
static void Coop_NsPre(dActor_c *a);
static int Coop_NsOwnRun(dActor_c *a);
static void Coop_MipPre(dActor_c *a);
static u32 Coop_OtherCam(dActor_c *a);
static int Coop_OtherFar(dActor_c *a);
static s32 Coop_NearD(dActor_c *a);
static int Coop_NsOwnEnd(dActor_c *a, int boss);
static void Coop_FxHide(dActor_c *a, int boss);
#ifndef COOP_DTH4
#define COOP_DTH4 10 /* 3-4 players: the drawing's reach, in 16ths of retail's (16: retail's) */
#endif
#ifndef COOP_LTH4
#define COOP_LTH4 10 /* 3-4 players: the logic view's reach, in 16ths of retail's (16: retail's) */
#endif
/* The per-actor reads' values for the frame about to run (F + 1), taken
   once at the end of its step (Coop_NsStep), the same on every console:
   - reach: the logic's view (and the drawing's, never farther: nothing drawn
     stands still) in 16ths of retail's, from the session's player count
     (the plan's members, sNs.nm: not gPlayers[], a hidden puppet on some);
   - areas: IsAreaShowing of the eight areas (the drawing only: a door that
     shows a room during the frame is seen from the next one, as retail's
     actors ahead of it in the list see it);
   - pp[]: the session's players' positions (Coop_CoinMag's near test). */
static void Coop_HotFrame(s32 F) {
    int i, n = 0;
#if COOP_LOG
    COOP_HOT.ab = (u8)(gCoopPerfAB >> 12);
#endif
#if COOP_OPT_REACH
    if (COOP_AB_OFF(0x1000))
        COOP_HOT.reach = (u8)(sFour && sNs.nm >= 2 ? COOP_LTH4 : 16); /* (v1.3's) */
    else
        COOP_HOT.reach = (u8)(sNs.nm >= 2 ? COOP_REACH4 : sNs.nm == 1 ? COOP_REACH2 : 16);
#endif
#if COOP_OPT_AREA_SNAP
    {
        u32 m = 0;
        for (i = 0; i < 8; i++)
            if (IsAreaShowing(i))
                m |= 1u << i;
        COOP_HOT.areas = (u8)m;
    }
#endif
#if COOP_OPT_COIN_SNAP
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        const daPly_c *p = Coop_SesPly(i);
        if (p != 0) {
            COOP_HOT.pp[n][0] = p->mPos.x;
            COOP_HOT.pp[n][1] = p->mPos.y;
            COOP_HOT.pp[n][2] = p->mPos.z;
            n++;
        }
    }
    COOP_HOT.ppN = (u8)n;
#endif
    (void)n;
    (void)i;
    COOP_HOT.hotF = F + 1;
}
/* An actor with a death id (or a spawned school fish: each console's own,
   out of the fingerprint (Coop_SpOwnView)) draws from a stream of its own
   during its update, seeded by its id and the frame, off the shared one
   (put back by COOP_RNG_BACK at the next actor). */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
static void Coop_NsRng(const dActor_c *a) {
    u32 h = (u32)COOP_HOT.F * 0x9e3779b1u ^ (a->mDeathTableID >= 0 ? (u32)(u16)a->mDeathTableID : a->uniqueID) * 0x85ebca6bu ^ a->actorID;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    sRngKeep = gActorRng;
    sRngOwn = 1;
    gActorRng = (s32)(h ^ h >> 16);
}
#pragma section ITCM end
#if COOP_FIX_WATERH
extern "C" void Coop_WhIn(dActor_c *a); /* (each player's water height, below) */
#endif
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
extern "C" int Coop_NsCull(dActor_c *a) {
    u32 cam = 0, logic = 0, id = a->actorID;
    s32 thresh, lth, far, d, me = 0x7fffffff;
    int own, boss = 0;
#if COOP_OPT_REACH
    int reach;
#endif
#if COOP_OPT_RNG_LATE
    int rk;
#endif
    gClosestPlayerCache = 0; /* (BeforeBehavior's: ClosestPlayer's answer, fresh) */
    if (!COOP_HOT.ownOk)
        Coop_HotOwn();
    own = id < 0x180 && (COOP_HOT.own[id >> 5] >> (id & 31) & 1);
#if COOP_PERF
    sAcT0 = OS_GetTickLo();
    sAcCur = a;
#endif
    Coop_AnsRestore();
    COOP_RNG_BACK();
    if (sStarPup != 0 && a->uniqueID == sStarPup)
        return Coop_StarPup((daStar_c *)a);
    if (own)
        Coop_NsPre(a); /* the cap, Whomps, the chomp */
#if COOP_FIX_WATERH
    if (id == 0xbf || id == 0x14c) /* a player, the camera: its own water height (Coop_WhIn) */
        Coop_WhIn(a);
#endif
    if (!Coop_NativeRunning())
        return 0;
#if COOP_OPT_RNG_LATE
    /* (its own seed only once it runs: an actor the logic's view stops
       below draws nothing; one of ours, or a cap to fix, takes it here) */
    rk = (a->mDeathTableID >= 0 && id != 0xbf) || (id == 0x158 && a->mDeathTableID < 0);
    if (rk && (own || sCapFix != 0 || COOP_AB_OFF(0x10000))) {
        Coop_NsRng(a);
        rk = 0;
    }
#else
    if ((a->mDeathTableID >= 0 && a->actorID != 0xbf) || (a->actorID == 0x158 && a->mDeathTableID < 0))
        Coop_NsRng(a);
#endif
    if (sCapFix != 0)
        Coop_CapFix(a);
    sNsCur = a;
    if (own && Coop_NsOwnRun(a))
        return 2;
    thresh = lth = a->mClipDistance; /* (the logic's: the same on both consoles) */
    far = a->mFarDistance;
#if COOP_OPT_REACH
    if (own)
        boss = Coop_IsBoss(id); /* (a boss keeps retail's reach, as players: its fight never stops) */
    reach = (u32)COOP_HOT.reach - 1 < 15u && id != 0xbf && !boss; /* (0 before the first step, 16: retail's) */
    if (reach) { /* the session's reach (Coop_HotFrame): the logic's view nearer, players' kept */
        u32 k = COOP_HOT.reach;
        lth = (lth >> 4) * (s32)k; /* (no overflow: a clip distance is fx32 >> 3) */
        far = (far >> 4) * (s32)k;
    }
#elif COOP_LTH4 < 16
    if (sFour && sNs.nm >= 2 && id != 0xbf) { /* 3-4 players in the session (the plan's members, the same on
                                                 every member: not gPlayers[2], a hidden puppet on some): the logic's view nearer (COOP_LTH4/16) */
        lth = lth * COOP_LTH4 >> 4;
        far = far * COOP_LTH4 >> 4;
    }
#endif

    if (gInCannonView)
        thresh <<= 1; /* this console's cannon view: its camera only */
#if COOP_OPT_REACH
    else if (reach) /* drawn no farther than the logic runs */
        thresh = (thresh >> 4) * (s32)COOP_HOT.reach;
#elif COOP_DTH4 < 16
    else if (sFour && sNs.nm >= 2 && id != 0xbf) /* 3-4 players: drawn nearer (COOP_DTH4/16 of retail's reach) */
        thresh = thresh * COOP_DTH4 >> 4;
#endif
    /* the camera's view (drawing only); the other player is drawn in any room
       (retail hides whatever stands in a room not shown: one room, ours) */
#if COOP_OPT_AREA_SNAP
    /* (the frame's start flags, Coop_HotFrame: no call to main RAM per actor) */
#define Coop_AreaShown(i)                                                                                    \
    ((u32)(i) < 8u && COOP_HOT.hotF == COOP_HOT.F && !COOP_AB_OFF(0x8000) ? (COOP_HOT.areas >> (i)) & 1    \
                                                                           : IsAreaShowing(i))
#else
#define Coop_AreaShown(i) IsAreaShowing(i)
#endif
    if (a->mAreaId >= 0 && !Coop_AreaShown(a->mAreaId) && !(own && Coop_WithOther(a))) {
        cam = 0x38;
        a->mCamSpacePos.x = a->mCamSpacePos.y = a->mCamSpacePos.z = 0x7fffffff;
    } else {
        Vector3 cs;
        if (a->mClipRadius != 0) {
            Coop_CamSp(a, &gViewMtx, &cs); /* (MTX_MultVec43 of the 1/8 position, into cs and mCamSpacePos) */
        } else {
            cs = a->mCamSpacePos;
        }
        if (a->mFlags & 0x10003) {
            int r = Coop_ClipC(&gClipper, &cs, a->mClipRadius, &a->mClipResult);
            if (r > thresh)
                cam = 0x18;
            else if (r > a->mFarDistance)
                cam = 0x10;
            if (id == 0xbf && a != (dActor_c *)gPlayers[0] && Coop_OtherFar(a))
                cam = 0x38; /* (players take this branch: the far rule here too) */
        } else if (id == 0xbf && a != (dActor_c *)gPlayers[0]) {
            cam = Coop_OtherCam(a);
        }
    }
    CamBits(a) = (u8)(cam >> 3);
    /* the logic's view: retail's, from both players' virtual cameras; players
       and bosses from the nearest player, as before */
#if !COOP_OPT_REACH
    if (own)
        boss = Coop_IsBoss(id);
#endif
    if (a->mFlags & 0x10003) {
        d = (id != 0xbf && !boss) ? Coop_ViewR(a, &me, far < lth ? far : lth) : Coop_NearD(a);
        if (d > lth)
            logic = 0x18;
        else if (d > far)
            logic = 0x10;
        if (COOP_HOT.pre)
            logic = a->mFlags & 0x38; /* (Coop_ViewFrame) */
    }
    a->mFlags = (a->mFlags & ~0x38u) | logic;
    if (logic == 0x18 && (a->mFlags & 0x10000))
        return 2;
    /* retail's other gate, which BeforeBehavior skips under native sync (as
       in VS): off screen with the profile's 0x01, no update. From the
       players' view above it is the same on every console. */
    if ((a->mFlags & 9) == 9)
        return 2;
#if COOP_OPT_RNG_LATE
    if (rk)
        Coop_NsRng(a);
#endif
    /* an update for the other player alone: a room not shown here, or out of
       this camera and either retail would not run it here (0x10000 / 0x01)
       or our player's view does not hold it. Its new particles go
       (drawing only, Coop_FxHide). */
    if (cam == 0x38 || ((cam & 8) && ((a->mFlags & 0x10001) || me > lth)))
        Coop_FxHide(a, boss);
    if (own && Coop_NsOwnEnd(a, boss) == 2) /* the bosses' view, the door */
        return 2;
    /* BeforeBehavior's tail (retail's gate under native sync: the pause runs
       on, the exit screens stop it), here: 3 = run */
    if (((gLevelClearScreenActive | gVsExitScreenActive) & 0xff) != 0)
        return 2;
    a->mPrevPos = a->mPos;
    return 3;
}
#pragma section ITCM end
/* ---- the key rabbit and its key in a session (issues #3, #4, log 254) ----
   Retail binds both to ClosestPlayer(), right with one player only: the
   rabbit a Yoshi swallows talks to (and freezes, mStateFlags 0x800) its
   nearest player, not the eater (d_a_mip.cpp Behavior, mTalkingPlayer); its
   key flies to the nearest player 10 frames after the spit (StateLoose) and
   unfreezes only that one (FinishConversation). With another player closer,
   that one took the key and the catcher stayed frozen for good (#3); and a
   rabbit swallowed again after its key was taken froze its eater while the
   second key flew to the first player (#4). Here, the same on every console
   (lockstep state only): the eater talks, the key goes to the rabbit's
   talker (the catcher), and a catcher still frozen once the rabbit is free
   and no key of it is left is let go. (out of ITCM) */
#include "daMip_c.h"
#include "daObj_Mip_Key_c.h"
extern MipKeyState sMipKeyLooseState; /* the key loose (StateLoose) */
extern "C" char sReleasedState[]; /* the rabbit released (its MipStatePair) */
static daPly_c *sMipCatcher;
static u32 sMipUid;
static int Coop_MipIsPlayer(daPly_c *p) {
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS; i++)
        if (p != 0 && gPlayers[i] == p)
            return 1;
    return 0;
}
/* ---- each player's water height (issue #22) ----
   gWaterHeight is the water surface a player's probe found last (the probe
   from 300 above it: deeper, it finds none and keeps the old one), and what
   St_Swim and the other water states compare the player to. Alone, the
   player's own. Here every player's probe wrote it and every player read
   it: in Jolly Roger Bay the cave's water (its own surface at -2947) found
   by one player put every player swimming in the bay above -2847 "out of
   the water" (IsWaterBelowSurface: St_Fall), and a player deep under the
   surface never finds the sea again (its probe ends below it): it walked on
   the sea floor for good. And on the first frame on one console only: the
   players update in another order on each console (ours first), a COOP 20.
   Here each player (by slot) has its own, put in place for its update
   (Coop_NsCull: BeforeBehavior; Coop_AfterBehavior: taken back, always
   called); a value written by anything else (the water level of Wet-Dry
   World, a star in the water, a level's load) goes to every player, as it
   went to the only one. Between the players' updates the level's objects
   read the session's lowest aid player's (the same on every console); the
   camera (its water line) reads our player's. */
static s32 sWhPly[COOP_MAX_PLAYERS]; /* each slot's */
static s32 sWhWorld;                 /* the value left between the players' updates */
static u8 sWhOk, sWhSave;
static void *sWhCur;                 /* the actor whose update has its value in place */
extern int gWaterHeight;
static int Coop_WhLowSlot(void) { /* the slot of the session's lowest aid (0: ours, or no session) */
    int k, best = Coop_GetLocalAid(), bs = 0;
    if (!Coop_NativeRunning())
        return 0;
    for (k = 0; k < sNs.nm; k++)
        if (sNs.m[k].aid < best && sNs.m[k].slot < COOP_MAX_PLAYERS && gPlayers[sNs.m[k].slot] != 0)
            best = sNs.m[k].aid, bs = sNs.m[k].slot;
    return bs;
}
extern "C" void Coop_WhOut(void) {
    if (sWhSave)
        sWhPly[((daPly_c *)sWhCur)->mPlayerNo & 3] = gWaterHeight;
    if (sWhSave && (((daPly_c *)sWhCur)->mPlayerNo & 3) == Coop_WhLowSlot())
        sWhWorld = gWaterHeight;
    gWaterHeight = sWhWorld;
    sWhCur = 0;
}
extern "C" void Coop_WhIn(dActor_c *a) {
    int k;
    if (sWhCur != 0)
        Coop_WhOut(); /* (an update with no end call: never, but kept whole) */
    if (!sWhOk || gWaterHeight != sWhWorld) { /* written by another: everyone's, as alone */
        for (k = 0; k < COOP_MAX_PLAYERS; k++)
            sWhPly[k] = gWaterHeight;
        sWhWorld = gWaterHeight;
        sWhOk = 1;
    }
    sWhSave = a->actorID == 0xbf;
    gWaterHeight = sWhPly[sWhSave ? ((daPly_c *)a)->mPlayerNo & 3 : 0];
    sWhCur = a;
}

/* ---- a player left in a Yoshi's mouth (issue #7, log 256) ----
   St_InYoshiMouth step 0 waits for its eater's swallow (HideInYoshiMouth at
   St_YoshiPower frame 0xa) with no timeout; step 1 already spits it out when
   the eater's mouth holds something else. In a session each console decides
   a lick on its own: a Yoshi copy licking our player here while its owner
   missed is set back by the owner's truth (its St_YoshiPower cleanup empties
   the mouth, no spit), and the player stayed in the mouth for good: frozen,
   no collision, only the level's exit worked. Here (steps 0 and 1): an eater
   whose mouth does not hold it spits it out, as step 1 does. */
extern daPly_c::State St_InYoshiMouth; /* St_InYoshiMouth */
static void Coop_MouthFree(daPly_c *p) {
    daPly_c *e;
    if ((u32)p->mState != (u32)&St_InYoshiMouth || p->mStateStep > 1)
        return;
    e = p->mEatingPlayer;
    if (e != 0 && e->mObjInMouth == (dActor_c *)p)
        return;
    Coop_Log(256, sNs.F, p->mPlayerNo, e != 0 ? 1 : 0);
    p->mFlags &= ~0x20000u;
    if (e != 0 && p->BeSpitOut())
        return;
    p->mEatingPlayer = 0;
    p->ChangeState(St_Walk); /* (St_Walk: its cleanup gives the collision back) */
}
static void Coop_MipPre(dActor_c *a) {
    if (a->actorID == 0xbf) {
        Coop_MouthFree((daPly_c *)a);
        return;
    }
    if (a->actorID == 187) { /* MIP: out when the records say, not this console's talk */
        daMip_c *m = (daMip_c *)a;
        sNs.keyKeep = gSaveBlock.file.flags2;
        COOP_HOT.keySet = 1;
        gSaveBlock.file.flags2 = (gSaveBlock.file.flags2 & ~0x20000u) | (sNs.keyOn ? 0x20000u : 0);
        if ((a->mFlags & 0x40000) && m->mTalkState == 0 && Coop_MipIsPlayer(a->mEatingPlayer) &&
            m->mTalkingPlayer != a->mEatingPlayer) {
            m->mTalkingPlayer = a->mEatingPlayer; /* in a Yoshi's mouth: the eater talks */
            Coop_Log(254, sNs.F, 1, (int)(a->uniqueID & 0xffffff));
        }
        if (m->mTalkingPlayer != 0) {
            sMipCatcher = m->mTalkingPlayer;
            sMipUid = a->uniqueID;
        } else if (sMipCatcher != 0 && sMipUid == a->uniqueID && (u32)m->mState == (u32)sReleasedState &&
                   !(a->mFlags & 0x40000)) {
            dActor_c *k = 0;
            while ((k = dActor_c::FindWithActorID(229, k)) != 0)
                if (((daObj_Mip_Key_c *)k)->mMipUniqueId == (s32)sMipUid)
                    break;
            if (k == 0) { /* free, no key of it left: its catcher's freeze ends (FinishConversation's) */
                if (Coop_MipIsPlayer(sMipCatcher) && (sMipCatcher->mStateFlags & 0x800) &&
                    sMipCatcher->GetTalkState() == -1) {
                    sMipCatcher->mStateFlags &= ~0x800;
                    Coop_Log(254, sNs.F, 3, (int)(a->uniqueID & 0xffffff));
                }
                sMipCatcher = 0;
            }
        }
        return;
    }
    { /* OBJ_MIP_KEY loose: to the rabbit's catcher (StateLoose reads ClosestPlayer) */
        daObj_Mip_Key_c *k = (daObj_Mip_Key_c *)a;
        if (k->mState == &sMipKeyLooseState && sMipCatcher != 0 && k->mMipUniqueId == (s32)sMipUid &&
            Coop_MipIsPlayer(sMipCatcher)) {
            gClosestPlayerCache = sMipCatcher;
            if (k->mStateTimer == 1)
                Coop_Log(254, sNs.F, 2, (int)(a->uniqueID & 0xffffff));
        }
    }
}
/* Coop_NsCull's cases for its own actor IDs (sNsOwn), in its order. */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static void Coop_NsPre(dActor_c *a) {
    if (a->actorID == 0x10d) /* OBJ_MARIO_CAP: who may take it (Coop_CapGate) */
        Coop_CapGate(a);
    if (a->actorID == 0xa4 || a->actorID == 0xa5) /* BATAN, BATANKING */
        Coop_WhompPlayers(a);
    if (a->actorID == 0xdb && (gPlayers[1] != 0 || sFour)) /* WANWAN: frees the one it locked */
        Coop_ChompPin(a);
    if (a->actorID == 0xcf) /* CANNON: solid while taken, stowed after a shot (coop_cannon.cpp) */
        Coop_CnnPre(a);
    if (a->actorID == 0xeb) /* C_JUGEM: the castle grounds' Lakitu, ours only (issue #11) */
        Coop_JugemPre(a);
#if COOP_DEBUG_LEVEL >= 0
    if (a == (dActor_c *)gPlayers[0]) /* DEBUG: to Whomp's Fortress (coop_cannon.cpp) */
        Coop_CnnDebugWarp();
#endif
}
#pragma section ITCM end
/* 1: no update */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int Coop_NsOwnRun(dActor_c *a) {
    daPly_c *q1 = gPlayers[1];
    if (q1 == 0)
        q1 = gPlayers[2] != 0 ? gPlayers[2] : gPlayers[3]; /* (any other player: the talks find which) */
    if (a->actorID == 187 || a->actorID == 229 || a->actorID == 0xbf) /* MIP (the key rabbit), OBJ_MIP_KEY, players (Coop_MipPre) */
        Coop_MipPre(a);
    if (a->actorID == 0xb2 && Coop_StarOther((daStar_c *)a)) /* ACTOR_STAR */
        return 1;
    if (a == (dActor_c *)(void *)gPlayers[0])
        Coop_LockPly(); /* a lock here: ours reads the neutral record, as on the other console */
    /* A player whose console is in its pause menu stands still, on every
       console at the same frame (the flag rides in the lockstep input);
       the world and the other player go on (BeforeBehavior ignores the
       pause under native sync). */
    if (a->actorID == 0xbf && ((daPly_c *)a)->mPlayerNo < COOP_MAX_PLAYERS && sNs.slotPaused[((daPly_c *)a)->mPlayerNo]) {
        daPly_c *pl = (daPly_c *)a;
        pl->mdCcAcPos_c.Clear();     /* untouchable while paused, and no hit kept for later */
        pl->mAttackClsn.Clear();
        pl->UpdatePlayerMatrices();   /* its model and shadow still placed for the drawing */
        return 1;
    }
    /* the other's message: its outcome on its console (Coop_OtherTalk acts
       on the other player, the closet and MIP's key only) */
    if (q1 != 0 && (Coop_OtherSlot(a) || a->actorID == 182 || a->actorID == 229) && Coop_OtherTalk(a))
        return 1;
    if (q1 != 0 && (a->actorID == 188 || a->actorID == 259))
        Coop_OtherAnswer(a); /* a race NPC reads the other's answer */
    if (a->actorID >= 181 && a->actorID <= 189 && Coop_TkNpc(a))
        Coop_TkLater(); /* an NPC's talk with the other player (coop_talk.cpp): undone after its update */
    return 0;
}
#pragma section ITCM end
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int Coop_NsOwnEnd(dActor_c *a, int boss) {
    if (boss)
        Coop_BossView(a);
    if (a->actorID == 353) /* DOOR: whichever player reaches it (Coop_DoorStep) */
        return Coop_DoorStep(a);
    if (a->actorID == 354) /* STAR_GATE: the same (coop_door.cpp) */
        return Coop_GateStep(a);
    return 1;
}
#pragma section ITCM end
/* players and bosses: the logic's distance from the nearest player (with
   COOP_OPT_NEARD_SQ out of ITCM: a few calls a frame, one root each) */
#include "cstd.h"
#if !COOP_OPT_NEARD_SQ
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
#endif
static s32 Coop_NearD(dActor_c *a) {
    s32 d = 0x7fffffff;
    int i;
#if COOP_OPT_NEARD_SQ
    /* Vec3_Dist is cstd::sqrt of the square (the same s32 differences, the
       same 64-bit sum: Coop_Sq), a rounding root that never goes down as the
       square goes up: the least root is the least square's. One root. */
    if (!COOP_AB_OFF(0x2000)) {
        u64 best = ~0ull; /* (no square reaches it: each is under 2^60) */
        for (i = 0; i < COOP_MAX_PLAYERS; i++) {
            daPly_c *p = Coop_SesPly(i);
            if (p != 0) {
                s32 dx = a->mPos.x - p->mPos.x, dy = a->mPos.y - p->mPos.y, dz = a->mPos.z - p->mPos.z;
                u64 q = (u64)((s64)dx * dx + (s64)dy * dy + (s64)dz * dz);
                if (q < best)
                    best = q;
            }
        }
        return best != ~0ull ? cstd::sqrt(best) >> 3 : d;
    }
#endif
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = Coop_SesPly(i);
        if (p != 0) {
            s32 e = Vec3_Dist(&a->mPos, &p->mPos) >> 3;
            if (e < d)
                d = e;
        }
    }
    return d;
}
#if !COOP_OPT_NEARD_SQ
#pragma section ITCM end
#endif
/* The other player beyond COOP_FAR_ON units (fx32 >> 12; Mario is 150 tall)
   from ours is not drawn on this console (0x38, CamBits 7): its model, its
   shadow, what it holds (Coop_FarHeld), its new particles. Its logic runs
   as before (Render only draws: player Behavior places bones, matrices and
   the shadow) and the minimap still shows it. Back under COOP_FAR_OFF (no
   flicker at the edge). Not in this console's cannon view (it looks far).
   (perf build: log 78 F far dist at each change) */
#define COOP_FAR_ON 6000
#define COOP_FAR_OFF 5500
static int Coop_OtherFar(dActor_c *a) {
    daPly_c *me = gPlayers[0];
    s32 lim = (CamBits(a) & 4) ? COOP_FAR_OFF : COOP_FAR_ON;
    if (me != 0 && !gInCannonView && Vec3_Dist(&a->mPos, &me->mPos) > (lim << 12)) {
#if COOP_PERF
        if (!(CamBits(a) & 4))
            Coop_Log(78, sNs.F, 1, Vec3_Dist(&a->mPos, &me->mPos) >> 12);
#endif
        return 1;
    }
#if COOP_PERF
    if (CamBits(a) & 4)
        Coop_Log(78, sNs.F, 0, me != 0 ? Vec3_Dist(&a->mPos, &me->mPos) >> 12 : -1);
#endif
    return 0;
}
static u32 Coop_OtherCam(dActor_c *a) {
    Vector3 sp, vp;
    if (Coop_OtherFar(a))
        return 0x38;
    /* retail never clips a player (it is the camera's), this one may well
       be out of view (drawing only) */
    sp.x = a->mPos.x >> 3;
    sp.y = (a->mPos.y + 0x60000) >> 3;
    sp.z = a->mPos.z >> 3;
    MTX_MultVec43(&sp, &gViewMtx, &vp);
    if (gClipper.ClipSphere(vp, 0x40000, 0) == 0x7fffffff)
        return 0x18;
    return 0;
}

static void Coop_EggColour(dActor_c *a);
static int Coop_FarHeld(dActor_c *a);
#if COOP_PERF
static u16 sFxN, sShOff; /* updates with their particles held, shadows left out (log 79) */
#endif
/* the first draw of the frame: the logic is done (once a frame: out of ITCM) */
static void Coop_FirstDraw(void) {
    COOP_RNG_BACK();
    COOP_HOT.rngF = sNs.rngF = sNs.F;
    sNs.rngA = gActorRng;
    sNs.rngB = gMinigameRng;
    /* the other Yoshi's Behavior wrote its own egg there too (after ours on the host) */
    gCarriedYoshiEggParams = Coop_EggOf(gPlayers[0]);
    {
        int k;
        COOP_HOT.farAny = 0;
        COOP_HOT.farN = 0;
        for (k = 1; k < COOP_MAX_PLAYERS; k++) {
            daPly_c *q = gPlayers[k];
            if (q != 0 && (CamBits((dActor_c *)q) & 4)) {
                dActor_c **f = &COOP_HOT.farP[3 * COOP_HOT.farN++];
                COOP_HOT.farAny = 1;
                f[0] = (dActor_c *)(void *)q;
                f[1] = (dActor_c *)(void *)q->mRidingShell;
                f[2] = q->mHeldObj;
            }
        }
    }
#if COOP_PERF
    if ((sNs.F & 255) == 0) {
        Coop_Log(79, sNs.F, sFxN, sShOff);
        sFxN = sShOff = 0;
    }
#endif
}
/* Coop_FarHeld from the far players Coop_FirstDraw kept (DTCM: the players'
   own lines are out of the data cache by then, every actor drawn read them);
   the frame's drawing alone (the updates are done: what they hold is set) */
#include "daYegg_c.h"
#ifndef COOP_FH_VERIFY
#define COOP_FH_VERIFY 0 /* 1: compared with Coop_FarHeld (log 243, lab) */
#endif
#if COOP_FH_VERIFY
static u16 sFhBad, sFhN;
#endif
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
static int Coop_FarHeldC(dActor_c *a) {
    dActor_c *const *f = COOP_HOT.farP;
    int k, r = 0;
    u32 id = a->actorID;
    for (k = COOP_HOT.farN; k > 0; k--, f += 3)
        if (a == f[0] || a == f[1] ||
            (id == 9 ? ((daYegg_c *)a)->mPlayer == (daPly_c *)(void *)f[0] : a == f[2] && (id == 0xce || id == 0x100))) {
            r = 1;
            break;
        }
#if COOP_FH_VERIFY
    sFhN++;
    if (r != Coop_FarHeld(a))
        sFhBad++;
    if (sFhN >= 4096) {
        Coop_Log(243, sNs.F, sFhBad, sFhN);
        sFhN = sFhBad = 0;
    }
#endif
    return r;
}
extern "C" u32 Coop_NsRenderFlags(dActor_c *a) {
#if COOP_PERF
    sAcR0 = OS_GetTickLo();
    sAcRCur = a;
#endif
    Coop_AnsRestore();
    if (a->actorID == 9) /* a Yoshi egg: the red Yoshi's are red */
        Coop_EggColour(a);
    if (!Coop_NativeRunning())
        return a->mFlags;
    if (COOP_HOT.rngF != COOP_HOT.F) /* (sNs.rngF != sNs.F, from the DTCM) */
        Coop_FirstDraw();
    /* a few move themselves (or their collision) in Render: drawn on every
       console alike, whatever this camera sees (King Bob-omb and Chuckya
       carrying, a sign held; the Hazy basket, an ice block shot, the key;
       the Fly Guy, whose fireball leaves from its mouth's bone, set in Render;
       Dorrie, whose back and head (platforms, cap) are her bones') */
    switch (a->actorID) {
    case 189: case 190: case 184:
        if (!(a->mFlags & 0x4000))
            break;
    case 103: case 93: case 229: case 236: case 168:
        return 0;
    }
    /* what the far other player holds, carries or rides goes with it
       (farAny: some other player is far, Coop_FarHeld's own first test).
       BeforeRender reads 0x20, and 0x08 with the profile's 0x02: only
       CamBits 3 (0x18) needs mFlags, the rest is the bits alone. */
    if (COOP_HOT.farAny && Coop_FarHeldC(a))
        return 0x38u;
    {
        u32 cb = CamBits(a);
        if ((cb & 5) != 1)
            return cb << 3;
        return (a->mFlags & ~0x38u) | (cb << 3);
    }
}
#pragma section ITCM end

/* The other player as a puppet (daPly_c::Behavior, any slot but 0): it shows
   its owner's state as sent every frame, position, angle, animation and its
   frame, and never runs its own logic, so a sign it reads, a dialog or a
   pause stay on its owner's console. Under native sync the world still runs
   in lockstep around it. Returns 1 when the update was handled. */
extern "C" unsigned char gGameMode;
void Coop_PlyApplyFx(daPly_c *p);
int Coop_PuppetBehavior(daPly_c *p) {
    s16 ry;
    u16 aid, afr;
    s8 localArea;
    dExtAnm2Model_c *body;
    CoopNsMem *pm = Coop_NsMemOf(p->mPlayerNo); /* its console in the session (0: none) */
    if (!Coop_IsActive() || gGameMode == 1 || (Coop_NativeRunning() && sNs.F > COOP_LS_MEET && pm != 0 && pm->stDiff < 2))
        return 0; /* in a session: the other player runs its real code (VS), from
                     its spawn frame (a hidden one from before stays hidden till then) */
    if (Coop_NativeRunning() && sNs.F > COOP_LS_MEET && pm != 0) {
        /* held (Coop_NsFix): a state our run cannot take (a ledge, a pole,
           a door, met mid-action): no logic of its own till the states meet
           again, where NsFix put it, the owner's animation at its frame
           (its own state's animation showed: a ledge grab stood) */
        /* (the frame this update runs is sNs.F - 1: the owner's pose after it,
           else the newest one carried on; its head and spine as that
           animation has them, coop_head.cpp) */
        s32 run = sNs.F - 1;
        const CoopLsOwn *t = &pm->rxr[run & 15];
        Vector3 off;
        if (t->f != (s16)run)
            t = &pm->rx;
        Coop_HeadHeld(p, t->st, t->anim, t->afr, (s16)((s16)run - t->f));
        if (Coop_NsTalkSt(t->st) && pm->rxv[t->f & 15].f == t->f && (pm->rxv[t->f & 15].tm & 0x4000)) {
            /* its look up (or down) at the one it talks to, as its owner has it */
            p->mHeadRot[0] = (s16)((s8)(u8)pm->rxv[t->f & 15].tm << 8);
            p->mHeadRot[1] = p->mHeadRot[2] = 0;
            p->mHeadRotMode = 3;
        }
        if (pm->rxv[t->f & 15].f == t->f)
            Coop_NsOnce(p, pm->rxv[t->f & 15].tm); /* (what its state's code will find on its way back) */
        /* (no Coop_PlyApplyFx: a session sends no CoopFx, the one here is from
           before it: its cap, power-ups, eggs, cylinders) Its body still meets
           the world as its owner's does there (a Goomba into a sleeper),
           where Behavior puts it (below a ledge, above a pole's top), and no
           hit kept for its state's code when it runs again */
        off.x = off.y = off.z = 0;
        if (t->st == (u32)&St_LedgeHang)
            off.y = p->mIsMega ? -0x12c000 : -0x64000;
        else if (t->st == (u32)&St_Headstand)
            off.y = 0x64000;
        p->mdCcAcPos_c.SetPosRelativeToActor(off);
        p->mdCcAcPos_c.Clear();
        p->mAttackClsn.Clear();
        if (p->mIsBodyClsnEnabled)
            p->mdCcAcPos_c.Update();
        p->PrepareDraw(); /* its model, shadow, and what it carries in its hands */
        return 1;
    }
    if (Coop_Native()) { /* no session: no puppet either, the other is not here */
        p->mPos.y = -0x20000000;
        p->mFlags |= 0x38;
        p->mdCcAcPos_c.Clear();
        Coop_EggsDrop(p); /* nor its eggs (its owner keeps them: they come back at the next meeting) */
        return 1;
    }
    if (p->mOpacity == 0)
        p->mOpacity = 0x1f; /* spawned by the session, never faded in */
    localArea = gPlayers[0] ? gPlayers[0]->mAreaId : p->mAreaId;
    if (Coop_NativeRunning() && pm != 0 && Coop_Uf(pm->rx.f) >= 0) {   /* the lockstep's own copy, by frame */
        p->mPos.x = pm->rx.x; p->mPos.y = pm->rx.y; p->mPos.z = pm->rx.z;
        ry = pm->rx.ry; aid = pm->rx.anim; afr = pm->rx.afr;
    } else if (!Coop_ReadPuppetState(p->mPlayerNo, (u8)gCurrentSublevel, localArea, &p->mPos.x, &ry, &aid, &afr)) {
        p->mPos.y = -0x20000000;
        return 1;
    }
    p->mAngle.y = ry;
    p->mPrevAngle.y = ry;
    /* No area: an actor whose area is hidden skips its update, so a puppet
       tagged with the room it was in froze there after a door. */
    p->mAreaId = -1;
    p->mFlags &= ~0x38;
    if ((u32)(aid << 2) != p->mCharFileBase && aid < 0x100)
        p->SetAnim(aid, 0, 0x1000, 0);
    body = p->mModels.mBodyModels[p->GetBodyModelID(p->param1 & 0xff, 0)];
    body->currFrame = (fx32)((u32)afr << 8);
    Coop_PlyApplyFx(p);
    p->PrepareDraw();
    return 1;
}

/* Talking (St_Talk) under native sync. The message box is this console's
   own: it opens only for its own player, and the camera follows only it.
   When the box closes the talker goes on, but at the same frame everywhere:
   each console counts its closed boxes into its lockstep input, and a
   talker waits for its own slot's count to change. */
int Coop_TalkLocal(daPly_c *p) {
    return !Coop_NativeRunning() || p->mPlayerNo == 0;
}
extern "C" u8 Coop_TkBase(daPly_c *p, u8 now); /* (a talk begun late here: its owner's count, coop_talk.cpp) */
void Coop_TalkOpened(daPly_c *p) {
    if (p->mPlayerNo < COOP_MAX_PLAYERS)
        sNs.talkBase[p->mPlayerNo] = Coop_TkBase(p, sNs.msgNow[p->mPlayerNo]);
}
/* coop_talk.cpp: a scene step its talker's console ended (the Buddy's camera
   pans) goes out as a closed box, and each console reads a slot's count */
extern "C" void Coop_TkBump(void) { sNs.msgSeq++; }
extern "C" int Coop_TkMsgNow(int slot) { return sNs.msgNow[slot & (COOP_MAX_PLAYERS - 1)]; }
extern "C" void Coop_TkSetBase(int slot, u8 b) { sNs.talkBase[slot & (COOP_MAX_PLAYERS - 1)] = b; }
int Coop_TalkWaiting(daPly_c *p) {
    if (!Coop_NativeRunning() || p->mPlayerNo >= COOP_MAX_PLAYERS)
        return gMsgBoxOpen != 0;
    return sNs.msgNow[p->mPlayerNo] == sNs.talkBase[p->mPlayerNo];
}
/* Whose buttons start a talk: under native sync the talker's own record
   (a sign runs its update outside the players', with slot 0 = this console). */
int Coop_InputSlot(daPly_c *p, int active) {
    return Coop_NativeRunning() ? p->mPlayerNo : active;
}

/* The owl: its message and the camera's carry follow only its own player;
   a camera's transition never times a player in a session. */
#include "dCamera_c.h"
extern dCamera_c *gCamera;
#include "Message.h"
int Coop_CamWait(void) {
    return !Coop_NativeRunning() && (gCamera->mFlags & 0x8000) != 0;
}
/* The ground pound's camera shake (St_GroundPound_Main): retail shakes only
   when the pound lands within `strength` of the camera. In a session the
   other player's pound also shakes ours, as strongly as our own pound would
   (measured from our player, which our camera follows). Render-only. */
void Coop_PoundShake(dCamera_c *cam, const Vector3 *point, int strength) {
    cam->ShakeFromPoint(point, strength);
    if (Coop_NativeRunning() && gPlayers[0] != 0 && point != &gPlayers[0]->mPos &&
        Coop_OtherSlot((const u8 *)point - ((const u8 *)&gPlayers[0]->mPos - (const u8 *)gPlayers[0])))
        cam->ShakeFromPoint(&gPlayers[0]->mPos, strength);
}
void Coop_OwlMsg(daPly_c *p) {
    Coop_TalkOpened(p);
    if (!Coop_TalkLocal(p))
        return;
    Message::OpenMessage(0xa3);
    gCamera->SetLookTargetState(p->mPlayerNo, 0);
}
void Coop_OwlCarry(daPly_c *p) {
    if (Coop_TalkLocal(p))
        gCamera->SetCarriedState(p->mPlayerNo);
}

#include "Ov007Work.h"
extern "C" void Coop_SetSaveSelectGreen(int enabled);
static int Coop_MenuNoSolo(int result); /* (the end of this file) */
extern "C" void Coop_FourMenu(void); /* (coop_four.cpp) */
extern "C" int Coop_MyLobbyChar(void);
/* ---- back at the title (issue #8, log 255) ----
   A Save & Quit (or a game over) comes back to the title with the co-op
   still active, the link up and the lobby flags set: the next HOST or JOIN
   skipped its reset and the title faded out to a white screen. At each new
   title (not the "YOU ARE" pass through it, autoStart): the link down for
   good (Coop_StopX) and the runtime and link state as at boot, once the
   radio is down (before any HOST / JOIN result is used). */
extern "C" void Coop_StopX(void);
extern "C" int Coop_WmDownWait(int ms);
extern "C" void Coop_FourReset(void);
extern "C++" fBase_c *gCurrentScene;
static u32 sTitleUid;
static u8 sTitleClear;
static void Coop_JoinForget(void); /* (below, by sJoinScene) */
extern "C" u8 gCoopStopped;
u8 gCoopStopped; /* Coop_StopX ran (practice alone, a lost link, the lobby left): the next title clears */
static void Coop_TitleQuit(int result) {
    CoopRuntime *rt = (CoopRuntime *)gMbSegmentBuffer;
    if (gCurrentScene != 0 && gCurrentScene->uniqueID != sTitleUid) { /* a new title */
        sTitleUid = gCurrentScene->uniqueID;
        if (rt != 0 && rt->active && rt->autoStart == 0) {
            Coop_Log(255, 1, rt->isHost * 16 + rt->connectedMask, rt->wmState);
            Coop_StopX();
        }
        if (gCoopStopped)
            sTitleClear = 1;
    }
    if (!sTitleClear)
        return;
    if (Coop_WmDownWait(((u32)(result - 3) <= 2 || result == 7) ? 500 : 0))
        return; /* (the radio not down yet: the next frame) */
    sTitleClear = 0;
    gCoopStopped = 0;
    if (rt != 0)
        MI_CpuClear8(rt, sizeof(CoopRuntime)); /* (as Coop_EnsureRt makes it) */
    Coop_FourReset();
    Coop_JoinForget();
    Coop_Log(255, 2, 0, 0);
}
int Coop_MenuHook(int result) {
    Coop_TitleQuit(result);
    result = Coop_MenuNoSolo(result);
    if ((u32)(result - 3) <= 2 || result == 7)
        Coop_SvLend(0); /* one of our files becomes the current one (a file picked, JOIN's file A) */
    if (Coop_IsSaveSelectGreen())
        Coop_FourMenu(); /* R held on the save file: the 4-player mode (coop_four.cpp) */
    if (gMenuWork->pendingChoice == 6) { /* VS -> the save selector, co-op host */
        gMenuWork->pendingChoice = 9;
        Coop_SetSaveSelectGreen(1);
    }
    return result;
}

/* A view direction both consoles share, for logic that aims at "the camera"
   (a cap or feather popping out of a block): the camera yaw of the player
   nearest to `pos`, as its lockstep record carries it. */
extern "C" short GetAngleToCamera(int i);
static short Coop_ViewYawAt(const Vector3 *pos) {
    int i, best = 0;
    s32 bd = 0x7fffffff;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = Coop_SesPly(i);
        s32 dx, dz, d;
        if (p == 0)
            continue;
        dx = (p->mPos.x - pos->x) >> 12;
        dz = (p->mPos.z - pos->z) >> 12;
        d = dx * dx + dz * dz;
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return GetAngleToCamera(best);
}

/* dActor_c::Spawn's hooks. The '?' block (ov102, fixed size) aims what pops
   out of it with the local camera: a feather gets rot.y = camera + 0x4000
   (fixed here before it spawns), a cap (param 0x12) gets heading = random +
   camera + 0x8000 written after the spawn (fixed at its first update,
   Coop_NsCull, by the difference). */
static s16 sCapCam;
static void Coop_EggHook(dActor_c *o); /* the red Yoshi's red shards (below) */
static void Coop_SilverTag(dActor_c *o); /* a carried silver star's carrier (below) */
struct SpawnArg { /* d_actor.cpp: the spawn position, its rotation, area and death id */
    void StageNextSpawn(const Vector3_16 *rot, s8 areaID, s16 deathTableID);
};
extern fBase_c *gCurrentScene;
extern "C" dActor_c *Coop_Spawn(u32 actorID, u32 spawnParam, const Vector3 *pos,
                                const Vector3_16 *rot, s8 areaID, s16 deathTableID) {
    int cap = 0;
    dActor_c *o;
    if (Coop_NativeRunning() && gCamera != 0) {
        if (actorID == 0x159 && rot != 0 && (u16)rot->y == (u16)(gCamera->mAngleY + 0x4000))
            ((Vector3_16 *)rot)->y = (s16)(Coop_ViewYawAt(pos) + 0x4000);
        cap = actorID == 0x10d && (spawnParam & 0xff) == 0x12;
    }
    ((SpawnArg *)(void *)pos)->StageNextSpawn(rot, areaID, deathTableID);
    o = (dActor_c *)dBase_c::Spawn(actorID, gCurrentScene, spawnParam, 2);
#if COOP_DEBUG
    if (o == 0) /* lab: a spawn that failed */
        Coop_Log(244, sNs.F, (int)actorID | (o != 0) << 16, pos->x >> 12);
#endif
    if (cap && o != 0) {
        sCapFix = o;
        sCapCam = gCamera->mAngleY;
    }
    if (o != 0 && actorID == 9) /* a Yoshi egg */
        Coop_EggHook(o);
    if (o != 0 && actorID == 0xb3 && deathTableID < 0 && Coop_Native())
        Coop_SilverTag(o); /* a silver star with no death id of its own */
    return o;
}
static void Coop_CapFix(dActor_c *a) {
    if (a != sCapFix)
        return;
    sCapFix = 0;
    if (a->actorID == 0x10d)
        a->mPrevAngle.y = (s16)(a->mPrevAngle.y - sCapCam + Coop_ViewYawAt(&a->mPos));
}

/* Independent levels, one save. Each console plays the level it is in; when
   both are in the same one they run it in lockstep (the session), alone the
   other is not there at all. The progress is shared: the save (stars, flags:
   Coop_SyncWorld) always, the counters in a session.

   Every console broadcasts its level state in echoH (a "blob", 3 bytes a
   part: ver 3 | part 5 | 24 bits), with a control part one frame in three
   (part 31: level, blob version, the version of the peer's blob held, can
   meet). The blob: level, coins, red coins, silver stars, star, the level's
   event flags and objects gone (its death table row).

   No reload, no wait at a level start: a console plays its level alone at
   once. When both are in the same level (one arrives where the other plays)
   the session starts there, mid-level (Coop_MeetNow): the guest begins and
   waits a few frames for the host, which begins as soon as it sees it. What
   one has made gone (collected, killed, broken: the death table) goes on the
   other's side too, the first time at once and then ~1 s late (both run the
   same kills in a session: only a real difference is applied). The arriving
   one takes the other's star when it loads. */
#include "dScene_c.h"
extern s8 gNextSublevel, gReturnSublevel, gCheckpointSublevel;
extern u8 gNextStarId, gCurrentStarId;
extern s32 sEventFlags;
extern u32 sActorDeathTable[3][16];
s8 GetLevelPart(s32 level);
dActor_c *Coop_FindObj(int id);
static u32 *Coop_GoneRow(void) { /* this level's death table row */
    int part = gCurrentSublevel >= 0 ? GetLevelPart(gCurrentSublevel) : 0;
    return sActorDeathTable[part >= 0 && part < 3 ? part : 0];
}
int Coop_CurStar(void) { return gCurrentStarId; }
extern const signed char SUBLEVEL_LEVEL_TABLE[];
static int Coop_IsCourse(int s) { /* a main course: its objects depend on the star */
    return s >= 0 && s < 52 && SUBLEVEL_LEVEL_TABLE[s] >= 0 && SUBLEVEL_LEVEL_TABLE[s] < 0xf;
}
static int Coop_InCourse(void) { return Coop_IsCourse(gCurrentSublevel); }

#define COOP_BLOB_PARTS 31        /* of 3 bytes (74: health, 75..92: object states); 31 is the control part's index */
static struct {
    u8 me[COOP_BLOB_PARTS * 3];   /* ours */
    u8 meVer, part, tick;
    u16 cool;     /* after a meeting failed: not again for a while (or until the other moves) */
    u8 coolLevel;
} sBl;
/* Another console's blob, by aid (the 2-player mode: the one other, Coop_Bl1). */
struct CoopBlPeer {
    u8 rx[COOP_BLOB_PARTS * 3];   /* being put together */
    u8 rxVer;
    u32 rxHave;
    u8 have[COOP_BLOB_PARTS * 3]; /* whole */
    u8 haveVer, haveOk;
    u8 pLevel, pVer, pHeld, pHeldOk, pMeet, pCtl; /* its control part */
    u8 pStar;      /* ...its star + 1 (0: not said), with its level: known in a
                      packet or three, its whole blob some 45 later */
    u8 ctlAge;    /* frames since its last control part */
    u8 pNextA, pBossGo; /* (issue #12) the boss arena it goes to, its arena's fight begun (Coop_BossWant) */
    /* gone-table sharing */
    u8 shFirst, shVer, shT, shLevel;
    u32 shPrev[16];  /* its row last seen */
    u32 shPend[16];  /* newly gone over there, applied at the next tick... */
    u32 shOld[16];   /* ...these at this one */
    u8 cntVer;       /* its counters last taken (Coop_BlobStep) */
    s16 hpCur, hpWant; s32 hpAt; u16 hpN; /* its player's health here / its owner's (Coop_HpStep) */
};
static CoopBlPeer sBlP[COOP_MAX_PLAYERS];
/* the other console of the 2-player mode; the 4-player mode's code sets the
   one it works for (sBlCur, Coop_BlFor) around the blob code */
static CoopBlPeer *sBlCur;
static CoopBlPeer *Coop_Bl1(void) {
    return sBlCur != 0 ? sBlCur : &sBlP[Coop_PuppetToAid(1) & (COOP_MAX_PLAYERS - 1)];
}
static void Coop_BlFor(int aid) { sBlCur = aid < 0 ? 0 : &sBlP[aid & (COOP_MAX_PLAYERS - 1)]; }
static int Coop_MyLevel(void) {
    if (gPlayers[0] == 0 || gNextSublevel >= 0 || gCurrentSublevel < 0)
        return 0xff; /* not playing a level (menus, star select, leaving) */
    return (u8)gCurrentSublevel;
}
/* the other's newest control part says it is out of the session's level
   (0xff as soon as its level change is queued; the hold loop's test) */
static int Coop_PeerLeft(void) {
    return Coop_Bl1()->pCtl && Coop_Bl1()->pLevel != sNs.epoch;
}
/* ---- Health, owner-authoritative ----
   gPlayerHealth is by mPlayerNo: [0] ours, [1] our run of the other. Each
   console's own is the truth for its copy over there: it rides in blob byte
   74 as 1 + health / 16 (0: none yet; health moves by 0x80/0x100), once it
   has held still 20 frames (the regen at the water's surface would renew
   the blob as fast as it can travel). */
#define COOP_HP_HOLD 150 /* frames both must hold still, differing, before the copy takes its owner's */
static struct {
    s16 seen; s32 seenAt; u8 out; /* ours: last value, since when, as sent */
} sHp; /* (each copy's: its CoopBlPeer, hpCur..) */
static u8 Coop_HpOut(void) {
    s16 h = gPlayerHealth[0];
    if (h != sHp.seen) {
        sHp.seen = h;
        sHp.seenAt = gGlobalTimer;
    } else if (sHp.out == 0 || gGlobalTimer - sHp.seenAt >= 20) {
        sHp.out = (u8)(1 + ((u16)h >> 4)); /* 0..0x880: 1..0x89 */
    }
    return sHp.out;
}
static s16 Coop_HpIn(u8 v) { return (s16)((s32)(v - 1) << 4); }
/* The meeting (Coop_NsSpawn, frame COOP_LS_MEET): the copy starts at its
   owner's, else full; never dead (a dying owner's console plays its own death). */
static void Coop_HpSpawn(int slot) { /* (the blob: Coop_Bl1's) */
    s16 h = 0x880;
    CoopBlPeer *pb = Coop_Bl1();
    if (gPlayers[slot] == 0)
        return;
    if (Coop_BlobReady() && pb->have[74] != 0)
        h = Coop_HpIn(pb->have[74]);
    if (h <= 0)
        h = 0x100;
    Coop_Log(70, sNs.F, gPlayerHealth[slot], h);
    gPlayerHealth[slot] = h;
    pb->hpCur = pb->hpWant = h;
    pb->hpAt = sNs.F;
}
/* Every session frame: a damage or a heal only this world gave the copy (or
   missed) is undone, once neither side has moved for COOP_HP_HOLD frames
   (a real change happens on both sides at the same lockstep frame; the blob
   only says so ~1-2 s later). Slot 0 is never touched; no kill from here. */
static void Coop_HpStepOf(int slot, s32 F) { /* (the blob: Coop_Bl1's) */
    s16 cur, want;
    CoopBlPeer *pb = Coop_Bl1();
    if (gPlayers[slot] == 0 || F <= COOP_LS_MEET || !Coop_BlobReady() || pb->have[74] == 0)
        return;
    cur = gPlayerHealth[slot];
    want = Coop_HpIn(pb->have[74]);
    if (cur != pb->hpCur || want != pb->hpWant) {
        pb->hpCur = cur;
        pb->hpWant = want;
        pb->hpAt = F;
        return;
    }
    if (cur == want || want <= 0 || F - pb->hpAt < COOP_HP_HOLD)
        return;
    gPlayerHealth[slot] = want;
    pb->hpCur = want;
    pb->hpAt = F;
    if ((pb->hpN++ & 7) == 0 || cur <= 0)
        Coop_Log(71, F, cur, want);
}
static void Coop_HpStep(s32 F) {
    int k;
    if (!sFour) {
        Coop_HpStepOf(1, F);
        return;
    }
    for (k = 0; k < sNs.nm; k++) {
        Coop_BlFor(sNs.m[k].aid);
        Coop_HpStepOf(sNs.m[k].slot, F);
    }
    Coop_BlFor(-1);
}

/* Object states the death table does not hold: how far a post or a
   signpost is pounded, the Chain Chomp broken out. Blob bytes 75..92: COOP_OBJ_N records of a
   u16, the object's death id (9 bits) | its state (7 bits, 0: none) << 9,
   sorted by id, the lowest kept. A state only goes up during a visit: the
   other's is applied here when it is further (never its side effects: no
   coins, no cutscene), at the meeting at once, later only once it has
   stayed one tick (a session runs the same pounds on both consoles). */
#include "daObjPile_c.h"
#include "daObjWanwanShutter_c.h"
#include "daWanwan_c.h"
#include "daObjTatefuda_c.h"
#define COOP_OBJ_AT 75
#define COOP_OBJ_N 9
static struct {
    u16 mine[COOP_OBJ_N]; /* ours, scanned every 8 frames */
    u16 prev[COOP_OBJ_N]; /* the other's, at the last tick */
    u8 scanT, t, full;
} sObj;
/* The chomp's own post: the one PILE it spawns (no death id), mBusy set. */
static daObjPile_c *Coop_ChompStump(void) {
    dActor_c *a;
    for (a = dActor_c::FindWithActorID(0x1b, 0); a != 0; a = dActor_c::FindWithActorID(0x1b, a))
        if (((daObjPile_c *)a)->mBusy && !a->shouldBeKilled)
            return (daObjPile_c *)a;
    return 0;
}
static int Coop_PilePounds(const daObjPile_c *p) {
    return p == 0 || p->mStepsLeft >= 3 ? 0 : 3 - p->mStepsLeft;
}
/* Sink a post to `pounds` (1..3) as Sink does, without its coins (given
   over there) or its KINOKO_TAG notice (the tags are in the death table). */
static void Coop_PileSink(daObjPile_c *p, int pounds) {
    int left = pounds >= 3 ? 0 : 3 - pounds;
    if (p == 0 || left >= p->mStepsLeft)
        return;
    p->mPos.y -= (p->mStepsLeft - left) * 0x3c000;
    p->mStepsLeft = (u8)left;
    p->UpdateModelPosAndRotY();
    p->UpdateClsnPosAndRot();
    if (left == 0)
        p->TrackInDeathTable(); /* no coins from it here either */
}
/* A signpost's pounds, 1..2, while it stands where it was (not hidden,
   carried, thrown or breaking). It stands back up by itself once off screen
   with every player far (Behavior): then it is 0 again, on that console. */
static int Coop_SignPounds(const daObjTatefuda_c *s) {
    if (s->mHidden || s->mBreakTimer || (u32)s->mState > daObjTatefuda_c::STATE_TALK || s->mPoundsLeft >= 2)
        return 0;
    return 2 - s->mPoundsLeft;
}
/* Sink it to `pounds` as OnGroundPounded does, without its sound. Not one
   that would stand back up at once here (off screen, every player far): that
   is also the one that just did, the other's record not caught up yet. */
static void Coop_SignSink(daObjTatefuda_c *s, int pounds) {
    int left = pounds >= 2 ? 0 : 2 - pounds;
    if (s->mHidden || s->mBreakTimer || s->mState != daObjTatefuda_c::STATE_IDLE || left >= s->mPoundsLeft)
        return;
    if ((s->mFlags & 8) && s->DistToCPlayer() > 0x7d0000)
        return;
    s->mPos.y -= (s->mPoundsLeft - left) * 0x2d000;
    s->mPoundsLeft = (u8)left;
    s->UpdateModelPosAndRotY();
    s->UpdateClsnPosAndRot();
    s->mRespawnDelay = 30;
}
/* An object's state, 0 when it is as it spawned. */
static int Coop_ObjState(dActor_c *a) {
    switch (a->actorID) {
    case 0x1b: /* PILE: pounds, 1..3 (the chomp's own goes with its fence) */
        return ((daObjPile_c *)a)->mBusy ? 0 : Coop_PilePounds((daObjPile_c *)a);
    case 0x29: /* WANWAN_SHUTTER: its chomp's post pounds, 7 once the chomp broke out */
        if (((daObjWanwanShutter_c *)a)->mDisabled)
            return 7;
        return Coop_PilePounds(Coop_ChompStump());
    case 0xb8: /* TATEFUDA: a signpost's pounds, 1..2 */
        return Coop_SignPounds((daObjTatefuda_c *)a);
    }
    return 0;
}
/* Bring an object to state v (further than its own). */
static void Coop_ObjSet(dActor_c *a, int v) {
    switch (a->actorID) {
    case 0x1b:
        if (!((daObjPile_c *)a)->mBusy)
            Coop_PileSink((daObjPile_c *)a, v);
        return;
    case 0x29: {
        daObjWanwanShutter_c *f = (daObjWanwanShutter_c *)a;
        daWanwan_c *w = (daWanwan_c *)dActor_c::FindWithActorID(0xdb, 0);
        if (w != 0 && w->shouldBeKilled)
            w = 0;
        if (v != 7 || (w != 0 && w->mState == 3)) {
            /* not out over there (the last pound is capped by the caller), or
               ours breaks out now: its cutscene ends it here */
            Coop_PileSink(Coop_ChompStump(), v & 3);
            return;
        }
        if (w != 0)
            w->MarkForDestruction(); /* gone over there: no release cutscene here */
        if (!f->mDisabled) {
            f->mDisabled = 1; /* Break() without its sound, particles and dust */
            if (f->mMeshCollider.IsEnabled())
                f->mMeshCollider.Disable();
        }
        Coop_PileSink(Coop_ChompStump(), 3);
        return;
    }
    case 0xb8:
        Coop_SignSink((daObjTatefuda_c *)a, v);
        return;
    }
}
static void Coop_ObjFill(u8 *b) {
    int i;
    if (sObj.scanT == 0) {
        u16 r[COOP_OBJ_N + 1];
        int n = 0, j;
        dActor_c *a = Coop_MyLevel() != 0xff ? dActor_c::Next(0) : 0; /* the loop changes no level */
        for (; a != 0; a = dActor_c::Next(a)) {
            int v;
            u16 rec;
            u32 id = a->actorID; /* (first: its line holds shouldBeKilled too, mDeathTableID's misses) */
            if ((id != 0x1b && id != 0x29 && id != 0xb8) || a->shouldBeKilled ||
                a->mDeathTableID < 0 || a->mDeathTableID >= 512)
                continue;
            v = Coop_ObjState(a);
            if (v == 0)
                continue;
            rec = (u16)(a->mDeathTableID | v << 9);
            for (j = n; j > 0 && (r[j - 1] & 0x1ff) > (rec & 0x1ff); j--)
                r[j] = r[j - 1];
            r[j] = rec;
            if (n < COOP_OBJ_N)
                n++;
            else if (!sObj.full) {
                sObj.full = 1;
                Coop_Log(65, r[COOP_OBJ_N] & 0x1ff, r[COOP_OBJ_N] >> 9, a->actorID); /* full: the highest id left out */
            }
        }
        if (n < COOP_OBJ_N)
            sObj.full = 0;
        for (i = 0; i < COOP_OBJ_N; i++)
            sObj.mine[i] = i < n ? r[i] : 0;
    }
    sObj.scanT = (u8)((sObj.scanT + 1) & 7);
    for (i = 0; i < COOP_OBJ_N; i++) {
        b[COOP_OBJ_AT + i * 2] = (u8)sObj.mine[i];
        b[COOP_OBJ_AT + i * 2 + 1] = (u8)(sObj.mine[i] >> 8);
    }
}
static u16 Coop_ObjRec(int i) {
    return (u16)(Coop_Bl1()->have[COOP_OBJ_AT + i * 2] | Coop_Bl1()->have[COOP_OBJ_AT + i * 2 + 1] << 8);
}
/* Many ids at once (a meeting, a blob tick): from the 4th lookup of a batch
   one walk fills an id table instead of a Coop_FindObj walk each. The same
   answer: the first live one in list order; one marked since (this batch's
   own kills) goes to Coop_FindObj, a spawn since (the root id moved) walks
   again. A batch starts with sByIdN = 0 (Coop_ShareStep, Coop_MeetSync): a
   table never outlives it (deletions free its actors between frames). */
static dActor_c *sById[512];
static u32 sByIdU; /* fBase_c::m_rootUniqueID at the walk */
static int sByIdN; /* lookups this batch */
static dActor_c *Coop_ObjById(int id) {
    dActor_c *a;
    if (++sByIdN < 4 || (u32)id >= 512)
        return Coop_FindObj(id);
    if (sByIdN == 4 || sByIdU != fBase_c::m_rootUniqueID) {
        MI_CpuClear32(sById, sizeof(sById));
        sByIdU = fBase_c::m_rootUniqueID;
        for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a))
            if ((u32)a->mDeathTableID < 512 && a->actorID != 0xbf && !a->shouldBeKilled && sById[a->mDeathTableID] == 0)
                sById[a->mDeathTableID] = a; /* the first in list order, as Coop_FindObj */
    }
    a = sById[id];
    return a != 0 && a->shouldBeKilled ? Coop_FindObj(id) : a;
}
/* The other's records here; with `prev`, only what it already had at the
   last tick (and not further than it was then). */
static void Coop_ObjApply(const u16 *prev) {
    int i, k;
    for (i = 0; i < COOP_OBJ_N; i++) {
        u16 rec = Coop_ObjRec(i);
        int id = rec & 0x1ff, v = rec >> 9;
        dActor_c *a;
        if (v == 0)
            continue;
        if (prev != 0) {
            for (k = 0; k < COOP_OBJ_N && (prev[k] == 0 || (prev[k] & 0x1ff) != id); k++)
                ;
            if (k == COOP_OBJ_N)
                continue;
            if ((prev[k] >> 9) < v)
                v = prev[k] >> 9;
        }
        a = Coop_ObjById(id);
        if (a == 0)
            continue;
        if (a->actorID == 0x29 && v == 3)
            v = 2; /* the chomp's last pound starts its cutscene: that one is the player's own */
        if (Coop_ObjState(a) >= v)
            continue;
        Coop_Log(64, id, a->actorID, v * 10 + Coop_ObjState(a));
        Coop_ObjSet(a, v);
    }
}
/* From Coop_ShareStep, the peer's blob held and in our level. */
static void Coop_ObjStep(int first) {
    int i;
    if (first)
        Coop_ObjApply(0);
    else if (++sObj.t >= 45)
        Coop_ObjApply(sObj.prev);
    else
        return;
    sObj.t = 0;
    for (i = 0; i < COOP_OBJ_N; i++)
        sObj.prev[i] = Coop_ObjRec(i);
}

/* Silver stars an actor spawns have no death id (-1): taking one sets no
   gone bit. A level-object silver star has its own (gone bits do it), and so
   do a Goomba's and a block's (the carrier dies or breaks: gone over there,
   nothing spawns here), but a Jango (its star, held or dropped) and a
   daWanwan2_c (its chain end's) stay: one taken over there is still carried
   here. So each such star is keyed by its carrier's death id (the nearest
   carrier, 1500 units at most, when it spawns: a Jango spawns its star
   where it stands, a daWanwan2_c at its short chain's end) and, once
   in its collect states, sets the carrier's mirror bit 511 - id in the death
   table row (the levels hold far fewer than 256 objects: no real id there),
   which the blob shares like any gone bit. A star whose carrier's bit is set
   and that is not being taken here goes; a Jango is left empty-handed (as
   over there after it dropped it; a daWanwan2_c latches on its own). */
#include "daJango_c.h"
#define COOP_SLV_N 8
static struct { u32 uid; s16 src; } sSlv[COOP_SLV_N];
static int Coop_SlvBit(int src, int set) {
    u32 *row = Coop_GoneRow();
    int b = 511 - src;
    if (set)
        row[b >> 5] |= 1u << (b & 31);
    return (int)((row[b >> 5] >> (b & 31)) & 1);
}
static void Coop_SilverTag(dActor_c *o) {
    dActor_c *a, *best = 0;
    u32 bd = 0xffffffffu;
    int i, k = 0;
    for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a)) {
        u32 d;
        if ((a->actorID != 0xef && a->actorID != 0x151) || a->mDeathTableID < 0 || a->mDeathTableID >= 256)
            continue; /* JANGO, WANWAN2 */
        d = (u32)Coop_NsAbs((a->mPos.x - o->mPos.x) >> 12) + (u32)Coop_NsAbs((a->mPos.y - o->mPos.y) >> 12) +
            (u32)Coop_NsAbs((a->mPos.z - o->mPos.z) >> 12);
        if (d < bd) {
            bd = d;
            best = a;
        }
    }
    if (best == 0 || bd > 1500)
        return; /* none near: not a carrier's (a Yoshi egg's, say) */
    for (i = 0; i < COOP_SLV_N; i++)
        if (sSlv[i].uid == 0 || dActor_c::FindWithID(sSlv[i].uid) == 0) {
            k = i;
            break;
        }
    sSlv[k].uid = o->uniqueID;
    sSlv[k].src = best->mDeathTableID;
    Coop_Log(68, best->mDeathTableID, best->actorID, (int)bd);
}
static void Coop_SilverStep(void) {
    int i;
    for (i = 0; i < COOP_SLV_N; i++) {
        daStar_c *s;
        dActor_c *c;
        s32 st;
        if (sSlv[i].uid == 0)
            continue;
        s = (daStar_c *)dActor_c::FindWithID(sSlv[i].uid);
        if (s == 0 || s->actorID != 0xb3) {
            sSlv[i].uid = 0; /* gone (a new level: its ids are new too) */
            continue;
        }
        if (s->shouldBeKilled)
            continue;
        st = s->mState;
        if (st == daStar_c::STATE_COLLECT_BEGIN || st == daStar_c::STATE_COLLECT_HOLD ||
            st == daStar_c::STATE_COLLECT_TALK || st == daStar_c::STATE_SPIN_AND_END) {
            if (!Coop_SlvBit(sSlv[i].src, 0)) {
                Coop_SlvBit(sSlv[i].src, 1);
                Coop_Log(69, sSlv[i].src, 1, st);
            }
            continue;
        }
        if (!Coop_SlvBit(sSlv[i].src, 0))
            continue;
        c = Coop_FindObj(sSlv[i].src); /* taken over there: here it goes too */
        if (c != 0 && c->actorID == 0xef && ((daJango_c *)c)->mHeldActorID == (s32)s->uniqueID) {
            ((daJango_c *)c)->mHeldActorID = 0; /* no release sound, no circling */
            ((daJango_c *)c)->mCarriedItem = 0; /* CARRIES_NO_STAR, as after its drop */
        }
        Coop_Log(69, sSlv[i].src, 0, st);
        s->MarkForDestruction();
        sSlv[i].uid = 0;
    }
}

static void Coop_BlobFill(u8 *b) {
    u32 *row = Coop_GoneRow();
    int i;
    Coop_SilverStep(); /* before the row goes out: a star taken here is in it */
    b[0] = (u8)Coop_MyLevel();
    b[1] = (u8)gNumCoins[0];
    b[2] = (u8)((u16)gNumCoins[0] >> 8);
    b[3] = (u8)gNumRedCoins[0];
    b[4] = (u8)gNumStageStars[0];
    b[5] = gCurrentStarId;
    for (i = 0; i < 4; i++)
        b[6 + i] = (u8)((u32)sEventFlags >> (i * 8));
    for (i = 0; i < 64; i++)
        b[10 + i] = (u8)(row[i >> 2] >> ((i & 3) * 8));
    b[74] = Coop_HpOut();
    Coop_ObjFill(b); /* b[75..92] */
}
/* The other's control part (echoH part 31, or a whole blob's). A held blob
   stays good through its newer versions (coins, health: the newer comes
   whole in a packet or two), not through a level change of the other's. */
static void Coop_BlobCtlIn(CoopBlPeer *pb, u32 g) {
    u8 lv = (u8)(g >> 8);
    if (pb->pCtl && lv != pb->pLevel)
        pb->haveOk = 0; /* it left, or came: its blob from before is not this visit's */
    pb->pLevel = lv;
    pb->pVer = (u8)((g >> 16) & 7);
    pb->pHeld = (u8)((g >> 19) & 7);
    pb->pHeldOk = (u8)((g >> 22) & 1);
    pb->pMeet = (u8)((g >> 23) & 1);
    pb->pStar = (u8)((g >> 24) & 15);
    pb->pNextA = (u8)((g >> 28) & 7);
    pb->pBossGo = (u8)(g >> 31);
    pb->pCtl = 1;
    pb->ctlAge = 0;
    if (pb->pVer != pb->rxVer)
        pb->rxHave = 0;
    if (sBl.cool && pb->pLevel != sBl.coolLevel)
        sBl.cool = 0; /* it moved: a meeting may be tried again */
}
/* the whole blob the wireless interrupt took (Coop_OnPortRecvX) */
static void Coop_BlobTake(void) {
    CoopBlobPk k;
    OSIntrMode e;
    if (!sBlPkNew)
        return;
    e = OS_DisableInterrupts();
    Coop_Cpy(&sBlPk, &k, sizeof(k));
    sBlPkNew = 0;
    OS_RestoreInterrupts(e);
    Coop_BlobCtlIn(Coop_Bl1(), k.ctl);
    Coop_Cpy(k.d, Coop_Bl1()->have, sizeof(Coop_Bl1()->have));
    Coop_Bl1()->haveVer = k.ver;
    Coop_Bl1()->haveOk = 1;
}
static int Coop_BlobOk(void) { /* a whole blob of the other's is held (maybe a version old) */
    return Coop_Bl1()->haveOk && Coop_Bl1()->pCtl;
}
/* ...and it is for this level. The one a packet just brought counts at once:
   at the meeting's frame (Coop_MeetSync) the packet that gave the other's
   input for it gave its blob too (frames 0..MF: no transfer in the bulk),
   so both consoles agree to apply them. */
static int Coop_BlobReady(void) {
    if (sFour && sBlCur == 0 && sNs.phase != 0 && sNs.nm > 0) { /* (a session's: every member's) */
        int k, ok = 1;
        for (k = 0; k < sNs.nm && ok; k++) {
            Coop_BlFor(sNs.m[k].aid);
            ok = Coop_BlobReady();
        }
        Coop_BlFor(-1);
        return ok;
    }
    Coop_BlobTake();
    return Coop_BlobOk() && Coop_Bl1()->have[0] == (u8)gCurrentSublevel && gCurrentSublevel >= 0;
}
/* In a course, the other plays the same star (other stars: other objects). */
static int Coop_SameStar(void) {
    return !Coop_InCourse() || Coop_Bl1()->have[5] == gCurrentStarId;
}
static u32 Coop_HaveWord(int w) {
    const u8 *d = &Coop_Bl1()->have[10 + w * 4];
    return (u32)d[0] | (u32)d[1] << 8 | (u32)d[2] << 16 | (u32)d[3] << 24;
}
/* Our player still in its level entrance (St_LevelEnter, the fall or the
   pipe in): no copy of it could follow it there (a held copy, placed from
   its truths: what the world does with it differs between consoles, the
   rooms' culling, a boss's intro, a coin), so the session waits till it
   stands in the level. */
extern daPly_c::State St_LevelEnter; /* St_LevelEnter */
static int Coop_Entering(void) {
    daPly_c *p = gPlayers[0];
    return p != 0 && p->IsStateEnteringLevel();
}
/* This console could start a session now (alone in a level, free). */
static int Coop_BossOn(void);
static int Coop_BossFight(void);
static int Coop_CanMeet(void) {
    return Coop_Native() && sNs.phase == 0 && Coop_MyLevel() != 0xff && !gGamePaused && !gMsgBoxOpen && !sBl.cool &&
           !Coop_BossOn() && Coop_MyLevel() != sNoRoomLv && !Coop_Entering() && !Coop_BossFight();
}
#if COOP_LOG
/* (log 169 why 1) which of Coop_CanMeet's tests fail: 1 not native, 2 no
   level, 4 paused, 8 a message box, 16 cool, 32 a boss (layer 3 music),
   64 no room here, 128 entering, 256 a boss fight begun here (ours or
   another's); + phase * 1000 */
static int Coop_CanMeetWhy(void) {
    return (Coop_Native() ? 0 : 1) | (Coop_MyLevel() != 0xff ? 0 : 2) | (gGamePaused ? 4 : 0) | (gMsgBoxOpen ? 8 : 0) |
           (sBl.cool ? 16 : 0) | (Coop_BossOn() ? 32 : 0) | (Coop_MyLevel() != sNoRoomLv ? 0 : 64) | (Coop_Entering() ? 128 : 0) |
           (Coop_BossFight() ? 256 : 0) | sNs.phase * 1000;
}
#endif
static u32 Coop_BossCtl(void);
static void Coop_MeetCool(void) {
    sBl.cool = 180; /* 3 s */
    sBl.coolLevel = Coop_Bl1()->pLevel;
}
static u32 Coop_BlobCtl(void) {
    int meet = sNs.phase == 0 ? Coop_CanMeet() : sNs.F <= COOP_LS_MEET;
    return 31u << 3 | (u32)Coop_MyLevel() << 8 | (u32)sBl.meVer << 16 | (u32)Coop_Bl1()->haveVer << 19 |
           (u32)(Coop_Bl1()->haveOk != 0) << 22 | (u32)(meet != 0) << 23 |
           (u32)((gCurrentStarId + 1) & 15) << 24 | (u32)Coop_BossCtl() << 28;
}

/* ---- A boss arena's fight waits for the players on their way (issue #12) ----
   In the six boss arenas (Bowser's three, Goomboss, King Boo, Chief Chilly)
   the boss starts its fight with his intro talk (daPly_c::StartTalk(b_ 1):
   the box, then the layer 3 music). From then on that console could meet no
   one (Coop_CanMeet: a box, a boss), so two players who went in half a second
   apart each fought their own boss. Now the intro waits (StartTalk refused,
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
    u32 c = gNextSublevel >= 0 ? (u32)Coop_ArenaOf(gNextSublevel) : 0;
    if (lv != 0xff && Coop_ArenaOf(lv) && sBossBegun)
        c |= 8;
    return c;
}
static int Coop_BossWant(void) {
    const CoopRuntime *rt = COOP_RT;
    int lv = Coop_MyLevel(), ar = Coop_ArenaOf(lv), a, me = Coop_GetLocalAid() & (COOP_MAX_PLAYERS - 1);
    if (sBossGo || lv == 0xff || ar == 0 || sLvAge > COOP_BOSS_WAIT || rt == 0 || !Coop_Native())
        return 0;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopBlPeer *pb = &sBlP[a];
        if (a == me || !(rt->connectedMask & (1u << a)) || !pb->pCtl || (Coop_NativeRunning() && Coop_NsHasAid(a)))
            continue;
        if (pb->pLevel == (u8)lv && !pb->pBossGo)
            return 1; /* here, its fight not begun: we meet first */
        if (pb->pLevel == 0xff && pb->pNextA == ar)
            return 2; /* on its way in */
        if (pb->pLevel == sBossPrev && sBossPrev != 0xff && sLvAge < COOP_BOSS_FOLLOW)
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
    if (lv == 0xff || !Coop_ArenaOf(lv))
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
    if (sBossGo && lv != 0xff && Coop_ArenaOf(lv) && (gMsgBoxOpen || Coop_BossOn()))
        sBossBegun = 1; /* (King Boo's begins once a player comes near: let go long before) */
    sBossW = (u8)Coop_BossWant();
    if (lv != 0xff)
        sBossLast = (u8)lv;
    if (Coop_NativeRunning())
        return; /* (the session's frame decides: Coop_BossSess) */
    gCoopBossHold = (u8)(sBossW != 0);
    if (!sBossW && lv != 0xff && Coop_ArenaOf(lv) && !Coop_Entering() && !sBossGo) {
        sBossGo = 1;
        Coop_Log(270, -1, 0, sLvAge);
    }
}
/* the session's frame F: held while any member's record asks (the same on all) */
static int Coop_BossAsk(s32 F) { /* our record's ask, filed for frame F + delay */
    return Coop_ArenaOf(gCurrentSublevel) && !sBossGo && (sBossW || F < COOP_BOSS_SETTLE || Coop_WxfNow());
}
static void Coop_BossSess(s32 F, int ask) {
    int h;
    if (!Coop_ArenaOf(gCurrentSublevel)) {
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
        Coop_Log(59, id, a != 0 ? a->actorID : -1, sNs.phase);
        if (a != 0 && (a->actorID == 0x114 || a->actorID == 0x115) && ((da1up_c *)a)->mMushroomType == 9 && !a->shouldBeKilled) {
            /* a mushroom spawner (its first update makes its three mushrooms
               and kills it): ran there, not yet here (out of this camera
               alone). It makes them here too, then goes; the kill's alone
               left them on the other console only (Tiny-Huge Island's 1-ups) */
            ((da1up_c *)a)->UpdateSpawner();
            continue;
        }
        if (a != 0 && a->actorID != 0x1b) /* a PILE's bit is "its coins given": it stays (Coop_ObjFill) */
            Coop_SyncKill(a);
    }
}
static void Coop_ShareStep(void) {
    int w;
    sByIdN = 0; /* a new Coop_ObjById batch */
    if (!Coop_BlobReady() || !Coop_SameStar() || Coop_MyLevel() == 0xff || Coop_Bl1()->pLevel != (u8)gCurrentSublevel) {
        if (Coop_MyLevel() != 0xff && Coop_Bl1()->pCtl && Coop_Bl1()->pLevel != (u8)gCurrentSublevel && Coop_Bl1()->pLevel != 0xff)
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
    if (gNextSublevel >= 0 && Coop_NativeRunning()) {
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
                if (gNumCoins[slot] != (short)(Coop_Bl1()->have[1] | Coop_Bl1()->have[2] << 8) || gNumRedCoins[slot] != (s8)Coop_Bl1()->have[3])
                    Coop_Log(63, gNumCoins[slot], Coop_Bl1()->have[1] | Coop_Bl1()->have[2] << 8, gNumRedCoins[slot] * 10 + Coop_Bl1()->have[3]);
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
        if (Coop_Native() && lv != 0xff && gPlayers[0] != 0 && ++sMnT >= 120) {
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
/* ---- The 4-player mode's sessions ----
   The host plans (Coop_NsPlanMake, every packet of its): in each level, the
   consoles free to meet there get a session number together, and its world
   transfer roles (the one there longest has the world). A session that runs
   takes a newcomer by starting over, all its members at one frame fr (the
   newest frame the host saw of them + COOP_PLAN_FR), the newcomer once one
   of them runs the new number; one newcomer at a time, a transfer done
   first. A console goes alone when its level changes: the others run its
   player to its last frame and go on (Coop_NsDrop). */
#define COOP_PLAN_FR 12     /* frames ahead for a session's start over */
#define COOP_PLAN_WAIT 120  /* frames a planned console has to start */
#define COOP_PLAN_FRESH 18  /* age8 under this (150 frames): a level just come to (no transfer)... */
#define COOP_PLAN_SAME 2    /* ...when all came within this (age8: 16-23 frames, COOP_WX_SAME) */
/* 0: never trust that consoles come to a level with one world. Even 2-5
   frames apart each ran its level alone, around its own player: a fish
   school spawns around it from that console's random state, a 1-up wakes
   (COOP 20 a second later in the castle grounds, most sessions). A transfer
   every time: the differing blocks and the spawned section only. */
#define COOP_PLAN_TRUST 0
/* a console's blob says it plays this level, and the same star there */
static int Coop_StarOf(int aid, int lv, u8 *star) {
    const CoopBlPeer *pb = &sBlP[aid & (COOP_MAX_PLAYERS - 1)];
    if (aid == Coop_GetLocalAid()) {
        *star = gCurrentStarId;
        return 1;
    }
    if (pb->haveOk && pb->have[0] == (u8)lv) {
        *star = pb->have[5];
        return 1;
    }
    /* its control part says it too (a meeting waited ~48 frames for the
       whole blob: the first console began alone and held 0.5 s at frame
       0, then 0.25 s more at frame 3, log 184) */
    if (pb->pCtl && pb->pLevel == (u8)lv && pb->pStar != 0) {
        *star = (u8)(pb->pStar - 1);
        return 1;
    }
    return 0;
}
#if COOP_LOG
/* (debug, every 128 frames of a level, 4-player link) each console's level
   state as we see it, and the players by slot:
     173 aid*1000+ctl*100+age  level*1000+star  haveOk*100+haveVer
     174 slot*100+aid  player?*10+inStage  level*1000+area (its peers[] entry) */
extern "C" int Coop_IsPeerInStage(int slot, u8 levelId, s8 areaId);
extern "C++" s8 gCurrentAreaId;
static void Coop_Diag4(void) {
    const CoopRuntime *rt = COOP_RT;
    int a, s;
    if (rt == 0 || !Coop_Four() || (sLvAge & 127) != 64)
        return;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopBlPeer *pb = &sBlP[a];
        if (a == Coop_GetLocalAid() || !(rt->connectedMask & (1u << a)))
            continue;
        Coop_Log(173, a * 1000 + pb->pCtl * 100 + (pb->ctlAge > 99 ? 99 : pb->ctlAge), pb->pLevel * 1000 + (pb->haveOk ? pb->have[5] : 255),
                 pb->haveOk * 100 + pb->haveVer);
    }
    for (s = 1; s < COOP_MAX_PLAYERS; s++) {
        int aid = Coop_PuppetToAid(s) & (COOP_MAX_PLAYERS - 1);
        const CoopPlayerState *st = &rt->peers[aid];
        Coop_Log(174, s * 100 + aid, (gPlayers[s] != 0) * 10 + (Coop_IsPeerInStage(s, (u8)gCurrentSublevel, gCurrentAreaId) != 0),
                 st->levelId * 1000 + (u8)st->areaId);
    }
}
#endif
#if COOP_LOG
static u8 sMeetWhy; /* (debug: log 169, why a member does not start the host's session) */
static u16 sMeetWhyT;
static int Coop_MeetNo(int why, int a, int b) {
    if (why != sMeetWhy || ++sMeetWhyT >= 120) {
        sMeetWhy = (u8)why;
        sMeetWhyT = 0;
        if (why == 1 && (a & 128) && gPlayers[0] != 0) /* entering: which state, step, arg */
            b = (gPlayers[0]->IsState(St_LevelEnter) ? 1 : 2) | gPlayers[0]->mStateStep << 4 | gPlayers[0]->mStateWork << 12 |
                (gPlayers[0]->mStateTimer & 0xff) << 16, a |= (gPlayers[0]->mPos.y >> 12 & 0xfff) << 12;
        Coop_Log(169, why, a, b);
    }
    return 0;
}
#else
#define Coop_MeetNo(why, a, b) 0
#endif
static int Coop_MeetNow4(void) {
    const CoopPlan *pl = Coop_Plan4();
    int me = Coop_GetLocalAid() & (COOP_MAX_PLAYERS - 1), lv = Coop_MyLevel(), a, n = 0, on = 0;
    u8 g = (u8)(pl->pl[me] >> 3), st;
    if (!Coop_CanMeet())
        return Coop_MeetNo(1, Coop_CanMeetWhy(), sBl.cool);
    if (g == 0 || g == sNsGenDone)
        return Coop_MeetNo(2, g, sNsGenDone);
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopBlPeer *pb = &sBlP[a];
        const CoopLs *r;
        if (a == me || (pl->pl[a] >> 3) != g)
            continue;
        if (!pb->pCtl || pb->ctlAge > 12 || pb->pLevel != (u8)lv)
            return Coop_MeetNo(3, a * 1000 + pb->pCtl * 100 + pb->ctlAge, pb->pLevel * 1000 + lv); /* (not here yet, or no more) */
        if (Coop_InCourse() && (!Coop_StarOf(a, lv, &st) || st != gCurrentStarId))
            return Coop_MeetNo(4, a, gCurrentStarId); /* other stars, other objects (known first) */
        r = Coop_Rx4Ls(a);
        if (r->magic == 'L' && r->epoch == (u8)lv && r->sess == (u8)(1 | g << 3))
            on = 1;
        n++;
    }
    if (n == 0)
        return Coop_MeetNo(5, n, pl->frOld * 10 + on); /* (a start over: Coop_NsPendStart waits for its members) */
    sNsGen = g;
    sNsRole = (u8)(pl->pl[me] & 7);
    sNsGenDone = g;
    Coop_NsReset();
    Coop_Log(53, lv, 100 + g, sNsRole * 10 + n);
    return 1;
}
/* what rides along our record (coop_four.cpp) */
extern "C" void Coop_NsLs4X(CoopLs4X *x) {
    int i;
    x->cmdLast = (s16)sWxPubLast;
    for (i = 0; i < COOP_LS4_NCMD; i++)
        x->cmd[i] = sWx.cmd[(sWxPubLast - (COOP_LS4_NCMD - 1) + i) & 31];
    x->age8 = (u8)(sLvAge >= 255 * 8 ? 255 : sLvAge >> 3);
    /* busy too from an arrival's first pass to its second (asked at the
       first's end, Coop_WxEnd; the frames Coop_WxRepair waits for the ask
       to be in every record): the host's plan saw a gap there and let the
       next arrival start a new session, which cut the second pass short,
       its console kept what moved meanwhile (L8 4P: a goomba on aid 1,
       COOP 20 360 frames later). (60 frames at most: an ask none takes
       stops no arrival.) */
    x->wxf = (u8)Coop_WxfNow();
}
/* the host's plan */
static struct {
    u8 g[COOP_MAX_PLAYERS], r[COOP_MAX_PLAYERS]; /* by aid: number, role */
    u8 t[COOP_MAX_PLAYERS];                      /* frames since given, not running it */
    u8 lv[32];                                   /* by number: its level */
    u8 next, frOld, frT;
    s16 fr;
} sPlan;
typedef struct CoopPlInfo { u8 lv, meet, run, age, busy; s32 f; } CoopPlInfo;
static void Coop_PlInfo(int a, CoopPlInfo *o) {
    const CoopRuntime *rt = (const CoopRuntime *)gMbSegmentBuffer;
    MI_CpuClear8(o, sizeof(*o));
    o->lv = 0xff;
    if (a == Coop_GetLocalAid()) {
        o->lv = (u8)Coop_MyLevel();
        o->meet = (u8)(Coop_CanMeet() != 0);
        o->run = Coop_NativeRunning() || sNsPend ? sNsGen : 0;
        o->age = (u8)(sLvAge >= 255 * 8 ? 255 : sLvAge >> 3);
        o->busy = (u8)(Coop_NativeRunning() && Coop_WxBusy());
        o->f = sNs.F;
        return;
    }
    if (!(rt->connectedMask & (1u << a)))
        return;
    {
        const CoopBlPeer *pb = &sBlP[a];
        const CoopLs *r = Coop_Rx4Ls(a);
        const CoopLs4X *x = Coop_Rx4X(a);
        if (!pb->pCtl || pb->ctlAge > 30)
            return;
        o->lv = pb->pLevel;
        o->meet = pb->pMeet;
        if (r->magic == 'L' && COOP_SESS(r->sess) == 1 && r->epoch == o->lv)
            o->run = COOP_GEN(r->sess);
        o->age = x->age8;
        o->busy = (u8)(x->wxf & 1);
        o->f = Coop_Uf(r->own.f);
    }
}
static u8 Coop_PlanNew(const CoopPlInfo *in) {
    int k, a, used;
    for (k = 0; k < 31; k++) {
        sPlan.next = (u8)(sPlan.next % 31 + 1);
        used = 0;
        for (a = 0; a < COOP_MAX_PLAYERS; a++)
            used |= sPlan.g[a] == sPlan.next || in[a].run == sPlan.next;
        if (!used)
            return sPlan.next;
    }
    return 0;
}
static void Coop_PlanGive(int a, u8 g, u8 r) {
    sPlan.g[a] = g;
    sPlan.r[a] = r;
    sPlan.t[a] = 0;
}
extern "C" void Coop_NsPlanMake(CoopPlan *out) {
    CoopPlInfo in[COOP_MAX_PLAYERS];
    int a, b;
    for (a = 0; a < COOP_MAX_PLAYERS; a++)
        Coop_PlInfo(a, &in[a]);
    /* what was given: kept while it runs, else for COOP_PLAN_WAIT frames in its level */
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        u8 g = sPlan.g[a];
        if (in[a].run != 0 && in[a].run != g && in[a].run != sPlan.frOld)
            Coop_PlanGive(a, in[a].run, sPlan.r[a]); /* (it runs another: that one) */
        else if (g != 0 && in[a].run == g)
            sPlan.t[a] = 0;
        else if (g != 0 && (in[a].lv != sPlan.lv[g & 31] || ++sPlan.t[a] > COOP_PLAN_WAIT) &&
                 (sPlan.frOld == 0 || in[a].run != sPlan.frOld)) {
            /* (frOld 0 is no start over: a console running nothing loses its
               number too, else a session over kept it forever, never a new one) */
            Coop_Log(175, a, g, in[a].lv * 1000 + sPlan.lv[g & 31]);
            sPlan.g[a] = sPlan.r[a] = 0;
        }
    }
    if (sPlan.frOld != 0) { /* a start over: done when none runs the old number (or given up) */
        int left = 0;
        for (a = 0; a < COOP_MAX_PLAYERS; a++)
            left |= in[a].run == sPlan.frOld;
        if (!left || ++sPlan.frT > COOP_PLAN_WAIT)
            sPlan.frOld = 0;
    }
    if (sPlan.frOld == 0) {
        for (a = 0; a < COOP_MAX_PLAYERS; a++) {
            u8 lv = in[a].lv, rg = 0, st0 = 0, st;
            int nR = 0, nC = 0, busy = 0, c[COOP_MAX_PLAYERS], src = -1, n = -1, fresh = COOP_PLAN_TRUST, course;
            s32 fmax = 0;
            if (lv == 0xff)
                continue;
            for (b = 0; b < a; b++)
                if (in[b].lv == lv)
                    break;
            if (b < a)
                continue; /* (this level done at its lowest aid) */
            course = Coop_IsCourse((s8)lv);
            /* the session running here (the number most of them run) */
            for (b = 0; b < COOP_MAX_PLAYERS; b++)
                if (in[b].lv == lv && in[b].run != 0) {
                    int k, cnt = 0, best = 0;
                    for (k = 0; k < COOP_MAX_PLAYERS; k++) {
                        cnt += in[k].lv == lv && in[k].run == in[b].run;
                        best += in[k].lv == lv && rg != 0 && in[k].run == rg;
                    }
                    if (cnt > best)
                        rg = in[b].run;
                }
            for (b = 0; b < COOP_MAX_PLAYERS; b++) {
                if (in[b].lv != lv)
                    continue;
                if (rg != 0 && in[b].run == rg) {
                    nR++;
                    busy |= in[b].busy || (b == Coop_GetLocalAid() && Coop_WxfNow());
                    if (src < 0 || b == Coop_GetLocalAid())
                        src = b; /* (the host if it is one: its stream goes out direct) */
                    if (in[b].f > fmax)
                        fmax = in[b].f;
                    if (in[b].age >= COOP_PLAN_FRESH)
                        fresh = 0;
                } else if (in[b].run == 0 && in[b].meet && sPlan.g[b] == 0) {
                    c[nC++] = b;
                }
            }
            if (course) { /* the same star only (the session's, or the first one's) */
                int k = 0, ok = 0;
                if (nR > 0)
                    ok = Coop_StarOf(src, lv, &st0);
#if COOP_FIX_PLANSTAR
                /* (no session yet: the star most of them play, the lowest aid's on a tie) */
                for (b = 0; b < nC && nR == 0; b++) {
                    int j, cnt = 0;
                    u8 sb, sj;
                    if (!Coop_StarOf(c[b], lv, &sb))
                        continue;
                    for (j = 0; j < nC; j++)
                        cnt += Coop_StarOf(c[j], lv, &sj) && sj == sb;
                    if (cnt > k) {
                        k = cnt;
                        st0 = sb;
                        ok = 1;
                    }
                }
                k = 0;
#endif
                for (b = 0; b < nC; b++) {
                    if (!Coop_StarOf(c[b], lv, &st))
                        continue;
                    if (!ok) {
                        st0 = st;
                        ok = 1;
                    }
                    if (st == st0)
                        c[k++] = c[b];
                }
                nC = k;
            }
            if (nR >= 2) {
                u8 g;
                if (busy || nC == 0)
                    continue;
                n = c[0];
                if (in[n].age >= COOP_PLAN_FRESH)
                    fresh = 0;
                for (b = 0; b < COOP_MAX_PLAYERS && fresh; b++) /* (came together with the group's) */
                    if (in[b].lv == lv && in[b].run == rg &&
                        (in[b].age > in[n].age + COOP_PLAN_SAME || in[n].age > in[b].age + COOP_PLAN_SAME))
                        fresh = 0;
                g = Coop_PlanNew(in);
                if (g == 0)
                    continue;
                sPlan.lv[g] = lv;
                for (b = 0; b < COOP_MAX_PLAYERS; b++)
                    if (in[b].lv == lv && in[b].run == rg)
                        Coop_PlanGive(b, g, fresh ? 0 : b == src ? 1 : 3);
                Coop_PlanGive(n, g, fresh ? 0 : 2);
                sPlan.frOld = rg;
                sPlan.frT = 0;
                sPlan.fr = (s16)(fmax + COOP_PLAN_FR);
                Coop_Log(165, lv, g, rg * 1000 + n * 100 + src * 10 + fresh);
            } else if (nR == 0 && nC >= 2) {
                u8 g = Coop_PlanNew(in);
                int k;
                if (g == 0)
                    continue;
                for (k = 0; k < nC; k++)
                    if (in[c[k]].age >= COOP_PLAN_FRESH ||
                        in[c[k]].age > in[c[0]].age + COOP_PLAN_SAME || in[c[0]].age > in[c[k]].age + COOP_PLAN_SAME)
                        fresh = 0; /* (old, or not come together) */
                sPlan.lv[g] = lv;
                if (fresh) { /* all just came: the same fresh level, no transfer */
                    for (k = 0; k < nC; k++)
                        Coop_PlanGive(c[k], g, 0);
                } else { /* the one there longest has the world; one newcomer */
                    src = c[0];
                    for (k = 1; k < nC; k++)
                        if (in[c[k]].age > in[src].age)
                            src = c[k];
                    n = src == c[0] ? c[1] : c[0];
                    for (k = 0; k < nC; k++)
                        if (c[k] != src && in[c[k]].age > in[n].age)
                            n = c[k];
                    Coop_PlanGive(src, g, 1);
                    Coop_PlanGive(n, g, 2);
                }
                Coop_Log(166, lv, g, nC * 100 + fresh);
            }
        }
    }
    for (a = 0; a < COOP_MAX_PLAYERS; a++)
        out->pl[a] = (u8)(sPlan.g[a] << 3 | sPlan.r[a]);
    out->frOld = sPlan.frOld;
    out->pad = 0;
    out->fr = sPlan.fr;
}
/* At the meeting's first common frame, on both consoles alike. */
static void Coop_MeetSync(void) {
    gActorRng = 0x5eed1234; /* the random states: the same from here */
    gMinigameRng = 0x0badcafe;
    sPlayerRng = 0x1234abcd;
    {
        int k, nk = sFour ? sNs.nm : 1;
        for (k = 0; k < nk; k++) { /* (4-player mode: every member's, by aid) */
            if (sFour)
                Coop_BlFor(sNs.m[k].aid);
            if (Coop_BlobReady()) {
                u32 ev = 0;
                int i, w;
                sByIdN = 0; /* a new Coop_ObjById batch */
                for (i = 0; i < 4; i++)
                    ev |= (u32)Coop_Bl1()->have[6 + i] << (i * 8);
                sEventFlags |= (s32)ev; /* the union, both sides */
                for (w = 0; w < 16; w++)
                    Coop_GoneApply(w, Coop_HaveWord(w));
                Coop_ObjApply(0); /* both consoles: the further state of each object */
            }
        }
        Coop_BlFor(-1);
    }
    Coop_Log(55, gCurrentSublevel, gCurrentStarId, Coop_BlobReady());
}
/* The other player's counters, from its blob (both consoles alike). */
static void Coop_PeerCounters(int slot) { /* (the blob: Coop_Bl1's) */
    if (!Coop_BlobReady())
        return;
    gNumCoins[slot] = (short)(Coop_Bl1()->have[1] | Coop_Bl1()->have[2] << 8);
    gNumRedCoins[slot] = (s8)Coop_Bl1()->have[3];
    gNumStageStars[slot] = (s8)Coop_Bl1()->have[4];
}
/* The other player's character changed (a character door on its console):
   the same body swap here. SetRealCharacter writes the save's character (put
   back) and loads the voices: in a session, ours and its new one (Coop_VoiceGroup). */
#include "SaveBlock.h"
void Coop_OurCharBgm(void); /* coop_music.cpp: our NCS_GRP_CHARBGM_x back in when out */
void Coop_SetPeerCharOf(int slot, int c) {
    daPly_c *q = gPlayers[slot & (COOP_MAX_PLAYERS - 1)];
    u8 mine = gSaveBlock.file.mCharacter;
    q->SetRealCharacter((u32)c);
    gSaveBlock.file.mCharacter = mine;
    if (gPlayers[0] != 0) {
        if (!Coop_NativeRunning())
            gPlayers[0]->PlayCharacterSound();
        Coop_OurCharBgm(); /* our power-up music group, if a voice load took it out (coop_music.cpp) */
    }
    Coop_Log(56, sNs.F, c, 0);
}

/* A red, blue or yellow Yoshi's eggs are spotted in its colour, on every
   console: the egg model's palette with its greens turned to that Yoshi's
   colour, put in palette VRAM once per stage (it is reset at each one), and
   given to the materials of its eggs (colour aid 1-3: Coop_ColorAid). */
#include "daYegg_c.h"
#include "BMD_File.h"
#include "nitro/os/cache.h"
extern u32 sVramPalStart, sVramPalEnd;
extern u32 sParticlePalVramLowCursor, sParticlePalVramHighCursor; /* (Particle.cpp) */
#include "Particle__System.h"
unsigned int Vram_AllocPaletteFromEnd(const void *src, unsigned int size); /* palette VRAM, from the top */
static struct { BMD_File *file; u32 pid; u32 vram; u8 k; } sRedPal[24]; /* (k: the colour, 1-3: three colours with 4 players) */
static u8 sRedPalN;
static u16 sRedBuf[256];
static void Coop_EggReset(void) { sRedPalN = 0; }
/* Yoshi's egg (one at most: it eats only with none held), as the game carries
   it to the next level (daPly_c::Behavior): its mParamHigh, 0 = none. */
static u8 Coop_EggOf(daPly_c *p) {
    daYegg_c *e;
    if (p == 0 || (p->param1 & 0xff) != 3 || p->mHeldObjQueue == 0)
        return 0;
    e = (daYegg_c *)p->mHeldObjQueue[0];
    return e != 0 ? e->mParamHigh : 0;
}
/* Its held eggs go, silently (no burst: no coins, no star). */
static void Coop_EggsDrop(daPly_c *p) {
    int i;
    if (p == 0 || p->mHeldObjQueue == 0)
        return;
    for (i = 0; i < 5; i++) {
        daYegg_c *e = (daYegg_c *)p->mHeldObjQueue[i];
        if (e == 0)
            continue;
        p->mHeldObjQueue[i] = 0;
        if (e->mParamHigh & 0x80)
            e->UntrackStar(e->mStarSlot);
        e->MarkForDestruction();
    }
}
/* The other player at the meeting (frame COOP_LS_MEET, every console alike):
   what it held before here goes, and it gets the egg its owner has, as
   daPly_c::InitResources gives the carried one. */
void LoadSilverStarAndNumber(void);
static void Coop_EggsGive(daPly_c *p, u8 egg) {
    if (p == 0 || p->mHeldObjQueue == 0)
        return;
    Coop_EggsDrop(p);
    if (egg == 0 || (p->param1 & 0xff) != 3)
        return;
    p->mEggParams = egg;
    p->SpawnEgg(); /* clears mEggParams */
    if ((egg & 0x80) && (p->mLoadedResourceFlags & 1) == 0) {
        LoadSilverStarAndNumber();
        p->mLoadedResourceFlags |= 1;
    }
    Coop_Log(61, sNs.F, egg, 0);
}
#include "SharedFilePtr.h"
#include "nitro/os/cache.h"
extern "C" void *LoadFile(int handle);
extern "C" void Deallocate(void *ptr);
extern SharedFilePtr gYoshiEggModelFile, gYoshiCubeEggModelFile; /* the two egg models */
/* a green made colour aid k's: 1 red (as v1.1), 2 blue, 3 yellow; 0 as is */
static u16 Coop_ColOf(u32 c, int k) {
    u32 r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31, hi;
    if (k == 0 || !(g > r + 3 && g > b + 3))
        return (u16)c;
    hi = g + (g >> 1);
    hi = hi > 31 ? 31 : hi;
    if (k == 1)
        c = hi | r << 5 | b << 10 | (c & 0x8000);
    else if (k == 2)
        c = r | ((g * 5) >> 3) << 5 | hi << 10 | (c & 0x8000);
    else {
        u32 y = g + (g >> 3);
        c = (y > 31 ? 31 : y) | g << 5 | b << 10 | (c & 0x8000);
    }
    return (u16)c;
}
static int Coop_RedHas(BMD_File *f, u32 pid, int k) {
    u32 i;
    for (i = 0; i < sRedPalN; i++)
        if (sRedPal[i].file == f && sRedPal[i].pid == pid && sRedPal[i].k == k)
            return 1;
    return 0;
}
static u32 Coop_RedPal(BMD_File *f, u32 pid, int k, char *pre) {
    const u16 *src;
    u32 sz, i, off;
    SharedFilePtr *h;
    char *raw;
    for (i = 0; i < sRedPalN; i++)
        if (sRedPal[i].file == f && sRedPal[i].pid == pid && sRedPal[i].k == k)
            return sRedPal[i].vram;
    if (sRedPalN >= 24 || pid >= f->numPalettes)
        return 0;
    /* the loaded model is trimmed to its header once its texels and palettes
       are in VRAM: the palette is read again from the ROM file */
    h = gYoshiEggModelFile.filePtr == f ? &gYoshiEggModelFile :
        gYoshiCubeEggModelFile.filePtr == f ? &gYoshiCubeEggModelFile : 0;
    sz = f->palettes[pid].size;
    off = (u32)(f->palettes[pid].data - (char *)f);
    /* The particles (dPa_c's init) take their palettes down from the top
       they read then (sParticlePalVramHighCursor) without lowering
       sVramPalEnd, and up from sVramPalStart likewise: ours from
       sVramPalEnd went over the dust's (red and blue lines in it). Below
       theirs, above both bottoms. */
    if (gParticleControl != 0 && sParticlePalVramHighCursor < sVramPalEnd)
        sVramPalEnd = sParticlePalVramHighCursor;
    if (h == 0 || sz > sizeof(sRedBuf) || sVramPalStart + ((sz + 0xf) & ~0xfu) > sVramPalEnd ||
        (gParticleControl != 0 && sParticlePalVramLowCursor + ((sz + 0xf) & ~0xfu) > sVramPalEnd))
        return 0;
    raw = pre != 0 ? pre : (char *)LoadFile(h->fileID); /* (the meeting's: read once for all its palettes) */
    sRedPal[sRedPalN].file = f;
    sRedPal[sRedPalN].pid = pid;
    sRedPal[sRedPalN].k = (u8)k;
    sRedPal[sRedPalN].vram = 0;
    if (raw == 0) {
        sRedPalN++; /* remembered (vram 0: its own palette): no ROM read again each frame this stage */
        return 0;
    }
    src = (const u16 *)(raw + off);
    for (i = 0; i < sz / 2; i++)
        sRedBuf[i] = Coop_ColOf(src[i], k); /* a green: that Yoshi's colour */
    if (pre == 0)
        Deallocate(raw);
    Coop_Log(58, off, sz, sRedBuf[1]); /* the red egg palette */
    DC_FlushRange(sRedBuf, sz);
    sRedPal[sRedPalN].vram = Vram_AllocPaletteFromEnd(sRedBuf, sz);
    return sRedPal[sRedPalN++].vram;
}
/* The meeting (Coop_NsSpawn: the spawn loaded the egg models): a red
   Yoshi's palettes made now, not at its first egg's draw mid-play. */
static void Coop_RedPrep(void) {
    SharedFilePtr *hs[2] = {&gYoshiEggModelFile, &gYoshiCubeEggModelFile};
    BMD_File *f;
    u32 i;
    int k, s, c;
    if (!Coop_IsActive())
        return;
    for (s = 0; s < COOP_MAX_PLAYERS; s++) { /* each Yoshi of a colour of its own here */
        daPly_c *q = Coop_SesPly(s);
        if (q == 0 || (q->param1 & 0xff) != 3 || (c = Coop_ColorAid(q->mPlayerNo) & 3) == 0)
            continue;
        for (k = 0; k < 2; k++)
            if ((f = (BMD_File *)hs[k]->filePtr) != 0 && f->materials != 0) {
                char *raw = 0; /* the model's file, read from the ROM once for all its palettes still to make */
                for (i = 0; i < f->numMaterials; i++)
                    if (f->materials[i].paletteId < f->numPalettes && f->materials[i].textureId < f->numTextures) {
                        if (raw == 0 && !Coop_RedHas(f, f->materials[i].paletteId, c))
                            raw = (char *)LoadFile(hs[k]->fileID);
                        if (raw != 0)
                            Coop_RedPal(f, f->materials[i].paletteId, c, raw);
                    }
                if (raw != 0)
                    Deallocate(raw);
            }
    }
}
struct CoopMatState { u32 textureId, paletteId; u32 pad[6]; u32 texPlttBase; u32 polyAttr, difAmb, speEmi; };
/* the colours the egg's Yoshi wears (its colour aid: 0 green, 1 red, 2 blue, 3 yellow) */
static int Coop_EggIsRed(daYegg_c *e) {
    if (e->mPlayer == 0 || (e->mPlayer->param1 & 0xff) != 3 || !Coop_IsActive())
        return 0;
    return Coop_ColorAid(e->mPlayer->mPlayerNo) & 3;
}
static void Coop_EggColour(dActor_c *a) {
    daYegg_c *e = (daYegg_c *)a;
    BMD_File *f = e->mAnmModel.data.modelFile;
    CoopMatState *m = (CoopMatState *)(void *)e->mAnmModel.data.materials;
    int red;
    u32 i;
    if (f == 0 || m == 0 || e->mPlayer == 0)
        return;
    red = Coop_EggIsRed(e);
    for (i = 0; i < f->numMaterials; i++) {
        u32 pid = m[i].paletteId, t = m[i].textureId, v, sh;
        if (pid >= f->numPalettes || t >= f->numTextures)
            continue;
        sh = ((f->textures[t].flags >> 26) & 7) == 2 ? 3 : 4;
        v = red ? Coop_RedPal(f, pid, red, 0) : 0;
        m[i].texPlttBase = (v != 0 ? v : f->palettes[pid].vramOffset) >> sh;
    }
}

/* ...and its shards are red too. The burst (BurstAndPayOut, ov002)
   starts 0x3f..0x42 with Particle::System::NewSimple; 0x41 is the green
   shell: texture 36 (grey) tinted by the particle colour, which SPLAnim_Color
   rewrites every update from the system's definition (base colour 0x0e60,
   ramp 0x1fe1..0x1fe1). Every read goes through System::mDefinition, so that
   one system gets a copy of the definition with those colours made red: the
   other eggs' shards keep the shared one. The burst ends with
   MarkForDestruction, which calls the egg's vtable slot 12 (OnPendingDestroy,
   fBase_c's empty one): Coop_Spawn points that slot at Coop_EggPendingDestroy,
   which finds the 0x41 system the burst has just pushed at the head of the
   active list (age 0: not updated, no particle yet) at the egg's position. */
#include "Particle__System.h"
#include "ParticleIds.h"
typedef void (*CoopPendFn)(daYegg_c *);
static CoopPendFn sEggPendOrig;
/* one per colour (k - 1: red, blue, yellow) */
static Particle::SystemDefinition sRedShard[3];
static u32 sRedShardData[3][0x38 / 4]; /* the definition's header record */
static u32 sRedShardRamp[3][0xc / 4];  /* its colour ramp (flags bit 9) */
static Particle::SystemDefinition *Coop_RedShardDef(const Particle::SystemDefinition *g, int k) {
    const u32 *src = (const u32 *)(const void *)g->data;
    u16 *h;
    int i;
    /* rebuilt at each burst: behaviors lives in this stage's particle heap */
    k--;
    for (i = 0; i < 0x38 / 4; i++)
        sRedShardData[k][i] = src[i];
    h = (u16 *)(void *)sRedShardData[k];
    h[0x12 / 2] = Coop_ColOf(h[0x12 / 2], k + 1); /* the base colour */
    sRedShard[k] = *g;
    sRedShard[k].data = (Particle::SystemDefinition::Data *)(void *)sRedShardData[k];
    if (g->optionalB != 0) {
        src = (const u32 *)g->optionalB;
        for (i = 0; i < 0xc / 4; i++)
            sRedShardRamp[k][i] = src[i];
        h = (u16 *)(void *)sRedShardRamp[k];
        h[0] = Coop_ColOf(h[0], k + 1); /* startColor */
        h[1] = Coop_ColOf(h[1], k + 1); /* endColor */
        sRedShard[k].optionalB = sRedShardRamp[k];
    }
    return &sRedShard[k];
}
static void Coop_EggPendingDestroy(daYegg_c *e) {
    Particle::Manager *m;
    Particle::SystemDefinition *g;
    Particle::System *s;
    int i, k;
    if (sEggPendOrig != 0)
        sEggPendOrig(e);
    if (gParticleControl == 0 || (m = gParticleControl->mManager) == 0 ||
        m->mNumDefinitions <= kPtclYoshiEggBreakC || (k = Coop_EggIsRed(e)) == 0)
        return;
    g = &m->mDefinitions[kPtclYoshiEggBreakC];
    for (s = m->mActiveSystems.head, i = 0; s != 0 && i < 4; s = s->next, i++) {
        if (s->mDefinition == g && s->age == 0 && s->position.x == e->mPos.x >> 3 &&
            s->position.y == e->mPos.y >> 3 && s->position.z == e->mPos.z >> 3) {
            s->mDefinition = Coop_RedShardDef(g, k);
            return;
        }
    }
}
static void Coop_EggHook(dActor_c *o) { /* daYegg_c's vtable (ov002 .data, reloaded with it) */
    CoopPendFn *vt = *(CoopPendFn **)(void *)o;
    if (vt[12] != Coop_EggPendingDestroy) {
        sEggPendOrig = vt[12];
        vt[12] = Coop_EggPendingDestroy;
    }
}

/* The minimap's player icons (dMap_c::Render). Co-op loads the VS icon sheet
   (arc0 0x8000) at sub OBJ +0x2000 (tiles 0x100..0x1ff, 2D mapping): its
   player icons are Yoshis coloured per AID wearing cap f (3: none). A real
   Yoshi keeps them. A real Mario, Luigi or Wario gets the story minimap icon
   (MM_PLAYER_ICONS, dMap_c::Render's own story choice), whose tiles are in
   the story sheet (0x0229) only: Coop_LoadStoryHeads copies them into tiles
   the VS sheet leaves empty and no level sprite uses:
     Mario head 0x180 (4x4) and the three no-cap hairs 0x192 (10x2): in place;
     Luigi + Wario heads 0x184 (8x4) -> 0x109: drawn with tile - 0x7b
     (0x184, 0x188 and the no-cap lower halves 0x1c4, 0x1c8).
   No room for the story cross-cap overlays (Mario in Luigi's cap...): the
   VS cap of that colour (0x100 + 3f, rows 14/15) is drawn at their place.
   Colours: each one's own VS row (Coop_MapPlayerIcon; the life icon too,
   Coop_FixStarSelIconX), the other's. The other's icon (small): the story has none, the big one at
   half size. */
#include "OAM.h"
#include "OamAttr.h"
#include "Memory.h"
extern "C" void DecompressLZ16(void *src, void *dst);
/* An OAM entry's size in pixels: square 8 16 32 64; wide 16 32 32 64 by 8 8 16 32; tall the other way */
static void Coop_ObjSize(const OamAttr *a, int *w, int *h) {
    int sh = (a->attr0 >> 14) & 3, sz = (a->attr1 >> 14) & 3;
    *w = 8 << sz;
    *h = *w;
    if (sh == 1 || sh == 2) {
        int lo = sz < 2 ? 8 : sz == 2 ? 16 : 32, hi = sz == 0 ? 16 : sz == 3 ? 64 : 32;
        *w = sh == 1 ? hi : lo;
        *h = sh == 1 ? lo : hi;
    }
}
/* The story sheet's player icons, kept here (the VS sheet holds the sub OBJ
   tiles): heads r4-7 c0-11 (48 tiles), caps worn by another r0-3 c9-17 (36),
   no-cap hairs r4-5 c18-27 (20). */
static u16 sMmStory[104 * 16];
static u8 sMmStoryOk;
static u32 sMmKey[4], sMmSig[4]; /* each area's (Coop_MapPlayerIcon) */
static int Coop_MmTile(int t) { /* its index in sMmStory, -1 */
    int r = (t - 0x100) >> 5, c = t & 31;
    if (r >= 4 && r < 8 && c < 12)
        return (r - 4) * 12 + c;
    if (r >= 0 && r < 4 && c >= 9 && c <= 17)
        return 48 + r * 9 + c - 9;
    if (r >= 4 && r < 6 && c >= 18 && c <= 27)
        return 84 + (r - 4) * 10 + c - 18;
    return -1;
}
/* the castle key's map icon (dim and bright): the VS sheet co-op shows has
   none, its tiles 0x112.. are blank; the story sheet's key, in VS palette
   row 15's gold ramp (the VS star's), dim at 0x112, bright at 0x116 */
#include "OamAttr.h"
static void Coop_KeyIcon(const u16 *s) {
    static const u8 dim[7] = {0, 1, 12, 10, 9, 8, 7}, hi[7] = {0, 2, 12, 12, 13, 13, 14};
    static const u16 tl[4] = {0x112, 0x113, 0x132, 0x133};
    volatile u16 *obj = (volatile u16 *)0x06600000;
    int i, k, n;
    for (i = 0; i < 4; i++) {
        for (k = 0; k < 16; k++) {
            u16 v = s[(tl[i] - 0x100) * 16 + k], a = 0, b = 0;
            for (n = 0; n < 16; n += 4) {
                int c = (v >> n) & 15;
                if (c > 6)
                    c = 0;
                a |= (u16)(dim[c] << n);
                b |= (u16)(hi[c] << n);
            }
            obj[tl[i] * 16 + k] = a;
            obj[(tl[i] + 4) * 16 + k] = b;
        }
    }
    OAM::MM_STAR_KEYS[0]->attr2 = 0xf112;
    OAM::MM_STAR_KEYS[1]->attr2 = 0xf116;
}
static void Coop_LoadStoryHeads(void) {
    void *h;
    u16 *s;
    int i, k, t;
    sMmKey[0] = sMmKey[1] = sMmKey[2] = sMmKey[3] = 0; /* (a new VS sheet: drawn again) */
    if (!Coop_GetSync()->storyPalOk)
        return;
    h = LoadFile(0x0229); /* d_2d_btm_icon_ncg.bin: the story sheet (LZ, 0x2000 bytes) */
    if (h == 0)
        return;
    s = (u16 *)Memory::Allocate(0x2000);
    if (s != 0) {
        DecompressLZ16(h, s);
        for (t = 0x100; t < 0x200; t++)
            if ((i = Coop_MmTile(t)) >= 0)
                for (k = 0; k < 16; k++)
                    sMmStory[i * 16 + k] = s[(t - 0x100) * 16 + k];
        sMmStoryOk = 1;
        Coop_KeyIcon(s);
        Memory::Deallocate(s);
    }
    Deallocate(h);
}
extern "C" void Coop_StatsDraw(void);
static void Coop_VsPalLoad(void);
extern "C" void Coop_FixLifeIconHeads(void) {
    Coop_FixLifeIcon();
    Coop_VsPalLoad();
    Coop_LoadStoryHeads();
    Coop_NetLoad(); /* the link icon's tiles (coop_net.cpp) */
}
/* Each non-Yoshi player's icon, made here: the story icon of what it is and
   wears (MM_PLAYER_ICONS: the head in its own story row, a cap worn from
   another in that one's row) drawn into one 32x32 sprite of one palette row,
   its own VS row: its character's story colours, the cap's colours in the
   indices its head icons leave unused (a colour the row has already is
   shared; none left: the nearest). So every character in every cap (and
   none) shows in its colours with one row a player, whoever else is there.
   Areas, one a non-Yoshi in slot order (one character a player: three at
   most): 4x4 tiles the VS sheet leaves blank (and the key, the stats glyphs
   do not use): 0x180, 0x10d, 0x109, 0x190. */
static const u16 sMmArea[4] = {0x180, 0x10d, 0x109, 0x190};
static u8 sMmPx[32 * 32];
static u16 sMmPal[4][16]; /* each area's row */
static u16 sMmUse[3];     /* the story indices each character's own icons use (0: not known yet) */
static u16 Coop_MmUse(int ch) { /* its four icons' head pieces (its own row) */
    int f, n, k, w, h, xx, yy;
    u16 u = 1;
    if (sMmUse[ch] != 0)
        return sMmUse[ch];
    for (f = 0; f < 4; f++) {
        const OamAttr *s = OAM::MM_PLAYER_ICONS[ch * 4 + f];
        for (n = 0; n < 3; n++) {
            int t = s[n].attr2 & 0x3ff;
            if ((s[n].attr2 >> 12) == 10 + ch) {
                Coop_ObjSize(&s[n], &w, &h);
                for (yy = 0; yy < h; yy++)
                    for (xx = 0; xx < w; xx++) {
                        int m = Coop_MmTile(t + (yy >> 3) * 32 + (xx >> 3));
                        if (m >= 0)
                            u |= (u16)(1 << ((sMmStory[m * 16 + (yy & 7) * 2 + ((xx & 7) >> 2)] >> ((xx & 3) * 4)) & 15));
                    }
            }
            if (s[n].attr3 == 0xffff)
                break;
        }
    }
    return sMmUse[ch] = u;
}
static int Coop_MmNear(const u16 *pal, u16 c) {
    int j, best = 1, bd = 0x7fffffff;
    for (j = 1; j < 16; j++) {
        int dr = (int)(pal[j] & 31) - (int)(c & 31), dg = (int)((pal[j] >> 5) & 31) - (int)((c >> 5) & 31),
            db = (int)((pal[j] >> 10) & 31) - (int)((c >> 10) & 31), d = dr * dr + dg * dg + db * db;
        if (d < bd) {
            bd = d;
            best = j;
        }
    }
    return best;
}
static void Coop_MmCompose(int area, const OamAttr *s, int own, const u16 *story) {
    volatile u16 *obj = (volatile u16 *)0x06600000;
    u16 *pal = sMmPal[area], use = Coop_MmUse(own), taken;
    static u8 ownpx[32 * 32]; /* (a pixel of the head's own colours) */
    u8 map[3][16];
    int n, k, w, h, xx, yy;
    MI_CpuClear8(sMmPx, sizeof(sMmPx));
    MI_CpuClear8(ownpx, sizeof(ownpx));
    MI_CpuFill8(map, 0xff, sizeof(map));
    for (k = 0; k < 16; k++)
        pal[k] = story[own * 16 + k];
    taken = use;
    for (n = 0; n < 2 && s[n].attr3 != 0xffff; n++)
        ;
    for (k = n; k >= 0; k--) { /* the last entry is the bottom one */
        int t = s[k].attr2 & 0x3ff, row = (s[k].attr2 >> 12) - 10, mine;
        int ax = s[k].attr1 & 0x1ff, ay = s[k].attr0 & 0xff;
        if (row < 0 || row > 2)
            row = own;
        mine = row == own;
        Coop_ObjSize(&s[k], &w, &h);
        if (ax >= 0x100)
            ax -= 0x200;
        if (ay >= 0x80)
            ay -= 0x100;
        for (yy = 0; yy < h; yy++)
            for (xx = 0; xx < w; xx++) {
                int cx = ax + 16 + xx, cy = ay + 16 + yy, m = Coop_MmTile(t + (yy >> 3) * 32 + (xx >> 3)), v, j;
                if (m < 0 || cx < 0 || cx >= 32 || cy < 0 || cy >= 32)
                    continue;
                v = (sMmStory[m * 16 + (yy & 7) * 2 + ((xx & 7) >> 2)] >> ((xx & 3) * 4)) & 15;
                if (v == 0 || (!mine && ownpx[cy * 32 + cx])) /* (the head's own colours above the cap) */
                    continue;
                if (mine)
                    j = v;
                else if ((j = map[row][v]) == 0xff) { /* a cap colour: one the row has, a free index, the nearest */
                    u16 c = story[row * 16 + v];
                    for (j = 1; j < 16 && pal[j] != c; j++)
                        ;
                    if (j == 16) {
                        for (j = 15; j >= 1 && (taken >> j & 1); j--)
                            ;
                        if (j >= 1) {
                            pal[j] = c;
                            taken |= (u16)(1 << j);
                        } else
                            j = Coop_MmNear(pal, c);
                    }
                    map[row][v] = (u8)j;
                }
                sMmPx[cy * 32 + cx] = (u8)j;
                ownpx[cy * 32 + cx] = (u8)mine;
            }
    }
    for (yy = 0; yy < 32; yy++)
        for (xx = 0; xx < 32; xx += 4) {
            const u8 *q = &sMmPx[yy * 32 + xx];
            obj[(sMmArea[area] + (yy >> 3) * 32 + (xx >> 3)) * 16 + (yy & 7) * 2 + ((xx & 7) >> 2)] =
                (u16)(q[0] | q[1] << 4 | q[2] << 8 | q[3] << 12);
        }
}
static u32 Coop_MmSig(int area) { /* (the VS sheet loaded again over it: its tile r1 c1) */
    volatile u32 *t = (volatile u32 *)(0x06600000 + (sMmArea[area] + 33) * 32);
    u32 v = 0;
    int k;
    for (k = 0; k < 8; k++)
        v = v * 31 + t[k];
    return v;
}
/* Palette rows: aid a's VS Yoshi row is 13 (aid 0) or 9 + a (Coop_FixLifeIcon).
   A non-Yoshi's icon goes in its own VS row (its Yoshi icon is not shown),
   its composed colours (Coop_MmCompose); a Yoshi's row gets its VS colours
   back each frame (another console's player may have been a Mario in it).
   Our row is the life icon's too (Coop_FixStarSelIconX: sMmOur, the same
   story colours where the head icons use them). */
static u16 sMmOur[16];
static u8 sMmOurOk; /* sMmOur is our non-Yoshi's row this level */
static u16 sVsPal[4][16]; /* rows 10..13 as Coop_FixLifeIcon leaves them */
static u8 sVsPalOk;
static int Coop_VsRow(int aid) { return (aid & 3) == 0 ? 13 : 9 + (aid & 3); }
static void Coop_VsPalLoad(void) { /* (d_2d_battle_btm_icon_ncl.bin, rows 9..15: d_meter loads it in co-op) */
    u16 *h = (u16 *)LoadFile(0x8001);
    int r, i;
    if (h == 0)
        return;
    for (r = 10; r <= 13; r++)
        for (i = 0; i < 16; i++)
            sVsPal[r - 10][i] = h[(r - 9) * 16 + i];
    for (r = 10; r <= 13; r++) { /* (Coop_FixLifeIcon's cap colours) */
        sVsPal[r - 10][14] = r == 10 ? 0x1a9f : 0x053f;
        sVsPal[r - 10][15] = r == 10 ? 0x3b5f : 0x323f;
    }
    sVsPalOk = 1;
    Deallocate(h);
}
static int Coop_MmShown(int s) { /* slot s's player may be on this map */
    if (gPlayers[s] == 0)
        return 0;
    if (s == 0)
        return 1;
    if (Coop_Native() && !Coop_NativeRunning())
        return 0;
    return !sFour || Coop_NsHasSlot(s);
}
static void Coop_RowPut(int row, const u16 *pal) {
    volatile u16 *sub = (volatile u16 *)(0x05000600 + row * 32);
    int k;
    for (k = 0; k < 16; k++)
        sub[k] = pal[k];
}
void Coop_MapPlayerIcon(int slot, int x, int y, int big) {
#if COOP_PERF
    if (slot == 0 && big)
        Coop_PerfDraw();
#endif
    if (big)
        Coop_NetDraw(); /* the link icon (coop_net.cpp) */
#if COOP_STATS
    if (slot == 0 && big)
        Coop_StatsDraw(); /* FPS and PING under the lives (coop_stats.cpp) */
#endif
    daPly_c *p = gPlayers[slot];
    CoopSync *sy = Coop_GetSync();
    /* the character it really is (mCharacter) and the cap it wears (param1) */
    int ch = p->mCharacter & 3, form = p->param1 & 3, aid = Coop_ColorAid(slot) & 3, nocap, row;
    int heads, area, s;
    OamAttr l[1];
    u32 key;
    if (slot != 0 && Coop_Native() && !Coop_NativeRunning())
        return; /* the other player is elsewhere (hidden here) */
    area = 0; /* the non-Yoshis before it */
    for (s = 0; s < slot; s++)
        if (Coop_MmShown(s) && (gPlayers[s]->mCharacter & 3) != 3)
            area++;
    heads = sy->storyPalOk && sMmStoryOk && area < 4;
    {   /* (log 62 on a change: what the icon shows) */
        static u8 sMapLast[COOP_MAX_PLAYERS];
        u8 v = (u8)(0x80 | ch << 4 | form << 2 | heads);
        if (sMapLast[slot & 3] != v) {
            sMapLast[slot & 3] = v;
            Coop_Log(62, slot, ch * 10 + form, heads);
        }
    }
    if (ch == 3 || !heads) {
        /* a Yoshi: its VS head in its colour, with the cap it wears (3: none);
           (no story heads loaded: the same for the others) */
        if (sVsPalOk)
            Coop_RowPut(Coop_VsRow(aid), sVsPal[Coop_VsRow(aid) - 10]);
        if (slot == 0)
            sMmOurOk = 0;
        OAM::RenderSub(big ? OAM::MM_VS_PLAYER_ICONS[aid * 4 + form] : OAM::MM_VS_PLAYER_ICONS_S[aid * 4 + form], x, y, -1, 2);
        return;
    }
    /* The story's icon, composed (Coop_MmCompose), in its own VS row */
    nocap = p->HasNoCap() != 0;
    row = Coop_VsRow(aid);
    key = 0x80000000u | (u32)slot << 8 | (u32)ch << 4 | (u32)form << 2 | (u32)nocap;
    if (sMmKey[area] != key || sMmSig[area] != Coop_MmSig(area)) {
        Coop_MmCompose(area, OAM::MM_PLAYER_ICONS[nocap ? ch * 4 + 3 : ch * 4 + form], ch, sy->storyPal);
        sMmKey[area] = key;
        sMmSig[area] = Coop_MmSig(area);
    }
    Coop_RowPut(row, sMmPal[area]);
    if (slot == 0) {
        Coop_Cpy(sMmPal[area], sMmOur, sizeof(sMmOur));
        sMmOurOk = 1;
    }
    l[0].attr0 = 0x00f0;
    l[0].attr1 = 0x81f0; /* 32x32 at -16, -16 */
    l[0].attr2 = (u16)(row << 12 | sMmArea[area]);
    l[0].attr3 = 0xffff;
    if (big)
        OAM::RenderSub(l, x, y, -1, 2);
    else
        OAM::Render(1, l, x, y, -1, 2, 0x1555, 0x1555, 0, -1); /* 3/4: 24 px */
}
/* Every frame (Coop_FixStarSelIcon, mods/wbt_context.cpp): the shown
   character's life icon colours. Yoshi: this player's VS row p (the star
   select reloads the story palettes: row p back); Mario, Luigi, Wario: their
   story row, in row p on both engines, which their icons are given (it was
   row 11: aid 2's VS row with four players, a blue Yoshi in a Mario's colours). */
extern "C" u8 sWbtBssTail[];
extern "C" OamAttr gLifeIconWario[], gLifeIconMario[], gLifeIconLuigi[];
#if COOP_DEBUG
static void Coop_LabTick(void);
#endif
extern "C" void Coop_FixStarSelIconX(void) {
    int i, p = sWbtBssTail[0x20], ch, star;
    CoopSync *sy = Coop_GetSync();
#if COOP_DEBUG
    Coop_LabTick(); /* (every frame, every scene: the lab's mailbox) */
#endif
    star = gCurrentScene != 0 && *(u16 *)((u8 *)gCurrentScene + 0xc) == 4;
    if (!star && gPlayers[0] == 0)
        return; /* (menus: not our palettes) */
    if (p < 10 || p > 13)
        return;
    ch = gPlayers[0] != 0 && !star ? gPlayers[0]->mCharacter & 3 : gSaveBlock.file.mCharacter & 3;
    if (ch == 3) {
        if (star)
            for (i = 0; i < 8; i++)
                ((volatile u32 *)(0x05000200 + p * 32))[i] = ((u32 *)(sWbtBssTail + 0))[i];
        return;
    }
    if (!sy->storyPalOk)
        return;
    for (i = 0; i < 16; i++) /* (in a level: the minimap's row, the same where the head uses it) */
        ((volatile u16 *)(0x05000600 + p * 32))[i] = ((volatile u16 *)(0x05000200 + p * 32))[i] =
            !star && sMmOurOk ? sMmOur[i] : sy->storyPal[ch * 16 + i];
    {
        OamAttr *l = ch == 0 ? gLifeIconMario : ch == 1 ? gLifeIconLuigi : gLifeIconWario;
        for (i = 0; i < 4; i++)
            l[i].attr2 = (u16)((l[i].attr2 & 0x0fff) | (p << 12));
    }
}

/* ---- Doors under native sync (daDoor_c, ov100) ----
   The retail door serves gPlayers[gLocalPlayerId] only
   (CalculateRelativePlayerPos), so a player went through a door on its own
   console only: there the door's TryOpenDoor put it in NoControl kind 7
   (CanEnterDoor: the push/pull animation on root motion, no ground or body
   collision), PlacePlayer snapped it 100 units from the door and the swing's
   end gave it the far room (mAreaId). Its copy on the other console never got
   any of it: it walked on with its inputs, a puppet of the truths
   (Coop_NsFix hold) until its owner's door sequence ended, and drifted.
   A plain door (no star, key or character left to settle: those stay this
   console's player's, as before) now takes whichever player is in front of
   it first, by aid, on every console alike, and stays with it to the end of
   the swing. The other player's swing leaves this console's view alone: its
   camera bits 0xc00, the rooms shown (put back at the end), ChangeArea and
   GoBehindPlayer. pad_146[0] is 1 while the door swings for gPlayers[1]
   (actors are zeroed at birth; bits 4-5: the slot - 1 it swings for, the
   4-player mode's 2 and 3), pad_146[1] which of its two rooms were showing
   before. Returns 1 to run the retail Behavior (this console's player), 2 when
   the door was run here. Log 73: F, 1 opened / 2 done / 3 dropped, the area.
   The character doors (mKeyModelIdx 1..3, and the white one, 5) too, once
   unlocked and with no character intro running (the latch): their variant
   (the reserved door, Coop_CharDoors, is the white one) is set from the
   passing player and the other one, both consoles alike; for the other
   player St_CharChange_Main runs here (Coop_DoorChange: the swap through
   Coop_SetPeerChar, without our 2D sounds and music) and then the swing out. */
#include "daDoor_c.h"
#include "Sound.h"
extern "C" char sCharChangeState[]; /* the character change */
extern "C" char sUnlockingWithStarState[], sUnlockingWithKeyState[]; /* unlocking with a star / a key */
extern "C++" unsigned char NumStars(void);
extern "C" u8 sKeyModelCharacters[];   /* by mKeyModelIdx - 1: the character behind the door */
extern "C" unsigned char DecIfAbove0_Byte(unsigned char *);
extern "C" void Vec3_Sub(Vector3 *, const Vector3 *, const Vector3 *); /* (math/CalcLib.h: its Vec3_Dist clashes with ours) */
extern "C" void Vec3_RotateYAndTranslate(Vector3 *, const Vector3 *, short, const Vector3 *);
extern "C" char sStayClosedState[], sOpenCloseState[]; /* closed / swinging */
extern "C" char sTalkingToPlayerState[], sWaitState[]; /* our player's message / its music's end */
extern "C" s8 gDoorVariantTable[]; /* DoorVariantInfo[19], 16 bytes: starsNeeded +8, keyIndex +9, flagShift +0xa */
extern "C" u8 gDoorCharacterIntroActive;   /* the character-intro latch */
extern "C++" Vector3 gZeroVector3;
extern "C++" void HideArea(int idx);
extern "C++" s8 gCurrentAreaId;
extern "C++" void PlayBank3SoundAtPosition(unsigned int a, const Vector3 *b);
extern daPly_c::State St_NoControl; /* St_NoControl */
extern SharedFilePtr gPowerStarGetAnimationFile, gPowerStarSwimGetAnimationFile; /* the star's pose (under water) */
/* The other player's star (Coop_StarOther): what StateCollectBegin/Hold/Talk
   show of it, nothing else (no sound object, camera, music, message, save,
   particles): on the player, at scale 1 (3 mega), the pose playing, while
   the player is in that dance's no-control state; then it goes (or after
   5 s if the dance never comes, or when the session ends). */
static int Coop_StarPup(daStar_c *s) {
    daPly_c *q = Coop_OtherSlot(s->mPlayer) ? s->mPlayer : 0; /* (the other player it was taken by) */
    int on = Coop_NativeRunning() && q != 0 && s->mPlayer == q && q->IsInNoControlKind(sStarPupK);
    CamBits(s) = 0;
    s->mdCc_c.Clear();
    if (!on) {
        if (sStarPupOn || ++sStarPupT > 300 || !Coop_NativeRunning() || q == 0 || s->mPlayer != q) {
            sStarPup = 0;
            s->mBits.visible = 0;
            s->MarkForDestruction();
        }
        return 2;
    }
    if (!sStarPupOn) {
        sStarPupOn = 1;
        s->mBits.visible = 1;
        s->mBits.collectedModel = 0;
        s->mBits.noSpin = 1;
        s->mAngle.x = 0;
        s->mScale.x = s->mScale.y = s->mScale.z = q->mIsMega ? 0x3000 : 0x1000;
        s->StopMotion();
        s->mAnmModel1.SetAnim((BCA_File *)(q->mIsUnderwater ? gPowerStarSwimGetAnimationFile : gPowerStarGetAnimationFile).filePtr,
                              0x40000000, 0x1000, 0);
    }
    s->mPos = q->mPos;
    s->mPrevAngle.y = q->mAngle.y;
    s->mAnmModel1.Advance();
    s->UpdateModelMatrix();
    return 2;
}
/* The door's save bit, from the first frame of its unlock (retail: the
   last), whoever unlocks it: the other player cannot find it locked again
   while the unlock still plays, nor after a session that ends mid-way */
static void Coop_DoorFlag(daDoor_c *d) {
    const s8 *e = gDoorVariantTable + (d->param1 << 4);
    if (d->mState == (void *)sUnlockingWithStarState)
        gSaveBlock.file.flags1 |= 0x8000u << e[0xa];
    else if (d->mState == (void *)sUnlockingWithKeyState)
        gSaveBlock.file.flags1 |= 0x100u << e[0xa];
}
/* The other player missed the door's start here (a puppet of its truths,
   Coop_NsFix hold: here it was not walking or waiting when it reached the
   door): its owner has it in no control and our run did not at the same
   frame. Its unlock starts here now (its star or key, the door's save bit),
   later than there. */
static int Coop_DoorLate(daPly_c *pl, int kind) {
    const CoopNsMem *pm = Coop_NsMemOf(pl->mPlayerNo);
    const CoopLsOwn *t, *h;
    if (pm == 0)
        return 0;
    t = &pm->rx;
    h = &pm->hist[t->f & 15];
    if (Coop_Uf(t->f) < 0 || h->f != t->f || t->st != (u32)&St_NoControl || h->st == t->st ||
        (u32)pl->mState == t->st || t->anim != (kind == 0xe ? 0x92 : 0x93)) /* (its unlock's own animation) */
        return 0;
    if (kind == 0xe)
        pl->mStateArg = 0; /* TryTalkToDoor(0) */
    if (pl->SetNoControlState((u8)kind, -1, 0) == 0)
        return 0;
    Coop_Log(73, sNs.F, 5, kind);
    return 1;
}
/* What a door asks of the other player is its console's: its star count
   (the truths' spare byte from COOP_NS_VF on, Coop_NsPublish; ours till
   then). A held player's state is not its owner's: it decides nothing
   (Coop_DoorStep, Coop_GateStep), its truths do. (coop_door.cpp too) */
extern "C" int Coop_DoorStars(int slot) { /* (slot: the other player's gPlayers slot) */
    const CoopNsMem *pm = Coop_NsMemOf(slot);
    return pm != 0 && Coop_Uf(pm->rx.f) >= COOP_NS_VF ? (int)pm->rx.pad : (int)NumStars();
}
extern "C" int Coop_DoorHeld(int slot) {
    const CoopNsMem *pm = Coop_NsMemOf(slot);
    return pm != 0 && pm->stDiff >= 2;
}
/* The held other player's newest truth (coop_cannon.cpp): its state, 0 when
   not held; its position, its step (0xff: not sent) */
extern "C" u32 Coop_HeldTruth(int slot, Vector3 *pos, u8 *step) {
    const CoopNsMem *pm = Coop_NsMemOf(slot);
    const CoopLsOwn *t;
    const CoopNsV *v;
    if (pm == 0)
        return 0;
    t = &pm->rx;
    v = &pm->rxv[t->f & 15];
    if (!Coop_NativeRunning() || sNs.F <= COOP_LS_MEET || pm->stDiff < 2 || Coop_Uf(t->f) < 0)
        return 0;
    pos->x = t->x; pos->y = t->y; pos->z = t->z;
    *step = v->f == t->f ? (u8)(v->step & 15) : 0xff;
    return t->st;
}
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
extern "C" int Coop_NsHasSlot(int slot) {
    if ((u32)slot < COOP_MAX_PLAYERS) /* (Coop_NsMemOf's own test) */
        return slot == 0 || (COOP_HOT.run && COOP_HOT.mem[slot] != 0);
    return COOP_HOT.run && Coop_NsMemOf(slot) != 0;
}
#pragma section ITCM end
extern "C" s32 Coop_DoorFrame(void) {
    return Coop_NativeRunning() && sNs.F > COOP_LS_MEET ? sNs.F : -1;
}
/* A plain or character door the other player went through on its console
   and not here (held, or met mid-way): its truth plays the push or pull
   (no control kind 7, anims 140/141) by this door. It goes in now, the door
   and its animation as far along as there: parked first (no control kind
   0x13, the big-door flag), the step CanEnterDoor takes from any state. */
static int Coop_DoorLateIn(daDoor_c *d, daPly_c *pl, void *st) {
    const CoopNsMem *pm = Coop_NsMemOf(pl->mPlayerNo);
    const CoopLsOwn *t, *h;
    dExtAnm2Model_c *body;
    Vector3 tp;
    s32 n, fr, end;
    if (pm == 0)
        return 0;
    t = &pm->rx;
    h = &pm->hist[t->f & 15];
    n = sNs.F - 1 - Coop_Uf(t->f);
    if (Coop_Uf(t->f) < 0 || h->f != t->f || t->st != (u32)&St_NoControl || h->st == t->st ||
        (u32)pl->mState == t->st || (t->anim != 140 && t->anim != 141) || n < 0 || n > 15)
        return 0;
    tp.x = t->x; tp.y = t->y; tp.z = t->z;
    if (Vec3_Dist(&tp, &d->mPos) > (200 << 12))
        return 0; /* another door's */
    pl->SetNoControlState(0x13, -1, 1);
    pl->mIsOpeningBigDoor = 1;
    if (d->TryOpenDoor(st, pl) == 0) {
        pl->mIsOpeningBigDoor = 0; /* (St_NoControl_Main: back to the walk) */
        return 0;
    }
    fr = ((s32)t->afr << 8) + (n << 12);
    end = ((s32)d->mModel.GetFrameCount() - 1) << 12;
    if (fr > end)
        fr = end;
    d->mModel.currFrame = fr;
    body = pl->mModels.mBodyModels[pl->GetBodyModelID(pl->param1 & 0xff, 0)];
    if (body && (u32)(t->anim << 2) == pl->mCharFileBase)
        body->currFrame = fr;
    Coop_Log(73, sNs.F, 6, n);
    return 1;
}
/* CalculateRelativePlayerPos for any player: its offset in the door's frame, in mScale */
static void Coop_DoorRel(daDoor_c *d, daPly_c *p) {
    Vector3 v;
    Vec3_Sub(&v, &p->mPos, &d->mPos);
    Vec3_RotateYAndTranslate(&d->mScale, &gZeroVector3, (short)-d->mAngle.y, &v);
}
/* St_StayClosed_Main would send anyone in front straight through (TryOpenDoor;
   a character door into St_CharChange) */
static int Coop_DoorPlain(daDoor_c *d) {
    const s8 *e = gDoorVariantTable + (d->param1 << 4);
    u32 f = gSaveBlock.file.flags1;
    if (gDoorCharacterIntroActive != 0)
        return 0;
    if (e[8] >= 0)
        return (f & (0x8000u << e[0xa])) != 0;
    if (e[9] >= 0)
        return (f & (0x100u << e[0xa])) != 0;
    return 1;
}
/* A character door's variant for the player passing it (Coop_CharDoors' rule,
   from the players themselves): the white door when the other one really is
   the character behind it */
static void Coop_DoorVariant(daDoor_c *d, daPly_c *pl, daPly_c *other) {
    int c = d->mKeyModelIdx - 1, s, taken;
    if (c < 0 || c > 2 || pl == 0)
        return;
    taken = other != 0 && other->mCharacter == c;
    for (s = 1; s < COOP_MAX_PLAYERS && sFour && Coop_NativeRunning(); s++) { /* (any other player of the session) */
        daPly_c *o = gPlayers[s];
        if (o != 0 && o != pl && Coop_NsMemOf(s) != 0 && o->mCharacter == c)
            taken = 1;
    }
    if (sFour && gPlayers[0] != 0 && gPlayers[0] != pl && gPlayers[0]->mCharacter == c)
        taken = 1;
    d->param1 = (taken && c != pl->mCharacter) ? 0xd : (u32)(c + 9);
}
/* the slot a door swings for (pad_146[0] != 0) */
static int Coop_DoorSlot(const daDoor_c *d) { return 1 + ((d->pad_146[0] >> 4) & 3); }
/* The rooms the other player's swing showed and this console did not: hidden again */
static void Coop_DoorRooms(daDoor_c *d) {
    s8 ax = (s8)d->mAngle.x, az = (s8)d->mAngle.z;
    if (!(d->pad_146[1] & 1) && ax != gCurrentAreaId)
        HideArea(ax);
    if (!(d->pad_146[1] & 2) && az != gCurrentAreaId)
        HideArea(az);
}
/* St_OpenClose_Main of a plain door (no latch, no mKeyModelIdx), for the other
   player: what its console runs, less this console's view */
static void Coop_DoorSwing(daDoor_c *d, daPly_c *pl) {
#if COOP_FIX_DOORMSG
    if (!daDoor_c::IsKuppaMsgBgmOver())
        daDoor_c::FadeOutKuppaMsgBgm(); /* (our player's message music, when the door left it for this: music only) */
#endif
    d->mModel.Advance();
    if (d->mModel.Finished() != 0) {
        d->mState = sStayClosedState; /* SetState: the closed door has no enter member */
        d->pad_146[0] = 0;
        pl->mAreaId = (s8)(d->mScale.z < 0 ? d->mAngle.x : d->mAngle.z);
        Coop_DoorRooms(d); /* not ChangeArea, nor the camera bits: ours */
        PlayBank3SoundAtPosition(d->param1 == 0x10 ? 7 : 5, &d->mCamSpacePos);
        Coop_Log(73, sNs.F, 2, pl->mAreaId);
    } else if (d->mKeyModelIdx != 0) {
        if (d->mModel.WillHitFrame((u16)(d->mModel.GetFrameCount() - 0x1c)) != 0) {
            /* (the camera bits: ours) its voice: the save's character on its console */
            if (d->param1 != 0xd)
                Sound::PlayCharVoice(pl->mCharacter, 0x21, d->mCamSpacePos);
            else
                pl->PlayMammaMiaSound();
        }
    } else if (d->mModel.WillHitFrame((u16)(d->mModel.GetFrameCount() - 0x18)) != 0) {
        if (gNextSublevel >= 0)
            d->mModel.speed = 0;
        /* not GoBehindPlayer: the camera follows our player */
    }
}
/* St_CharChange_Main (no latch) for the other player: once the door has shut
   behind it, its new character (the same frame as on its console), then out
   through the swing */
static void Coop_DoorChange(daDoor_c *d, daPly_c *pl) {
    d->mModel.Advance();
    if (d->mModel.Finished() == 0)
        return;
    if (d->mTimer == 0) {
        if (d->param1 != 0xd) {
            u32 ch = sKeyModelCharacters[d->mKeyModelIdx - 1];
            if (ch == pl->mCharacter) /* retail: the save's, its owner's own player there */
                ch = 3;
            Coop_SetPeerCharOf(pl->mPlayerNo, (int)ch); /* SetRealCharacter, our save and voices kept */
            sPeerCharFs[pl->mPlayerNo & (COOP_MAX_PLAYERS - 1)] = sNs.F;
        } else {
            d->mTimer = 64; /* (its 2D sound and music fade: ours) */
        }
        PlayBank3SoundAtPosition(d->param1 == 0x10 ? 7 : 5, &d->mCamSpacePos);
    }
    if (DecIfAbove0_Byte(&d->mTimer) == 0) {
        u32 cam = gCamera->mFlags & 0xc00;
        if (d->TryOpenDoor(sOpenCloseState, pl) != 0)
            gCamera->mFlags = (gCamera->mFlags & ~0xc00u) | cam;
        else
            d->mTimer += 1;
    }
}
/* St_StayClosed_Main's unlocks for the other player: a star door with stars
   enough (TryTalkToDoor: its star, its "unlocked" message, a talk whose box
   is its console's), a key door with its key (TryTalkToKeyDoor: the key
   spawned, the turn). The messages that keep a door shut ("N stars", "no
   key") and a character door's first unlock (the intro latch) stay its
   console's: 0. 1: done as there (started, or refused: nothing). */
static int Coop_DoorUnlock(daDoor_c *d, daPly_c *pl) {
    const s8 *e = gDoorVariantTable + (d->param1 << 4);
    u32 f = gSaveBlock.file.flags1;
    int held = Coop_DoorHeld(pl->mPlayerNo);
    if (e[8] >= 0) {
        if ((f & (0x8000u << e[0xa])) != 0 || Coop_DoorStars(pl->mPlayerNo) < e[8]) /* (its stars, not ours) */
            return 0;
        if ((!held && pl->TryTalkToDoor(0) != 0) || Coop_DoorLate(pl, 0xe))
            d->SetState(sUnlockingWithStarState, (int)pl);
        return 1;
    }
    if (e[9] < 0 || d->mKeyModelIdx != 0 || (f & (0x100u << e[0xa])) != 0 || (f & (2u << e[9])) == 0)
        return 0;
    if ((!held && pl->TryTalkToKeyDoor() != 0) || Coop_DoorLate(pl, 0xb))
        d->SetState(sUnlockingWithKeyState, (int)pl); /* its enter: PlacePlayer, the key */
    return 1;
}
static int Coop_DoorStep(dActor_c *a) {
    daDoor_c *d = (daDoor_c *)a;
    daPly_c *pl = 0;
    int aid, slot = 0, unl = 0, busy;
    if (((gLevelClearScreenActive | gVsExitScreenActive) & 0xff) != 0)
        return 1; /* BeforeBehavior's own gate stops it */
    Coop_DoorFlag(d);
    if (d->pad_146[0] != 0) {
        void *st = d->mState;
        int ds = Coop_DoorSlot(d);
        daPly_c *q = gPlayers[ds];
        if ((st == (void *)sOpenCloseState || st == (void *)sCharChangeState ||
             st == (void *)sUnlockingWithStarState || st == (void *)sUnlockingWithKeyState) && q != 0) {
            Coop_DoorRel(d, q);
            if (st == (void *)sCharChangeState) {
                Coop_DoorChange(d, q);
            } else if (st == (void *)sOpenCloseState) {
                Coop_DoorSwing(d, q);
            } else if (st == (void *)sUnlockingWithStarState) { /* then through (TryOpenDoor) */
                u32 cam = gCamera->mFlags & 0xc00;
                d->St_UnlockingWithStar_Main(q);
                gCamera->mFlags = (gCamera->mFlags & ~0xc00u) | cam;
            } else { /* then closed, unlocked: through from there */
                d->St_UnlockingWithKey_Main(q);
                if (d->mState == (void *)sStayClosedState)
                    d->pad_146[0] = (u8)(2 | (ds - 1) << 4); /* (next frame: through, from its parked step) */
            }
            return 2;
        }
        unl = (d->pad_146[0] & 15) == 2 && st == (void *)sStayClosedState ? ds : 0;
        d->pad_146[0] = 0;
    }
    /* (busy: showing our player its message, sTalkingToPlayerState then
       sWaitState till its music fades. That is this console's alone:
       elsewhere the door stays closed and serves whoever comes, so here
       too, COOP_FIX_DOORMSG; nothing for the other one: the retail state
       for ours goes on, 1) */
    busy = d->mState != (void *)sStayClosedState;
    if (!Coop_NativeRunning() || sNs.F <= COOP_LS_MEET ||
        (busy && !(COOP_FIX_DOORMSG && (d->mState == (void *)sTalkingToPlayerState ||
                                        d->mState == (void *)sWaitState))) ||
        gDoorCharacterIntroActive != 0)
        return 1; /* alone (the other a hidden puppet): the retail door */
    for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
        slot = Coop_SlotOfAid(aid);
        pl = gPlayers[slot];
        if (pl == 0 || (slot != 0 && Coop_NsMemOf(slot) == 0))
            continue; /* (a console not in the session: its hidden player) */
        Coop_DoorRel(d, pl);
        if (d->IsInFrontOfPlayer(pl) != 0)
            break;
    }
    if (aid == COOP_MAX_PLAYERS)
        return 1; /* nobody: the retail door (from gPlayers[0]) */
    Coop_DoorVariant(d, pl, sFour ? 0 : gPlayers[slot ^ 1]);
    if (slot == 0)
        return 1; /* ours first: the retail door, with its variant */
    if (!Coop_DoorPlain(d)) {
        d->pad_146[1] = (u8)((IsAreaShowing((s8)d->mAngle.x) ? 1 : 0) | (IsAreaShowing((s8)d->mAngle.z) ? 2 : 0));
        void *st0 = d->mState;
        if (Coop_DoorUnlock(d, pl)) {
            if (d->mState != st0) {
                d->pad_146[0] = (u8)(1 | (slot - 1) << 4);
                Coop_Log(73, sNs.F, 4, pl->mAreaId);
                return 2;
            }
            return busy ? 1 : 2;
        }
        Coop_DoorVariant(d, gPlayers[0], sFour ? 0 : gPlayers[1]); /* a message: our player's alone, as before */
        return 1;
    }
    {   /* the other player first (and only it, even when it cannot enter: the
           same as its own console, where the door looks at it alone) */
        u32 cam = gCamera->mFlags & 0xc00;
        u8 was = (u8)((IsAreaShowing((s8)d->mAngle.x) ? 1 : 0) | (IsAreaShowing((s8)d->mAngle.z) ? 2 : 0));
        void *to = d->mKeyModelIdx != 0 ? sCharChangeState : sOpenCloseState;
        if ((u32)pl->mState == (u32)&St_NoControl && unl != slot)
            return busy ? 1 : 2; /* parked in its door (CanEnterDoor's step 0x13): its console's, not again here
                         (but for its key unlock's end here: St_StayClosed_Main sends it through) */
        if ((!Coop_DoorHeld(pl->mPlayerNo) && d->TryOpenDoor(to, pl) != 0) || Coop_DoorLateIn(d, pl, to)) {
            gCamera->mFlags = (gCamera->mFlags & ~0xc00u) | cam;
            d->pad_146[0] = (u8)(1 | (slot - 1) << 4);
            d->pad_146[1] = was;
            Coop_Log(73, sNs.F, 1, pl->mAreaId);
        } else if (busy) {
            return 1;
        }
    }
    return 2;
}
/* The session ends: a door swinging for the other player (a puppet from now
   on) closes, so the retail swing does not finish it for ours (the star
   gates too, coop_door.cpp) */
extern "C" void Coop_GatesDrop(s32 F);
static void Coop_DoorsDropSlot(int slot);
#if COOP_FIX_TPSYNC
extern "C" void Coop_TpDrop(int slot); /* (coop_two.cpp) */
#endif
static void Coop_DoorsDrop(void) {
    Coop_GatesDrop(sNs.F);
    Coop_DoorsDropSlot(0);
}
/* (slot 0: every other player's) */
static void Coop_DoorsDropSlot(int slot) {
    dActor_c *a = 0;
#if COOP_FIX_TPSYNC
    {   /* (its warp request too; slot 0: everyone's) */
        int s;
        for (s = 0; s < COOP_MAX_PLAYERS; s++)
            if (slot == 0 || s == slot)
                Coop_TpDrop(s);
    }
#endif
    while ((a = dActor_c::FindWithActorID(353, a)) != 0) {
        daDoor_c *d = (daDoor_c *)a;
        if (d->pad_146[0] == 0 || (slot != 0 && Coop_DoorSlot(d) != slot))
            continue;
        d->pad_146[0] = 0;
        if (d->mState == (void *)sOpenCloseState || d->mState == (void *)sCharChangeState ||
            d->mState == (void *)sUnlockingWithStarState || d->mState == (void *)sUnlockingWithKeyState) {
            d->mState = sStayClosedState; /* (the retail ones would finish it on our player) */
            d->mModel.currFrame = 0;
            Coop_DoorRooms(d);
        }
        Coop_Log(73, sNs.F, 3, 0);
    }
}

/* ------------------------------------------------------------------------ */
/* The "YOU ARE" screen, in the live lobby (dScEntry_c, ENTRY 6, link mode 3):
   no scene replay, so the figures Coop_LobbyMario dressed stay as they are.
   "Touch to start" (UpdateRecruit; the guest's simulated START too) asks for
   the session start steps (sEntrySessionStartSteps: EnterSessionStart, the
   waiting screen 0x8409 with message 0x225 "One moment please...") after a
   20-tick delay, the solo YES for sEntrySoloStartSteps; Coop_EntryFrame hands
   that delay EntryPlayerSelectIntroSteps instead. Its enter step puts up the
   bottom screen: BG2 0x840a (or 0x980c outside English) with a 9x10-tile
   Yoshi head (rows 11..20, columns 11..19) in this player's VS row; a real
   Mario, Luigi or Wario gets the star select's big head over it instead
   (d_2d_player_select_*_8bit, the dScStarSel_c face); a real Yoshi keeps it.
   Top: the local figure raises its hand under the arrow (PlaySelectAnim) once
   the step is up. Coop_LobbyLink's START block then sets link mode 1, so
   Coop_IntroLink leaves for the adventure after its 60 frames. */
#include "dScEntry_c.h"
#include "dEntObj_c.h"
#include "nitro/gx/gx_bgcnt.h"
extern dGraph_c::callback_c *gGraphCallback;
extern dScEntry_c::StepSet sEntrySessionStartSteps; /* session start ("One moment please...") */
extern dScEntry_c::StepSet sEntrySoloStartSteps; /* solo start */
extern "C" int GetLocalPlayerId(void);
static u8 sIntroFace;     /* 1 + the character whose head is drawn, 0 none */
static u32 sEntryGcVt[6]; /* sEntryGraphCallback's vtable (header + 4 slots), slot 1 ours */

/* An ENTRY scene that is alive: dScEntry_c::InitResources registers
   sEntryGraphCallback, CleanupResources drops it (the scene pointer may still
   name a freed scene for a frame). */
static dScEntry_c *Coop_EntryScene(void) {
    fBase_c *sc = gCurrentScene;
    if (sc == 0 || sc->actorID != 6 || (void *)gGraphCallback != (void *)&sEntryGraphCallback)
        return 0;
    return (dScEntry_c *)(void *)sc;
}
static int Coop_SameStep(const dScEntry_c::Step *a, const dScEntry_c::Step *b) {
    return ((const u32 *)(const void *)a)[0] == ((const u32 *)(const void *)b)[0] &&
           ((const u32 *)(const void *)a)[1] == ((const u32 *)(const void *)b)[1];
}
/* ...on its "YOU ARE" step. */
static dScEntry_c *Coop_IntroScene(void) {
    dScEntry_c *s = Coop_EntryScene();
    if (s == 0 || !Coop_SameStep(&s->mBehaviorStep, &EntryPlayerSelectIntroSteps.behavior))
        return 0;
    return s;
}
/* Coop_LobbyLink's START block, in place of StartSceneFade(6) (same
   arguments): "YOU ARE" now if the delay above has not put it up yet; with
   no live lobby, the old replay. */
extern "C" void Coop_IntroInPlace(u32 scene, u32 param, u16 color) {
    dScEntry_c *s = Coop_EntryScene();
    if (s == 0) {
        dScene_c::StartSceneFade(scene, param, color);
        return;
    }
    if (Coop_IntroScene() == 0)
        s->SetSteps(&EntryPlayerSelectIntroSteps);
}
/* sEntryGraphCallback's slot 1 (RunGraphCallback1, after the scenes' Behavior and
   Render, before the OAM flush): the head, the star select's four 64x64
   8-bit sprites (OAM::PLAYER_SELECT_MARIO; the four share the sheet, so one
   order fits all three), centred on the Yoshi head's panel. The base
   GraphCallback1 just returns 1. (code, not a table) */
static int Coop_IntroGc1(void *self) {
    OamAttr l[4];
    (void)self;
    if (sIntroFace == 0 || Coop_IntroScene() == 0)
        return 1;
    l[0].attr0 = 0x20e8; l[0].attr1 = 0xc1d8; l[0].attr2 = 0x0240; l[0].attr3 = 0;
    l[1].attr0 = 0x20e8; l[1].attr1 = 0xc1e8; l[1].attr2 = 0x0244; l[1].attr3 = 0;
    l[2].attr0 = 0x20d8; l[2].attr1 = 0xc1d8; l[2].attr2 = 0x0200; l[2].attr3 = 0;
    l[3].attr0 = 0x20d8; l[3].attr1 = 0xc1e8; l[3].attr2 = 0x0204; l[3].attr3 = 0xffff;
    OAM::Render(true, l, 124, 128, -1, -1, 0x1000, 0x1000, 0, -1);
    return 1;
}
static void Coop_EntryVoice(dScEntry_c *s); /* (the end of this file) */
/* Coop_TickBody, every frame (the link step, after the frame's vblank). */
#include "nitro/gx/gx_load.h"
/* The star select's face (dScStarSel_c, scene 4): InitResources puts
   d_2d_player_select_yoshi_8bit_ncl (0x249, 256 colours) in sub OBJ ext
   palette slot 0, once. A red, blue or yellow Yoshi (colour aid 1-3) gets it
   again with its greens in its colour (Coop_ColOf), once per scene, under
   its fade-in. */
static u32 sStarSelUid;
static void Coop_StarSelFace(void) {
    fBase_c *sc = gCurrentScene;
    u16 *q;
    int i, k = Coop_ColorAid(0) & 3;
    if (sc == 0 || sc->actorID != 4 || sc->aliveState != 1 || sc->uniqueID == sStarSelUid)
        return;
    sStarSelUid = sc->uniqueID;
    if (!Coop_IsActive() || k == 0 || (gSaveBlock.file.mCharacter & 3) != 3)
        return;
    q = (u16 *)LoadFile(0x0249);
    if (q == 0)
        return;
    for (i = 0; i < 256; i++)
        q[i] = Coop_ColOf(q[i], k);
    DC_FlushRange(q, 0x200); /* the load is a DMA */
    GXS_BeginLoadOBJExtPltt();
    GXS_LoadOBJExtPltt(q, 0, 0x200);
    GXS_EndLoadOBJExtPltt();
    Deallocate(q);
}
extern "C" void Coop_EntryFrame(void) {
    dScEntry_c *s = Coop_EntryScene();
    fBase_c *sc = gCurrentScene;
    int c, i, k;
    Coop_StarSelFace();
    Coop_EntryVoice(s);
    if (s != 0 || sc == 0 || sc->actorID != 6) /* (not on a dying ENTRY scene) */
        Coop_LobbyMario();
    if (s == 0)
        return;
    /* "Touch to start": "YOU ARE" instead of "One moment please..." (and of
       the solo start, which waits for link mode 0). While the delay step
       runs, its pending set; past it, at once. */
    if (s->mPendingSteps == &sEntrySessionStartSteps || s->mPendingSteps == &sEntrySoloStartSteps) {
        if (Coop_SameStep(&s->mBehaviorStep, &EntryDelaySteps.behavior))
            s->mPendingSteps = &EntryPlayerSelectIntroSteps;
        else if (Coop_SameStep(&s->mBehaviorStep, &s->mPendingSteps->behavior))
            s->SetSteps(&EntryPlayerSelectIntroSteps);
    }
    if (Coop_IntroScene() == 0) {
        sIntroFace = 0;
        return;
    }
    /* Top: the local figure's hand-up under the arrow once every figure
       stands (what UpdatePlayerSelectIntro does on a child, and the host only
       25 frames into link mode 1: Coop_HostInIntro); repeats are no-ops. The
       step's own delay is held, so it never reaches its ready / go signal
       (the course select): Coop_IntroLink leaves first. */
    if (s->mEntObj != 0) {
        s->mEntObj->WalkPlayersToSlots();
        s->mEntObj->PlaySelectAnimWhenIdle(GetLocalPlayerId());
    }
    if (s->mStepDelay < 60)
        s->mStepDelay = 60;
    /* Bottom */
    sIntroFace = 0;
    c = Coop_MyLobbyChar();
    if (c < 0 || c > 2)
        return; /* not known yet, or a real Yoshi: the retail head */
    {
        u16 *scr = (u16 *)G2S_GetBG2ScrPtr();
        u16 blank = scr[10 * 32 + 11]; /* above the head: 0 (English), 0xc378 */
        if (scr[13 * 32 + 11] != blank) {
            /* The Yoshi head is up. The star select's face: LZ sheet at sub
               OBJ +0x4000 (char 0x200) as there; its 256 colours, which the
               star select puts in the sub OBJ extended palette (bank I: the
               entry scene's sub BG has it), in the plain sub OBJ palette (the
               lobby's sprites are gone with its icons and texts). */
            void *g = LoadFile(c == 0 ? 0x0244 : c == 1 ? 0x0242 : 0x0246);
            void *q = LoadFile(c == 0 ? 0x0245 : c == 1 ? 0x0243 : 0x0247);
            if (g != 0 && q != 0) {
                DecompressLZ16(g, (u8 *)G2S_GetOBJCharPtr() + 0x4000);
                for (i = 0; i < 256; i++)
                    ((volatile u16 *)0x05000600)[i] = ((const u16 *)q)[i];
                *(volatile u32 *)0x04001000 &= ~0x80000000u; /* DISPCNT_SUB: no OBJ ext palettes */
                for (k = 11; k <= 20; k++)
                    for (i = 11; i <= 19; i++)
                        scr[k * 32 + i] = blank;
            }
            if (g != 0)
                Deallocate(g);
            if (q != 0)
                Deallocate(q);
        }
        if (scr[13 * 32 + 11] != blank)
            return; /* (not loaded: the Yoshi head stays) */
    }
    {   /* Draw it from the graph callback's slot 1: Coop_Tick runs after the
           OAM flush, and the next frame's OAM::Reset would drop it. The vptr
           stays ours until ov075 is loaded again (its static init). */
        u32 **o = (u32 **)(void *)&sEntryGraphCallback;
        if (*o != &sEntryGcVt[2]) {
            for (i = 0; i < 6; i++)
                sEntryGcVt[i] = (*o)[i - 2];
            sEntryGcVt[3] = (u32)&Coop_IntroGc1;
            *o = &sEntryGcVt[2];
        }
    }
    sIntroFace = (u8)(c + 1);
}

/* The co-op lobby's link step (Link_Step case 3, in place of
   Coop_LobbyLink, which it runs first).
   Arrival: the second figure walks in on both consoles at about the same
   time. Coop_LobbyLink posts the player count (gLinkPostedPlayerCount, which session
   state 1, Session_SeatPostedPlayers, seats right after this step) as soon as the guest
   is linked, which on the host is while the guest still loads; here the
   count stays 1 until the guest has been in its own lobby (phase 1) for
   COOP_JOIN_HOLD frames on the host, and on the guest for its first
   COOP_JOIN_HOLD lobby frames (its fade-in), or until the host started.
   "Touch to start" (the recruit step, UpdateRecruit: the start icon's touch
   or START/SELECT, read the next frame from gPlayerInputRecords) only once every
   figure stands at its slot: none held back, the seated count the posted
   one, every figure idle (movement state 0, as "YOU ARE"'s hand-up asks) and
   aimed at its slot. A press held through the gate counts only once let go.
   Guest: its lobby draws slot 0 at once in EnterRecruit, in link mode 0
   (Link_GetPlayerProfile: gPlayerProfiles, its own profile); the host's name, which
   Coop_LobbyLink just put in gDownloadPlayProfiles[0], is drawn over it in the same
   frame (under the scene's fade-in), then again whenever it changes. */
#include "private/mb_views.h"
#include "private/arm9_archive_table.h"
extern "C" u8 gLinkPostedPlayerCount;
extern "C" u8 gSessionPlayerCount; /* the seated player count */
extern "C" MBUserInfo gDownloadPlayProfiles[4];
extern dScEntry_c::StepSet sEntryRecruitSteps; /* recruit ("Touch to start") */
#define COOP_JOIN_HOLD 30
static dScEntry_c *sJoinScene;
static void Coop_JoinForget(void) { sJoinScene = 0; } /* (a quit: the next lobby is new, wherever it is) */
static u8 sJoinT, sJoinOk, sStartGate, sHostGone;
static u16 sJoinWait; /* host: frames the guest is linked (a fallback: 10 s) */
static u8 sJoinTa[COOP_MAX_PLAYERS], sJoinOka[COOP_MAX_PLAYERS]; /* host: each guest's (by aid) */
static u16 sJoinWaita[COOP_MAX_PLAYERS];
static u32 sSlot0Sum;
extern "C" char _ZN10dScEntry_c13UpdateRecruitEv[]; /* (ov075) */
/* Actors' numbers (uniqueID, one up per actor made from 1 at boot) high
   above any plain value: the transfer tells a number from a timer, a
   counter or a coordinate only by its value (Coop_WxIsUid), and 100-300
   is a Grindel's frame counter as much as an actor's number. Coop only
   (the lobby, the session step): numbers are only compared, never shown. */
#define COOP_UID_BASE 0x3c000000u
static void Coop_UidBase(void) {
    if (fBase_c::m_rootUniqueID < COOP_UID_BASE)
        fBase_c::m_rootUniqueID = COOP_UID_BASE;
}
extern "C" int Coop_HostFileWait(void *scene);
extern "C" void Coop_LobbyLinkX(void) {
    dScEntry_c *s;
    const CoopPlayerState *ps;
    int i, hold, block;
    Coop_UidBase();
    if (Coop_HostFileWait(Coop_EntryScene())) /* a late guest: the host's file first (coop_save.cpp) */
        ((CoopRuntime *)gMbSegmentBuffer)->goDelay = 0;
    Coop_LobbyLink();
    s = Coop_EntryScene();
    if (s != sJoinScene) { /* a new lobby (or none) */
        sJoinScene = s;
        sJoinT = 0;
        sJoinWait = 0;
        sJoinOk = 0;
        sStartGate = 0;
        sHostGone = 0;
        sSlot0Sum = 0;
        for (i = 0; i < COOP_MAX_PLAYERS; i++)
            sJoinTa[i] = sJoinOka[i] = 0, sJoinWaita[i] = 0;
    }
    if (s != 0) { /* UpdateRecruit's `playerCount < 4` (cmp r4, #4): a full lobby (4) skipped
                     "Touch to start" and left at once. In co-op it waits for the host's
                     touch at 4 too (#5); retail's again outside co-op (ov075 reloads it anyway) */
        volatile u32 *w = (volatile u32 *)(void *)(_ZN10dScEntry_c13UpdateRecruitEv + 0x74);
        u32 want = Coop_IsActive() ? 0xe3540005u : 0xe3540004u;
        if ((*w & ~1u) == 0xe3540004u && *w != want) {
            *w = want;
            DC_FlushRange((const void *)w, 4);
            IC_InvalidateRange((void *)w, 4);
        }
    }
    if (s == 0 || !Coop_IsActive())
        return;
    /* Arrival: each guest (by aid; the seats go in aid order) */
    if (Coop_IsHost()) {
        int seats = 1, mask = COOP_RT->connectedMask, a;
        hold = 0;
        for (a = 1; a < COOP_MAX_PLAYERS; a++) {
            ps = Coop_GetPeerState(a);
            if (!(mask & (1 << a)) || !Coop_PeerLinked() || ps == 0) {
                sJoinTa[a] = 0; /* nobody joined there, or gone */
                sJoinWaita[a] = 0;
                sJoinOka[a] = 0;
                continue;
            }
            if (!sJoinOka[a]) {
                if ((ps->flags >> 4) == 1 && !(ps->flags & COOP_FLAG_IN_STAGE) && ++sJoinTa[a] >= COOP_JOIN_HOLD)
                    sJoinOka[a] = 1;
                if (++sJoinWaita[a] >= 600) /* its phase never came: let it in anyway */
                    sJoinOka[a] = 1;
            }
            if (!sJoinOka[a])
                hold = 1; /* (the seats before it stay: its own and the ones after wait) */
            else if (!hold)
                seats++;
        }
        sJoinOk = !hold;
        if (hold && gLinkPostedPlayerCount > seats)
            gLinkPostedPlayerCount = (u8)seats;
    } else {
        /* The host gone (issue #9): it went back to its title (its radio
           down) or lost the link. Its slot went to this console (the slots
           are packed from connectedMask) and the guest, whose lobby takes no
           keys, stayed there for good. After 2 s without it: the link down
           and back to the title, as from a level (Coop_LinkLost), where JOIN
           works again. Log 261: the mask, the link state, rxAge. */
        if (!Coop_LobbyGo() && !(Coop_PeerLinked() && (COOP_RT->connectedMask & 1))) {
            if (++sHostGone >= 120) {
                const CoopRuntime *rt = COOP_RT;
                sHostGone = 0;
                Coop_Log(261, rt->connectedMask, rt->wmState, rt->rxAge);
                Coop_StopX();
                gArchiveTable[7].archive = 0; /* (as Coop_IntroLink: the child heap's, gone) */
                dScene_c::StartSceneFade(1, 0, 0x7fff);
                return;
            }
        } else {
            sHostGone = 0;
        }
        if (!sJoinOk && (Coop_LobbyGo() || ++sJoinT >= COOP_JOIN_HOLD))
            sJoinOk = 1;
        hold = !sJoinOk;
        if (hold && gLinkPostedPlayerCount > 1)
            gLinkPostedPlayerCount = 1;
    }
    if (s->mEntObj == 0 || !Coop_SameStep(&s->mBehaviorStep, &sEntryRecruitSteps.behavior)) {
        sStartGate = 0;
        return;
    }
    /* "Touch to start" */
    block = hold || gSessionPlayerCount != gLinkPostedPlayerCount;
    for (i = 0; i < 4; i++) {
        UnknownVsPlayer *f = &s->mEntObj->mPlayers[i];
        if (f->mMoveState != UnknownVsPlayer::MOVE_IDLE || f->mTargetPos.x != s->mEntObj->GetStandingX(i))
            block = 1;
    }
    if (block)
        sStartGate = 1;
    else if (sStartGate && !(gLocalInputRecord.keys & 0x0c) && !gLocalInputRecord.touch.touch)
        sStartGate = 0;
    if (sStartGate)
        for (i = 0; i < 4; i++) {
            gPlayerInputRecords[i].keys &= ~0x0c;
            gPlayerInputRecords[i].touch.touch = 0;
        }
    /* The guest's slot 0: the host's name */
    if (!Coop_IsHost() && !Coop_LobbyGo()) {
        MBUserInfo *u = &gDownloadPlayProfiles[0];
        ps = Coop_GetPeerState(0);
        if (ps != 0 && ps->magic != 0 && u->nameLength >= 1 && u->nameLength <= 10 &&
            u->nameLength == ps->eventParam) {
            u32 sum = u->nameLength;
            for (i = 0; i < 10; i++)
                sum = sum * 31 + u->name[i];
            if (sum != sSlot0Sum) {
                sSlot0Sum = sum;
                Message::DrawPlayerNameVS(0, 0, 0);
            }
        }
    }
}

/* ---- the other player's talks with a scene change at the end (log 81) ----
   The rec room's cupboard (PL_CLOSET) and a rabbit's key (OBJ_MIP_KEY) read
   the answer to their message from this console's message state
   (gMsgChoiceResult, gMsgBoxOpen). In a session the other player's box opens
   on its own console only, so here that answer is stale (0 after any
   message without a choice) and the cupboard's 0 starts the minigame menu:
   this console left the level with it. The minigame menu and the saving
   banner belong to the talker's console. Here its talk ends as with "no", at
   the frame its console reads the answer (its box count, Coop_TalkWaiting).
   When it went to the minigames, its console's scene change ends the
   session, as for a star (Coop_StarOther). The no-control message
   (St_NoControl steps 0x14/0x15: a rabbit's key, a message star) opens only
   for our own player. The other player stands still here while its box is
   up on its console. Returns 1 when the actor's update is skipped. */
#include "daObjCloset_c.h"
#include "daObj_Mip_Key_c.h"
#include "nitro/fx/fx.h"
extern daPly_c::State St_NoControl; /* St_NoControl */
extern MipKeyState sMipKeyCarriedState;    /* the key carried (StateCarried) */
/* A yes/no NPC whose answer starts something for both players (Koopa the
   Quick RACE_NOKO 188, the racing penguin 259): while it updates, the answer
   it reads (gMsgChoiceResult) is the other player's, from the lockstep record,
   at the frame its talk reaches step 3 on both consoles; put back after. */
#define sAnsSet COOP_HOT.ansSet
#define sMsgSet COOP_HOT.msgSet
static u8 sAnsKeep, sAnsPut;
static u8 sMsgKeep, sMsgPut;
#define sLogic COOP_HOT.logic /* the boss whose update runs (Coop_BossView) */
/* (a few actors a frame: out of ITCM) */
static void Coop_AnsSlow(void) {
    if (COOP_HOT.keySet) { /* the rabbit's view of Lakitu's talk: the save's own back */
        COOP_HOT.keySet = 0;
        gSaveBlock.file.flags2 = (gSaveBlock.file.flags2 & ~0x20000u) | (sNs.keyKeep & 0x20000u);
    }
    if (sMsgSet) {
        sMsgSet = 0;
        if (gMsgBoxOpen == sMsgPut)
            gMsgBoxOpen = sMsgKeep;
    }
    if (sAnsSet & 4) { /* the other's talk bit, hidden from our pause check (Coop_NsStep) */
        sAnsSet &= ~4;
        gNextActorUpdateMask |= 0x800000;
        gActorUpdateMask |= 0x800000;
    }
    if (sAnsSet & 2) { /* an NPC's talk with the other player: our camera, its step (coop_talk.cpp) */
        sAnsSet &= ~2;
        Coop_TkAfter();
    }
    if (!sAnsSet)
        return;
    sAnsSet = 0;
    if (gMsgChoiceResult == sAnsPut)
        gMsgChoiceResult = sAnsKeep;
}
/* (bit 1 of sAnsSet: the ITCM gate of Coop_AnsRestore unchanged) */
static void Coop_TkLater(void) { sAnsSet |= 2; }
static void Coop_OtherAnswer(dActor_c *a) {
    daPly_c *q = 0;
    int slot;
    if (a->actorID != 188 && a->actorID != 259)
        return;
    for (slot = 1; slot < COOP_MAX_PLAYERS; slot++) { /* (the other player talking to it) */
        q = gPlayers[slot];
        if (q != 0 && (dActor_c *)q->mTalkActor == a && q->GetTalkState() == 2)
            break;
    }
    if (slot >= COOP_MAX_PLAYERS)
        return;
    sAnsKeep = gMsgChoiceResult;
    sAnsPut = sNs.ansNow[slot];
    gMsgChoiceResult = sAnsPut;
    sAnsSet = 1;
    Coop_Log(81, sNs.F, 2, sAnsPut);
}
/* ---- bosses (King Whomp, Big Boo and the Boos, Bowser) ----
   While one of them updates, it sees the same world on both consoles:
   - "a message box is open" (gMsgBoxOpen, this console's own box) becomes
     its talker's box as the lockstep has it: up from its talk's step 2 until
     its closed-box count moves (Coop_TalkWaiting), for either player;
   - the camera easing it waits on (Camera_EaseOutToward, the local camera, behind a
     different player on each console) reports "arrived" at once.
   The Whomps' player list (filled once at their InitResources, before the
   session) is refilled every frame by aid. No session starts during a boss
   fight (its music on layer 3): the newcomer's boss would be a fresh one. */
#include "daBtn_c.h"
extern daPly_c::State St_Talk; /* St_Talk */
/* (out of ITCM: Coop_NsCull asks only for its own IDs, sNsOwn) */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int Coop_IsBoss(int id) {
    return id == 0xa5 || id == 0xd1 || id == 0xd2 || id == 0xd4 || id == 0x117;
}
#pragma section ITCM end
static void Coop_BossView(dActor_c *a) {
    int i;
    if (!Coop_IsBoss(a->actorID))
        return;
    sLogic = a;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = Coop_SesPly(i);
        if (p == 0 || (dActor_c *)p->mTalkActor != a || (u32)p->mState != (u32)&St_Talk)
            continue;
        sMsgKeep = gMsgBoxOpen;
        sMsgPut = (u8)(p->mStateStep == 2 && Coop_TalkWaiting(p));
        gMsgBoxOpen = sMsgPut;
        sMsgSet = 1;
        return;
    }
}
static void Coop_WhompPlayers(dActor_c *a) {
    daBtn_c *w = (daBtn_c *)a;
    int me = Coop_GetLocalAid() & 1, aid;
    if (!sFour) {
        w->mPlayers[me] = gPlayers[0];
        w->mPlayers[me ^ 1] = Coop_NativeRunning() ? gPlayers[1] : 0;
        return;
    }
    for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) { /* by aid: the session's players, the same list everywhere */
        int slot = Coop_SlotOfAid(aid);
        w->mPlayers[aid] = aid == Coop_GetLocalAid() ? gPlayers[0]
                           : Coop_NativeRunning() && Coop_NsMemOf(slot) != 0 ? gPlayers[slot] : 0;
    }
}
extern "C" char _ZN5Sound22LoadAndSetMusic_Layer3Ej[];
static int Coop_BossOn(void) { /* its first ldr rX, [pc, #n] names sLayer3Music */
    const u32 *f = (const u32 *)(void *)_ZN5Sound22LoadAndSetMusic_Layer3Ej;
    if ((f[0] & 0xffff0000u) != 0xe59f0000u)
        return 0;
    return **(volatile s32 **)((const u8 *)f + 8 + (f[0] & 0xfff)) >= 0;
}
#if !COOP_PERF /* (the diagnostic build's timers: no room) */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
#endif
extern "C" void Coop_AfterBehavior(fBase_c *b, u32 vfSuccess) {
    (void)b; (void)vfSuccess; /* (fBase_c's own is empty) */
#if COOP_FIX_WATERH
    if ((void *)b == sWhCur)
        Coop_WhOut();
#endif
    Coop_AnsRestore();
    COOP_RNG_BACK();
#if COOP_PERF
    if (b == sAcCur && b->actorID < COOP_ACN) {
        u16 t = (u16)(OS_GetTickLo() - sAcT0);
        sAcE[b->actorID] += t;
        sAcN[b->actorID]++;
        if (Coop_NativeRunning())
            Coop_PfTwo((const dActor_c *)(const void *)b, t); /* (log 80) */
    }
    sPfOthA = 0;
    sAcCur = 0;
#endif
}
#if !COOP_PERF /* (the diagnostic build's timers: no room) */
#pragma section ITCM end
#endif
/* Coop_Tick from the player's and the HUD's updates: under a session the
   lockstep step sends (Coop_NsStep); a second send queued after it made the
   next frame's fresh input wait behind a stale copy. */
/* ---- the link lost (issue #8, log 255 3) ----
   With no other console linked, dMeter_c's Coop_LobbyStep holds the game
   under message 711 (host: "Partner disconnected") or 712 (guest: "Host
   disconnected") until packets flow again. It said "Restart your DS": a dead
   end when the other had quit (Save & Quit). Now A, pressed at least 1.5 s
   into the box, closes it: the host plays on alone (the link down, a plain
   adventure from here, as "practice alone"); a guest goes back to the title
   (its progress is the host's file), where HOST and JOIN work again. */
extern "C" u8 gMsgBoxOpen, gMsgClosing; /* a message up; its close request */
extern "C" s16 gCurrentMsgId;
extern "C" void Coop_StopX(void);
extern "C" int Coop_PeerLinked(void);
static u16 sLostN;
static u8 sLostA;
static void Coop_LinkLost(void) {
    u16 k;
    if (gMsgBoxOpen == 0 || (gCurrentMsgId != COOP_MSG_HOST && gCurrentMsgId != COOP_MSG_GUEST) ||
        Coop_PeerLinked()) {
        sLostN = 0;
        sLostA = 1;
        return;
    }
    if (sLostN < 0xffff)
        sLostN++; /* (two calls a frame: the player's and the HUD's updates) */
    k = PAD_Read();
    if (!(k & PAD_BUTTON_A)) {
        sLostA = 0;
        return;
    }
    if (sLostA || sLostN < 180)
        return; /* (A held from before the box, or the box just up) */
    sLostA = 1;
    Coop_Log(255, 3, gCurrentMsgId, 0);
    gMsgClosing = 1; /* the box closes (UpdateWindow: the actors run again) */
    Coop_StopX();
    if (gCurrentMsgId == COOP_MSG_GUEST)
        dScene_c::StartSceneFade(1, 0, 0); /* to the title, as Save & Quit */
}
void Coop_TickOutside(void) {
    if (!Coop_NativeRunning())
        Coop_Tick();
    Coop_LinkLost();
}
#if !COOP_PERF /* (the diagnostic build's timers: no room) */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
#endif
extern "C" void Coop_AfterRender(fBase_c *b, u32 vfSuccess) {
    (void)b; (void)vfSuccess; /* (fBase_c's own is empty) */
#if COOP_PERF
    if (b == sAcRCur && b->actorID < COOP_ACN)
        sAcD[b->actorID] += (u16)(OS_GetTickLo() - sAcR0);
    sAcRCur = 0;
#endif
}
#if !COOP_PERF /* (the diagnostic build's timers: no room) */
#pragma section ITCM end
#endif
static int Coop_OtherBoxUp(daPly_c *q) {
    return (u32)q->mState == (u32)&St_NoControl && (q->mStateStep != 0x15 || Coop_TalkWaiting(q));
}
static int Coop_OtherTalk(dActor_c *a) {
    daPly_c *q = Coop_OtherSlot(a) ? (daPly_c *)a : 0;
    int j, k;
    if (q != 0) { /* its no-control message */
        if ((u32)q->mState != (u32)&St_NoControl)
            return 0;
        if (q->mStateStep == 0x14) { /* OpenNoControlMessage: on its console only */
            Coop_TalkOpened(q);
            q->mStateStep = 0x15;
        }
        if (q->mStateStep != 0x15 || !Coop_TalkWaiting(q))
            return 0; /* WaitNoControlMessage: on with its anim */
        q->mdCcAcPos_c.Clear();
        q->mAttackClsn.Clear();
        q->UpdatePlayerMatrices();
        return 1;
    }
    if (a->actorID == 182) { /* PL_CLOSET */
        daObjCloset_c *c = (daObjCloset_c *)a;
        daPly_c *t = c->mTalkingPlayer;
        if (!Coop_OtherSlot(t))
            return 0;
        k = t->GetTalkState();
        if (k == 0 || k == 1)
            return 0; /* it turns to the cupboard, then its message */
        if (c->mMessageID == 0xb09) {
            t->HasFinishedTalking(); /* step 3 to 4, as its "no" there */
            Message::EndTalk();      /* the music PrepareTalk lowered here */
        }
        c->mTalkingPlayer = 0;
        c->mSoundStarted = 0;
        for (j = 0; j < 5; j++) { /* the rest of Behavior: the five cylinders */
            Vector3 cp = c->mPos;
            s16 side = (s16)(c->mAngle.y + 0x4000);
            s32 dist = ((2 - j) * 100) << 12;
            cp.x += FX_MUL(FX_SinIdx((u16)side >> 4), dist);
            cp.z += FX_MUL(FX_CosIdx((u16)side >> 4), dist);
            c->mColliders[j].pos = cp;
            c->mColliders[j].Clear();
            c->mColliders[j].Update();
        }
        Coop_Log(81, sNs.F, 0, k);
        return 1;
    }
    if (a->actorID == 229) { /* OBJ_MIP_KEY */
        daObj_Mip_Key_c *m = (daObj_Mip_Key_c *)a;
        k = m->mTalkState;
        q = Coop_OtherSlot(m->mPlayer) ? m->mPlayer : 0;
        if (q == 0)
            return 0;
        /* 0 and 6 fall into the answer once their jingle has started */
        if (m->mState != &sMipKeyCarriedState || m->mPlayer != q || (k != 0 && k != 1 && k != 2 && k != 3 && k != 6))
            return 0;
        if (Coop_OtherBoxUp(q))
            return 1; /* above it while its box is up */
        q->mStateFlags &= ~0x800; /* FinishConversation, without our camera */
        m->MarkForDestruction();
        Coop_Log(81, sNs.F, 1, k);
        return 1;
    }
    return 0;
}

/* ---- the other player's voice (log 84) ----
   A character's voice clips (NCS_SEQARC_VOICE, one sound player each) need
   its two wave archives in the sound heap, NCS_WAVE_SE_VOICE_x and _x_MG
   (group 0x30 + character; the banks are resident): with one missing the
   clip does not start (SndArcPlayer_StartSeqArc). PlayCharacterSound loads this
   console's player's only (Sound_LoadVoiceGroup: heap back to level sHeapStateBeforeVoices,
   the group, level sHeapStateAfterVoices), so the other's voice was silent unless
   it was the same character. In a session ours is loaded, then the other's
   archives above it, _MG first (alone, its "_M" bank's clips play: the
   jumps, big hurts, falls), each only while the sound heap keeps room for
   the largest character music group, which Sound_LoadGroupAboveVoices loads later above
   level sHeapStateAfterVoices: that level is moved over them, so those loads keep
   them. Same character: nothing to add (one sound player: one clip at a
   time). The biggest level groups (NCS_GRP_CASTLE, _SAMUI, _CHIBIDEKA,
   _EX_MARIO) leave room for the _MG one alone with most pairs. */
#include "private/watchdog_alarm.h"
struct SndHeap;
extern struct SndHeap *sSndHeap;
extern int sHeapStateAfterVoices;
extern u8 sPlayerVoiceGroup;
void Sound_LoadVoiceGroup(void *g);
extern "C" {
int Link_IsNotHost(void);
int NNS_SndArcLoadWaveArc(u32 id, struct SndHeap *heap); /* a wave archive by id, once */
s32 NNS_SndHeapSaveState(struct SndHeap *heap);
void NNS_SndHeapLoadState(struct SndHeap *heap, int level);
u32 NNS_SndHeapGetFreeSize(struct SndHeap *heap);
void *NNS_SndArcGetGroupInfo(int id);      /* u32 count, then {u8 kind (2: wave archive), 3 u8, u32 id} */
void *NNS_SndArcGetWaveArcInfo(int id);    /* u32 fileId */
void *NNS_SndArcGetFileAddress(u32 fileId);
int NNS_SndArcGetFileSize(u32 fileId);
}
/* The sound heap a wave archive still takes (NNSi_SndArcLoadFile's block), 0 once in. */
static u32 Coop_WarNeed(u32 id) {
    const u32 *w = (const u32 *)NNS_SndArcGetWaveArcInfo((int)id);
    if (w == 0)
        return 0x100000;
    if (NNS_SndArcGetFileAddress(*w) != 0)
        return 0;
    return (((u32)NNS_SndArcGetFileSize(*w) + 0x3f) & ~0x1fu) + 0x20;
}
static u32 Coop_GroupNeed(int g) {
    const u32 *l = (const u32 *)NNS_SndArcGetGroupInfo(g);
    u32 i, n = 0;
    if (l != 0)
        for (i = 0; i < l[0]; i++)
            if ((l[1 + i * 2] & 0xff) == 2)
                n += Coop_WarNeed(l[2 + i * 2]);
    return n;
}
/* The heap level Sound_LoadVoiceGroup left right above our group (its
   sHeapStateAfterVoices, before the other's voice went on it) and that group:
   while ours is still in, the other's voice is swapped above it alone. */
static s16 sVoLvl = -1;
static u8 sVoG;
static u32 sVoTry; /* the last read's (voices wanted, heap state, sVoLvl): a voice that only partly fits is not read again for the same ones */
static u32 Coop_VoKey(const int *pcs, int np) {
    u32 m = 0;
    int j;
    for (j = 0; j < np; j++)
        m |= 1u << pcs[j];
    return m | (u32)(u16)sHeapStateAfterVoices << 8 | (u32)(u16)sVoLvl << 20 | 0x80000000u;
}
/* The other's character (mCharacter & 3) for its voice: its player, else
   its last state (a level load, before it is spawned); -1: none. */
static int Coop_VoPeer(void) {
    daPly_c *me = gPlayers[0], *o = gPlayers[1];
    const CoopPlayerState *ps;
    if (o != 0 && o != me)
        return o->mCharacter & 3;
    ps = Coop_GetPeerState(Coop_IsHost() ? 1 : 0);
    if (!Coop_PeerLinked() || ps == 0 || ps->magic == 0)
        return -1;
    return ps->hatCharacter & 3;
}
/* The other characters whose voices go above ours (group g), each once:
   the 2-player mode's one (Coop_VoPeer), the 4-player mode's session players
   in slot order (none out of a session). Their count. */
static int Coop_VoPeers(int *pcs, int g) {
    int s, n = 0, j, c;
    if (!sFour) {
        c = Coop_VoPeer();
        if (c >= 0 && 0x30 + c != g)
            pcs[n++] = c;
        return n;
    }
    if (!Coop_NativeRunning()) {
        /* no session (the level load's call): every linked console's
           character, as the 2-player mode has its one, so a meeting finds
           their voices in. Read at the meeting instead (Coop_VoiceSync) the
           archives cost a 4-player arrival 70-115 % of a frame (log 202) */
        const CoopRuntime *rt = (const CoopRuntime *)gMbSegmentBuffer;
        int a;
        if (rt == 0 || !Coop_PeerLinked())
            return 0;
        for (a = 0; a < COOP_MAX_PLAYERS; a++) {
            const CoopPlayerState *ps;
            if (a == rt->localAid || !((rt->connectedMask >> a) & 1) || (ps = Coop_GetPeerState(a)) == 0 ||
                ps->magic == 0 || 0x30 + (c = ps->hatCharacter & 3) == g)
                continue;
            for (j = 0; j < n && pcs[j] != c; j++)
                ;
            if (j == n)
                pcs[n++] = c;
        }
        return n;
    }
    for (s = 1; s < COOP_MAX_PLAYERS; s++) {
        daPly_c *q = Coop_SesPly(s);
        if (q == 0 || q == gPlayers[0] || 0x30 + (c = q->mCharacter & 3) == g)
            continue;
        for (j = 0; j < n && pcs[j] != c; j++)
            ;
        if (j == n)
            pcs[n++] = c;
    }
    return n;
}
/* daPly_c::PlayCharacterSound's Sound_LoadVoiceGroup (any player's: SetRealCharacter).
   In the co-op: always ours, read again only when it is not in (a level
   load, our own character change); then the other's voice when missing.
   The level load's call (player 0's InitResources) loads the other's too,
   behind the loading screen, so a meeting finds it in (Coop_VoiceSync). */
void Coop_VoiceGroup(void *g) {
    daPly_c *me = gPlayers[0];
    const u32 *l;
    u32 res = 0, n;
    int i, k = 0, s, og = 0, full = 0, pcs[3], np, j;
    int co = Coop_IsActive() && Coop_Native();
#if COOP_PERF
    u32 vt0 = (u32)OS_GetTick();
#define COOP_VO_T(w) Coop_Log(35, sNs.F, (w), (int)(((u32)OS_GetTick() - vt0) / 52)) /* (tenths of ms) */
#else
#define COOP_VO_T(w) ((void)0)
#endif
    if (co && me != 0)
        g = (void *)(0x30 + (me->mCharacter & 3)); /* sCharacterSoundGroups: always ours */
    if (co && Link_IsNotHost() == 0 && sVoLvl > 0 && sVoG == (u8)(int)g && sPlayerVoiceGroup == sVoG &&
        sHeapStateAfterVoices >= sVoLvl && Coop_GroupNeed((int)g) == 0) {
        np = Coop_VoPeers(pcs, (int)g);
        for (j = 0; j < np && Coop_GroupNeed(0x30 + pcs[j]) == 0; j++)
            ;
        if (j == np || sVoTry == Coop_VoKey(pcs, np))
            return; /* all in (or read already for the same voices, as far as it fit): nothing read, the music above kept */
        NNS_SndHeapLoadState(sSndHeap, sVoLvl); /* the other's old voice and the music only */
        sHeapStateAfterVoices = sVoLvl;
    } else {
        Sound_LoadVoiceGroup(g);
        sVoTry = 0;
        sVoLvl = (s16)sHeapStateAfterVoices;
        sVoG = (u8)(int)g;
        full = 1;
        if (!co || Link_IsNotHost() != 0 || sPlayerVoiceGroup != sVoG)
            return;
        np = Coop_VoPeers(pcs, (int)g);
        if (np == 0) {
            COOP_VO_T(1000);
            return;
        }
    }
    for (i = 0x34; i < 0x38; i++) { /* NCS_GRP_CHARBGM_*: room for the largest */
        n = Coop_GroupNeed(i);
        if (n > res)
            res = n;
    }
    res += 0x100; /* the level record and section NNS_SndHeapSaveState adds */
    for (j = 0; j < np; j++) { /* each other's voice in turn, while there is room */
        og = 0x30 + pcs[j];
        l = (const u32 *)NNS_SndArcGetGroupInfo(og);
        if (l == 0)
            continue;
        for (i = (int)l[0] - 1; i >= 0; i--) {
            if ((l[1 + i * 2] & 0xff) != 2 || (n = Coop_WarNeed(l[2 + i * 2])) == 0)
                continue;
            if (n + res > NNS_SndHeapGetFreeSize(sSndHeap))
                break;
            s = Watchdog_Suspend(&gWatchdog); /* as LoadSoundGroup loads a group */
            n = (u32)NNS_SndArcLoadWaveArc(l[2 + i * 2], sSndHeap);
            Watchdog_ResetBase(&gWatchdog);
            Watchdog_SetSuspended(&gWatchdog, s);
            if (n == 0)
                break;
            k++;
        }
        if (i >= 0)
            break; /* no room left (or a load failed): the next ones neither */
    }
    if (k != 0 && (s = NNS_SndHeapSaveState(sSndHeap)) >= 0)
        sHeapStateAfterVoices = s;
    sVoTry = Coop_VoKey(pcs, np);
    Coop_Log(84, sNs.F, og * 10 + k, (int)(NNS_SndHeapGetFreeSize(sSndHeap) >> 10));
    COOP_VO_T(full * 1000 + og * 10 + k); /* (log 35, perf: 1xxx ours read again too) */
#undef COOP_VO_T
}
/* A session starts (Coop_NsSpawn): the other's voice, unless ours is not
   loaded (as retail there) or its is already in (the level load's). Only
   its archives and the music are read: ours stays. */
static void Coop_VoiceSync(void) {
    daPly_c *me = gPlayers[0], *o = gPlayers[1];
    if (sFour) { /* (any session player's voice still missing) */
        int pcs[3], np, j;
        if (me == 0 || sPlayerVoiceGroup != 0x30 + (me->mCharacter & 3))
            return;
        np = Coop_VoPeers(pcs, sPlayerVoiceGroup);
        for (j = 0; j < np && Coop_GroupNeed(0x30 + pcs[j]) == 0; j++)
            ;
        if (j == np || sVoTry == Coop_VoKey(pcs, np))
            return;
    } else if (me == 0 || o == 0 || sPlayerVoiceGroup != 0x30 + (me->mCharacter & 3) ||
        (o->mCharacter & 3) == (me->mCharacter & 3) || Coop_GroupNeed(0x30 + (o->mCharacter & 3)) == 0)
        return;
    me->PlayCharacterSound();  /* Coop_VoiceGroup: its, above ours */
    Coop_OurCharBgm(); /* the character music above them again */
}

/* A save on one console saves the other too (its file got our words already):
   the message box save (0x295 at its frame 60) or the course-clear save
   (sSaveMenuTimer set to 120) bump ptPad. A new peer ptPad saves our file
   2 s later at the earliest, then only once no lockstep frame can be held
   by the EEPROM write (no session, or our exit queued: the session ends
   there), ~1-2 min at the latest. Only the file record: the other's save
   changes nothing else (not the mini-game block). dc[4]: ticks pending + 1.
   A guest's console writes nothing (its file is the host's: coop_save.cpp);
   its own saves bump ptPad there, so the host saves.
   With coop_save.cpp's writer on, the 2 s are the only wait. */
#include "SaveData.h"
extern "C" int Coop_SaveBg(void);
extern "C" int Coop_SvLentNow(void);
extern "C" s16 gCurrentMsgId;
extern "C" u8 gMsgAutoCloseTimer;
extern "C" u8 sSaveMenuTimer;
extern "C" void Coop_SaveSync(u8 *mine, u8 peer, int inStage) {
    CoopSync *sy = Coop_GetSync();
    u8 t = sSaveMenuTimer;
    u16 w;
    {   /* every other console's count, not one's (2 to 4 players): their sum moves when one does */
        const CoopRuntime *rt = (const CoopRuntime *)gMbSegmentBuffer;
        int a;
        if (rt != 0 && rt->four) {
            peer = 0;
            for (a = 0; a < COOP_MAX_PLAYERS; a++)
                if (a != rt->localAid && (rt->connectedMask >> a) & 1)
                    peer = (u8)(peer + rt->peers[a].ptPad);
        }
    }
    if ((gCurrentMsgId == 0x295 && gMsgAutoCloseTimer == 60) || (t == 120 && sy->pad5 != 120))
        (*mine)++;
    sy->pad5 = t;
    if (!inStage || sy->dc[3] == 0) {
        sy->ptPad2 = peer;
        sy->dc[3] = 1;
        return;
    }
    if (peer != sy->ptPad2) {
        sy->ptPad2 = peer;
        if (sy->dc[4] == 0)
            sy->dc[4] = 1;
    }
    if ((w = sy->dc[4]) == 0)
        return;
    if (w < 0xffff)
        sy->dc[4] = ++w;
    if (w <= 120 || (Coop_NativeRunning() && gNextSublevel < 0 && w <= 3600 && !Coop_SaveBg()))
        return; /* (Coop_SaveBg: written by coop_save.cpp's thread, held nowhere) */
    sy->dc[4] = 0;
    if (!Coop_SvLentNow()) /* (a guest's copy of the host's file: the host's console has it, issue #10) */
        SaveData::SaveFile(gSaveBlock.activeFile, &gSaveBlock.file);
    Coop_Log(29, sNs.F, w, Coop_NativeRunning() + 2 * Coop_SvLentNow()); /* the mirror save: ticks waited, in a session (+2: a guest, not written) */
}

/* The main menu without "Adventure" (the solo story: item 0). Its button is
   already gone from the screen and from the stylus (mods/dsmt_item_view.cpp:
   layout y 0x1c0, below the screen; hit box 1 empty), which leaves HOST
   (item 1, the old VS) and JOIN (item 2, the old Rec Room), x 0x40 and 0xc0,
   and the corner button above them (item 7). The d-pad cursor still went
   there: ov007's Cursor_NextState moves 1 -> 0 on right and 2 -> 0 on left,
   its first press from the parked cursor (Cursor_UpdateParked) asks for 0,
   and down from item 7 goes back to the last one. Every frame, right after
   the menu's frame (Menu_Update, which leaves the request for the
   next frame's tick in the cursor's state machine), a request for 0 becomes
   the other co-op button, so left/right swap HOST and JOIN, and a cursor
   that still sits on 0 goes to HOST. A confirm (A/START) on HOST or JOIN
   is a touch at that button (Cursor_TouchItem), as before.
   No solo start either: a file picked outside the co-op save selector
   (results 3..5 without the green mode) starts as the co-op host. */
#include "Ov007MenuState.h"
extern void *sCursor; /* ov007's Ov007Cursor (unit020b2cdc): its first word is its state machine */
static int Coop_MenuNoSolo(int result) {
    Ov007MenuState *cs;
    if (sCursor != 0 && (cs = *(Ov007MenuState **)sCursor) != 0) {
        if (cs->requestedState == 0)
            cs->requestedState = cs->currentState == 1 ? 2 : 1;
        else if (cs->currentState == 0 && cs->requestedState == -1)
            cs->requestedState = 1;
    }
    if ((unsigned)(result - 3) <= 2 && !Coop_IsActive() && !Coop_IsSaveSelectGreen())
        Coop_SetSaveSelectGreen(1);
    return result;
}

/* ---- character caps: the same on every console ----
   A cap lying in a level (OBJ_MARIO_CAP, or the one a Goomba/Boo wears) is
   dormant -- not drawn, not touchable, no map icon -- until the cap-icon
   manager (CapIconMgr, ov001; mods/CapIconMgr.cpp) sets its node's "real"
   bit. Retail asks one player, gPlayers[0]: its character's list is never
   dispatched (CapIconMgr_ShouldDispatch), the cap it wears is not committed
   (ShouldCommit), and while it has no cap only its own shows (DispatchNoCap).
   Under co-op gPlayers[0] is this console's player: each console showed the
   other's caps and not its own. So the dispatchers see one player for all:
   while every player of the level (the session's) is the same character
   wearing its cap, that player, as retail (its caps stay away); else a
   neutral one (a capless Yoshi: retail shows it every list), so a cap is
   there while one player is not its character, for that one to take.
   Collecting while any player collects. The caps of characters not
   unlocked stay away as in retail (the request's "unlocked" bit, 0x10, is
   the save's: the unlocks travel with the shared save words). A change of
   who is there looks at every list again. Who may take a cap is decided
   per player when it touches it (Coop_CapGate). */
#include "CapIconMgr.h"
#include "daObjMarioCap_c.h"
void CapIconMgr_SetMapIconShown(dCapIcon_c *icon, int shown);
void CapIconMgr_Dispatch(void);
void CapIconMgr_DispatchNoCap(void);
extern "C" void CapIconMgr_DispatchVs(void);
extern unsigned char gShowTouchScreenArrows;
/* the character the dispatchers see: the one every player of the level is
   (wearing its own cap), else 3 (neutral) */
static u8 sCapAs = 0xff;
static u8 Coop_CapAs(void) {
    int i, c = -1;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = gPlayers[i];
        if (p == 0 || (i != 0 && !(Coop_NativeRunning() && Coop_NsHasSlot(i))))
            continue;
        if (p->mCharacter > 2 || p->HasNoCap() || (int)(p->param1 & 0xff) != p->mCharacter)
            return 3;
        if (c >= 0 && c != p->mCharacter)
            return 3;
        c = p->mCharacter;
    }
    return c < 0 ? 3 : (u8)c;
}
static u16 Coop_CapCollecting(void) {
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = gPlayers[i];
        if (p != 0 && (i == 0 || Coop_NativeRunning()) && p->IsCollectingCap())
            return 1; /* mCapFlags 1: IsCollectingCap */
    }
    return 0;
}
/* CapIconMgr_Update (dScStage_c::Render, every frame) */
extern "C" void Coop_CapTick(void) {
    daPly_c *player = gPlayers[0];
    int i;
    if (gCapIconFlashTimer != 0) { /* the map icon's blink after a commit: as retail */
        gCapIconFlashTimer -= 1;
        for (i = 0; i < 3; i++) {
            dCapIcon_c *node = gCapIconListHeads[i];
            while (node) {
                if (node->mSlot != -1 && node->mFlashFrames != 0) {
                    int frames;
                    node->mFlashFrames -= 1;
                    frames = node->mFlashFrames;
                    if (frames == 0)
                        CapIconMgr_SetMapIconShown(node, 1);
                    else if (frames % 10 == 0)
                        CapIconMgr_SetMapIconShown(node, ((frames / 10) & 1) == 0);
                }
                node = node->mNext;
            }
        }
        if (gCapIconFlashTimer == 0)
            gShowTouchScreenArrows = 0;
    }
    if (gGameMode == 1) {
        CapIconMgr_DispatchVs();
        return;
    }
    if (!Coop_IsActive() && player->HasNoCap() && !player->IsCollectingCap()) {
        CapIconMgr_DispatchNoCap();
        gCapIconDispatchLocked = 1;
        return;
    }
    for (i = 0; i < 3; i++) {
        if (gCapIconDispatchFlags[i] & 2)
            gCapIconDispatchFlags[i] &= ~3;
    }
    if (Coop_IsActive() && player != 0) {
        u32 pa = player->param1;
        u8 ch = player->mCharacter;
        u16 cf = player->mCapFlags;
        u16 any = Coop_CapCollecting();
        u8 as = Coop_CapAs();
        if (as != sCapAs) { /* other players: every list looked at again (one set aside would stay so) */
            if (sCapAs != 0xff)
                for (i = 0; i < 3; i++) {
                    gCapIconRequestFlags[i] &= ~3;
                    gCapIconDispatchFlags[i] &= ~3;
                }
            sCapAs = as;
        }
        player->mCharacter = as; /* only read by the dispatchers, put back below */
        player->param1 = as;
        player->mCapFlags = any;
        CapIconMgr_Dispatch();
        player->mCharacter = ch;
        player->param1 = pa;
        player->mCapFlags = cf;
    } else {
        CapIconMgr_Dispatch();
    }
    gCapIconDispatchLocked = 0;
}
/* Who may not take a cap: a player with no cap, every one but its own (as
   retail shows it); a player's lost cap is for that player only. A player
   may take its own character's cap (it is there for another one). */
static int Coop_CapRefused(daPly_c *p, int c) {
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS && Coop_NativeRunning(); i++) {
        daPly_c *q = gPlayers[i];
        if (q != 0 && q != p && q->mCharacter == c && q->HasNoCap() && (!sFour || Coop_NsHasSlot(i)))
            return 1;
    }
    if (p->HasNoCap())
        return c != p->mCharacter;
    /* Issues #14, #15: wearing that very cap already (a Yoshi who took Mario's
       is Mario now: param1, not mCharacter). Retail keeps such a cap dormant;
       taken, a respawning cap came back inside the player, taken again, and
       the cap grab never ended (BBH, THI). */
    return (int)(p->param1 & 0xff) == c;
}
/* Before a cap's update (Coop_NsCull): CheckTouch takes the touch dCc_c::Process
   left in its collider (the toucher's uniqueID), so a touch by a player that
   may not take it is dropped there. A level cap once taken is gone from the
   death table row too (retail only MarkForDestruction's it), so the other
   console's copy goes as well when they meet (Coop_GoneApply). */
static void Coop_CapGate(dActor_c *a) {
    daObjMarioCap_c *cap = (daObjMarioCap_c *)a;
    u32 who = cap->mdCcAc_c.otherOwner;
    int i;
    if (!Coop_IsActive() || gGameMode == 1)
        return;
    if (cap->mTaken && cap->mType != daObjMarioCap_c::TYPE_RESPAWNING &&
        a->mDeathTableID >= 0 && a->mDeathTableID < 512)
        Coop_GoneRow()[a->mDeathTableID >> 5] |= 1u << (a->mDeathTableID & 31);
    if (who == 0 || (unsigned)(cap->mType - 6) <= 3) /* vanish / metal: for anyone */
        return;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = gPlayers[i];
        if (p != 0 && p->uniqueID == who) {
            if (Coop_CapRefused(p, cap->mModelIndex))
                cap->mdCcAc_c.otherOwner = 0;
            return;
        }
    }
}

/* The cap manager's per-frame tick (ov001, called from the stage's Render)
   goes to Coop_CapTick: its first two words become ldr pc,[pc,#-4] and its
   address, in the stage only (ov000 shares that RAM elsewhere), again after
   each load of ov001. (A mods/ copy of CapIconMgr.cpp broke the boot.) */
void CapIconMgr_Update(void);
/* A Goomba or Boo wearing a cap (dCapEnemy_c) is not made when its cap is the
   nearest player's character (DestroyIfCapNotNeeded): in co-op every cap is
   there, as the caps on the ground (Coop_CapTick); who may take it is
   decided at the pickup (Coop_CapGate). The arm9 function is sent here once. */
#include "dCapEnemy_c.h"
extern "C" char _ZN11dCapEnemy_c21DestroyIfCapNotNeededEv[];
extern "C" int Coop_CapNeeded(dCapEnemy_c *e) {
    daPly_c *p;
    if (e->mCapId >= 6 || gGameMode == 1 || Coop_IsActive())
        return 1;
    p = (daPly_c *)e->ClosestPlayer();
    if (p != 0 && e->mCapId != p->mCharacter)
        return 1;
    e->UnlinkCapIcon();
    return 0;
}
static void Coop_CapEnemyHook(void) {
    volatile u32 *f = (volatile u32 *)(void *)_ZN11dCapEnemy_c21DestroyIfCapNotNeededEv;
    if (f[0] == 0xe51ff004u)
        return;
    f[0] = 0xe51ff004u; /* ldr pc, [pc, #-4] */
    f[1] = (u32)(void *)&Coop_CapNeeded;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
#if COOP_FIX_EATNOCTL
/* (issue #19) daPly_c::TrySwallowPlayer: no swallowing (and no cap taken)
   of a player out of its own control: in a key's or a star's dance, a
   message, a door (a key door's unlock: St_NoControl), a warp, a cannon,
   a death. Swallowed in the key's dance,
   its camera and freeze never ended: both players stuck for good. The same
   on every console (the player's state, the lockstep's). */
extern daPly_c::State St_NoControl, St_Talk, St_LevelEnter, St_Teleport, St_Cannon;
extern daPly_c::State St_DeadHit, St_DeadPit, St_Respawn;
extern "C" int Coop_EatRefused(daPly_c *o) {
    u32 st = (u32)o->mState;
    if (!Coop_IsActive())
        return 0;
    return st == (u32)&St_NoControl || st == (u32)&St_Talk || st == (u32)&St_LevelEnter ||
           st == (u32)&St_Teleport || st == (u32)&St_Cannon || st == (u32)&St_DeadHit || st == (u32)&St_DeadPit ||
           st == (u32)&St_Respawn;
}
#endif
/* An arm9 function sent elsewhere for good: ldr pc, [pc, #-4] and the
   address. With `tramp`, its first two words (no pc-relative ones) go there
   first, then a jump back past them: the retail body, callable. */
#if COOP_OPT_HOOK_B
#if COOP_LOG
extern "C" u32 gCoopPerfAB; /* (lab, cmd 5: bit 0x400000, this one off: ldr pc again) */
#define COOP_HOOK_B_ON (!(gCoopPerfAB & 0x400000))
#else
#define COOP_HOOK_B_ON 1
#endif
#endif
static void Coop_Hook(void *fn, void *to, u32 *tramp) {
    volatile u32 *f = (volatile u32 *)fn;
#if COOP_OPT_HOOK_B
    /* (no body kept: one `b to` over the first word, to within 32 MB; a
       debug build's A/B turns it back into the ldr pc pair, and back) */
    s32 off = (s32)((u32)to - ((u32)fn + 8));
    u32 b = 0xea000000u | (((u32)off >> 2) & 0xffffffu);
    if (tramp == 0 && (((u32)fn | (u32)to) & 3) == 0 && off >= -0x2000000 && off < 0x2000000) {
        if (COOP_HOOK_B_ON) {
            if (f[0] == b)
                return;
            if (f[0] == 0xe51ff004u && f[1] != (u32)to)
                return; /* (someone else's hook) */
            f[0] = b;
            DC_FlushRange((const void *)f, 4);
            IC_InvalidateRange((void *)f, 4);
            return;
        }
        if (f[0] == b) {
            f[1] = (u32)to;
            f[0] = 0xe51ff004u;
            DC_FlushRange((const void *)f, 8);
            IC_InvalidateRange((void *)f, 8);
            return;
        }
    }
#endif
    if (f[0] == 0xe51ff004u)
        return;
    if (tramp != 0) {
        tramp[0] = f[0];
        tramp[1] = f[1];
        tramp[2] = 0xe51ff004u;
        tramp[3] = (u32)fn + 8;
        DC_FlushRange(tramp, 16);
        IC_InvalidateRange(tramp, 16);
    }
    f[0] = 0xe51ff004u;
    f[1] = (u32)to;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
/* The nearest/farthest player: in a session, scanned in aid order (slot 0 is
   each console's own player, so a tie went to a different player on each). */
extern "C" char _ZN8dActor_c13ClosestPlayerEv[];
extern "C" char _ZN8dActor_c22ClosestNonVanishPlayerEv[];
extern daPly_c *gClosestPlayerCache, *gFarthestPlayerCache;
extern "C" int gFarthestPlayerDist, gClosestPlayerDist;
#include "cstd.h"
static daPly_c *Coop_ClosestAll(dActor_c *a, int novanish, const u8 *scan);
static const u8 sScanId[4] = {0, 1, 2, 3}; /* no session: slot order */
/* Vec3_Dist's square: the same s32 differences, the same 64-bit wrap */
static inline u64 Coop_Sq(const Vector3 *a, const Vector3 *b) {
    s32 dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;
    return (u64)((s64)dx * dx + (s64)dy * dy + (s64)dz * dz);
}
/* s <= t (both < 2^60): their rounded roots, (floor(sqrt(4x)) + 1) >> 1 =
   floor(sqrt(x) + 1/2), surely differ: sqrt(t) - sqrt(s) >= 1 when
   (t - s)^2 >= 4t, as sqrt(t) - sqrt(s) = (t - s) / (sqrt(t) + sqrt(s)) */
static inline int Coop_SqApart(u64 s, u64 t) {
    u64 g = t - s;
    if ((u32)(g >> 32) != 0)
        return 1; /* (g^2 >= 2^64 > 4t) */
    return (u64)(u32)g * (u32)g >= 4 * t;
}
static daPly_c *Coop_ClosestN(daPly_c *const *pl, const u64 *sq, int c, u64 sn, u64 sf); /* (out of ITCM: ties) */
/* Coop_ClosestC (below, the reference: COOP_O1_VERIFY) in ARM asm, step for
   step: the same scan (COOP_HOT.scan: sNs.scan's copy), the same squares
   (smull/smlal: the same 64-bit sums), the first least and first greatest
   square as its strict < / > keep them, then its two Coop_SqApart loops:
   by index up to the nearest's / farthest's (its pl[i] != n stops there:
   pl[] holds each player once, a repeat would have the same square and be
   first), the same umull and 64-bit compares. The same stores (lzS, lzOn,
   gFarthestPlayerCache, gClosestPlayerCache) and the same calls for the rest:
   Coop_ClosestAll (scan: the copy or sScanId), Coop_ClosestN (lzOn 0 first;
   mwcc's arguments: sn's low word in r3, its high word and sf on the stack).
   Frame: [sp] the call's words, +12 pl[4], +28 sq[4] (low, high), +60 a,
   +64 novanish. */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
extern "C" asm daPly_c *Coop_ClosestA(dActor_c *a, int novanish) {
    ldr     r2, =gClosestPlayerCache
    ldr     r3, [r2]
    cmp     r3, #0
    movne   r0, r3
    bxne    lr
    stmdb   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, lr}
    sub     sp, sp, #68
    str     r0, [sp, #60]
    str     r1, [sp, #64]
    ldr     r12, =0x023c0100
    ldr     r4, =0x03020100
    ldrb    r2, [r12, #0]
    ldrb    r5, [r12, #1]
    cmp     r2, #0
    ldrne   r4, [r12, #0xfc]
    ldr     r11, =gPlayers
    ldr     r6, [r0, #0x5c]
    ldr     r7, [r0, #0x60]
    ldr     r8, [r0, #0x64]
    mov     r9, #0
    mov     r10, #4
CL_scan:
    and     r3, r4, #0xff
    mov     r4, r4, lsr #8
    ldr     lr, [r11, r3, lsl #2]
    cmp     lr, #0
    beq     CL_skip
    cmp     r1, #0
    beq     CL_vanok
    ldrb    r2, [lr, #0x6fb]
    cmp     r2, #0
    bne     CL_skip
CL_vanok:
    cmp     r5, #0
    beq     CL_take
    cmp     r3, #0
    beq     CL_take
    ldrb    r2, [r12, #0]
    cmp     r2, #0
    beq     CL_skip
    add     r2, r12, r3
    ldrb    r2, [r2, #9]
    cmp     r2, #0
    beq     CL_skip
CL_take:
    ldr     r3, [lr, #0x5c]
    sub     r3, r6, r3
    smull   r0, r2, r3, r3
    ldr     r3, [lr, #0x60]
    sub     r3, r7, r3
    smlal   r0, r2, r3, r3
    ldr     r3, [lr, #0x64]
    sub     r3, r8, r3
    smlal   r0, r2, r3, r3
    add     r3, sp, #12
    str     lr, [r3, r9, lsl #2]
    add     r3, sp, #28
    add     r3, r3, r9, lsl #3
    stmia   r3, {r0, r2}
    add     r9, r9, #1
CL_skip:
    subs    r10, r10, #1
    bne     CL_scan
    cmp     r9, #0
    beq     CL_all
    ldr     r0, [sp, #28]
    ldr     r1, [sp, #32]
    mov     r2, r0
    mov     r3, r1
    mov     r4, #0
    mov     r5, #0
    mov     r10, #1
CL_mm:
    cmp     r10, r9
    bge     CL_mmend
    add     lr, sp, #28
    add     lr, lr, r10, lsl #3
    ldmia   lr, {r6, r7}
    cmp     r7, r1
    cmpeq   r6, r0
    bhs     CL_mmf
    mov     r0, r6
    mov     r1, r7
    mov     r4, r10
    b       CL_mmn
CL_mmf:
    cmp     r7, r3
    cmpeq   r6, r2
    movhi   r2, r6
    movhi   r3, r7
    movhi   r5, r10
CL_mmn:
    add     r10, r10, #1
    b       CL_mm
CL_mmend:
    cmp     r3, #0x10000000
    bhs     CL_all
    mov     r10, #0
CL_v1:
    cmp     r10, r4
    bge     CL_v2s
    add     lr, sp, #28
    add     lr, lr, r10, lsl #3
    ldmia   lr, {r6, r7}
    subs    r8, r6, r0
    sbcs    r11, r7, r1
    bne     CL_v1n
    umull   r11, lr, r8, r8
    mov     r7, r7, lsl #2
    orr     r7, r7, r6, lsr #30
    cmp     lr, r7
    cmpeq   r11, r6, lsl #2
    blo     CL_n
CL_v1n:
    add     r10, r10, #1
    b       CL_v1
CL_v2s:
    mov     r10, #0
    mov     r8, r3, lsl #2
    orr     r8, r8, r2, lsr #30
CL_v2:
    cmp     r10, r5
    bge     CL_fast
    add     lr, sp, #28
    add     lr, lr, r10, lsl #3
    ldmia   lr, {r6, r7}
    subs    r6, r2, r6
    sbcs    r7, r3, r7
    bne     CL_v2n
    umull   r7, lr, r6, r6
    cmp     lr, r8
    cmpeq   r7, r2, lsl #2
    blo     CL_n
CL_v2n:
    add     r10, r10, #1
    b       CL_v2
CL_fast:
    ldr     r12, =0x023c0100
    str     r0, [r12, #0xc8]
    str     r1, [r12, #0xcc]
    mov     r6, #1
    strb    r6, [r12, #0xc4]
    add     lr, sp, #12
    ldr     r6, [lr, r4, lsl #2]
    ldr     r7, [lr, r5, lsl #2]
    ldr     r8, =gFarthestPlayerCache
    str     r7, [r8]
    ldr     r8, =gClosestPlayerCache
    str     r6, [r8]
    mov     r0, r6
    add     sp, sp, #68
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, pc}
CL_n:
    ldr     r12, =0x023c0100
    mov     r6, #0
    strb    r6, [r12, #0xc4]
    str     r1, [sp, #0]
    str     r2, [sp, #4]
    str     r3, [sp, #8]
    mov     r3, r0
    add     r0, sp, #12
    add     r1, sp, #28
    mov     r2, r9
    bl      Coop_ClosestN
    add     sp, sp, #68
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, pc}
CL_all:
    ldr     r12, =0x023c0100
    ldr     r2, =sScanId
    ldrb    r3, [r12, #0]
    cmp     r3, #0
    addne   r2, r12, #0xfc
    ldr     r0, [sp, #60]
    ldr     r1, [sp, #64]
    bl      Coop_ClosestAll
    add     sp, sp, #68
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, pc}
}
#pragma section ITCM end
#if COOP_O1_VERIFY
static daPly_c *Coop_ClosestC(dActor_c *a, int novanish) {
    daPly_c *n, *f, *pl[4];
    u64 sn, sf, sq[4];
    int i, c;
    const u8 *scan;
    if (gClosestPlayerCache != 0)
        return gClosestPlayerCache;
    scan = Coop_NativeRunning() ? COOP_HOT.scan : sScanId; /* (aid i's player: gPlayers[scan[i]]) */
    c = 0;
    for (i = 0; i < 4; i++) {
        daPly_c *p = gPlayers[scan[i]];
        u64 s;
        u32 sl = scan[i];
        if (p == 0 || (novanish && p->mIsVanish) || (sFour && sl != 0 && !(COOP_HOT.run && COOP_HOT.mem[sl])))
            continue; /* (4 players: a console out of the session is not there; Coop_NsHasSlot inline) */
        s = Coop_Sq(&a->mPos, &p->mPos);
        pl[c] = p;
        sq[c] = s;
        if (c++ == 0) {
            n = f = p;
            sn = sf = s;
        } else if (s < sn) {
            sn = s;
            n = p;
        } else if (s > sf) {
            sf = s;
            f = p;
        }
    }
    /* none, or >= 2^60 apart (the root's s32 wraps): the old scan */
    if (c == 0 || (u32)(sf >> 32) >= 1u << 28)
        return Coop_ClosestAll(a, novanish, scan);
    /* The rounded roots order the players as the squares do but for ties:
       nearest is the first of the least rounded root, farthest the first of
       the greatest. Every player listed before the least square's (sn) with
       its root surely rounded higher, and every one before the greatest's
       (sf) surely lower (Coop_SqApart), and they are those two players, no
       root taken. Then the nearest's distance, gClosestPlayerDist, is read by
       DistToCPlayer alone (hooked: Coop_DistToC takes it then). */
    for (i = 0; i < c && pl[i] != n; i++)
        if (!Coop_SqApart(sn, sq[i]))
            break;
    if (pl[i] == n) {
        for (i = 0; i < c && pl[i] != f; i++)
            if (!Coop_SqApart(sq[i], sf))
                break;
        if (pl[i] == f) {
            COOP_HOT.lzS = sn;
            COOP_HOT.lzOn = 1;
            gFarthestPlayerCache = f;
            return gClosestPlayerCache = n;
        }
    }
    COOP_HOT.lzOn = 0; /* (gFarthestPlayerDist, the farthest's distance, is never read: only the retail pair, hooked away) */
    return Coop_ClosestN(pl, sq, c, sn, sf);
}
#endif
static daPly_c *Coop_ClosestAll(dActor_c *a, int novanish, const u8 *scan) {
    int i;
    COOP_HOT.lzOn = 0;
    gClosestPlayerDist = 0x7fffffff;
    gFarthestPlayerDist = (int)0x80000000;
    for (i = 0; i < 4; i++) {
        daPly_c *p = gPlayers[scan[i]];
        s32 d;
        if (p == 0 || (novanish && p->mIsVanish) || (sFour && !Coop_NsHasSlot(scan[i])))
            continue;
        d = Vec3_Dist(&a->mPos, &p->mPos);
        if (d < gClosestPlayerDist) {
            gClosestPlayerDist = d;
            gClosestPlayerCache = p;
        }
        if (d > gFarthestPlayerDist) {
            gFarthestPlayerDist = d;
            gFarthestPlayerCache = p;
        }
    }
    return gClosestPlayerCache;
}
/* Players whose roots may tie: two roots. The retail scan keeps the first
   (scan order) of the least rounded distance and the first of the greatest;
   rounded, d(s) = (floor(sqrt(4s)) + 1) >> 1 is <= dn exactly when
   4s < (2dn + 1)^2 and >= df exactly when 4s >= (2df - 1)^2 (df >= 1; df 0:
   all at 0, the first). Every s is under 2^60 (Coop_Closest). */
static daPly_c *Coop_ClosestN(daPly_c *const *pl, const u64 *sq, int c, u64 sn, u64 sf) {
    daPly_c *n = 0, *f = 0;
    s32 dn = cstd::sqrt(sn), df = cstd::sqrt(sf);
    u64 ln = (u64)(u32)(2 * dn + 1) * (u32)(2 * dn + 1);
    u64 lf = df == 0 ? 0 : (u64)(u32)(2 * df - 1) * (u32)(2 * df - 1);
    int i;
    for (i = 0; i < c; i++) {
        u64 q = 4 * sq[i];
        if (n == 0 && q < ln)
            n = pl[i];
        if (f == 0 && q >= lf)
            f = pl[i];
    }
    gClosestPlayerDist = dn;
    gFarthestPlayerCache = f;
    return gClosestPlayerCache = n;
}
#if COOP_O1_VERIFY
extern "C" daPly_c *Coop_O1CloV(dActor_c *a, int nv) {
    daPly_c *b458 = gClosestPlayerCache, *b450 = gFarthestPlayerCache, *r1, *r2, *x458, *x450;
    s32 e380 = gClosestPlayerDist, e37c = gFarthestPlayerDist, x380, x37c;
    u8 lz = COOP_HOT.lzOn, xlz;
    u64 lzs = COOP_HOT.lzS, xlzs;
    int i, bad = 0;
    for (i = 0; i < COOP_MAX_PLAYERS; i++)
        bad |= COOP_HOT.scan[i] != sNs.scan[i];
    bad |= COOP_HOT.F != sNs.F || COOP_HOT.rngF != sNs.rngF;
    Coop_O1Tick(5, bad);
    r1 = Coop_ClosestC(a, nv);
    x458 = gClosestPlayerCache; x450 = gFarthestPlayerCache; x380 = gClosestPlayerDist; x37c = gFarthestPlayerDist;
    xlz = COOP_HOT.lzOn; xlzs = COOP_HOT.lzS;
    gClosestPlayerCache = b458; gFarthestPlayerCache = b450; gClosestPlayerDist = e380; gFarthestPlayerDist = e37c;
    COOP_HOT.lzOn = lz; COOP_HOT.lzS = lzs;
    r2 = Coop_ClosestA(a, nv);
    Coop_O1Tick(2, r1 != r2 || gClosestPlayerCache != x458 || gFarthestPlayerCache != x450 || gClosestPlayerDist != x380 ||
                       gFarthestPlayerDist != x37c || COOP_HOT.lzOn != xlz || COOP_HOT.lzS != xlzs);
    return r2;
}
#define Coop_ClosestA Coop_O1CloV
#endif
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
extern "C" asm daPly_c *Coop_ClosestPlayer(dActor_c *a) { /* a tail call: 8 bytes */
    mov r1, #0
    b Coop_ClosestA
}
#pragma section ITCM end
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
extern "C" asm daPly_c *Coop_ClosestNonVanish(dActor_c *a) {
    mov r1, #1
    b Coop_ClosestA
}
#pragma section ITCM end
/* dActor_c::DistToCPlayer: the nearest's distance, its root taken now when
   Coop_Closest left it (the same value: the same square) */
extern "C" char _ZN8dActor_c13DistToCPlayerEv[];
extern "C" s32 Coop_DistToC(dActor_c *a) {
    Coop_ClosestA(a, 0);
    if (COOP_HOT.lzOn) {
        COOP_HOT.lzOn = 0;
        gClosestPlayerDist = cstd::sqrt(COOP_HOT.lzS);
    }
    return gClosestPlayerDist;
}
extern "C" int Camera_EaseOutToward(void *cam, Vector3 *out, const Vector3 *target);
static u32 sCamEaseT[4];
extern "C" int Coop_CamEase(void *cam, Vector3 *out, const Vector3 *target) {
    int r = ((int (*)(void *, Vector3 *, const Vector3 *))(void *)sCamEaseT)(cam, out, target);
    return (sLogic != 0 && Coop_NativeRunning()) ? 1 : r;
}

/* dCc_c::Process, the actor-vs-actor touch pass (run in the stage's draw):
   every pair of live colliders. The same pairs in the same order with the
   same results; a pair whose centres are farther apart on x or z than the
   two radii is dropped before the square root (its horizontal distance is
   at least that), and the puppet-touch filter (Coop_CcSkip) only runs where
   it can say yes, outside native sync. */
#include "dCc_c.h"
#include "dExtShadowModel_c.h"
extern "C" int Coop_CcSkip(u32 a, u32 b);
void dCc_c_StartPlayerClimb(u32 id, dCc_c *self);
#include "math/CalcLib.h"
#include "nitro/fx/fx_cp.h"
/* Two bodies at one spot: retail pushes the list's second +x, the first -x.
   Two players' colliders are listed in another order on each console
   (each its own first, at a session's start), so each owner pushed its own
   player the same way and the two left together: the side goes by aid
   here, the same on every console (the lower aid -x). */
static int Coop_PlayerAid(u32 uid) {
    dActor_c *a = (dActor_c *)dActor_c::FindWithID(uid);
    CoopNsMem *pm;
    int slot;
    if (a == 0 || a->actorID != 0xbf)
        return -1;
    slot = ((daPly_c *)a)->mPlayerNo;
    if (slot == 0)
        return Coop_GetLocalAid();
    pm = Coop_NsMemOf(slot);
    return pm != 0 ? pm->aid : -1;
}
static fx32 Coop_CcTie(u32 head, u32 other) {
    int ah, ao;
    if (!Coop_NativeRunning() || head == 0 || other == 0)
        return 0x1000;
    ah = Coop_PlayerAid(head);
    ao = Coop_PlayerAid(other);
    return (ah >= 0 && ao >= 0 && ah > ao) ? -0x1000 : 0x1000;
}
/* The players' colliders, in aid order at the list's head (native sync):
   each console links its own player's first (the actors' order), and with
   three bodies touching the pushes overwrite one another in list order, so
   each console moved them otherwise (4P: copies corrected every frame). */
static void Coop_CcCanon(void) {
    dCc_c *pl[12], *c, *nx;
    u32 uid[4];
    int aid[12], ua[4], n = 0, i, j, s, a;
    for (s = 0; s < 4; s++) {
        CoopNsMem *pm = s != 0 ? Coop_NsMemOf(s) : 0;
        uid[s] = gPlayers[s] != 0 ? gPlayers[s]->uniqueID : 0;
        ua[s] = s == 0 ? Coop_GetLocalAid() : pm != 0 ? pm->aid : -1;
    }
    for (c = dCc_c::listHead; c != 0 && n < 12; c = nx) {
        u32 o = c->GetOwnerID();
        nx = c->next;
        for (s = 0, a = -1; s < 4; s++)
            if (o != 0 && o == uid[s])
                a = ua[s];
        if (a < 0)
            continue;
        if (c->prev)
            c->prev->next = c->next;
        else
            dCc_c::listHead = c->next;
        if (c->next)
            c->next->prev = c->prev;
        c->prev = c->next = 0;
        for (j = n; j > 0 && aid[j - 1] > a; j--) { /* (stable: one player's own colliders keep their order) */
            pl[j] = pl[j - 1];
            aid[j] = aid[j - 1];
        }
        pl[j] = c;
        aid[j] = a;
        n++;
    }
    for (i = n - 1; i >= 0; i--) {
        pl[i]->next = dCc_c::listHead;
        if (dCc_c::listHead)
            dCc_c::listHead->prev = pl[i];
        dCc_c::listHead = pl[i];
    }
}
/* A touching pair (retail's dCc_c::Process after its rejects): hit flags,
   owners, pushbacks. 1 when a climb was started (dCc_c_StartPlayerClimb: the player
   may have moved). */
static int Coop_CcTouch(dCc_c *head, dCc_c *other, u32 ownerID, u32 oid, u32 sharedFlags, Vector3 &separation,
                        fx32 verticalOverlap, fx32 horizontalDistance, fx32 overlap) {
    int r = 0;
    head->hitFlags = other->flags;
    other->hitFlags = head->flags;
    head->otherOwner = oid;
    other->otherOwner = ownerID;
    if (sharedFlags & 0x4000000) {
        head->hitFlags |= 0x8000000;
        overlap -= 0x50000;
        other->hitFlags |= 0x8000000;
        if (overlap < 0)
            return r;
    }
    {
        u32 flags = head->flags;
        if (flags & 2)
            return r;
        u32 otherFlags = other->flags;
        if (otherFlags & 2)
            return r;
        if (flags & 4) {
            if (otherFlags & 4) {
                if (separation.y < 0) {
                    fx32 h = verticalOverlap >> 1;
                    head->pushback.y = h;
                    other->pushback.y = -h;
                } else {
                    fx32 h = verticalOverlap >> 1;
                    head->pushback.y = -h;
                    other->pushback.y = h;
                }
                other->pushback.x = 0;
                other->pushback.z = 0;
            } else {
                if (separation.y < 0)
                    other->pushback.y = -verticalOverlap;
                else
                    other->pushback.y = verticalOverlap;
                if (head->flags & 8) {
                    fx32 radius = head->radius;
                    fx32 adj = overlap - (radius - (((radius << 1) + radius) >> 3));
                    if (adj < 0)
                        overlap = 0;
                    else
                        overlap = FX_Div(adj, horizontalDistance);
                    dCc_c_StartPlayerClimb(head->otherOwner, head);
                        r = 1;
                } else
                    overlap = FX_Div(overlap, horizontalDistance);
                other->pushback.x = FX_MUL(separation.x, overlap);
                other->pushback.z = FX_MUL(separation.z, overlap);
            }
            head->pushback.x = 0;
            head->pushback.z = 0;
        } else if (otherFlags & 4) {
            if (separation.y < 0)
                head->pushback.y = verticalOverlap;
            else
                head->pushback.y = -verticalOverlap;
            if (other->flags & 8) {
                fx32 radius = head->radius;
                fx32 adj = overlap - (radius - (((radius << 1) + radius) >> 3));
                if (adj < 0)
                    overlap = 0;
                else
                    overlap = FX_Div(adj, horizontalDistance);
                dCc_c_StartPlayerClimb(other->otherOwner, other);
                    r = 1;
            } else
                overlap = FX_Div(overlap, horizontalDistance);
            head->pushback.x = -FX_MUL(separation.x, overlap);
            head->pushback.z = -FX_MUL(separation.z, overlap);
            other->pushback.x = 0;
            other->pushback.z = 0;
        } else if (!(flags & 0x10000000) && !(otherFlags & 0x10000000)) {
            if (separation.y < 0) {
                fx32 h = verticalOverlap >> 1;
                head->pushback.y = h;
                other->pushback.y = -h;
            } else {
                fx32 h = verticalOverlap >> 1;
                head->pushback.y = -h;
                other->pushback.y = h;
            }
            fx32 ratio = FX_Div(overlap, horizontalDistance) >> 1;
            head->pushback.x = -FX_MUL(separation.x, ratio);
            head->pushback.z = -FX_MUL(separation.z, ratio);
            other->pushback.x = FX_MUL(separation.x, ratio);
            other->pushback.z = FX_MUL(separation.z, ratio);
        }
    }
    return r;
}
/* The colliders as one compact snapshot, read by the pair rejects (most
   pairs stop at the flags, nearly all the rest at the box): retail reads
   each other collider (flags, then its owner's position: two cache lines
   in two actors) for every head, ~n*n/2 line fills a frame once a level's
   actors no longer fit the 4 KB data cache. Nothing in the loop writes
   these fields, a climb (dCc_c_StartPlayerClimb) may move a player: snapshot again
   after one. More than COOP_CC_N colliders: the list walk as before. */
#define COOP_CC_N 192
struct CoopCcF { u32 f, v; fx32 y, h; };
#define sCcF ((CoopCcF *)0x023c0400) /* (DTCM: the n*n/2 flag tests never miss) */
typedef char CoopCcF_fits[COOP_CC_N * sizeof(CoopCcF) <= 0xc00 ? 1 : -1];
/* the next j >= q whose flags meet the head's (hd) and whose height overlaps
   it (both rejects of the pair loop, in the DTCM), or e */
#pragma section ITCM begin /* hot: every collider pair, every frame (fast_mod_build ITCM) */
static const CoopCcF *Coop_CcScan(const CoopCcF *q, const CoopCcF *e, const CoopCcF *hd) {
    u32 hf = hd->f, hv = hd->v;
    fx32 hy = hd->y, hh = hd->h;
    for (; q < e; q++)
        if ((hf & q->v) | (hv & q->f)) {
            fx32 sy = q->y - hy;
            if ((sy < 0 ? q->h + sy : hh - sy) > 0)
                break;
        }
    return q;
}
#pragma section ITCM end
static struct CoopCcG { fx32 x, y, z, h, r; u32 o; } sCcG[COOP_CC_N];
static dCc_c *sCcL[COOP_CC_N];
#if !COOP_OPT_CC_NOSHIFT || COOP_LOG
static u32 sCcO[COOP_CC_N]; /* (the owners Coop_CcGatherShift read) */
#endif
/* GetPos and GetOwnerID without the virtual call for the two collider
   classes there are (dCcAc_c: its owner's mPos; dCcAcPos_c: its own pos at
   0x34; both: the owner's (0x30) uniqueID), any other through its vtable */
extern "C" char _ZN7dCcAc_c6GetPosEv[], _ZN10dCcAcPos_c6GetPosEv[];
extern "C" char _ZN7dCcAc_c10GetOwnerIDEv[], _ZN10dCcAcPos_c10GetOwnerIDEv[];
static inline const Vector3 *Coop_CcPos(dCc_c *c) {
    void *f = (*(void ***)c)[2];
    if (f == (void *)_ZN7dCcAc_c6GetPosEv)
        return &(*(dActor_c **)((u8 *)c + 0x30))->mPos;
    if (f == (void *)_ZN10dCcAcPos_c6GetPosEv)
        return (const Vector3 *)((u8 *)c + 0x34);
    return &c->GetPos();
}
static inline u32 Coop_CcOwn(dCc_c *c) {
    void *f = (*(void ***)c)[3];
    if (f == (void *)_ZN7dCcAc_c10GetOwnerIDEv || f == (void *)_ZN10dCcAcPos_c10GetOwnerIDEv)
        return (*(dActor_c **)((u8 *)c + 0x30))->uniqueID;
    return c->GetOwnerID();
}
static void Coop_CcPut(int i, dCc_c *c, u32 o) {
    const Vector3 *p = Coop_CcPos(c);
    sCcF[i].f = c->flags;
    sCcF[i].v = c->vulnFlags;
    sCcF[i].y = p->y;
    sCcF[i].h = c->height;
    sCcG[i].x = p->x;
    sCcG[i].y = p->y;
    sCcG[i].z = p->z;
    sCcG[i].h = c->height;
    sCcG[i].r = c->radius;
    sCcG[i].o = o;
}
static void Coop_CcSnap(int i, int n) {
    for (; i < n; i++)
        Coop_CcPut(i, sCcL[i], Coop_CcOwn(sCcL[i]));
}
/* The list into sCcL as Coop_CcCanon then the walk would leave it (native
   sync: the players' colliders first, by aid, stable, at most 12; the rest
   in list order), each owner read once (sCcO), the list itself untouched;
   -1 when it holds more than COOP_CC_N (the list walk: Coop_CcCanon). */
#if !COOP_OPT_CC_NOSHIFT || COOP_LOG
static int Coop_CcGatherShift(void) {
    dCc_c *pl[12], *c;
    u32 po[12], uid[4];
    int aid[12], ua[4], np = 0, no = 0, s, j, a, canon = Coop_NativeRunning();
    if (canon)
        for (s = 0; s < 4; s++) {
            CoopNsMem *pm = s != 0 ? Coop_NsMemOf(s) : 0;
            uid[s] = gPlayers[s] != 0 ? gPlayers[s]->uniqueID : 0;
            ua[s] = s == 0 ? Coop_GetLocalAid() : pm != 0 ? pm->aid : -1;
        }
    for (c = dCc_c::listHead; c != 0; c = c->next) {
        u32 o;
        if (np + no >= COOP_CC_N)
            return -1;
        o = Coop_CcOwn(c);
        a = -1;
        if (canon && np < 12)
            for (s = 0; s < 4; s++)
                if (o != 0 && o == uid[s])
                    a = ua[s];
        if (a < 0) { /* (its snapshot now, the collider's lines just read) */
            sCcL[no] = c;
            sCcO[no] = o;
            Coop_CcPut(no, c, o);
            no++;
            continue;
        }
        for (j = np; j > 0 && aid[j - 1] > a; j--) {
            pl[j] = pl[j - 1];
            po[j] = po[j - 1];
            aid[j] = aid[j - 1];
        }
        pl[j] = c;
        po[j] = o;
        aid[j] = a;
        np++;
    }
    if (np != 0) {
        for (j = no - 1; j >= 0; j--) {
            sCcL[j + np] = sCcL[j];
            sCcO[j + np] = sCcO[j];
            sCcF[j + np] = sCcF[j];
            sCcG[j + np] = sCcG[j];
        }
        for (j = 0; j < np; j++) {
            sCcL[j] = pl[j];
            sCcO[j] = po[j];
            Coop_CcPut(j, pl[j], po[j]);
        }
    }
    return np + no;
}
#endif
#if COOP_OPT_CC_NOSHIFT
#if COOP_LOG
extern "C" u32 gCoopPerfAB; /* (lab, cmd 5: bit 0x200000, this one off; coop_memo.cpp) */
#define COOP_CC_NOSHIFT_ON (!(gCoopPerfAB & 0x200000))
#else
#define COOP_CC_NOSHIFT_ON 1
#endif
/* The same order without the move (COOP_OPT_CC_NOSHIFT): the others from
   index 12 on as the list has them, the players (at most 12, by aid,
   stable) at 12 - np .. 11, just below; *start = 12 - np, the first index
   the pass walks. More others than COOP_CC_N - 12: -1, the list walk (as
   the gather above past COOP_CC_N). */
static int Coop_CcGather(int *start) {
    dCc_c *pl[12], *c;
    u32 po[12], uid[4];
    int aid[12], ua[4], np = 0, no = 12, s, j, a, canon;
#if COOP_LOG
    if (!COOP_CC_NOSHIFT_ON) {
        *start = 0;
        return Coop_CcGatherShift();
    }
#endif
    canon = Coop_NativeRunning();
    if (canon)
        for (s = 0; s < 4; s++) {
            CoopNsMem *pm = s != 0 ? Coop_NsMemOf(s) : 0;
            uid[s] = gPlayers[s] != 0 ? gPlayers[s]->uniqueID : 0;
            ua[s] = s == 0 ? Coop_GetLocalAid() : pm != 0 ? pm->aid : -1;
        }
    for (c = dCc_c::listHead; c != 0; c = c->next) {
        u32 o = Coop_CcOwn(c);
        a = -1;
        if (canon && np < 12)
            for (s = 0; s < 4; s++)
                if (o != 0 && o == uid[s])
                    a = ua[s];
        if (a < 0) { /* (its snapshot now, the collider's lines just read) */
            if (no >= COOP_CC_N)
                return -1;
            sCcL[no] = c;
            Coop_CcPut(no, c, o);
            no++;
            continue;
        }
        for (j = np; j > 0 && aid[j - 1] > a; j--) {
            pl[j] = pl[j - 1];
            po[j] = po[j - 1];
            aid[j] = aid[j - 1];
        }
        pl[j] = c;
        po[j] = o;
        aid[j] = a;
        np++;
    }
    *start = 12 - np;
    for (j = 0; j < np; j++) {
        sCcL[12 - np + j] = pl[j];
        Coop_CcPut(12 - np + j, pl[j], po[j]);
    }
    return no;
}
#else
static int Coop_CcGather(int *start) {
    *start = 0;
    return Coop_CcGatherShift();
}
#endif
#if COOP_OPT_CC_HORZSQ
#if COOP_LOG
extern "C" u32 gCoopPerfAB; /* (lab, cmd 5: bit 0x400, this one off; coop_actors.cpp) */
#define COOP_CC_SQ_ON (!(gCoopPerfAB & 0x400))
#else
#define COOP_CC_SQ_ON 1
#endif
/* 1: Vec3_HorzLen(sep) >= R for sure, i.e. overlap = R - it <= 0, from the
   square alone: cstd::sqrt(s) is (floor(sqrt(4s)) + 1) >> 1, and that is
   >= R (R >= 1) exactly when 4s >= (2R - 1)^2. Only for R < 2^27, after
   the box test (|x|, |z| <= R + 2): 4s < 2^58, nothing wraps, the same
   s32 root retail takes. Else 0: the root as before. */
static inline int Coop_CcApart(const Vector3 &sep, fx32 R) {
    u64 s, k;
    if (!COOP_CC_SQ_ON || R < 1 || R >= 0x8000000)
        return 0;
    s = (u64)((s64)sep.x * sep.x + (s64)sep.z * sep.z);
    k = (u64)(2 * R - 1);
    return (s << 2) >= k * k;
}
#if COOP_DEBUG
/* (log 223's pairs still take the root: the log line as it was) */
static inline int Coop_CcLogged(u32 a, u32 b) {
    return Coop_NativeRunning() && sNs.F < 240 && (sNs.F & 3) == 0 && Coop_PlayerAid(a) >= 0 && Coop_PlayerAid(b) >= 0;
}
#else
#define Coop_CcLogged(a, b) 0
#endif
#endif
static void Coop_CcProcess(void) {
    u32 ownerID, sharedFlags, oid;
    fx32 verticalOverlap, horizontalDistance, overlap, reach;
    Vector3 *position, separation;
    dCc_c *head, *other;
#if COOP_NATIVE && COOP_OPT_NATIVE_DIRECT
    const int skip = 0; /* (Coop_CcSkip: 0 whenever COOP_NATIVE, its Coop_On() is) */
#else
    int skip = !Coop_Native();
#endif
    int n = 0, i, j, i0;
#if COOP_PERF
    u16 t0 = OS_GetTickLo();
#endif
    n = Coop_CcGather(&i0); /* (with the first snapshot) */
    if (n >= 0) {
        for (i = i0; i < n; i++) {
            u32 hf = sCcF[i].f, hv = sCcF[i].v;
            fx32 hx = sCcG[i].x, hy = sCcG[i].y, hz = sCcG[i].z, hh = sCcG[i].h, hr = sCcG[i].r + 2;
            ownerID = sCcG[i].o;
            const CoopCcF *q, *qe = &sCcF[n];
            for (q = &sCcF[i]; (q = Coop_CcScan(q + 1, qe, &sCcF[i])) < qe;) { /* (the flag and height rejects: Coop_CcScan) */
                const CoopCcG *g;
                sharedFlags = (hf & q->v) | (hv & q->f);
                j = q - sCcF;
                g = &sCcG[j];
                separation.y = g->y - hy;
                if (separation.y < 0)
                    verticalOverlap = g->h + separation.y;
                else
                    verticalOverlap = hh - separation.y;
                if (verticalOverlap <= 0)
                    continue;
                separation.x = g->x - hx;
                separation.z = g->z - hz;
                reach = hr + g->r;
                if (separation.x > reach || -separation.x > reach || separation.z > reach || -separation.z > reach)
                    continue;
                oid = g->o;
                if ((ownerID != 0 && ownerID == oid) || (skip && Coop_CcSkip(ownerID, oid)))
                    continue;
#if COOP_OPT_CC_HORZSQ
                if (Coop_CcApart(separation, reach - 2) && !Coop_CcLogged(ownerID, oid))
                    continue; /* (overlap <= 0 below) */
#endif
                horizontalDistance = Vec3_HorzLen(&separation);
                if (horizontalDistance == 0) {
                    horizontalDistance = 0x1000;
                    separation.x = Coop_CcTie(ownerID, oid);
                }
                overlap = hr - 2 + g->r - horizontalDistance;
#if COOP_DEBUG
                if (Coop_NativeRunning() && sNs.F < 240 && (sNs.F & 3) == 0 && Coop_PlayerAid(ownerID) >= 0 && Coop_PlayerAid(oid) >= 0)
                    Coop_Log(223, sNs.F * 100 + Coop_PlayerAid(ownerID) * 10 + Coop_PlayerAid(oid), horizontalDistance >> 6, overlap >> 6);
#endif
                if (overlap <= 0)
                    continue;
                if (Coop_CcTouch(sCcL[i], sCcL[j], ownerID, oid, sharedFlags, separation, verticalOverlap,
                                 horizontalDistance, overlap)) {
                    Coop_CcSnap(i0, n);
                    hf = sCcF[i].f;
                    hv = sCcF[i].v;
                    hx = sCcG[i].x;
                    hy = sCcG[i].y;
                    hz = sCcG[i].z;
                    hh = sCcG[i].h;
                    hr = sCcG[i].r + 2;
                }
            }
            sCcL[i]->prev = 0;
            sCcL[i]->next = 0;
        }
        dCc_c::listHead = 0;
#if COOP_PERF
        sPfCc += (u16)(OS_GetTickLo() - t0);
#endif
        return;
    }
    if (Coop_NativeRunning())
        Coop_CcCanon();
    head = dCc_c::listHead;
    while (head != 0) {
        position = &head->GetPos();
        ownerID = head->GetOwnerID();
        for (other = head->next; other != 0; other = other->next) {
            sharedFlags = (head->flags & other->vulnFlags) | (head->vulnFlags & other->flags);
            if (sharedFlags == 0)
                continue;
            Vector3 &otherPosition = other->GetPos();
            separation.y = otherPosition.y - position->y;
            if (separation.y < 0)
                verticalOverlap = other->height + separation.y;
            else
                verticalOverlap = head->height - separation.y;
            if (verticalOverlap <= 0)
                continue;
            separation.x = otherPosition.x - position->x;
            separation.z = otherPosition.z - position->z;
            reach = head->radius + other->radius + 2;
            if (separation.x > reach || -separation.x > reach || separation.z > reach || -separation.z > reach)
                continue; /* overlap <= 0 below, without the square root */
            oid = other->GetOwnerID(); /* after the pure geometric rejects: most pairs stop there */
            if ((ownerID != 0 && ownerID == oid) || (skip && Coop_CcSkip(ownerID, oid)))
                continue;
#if COOP_OPT_CC_HORZSQ
            if (Coop_CcApart(separation, reach - 2) && !Coop_CcLogged(ownerID, oid))
                continue; /* (overlap <= 0 below) */
#endif
            horizontalDistance = Vec3_HorzLen(&separation);
            if (horizontalDistance == 0) {
                horizontalDistance = 0x1000;
                separation.x = Coop_CcTie(ownerID, oid);
            }
            overlap = head->radius + other->radius - horizontalDistance;
#if COOP_DEBUG
            if (Coop_NativeRunning() && sNs.F < 240 && (sNs.F & 3) == 0 && Coop_PlayerAid(ownerID) >= 0 && Coop_PlayerAid(oid) >= 0)
                Coop_Log(223, sNs.F * 100 + Coop_PlayerAid(ownerID) * 10 + Coop_PlayerAid(oid), horizontalDistance >> 6, overlap >> 6);
#endif
            if (overlap <= 0)
                continue;
            Coop_CcTouch(head, other, ownerID, oid, sharedFlags, separation, verticalOverlap, horizontalDistance,
                         overlap);
        }
        {
            dCc_c *next = head->next;
            head->prev = 0;
            head->next = 0;
            head = next;
            dCc_c::listHead = head;
        }
    }
#if COOP_PERF
    sPfCc += (u16)(OS_GetTickLo() - t0);
#endif
}
/* dExtShadowModel_c::RenderAll: each queued shadow volume costs two model
   renders and three matrix products, and retail draws them all, off screen
   too. One the camera's frustum misses (drawing only: no logic reads it) is
   left out here. */
extern dExtShadowModel_c *sShadowModelList;
extern u8 sShadowModelsRendered;
extern Matrix4x3 gScratchMtx;
extern "C" void MTX_Scale43_Veneer(Matrix4x3 *m, fx32 sx, fx32 sy, fx32 sz);
extern "C" void MTX_Concat43(const Matrix4x3 *a, const Matrix4x3 *b, Matrix4x3 *out);
static void Coop_ShadowRenderAll(void) {
    dExtShadowModel_c *node = sShadowModelList;
#if COOP_PERF
    u16 t0 = OS_GetTickLo();
#endif
    for (; node != 0; node = node->next) {
        ModelComponents *model = node->data;
        Vector3 vp;
        fx32 r = node->scale.x;
        if (node->scale.y > r)
            r = node->scale.y;
        if (node->scale.z > r)
            r = node->scale.z;
        MTX_MultVec43((const Vector3 *)(const void *)&node->mat->t, &gViewMtx, &vp);
#if COOP_PERF
        sPfShN++;
#endif
        if (gClipper.ClipSphere(vp, (r << 1) + 0x10000, 0) == 0x7fffffff) {
#if COOP_PERF
            sPfShCut++;
#endif
            continue;
        }
        MTX_Scale43_Veneer(&gScratchMtx, node->scale.x, node->scale.y, node->scale.z);
        MTX_Concat43(&gScratchMtx, node->mat, &gScratchMtx);
        gScratchMtx.t.y += 0x2000;
        MTX_Concat43(&gScratchMtx, &gViewMtx, &gScratchMtx);
        model->SetShadowMask(node->opacity);
        model->Render(&gScratchMtx, 0);
        model->SetShadowDraw(node->opacity, 1);
        model->Render(&gScratchMtx, 0);
    }
    sShadowModelsRendered = 1;
#if COOP_PERF
    sPfSh += (u16)(OS_GetTickLo() - t0);
#endif
}
/* The far other player (CamBits 7, Coop_OtherCam) and what goes with it:
   its ridden shell, its eggs, a Bob-omb or baby penguin it holds (their
   Render only draws the model). Drawing only. */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int Coop_FarHeld(dActor_c *a) {
    int s;
    for (s = 1; s < COOP_MAX_PLAYERS; s++) { /* (the 2-player mode: slot 1 alone) */
        daPly_c *q = gPlayers[s];
        if (q == 0 || !(CamBits((dActor_c *)q) & 4))
            continue;
        if (a == (dActor_c *)(void *)q || a == (dActor_c *)(void *)q->mRidingShell)
            return 1;
        if (a->actorID == 9 ? ((daYegg_c *)a)->mPlayer == q
                            : a == q->mHeldObj && (a->actorID == 0xce || a->actorID == 0x100))
            return 1;
    }
    return 0;
}
#pragma section ITCM end
/* dActor_c::DropShadow*: retail leaves the shadow out at mFlags 0x10, which
   BeforeBehavior took from the camera (far 0x10, culled 0x18, room 0x38).
   In a session mFlags holds the logic's view of both players, so what ran
   near the other one queued its shadow here with no model under it. The
   shadow list is drawing only: this console's camera decides (CamBits).
   Players keep retail's rule (never far), the far other player goes. */
extern "C" char _ZN8dActor_c19DropShadowRadHeightER17dExtShadowModel_cR9Matrix4x3iih[];
extern "C" char _ZN8dActor_c18DropShadowScaleXYZER17dExtShadowModel_cR9Matrix4x3iiih[];
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int Coop_ShadowOff(dActor_c *a) {
    int off;
    if (!Coop_NativeRunning())
        return a->mFlags & 0x10;
    off = (a->actorID == 0xbf ? (a->mFlags & 0x10) : (CamBits(a) & 2)) || Coop_FarHeld(a);
#if COOP_PERF
    if (off)
        sShOff++;
#endif
    return off;
}
#pragma section ITCM end
#pragma section ITCM begin /* (lab LAB_CACHE 4P profile: I-cache misses per byte, fast_mod_build ITCM) */
extern "C" void Coop_DropShadowRH(dActor_c *a, dExtShadowModel_c *s, Matrix4x3 *m, fx32 r, fx32 depth,
                                  u8 op) {
    if (!Coop_ShadowOff(a))
        s->InitModel(m, r, depth, r, op);
}
extern "C" void Coop_DropShadowXYZ(dActor_c *a, dExtShadowModel_c *s, Matrix4x3 *m, fx32 x, fx32 y,
                                   fx32 z, u8 op) {
    if (!Coop_ShadowOff(a))
        s->InitModel(m, x, y, z, op);
}
#pragma section ITCM end
/* An update that runs for the other player alone (Coop_NsCull) starts no
   new particle system on this console: Manager::AddSystem pops
   mFreeSystems.head, and with it 0 every spawn fails as on a full pool
   (retail: the callers get 0 and skip; live emitters go on). Particles are
   per console already (their own random state and pool; the camera's
   weather, the pause). Put back at every COOP_RNG_BACK. Not for: bosses,
   our player, the other one unless off screen or far (CamBits 3 / 7: not
   drawn here; its own console spawns them), Mr. I and Pokey (their
   death smoke takes FromUniqueID of New's result unchecked: 0 reads junk). */
/* (sFxHid: Coop_AddSystem, the particle manager's spawn, gives none) */
extern "C" char _ZN8Particle7Manager9AddSystemEiR7Vector3[];
static u32 sAddSysT[4];
static Particle::System *Coop_AddSystem(Particle::Manager *m, int def, Vector3 &pos) {
    if (sFxHid && gParticleControl != 0 && m == gParticleControl->mManager)
        return 0; /* (as its free list empty: nothing taken) */
    return ((Particle::System * (*)(Particle::Manager *, int, Vector3 &))(void *)sAddSysT)(m, def, pos);
}
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static void Coop_FxHide(dActor_c *a, int boss) {
    Particle::Manager *m;
    u32 id = a->actorID;
#if COOP_PERF
    sPfOthA = a; /* (log 80: an update for the other player alone) */
#endif
    if (boss || sFxHid || id == 0xf0 || id == 0xf1 || id == 0x106 || id == 0x107 ||
        (id == 0xbf && (!Coop_OtherSlot(a) || !(CamBits(a) & 1))))
        return;
    if (gParticleControl == 0 || (m = gParticleControl->mManager) == 0)
        return;
    sFxHid = 1;
#if COOP_PERF
    sFxN++;
#endif
}
#pragma section ITCM end
/* NumStars: the save's star bits counted, course 0..0x1d, bit 0..7 (retail
   asks IsStarCollected 240 times; the HUD counts every frame) */
extern "C" char _Z8NumStarsv[];
extern unsigned char gCourseStarBits[];
extern "C" u8 Coop_NumStars(void) {
    static const u8 sNib[16] = {0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4};
    u32 count = 0;
    int c;
    for (c = 0; c < 0x1e; c++) {
        u32 b = gCourseStarBits[c];
        count += sNib[b & 15] + sNib[b >> 4];
    }
    return (u8)count;
}
static void Coop_BossHooks(void) {
    Coop_Hook(_Z8NumStarsv, (void *)&Coop_NumStars, 0);
    Coop_Hook(_ZN8Particle7Manager9AddSystemEiR7Vector3, (void *)&Coop_AddSystem, sAddSysT);
    Coop_Hook(_ZN8dActor_c13ClosestPlayerEv, (void *)&Coop_ClosestPlayer, 0);
    Coop_Hook(_ZN8dActor_c13DistToCPlayerEv, (void *)&Coop_DistToC, 0);
    Coop_Hook(_ZN8dActor_c22ClosestNonVanishPlayerEv, (void *)&Coop_ClosestNonVanish, 0);
    Coop_Hook((void *)&Camera_EaseOutToward, (void *)&Coop_CamEase, sCamEaseT);
    Coop_Hook((void *)&dCc_c::Process, (void *)&Coop_CcProcess, 0);
    Coop_Hook((void *)&dExtShadowModel_c::RenderAll, (void *)&Coop_ShadowRenderAll, 0);
    Coop_Hook(_ZN8dActor_c19DropShadowRadHeightER17dExtShadowModel_cR9Matrix4x3iih, (void *)&Coop_DropShadowRH, 0);
    Coop_Hook(_ZN8dActor_c18DropShadowScaleXYZER17dExtShadowModel_cR9Matrix4x3iiih, (void *)&Coop_DropShadowXYZ, 0);
#if COOP_PERF
    Coop_Hook(_ZN10fManager_c8mainLoopEv, (void *)&Coop_PerfMainLoop, 0);
#endif
}
extern "C" void Coop_ActorHooks(void); /* coop_actors.cpp: its hooks, each frame */
#if COOP_OPT_HOOK_B && COOP_LOG
static u32 sHookBAb; /* (the A/B bit Coop_BossHooks last ran with) */
#endif
static void Coop_CapHookIn(void) {
    fBase_c *sc = (fBase_c *)gCurrentScene;
    volatile u32 *f = (volatile u32 *)(void *)&CapIconMgr_Update;
    Coop_ActorHooks();
    Coop_LoadFileHook();
#if COOP_OPT_HOOK_B && COOP_LOG
    if (f[0] == 0xe51ff004u && (gCoopPerfAB & 0x400000) != sHookBAb) {
        sHookBAb = gCoopPerfAB & 0x400000; /* (lab, cmd 5: in a stage, b or ldr pc again as that bit says) */
        Coop_BossHooks();
        return;
    }
#endif
    if (!Coop_IsActive() || sc == 0 || sc->actorID != 3 || f[0] == 0xe51ff004u)
        return;
    Coop_Log(85, (int)(u32)f, (int)f[0], (int)(u32)(void *)&Coop_CapTick); /* the hook goes in */
    f[0] = 0xe51ff004u;
    f[1] = (u32)(void *)&Coop_CapTick;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
    Coop_CapEnemyHook();
#if COOP_OPT_HOOK_B && COOP_LOG
    sHookBAb = gCoopPerfAB & 0x400000;
#endif
    Coop_BossHooks();
    {   /* the stage's first frame ran the retail tick for our player alone:
           its own character's caps were set aside (state 2, never looked at
           again); looked at anew, the same way on both consoles */
        int i;
        for (i = 0; i < 3; i++)
            gCapIconRequestFlags[i] &= ~3;
        sCapAs = 0xff; /* (Coop_CapTick: a new level's lists) */
    }
}

/* "YOU ARE" in its figure's voice. EnterPlayerSelectIntro ends with
   Sound_PlayBank2_2D(0x122): NCS_SE_BTL_YOU_ARE (NCS_SEQARC_SYSTEM, bank
   NCS_BANK_SE_VOICE_YOSSY), the only "YOU ARE" voice in the archive (VS mode
   has Yoshis only; no Mario/Luigi/Wario one, used or not). Instead: the
   voice a character says walking out of its door, NCS_SE_VO_AFTER_CHG
   (NCS_SEQARC_VOICE 0x21 + 0x40 * character: what Coop_DoorSwing and the
   retail door play through PlayCharVoice; 2D here, PlayCharVoice2D's
   Play2D(1, ...)), for this console's figure (the host's 0, the guest's 1)
   dressed as Mario, Luigi or Wario; a Yoshi keeps 0x122.
   Its clips need the character's two voice wave archives (NCS_WAVE_SE_VOICE_x
   and _x_MG; the banks are resident); the lobby's group (0x2b,
   NCS_GRP_VS_CASTLE) has Yoshi's only. They are loaded above it once per
   lobby, as soon as the figure's character is known (a frame's file read,
   during the lobby, not at "YOU ARE"); the main menu's group load (state
   sHeapStateAfterBaseGroup) frees them. While they are in, 0x122 plays at volume 0 (its
   NNSSndSeqParam in the resident seqarc: bank u16, volume u8, ...), put back
   when the lobby is gone or the voice cannot play.
   The guest's arrow: Coop_IntroLink set gLinkLocalPlayerId (GetLocalPlayerId)
   back to 0 with the fade to the main menu, and dEntObj_c's Behavior puts
   the arrow over GetLocalPlayerId()'s figure every frame (SetMarkerPosition,
   while mAnimActive): it jumped onto the host's figure for the whole fade.
   Now it goes back to 0 the first frame the lobby is gone (CleanupResources
   drops sEntryGraphCallback in the same call that lets the next scene spawn,
   which can only happen the frame after: the main menu's init, whose sound
   group load needs Link_IsNotHost() == 0, sees it 0). */
extern "C" u8 gLinkLocalPlayerId;
static const u8 sVoiceWar[3][2] = {{37, 41}, {39, 42}, {38, 43}};
static dScEntry_c *sVoiceScene;
extern "C" void *NNS_SndArcGetSeqArcParam(int kind, int id);
static u8 sVoiceTried, sVoiceSaid, sVoiceMute; /* sVoiceMute: 1 + 0x122's volume, 0 untouched */
static u8 sAidHold;
extern "C" void Coop_IntroAid(void) {
    if (Coop_EntryScene() != 0)
        sAidHold = 1; /* Coop_EntryVoice, once the lobby is gone */
    else
        gLinkLocalPlayerId = 0;
}
static void Coop_MbBeep(void); /* (the end of this file) */
static void Coop_EntryVoice(dScEntry_c *s) {
    u8 *prm = (u8 *)NNS_SndArcGetSeqArcParam(2, 0x122);
    int c, i, ok;
    u32 n;
    Coop_MbBeep();
    if (s == 0) {
        if (sVoiceMute != 0 && prm != 0)
            prm[2] = (u8)(sVoiceMute - 1);
        sVoiceMute = 0;
        sVoiceScene = 0;
        if (sAidHold) {
            sAidHold = 0;
            gLinkLocalPlayerId = 0;
        }
        return;
    }
    if (s != sVoiceScene) {
        sVoiceScene = s;
        sVoiceTried = 0;
        sVoiceSaid = 0;
    }
    c = Coop_MyLobbyChar();
    ok = c >= 0 && c <= 2;
    if (ok && !sVoiceTried) {
        sVoiceTried = 1;
        for (i = 0; i < 2; i++) {
            int w;
            if ((n = Coop_WarNeed(sVoiceWar[c][i])) == 0 || n + 0x100 > NNS_SndHeapGetFreeSize(sSndHeap))
                continue;
            w = Watchdog_Suspend(&gWatchdog); /* as LoadSoundGroup loads a group */
            NNS_SndArcLoadWaveArc(sVoiceWar[c][i], sSndHeap);
            Watchdog_ResetBase(&gWatchdog);
            Watchdog_SetSuspended(&gWatchdog, w);
        }
    }
    ok = ok && Coop_WarNeed(sVoiceWar[c][0]) == 0 && Coop_WarNeed(sVoiceWar[c][1]) == 0;
    if (prm != 0) {
        if (ok && sVoiceMute == 0) {
            sVoiceMute = (u8)(prm[2] + 1);
            prm[2] = 0;
        } else if (!ok && sVoiceMute != 0) {
            prm[2] = (u8)(sVoiceMute - 1);
            sVoiceMute = 0;
        }
    }
    if (Coop_IntroScene() != 0 && !sVoiceSaid) { /* its enter step ran this frame or the last */
        sVoiceSaid = 1;
        if (sVoiceMute != 0)
            Sound::Play2D(1, 0x21 + 0x40 * c);
    }
}

/* The guest's "LOADING GAME DATA..." (dScMB_c, scene 0x168, link mode 2:
   Coop_GuestWaitLink) with the lobby's waiting beep. dScMB_c plays no loop of
   its own (only 0x11f, NCS_SE_BTL_FINISH_DOWNLOAD, with its fade to the
   lobby); the beep is dScEntry_c::UpdateRecruit's: Sound_PlayIfNotActive(h,
   2, 0x11c) every frame, NCS_SE_BTL_CONNECTING (NCS_SEQARC_SYSTEM, bank
   NCS_BANK_SE_SYSTEM on NCS_WAVE_RESIDENT: all in the static group, so no
   group to load, and no music). The sound registry (gSoundRegistry) keeps
   a sound only while it is asked for again before each frame's sweep
   (Sound_Update, SndRegTable_Sweep), so asking every frame here loops it, and
   it stops once the guest leaves link mode 2 for the lobby (Coop_GuestWaitLink
   drops to 0 as the scene starts its fade and chime) or the scene is gone
   (dScene_c::BeforeCleanupResources clears the registry). */
int Sound_PlayIfNotActive(int handle, int bank, int id, short arg);
extern "C" int Link_GetMode(void); /* the link mode */
static int sMbBeep;
static void Coop_MbBeep(void) {
    fBase_c *sc = gCurrentScene;
    if (sc == 0 || sc->actorID != 0x168 || Link_GetMode() != 2 || !Coop_IsActive() || Coop_IsHost()) {
        sMbBeep = 0;
        return;
    }
    sMbBeep = Sound_PlayIfNotActive(sMbBeep, 2, 0x11c, 0);
}

#if COOP_DEBUG
/* ---- Coop Lab (debug builds): the browser test bench's mailbox ----
   /home/yohan/Projets/cooplab runs the consoles on melonDS's core and finds
   this block by its magic in main RAM. It writes arg, then cmd, then seq + 1;
   each frame (Coop_FixStarSelIconX: every scene) a new seq runs its command
   and ack takes seq. The rest is this console's state, written every frame:
   what it sees of each slot's player (the 3D view, the palette checks).
   cmd 1: go to level arg & 0xff, entrance (arg >> 8) & 0xff, star
          (arg >> 16) & 0xff minus 1 (0: as it is) (LoadLevelNoReturn), health full.
   cmd 2: our player to (ax, ay, az), standing, angle arg if arg < 0x10000.
   cmd 3: play character arg & 3 (the file's), this level loaded again.
   cmd 4: trace the level object of death id arg (0xffff: none), log 136.
   cmd 5: gCoopPerfAB = arg (coop_memo.cpp: optimizations off, log 272).
   cmd 7: as cmd 2 for the player of aid (arg >> 16) & 3, on every console at
          session frame arg & 0xffff (Coop_LabTp, log 262), angle arg >> 18 << 4.
   hold != 0: our player kept at (ax, ay, az) every frame (the bench's drag). */
#include "nitro/os/interrupt_vblank.h"
extern "C" void LoadLevelNoReturn(int levelID, u32 entranceID, u32 starID, u32 loadMode);
extern unsigned int gNextActorUpdateMask;
extern unsigned int gActorUpdateMask;
struct CoopLabPl {
    s32 x, y, z;
    s16 ry;
    u8 ch, form, on, aid, inSes, pad;
};
struct CoopLabAnm {
    u16 bca;   /* the animation's file id (0xffff: none) */
    u16 bm;    /* the body model's slot (GetBodyModelID: 4 metal) */
    u32 body;  /* that model (dExtAnm2Model_c *): the bench reads its frame */
};
struct CoopLab {
    char magic[8];
    volatile u32 cmd, arg, seq, ack;
    u32 vbl;
    s8 level, area;
    u8 aid, phase, nm, isHost, connected, star;
    s32 F;
    u32 hash;
    CoopLabPl pl[COOP_MAX_PLAYERS]; /* by slot (0: ours) */
    u32 tick;                       /* frames of the game (this tick's calls) */
    u32 holdN, holdMs, holdMax;     /* lockstep holds (log 181): count, time, longest */
    s16 stFps, stPing;              /* the touch screen counter's (coop_stats.cpp) */
    u16 stLate, stLost;             /* ...its last second's late frames, vblanks lost */
    u32 rxN;                        /* packets received */
    s32 ax, ay, az;                 /* cmd 2's position (fx32) */
    u8 hold, ver;                   /* 164: hold (see above); 3 */
    u16 pad;
    CoopLabAnm anim[COOP_MAX_PLAYERS]; /* 168: each slot's body animation */
    u32 actList;                       /* 200: &sActorList (the bench walks it) */
    u32 tabA, tabB;                    /* the animation handles' tables (196 + 540) */
    u32 heapMax, heapLeft;             /* 212: the root heap: its largest free block, all it has free */
};
extern "C" s16 gCoopLabSt[4];
extern "C" CoopLab gCoopLab;
CoopLab gCoopLab = {{'C', 'O', 'O', 'P', 'L', 'A', 'B', '1'}};
extern "C++" s8 gCurrentAreaId;
extern SharedFilePtr *const gPlayerAnimFiles[196];
extern SharedFilePtr *const gPlayerAnimFilesPart2[540];
struct ActorList;
extern ActorList sActorList;
static void Coop_LabTick(void) {
    CoopLab *l = &gCoopLab;
    const CoopRuntime *rt = COOP_RT;
    int s;
    if (l->seq != l->ack) {
        u32 a = l->arg;
        if ((l->cmd == 1 || l->cmd == 3) && gPlayers[0] != 0 && !(gNextActorUpdateMask & 0x40000000)) {
            if (l->cmd == 3) {
                gSaveBlock.file.mCharacter = (u8)(a & 3);
                a = (u8)gCurrentSublevel;
            } else {
                /* a warp is a new visit, health full: a lab warp has no way back,
                   and the hits an idle player took level after level (the
                   courtyard's Boos) then drowned it in the bay's ship, a death
                   to the castle grounds on that console alone (4P sweep L10/L11) */
                gPlayerHealth[0] = 0x880;
            }
            LoadLevelNoReturn((int)(a & 0xff), (a >> 8) & 0xff, (u32)(int)(((a >> 16) & 0xff) - 1), 0);
            gNextActorUpdateMask |= 0x40000000; /* (as Coop_FollowTo) */
            gActorUpdateMask = gNextActorUpdateMask;
        }
#if COOP_LOG
        if (l->cmd == 5)
            gCoopPerfAB = a; /* (coop_memo.cpp: the CPU work's A/B) */
#endif
        if (l->cmd == 4)
        {
            sLabTrDid = (s32)(s16)(u16)a; /* (0xffff: off) */
            sLabTrF = (a >> 16) != 0 ? (s32)(a >> 16) : 128; /* (debug: the traced frames' start) */
        }
        if (l->cmd == 6 && (a & 3) == 0 && a >= 0x02000000 && a < 0x02400000) {
            /* a word poked (debug: save flags, a boss's hit points): (old & ay) | ax */
            u32 *w = (u32 *)a;
            *w = (*w & (u32)l->ay) | (u32)l->ax;
            DC_FlushRange(w, 4);
        }
        if (l->cmd == 7 && sNs.phase == 1) { /* aid (bits 16-17)'s player to (ax, ay, az) at session frame arg & 0xffff, angle arg >> 18 << 4 */
            sLabTpF = (s32)(a & 0xffff);
            sLabTpAid = (u8)((a >> 16) & 3);
            sLabTpRy = (s16)(u16)((a >> 18) << 4);
            sLabTpX = l->ax; sLabTpY = l->ay; sLabTpZ = l->az;
        }
        if (l->cmd == 2 && gPlayers[0] != 0) {
            daPly_c *p = gPlayers[0];
            p->mPos.x = p->mPrevPos.x = l->ax;
            p->mPos.y = p->mPrevPos.y = l->ay;
            p->mPos.z = p->mPrevPos.z = l->az;
            p->mSpeed.x = p->mSpeed.y = p->mSpeed.z = 0;
            p->mHorzSpeed = 0;
            if (a < 0x10000)
                p->mAngle.y = p->mPrevAngle.y = (s16)a;
        }
        l->ack = l->seq;
    }
    if (l->hold != 0 && gPlayers[0] != 0) {
        daPly_c *p = gPlayers[0];
        p->mPos.x = p->mPrevPos.x = l->ax;
        p->mPos.y = p->mPrevPos.y = l->ay;
        p->mPos.z = p->mPrevPos.z = l->az;
        p->mSpeed.x = p->mSpeed.y = p->mSpeed.z = 0;
        p->mHorzSpeed = 0;
    }
    l->ver = 3;
    l->vbl = OS_GetVBlankCount();
    l->level = gCurrentSublevel;
    l->area = gCurrentAreaId;
    l->aid = (u8)Coop_GetLocalAid();
    l->phase = sNs.phase;
    l->nm = sNs.nm;
    l->isHost = rt != 0 ? rt->isHost : 0;
    l->connected = rt != 0 ? (u8)rt->connectedMask : 0;
    l->star = (u8)gCurrentStarId;
    l->F = sNs.F;
    l->hash = sNs.hashOut;
    l->tick++;
    l->holdN = sHoldN;
    l->holdMs = sHoldMs;
    l->holdMax = sHoldMax;
    l->stFps = gCoopLabSt[0];
    l->stPing = gCoopLabSt[1];
    l->stLate = (u16)gCoopLabSt[2];
    l->stLost = (u16)gCoopLabSt[3];
    l->rxN = sRxN;
    for (s = 0; s < COOP_MAX_PLAYERS; s++) {
        CoopLabPl *q = &l->pl[s];
        daPly_c *p = gPlayers[s];
        q->on = p != 0;
        if (p == 0)
            continue;
        q->x = p->mPos.x;
        q->y = p->mPos.y;
        q->z = p->mPos.z;
        q->ry = p->mAngle.y;
        q->ch = (u8)(p->mCharacter & 3);
        q->form = (u8)(p->param1 & 3);
        q->aid = (u8)(s == 0 ? Coop_GetLocalAid() : Coop_PuppetToAid(s));
        q->inSes = (u8)(s == 0 || (Coop_NativeRunning() && Coop_NsHasSlot(s)));
    }
    /* (no pointer followed here: a level loading leaves gPlayers[] on freed
       actors for a while; the bench reads RAM, which cannot fault) */
    for (s = 0; s < COOP_MAX_PLAYERS; s++) {
        CoopLabAnm *m = &l->anim[s];
        daPly_c *p = gPlayers[s];
        u32 k;
        m->bca = 0xffff;
        m->bm = 0;
        m->body = 0;
        if (p == 0 || gCurrentScene == 0 || *(u16 *)((u8 *)gCurrentScene + 0xc) != 3)
            continue; /* (the stage scene only: overlay 2's tables) */
        k = p->mCharFileBase + (p->param1 & 3);
        m->bca = (u16)k; /* the table's index: the bench reads the handle */
        m->bm = (u16)(p->mIsMetal ? 4 : (p->param1 & 0xff)); /* (GetBodyModelID) */
        m->body = (u32)p->mModels.mBodyModels[m->bm < 5 ? m->bm : 0];
    }
    if ((l->tick & 15) == 0 && Memory::rootHeapPtr != 0) {
        l->heapMax = Memory::rootHeapPtr->VMaxAllocatableSize();
        l->heapLeft = Memory::rootHeapPtr->VMemoryLeft();
    }
    l->actList = (u32)&sActorList;
    l->tabA = (u32)gPlayerAnimFiles;
    l->tabB = (u32)gPlayerAnimFilesPart2;
    DC_FlushRange(l, sizeof(*l)); /* (the bench reads RAM) */
}
extern "C" void Coop_LabSolo(void) { Coop_LabTick(); }
#endif
