/* sm64ds-coop: frame pacing and a second packet under a lockstep session.
   A mods/extra file (no retail slot). Timing only: which frame runs and the
   records it reads are the same on both consoles whatever this does; only
   when the main loop wakes and how often a packet goes out change.
     - The main loop (run_main_loop) wakes once IRQ::v_blank_handler has
       counted g_frame_step vblanks (g_v_blanks_this_frame) while it waits
       (g_waiting_for_frame), but it zeroes the count after the link step: a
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
#include "base_types.h"
#include "coop.h"
#include "coop_rt.h"
#include "nitro/os/os_interrupts.h"
#include "nitro/os/os_cpu_mode.h"
#include "nitro/wm/wm_types.h"
#include "nitro/wm/wm_functions.h"
extern "C" {
extern int g_v_blanks_this_frame; /* vblanks counted toward the main loop's wake */
extern u8 g_waiting_for_frame;  /* the main loop waits for it */
extern s32 g_frame_step;
extern void *g_mb_segment_buffer; /* the link runtime */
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
static volatile u16 sBGone;         /* second packets that went (ever) */
static u16 sBGoneSeen;
static u8 sBDry;                    /* frames since one went (Coop_PaceBDry) */
static u8 sTxB[sizeof(CoopParentBroadcast)] __attribute__((aligned(32))); /* the second packet (the radio reads it) */
extern "C" int Coop_WxBuildB(u8 *b);
extern "C" int Coop_Tx4Len(void); /* the 4-player packets (coop_four.cpp) */
extern "C" void Coop_Tx4Relay(void);
static u8 sVbOn;
#if COOP_STATS
static volatile u16 sMissVb; /* vblanks lost (the frame not done when due) */
#endif
#if COOP_LOG
/* (debug, log 181) a frame turns late at the second vblank after its wake
   with the main loop not waiting yet: in the lockstep's hold (the others'
   input not here: the network), or in the frame's own work (the CPU) */
static volatile u8 sInHold;
static volatile u16 sLtHold, sLtCpu;
/* (log 185) second packets: the frame's packet already done / not in the
   wake's vblank (no B tried), B armed, B went, B did not go */
static volatile u16 sBNoDone, sBNoVb, sBArm, sBWent, sBLost;
#endif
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
/* ---- a late frame's next one at once (COOP_PACE_EARLY) ----
   A frame done after its second vblank (a heavy one: 2.1 vblanks of work)
   made retail sleep to the third (wait_for_next_frame, woken at a vblank only):
   every such frame a 3-vblank one, 20 fps at 105 % of the budget. Under a
   session the loop then goes on at once (the next frame is due two vblanks
   after the last vblank seen, never sooner: never above 30 fps, each
   picture shown, its 3D swapped at the vblank after its G3_SwapBuffers as
   ever). What the wake commits at its vblank (commit_display_state: OAM, visible
   planes, BG offsets, the stage's minimap affine) is that frame's state: it
   is kept here and committed at the next vblank, the one retail would have
   woken at, as retail does it (the next frame has begun by then). Timing
   only: frames and their inputs are the same; the stage's graph callback
   alone (other scenes: retail's wait). */
#ifndef COOP_PACE_EARLY
#define COOP_PACE_EARLY 1
#endif
#if COOP_PACE_EARLY
#include "nitro/gx/gx_display.h"
#include "nitro/gx/gx_2d.h"
#include "nitro/gx/gx_3d_engine.h"
#include "nitro/gx/gx_vram_load.h"
#include "nitro/hw/io_registers.h"
#include "nitro/os/os_cache_ops.h"
#include "nitro/os/os_threads.h"
#include "engine/render/sprite_oam.h"
#include "engine/math/matrix_2d.h"
extern u8 g_main_screen_layers, g_sub_screen_layers;
extern short g_bg0_h_offset, g_bg0_v_offset, g_bg1_h_offset, g_bg1_v_offset, g_bg2_h_offset, g_bg2_v_offset, g_bg3_h_offset, g_bg3_v_offset;
extern short g_sub_bg0_h_offset, g_sub_bg0_v_offset, g_sub_bg1_h_offset, g_sub_bg1_v_offset, g_sub_bg2_h_offset, g_sub_bg2_v_offset,
    g_sub_bg3_h_offset, g_sub_bg3_v_offset;
extern void *g_graph_callback;
struct CoopStageCb { /* dScStage_c::graphCallback_c */
    void *vt;
    Mat2x2 matrix;
    volatile u32 origin_x, origin_y, target_x, target_y;
};
extern CoopStageCb s_stage_graph_callback;
extern "C" OSThreadQueue g_frame_thread_queue; /* the main loop's frame wait */
extern "C" u8 g_oam_main_screen_only[];          /* OAM's single-buffer select */
extern "C" char wait_for_next_frame[];        /* the main loop's sleep on it */
static struct {
    u32 oam_main[0x100], oam_sub[0x100];
    Mat2x2 m;
    u32 ox, oy, tx, ty;
    s16 bg[16];
    u8 main, sub, single;
} sEw __attribute__((aligned(32)));
static volatile u8 sEwDue; /* a frame's commit for the next vblank */
/* the last frame began early (a late one's next): its count runs from its
   commit vblank, so this one done within its second vblank is late as well
   (2.2 vblanks of work: woken 2 frames in 5, 24 fps, for 27 the work allows);
   it begins the next at once too and is committed at the next vblank, its
   second one. Out of such a run (a frame done within its first) as before. */
static u8 sEwChain;
/* the frame held (the others' input late, Coop_PaceHold): out of step with
   them, the run ends (it woke at the vblank: in step again). Run on by one
   console alone, ahead of the others, its next frames held in turn (4P L6
   28.4 -> 23.2 fps, holds 25 -> 100) */
static volatile u8 sEwHeld;
/* and its own work more than two vblanks (OS ticks, 523656 a second): late
   wherever it had begun. One that began early and is late only for that
   (its work fit, 4P L6/L22: 1.9 vblanks) waits for its vblank as before,
   in step with the others (L22 25.3 -> 21.4 fps when it ran on) */
#define COOP_EW_WORK 17506u
#include "nitro/os/os_ticks.h"
static u32 sEwT0; /* the frame's start: its wake or its early start */
static u8 sEwFrame;        /* the frame now under way began before that vblank */
static u8 sEw3dDue;        /* its 3D reset (reset_matrix_stacks) waits for its DRAW phase */
struct CoopFader { void *vt; s32 curr_interp, speed; }; /* dFader_c */
extern "C" CoopFader *g_active_scene_fader, *g_transition_fader; /* the scene's fader, the transition's */
extern CoopFader *g_soft_reset_fader;
/* a fader whose next advance_fade writes MASTER_BRIGHT (frame start, BeginFrame) */
static int Coop_EwFading(const CoopFader *f) {
    return f != 0 && f->speed != 0 && f->curr_interp != (f->speed >= 0 ? 0x1000 : 0);
}
u32 gCoopEwN;              /* early wakes (lab: read in RAM) */
/* commit_display_state with the kept state (from the vblank) */
static void Coop_EwCommit(void) {
    if (sEw.single) {
        GX_LoadOAM(sEw.oam_main, 0, 0x400);
    } else if (GX_GetDispSelect() == GX_DISP_SELECT_MAIN_SUB) {
        GX_LoadOAM(sEw.oam_main, 0, 0x400);
        GXS_LoadOAM(sEw.oam_sub, 0, 0x400);
    } else {
        GX_LoadOAM(sEw.oam_sub, 0, 0x400);
        GXS_LoadOAM(sEw.oam_main, 0, 0x400);
    }
    G2S_SetBG3Affine(&sEw.m, sEw.ox, sEw.oy, sEw.tx, sEw.ty); /* (the stage's graph_callback2, first) */
    GX_SetVisiblePlane(sEw.main);
    GXS_SetVisiblePlane(sEw.sub);
    if (!(REG_DISPCNT & 8)) {
        G2_SetBG0Offset(sEw.bg[0], sEw.bg[1]);
    } else {
        G3X_SetHOffset(sEw.bg[0]);
    }
    G2_SetBG1Offset(sEw.bg[2], sEw.bg[3]);
    G2_SetBG2Offset(sEw.bg[4], sEw.bg[5]);
    G2_SetBG3Offset(sEw.bg[6], sEw.bg[7]);
    G2S_SetBG0Offset(sEw.bg[8], sEw.bg[9]);
    G2S_SetBG1Offset(sEw.bg[10], sEw.bg[11]);
    G2S_SetBG2Offset(sEw.bg[12], sEw.bg[13]);
    G2S_SetBG3Offset(sEw.bg[14], sEw.bg[15]);
}
#include "nitro/mi/mi_memory_ops.h" /* (MI_CpuCopyFast: 8 words a ldm/stm) */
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
#if COOP_PACE_EARLY
    u8 ew = sEwDue;
#endif
    sVbN = n;
#if COOP_PACE_EARLY
    if (ew) {
        sEwDue = 0;
        sVbCatch = 0; /* (no catch-up wake here: the next frame's commit would hide this one's) */
        Coop_EwCommit();
    }
#endif
#if COOP_LOG
    if (sPaceOn && g_frame_step == 2 && n - sVbWake == 2 && g_waiting_for_frame == 0) {
        if (sInHold)
            sLtHold++;
        else
            sLtCpu++;
    }
#endif
    if (sPaceOn && g_frame_step == 2 && g_waiting_for_frame != 0 && g_v_blanks_this_frame == 0) {
        if (n - sVbWake >= 2) {
            g_v_blanks_this_frame = 1; /* the link step's reset dropped the vblank(s) its hold ran through */
#if COOP_PERF
            sPcGiven++;
#endif
        } else if (sVbCatch) {
            g_v_blanks_this_frame = 1; /* behind, and the frame was done within one vblank */
            sCuDid = 1;
            sCuN++;
#if COOP_PERF
            sPcCatch++;
#endif
        }
    }
#if COOP_PERF
    if (sPaceOn && n - sVbWake == 1 && g_waiting_for_frame != 0)
        sPcOneVb++;
#endif
    sVbCatch = 0; /* (one vblank's credit) */
#if COOP_STATS
    /* a vblank that should wake the loop (its count due) while the frame is
       not done (the loop not waiting yet): one lost, the picture stays a
       vblank longer (the LAG line, coop_stats.cpp) */
    if (g_frame_step == 2 && g_v_blanks_this_frame + 1 >= g_frame_step && g_waiting_for_frame == 0)
        sMissVb++;
#endif
#if COOP_PACE_EARLY
    if (ew) /* the last frame's picture shows from this vblank on: the count from here, as from a wake
               (counted from the early start, the next frame woke a vblank on and showed this one for
               one vblank only: 31-34 fps, the consoles ahead of each other, holds) */
        g_v_blanks_this_frame = -1;
#endif
    sVbNext();    /* counts, wakes the loop at g_frame_step (only if it waits) */
#if COOP_PACE_EARLY
    if (ew)
        sVbWake = n; /* (the session's pacing goes on: sPaceOn is this frame's link step's) */
    else
#endif
    if (g_v_blanks_this_frame == 0) { /* (zeroed only when it woke the loop) */
        sVbWake = n;
        sPaceOn = 0;
    }
}
#if COOP_PACE_EARLY
/* wait_for_next_frame's body (OS_SleepThread(&g_frame_thread_queue)), the late case first */
extern "C" void Coop_FrameWait(void) {
    OSIntrMode e = OS_DisableInterrupts();
    u8 held = sEwHeld;
    u32 t = (u32)OS_GetTick(), work = t - sEwT0;
    sEwHeld = 0;
    if (sPaceOn && g_frame_step == 2 && g_waiting_for_frame != 0 && (sVbN - sVbWake >= 2 || (sEwChain && !held && work > COOP_EW_WORK && sVbN - sVbWake == 1)) && !sEwDue &&
        g_graph_callback == (void *)&s_stage_graph_callback && g_transition_fader == 0 && !Coop_EwFading(g_active_scene_fader) &&
        !Coop_EwFading(g_soft_reset_fader)) {
        /* (what the wake would commit, from this frame) */
        MI_CpuCopyFast((const void *)g_oam::buffer_main, sEw.oam_main, 0x400);
        MI_CpuCopyFast((const void *)g_oam::buffer_sub, sEw.oam_sub, 0x400);
        DC_FlushRange(&sEw, sizeof(sEw.oam_main) + sizeof(sEw.oam_sub));
        sEw.single = g_oam_main_screen_only[0];
        sEw.m = s_stage_graph_callback.matrix;
        sEw.ox = s_stage_graph_callback.origin_x;
        sEw.oy = s_stage_graph_callback.origin_y;
        sEw.tx = s_stage_graph_callback.target_x;
        sEw.ty = s_stage_graph_callback.target_y;
        sEw.main = g_main_screen_layers;
        sEw.sub = g_sub_screen_layers;
        sEw.bg[0] = g_bg0_h_offset; sEw.bg[1] = g_bg0_v_offset; sEw.bg[2] = g_bg1_h_offset; sEw.bg[3] = g_bg1_v_offset;
        sEw.bg[4] = g_bg2_h_offset; sEw.bg[5] = g_bg2_v_offset; sEw.bg[6] = g_bg3_h_offset; sEw.bg[7] = g_bg3_v_offset;
        sEw.bg[8] = g_sub_bg0_h_offset; sEw.bg[9] = g_sub_bg0_v_offset; sEw.bg[10] = g_sub_bg1_h_offset;
        sEw.bg[11] = g_sub_bg1_v_offset; sEw.bg[12] = g_sub_bg2_h_offset; sEw.bg[13] = g_sub_bg2_v_offset;
        sEw.bg[14] = g_sub_bg3_h_offset; sEw.bg[15] = g_sub_bg3_v_offset;
        sEwDue = 1;
        sEwFrame = 1;
        sEwChain = 1;
        sEwT0 = t;
        sCuAge = 0; /* (and no catch-up wake for COOP_CU_EVERY frames: the lead it reads assumes wakes at a
                       vblank; with early ones it saw the others behind, every console caught up: 32 fps) */
        /* (the wake: v_blank_handler's count and Coop_VbPace's) */
        g_v_blanks_this_frame = 0;
        sVbWake = sVbN;
        sPaceOn = 0;
        gCoopEwN++;
    } else {
        sEwChain = 0;
        OS_SleepThread(&g_frame_thread_queue);
        sEwT0 = (u32)OS_GetTick(); /* (woken: interrupts are back off here) */
    }
    OS_RestoreInterrupts(e);
}
/* The frame start's 3D reset (BeginFrame: reset_matrix_stacks, G3X_Reset's
   wait for the geometry engine, i.e. for the last frame's swap at the
   vblank) put off to the DRAW phase on a frame begun early: its logic runs
   meanwhile. No geometry command before DRAW (they are Render's: camera,
   models, particles); the toon table is a register. */
extern "C" void _Z19reset_matrix_stacksv(void);
extern "C" char _ZN14Absorb02043Fdc21ProcessListDescriptor13run_each_nodeEv[];
extern "C" char _Z10BeginFramev[], _ZN9FManagerC9main_loopEv[];
extern "C" void Coop_Ew3dReset(void) {
    if (sEw3dDue) { /* (a frame without its DRAW phase) */
        sEw3dDue = 0;
        _Z19reset_matrix_stacksv();
    }
    if (sEwFrame) {
        sEwFrame = 0;
        if (sEwDue) { /* (the swap still ahead) */
            sEw3dDue = 1;
            return;
        }
    }
    _Z19reset_matrix_stacksv();
}
extern "C" int Coop_EwDraw(void *list) {
    if (sEw3dDue) {
        sEw3dDue = 0;
        _Z19reset_matrix_stacksv();
    }
    return ((int (*)(void *))(void *)_ZN14Absorb02043Fdc21ProcessListDescriptor13run_each_nodeEv)(list);
}
/* the k-th (0-based) BL of fn (n words) to `to`, made a BL to `by`; 1: done */
static int Coop_EwBl(char *fn, int n, char *to, int k, void *by) {
    u32 *f = (u32 *)(void *)fn;
    int i, c = 0, at = -1;
    for (i = 0; i < n; i++)
        if ((f[i] & 0xff000000u) == 0xeb000000u &&
            (u32)&f[i] + 8 + ((s32)(f[i] << 8) >> 6) == (u32)to && c++ == k)
            at = i;
    if (at < 0)
        return 0;
    f[at] = 0xeb000000u | ((((u32)by - ((u32)&f[at] + 8)) >> 2) & 0xffffffu);
    DC_FlushRange(&f[at], 4);
    IC_InvalidateRange(&f[at], 4);
    return 1;
}
static const u32 sPcWWait[] = {0xe59fc004u, 0xe59f0004u, 0xe12fff1cu};
static void Coop_EwHook(void) {
    volatile u32 *f = (volatile u32 *)(void *)wait_for_next_frame;
    int i;
    for (i = 0; i < 3; i++)
        if (f[i] != sPcWWait[i])
            return;
    /* (the DRAW phase's: main_loop's 4th call of the list walk; the reset: BeginFrame's one) */
    {
        u32 *m = (u32 *)(void *)_ZN9FManagerC9main_loopEv;
        int j, c = 0;
        for (j = 0; j < 39; j++)
            if ((m[j] & 0xff000000u) == 0xeb000000u &&
                (u32)&m[j] + 8 + ((s32)(m[j] << 8) >> 6) == (u32)_ZN14Absorb02043Fdc21ProcessListDescriptor13run_each_nodeEv)
                c++;
        if (c != 4)
            return;
    }
    if (!Coop_EwBl(_Z10BeginFramev, 29, (char *)(void *)&_Z19reset_matrix_stacksv, 0, (void *)&Coop_Ew3dReset))
        return;
    if (!Coop_EwBl(_ZN9FManagerC9main_loopEv, 39, _ZN14Absorb02043Fdc21ProcessListDescriptor13run_each_nodeEv, 3,
                   (void *)&Coop_EwDraw))
        return;
    f[0] = 0xe51ff004u; /* ldr pc, [pc, #-4] */
    f[1] = (u32)&Coop_FrameWait;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
#endif
static void Coop_VbPaceOn(void) {
    OSIntrMode e;
    if (sVbOn)
        return;
    sVbOn = 1;
    e = OS_DisableInterrupts();
    sVbWake = sVbN; /* (installed from the link step: the loop just woke) */
#if COOP_PACE_EARLY
    Coop_EwHook();
#endif
    sVbNext = OS_GetIrqFunction(OS_IE_V_BLANK);
    OS_SetIrqFunction(OS_IE_V_BLANK, Coop_VbPace);
    OS_RestoreInterrupts(e);
}

/* WM_SetMPDataToPort's callback for every link send (mods/Link.cpp
   Coop_OnSendDone branches here). Wireless interrupt: flags, one WM call on
   a buffer built before (txBuf or sTxB, untouched while sendBusy), nothing else. */
extern "C" void Coop_OnSendDoneX(void *arg) {
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
    u8 re;
    (void)arg;
    if (rt == 0)
        return;
    rt->sendBusy = 0;
    re = sTxRe;
    sTxRe = 0;
    if (re == 1 && sTxReBuf == sTxB)
        sTxBSt = 3; /* (unless it goes, below) */
#if COOP_LOG
    if (re == 1 && sTxReBuf == sTxB && (sVbN != sTxReVb || rt->wmState != COOP_WM_RUNNING))
        sBLost++;
#endif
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
    if (sTxReBuf == rt->txBuf)
        Coop_Tx4Relay(); /* (4-player host: the relayed records as they are now) */
    if (WM_SetMPDataToPort(Coop_OnSendDoneX, (const u16 *)sTxReBuf, sTxReLen, sTxReMask, COOP_PORT,
                           WM_PRIORITY_NORMAL) != WM_ERRCODE_OPERATING) {
        rt->sendBusy = 0;
        sTxRe = 0;
    } else {
        if (sTxReBuf == sTxB) {
            sTxBSt = 2;
            sBGone++;
#if COOP_LOG
            sBWent++;
#endif
        }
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
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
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
    if (sBGone != sBGoneSeen) {
        sBGoneSeen = sBGone;
        sBDry = 0;
    } else if (sBDry < 0xff)
        sBDry++;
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
    if (cu)
        sCuAge = 0; /* (the next try COOP_CU_EVERY frames on, whether this one is done within the vblank
                       or not: a frame that never is, a heavy level, would else try every frame and its
                       second packet never go: a 4-player world transfer then stalls for good) */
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
#if COOP_LOG
    if (rt != 0 && !busy0 && !cu && rt->wmState == COOP_WM_RUNNING) {
        if (!rt->sendBusy)
            sBNoDone++;
        else if (sVbN != sVbWake)
            sBNoVb++;
    }
#endif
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
#if COOP_LOG
    if (len != 0)
        sBArm++;
#endif
    OS_RestoreInterrupts(e);
}
/* the frame holds (Coop_NsStep): no resend, the hold sends from what it
   holds every period, and a duplicate on the radio would put that off.
   The second packet stays armed: it is no duplicate (the transfer's next
   part). Disarmed, a 4-player transfer whose frames all held a little (the
   inputs a few ms late, every frame) never had its host's relay go: the
   members waited for the newcomer's numbers 20 s, log 185 armed 256 went 0. */
extern "C" void Coop_PaceHold(void) {
    OSIntrMode e = OS_DisableInterrupts();
    if (!(sTxRe == 1 && sTxReBuf == sTxB))
        Coop_PaceDisarm();
    sEwHeld = 1;
#if COOP_LOG
    sInHold = 1;
#endif
    OS_RestoreInterrupts(e);
}
#if COOP_STATS
/* the vblank hook on (it also runs outside a session: only counts there) */
extern "C" void Coop_PaceWatch(void) {
    Coop_VbPaceOn();
}
/* vblanks lost since the last call */
extern "C" int Coop_PaceMissTake(void) {
    OSIntrMode e = OS_DisableInterrupts();
    int n = sMissVb;
    sMissVb = 0;
    OS_RestoreInterrupts(e);
    return n;
}
#endif
/* the hold is over (debug: log 181) */
extern "C" void Coop_PaceHoldEnd(void) {
#if COOP_LOG
    sInHold = 0;
#endif
}
/* frames turned late since the last call: in a hold * 1000 + in the frame's work */
extern "C" int Coop_PaceLateTake(void) {
#if COOP_LOG
    OSIntrMode e = OS_DisableInterrupts();
    int r = (sLtHold > 999 ? 999 : sLtHold) * 1000 + (sLtCpu > 999 ? 999 : sLtCpu);
    sLtHold = sLtCpu = 0;
    OS_RestoreInterrupts(e);
    return r;
#else
    return 0;
#endif
}
/* (log 185) the second packets' counts since the last call */
extern "C" void Coop_PaceBTake(int *a, int *b, int *c) {
#if COOP_LOG
    OSIntrMode e = OS_DisableInterrupts();
    *a = (sBNoDone > 999 ? 999 : sBNoDone) * 1000 + (sBNoVb > 999 ? 999 : sBNoVb);
    *b = sBArm;
    *c = (sBWent > 999 ? 999 : sBWent) * 1000 + (sBLost > 999 ? 999 : sBLost);
    sBNoDone = sBNoVb = sBArm = sBWent = sBLost = 0;
    OS_RestoreInterrupts(e);
#else
    *a = *b = *c = 0;
#endif
}
/* A 4-player child's second packet goes only when the host's poll takes
   its frame's within the wake's vblank: with the two clocks in an unlucky
   phase, never (a newcomer's fingerprints stuck at their 5th chunk, the
   transfer given up after 30 s, everyone held). Frames since one went;
   the frame's send (coop_four.cpp Coop_Tx4) then sends the part in place
   of the record now and then (the record carries COOP_LS_N frames: the
   next one covers it). Timing only. */
extern "C" int Coop_PaceBDry(void) { return sBDry; }
extern "C" void Coop_PaceBFed(void) { sBDry = 0; }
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
