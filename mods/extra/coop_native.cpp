/* sm64ds-coop native sync (lockstep). A mods/extra file: no retail slot, the
   relocatable link places it (tools/fast_mod_build.py, coopx). */
#pragma define_section ITCM ".itcm" ".itcm.bss" abs32 RWX
#include "base_types.h"
#include "coop.h"
#include "game/player/player_actor.h"
#include "game/actor/game_actor.h"
#include "game/player/player_input_log.h"
#include "nitro/mi/mi_memory_ops.h"
#include "engine/input/controller_state.h"
#include "game/actor/profile_ids.h"
/* MI_CpuCopy8 copies a byte a time; when both ends and the size are word
   aligned MIi_CpuCopy32 writes the same bytes (no copy here overlaps) */
static inline void Coop_Cpy(const void *s, void *d, u32 n) {
    if ((((u32)s | (u32)d | n) & 3) == 0)
        MIi_CpuCopy32(s, d, n);
    else
        MI_CpuCopy8(s, d, n);
}
extern "C" {
extern InputLogRecord g_local_input_record;
extern InputLogRecord g_player_input_records[4];
extern signed char g_current_sublevel;
extern PadInputState g_controller_inputs[];
extern u8 g_game_paused;
extern u8 g_msg_box_open; /* a message box is open */
extern u8 g_msg_choice_result; /* the last message's choice (1 + its index) */
extern u8 g_level_clear_screen_active;
extern u8 g_vs_exit_screen_active;
extern daPly_c *g_players[];
int Coop_GetLocalAid(void);
}
extern "C" int Coop_PuppetToAid(int slot);
#include "nitro/fx/fx_trigonometry.h"
#include "game/framework/process_manager.h"
/* ===================== Native sync (lockstep) =====================
   Every console runs every player with the real code from the same inputs,
   the way VS mode does: each frame this console's input record goes out
   tagged with its frame number, and frame F only runs once every player's
   input for F is here. The input runs COOP_LS_DELAY frames late on its own
   console too, so in a normal frame nothing waits; a late packet stalls the
   game for a frame instead of letting the consoles drift. Nothing is ever
   corrected: the same inputs give the same world. A fingerprint of the state
   every 30 frames catches a divergence (a bug to fix, logged as COOP 20). */
extern "C" int g_actor_rng, g_minigame_rng, s_player_rng;
extern "C" void SVC_WaitVBlankIntr(void);

extern "C" u8 g_num_players;
/* A kill the sync makes (the world transfer, an object gone over there) of
   an actor a player has: in Yoshi's mouth, in its hands, on its tongue, the
   one it rides or that holds it. Killed now, that player's pointer would
   dangle (the next frame reads it: a data abort). It goes once let go. */
#define COOP_KILL_N 8
static dActor_c *sKillA[COOP_KILL_N];
static u32 sKillU[COOP_KILL_N];
static int Coop_PlyHas(const dActor_c *a) {
    int s;
    if (a->m_eating_player != 0 || (a->m_flags & (ACTOR_FLAG_IN_MOUTH | MFLAG_YOSHI_MOUTH_B)))
        return 1;
    for (s = 0; s < 4; s++) {
        const daPly_c *q = g_players[s];
        if (q != 0 && ((const dActor_c *)q->m_obj_in_mouth == a || (const dActor_c *)q->m_held_obj == a ||
                       (const dActor_c *)q->m_attached_actor == a || (const dActor_c *)q->m_grabbed_by_actor == a))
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
        a->mark_for_destruction();
        return;
    }
    for (i = 0; i < COOP_KILL_N; i++)
        if (sKillA[i] == 0 || sKillA[i] == a) {
            sKillA[i] = a;
            sKillU[i] = a->unique_id;
            return;
        }
}
static void Coop_KillStep(void) { /* (every frame: those let go now go) */
    int i;
    for (i = 0; i < COOP_KILL_N; i++) {
        dActor_c *x;
        if (sKillA[i] == 0)
            continue;
        for (x = dActor_c::next_after(0); x != 0 && x != sKillA[i]; x = dActor_c::next_after(x))
            ;
        if (x != 0 && x->unique_id == sKillU[i] && !x->should_be_killed) {
            if (Coop_PlyHas(x))
                continue;
            Coop_SanboCut(x);
            x->mark_for_destruction();
        }
        sKillA[i] = 0;
    }
}
extern short g_num_coins[];
extern short g_player_health[]; /* by m_player_no: [0] our player, [1] our run of the other (its copy) */
extern s8 g_num_red_coins[];
extern s8 g_num_stage_stars[];
/* A player's speeds after frame f: m_horz_speed, m_speed.y, and m_speed.x / .z
   (>> 8, two s16 in one word). From frame COOP_NS_VF on they ride in the
   packet's start-state words (sx, sy, sz), unused once the other is spawned
   (its start state goes out until then: the peer cannot be past frame
   COOP_LS_MEET + COOP_LS_DELAY + 1 before our spawn at COOP_LS_MEET; 10 as
   with the 3-frame delay, and it must be the same on both). The state's
   timer and step ride in sry and sch the same way (Coop_NsTakeV). */
#define COOP_NS_VF (2 * COOP_LS_MEET + 4)
/* CoopLsOwn.mouth: the mouth's timer (COOP_NS_MM), the invincibility (COOP_NS_INV), bit 15 airborne */
#if COOP_FIX_INVTIMER
#define COOP_NS_MM 0x1ffu
#define COOP_NS_INV(m) ((s32)(((u32)(m) >> 9) & 0x3f))
#else
#define COOP_NS_MM 0x7fffu
#endif
struct CoopNsV {
        s16 f;          /* -1: none */
        u16 tm;         /* m_state_timer (15 bits), bit 15: the animation plays once */
        s32 h, y, xz;
        u8 step, pad[3]; /* m_state_step */
};
/* One other console of the session: its records and our run of its player.
   m[k] is the k-th other console in aid order; slot is its g_players slot. */
struct CoopNsMem {
        u8 aid, slot;        /* its link aid, its player's g_players / m_player_no slot */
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
        u8 segg;             /* our egg at the start (its m_param_high, 0: none), in own.pad */
        CoopLsOwn me;        /* our player after frame F-1, sent */
        s32 rngF;            /* frame tag of the random states saved at the first draw */
        s32 rng_a, rngB;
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
        u8 scan[COOP_MAX_PLAYERS]; /* aid i's player is g_players[scan[i]] (every scan in aid order) */
};
static CoopNs sNs; /* own bss: an extra object has no retail budget */
/* the newest frame our records (loc, sWx.cmd) are written for: each frame
   once, never changed after (it may have gone out); a packet carries up to it */
static s32 sLsW;
/* the HUD's ping (coop_stats.cpp): when each of our input frames went out
   (its first publish), when each console's last packet came (wireless
   interrupt); a member's ack of frame f: one round trip */
#if COOP_STATS
#include "nitro/os/os_ticks.h"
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
    return 255;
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
    u8 mem[COOP_MAX_PLAYERS]; /* by g_players slot: 1 + the first sNs.m[] of that slot, 0 none (Coop_HotMem) */
    s32 rngKeep;
    dActor_c *capFix, *nsCur, *logic;
    u32 starPup;
    u32 own[12]; /* sNsOwn */
    struct CoopCv { s32 px, pz, cx, cz, sn, cs; u8 on; } cv[COOP_MAX_PLAYERS]; /* sCv */
    u8 lzOn;   /* g_closest_player_dist still to take: cstd::sqrt(lzS) (Coop_Closest, Coop_DistToC) */
    u64 lzS;
    u8 farN;   /* the far other players this frame's drawing, farP[3k..3k+2] (Coop_FirstDraw) */
    dActor_c *farP[3 * (COOP_MAX_PLAYERS - 1)]; /* each: the player, its ridden shell, what it holds */
    u8 pre;    /* sNs.F < COOP_LS_MEET: the logic's view held (Coop_ViewFrame) */
    u8 reach;  /* the logic's and the drawing's reach this frame, 16ths of retail's (0, 16: retail's; Coop_HotFrame) */
    u8 areas;  /* is_area_showing(i) of the frame's start, bit i (Coop_HotFrame) */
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
typedef char CoopHot_fits[sizeof(CoopHot) <= 768 ? 1 : -1];
/* (the asm's offsets: Coop_ViewRA, Coop_ClosestA) */
#define COOP_OFS(t, f) ((u32)(&((t *)0)->f))
typedef char CoopHot_asm[COOP_OFS(CoopHot, run) == 0 && COOP_OFS(CoopHot, four) == 1 && COOP_OFS(CoopHot, mem) == 9 &&
                         COOP_OFS(CoopHot, lzOn) == 196 && COOP_OFS(CoopHot, lzS) == 200 && COOP_OFS(CoopHot, scan) == 252 &&
                         sizeof(CoopHot::CoopCv) == 28 && COOP_OFS(CoopHot::CoopCv, on) == 24 &&
                         COOP_OFS(CoopHot::CoopCv, cs) == 20 ? 1 : -1];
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
static s32 sPeerCharFs[COOP_MAX_PLAYERS] = {-FX32_CONST(16), -FX32_CONST(16), -FX32_CONST(16), -FX32_CONST(16)}; /* by slot: sNs.F when a character door here changed it (Coop_DoorChange) */
#define sPeerCharF sPeerCharFs[1]
extern "C" CoopEnemyBlock *Coop_TxEnemies(void);
extern "C" const CoopEnemyBlock *Coop_RxEnemies(void);
extern "C" void *g_mb_segment_buffer; /* the link runtime (coop_rt.h) */
#include "coop_rt.h"
#define COOP_RT ((const CoopRuntime *)g_mb_segment_buffer)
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
#if COOP_LOG
extern "C" u32 gCoopPerfAB; /* (the lab's A/B, cmd 5: bit 0x1000000 flips COOP_OPT_LS4_D2) */
#define COOP_LS4_D2_ON (COOP_OPT_LS4_D2 ^ (int)((gCoopPerfAB >> 24) & 1))
#else
#define COOP_LS4_D2_ON COOP_OPT_LS4_D2
#endif
#define COOP_LS_D() (!sFour || sNs.nm <= 1 || COOP_LS4_D2_ON ? COOP_LS_DELAY2 : COOP_LS_DELAY)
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
/* p is another console's player here: its g_players slot (1..3), else 0
   (the 2-player mode: g_players[1] alone) */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int Coop_OtherSlot(const void *p) {
    int s;
    if (p == 0)
        return 0;
    for (s = 1; s < COOP_MAX_PLAYERS; s++)
        if ((const void *)g_players[s] == p)
            return s;
    return 0;
}
#pragma section ITCM end
extern "C" int Coop_NsHasSlot(int slot);
/* g_players[i] when it plays in our session (the 4-player mode: a console out
   of it has a hidden puppet here at most, not on every member's console) */
/* (Coop_NsHasSlot inline, from COOP_HOT: every actor asks it for each slot 0-3) */
static inline daPly_c *Coop_SesPly(int i) {
    return !sFour || i == 0 || (COOP_HOT.run && COOP_HOT.mem[i] != 0) ? g_players[i] : 0;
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
   the g_players slot Coop_PuppetToAid gives it. (Two consoles: one member,
   slot 1.) */
static void Coop_HotMem(void);
static void Coop_NsMembers(void) {
    int k, slot;
    for (k = 0; k < COOP_MAX_PLAYERS; k++)
        COOP_HOT.scan[k] = sNs.scan[k] = (u8)Coop_SlotOfAid(k);
    sNs.nm = 0;
    for (k = 0; k < COOP_NS_MEMS; k++)
        Coop_NsMemClear(&sNs.m[k], 255, 255);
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
/* The member whose player is in g_players slot `slot` (0: none). Slots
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
    sNs.ordered = 255; /* a new session: the guest's order is set again */
    sCapFix = 0;
    sNs.epoch = (u8)g_current_sublevel; /* both consoles in this level meet on this key */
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
    sNs.myMode = sNs.modeSet = g_controller_inputs[0].mode;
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
    Coop_Log(21, sNs.epoch, (u8)g_current_sublevel, (int)((u32)g_actor_rng >> 16));
    Coop_WxClear();
    sWxRep = sRepWant = sRepSeen = sRepJoin = 0;
    sRepHf = -1;
    MI_CpuFill8(sHm, 255, sizeof(sHm));
    sRepLast = -1000;
    sWxMF = COOP_LS_MEET + 2;
    Coop_WxReset();
}
/* The co-op adventure starts (both consoles, from the lobby): no new-file
   intro (the "Dear Mario" letter, Lakitu), and the two players a little
   apart on the castle grounds instead of one inside the other. */
#include "engine/save/save_section.h"
static u8 sSpread;
static int Coop_MyLevel(void);
extern "C" void start_file(s8 level_id, u8 entrance_id);
extern "C" void Coop_SvLend(int on); /* (coop_save.cpp) */
void Coop_StartFile(void) {
    /* a guest plays the host's file (and slot): never written here (issue #10) */
    Coop_SvLend(COOP_RT != 0 && COOP_RT->active && !COOP_RT->isHost);
    g_save_block.file.event_flags |= FILE_EVENT_INTRO_DONE;
    sSpread = 1;
    start_file(COOP_START_LEVEL, 0); /* (debug build: inside the castle, coop.h) */
}
/* A level's entrance comes as a block of 4 records in a level made for it:
   player i of load_entrance_objects (g_num_players of them) stands on record
   E + i (castle grounds 0..3, Tall Tall Mountain's 1..3 beside its drop-in
   point 0). Each console here loads the level alone (g_num_players 1), so
   every player came out of record E, inside the others: their pushes then
   resolved differently on each console (the tie's side by list order, the
   copies a few frames behind) and both walked off together, off the
   mountain. Each console's own player goes to its aid's record of the
   block instead, on its first frame in the level, where the game's own
   4-player table has it; kept on E's way in (its drop, its door, its
   camera). Only a block that is one: records E+1..E+aid players' standing
   spots (kind 0) within 1000 units of E. The table is d_s_stage_methods.o's
   (a src file: its .bss stays as retail's), s_entrance_objs 0xc4 past
   g_current_entrance_id, s_num_entrance_objs 0x50 before it. */
#include "game/stage/course_overlay.h"
extern "C" u8 g_current_entrance_id;
static u8 sEntSpread;
static int Coop_EntSpread(daPly_c *p) {
    const LVLOverlay::CourseObject *t =
        *(LVLOverlay::CourseObject *const *)(const void *)((const u8 *)&g_current_entrance_id + 196);
    int n = *((const u8 *)&g_current_entrance_id - 80), e = g_current_entrance_id, aid = Coop_GetLocalAid() & 3, j;
    const LVLOverlay::CourseObject *e0, *ea;
    if (aid == 0 || (u32)t < HW_MAIN_MEM || (u32)t >= HW_MAIN_MEM_END || ((u32)t & 1) || n > 64 || e + aid >= n)
        return 0;
    e0 = &t[e];
    if ((p->m_pos.x >> 12) != e0->x || (p->m_pos.z >> 12) != e0->z)
        return 0; /* (not where E put it: not its spawn) */
    for (j = 1; j <= aid; j++) {
        const LVLOverlay::CourseObject *q = &t[e + j];
        s32 dx = q->x - e0->x, dz = q->z - e0->z;
        if (((q->param >> 7) & 15) != 0 || (dx == 0 && dz == 0) || (dx < 0 ? -dx : dx) + (dz < 0 ? -dz : dz) > 1000)
            return 0;
    }
    ea = &t[e + aid];
    p->m_pos.x = (s32)ea->x << 12;
    p->m_pos.z = (s32)ea->z << 12;
    if (ea->y > e0->y)
        p->m_pos.y += (s32)(ea->y - e0->y) << 12;
    p->m_prev_pos = p->m_pos;
    Coop_Log(200, e, aid, ea->x); /* 200 entrance, aid, x: our player on its spot */
    return 1;
}
static void Coop_SpreadStep(void) {
    daPly_c *p = g_players[0];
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
    side = (u16)((u16)p->m_angle.y + DEG(90));
    p->m_pos.x += FX_MUL(FX_SinIdx(side >> 4), d);
    p->m_pos.z += FX_MUL(FX_CosIdx(side >> 4), d);
    p->m_prev_pos = p->m_pos;
}
/* Player 0's init_resources: a level starts. Alone at once, no waiting: a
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
    Coop_Log(21, 255, (u8)g_current_sublevel, 0);
}

/* The state fingerprint: the actors' random state, the level objects, the
   spawned ones, a part each (coop_spawn.cpp; not the players' random state,
   which only picks voice clips). */
extern "C" u32 Coop_SpHash(void);
extern "C" int Coop_SpParts(u32 x);
extern "C" void Coop_SpDumpArm(s32 F, s32 hf, int parts);
extern "C" void Coop_ErrorHostLost(void); /* (coop_error.cpp: the error screen, for good) */
#define COOP_HOST_GONE_SILENT 120 /* frames: a guest's lobby, the host linked but silent */
#define COOP_HOST_GONE_DOWN   1   /* the link to it down: at once (its list is packed again the next frame) */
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
    s32 m = S32_MAX;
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
    s32 m = S32_MAX;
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
#include "engine/model/model_animated.h"
#include "engine/model/model_dual_anim.h"
static void Coop_NsTake(CoopLsOwn *o, daPly_c *p, s32 f) {
    dExtAnm2Model_c *body = p->m_models.m_body_models[p->get_body_model_id(p->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    o->f = (s16)f;
    o->ry = p->m_angle.y;
    o->x = p->m_pos.x; o->y = p->m_pos.y; o->z = p->m_pos.z;
    o->anim = (u16)(p->m_char_file_base >> 2);
    o->afr = (u16)(body ? ((u32)body->curr_frame >> 8) : 0);
    o->st = (u32)p->m_state;
    /* bit 15: on the ground or not (m_is_airborne, which objects read: a Boo's
       climb, a bounce), for the held copy that runs none of its own code */
    o->mouth = (u16)((p->m_mouth_hold_timer & COOP_NS_MM) | (p->m_is_airborne != 0 ? 32768u : 0));
#if COOP_FIX_INVTIMER
    o->mouth |= (u16)((p->m_invincible_timer > 63 ? 63 : p->m_invincible_timer) << 9);
#endif
    o->area = p->m_area_id;
    o->pad = 0;
}
extern daPly_c::MachineState st_talk; /* st_talk */
/* In a talk the state timer means nothing: the field carries the head's
   pitch toward the one talked to (st_talk's turn_toward_state_target, mode 3),
   0x4000 | pitch >> 8, which only the talker's console computes (its
   target, its box): the other shows it on the held copy. Bits 8-13, and
   the step's bits 4-7, name the one talked to (coop_talk.cpp, Coop_TkId). */
static int Coop_NsTalkSt(u32 st) { return st == (u32)&st_talk; }
extern "C" u32 Coop_TkId(const daPly_c *p);
extern "C" int Coop_TkMeet(daPly_c *c, u32 st);
extern "C" void Coop_TkKoopaFree(void);
extern "C" void Coop_TkStep(daPly_c *q, u32 st, u8 step, u8 base);
static void Coop_NsTakeV(CoopNsV *v, daPly_c *p, s32 f) {
    dExtAnm2Model_c *body = p->m_models.m_body_models[p->get_body_model_id(p->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    u32 tm = p->m_state_timer > S16_MAX ? S16_MAX : p->m_state_timer;
    u32 tk = Coop_NsTalkSt((u32)p->m_state) ? Coop_TkId(p) : 0;
    v->f = (s16)f;
    v->h = p->m_horz_speed;
    v->y = p->m_speed.y;
    v->xz = (s32)(((u32)(u16)(s16)(p->m_speed.x >> 8) << 16) | (u16)(s16)(p->m_speed.z >> 8));
    /* where its state is: the sleep's stage and the time to the next one */
    if (Coop_NsTalkSt((u32)p->m_state))
        tm = 0x4000u | (tk & 0x3f) << 8 | (p->m_head_rot_mode == 3 ? (u8)(p->m_head_rot[0] >> 8) : 0);
    v->tm = (u16)(tm | (body != 0 && (body->num_frames_and_flags & ANIM_FLAG_MASK) ? 32768u : 0));
    v->step = (u8)(p->m_state_step | (tk >> 6) << 4); /* (a talk's steps: 0-8) */
}
static s32 Coop_NsVx(s32 xz) { return (s32)(s16)(u16)((u32)xz >> 16) * 256; }
static s32 Coop_NsVz(s32 xz) { return (s32)(s16)(u16)xz * 256; }
static s32 Coop_NsAbs(s32 v) { return v < 0 ? -v : v; }

/* States any other can hand over to (no object, no target, no animation
   to wait for): walking, standing (its idles and sleep are steps of it),
   falling, swimming, crouching and crawling (their step comes with them). */
extern daPly_c::MachineState st_walk, st_fall, st_swim;
extern daPly_c::MachineState st_crouch, st_crawl; /* st_crouch, st_crawl */
extern daPly_c::MachineState st_ledge_hang, st_headstand; /* st_ledge_hang, st_headstand */
extern daPly_c::MachineState st_no_control; /* st_no_control */
extern "C" u8 g_active_player_slot; /* the slot whose buttons a player's code reads */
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
    return st == (u32)&st_walk || st == (u32)&daPly_c::s_state_wait ||
           st == (u32)&st_fall || st == (u32)&st_swim ||
           st == (u32)&st_crouch || st == (u32)&st_crawl;
}
/* The owner's step in a state whose step (m_state_step) is only where its
   animation is: the wait's idles and sleep stages, a crouch's, a crawl's,
   a ledge hang's. Sent from COOP_NS_VF; before, read off the animation
   (the wait's: Coop_AnimAdopt). -1: no such state, or not known. */
static int Coop_NsStepOf(u32 st, const CoopNsV *tv, int sp, u32 anim) {
    if (st != (u32)&daPly_c::s_state_wait && st != (u32)&st_crouch &&
        st != (u32)&st_crawl && st != (u32)&st_ledge_hang)
        return -1;
    if (sp)
        return tv->step;
    if (st == (u32)&daPly_c::s_state_wait)
        return -1;
    switch (anim) { /* (st_crouch_main, st_crawl_main, st_ledge_hang_main) */
    case 45: case 34: return 0;
    case 44: case 33: return 1;
    case 46: return 2;
    case 100: return 3;
    case 99: return 4;
    case 98: return 5;
    }
    return -1;
}
/* ours at the owner's step, the wait's sleep stage with it (st_wait_main's) */
static void Coop_NsStepIn(daPly_c *q, int step) {
    q->m_state_step = (u8)step;
    if (q->m_state == &daPly_c::s_state_wait) {
        q->m_sleep_stage = step == 3 ? 1 : step == 4 ? 2 : 0;
        if (step == 4)
            q->m_state_arg = 1;
    }
}
/* an animation's frame (20.12) where Advance keeps it: round a loop, held
   at the ends of one that plays once */
static fx32 Coop_NsFrameIn(const dExtAnm2Model_c *b, fx32 fr) {
    s32 len = (s32)(b->num_frames_and_flags & ANIM_FRAME_COUNT_MASK);
    if (len <= 0)
        return fr;
    if ((b->num_frames_and_flags & ANIM_FLAG_MASK) == 0) {
        fr %= len;
        return fr < 0 ? fr + len : fr;
    }
    return fr < 0 ? 0 : fr >= len ? len - 1 : fr;
}
/* the animation taken plays once or loops as the owner's (bit 15 of tm):
   set_anim's flags are its state's, a loop by default here */
static void Coop_NsOnce(daPly_c *q, u32 tm) {
    dExtAnm2Model_c *b = q->m_models.m_body_models[q->get_body_model_id(q->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    if (b != 0 && ((b->num_frames_and_flags & ANIM_FLAG_MASK) != 0) != ((tm >> 15) & 1))
        b->num_frames_and_flags = (b->num_frames_and_flags & ANIM_FRAME_COUNT_MASK) | (tm & 0x8000 ? (u32)ANIM_PLAY_ONCE : 0);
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
    daPly_c *q = g_players[pm->slot];
    CoopLsOwn *h = &pm->hist[t->f & 15];
    const CoopNsV *tv = &pm->rxv[t->f & 15];
    CoopNsV *hv = &pm->hv[t->f & 15];
    dExtAnm2Model_c *body;
    s32 dx, dy, dz, g, lag = F - 1 - tf;
    s32 dh, dvx, dvy, dvz, dfr, alen;
    s16 da;
    s16 dm;
    int healed, hold, sp, step, adopt, aligned, meet, di = 0;
    /* (frames tagged as s16: equal modulo 65536. Before the meeting ours is
       not here: one hidden since an earlier session has a history from
       under the level) */
    if (h->f != t->f || tf < COOP_LS_MEET)
        return;
    sp = tv->f == t->f && hv->f == t->f;
    step = Coop_NsStepOf(t->st, tv, sp, t->anim);
    meet = tf < COOP_LS_MEET + COOP_NS_MEETW;
    if (t->st != h->st && (pm->stBad++ & 31) == 0)
        Coop_Log(37, t->f, (int)(t->st & U16_MAX), (int)(h->st & U16_MAX)); /* states differ */
    healed = 0;
    if (t->st != h->st && (u32)q->m_state == h->st && Coop_NsFreeState(t->st) && q->m_eating_player == 0) {
        /* ours went (or stayed) elsewhere and the owner's is back to a plain
           one: take it, or ours can stay stuck (a hurt that waits for its
           animation, while the corrections play the owner's walk) */
        u8 slot = g_active_player_slot;
        if (q->m_held_obj != 0 && (t->st == (u32)&st_walk || t->st == (u32)&daPly_c::s_state_wait))
            q->release_held_actor(); /* its owner let go (a carry walks and waits in st_hold_light): here it
                                      falls (else change_state makes the walk a carry, started over each truth) */
        if ((u32)q->m_state == (u32)&st_no_control && q->m_no_ctrl_kind != 17)
            q->m_is_no_control = 0; /* (change_state leaves it only for a walk or a swim: held for good) */
        if (step >= 0)
            q->m_state_step = (u8)step; /* (a crouch's Init starts at it) */
        g_active_player_slot = q->m_player_no; /* its Init reads its own buttons (a walk's stick) */
        q->change_state(*(daPly_c::MachineState *)t->st);
        g_active_player_slot = slot;
        if ((u32)q->m_state == t->st) {
            healed = 1;
            /* the owner entered it at t->f, ours only now: its timer (the
               wait's 900 frames to the yawn) as far along as the owner's
               (the owner's own from COOP_NS_VF, below) */
            if (lag > 0 && q->m_state_timer > (u32)lag)
                q->m_state_timer = (u16)(q->m_state_timer - lag);
            if ((sNs.healN++ & 15) == 0)
                Coop_Log(44, t->f, (int)(t->st & U16_MAX), (int)(h->st & U16_MAX));
        }
    }
    /* the owner began a talk ours did not: ours begins it too, with the
       same NPC (its box's count from the record at f: coop_talk.cpp) */
    if (sp && Coop_TkTruth(q, t->st, tv->tm, tv->step, tf, (u8)(pm->in[tf & 31].pad & 0x3f)))
        healed = 1;
    if (sp)
        Coop_TkStep(q, t->st, tv->step, (u8)(pm->in[tf & 31].pad & 0x3f)); /* (Bowser's box, a newcomer's copy) */
    hold = t->st != h->st && !healed && (u32)q->m_state != t->st && q->m_eating_player == 0;
    /* the same state at a step ours cannot take (its spawn's level entrance
       against the owner's), right after the meeting or while still held:
       held too, till they meet (Coop_NsStepOf's steps are taken instead) */
    if (!hold && !healed && sp && t->st == h->st && (u32)q->m_state == t->st && tv->step != hv->step &&
        step < 0 && !Coop_NsFreeState(t->st) && !Coop_NsTalkSt(t->st) && (meet || pm->stDiff >= 2) &&
        q->m_eating_player == 0)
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
    dm = (s16)((t->mouth & COOP_NS_MM) - (h->mouth & COOP_NS_MM));
#if COOP_FIX_INVTIMER
    /* its invincibility after a hit, as its owner's (a newcomer's copy came with none) */
    di = COOP_NS_INV(t->mouth) != COOP_NS_INV(h->mouth);
#endif
    dh = dvx = dvy = dvz = 0;
    if (sp) {
        dh = tv->h - hv->h;
        dvy = tv->y - hv->y;
        dvx = Coop_NsVx(tv->xz) - Coop_NsVx(hv->xz);
        dvz = Coop_NsVz(tv->xz) - Coop_NsVz(hv->xz);
    }
    if (t->area != h->area) {
        /* its room as its owner has it (a room trigger moves only the
           local player); same m_prev_area_id, so the mouth is not emptied */
        if ((sNs.areaN++ & 15) == 0)
            Coop_Log(45, t->f, t->area, h->area);
        q->m_area_id = t->area;
        q->m_prev_area_id = (u16)(s16)t->area;
    }
    if (dm != 0) {
        s32 m = (s32)q->m_mouth_hold_timer + dm;
        q->m_mouth_hold_timer = (u16)(m < 0 ? 0 : m);
        if ((sNs.mouthN++ & 15) == 0)
            Coop_Log(46, t->f, t->mouth & COOP_NS_MM, h->mouth & COOP_NS_MM);
    }
#if COOP_FIX_INVTIMER
    if (di) { /* (as far along as the owner's now: it counts down every frame, to 0) */
        s32 iv = COOP_NS_INV(t->mouth) - lag;
        q->m_invincible_timer = (u16)(iv < 0 ? 0 : iv);
        for (g = tf + 1; g < F; g++) {
            h = &pm->hist[g & 15];
            if (h->f == (s16)g) {
                s32 v = COOP_NS_INV(t->mouth) - (g - tf);
                h->mouth = (u16)((h->mouth & ~(0x3fu << 9)) | (u32)(v < 0 ? 0 : v) << 9);
            }
        }
        h = &pm->hist[t->f & 15];
        if ((sNs.mouthN++ & 15) == 0)
            Coop_Log(276, t->f, COOP_NS_INV(t->mouth), q->m_invincible_timer);
    }
#endif
    if (t->anim != h->anim && !hold && (sNs.animN++ & 15) == 0)
        Coop_Log(48, t->f, t->anim, h->anim); /* DESYNC: an animation the owner plays and our run does not */
    /* the same animation at another frame of it (a meeting mid-animation: an
       idle's, a sleep's phase): its frame moves by the difference too, in
       1/16 frames, a loop's the short way round. Within 1/16 is the rounding
       of a speed that is not whole (a walk's): left, or it dithers. */
    body = q->m_models.m_body_models[q->get_body_model_id(q->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    dfr = alen = 0;
    if (t->anim == h->anim && t->afr != h->afr && (u32)(t->anim << 2) == q->m_char_file_base && body != 0) {
        dfr = (s32)t->afr - (s32)h->afr;
        if ((body->num_frames_and_flags & ANIM_FLAG_MASK) == 0)
            alen = (s32)((body->num_frames_and_flags & ANIM_FRAME_COUNT_MASK) >> 8);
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
    adopt = t->anim != h->anim && t->anim < 256 && (healed || (u32)(h->anim << 2) == q->m_char_file_base);
    if ((dx | dy | dz | da | dm | dh | dvx | dvy | dvz | dfr) == 0 && t->anim == h->anim && t->area == h->area &&
        !healed && !hold && (step < 0 || step == hv->step) && !(sp && ((tv->tm ^ hv->tm) & S16_MAX)) && !di) {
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
        if (sp && ((tv->tm ^ hv->tm) & S16_MAX)) sCrW[3]++;
        if (step >= 0 && step != hv->step) sCrW[4]++;
        if (t->anim != h->anim || t->area != h->area || dm) sCrW[5]++;
        if (healed || hold) sCrW[6]++;
        if (adopt) sCrW[7]++;
    }
#endif
    if (adopt) /* (healed: the one its Init set is not the owner's either) */
        Coop_AnimAdopt(q, t->st, t->anim, t->afr, lag); /* at the owner's frame now (coop_head.cpp) */
    aligned = 0;
    if (!hold && (u32)q->m_state == t->st && (healed || t->st == h->st)) {
        /* the same state: its step and its timer the owner's, as far along
           as the owner's is now (unless ours moved on since f: that one's
           own, the next truth's) */
        if (step >= 0 && q->m_state_step != step && (healed || adopt || q->m_state_step == hv->step)) {
            Coop_NsStepIn(q, step);
            aligned = 1;
        }
        if (sp && (tv->tm & S16_MAX) != S16_MAX && !Coop_NsTalkSt(t->st)) {
            s32 tt = (s32)(tv->tm & S16_MAX) - lag, ht = (s32)(hv->tm & S16_MAX) - lag;
            if (tt < 0)
                tt = 0;
            if (ht < 0)
                ht = 0;
            if (tt != (s32)q->m_state_timer && (healed || adopt || aligned || (s32)q->m_state_timer == ht)) {
                q->m_state_timer = (u16)tt;
                aligned |= 2;
            }
        }
        if (sp && Coop_NsTalkSt(t->st) && (tv->tm & 0x4000) && ((tv->tm ^ hv->tm) & U8_MAX) &&
            (tv->step & 15) >= 2 && q->m_state_step >= 2 && (u8)(q->m_head_rot[0] >> 8) != (u8)tv->tm) {
            /* both talking: the head's pitch its owner's (the box, the target are its console's).
               Both turned (past step 1: a talk begun late here turns later); one already
               there keeps its low bits (the talk's end eases it back: as many frames) */
            q->m_head_rot[0] = (s16)((s8)(u8)tv->tm << 8);
            q->m_head_rot_mode = 3;
        }
        if (sp && adopt)
            Coop_NsOnce(q, tv->tm);
        if (aligned && (sNs.alignN++ & 15) == 0) /* 31 f state step*100000+timer (ours now) */
            Coop_Log(31, t->f, (int)(t->st & U16_MAX), (int)q->m_state_step * 100000 + q->m_state_timer);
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
        dx = t->x + vx * n - q->m_pos.x; dz = t->z + vz * n - q->m_pos.z; /* (log) */
        q->m_pos.x = t->x + vx * n; q->m_pos.y = t->y + vy * n; q->m_pos.z = t->z + vz * n;
        q->m_prev_pos.x = q->m_pos.x - vx; q->m_prev_pos.y = q->m_pos.y - vy; q->m_prev_pos.z = q->m_pos.z - vz;
        q->m_angle.y = q->m_prev_angle.y = t->ry;
        q->m_is_airborne = (u8)(t->mouth >> 15); /* (its owner's: the objects here read it as there) */
        if (sp) {
            q->m_horz_speed = tv->h;
            q->m_speed.x = Coop_NsVx(tv->xz); q->m_speed.y = tv->y; q->m_speed.z = Coop_NsVz(tv->xz);
        }
        for (g = tf + 1; g < F; g++) {
            h = &pm->hist[g & 15];
            if (h->f == (s16)g) {
                h->x = t->x + vx * (g - tf); h->y = t->y + vy * (g - tf); h->z = t->z + vz * (g - tf);
                h->ry = t->ry;
                h->anim = t->anim;
                h->mouth = (u16)((h->mouth & ~COOP_NS_MM) | ((h->mouth + dm) & COOP_NS_MM));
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
            Coop_Log(50, t->f, (Coop_NsAbs(dx) + Coop_NsAbs(dz)) >> 12, (int)(t->st & U16_MAX));
        return;
    }
    q->m_pos.x += dx; q->m_pos.y += dy; q->m_pos.z += dz;
    q->m_prev_pos.x += dx; q->m_prev_pos.y += dy; q->m_prev_pos.z += dz;
    q->m_angle.y += da; q->m_prev_angle.y += da;
    if (dfr != 0) /* (dfr: no animation taken) */
        body->curr_frame = Coop_NsFrameIn(body, body->curr_frame + (fx32)(dfr << 8));
    if (healed && sp) { /* a new state: its speeds as the owner's had them */
        q->m_horz_speed = tv->h;
        q->m_speed.x = Coop_NsVx(tv->xz); q->m_speed.y = tv->y; q->m_speed.z = Coop_NsVz(tv->xz);
    } else {
        q->m_horz_speed += dh;
        q->m_speed.x += dvx; q->m_speed.y += dvy; q->m_speed.z += dvz;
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
            h->mouth = (u16)((h->mouth & ~COOP_NS_MM) | ((h->mouth + dm) & COOP_NS_MM));
            h->area = t->area;
        }
        if (v->f == (s16)g) { /* (x, z: >> 8 both sides, the difference stays exact) */
            v->h += dh; v->y += dvy;
            v->xz = (s32)(((u32)(u16)(s16)((Coop_NsVx(v->xz) + dvx) >> 8) << 16) |
                          (u16)(s16)((Coop_NsVz(v->xz) + dvz) >> 8));
            if (aligned & 1)
                v->step = (u8)step;
            if (aligned & 2) {
                s32 tm = (s32)(tv->tm & S16_MAX) - (g - tf);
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
    if (g_players[pm->slot] == 0)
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
        daPly_c *q = g_players[pm->slot];
        if (!pm->pupOn)
            continue;
        pm->pupOn = 0;
        if (q != 0 && (u32)q->m_state == pm->rx.st) { /* (an object changed it meanwhile: as on the owner's) */
            q->m_state = (daPly_c::MachineState *)pm->pupSt;
            q->m_state_step = pm->pupStep;
        }
    }
}
static void Coop_PupIn(void) {
    int k;
    for (k = 0; k < sNs.nm; k++) {
        CoopNsMem *pm = &sNs.m[k];
        daPly_c *q = g_players[pm->slot];
        const CoopNsV *v = &pm->rxv[pm->rx.f & 15];
        if (q == 0 || pm->pupOn || !pm->started || pm->stDiff < 2 || sNs.F <= COOP_LS_MEET || Coop_Uf(pm->rx.f) < 0 || pm->rx.st == 0)
            continue;
        pm->pupOn = 1;
        pm->pupSt = (u32)q->m_state;
        pm->pupStep = q->m_state_step;
        q->m_state = (daPly_c::MachineState *)pm->rx.st;
        if (v->f == pm->rx.f)
            q->m_state_step = (u8)(v->step & 15);
    }
}
extern "C" int Coop_Dropped4(u8 sess, u8 epoch); /* coop_four.cpp */
/* A player leaves the level we stay in (a star, a death, an exit, a door to
   another level): what it collected here stays collected (the coins, red
   coins and silver stars are gone from the world on every console), so its
   counters come to ours instead of going with it. Without this, the red coin
   or silver star star could no longer appear (issue #16, #15) and the coin
   count dropped. Not when we are the one leaving (our next level counts anew). */
extern s8 g_next_sublevel;
static void Coop_FoldSlot(int slot) {
    if (slot <= 0 || slot >= COOP_MAX_PLAYERS || g_next_sublevel >= 0)
        return;
    Coop_Log(259, slot, g_num_coins[slot], g_num_red_coins[slot] * 10 + g_num_stage_stars[slot]);
    g_num_coins[0] = (short)(g_num_coins[0] + g_num_coins[slot] > 255 ? 255 : g_num_coins[0] + g_num_coins[slot]);
    g_num_red_coins[0] = (s8)(g_num_red_coins[0] + g_num_red_coins[slot]);
    g_num_stage_stars[0] = (s8)(g_num_stage_stars[0] + g_num_stage_stars[slot]);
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
    g_num_players = 1;
    {
        int i;
        for (i = 1; i < COOP_MAX_PLAYERS; i++) {
            if (g_players[i] != 0 || g_num_coins[i] != 0 || g_num_red_coins[i] != 0 || g_num_stage_stars[i] != 0)
                Coop_FoldSlot(i);
            g_num_coins[i] = 0;
            g_num_red_coins[i] = 0;
            g_num_stage_stars[i] = 0;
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
#include "nitro/os/os_irq_vblank.h"
#include "nitro/os/os_ticks.h"
#include "game/camera/camera.h"
extern dCamera_c *g_camera;
#include "engine/math/calc.h"
#include "engine/render/sprite_oam.h"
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
     103 other cdc dropped     (cdc: main_loop's delete+create+connect; other:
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
/* Coop_NsStep's end (COOP_PF_STEPEND, before g_num_players = 2): the frame F it ran */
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
    daPly_c *p0 = g_players[0], *p1 = g_players[1];
    if (a == sPfOthA) {
        sPf2T[0] += t;
        sPf2N[0]++;
    }
    if (a->m_area_id >= 0 && p0 != 0 && p1 != 0 && a->m_area_id != p0->m_area_id && a->m_area_id != p1->m_area_id) {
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
/* per actor kind (actor_id_value): Behavior and Render ticks over 256 frames */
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
    if (g_camera != 0 && g_players[0] != 0) { /* the real camera, for COOP_CAM_D */
        FxVec3 *c = &g_camera->pos;
        daPly_c *q = g_players[0];
        s32 dx = (c->x - q->m_pos.x) >> 12, dz = (c->z - q->m_pos.z) >> 12;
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
        Coop_Log(92, (int)r, (c->y - q->m_pos.y) >> 12, (int)(s16)(vec3_horz_angle(&q->m_pos, c) - (s16)sNs.camYaw[0]));
    }
    Coop_AcTop(sAcE, 90);
    Coop_AcTop(sAcD, 91);
    Coop_PfTwoLog();
    MI_CpuClear8(sAcE, sizeof(sAcE));
    MI_CpuClear8(sAcD, sizeof(sAcD));
    MI_CpuClear8(sAcN, sizeof(sAcN));
}
/* FManagerC::main_loop again, timed: execute (the actors' logic) and draw. */
#include "game/framework/process_manager.h"
namespace ProcessTree {
struct Thing { /* as in fListNode.cpp */
    fBase_c::SceneTreeNode *head;
    fBase_c::process_function callback;
    int run_callbacks();
};
}
namespace ProcessList {
struct ProcessListDescriptor {
    void *run_each_node();
};
}
extern "C" char _ZN9FManagerC9main_loopEv[];
static void Coop_PerfMainLoop(void) {
    u32 ta, t0, t1, t2, tb; /* (32 bits: a long frame shows as long) */
    ta = (u32)OS_GetTick();
    FManagerC::m_now_loop_proc = FManagerC::DELETE;
    ((ProcessList::ProcessListDescriptor *)&FManagerC::m_delete_manage)->run_each_node();
    FManagerC::m_now_loop_proc = FManagerC::CREATE;
    ((ProcessList::ProcessListDescriptor *)&FManagerC::m_create_manage)->run_each_node();
    FManagerC::m_now_loop_proc = FManagerC::EXECUTE;
    t0 = (u32)OS_GetTick();
    ((ProcessList::ProcessListDescriptor *)&FManagerC::m_execute_manage)->run_each_node();
    t1 = (u32)OS_GetTick();
    FManagerC::m_now_loop_proc = FManagerC::DRAW;
    ((ProcessList::ProcessListDescriptor *)&FManagerC::m_draw_manage)->run_each_node();
    t2 = (u32)OS_GetTick();
    FManagerC::m_now_loop_proc = FManagerC::CONNECT;
    FManagerC::m_connect_manage.run_callbacks();
    FManagerC::m_now_loop_proc = FManagerC::NONE;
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
            g_oam::render(true, g_oam::g_numbers[dg], x, y, -1, 1, 0);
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
   the object, from m_pos on), the other sends back the blocks that differ,
   and the newcomer writes them in. Only plain values travel: a word that
   points into the heap or VRAM (a model, a list link, another actor) on
   either console is left as it is here; a word holding another actor's
   unique_id (each console numbers its actors itself) travels as the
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
extern "C" void *g_mb_segment_buffer; /* the link runtime (coop_rt.h) */
#include "coop_rt.h"
#include "nitro/wm/wm_internal_views.h"
#include "nitro/wm/wm_types.h"
#include "engine/heap/memory_api.h"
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
    u32 *mapS, *mapD; /* first one (role 4): its unique_id -> the newcomer's */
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
    u16 m_next, mTotal;           /* role 4: the newcomer's stream (its numbers), as rxNext / rxTotal */
    u32 m_held;
    u8 mFin, mapDone;            /* role 4: all of it, the map sorted by the newcomer's numbers */
} sWx;
static int sWxRoom = COOP_WX_DATA; /* a chunk's bytes (4-player mode: COOP_WX4_DATA) */
static int sWxRawRoom = COOP_WX_RAW; /* ...as our own values (they pack longer) */
static CoopWxMem *sWxM;
static u16 sWxCapA, sWxCapB, sWxCapC, sWxCapU, sWxCapM; /* its tables' lengths */
static u32 sWxSz;
static u8 sNoRoomLv = COOP_NO_LEVEL; /* the level whose transfer had no room: no meeting there till we leave */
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
    return (v & 3) == 0 && ((v >= sWxHeapLo && v < 0x02800000u) || (v >> 24) == 6);
}
static u32 Coop_WxSize(const dActor_c *a) {
    const u8 *p = (const u8 *)a;
    u32 s;
    if (*(const u16 *)(p - 16) != 21828) /* 'UD': a used expanded-heap block */
        return 0;
    s = *(const u32 *)(p - 12);
    return s > 5120 ? 5120 : s & ~3u;
}
extern "C" char _ZTV10dBgW_KcMbg[]; /* (mods/wbt_context.cpp Coop_IsBg: a dBgActor_c's vtable at +0x124) */
/* 0: never (the camera's view of it, per console; a coin's spin), 1: always
   (dActor_c's plain values), 2: unless it looks like a pointer on either
   console (a unique_id: the newcomer's number) */
static inline int Coop_WxKind(const dActor_c *a, u32 off) {
    if (off < COOP_WX_OFS || (off >= 116 && off < 128) || (off >= 196 && off < 200))
        return 0;
    if (a->actor_id_value >= PROFILE_COIN && a->actor_id_value <= PROFILE_BLUE_COIN && /* coins: their turn, its two model matrices */
        ((off >= 140 && off < 152) || (off >= 216 && off < 376) || (off >= 872 && off < 920)))
        return 0;
    if (off < 208 && !(off >= 200 && off < 204))
        return 1;
    if (off >= 296 && off < 316 && *(const u32 *)((const u8 *)a + 292) == (u32)_ZTV10dBgW_KcMbg)
        return 0; /* a dBgActor_c's mesh collider (+0x124) registration: owner, its unique_id,
                     clip, slot_idx (+0x138, its g_active_mesh_colliders entry): each console's own
                     table (a copied slot index cleared another object's entry or left an
                     enabled-looking collider out of the table: walked through, issue #6b) */
    if (a->actor_id_value == PROFILE_HANACHAN && ((off >= 972 && off < 1144) || (off >= 1784 && off < 1800)))
        return 1; /* the Wiggler's segments (positions, scales, s16 angles, spacings, timers): plain,
                     an angle pair can look like a heap pointer (0x02yyxxxx) and stay ours (L26) */
    if (a->actor_id_value == PROFILE_DOSSY && (off == 228 || (off >= 4480 && off < 4492) || (off >= 4500 && off < 4536) ||
                               (off >= 336 && off < 3920 && ((off - 336) & 0x1ff) >= 504)))
        return 1; /* Dorrie's s16 fields (head, ring angle, its platforms' rotations), home and ring (L13) */
#if COOP_FIX_FLPUZZLE
    if (a->actor_id_value == PROFILE_FL_PUZZLE && off >= 808 && off < 828)
        return 1; /* a Lethal Lava Land puzzle piece's script step, shake, and its step timer (u16), state
                     and kind in one word: kind 6's word 0x0601tttt looked like VRAM at every 4th tick,
                     stayed the newcomer's (its slides 5 frames off) or became 0 there (kind 0, L14) */
#endif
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
/* first one: its unique_id as the newcomer numbers that actor */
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
    u32 h = (u32)a->actor_id_value * COOP_HASH_GOLDEN, off;
    for (off = from; off < to && off + 4 <= size; off += 4) {
        int k = Coop_WxKind(a, off);
        u32 v = *(const u32 *)((const u8 *)a + off);
        if (k == 0)
            continue;
        if (off == 176)
            v &= ~0x38u; /* m_flags' culling bits: from the camera before the session */
        if (k == 2 && (Coop_WxLocal(v) || Coop_WxIsUid(v)))
            continue; /* (a unique_id: numbered on each console, compared by the data) */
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
/* spawned actors the transfer copies, by kind and rank (unique_id order): Boos
   (TERESA 0xd1), a Pokey's body parts (SANBO_BODY 0xf1, its head SANBO a level
   object: the head alone copied, its parts ran apart again, L16 4P repairs
   every 150 frames), Dorrie's cap (DOSSY_CAP 0xa9), Wet-Dry World's water
   (WC_MIZU 0x65: its wave phase, from its own load, and g_water_height from it),
   the butterflies a level's butterfly makes at its first frame (BUTTERFLY 0x150:
   each console's flew its own way before the meeting, and one near a player
   turns into a 1-up, Tiny-Huge Island), the mushrooms a spawner or a
   butterfly makes (ONEUPKINOKO 0x114, SCALEUP_KINOKO 0x115), the rocks a
   rolling-rock spawner makes on its random clock (GORO_ROCK 0xdd: each
   console's rolled before the meeting; those the newcomer lacks are made
   there, Coop_WxManStep), the Spinies a Lakitu throws (TOGEZO 0x104, from
   JUGEM 0x109, Sunshine Isles, issue #15: the newcomer had none of the
   first one's, so its Lakitu's count_spinies() < 4 threw on another clock
   and the first one's Spinies drew from the shared random state alone
   (st_walk_init), COOP 20 every 150 frames, the throw period; made there
   as the rocks are; COOP_FIX_SPINY). The Lakitu's own state (its throw
   timer, state, throw animation's frame, bob) is in its body, copied with
   it; its target is the closest player each frame, it draws nothing. */
static int Coop_WxMakeKind(u32 k) { /* (its ranks made where they lack) */
    return k == 221 || (COOP_FIX_SPINY && k == 260);
}
static int Coop_WxSpKind(const dActor_c *a) {
    return (a->actor_id_value == PROFILE_TERESA || a->actor_id_value == PROFILE_SANBO_BODY || a->actor_id_value == PROFILE_DOSSY_CAP || a->actor_id_value == PROFILE_WC_MIZU ||
            a->actor_id_value == PROFILE_BUTTERFLY || a->actor_id_value == PROFILE_ONEUPKINOKO || a->actor_id_value == PROFILE_SCALEUP_KINOKO || a->actor_id_value == PROFILE_GORO_ROCK ||
            (COOP_FIX_SPINY && a->actor_id_value == PROFILE_TOGEZO)) && a->m_death_table_id < 0 && !a->should_be_killed && a->m_eating_player == 0 &&
           !(a->m_flags & (ACTOR_FLAG_IN_MOUTH | MFLAG_YOSHI_MOUTH_B));
}
/* A Pokey's body part goes by its head (a level object: its death id) and
   its place under it, not by number: the heads made their parts when a
   player first came near, each console in its own order (Shifting Sand
   Land 2P: parts copied onto another Pokey's, COOP 20 every repair).
   A part off any head (falling): after those, by number. */
#include "game/actors/enemy/pokey.h"
static u32 Coop_WxSanboKey(const dActor_c *a) {
    const daSanbo_c *s = (const daSanbo_c *)a;
    int k = 0;
    while (s != 0 && s->actor_id_value == PROFILE_SANBO_BODY && k < 16) {
        s = s->m_prev_segment;
        k++;
    }
    if (s != 0 && s->actor_id_value == PROFILE_SANBO && s->m_death_table_id >= 0 && k < 16)
        return (u32)s->m_death_table_id << 8 | (u32)k;
    return 0xff000000u | (a->unique_id & 0xffffffu);
}
#if COOP_FIX_SANBOKILL
/* A body part removed here leaves its Pokey's chain as unlink_segment does
   (retail's knock-offs: the part above points past it, the one below hangs
   from the one above), only where the links still name it (a part already
   knocked off kept its own two). Its own pointers stay: it may run a last
   frame before it goes. */
static void Coop_SanboCut(dActor_c *a) {
    daSanbo_c *s = (daSanbo_c *)a, *p, *n;
    if (a->actor_id_value != PROFILE_SANBO_BODY || a->should_be_killed)
        return;
    p = s->m_prev_segment;
    n = s->m_next_segment;
    if (p != 0 && p->m_next_segment == s)
        p->m_next_segment = n;
    if (n != 0 && n->m_prev_segment == s)
        n->m_prev_segment = p;
}
#endif
/* the part (or head) it hangs from, alive, else 0 */
static const dActor_c *Coop_WxSanboPrev(const dActor_c *a) {
    const daSanbo_c *p = ((const daSanbo_c *)a)->m_prev_segment;
    if (p == 0 || p->should_be_killed || (p->actor_id_value != PROFILE_SANBO && p->actor_id_value != PROFILE_SANBO_BODY))
        return 0;
    return p;
}
/* its make's param: the one above it by its transfer id (here its number) */
#define COOP_WX_STOK 0xf4000000u
static s16 Coop_WxDid(const dActor_c *a) {
    const dActor_c *x;
    int n = 0;
    if (a->m_death_table_id >= 0)
        return a->m_death_table_id;
    if (!Coop_WxSpKind(a))
        return -1;
    if (a->actor_id_value == PROFILE_SANBO_BODY) {
        u32 ka = Coop_WxSanboKey(a);
        for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
            if (x->actor_id_value == PROFILE_SANBO_BODY && x != a && Coop_WxSpKind(x) && Coop_WxSanboKey(x) < ka)
                n++;
        return (s16)(COOP_WX_SPID + n);
    }
    for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
        if (x->actor_id_value == a->actor_id_value && x->unique_id < a->unique_id && Coop_WxSpKind(x))
            n++;
    return (s16)(COOP_WX_SPID + n);
}
static int Coop_WxLevelObj(const dActor_c *a) {
    return a->actor_id_value != PROFILE_PLAYER && !a->should_be_killed && Coop_WxDid(a) != -1;
}
#include "engine/heap/heap_core.h"
extern "C" void Coop_AnimFlush(void); /* coop_anim.cpp */
/* No room in the root heap (Bob-omb Battlefield: ~21 KB at most, the host's
   tables ~19 KB + the margin): the tables go in a hole between the loaded
   overlays (Coop_GapAlloc, coop_anim.cpp). An overlay that comes over it: the
   transfer stops at once (Coop_WxGapCheck, each entry), nothing written there. */
extern "C" void *Coop_GapAlloc(u32 size, int align);
extern "C" mHeap::Heap_t *g_game_heap;
extern "C" mHeap::Heap_t *Coop_ExHeap(void); /* mods/extra/coop_anim.cpp: the ARM7 arena's heap */
extern "C" int Coop_GapFree(void *p);
extern "C" int Coop_GapOk(const void *p);
static u8 sWxGap; /* (sWxM a hole's, not the heap's) */
/* a block of ours back to the heap it came from */
static void Coop_WxGive(void *p) {
    mHeap::Heap_t *ex = Coop_ExHeap();
    if (p == 0)
        return;
    if (ex != 0 && (u32)p - (u32)ex->heapStart < ex->heap_size)
        ex->v_deallocate(p);
    else if (g_game_heap != 0 && (u32)p - (u32)g_game_heap->heapStart < g_game_heap->heap_size)
        g_game_heap->v_deallocate(p);
    else
        Memory::deallocate(p, Memory::root_heap_ptr);
}
#if COOP_FIX_WXSPLIT
static u8 *sWxM2; /* (the tables' second block: its index tables, sWxM the chunk buffers) */
/* z bytes in the first heap with room: the ARM7 arena's, the actors' (a
   margin left), the root (its margin); never Memory::allocate blind */
static void *Coop_WxTake(u32 z) {
    mHeap::Heap_t *ex = Coop_ExHeap();
    void *p;
    if (ex != 0 && ex->v_max_allocatable_size() >= z && (p = ex->v_allocate(z, 4)) != 0)
        return p;
    if (g_game_heap != 0 && g_game_heap->v_max_allocatable_size() >= z + 4096 &&
        (p = g_game_heap->v_allocate(z, 4)) != 0)
        return p;
    if (Memory::root_heap_ptr->v_max_allocatable_size() >= z + 8192)
        return Memory::allocate(z, 4, Memory::root_heap_ptr);
    return 0;
}
#endif
static void Coop_WxFree(void) {
    if (sWxM != 0 && sWxGap)
        Coop_GapFree(sWxM);
    else
        Coop_WxGive(sWxM);
#if COOP_FIX_WXSPLIT
    Coop_WxGive(sWxM2);
    sWxM2 = 0;
#endif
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
        /* Never Memory::allocate blind: a heap stops the game (OS_Terminate,
           both consoles frozen at the meeting) when it cannot, and the short
           form takes the current heap (in a level: the level's own, nearly
           full). The root heap, named; room asked first,
           the kept animation files let go if short (coop_anim.cpp); still short:
           no transfer (95), each alone as before. 155: KB free before, after, need */
        u32 nA = 0, nB = 0, nU = 0, src = sWx.role == 1, need, r0, r;
        for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x)) { /* (the loop below, counted) */
            u32 z;
            if (x->unique_id != 0)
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
        need = sWxSz + 8192;
        r0 = r = Memory::root_heap_ptr->v_max_allocatable_size();
        if ((ex = Coop_ExHeap()) != 0 && ex->v_max_allocatable_size() >= sWxSz &&
            (sWxM = (CoopWxMem *)ex->v_allocate(sWxSz, 4)) != 0) {
            /* (the ARM7 arena's heap first: the root stays the game's) */
            Coop_Log(187, (int)((u32)sWxM & 0xffffff), (int)sWxSz, -1);
        } else if (r < need && g_game_heap != 0 && g_game_heap->v_max_allocatable_size() >= sWxSz + 4096 &&
            (sWxM = (CoopWxMem *)g_game_heap->v_allocate(sWxSz, 4)) != 0) {
            /* (the actors' heap: ~54 KB free in Bob-omb Battlefield with every
               actor there; freed through the root, Coop_AnHeapFree finds its heap) */
            Coop_Log(187, (int)((u32)sWxM & 0xffffff), (int)sWxSz, (int)(r >> 10));
        } else if (r < need && (sWxM = (CoopWxMem *)Coop_GapAlloc(sWxSz, 4)) != 0) {
            sWxGap = 1;
            Coop_Log(187, (int)((u32)sWxM & 0xffffff), (int)sWxSz, (int)(r >> 10));
        }
        if (sWxM == 0 && r < need) {
            Coop_AnimFlush();
            r = Memory::root_heap_ptr->v_max_allocatable_size();
        }
#if COOP_FIX_WXSPLIT
        if (sWxM == 0 && r < need) { /* (whole nowhere: the buffers, then the tables, each where it fits) */
            u32 zA = sizeof(CoopWxMem) + (u32)sWxRoom * (COOP_WX_R + COOP_WX_RR) + (src ? COOP_WX_R * (u32)sWxRawRoom : 0);
            u8 *a, *b = 0;
            zA = (zA + 3) & ~3u;
            if ((a = (u8 *)Coop_WxTake(zA)) != 0 && (b = (u8 *)Coop_WxTake(sWxSz - zA + 4)) == 0)
                Coop_WxGive(a);
            if (b != 0) {
                sWxM = (CoopWxMem *)a;
                sWxM2 = b;
            }
            Coop_Log(275, (int)((u32)a & 0xffffff), (int)((u32)b & 0xffffff), (int)zA);
        }
#endif
        Coop_Log(155, (int)(r0 >> 10), (int)(r >> 10), (int)(need >> 10));
        Coop_Log(158, (int)nA, (int)nB, (int)nU);
        if (sWxM == 0 && r >= need)
            sWxM = (CoopWxMem *)Memory::allocate(sWxSz, 4, Memory::root_heap_ptr);
        if (sWxM != 0) { /* the arrays after the struct: 4-byte ones, 2-byte, then bytes */
            u8 *p = (u8 *)(sWxM + 1);
            sWxM->chunk = p, p += (u32)sWxRoom * COOP_WX_R;
            sWxM->rxc = p, p += (u32)sWxRoom * COOP_WX_RR;
            sWxM->raw = p;
            p += src ? COOP_WX_R * (u32)sWxRawRoom : 0;
#if COOP_FIX_WXSPLIT
            if (sWxM2 != 0)
                p = sWxM2;
#endif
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
    for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x)) {
        u32 u = x->unique_id;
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
           (unique_id order) in bits 12-15: a death id is shared by what an
           object makes at its creation (an UPDOWN_LIFT's watcher and its two
           lifts, BoB: the first of them was paired with the first over
           there, the lifts never copied, apart for 270 frames) */
        int j, r = 0;
        for (j = i - 1; j >= 0 && sWxM->idxD[j] == sWxM->idxD[i]; j--)
            r += sWxM->idx[j]->actor_id_value == sWxM->idx[i]->actor_id_value && sWxM->idx[j]->unique_id < sWxM->idx[i]->unique_id;
        for (j = i + 1; j < sWx.nIdx && sWxM->idxD[j] == sWxM->idxD[i]; j++)
            r += sWxM->idx[j]->actor_id_value == sWxM->idx[i]->actor_id_value && sWxM->idx[j]->unique_id < sWxM->idx[i]->unique_id;
        sWxM->idxU[i] = sWxM->idx[i]->unique_id;
        sWxM->idxK[i] = (u16)(sWxM->idx[i]->actor_id_value | (r > 15 ? 15 : r) << 12);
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
    return Coop_WxSize(a) != 0 && a->unique_id == sWxM->idxU[i] && !a->should_be_killed;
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
    if (dActor_c::find_with_id(sWxM->idxU[i]) != sWxM->idx[i])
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
static u32 sWxLtU, sWxLtLast; /* its unique_id; the last one packed */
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
    sWx.sentAt[0] = 65535;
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
        sWx.sAid = sWx.nAid = 255;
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
        if (sWx.role == 3 || sWx.sAid == 255 || sWx.nAid == 255) {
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
/* a manifest record: death id (2), kind (2), blocks (1), uniqueID (4), then the
   blocks' fingerprints (2 each) or, COOP_OPT_WX_MANH, one hash of them (4) */
#define COOP_WX_MAN_HEAD 9
#define COOP_WX_MAN_FP   2
#define COOP_WX_MAN_HASH 4
#define COOP_FNV_BASIS 0x811c9dc5u
#define COOP_FNV_PRIME 0x01000193u
#if COOP_LOG
#define COOP_WX_MANH_ON (COOP_OPT_WX_MANH ^ (int)((gCoopPerfAB >> 25) & 1)) /* (lab cmd 5 bit 0x2000000 flips it, every console at once, out of a transfer) */
#else
#define COOP_WX_MANH_ON COOP_OPT_WX_MANH
#endif
/* an object's n block fingerprints as one hash (FNV-1a over their bytes):
   the manifest's record and the source's compare (COOP_OPT_WX_MANH) */
static u32 Coop_WxManHash(const u16 *fp, int n) {
    u32 h = COOP_FNV_BASIS;
    int b;
    for (b = 0; b < n; b++) {
        h = (h ^ (u32)(fp[b] & 0xff)) * COOP_FNV_PRIME;
        h = (h ^ (u32)(fp[b] >> 8)) * COOP_FNV_PRIME;
    }
    return h;
}
#define COOP_WX_MANREC_FP(n) (COOP_WX_MAN_HEAD + COOP_WX_MAN_FP * (n))
#define COOP_WX_MANREC(n) (COOP_WX_MANH_ON ? COOP_WX_MAN_HEAD + COOP_WX_MAN_HASH : COOP_WX_MANREC_FP(n))
static int Coop_WxFillMan(u16 c, u8 *out, u16 *end) {
    int len = 0;
    for (; c < sWx.fpCur; c++) {
        int n = sWxM->fN[c], b;
        u32 u = sWxM->idxU[c];
        if (n == 0)
            continue;
        if (COOP_WX_MANH_ON && COOP_WX_MANREC_FP(n) > sWxRoom) { /* (as one fingerprint a block: an object
                                      whose record would not fit a chunk alone is not compared, never sent) */
            sWx.full |= 4;
            continue;
        }
        if (len + COOP_WX_MANREC(n) > sWxRoom) {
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
        if (COOP_WX_MANH_ON) {
            u32 h = Coop_WxManHash(&sWxM->fp[sWxM->fOff[c]], n);
            out[len++] = (u8)h;
            out[len++] = (u8)(h >> 8);
            out[len++] = (u8)(h >> 16);
            out[len++] = (u8)(h >> 24);
        } else {
            for (b = 0; b < n; b++) {
                u16 h = sWxM->fp[sWxM->fOff[c] + b];
                out[len++] = (u8)h;
                out[len++] = (u8)(h >> 8);
            }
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
    if (b == 255)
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
#include "engine/animation/bone_anim_file.h"
#include "engine/file/shared_file_ref.h"
#include "nitro/os/os_cache_ops.h"
#include "engine/model/model_simple.h"
int Coop_Models(dActor_c *a, dExtSimpleModel_c **out); /* mods/wbt_context.cpp */
int Coop_FileId(const void *ptr);
void *Coop_FilePtr(int id);
/* The loaded files' table (CoopSync, 128) is full in a big level (Bowser's
   arena: 120 held): every file a load takes is noted here too, 384 of them
   (Coop_LoadFile sent to Coop_LoadFileX once, Coop_CapHookIn). */
#define COOP_FILES_N 384
static SharedFileRef *sFiles[COOP_FILES_N];
static u32 sLfTramp[4];
extern "C" void *Coop_LoadFile(SharedFileRef *f);
extern "C" void *Coop_LoadFileX(SharedFileRef *f) {
    void *p = ((void *(*)(SharedFileRef *))(void *)sLfTramp)(f);
    int i, j = -1;
    if (p == 0)
        return p; /* (any time, any overlay's: Bowser's handles sit where the lobby's (ov075) were, and a
                     level's load before Coop_IsActive; an entry is checked when read, Coop_WxFileOk) */
    for (i = 0; i < COOP_FILES_N; i++) {
        SharedFileRef *e = sFiles[i];
        if (e == f)
            return p;
        if (j < 0 && (e == 0 || e->num_refs == 0 || e->file_ptr == 0))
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
static int Coop_WxFileOk(const SharedFileRef *e) {
    const u8 *q;
    if (e == 0 || e->num_refs == 0 || (u32)e->file_ptr < sWxHeapLo || (u32)e->file_ptr >= HW_MAIN_MEM_END || ((u32)e->file_ptr & 3))
        return 0;
    q = (const u8 *)e->file_ptr;
    return *(const u16 *)(q - 16) == 21828; /* ('UD': a used expanded-heap block) */
}
static int Coop_WxFileId(const void *ptr) {
    int i = Coop_FileId(ptr);
    if (i != 0 || ptr == 0)
        return i;
    for (i = 0; i < COOP_FILES_N; i++) {
        SharedFileRef *e = sFiles[i];
        if (e != 0 && e->file_ptr == ptr && Coop_WxFileOk(e))
            return e->fileID;
    }
    return 0;
}
static void *Coop_WxFilePtr(int id) {
    void *p = Coop_FilePtr(id);
    int i;
    for (i = 0; p == 0 && i < COOP_FILES_N; i++) {
        SharedFileRef *e = sFiles[i];
        if (e != 0 && e->fileID == id && Coop_WxFileOk(e))
            p = e->file_ptr;
    }
    return p;
}
extern "C" char _ZTV17dExtSimpleModel_c[];
extern "C" char _ZTV15dExtAnm2Model_c[];
#define COOP_WX_FTOK 0xf7000000u
/* A pointer to a player (a Goomba's m_closest_player 0x438, any enemy's
   target): each console's daPly_c is its own heap block, so the pointer goes
   as COOP_WX_PTOK | the player's aid and comes back as this console's player
   of that aid. Kept as ours, the newcomer's Goomba chased another player
   than everyone else's till its next choose_target (L8 2P, COOP 20 after a
   rejoin). */
#define COOP_WX_PTOK 0xf6000000u
static int Coop_WxPlyAid(u32 v) {
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *q = g_players[sNs.scan[i]];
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
    if (o + COOP_WX_BLK > 212 + 84) {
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
        if (off == mo[k] + 96 || (((two >> k) & 1) && off == mo[k] + 100))
            return 1;
    return 0;
}
/* A late rock's records (Coop_WxFillLate) go by its rank when packed, past
   COOP_WX_SPID + COOP_WX_LATE: an index's id is a rank at the index's frame,
   and the rock that had it then may be gone (fallen) or another one. */
#define COOP_WX_LATE 32
static u8 sWxPkLate;
static int Coop_WxIsLate(s16 id, u16 aid) {
    return (aid & 0xfff) == 221 && id >= COOP_WX_SPID + COOP_WX_LATE && id < COOP_WX_SPID + 64;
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
    for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
        if (x->actor_id_value == (kind & 0xfff) && !x->should_be_killed && Coop_WxDid(x) == id && n++ == (kind >> 12))
            return x;
    return 0;
}
static int Coop_WxLateRock(const dActor_c *a) {
    s16 id;
    int i;
    if (a->actor_id_value != PROFILE_GORO_ROCK || !Coop_WxSpKind(a))
        return 0;
    id = Coop_WxDid(a);
    i = Coop_WxFindI(id, 221);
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
        if (a != 0 && (Coop_WxSize(a) == 0 || a->unique_id != sWxLtU || a->should_be_killed ||
                       (COOP_FIX_WXDEAD && dActor_c::find_with_id(sWxLtU) != a))) {
            sWxLtLast = sWxLtU; /* (gone meanwhile: its records so far are no-ops there) */
            sWxLtA = a = 0;
        }
        if (a == 0) { /* the next late rock, by unique_id */
            dActor_c *x, *best = 0;
            for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
                if (x->unique_id > sWxLtLast && (best == 0 || x->unique_id < best->unique_id) && Coop_WxLateRock(x))
                    best = x;
            if (best == 0) {
                sWxLtDone = 1;
                break;
            }
            sWxLtA = a = best;
            sWxLtU = best->unique_id;
            sWxLtB = -1;
        }
        size = Coop_WxSize(a);
        nb = Coop_WxNBlk(size);
        if (sWxLtB < 0) {
            u32 mw[6];
            int ml;
            mw[0] = a->create_param;
            mw[1] = (u32)a->m_pos.x;
            mw[2] = (u32)a->m_pos.y;
            mw[3] = (u32)a->m_pos.z;
            mw[4] = (u32)(u16)a->m_angle.x | (u32)(u16)a->m_angle.y << 16;
            mw[5] = (u32)(u16)a->m_angle.z | (u32)(u8)a->m_area_id << 16;
            ml = Coop_WxPack(out + len, a, 221, 254, 63, mw, 6, sWxRoom - len);
            if (ml < 0 || rl + ml > sWxRawRoom)
                break;
            Coop_Cpy(out + len, raw + rl, (u32)ml);
            len += ml;
            rl += ml;
            sWxLtB = 0;
            Coop_Log(230, (int)(sWxLtU & U16_MAX), Coop_WxDid(a), nb);
        }
        while (sWxLtB < nb) {
            u32 w[16], wr[16];
            u16 mask;
            int n = Coop_WxBlkWords(a, size, COOP_WX_OFS + (u32)sWxLtB * COOP_WX_BLK, w, wr, &mask), l1, l2 = -1;
            l1 = Coop_WxPack(out + len, a, 221, sWxLtB, mask, w, n, sWxRoom - len);
            if (l1 >= 0)
                l2 = Coop_WxPack(raw + rl, a, 221, sWxLtB, mask, wr, n, sWxRawRoom - rl);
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
            blk = 255;
        } else if (c < sWx.nKill + sWx.nMake) {
            /* make: what the newcomer needs to make it as ours is (kind, death
               id, then param, position, angles, area) */
            u32 mw[6];
            int ml;
            ai = sWx.makeI[c - sWx.nKill];
            if (!(COOP_FIX_WXDEAD ? Coop_WxIdxLive(ai) : Coop_WxAlive(ai)))
                continue;
            a = sWxM->idx[ai];
            mw[0] = a->create_param;
            if (a->actor_id_value == PROFILE_SANBO_BODY) {
                const dActor_c *pv = Coop_WxSanboPrev(a);
                s16 pid = pv != 0 ? Coop_WxDid(pv) : -1;
                if (pid == -1)
                    continue;
                mw[0] = COOP_WX_STOK | (u32)(pv->actor_id_value & U8_MAX) << 16 | (u16)pid;
            }
            mw[1] = (u32)a->m_pos.x;
            mw[2] = (u32)a->m_pos.y;
            mw[3] = (u32)a->m_pos.z;
            mw[4] = (u32)(u16)a->m_angle.x | (u32)(u16)a->m_angle.y << 16;
            mw[5] = (u32)(u16)a->m_angle.z | (u32)(u8)a->m_area_id << 16;
            ml = Coop_WxPack(out + len, a, sWxM->idxK[ai], 254, 63, mw, 6, sWxRoom - len);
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
        if (blk == 255) { /* kill ai: the newcomer's object goes (a record of no words) */
            u8 r[7];
            r[0] = (u8)sWx.killId[ai];
            r[1] = (u8)(sWx.killId[ai] >> 8);
            r[2] = (u8)sWx.killKind[ai];
            r[3] = (u8)(sWx.killKind[ai] >> 8);
            r[4] = 255;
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
    for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
        if (x->actor_id_value == (kind & 0xfff) && !x->should_be_killed && Coop_WxDid(x) == id && n++ == (kind >> 12))
            return 1; /* (kind's rank r: an r + 1th of them) */
    return 0;
}
/* the first one reads the newcomer's fingerprints (once its own are all taken) */
static void Coop_WxTakeMan(const u8 *d, int len) {
    while (len >= COOP_WX_MAN_HEAD) {
        s16 id = (s16)(d[0] | d[1] << 8);
        u16 aid = (u16)(d[2] | d[3] << 8);
        u32 u = (u32)d[5] | (u32)d[6] << 8 | (u32)d[7] << 16 | (u32)d[8] << 24;
        int n = d[4], b, i, diff = 0;
        if (COOP_WX_MANREC(n) > len)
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
                Coop_WxPush(sWx.nKill++, 255);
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
            if (COOP_WX_MANH_ON) {
                const u8 *hp = d + COOP_WX_MAN_HEAD;
                diff = n != mine ||
                       Coop_WxManHash(&sWxM->fp[sWxM->fOff[i]], mine) != ((u32)hp[0] | (u32)hp[1] << 8 | (u32)hp[2] << 16 | (u32)hp[3] << 24);
            } else {
                for (b = 0; b < mine; b++)
                    if (n != mine || sWxM->fp[sWxM->fOff[i] + b] != (u16)(d[COOP_WX_MAN_HEAD + COOP_WX_MAN_FP * b] | d[COOP_WX_MAN_HEAD + 1 + COOP_WX_MAN_FP * b] << 8))
                        diff++;
            }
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
        d += COOP_WX_MANREC(n);
        len -= COOP_WX_MANREC(n);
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
        if (off == m + 84) {
            u32 cur = *(const u32 *)(a + off);
            return (src & ANIM_FRAME_COUNT_MASK) != (cur & ANIM_FRAME_COUNT_MASK);
        }
        if (off == m + 88) {
            u32 n = *(const u32 *)(a + m + 84) & ANIM_FRAME_COUNT_MASK;
            return (s32)src < 0 || (src >> 12) >= n;
        }
    }
    return 0;
}
/* A level object fit to be made on another console from its kind, param,
   position and angles: not a player, nor one each console has its own way */
static int Coop_WxMakeOk(const dActor_c *a) {
    return a->actor_id_value != PROFILE_PLAYER && a->actor_id_value != PROFILE_C_JUGEM && a->actor_id_value < 512;
}
/* The world's source's player here (its copy) */
static daPly_c *Coop_WxSrcPly(void) {
    int k;
    for (k = 0; k < sNs.nm; k++)
        if (!sFour || sNs.m[k].aid == sWx.sAid)
            return g_players[sNs.m[k].slot];
    return 0;
}
/* Make one of the first one's level objects here, with its death id. Its
   init runs now (run_create), seeing the players as the source's load saw
   them: its player alone, its character the save's (a character's Bob-omb
   Buddy is made only when the closest player is another, closest_player over
   g_players[0..g_num_players)); everything put back right after. */
static dActor_c *Coop_WxMkFind(s16 id, u16 kind) {
    int i;
    for (i = 0; i < sWxMkN; i++)
        if (sWxMkId[i] == id && sWxMkK[i] == kind && Coop_WxSize(sWxMkA[i]) != 0 &&
            sWxMkA[i]->unique_id == sWxMkU[i] && !sWxMkA[i]->should_be_killed)
            return sWxMkA[i];
    return 0;
}
static void Coop_WxMake(s16 id, u16 kind, const u32 *v) {
    FxVec3 pos;
    Vector316 rot;
    dActor_c *a;
    daPly_c *src = Coop_WxSrcPly(), *p0 = g_players[0];
    u8 np = g_num_players, ch = g_save_block.file.m_character;
    pos.x = (s32)v[1];
    pos.y = (s32)v[2];
    pos.z = (s32)v[3];
    rot.x = (s16)v[4];
    rot.y = (s16)(v[4] >> 16);
    rot.z = (s16)v[5];
    if (src != 0) {
        g_players[0] = src;
        g_num_players = 1;
        g_save_block.file.m_character = src->m_character;
    }
    a = dActor_c::spawn(kind & 0xfff, v[0], pos, &rot, (s8)(u8)(v[5] >> 16), id >= 0 ? id : -1); /* (a rank: none) */
    g_players[0] = p0;
    g_num_players = np;
    g_save_block.file.m_character = ch;
    if (a != 0 && !a->should_be_killed) {
        a->m_prev_pos = a->m_pos = pos; /* (an init that put it on the ground: the source's is where it is now) */
        a->m_angle = a->m_prev_angle = rot;
        if (sWxMkN < COOP_WX_MK) {
            sWxMkA[sWxMkN] = a;
            sWxMkU[sWxMkN] = a->unique_id;
            sWxMkId[sWxMkN] = id;
            sWxMkK[sWxMkN++] = kind;
        }
    }
    Coop_Log(204, id, kind, a == 0 ? -1 : a->should_be_killed ? 0 : 1); /* made: death id, kind, 1 alive (0 its init said no) */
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
    if ((Coop_WxMakeKind(aid & 0xfff) || (aid & 0xfff) == 241) && id >= COOP_WX_SPID && id < COOP_WX_SPID + 64)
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
        if (blk == 254) { /* the first one's that we lack: made here (no-op where it is) */
#if COOP_DEBUG
            Coop_Log(225, id, aid, n * 10 + Coop_WxHasObj(id, aid));
#endif
            dActor_c *pv = 0;
            if (n == 6 && (aid & 0xfff) == 241 && (vals[0] & 0xff000000u) == COOP_WX_STOK && id >= COOP_WX_SPID &&
                id < COOP_WX_SPID + 64 && !Coop_WxHasObj(id, aid)) {
                s16 pid = (s16)(vals[0] & U16_MAX);
                u16 pk = (u16)(vals[0] >> 16 & U8_MAX);
                pv = Coop_WxTarget(Coop_WxFindI(pid, pk), pid, pk);
                if (pv != 0 && !pv->should_be_killed && (pv->actor_id_value == PROFILE_SANBO || pv->actor_id_value == PROFILE_SANBO_BODY)) {
                    vals[0] = pv->unique_id; /* (its init finds the one above by number) */
                    Coop_WxMake(id, aid, vals);
                    if (sWxMkN != 0 && sWxMkA[sWxMkN - 1]->actor_id_value == PROFILE_SANBO_BODY && sWxMkId[sWxMkN - 1] == id &&
                        ((daSanbo_c *)pv)->m_next_segment == 0)
                        ((daSanbo_c *)pv)->m_next_segment = (daSanbo_c *)sWxMkA[sWxMkN - 1];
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
        } else if (blk == 255) { /* the first one has it no more: it goes (no-op there) */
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
                u32 fo = mo[k2] + 96;
                if (fo >= o && fo < o + COOP_WX_BLK && (sv[(fo - o) >> 2] & 0xff000000u) == COOP_WX_FTOK) {
                    void *f = Coop_WxFilePtr((int)(sv[(fo - o) >> 2] & U16_MAX));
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
                        void *f = Coop_WxFilePtr((int)(src & U16_MAX));
                        if (f != 0)
                            *dst = (u32)f;
                    }
                    continue; /* (no file id: ours stays) */
                }
                if (k == 2 && (src & 0xfffffffcu) == COOP_WX_PTOK) { /* a player: ours of its aid */
                    daPly_c *q = g_players[sNs.scan[src & 3]];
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
                    if (nf[k2] != 0 && (off == mo[k2] + 84 || off == mo[k2] + 88))
                        keep = -1; /* (the new animation's: taken) */
                if (keep == 0 && nm != 0 && Coop_WxAnimKeep(mo, nm, off, src, (const u8 *)a))
                    continue; /* (another animation's count or frame) */
#if COOP_DEBUG
                if (id == sLabTrDid && (off == 96 || off == 888 || off == 108))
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
                u32 *cnt = (u32 *)((u8 *)a + mo[k2] + 84), *fr = cnt + 1;
                u32 nfr;
                if (nf[k2] == 0 || mo[k2] + 84 >= o)
                    continue;
                nfr = ((const BCAFile *)nf[k2])->num_frames;
                *cnt = (*cnt & ANIM_FLAG_MASK) | nfr;
                if ((u32)*fr >> 12 >= nfr)
                    *fr = 0;
            }
#if COOP_DEBUG
            if ((aid & 0xfff) == 221 && id < 0) /* (debug) a rolling rock's block: frame*10+role, its number, block*1000+words written, branch */
                Coop_Log(251, sNs.F * 10 + sWx.role, (int)(a->unique_id & U16_MAX), blk * 1000 + nW251);
#endif
            sWx.bytes += rl;
            sWx.nApplied++;
#if COOP_PERF
            sPfK[2] += OS_GetTickLo() - pk0;
#endif
        }
#if COOP_DEBUG
        else if (blk != 255 && blk != 254 && (aid & 0xfff) == 221 && id < 0)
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
#include "nitro/fx/fx_vector.h"
#include "engine/math/calc.h"
/* an off-screen coin still collides near the camera (retail: 800 units, in
   its view space): under native sync the camera is each console's own, the
   coin's collider would join the list on one console only; the nearer
   player stands for it, the same on both */
static fx32 Coop_CoinMagLive(const dActor_c *a);
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
extern "C" fx32 Coop_CoinMag(const VecFx32 *cs) {
    const dActor_c *a = (const dActor_c *)(const void *)((const u8 *)cs - 116); /* m_cam_space_pos */
#if COOP_OPT_COIN_SNAP
    const s32 *q;
    int i;
    if (!Coop_NativeRunning())
        return VEC_Mag(cs);
    if (COOP_HOT.hotF != COOP_HOT.F || COOP_AB_OFF(16384))
        return Coop_CoinMagLive(a);
    /* the frame's start positions (Coop_HotFrame), the same tests */
    for (q = COOP_HOT.pp[0], i = COOP_HOT.ppN; i > 0; i--, q += 3) {
        s32 dx = a->m_pos.x - q[0], dy = a->m_pos.y - q[1], dz = a->m_pos.z - q[2];
        if ((u32)(dx + 0x31ffff) >= 0x63ffffu || (u32)(dy + 0x31ffff) >= 0x63ffffu ||
            (u32)(dz + 0x31ffff) >= 0x63ffffu)
            continue; /* (|d| >= 800 units on one axis) */
        if ((u64)((s64)dx * dx + (s64)dy * dy + (s64)dz * dz) < 0x9c3ffce0001ull)
            return 0;
    }
    return S32_MAX;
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
    s32 best = S32_MAX;
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        const daPly_c *p = Coop_SesPly(i);
        s32 dx, dy, dz;
        if (p == 0)
            continue;
        dx = a->m_pos.x - p->m_pos.x;
        dy = a->m_pos.y - p->m_pos.y;
        dz = a->m_pos.z - p->m_pos.z;
        if (dx >= 0x320000 || dx <= -0x320000 || dy >= 0x320000 || dy <= -0x320000 || dz >= 0x320000 ||
            dz <= -0x320000)
            continue; /* (800 units on one axis: farther than the test, no root) */
        /* Both callers ask < 0x64000 only: vec3_dist >> 3 < 0x64000, i.e.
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
#include "game/actors/object/door.h"
extern "C" char s_char_change_state[], s_open_close_state[];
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
    if (Coop_InCourse() || g_players[0] == 0 || (sTurn++ & 3) != 0)
        return; /* (a whole actor-list walk: a tick in 4 is soon enough for a door) */
    mine = ((dActor_c *)(void *)g_players[0])->create_param & 3;
    while ((a = dActor_c::find_with_actor_id(353 /* DOOR */, a)) != 0) {
        daDoor_c *d = (daDoor_c *)a;
        idx = d->m_key_model_idx;
        if (idx < 1 || idx > 3 || d->m_state == s_char_change_state || d->m_state == s_open_close_state)
            continue;
        c = idx - 1; /* the character behind it (s_key_model_characters) */
        a->create_param = (c != mine && Coop_CharTaken(rt, c)) ? 13 : (u32)(idx + 8);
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
        sWx.sentAt[r] = 65535;
        sWx.genN++;
        made++;
    }
}
/* the chunk to send now: a new one first, then the oldest not acknowledged for a while */
static int Coop_WxPick(void) {
    u16 k, n = (u16)(sWx.genN - sWx.txAck), i;
    for (i = 0; i < n; i++) {
        k = (u16)(sWx.txAck + i);
        if (!Coop_WxAcked(k) && sWx.sentAt[k % COOP_WX_R] == 65535)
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
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    CoopWx *o = &sWxTx;
    int k = -1, len = 0, i;
    if (em == 0 || (sFour && !sWxForB))
        return; /* (4-player mode: the parts go in the frame's second packet only) */
    if (sWxBk >= 0) { /* the last second packet: its chunk did not go after all, it goes first again */
        int st = Coop_PaceBFate();
        if (st != 1) {
            if (st == 3 && sWx.sentAt[sWxBk % COOP_WX_R] == sWxBAt)
                sWx.sentAt[sWxBk % COOP_WX_R] = 65535;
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
    o->seq = k >= 0 ? (u16)k : 65535;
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
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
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
            sWxTx.total = sWx.m_next;
            sWxTx.cmdLast = (s16)(sWx.m_held >> 1);
        }
        if (sWxTx.seq != 65535) {
            sWxBk = sWxTx.seq;
            sWxBAt = sWx.sentAt[sWxTx.seq % COOP_WX_R];
        }
        {
            int at = Coop_Wx4Pack(b, (const u8 *)&sWxTx, COOP_WX_HDR + sWxTx.len);
            /* the host: a second chunk of its stream when the packet has room
               (a source's world, a newcomer's fingerprints: twice as fast) */
            if (rt->isHost && at != 0 && sWxTx.seq != 65535 && (sWx.role == 1 || sWx.role == 2) &&
                at + 2 + COOP_WX4_PART <= COOP_P4) {
                sWxForB = 1;
                Coop_WxPublish();
                sWxForB = 0;
                sWxTx.flags = (u8)((sWxTx.flags & 7) | (sNsGen & 31) << 3);
                if (sWxTx.seq != 65535)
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
    if (sWxTx.seq == 65535)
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
    sWxTx.seq = 65535; /* no chunk left in the particle area either */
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
                (sWxM->idx[i]->m_death_table_id >= 0 || Coop_WxMakeKind(sWxM->idx[i]->actor_id_value)) && Coop_WxMakeOk(sWxM->idx[i])) {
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
                u32 bk = U32_MAX;
                for (i = 0; i < sWx.nIdx; i++) {
                    u32 k;
                    if (((sWx.seen[i >> 5] >> (i & 31)) & 1) || !Coop_WxAlive(i) || sWxM->idx[i]->actor_id_value != PROFILE_SANBO_BODY ||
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
                if (!Coop_WxAlive(i) || x->actor_id_value != PROFILE_GORO_ROCK || x->m_death_table_id < 0 || (x->create_param & 0xf) >= 2)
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
    return d >= 32768 || (d != 0 && d <= 16 && ((sWx.rSack[a] >> (d - 1)) & 1));
}
/* our stream's acks: what every member holds */
static void Coop_WxAckAll(void) {
    u16 m = 65535, ack, sack = 0;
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
        if (d >= 32768)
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
    while (len >= COOP_WX_MAN_HEAD) {
        s16 id = (s16)(d[0] | d[1] << 8);
        u16 kind = (u16)(d[2] | d[3] << 8);
        u32 u = (u32)d[5] | (u32)d[6] << 8 | (u32)d[7] << 16 | (u32)d[8] << 24;
        int n = d[4], i;
        if (COOP_WX_MANREC(n) > len)
            break;
        i = Coop_WxFindI(id, kind);
        if (i >= 0 && sWx.nMap < sWxCapM) {
            sWxM->mapS[sWx.nMap] = sWxM->idxU[i];
            sWxM->mapD[sWx.nMap++] = u;
        }
        d += COOP_WX_MANREC(n);
        len -= COOP_WX_MANREC(n);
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
        if (mine && (!((sWx.rHas >> aid) & 1) || (d < 32768 && (u16)(ack - sWx.txAck) <= (u16)(sWx.genN - sWx.txAck)))) {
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
        if (p->seq != 65535 && p->len <= COOP_WX4_DATA)
            Coop_WxRxChunk(p);
    } else if (prole == 2 && sWx.role == 1) { /* the newcomer's fingerprints */
        if (p->flags & 1) {
            sWx.rxFin = 1;
            sWx.rxTotal = p->total;
        }
        if (p->seq != 65535 && p->len <= COOP_WX4_DATA)
            Coop_WxRxChunk(p);
        Coop_WxManStep();
    } else if (prole == 2 && sWx.role == 4 && sWx.tab != 0) { /* ...its numbers, for us */
        if (p->flags & 1) {
            sWx.mFin = 1;
            sWx.mTotal = p->total;
        }
        if (p->seq != 65535 && p->len <= COOP_WX4_DATA) {
            u16 d = (u16)(p->seq - sWx.m_next);
            if (d < 32 && !((sWx.m_held >> d) & 1)) {
                Coop_WxMapMan(p->data, p->len);
                sWx.m_held |= 1u << d;
                sWx.idle = 0;
                while (sWx.m_held & 1) {
                    sWx.m_held >>= 1;
                    sWx.m_next++;
                }
            }
        }
        if (sWx.mFin && sWx.m_next == sWx.mTotal && !sWx.mapDone) {
            Coop_WxMapSort();
            sWx.mapDone = 1;
            Coop_Log(94, sWx.m_next, sWx.nIdx, sWx.nMap);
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
        if (d < 32768 && d <= (u16)(sWx.genN - sWx.txAck)) {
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
    if (p->seq != 65535 && p->len <= sWxRoom) { /* a chunk of its stream, in any order */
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
    if (sWx.idle < 65535)
        sWx.idle++;
    if (sWx.t < 65535)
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
#include "nitro/pad/pad_input.h"
extern s8 g_next_sublevel;
extern daPly_c::MachineState st_no_control; /* st_no_control (a star dance, a cutscene) */
static int Coop_PeerLeft(void);
extern "C" void Coop_FlagsLakitu(void); /* mods/extra/coop_flags.cpp */
static u16 sLateN, sLateTx; /* frames whose sample waited for the hold's end, of them sent at once (log 98) */
/* this console's input locks (mods/extra/coop_lock.cpp) */
extern "C" void Coop_LockIn(CoopLsIn *cur, s32 F, s32 lo, s32 hi);
extern "C" void Coop_LockOut(s32 F, InputLogRecord *r);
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
        g_num_coins[slot] = 0;
        g_num_red_coins[slot] = 0;
        g_num_stage_stars[slot] = 0;
        sNs.slotPaused[slot] = 0;
        sNs.msgNow[slot] = sNs.ansNow[slot] = 0;
        for (j = k; j + 1 < sNs.nm; j++)
            sNs.m[j] = sNs.m[j + 1];
        sNs.nm--;
        Coop_NsMemClear(&sNs.m[sNs.nm], 255, 255);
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
    cur.keys = g_local_input_record.keys;
    cur.yaw = g_local_input_record.input_yaw;
    cur.tx = (u8)g_local_input_record.touch.x;
    cur.ty = (u8)g_local_input_record.touch.y;
    /* bit 7: this console's pause menu is open (its player stands still) */
    if (g_controller_inputs[0].mode != sNs.modeSet)
        sNs.myMode = g_controller_inputs[0].mode; /* changed in the pause menu */
    cur.touch = (u8)((g_local_input_record.touch.touch & 1) | ((sNs.myMode & 3) << 1) | (g_game_paused ? 128 : 0) |
                     (g_players[0] != 0 ? 0x20 | ((g_players[0]->m_character & 3) << 3) : 0) |
                     ((g_save_block.file.event_flags & FILE_EVENT_LAKITU_TALK_DONE) ? 64 : 0)); /* 0x40: Lakitu's talk done here */
    if (sNs.msgWas && !g_msg_box_open) {
        sNs.msgSeq++; /* a local message box closed: its talker may go on */
        sNs.msgAns = g_msg_choice_result & 3; /* with its choice, still held after the box */
    }
    sNs.msgWas = g_msg_box_open;
    cur.pad = (u8)((sNs.msgSeq & 0x3f) | sNs.msgAns << 6);
    Coop_LockIn(&cur, F, sLsW + 1, want); /* a lock here: no input out (coop_lock.cpp) */
    if (sRepWant && sFour && !sRepJoin) { /* (whom: from all the fingerprints held now) */
        u8 t = Coop_RepPick(Coop_GetLocalAid() & (COOP_MAX_PLAYERS - 1));
        if (t == 255)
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
        for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
            if (x->m_death_table_id == sLabTrDid && x->actor_id_value != PROFILE_PLAYER) {
                u32 o, z = Coop_WxSize(x);
                for (o = 64; o + 4 <= z; o += 4)
                    Coop_Log(141, sNs.F * 10 + tag, (int)o, (int)*(const u32 *)((const u8 *)x + o));
                break;
            }
        sTrDump--;
    }
    if (sLabTrDid < 0 || sNs.F < sLabTrF - 2 || sNs.F > sLabTrF + 18)
        return;
    for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
        if (x->m_death_table_id == sLabTrDid && x->actor_id_value != PROFILE_PLAYER) {
            Coop_Log(216, sNs.F * 10 + tag, (int)x->m_pos.y, (int)(u32)x);
            break;
        }
}
#else
#define Coop_TrY(t)
#endif
static int Coop_CanMeet(void);
static void Coop_NsStartState(void) { /* our start state, sent with every packet */
    if (g_players[0] == 0)
        return;
    sNs.sx = g_players[0]->m_pos.x; sNs.sy = g_players[0]->m_pos.y; sNs.sz = g_players[0]->m_pos.z;
    sNs.sry = g_players[0]->m_angle.y;
    sNs.sch = (u8)((((dActor_c *)(void *)g_players[0])->create_param & 3) | (((Coop_CurStar() + 1) & 15) << 2));
    sNs.segg = Coop_EggOf(g_players[0]);
    Coop_GetSync()->dc[6] = (u16)(u32)g_players[0]; /* spawned: no entrance snap when the session ends */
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
    if ((me >> 3) != sNsGen || !Coop_CanMeet() || g_next_sublevel >= 0 || Coop_NsAnyGone() || ++sNsPendN > COOP_NS_PEND_MAX) {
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
    if (sLabTpF < 0 || (F & U16_MAX) != sLabTpF)
        return;
    sLabTpF = -1;
    p = g_players[Coop_SlotOfAid(sLabTpAid)];
    if (p == 0)
        return;
    p->m_pos.x = p->m_prev_pos.x = sLabTpX;
    p->m_pos.y = p->m_prev_pos.y = sLabTpY;
    p->m_pos.z = p->m_prev_pos.z = sLabTpZ;
    p->m_speed.x = p->m_speed.y = p->m_speed.z = 0;
    p->m_horz_speed = 0;
    p->m_angle.y = p->m_prev_angle.y = sLabTpRy;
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
    if (Coop_MyLevel() != COOP_NO_LEVEL && sLvAge < 65535)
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
        g_actor_rng = sNs.rng_a;
        g_minigame_rng = sNs.rngB;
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
        Coop_Log(33, F, g_players[0] != 0, g_players[1] != 0); /* start trace */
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
    late = F > COOP_NS_VF && !g_game_paused && !Coop_NsAnyGone() &&
           (Coop_NsMinLast() < F || (sWx.on && (sWx.role == 2 || sWx.role == 4) && !sWx.done && sWx.pcmdLast < F));
    if (!late)
        Coop_NsCapture(F);
    if (!sNs.started)
        Coop_NsStartState();
    if (g_players[0] != 0)
        Coop_NativeOrder(g_players[0]); /* here, outside the execute loop */
    if (F > 0)
        sNs.rngMine[(F - 1) & 15] = (u8)g_actor_rng; /* 8 bits travel */
    if (F > 0 && g_players[0] != 0) {
        Coop_NsTake(&sNs.me, g_players[0], F - 1);
        Coop_NsTakeV(&sNs.mv, g_players[0], F - 1);
    }
    if (F > 0) {
        int k;
        for (k = 0; k < sNs.nm; k++) {
            CoopNsMem *pm = &sNs.m[k];
            daPly_c *q = g_players[pm->slot];
            if (q == 0)
                continue;
            Coop_NsTake(&pm->hist[(F - 1) & 15], q, F - 1);
            Coop_NsTakeV(&pm->hv[(F - 1) & 15], q, F - 1);
        }
    }
#if COOP_PERF
    sPfS[2] = OS_GetTickLo();
#endif
    if (F % 30 == 0 && (sFour ? sNs.nm > 0 : g_players[1] != 0)) {
        int i = (F / 30) & 7;
        int aid;
        for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
            daPly_c *q = g_players[Coop_SlotOfAid(aid)];
            if (q != 0)
                Coop_Log(25, F * 10 + aid, q->m_pos.x, q->m_pos.z); /* (F: the consoles line up; fx32) */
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
        for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
            if (x->actor_id_value == PROFILE_DOSSY && x->m_death_table_id >= 0 && !x->should_be_killed) {
                sLabTrDid = x->m_death_table_id;
                sLabTrF = 5000;
            }
    }
#endif
#if COOP_DEBUG
    {
        int ta = -100 - sLabTrDid;
        sSpTrPly = ta >= 0 && ta < COOP_MAX_PLAYERS ? (void *)g_players[sNs.scan[ta]] : 0;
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
        const daPly_c *me = g_players[0];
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
        calm = g_game_paused || g_msg_box_open || g_next_sublevel >= 0 ||
               (me != 0 && ((u32)me->m_state == (u32)&st_no_control || me->m_root_motion_mode != 0));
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
            Coop_Log(178, sNoRoomLv, (int)(sWxSz >> 10), (int)(Memory::root_heap_ptr->v_max_allocatable_size() >> 10));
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
        if (sFour && !((const CoopRuntime *)g_mb_segment_buffer)->isHost &&
            ((const CoopRuntime *)g_mb_segment_buffer)->rxAge > (COOP_FIX_HOSTLOAD && !Coop_NsHasAid(0) ? COOP_HOST_LOAD_VB : 30)) {
            Coop_Log(247, F, ((const CoopRuntime *)g_mb_segment_buffer)->rxAge, waited); /* the host silent (off, out of range): no one relays, each alone */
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
        if (((const CoopRuntime *)g_mb_segment_buffer)->sendBusy) {
            Coop_Tick(); /* (its own count: a send whose end never came is dropped) */
        } else {
            Coop_NsPublish(); /* from what it holds now */
            Coop_WxPublish();
            Coop_Tick();
        }
        Coop_NsMerge();
        Coop_WxMerge();
    }
#if COOP_FIX_HOSTLOAD
    if (sFour && waited > 30 && !Coop_IsHost() && !Coop_NsHasAid(0))
        Coop_Log(278, F, waited, ((const CoopRuntime *)g_mb_segment_buffer)->rxAge); /* a hold through the host's silence (its load) */
#endif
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
    Coop_NetHeld(held, F > COOP_NS_VF && !Coop_NsAnyPaused() && !g_game_paused && !Coop_WxBusy());
#if COOP_PERF
    { u32 d = (u32)(OS_GetTick() - sPfW0); sPfWaitNow = d > 30 ? d : 0; } /* 30 ticks: no wait */
    sPfNs += (u16)(vt0 - sPfNs0);
    sPfS[5] = OS_GetTickLo();
    Coop_PacePf(F, held, Coop_PaceLate()); /* (log 82-88) */
#endif
    if (late) { /* the wait is over: our sample now (the buttons; touch stays the link step's) */
        g_local_input_record.keys = PAD_Read();
        Coop_NsCapture(F);
        sLateN++;
        /* out at once only while the radio is free and still in the wake's
           vblank: it then goes in the next vblank's exchange, done before
           our next wake, whose send must find the radio free. Else the
           next frame's packet carries it (the other, behind, has time; and
           no transfer chunk is picked for a packet that does not go). */
        if (Coop_PaceLate() == 0 && !((const CoopRuntime *)g_mb_segment_buffer)->sendBusy) {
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
        InputLogRecord *r = &g_player_input_records[slot];
        if (slot != 0 && pm == 0)
            continue; /* (no console's player in that slot) */
        in = slot == 0 ? &sNs.loc[F & 31] : &pm->in[F & 31];
        r->frame = F;
        if (in->keys & 0x8000)
            sRepSeen = 1;
        else if (in->keys & 0x4000)
            bossAsk = 1; /* (a boss arena's intro waits: Coop_BossSess) */
        r->keys = in->keys & 0x2fff;
        r->input_yaw = in->yaw;
        sNs.camYaw[slot] = in->yaw; /* (kept: a pause puts the live yaw in the record) */
        r->touch.x = in->tx;
        r->touch.y = in->ty;
        r->touch.touch = in->touch & 1;
        /* Our own player stops the frame our pause menu opens and goes on
           the frame it closes; the other console learns it COOP_LS_DELAY
           frames later (its run of us is then put back by the corrections).
           A frame recorded during a pause carries no buttons: the menu's
           own presses (the one that closes it too) never reach the player. */
        sNs.slotPaused[slot] = slot == 0 ? (g_game_paused != 0) : (u8)(in->touch >> 7);
        if (in->touch & 0x80) {
            r->keys = 0;
            r->touch.touch = 0;
        }
        r->touch.validity = 0;
        sNs.msgNow[slot] = in->pad & 0x3f;
        sNs.ansNow[slot] = in->pad >> 6;
        /* the other one went through a character door on its console */
        if (slot != 0 && (in->touch & 0x20) && g_players[slot] != 0 && g_players[slot]->m_character != ((in->touch >> 3) & 3) &&
            F - sPeerCharFs[slot] > COOP_LS_DELAY + 1) /* (a door here just changed it: these records predate it; its delay, at most this) */
            Coop_SetPeerCharOf(slot, (in->touch >> 3) & 3);
        /* Lakitu talked to one of them (on its console only): the key rabbit
           comes out on both at this frame (Coop_NsCull, the rabbit's flag) */
        if ((in->touch & 0x40) && (F >= COOP_LS_MEET || slot == 0) && !sNs.keyOn) {
            sNs.keyOn = 1;
            g_save_block.file.event_flags |= FILE_EVENT_LAKITU_TALK_DONE; /* (the key on the map too) */
            Coop_FlagsLakitu(); /* a hidden Lakitu here goes before this frame runs */
        }
        /* each player's buttons read through its owner's controller mode */
        g_controller_inputs[slot].mode = (u8)((in->touch >> 1) & 3);
        if (slot == 0)
            sNs.modeSet = g_controller_inputs[slot].mode;
    }
    Coop_BossSess(F, bossAsk);
    /* The stage's check_camera_input starts every player's buttons from zero,
       but not while this console has a message box or its pause menu open:
       check_input then ORs this frame's onto the last, and the other player's
       presses would repeat on this console only. Under a session the reset
       is done here (before the stage runs) for every console alike. */
    if (((g_game_paused | g_level_clear_screen_active | g_vs_exit_screen_active) & U8_MAX) != 0 || g_msg_box_open != 0) {
        for (slot = 0; slot < COOP_MAX_PLAYERS; slot++) {
            g_controller_inputs[slot].pressed = 0;
            g_controller_inputs[slot].held = 0;
        }
    }
#if COOP_DEBUG
    Coop_LabTp(F); /* (the lab's cmd 7) */
#endif
    Coop_ViewFrame(); /* the logic culling's cameras for frame F */
    Coop_LockOut(F, &g_player_input_records[0]); /* a lock on: our menus read our real pad (coop_lock.cpp) */
    {   /* Issue #11: a player's talk (st_talk_main) sets the 0x800000 bit of
           g_next_actor_update_mask on every console running that player, and the
           stage opens its pause menu only with the mask clear: nobody could
           pause during another player's message. Our START with no box of ours
           open: the bit is hidden from the stage's check and put back before
           the first actor runs (Coop_AnsSlow), the actors' gates as on every
           console. */
        extern unsigned int g_next_actor_update_mask;
        if (!g_game_paused && !g_msg_box_open && g_next_actor_update_mask == 0x800000 && (g_player_input_records[0].keys & 8)) {
            g_next_actor_update_mask = 0;
            COOP_HOT.ansSet |= 4;
            Coop_Log(260, F, 0, 0);
        }
    }
    if (g_game_paused && sNs.slotPaused[0]) {
        /* our player stands still: the pause menu reads the live input (no delay) */
        g_player_input_records[0].keys = g_local_input_record.keys;
        g_player_input_records[0].touch = g_local_input_record.touch;
        g_player_input_records[0].input_yaw = g_local_input_record.input_yaw;
    }
    Coop_TkKoopaFree(); /* the players Bowser's intro talk left (coop_talk.cpp) */
    {   /* every player's state change, by aid: both consoles' logs line up by frame */
        int aid;
        for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
            daPly_c *q = g_players[sNs.scan[aid]];
            u32 st = q ? (u32)q->m_state : 0;
            if (q != 0 && st != sNs.lastSt[aid]) {
                sNs.lastSt[aid] = st;
                Coop_Log(38, F, aid * 100000 + (int)(st & U16_MAX),
                         (int)(g_controller_inputs[sNs.scan[aid]].held & U16_MAX) * 100 + (q->m_obj_in_mouth ? 1 : 0) * 10 + (q->m_mouth_hold_timer > 0));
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
    g_num_players = 2;
    if (sFour) { /* (every member's slot: the stage's loops by g_num_players reach them all) */
        int k;
        for (k = 0; k < sNs.nm; k++)
            if (sNs.m[k].slot + 1 > g_num_players && sNs.m[k].slot < COOP_MAX_PLAYERS)
                g_num_players = (u8)(sNs.m[k].slot + 1);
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
    daPly_c *me = g_players[0], *q = g_players[pm->slot];
    FxVec3 other;
    Vector316 ang;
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
        q->m_pos = other;
        q->m_prev_pos = other;
        q->m_angle.y = ang.y;
        q->m_prev_angle.y = ang.y;
        q->m_speed.x = q->m_speed.y = q->m_speed.z = 0;
        q->m_flags &= ~ACTOR_MFLAG_NOT_VISIBLE;
        q->m_area_id = me->m_area_id;
        if ((q->create_param & 3) != (pm->sch & 3u)) {
            /* (issue #6a) the form its owner wears now: hidden since, it kept the
               cap form it had (its owner lost it, a death), the real character's
               animations played through that model. A fresh copy gets it at its
               Spawn (sch); here the cap change, quiet (log 257) */
            Coop_Log(257, sNs.F, q->create_param & 3, pm->sch & 3);
            q->set_new_hat_character(pm->sch & 3u, 0, 1);
        }
    } else {   /* its body: the form it wears (sch) and the one it really is (its record) */
        const CoopLsIn *r = &pm->in[COOP_LS_MEET & 31];
        u32 real = (r->touch & 0x20) ? (u32)((r->touch >> 3) & 3) : (u32)(pm->sch & 3);
        u8 keep = g_carried_yoshi_egg_params;
        /* the egg carried in is our own Yoshi's: init_resources (run inside
           Spawn) would give it to any Yoshi it creates */
        g_carried_yoshi_egg_params = 0;
        g_players[pm->slot] = (daPly_c *)dActor_c::spawn(PROFILE_PLAYER, ((u32)pm->slot << 6) | ((u32)(pm->sch & 3) << 3) | real, other, &ang, -1, -1);
        g_carried_yoshi_egg_params = keep;
    }
#if COOP_PERF
    u32 pt1 = OS_GetTickLo();
#endif
#if COOP_MEET_ST
    {   /* its owner's state as its newest truth (a frame before the meeting) says: the heal
           (Coop_NsTruth) takes only those from COOP_LS_MEET on, a frame (newcomer) to four
           (4P residents, the host's relay) later; the copy ran its spawn state meanwhile and
           the objects reading players (Boos) parted (L3 4P) */
        daPly_c *c = g_players[pm->slot];
        u32 st = tr != 0 ? tr->st : 0;
        if (c != 0 && st != 0 && (u32)c->m_state != st && Coop_NsFreeState(st) &&
            c->m_eating_player == 0) {
            u8 slot = g_active_player_slot;
            g_active_player_slot = c->m_player_no;
            c->change_state(*(daPly_c::MachineState *)st);
            g_active_player_slot = slot;
        } else if (c != 0 && st != 0 && (u32)c->m_state != st) {
            /* in Bowser's intro talk (coop_talk.cpp) */
            u8 slot = g_active_player_slot;
            g_active_player_slot = c->m_player_no;
            Coop_TkMeet(c, st);
            g_active_player_slot = slot;
        }
#if COOP_DEBUG
        Coop_Log(233, (tr != 0 ? Coop_Uf(tr->f) : -1) * 10 + pm->aid, (int)(st & U16_MAX), c ? (int)((u32)c->m_state & U16_MAX) : -1);
#endif
    }
#endif
    Coop_EggsGive(g_players[pm->slot], pm->egg); /* its owner's egg, here as on its console */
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
struct PriorityList { struct List { void insert_by_priority(void *); }; };
extern "C" int linked_list_remove(void *list, void *node);
void Coop_NativeOrder(daPly_c *local) {
    daPly_c *o = g_players[1];
    if (sFour) { /* every player of the session to the list's end, by aid, once all are alive */
        int k, aid;
        if (sNs.ordered == sNs.epoch || sNs.F <= COOP_LS_MEET)
            return;
        for (k = 0; k < sNs.nm; k++) {
            daPly_c *q = g_players[sNs.m[k].slot];
            if (q == 0 || q->alive_state != 1)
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
                        q = g_players[sNs.m[k].slot];
            if (q == 0)
                continue;
            linked_list_remove(&FManagerC::m_execute_manage, &q->manager.behavior_node);
            ((PriorityList::List *)&FManagerC::m_execute_manage)->insert_by_priority(&q->manager.behavior_node);
        }
        Coop_Log(24, sNs.F, sNs.nm, 1);
        return;
    }
    if (Coop_GetLocalAid() == 0 || o == 0 || o->alive_state != 1 || sNs.ordered == sNs.epoch)
        return;
    sNs.ordered = sNs.epoch;
    linked_list_remove(&FManagerC::m_execute_manage, &local->manager.behavior_node);
    ((PriorityList::List *)&FManagerC::m_execute_manage)->insert_by_priority(&local->manager.behavior_node);
    Coop_Log(24, sNs.F, 0, 0);
}

/* Every link step, any mode: a scene is about to be created (the old one is
   gone and the next is queued, dScene_c::spawn_if_necessary runs next frame).
   Seed the random states there, so whatever the new scene's objects draw at
   their creation is the same on every console. */
extern "C" u16 g_next_scene_id;
extern "C" u8 g_scene_alive;
static void Coop_CapEnemyHook(void);
extern "C" void Coop_SaveFrame(void); /* coop_save.cpp: the backup writer */
extern "C" void Coop_NsPreScene(void) {
    Coop_SaveFrame(); /* (its hooks before coop_prof's) */
    MI_CpuClear8(sKillA, sizeof(sKillA)); /* (the scene's actors go) */
    if (Coop_IsActive())
        Coop_CapEnemyHook(); /* (before the stage's enemies are made) */
    if (!Coop_Native() || g_next_scene_id == 391 || g_scene_alive != 0)
        return;
    Coop_NsEnd(3); /* this console leaves the level */
    sNoRoomLv = COOP_NO_LEVEL; /* (a new level: its room is asked again) */
    Coop_Log(30, g_next_scene_id, (int)(g_actor_rng & U16_MAX), 0);
    g_actor_rng = COOP_ACTOR_SEED;
    g_minigame_rng = 0x0badcafe;
}

/* dActor_c::before_behavior's culling under native sync. The game logic reads
   m_flags 0x08 (off screen), 0x10 (far) and 0x20 (area hidden); from the local
   camera they would differ between consoles, so for the logic they come from
   the distance to the nearest player, and nothing is skipped for being out
   of view (as in VS). The camera's own result is kept in the spare byte at
   0x0c5 for the drawing. Returns 0 when native sync is off (the normal
   culling runs), 1 to go on, 2 to skip the update. */
#include "engine/collision/view_culling.h"
extern "C++" u8 is_area_showing(int areaId);
extern "C++" Mat4x3 g_view_mtx;
extern "C++" dClipper g_clipper;
extern "C++" u8 g_in_cannon_view;
extern "C" void MTX_MultVec43(const FxVec3 *v, const Mat4x3 *m, FxVec3 *out);
#include "engine/math/calc.h"
static inline u8 &CamBits(dActor_c *a) { return ((u8 *)a)[197]; }
static void Coop_CapFix(dActor_c *a);
/* A Power Star the other player takes in a session (daStar_c::collect, the
   touching player). Its console runs the star-get and leaves the level. Here
   the star is gone (Collect has counted it in this save) and the world goes
   on: what Collect started on this console (the cutscene freeze, event bits
   0x1e/0x1d) is undone, as finish_collection would, and the star dies before
   its next update (no fanfare). The other player still dances here, in step
   with its console; its exit_level at the end is skipped (Coop_StarExitLevel)
   and the session ends when its console's scene changes. Only the dances that
   leave the level (talk kinds 0 and 3); silver (2) and message (1) stars stay
   in lockstep as before. */
#include "game/actors/item/power_star.h"
#include "game/stage/stage_events.h"
extern s8 g_return_sublevel;
extern u8 g_return_entrance_id;
extern unsigned int g_next_actor_update_mask, g_actor_update_mask;
void exit_level(void);
#define sNsCur COOP_HOT.nsCur /* the actor whose update runs (Coop_NsCull) */
static u16 sStarEp;   /* epoch + 1 of the session whose other player took a star */
static s8 sStarRet;   /* g_return_sublevel / g_return_entrance_id at that moment */
static u8 sStarRetE;
#define sStarPup COOP_HOT.starPup /* unique_id of that star, held up here as a picture (Coop_StarPup) */
static u8 sStarPupK, sStarPupOn;
static u16 sStarPupT;
static int Coop_StarOther(daStar_c *s) {
    daPly_c *me = g_players[0];
    u8 k;
    if (s->m_state != daStar_c::STATE_COLLECT_BEGIN || !Coop_OtherSlot(s->m_player))
        return 0;
    k = s->pick_talk_state(); /* the kind Collect gave the collector */
    if (k != 0 && k != 3)
        return 0;
    sStarEp = (u16)(sNs.epoch + 1);
    sStarRet = g_return_sublevel;
    sStarRetE = g_return_entrance_id;
    s->m_bits.visible = 0;
    s->untrack_star(s->m_marker_slot);
    s->track_in_death_table(); /* gone for good; until the dance ends, a picture on it */
    sStarPup = s->unique_id;
    sStarPupK = k;
    sStarPupOn = 0;
    sStarPupT = 0;
    s->m_flags &= ~0x4000000u;
    if (me == 0 || (me->m_flags & 0x4000000u) == 0) { /* not in a cutscene of its own */
        g_next_actor_update_mask &= ~ACTOR_UPDATE_MASK_STAR_CUTSCENE;
        g_actor_update_mask &= ~ACTOR_UPDATE_MASK_STAR_CUTSCENE;
        Event::clear_bit(30);
        Event::clear_bit(EVENT_COLLECTING_STAR);
    }
    Coop_Log(51, sNs.F, s->mStarID, k);
    return 1;
}
/* daPly_c::update_star_exit's exit_level (end of a star dance, kinds 0/3):
   from the other player after Coop_StarOther in this session, it does not
   take this console out (the dance's return level, written just before, is
   put back). */
void Coop_StarExitLevel(void) {
    if (Coop_NativeRunning() && Coop_OtherSlot(sNsCur) && sStarEp == (u16)(sNs.epoch + 1)) {
        sStarEp = 0;
        g_return_sublevel = sStarRet;
        g_return_entrance_id = sStarRetE;
        Coop_Log(52, sNs.F, 0, 0);
        return;
    }
    exit_level();
}
/* daPly_c's death states call kill_player / hit_death_plane, which take this
   console out of the level whoever is dying. The other player's death in a
   session is its owner's: its console restarts and the session ends, and
   its copy here waits for that. */
extern "C" void kill_player(void);
void hit_death_plane(int arg);
static int Coop_OtherDying(void) {
    return Coop_NativeRunning() && Coop_OtherSlot(sNsCur);
}
void Coop_KillPlayer(void) {
    if (Coop_OtherDying()) {
        Coop_Log(72, sNs.F, 0, 0);
        return;
    }
    kill_player();
}
void Coop_HitDeathPlane(int arg) {
    if (Coop_OtherDying()) {
        Coop_Log(72, sNs.F, 1, arg);
        return;
    }
    hit_death_plane(arg);
}

static int Coop_DoorStep(dActor_c *a);
extern "C" int Coop_GateStep(dActor_c *a); /* (coop_door.cpp) */
static int Coop_OtherTalk(dActor_c *a);
static void Coop_CapGate(dActor_c *a);
#if COOP_FIX_FLOWER
static void Coop_FlowerGate(dActor_c *a);
#endif
static int Coop_StarPup(daStar_c *s);
/* The other player, and what its door unlock puts on it (the star, kind 8;
   the key): drawn in any room. (Out of ITCM: Coop_NsCull asks only for
   those actor IDs, sNsOwn.) */
static int Coop_WithOther(dActor_c *a) {
    int s;
    if (Coop_OtherSlot(a))
        return 1;
    if (!((a->actor_id_value == PROFILE_STAR && ((daStar_c *)a)->m_kind == daStar_c::KIND_OPEN_ANIM) || a->actor_id_value == PROFILE_OBJ_KEY))
        return 0;
    for (s = 1; s < COOP_MAX_PLAYERS; s++) {
        daPly_c *q = Coop_SesPly(s);
        if (q != 0 && vec3_dist(&a->m_pos, &q->m_pos) < (400 << 12))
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
   does not see lighter (m_flags 0x18) or not at all (0x10000); a session ran
   everything near a player at full cost, two worlds' worth: 20 fps in BoB.
   The cameras themselves differ per console, so this one is made from the
   lockstep record alone, the same everywhere: each player's camera yaw
   (input_yaw, the direction from the player to its camera) puts a camera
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
        sCv[i].px = p->m_pos.x >> 12; /* units */
        sCv[i].pz = p->m_pos.z >> 12;
        sCv[i].sn = FX_SinIdx(sNs.camYaw[i] >> 4); /* toward the camera */
        sCv[i].cs = FX_CosIdx(sNs.camYaw[i] >> 4);
        sCv[i].cx = sCv[i].px + ((sCv[i].sn * COOP_CAM_D) >> 12);
        sCv[i].cz = sCv[i].pz + ((sCv[i].cs * COOP_CAM_D) >> 12);
#if COOP_DEBUG
        if (sLabTrDid >= 0 && sNs.F >= sLabTrF - 2 && sNs.F <= sLabTrF + 18) /* (probe) the logic's cameras */
            Coop_Log(219, sNs.F * 10 + i, sCv[i].px << 16 | (sCv[i].pz & U16_MAX), (int)sNs.camYaw[i]);
#endif
    }
}
/* Retail's clip_sphere result from these cameras: the depth in front of the
   nearest one that has the actor in its view (in m_clip_distance's units,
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
/* The retail cached-plane clip_sphere (dClipper::clip_sphere with a hint),
   step for step: depth = -v.z out of [m_near_z - r, m_far_z + r] is out; then
   the side planes from the hint's (*h & 3) round to it again, each
   (x * n.x + y * n.y + z * n.z + 0x800) >> 12 as a 64-bit sum (smull/smlal:
   the same sum mod 2^64 as retail's umull/mla sign-extended products, in
   any order), out when r < that (64-bit signed); a plane out other than
   the hint's own is the new hint. Same arguments as the member call. */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
extern "C" asm int Coop_ClipC(const dClipper *c, const FxVec3 *v, s32 r, u8 *h) {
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
/* NsCull's camera-space position: sp = (x >> 3, (y + m_clip_offset_y) >> 3,
   z >> 3), then MTX_MultVec43(&sp, m, cs) inline, step for step: each
   component (sp.x * m[j] + sp.y * m[3 + j] + sp.z * m[6 + j]) as a 64-bit
   sum (smull/smlal, the same sum mod 2^64 in any order), its low word >> 12
   (lsr | high << 20), + m[9 + j]; written to cs and to a->m_cam_space_pos (as
   the copy after the call did). The three components side by side: the
   matrix by rows in four ldm (a cached word read in sequence is cheaper than
   one ldr each). */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
extern "C" asm void Coop_CamSp(const dActor_c *a, const Mat4x3 *m, FxVec3 *cs) {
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
    s32 best = S32_MAX, ax = a->m_pos.x >> 12, az = a->m_pos.z >> 12;
    s32 m = 250 + (a->m_clip_radius >> 9);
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
static int Coop_O1ClipV(const dClipper *c, FxVec3 *v, s32 r, u8 *h) {
    u8 h1 = *h;
    int r1 = ((dClipper *)c)->clip_sphere(*v, r, &h1);
    int r2 = Coop_ClipC(c, v, r, h);
    Coop_O1Tick(0, r1 != r2 || h1 != *h);
    return r2;
}
static void Coop_O1CamV(const dActor_c *a, const Mat4x3 *m, FxVec3 *cs) {
    FxVec3 sp, ref;
    sp.x = a->m_pos.x >> 3;
    sp.y = (a->m_pos.y + a->m_clip_offset_y) >> 3;
    sp.z = a->m_pos.z >> 3;
    MTX_MultVec43(&sp, m, &ref);
    Coop_CamSp(a, m, cs);
    Coop_O1Tick(3, cs->x != ref.x || cs->y != ref.y || cs->z != ref.z || a->m_cam_space_pos.x != ref.x ||
                       a->m_cam_space_pos.y != ref.y || a->m_cam_space_pos.z != ref.z);
}
#define Coop_CamSp(a, m, cs) Coop_O1CamV(a, m, cs)
#undef Coop_ViewR
#define Coop_ViewR(a, own, stop) Coop_O1ViewV(a, own, stop)
#define Coop_ClipC(c, v, r, h) Coop_O1ClipV(c, v, r, h)
#endif
static void Coop_WhompPlayers(dActor_c *a);
/* The Chain Chomp's release (daWanwan_c state 3): retail locks
   closest_player() at the start (no-control kind 4) and frees closest_player()
   at step 8 (end_watch_event(4)). With two players these differ once the chomp
   is at the gate and the other stands nearer: step 8 never ends (the one
   it locked stays locked) or it takes the other out of its own no-control
   (its star dance). Only the chomp asks for kind 4: in state 3 its nearest
   player is the one it locked (before_behavior cleared the cache just before). */
extern daPly_c::MachineState st_no_control; /* st_no_control */
extern daPly_c *g_closest_player_cache;             /* closest_player's answer, this actor */
#include "game/actors/enemy/chain_chomp.h"
#include "game/actors/item/extra_life_mushroom.h"
static void Coop_ChompPin(dActor_c *a) {
    daWanwan_c *w = (daWanwan_c *)a;
    int i, n = Coop_NativeRunning() ? (sFour ? COOP_MAX_PLAYERS : 2) : 1; /* after a session: ours only */
    if (w->m_state != 3)
        return;
    for (i = 0; i < n; i++) {
        daPly_c *p = g_players[i];
        if (p != 0 && (u32)p->m_state == (u32)&st_no_control && p->m_no_ctrl_kind == 4 &&
            (i == 0 || !sFour || Coop_NsMemOf(i) != 0)) {
            g_closest_player_cache = p;
            return;
        }
    }
    /* nobody locked here (a truth healed it): step 8 has nobody to free, end it */
    if (w->m_release_step == 8 && w->m_action_timer == 0) {
        w->m_release_step = 9;
        w->m_action_timer = 60;
        Coop_Log(74, sNs.F, a->unique_id & U16_MAX, 0);
    }
}
/* ---- the castle grounds' Lakitu (issue #11) ----
   C_JUGEM variant 1 is each console's own (out of the fingerprint and the
   transfer: Coop_SpLvView, Coop_WxMakeOk): the locked main door's message
   sets "Lakitu, come" (event_flags 0x10000) on the reader's console only
   (Coop_FlagsMask). Retail binds the rest to closest_player(): state_hidden
   freezes the nearest player once it is past the bridge, StateFlyToPlayer
   flies to whoever is nearest then and talks to it. With another player
   nearer, the door's reader got no message while Lakitu hovered talking to
   the other's copy (its box never opens on a copy), or the frozen reader
   stayed frozen for good when the other stepped onto the bridge as Lakitu
   came down. Here its nearest player is this console's own, always. */
#include "game/actors/npc/camera_lakitu.h"
static void Coop_JugemPre(dActor_c *a) {
    if (((daC_Jugem_c *)a)->m_variant == 1 && g_players[0] != 0)
        g_closest_player_cache = g_players[0];
}
/* Actor IDs with a case of their own in Coop_NsCull: the cap 0x10d, Whomps
   0xa4/0xa5, the chomp 0xdb, MIP 0xbb, the star 0xb2, players 0xbf, the
   closet 0xb6, MIP's key 0xe5, the race NPCs 0xbc/0x103, the bosses
   (Coop_IsBoss), the door 0x161, the star gate 0x162, the door key 0x11a
   (Coop_WithOther), the talkers 0xb5/0xb7/0xb8/0xb9/0xbd (Coop_TkNpc), the
   cannon 0xcf (Coop_CnnPre), Lakitu 0xeb (Coop_JugemPre), the flower 0x132
   (Coop_FlowerGate, COOP_FIX_FLOWER). Every other actor
   skips those tests at one lookup; their code is out of ITCM. */
static const u32 sNsOwn[12] = {0, 0, 0, 0, 0, 3152281648u, 135692288u, 2080u,
                               75505672u, COOP_FIX_FLOWER ? 1u << (PROFILE_POWER_UP_ITEM & 31) : 0, 0, 6u};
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
     (the plan's members, sNs.nm: not g_players[], a hidden puppet on some);
   - areas: is_area_showing of the eight areas (the drawing only: a door that
     shows a room during the frame is seen from the next one, as retail's
     actors ahead of it in the list see it);
   - pp[]: the session's players' positions (Coop_CoinMag's near test). */
static void Coop_HotFrame(s32 F) {
    int i, n = 0;
#if COOP_LOG
    COOP_HOT.ab = (u8)(gCoopPerfAB >> 12);
#endif
#if COOP_OPT_REACH
    if (COOP_AB_OFF(4096))
        COOP_HOT.reach = (u8)(sFour && sNs.nm >= 2 ? COOP_LTH4 : 16); /* (v1.3's) */
    else
        COOP_HOT.reach = (u8)(sNs.nm >= 2 ? COOP_REACH4 : sNs.nm == 1 ? COOP_REACH2 : 16);
#endif
#if COOP_OPT_AREA_SNAP
    {
        u32 m = 0;
        for (i = 0; i < 8; i++)
            if (is_area_showing(i))
                m |= 1u << i;
        COOP_HOT.areas = (u8)m;
    }
#endif
#if COOP_OPT_COIN_SNAP
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        const daPly_c *p = Coop_SesPly(i);
        if (p != 0) {
            COOP_HOT.pp[n][0] = p->m_pos.x;
            COOP_HOT.pp[n][1] = p->m_pos.y;
            COOP_HOT.pp[n][2] = p->m_pos.z;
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
    u32 h = (u32)COOP_HOT.F * COOP_HASH_GOLDEN ^ (a->m_death_table_id >= 0 ? (u32)(u16)a->m_death_table_id : a->unique_id) * COOP_HASH_MIX1 ^ a->actor_id_value;
    h ^= h >> 16;
    h *= COOP_HASH_LOWBIAS1;
    h ^= h >> 15;
    h *= COOP_HASH_LOWBIAS2;
    sRngKeep = g_actor_rng;
    sRngOwn = 1;
    g_actor_rng = (s32)(h ^ h >> 16);
}
#pragma section ITCM end
#if COOP_FIX_WATERH
extern "C" void Coop_WhIn(dActor_c *a); /* (each player's water height, below) */
#endif
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
extern "C" int Coop_NsCull(dActor_c *a) {
    u32 cam = 0, logic = 0, id = a->actor_id_value;
    s32 thresh, lth, far, d, me = S32_MAX;
    int own, boss = 0;
#if COOP_OPT_REACH
    int reach;
#endif
#if COOP_OPT_RNG_LATE
    int rk;
#endif
    g_closest_player_cache = 0; /* (before_behavior's: closest_player's answer, fresh) */
    if (!COOP_HOT.ownOk)
        Coop_HotOwn();
    own = id < 384 && (COOP_HOT.own[id >> 5] >> (id & 31) & 1);
#if COOP_PERF
    sAcT0 = OS_GetTickLo();
    sAcCur = a;
#endif
    Coop_AnsRestore();
    COOP_RNG_BACK();
    if (sStarPup != 0 && a->unique_id == sStarPup)
        return Coop_StarPup((daStar_c *)a);
    if (own)
        Coop_NsPre(a); /* the cap, Whomps, the chomp */
#if COOP_FIX_WATERH
    if (id == PROFILE_PLAYER || id == PROFILE_CAMERA) /* a player, the camera: its own water height (Coop_WhIn) */
        Coop_WhIn(a);
#endif
    if (!Coop_NativeRunning())
        return 0;
#if COOP_OPT_RNG_LATE
    /* (its own seed only once it runs: an actor the logic's view stops
       below draws nothing; one of ours, or a cap to fix, takes it here) */
    rk = (a->m_death_table_id >= 0 && id != PROFILE_PLAYER) || (id == PROFILE_FISH && a->m_death_table_id < 0);
    if (rk && (own || sCapFix != 0 || COOP_AB_OFF(0x10000))) {
        Coop_NsRng(a);
        rk = 0;
    }
#else
    if ((a->m_death_table_id >= 0 && a->actor_id_value != PROFILE_PLAYER) || (a->actor_id_value == PROFILE_FISH && a->m_death_table_id < 0))
        Coop_NsRng(a);
#endif
    if (sCapFix != 0)
        Coop_CapFix(a);
    sNsCur = a;
    if (own && Coop_NsOwnRun(a))
        return 2;
    thresh = lth = a->m_clip_distance; /* (the logic's: the same on both consoles) */
    far = a->m_far_distance;
#if COOP_OPT_REACH
    if (own)
        boss = Coop_IsBoss(id); /* (a boss keeps retail's reach, as players: its fight never stops) */
    reach = (u32)COOP_HOT.reach - 1 < 15u && id != PROFILE_PLAYER && !boss; /* (0 before the first step, 16: retail's) */
    if (reach) { /* the session's reach (Coop_HotFrame): the logic's view nearer, players' kept */
        u32 k = COOP_HOT.reach;
        lth = (lth >> 4) * (s32)k; /* (no overflow: a clip distance is fx32 >> 3) */
        far = (far >> 4) * (s32)k;
    }
#elif COOP_LTH4 < 16
    if (sFour && sNs.nm >= 2 && id != PROFILE_PLAYER) { /* 3-4 players in the session (the plan's members, the same on
                                                 every member: not g_players[2], a hidden puppet on some): the logic's view nearer (COOP_LTH4/16) */
        lth = lth * COOP_LTH4 >> 4;
        far = far * COOP_LTH4 >> 4;
    }
#endif

    if (g_in_cannon_view)
        thresh <<= 1; /* this console's cannon view: its camera only */
#if COOP_OPT_REACH
    else if (reach) /* drawn no farther than the logic runs */
        thresh = (thresh >> 4) * (s32)COOP_HOT.reach;
#elif COOP_DTH4 < 16
    else if (sFour && sNs.nm >= 2 && id != PROFILE_PLAYER) /* 3-4 players: drawn nearer (COOP_DTH4/16 of retail's reach) */
        thresh = thresh * COOP_DTH4 >> 4;
#endif
    /* the camera's view (drawing only); the other player is drawn in any room
       (retail hides whatever stands in a room not shown: one room, ours) */
#if COOP_OPT_AREA_SNAP
    /* (the frame's start flags, Coop_HotFrame: no call to main RAM per actor) */
#define Coop_AreaShown(i)                                                                                    \
    ((u32)(i) < 8u && COOP_HOT.hotF == COOP_HOT.F && !COOP_AB_OFF(32768) ? (COOP_HOT.areas >> (i)) & 1    \
                                                                           : is_area_showing(i))
#else
#define Coop_AreaShown(i) is_area_showing(i)
#endif
    if (a->m_area_id >= 0 && !Coop_AreaShown(a->m_area_id) && !(own && Coop_WithOther(a))) {
        cam = 56;
        a->m_cam_space_pos.x = a->m_cam_space_pos.y = a->m_cam_space_pos.z = S32_MAX;
    } else {
        FxVec3 cs;
        if (a->m_clip_radius != 0) {
            Coop_CamSp(a, &g_view_mtx, &cs); /* (MTX_MultVec43 of the 1/8 position, into cs and m_cam_space_pos) */
        } else {
            cs = a->m_cam_space_pos;
        }
        if (a->m_flags & (ACTOR_MFLAG_CLIP_BEHAVIOR | ACTOR_MFLAG_CLIP_RENDER | ACTOR_MFLAG_NO_FORCE_THINK)) {
            int r = Coop_ClipC(&g_clipper, &cs, a->m_clip_radius, &a->m_clip_result);
            if (r > thresh)
                cam = 24;
            else if (r > a->m_far_distance)
                cam = 16;
            if (id == PROFILE_PLAYER && a != (dActor_c *)g_players[0] && Coop_OtherFar(a))
                cam = 56; /* (players take this branch: the far rule here too) */
        } else if (id == PROFILE_PLAYER && a != (dActor_c *)g_players[0]) {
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
    if (a->m_flags & (ACTOR_MFLAG_CLIP_BEHAVIOR | ACTOR_MFLAG_CLIP_RENDER | ACTOR_MFLAG_NO_FORCE_THINK)) {
        d = (id != PROFILE_PLAYER && !boss) ? Coop_ViewR(a, &me, far < lth ? far : lth) : Coop_NearD(a);
        if (d > lth)
            logic = 24;
        else if (d > far)
            logic = 16;
        if (COOP_HOT.pre)
            logic = a->m_flags & ACTOR_MFLAG_NOT_VISIBLE; /* (Coop_ViewFrame) */
    }
    a->m_flags = (a->m_flags & ~ACTOR_MFLAG_NOT_VISIBLE) | logic;
    if (logic == 24 && (a->m_flags & ACTOR_MFLAG_NO_FORCE_THINK))
        return 2;
    /* retail's other gate, which before_behavior skips under native sync (as
       in VS): off screen with the profile's 0x01, no update. From the
       players' view above it is the same on every console. */
    if ((a->m_flags & 9) == 9)
        return 2;
#if COOP_OPT_RNG_LATE
    if (rk)
        Coop_NsRng(a);
#endif
    /* an update for the other player alone: a room not shown here, or out of
       this camera and either retail would not run it here (0x10000 / 0x01)
       or our player's view does not hold it. Its new particles go
       (drawing only, Coop_FxHide). */
    if (cam == 56 || ((cam & 8) && ((a->m_flags & (ACTOR_MFLAG_CLIP_BEHAVIOR | ACTOR_MFLAG_NO_FORCE_THINK)) || me > lth)))
        Coop_FxHide(a, boss);
    if (own && Coop_NsOwnEnd(a, boss) == 2) /* the bosses' view, the door */
        return 2;
    /* before_behavior's tail (retail's gate under native sync: the pause runs
       on, the exit screens stop it), here: 3 = run */
    if (((g_level_clear_screen_active | g_vs_exit_screen_active) & U8_MAX) != 0)
        return 2;
    a->m_prev_pos = a->m_pos;
    return 3;
}
#pragma section ITCM end
/* ---- the key rabbit and its key in a session (issues #3, #4, log 254) ----
   Retail binds both to closest_player(), right with one player only: the
   rabbit a Yoshi swallows talks to (and freezes, m_state_flags 0x800) its
   nearest player, not the eater (d_a_mip.cpp Behavior, m_talking_player); its
   key flies to the nearest player 10 frames after the spit (state_loose) and
   unfreezes only that one (finish_conversation). With another player closer,
   that one took the key and the catcher stayed frozen for good (#3); and a
   rabbit swallowed again after its key was taken froze its eater while the
   second key flew to the first player (#4). Here, the same on every console
   (lockstep state only): the eater talks, the key goes to the rabbit's
   talker (the catcher), and a catcher still frozen once the rabbit is free
   and no key of it is left is let go. (out of ITCM) */
#include "game/actors/npc/mips.h"
#include "game/actors/item/rabbit_key.h"
extern RabbitKeyState s_mip_key_loose_state; /* the key loose (state_loose) */
extern "C" char s_released_state[]; /* the rabbit released (its MipStatePair) */
static daPly_c *sMipCatcher;
static u32 sMipUid;
static int Coop_MipIsPlayer(daPly_c *p) {
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS; i++)
        if (p != 0 && g_players[i] == p)
            return 1;
    return 0;
}
/* ---- each player's water height (issue #22) ----
   g_water_height is the water surface a player's probe found last (the probe
   from 300 above it: deeper, it finds none and keeps the old one), and what
   st_swim and the other water states compare the player to. Alone, the
   player's own. Here every player's probe wrote it and every player read
   it: in Jolly Roger Bay the cave's water (its own surface at -2947) found
   by one player put every player swimming in the bay above -2847 "out of
   the water" (is_water_below_surface: st_fall), and a player deep under the
   surface never finds the sea again (its probe ends below it): it walked on
   the sea floor for good. And on the first frame on one console only: the
   players update in another order on each console (ours first), a COOP 20.
   Here each player (by slot) has its own, put in place for its update
   (Coop_NsCull: before_behavior; Coop_AfterBehavior: taken back, always
   called); a value written by anything else (the water level of Wet-Dry
   World, a star in the water, a level's load) goes to every player, as it
   went to the only one. Between the players' updates the level's objects
   read the session's lowest aid player's (the same on every console); the
   camera (its water line) reads our player's. */
static s32 sWhPly[COOP_MAX_PLAYERS]; /* each slot's */
static s32 sWhWorld;                 /* the value left between the players' updates */
static u8 sWhOk, sWhSave;
static void *sWhCur;                 /* the actor whose update has its value in place */
extern int g_water_height;
static int Coop_WhLowSlot(void) { /* the slot of the session's lowest aid (0: ours, or no session) */
    int k, best = Coop_GetLocalAid(), bs = 0;
    if (!Coop_NativeRunning())
        return 0;
    for (k = 0; k < sNs.nm; k++)
        if (sNs.m[k].aid < best && sNs.m[k].slot < COOP_MAX_PLAYERS && g_players[sNs.m[k].slot] != 0)
            best = sNs.m[k].aid, bs = sNs.m[k].slot;
    return bs;
}
extern "C" void Coop_WhOut(void) {
    if (sWhSave)
        sWhPly[((daPly_c *)sWhCur)->m_player_no & 3] = g_water_height;
    if (sWhSave && (((daPly_c *)sWhCur)->m_player_no & 3) == Coop_WhLowSlot())
        sWhWorld = g_water_height;
    g_water_height = sWhWorld;
    sWhCur = 0;
}
extern "C" void Coop_WhIn(dActor_c *a) {
    int k;
    if (sWhCur != 0)
        Coop_WhOut(); /* (an update with no end call: never, but kept whole) */
    if (!sWhOk || g_water_height != sWhWorld) { /* written by another: everyone's, as alone */
        for (k = 0; k < COOP_MAX_PLAYERS; k++)
            sWhPly[k] = g_water_height;
        sWhWorld = g_water_height;
        sWhOk = 1;
    }
    sWhSave = a->actor_id_value == PROFILE_PLAYER;
    g_water_height = sWhPly[sWhSave ? ((daPly_c *)a)->m_player_no & 3 : 0];
    sWhCur = a;
}

/* ---- a player left in a Yoshi's mouth (issue #7, log 256) ----
   st_in_yoshi_mouth step 0 waits for its eater's swallow (hide_in_yoshi_mouth at
   st_yoshi_power frame 0xa) with no timeout; step 1 already spits it out when
   the eater's mouth holds something else. In a session each console decides
   a lick on its own: a Yoshi copy licking our player here while its owner
   missed is set back by the owner's truth (its st_yoshi_power cleanup empties
   the mouth, no spit), and the player stayed in the mouth for good: frozen,
   no collision, only the level's exit worked. Here (steps 0 and 1): an eater
   whose mouth does not hold it spits it out, as step 1 does. */
extern daPly_c::MachineState st_in_yoshi_mouth; /* st_in_yoshi_mouth */
static void Coop_MouthFree(daPly_c *p) {
    daPly_c *e;
    if ((u32)p->m_state != (u32)&st_in_yoshi_mouth || p->m_state_step > 1)
        return;
    e = p->m_eating_player;
    if (e != 0 && e->m_obj_in_mouth == (dActor_c *)p)
        return;
    Coop_Log(256, sNs.F, p->m_player_no, e != 0 ? 1 : 0);
    p->m_flags &= ~ACTOR_FLAG_IN_MOUTH;
    if (e != 0 && p->be_spit_out())
        return;
    p->m_eating_player = 0;
    p->change_state(st_walk); /* (st_walk: its cleanup gives the collision back) */
}
static void Coop_MipPre(dActor_c *a) {
    if (a->actor_id_value == PROFILE_PLAYER) {
        Coop_MouthFree((daPly_c *)a);
        return;
    }
    if (a->actor_id_value == 187) { /* MIP: out when the records say, not this console's talk */
        daMip_c *m = (daMip_c *)a;
        sNs.keyKeep = g_save_block.file.event_flags;
        COOP_HOT.keySet = 1;
        g_save_block.file.event_flags = (g_save_block.file.event_flags & ~FILE_EVENT_LAKITU_TALK_DONE) | (sNs.keyOn ? 0x20000u : 0);
        if ((a->m_flags & MFLAG_YOSHI_MOUTH_B) && m->m_talk_state == 0 && Coop_MipIsPlayer(a->m_eating_player) &&
            m->m_talking_player != a->m_eating_player) {
            m->m_talking_player = a->m_eating_player; /* in a Yoshi's mouth: the eater talks */
            Coop_Log(254, sNs.F, 1, (int)(a->unique_id & 0xffffff));
        }
        if (m->m_talking_player != 0) {
            sMipCatcher = m->m_talking_player;
            sMipUid = a->unique_id;
        } else if (sMipCatcher != 0 && sMipUid == a->unique_id && (u32)m->m_state == (u32)s_released_state &&
                   !(a->m_flags & MFLAG_YOSHI_MOUTH_B)) {
            dActor_c *k = 0;
            while ((k = dActor_c::find_with_actor_id(229, k)) != 0)
                if (((daObj_Mip_Key_c *)k)->m_mip_unique_id == (s32)sMipUid)
                    break;
            if (k == 0) { /* free, no key of it left: its catcher's freeze ends (finish_conversation's) */
                if (Coop_MipIsPlayer(sMipCatcher) && (sMipCatcher->m_state_flags & PLAYER_SF_HELD_BY_MESSAGE) &&
                    sMipCatcher->get_talk_state() == -1) {
                    sMipCatcher->m_state_flags &= ~PLAYER_SF_HELD_BY_MESSAGE;
                    Coop_Log(254, sNs.F, 3, (int)(a->unique_id & 0xffffff));
                }
                sMipCatcher = 0;
            }
        }
        return;
    }
    { /* OBJ_MIP_KEY loose: to the rabbit's catcher (state_loose reads closest_player) */
        daObj_Mip_Key_c *k = (daObj_Mip_Key_c *)a;
        if (k->m_state == &s_mip_key_loose_state && sMipCatcher != 0 && k->m_mip_unique_id == (s32)sMipUid &&
            Coop_MipIsPlayer(sMipCatcher)) {
            g_closest_player_cache = sMipCatcher;
            if (k->m_state_timer == 1)
                Coop_Log(254, sNs.F, 2, (int)(a->unique_id & 0xffffff));
        }
    }
}
/* Coop_NsCull's cases for its own actor IDs (sNsOwn), in its order. */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static void Coop_NsPre(dActor_c *a) {
    if (a->actor_id_value == PROFILE_OBJ_MARIO_CAP) /* OBJ_MARIO_CAP: who may take it (Coop_CapGate) */
        Coop_CapGate(a);
    if (a->actor_id_value == PROFILE_BATAN || a->actor_id_value == PROFILE_BATANKING) /* BATAN, BATANKING */
        Coop_WhompPlayers(a);
    if (a->actor_id_value == PROFILE_WANWAN && (g_players[1] != 0 || sFour)) /* WANWAN: frees the one it locked */
        Coop_ChompPin(a);
    if (a->actor_id_value == PROFILE_CANNON) /* CANNON: solid while taken, stowed after a shot (coop_cannon.cpp) */
        Coop_CnnPre(a);
    if (a->actor_id_value == PROFILE_C_JUGEM) /* C_JUGEM: the castle grounds' Lakitu, ours only (issue #11) */
        Coop_JugemPre(a);
#if COOP_FIX_FLOWER
    if (a->actor_id_value == PROFILE_POWER_UP_ITEM) /* POWER_UP_ITEM: the mirror room's, Luigi's only (issue #24) */
        Coop_FlowerGate(a);
#endif
#if COOP_DEBUG_LEVEL >= 0
    if (a == (dActor_c *)g_players[0]) /* DEBUG: to Whomp's Fortress (coop_cannon.cpp) */
        Coop_CnnDebugWarp();
#endif
}
#pragma section ITCM end
/* 1: no update */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int Coop_NsOwnRun(dActor_c *a) {
    daPly_c *q1 = g_players[1];
    if (q1 == 0)
        q1 = g_players[2] != 0 ? g_players[2] : g_players[3]; /* (any other player: the talks find which) */
    if (a->actor_id_value == 187 || a->actor_id_value == 229 || a->actor_id_value == PROFILE_PLAYER) /* MIP (the key rabbit), OBJ_MIP_KEY, players (Coop_MipPre) */
        Coop_MipPre(a);
    if (a->actor_id_value == PROFILE_STAR && Coop_StarOther((daStar_c *)a)) /* ACTOR_STAR */
        return 1;
    if (a == (dActor_c *)(void *)g_players[0])
        Coop_LockPly(); /* a lock here: ours reads the neutral record, as on the other console */
    /* A player whose console is in its pause menu stands still, on every
       console at the same frame (the flag rides in the lockstep input);
       the world and the other player go on (before_behavior ignores the
       pause under native sync). */
    if (a->actor_id_value == PROFILE_PLAYER && ((daPly_c *)a)->m_player_no < COOP_MAX_PLAYERS && sNs.slotPaused[((daPly_c *)a)->m_player_no]) {
        daPly_c *pl = (daPly_c *)a;
        pl->md_cc_ac_pos_c.clear();     /* untouchable while paused, and no hit kept for later */
        pl->m_attack_clsn.clear();
        pl->update_player_matrices();   /* its model and shadow still placed for the drawing */
        return 1;
    }
    /* the other's message: its outcome on its console (Coop_OtherTalk acts
       on the other player, the closet and MIP's key only) */
    if (q1 != 0 && (Coop_OtherSlot(a) || a->actor_id_value == 182 || a->actor_id_value == 229) && Coop_OtherTalk(a))
        return 1;
    if (q1 != 0 && (a->actor_id_value == 188 || a->actor_id_value == 259))
        Coop_OtherAnswer(a); /* a race NPC reads the other's answer */
    if (a->actor_id_value >= 181 && a->actor_id_value <= 189 && Coop_TkNpc(a))
        Coop_TkLater(); /* an NPC's talk with the other player (coop_talk.cpp): undone after its update */
    return 0;
}
#pragma section ITCM end
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int Coop_NsOwnEnd(dActor_c *a, int boss) {
    if (boss)
        Coop_BossView(a);
    if (a->actor_id_value == 353) /* DOOR: whichever player reaches it (Coop_DoorStep) */
        return Coop_DoorStep(a);
    if (a->actor_id_value == 354) /* STAR_GATE: the same (coop_door.cpp) */
        return Coop_GateStep(a);
    return 1;
}
#pragma section ITCM end
/* players and bosses: the logic's distance from the nearest player (with
   COOP_OPT_NEARD_SQ out of ITCM: a few calls a frame, one root each) */
#include "msl/msl_core.h"
#if !COOP_OPT_NEARD_SQ
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
#endif
static s32 Coop_NearD(dActor_c *a) {
    s32 d = S32_MAX;
    int i;
#if COOP_OPT_NEARD_SQ
    /* vec3_dist is cstd::sqrt of the square (the same s32 differences, the
       same 64-bit sum: Coop_Sq), a rounding root that never goes down as the
       square goes up: the least root is the least square's. One root. */
    if (!COOP_AB_OFF(8192)) {
        u64 best = ~0ull; /* (no square reaches it: each is under 2^60) */
        for (i = 0; i < COOP_MAX_PLAYERS; i++) {
            daPly_c *p = Coop_SesPly(i);
            if (p != 0) {
                s32 dx = a->m_pos.x - p->m_pos.x, dy = a->m_pos.y - p->m_pos.y, dz = a->m_pos.z - p->m_pos.z;
                u64 q = (u64)((s64)dx * dx + (s64)dy * dy + (s64)dz * dz);
                if (q < best)
                    best = q;
            }
        }
        return best != ~0ull ? CoreLib::sqrt(best) >> 3 : d;
    }
#endif
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = Coop_SesPly(i);
        if (p != 0) {
            s32 e = vec3_dist(&a->m_pos, &p->m_pos) >> 3;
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
    daPly_c *me = g_players[0];
    s32 lim = (CamBits(a) & 4) ? COOP_FAR_OFF : COOP_FAR_ON;
    if (me != 0 && !g_in_cannon_view && vec3_dist(&a->m_pos, &me->m_pos) > (lim << 12)) {
#if COOP_PERF
        if (!(CamBits(a) & 4))
            Coop_Log(78, sNs.F, 1, vec3_dist(&a->m_pos, &me->m_pos) >> 12);
#endif
        return 1;
    }
#if COOP_PERF
    if (CamBits(a) & 4)
        Coop_Log(78, sNs.F, 0, me != 0 ? vec3_dist(&a->m_pos, &me->m_pos) >> 12 : -1);
#endif
    return 0;
}
static u32 Coop_OtherCam(dActor_c *a) {
    FxVec3 sp, vp;
    if (Coop_OtherFar(a))
        return 56;
    /* retail never clips a player (it is the camera's), this one may well
       be out of view (drawing only) */
    sp.x = a->m_pos.x >> 3;
    sp.y = (a->m_pos.y + FX32_CONST(96)) >> 3;
    sp.z = a->m_pos.z >> 3;
    MTX_MultVec43(&sp, &g_view_mtx, &vp);
    if (g_clipper.clip_sphere(vp, 0x40000, 0) == S32_MAX)
        return 24;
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
    sNs.rng_a = g_actor_rng;
    sNs.rngB = g_minigame_rng;
    /* the other Yoshi's Behavior wrote its own egg there too (after ours on the host) */
    g_carried_yoshi_egg_params = Coop_EggOf(g_players[0]);
    {
        int k;
        COOP_HOT.farAny = 0;
        COOP_HOT.farN = 0;
        for (k = 1; k < COOP_MAX_PLAYERS; k++) {
            daPly_c *q = g_players[k];
            if (q != 0 && (CamBits((dActor_c *)q) & 4)) {
                dActor_c **f = &COOP_HOT.farP[3 * COOP_HOT.farN++];
                COOP_HOT.farAny = 1;
                f[0] = (dActor_c *)(void *)q;
                f[1] = (dActor_c *)(void *)q->m_riding_shell;
                f[2] = q->m_held_obj;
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
#include "game/actors/item/yoshi_egg.h"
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
    u32 id = a->actor_id_value;
    for (k = COOP_HOT.farN; k > 0; k--, f += 3)
        if (a == f[0] || a == f[1] ||
            (id == 9 ? ((daYegg_c *)a)->m_player == (daPly_c *)(void *)f[0] : a == f[2] && (id == PROFILE_BOMBHEI || id == PROFILE_PENGUIN_BABY))) {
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
    if (a->actor_id_value == 9) /* a Yoshi egg: the red Yoshi's are red */
        Coop_EggColour(a);
    if (!Coop_NativeRunning())
        return a->m_flags;
    if (COOP_HOT.rngF != COOP_HOT.F) /* (sNs.rngF != sNs.F, from the DTCM) */
        Coop_FirstDraw();
    /* a few move themselves (or their collision) in Render: drawn on every
       console alike, whatever this camera sees (King Bob-omb and Chuckya
       carrying, a sign held; the Hazy basket, an ice block shot, the key;
       the Fly Guy, whose fireball leaves from its mouth's bone, set in Render;
       Dorrie, whose back and head (platforms, cap) are her bones') */
    switch (a->actor_id_value) {
    case 189: case 190: case 184:
        if (!(a->m_flags & ACTOR_FLAG_CARRIED))
            break;
    case 103: case 93: case 229: case 236: case 168:
        return 0;
    }
    /* what the far other player holds, carries or rides goes with it
       (farAny: some other player is far, Coop_FarHeld's own first test).
       before_render reads 0x20, and 0x08 with the profile's 0x02: only
       CamBits 3 (0x18) needs m_flags, the rest is the bits alone. */
    if (COOP_HOT.farAny && Coop_FarHeldC(a))
        return 56u;
    {
        u32 cb = CamBits(a);
        if ((cb & 5) != 1)
            return cb << 3;
        return (a->m_flags & ~ACTOR_MFLAG_NOT_VISIBLE) | (cb << 3);
    }
}
#pragma section ITCM end

/* The other player as a puppet (daPly_c::behavior, any slot but 0): it shows
   its owner's state as sent every frame, position, angle, animation and its
   frame, and never runs its own logic, so a sign it reads, a dialog or a
   pause stay on its owner's console. Under native sync the world still runs
   in lockstep around it. Returns 1 when the update was handled. */
extern "C" unsigned char g_game_mode;
void Coop_PlyApplyFx(daPly_c *p);
int Coop_PuppetBehavior(daPly_c *p) {
    s16 ry;
    u16 aid, afr;
    s8 localArea;
    dExtAnm2Model_c *body;
    CoopNsMem *pm = Coop_NsMemOf(p->m_player_no); /* its console in the session (0: none) */
    if (!Coop_IsActive() || g_game_mode == 1 || (Coop_NativeRunning() && sNs.F > COOP_LS_MEET && pm != 0 && pm->stDiff < 2))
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
        FxVec3 off;
        if (t->f != (s16)run)
            t = &pm->rx;
        Coop_HeadHeld(p, t->st, t->anim, t->afr, (s16)((s16)run - t->f));
        if (Coop_NsTalkSt(t->st) && pm->rxv[t->f & 15].f == t->f && (pm->rxv[t->f & 15].tm & 0x4000)) {
            /* its look up (or down) at the one it talks to, as its owner has it */
            p->m_head_rot[0] = (s16)((s8)(u8)pm->rxv[t->f & 15].tm << 8);
            p->m_head_rot[1] = p->m_head_rot[2] = 0;
            p->m_head_rot_mode = 3;
        }
        if (pm->rxv[t->f & 15].f == t->f)
            Coop_NsOnce(p, pm->rxv[t->f & 15].tm); /* (what its state's code will find on its way back) */
        /* (no Coop_PlyApplyFx: a session sends no CoopFx, the one here is from
           before it: its cap, power-ups, eggs, cylinders) Its body still meets
           the world as its owner's does there (a Goomba into a sleeper),
           where Behavior puts it (below a ledge, above a pole's top), and no
           hit kept for its state's code when it runs again */
        off.x = off.y = off.z = 0;
        if (t->st == (u32)&st_ledge_hang)
            off.y = p->m_is_mega ? -FX32_CONST(300) : -FX32_CONST(100);
        else if (t->st == (u32)&st_headstand)
            off.y = FX32_CONST(100);
        p->md_cc_ac_pos_c.set_pos_relative_to_actor(off);
        p->md_cc_ac_pos_c.clear();
        p->m_attack_clsn.clear();
        if (p->m_is_body_clsn_enabled)
            p->md_cc_ac_pos_c.refresh_frame();
        p->prepare_draw(); /* its model, shadow, and what it carries in its hands */
        return 1;
    }
    if (Coop_Native()) { /* no session: no puppet either, the other is not here */
        p->m_pos.y = -0x20000000;
        p->m_flags |= ACTOR_MFLAG_NOT_VISIBLE;
        p->md_cc_ac_pos_c.clear();
        Coop_EggsDrop(p); /* nor its eggs (its owner keeps them: they come back at the next meeting) */
        return 1;
    }
    if (p->m_opacity == 0)
        p->m_opacity = 31; /* spawned by the session, never faded in */
    localArea = g_players[0] ? g_players[0]->m_area_id : p->m_area_id;
    if (Coop_NativeRunning() && pm != 0 && Coop_Uf(pm->rx.f) >= 0) {   /* the lockstep's own copy, by frame */
        p->m_pos.x = pm->rx.x; p->m_pos.y = pm->rx.y; p->m_pos.z = pm->rx.z;
        ry = pm->rx.ry; aid = pm->rx.anim; afr = pm->rx.afr;
    } else if (!Coop_ReadPuppetState(p->m_player_no, (u8)g_current_sublevel, localArea, &p->m_pos.x, &ry, &aid, &afr)) {
        p->m_pos.y = -0x20000000;
        return 1;
    }
    p->m_angle.y = ry;
    p->m_prev_angle.y = ry;
    /* No area: an actor whose area is hidden skips its update, so a puppet
       tagged with the room it was in froze there after a door. */
    p->m_area_id = -1;
    p->m_flags &= ~ACTOR_MFLAG_NOT_VISIBLE;
    if ((u32)(aid << 2) != p->m_char_file_base && aid < 256)
        p->set_anim(aid, 0, FX32_ONE, 0);
    body = p->m_models.m_body_models[p->get_body_model_id(p->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    body->curr_frame = (fx32)((u32)afr << 8);
    Coop_PlyApplyFx(p);
    p->prepare_draw();
    return 1;
}

/* Talking (st_talk) under native sync. The message box is this console's
   own: it opens only for its own player, and the camera follows only it.
   When the box closes the talker goes on, but at the same frame everywhere:
   each console counts its closed boxes into its lockstep input, and a
   talker waits for its own slot's count to change. */
int Coop_TalkLocal(daPly_c *p) {
    return !Coop_NativeRunning() || p->m_player_no == 0;
}
extern "C" u8 Coop_TkBase(daPly_c *p, u8 now); /* (a talk begun late here: its owner's count, coop_talk.cpp) */
void Coop_TalkOpened(daPly_c *p) {
    if (p->m_player_no < COOP_MAX_PLAYERS)
        sNs.talkBase[p->m_player_no] = Coop_TkBase(p, sNs.msgNow[p->m_player_no]);
}
/* coop_talk.cpp: a scene step its talker's console ended (the Buddy's camera
   pans) goes out as a closed box, and each console reads a slot's count */
extern "C" void Coop_TkBump(void) { sNs.msgSeq++; }
extern "C" int Coop_TkMsgNow(int slot) { return sNs.msgNow[slot & (COOP_MAX_PLAYERS - 1)]; }
extern "C" void Coop_TkSetBase(int slot, u8 b) { sNs.talkBase[slot & (COOP_MAX_PLAYERS - 1)] = b; }
int Coop_TalkWaiting(daPly_c *p) {
    if (!Coop_NativeRunning() || p->m_player_no >= COOP_MAX_PLAYERS)
        return g_msg_box_open != 0;
    return sNs.msgNow[p->m_player_no] == sNs.talkBase[p->m_player_no];
}
/* Whose buttons start a talk: under native sync the talker's own record
   (a sign runs its update outside the players', with slot 0 = this console). */
int Coop_InputSlot(daPly_c *p, int active) {
    return Coop_NativeRunning() ? p->m_player_no : active;
}

/* The owl: its message and the camera's carry follow only its own player;
   a camera's transition never times a player in a session. */
#include "game/camera/camera.h"
extern dCamera_c *g_camera;
#include "menu/message/message_screen.h"
int Coop_CamWait(void) {
    return !Coop_NativeRunning() && (g_camera->m_flags & CAMERA_FLAG_TALK_RESTORE) != 0;
}
/* The ground pound's camera shake (st_ground_pound_main): retail shakes only
   when the pound lands within `strength` of the camera. In a session the
   other player's pound also shakes ours, as strongly as our own pound would
   (measured from our player, which our camera follows). Render-only. */
void Coop_PoundShake(dCamera_c *cam, const FxVec3 *point, int strength) {
    cam->shake_from_point(point, strength);
    if (Coop_NativeRunning() && g_players[0] != 0 && point != &g_players[0]->m_pos &&
        Coop_OtherSlot((const u8 *)point - ((const u8 *)&g_players[0]->m_pos - (const u8 *)g_players[0])))
        cam->shake_from_point(&g_players[0]->m_pos, strength);
}
void Coop_OwlMsg(daPly_c *p) {
    Coop_TalkOpened(p);
    if (!Coop_TalkLocal(p))
        return;
    DialogMessage::open_message(163);
    g_camera->set_look_target_state(p->m_player_no, 0);
}
void Coop_OwlCarry(daPly_c *p) {
    if (Coop_TalkLocal(p))
        g_camera->set_carried_state(p->m_player_no);
}

#include "menu/core/menu_work.h"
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
extern "C++" fBase_c *g_current_scene;
static u32 sTitleUid;
static u8 sTitleClear;
static void Coop_JoinForget(void); /* (below, by sJoinScene) */
extern "C" u8 gCoopStopped;
u8 gCoopStopped; /* Coop_StopX ran (practice alone, a lost link, the lobby left): the next title clears */
static void Coop_TitleQuit(int result) {
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
    if (g_current_scene != 0 && g_current_scene->unique_id != sTitleUid) { /* a new title */
        sTitleUid = g_current_scene->unique_id;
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
    if (g_menu_work->pending_choice == 6) { /* VS -> the save selector, co-op host */
        g_menu_work->pending_choice = 9;
        Coop_SetSaveSelectGreen(1);
    }
    return result;
}

/* A view direction both consoles share, for logic that aims at "the camera"
   (a cap or feather popping out of a block): the camera yaw of the player
   nearest to `pos`, as its lockstep record carries it. */
extern "C" short get_angle_to_camera(int i);
static short Coop_ViewYawAt(const FxVec3 *pos) {
    int i, best = 0;
    s32 bd = S32_MAX;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = Coop_SesPly(i);
        s32 dx, dz, d;
        if (p == 0)
            continue;
        dx = (p->m_pos.x - pos->x) >> 12;
        dz = (p->m_pos.z - pos->z) >> 12;
        d = dx * dx + dz * dz;
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return get_angle_to_camera(best);
}

/* dActor_c::spawn's hooks. The '?' block (ov102, fixed size) aims what pops
   out of it with the local camera: a feather gets rot.y = camera + 0x4000
   (fixed here before it spawns), a cap (param 0x12) gets heading = random +
   camera + 0x8000 written after the spawn (fixed at its first update,
   Coop_NsCull, by the difference). */
static s16 sCapCam;
static void Coop_EggHook(dActor_c *o); /* the red Yoshi's red shards (below) */
static void Coop_SilverTag(dActor_c *o); /* a carried silver star's carrier (below) */
struct SpawnArg { /* d_actor.cpp: the spawn position, its rotation, area and death id */
    void stage_next_spawn(const Vector316 *rot, s8 areaID, s16 death_table_id);
};
extern fBase_c *g_current_scene;
extern "C" dActor_c *Coop_Spawn(u32 actor_id_value, u32 spawn_param, const FxVec3 *pos,
                                const Vector316 *rot, s8 areaID, s16 death_table_id) {
    int cap = 0;
    dActor_c *o;
    if (Coop_NativeRunning() && g_camera != 0) {
        if (actor_id_value == PROFILE_FEATHER && rot != 0 && (u16)rot->y == (u16)(g_camera->m_angle_y + DEG(90)))
            ((Vector316 *)rot)->y = (s16)(Coop_ViewYawAt(pos) + DEG(90));
        cap = actor_id_value == PROFILE_OBJ_MARIO_CAP && (spawn_param & U8_MAX) == 18;
    }
    ((SpawnArg *)(void *)pos)->stage_next_spawn(rot, areaID, death_table_id);
    o = (dActor_c *)dBase_c::spawn(actor_id_value, g_current_scene, spawn_param, 2);
#if COOP_DEBUG
    if (o == 0) /* lab: a spawn that failed */
        Coop_Log(244, sNs.F, (int)actor_id_value | (o != 0) << 16, pos->x >> 12);
#endif
    if (cap && o != 0) {
        sCapFix = o;
        sCapCam = g_camera->m_angle_y;
    }
    if (o != 0 && actor_id_value == 9) /* a Yoshi egg */
        Coop_EggHook(o);
    if (o != 0 && actor_id_value == PROFILE_SILVER_STAR && death_table_id < 0 && Coop_Native())
        Coop_SilverTag(o); /* a silver star with no death id of its own */
    return o;
}
static void Coop_CapFix(dActor_c *a) {
    if (a != sCapFix)
        return;
    sCapFix = 0;
    if (a->actor_id_value == PROFILE_OBJ_MARIO_CAP)
        a->m_prev_angle.y = (s16)(a->m_prev_angle.y - sCapCam + Coop_ViewYawAt(&a->m_pos));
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
#include "game/scene/scene_base.h"
extern s8 g_next_sublevel, g_return_sublevel, g_checkpoint_sublevel;
extern u8 g_next_star_id, g_current_star_id;
extern s32 s_event_flags;
extern u32 s_actor_death_table[3][16];
s8 get_level_part(s32 level);
dActor_c *Coop_FindObj(int id);
static u32 *Coop_GoneRow(void) { /* this level's death table row */
    int part = g_current_sublevel >= 0 ? get_level_part(g_current_sublevel) : 0;
    return s_actor_death_table[part >= 0 && part < 3 ? part : 0];
}
int Coop_CurStar(void) { return g_current_star_id; }
extern const signed char g_sublevel_level_table[];
static int Coop_IsCourse(int s) { /* a main course: its objects depend on the star */
    return s >= 0 && s < 52 && g_sublevel_level_table[s] >= 0 && g_sublevel_level_table[s] < 15;
}
static int Coop_InCourse(void) { return Coop_IsCourse(g_current_sublevel); }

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
    if (g_players[0] == 0 || g_next_sublevel >= 0 || g_current_sublevel < 0)
        return COOP_NO_LEVEL; /* not playing a level (menus, star select, leaving) */
    return (u8)g_current_sublevel;
}
/* the other's newest control part says it is out of the session's level
   (0xff as soon as its level change is queued; the hold loop's test) */
static int Coop_PeerLeft(void) {
    return Coop_Bl1()->pCtl && Coop_Bl1()->pLevel != sNs.epoch;
}
/* ---- Health, owner-authoritative ----
   g_player_health is by m_player_no: [0] ours, [1] our run of the other. Each
   console's own is the truth for its copy over there: it rides in blob byte
   74 as 1 + health / 16 (0: none yet; health moves by 0x80/0x100), once it
   has held still 20 frames (the regen at the water's surface would renew
   the blob as fast as it can travel). */
#define COOP_HP_HOLD 150 /* frames both must hold still, differing, before the copy takes its owner's */
static struct {
    s16 seen; s32 seenAt; u8 out; /* ours: last value, since when, as sent */
} sHp; /* (each copy's: its CoopBlPeer, hpCur..) */
static u8 Coop_HpOut(void) {
    s16 h = g_player_health[0];
    if (h != sHp.seen) {
        sHp.seen = h;
        sHp.seenAt = g_global_timer;
    } else if (sHp.out == 0 || g_global_timer - sHp.seenAt >= 20) {
        sHp.out = (u8)(1 + ((u16)h >> 4)); /* 0..0x880: 1..0x89 */
    }
    return sHp.out;
}
static s16 Coop_HpIn(u8 v) { return (s16)((s32)(v - 1) << 4); }
/* The meeting (Coop_NsSpawn, frame COOP_LS_MEET): the copy starts at its
   owner's, else full; never dead (a dying owner's console plays its own death). */
static void Coop_HpSpawn(int slot) { /* (the blob: Coop_Bl1's) */
    s16 h = 2176;
    CoopBlPeer *pb = Coop_Bl1();
    if (g_players[slot] == 0)
        return;
    if (Coop_BlobReady() && pb->have[74] != 0)
        h = Coop_HpIn(pb->have[74]);
    if (h <= 0)
        h = 256;
    Coop_Log(70, sNs.F, g_player_health[slot], h);
    g_player_health[slot] = h;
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
    if (g_players[slot] == 0 || F <= COOP_LS_MEET || !Coop_BlobReady() || pb->have[74] == 0)
        return;
    cur = g_player_health[slot];
    want = Coop_HpIn(pb->have[74]);
    if (cur != pb->hpCur || want != pb->hpWant) {
        pb->hpCur = cur;
        pb->hpWant = want;
        pb->hpAt = F;
        return;
    }
    if (cur == want || want <= 0 || F - pb->hpAt < COOP_HP_HOLD)
        return;
    g_player_health[slot] = want;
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
#include "game/actors/object/stump.h"
#include "game/actors/object/chain_chomp_fence.h"
#include "game/actors/enemy/chain_chomp.h"
#include "game/actors/object/sign_post.h"
#define COOP_OBJ_AT 75
#define COOP_OBJ_N 9
static struct {
    u16 mine[COOP_OBJ_N]; /* ours, scanned every 8 frames */
    u16 prev[COOP_OBJ_N]; /* the other's, at the last tick */
    u8 scanT, t, full;
} sObj;
/* The chomp's own post: the one PILE it spawns (no death id), m_busy set. */
static daObjPile_c *Coop_ChompStump(void) {
    dActor_c *a;
    for (a = dActor_c::find_with_actor_id(PROFILE_PILE, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_PILE, a))
        if (((daObjPile_c *)a)->m_busy && !a->should_be_killed)
            return (daObjPile_c *)a;
    return 0;
}
static int Coop_PilePounds(const daObjPile_c *p) {
    return p == 0 || p->m_steps_left >= 3 ? 0 : 3 - p->m_steps_left;
}
/* Sink a post to `pounds` (1..3) as Sink does, without its coins (given
   over there) or its KINOKO_TAG notice (the tags are in the death table). */
static void Coop_PileSink(daObjPile_c *p, int pounds) {
    int left = pounds >= 3 ? 0 : 3 - pounds;
    if (p == 0 || left >= p->m_steps_left)
        return;
    p->m_pos.y -= (p->m_steps_left - left) * FX32_CONST(60);
    p->m_steps_left = (u8)left;
    p->update_model_pos_and_rot_y();
    p->update_clsn_pos_and_rot();
    if (left == 0)
        p->track_in_death_table(); /* no coins from it here either */
}
/* A signpost's pounds, 1..2, while it stands where it was (not hidden,
   carried, thrown or breaking). It stands back up by itself once off screen
   with every player far (Behavior): then it is 0 again, on that console. */
static int Coop_SignPounds(const daObjTatefuda_c *s) {
    if (s->m_hidden || s->m_break_timer || (u32)s->m_state > daObjTatefuda_c::STATE_TALK || s->m_pounds_left >= 2)
        return 0;
    return 2 - s->m_pounds_left;
}
/* Sink it to `pounds` as on_ground_pounded does, without its sound. Not one
   that would stand back up at once here (off screen, every player far): that
   is also the one that just did, the other's record not caught up yet. */
static void Coop_SignSink(daObjTatefuda_c *s, int pounds) {
    int left = pounds >= 2 ? 0 : 2 - pounds;
    if (s->m_hidden || s->m_break_timer || s->m_state != daObjTatefuda_c::STATE_IDLE || left >= s->m_pounds_left)
        return;
    if ((s->m_flags & 8) && s->dist_to_c_player() > FX32_CONST(2000))
        return;
    s->m_pos.y -= (s->m_pounds_left - left) * FX32_CONST(45);
    s->m_pounds_left = (u8)left;
    s->update_model_pos_and_rot_y();
    s->update_clsn_pos_and_rot();
    s->m_respawn_delay = 30;
}
/* An object's state, 0 when it is as it spawned. */
static int Coop_ObjState(dActor_c *a) {
    switch (a->actor_id_value) {
    case 27: /* PILE: pounds, 1..3 (the chomp's own goes with its fence) */
        return ((daObjPile_c *)a)->m_busy ? 0 : Coop_PilePounds((daObjPile_c *)a);
    case 41: /* WANWAN_SHUTTER: its chomp's post pounds, 7 once the chomp broke out */
        if (((daObjWanwanShutter_c *)a)->m_disabled)
            return 7;
        return Coop_PilePounds(Coop_ChompStump());
    case 184: /* TATEFUDA: a signpost's pounds, 1..2 */
        return Coop_SignPounds((daObjTatefuda_c *)a);
    }
    return 0;
}
/* Bring an object to state v (further than its own). */
static void Coop_ObjSet(dActor_c *a, int v) {
    switch (a->actor_id_value) {
    case 27:
        if (!((daObjPile_c *)a)->m_busy)
            Coop_PileSink((daObjPile_c *)a, v);
        return;
    case 41: {
        daObjWanwanShutter_c *f = (daObjWanwanShutter_c *)a;
        daWanwan_c *w = (daWanwan_c *)dActor_c::find_with_actor_id(PROFILE_WANWAN, 0);
        if (w != 0 && w->should_be_killed)
            w = 0;
        if (v != 7 || (w != 0 && w->m_state == 3)) {
            /* not out over there (the last pound is capped by the caller), or
               ours breaks out now: its cutscene ends it here */
            Coop_PileSink(Coop_ChompStump(), v & 3);
            return;
        }
        if (w != 0)
            w->mark_for_destruction(); /* gone over there: no release cutscene here */
        if (!f->m_disabled) {
            f->m_disabled = 1; /* Break() without its sound, particles and dust */
            if (f->m_mesh_collider.is_enabled())
                f->m_mesh_collider.disable();
        }
        Coop_PileSink(Coop_ChompStump(), 3);
        return;
    }
    case 184:
        Coop_SignSink((daObjTatefuda_c *)a, v);
        return;
    }
}
static void Coop_ObjFill(u8 *b) {
    int i;
    if (sObj.scanT == 0) {
        u16 r[COOP_OBJ_N + 1];
        int n = 0, j;
        dActor_c *a = Coop_MyLevel() != COOP_NO_LEVEL ? dActor_c::next_after(0) : 0; /* the loop changes no level */
        for (; a != 0; a = dActor_c::next_after(a)) {
            int v;
            u16 rec;
            u32 id = a->actor_id_value; /* (first: its line holds should_be_killed too, m_death_table_id's misses) */
            if ((id != PROFILE_PILE && id != PROFILE_WANWAN_SHUTTER && id != PROFILE_TATEFUDA) || a->should_be_killed ||
                a->m_death_table_id < 0 || a->m_death_table_id >= 512)
                continue;
            v = Coop_ObjState(a);
            if (v == 0)
                continue;
            rec = (u16)(a->m_death_table_id | v << 9);
            for (j = n; j > 0 && (r[j - 1] & 0x1ff) > (rec & 0x1ff); j--)
                r[j] = r[j - 1];
            r[j] = rec;
            if (n < COOP_OBJ_N)
                n++;
            else if (!sObj.full) {
                sObj.full = 1;
                Coop_Log(65, r[COOP_OBJ_N] & 0x1ff, r[COOP_OBJ_N] >> 9, a->actor_id_value); /* full: the highest id left out */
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
static u32 sByIdU; /* fBase_c::m_root_unique_id at the walk */
static int sByIdN; /* lookups this batch */
static dActor_c *Coop_ObjById(int id) {
    dActor_c *a;
    if (++sByIdN < 4 || (u32)id >= 512)
        return Coop_FindObj(id);
    if (sByIdN == 4 || sByIdU != fBase_c::m_root_unique_id) {
        MI_CpuClear32(sById, sizeof(sById));
        sByIdU = fBase_c::m_root_unique_id;
        for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
            if ((u32)a->m_death_table_id < 512 && a->actor_id_value != PROFILE_PLAYER && !a->should_be_killed && sById[a->m_death_table_id] == 0)
                sById[a->m_death_table_id] = a; /* the first in list order, as Coop_FindObj */
    }
    a = sById[id];
    return a != 0 && a->should_be_killed ? Coop_FindObj(id) : a;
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
        if (a->actor_id_value == PROFILE_WANWAN_SHUTTER && v == 3)
            v = 2; /* the chomp's last pound starts its cutscene: that one is the player's own */
        if (Coop_ObjState(a) >= v)
            continue;
        Coop_Log(64, id, a->actor_id_value, v * 10 + Coop_ObjState(a));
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
#include "game/actors/enemy/klepto_condor.h"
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
    u32 bd = U32_MAX;
    int i, k = 0;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        u32 d;
        if ((a->actor_id_value != PROFILE_JANGO && a->actor_id_value != PROFILE_WANWAN2) || a->m_death_table_id < 0 || a->m_death_table_id >= 256)
            continue; /* JANGO, WANWAN2 */
        d = (u32)Coop_NsAbs((a->m_pos.x - o->m_pos.x) >> 12) + (u32)Coop_NsAbs((a->m_pos.y - o->m_pos.y) >> 12) +
            (u32)Coop_NsAbs((a->m_pos.z - o->m_pos.z) >> 12);
        if (d < bd) {
            bd = d;
            best = a;
        }
    }
    if (best == 0 || bd > 1500)
        return; /* none near: not a carrier's (a Yoshi egg's, say) */
    for (i = 0; i < COOP_SLV_N; i++)
        if (sSlv[i].uid == 0 || dActor_c::find_with_id(sSlv[i].uid) == 0) {
            k = i;
            break;
        }
    sSlv[k].uid = o->unique_id;
    sSlv[k].src = best->m_death_table_id;
    Coop_Log(68, best->m_death_table_id, best->actor_id_value, (int)bd);
}
static void Coop_SilverStep(void) {
    int i;
    for (i = 0; i < COOP_SLV_N; i++) {
        daStar_c *s;
        dActor_c *c;
        s32 st;
        if (sSlv[i].uid == 0)
            continue;
        s = (daStar_c *)dActor_c::find_with_id(sSlv[i].uid);
        if (s == 0 || s->actor_id_value != PROFILE_SILVER_STAR) {
            sSlv[i].uid = 0; /* gone (a new level: its ids are new too) */
            continue;
        }
        if (s->should_be_killed)
            continue;
        st = s->m_state;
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
        if (c != 0 && c->actor_id_value == PROFILE_JANGO && ((daJango_c *)c)->m_held_actor_id == (s32)s->unique_id) {
            ((daJango_c *)c)->m_held_actor_id = 0; /* no release sound, no circling */
            ((daJango_c *)c)->m_carried_item = 0; /* CARRIES_NO_STAR, as after its drop */
        }
        Coop_Log(69, sSlv[i].src, 0, st);
        s->mark_for_destruction();
        sSlv[i].uid = 0;
    }
}

static void Coop_BlobFill(u8 *b) {
    u32 *row = Coop_GoneRow();
    int i;
    Coop_SilverStep(); /* before the row goes out: a star taken here is in it */
    b[0] = (u8)Coop_MyLevel();
    b[1] = (u8)g_num_coins[0];
    b[2] = (u8)((u16)g_num_coins[0] >> 8);
    b[3] = (u8)g_num_red_coins[0];
    b[4] = (u8)g_num_stage_stars[0];
    b[5] = g_current_star_id;
    for (i = 0; i < 4; i++)
        b[6 + i] = (u8)((u32)s_event_flags >> (i * 8));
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
    return Coop_BlobOk() && Coop_Bl1()->have[0] == (u8)g_current_sublevel && g_current_sublevel >= 0;
}
/* In a course, the other plays the same star (other stars: other objects). */
static int Coop_SameStar(void) {
    return !Coop_InCourse() || Coop_Bl1()->have[5] == g_current_star_id;
}
static u32 Coop_HaveWord(int w) {
    const u8 *d = &Coop_Bl1()->have[10 + w * 4];
    return (u32)d[0] | (u32)d[1] << 8 | (u32)d[2] << 16 | (u32)d[3] << 24;
}
/* Our player still in its level entrance (st_level_enter, the fall or the
   pipe in): no copy of it could follow it there (a held copy, placed from
   its truths: what the world does with it differs between consoles, the
   rooms' culling, a boss's intro, a coin), so the session waits till it
   stands in the level. */
extern daPly_c::MachineState st_level_enter; /* st_level_enter */
static int Coop_Entering(void) {
    daPly_c *p = g_players[0];
    return p != 0 && p->is_state_entering_level();
}
/* This console could start a session now (alone in a level, free). */
static int Coop_BossOn(void);
static int Coop_BossFight(void);
static int Coop_CanMeet(void) {
    return Coop_Native() && sNs.phase == 0 && Coop_MyLevel() != COOP_NO_LEVEL && !g_game_paused && !g_msg_box_open && !sBl.cool &&
           !Coop_BossOn() && Coop_MyLevel() != sNoRoomLv && !Coop_Entering() && !Coop_BossFight();
}
#if COOP_LOG
/* (log 169 why 1) which of Coop_CanMeet's tests fail: 1 not native, 2 no
   level, 4 paused, 8 a message box, 16 cool, 32 a boss (layer 3 music),
   64 no room here, 128 entering, 256 a boss fight begun here (ours or
   another's); + phase * 1000 */
static int Coop_CanMeetWhy(void) {
    return (Coop_Native() ? 0 : 1) | (Coop_MyLevel() != COOP_NO_LEVEL ? 0 : 2) | (g_game_paused ? 4 : 0) | (g_msg_box_open ? 8 : 0) |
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
           (u32)((g_current_star_id + 1) & 15) << 24 | (u32)Coop_BossCtl() << 28;
}

/* ---- A boss arena's fight waits for the players on their way (issue #12) ----
   In the six boss arenas (Bowser's three, Goomboss, King Boo, Chief Chilly)
   the boss starts its fight with his intro talk (daPly_c::start_talk(b_ 1):
   the box, then the layer 3 music). From then on that console could meet no
   one (Coop_CanMeet: a box, a boss), so two players who went in half a second
   apart each fought their own boss. Now the intro waits (start_talk refused,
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
    u32 c = g_next_sublevel >= 0 ? (u32)Coop_ArenaOf(g_next_sublevel) : 0;
    if (lv != COOP_NO_LEVEL && Coop_ArenaOf(lv) && sBossBegun)
        c |= 8;
    return c;
}
static int Coop_BossWant(void) {
    const CoopRuntime *rt = COOP_RT;
    int lv = Coop_MyLevel(), ar = Coop_ArenaOf(lv), a, me = Coop_GetLocalAid() & (COOP_MAX_PLAYERS - 1);
    if (sBossGo || lv == COOP_NO_LEVEL || ar == 0 || sLvAge > COOP_BOSS_WAIT || rt == 0 || !Coop_Native())
        return 0;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopBlPeer *pb = &sBlP[a];
        if (a == me || !(rt->connectedMask & (1u << a)) || !pb->pCtl || (Coop_NativeRunning() && Coop_NsHasAid(a)))
            continue;
        if (pb->pLevel == (u8)lv && !pb->pBossGo)
            return 1; /* here, its fight not begun: we meet first */
        if (pb->pLevel == COOP_NO_LEVEL && pb->pNextA == ar)
            return 2; /* on its way in */
        if (pb->pLevel == sBossPrev && sBossPrev != COOP_NO_LEVEL && sLvAge < COOP_BOSS_FOLLOW)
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
    if (lv == COOP_NO_LEVEL || !Coop_ArenaOf(lv))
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
    if (sBossGo && lv != COOP_NO_LEVEL && Coop_ArenaOf(lv) && (g_msg_box_open || Coop_BossOn()))
        sBossBegun = 1; /* (King Boo's begins once a player comes near: let go long before) */
    sBossW = (u8)Coop_BossWant();
    if (lv != COOP_NO_LEVEL)
        sBossLast = (u8)lv;
    if (Coop_NativeRunning())
        return; /* (the session's frame decides: Coop_BossSess) */
    gCoopBossHold = (u8)(sBossW != 0);
    if (!sBossW && lv != COOP_NO_LEVEL && Coop_ArenaOf(lv) && !Coop_Entering() && !sBossGo) {
        sBossGo = 1;
        Coop_Log(270, -1, 0, sLvAge);
    }
}
/* the session's frame F: held while any member's record asks (the same on all) */
static int Coop_BossAsk(s32 F) { /* our record's ask, filed for frame F + delay */
    return Coop_ArenaOf(g_current_sublevel) && !sBossGo && (sBossW || F < COOP_BOSS_SETTLE || Coop_WxfNow());
}
static void Coop_BossSess(s32 F, int ask) {
    int h;
    if (!Coop_ArenaOf(g_current_sublevel)) {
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
        Coop_Log(59, id, a != 0 ? a->actor_id_value : -1, sNs.phase);
        if (a != 0 && (a->actor_id_value == PROFILE_ONEUPKINOKO || a->actor_id_value == PROFILE_SCALEUP_KINOKO) && ((da1up_c *)a)->m_mushroom_type == 9 && !a->should_be_killed) {
            /* a mushroom spawner (its first update makes its three mushrooms
               and kills it): ran there, not yet here (out of this camera
               alone). It makes them here too, then goes; the kill's alone
               left them on the other console only (Tiny-Huge Island's 1-ups) */
            ((da1up_c *)a)->update_spawner();
            continue;
        }
        if (a != 0 && a->actor_id_value != PROFILE_PILE) /* a PILE's bit is "its coins given": it stays (Coop_ObjFill) */
            Coop_SyncKill(a);
    }
}
static void Coop_ShareStep(void) {
    int w;
    sByIdN = 0; /* a new Coop_ObjById batch */
    if (!Coop_BlobReady() || !Coop_SameStar() || Coop_MyLevel() == COOP_NO_LEVEL || Coop_Bl1()->pLevel != (u8)g_current_sublevel) {
        if (Coop_MyLevel() != COOP_NO_LEVEL && Coop_Bl1()->pCtl && Coop_Bl1()->pLevel != (u8)g_current_sublevel && Coop_Bl1()->pLevel != COOP_NO_LEVEL)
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
    if (g_next_sublevel >= 0 && Coop_NativeRunning()) {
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
                if (g_num_coins[slot] != (short)(Coop_Bl1()->have[1] | Coop_Bl1()->have[2] << 8) || g_num_red_coins[slot] != (s8)Coop_Bl1()->have[3])
                    Coop_Log(63, g_num_coins[slot], Coop_Bl1()->have[1] | Coop_Bl1()->have[2] << 8, g_num_red_coins[slot] * 10 + Coop_Bl1()->have[3]);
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
        if (Coop_Native() && lv != COOP_NO_LEVEL && g_players[0] != 0 && ++sMnT >= 120) {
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
        *star = g_current_star_id;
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
extern "C++" s8 g_current_area_id;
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
        Coop_Log(174, s * 100 + aid, (g_players[s] != 0) * 10 + (Coop_IsPeerInStage(s, (u8)g_current_sublevel, g_current_area_id) != 0),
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
        if (why == 1 && (a & 128) && g_players[0] != 0) /* entering: which state, step, arg */
            b = (g_players[0]->is_state(st_level_enter) ? 1 : 2) | g_players[0]->m_state_step << 4 | g_players[0]->m_state_work << 12 |
                (g_players[0]->m_state_timer & U8_MAX) << 16, a |= (g_players[0]->m_pos.y >> 12 & 0xfff) << 12;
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
        if (Coop_InCourse() && (!Coop_StarOf(a, lv, &st) || st != g_current_star_id))
            return Coop_MeetNo(4, a, g_current_star_id); /* other stars, other objects (known first) */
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
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    MI_CpuClear8(o, sizeof(*o));
    o->lv = COOP_NO_LEVEL;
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
            if (lv == COOP_NO_LEVEL)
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
    g_actor_rng = COOP_ACTOR_SEED; /* the random states: the same from here */
    g_minigame_rng = 0x0badcafe;
    s_player_rng = 0x1234abcd;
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
                s_event_flags |= (s32)ev; /* the union, both sides */
                for (w = 0; w < 16; w++)
                    Coop_GoneApply(w, Coop_HaveWord(w));
                Coop_ObjApply(0); /* both consoles: the further state of each object */
            }
        }
        Coop_BlFor(-1);
    }
    Coop_Log(55, g_current_sublevel, g_current_star_id, Coop_BlobReady());
}
/* The other player's counters, from its blob (both consoles alike). */
static void Coop_PeerCounters(int slot) { /* (the blob: Coop_Bl1's) */
    if (!Coop_BlobReady())
        return;
    g_num_coins[slot] = (short)(Coop_Bl1()->have[1] | Coop_Bl1()->have[2] << 8);
    g_num_red_coins[slot] = (s8)Coop_Bl1()->have[3];
    g_num_stage_stars[slot] = (s8)Coop_Bl1()->have[4];
}
/* The other player's character changed (a character door on its console):
   the same body swap here. set_real_character writes the save's character (put
   back) and loads the voices: in a session, ours and its new one (Coop_VoiceGroup). */
#include "engine/save/save_section.h"
void Coop_OurCharBgm(void); /* coop_music.cpp: our NCS_GRP_CHARBGM_x back in when out */
void Coop_SetPeerCharOf(int slot, int c) {
    daPly_c *q = g_players[slot & (COOP_MAX_PLAYERS - 1)];
    u8 mine = g_save_block.file.m_character;
    q->set_real_character((u32)c);
    g_save_block.file.m_character = mine;
    if (g_players[0] != 0) {
        if (!Coop_NativeRunning())
            g_players[0]->play_character_sound();
        Coop_OurCharBgm(); /* our power-up music group, if a voice load took it out (coop_music.cpp) */
    }
    Coop_Log(56, sNs.F, c, 0);
}

/* A red, blue or yellow Yoshi's eggs are spotted in its colour, on every
   console: the egg model's palette with its greens turned to that Yoshi's
   colour, put in palette VRAM once per stage (it is reset at each one), and
   given to the materials of its eggs (colour aid 1-3: Coop_ColorAid). */
#include "game/actors/item/yoshi_egg.h"
#include "engine/model/model_file.h"
#include "nitro/os/os_cache_ops.h"
extern u32 s_vram_pal_start, s_vram_pal_end;
extern u32 s_particle_pal_vram_low_cursor, s_particle_pal_vram_high_cursor; /* (Particle.cpp) */
#include "engine/particle/particle_engine.h"
unsigned int vram_alloc_palette_from_end(const void *src, unsigned int size); /* palette VRAM, from the top */
static struct { BMDFile *file; u32 pid; u32 vram; u8 k; } sRedPal[24]; /* (k: the colour, 1-3: three colours with 4 players) */
static u8 sRedPalN;
static u16 sRedBuf[256];
static void Coop_EggReset(void) { sRedPalN = 0; }
/* Yoshi's egg (one at most: it eats only with none held), as the game carries
   it to the next level (daPly_c::behavior): its m_param_high, 0 = none. */
static u8 Coop_EggOf(daPly_c *p) {
    daYegg_c *e;
    if (p == 0 || (p->create_param & PLAYER_PARAM_CHAR_MASK) != 3 || p->m_held_obj_queue == 0)
        return 0;
    e = (daYegg_c *)p->m_held_obj_queue[0];
    return e != 0 ? e->m_param_high : 0;
}
/* Its held eggs go, silently (no burst: no coins, no star). */
static void Coop_EggsDrop(daPly_c *p) {
    int i;
    if (p == 0 || p->m_held_obj_queue == 0)
        return;
    for (i = 0; i < 5; i++) {
        daYegg_c *e = (daYegg_c *)p->m_held_obj_queue[i];
        if (e == 0)
            continue;
        p->m_held_obj_queue[i] = 0;
        if (e->m_param_high & 0x80)
            e->untrack_star(e->m_star_slot);
        e->mark_for_destruction();
    }
}
/* The other player at the meeting (frame COOP_LS_MEET, every console alike):
   what it held before here goes, and it gets the egg its owner has, as
   daPly_c::init_resources gives the carried one. */
void load_silver_star_and_number(void);
static void Coop_EggsGive(daPly_c *p, u8 egg) {
    if (p == 0 || p->m_held_obj_queue == 0)
        return;
    Coop_EggsDrop(p);
    if (egg == 0 || (p->create_param & PLAYER_PARAM_CHAR_MASK) != 3)
        return;
    p->m_egg_params = egg;
    p->spawn_egg(); /* clears m_egg_params */
    if ((egg & 0x80) && (p->m_loaded_resource_flags & 1) == 0) {
        load_silver_star_and_number();
        p->m_loaded_resource_flags |= 1;
    }
    Coop_Log(61, sNs.F, egg, 0);
}
#include "engine/file/shared_file_ref.h"
#include "nitro/os/os_cache_ops.h"
extern "C" void *load_file(int handle);
extern "C" void deallocate(void *ptr);
extern SharedFileRef g_yoshi_egg_model_file, g_yoshi_cube_egg_model_file; /* the two egg models */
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
static int Coop_RedHas(BMDFile *f, u32 pid, int k) {
    u32 i;
    for (i = 0; i < sRedPalN; i++)
        if (sRedPal[i].file == f && sRedPal[i].pid == pid && sRedPal[i].k == k)
            return 1;
    return 0;
}
static u32 Coop_RedPal(BMDFile *f, u32 pid, int k, char *pre) {
    const u16 *src;
    u32 sz, i, off;
    SharedFileRef *h;
    char *raw;
    for (i = 0; i < sRedPalN; i++)
        if (sRedPal[i].file == f && sRedPal[i].pid == pid && sRedPal[i].k == k)
            return sRedPal[i].vram;
    if (sRedPalN >= 24 || pid >= f->num_palettes)
        return 0;
    /* the loaded model is trimmed to its header once its texels and palettes
       are in VRAM: the palette is read again from the ROM file */
    h = g_yoshi_egg_model_file.file_ptr == f ? &g_yoshi_egg_model_file :
        g_yoshi_cube_egg_model_file.file_ptr == f ? &g_yoshi_cube_egg_model_file : 0;
    sz = f->palettes[pid].size;
    off = (u32)(f->palettes[pid].data - (char *)f);
    /* The particles (dPa_c's init) take their palettes down from the top
       they read then (s_particle_pal_vram_high_cursor) without lowering
       s_vram_pal_end, and up from s_vram_pal_start likewise: ours from
       s_vram_pal_end went over the dust's (red and blue lines in it). Below
       theirs, above both bottoms. */
    if (g_particle_control != 0 && s_particle_pal_vram_high_cursor < s_vram_pal_end)
        s_vram_pal_end = s_particle_pal_vram_high_cursor;
    if (h == 0 || sz > sizeof(sRedBuf) || s_vram_pal_start + ((sz + 15) & ~0xfu) > s_vram_pal_end ||
        (g_particle_control != 0 && s_particle_pal_vram_low_cursor + ((sz + 15) & ~0xfu) > s_vram_pal_end))
        return 0;
    raw = pre != 0 ? pre : (char *)load_file(h->fileID); /* (the meeting's: read once for all its palettes) */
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
        deallocate(raw);
    Coop_Log(58, off, sz, sRedBuf[1]); /* the red egg palette */
    DC_FlushRange(sRedBuf, sz);
    sRedPal[sRedPalN].vram = vram_alloc_palette_from_end(sRedBuf, sz);
    return sRedPal[sRedPalN++].vram;
}
/* The meeting (Coop_NsSpawn: the spawn loaded the egg models): a red
   Yoshi's palettes made now, not at its first egg's draw mid-play. */
static void Coop_RedPrep(void) {
    SharedFileRef *hs[2] = {&g_yoshi_egg_model_file, &g_yoshi_cube_egg_model_file};
    BMDFile *f;
    u32 i;
    int k, s, c;
    if (!Coop_IsActive())
        return;
    for (s = 0; s < COOP_MAX_PLAYERS; s++) { /* each Yoshi of a colour of its own here */
        daPly_c *q = Coop_SesPly(s);
        if (q == 0 || (q->create_param & PLAYER_PARAM_CHAR_MASK) != 3 || (c = Coop_ColorAid(q->m_player_no) & 3) == 0)
            continue;
        for (k = 0; k < 2; k++)
            if ((f = (BMDFile *)hs[k]->file_ptr) != 0 && f->materials != 0) {
                char *raw = 0; /* the model's file, read from the ROM once for all its palettes still to make */
                for (i = 0; i < f->num_materials; i++)
                    if (f->materials[i].palette_id < f->num_palettes && f->materials[i].texture_id < f->num_textures) {
                        if (raw == 0 && !Coop_RedHas(f, f->materials[i].palette_id, c))
                            raw = (char *)load_file(hs[k]->fileID);
                        if (raw != 0)
                            Coop_RedPal(f, f->materials[i].palette_id, c, raw);
                    }
                if (raw != 0)
                    deallocate(raw);
            }
    }
}
struct CoopMatState { u32 texture_id, palette_id; u32 pad[6]; u32 tex_pltt_base; u32 polyAttr, dif_amb, spe_emi; };
/* the colours the egg's Yoshi wears (its colour aid: 0 green, 1 red, 2 blue, 3 yellow) */
static int Coop_EggIsRed(daYegg_c *e) {
    if (e->m_player == 0 || (e->m_player->create_param & U8_MAX) != 3 || !Coop_IsActive())
        return 0;
    return Coop_ColorAid(e->m_player->m_player_no) & 3;
}
static void Coop_EggColour(dActor_c *a) {
    daYegg_c *e = (daYegg_c *)a;
    BMDFile *f = e->m_anm_model.data.model_file;
    CoopMatState *m = (CoopMatState *)(void *)e->m_anm_model.data.materials;
    int red;
    u32 i;
    if (f == 0 || m == 0 || e->m_player == 0)
        return;
    red = Coop_EggIsRed(e);
    for (i = 0; i < f->num_materials; i++) {
        u32 pid = m[i].palette_id, t = m[i].texture_id, v, sh;
        if (pid >= f->num_palettes || t >= f->num_textures)
            continue;
        sh = ((f->textures[t].flags >> 26) & 7) == 2 ? 3 : 4;
        v = red ? Coop_RedPal(f, pid, red, 0) : 0;
        m[i].tex_pltt_base = (v != 0 ? v : f->palettes[pid].vram_offset) >> sh;
    }
}

/* ...and its shards are red too. The burst (burst_and_pay_out, ov002)
   starts 0x3f..0x42 with Particle::EffectSystem::new_simple; 0x41 is the green
   shell: texture 36 (grey) tinted by the particle colour, which spl_anim_color
   rewrites every update from the system's definition (base colour 0x0e60,
   ramp 0x1fe1..0x1fe1). Every read goes through System::m_definition, so that
   one system gets a copy of the definition with those colours made red: the
   other eggs' shards keep the shared one. The burst ends with
   mark_for_destruction, which calls the egg's vtable slot 12 (on_pending_destroy,
   fBase_c's empty one): Coop_Spawn points that slot at Coop_EggPendingDestroy,
   which finds the 0x41 system the burst has just pushed at the head of the
   active list (age 0: not updated, no particle yet) at the egg's position. */
#include "engine/particle/particle_engine.h"
#include "engine/particle/particle_effect_ids.h"
typedef void (*CoopPendFn)(daYegg_c *);
static CoopPendFn sEggPendOrig;
/* one per colour (k - 1: red, blue, yellow) */
static ParticleFx::EffectSystemDef sRedShard[3];
static u32 sRedShardData[3][0x38 / 4]; /* the definition's header record */
static u32 sRedShardRamp[3][0xc / 4];  /* its colour ramp (flags bit 9) */
static ParticleFx::EffectSystemDef *Coop_RedShardDef(const ParticleFx::EffectSystemDef *g, int k) {
    const u32 *src = (const u32 *)(const void *)g->data;
    u16 *h;
    int i;
    /* rebuilt at each burst: behaviors lives in this stage's particle heap */
    k--;
    for (i = 0; i < 56 / 4; i++)
        sRedShardData[k][i] = src[i];
    h = (u16 *)(void *)sRedShardData[k];
    h[18 / 2] = Coop_ColOf(h[18 / 2], k + 1); /* the base colour */
    sRedShard[k] = *g;
    sRedShard[k].data = (ParticleFx::EffectSystemDef::PoolData *)(void *)sRedShardData[k];
    if (g->optional_b != 0) {
        src = (const u32 *)g->optional_b;
        for (i = 0; i < 12 / 4; i++)
            sRedShardRamp[k][i] = src[i];
        h = (u16 *)(void *)sRedShardRamp[k];
        h[0] = Coop_ColOf(h[0], k + 1); /* start_color */
        h[1] = Coop_ColOf(h[1], k + 1); /* endColor */
        sRedShard[k].optional_b = sRedShardRamp[k];
    }
    return &sRedShard[k];
}
static void Coop_EggPendingDestroy(daYegg_c *e) {
    ParticleFx::Coordinator *m;
    ParticleFx::EffectSystemDef *g;
    ParticleFx::EffectSystem *s;
    int i, k;
    if (sEggPendOrig != 0)
        sEggPendOrig(e);
    if (g_particle_control == 0 || (m = g_particle_control->m_manager) == 0 ||
        m->m_num_definitions <= PTCL_YOSHI_EGG_BREAK_C || (k = Coop_EggIsRed(e)) == 0)
        return;
    g = &m->m_definitions[PTCL_YOSHI_EGG_BREAK_C];
    for (s = m->m_active_systems.head, i = 0; s != 0 && i < 4; s = s->next, i++) {
        if (s->m_definition == g && s->age == 0 && s->position.x == e->m_pos.x >> 3 &&
            s->position.y == e->m_pos.y >> 3 && s->position.z == e->m_pos.z >> 3) {
            s->m_definition = Coop_RedShardDef(g, k);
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

/* The minimap's player icons (dMap_c::render). Co-op loads the VS icon sheet
   (arc0 0x8000) at sub OBJ +0x2000 (tiles 0x100..0x1ff, 2D mapping): its
   player icons are Yoshis coloured per AID wearing cap f (3: none). A real
   Yoshi keeps them. A real Mario, Luigi or Wario gets the story minimap icon
   (g_mm_player_icons, dMap_c::render's own story choice), whose tiles are in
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
#include "engine/render/sprite_oam.h"
#include "engine/render/sprite_attributes.h"
#include "engine/heap/memory_api.h"
extern "C" void decompress_lz16(void *src, void *dst);
/* An OAM entry's size in pixels: square 8 16 32 64; wide 16 32 32 64 by 8 8 16 32; tall the other way */
static void Coop_ObjSize(const OamEntry *a, int *w, int *h) {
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
    int r = (t - 256) >> 5, c = t & 31;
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
#include "engine/render/sprite_attributes.h"
static void Coop_KeyIcon(const u16 *s) {
    static const u8 dim[7] = {0, 1, 12, 10, 9, 8, 7}, hi[7] = {0, 2, 12, 12, 13, 13, 14};
    static const u16 tl[4] = {274, 275, 306, 307};
    volatile u16 *obj = (volatile u16 *)HW_DB_OBJ_VRAM;
    int i, k, n;
    for (i = 0; i < 4; i++) {
        for (k = 0; k < 16; k++) {
            u16 v = s[(tl[i] - 256) * 16 + k], a = 0, b = 0;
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
    g_oam::g_mm_star_keys[0]->attr2 = 61714;
    g_oam::g_mm_star_keys[1]->attr2 = 61718;
}
static void Coop_LoadStoryHeads(void) {
    void *h;
    u16 *s;
    int i, k, t;
    sMmKey[0] = sMmKey[1] = sMmKey[2] = sMmKey[3] = 0; /* (a new VS sheet: drawn again) */
    if (!Coop_GetSync()->storyPalOk)
        return;
    h = load_file(553); /* d_2d_btm_icon_ncg.bin: the story sheet (LZ, 0x2000 bytes) */
    if (h == 0)
        return;
    s = (u16 *)Memory::allocate(8192);
    if (s != 0) {
        decompress_lz16(h, s);
        for (t = 256; t < 512; t++)
            if ((i = Coop_MmTile(t)) >= 0)
                for (k = 0; k < 16; k++)
                    sMmStory[i * 16 + k] = s[(t - 256) * 16 + k];
        sMmStoryOk = 1;
        Coop_KeyIcon(s);
        Memory::deallocate(s);
    }
    deallocate(h);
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
   wears (g_mm_player_icons: the head in its own story row, a cap worn from
   another in that one's row) drawn into one 32x32 sprite of one palette row,
   its own VS row: its character's story colours, the cap's colours in the
   indices its head icons leave unused (a colour the row has already is
   shared; none left: the nearest). So every character in every cap (and
   none) shows in its colours with one row a player, whoever else is there.
   Areas, one a non-Yoshi in slot order (one character a player: three at
   most): 4x4 tiles the VS sheet leaves blank (and the key, the stats glyphs
   do not use): 0x180, 0x10d, 0x109, 0x190. */
static const u16 sMmArea[4] = {384, 269, 265, 400};
static u8 sMmPx[32 * 32];
static u16 sMmPal[4][16]; /* each area's row */
static u16 sMmUse[3];     /* the story indices each character's own icons use (0: not known yet) */
static u16 Coop_MmUse(int ch) { /* its four icons' head pieces (its own row) */
    int f, n, k, w, h, xx, yy;
    u16 u = 1;
    if (sMmUse[ch] != 0)
        return sMmUse[ch];
    for (f = 0; f < 4; f++) {
        const OamEntry *s = g_oam::g_mm_player_icons[ch * 4 + f];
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
            if (s[n].attr3 == 65535)
                break;
        }
    }
    return sMmUse[ch] = u;
}
static int Coop_MmNear(const u16 *pal, u16 c) {
    int j, best = 1, bd = S32_MAX;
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
static void Coop_MmCompose(int area, const OamEntry *s, int own, const u16 *story) {
    volatile u16 *obj = (volatile u16 *)HW_DB_OBJ_VRAM;
    u16 *pal = sMmPal[area], use = Coop_MmUse(own), taken;
    static u8 ownpx[32 * 32]; /* (a pixel of the head's own colours) */
    u8 map[3][16];
    int n, k, w, h, xx, yy;
    MI_CpuClear8(sMmPx, sizeof(sMmPx));
    MI_CpuClear8(ownpx, sizeof(ownpx));
    MI_CpuFill8(map, 255, sizeof(map));
    for (k = 0; k < 16; k++)
        pal[k] = story[own * 16 + k];
    taken = use;
    for (n = 0; n < 2 && s[n].attr3 != 65535; n++)
        ;
    for (k = n; k >= 0; k--) { /* the last entry is the bottom one */
        int t = s[k].attr2 & 0x3ff, row = (s[k].attr2 >> 12) - 10, mine;
        int ax = s[k].attr1 & 0x1ff, ay = s[k].attr0 & U8_MAX;
        if (row < 0 || row > 2)
            row = own;
        mine = row == own;
        Coop_ObjSize(&s[k], &w, &h);
        if (ax >= 256)
            ax -= 512;
        if (ay >= 128)
            ay -= 256;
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
                else if ((j = map[row][v]) == 255) { /* a cap colour: one the row has, a free index, the nearest */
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
    volatile u32 *t = (volatile u32 *)(HW_DB_OBJ_VRAM + (sMmArea[area] + 33) * 32);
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
    u16 *h = (u16 *)load_file(32769);
    int r, i;
    if (h == 0)
        return;
    for (r = 10; r <= 13; r++)
        for (i = 0; i < 16; i++)
            sVsPal[r - 10][i] = h[(r - 9) * 16 + i];
    for (r = 10; r <= 13; r++) { /* (Coop_FixLifeIcon's cap colours) */
        sVsPal[r - 10][14] = r == 10 ? 6815 : 1343;
        sVsPal[r - 10][15] = r == 10 ? 15199 : 12863;
    }
    sVsPalOk = 1;
    deallocate(h);
}
static int Coop_MmShown(int s) { /* slot s's player may be on this map */
    if (g_players[s] == 0)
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
    daPly_c *p = g_players[slot];
    CoopSync *sy = Coop_GetSync();
    /* the character it really is (m_character) and the cap it wears (create_param) */
    int ch = p->m_character & 3, form = p->create_param & 3, aid = Coop_ColorAid(slot) & 3, nocap, row;
    int heads, area, s;
    OamEntry l[1];
    u32 key;
    if (slot != 0 && Coop_Native() && !Coop_NativeRunning())
        return; /* the other player is elsewhere (hidden here) */
    area = 0; /* the non-Yoshis before it */
    for (s = 0; s < slot; s++)
        if (Coop_MmShown(s) && (g_players[s]->m_character & 3) != 3)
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
        g_oam::render_sub(big ? g_oam::g_mm_vs_player_icons[aid * 4 + form] : g_oam::g_mm_vs_player_icons_s[aid * 4 + form], x, y, -1, 2);
        return;
    }
    /* The story's icon, composed (Coop_MmCompose), in its own VS row */
    nocap = p->has_no_cap() != 0;
    row = Coop_VsRow(aid);
    key = 0x80000000u | (u32)slot << 8 | (u32)ch << 4 | (u32)form << 2 | (u32)nocap;
    if (sMmKey[area] != key || sMmSig[area] != Coop_MmSig(area)) {
        Coop_MmCompose(area, g_oam::g_mm_player_icons[nocap ? ch * 4 + 3 : ch * 4 + form], ch, sy->storyPal);
        sMmKey[area] = key;
        sMmSig[area] = Coop_MmSig(area);
    }
    Coop_RowPut(row, sMmPal[area]);
    if (slot == 0) {
        Coop_Cpy(sMmPal[area], sMmOur, sizeof(sMmOur));
        sMmOurOk = 1;
    }
    l[0].attr0 = 240;
    l[0].attr1 = 33264; /* 32x32 at -16, -16 */
    l[0].attr2 = (u16)(row << 12 | sMmArea[area]);
    l[0].attr3 = 65535;
    if (big)
        g_oam::render_sub(l, x, y, -1, 2);
    else
        g_oam::render(1, l, x, y, -1, 2, 5461, 5461, 0, -1); /* 3/4: 24 px */
}
/* Every frame (Coop_FixStarSelIcon, mods/wbt_context.cpp): the shown
   character's life icon colours. Yoshi: this player's VS row p (the star
   select reloads the story palettes: row p back); Mario, Luigi, Wario: their
   story row, in row p on both engines, which their icons are given (it was
   row 11: aid 2's VS row with four players, a blue Yoshi in a Mario's colours). */
extern "C" u8 sWbtBssTail[];
extern "C" OamEntry g_life_icon_wario[], g_life_icon_mario[], g_life_icon_luigi[];
#if COOP_DEBUG
static void Coop_LabTick(void);
extern "C" void Coop_CrashTest(u32 kind);
#endif
extern "C" void Coop_CrashArm(void);
extern "C" void Coop_FixStarSelIconX(void) {
    int i, p = sWbtBssTail[32], ch, star;
    CoopSync *sy = Coop_GetSync();
    Coop_CrashArm(); /* (the crash screen: armed once; it lends the actor pool only at a crash) */
#if COOP_DEBUG
    Coop_LabTick(); /* (every frame, every scene: the lab's mailbox) */
#endif
    star = g_current_scene != 0 && *(u16 *)((u8 *)g_current_scene + 12) == 4;
    if (!star && g_players[0] == 0)
        return; /* (menus: not our palettes) */
    if (p < 10 || p > 13)
        return;
    ch = g_players[0] != 0 && !star ? g_players[0]->m_character & 3 : g_save_block.file.m_character & 3;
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
        OamEntry *l = ch == 0 ? g_life_icon_mario : ch == 1 ? g_life_icon_luigi : g_life_icon_wario;
        for (i = 0; i < 4; i++)
            l[i].attr2 = (u16)((l[i].attr2 & 0x0fff) | (p << 12));
    }
}

/* ---- Doors under native sync (daDoor_c, ov100) ----
   The retail door serves g_players[g_local_player_id] only
   (calculate_relative_player_pos), so a player went through a door on its own
   console only: there the door's try_open_door put it in NoControl kind 7
   (can_enter_door: the push/pull animation on root motion, no ground or body
   collision), place_player snapped it 100 units from the door and the swing's
   end gave it the far room (m_area_id). Its copy on the other console never got
   any of it: it walked on with its inputs, a puppet of the truths
   (Coop_NsFix hold) until its owner's door sequence ended, and drifted.
   A plain door (no star, key or character left to settle: those stay this
   console's player's, as before) now takes whichever player is in front of
   it first, by aid, on every console alike, and stays with it to the end of
   the swing. The other player's swing leaves this console's view alone: its
   camera bits 0xc00, the rooms shown (put back at the end), change_area and
   go_behind_player. pad_146[0] is 1 while the door swings for g_players[1]
   (actors are zeroed at birth; bits 4-5: the slot - 1 it swings for, the
   4-player mode's 2 and 3), pad_146[1] which of its two rooms were showing
   before. Returns 1 to run the retail Behavior (this console's player), 2 when
   the door was run here. Log 73: F, 1 opened / 2 done / 3 dropped, the area.
   The character doors (m_key_model_idx 1..3, and the white one, 5) too, once
   unlocked and with no character intro running (the latch): their variant
   (the reserved door, Coop_CharDoors, is the white one) is set from the
   passing player and the other one, both consoles alike; for the other
   player st_char_change_main runs here (Coop_DoorChange: the swap through
   Coop_SetPeerChar, without our 2D sounds and music) and then the swing out. */
#include "game/actors/object/door.h"
#include "audio/sound_player.h"
extern "C" char s_char_change_state[]; /* the character change */
extern "C" char s_unlocking_with_star_state[], s_unlocking_with_key_state[]; /* unlocking with a star / a key */
extern "C++" unsigned char count_stars(void);
extern "C" u8 s_key_model_characters[];   /* by m_key_model_idx - 1: the character behind the door */
extern "C" unsigned char dec_if_above0_byte(unsigned char *);
extern "C" void vec3_sub(FxVec3 *, const FxVec3 *, const FxVec3 *); /* (math/CalcLib.h: its vec3_dist clashes with ours) */
extern "C" void vec3_rotate_y_and_translate(FxVec3 *, const FxVec3 *, short, const FxVec3 *);
extern "C" char s_stay_closed_state[], s_open_close_state[]; /* closed / swinging */
extern "C" char s_talking_to_player_state[], s_wait_state[]; /* our player's message / its music's end */
extern "C" s8 g_door_variant_table[]; /* DoorVariantInfo[19], 16 bytes: stars_needed +8, key_index +9, flag_shift +0xa */
extern "C" u8 g_door_character_intro_active;   /* the character-intro latch */
extern "C++" FxVec3 g_zero_vector3;
extern "C++" void hide_area(int idx);
extern "C++" s8 g_current_area_id;
extern "C++" void play_bank3_sound_at_position(unsigned int a, const FxVec3 *b);
extern daPly_c::MachineState st_no_control; /* st_no_control */
extern SharedFileRef g_power_star_get_animation_file, g_power_star_swim_get_animation_file; /* the star's pose (under water) */
/* The other player's star (Coop_StarOther): what state_collect_begin/Hold/Talk
   show of it, nothing else (no sound object, camera, music, message, save,
   particles): on the player, at scale 1 (3 mega), the pose playing, while
   the player is in that dance's no-control state; then it goes (or after
   5 s if the dance never comes, or when the session ends). */
static int Coop_StarPup(daStar_c *s) {
    daPly_c *q = Coop_OtherSlot(s->m_player) ? s->m_player : 0; /* (the other player it was taken by) */
    int on = Coop_NativeRunning() && q != 0 && s->m_player == q && q->is_in_no_control_kind(sStarPupK);
    CamBits(s) = 0;
    s->md_cc_c.clear();
    if (!on) {
        if (sStarPupOn || ++sStarPupT > 300 || !Coop_NativeRunning() || q == 0 || s->m_player != q) {
            sStarPup = 0;
            s->m_bits.visible = 0;
            s->mark_for_destruction();
        }
        return 2;
    }
    if (!sStarPupOn) {
        sStarPupOn = 1;
        s->m_bits.visible = 1;
        s->m_bits.collected_model = 0;
        s->m_bits.no_spin = 1;
        s->m_angle.x = 0;
        s->m_scale.x = s->m_scale.y = s->m_scale.z = q->m_is_mega ? FX32_CONST(3) : FX32_CONST(1);
        s->stop_motion();
        s->m_anm_model1.set_anim((BCAFile *)(q->m_is_underwater ? g_power_star_swim_get_animation_file : g_power_star_get_animation_file).file_ptr,
                              0x40000000, 4096, 0);
    }
    s->m_pos = q->m_pos;
    s->m_prev_angle.y = q->m_angle.y;
    s->m_anm_model1.advance();
    s->update_model_matrix();
    return 2;
}
/* The door's save bit, from the first frame of its unlock (retail: the
   last), whoever unlocks it: the other player cannot find it locked again
   while the unlock still plays, nor after a session that ends mid-way */
static void Coop_DoorFlag(daDoor_c *d) {
    const s8 *e = g_door_variant_table + (d->create_param << 4);
    if (d->m_state == (void *)s_unlocking_with_star_state)
        g_save_block.file.file_flags |= 0x8000u << e[10];
    else if (d->m_state == (void *)s_unlocking_with_key_state)
        g_save_block.file.file_flags |= 0x100u << e[10];
}
/* The other player missed the door's start here (a puppet of its truths,
   Coop_NsFix hold: here it was not walking or waiting when it reached the
   door): its owner has it in no control and our run did not at the same
   frame. Its unlock starts here now (its star or key, the door's save bit),
   later than there. */
static int Coop_DoorLate(daPly_c *pl, int kind) {
    const CoopNsMem *pm = Coop_NsMemOf(pl->m_player_no);
    const CoopLsOwn *t, *h;
    if (pm == 0)
        return 0;
    t = &pm->rx;
    h = &pm->hist[t->f & 15];
    if (Coop_Uf(t->f) < 0 || h->f != t->f || t->st != (u32)&st_no_control || h->st == t->st ||
        (u32)pl->m_state == t->st || t->anim != (kind == 14 ? 146 : 147)) /* (its unlock's own animation) */
        return 0;
    if (kind == 14)
        pl->m_state_arg = 0; /* try_talk_to_door(0) */
    if (pl->set_no_control_state((u8)kind, -1, 0) == 0)
        return 0;
    Coop_Log(73, sNs.F, 5, kind);
    return 1;
}
/* What a door asks of the other player is its console's: its star count
   (the truths' spare byte from COOP_NS_VF on, Coop_NsPublish; ours till
   then). A held player's state is not its owner's: it decides nothing
   (Coop_DoorStep, Coop_GateStep), its truths do. (coop_door.cpp too) */
extern "C" int Coop_DoorStars(int slot) { /* (slot: the other player's g_players slot) */
    const CoopNsMem *pm = Coop_NsMemOf(slot);
    return pm != 0 && Coop_Uf(pm->rx.f) >= COOP_NS_VF ? (int)pm->rx.pad : (int)count_stars();
}
extern "C" int Coop_DoorHeld(int slot) {
    const CoopNsMem *pm = Coop_NsMemOf(slot);
    return pm != 0 && pm->stDiff >= 2;
}
/* The held other player's newest truth (coop_cannon.cpp): its state, 0 when
   not held; its position, its step (0xff: not sent) */
extern "C" u32 Coop_HeldTruth(int slot, FxVec3 *pos, u8 *step) {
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
    *step = v->f == t->f ? (u8)(v->step & 15) : 255;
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
   0x13, the big-door flag), the step can_enter_door takes from any state. */
static int Coop_DoorLateIn(daDoor_c *d, daPly_c *pl, void *st) {
    const CoopNsMem *pm = Coop_NsMemOf(pl->m_player_no);
    const CoopLsOwn *t, *h;
    dExtAnm2Model_c *body;
    FxVec3 tp;
    s32 n, fr, end;
    if (pm == 0)
        return 0;
    t = &pm->rx;
    h = &pm->hist[t->f & 15];
    n = sNs.F - 1 - Coop_Uf(t->f);
    if (Coop_Uf(t->f) < 0 || h->f != t->f || t->st != (u32)&st_no_control || h->st == t->st ||
        (u32)pl->m_state == t->st || (t->anim != 140 && t->anim != 141) || n < 0 || n > 15)
        return 0;
    tp.x = t->x; tp.y = t->y; tp.z = t->z;
    if (vec3_dist(&tp, &d->m_pos) > (200 << 12))
        return 0; /* another door's */
    pl->set_no_control_state(19, -1, 1);
    pl->m_is_opening_big_door = 1;
    if (d->try_open_door(st, pl) == 0) {
        pl->m_is_opening_big_door = 0; /* (st_no_control_main: back to the walk) */
        return 0;
    }
    fr = ((s32)t->afr << 8) + (n << 12);
    end = ((s32)d->m_model.get_frame_count() - 1) << 12;
    if (fr > end)
        fr = end;
    d->m_model.curr_frame = fr;
    body = pl->m_models.m_body_models[pl->get_body_model_id(pl->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    if (body && (u32)(t->anim << 2) == pl->m_char_file_base)
        body->curr_frame = fr;
    Coop_Log(73, sNs.F, 6, n);
    return 1;
}
/* calculate_relative_player_pos for any player: its offset in the door's frame, in m_scale */
static void Coop_DoorRel(daDoor_c *d, daPly_c *p) {
    FxVec3 v;
    vec3_sub(&v, &p->m_pos, &d->m_pos);
    vec3_rotate_y_and_translate(&d->m_scale, &g_zero_vector3, (short)-d->m_angle.y, &v);
}
/* st_stay_closed_main would send anyone in front straight through (try_open_door;
   a character door into St_CharChange) */
static int Coop_DoorPlain(daDoor_c *d) {
    const s8 *e = g_door_variant_table + (d->create_param << 4);
    u32 f = g_save_block.file.file_flags;
    if (g_door_character_intro_active != 0)
        return 0;
    if (e[8] >= 0)
        return (f & (0x8000u << e[10])) != 0;
    if (e[9] >= 0)
        return (f & (0x100u << e[10])) != 0;
    return 1;
}
/* A character door's variant for the player passing it (Coop_CharDoors' rule,
   from the players themselves): the white door when the other one really is
   the character behind it */
static void Coop_DoorVariant(daDoor_c *d, daPly_c *pl, daPly_c *other) {
    int c = d->m_key_model_idx - 1, s, taken;
    if (c < 0 || c > 2 || pl == 0)
        return;
    taken = other != 0 && other->m_character == c;
    for (s = 1; s < COOP_MAX_PLAYERS && sFour && Coop_NativeRunning(); s++) { /* (any other player of the session) */
        daPly_c *o = g_players[s];
        if (o != 0 && o != pl && Coop_NsMemOf(s) != 0 && o->m_character == c)
            taken = 1;
    }
    if (sFour && g_players[0] != 0 && g_players[0] != pl && g_players[0]->m_character == c)
        taken = 1;
    d->create_param = (taken && c != pl->m_character) ? 13 : (u32)(c + 9);
}
/* the slot a door swings for (pad_146[0] != 0) */
static int Coop_DoorSlot(const daDoor_c *d) { return 1 + ((d->pad_146[0] >> 4) & 3); }
/* The rooms the other player's swing showed and this console did not: hidden again */
static void Coop_DoorRooms(daDoor_c *d) {
    s8 ax = (s8)d->m_angle.x, az = (s8)d->m_angle.z;
    if (!(d->pad_146[1] & 1) && ax != g_current_area_id)
        hide_area(ax);
    if (!(d->pad_146[1] & 2) && az != g_current_area_id)
        hide_area(az);
}
/* st_open_close_main of a plain door (no latch, no m_key_model_idx), for the other
   player: what its console runs, less this console's view */
static void Coop_DoorSwing(daDoor_c *d, daPly_c *pl) {
#if COOP_FIX_DOORMSG
    if (!daDoor_c::is_kuppa_msg_bgm_over())
        daDoor_c::fade_out_kuppa_msg_bgm(); /* (our player's message music, when the door left it for this: music only) */
#endif
    d->m_model.advance();
    if (d->m_model.finished() != 0) {
        d->m_state = s_stay_closed_state; /* set_state: the closed door has no enter member */
        d->pad_146[0] = 0;
        pl->m_area_id = (s8)(d->m_scale.z < 0 ? d->m_angle.x : d->m_angle.z);
        Coop_DoorRooms(d); /* not change_area, nor the camera bits: ours */
        play_bank3_sound_at_position(d->create_param == 16 ? 7 : 5, &d->m_cam_space_pos);
        Coop_Log(73, sNs.F, 2, pl->m_area_id);
    } else if (d->m_key_model_idx != 0) {
        if (d->m_model.will_hit_frame((u16)(d->m_model.get_frame_count() - 28)) != 0) {
            /* (the camera bits: ours) its voice: the save's character on its console */
            if (d->create_param != 13)
                Audio::play_char_voice(pl->m_character, 33, d->m_cam_space_pos);
            else
                pl->play_mamma_mia_sound();
        }
    } else if (d->m_model.will_hit_frame((u16)(d->m_model.get_frame_count() - 24)) != 0) {
        if (g_next_sublevel >= 0)
            d->m_model.speed = 0;
        /* not go_behind_player: the camera follows our player */
    }
}
/* st_char_change_main (no latch) for the other player: once the door has shut
   behind it, its new character (the same frame as on its console), then out
   through the swing */
static void Coop_DoorChange(daDoor_c *d, daPly_c *pl) {
    d->m_model.advance();
    if (d->m_model.finished() == 0)
        return;
    if (d->m_timer == 0) {
        if (d->create_param != 13) {
            u32 ch = s_key_model_characters[d->m_key_model_idx - 1];
            if (ch == pl->m_character) /* retail: the save's, its owner's own player there */
                ch = 3;
            Coop_SetPeerCharOf(pl->m_player_no, (int)ch); /* set_real_character, our save and voices kept */
            sPeerCharFs[pl->m_player_no & (COOP_MAX_PLAYERS - 1)] = sNs.F;
        } else {
            d->m_timer = 64; /* (its 2D sound and music fade: ours) */
        }
        play_bank3_sound_at_position(d->create_param == 16 ? 7 : 5, &d->m_cam_space_pos);
    }
    if (dec_if_above0_byte(&d->m_timer) == 0) {
        u32 cam = g_camera->m_flags & CAM_FLAG_FIXED_LIMIT_BITS;
        if (d->try_open_door(s_open_close_state, pl) != 0)
            g_camera->m_flags = (g_camera->m_flags & ~CAM_FLAG_FIXED_LIMIT_BITS) | cam;
        else
            d->m_timer += 1;
    }
}
/* st_stay_closed_main's unlocks for the other player: a star door with stars
   enough (try_talk_to_door: its star, its "unlocked" message, a talk whose box
   is its console's), a key door with its key (try_talk_to_key_door: the key
   spawned, the turn). The messages that keep a door shut ("N stars", "no
   key") and a character door's first unlock (the intro latch) stay its
   console's: 0. 1: done as there (started, or refused: nothing). */
static int Coop_DoorUnlock(daDoor_c *d, daPly_c *pl) {
    const s8 *e = g_door_variant_table + (d->create_param << 4);
    u32 f = g_save_block.file.file_flags;
    int held = Coop_DoorHeld(pl->m_player_no);
    if (e[8] >= 0) {
        if ((f & (0x8000u << e[10])) != 0 || Coop_DoorStars(pl->m_player_no) < e[8]) /* (its stars, not ours) */
            return 0;
        if ((!held && pl->try_talk_to_door(0) != 0) || Coop_DoorLate(pl, 14))
            d->set_state(s_unlocking_with_star_state, (int)pl);
        return 1;
    }
    if (e[9] < 0 || d->m_key_model_idx != 0 || (f & (0x100u << e[10])) != 0 || (f & (2u << e[9])) == 0)
        return 0;
    if ((!held && pl->try_talk_to_key_door() != 0) || Coop_DoorLate(pl, 11))
        d->set_state(s_unlocking_with_key_state, (int)pl); /* its enter: place_player, the key */
    return 1;
}
static int Coop_DoorStep(dActor_c *a) {
    daDoor_c *d = (daDoor_c *)a;
    daPly_c *pl = 0;
    int aid, slot = 0, unl = 0, busy;
    if (((g_level_clear_screen_active | g_vs_exit_screen_active) & U8_MAX) != 0)
        return 1; /* before_behavior's own gate stops it */
    Coop_DoorFlag(d);
    if (d->pad_146[0] != 0) {
        void *st = d->m_state;
        int ds = Coop_DoorSlot(d);
        daPly_c *q = g_players[ds];
        if ((st == (void *)s_open_close_state || st == (void *)s_char_change_state ||
             st == (void *)s_unlocking_with_star_state || st == (void *)s_unlocking_with_key_state) && q != 0) {
            Coop_DoorRel(d, q);
            if (st == (void *)s_char_change_state) {
                Coop_DoorChange(d, q);
            } else if (st == (void *)s_open_close_state) {
                Coop_DoorSwing(d, q);
            } else if (st == (void *)s_unlocking_with_star_state) { /* then through (try_open_door) */
                u32 cam = g_camera->m_flags & CAM_FLAG_FIXED_LIMIT_BITS;
                d->st_unlocking_with_star_main(q);
                g_camera->m_flags = (g_camera->m_flags & ~CAM_FLAG_FIXED_LIMIT_BITS) | cam;
            } else { /* then closed, unlocked: through from there */
                d->st_unlocking_with_key_main(q);
                if (d->m_state == (void *)s_stay_closed_state)
                    d->pad_146[0] = (u8)(2 | (ds - 1) << 4); /* (next frame: through, from its parked step) */
            }
            return 2;
        }
        unl = (d->pad_146[0] & 15) == 2 && st == (void *)s_stay_closed_state ? ds : 0;
        d->pad_146[0] = 0;
    }
    /* (busy: showing our player its message, s_talking_to_player_state then
       s_wait_state till its music fades. That is this console's alone:
       elsewhere the door stays closed and serves whoever comes, so here
       too, COOP_FIX_DOORMSG; nothing for the other one: the retail state
       for ours goes on, 1) */
    busy = d->m_state != (void *)s_stay_closed_state;
    if (!Coop_NativeRunning() || sNs.F <= COOP_LS_MEET ||
        (busy && !(COOP_FIX_DOORMSG && (d->m_state == (void *)s_talking_to_player_state ||
                                        d->m_state == (void *)s_wait_state))) ||
        g_door_character_intro_active != 0)
        return 1; /* alone (the other a hidden puppet): the retail door */
    for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
        slot = Coop_SlotOfAid(aid);
        pl = g_players[slot];
        if (pl == 0 || (slot != 0 && Coop_NsMemOf(slot) == 0))
            continue; /* (a console not in the session: its hidden player) */
        Coop_DoorRel(d, pl);
        if (d->is_in_front_of_player(pl) != 0)
            break;
    }
    if (aid == COOP_MAX_PLAYERS)
        return 1; /* nobody: the retail door (from g_players[0]) */
    Coop_DoorVariant(d, pl, sFour ? 0 : g_players[slot ^ 1]);
    if (slot == 0)
        return 1; /* ours first: the retail door, with its variant */
    if (!Coop_DoorPlain(d)) {
        d->pad_146[1] = (u8)((is_area_showing((s8)d->m_angle.x) ? 1 : 0) | (is_area_showing((s8)d->m_angle.z) ? 2 : 0));
        void *st0 = d->m_state;
        if (Coop_DoorUnlock(d, pl)) {
            if (d->m_state != st0) {
                d->pad_146[0] = (u8)(1 | (slot - 1) << 4);
                Coop_Log(73, sNs.F, 4, pl->m_area_id);
                return 2;
            }
            return busy ? 1 : 2;
        }
        Coop_DoorVariant(d, g_players[0], sFour ? 0 : g_players[1]); /* a message: our player's alone, as before */
        return 1;
    }
    {   /* the other player first (and only it, even when it cannot enter: the
           same as its own console, where the door looks at it alone) */
        u32 cam = g_camera->m_flags & CAM_FLAG_FIXED_LIMIT_BITS;
        u8 was = (u8)((is_area_showing((s8)d->m_angle.x) ? 1 : 0) | (is_area_showing((s8)d->m_angle.z) ? 2 : 0));
        void *to = d->m_key_model_idx != 0 ? s_char_change_state : s_open_close_state;
        if ((u32)pl->m_state == (u32)&st_no_control && unl != slot)
            return busy ? 1 : 2; /* parked in its door (can_enter_door's step 0x13): its console's, not again here
                         (but for its key unlock's end here: st_stay_closed_main sends it through) */
        if ((!Coop_DoorHeld(pl->m_player_no) && d->try_open_door(to, pl) != 0) || Coop_DoorLateIn(d, pl, to)) {
            g_camera->m_flags = (g_camera->m_flags & ~CAM_FLAG_FIXED_LIMIT_BITS) | cam;
            d->pad_146[0] = (u8)(1 | (slot - 1) << 4);
            d->pad_146[1] = was;
            Coop_Log(73, sNs.F, 1, pl->m_area_id);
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
    while ((a = dActor_c::find_with_actor_id(353, a)) != 0) {
        daDoor_c *d = (daDoor_c *)a;
        if (d->pad_146[0] == 0 || (slot != 0 && Coop_DoorSlot(d) != slot))
            continue;
        d->pad_146[0] = 0;
        if (d->m_state == (void *)s_open_close_state || d->m_state == (void *)s_char_change_state ||
            d->m_state == (void *)s_unlocking_with_star_state || d->m_state == (void *)s_unlocking_with_key_state) {
            d->m_state = s_stay_closed_state; /* (the retail ones would finish it on our player) */
            d->m_model.curr_frame = 0;
            Coop_DoorRooms(d);
        }
        Coop_Log(73, sNs.F, 3, 0);
    }
}

/* ------------------------------------------------------------------------ */
/* The "YOU ARE" screen, in the live lobby (dScEntry_c, ENTRY 6, link mode 3):
   no scene replay, so the figures Coop_LobbyMario dressed stay as they are.
   "Touch to start" (update_recruit; the guest's simulated START too) asks for
   the session start steps (s_entry_session_start_steps: enter_session_start, the
   waiting screen 0x8409 with message 0x225 "One moment please...") after a
   20-tick delay, the solo YES for s_entry_solo_start_steps; Coop_EntryFrame hands
   that delay entry_player_select_intro_steps instead. Its enter step puts up the
   bottom screen: BG2 0x840a (or 0x980c outside English) with a 9x10-tile
   Yoshi head (rows 11..20, columns 11..19) in this player's VS row; a real
   Mario, Luigi or Wario gets the star select's big head over it instead
   (d_2d_player_select_*_8bit, the dScStarSel_c face); a real Yoshi keeps it.
   Top: the local figure raises its hand under the arrow (play_select_anim) once
   the step is up. Coop_LobbyLink's START block then sets link mode 1, so
   Coop_IntroLink leaves for the adventure after its 60 frames. */
#include "game/scene/versus_entry_scene.h"
#include "game/scene/versus_entry_object.h"
#include "nitro/gx/gx_background_control.h"
extern dGraph_c::callback_c *g_graph_callback;
extern dScEntry_c::VsStepSet s_entry_session_start_steps; /* session start ("One moment please...") */
extern dScEntry_c::VsStepSet s_entry_solo_start_steps; /* solo start */
extern "C" int get_local_player_id(void);
static u8 sIntroFace;     /* 1 + the character whose head is drawn, 0 none */
static u32 sEntryGcVt[6]; /* s_entry_graph_callback's vtable (header + 4 slots), slot 1 ours */

/* An ENTRY scene that is alive: dScEntry_c::init_resources registers
   s_entry_graph_callback, cleanup_resources drops it (the scene pointer may still
   name a freed scene for a frame). */
static dScEntry_c *Coop_EntryScene(void) {
    fBase_c *sc = g_current_scene;
    if (sc == 0 || sc->actor_id_value != 6 || (void *)g_graph_callback != (void *)&s_entry_graph_callback)
        return 0;
    return (dScEntry_c *)(void *)sc;
}
static int Coop_SameStep(const dScEntry_c::StepProc *a, const dScEntry_c::StepProc *b) {
    return ((const u32 *)(const void *)a)[0] == ((const u32 *)(const void *)b)[0] &&
           ((const u32 *)(const void *)a)[1] == ((const u32 *)(const void *)b)[1];
}
/* ...on its "YOU ARE" step. */
static dScEntry_c *Coop_IntroScene(void) {
    dScEntry_c *s = Coop_EntryScene();
    if (s == 0 || !Coop_SameStep(&s->m_behavior_step, &entry_player_select_intro_steps.m_behavior_slot))
        return 0;
    return s;
}
/* Coop_LobbyLink's START block, in place of start_scene_fade(6) (same
   arguments): "YOU ARE" now if the delay above has not put it up yet; with
   no live lobby, the old replay. */
extern "C" void Coop_IntroInPlace(u32 scene, u32 param, u16 color) {
    dScEntry_c *s = Coop_EntryScene();
    if (s == 0) {
        dScene_c::start_scene_fade(scene, param, color);
        return;
    }
    if (Coop_IntroScene() == 0)
        s->set_steps(&entry_player_select_intro_steps);
}
/* s_entry_graph_callback's slot 1 (run_graph_callback1, after the scenes' Behavior and
   Render, before the OAM flush): the head, the star select's four 64x64
   8-bit sprites (OAM::g_player_select_mario; the four share the sheet, so one
   order fits all three), centred on the Yoshi head's panel. The base
   graph_callback1 just returns 1. (code, not a table) */
static int Coop_IntroGc1(void *self) {
    OamEntry l[4];
    (void)self;
    if (sIntroFace == 0 || Coop_IntroScene() == 0)
        return 1;
    l[0].attr0 = 8424; l[0].attr1 = 49624; l[0].attr2 = 576; l[0].attr3 = 0;
    l[1].attr0 = 8424; l[1].attr1 = 49640; l[1].attr2 = 580; l[1].attr3 = 0;
    l[2].attr0 = 8408; l[2].attr1 = 49624; l[2].attr2 = 512; l[2].attr3 = 0;
    l[3].attr0 = 8408; l[3].attr1 = 49640; l[3].attr2 = 516; l[3].attr3 = 65535;
    g_oam::render(true, l, 124, 128, -1, -1, 4096, 4096, 0, -1);
    return 1;
}
static void Coop_EntryVoice(dScEntry_c *s); /* (the end of this file) */
/* Coop_TickBody, every frame (the link step, after the frame's vblank). */
#include "nitro/gx/gx_vram_load.h"
/* The star select's face (dScStarSel_c, scene 4): init_resources puts
   d_2d_player_select_yoshi_8bit_ncl (0x249, 256 colours) in sub OBJ ext
   palette slot 0, once. A red, blue or yellow Yoshi (colour aid 1-3) gets it
   again with its greens in its colour (Coop_ColOf), once per scene, under
   its fade-in. */
static u32 sStarSelUid;
static void Coop_StarSelFace(void) {
    fBase_c *sc = g_current_scene;
    u16 *q;
    int i, k = Coop_ColorAid(0) & 3;
    if (sc == 0 || sc->actor_id_value != 4 || sc->alive_state != 1 || sc->unique_id == sStarSelUid)
        return;
    sStarSelUid = sc->unique_id;
    if (!Coop_IsActive() || k == 0 || (g_save_block.file.m_character & 3) != 3)
        return;
    q = (u16 *)load_file(585);
    if (q == 0)
        return;
    for (i = 0; i < 256; i++)
        q[i] = Coop_ColOf(q[i], k);
    DC_FlushRange(q, FX32_CONST(0.125)); /* the load is a DMA */
    GXS_BeginLoadOBJExtPltt();
    GXS_LoadOBJExtPltt(q, 0, 512);
    GXS_EndLoadOBJExtPltt();
    deallocate(q);
}
extern "C" void Coop_EntryFrame(void) {
    dScEntry_c *s = Coop_EntryScene();
    fBase_c *sc = g_current_scene;
    int c, i, k;
    Coop_StarSelFace();
    Coop_EntryVoice(s);
    if (s != 0 || sc == 0 || sc->actor_id_value != 6) /* (not on a dying ENTRY scene) */
        Coop_LobbyMario();
    if (s == 0)
        return;
    /* "Touch to start": "YOU ARE" instead of "One moment please..." (and of
       the solo start, which waits for link mode 0). While the delay step
       runs, its pending set; past it, at once. */
    if (s->m_pending_steps == &s_entry_session_start_steps || s->m_pending_steps == &s_entry_solo_start_steps) {
        if (Coop_SameStep(&s->m_behavior_step, &entry_delay_steps.m_behavior_slot))
            s->m_pending_steps = &entry_player_select_intro_steps;
        else if (Coop_SameStep(&s->m_behavior_step, &s->m_pending_steps->m_behavior_slot))
            s->set_steps(&entry_player_select_intro_steps);
    }
    if (Coop_IntroScene() == 0) {
        sIntroFace = 0;
        return;
    }
    /* Top: the local figure's hand-up under the arrow once every figure
       stands (what update_player_select_intro does on a child, and the host only
       25 frames into link mode 1: Coop_HostInIntro); repeats are no-ops. The
       step's own delay is held, so it never reaches its ready / go signal
       (the course select): Coop_IntroLink leaves first. */
    if (s->m_ent_obj != 0) {
        s->m_ent_obj->walk_players_to_slots();
        s->m_ent_obj->play_select_anim_when_idle(get_local_player_id());
    }
    if (s->m_step_delay < 60)
        s->m_step_delay = 60;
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
            void *g = load_file(c == 0 ? 580 : c == 1 ? 578 : 582);
            void *q = load_file(c == 0 ? 581 : c == 1 ? 579 : 583);
            if (g != 0 && q != 0) {
                decompress_lz16(g, (u8 *)G2S_GetOBJCharPtr() + 16384);
                for (i = 0; i < 256; i++)
                    ((volatile u16 *)0x05000600)[i] = ((const u16 *)q)[i];
                *(volatile u32 *)0x04001000 &= ~0x80000000u; /* DISPCNT_SUB: no OBJ ext palettes */
                for (k = 11; k <= 20; k++)
                    for (i = 11; i <= 19; i++)
                        scr[k * 32 + i] = blank;
            }
            if (g != 0)
                deallocate(g);
            if (q != 0)
                deallocate(q);
        }
        if (scr[13 * 32 + 11] != blank)
            return; /* (not loaded: the Yoshi head stays) */
    }
    {   /* Draw it from the graph callback's slot 1: Coop_Tick runs after the
           OAM flush, and the next frame's OAM::reset would drop it. The vptr
           stays ours until ov075 is loaded again (its static init). */
        u32 **o = (u32 **)(void *)&s_entry_graph_callback;
        if (*o != &sEntryGcVt[2]) {
            for (i = 0; i < 6; i++)
                sEntryGcVt[i] = (*o)[i - 2];
            sEntryGcVt[3] = (u32)&Coop_IntroGc1;
            *o = &sEntryGcVt[2];
        }
    }
    sIntroFace = (u8)(c + 1);
}

/* The co-op lobby's link step (link_step case 3, in place of
   Coop_LobbyLink, which it runs first).
   Arrival: the second figure walks in on both consoles at about the same
   time. Coop_LobbyLink posts the player count (g_link_posted_player_count, which session
   state 1, session_seat_posted_players, seats right after this step) as soon as the guest
   is linked, which on the host is while the guest still loads; here the
   count stays 1 until the guest has been in its own lobby (phase 1) for
   COOP_JOIN_HOLD frames on the host, and on the guest for its first
   COOP_JOIN_HOLD lobby frames (its fade-in), or until the host started.
   "Touch to start" (the recruit step, update_recruit: the start icon's touch
   or START/SELECT, read the next frame from g_player_input_records) only once every
   figure stands at its slot: none held back, the seated count the posted
   one, every figure idle (movement state 0, as "YOU ARE"'s hand-up asks) and
   aimed at its slot. A press held through the gate counts only once let go.
   Guest: its lobby draws slot 0 at once in enter_recruit, in link mode 0
   (link_get_player_profile: g_player_profiles, its own profile); the host's name, which
   Coop_LobbyLink just put in g_download_play_profiles[0], is drawn over it in the same
   frame (under the scene's fade-in), then again whenever it changes. */
#include "nitro/mb/mb_internal_views.h"
#include "engine/file/archive_table.h"
extern "C" u8 g_link_posted_player_count;
extern "C" u8 g_session_player_count; /* the seated player count */
extern "C" MBUserInfo g_download_play_profiles[4];
extern dScEntry_c::VsStepSet s_entry_recruit_steps; /* recruit ("Touch to start") */
#define COOP_JOIN_HOLD 30
static dScEntry_c *sJoinScene;
static void Coop_JoinForget(void) { sJoinScene = 0; } /* (a quit: the next lobby is new, wherever it is) */
static u8 sJoinT, sJoinOk, sStartGate, sHostGone, sFriendsIn;
extern "C" void Coop_LobbyFriends(int on); /* (coop_error.cpp) */
static u16 sJoinWait; /* host: frames the guest is linked (a fallback: 10 s) */
static u8 sJoinTa[COOP_MAX_PLAYERS], sJoinOka[COOP_MAX_PLAYERS]; /* host: each guest's (by aid) */
static u16 sJoinWaita[COOP_MAX_PLAYERS];
static u32 sSlot0Sum;
extern "C" char _ZN10dScEntry_c14update_recruitEv[]; /* (ov075) */
/* Actors' numbers (unique_id, one up per actor made from 1 at boot) high
   above any plain value: the transfer tells a number from a timer, a
   counter or a coordinate only by its value (Coop_WxIsUid), and 100-300
   is a Grindel's frame counter as much as an actor's number. Coop only
   (the lobby, the session step): numbers are only compared, never shown. */
#define COOP_UID_BASE 0x3c000000u
static void Coop_UidBase(void) {
    if (fBase_c::m_root_unique_id < COOP_UID_BASE)
        fBase_c::m_root_unique_id = COOP_UID_BASE;
}
extern "C" int Coop_HostFileWait(void *scene);
extern "C" void Coop_LobbyLinkX(void) {
    dScEntry_c *s;
    const CoopPlayerState *ps;
    int i, hold, block;
    Coop_UidBase();
    if (Coop_HostFileWait(Coop_EntryScene())) /* a late guest: the host's file first (coop_save.cpp) */
        ((CoopRuntime *)g_mb_segment_buffer)->goDelay = 0;
    Coop_LobbyLink();
    s = Coop_EntryScene();
    if (s != sJoinScene) { /* a new lobby (or none) */
        sJoinScene = s;
        sJoinT = 0;
        sJoinWait = 0;
        sJoinOk = 0;
        sStartGate = 0;
        sHostGone = 0;
        sFriendsIn = 0;
        sSlot0Sum = 0;
        for (i = 0; i < COOP_MAX_PLAYERS; i++)
            sJoinTa[i] = sJoinOka[i] = 0, sJoinWaita[i] = 0;
    }
    if (s != 0) { /* update_recruit's `player_count < 4` (cmp r4, #4): a full lobby (4) skipped
                     "Touch to start" and left at once. In co-op it waits for the host's
                     touch at 4 too (#5); retail's again outside co-op (ov075 reloads it anyway) */
        volatile u32 *w = (volatile u32 *)(void *)(_ZN10dScEntry_c14update_recruitEv + 116);
        u32 want = Coop_IsActive() ? 0xe3540005u : 0xe3540004u;
        if ((*w & ~1u) == 0xe3540004u && *w != want) {
            *w = want;
            DC_FlushRange((const void *)w, 4);
            IC_InvalidateRange((void *)w, 4);
        }
    }
    if (s != 0 && !Coop_IsActive())
        Coop_LobbyFriends(0); /* (versus mode: the game's "WAITING FOR OPPONENTS...") */
    if (s == 0 || !Coop_IsActive())
        return;
    /* "WAITING FOR FRIENDS..." (coop_error.cpp), once a lobby, at its first
       recruit step (its sheets loaded by then) */
    if (!sFriendsIn && Coop_SameStep(&s->m_behavior_step, &s_entry_recruit_steps.m_behavior_slot)) {
        sFriendsIn = 1;
        Coop_LobbyFriends(1);
    }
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
        if (hold && g_link_posted_player_count > seats)
            g_link_posted_player_count = (u8)seats;
    } else {
        /* The host gone (issue #9): it went back to its title (its radio
           down) or lost the link. Its slot went to this console (the slots
           are packed from connectedMask) and the guest, whose lobby takes no
           keys, stayed there for good. Now the error screen (coop_error.cpp,
           CONNECTION LOST), as from a level (Coop_LinkLost): at once when the
           link to it is down (connectedMask 0, wireless_session.cpp
           Coop_OnConnect: the lobby's list was packed again without it, this
           console's name twice and the host's player gone, for the 120 frames
           this waited), after 120 frames of a link up but silent. Log 261:
           the mask, the link state, rxAge. */
        if (!Coop_LobbyGo() && !(Coop_PeerLinked() && (COOP_RT->connectedMask & 1))) {
            if (++sHostGone >= (COOP_RT->connectedMask & 1 ? COOP_HOST_GONE_SILENT : COOP_HOST_GONE_DOWN)) {
                const CoopRuntime *rt = COOP_RT;
                sHostGone = 0;
                Coop_Log(261, rt->connectedMask, rt->wmState, rt->rxAge);
                Coop_ErrorHostLost(); /* (coop_error.cpp: the error screen, for good) */
                return;
            }
        } else {
            sHostGone = 0;
        }
        if (!sJoinOk && (Coop_LobbyGo() || ++sJoinT >= COOP_JOIN_HOLD))
            sJoinOk = 1;
        hold = !sJoinOk;
        if (hold && g_link_posted_player_count > 1)
            g_link_posted_player_count = 1;
    }
    if (s->m_ent_obj == 0 || !Coop_SameStep(&s->m_behavior_step, &s_entry_recruit_steps.m_behavior_slot)) {
        sStartGate = 0;
        return;
    }
    /* "Touch to start" */
    block = hold || g_session_player_count != g_link_posted_player_count;
    for (i = 0; i < 4; i++) {
        VsEntryPlayer *f = &s->m_ent_obj->m_players[i];
        if (f->m_move_state != VsEntryPlayer::MOTION_IDLE || f->m_target_pos.x != s->m_ent_obj->get_standing_x(i))
            block = 1;
    }
    if (block)
        sStartGate = 1;
    else if (sStartGate && !(g_local_input_record.keys & 0x0c) && !g_local_input_record.touch.touch)
        sStartGate = 0;
    if (sStartGate)
        for (i = 0; i < 4; i++) {
            g_player_input_records[i].keys &= ~0x0c;
            g_player_input_records[i].touch.touch = 0;
        }
    /* The guest's slot 0: the host's name */
    if (!Coop_IsHost() && !Coop_LobbyGo()) {
        MBUserInfo *u = &g_download_play_profiles[0];
        ps = Coop_GetPeerState(0);
        if (ps != 0 && ps->magic != 0 && u->nameLength >= 1 && u->nameLength <= 10 &&
            u->nameLength == ps->eventParam) {
            u32 sum = u->nameLength;
            for (i = 0; i < 10; i++)
                sum = sum * 31 + u->name[i];
            if (sum != sSlot0Sum) {
                sSlot0Sum = sum;
                DialogMessage::draw_player_name_vs(0, 0, 0);
            }
        }
    }
}

/* ---- the other player's talks with a scene change at the end (log 81) ----
   The rec room's cupboard (PL_CLOSET) and a rabbit's key (OBJ_MIP_KEY) read
   the answer to their message from this console's message state
   (g_msg_choice_result, g_msg_box_open). In a session the other player's box opens
   on its own console only, so here that answer is stale (0 after any
   message without a choice) and the cupboard's 0 starts the minigame menu:
   this console left the level with it. The minigame menu and the saving
   banner belong to the talker's console. Here its talk ends as with "no", at
   the frame its console reads the answer (its box count, Coop_TalkWaiting).
   When it went to the minigames, its console's scene change ends the
   session, as for a star (Coop_StarOther). The no-control message
   (st_no_control steps 0x14/0x15: a rabbit's key, a message star) opens only
   for our own player. The other player stands still here while its box is
   up on its console. Returns 1 when the actor's update is skipped. */
#include "game/actors/object/rec_room_cupboard.h"
#include "game/actors/item/rabbit_key.h"
#include "nitro/fx/fx_types.h"
extern daPly_c::MachineState st_no_control; /* st_no_control */
extern RabbitKeyState s_mip_key_carried_state;    /* the key carried (state_carried) */
/* A yes/no NPC whose answer starts something for both players (Koopa the
   Quick RACE_NOKO 188, the racing penguin 259): while it updates, the answer
   it reads (g_msg_choice_result) is the other player's, from the lockstep record,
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
        g_save_block.file.event_flags = (g_save_block.file.event_flags & ~FILE_EVENT_LAKITU_TALK_DONE) | (sNs.keyKeep & FILE_EVENT_LAKITU_TALK_DONE);
    }
    if (sMsgSet) {
        sMsgSet = 0;
        if (g_msg_box_open == sMsgPut)
            g_msg_box_open = sMsgKeep;
    }
    if (sAnsSet & 4) { /* the other's talk bit, hidden from our pause check (Coop_NsStep) */
        sAnsSet &= ~4;
        g_next_actor_update_mask |= ACTOR_UPDATE_MASK_TALK;
        g_actor_update_mask |= ACTOR_UPDATE_MASK_TALK;
    }
    if (sAnsSet & 2) { /* an NPC's talk with the other player: our camera, its step (coop_talk.cpp) */
        sAnsSet &= ~2;
        Coop_TkAfter();
    }
    if (!sAnsSet)
        return;
    sAnsSet = 0;
    if (g_msg_choice_result == sAnsPut)
        g_msg_choice_result = sAnsKeep;
}
/* (bit 1 of sAnsSet: the ITCM gate of Coop_AnsRestore unchanged) */
static void Coop_TkLater(void) { sAnsSet |= 2; }
static void Coop_OtherAnswer(dActor_c *a) {
    daPly_c *q = 0;
    int slot;
    if (a->actor_id_value != 188 && a->actor_id_value != 259)
        return;
    for (slot = 1; slot < COOP_MAX_PLAYERS; slot++) { /* (the other player talking to it) */
        q = g_players[slot];
        if (q != 0 && (dActor_c *)q->m_talk_actor == a && q->get_talk_state() == 2)
            break;
    }
    if (slot >= COOP_MAX_PLAYERS)
        return;
    sAnsKeep = g_msg_choice_result;
    sAnsPut = sNs.ansNow[slot];
    g_msg_choice_result = sAnsPut;
    sAnsSet = 1;
    Coop_Log(81, sNs.F, 2, sAnsPut);
}
/* ---- bosses (King Whomp, Big Boo and the Boos, Bowser) ----
   While one of them updates, it sees the same world on both consoles:
   - "a message box is open" (g_msg_box_open, this console's own box) becomes
     its talker's box as the lockstep has it: up from its talk's step 2 until
     its closed-box count moves (Coop_TalkWaiting), for either player;
   - the camera easing it waits on (camera_ease_out_toward, the local camera, behind a
     different player on each console) reports "arrived" at once.
   The Whomps' player list (filled once at their init_resources, before the
   session) is refilled every frame by aid. No session starts during a boss
   fight (its music on layer 3): the newcomer's boss would be a fresh one. */
#include "game/actors/enemy/whomp.h"
extern daPly_c::MachineState st_talk; /* st_talk */
/* (out of ITCM: Coop_NsCull asks only for its own IDs, sNsOwn) */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int Coop_IsBoss(int id) {
    return id == PROFILE_BATANKING || id == PROFILE_TERESA || id == PROFILE_BOSS_TERESA || id == PROFILE_T_BASKET || id == PROFILE_KOOPA;
}
#pragma section ITCM end
#if COOP_FIX_TRSPOSE
#include "game/actors/enemy/boo.h"
#include "game/actor/enemy_defeat_ids.h"
#define COOP_TRS_DYING 3       /* boo.cpp's BOO_STATE_DYING: drawn without the animation */
#define COOP_TRS_MIN_OPACITY 8 /* boo.cpp's TRS_MIN_VISIBLE_OPACITY: not drawn below */
/* A Boo's pose as its render would leave it (daTrs_c::render's gates, the
   same frame): before its update, so update_clsn_offset reads the same root
   matrix on every console, drawn here or not (COOP_FIX_TRSPOSE). Where this
   console draws it the render makes the same one again. */
static void Coop_TrsPose(dActor_c *a) {
    daTrs_c *t = (daTrs_c *)a;
    if ((a->actor_id_value != PROFILE_TERESA && a->actor_id_value != PROFILE_BOSS_TERESA) || (a->m_flags & MFLAG_YOSHI_MOUTH_B) ||
        !t->m_boo_flags.visible || t->m_opacity < COOP_TRS_MIN_OPACITY ||
        (t->m_death_state != ENEMY_DEATH_INVINCIBLE_CHAR && t->m_state == COOP_TRS_DYING))
        return;
    t->m_anm_model.update_verts();
}
#endif
static void Coop_BossView(dActor_c *a) {
    int i;
    if (!Coop_IsBoss(a->actor_id_value))
        return;
#if COOP_FIX_TRSPOSE
    Coop_TrsPose(a);
#endif
    sLogic = a;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = Coop_SesPly(i);
        if (p == 0 || (dActor_c *)p->m_talk_actor != a || (u32)p->m_state != (u32)&st_talk)
            continue;
        sMsgKeep = g_msg_box_open;
        sMsgPut = (u8)(p->m_state_step == 2 && Coop_TalkWaiting(p));
        g_msg_box_open = sMsgPut;
        sMsgSet = 1;
        return;
    }
}
static void Coop_WhompPlayers(dActor_c *a) {
    daBtn_c *w = (daBtn_c *)a;
    int me = Coop_GetLocalAid() & 1, aid;
    if (!sFour) {
        w->m_players[me] = g_players[0];
        w->m_players[me ^ 1] = Coop_NativeRunning() ? g_players[1] : 0;
        return;
    }
    for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) { /* by aid: the session's players, the same list everywhere */
        int slot = Coop_SlotOfAid(aid);
        w->m_players[aid] = aid == Coop_GetLocalAid() ? g_players[0]
                           : Coop_NativeRunning() && Coop_NsMemOf(slot) != 0 ? g_players[slot] : 0;
    }
}
extern "C" char _ZN5Audio25load_and_set_music_layer3Ej[];
static int Coop_BossOn(void) { /* its first ldr rX, [pc, #n] names s_layer3_music */
    const u32 *f = (const u32 *)(void *)_ZN5Audio25load_and_set_music_layer3Ej;
    if ((f[0] & 0xffff0000u) != 0xe59f0000u)
        return 0;
    return **(volatile s32 **)((const u8 *)f + 8 + (f[0] & 0xfff)) >= 0;
}
#if !COOP_PERF /* (the diagnostic build's timers: no room) */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
#endif
extern "C" void Coop_AfterBehavior(fBase_c *b, u32 vf_success) {
    (void)b; (void)vf_success; /* (fBase_c's own is empty) */
#if COOP_FIX_WATERH
    if ((void *)b == sWhCur)
        Coop_WhOut();
#endif
    Coop_AnsRestore();
    COOP_RNG_BACK();
#if COOP_PERF
    if (b == sAcCur && b->actor_id_value < COOP_ACN) {
        u16 t = (u16)(OS_GetTickLo() - sAcT0);
        sAcE[b->actor_id_value] += t;
        sAcN[b->actor_id_value]++;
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
   adventure from here, as "practice alone"). A guest (its progress is the
   host's file) gets the error screen at once (coop_error.cpp, CONNECTION
   LOST: v1.3.4; it went back to the title on A before). */
extern "C" u8 g_msg_box_open, g_msg_closing; /* a message up; its close request */
extern "C" s16 g_current_msg_id;
extern "C" void Coop_StopX(void);
extern "C" int Coop_PeerLinked(void);
static u16 sLostN;
static u8 sLostA;
static void Coop_LinkLost(void) {
    u16 k;
    if (g_msg_box_open == 0 || (g_current_msg_id != COOP_MSG_HOST && g_current_msg_id != COOP_MSG_GUEST) ||
        Coop_PeerLinked()) {
        sLostN = 0;
        sLostA = 1;
        return;
    }
    if (g_current_msg_id == COOP_MSG_GUEST)
        Coop_ErrorHostLost(); /* the host gone: the error screen (coop_error.cpp), for good */
    if (sLostN < 65535)
        sLostN++; /* (two calls a frame: the player's and the HUD's updates) */
    k = PAD_Read();
    if (!(k & PAD_BUTTON_A)) {
        sLostA = 0;
        return;
    }
    if (sLostA || sLostN < 180)
        return; /* (A held from before the box, or the box just up) */
    sLostA = 1;
    Coop_Log(255, 3, g_current_msg_id, 0);
    g_msg_closing = 1; /* the box closes (update_window: the actors run again) */
    Coop_StopX(); /* (the host's box: a guest left above) */
}
/* A guest that found a host of another version (coop_four.cpp
   Coop_HostVerOk: not joined) leaves its "LOADING GAME DATA..." for the
   error screen (coop_error.cpp: both versions), once that scene's load is
   done (its job mounts the 2D archive the screen's fonts come from, and
   fills the heap the scene keeps). Each console needs the same version. */
extern "C" int Coop_VerBad(void);
extern "C" u16 Coop_VerHost(void);
extern "C" int async_job_is_done(void);
extern mHeap::Heap_t *g_sound_memory_heap;
extern "C" void Coop_ErrorVersion(u16 host);
extern "C" void Coop_VerSignal(void) {
    if (Coop_VerBad() && g_sound_memory_heap != 0 && async_job_is_done())
        Coop_ErrorVersion(Coop_VerHost());
}
void Coop_TickOutside(void) {
    if (!Coop_NativeRunning())
        Coop_Tick();
    Coop_LinkLost();
}
#if !COOP_PERF /* (the diagnostic build's timers: no room) */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
#endif
extern "C" void Coop_AfterRender(fBase_c *b, u32 vf_success) {
    (void)b; (void)vf_success; /* (fBase_c's own is empty) */
#if COOP_PERF
    if (b == sAcRCur && b->actor_id_value < COOP_ACN)
        sAcD[b->actor_id_value] += (u16)(OS_GetTickLo() - sAcR0);
    sAcRCur = 0;
#endif
}
#if !COOP_PERF /* (the diagnostic build's timers: no room) */
#pragma section ITCM end
#endif
static int Coop_OtherBoxUp(daPly_c *q) {
    return (u32)q->m_state == (u32)&st_no_control && (q->m_state_step != 21 || Coop_TalkWaiting(q));
}
static int Coop_OtherTalk(dActor_c *a) {
    daPly_c *q = Coop_OtherSlot(a) ? (daPly_c *)a : 0;
    int j, k;
    if (q != 0) { /* its no-control message */
        if ((u32)q->m_state != (u32)&st_no_control)
            return 0;
        if (q->m_state_step == 20) { /* open_no_control_message: on its console only */
            Coop_TalkOpened(q);
            q->m_state_step = 21;
        }
        if (q->m_state_step != 21 || !Coop_TalkWaiting(q))
            return 0; /* wait_no_control_message: on with its anim */
        q->md_cc_ac_pos_c.clear();
        q->m_attack_clsn.clear();
        q->update_player_matrices();
        return 1;
    }
    if (a->actor_id_value == 182) { /* PL_CLOSET */
        daObjCloset_c *c = (daObjCloset_c *)a;
        daPly_c *t = c->m_talking_player;
        if (!Coop_OtherSlot(t))
            return 0;
        k = t->get_talk_state();
        if (k == 0 || k == 1)
            return 0; /* it turns to the cupboard, then its message */
        if (c->mMessageID == 2825) {
            t->has_finished_talking(); /* step 3 to 4, as its "no" there */
            DialogMessage::end_talk();      /* the music prepare_talk lowered here */
        }
        c->m_talking_player = 0;
        c->m_sound_started = 0;
        for (j = 0; j < 5; j++) { /* the rest of Behavior: the five cylinders */
            FxVec3 cp = c->m_pos;
            s16 side = (s16)(c->m_angle.y + DEG(90));
            s32 dist = ((2 - j) * 100) << 12;
            cp.x += FX_MUL(FX_SinIdx((u16)side >> 4), dist);
            cp.z += FX_MUL(FX_CosIdx((u16)side >> 4), dist);
            c->m_colliders[j].pos = cp;
            c->m_colliders[j].clear();
            c->m_colliders[j].refresh_frame();
        }
        Coop_Log(81, sNs.F, 0, k);
        return 1;
    }
    if (a->actor_id_value == 229) { /* OBJ_MIP_KEY */
        daObj_Mip_Key_c *m = (daObj_Mip_Key_c *)a;
        k = m->m_talk_state;
        q = Coop_OtherSlot(m->m_player) ? m->m_player : 0;
        if (q == 0)
            return 0;
        /* 0 and 6 fall into the answer once their jingle has started */
        if (m->m_state != &s_mip_key_carried_state || m->m_player != q || (k != 0 && k != 1 && k != 2 && k != 3 && k != 6))
            return 0;
        if (Coop_OtherBoxUp(q))
            return 1; /* above it while its box is up */
        q->m_state_flags &= ~PLAYER_SF_HELD_BY_MESSAGE; /* finish_conversation, without our camera */
        m->mark_for_destruction();
        Coop_Log(81, sNs.F, 1, k);
        return 1;
    }
    return 0;
}

/* ---- the other player's voice (log 84) ----
   A character's voice clips (NCS_SEQARC_VOICE, one sound player each) need
   its two wave archives in the sound heap, NCS_WAVE_SE_VOICE_x and _x_MG
   (group 0x30 + character; the banks are resident): with one missing the
   clip does not start (snd_arc_player_start_seq_arc). play_character_sound loads this
   console's player's only (sound_load_voice_group: heap back to level s_heap_state_before_voices,
   the group, level s_heap_state_after_voices), so the other's voice was silent unless
   it was the same character. In a session ours is loaded, then the other's
   archives above it, _MG first (alone, its "_M" bank's clips play: the
   jumps, big hurts, falls), each only while the sound heap keeps room for
   the largest character music group, which sound_load_group_above_voices loads later above
   level s_heap_state_after_voices: that level is moved over them, so those loads keep
   them. Same character: nothing to add (one sound player: one clip at a
   time). The biggest level groups (NCS_GRP_CASTLE, _SAMUI, _CHIBIDEKA,
   _EX_MARIO) leave room for the _MG one alone with most pairs. */
#include "engine/watchdog/hang_detector.h"
struct SndHeap;
extern struct SndHeap *s_snd_heap;
extern int s_heap_state_after_voices;
extern u8 s_player_voice_group;
void sound_load_voice_group(void *g);
extern "C" {
int link_is_not_host(void);
int NNS_SndArcLoadWaveArc(u32 id, struct SndHeap *heap); /* a wave archive by id, once */
s32 NNS_SndHeapSaveState(struct SndHeap *heap);
void NNS_SndHeapLoadState(struct SndHeap *heap, int level);
u32 NNS_SndHeapGetFreeSize(struct SndHeap *heap);
void *NNS_SndArcGetGroupInfo(int id);      /* u32 count, then {u8 kind (2: wave archive), 3 u8, u32 id} */
void *NNS_SndArcGetWaveArcInfo(int id);    /* u32 sound_file_id */
void *NNS_SndArcGetFileAddress(u32 sound_file_id);
int NNS_SndArcGetFileSize(u32 sound_file_id);
}
/* The sound heap a wave archive still takes (NNSi_SndArcLoadFile's block), 0 once in. */
static u32 Coop_WarNeed(u32 id) {
    const u32 *w = (const u32 *)NNS_SndArcGetWaveArcInfo((int)id);
    if (w == 0)
        return 0x100000;
    if (NNS_SndArcGetFileAddress(*w) != 0)
        return 0;
    return (((u32)NNS_SndArcGetFileSize(*w) + 63) & ~0x1fu) + 32;
}
static u32 Coop_GroupNeed(int g) {
    const u32 *l = (const u32 *)NNS_SndArcGetGroupInfo(g);
    u32 i, n = 0;
    if (l != 0)
        for (i = 0; i < l[0]; i++)
            if ((l[1 + i * 2] & U8_MAX) == 2)
                n += Coop_WarNeed(l[2 + i * 2]);
    return n;
}
/* The heap level sound_load_voice_group left right above our group (its
   s_heap_state_after_voices, before the other's voice went on it) and that group:
   while ours is still in, the other's voice is swapped above it alone. */
static s16 sVoLvl = -1;
static u8 sVoG;
static u32 sVoTry; /* the last read's (voices wanted, heap state, sVoLvl): a voice that only partly fits is not read again for the same ones */
static u32 Coop_VoKey(const int *pcs, int np) {
    u32 m = 0;
    int j;
    for (j = 0; j < np; j++)
        m |= 1u << pcs[j];
    return m | (u32)(u16)s_heap_state_after_voices << 8 | (u32)(u16)sVoLvl << 20 | 0x80000000u;
}
/* The other's character (m_character & 3) for its voice: its player, else
   its last state (a level load, before it is spawned); -1: none. */
static int Coop_VoPeer(void) {
    daPly_c *me = g_players[0], *o = g_players[1];
    const CoopPlayerState *ps;
    if (o != 0 && o != me)
        return o->m_character & 3;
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
        if (c >= 0 && 48 + c != g)
            pcs[n++] = c;
        return n;
    }
    if (!Coop_NativeRunning()) {
        /* no session (the level load's call): every linked console's
           character, as the 2-player mode has its one, so a meeting finds
           their voices in. Read at the meeting instead (Coop_VoiceSync) the
           archives cost a 4-player arrival 70-115 % of a frame (log 202) */
        const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
        int a;
        if (rt == 0 || !Coop_PeerLinked())
            return 0;
        for (a = 0; a < COOP_MAX_PLAYERS; a++) {
            const CoopPlayerState *ps;
            if (a == rt->localAid || !((rt->connectedMask >> a) & 1) || (ps = Coop_GetPeerState(a)) == 0 ||
                ps->magic == 0 || 48 + (c = ps->hatCharacter & 3) == g)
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
        if (q == 0 || q == g_players[0] || 48 + (c = q->m_character & 3) == g)
            continue;
        for (j = 0; j < n && pcs[j] != c; j++)
            ;
        if (j == n)
            pcs[n++] = c;
    }
    return n;
}
/* daPly_c::play_character_sound's sound_load_voice_group (any player's: set_real_character).
   In the co-op: always ours, read again only when it is not in (a level
   load, our own character change); then the other's voice when missing.
   The level load's call (player 0's init_resources) loads the other's too,
   behind the loading screen, so a meeting finds it in (Coop_VoiceSync). */
void Coop_VoiceGroup(void *g) {
    daPly_c *me = g_players[0];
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
        g = (void *)(48 + (me->m_character & 3)); /* s_character_sound_groups: always ours */
    if (co && link_is_not_host() == 0 && sVoLvl > 0 && sVoG == (u8)(int)g && s_player_voice_group == sVoG &&
        s_heap_state_after_voices >= sVoLvl && Coop_GroupNeed((int)g) == 0) {
        np = Coop_VoPeers(pcs, (int)g);
        for (j = 0; j < np && Coop_GroupNeed(48 + pcs[j]) == 0; j++)
            ;
        if (j == np || sVoTry == Coop_VoKey(pcs, np))
            return; /* all in (or read already for the same voices, as far as it fit): nothing read, the music above kept */
        NNS_SndHeapLoadState(s_snd_heap, sVoLvl); /* the other's old voice and the music only */
        s_heap_state_after_voices = sVoLvl;
    } else {
        sound_load_voice_group(g);
        sVoTry = 0;
        sVoLvl = (s16)s_heap_state_after_voices;
        sVoG = (u8)(int)g;
        full = 1;
        if (!co || link_is_not_host() != 0 || s_player_voice_group != sVoG)
            return;
        np = Coop_VoPeers(pcs, (int)g);
        if (np == 0) {
            COOP_VO_T(1000);
            return;
        }
    }
    for (i = 52; i < 56; i++) { /* NCS_GRP_CHARBGM_*: room for the largest */
        n = Coop_GroupNeed(i);
        if (n > res)
            res = n;
    }
    res += FX32_CONST(0.0625); /* the level record and section NNS_SndHeapSaveState adds */
    for (j = 0; j < np; j++) { /* each other's voice in turn, while there is room */
        og = 48 + pcs[j];
        l = (const u32 *)NNS_SndArcGetGroupInfo(og);
        if (l == 0)
            continue;
        for (i = (int)l[0] - 1; i >= 0; i--) {
            if ((l[1 + i * 2] & U8_MAX) != 2 || (n = Coop_WarNeed(l[2 + i * 2])) == 0)
                continue;
            if (n + res > NNS_SndHeapGetFreeSize(s_snd_heap))
                break;
            s = watchdog_suspend(&g_watchdog); /* as load_sound_group loads a group */
            n = (u32)NNS_SndArcLoadWaveArc(l[2 + i * 2], s_snd_heap);
            watchdog_reset_base(&g_watchdog);
            watchdog_set_suspended(&g_watchdog, s);
            if (n == 0)
                break;
            k++;
        }
        if (i >= 0)
            break; /* no room left (or a load failed): the next ones neither */
    }
    if (k != 0 && (s = NNS_SndHeapSaveState(s_snd_heap)) >= 0)
        s_heap_state_after_voices = s;
    sVoTry = Coop_VoKey(pcs, np);
    Coop_Log(84, sNs.F, og * 10 + k, (int)(NNS_SndHeapGetFreeSize(s_snd_heap) >> 10));
    COOP_VO_T(full * 1000 + og * 10 + k); /* (log 35, perf: 1xxx ours read again too) */
#undef COOP_VO_T
}
/* A session starts (Coop_NsSpawn): the other's voice, unless ours is not
   loaded (as retail there) or its is already in (the level load's). Only
   its archives and the music are read: ours stays. */
static void Coop_VoiceSync(void) {
    daPly_c *me = g_players[0], *o = g_players[1];
    if (sFour) { /* (any session player's voice still missing) */
        int pcs[3], np, j;
        if (me == 0 || s_player_voice_group != 48 + (me->m_character & 3))
            return;
        np = Coop_VoPeers(pcs, s_player_voice_group);
        for (j = 0; j < np && Coop_GroupNeed(48 + pcs[j]) == 0; j++)
            ;
        if (j == np || sVoTry == Coop_VoKey(pcs, np))
            return;
    } else if (me == 0 || o == 0 || s_player_voice_group != 48 + (me->m_character & 3) ||
        (o->m_character & 3) == (me->m_character & 3) || Coop_GroupNeed(48 + (o->m_character & 3)) == 0)
        return;
    me->play_character_sound();  /* Coop_VoiceGroup: its, above ours */
    Coop_OurCharBgm(); /* the character music above them again */
}

/* A save on one console saves the other too (its file got our words already):
   the message box save (0x295 at its frame 60) or the course-clear save
   (s_save_menu_timer set to 120) bump ptPad. A new peer ptPad saves our file
   2 s later at the earliest, then only once no lockstep frame can be held
   by the EEPROM write (no session, or our exit queued: the session ends
   there), ~1-2 min at the latest. Only the file record: the other's save
   changes nothing else (not the mini-game block). dc[4]: ticks pending + 1.
   A guest's console writes nothing (its file is the host's: coop_save.cpp);
   its own saves bump ptPad there, so the host saves.
   With coop_save.cpp's writer on, the 2 s are the only wait. */
#include "engine/save/save_file.h"
extern "C" int Coop_SaveBg(void);
extern "C" int Coop_SvLentNow(void);
extern "C" s16 g_current_msg_id;
extern "C" u8 g_msg_auto_close_timer;
extern "C" u8 s_save_menu_timer;
extern "C" void Coop_SaveSync(u8 *mine, u8 peer, int inStage) {
    CoopSync *sy = Coop_GetSync();
    u8 t = s_save_menu_timer;
    u16 w;
    {   /* every other console's count, not one's (2 to 4 players): their sum moves when one does */
        const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
        int a;
        if (rt != 0 && rt->four) {
            peer = 0;
            for (a = 0; a < COOP_MAX_PLAYERS; a++)
                if (a != rt->localAid && (rt->connectedMask >> a) & 1)
                    peer = (u8)(peer + rt->peers[a].ptPad);
        }
    }
    if ((g_current_msg_id == 661 && g_msg_auto_close_timer == 60) || (t == 120 && sy->pad5 != 120))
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
    if (w < 65535)
        sy->dc[4] = ++w;
    if (w <= 120 || (Coop_NativeRunning() && g_next_sublevel < 0 && w <= 3600 && !Coop_SaveBg()))
        return; /* (Coop_SaveBg: written by coop_save.cpp's thread, held nowhere) */
    sy->dc[4] = 0;
    if (!Coop_SvLentNow()) /* (a guest's copy of the host's file: the host's console has it, issue #10) */
        SaveImage::save_file(g_save_block.active_file, &g_save_block.file);
    Coop_Log(29, sNs.F, w, Coop_NativeRunning() + 2 * Coop_SvLentNow()); /* the mirror save: ticks waited, in a session (+2: a guest, not written) */
}

/* The main menu without "Adventure" (the solo story: item 0). Its button is
   already gone from the screen and from the stylus (mods/dsmt_item_view.cpp:
   layout y 0x1c0, below the screen; hit box 1 empty), which leaves HOST
   (item 1, the old VS) and JOIN (item 2, the old Rec Room), x 0x40 and 0xc0,
   and the corner button above them (item 7). The d-pad cursor still went
   there: ov007's cursor_next_state moves 1 -> 0 on right and 2 -> 0 on left,
   its first press from the parked cursor (cursor_update_parked) asks for 0,
   and down from item 7 goes back to the last one. Every frame, right after
   the menu's frame (menu_update, which leaves the request for the
   next frame's tick in the cursor's state machine), a request for 0 becomes
   the other co-op button, so left/right swap HOST and JOIN, and a cursor
   that still sits on 0 goes to HOST. A confirm (A/START) on HOST or JOIN
   is a touch at that button (cursor_touch_item), as before.
   No solo start either: a file picked outside the co-op save selector
   (results 3..5 without the green mode) starts as the co-op host. */
#include "menu/core/menu_state.h"
extern void *s_cursor; /* ov007's Ov007Cursor (unit020b2cdc): its first word is its state machine */
static int Coop_MenuNoSolo(int result) {
    MenuMenuState *cs;
    if (s_cursor != 0 && (cs = *(MenuMenuState **)s_cursor) != 0) {
        if (cs->requested_state == 0)
            cs->requested_state = cs->current_state == 1 ? 2 : 1;
        else if (cs->current_state == 0 && cs->requested_state == -1)
            cs->requested_state = 1;
    }
    if ((unsigned)(result - 3) <= 2 && !Coop_IsActive() && !Coop_IsSaveSelectGreen())
        Coop_SetSaveSelectGreen(1);
    return result;
}

/* ---- character caps: the same on every console ----
   A cap lying in a level (OBJ_MARIO_CAP, or the one a Goomba/Boo wears) is
   dormant -- not drawn, not touchable, no map icon -- until the cap-icon
   manager (CapIconMgr, ov001; mods/CapIconMgr.cpp) sets its node's "real"
   bit. Retail asks one player, g_players[0]: its character's list is never
   dispatched (cap_icon_mgr_should_dispatch), the cap it wears is not committed
   (ShouldCommit), and while it has no cap only its own shows (DispatchNoCap).
   Under co-op g_players[0] is this console's player: each console showed the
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
#include "menu/hud/cap_icon_manager.h"
#include "game/actors/item/cap.h"
void cap_icon_mgr_set_map_icon_shown(dCapIcon_c *icon, int shown);
void cap_icon_mgr_dispatch(void);
void cap_icon_mgr_dispatch_no_cap(void);
extern "C" void cap_icon_mgr_dispatch_vs(void);
extern unsigned char g_show_touch_screen_arrows;
/* the character the dispatchers see: the one every player of the level is
   (wearing its own cap), else 3 (neutral) */
static u8 sCapAs = 255;
static u8 Coop_CapAs(void) {
    int i, c = -1;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = g_players[i];
        if (p == 0 || (i != 0 && !(Coop_NativeRunning() && Coop_NsHasSlot(i))))
            continue;
        if (p->m_character > 2 || p->has_no_cap() || (int)(p->create_param & PLAYER_PARAM_CHAR_MASK) != p->m_character)
            return 3;
        if (c >= 0 && c != p->m_character)
            return 3;
        c = p->m_character;
    }
    return c < 0 ? 3 : (u8)c;
}
static u16 Coop_CapCollecting(void) {
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = g_players[i];
        if (p != 0 && (i == 0 || Coop_NativeRunning()) && p->is_collecting_cap())
            return 1; /* m_cap_flags 1: is_collecting_cap */
    }
    return 0;
}
/* cap_icon_mgr_update (dScStage_c::render, every frame) */
extern "C" void Coop_CapTick(void) {
    daPly_c *player = g_players[0];
    int i;
    if (g_cap_icon_flash_timer != 0) { /* the map icon's blink after a commit: as retail */
        g_cap_icon_flash_timer -= 1;
        for (i = 0; i < 3; i++) {
            dCapIcon_c *node = g_cap_icon_list_heads[i];
            while (node) {
                if (node->m_slot != -1 && node->m_flash_frames != 0) {
                    int frames;
                    node->m_flash_frames -= 1;
                    frames = node->m_flash_frames;
                    if (frames == 0)
                        cap_icon_mgr_set_map_icon_shown(node, 1);
                    else if (frames % 10 == 0)
                        cap_icon_mgr_set_map_icon_shown(node, ((frames / 10) & 1) == 0);
                }
                node = node->m_next;
            }
        }
        if (g_cap_icon_flash_timer == 0)
            g_show_touch_screen_arrows = 0;
    }
    if (g_game_mode == 1) {
        cap_icon_mgr_dispatch_vs();
        return;
    }
    if (!Coop_IsActive() && player->has_no_cap() && !player->is_collecting_cap()) {
        cap_icon_mgr_dispatch_no_cap();
        g_cap_icon_dispatch_locked = 1;
        return;
    }
    for (i = 0; i < 3; i++) {
        if (g_cap_icon_dispatch_flags[i] & 2)
            g_cap_icon_dispatch_flags[i] &= ~3;
    }
    if (Coop_IsActive() && player != 0) {
        u32 pa = player->create_param;
        u8 ch = player->m_character;
        u16 cf = player->m_cap_flags;
        u16 any = Coop_CapCollecting();
        u8 as = Coop_CapAs();
        if (as != sCapAs) { /* other players: every list looked at again (one set aside would stay so) */
            if (sCapAs != 255)
                for (i = 0; i < 3; i++) {
                    g_cap_icon_request_flags[i] &= ~3;
                    g_cap_icon_dispatch_flags[i] &= ~3;
                }
            sCapAs = as;
        }
        player->m_character = as; /* only read by the dispatchers, put back below */
        player->create_param = as;
        player->m_cap_flags = any;
        cap_icon_mgr_dispatch();
        player->m_character = ch;
        player->create_param = pa;
        player->m_cap_flags = cf;
    } else {
        cap_icon_mgr_dispatch();
    }
    g_cap_icon_dispatch_locked = 0;
}
/* Who may not take a cap: a player with no cap, every one but its own (as
   retail shows it); a player's lost cap is for that player only. A player
   may take its own character's cap (it is there for another one). */
static int Coop_CapRefused(daPly_c *p, int c) {
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS && Coop_NativeRunning(); i++) {
        daPly_c *q = g_players[i];
        if (q != 0 && q != p && q->m_character == c && q->has_no_cap() && (!sFour || Coop_NsHasSlot(i)))
            return 1;
    }
    if (p->has_no_cap())
        return c != p->m_character;
    /* Issues #14, #15: wearing that very cap already (a Yoshi who took Mario's
       is Mario now: create_param, not m_character). Retail keeps such a cap dormant;
       taken, a respawning cap came back inside the player, taken again, and
       the cap grab never ended (BBH, THI). */
    return (int)(p->create_param & PLAYER_PARAM_CHAR_MASK) == c;
}
/* Before a cap's update (Coop_NsCull): check_touch takes the touch dCc_c::process
   left in its collider (the toucher's unique_id), so a touch by a player that
   may not take it is dropped there. A level cap once taken is gone from the
   death table row too (retail only mark_for_destruction's it), so the other
   console's copy goes as well when they meet (Coop_GoneApply). */
static void Coop_CapGate(dActor_c *a) {
    daObjMarioCap_c *cap = (daObjMarioCap_c *)a;
    u32 who = cap->md_cc_ac_c.other_owner;
    int i;
    if (!Coop_IsActive() || g_game_mode == 1)
        return;
    if (cap->m_taken && cap->m_type != daObjMarioCap_c::TYPE_RESPAWNING &&
        a->m_death_table_id >= 0 && a->m_death_table_id < 512)
        Coop_GoneRow()[a->m_death_table_id >> 5] |= 1u << (a->m_death_table_id & 31);
    if (who == 0 || (unsigned)(cap->m_type - 6) <= 3) /* vanish / metal: for anyone */
        return;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = g_players[i];
        if (p != 0 && p->unique_id == who) {
            if (Coop_CapRefused(p, cap->m_model_index))
                cap->md_cc_ac_c.other_owner = 0;
            return;
        }
    }
}
#if COOP_FIX_FLOWER
/* The mirror room's flowers (the castle's upper floor; create_param
   COOP_FLOWER_LUIGI, they never go): retail makes them only for Luigi, its
   nearest player when they are made (daObjPowerUpItem_c::init_resources),
   so no one else ever touches them. In a session every console has them
   (made where Luigi was nearest, or by the world transfer), and Mario's
   balloon there (its music, which the castle does not load) froze the game
   on every console (issue #24). A touch by any other character is dropped,
   as Coop_CapGate's (check_pickup reads the toucher from the collider). */
#include "game/actors/item/power_flower.h"
#define COOP_FLOWER_LUIGI U16_MAX /* (power_flower.cpp FLOWER_PARAM_PERSISTENT) */
static void Coop_FlowerGate(dActor_c *a) {
    daObjPowerUpItem_c *f = (daObjPowerUpItem_c *)a;
    u32 who = f->md_cc_ac_c.other_owner;
    int i;
    if (!Coop_IsActive() || g_game_mode == 1 || who == 0 || a->create_param != COOP_FLOWER_LUIGI)
        return;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = g_players[i];
        if (p != 0 && p->unique_id == who) {
            if ((p->create_param & PLAYER_PARAM_CHAR_MASK) != PLAYER_CHAR_LUIGI)
                f->md_cc_ac_c.other_owner = 0;
            return;
        }
    }
}
#endif

/* The cap manager's per-frame tick (ov001, called from the stage's Render)
   goes to Coop_CapTick: its first two words become ldr pc,[pc,#-4] and its
   address, in the stage only (ov000 shares that RAM elsewhere), again after
   each load of ov001. (A mods/ copy of CapIconMgr.cpp broke the boot.) */
void cap_icon_mgr_update(void);
/* A Goomba or Boo wearing a cap (dCapEnemy_c) is not made when its cap is the
   nearest player's character (destroy_if_cap_not_needed): in co-op every cap is
   there, as the caps on the ground (Coop_CapTick); who may take it is
   decided at the pickup (Coop_CapGate). The arm9 function is sent here once. */
#include "game/actor/capturable_enemy.h"
extern "C" char _ZN11dCapEnemy_c25destroy_if_cap_not_neededEv[];
extern "C" int Coop_CapNeeded(dCapEnemy_c *e) {
    daPly_c *p;
    if (e->m_cap_id >= 6 || g_game_mode == 1 || Coop_IsActive())
        return 1;
    p = (daPly_c *)e->closest_player();
    if (p != 0 && e->m_cap_id != p->m_character)
        return 1;
    e->unlink_cap_icon();
    return 0;
}
static void Coop_CapEnemyHook(void) {
    volatile u32 *f = (volatile u32 *)(void *)_ZN11dCapEnemy_c25destroy_if_cap_not_neededEv;
    if (f[0] == 0xe51ff004u)
        return;
    f[0] = 0xe51ff004u; /* ldr pc, [pc, #-4] */
    f[1] = (u32)(void *)&Coop_CapNeeded;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
#if COOP_FIX_EATNOCTL
/* (issue #19) daPly_c::try_swallow_player: no swallowing (and no cap taken)
   of a player out of its own control: in a key's or a star's dance, a
   message, a door (a key door's unlock: st_no_control), a warp, a cannon,
   a death. Swallowed in the key's dance,
   its camera and freeze never ended: both players stuck for good. The same
   on every console (the player's state, the lockstep's). */
extern daPly_c::MachineState st_no_control, st_talk, st_level_enter, st_teleport, st_cannon;
extern daPly_c::MachineState st_dead_hit, st_dead_pit, st_respawn;
extern "C" int Coop_EatRefused(daPly_c *o) {
    u32 st = (u32)o->m_state;
    if (!Coop_IsActive())
        return 0;
    return st == (u32)&st_no_control || st == (u32)&st_talk || st == (u32)&st_level_enter ||
           st == (u32)&st_teleport || st == (u32)&st_cannon || st == (u32)&st_dead_hit || st == (u32)&st_dead_pit ||
           st == (u32)&st_respawn;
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
extern "C" char _ZN8dActor_c14closest_playerEv[];
extern "C" char _ZN8dActor_c25closest_non_vanish_playerEv[];
extern daPly_c *g_closest_player_cache, *g_farthest_player_cache;
extern "C" int g_farthest_player_dist, g_closest_player_dist;
#include "msl/msl_core.h"
static daPly_c *Coop_ClosestAll(dActor_c *a, int novanish, const u8 *scan);
static const u8 sScanId[4] = {0, 1, 2, 3}; /* no session: slot order */
/* vec3_dist's square: the same s32 differences, the same 64-bit wrap */
static inline u64 Coop_Sq(const FxVec3 *a, const FxVec3 *b) {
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
   g_farthest_player_cache, g_closest_player_cache) and the same calls for the rest:
   Coop_ClosestAll (scan: the copy or sScanId), Coop_ClosestN (lzOn 0 first;
   mwcc's arguments: sn's low word in r3, its high word and sf on the stack).
   Frame: [sp] the call's words, +12 pl[4], +28 sq[4] (low, high), +60 a,
   +64 novanish. */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
extern "C" asm daPly_c *Coop_ClosestA(dActor_c *a, int novanish) {
    ldr     r2, =g_closest_player_cache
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
    ldr     r11, =g_players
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
    ldr     r8, =g_farthest_player_cache
    str     r7, [r8]
    ldr     r8, =g_closest_player_cache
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
    if (g_closest_player_cache != 0)
        return g_closest_player_cache;
    scan = Coop_NativeRunning() ? COOP_HOT.scan : sScanId; /* (aid i's player: g_players[scan[i]]) */
    c = 0;
    for (i = 0; i < 4; i++) {
        daPly_c *p = g_players[scan[i]];
        u64 s;
        u32 sl = scan[i];
        if (p == 0 || (novanish && p->m_is_vanish) || (sFour && sl != 0 && !(COOP_HOT.run && COOP_HOT.mem[sl])))
            continue; /* (4 players: a console out of the session is not there; Coop_NsHasSlot inline) */
        s = Coop_Sq(&a->m_pos, &p->m_pos);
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
       root taken. Then the nearest's distance, g_closest_player_dist, is read by
       dist_to_c_player alone (hooked: Coop_DistToC takes it then). */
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
            g_farthest_player_cache = f;
            return g_closest_player_cache = n;
        }
    }
    COOP_HOT.lzOn = 0; /* (g_farthest_player_dist, the farthest's distance, is never read: only the retail pair, hooked away) */
    return Coop_ClosestN(pl, sq, c, sn, sf);
}
#endif
static daPly_c *Coop_ClosestAll(dActor_c *a, int novanish, const u8 *scan) {
    int i;
    COOP_HOT.lzOn = 0;
    g_closest_player_dist = S32_MAX;
    g_farthest_player_dist = (int)S32_MIN;
    for (i = 0; i < 4; i++) {
        daPly_c *p = g_players[scan[i]];
        s32 d;
        if (p == 0 || (novanish && p->m_is_vanish) || (sFour && !Coop_NsHasSlot(scan[i])))
            continue;
        d = vec3_dist(&a->m_pos, &p->m_pos);
        if (d < g_closest_player_dist) {
            g_closest_player_dist = d;
            g_closest_player_cache = p;
        }
        if (d > g_farthest_player_dist) {
            g_farthest_player_dist = d;
            g_farthest_player_cache = p;
        }
    }
    return g_closest_player_cache;
}
/* Players whose roots may tie: two roots. The retail scan keeps the first
   (scan order) of the least rounded distance and the first of the greatest;
   rounded, d(s) = (floor(sqrt(4s)) + 1) >> 1 is <= dn exactly when
   4s < (2dn + 1)^2 and >= df exactly when 4s >= (2df - 1)^2 (df >= 1; df 0:
   all at 0, the first). Every s is under 2^60 (Coop_Closest). */
static daPly_c *Coop_ClosestN(daPly_c *const *pl, const u64 *sq, int c, u64 sn, u64 sf) {
    daPly_c *n = 0, *f = 0;
    s32 dn = CoreLib::sqrt(sn), df = CoreLib::sqrt(sf);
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
    g_closest_player_dist = dn;
    g_farthest_player_cache = f;
    return g_closest_player_cache = n;
}
#if COOP_O1_VERIFY
extern "C" daPly_c *Coop_O1CloV(dActor_c *a, int nv) {
    daPly_c *b458 = g_closest_player_cache, *b450 = g_farthest_player_cache, *r1, *r2, *x458, *x450;
    s32 e380 = g_closest_player_dist, e37c = g_farthest_player_dist, x380, x37c;
    u8 lz = COOP_HOT.lzOn, xlz;
    u64 lzs = COOP_HOT.lzS, xlzs;
    int i, bad = 0;
    for (i = 0; i < COOP_MAX_PLAYERS; i++)
        bad |= COOP_HOT.scan[i] != sNs.scan[i];
    bad |= COOP_HOT.F != sNs.F || COOP_HOT.rngF != sNs.rngF;
    Coop_O1Tick(5, bad);
    r1 = Coop_ClosestC(a, nv);
    x458 = g_closest_player_cache; x450 = g_farthest_player_cache; x380 = g_closest_player_dist; x37c = g_farthest_player_dist;
    xlz = COOP_HOT.lzOn; xlzs = COOP_HOT.lzS;
    g_closest_player_cache = b458; g_farthest_player_cache = b450; g_closest_player_dist = e380; g_farthest_player_dist = e37c;
    COOP_HOT.lzOn = lz; COOP_HOT.lzS = lzs;
    r2 = Coop_ClosestA(a, nv);
    Coop_O1Tick(2, r1 != r2 || g_closest_player_cache != x458 || g_farthest_player_cache != x450 || g_closest_player_dist != x380 ||
                       g_farthest_player_dist != x37c || COOP_HOT.lzOn != xlz || COOP_HOT.lzS != xlzs);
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
/* dActor_c::dist_to_c_player: the nearest's distance, its root taken now when
   Coop_Closest left it (the same value: the same square) */
extern "C" char _ZN8dActor_c16dist_to_c_playerEv[];
extern "C" s32 Coop_DistToC(dActor_c *a) {
    Coop_ClosestA(a, 0);
    if (COOP_HOT.lzOn) {
        COOP_HOT.lzOn = 0;
        g_closest_player_dist = CoreLib::sqrt(COOP_HOT.lzS);
    }
    return g_closest_player_dist;
}
extern "C" int camera_ease_out_toward(void *cam, FxVec3 *out, const FxVec3 *target);
static u32 sCamEaseT[4];
extern "C" int Coop_CamEase(void *cam, FxVec3 *out, const FxVec3 *target) {
    int r = ((int (*)(void *, FxVec3 *, const FxVec3 *))(void *)sCamEaseT)(cam, out, target);
    return (sLogic != 0 && Coop_NativeRunning()) ? 1 : r;
}

/* dCc_c::process, the actor-vs-actor touch pass (run in the stage's draw):
   every pair of live colliders. The same pairs in the same order with the
   same results; a pair whose centres are farther apart on x or z than the
   two radii is dropped before the square root (its horizontal distance is
   at least that), and the puppet-touch filter (Coop_CcSkip) only runs where
   it can say yes, outside native sync. */
#include "engine/collision/hitbox.h"
#include "engine/model/model_shadow.h"
extern "C" int Coop_CcSkip(u32 a, u32 b);
void d_cc_c_start_player_climb(u32 id, dCc_c *self);
#include "engine/math/calc.h"
#include "nitro/fx/fx_coprocessor.h"
/* Two bodies at one spot: retail pushes the list's second +x, the first -x.
   Two players' colliders are listed in another order on each console
   (each its own first, at a session's start), so each owner pushed its own
   player the same way and the two left together: the side goes by aid
   here, the same on every console (the lower aid -x). */
static int Coop_PlayerAid(u32 uid) {
    dActor_c *a = (dActor_c *)dActor_c::find_with_id(uid);
    CoopNsMem *pm;
    int slot;
    if (a == 0 || a->actor_id_value != PROFILE_PLAYER)
        return -1;
    slot = ((daPly_c *)a)->m_player_no;
    if (slot == 0)
        return Coop_GetLocalAid();
    pm = Coop_NsMemOf(slot);
    return pm != 0 ? pm->aid : -1;
}
static fx32 Coop_CcTie(u32 head, u32 other) {
    int ah, ao;
    if (!Coop_NativeRunning() || head == 0 || other == 0)
        return 4096;
    ah = Coop_PlayerAid(head);
    ao = Coop_PlayerAid(other);
    return (ah >= 0 && ao >= 0 && ah > ao) ? -4096 : 4096;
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
        uid[s] = g_players[s] != 0 ? g_players[s]->unique_id : 0;
        ua[s] = s == 0 ? Coop_GetLocalAid() : pm != 0 ? pm->aid : -1;
    }
    for (c = dCc_c::s_list_head; c != 0 && n < 12; c = nx) {
        u32 o = c->get_owner_id();
        nx = c->next;
        for (s = 0, a = -1; s < 4; s++)
            if (o != 0 && o == uid[s])
                a = ua[s];
        if (a < 0)
            continue;
        if (c->prev)
            c->prev->next = c->next;
        else
            dCc_c::s_list_head = c->next;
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
        pl[i]->next = dCc_c::s_list_head;
        if (dCc_c::s_list_head)
            dCc_c::s_list_head->prev = pl[i];
        dCc_c::s_list_head = pl[i];
    }
}
/* A touching pair (retail's dCc_c::process after its rejects): hit flags,
   owners, pushbacks. 1 when a climb was started (d_cc_c_start_player_climb: the player
   may have moved). */
static int Coop_CcTouch(dCc_c *head, dCc_c *other, u32 ownerID, u32 oid, u32 shared_flags, FxVec3 &separation,
                        fx32 vertical_overlap, fx32 horizontal_distance, fx32 overlap) {
    int r = 0;
    head->hit_flags = other->flags;
    other->hit_flags = head->flags;
    head->other_owner = oid;
    other->other_owner = ownerID;
    if (shared_flags & DCC_TOUCH) {
        head->hit_flags |= DCC_TOUCHED;
        overlap -= 0x50000;
        other->hit_flags |= DCC_TOUCHED;
        if (overlap < 0)
            return r;
    }
    {
        u32 flags = head->flags;
        if (flags & 2)
            return r;
        u32 other_flags = other->flags;
        if (other_flags & 2)
            return r;
        if (flags & 4) {
            if (other_flags & 4) {
                if (separation.y < 0) {
                    fx32 h = vertical_overlap >> 1;
                    head->pushback.y = h;
                    other->pushback.y = -h;
                } else {
                    fx32 h = vertical_overlap >> 1;
                    head->pushback.y = -h;
                    other->pushback.y = h;
                }
                other->pushback.x = 0;
                other->pushback.z = 0;
            } else {
                if (separation.y < 0)
                    other->pushback.y = -vertical_overlap;
                else
                    other->pushback.y = vertical_overlap;
                if (head->flags & 8) {
                    fx32 radius = head->radius;
                    fx32 adj = overlap - (radius - (((radius << 1) + radius) >> 3));
                    if (adj < 0)
                        overlap = 0;
                    else
                        overlap = FX_Div(adj, horizontal_distance);
                    d_cc_c_start_player_climb(head->other_owner, head);
                        r = 1;
                } else
                    overlap = FX_Div(overlap, horizontal_distance);
                other->pushback.x = FX_MUL(separation.x, overlap);
                other->pushback.z = FX_MUL(separation.z, overlap);
            }
            head->pushback.x = 0;
            head->pushback.z = 0;
        } else if (other_flags & 4) {
            if (separation.y < 0)
                head->pushback.y = vertical_overlap;
            else
                head->pushback.y = -vertical_overlap;
            if (other->flags & 8) {
                fx32 radius = head->radius;
                fx32 adj = overlap - (radius - (((radius << 1) + radius) >> 3));
                if (adj < 0)
                    overlap = 0;
                else
                    overlap = FX_Div(adj, horizontal_distance);
                d_cc_c_start_player_climb(other->other_owner, other);
                    r = 1;
            } else
                overlap = FX_Div(overlap, horizontal_distance);
            head->pushback.x = -FX_MUL(separation.x, overlap);
            head->pushback.z = -FX_MUL(separation.z, overlap);
            other->pushback.x = 0;
            other->pushback.z = 0;
        } else if (!(flags & 0x10000000) && !(other_flags & DCC_NO_VERTICAL_PUSHBACK)) {
            if (separation.y < 0) {
                fx32 h = vertical_overlap >> 1;
                head->pushback.y = h;
                other->pushback.y = -h;
            } else {
                fx32 h = vertical_overlap >> 1;
                head->pushback.y = -h;
                other->pushback.y = h;
            }
            fx32 ratio = FX_Div(overlap, horizontal_distance) >> 1;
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
   these fields, a climb (d_cc_c_start_player_climb) may move a player: snapshot again
   after one. More than COOP_CC_N colliders: the list walk as before. */
#define COOP_CC_N 192
struct CoopCcF { u32 f, v; fx32 y, h; };
#define sCcF ((CoopCcF *)0x023c0400) /* (DTCM: the n*n/2 flag tests never miss) */
typedef char CoopCcF_fits[COOP_CC_N * sizeof(CoopCcF) <= 3072 ? 1 : -1];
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
/* get_pos and get_owner_id without the virtual call for the two collider
   classes there are (dCcAc_c: its owner's m_pos; dCcAcPos_c: its own pos at
   0x34; both: the owner's (0x30) unique_id), any other through its vtable */
extern "C" char _ZN7dCcAc_c7get_posEv[], _ZN10dCcAcPos_c7get_posEv[];
extern "C" char _ZN7dCcAc_c12get_owner_idEv[], _ZN10dCcAcPos_c12get_owner_idEv[];
static inline const FxVec3 *Coop_CcPos(dCc_c *c) {
    void *f = (*(void ***)c)[2];
    if (f == (void *)_ZN7dCcAc_c7get_posEv)
        return &(*(dActor_c **)((u8 *)c + 48))->m_pos;
    if (f == (void *)_ZN10dCcAcPos_c7get_posEv)
        return (const FxVec3 *)((u8 *)c + 52);
    return &c->get_pos();
}
static inline u32 Coop_CcOwn(dCc_c *c) {
    void *f = (*(void ***)c)[3];
    if (f == (void *)_ZN7dCcAc_c12get_owner_idEv || f == (void *)_ZN10dCcAcPos_c12get_owner_idEv)
        return (*(dActor_c **)((u8 *)c + 48))->unique_id;
    return c->get_owner_id();
}
static void Coop_CcPut(int i, dCc_c *c, u32 o) {
    const FxVec3 *p = Coop_CcPos(c);
    sCcF[i].f = c->flags;
    sCcF[i].v = c->vuln_flags;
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
            uid[s] = g_players[s] != 0 ? g_players[s]->unique_id : 0;
            ua[s] = s == 0 ? Coop_GetLocalAid() : pm != 0 ? pm->aid : -1;
        }
    for (c = dCc_c::s_list_head; c != 0; c = c->next) {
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
            uid[s] = g_players[s] != 0 ? g_players[s]->unique_id : 0;
            ua[s] = s == 0 ? Coop_GetLocalAid() : pm != 0 ? pm->aid : -1;
        }
    for (c = dCc_c::s_list_head; c != 0; c = c->next) {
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
/* 1: vec3_horz_len(sep) >= R for sure, i.e. overlap = R - it <= 0, from the
   square alone: cstd::sqrt(s) is (floor(sqrt(4s)) + 1) >> 1, and that is
   >= R (R >= 1) exactly when 4s >= (2R - 1)^2. Only for R < 2^27, after
   the box test (|x|, |z| <= R + 2): 4s < 2^58, nothing wraps, the same
   s32 root retail takes. Else 0: the root as before. */
static inline int Coop_CcApart(const FxVec3 &sep, fx32 R) {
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
    u32 ownerID, shared_flags, oid;
    fx32 vertical_overlap, horizontal_distance, overlap, reach;
    FxVec3 *position, separation;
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
                shared_flags = (hf & q->v) | (hv & q->f);
                j = q - sCcF;
                g = &sCcG[j];
                separation.y = g->y - hy;
                if (separation.y < 0)
                    vertical_overlap = g->h + separation.y;
                else
                    vertical_overlap = hh - separation.y;
                if (vertical_overlap <= 0)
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
                horizontal_distance = vec3_horz_len(&separation);
                if (horizontal_distance == 0) {
                    horizontal_distance = FX32_CONST(1);
                    separation.x = Coop_CcTie(ownerID, oid);
                }
                overlap = hr - 2 + g->r - horizontal_distance;
#if COOP_DEBUG
                if (Coop_NativeRunning() && sNs.F < 240 && (sNs.F & 3) == 0 && Coop_PlayerAid(ownerID) >= 0 && Coop_PlayerAid(oid) >= 0)
                    Coop_Log(223, sNs.F * 100 + Coop_PlayerAid(ownerID) * 10 + Coop_PlayerAid(oid), horizontal_distance >> 6, overlap >> 6);
#endif
                if (overlap <= 0)
                    continue;
                if (Coop_CcTouch(sCcL[i], sCcL[j], ownerID, oid, shared_flags, separation, vertical_overlap,
                                 horizontal_distance, overlap)) {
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
        dCc_c::s_list_head = 0;
#if COOP_PERF
        sPfCc += (u16)(OS_GetTickLo() - t0);
#endif
        return;
    }
    if (Coop_NativeRunning())
        Coop_CcCanon();
    head = dCc_c::s_list_head;
    while (head != 0) {
        position = &head->get_pos();
        ownerID = head->get_owner_id();
        for (other = head->next; other != 0; other = other->next) {
            shared_flags = (head->flags & other->vuln_flags) | (head->vuln_flags & other->flags);
            if (shared_flags == 0)
                continue;
            FxVec3 &other_position = other->get_pos();
            separation.y = other_position.y - position->y;
            if (separation.y < 0)
                vertical_overlap = other->height + separation.y;
            else
                vertical_overlap = head->height - separation.y;
            if (vertical_overlap <= 0)
                continue;
            separation.x = other_position.x - position->x;
            separation.z = other_position.z - position->z;
            reach = head->radius + other->radius + 2;
            if (separation.x > reach || -separation.x > reach || separation.z > reach || -separation.z > reach)
                continue; /* overlap <= 0 below, without the square root */
            oid = other->get_owner_id(); /* after the pure geometric rejects: most pairs stop there */
            if ((ownerID != 0 && ownerID == oid) || (skip && Coop_CcSkip(ownerID, oid)))
                continue;
#if COOP_OPT_CC_HORZSQ
            if (Coop_CcApart(separation, reach - 2) && !Coop_CcLogged(ownerID, oid))
                continue; /* (overlap <= 0 below) */
#endif
            horizontal_distance = vec3_horz_len(&separation);
            if (horizontal_distance == 0) {
                horizontal_distance = FX32_CONST(1);
                separation.x = Coop_CcTie(ownerID, oid);
            }
            overlap = head->radius + other->radius - horizontal_distance;
#if COOP_DEBUG
            if (Coop_NativeRunning() && sNs.F < 240 && (sNs.F & 3) == 0 && Coop_PlayerAid(ownerID) >= 0 && Coop_PlayerAid(oid) >= 0)
                Coop_Log(223, sNs.F * 100 + Coop_PlayerAid(ownerID) * 10 + Coop_PlayerAid(oid), horizontal_distance >> 6, overlap >> 6);
#endif
            if (overlap <= 0)
                continue;
            Coop_CcTouch(head, other, ownerID, oid, shared_flags, separation, vertical_overlap, horizontal_distance,
                         overlap);
        }
        {
            dCc_c *next = head->next;
            head->prev = 0;
            head->next = 0;
            head = next;
            dCc_c::s_list_head = head;
        }
    }
#if COOP_PERF
    sPfCc += (u16)(OS_GetTickLo() - t0);
#endif
}
/* dExtShadowModel_c::render_all: each queued shadow volume costs two model
   renders and three matrix products, and retail draws them all, off screen
   too. One the camera's frustum misses (drawing only: no logic reads it) is
   left out here. */
extern dExtShadowModel_c *s_shadow_model_list;
extern u8 s_shadow_models_rendered;
extern Mat4x3 g_scratch_mtx;
extern "C" void MTX_Scale43_Veneer(Mat4x3 *m, fx32 sx, fx32 sy, fx32 sz);
extern "C" void MTX_Concat43(const Mat4x3 *a, const Mat4x3 *b, Mat4x3 *out);
static void Coop_ShadowRenderAll(void) {
    dExtShadowModel_c *node = s_shadow_model_list;
#if COOP_PERF
    u16 t0 = OS_GetTickLo();
#endif
    for (; node != 0; node = node->next) {
        ModelParts *model = node->data;
        FxVec3 vp;
        fx32 r = node->scale.x;
        if (node->scale.y > r)
            r = node->scale.y;
        if (node->scale.z > r)
            r = node->scale.z;
        MTX_MultVec43((const FxVec3 *)(const void *)&node->mat->t, &g_view_mtx, &vp);
#if COOP_PERF
        sPfShN++;
#endif
        if (g_clipper.clip_sphere(vp, (r << 1) + 0x10000, 0) == S32_MAX) {
#if COOP_PERF
            sPfShCut++;
#endif
            continue;
        }
        MTX_Scale43_Veneer(&g_scratch_mtx, node->scale.x, node->scale.y, node->scale.z);
        MTX_Concat43(&g_scratch_mtx, node->mat, &g_scratch_mtx);
        g_scratch_mtx.t.y += FX32_CONST(2);
        MTX_Concat43(&g_scratch_mtx, &g_view_mtx, &g_scratch_mtx);
        model->set_shadow_mask(node->opacity);
        model->render(&g_scratch_mtx, 0);
        model->set_shadow_draw(node->opacity, 1);
        model->render(&g_scratch_mtx, 0);
    }
    s_shadow_models_rendered = 1;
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
        daPly_c *q = g_players[s];
        if (q == 0 || !(CamBits((dActor_c *)q) & 4))
            continue;
        if (a == (dActor_c *)(void *)q || a == (dActor_c *)(void *)q->m_riding_shell)
            return 1;
        if (a->actor_id_value == 9 ? ((daYegg_c *)a)->m_player == q
                            : a == q->m_held_obj && (a->actor_id_value == PROFILE_BOMBHEI || a->actor_id_value == PROFILE_PENGUIN_BABY))
            return 1;
    }
    return 0;
}
#pragma section ITCM end
/* dActor_c::drop_shadow*: retail leaves the shadow out at m_flags 0x10, which
   before_behavior took from the camera (far 0x10, culled 0x18, room 0x38).
   In a session m_flags holds the logic's view of both players, so what ran
   near the other one queued its shadow here with no model under it. The
   shadow list is drawing only: this console's camera decides (CamBits).
   Players keep retail's rule (never far), the far other player goes. */
extern "C" char _ZN8dActor_c22drop_shadow_rad_heightER17dExtShadowModel_cR6Mat4x3iih[];
extern "C" char _ZN8dActor_c21drop_shadow_scale_xyzER17dExtShadowModel_cR6Mat4x3iiih[];
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int Coop_ShadowOff(dActor_c *a) {
    int off;
    if (!Coop_NativeRunning())
        return a->m_flags & ACTOR_MFLAG_BEYOND_FAR;
    off = (a->actor_id_value == PROFILE_PLAYER ? (a->m_flags & ACTOR_MFLAG_BEYOND_FAR) : (CamBits(a) & 2)) || Coop_FarHeld(a);
#if COOP_PERF
    if (off)
        sShOff++;
#endif
    return off;
}
#pragma section ITCM end
#pragma section ITCM begin /* (lab LAB_CACHE 4P profile: I-cache misses per byte, fast_mod_build ITCM) */
extern "C" void Coop_DropShadowRH(dActor_c *a, dExtShadowModel_c *s, Mat4x3 *m, fx32 r, fx32 depth,
                                  u8 op) {
    if (!Coop_ShadowOff(a))
        s->init_model(m, r, depth, r, op);
}
extern "C" void Coop_DropShadowXYZ(dActor_c *a, dExtShadowModel_c *s, Mat4x3 *m, fx32 x, fx32 y,
                                   fx32 z, u8 op) {
    if (!Coop_ShadowOff(a))
        s->init_model(m, x, y, z, op);
}
#pragma section ITCM end
/* An update that runs for the other player alone (Coop_NsCull) starts no
   new particle system on this console: Manager::add_system pops
   m_free_systems.head, and with it 0 every spawn fails as on a full pool
   (retail: the callers get 0 and skip; live emitters go on). Particles are
   per console already (their own random state and pool; the camera's
   weather, the pause). Put back at every COOP_RNG_BACK. Not for: bosses,
   our player, the other one unless off screen or far (CamBits 3 / 7: not
   drawn here; its own console spawns them), Mr. I and Pokey (their
   death smoke takes from_unique_id of New's result unchecked: 0 reads junk). */
/* (sFxHid: Coop_AddSystem, the particle manager's spawn, gives none) */
extern "C" char _ZN10ParticleFx11Coordinator10add_systemEiR6FxVec3[];
static u32 sAddSysT[4];
static ParticleFx::EffectSystem *Coop_AddSystem(ParticleFx::Coordinator *m, int def, FxVec3 &pos) {
    if (sFxHid && g_particle_control != 0 && m == g_particle_control->m_manager)
        return 0; /* (as its free list empty: nothing taken) */
    return ((ParticleFx::EffectSystem * (*)(ParticleFx::Coordinator *, int, FxVec3 &))(void *)sAddSysT)(m, def, pos);
}
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static void Coop_FxHide(dActor_c *a, int boss) {
    ParticleFx::Coordinator *m;
    u32 id = a->actor_id_value;
#if COOP_PERF
    sPfOthA = a; /* (log 80: an update for the other player alone) */
#endif
    if (boss || sFxHid || id == PROFILE_SANBO || id == PROFILE_SANBO_BODY || id == PROFILE_EYEKUN || id == PROFILE_EYEKUN_BOSS ||
        (id == PROFILE_PLAYER && (!Coop_OtherSlot(a) || !(CamBits(a) & 1))))
        return;
    if (g_particle_control == 0 || (m = g_particle_control->m_manager) == 0)
        return;
    sFxHid = 1;
#if COOP_PERF
    sFxN++;
#endif
}
#pragma section ITCM end
/* count_stars: the save's star bits counted, course 0..0x1d, bit 0..7 (retail
   asks is_star_collected 240 times; the HUD counts every frame) */
extern "C" char _Z11count_starsv[];
extern unsigned char g_course_star_bits[];
extern "C" u8 Coop_NumStars(void) {
    static const u8 sNib[16] = {0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4};
    u32 count = 0;
    int c;
    for (c = 0; c < 30; c++) {
        u32 b = g_course_star_bits[c];
        count += sNib[b & 15] + sNib[b >> 4];
    }
    return (u8)count;
}
static void Coop_BossHooks(void) {
    Coop_Hook(_Z11count_starsv, (void *)&Coop_NumStars, 0);
    Coop_Hook(_ZN10ParticleFx11Coordinator10add_systemEiR6FxVec3, (void *)&Coop_AddSystem, sAddSysT);
    Coop_Hook(_ZN8dActor_c14closest_playerEv, (void *)&Coop_ClosestPlayer, 0);
    Coop_Hook(_ZN8dActor_c16dist_to_c_playerEv, (void *)&Coop_DistToC, 0);
    Coop_Hook(_ZN8dActor_c25closest_non_vanish_playerEv, (void *)&Coop_ClosestNonVanish, 0);
    Coop_Hook((void *)&camera_ease_out_toward, (void *)&Coop_CamEase, sCamEaseT);
    Coop_Hook((void *)&dCc_c::process, (void *)&Coop_CcProcess, 0);
    Coop_Hook((void *)&dExtShadowModel_c::render_all, (void *)&Coop_ShadowRenderAll, 0);
    Coop_Hook(_ZN8dActor_c22drop_shadow_rad_heightER17dExtShadowModel_cR6Mat4x3iih, (void *)&Coop_DropShadowRH, 0);
    Coop_Hook(_ZN8dActor_c21drop_shadow_scale_xyzER17dExtShadowModel_cR6Mat4x3iiih, (void *)&Coop_DropShadowXYZ, 0);
#if COOP_PERF
    Coop_Hook(_ZN9FManagerC9main_loopEv, (void *)&Coop_PerfMainLoop, 0);
#endif
}
extern "C" void Coop_ActorHooks(void); /* coop_actors.cpp: its hooks, each frame */
#if COOP_OPT_HOOK_B && COOP_LOG
static u32 sHookBAb; /* (the A/B bit Coop_BossHooks last ran with) */
#endif
static void Coop_CapHookIn(void) {
    fBase_c *sc = (fBase_c *)g_current_scene;
    volatile u32 *f = (volatile u32 *)(void *)&cap_icon_mgr_update;
    Coop_ActorHooks();
    Coop_LoadFileHook();
#if COOP_OPT_HOOK_B && COOP_LOG
    if (f[0] == 0xe51ff004u && (gCoopPerfAB & 0x400000) != sHookBAb) {
        sHookBAb = gCoopPerfAB & 0x400000; /* (lab, cmd 5: in a stage, b or ldr pc again as that bit says) */
        Coop_BossHooks();
        return;
    }
#endif
    if (!Coop_IsActive() || sc == 0 || sc->actor_id_value != 3 || f[0] == 0xe51ff004u)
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
            g_cap_icon_request_flags[i] &= ~3;
        sCapAs = 255; /* (Coop_CapTick: a new level's lists) */
    }
}

/* "YOU ARE" in its figure's voice. enter_player_select_intro ends with
   sound_play_bank2_2_d(0x122): NCS_SE_BTL_YOU_ARE (NCS_SEQARC_SYSTEM, bank
   NCS_BANK_SE_VOICE_YOSSY), the only "YOU ARE" voice in the archive (VS mode
   has Yoshis only; no Mario/Luigi/Wario one, used or not). Instead: the
   voice a character says walking out of its door, NCS_SE_VO_AFTER_CHG
   (NCS_SEQARC_VOICE 0x21 + 0x40 * character: what Coop_DoorSwing and the
   retail door play through play_char_voice; 2D here, play_char_voice2_d's
   play2_d(1, ...)), for this console's figure (the host's 0, the guest's 1)
   dressed as Mario, Luigi or Wario; a Yoshi keeps 0x122.
   Its clips need the character's two voice wave archives (NCS_WAVE_SE_VOICE_x
   and _x_MG; the banks are resident); the lobby's group (0x2b,
   NCS_GRP_VS_CASTLE) has Yoshi's only. They are loaded above it once per
   lobby, as soon as the figure's character is known (a frame's file read,
   during the lobby, not at "YOU ARE"); the main menu's group load (state
   s_heap_state_after_base_group) frees them. While they are in, 0x122 plays at volume 0 (its
   NNSSndSeqParam in the resident seqarc: bank u16, volume u8, ...), put back
   when the lobby is gone or the voice cannot play.
   The guest's arrow: Coop_IntroLink set g_link_local_player_id (get_local_player_id)
   back to 0 with the fade to the main menu, and dEntObj_c's Behavior puts
   the arrow over get_local_player_id()'s figure every frame (set_marker_position,
   while m_anim_active): it jumped onto the host's figure for the whole fade.
   Now it goes back to 0 the first frame the lobby is gone (cleanup_resources
   drops s_entry_graph_callback in the same call that lets the next scene spawn,
   which can only happen the frame after: the main menu's init, whose sound
   group load needs link_is_not_host() == 0, sees it 0). */
extern "C" u8 g_link_local_player_id;
static const u8 sVoiceWar[3][2] = {{37, 41}, {39, 42}, {38, 43}};
static dScEntry_c *sVoiceScene;
extern "C" void *NNS_SndArcGetSeqArcParam(int kind, int id);
static u8 sVoiceTried, sVoiceSaid, sVoiceMute; /* sVoiceMute: 1 + 0x122's volume, 0 untouched */
static u8 sAidHold;
extern "C" void Coop_IntroAid(void) {
    if (Coop_EntryScene() != 0)
        sAidHold = 1; /* Coop_EntryVoice, once the lobby is gone */
    else
        g_link_local_player_id = 0;
}
static void Coop_MbBeep(void); /* (the end of this file) */
static void Coop_EntryVoice(dScEntry_c *s) {
    u8 *prm = (u8 *)NNS_SndArcGetSeqArcParam(2, 290);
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
            g_link_local_player_id = 0;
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
            if ((n = Coop_WarNeed(sVoiceWar[c][i])) == 0 || n + 256 > NNS_SndHeapGetFreeSize(s_snd_heap))
                continue;
            w = watchdog_suspend(&g_watchdog); /* as load_sound_group loads a group */
            NNS_SndArcLoadWaveArc(sVoiceWar[c][i], s_snd_heap);
            watchdog_reset_base(&g_watchdog);
            watchdog_set_suspended(&g_watchdog, w);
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
            Audio::play2_d(1, 33 + 64 * c);
    }
}

/* The guest's "LOADING GAME DATA..." (dScMB_c, scene 0x168, link mode 2:
   Coop_GuestWaitLink) with the lobby's waiting beep. dScMB_c plays no loop of
   its own (only 0x11f, NCS_SE_BTL_FINISH_DOWNLOAD, with its fade to the
   lobby); the beep is dScEntry_c::update_recruit's: sound_play_if_not_active(h,
   2, 0x11c) every frame, NCS_SE_BTL_CONNECTING (NCS_SEQARC_SYSTEM, bank
   NCS_BANK_SE_SYSTEM on NCS_WAVE_RESIDENT: all in the static group, so no
   group to load, and no music). The sound registry (g_sound_registry) keeps
   a sound only while it is asked for again before each frame's sweep
   (sound_update, snd_reg_table_sweep), so asking every frame here loops it, and
   it stops once the guest leaves link mode 2 for the lobby (Coop_GuestWaitLink
   drops to 0 as the scene starts its fade and chime) or the scene is gone
   (dScene_c::before_cleanup_resources clears the registry). */
int sound_play_if_not_active(int handle, int bank, int id, short arg);
extern "C" int link_get_mode(void); /* the link mode */
static int sMbBeep;
static void Coop_MbBeep(void) {
    fBase_c *sc = g_current_scene;
    if (sc == 0 || sc->actor_id_value != PROFILE_MULTIBOOT || link_get_mode() != 2 || !Coop_IsActive() || Coop_IsHost()) {
        sMbBeep = 0;
        return;
    }
    sMbBeep = sound_play_if_not_active(sMbBeep, 2, 284, 0);
}

#if COOP_DEBUG
/* ---- Coop Lab (debug builds): the browser test bench's mailbox ----
   /home/yohan/Projets/cooplab runs the consoles on melonDS's core and finds
   this block by its magic in main RAM. It writes arg, then cmd, then seq + 1;
   each frame (Coop_FixStarSelIconX: every scene) a new seq runs its command
   and ack takes seq. The rest is this console's state, written every frame:
   what it sees of each slot's player (the 3D view, the palette checks).
   cmd 1: go to level arg & 0xff, entrance (arg >> 8) & 0xff, star
          (arg >> 16) & 0xff minus 1 (0: as it is) (load_level_no_return), health full.
   cmd 2: our player to (ax, ay, az), standing, angle arg if arg < 0x10000.
   cmd 3: play character arg & 3 (the file's), this level loaded again.
   cmd 4: trace the level object of death id arg (0xffff: none), log 136.
   cmd 5: gCoopPerfAB = arg (coop_memo.cpp: optimizations off, log 272).
   cmd 7: as cmd 2 for the player of aid (arg >> 16) & 3, on every console at
          session frame arg & 0xffff (Coop_LabTp, log 262), angle arg >> 18 << 4.
   hold != 0: our player kept at (ax, ay, az) every frame (the bench's drag). */
#include "nitro/os/os_irq_vblank.h"
extern "C" void load_level_no_return(int level_id, u32 entrance_id, u32 star_id, u32 load_mode);
extern unsigned int g_next_actor_update_mask;
extern unsigned int g_actor_update_mask;
struct CoopLabPl {
    s32 x, y, z;
    s16 ry;
    u8 ch, form, on, aid, inSes, pad;
};
struct CoopLabAnm {
    u16 bca;   /* the animation's file id (0xffff: none) */
    u16 bm;    /* the body model's slot (get_body_model_id: 4 metal) */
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
    u32 actList;                       /* 200: &s_actor_list (the bench walks it) */
    u32 tabA, tabB;                    /* the animation handles' tables (196 + 540) */
    u32 heapMax, heapLeft;             /* 212: the root heap: its largest free block, all it has free */
};
extern "C" s16 gCoopLabSt[4];
extern "C" CoopLab gCoopLab;
CoopLab gCoopLab = {{'C', 'O', 'O', 'P', 'L', 'A', 'B', '1'}};
extern "C++" s8 g_current_area_id;
extern SharedFileRef *const g_player_anim_files[196];
extern SharedFileRef *const g_player_char_anim_files[540];
struct ActorList;
extern ActorList s_actor_list;
extern "C++" s8 g_num_lives;
#define COOP_LAB_LIVES 4 /* stage_scene.cpp START_NUM_LIVES */
static void Coop_LabTick(void) {
    CoopLab *l = &gCoopLab;
    const CoopRuntime *rt = COOP_RT;
    int s;
    if (l->seq != l->ack) {
        u32 a = l->arg;
        if ((l->cmd == 1 || l->cmd == 3) && g_players[0] != 0 && !(g_next_actor_update_mask & ACTOR_UPDATE_MASK_STAGE_ENDING)) {
            if (l->cmd == 3) {
                g_save_block.file.m_character = (u8)(a & 3);
                a = (u8)g_current_sublevel;
            } else {
                /* a warp is a new visit, health full: a lab warp has no way back,
                   and the hits an idle player took level after level (the
                   courtyard's Boos) then drowned it in the bay's ship, a death
                   to the castle grounds on that console alone (4P sweep L10/L11) */
                g_player_health[0] = 2176;
                /* ...and lives back to the start's: a 4P bench's walks and jumps
                   fell off level after level (Bowser in the Dark World's start, the
                   Tiny-Huge Island) until the GAME OVER scene, where no player is
                   left for the next warp: every later level "wait" (lab pbench) */
                if (g_num_lives < COOP_LAB_LIVES)
                    g_num_lives = COOP_LAB_LIVES;
            }
            load_level_no_return((int)(a & U8_MAX), (a >> 8) & U8_MAX, (u32)(int)(((a >> 16) & U8_MAX) - 1), 0);
            g_next_actor_update_mask |= ACTOR_UPDATE_MASK_STAGE_ENDING; /* (as Coop_FollowTo) */
            g_actor_update_mask = g_next_actor_update_mask;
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
            sLabTpF = (s32)(a & U16_MAX);
            sLabTpAid = (u8)((a >> 16) & 3);
            sLabTpRy = (s16)(u16)((a >> 18) << 4);
            sLabTpX = l->ax; sLabTpY = l->ay; sLabTpZ = l->az;
        }
        if (l->cmd == 8) { /* a crash or a freeze on purpose (coop_crash.cpp Coop_CrashTest: 1-6) */
            l->ack = l->seq;
            Coop_CrashTest(a);
        }
        if (l->cmd == 2 && g_players[0] != 0) {
            daPly_c *p = g_players[0];
            p->m_pos.x = p->m_prev_pos.x = l->ax;
            p->m_pos.y = p->m_prev_pos.y = l->ay;
            p->m_pos.z = p->m_prev_pos.z = l->az;
            p->m_speed.x = p->m_speed.y = p->m_speed.z = 0;
            p->m_horz_speed = 0;
            if (a < 0x10000)
                p->m_angle.y = p->m_prev_angle.y = (s16)a;
        }
        l->ack = l->seq;
    }
    if (l->hold != 0 && g_players[0] != 0) {
        daPly_c *p = g_players[0];
        p->m_pos.x = p->m_prev_pos.x = l->ax;
        p->m_pos.y = p->m_prev_pos.y = l->ay;
        p->m_pos.z = p->m_prev_pos.z = l->az;
        p->m_speed.x = p->m_speed.y = p->m_speed.z = 0;
        p->m_horz_speed = 0;
    }
    l->ver = 3;
    l->vbl = OS_GetVBlankCount();
    l->level = g_current_sublevel;
    l->area = g_current_area_id;
    l->aid = (u8)Coop_GetLocalAid();
    l->phase = sNs.phase;
    l->nm = sNs.nm;
    l->isHost = rt != 0 ? rt->isHost : 0;
    l->connected = rt != 0 ? (u8)rt->connectedMask : 0;
    l->star = (u8)g_current_star_id;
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
        daPly_c *p = g_players[s];
        q->on = p != 0;
        if (p == 0)
            continue;
        q->x = p->m_pos.x;
        q->y = p->m_pos.y;
        q->z = p->m_pos.z;
        q->ry = p->m_angle.y;
        q->ch = (u8)(p->m_character & 3);
        q->form = (u8)(p->create_param & 3);
        q->aid = (u8)(s == 0 ? Coop_GetLocalAid() : Coop_PuppetToAid(s));
        q->inSes = (u8)(s == 0 || (Coop_NativeRunning() && Coop_NsHasSlot(s)));
    }
    /* (no pointer followed here: a level loading leaves g_players[] on freed
       actors for a while; the bench reads RAM, which cannot fault) */
    for (s = 0; s < COOP_MAX_PLAYERS; s++) {
        CoopLabAnm *m = &l->anim[s];
        daPly_c *p = g_players[s];
        u32 k;
        m->bca = 65535;
        m->bm = 0;
        m->body = 0;
        if (p == 0 || g_current_scene == 0 || *(u16 *)((u8 *)g_current_scene + 12) != 3)
            continue; /* (the stage scene only: overlay 2's tables) */
        k = p->m_char_file_base + (p->create_param & 3);
        m->bca = (u16)k; /* the table's index: the bench reads the handle */
        m->bm = (u16)(p->m_is_metal ? 4 : (p->create_param & PLAYER_PARAM_CHAR_MASK)); /* (get_body_model_id) */
        m->body = (u32)p->m_models.m_body_models[m->bm < 5 ? m->bm : 0];
    }
    if ((l->tick & 15) == 0 && Memory::root_heap_ptr != 0) {
        l->heapMax = Memory::root_heap_ptr->v_max_allocatable_size();
        l->heapLeft = Memory::root_heap_ptr->v_memory_left();
    }
    l->actList = (u32)&s_actor_list;
    l->tabA = (u32)g_player_anim_files;
    l->tabB = (u32)g_player_char_anim_files;
    DC_FlushRange(l, sizeof(*l)); /* (the bench reads RAM) */
}
extern "C" void Coop_LabSolo(void) { Coop_LabTick(); }
#endif
