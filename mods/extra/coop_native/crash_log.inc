/* coop_native.cpp's part: crash and hang reports (logs 39-43). Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- crash and hang reports (log 39-43) ----
   An exception (data abort, undefined instruction) and a frozen game loop
   both leave the screen still. Both are logged with where the CPU was:
     39 pc_hi pc_lo cpsr     40 lr_hi lr_lo sp_lo     41 r0_hi r0_lo mode
     42 F main-loop-step n   43 pc_hi pc_lo thread_lo   (hang, from vblank)
   (Coop_Log prints at most 6 digits per value: addresses go in halves.) */
#include "nitro/os/os_exceptions.h"
#include "nitro/os/os_interrupts.h"
#include "nitro/os/os_threads.h"
#include "nitro/hw/memory_map_tcm.h"
#include "nitro/os/os_cpu_mode.h"
extern "C" {
void OS_SetUserExceptionHandler(OSExceptionHandler handler, void *arg);
void Coop_CrashEntry(u32 context, void *arg);
extern s32 g_global_timer;
extern u32 g_main_loop_step; /* the main loop's current step */
}
#if COOP_LOG /* crash and hang reports, for the journal only */
static u8 sCrashIn, sCrashOn;
static OSIrqFunction sVbPrev;
static s32 sWdTimer;
static u16 sWdCount, sWdSaid;
extern "C" void Coop_CrashLogEx(u32 ctx) { /* (from Coop_CrashException, on its own stack) */
    const u32 *c = (const u32 *)ctx;
    if (c != 0 && !sCrashIn) {
        sCrashIn = 1;
        Coop_Log(39, (int)(c[16] >> 16), (int)(c[16] & U16_MAX), (int)(c[0] & U8_MAX));
        Coop_Log(40, (int)(c[15] >> 16), (int)(c[15] & U16_MAX), (int)(c[14] & U16_MAX));
        Coop_Log(41, (int)(c[1] >> 16), (int)(c[1] & U16_MAX), (int)(c[29] & 0x1f));
        Coop_Log(42, (int)sNs.F, (int)(g_main_loop_step & U8_MAX), 0);
    }
}
/* VBlank: when the game loop has not moved for ~5.5 s (longer than the
   session's own 5 s wait), log where the CPU was interrupted (the BIOS
   frame at the top of the IRQ stack holds its return address) and where the
   main thread last stood, three times a second apart. */
static void Coop_VbWatch(void) {
    if (sVbPrev)
        sVbPrev();
    if (g_global_timer != sWdTimer) {
        sWdTimer = g_global_timer;
        sWdCount = 0;
        sWdSaid = 0;
        return;
    }
    if (++sWdCount >= 330 && sWdSaid < 3 && (sWdCount - 330) % 60 == 0) {
        u32 ipc = *(volatile u32 *)(HW_DTCM_IRQ_STACK_END - 4) - 4;
        const OSContext *m = &OSi_LauncherThread.context;
        sWdSaid++;
        Coop_Log(43, (int)(ipc >> 16), (int)(ipc & U16_MAX), (int)((u32)OSi_ThreadInfo.current & U16_MAX));
        Coop_Log(42, (int)sNs.F, (int)(g_main_loop_step & U8_MAX), sWdSaid);
        Coop_Log(40, (int)(m->pc_plus4 >> 16), (int)(m->pc_plus4 & U16_MAX), (int)(m->lr & U16_MAX));
    }
}
static void Coop_CrashLogOn(void) {
    if (sCrashOn)
        return;
    sCrashOn = 1;
    OS_SetUserExceptionHandler(Coop_CrashEntry, &OSi_LauncherThread); /* (coop_crash.cpp: the journal's lines, then the screen) */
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
extern "C" u8 g_carried_yoshi_egg_params; /* the egg Yoshi takes to the next level (player Behavior / init_resources) */
static void Coop_ShareReset(void);
/* A session starts (Coop_MeetNow): mid-level, wherever each player stands. */
static u16 sLvAge; /* frames in this level (Coop_WxReset) */
/* a boss arena's fight waits for the players on their way (issue #12, Coop_BossStep) */
extern "C" u8 gCoopBossHold; /* daPly_c::start_talk: the boss's intro refused this frame */
u8 gCoopBossHold;
static u8 sBossGo;  /* this visit's boss let go */
static u8 sBossBegun; /* ...and its fight begun: its talk's box or its music seen (Coop_BossStep) */
static u8 sBossW;   /* a player is on its way (Coop_BossWant) */
static u8 sBossPrev, sBossLast = COOP_NO_LEVEL; /* the level we came from; the last one played */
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
#define COOP_RNG_BACK() do { if (sRngOwn) { g_actor_rng = sRngKeep; sRngOwn = 0; } sFxHid = 0; } while (0)
