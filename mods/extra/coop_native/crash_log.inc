/* coop_native.cpp's part: crash and hang reports (logs 39-43). Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- crash and hang reports (log 39-43) ----
   An exception (data abort, undefined instruction) and a frozen game loop
   both leave the screen still. Both are logged with where the CPU was:
     39 pc_hi pc_lo cpsr     40 lr_hi lr_lo sp_lo     41 r0_hi r0_lo mode
     42 F main-loop-step n   43 pc_hi pc_lo thread_lo   (hang, from vblank)
   (coop_log prints at most 6 digits per value: addresses go in halves.) */
#include "nitro/os/os_exceptions.h"
#include "nitro/os/os_interrupts.h"
#include "nitro/os/os_threads.h"
#include "nitro/hw/memory_map_tcm.h"
#include "nitro/os/os_cpu_mode.h"
extern "C" {
void OS_SetUserExceptionHandler(OSExceptionHandler handler, void *arg);
void coop_crash_entry(u32 context, void *arg);
extern s32 g_global_timer;
extern u32 g_main_loop_step; /* the main loop's current step */
}
#if COOP_LOG /* crash and hang reports, for the journal only */
static u8 s_crash_in, s_crash_on;
static OSIrqFunction s_vblank_prev;
static s32 s_watchdog_timer;
static u16 s_watchdog_count, s_watchdog_said;
extern "C" void coop_crash_log_exception(u32 ctx) { /* (from coop_crash_exception, on its own stack) */
    const u32 *c = (const u32 *)ctx;
    if (c != 0 && !s_crash_in) {
        s_crash_in = 1;
        coop_log(39, (int)(c[16] >> 16), (int)(c[16] & U16_MAX), (int)(c[0] & U8_MAX));
        coop_log(40, (int)(c[15] >> 16), (int)(c[15] & U16_MAX), (int)(c[14] & U16_MAX));
        coop_log(41, (int)(c[1] >> 16), (int)(c[1] & U16_MAX), (int)(c[29] & HW_PSR_CPU_MODE_MASK));
        coop_log(42, (int)s_sync.F, (int)(g_main_loop_step & U8_MAX), 0);
    }
}
/* VBlank: when the game loop has not moved for ~5.5 s (longer than the
   session's own 5 s wait), log where the CPU was interrupted (the BIOS
   frame at the top of the IRQ stack holds its return address) and where the
   main thread last stood, three times a second apart. */
static void coop_vblank_watch(void) {
    if (s_vblank_prev)
        s_vblank_prev();
    if (g_global_timer != s_watchdog_timer) {
        s_watchdog_timer = g_global_timer;
        s_watchdog_count = 0;
        s_watchdog_said = 0;
        return;
    }
    if (++s_watchdog_count >= 330 && s_watchdog_said < 3 && (s_watchdog_count - 330) % 60 == 0) {
        u32 ipc = *(volatile u32 *)(HW_DTCM_IRQ_STACK_END - 4) - 4;
        const OSContext *m = &OSi_LauncherThread.context;
        s_watchdog_said++;
        coop_log(43, (int)(ipc >> 16), (int)(ipc & U16_MAX), (int)((u32)OSi_ThreadInfo.current & U16_MAX));
        coop_log(42, (int)s_sync.F, (int)(g_main_loop_step & U8_MAX), s_watchdog_said);
        coop_log(40, (int)(m->pc_plus4 >> 16), (int)(m->pc_plus4 & U16_MAX), (int)(m->lr & U16_MAX));
    }
}
static void coop_crash_log_on(void) {
    if (s_crash_on)
        return;
    s_crash_on = 1;
    OS_SetUserExceptionHandler(coop_crash_entry, &OSi_LauncherThread); /* (coop_crash.cpp: the journal's lines, then the screen) */
    {
        OSIntrMode e = OS_DisableInterrupts();
        s_vblank_prev = OS_GetIrqFunction(OS_IE_V_BLANK);
        OS_SetIrqFunction(OS_IE_V_BLANK, coop_vblank_watch);
        OS_RestoreInterrupts(e);
    }
}
#else
static inline void coop_crash_log_on(void) {}
#endif

/* Sessions start mid-level, when both consoles are in the same level: frame
   0 there, each player where it stands; the other player appears at frame
   COOP_LS_MEET, where both reseed the random states (coop_meet_sync). */
static void coop_egg_reset(void);
static u8 coop_egg_of(daPly_c *p);
static void coop_eggs_drop(daPly_c *p);
static void coop_eggs_give(daPly_c *p, u8 egg);
extern "C" u8 g_carried_yoshi_egg_params; /* the egg Yoshi takes to the next level (player Behavior / init_resources) */
static void coop_share_reset(void);
/* A session starts (coop_meet_now): mid-level, wherever each player stands. */
static u16 s_level_age; /* frames in this level (coop_transfer_reset) */
static u16 s_level_visit; /* levels entered (coop_transfer_reset) */
/* a boss arena's fight waits for the players on their way (issue #12, coop_boss_step) */
extern "C" u8 g_coop_boss_hold; /* daPly_c::start_talk: the boss's intro refused this frame */
u8 g_coop_boss_hold;
static u8 s_boss_go;  /* this visit's boss let go */
static u8 s_boss_begun; /* ...and its fight begun: its talk's box or its music seen (coop_boss_step) */
static u8 s_boss_w;   /* a player is on its way (coop_boss_want) */
static u8 s_boss_prev, s_boss_last = COOP_NO_LEVEL; /* the level we came from; the last one played */
static void coop_boss_step(void);
static int coop_boss_ask(s32 F);
static void coop_boss_session(s32 F, int ask);
static void coop_transfer_reset(void);
static void coop_transfer_clear(void);
static int coop_transfer_busy(void);
static u32 coop_transfer_unmap(u32 v);
static void coop_blob_for(int aid); /* the blob code's console (4-player mode; -1: the 2-player one's) */
/* Under a session each level object draws from its own random state, made
   from the frame and its death id: an object that differs between the two
   consoles (a world on its way) does not move the others' draws. The
   actors' state is the stream of all the rest (players, spawned things). */
#define s_rng_own COOP_HOT.rngOwn
#define s_rng_keep COOP_HOT.rngKeep
/* (and the particle systems an update for the other player alone could not
   start: coop_fx_hide) */
#define s_fx_hid COOP_HOT.fxHid
#define COOP_RNG_BACK() do { if (s_rng_own) { g_actor_rng = s_rng_keep; s_rng_own = 0; } s_fx_hid = 0; } while (0)
