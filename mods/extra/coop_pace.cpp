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
       with its next chunk (coop_transfer_build_b: twice the stream). Never on a
       catch-up frame (its next packet goes out a vblank early and must
       find the radio free), nor in a hold (it sends every period itself).
   No lockstep (COOP_NOLS): no catch-up, no hold, no transfer: the vblank
   count, the early wake, the white hold and the identical resend only. */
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

static OSIrqFunction s_vblank_next;       /* the chain: the game's handler (or coop_vblank_watch) */
static volatile u32 s_vblank_n;           /* vblanks seen here */
static volatile u32 s_vblank_wake = U32_MAX; /* s_vblank_n at the main loop's last wake */
#if !COOP_NOLS
static volatile u8 s_vblank_catch;        /* this vblank may wake the loop (behind, frame done) */
#endif
static volatile u8 s_pace_on;         /* the link step since the last wake was a session's */
static volatile u8 s_send_re;           /* 1: a second packet (s_send_re_buffer) when the frame's send is done, 2: it is out */
static u32 s_send_re_vblank;                 /* ...if that is still in this vblank (s_vblank_n) */
static u16 s_send_re_len, s_send_re_mask;
static const u8 *s_send_re_buffer;
#if !COOP_NOLS /* (no lockstep: the second packet is the frame's own, again) */
static volatile u8 s_send_second_stats;          /* s_send_second: 1 armed, 2 sent, 3 did not go (coop_pace_b_fate) */
static volatile u16 s_second_gone;         /* second packets that went (ever) */
static u16 s_second_gone_seen;
static u8 s_second_dry;                    /* frames since one went (coop_pace_b_dry) */
static u8 s_send_second[sizeof(CoopParentBroadcast)] __attribute__((aligned(32))); /* the second packet (the radio reads it) */
extern "C" int coop_transfer_build_b(u8 *b);
#endif
extern "C" int coop_send_4_len(void); /* the 4-player packets (coop_four.cpp) */
extern "C" void coop_send_4_relay(void);
static u8 s_vblank_on;
#if COOP_STATS
static volatile u16 s_miss_vblank; /* vblanks lost (the frame not done when due) */
#endif
#if COOP_LOG
/* (debug, log 181) a frame turns late at the second vblank after its wake
   with the main loop not waiting yet: in the lockstep's hold (the others'
   input not here: the network), or in the frame's own work (the CPU) */
static volatile u8 s_in_hold;
static volatile u16 s_late_hold, s_late_cpu;
/* (log 185) second packets: the frame's packet already done / not in the
   wake's vblank (no B tried), B armed, B went, B did not go */
static volatile u16 s_second_no_done, s_second_no_vblank, s_second_arm, s_second_went, s_second_lost;
#endif
#if COOP_PERF
static volatile u16 s_pace_given, s_pace_catch, s_pace_one_vblank;  /* P1 wakes, catch-up wakes, frames done in one vblank */
static u16 s_pace_credit, s_pace_hold, s_pace_hold_vblank, s_pace_late_vblank;
static s16 s_pace_lead_min = 127, s_pace_lead_max = -128;
static u16 s_pace_sent, s_pace_busy;
static volatile u16 s_pace_re, s_pace_done_late;
static volatile u16 s_pace_vcount_s_0 = 999, s_pace_vcount_s_1, s_pace_vcount_d_0 = 999, s_pace_vcount_d_1;
#define COOP_VCOUNT REG_VCOUNT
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
/* dFader_c, then dFdColor_c's color (0 black, else white): every scene fader is a dFdColor_c (the colour fade,
   the stage's wipes, KuppaScript's), the soft reset's (a dFdBrightness_c) is not, and has no color */
struct CoopFader { void *vt; s32 curr_interp, speed; u16 color; };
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
struct CoopStageCallback { /* dScStage_c::graphCallback_c */
    void *vt;
    Mat2x2 matrix;
    volatile u32 origin_x, origin_y, target_x, target_y;
};
extern CoopStageCallback s_stage_graph_callback;
extern "C" OSThreadQueue g_frame_thread_queue; /* the main loop's frame wait */
extern "C" u8 g_oam_main_screen_only[];          /* OAM's single-buffer select */
extern "C" char wait_for_next_frame[];        /* the main loop's sleep on it */
static struct {
    u32 oam_main[256], oam_sub[256];
    Mat2x2 m;
    u32 ox, oy, tx, ty;
    s16 bg[16];
    u8 main, sub, single;
} s_early_wake __attribute__((aligned(32)));
static volatile u8 s_early_wake_due; /* a frame's commit for the next vblank */
/* the last frame began early (a late one's next): its count runs from its
   commit vblank, so this one done within its second vblank is late as well
   (2.2 vblanks of work: woken 2 frames in 5, 24 fps, for 27 the work allows);
   it begins the next at once too and is committed at the next vblank, its
   second one. Out of such a run (a frame done within its first) as before. */
static u8 s_early_wake_chain;
/* the frame held (the others' input late, coop_pace_hold): out of step with
   them, the run ends (it woke at the vblank: in step again). Run on by one
   console alone, ahead of the others, its next frames held in turn (4P L6
   28.4 -> 23.2 fps, holds 25 -> 100) */
#if !COOP_NOLS
static volatile u8 s_early_wake_held;
#endif
/* and its own work more than two vblanks (OS ticks, 523656 a second): late
   wherever it had begun. One that began early and is late only for that
   (its work fit, 4P L6/L22: 1.9 vblanks) waits for its vblank as before,
   in step with the others (L22 25.3 -> 21.4 fps when it ran on) */
#define COOP_EW_WORK 17506u
#include "nitro/os/os_ticks.h"
static u32 s_early_wake_t_0; /* the frame's start: its wake or its early start */
static u8 s_early_wake_frame;        /* the frame now under way began before that vblank */
static u8 s_early_wake_3d_due;        /* its 3D reset (reset_matrix_stacks) waits for its DRAW phase */
extern "C" CoopFader *g_active_scene_fader, *g_transition_fader; /* the scene's fader, the transition's */
extern CoopFader *g_soft_reset_fader;
/* a fader whose next advance_fade writes MASTER_BRIGHT (frame start, BeginFrame) */
static int coop_early_wake_fading(const CoopFader *f) {
    return f != 0 && f->speed != 0 && f->curr_interp != (f->speed >= 0 ? FX32_CONST(1) : 0);
}
u32 g_coop_early_wake_n;              /* early wakes (lab: read in RAM) */
/* commit_display_state with the kept state (from the vblank) */
static void coop_early_wake_commit(void) {
    if (s_early_wake.single) {
        GX_LoadOAM(s_early_wake.oam_main, 0, 1024);
    } else if (GX_GetDispSelect() == GX_DISP_SELECT_MAIN_SUB) {
        GX_LoadOAM(s_early_wake.oam_main, 0, 1024);
        GXS_LoadOAM(s_early_wake.oam_sub, 0, 1024);
    } else {
        GX_LoadOAM(s_early_wake.oam_sub, 0, 1024);
        GXS_LoadOAM(s_early_wake.oam_main, 0, 1024);
    }
    G2S_SetBG3Affine(&s_early_wake.m, s_early_wake.ox, s_early_wake.oy, s_early_wake.tx, s_early_wake.ty); /* (the stage's graph_callback2, first) */
    GX_SetVisiblePlane(s_early_wake.main);
    GXS_SetVisiblePlane(s_early_wake.sub);
    if (!(REG_DISPCNT & 8)) {
        G2_SetBG0Offset(s_early_wake.bg[0], s_early_wake.bg[1]);
    } else {
        G3X_SetHOffset(s_early_wake.bg[0]);
    }
    G2_SetBG1Offset(s_early_wake.bg[2], s_early_wake.bg[3]);
    G2_SetBG2Offset(s_early_wake.bg[4], s_early_wake.bg[5]);
    G2_SetBG3Offset(s_early_wake.bg[6], s_early_wake.bg[7]);
    G2S_SetBG0Offset(s_early_wake.bg[8], s_early_wake.bg[9]);
    G2S_SetBG1Offset(s_early_wake.bg[10], s_early_wake.bg[11]);
    G2S_SetBG2Offset(s_early_wake.bg[12], s_early_wake.bg[13]);
    G2S_SetBG3Offset(s_early_wake.bg[14], s_early_wake.bg[15]);
}
#include "nitro/mi/mi_memory_ops.h" /* (MI_CpuCopyFast: 8 words a ldm/stm) */
#endif
#if !COOP_NOLS /* (no lockstep: no catch-up) */
#define COOP_CU_EVERY 4  /* a 1-vblank frame, then 3 whole ones at least */
#define COOP_CU_CALM 2   /* ...1 while the picture stands still */
#define COOP_CU_WAIT 30  /* frames a small gap (lead 0) waits for a still picture */
static volatile u8 s_catch_up_did;  /* the last wake was a catch-up one (set from vblank) */
static volatile u16 s_catch_up_n;   /* catch-up wakes, for log 98 */
static u8 s_catch_up_age = 255;    /* frames since the last catch-up wake */
static u8 s_catch_up_small;         /* frames in a row with lead 0 */
#endif
/* "YOU ARE" to the adventure: the lobby fades to white, then the main menu
   (scene 1, its init a black blend), its fade out (black, behind the white
   coop_take_auto_start keeps up), the stage's load (MASTER_BRIGHT back to 0
   by its init, the menu's dark backdrop) and its first picture unfaded
   before the fade in: a white, black, white, black flicker where solo goes
   from the file select to the stage white all along. Held white here from
   the lobby's fade out done to the stage's fade in begun (from white: no
   step), at every vblank, the blend as well (white on all planes, as
   solo's file select leaves it): the stage's init puts MASTER_BRIGHT back
   to 0 in the vblank, after this, and its first picture shows through. */
#include "nitro/hw/io_registers.h"
#include "game/framework/process_root.h"
#include "game/actor/profile_ids.h"
extern "C" CoopFader *g_scene_fader; /* the scene's fade (dScene_c::set_faders) */
extern fBase_c *g_current_scene;
#include "nitro/gx/gx_2d.h"
#define COOP_WHITE_PLANES (GX_PLANEMASK_ALL | GX_BLEND_PLANEMASK_BD) /* (dFdColor_c's) */
#define COOP_WHITE_EVY 16 /* full white (dFdColor_c's FADER_BRIGHTNESS_MAX) */
#define COOP_WHITE_HOLD_MAX 1200 /* vblanks, 20 s: the menu's wait for the others (10 s) and the stage's load */
static u16 s_white_hold;  /* vblanks held so far, 0 none */
static u8 s_white_done;   /* this start's hold is over (until autoStart is back to 0) */
static void coop_white_hold(const CoopRuntime *rt) {
    const CoopFader *f = g_scene_fader;
    if (rt == 0 || f == 0)
        return;
    if (s_white_hold == 0) {
        if (rt->autoStart == 0) {
            s_white_done = 0;
            return;
        }
        if (s_white_done || f->curr_interp != FX32_CONST(1))
            return; /* (the lobby's fade out not done) */
    } else if (s_white_hold >= COOP_WHITE_HOLD_MAX
               || (g_current_scene != 0 && g_current_scene->actor_id_value == PROFILE_STAGE
                   && f->speed < 0 && f->curr_interp < FX32_CONST(1))) {
        s_white_hold = 0;
        s_white_done = 1;
        REG_MASTER_BRIGHT = 0;
        REG_DB_MASTER_BRIGHT = 0;
        return;
    }
    s_white_hold++;
    REG_MASTER_BRIGHT = GX_MASTER_BRIGHT_WHITE_FULL;
    REG_DB_MASTER_BRIGHT = GX_MASTER_BRIGHT_WHITE_FULL;
    G2_SetBlendBrightness(COOP_WHITE_PLANES, COOP_WHITE_EVY);
    G2S_SetBlendBrightness(COOP_WHITE_PLANES, COOP_WHITE_EVY);
}
/* (G12, coop_world/w_clock.inc) vblanks (60 at most) the stage's fade in
   still waits at its colour: G12 sets it at a level's first frame when someone
   else is already there, and puts it back to 0 once the mechanisms in view are
   in phase (in a session: this hook is on from its first link step, and
   nothing reads it outside one). Held at every vblank: MASTER_BRIGHT at the
   fade's colour on both engines, over whatever the fader blends (white for a
   white fade, the star select's and a painting's, black else: no white, black,
   white step), and the fade kept at its end, so that the scene's BeforeBehavior
   starts its fade in from there again when let go. Let go (counted down here,
   or put back to 0): MASTER_BRIGHT back to 0, the stage's faders blending
   (coop_white_hold's end). Before coop_white_hold, which wins while it holds:
   it waits for the fade in to begin, not while this keeps the fade at its end. */
extern "C" {
volatile u8 g_coop_fade_hold;
}
static u8 s_fade_held; /* MASTER_BRIGHT is this hold's (the count it last saw) */
static void coop_fade_hold(void) {
    CoopFader *f = g_scene_fader;
    u8 n = g_coop_fade_hold;
    u16 mb = 0;
    if ((n | s_fade_held) == 0)
        return;
    s_fade_held = n;
    if (n != 0) {
        g_coop_fade_hold = n - 1;
        mb = GX_MASTER_BRIGHT_MODE_DOWN | GX_MASTER_BRIGHT_MAX;
        if (f != 0) {
            if (f->color != 0)
                mb = GX_MASTER_BRIGHT_WHITE_FULL;
            f->curr_interp = FX32_CONST(1);
        }
    }
    REG_MASTER_BRIGHT = mb;
    REG_DB_MASTER_BRIGHT = mb;
}
static void coop_vblank_pace(void) {
    u32 n = s_vblank_n + 1;
#if COOP_PACE_EARLY
    u8 ew = s_early_wake_due;
#endif
    coop_fade_hold();
    coop_white_hold((const CoopRuntime *)g_mb_segment_buffer);
    s_vblank_n = n;
#if COOP_PACE_EARLY
    if (ew) {
        s_early_wake_due = 0;
#if !COOP_NOLS
        s_vblank_catch = 0; /* (no catch-up wake here: the next frame's commit would hide this one's) */
#endif
        if (g_graph_callback == (void *)&s_stage_graph_callback) /* (else the error screen's since: not the level's planes over it) */
            coop_early_wake_commit();
    }
#endif
#if COOP_LOG
    if (s_pace_on && g_frame_step == 2 && n - s_vblank_wake == 2 && g_waiting_for_frame == 0) {
        if (s_in_hold)
            s_late_hold++;
        else
            s_late_cpu++;
    }
#endif
    if (s_pace_on && g_frame_step == 2 && g_waiting_for_frame != 0 && g_v_blanks_this_frame == 0) {
        if (n - s_vblank_wake >= 2) {
            g_v_blanks_this_frame = 1; /* the link step's reset dropped the vblank(s) its hold ran through */
#if COOP_PERF
            s_pace_given++;
#endif
        }
#if !COOP_NOLS
        else if (s_vblank_catch) {
            g_v_blanks_this_frame = 1; /* behind, and the frame was done within one vblank */
            s_catch_up_did = 1;
            s_catch_up_n++;
#if COOP_PERF
            s_pace_catch++;
#endif
        }
#endif
    }
#if COOP_PERF
    if (s_pace_on && n - s_vblank_wake == 1 && g_waiting_for_frame != 0)
        s_pace_one_vblank++;
#endif
#if !COOP_NOLS
    s_vblank_catch = 0; /* (one vblank's credit) */
#endif
#if COOP_STATS
    /* a vblank that should wake the loop (its count due) while the frame is
       not done (the loop not waiting yet): one lost, the picture stays a
       vblank longer (the LAG line, coop_stats.cpp) */
    if (g_frame_step == 2 && g_v_blanks_this_frame + 1 >= g_frame_step && g_waiting_for_frame == 0)
        s_miss_vblank++;
#endif
#if COOP_PACE_EARLY
    if (ew) /* the last frame's picture shows from this vblank on: the count from here, as from a wake
               (counted from the early start, the next frame woke a vblank on and showed this one for
               one vblank only: 31-34 fps, the consoles ahead of each other, holds) */
        g_v_blanks_this_frame = -1;
#endif
    s_vblank_next();    /* counts, wakes the loop at g_frame_step (only if it waits) */
#if COOP_PACE_EARLY
    if (ew)
        s_vblank_wake = n; /* (the session's pacing goes on: s_pace_on is this frame's link step's) */
    else
#endif
    if (g_v_blanks_this_frame == 0) { /* (zeroed only when it woke the loop) */
        s_vblank_wake = n;
        s_pace_on = 0;
    }
}
#if COOP_PACE_EARLY
/* wait_for_next_frame's body (OS_SleepThread(&g_frame_thread_queue)), the late case first */
extern "C" void coop_frame_wait(void) {
    OSIntrMode e = OS_DisableInterrupts();
#if COOP_NOLS
    const u8 held = 0; /* (no lockstep: no hold) */
#else
    u8 held = s_early_wake_held;
#endif
    u32 t = (u32)OS_GetTick(), work = t - s_early_wake_t_0;
#if !COOP_NOLS
    s_early_wake_held = 0;
#endif
    if (s_pace_on && g_frame_step == 2 && g_waiting_for_frame != 0 && (s_vblank_n - s_vblank_wake >= 2 || (s_early_wake_chain && !held && work > COOP_EW_WORK && s_vblank_n - s_vblank_wake == 1)) && !s_early_wake_due &&
        g_graph_callback == (void *)&s_stage_graph_callback && g_transition_fader == 0 && !coop_early_wake_fading(g_active_scene_fader) &&
        !coop_early_wake_fading(g_soft_reset_fader)) {
        /* (what the wake would commit, from this frame) */
        MI_CpuCopyFast((const void *)g_oam::buffer_main, s_early_wake.oam_main, 1024);
        MI_CpuCopyFast((const void *)g_oam::buffer_sub, s_early_wake.oam_sub, 1024);
        DC_FlushRange(&s_early_wake, sizeof(s_early_wake.oam_main) + sizeof(s_early_wake.oam_sub));
        s_early_wake.single = g_oam_main_screen_only[0];
        s_early_wake.m = s_stage_graph_callback.matrix;
        s_early_wake.ox = s_stage_graph_callback.origin_x;
        s_early_wake.oy = s_stage_graph_callback.origin_y;
        s_early_wake.tx = s_stage_graph_callback.target_x;
        s_early_wake.ty = s_stage_graph_callback.target_y;
        s_early_wake.main = g_main_screen_layers;
        s_early_wake.sub = g_sub_screen_layers;
        s_early_wake.bg[0] = g_bg0_h_offset; s_early_wake.bg[1] = g_bg0_v_offset; s_early_wake.bg[2] = g_bg1_h_offset; s_early_wake.bg[3] = g_bg1_v_offset;
        s_early_wake.bg[4] = g_bg2_h_offset; s_early_wake.bg[5] = g_bg2_v_offset; s_early_wake.bg[6] = g_bg3_h_offset; s_early_wake.bg[7] = g_bg3_v_offset;
        s_early_wake.bg[8] = g_sub_bg0_h_offset; s_early_wake.bg[9] = g_sub_bg0_v_offset; s_early_wake.bg[10] = g_sub_bg1_h_offset;
        s_early_wake.bg[11] = g_sub_bg1_v_offset; s_early_wake.bg[12] = g_sub_bg2_h_offset; s_early_wake.bg[13] = g_sub_bg2_v_offset;
        s_early_wake.bg[14] = g_sub_bg3_h_offset; s_early_wake.bg[15] = g_sub_bg3_v_offset;
        s_early_wake_due = 1;
        s_early_wake_frame = 1;
        s_early_wake_chain = 1;
        s_early_wake_t_0 = t;
#if !COOP_NOLS
        s_catch_up_age = 0; /* (and no catch-up wake for COOP_CU_EVERY frames: the lead it reads assumes wakes at a
                       vblank; with early ones it saw the others behind, every console caught up: 32 fps) */
#endif
        /* (the wake: v_blank_handler's count and coop_vblank_pace's) */
        g_v_blanks_this_frame = 0;
        s_vblank_wake = s_vblank_n;
        s_pace_on = 0;
        g_coop_early_wake_n++;
    } else {
        s_early_wake_chain = 0;
        OS_SleepThread(&g_frame_thread_queue);
        s_early_wake_t_0 = (u32)OS_GetTick(); /* (woken: interrupts are back off here) */
    }
    OS_RestoreInterrupts(e);
}
/* The frame start's 3D reset (BeginFrame: reset_matrix_stacks, G3X_Reset's
   wait for the geometry engine, i.e. for the last frame's swap at the
   vblank) put off to the DRAW phase on a frame begun early: its logic runs
   meanwhile. No geometry command before DRAW (they are Render's: camera,
   models, particles); the toon table is a register. */
extern "C" void _Z19reset_matrix_stacksv(void);
extern "C" char _ZN11ProcessList21ProcessListDescriptor13run_each_nodeEv[];
extern "C" char _Z10BeginFramev[], _ZN9FManagerC9main_loopEv[];
/* (the Thumb trial: ARM, coop_early_wake_blob writes a BL to these two in retail code) */
#pragma push
#pragma thumb off
extern "C" void coop_early_wake_3d_reset(void) {
    if (s_early_wake_3d_due) { /* (a frame without its DRAW phase) */
        s_early_wake_3d_due = 0;
        _Z19reset_matrix_stacksv();
    }
    if (s_early_wake_frame) {
        s_early_wake_frame = 0;
        if (s_early_wake_due) { /* (the swap still ahead) */
            s_early_wake_3d_due = 1;
            return;
        }
    }
    _Z19reset_matrix_stacksv();
}
extern "C" int coop_early_wake_draw(void *list) {
    if (s_early_wake_3d_due) {
        s_early_wake_3d_due = 0;
        _Z19reset_matrix_stacksv();
    }
    return ((int (*)(void *))(void *)_ZN11ProcessList21ProcessListDescriptor13run_each_nodeEv)(list);
}
#pragma pop
/* the k-th (0-based) BL of fn (n words) to `to`, made a BL to `by`; 1: done */
static int coop_early_wake_blob(char *fn, int n, char *to, int k, void *by) {
    u32 *f = (u32 *)(void *)fn;
    int i, c = 0, at = -1;
    for (i = 0; i < n; i++)
        if ((f[i] & COOP_ARM_OP_MASK) == COOP_ARM_BL &&
            (u32)&f[i] + 8 + ((s32)(f[i] << 8) >> 6) == (u32)to && c++ == k)
            at = i;
    if (at < 0)
        return 0;
    f[at] = COOP_ARM_BL | ((((u32)by - ((u32)&f[at] + 8)) >> 2) & COOP_ARM_BRANCH_OFFSET);
    DC_FlushRange(&f[at], 4);
    IC_InvalidateRange(&f[at], 4);
    return 1;
}
static const u32 s_pace_w_wait[] = {0xe59fc004u, 0xe59f0004u, 0xe12fff1cu};
static void coop_early_wake_hook(void) {
    volatile u32 *f = (volatile u32 *)(void *)wait_for_next_frame;
    int i;
    for (i = 0; i < 3; i++)
        if (f[i] != s_pace_w_wait[i])
            return;
    /* (the DRAW phase's: main_loop's 4th call of the list walk; the reset: BeginFrame's one) */
    {
        u32 *m = (u32 *)(void *)_ZN9FManagerC9main_loopEv;
        int j, c = 0;
        for (j = 0; j < 39; j++)
            if ((m[j] & COOP_ARM_OP_MASK) == COOP_ARM_BL &&
                (u32)&m[j] + 8 + ((s32)(m[j] << 8) >> 6) == (u32)_ZN11ProcessList21ProcessListDescriptor13run_each_nodeEv)
                c++;
        if (c != 4)
            return;
    }
    if (!coop_early_wake_blob(_Z10BeginFramev, 29, (char *)(void *)&_Z19reset_matrix_stacksv, 0, (void *)&coop_early_wake_3d_reset))
        return;
    if (!coop_early_wake_blob(_ZN9FManagerC9main_loopEv, 39, _ZN11ProcessList21ProcessListDescriptor13run_each_nodeEv, 3,
                   (void *)&coop_early_wake_draw))
        return;
    f[0] = COOP_ARM_LDR_PC_NEXT; /* ldr pc, [pc, #-4] */
    f[1] = (u32)&coop_frame_wait;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
#endif
static void coop_vblank_pace_on(void) {
    OSIntrMode e;
    if (s_vblank_on)
        return;
    s_vblank_on = 1;
    e = OS_DisableInterrupts();
    s_vblank_wake = s_vblank_n; /* (installed from the link step: the loop just woke) */
#if COOP_PACE_EARLY
    coop_early_wake_hook();
#endif
    s_vblank_next = OS_GetIrqFunction(OS_IE_V_BLANK);
    OS_SetIrqFunction(OS_IE_V_BLANK, coop_vblank_pace);
    OS_RestoreInterrupts(e);
}

/* "YOU ARE" begun (coop_intro_aid): the vblank hook on for coop_white_hold
   (no stage yet on a first session, so no coop_pace_tick) */
extern "C" void coop_white_hold_on(void) {
    coop_vblank_pace_on();
}

/* WM_SetMPDataToPort's callback for every link send (mods/Link.cpp
   coop_on_send_done branches here). Wireless interrupt: flags, one WM call on
   a buffer built before (txBuf or s_send_second, untouched while sendBusy), nothing else. */
extern "C" void coop_on_send_done_x(void *arg) {
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
    u8 re;
    (void)arg;
    if (rt == 0)
        return;
    rt->sendBusy = 0;
    re = s_send_re;
    s_send_re = 0;
#if !COOP_NOLS
    if (re == 1 && s_send_re_buffer == s_send_second)
        s_send_second_stats = 3; /* (unless it goes, below) */
#if COOP_LOG
    if (re == 1 && s_send_re_buffer == s_send_second && (s_vblank_n != s_send_re_vblank || rt->wmState != COOP_WM_RUNNING))
        s_second_lost++;
#endif
#endif
#if COOP_PERF
    if (re == 1) {
        u16 vc = COOP_VCOUNT;
        if (vc < s_pace_vcount_d_0) s_pace_vcount_d_0 = vc;
        if (vc > s_pace_vcount_d_1) s_pace_vcount_d_1 = vc;
        if (s_vblank_n != s_send_re_vblank)
            s_pace_done_late++;
    }
#endif
    if (re != 1 || s_vblank_n != s_send_re_vblank || rt->wmState != COOP_WM_RUNNING)
        return; /* (late: the next frame's send must find the radio free) */
    s_send_re = 2;
    rt->sendBusy = 1;
    if (s_send_re_buffer == rt->txBuf)
        coop_send_4_relay(); /* (4-player host: the relayed records as they are now) */
    if (WM_SetMPDataToPort(coop_on_send_done_x, (const u16 *)s_send_re_buffer, s_send_re_len, s_send_re_mask, COOP_PORT,
                           WM_PRIORITY_NORMAL) != WM_ERRCODE_OPERATING) {
        rt->sendBusy = 0;
        s_send_re = 0;
    } else {
#if !COOP_NOLS
        if (s_send_re_buffer == s_send_second) {
            s_send_second_stats = 2;
            s_second_gone++;
#if COOP_LOG
            s_second_went++;
#endif
        }
#endif
#if COOP_PERF
        s_pace_re++;
#endif
    }
}

static void coop_pace_disarm(void) { /* (interrupts off) */
#if !COOP_NOLS
    if (s_send_re == 1 && s_send_second_stats == 1)
        s_send_second_stats = 3;
#endif
    s_send_re = 0; /* (2: one out, its end clears the radio only) */
}
/* The frame's send (coop_sync_step, in place of its coop_tick). lead: the
   other's frame minus ours from its newest packet, -128 when it does not
   count (unknown, its pause, the session's start); -1 in step (it came
   ~0.65 vblank after the other's wake), >= 0 the other ahead by more than
   that, >= 1 by 2.65+ vblanks (the one ahead holds from ~4 at delay 2).
   calm: the picture stands still here. */
extern "C" void coop_pace_tick(int lead, int calm) {
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
    OSIntrMode e;
#if COOP_NOLS
    u8 busy0;
    const u8 cu = 0; /* (no lockstep: no catch-up; lead and calm unread) */
#else
    u8 busy0, cu, want;
#endif
    u16 mask;
    int len;
    coop_vblank_pace_on();
#if COOP_NOLS
    (void)lead;
    (void)calm;
#else
    if (lead == 0) {
        if (s_catch_up_small < 255)
            s_catch_up_small++;
    } else
        s_catch_up_small = 0;
    if (s_second_gone != s_second_gone_seen) {
        s_second_gone_seen = s_second_gone;
        s_second_dry = 0;
    } else if (s_second_dry < 255)
        s_second_dry++;
#endif
    e = OS_DisableInterrupts();
    s_pace_on = 1;
    coop_pace_disarm(); /* (an older send's resend is no more wanted) */
#if !COOP_NOLS
    if (s_catch_up_did) { /* the frame before ended a vblank early */
        s_catch_up_did = 0;
        s_catch_up_age = 0;
        s_catch_up_small = 0;
    } else if (s_catch_up_age < 255)
        s_catch_up_age++;
    /* (lead >= 1 cannot be seen on both sides: no ping-pong. A gap of a
       vblank, lead 0, waits for a still picture, else for COOP_CU_WAIT frames) */
    want = lead >= 1 ? s_catch_up_age + 1 >= (calm ? COOP_CU_CALM : COOP_CU_EVERY)
           : lead == 0 ? s_catch_up_age + 1 >= (calm ? COOP_CU_CALM : COOP_CU_EVERY) && (calm || s_catch_up_small >= COOP_CU_WAIT)
                       : 0;
    cu = COOP_PACE_CATCH && want && s_vblank_n == s_vblank_wake; /* (in the wake's vblank: the next one is the early wake) */
    if (cu)
        s_catch_up_age = 0; /* (the next try COOP_CU_EVERY frames on, whether this one is done within the vblank
                       or not: a frame that never is, a heavy level, would else try every frame and its
                       second packet never go: a 4-player world transfer then stalls for good) */
    s_vblank_catch = cu;
#endif
    busy0 = rt == 0 || rt->sendBusy;
    OS_RestoreInterrupts(e);
#if COOP_PERF
    if (lead != -128) {
        if (lead < s_pace_lead_min) s_pace_lead_min = (s16)lead;
        if (lead > s_pace_lead_max) s_pace_lead_max = (s16)lead;
    }
    s_pace_sent++;
    s_pace_credit += cu;
    s_pace_busy += busy0;
    {
        u16 vc = COOP_VCOUNT;
        if (vc < s_pace_vcount_s_0) s_pace_vcount_s_0 = vc;
        if (vc > s_pace_vcount_s_1) s_pace_vcount_s_1 = vc;
    }
#endif
    coop_tick();
#if COOP_LOG
    if (rt != 0 && !busy0 && !cu && rt->wmState == COOP_WM_RUNNING) {
        if (!rt->sendBusy)
            s_second_no_done++;
        else if (s_vblank_n != s_vblank_wake)
            s_second_no_vblank++;
    }
#endif
    if (rt == 0 || busy0 || cu || !rt->sendBusy || s_vblank_n != s_vblank_wake || rt->wmState != COOP_WM_RUNNING)
        return; /* (radio busy before: txBuf is not this frame's; or no time left) */
    mask = rt->isHost ? (u16)(rt->connectedMask & COOP_GUEST_BITS) : (u16)1;
    if (mask == 0)
        return;
#if COOP_NOLS
    len = 0; /* (no world transfer: the frame's bytes again) */
#else
    len = coop_transfer_build_b(s_send_second); /* (while the frame's packet is on the radio) */
#endif
    e = OS_DisableInterrupts();
    if (rt->sendBusy && s_vblank_n == s_vblank_wake) { /* sent, not done yet */
#if COOP_NOLS
        s_send_re_buffer = rt->txBuf;
        s_send_re_len = rt->four ? (u16)coop_send_4_len() : (u16)(rt->isHost ? sizeof(CoopParentBroadcast) : sizeof(CoopChildPacket));
#else
        s_send_re_buffer = len != 0 ? s_send_second : rt->txBuf;
        s_send_re_len = len != 0 ? (u16)len : rt->four ? (u16)coop_send_4_len() :
                   (u16)(rt->isHost ? sizeof(CoopParentBroadcast) : sizeof(CoopChildPacket));
#endif
        s_send_re_mask = mask;
        s_send_re_vblank = s_vblank_n;
        s_send_re = 1;
#if !COOP_NOLS
        if (len != 0)
            s_send_second_stats = 1;
#endif
    }
#if !COOP_NOLS
    else if (len != 0)
        s_send_second_stats = 3;
#endif
#if COOP_LOG
    if (len != 0)
        s_second_arm++;
#endif
    OS_RestoreInterrupts(e);
}
/* the frame holds (coop_sync_step): no resend, the hold sends from what it
   holds every period, and a duplicate on the radio would put that off.
   The second packet stays armed: it is no duplicate (the transfer's next
   part). Disarmed, a 4-player transfer whose frames all held a little (the
   inputs a few ms late, every frame) never had its host's relay go: the
   members waited for the newcomer's numbers 20 s, log 185 armed 256 went 0. */
#if !COOP_NOLS /* (no lockstep: no hold) */
extern "C" void coop_pace_hold(void) {
    OSIntrMode e = OS_DisableInterrupts();
    if (!(s_send_re == 1 && s_send_re_buffer == s_send_second))
        coop_pace_disarm();
    s_early_wake_held = 1;
#if COOP_LOG
    s_in_hold = 1;
#endif
    OS_RestoreInterrupts(e);
}
#endif
#if COOP_STATS
/* the vblank hook on (it also runs outside a session: only counts there) */
extern "C" void coop_pace_watch(void) {
    coop_vblank_pace_on();
}
/* vblanks lost since the last call */
extern "C" int coop_pace_miss_take(void) {
    OSIntrMode e = OS_DisableInterrupts();
    int n = s_miss_vblank;
    s_miss_vblank = 0;
    OS_RestoreInterrupts(e);
    return n;
}
#endif
#if !COOP_NOLS
/* the hold is over (debug: log 181) */
extern "C" void coop_pace_hold_end(void) {
#if COOP_LOG
    s_in_hold = 0;
#endif
}
#endif
#if COOP_LOG /* (logs 181 and 185, frame.inc's: none without the journal) */
/* frames turned late since the last call: in a hold * 1000 + in the frame's work */
extern "C" int coop_pace_late_take(void) {
    OSIntrMode e = OS_DisableInterrupts();
    int r = (s_late_hold > 999 ? 999 : s_late_hold) * 1000 + (s_late_cpu > 999 ? 999 : s_late_cpu);
    s_late_hold = s_late_cpu = 0;
    OS_RestoreInterrupts(e);
    return r;
}
/* (log 185) the second packets' counts since the last call */
extern "C" void coop_pace_b_take(int *a, int *b, int *c) {
    OSIntrMode e = OS_DisableInterrupts();
    *a = (s_second_no_done > 999 ? 999 : s_second_no_done) * 1000 + (s_second_no_vblank > 999 ? 999 : s_second_no_vblank);
    *b = s_second_arm;
    *c = (s_second_went > 999 ? 999 : s_second_went) * 1000 + (s_second_lost > 999 ? 999 : s_second_lost);
    s_second_no_done = s_second_no_vblank = s_second_arm = s_second_went = s_second_lost = 0;
    OS_RestoreInterrupts(e);
}
#endif
/* A 4-player child's second packet goes only when the host's poll takes
   its frame's within the wake's vblank: with the two clocks in an unlucky
   phase, never (a newcomer's fingerprints stuck at their 5th chunk, the
   transfer given up after 30 s, everyone held). Frames since one went;
   the frame's send (coop_four.cpp coop_send_4) then sends the part in place
   of the record now and then (the record carries COOP_LS_N frames: the
   next one covers it). Timing only. */
#if !COOP_NOLS /* (no lockstep: no transfer parts) */
extern "C" int coop_pace_b_dry(void) { return s_second_dry; }
extern "C" void coop_pace_b_fed(void) { s_second_dry = 0; }
/* the second packet built last (coop_transfer_build_b): 1 still to go, 2 went,
   3 did not (its chunk goes again first), 0 none; 2 and 3 are told once */
extern "C" int coop_pace_b_fate(void) {
    OSIntrMode e = OS_DisableInterrupts();
    int st = s_send_second_stats;
    if (st >= 2)
        s_send_second_stats = 0;
    OS_RestoreInterrupts(e);
    return st;
}
/* the next wake two vblanks from now, as the game counts it (the meeting:
   frame 0 held until the other's first packet, the two then start together) */
extern "C" void coop_pace_here(void) {
    OSIntrMode e = OS_DisableInterrupts();
    s_vblank_wake = s_vblank_n;
    s_vblank_catch = 0;
    OS_RestoreInterrupts(e);
}
#endif
#if !COOP_NOLS || COOP_PERF
/* vblanks since the main loop's last wake (0: still the wake's) */
extern "C" u32 coop_pace_late(void) {
    return s_vblank_on ? s_vblank_n - s_vblank_wake : 0;
}
#endif
#if !COOP_NOLS
/* catch-up wakes since the last call (log 98) */
extern "C" u32 coop_pace_catch_n(void) {
    OSIntrMode e = OS_DisableInterrupts();
    u32 n = s_catch_up_n;
    s_catch_up_n = 0;
    OS_RestoreInterrupts(e);
    return n;
}
#endif
#if COOP_PERF
/* the end of a session frame's link step: held (it waited for the other),
   late (vblanks since the wake). Every 256 frames:
     82 P1-wakes catch-up-wakes catch-up-credits
     83 holds holds-past-a-vblank link-steps-past-a-vblank-unheld
     86 frames resends radio-busy-at-send
     87 vcount-at-send(min*1000+max) vcount-at-done(min*1000+max) done-after-its-vblank
     88 frames-done-in-one-vblank lead(min) lead(max)  (-1 in step; >= 0: catch-up wanted) */
extern "C" void coop_pace_perf(s32 F, int held, u32 late) {
    if (held) {
        s_pace_hold++;
        if (late)
            s_pace_hold_vblank++;
    } else if (late)
        s_pace_late_vblank++;
    if ((F & 255) != 255)
        return;
    coop_log(82, s_pace_given, s_pace_catch, s_pace_credit);
    coop_log(83, s_pace_hold, s_pace_hold_vblank, s_pace_late_vblank);
    coop_log(86, s_pace_sent, s_pace_re, s_pace_busy);
    coop_log(87, (s_pace_vcount_s_0 > 999 ? 999 : s_pace_vcount_s_0) * 1000 + s_pace_vcount_s_1, (s_pace_vcount_d_0 > 999 ? 999 : s_pace_vcount_d_0) * 1000 + s_pace_vcount_d_1,
             s_pace_done_late);
    coop_log(88, s_pace_one_vblank, s_pace_lead_min, s_pace_lead_max);
    {
        OSIntrMode e = OS_DisableInterrupts();
        s_pace_given = s_pace_catch = s_pace_one_vblank = s_pace_re = s_pace_done_late = 0;
        s_pace_vcount_s_0 = s_pace_vcount_d_0 = 999;
        s_pace_vcount_s_1 = s_pace_vcount_d_1 = 0;
        OS_RestoreInterrupts(e);
    }
    s_pace_credit = s_pace_hold = s_pace_hold_vblank = s_pace_late_vblank = s_pace_sent = s_pace_busy = 0;
    s_pace_lead_min = 127;
    s_pace_lead_max = -128;
}
#endif

/* The layout's pad. The extras' code and rodata end here (coop_pace.o is the last
   object with rodata), and the math library follows at once, ALIGN(4) (the soft-float
   and 64-bit helpers the ITCM gave up: fast_mod_build ITCM_EVICT). Retail code after
   ours runs as fast as before only while its cache-line phase (address mod 32) stays:
   4 bytes more before game_actor.o cost about 21 frames a load (ff5d202). This pad
   puts the library back at 1.3.8's phase: 1.3.9 grew the extras by 7736 bytes there
   (6800, 904 for the Yoshi's mouth, 16 for issue #56, 16 for COOP_PROTO 0x0139's
   constants in the crash screen and the beacon), 8 short of a multiple of 32.
   COOP_NOLS (no lockstep: nols.inc, coop_world.cpp) adds bytes there too: 28 more
   here, then 20 more for coop_find_object's dying test (12 bytes, wbt_state.cpp's
   code is among the extras) and the lab's cmd 3 form (16, lean only): _dadd back at
   1.3.8's phase, 20 mod 32, in lean and release alike. Debug builds only: 8 more for
   the lab's cmd 3 waiting for a level (24 bytes of lab.inc).
   4 less for the actor index's per-ID tables sized by PROFILE_COUNT (coop_alist.cpp: its
   clear loop's bound, 391, from a literal now).
   16 more in lean and 16 less in release for l12's 496 bytes (G5's walker put back on
   its ledge, B's held meetings).
   12 less in lean and 20 more in release for l13's 12 bytes (G7a's COOP_LV line for RR's
   Lakitu): the release's pad cannot go below the 3 bytes of its 'pad'.
   4 less for the lobby's code in ov075 (coop_four.cpp's lobby characters, rooms.inc's
   hovered room, coop_error.cpp's letters: 828 bytes out of the extras' code).
   1312 more in lean for l14, the lobby's 1312 bytes out of the resident code: lean's
   arena stays at l13's 0x02180420 for the heap test (l13phm: with lean's arena 32
   bytes up, a console lost a block of about 1460 bytes in HMC); the release takes them.
   1312 less in lean for l15: lean's heap takes them too, as that block comes and goes from
   one pass to the next on one ROM (l9, l10, l13, l14), whatever the arena.
   8 more in lean and 24 less in release for l17's 56 bytes (B2's 12 of rodata in
   coop_world, WP-L's 44 of text in coop_wclk_take).
   4 more in release for l18's 32 bytes in lean and 28 in release (WP-P's door leaf).
   12 less in lean and 24 more in release for l19's 76 bytes in lean and 72 in release
   (issues' castle key in coop_door_step_nols).
   4 more in lean and in release for l20's 28 bytes (G5's baby penguin in coop_world).
   20 more in lean and in release for l21's 44 bytes (WP-L's 56 in coop_world, issues'
   12 less in coop_door_step_nols).
   28 less in lean and in release for l22's 28 bytes (WP-P's shown door swing played on to
   shut: coop_wd_drive, coop_door_step_nols, coop_doors_drop_slot), the arena kept.
   24 more in lean and 8 less in release for l23's 8 bytes (G7b's line last in
   coop_world_pkg_meet): lean's pad, at 4, cannot give 8.
   4 more in lean and in release for l25's 28 bytes (G5's held thing let go at a session's
   end, coop_wh_frame); l24 (WP-R) was resident 0.
   8 less in lean and 4 less in release for l26's 40 and 36 bytes (G12's lift wait and TTC hold,
   w_clock_net.inc and clock.inc).
   4 less in lean and in release for l27's 68 bytes (G5's holder not yet in a session and its
   newcomer's puppet table, w_held.inc; B4's knock 0 net).
   12 more in lean and in release for l30's 52 bytes (B1's ending and its credits no level of
   ours, lobby.inc and title.inc): the pads, at 20 and 16, cannot give 20.
   8 less in lean and in release for l31's 24 bytes less (B4's Chief Chilly hit aged the link's
   way, coop_b4_age gone, w_b4.inc).
   8 more in lean and in release for l33's 56 bytes (WP-K's capped Goomba asleep at its home on
   another console, coop_wkrb_want, w_cap.inc and classes.inc; G12's puppet kept off an object
   whose copy is coming, w_ride.inc): the pads, at 24 and 20, cannot give 24.
   4 more in lean and in release for l34's 28 bytes (B1's cutscene players keep their health
   full in the ending, actor_fixes.inc): the release's pad, at 28, cannot give 28.
   20 less in lean and in release for l36's 20 bytes (coop_native +76: B1's players out of
   the ending's script keep their health, players.inc, and WP-C's cap hint's Bob-omb made on
   every console, coop_rb_hint, actor_fixes.inc; coop_world -56: WP-L's two hopping Mr.
   Blizzards of CCM, w_wpl.inc).
   20 more in lean and in release for l37's 660 bytes less (dead's: mods/extra's last ARM
   code off the hot path in Thumb, and the dead code, coop_door_stars and coop_door_held
   static with no lockstep, coop_pace's two log counters under COOP_LOG, coop_world_ev_len
   and coop_g7a_flags never called; B's rings of the others' truths 16 -> 8; G7b's egg
   off its puppet's hand, w_wpy.inc): the release's pad, at 12, cannot give 12.
   8 less in lean and in release for l38's 88 bytes less (dead's: the compiler's
   constructors and destructors of s_wride_pup and s_wpy, never called, their FxVec3
   members VecFx32, w_ride.inc and w_wpy.inc; WP-H's sleeping Hoot, w_mount.inc, a
   multiple of 32).
   8 less in lean and 12 less in release for l39 (dead's: code that only one overlay calls,
   in that overlay, 1,984 bytes less in lean, a multiple of 32, and 1,916 of text in
   release; B's put_pos 24 less; SYNC-FX's burst on the victim's copy, w_g7b.inc, +32;
   WP-C's fish and perched birds, mods/fish.cpp and mods/perched_bird.cpp, +0 in the arena).
   16 less in lean and 16 more in release for l40's 1,328 bytes less before _dadd (dead's hot
   code in the ITCM, 1,280 bytes out of main RAM, coop_draw.cpp, coop_fast.cpp and
   collision.inc; G7b's verdict that takes the oldest slot, w_g7b.inc, 32 less; B1's ending
   without guard (b), players.inc and actor_fixes.inc; G7a's Chief Chilly intro, in OV057
   only): the release's pad, at 12, cannot give 16.
   20 more in lean and none in release for l41's 1,420 bytes more before _dadd in lean and
   1,376 in release (B's born objects, one console makes each, and their rings; SYNC-FX's
   copy effects, Yoshi's tongue and ground pound; dead's s_by_id in the DTCM, after _dadd;
   WP-C's chest bubble, B's Wiggler and G7a's step 0 in their overlays): the release's
   phase stays 20.
   16 less in lean and in release for l42's 272 bytes more before _dadd (B1's ending guard
   (b) back, players.inc and actor_fixes.inc; WP-S's star given again and its taker's star
   kept in its hands till its dance ends, coop_star_puppet and coop_gone_apply; B's THI
   plants for one back; WP-H's Hoot drawing each wander alike, coop_wph_owl_frame, w_mount.inc;
   WP-L's platforms at rest not resent, wpl_want, w_wpl.inc; WP-B3's King Boo key in OV055,
   WP-C's fish and chest in their overlays, B's Wiggler in .coop_lv26): 16 less rather than
   16 more.
   4 less in lean and in release for l43's 452 bytes more before _dadd (WP-K's coins, 1-ups
   and silver star through the shared take, its born coins' lines and its counter, w_take.inc,
   dyn.inc and classes.inc; WP-S's 100 coins' star, w_star.inc; B's arrival window, coop_w_scan,
   and the members' counters at a session's start, coop_blob_step; G12's CLOCK gap replayed,
   coop_wclk_take; dead's aid 0 kept at its way in, coop_own_entrance; WP-C's fish schools'
   lines in lv_pkgs.inc; G7a's born balls, WP-B3's Mr. I, SYNC-FX's run dust and B1's guard
   (b) in their overlays, in mods/ or 0): 4 less rather than 28 more.
   12 more in lean and in release for l44's 84 bytes more before _dadd (B's egg's coin at its
   killer's and the far crown's objects, coop_w_scan; WP-L's CLOCK phase at a member's return,
   coop_wclk_others; dead's collision cache and minimap heads, 3,584 bytes of bss less after
   _dadd, collision.inc and icons.inc; WP-H's Hoot, SYNC-FX's steps and dust, B's Chain Chomp
   and Koopa race, WP-C's race in BoB and butterflies in their overlays, in mods/ or 0): the
   pads, at 4 and 8, cannot give 20.
   12 less in release only for l46's 108 bytes more before _dadd there (B's blob at a round's
   start and newcomer's parts, his scan's two picks and Spindrift's death, WP-C's Snufits' shots
   and G12's stopped fountain's replay; the lab's warp tick in lean only): the lean's 128 bytes
   keep its 16 (G7a's iron balls, WP-B3's Mr. I's beam, WP-C's fish and SYNC-FX's water in
   their overlays or 0).
   8 more in lean and in release for l47's 184 bytes more before _dadd (WP-S's red coins counted
   with their event, w_star.inc, and a star's dance once its taker has landed, doors.inc and
   players.inc; B's Scuttlebug's kill in the death table, title.inc; WP-C's aquarium schools,
   coop_cannon.cpp; G7a's map heads out of the plan, 12 less, icons.inc; WP-K's red number and
   coins' sparkle, WP-L's LLL puzzle and dead's OV002 room in mods/, their overlays or 0): 24
   and 16.
   8 less in lean and in release for l48's 24 bytes less before _dadd (G12's SL bridge penguin a
   CLOCK profile, w_clock.inc, 20 less; SYNC-FX's copy's water, hurt stars, run dust and balloon,
   wbt_interface.cpp and actor_fixes.inc, 8 less; WP-C's Skeeter, coop_cannon.cpp, 4 more; G5's
   Heave-Ho, WP-B3's courtyard Boo and King Boo, WP-B4's BoB iron balls and WP-S's LLL puzzle
   coins in classes.inc, their overlays or 0): 16 and 8.
   12 less in lean and 16 more in release for l49's 12 bytes more before _dadd in lean and 16 in
   release (B's walkers' heading from their snapshots, coop_world.cpp and w_race.inc, 24 more, and
   no handover in an arrival's 128 frames, coop_world.cpp, 8 more; WP-B4's ordinary Bully's copy,
   w_b4.inc, 20 more in lean and 24 in release; WP-H's owl's report, w_mount.inc, 56 more; G7a's
   Pokey in SSL's package, classes.inc and w_g7a_foes.inc, 96 less; WP-S's DDD rings and THI's
   fire plants' star, SYNC-FX's run dust, WP-C's reactive fish and WP-B3's King Boo, their
   overlays or 0): 4 and 24.
   24 more in lean and 20 less in release for l50's 376 bytes less before _dadd in lean and 332
   in release (dead's dead code out of the build and five Bullies' functions in OV064, 864 less
   in lean and 820 in release; SYNC-FX's copy's leaves, 152 more; G12's CLOCK through the
   level-clear screen, 72 more, and LLL's lava bubbles, 16 more; G5's Bob-omb fuse, 56 more;
   G7a's map heads, 52 more; dead's CLOCK replay guard, 52 more; WP-K's born coins' speed, 44
   more, and capped Goomba's id, 8 more; WP-S's cannon circle, 24 more; WP-L's LLL grid, 8 more;
   WP-C's butterflies and fish, WP-S's DDD rings, SYNC-FX's foam and WP-B3's King Boo, their
   overlays or 0; 4 more than their sum in both, by the build): 28 and 4.
   20 less in lean and 16 more in release for l51's 268 bytes less before _dadd in lean and 272
   in release (dead's collision pass in Thumb but its pair loop, 508 less in both, and his actor
   index in one block, 52 more; WP-B4's LLL Bully, 40 more in lean and 36 in release; WP-S's
   cannon circle through another's dialogue, 36 more; WP-L's RR carpet, 32 more; G7a's puppet's
   water flags, 16 more; SYNC-FX's swim with its owner's pitch, 64 more; G7a's Pokey and THI's
   fireballs, WP-B3's Boos, WP-S's LLL puzzle coins, WP-B1's Bowser and G5's thief Ukiki, their
   overlays or 0; by l51p's build and their sizes): 8 and 20.
   12 more in lean and 8 less in release for l52's 460 bytes less before _dadd in lean and 472
   in release (dead's level packages in two tables, 660 less; G7a's water height, 40 more;
   SYNC-FX's landing dust, 28 more; WP-B4's Fort cannonballs, 12 more; B's Chomp landings, 8
   less; WP-S's rabbit key and its red coins' bound; G5's crazed crate, 36 more; WP-H's Klepto,
   12 more; WP-B3's Boos and WP-C's Skeeter, 0; by l52's first build, phase 24 in both with 24
   and 16): 20 and 12.
   8 more in lean and 4 less in release for l53's 280 bytes more before _dadd in lean and 260
   in release (WP-K's born coin's splash, 64 more; B's owner change in the authority's order, 52
   more, and the tongue's KILL at once, 48 more; SYNC-FX's touch stick, 56 more in lean and 68 in
   release; WP-S's lab counts; G12's LLL bubbles and fade in, 32 more; WP-B1's Bowser and WP-B4's
   Big Bully's sink, their overlays only; by l53's first build, phase 16 in both with 24 and 4):
   28 and 8.
   4 more in lean and in release for l54's 60 bytes more before _dadd in lean and in release
   (SYNC-FX's splash, bubbles and step drops, 8 more; B's Bob-omb born at its decider's, 48
   more; dead's a4, 4 more; WP-B1's Bowser, his overlays only; by their sizes): 32 and 12.
   12 less in lean and 20 more in release for l55's 140 bytes more before _dadd in lean and in
   release (WP-L's waiting lifts out of a session, 16 more; B's death bit for what our Yoshi's
   mouth ends, 36 more, and the born ones' numbers kept at a level's start, 8 less; G7a's TTM
   iron balls born shared, 8 more, and a Fly Guy's fireball gone out at its target, 28 more;
   WP-K's resting caps shown, 64 more; WP-C's Skeeter, G5's Ukiki and SYNC-FX's far effects, 0;
   WP-B3's merry-go-round, its overlay only; by l55's first build, phase 16 in both with 16 and
   28): 20 and 32.
   12 less in lean and 4 less in release for l56's 108 bytes more before _dadd in lean and 100
   in release (G7a's copy sinking in quicksand as its owner, 40 more; SYNC-FX's particle unit in
   Thumb at its retail size, a copy's wall stars, flame and sparks, 32 more; WP-S's rabbit key's
   reward on the key's id, 36 more in lean and 28 in release; WP-B4's fort iron balls and WP-C's
   DDD fish and G7a's THI iron balls, their overlays only; by their sizes): 8 and 28.
   20 more in lean and 12 less in release for l57's 108 bytes more before _dadd in lean and in
   release (B's flaming Chomp's fire born at its decider's, 60 more; B's Mr. Blizzard's snowball
   born at its decider's, 48 more; B's small fire piranhas, WP-B1's fireballs told gone, WP-B3's
   flying books and coffins, WP-C's Bullet Bills and Skeeters, their overlays only; SYNC-FX's
   surface rings, in its particle unit's own pad; by their sizes): 28 and 16.
   4 more in lean and in release for l58's 124 bytes more before _dadd in lean and in release
   (dead's Bob-omb copy going off with its decider's, 48 more; G12's LLL fountains in phase out
   of the frame's budget, their catch-up capped, 28 more; SYNC-FX's Yoshi sleep bubble, 48 more;
   B's Monty Mole rocks, their overlays only; SYNC-FX's emitter water, in its particle unit; by
   their sizes): 32 and 20.
   16 less in lean and in release for l59's 144 bytes more before _dadd in lean and in release
   (B's KILL due at once for Goombas, Koopas, Mr. Blizzards and Skeeters, 56 more, and its copy's
   puff, 16 more; B's deaths from a newer blob at a session's start, 76 less; WP-S's silver star a
   hurt drops shared, 52 more, and its copy's own free marker, 24 more; B's HUD coins counting the
   parked ones, 44 more; SYNC-FX's copy's sleep bubble popping as its owner wakes, 20 more; G7a's
   TTM moles and Fly Guy balls, 8 more; SYNC-FX's copy's water entry splash and wind flow and dead's
   particle unit's pad, in its unit; dead's actor index for 352 nodes, its bss only, and its lab
   counter; WP-C's Skeeter guards and WP-S's JRB chest mark, their overlays only; by their sizes):
   16 and 4.
   16 more in lean and in release for l60's 144 bytes more before _dadd in lean and in release
   (WP-S's rewarded rabbit key's copy gone at the session's end, 56 more, and the HUD's red coins
   between two sessions, 28 more; G7a's copy sinking in the quicksand at its death's pace, 36 more;
   B's HUD coins counted at the call and the hundred-coin star from that count, 24 more; B's WF and
   Goomboss piranha plants and WP-B1's Sky floor pieces, their overlays only; SYNC-FX's hurt stars
   on the ground, wbt_interface.cpp at its size; WP-B1's lab words of Bowser's state, COOP_DEBUG's
   overlays only; by their sizes): 32 and 20.
   8 less in lean and in release for l61's 136 bytes more before _dadd in lean and in release
   (G5's baby penguin fallen off the level gone home at once, 44 more; WP-S's lost silver star out of
   its maker's count at its copy's birth, 28 more; B's capped Goomba's copy waking with its decider,
   64 more; G7a's fire piranha plants at their decider's phase, their overlays only; by their sizes): 24 and 12.
   the same in lean and 8 less in release for l62's 1,344 bytes more before _dadd in lean and 1,352 in release
   (the probe build l62p's 1,128 and 1,132, then WP-K's fort bricks, B's star bases and G7a's Mr. I and blows that kill, 216 and 220:
   B's shared 1-ups, walkers' landing dust, coin record and capped Goombas asleep, SL's ice; WP-B1's ending for all
   and the 80 stars' door; WP-K's coin counts; WP-C's WDW wave; G5's Bob-omb come out lit; SYNC-FX's sticks, wind,
   Yoshi's bubble, flight trail and dust; G7a's Lakitus, Mr. I's shots and a killing blow's stars; WP-S's silver
   and red coins' stars told again; the 1.4's COOP_PROTO): 24 and 4.
   16 less in lean and 16 more in release for l63b's 16 bytes more before _dadd in lean and in release
   (B's star bases, 12; WP-B1's ending flight's package line, 4; G12's LLL puzzle pieces, B's hunt Boo's coin and
   WP-B1's ending flight in their overlays; SYNC-FX's dust and WP-S's sparkles left for later, l62's arena again in
   lean, the release's pad at its floor before): 8 and 20.
   24 more in lean and 8 less in release for l64's 40 bytes more before _dadd in lean and in release
   (B's coin stars' ground bases at the others; the lean's pad at 8 cannot lose 8, its floor 4): 32 and 12.
   20 less in lean and 12 more in release for l65's 236 bytes less before _dadd in lean and in release
   (dead's two functions in OV002, -612; B's owner turns, +116; WP-S's Star Sphere box and silver star dance, +104;
   SYNC-FX's and WP-S's first; the release's pad at 12 cannot lose 20, its floor 4): 12 and 24.
   20 more in lean and 12 less in release for l66's 524 bytes more before _dadd in lean and in release
   (WP-S's stars and silver stars told at the others, +212; WP-H's Hoot, +132; SYNC-FX's copies' effects, +108;
   WP-K's snapshot room, +56; B's session end, +12; G7a's held star, +8; in the build 4 less than their sum;
   B's bosses, G5's and WP-B1's in their overlays; the lean's pad at 12 cannot lose 12, its floor 4): 32 and 12.
   24 less in lean and 20 more in release for l67's 152 bytes more before _dadd in lean and 140 in release
   (SYNC-FX's whirlpool, -92, and its swim effects, +104; WP-L's lifts, +56; B's landing dust, nearest rule and
   freed DESPAWN places; dead's version screen, -64, and its colliders' counter in lean, +12; G7a's floor place, -8;
   WP-S's coins, -4; the release's pad at 12 cannot lose 12, its floor 4): 8 and 32.
   24 more in lean and 4 less in release for l68's 200 bytes more before _dadd in lean and 196 in release
   (WP-S's star told to a newcomer once landed and its hold; WP-L's platforms by the authority; WP-K's events every
   other block; WP-S's silver star's free marker; WP-H's Klepto's star; SYNC-FX's one-shot effects again and a
   copy's dive; the lean's pad at 8 cannot lose 8, its floor 4; the 24 within the rodata's end, aligned to 32, the
   arena at l62's): 32 and 28.
   28 less in lean and 16 less in release for l69's 1572 bytes less before _dadd in lean and 1520 in release
   (dead's transfer and pacing code out; the arrivals, sessions and joins of B, WP-B1, WP-B3, WP-B4 and G12; WP-C's
   and WP-H's bosses; WP-S's stars and counters; WP-K's flowers, feathers and Yoshi's tongue; G5's doors, King
   Bob-omb and wing feather; WP-L's mini-game block; G7a's Spinies; CINÉ-FIN's ending for every player; the lean's
   pad down to its floor 4): 4 and 12.
   unchanged in lean and 4 less in release for l70's 1152 bytes more before _dadd in lean and 1156 in release
   (the arrivals and sessions of WP-B1 and B, x107's retell out for WP-K's items born while alone; SYNC-FX's
   effects and running dust; WP-S's silver stars, Klepto's stars, snowman and coins; CINÉ-FIN's ending and credits;
   WP-C's and WP-H's bosses, Koopa, penguin, cannons and Hoot; WP-B3's Chain Chomp's dust; WP-B4's voices and steps
   of the other players; G5's guard of the session's step while the stage dies): 4 and 8.
   24 more in lean and 4 less in release for l71's 328 bytes more before _dadd in lean and 324 in release
   (the arrivals and sessions of B, WP-K and WP-B1: the items born while alone, their ring, the star and blue coin
   switches; WP-S's red coins, silver stars, HUD and doors; WP-B4's races, King Bob-omb's music and the copies'
   skids; WP-L's and B's races; WP-C's purple switch; G12's clock; G5's King Bob-omb talk, grab token and tiny
   Goomba; G7a's caps; WP-B3's courtyard Boos; WP-H's Ukiki; CINÉ-FIN's credits, flight, lone hero and clock;
   dead's star switch, the lobby's code out of the resident): 28 and 4.
   16 less in lean and 16 more in release for l72's 80 bytes more before _dadd (WP-C's Dire, Dire Docks as its members
   loaded it, WP-B3's Boos as a member comes, no butterfly in Tall, Tall Mountain): 12 and 20.
   12 more in both for l73's bytes before _dadd (the Chain Chomp's try by its pounder's player, the slides down a
   pole and the wings heard at the copies): 24 and 32.
   When the extras' text or rodata change, the release's xMAP against the last one
   tells the bytes: (32 - the math library's shift mod 32) mod 32.
   12 less in both for l75's bytes before _dadd (the events' queue; l74 had _dadd at 16): 12 and 20.
   4 more in both for l76's bytes before _dadd (the hurt stars, the flips, King Whomp's steps): 16 and 24.
   16 more in both for l77's bytes before _dadd (the snow and the sand, the copies' dust in and
   out of view, the Bob-ombs' hop): 24 and 32.
   8 less in both for l78's (the walkers' dust shown at its decider's): 16 and 24.
   l80's and l81's (the held players' pose, the USA mark): 4 less in the debug build alone: 12 and 24.
   l82's (a beaten boss's death bit): 16 more in lean, 8 less in release: 28 and 16. */
#if COOP_NOLS && COOP_DEBUG
extern "C" const u8 coop_layout_pad[28] = {'p', 'a', 'd'};
#elif COOP_NOLS
extern "C" const u8 coop_layout_pad[16] = {'p', 'a', 'd'};
#else
extern "C" const u8 coop_layout_pad[4] = {'p', 'a', 'd'};
#endif
