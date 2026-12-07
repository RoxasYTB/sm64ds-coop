/* sm64ds-coop: frame pacing and a second packet under a lockstep session.
   A mods/extra file (no retail slot). Timing only: which frame runs and the
   records it reads are the same on both consoles whatever this does; only
   when the main loop wakes and how often a packet goes out change.
     - The main loop (func_020197b8) wakes once IRQ::VBlankHandler has
       counted gFrameStep vblanks (data_0209d514) while it waits
       (data_0209d4f0), but it zeroes the count after the link step: a
       hold that ran past a vblank threw that vblank away (a 3-vblank
       frame). Under a session the count runs from the last wake instead.
     - Catch-up: the console behind (the other's newest packet already
       past its frame) may wake one vblank after the last wake when its
       frame is already done. Logic is per frame: only wall time changes.
       One such frame in 4 at most (the judder spread thin), one in 2
       while the picture stands still (pause, message box, fade, door,
       star dance); a gap of under ~1.3 frames waits for such a moment, or
       a second. A one-sided hitch of k vblanks is gone in ~4k frames.
     - The frame's packet, once the radio took it within the wake's vblank,
       goes out once more: the identical bytes (a lost packet costs a
       vblank, not a frame), or, while the world transfer runs, the same
       with its next chunk (Coop_WxBuildB: twice the stream). Never on a
       catch-up frame (its next packet goes out a vblank early and must
       find the radio free), nor in a hold (it sends every period itself). */
#include "types.h"
#include "coop.h"
#include "coop_rt.h"
#include "nitro/os/interrupt.h"
#include "nitro/os/system.h"
#include "nitro/wm/wm.h"
#include "nitro/wm/wm_api.h"
extern "C" {
extern int data_0209d514; /* vblanks counted toward the main loop's wake */
extern u8 data_0209d4f0;  /* the main loop waits for it */
extern s32 gFrameStep;
extern void *data_020a0f7c; /* the link runtime */
}

static OSIrqFunction sVbNext;       /* the chain: the game's handler (or Coop_VbWatch) */
static volatile u32 sVbN;           /* vblanks seen here */
static volatile u32 sVbWake = 0xffffffff; /* sVbN at the main loop's last wake */
static volatile u8 sVbCatch;        /* this vblank may wake the loop (behind, frame done) */
static volatile u8 sPaceOn;         /* the link step since the last wake was a session's */
static volatile u8 sTxRe;           /* 1: a second packet (sTxReBuf) when the frame's send is done, 2: it is out */
static u32 sTxReVb;                 /* ...if that is still in this vblank (sVbN) */
static u16 sTxReLen, sTxReMask;
static const u8 *sTxReBuf;
static volatile u8 sTxBSt;          /* sTxB: 1 armed, 2 sent, 3 did not go (Coop_PaceBFate) */
static u8 sTxB[sizeof(CoopParentBroadcast)] __attribute__((aligned(32))); /* the second packet (the radio reads it) */
extern "C" int Coop_WxBuildB(u8 *b);
extern "C" int Coop_Tx4Len(void); /* the 4-player packets (coop_four.cpp) */
static u8 sVbOn;
#if COOP_PERF
static volatile u16 sPcGiven, sPcCatch, sPcOneVb;  /* P1 wakes, catch-up wakes, frames done in one vblank */
static u16 sPcCredit, sPcHold, sPcHoldVb, sPcLateVb;
static s16 sPcLeadMin = 127, sPcLeadMax = -128;
static u16 sPcSent, sPcBusy;
static volatile u16 sPcRe, sPcDoneLate;
static volatile u16 sPcVcS0 = 999, sPcVcS1, sPcVcD0 = 999, sPcVcD1;
#define COOP_VCOUNT (*(volatile u16 *)0x04000006)
#endif

/* Catch-up on: without it the gap a one-sided hitch leaves stays for good
   (the one ahead then waits every frame, log 83, its input read before). */
#ifndef COOP_PACE_CATCH
#define COOP_PACE_CATCH 1
#endif
#define COOP_CU_EVERY 4  /* a 1-vblank frame, then 3 whole ones at least */
#define COOP_CU_CALM 2   /* ...1 while the picture stands still */
#define COOP_CU_WAIT 30  /* frames a small gap (lead 0) waits for a still picture */
static volatile u8 sCuDid;  /* the last wake was a catch-up one (set from vblank) */
static volatile u16 sCuN;   /* catch-up wakes, for log 98 */
static u8 sCuAge = 0xff;    /* frames since the last catch-up wake */
static u8 sCuSmall;         /* frames in a row with lead 0 */
static void Coop_VbPace(void) {
    u32 n = sVbN + 1;
    sVbN = n;
    if (sPaceOn && gFrameStep == 2 && data_0209d4f0 != 0 && data_0209d514 == 0) {
        if (n - sVbWake >= 2) {
            data_0209d514 = 1; /* the link step's reset dropped the vblank(s) its hold ran through */
#if COOP_PERF
            sPcGiven++;
#endif
        } else if (sVbCatch) {
            data_0209d514 = 1; /* behind, and the frame was done within one vblank */
            sCuDid = 1;
            sCuN++;
#if COOP_PERF
            sPcCatch++;
#endif
        }
    }
#if COOP_PERF
    if (sPaceOn && n - sVbWake == 1 && data_0209d4f0 != 0)
        sPcOneVb++;
#endif
    sVbCatch = 0; /* (one vblank's credit) */
    sVbNext();    /* counts, wakes the loop at gFrameStep (only if it waits) */
    if (data_0209d514 == 0) { /* (zeroed only when it woke the loop) */
        sVbWake = n;
        sPaceOn = 0;
    }
}
static void Coop_VbPaceOn(void) {
    OSIntrMode e;
    if (sVbOn)
        return;
    sVbOn = 1;
    e = OS_DisableInterrupts();
    sVbWake = sVbN; /* (installed from the link step: the loop just woke) */
    sVbNext = OS_GetIrqFunction(OS_IE_V_BLANK);
    OS_SetIrqFunction(OS_IE_V_BLANK, Coop_VbPace);
    OS_RestoreInterrupts(e);
}

/* WM_SetMPDataToPort's callback for every link send (mods/unit0203d7b8.cpp
   Coop_OnSendDone branches here). Wireless interrupt: flags, one WM call on
   a buffer built before (txBuf or sTxB, untouched while sendBusy), nothing else. */
extern "C" void Coop_OnSendDoneX(void *arg) {
    CoopRuntime *rt = (CoopRuntime *)data_020a0f7c;
    u8 re;
    (void)arg;
    if (rt == 0)
        return;
    rt->sendBusy = 0;
    re = sTxRe;
    sTxRe = 0;
    if (re == 1 && sTxReBuf == sTxB)
        sTxBSt = 3; /* (unless it goes, below) */
#if COOP_PERF
    if (re == 1) {
        u16 vc = COOP_VCOUNT;
        if (vc < sPcVcD0) sPcVcD0 = vc;
        if (vc > sPcVcD1) sPcVcD1 = vc;
        if (sVbN != sTxReVb)
            sPcDoneLate++;
    }
#endif
    if (re != 1 || sVbN != sTxReVb || rt->wmState != COOP_WM_RUNNING)
        return; /* (late: the next frame's send must find the radio free) */
    sTxRe = 2;
    rt->sendBusy = 1;
    if (WM_SetMPDataToPort(Coop_OnSendDoneX, (const u16 *)sTxReBuf, sTxReLen, sTxReMask, COOP_PORT,
                           WM_PRIORITY_NORMAL) != WM_ERRCODE_OPERATING) {
        rt->sendBusy = 0;
        sTxRe = 0;
    } else {
        if (sTxReBuf == sTxB)
            sTxBSt = 2;
#if COOP_PERF
        sPcRe++;
#endif
    }
}

static void Coop_PaceDisarm(void) { /* (interrupts off) */
    if (sTxRe == 1 && sTxBSt == 1)
        sTxBSt = 3;
    sTxRe = 0; /* (2: one out, its end clears the radio only) */
}
/* The frame's send (Coop_NsStep, in place of its Coop_Tick). lead: the
   other's frame minus ours from its newest packet, -128 when it does not
   count (unknown, its pause, the session's start); -1 in step (it came
   ~0.65 vblank after the other's wake), >= 0 the other ahead by more than
   that, >= 1 by 2.65+ vblanks (the one ahead holds from ~4 at delay 2).
   calm: the picture stands still here. */
extern "C" void Coop_PaceTick(int lead, int calm) {
    CoopRuntime *rt = (CoopRuntime *)data_020a0f7c;
    OSIntrMode e;
    u8 busy0, cu, want;
    u16 mask;
    int len;
    Coop_VbPaceOn();
    if (lead == 0) {
        if (sCuSmall < 0xff)
            sCuSmall++;
    } else
        sCuSmall = 0;
    e = OS_DisableInterrupts();
    sPaceOn = 1;
    Coop_PaceDisarm(); /* (an older send's resend is no more wanted) */
    if (sCuDid) { /* the frame before ended a vblank early */
        sCuDid = 0;
        sCuAge = 0;
        sCuSmall = 0;
    } else if (sCuAge < 0xff)
        sCuAge++;
    /* (lead >= 1 cannot be seen on both sides: no ping-pong. A gap of a
       vblank, lead 0, waits for a still picture, else for COOP_CU_WAIT frames) */
    want = lead >= 1 ? sCuAge + 1 >= (calm ? COOP_CU_CALM : COOP_CU_EVERY)
           : lead == 0 ? sCuAge + 1 >= (calm ? COOP_CU_CALM : COOP_CU_EVERY) && (calm || sCuSmall >= COOP_CU_WAIT)
                       : 0;
    cu = COOP_PACE_CATCH && want && sVbN == sVbWake; /* (in the wake's vblank: the next one is the early wake) */
    sVbCatch = cu;
    busy0 = rt == 0 || rt->sendBusy;
    OS_RestoreInterrupts(e);
#if COOP_PERF
    if (lead != -128) {
        if (lead < sPcLeadMin) sPcLeadMin = (s16)lead;
        if (lead > sPcLeadMax) sPcLeadMax = (s16)lead;
    }
    sPcSent++;
    sPcCredit += cu;
    sPcBusy += busy0;
    {
        u16 vc = COOP_VCOUNT;
        if (vc < sPcVcS0) sPcVcS0 = vc;
        if (vc > sPcVcS1) sPcVcS1 = vc;
    }
#endif
    Coop_Tick();
    if (rt == 0 || busy0 || cu || !rt->sendBusy || sVbN != sVbWake || rt->wmState != COOP_WM_RUNNING)
        return; /* (radio busy before: txBuf is not this frame's; or no time left) */
    mask = rt->isHost ? (u16)(rt->connectedMask & 0x0e) : (u16)0x0001;
    if (mask == 0)
        return;
    len = Coop_WxBuildB(sTxB); /* (while the frame's packet is on the radio) */
    e = OS_DisableInterrupts();
    if (rt->sendBusy && sVbN == sVbWake) { /* sent, not done yet */
        sTxReBuf = len != 0 ? sTxB : rt->txBuf;
        sTxReLen = len != 0 ? (u16)len : rt->four ? (u16)Coop_Tx4Len() :
                   (u16)(rt->isHost ? sizeof(CoopParentBroadcast) : sizeof(CoopChildPacket));
        sTxReMask = mask;
        sTxReVb = sVbN;
        sTxRe = 1;
        if (len != 0)
            sTxBSt = 1;
    } else if (len != 0)
        sTxBSt = 3;
    OS_RestoreInterrupts(e);
}
/* the frame holds (Coop_NsStep): no resend, the hold sends from what it
   holds every period, and a duplicate on the radio would put that off */
extern "C" void Coop_PaceHold(void) {
    OSIntrMode e = OS_DisableInterrupts();
    Coop_PaceDisarm();
    OS_RestoreInterrupts(e);
}
/* the second packet built last (Coop_WxBuildB): 1 still to go, 2 went,
   3 did not (its chunk goes again first), 0 none; 2 and 3 are told once */
extern "C" int Coop_PaceBFate(void) {
    OSIntrMode e = OS_DisableInterrupts();
    int st = sTxBSt;
    if (st >= 2)
        sTxBSt = 0;
    OS_RestoreInterrupts(e);
    return st;
}
/* the next wake two vblanks from now, as the game counts it (the meeting:
   frame 0 held until the other's first packet, the two then start together) */
extern "C" void Coop_PaceHere(void) {
    OSIntrMode e = OS_DisableInterrupts();
    sVbWake = sVbN;
    sVbCatch = 0;
    OS_RestoreInterrupts(e);
}
/* vblanks since the main loop's last wake (0: still the wake's) */
extern "C" u32 Coop_PaceLate(void) {
    return sVbOn ? sVbN - sVbWake : 0;
}
/* catch-up wakes since the last call (log 98) */
extern "C" u32 Coop_PaceCatchN(void) {
    OSIntrMode e = OS_DisableInterrupts();
    u32 n = sCuN;
    sCuN = 0;
    OS_RestoreInterrupts(e);
    return n;
}
#if COOP_PERF
/* the end of a session frame's link step: held (it waited for the other),
   late (vblanks since the wake). Every 256 frames:
     82 P1-wakes catch-up-wakes catch-up-credits
     83 holds holds-past-a-vblank link-steps-past-a-vblank-unheld
     86 frames resends radio-busy-at-send
     87 vcount-at-send(min*1000+max) vcount-at-done(min*1000+max) done-after-its-vblank
     88 frames-done-in-one-vblank lead(min) lead(max)  (-1 in step; >= 0: catch-up wanted) */
extern "C" void Coop_PacePf(s32 F, int held, u32 late) {
    if (held) {
        sPcHold++;
        if (late)
            sPcHoldVb++;
    } else if (late)
        sPcLateVb++;
    if ((F & 255) != 255)
        return;
    Coop_Log(82, sPcGiven, sPcCatch, sPcCredit);
    Coop_Log(83, sPcHold, sPcHoldVb, sPcLateVb);
    Coop_Log(86, sPcSent, sPcRe, sPcBusy);
    Coop_Log(87, (sPcVcS0 > 999 ? 999 : sPcVcS0) * 1000 + sPcVcS1, (sPcVcD0 > 999 ? 999 : sPcVcD0) * 1000 + sPcVcD1,
             sPcDoneLate);
    Coop_Log(88, sPcOneVb, sPcLeadMin, sPcLeadMax);
    {
        OSIntrMode e = OS_DisableInterrupts();
        sPcGiven = sPcCatch = sPcOneVb = sPcRe = sPcDoneLate = 0;
        sPcVcS0 = sPcVcD0 = 999;
        sPcVcS1 = sPcVcD1 = 0;
        OS_RestoreInterrupts(e);
    }
    sPcCredit = sPcHold = sPcHoldVb = sPcLateVb = sPcSent = sPcBusy = 0;
    sPcLeadMin = 127;
    sPcLeadMax = -128;
}
#endif
