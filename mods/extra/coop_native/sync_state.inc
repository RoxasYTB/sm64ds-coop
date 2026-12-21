/* coop_native.cpp's part: the lockstep's state: records, fingerprints, the lab's A/B switches. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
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
