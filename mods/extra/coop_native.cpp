/* sm64ds-coop native sync (lockstep). A mods/extra file: no retail slot, the
   relocatable link places it (tools/fast_mod_build.py, coopx). */
#include "types.h"
#include "coop.h"
#include "daPly_c.h"
#include "dActor_c.h"
#include "private/player_input_record.h"
#include "nitro/mi/memory.h"
#include "private/controller_input.h"
extern "C" {
extern PlayerInputRecord data_020a1040;
extern PlayerInputRecord data_020a1154[4];
extern signed char gCurrentSublevel;
extern ControllerInput data_0209f498[];
extern u8 gGamePaused;
extern u8 data_0209d660; /* a message box is open */
extern u8 data_0209d684; /* the last message's choice (1 + its index) */
extern u8 data_0209f20c;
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
extern "C" int data_0209e650, data_0209d4b8, data_ov002_0210e160;
extern "C" void SVC_WaitVBlankIntr(void);

extern "C" u8 gNumPlayers;
extern short gNumCoins[];
extern short gPlayerHealth[]; /* by mPlayerNo: [0] our player, [1] our run of the other (its copy) */
extern s8 gNumRedCoins[];
extern s8 gNumStageStars[];
/* A player's speeds after frame f: mHorzSpeed, mSpeed.y, and mSpeed.x / .z
   (>> 8, two s16 in one word). From frame COOP_NS_VF on they ride in the
   packet's start-state words (sx, sy, sz), unused once the other is spawned
   (its start state goes out until then: the peer cannot be past frame
   2 * COOP_LS_DELAY + 1 before our spawn at COOP_LS_DELAY). */
#define COOP_NS_VF (2 * COOP_LS_DELAY + 4)
struct CoopNsV {
        s16 f;          /* -1: none */
        s16 pad;
        s32 h, y, xz;
};
struct CoopNs {
        u8 phase;       /* 0 off, 1 running */
        u8 epoch;       /* stage sessions started (both consoles count the same) */
        u8 desync;      /* fingerprint mismatches seen */
        u8 ordered;     /* epoch whose execute order is set */
        s32 F;          /* next frame to run */
        s32 peerLast;   /* newest peer frame we hold */
        u16 stall, stallMax;
        CoopLsIn loc[32];
        CoopLsIn peer[32];
        u32 hash[8];
        s32 hashF[8];
        u32 hashOut;
        s32 hashOutF;
        u8 started, peerStarted, dump, pad2;
        s32 sx, sy, sz, psx, psy, psz;
        s16 sry, psry;
        u8 sch, psch, peerSeen, peerGone;
        u8 segg, pegg;       /* our / the peer's egg at the start (its mParamHigh, 0: none), in own.pad */
        CoopLsOwn me;        /* our player after frame F-1, sent */
        CoopLsOwn rx;        /* the peer's own player, newest received: its puppet here */
        CoopLsOwn rxr[16];   /* every truth received, by frame (the peer can run ahead) */
        CoopLsOwn hist[16];  /* our run of the peer's player, by frame */
        s32 rxDone;          /* last frame checked */
        u16 corrOk, corrN;   /* truths that matched / needed a correction */
        u16 stBad;           /* truths whose state differed (logged, not forced) */
        s32 rngF;            /* frame tag of the random states saved at the first draw */
        s32 rngA, rngB;
        u8 msgSeq, msgWas;   /* local message boxes closed so far / one open last frame */
        u8 msgNow[2];        /* each slot's closed-message count, from the lockstep record */
        u8 msgAns, ansNow[2]; /* the choice of the last box closed: ours, each slot's (record) */
        u8 talkBase[2];      /* ...when its talk opened its message */
        u8 paused, peerPaused;
        u8 slotPaused[2];    /* each slot's player paused, from the lockstep record */
        u32 lastSt[2];       /* each aid's state last frame (the transition log) */
        u8 myMode, modeSet;  /* our controller mode / the one the records last applied to slot 0 */
        u16 healN;           /* states put back on the owner's */
        u16 areaN, mouthN;   /* rooms / mouth timers put back on the owner's */
        u16 rngMine[16];     /* our random state after each frame (low 16 bits) */
        u16 rngPeer[16];     /* the peer's, by frame... */
        s16 rngPeerF[16];    /* ...for this frame */
        s32 rngBadF;         /* first frame the random states differed (-1: never) */
        u16 rngBadN, animN;
        s32 peerAck;         /* newest of our input frames the peer holds */
        CoopNsV mv;          /* our player's speeds after frame me.f, sent */
        CoopNsV rxv[16];     /* the peer's truth speeds, by frame */
        CoopNsV hv[16];      /* our run of the peer's player's speeds, by frame */
        u8 stDiff;           /* truths in a row whose state our run could not take */
        u16 holdN;           /* truths followed as a puppet (log 50) */
};
static CoopNs sNs; /* own bss: an extra object has no retail budget */
static dActor_c *sCapFix; /* a block's cap, its heading to fix (Coop_Spawn) */
static s32 sPeerCharF = -0x10000; /* sNs.F when a character door here changed the other (Coop_DoorChange) */
extern "C" CoopEnemyBlock *Coop_TxEnemies(void);
extern "C" const CoopEnemyBlock *Coop_RxEnemies(void);
int Coop_Native(void) { return COOP_NATIVE && Coop_IsActive(); }
int Coop_NativeRunning(void) {  return Coop_Native() && sNs.phase != 0; }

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
extern void func_0201a03c(u32 context, void *arg);
extern s32 gGlobalTimer;
extern u32 data_0209d50c; /* the main loop's current step */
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
        Coop_Log(42, (int)sNs.F, (int)(data_0209d50c & 0xff), 0);
    }
    func_0201a03c(ctx, arg); /* the game's own: keep the context, stop */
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
        Coop_Log(42, (int)sNs.F, (int)(data_0209d50c & 0xff), sWdSaid);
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
   COOP_LS_DELAY, where both reseed the random states (Coop_MeetSync). */
static void Coop_EggReset(void);
static u8 Coop_EggOf(daPly_c *p);
static void Coop_EggsDrop(daPly_c *p);
static void Coop_EggsGive(daPly_c *p, u8 egg);
extern "C" u8 data_0209f254; /* the egg Yoshi takes to the next level (player Behavior / InitResources) */
static void Coop_ShareReset(void);
/* A session starts (Coop_MeetNow): mid-level, wherever each player stands. */
static void Coop_NsReset(void) {
    int i;
    sNs.phase = 1;
    sNs.ordered = 0xff; /* a new session: the guest's order is set again */
    sCapFix = 0;
    sNs.epoch = (u8)gCurrentSublevel; /* both consoles in this level meet on this key */
    sNs.peerSeen = sNs.peerGone = 0;
    sNs.desync = 0;
    sNs.F = 0;
    sNs.peerLast = COOP_LS_DELAY - 1;
    sNs.peerAck = COOP_LS_DELAY - 1;
    sNs.stallMax = 0;
    MI_CpuClear8(sNs.loc, sizeof(sNs.loc));
    MI_CpuClear8(sNs.peer, sizeof(sNs.peer));
    for (i = 0; i < 8; i++)
        sNs.hashF[i] = -1;
    sNs.hashOutF = -1;
    sNs.started = sNs.peerStarted = 0;
    for (i = 0; i < 16; i++)
        sNs.hist[i].f = sNs.rxr[i].f = sNs.hv[i].f = sNs.rxv[i].f = -1;
    sNs.me.f = sNs.rx.f = sNs.mv.f = -1;
    sNs.stDiff = 0;
    sNs.holdN = 0;
    sNs.rxDone = -1;
    sNs.corrOk = sNs.corrN = sNs.stBad = 0;
    sNs.rngF = -1;
    sNs.paused = sNs.peerPaused = 0;
    sNs.slotPaused[0] = sNs.slotPaused[1] = 0;
    sNs.lastSt[0] = sNs.lastSt[1] = 0;
    sNs.myMode = sNs.modeSet = data_0209f498[0].mode;
    sNs.healN = sNs.areaN = sNs.mouthN = sNs.rngBadN = sNs.animN = 0;
    sNs.rngBadF = -1;
    for (i = 0; i < 16; i++)
        sNs.rngPeerF[i] = -1;
    Coop_CrashLogOn();
    sNs.msgNow[0] = sNs.msgNow[1] = sNs.talkBase[0] = sNs.talkBase[1] = 0;
    sNs.msgAns = sNs.ansNow[0] = sNs.ansNow[1] = 0;
    sNs.sx = sNs.sz = 0;
    sNs.segg = sNs.pegg = 0;
    {
        u32 go = ((CoopLs *)(void *)Coop_TxEnemies())->echoH; /* the last level change stays announced */
        MI_CpuClear8(Coop_TxEnemies(), sizeof(CoopEnemyBlock));
        ((CoopLs *)(void *)Coop_TxEnemies())->echoH = go;
    }
    Coop_Log(21, sNs.epoch, (u8)gCurrentSublevel, (int)((u32)data_0209e650 >> 16));
}
/* The co-op adventure starts (both consoles, from the lobby): no new-file
   intro (the "Dear Mario" letter, Lakitu), and the two players a little
   apart on the castle grounds instead of one inside the other. */
#include "SaveBlock.h"
static u8 sSpread;
static int Coop_MyLevel(void);
extern "C" void StartFile(s8 levelID, u8 entranceID);
void Coop_StartFile(void) {
    gSaveBlock.file.flags2 |= FILE_FLAGS2_INTRO_DONE;
    sSpread = 1;
    StartFile(1, 0);
}
static void Coop_SpreadStep(void) {
    daPly_c *p = gPlayers[0];
    s32 d;
    u16 side;
    if (!sSpread || p == 0 || Coop_MyLevel() != 1)
        return;
    sSpread = 0;
    d = (Coop_GetLocalAid() ? 150 : -150) << 12;
    side = (u16)((u16)p->mAngle.y + 0x4000);
    p->mPos.x += FX_MUL(FX_SinIdx(side >> 4), d);
    p->mPos.z += FX_MUL(FX_CosIdx(side >> 4), d);
    p->mPrevPos = p->mPos;
}
/* Player 0's InitResources: a level starts. Alone at once, no waiting: a
   session starts when both are in it (Coop_MeetNow). */
void Coop_NativeBegin(void) {
    Coop_EggReset(); /* the stage's palette VRAM starts over */
    if (!Coop_Native())
        return;
    sNs.phase = 0;
    sNs.started = 0;
    ((CoopLs *)(void *)Coop_TxEnemies())->sess = 0;
    Coop_ShareReset();
    Coop_CrashLogOn();
    Coop_Log(21, 0xff, (u8)gCurrentSublevel, 0);
}

/* The state fingerprint, by aid (each console's slot 0 is its own player). */
static u32 Coop_NsHash(void) {
    u32 h = (u32)data_0209e650 * 31u + (u32)data_ov002_0210e160;
    dActor_c *a; /* (players: puppets, not in the fingerprint) */
    /* level objects: an order-free sum (the actor lists may be ordered differently) */
    {
        u32 os = 0, n = 0;
        for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a)) {
            if (a->mDeathTableID < 0 || a->actorID == 0xbf)
                continue;
            os += ((u32)a->mPos.x ^ ((u32)a->mPos.y * 3u) ^ ((u32)a->mPos.z * 7u)) + a->actorID;
            if (sNs.dump)
                Coop_Log(31, a->actorID * 1000 + a->mDeathTableID, a->mPos.x >> 12, a->mPos.z >> 12);
            n++;
        }
        h += os;
    }
    return h;
}

/* Take whatever new frames the peer's latest packet holds. */
static void Coop_NsMerge(void) {
    int peerAid = Coop_PuppetToAid(1);
    const CoopLs *p = (const CoopLs *)(const void *)Coop_RxEnemies();
    (void)peerAid;
    int k;
    if (p->magic != 'L')
        return;
    if (p->epoch != sNs.epoch || p->sess != 1) {
        if (sNs.peerSeen)
            sNs.peerGone = 1; /* it was here and left: stop now, no waiting */
        return;
    }
    if (!sNs.peerSeen && p->last > 60 && sNs.F < 30)
        sNs.peerGone = 1;     /* it runs this level since long: its world is not ours */
    sNs.peerSeen = 1;
    sNs.peerPaused = p->sess == 2;
    if (p->own.f < COOP_NS_VF && (p->sx != 0 || p->sz != 0)) { /* later: its speeds */
        sNs.psx = p->sx; sNs.psy = p->sy; sNs.psz = p->sz; sNs.psry = p->sry; sNs.psch = p->sch;
        sNs.pegg = p->own.pad; /* its egg at the start (Coop_NsPublish) */
        sNs.peerStarted = 1;
    }
    if (p->own.f > sNs.rx.f)
        sNs.rx = p->own;
    if (p->own.f >= 0) {
        sNs.rxr[p->own.f & 15] = p->own;
        if (p->own.f >= COOP_NS_VF) {
            CoopNsV *v = &sNs.rxv[p->own.f & 15];
            v->f = p->own.f;
            v->h = p->sx;
            v->y = p->sy;
            v->xz = p->sz;
        }
        sNs.rngPeer[p->own.f & 15] = p->rng;
        sNs.rngPeerF[p->own.f & 15] = p->own.f;
    }
    {   /* what it holds of ours (within a few frames of F) */
        s32 a = sNs.F + (s8)(u8)(p->ack - (u8)sNs.F);
        if (a > sNs.peerAck)
            sNs.peerAck = a;
    }
    for (k = 0; k < COOP_LS_N; k++) {
        s32 f = p->last - (COOP_LS_N - 1) + k;
        if (f == sNs.peerLast + 1) {
            sNs.peer[f & 31] = p->in[k];
            sNs.peerLast = f;
        }
    }
    if (p->hashFrame >= 0) {
        int i = (p->hashFrame / 30) & 7;
        if (sNs.hashF[i] == p->hashFrame && sNs.hash[i] != p->hash) {
            sNs.hashF[i] = -1; /* once */
            if (sNs.desync < 255)
                sNs.desync++;
            /* mid-level meetings start from two worlds that differ (moving
               things): only the first ones are worth a line, no object list */
            if (sNs.desync <= 3)
                Coop_Log(20, p->hashFrame, (int)(sNs.hash[i] & 0xffff), (int)(p->hash & 0xffff));
        }
    }
}

static void Coop_NsPublish(void) {
    CoopLs *o = (CoopLs *)(void *)Coop_TxEnemies();
    s32 last = sNs.F + COOP_LS_DELAY;
    int k;
    /* the inputs from the first one the peer lacks: a few lost packets
       (a console held up by a load) cannot leave a hole no packet fills */
    if (sNs.peerAck + COOP_LS_N < last)
        last = sNs.peerAck + COOP_LS_N;
    o->magic = 'L';
    o->epoch = sNs.epoch;
    o->sess = 1;
    o->last = (s16)last;
    if (sNs.me.f >= COOP_NS_VF && sNs.mv.f == sNs.me.f) { /* spawned by now: our speeds */
        o->sx = sNs.mv.h; o->sy = sNs.mv.y; o->sz = sNs.mv.xz;
    } else {
        o->sx = sNs.sx; o->sy = sNs.sy; o->sz = sNs.sz;
    }
    o->sry = sNs.sry; o->sch = sNs.sch;
    o->hash = sNs.hashOut;
    o->hashFrame = (s16)sNs.hashOutF;
    o->own = sNs.me;
    o->own.pad = sNs.segg; /* the spare byte: our egg at the start, with the start state */
    o->rng = (u8)sNs.rngMine[sNs.me.f & 15];
    o->ack = (u8)sNs.peerLast;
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
static u32 Coop_NsOwnHash(const CoopLsOwn *o) {
    u32 h = (u32)o->x;
    h = h * 33u + (u32)o->y;
    h = h * 33u + (u32)o->z;
    h = h * 33u + (u16)o->ry;
    h = h * 33u + o->anim;
    return h * 33u + o->afr;
}
static void Coop_NsTake(CoopLsOwn *o, daPly_c *p, s32 f) {
    dExtAnm2Model_c *body = p->mModels.mBodyModels[p->GetBodyModelID(p->param1 & 0xff, 0)];
    o->f = (s16)f;
    o->ry = p->mAngle.y;
    o->x = p->mPos.x; o->y = p->mPos.y; o->z = p->mPos.z;
    o->anim = (u16)(p->mCharFileBase >> 2);
    o->afr = (u16)(body ? ((u32)body->currFrame >> 8) : 0);
    o->st = (u32)p->mState;
    o->mouth = p->mMouthHoldTimer;
    o->area = p->mAreaId;
    o->pad = 0;
}
static void Coop_NsTakeV(CoopNsV *v, daPly_c *p, s32 f) {
    v->f = (s16)f;
    v->h = p->mHorzSpeed;
    v->y = p->mSpeed.y;
    v->xz = (s32)(((u32)(u16)(s16)(p->mSpeed.x >> 8) << 16) | (u16)(s16)(p->mSpeed.z >> 8));
}
static s32 Coop_NsVx(s32 xz) { return (s32)(s16)(u16)((u32)xz >> 16) * 256; }
static s32 Coop_NsVz(s32 xz) { return (s32)(s16)(u16)xz * 256; }
static s32 Coop_NsAbs(s32 v) { return v < 0 ? -v : v; }

/* States any other can hand over to (no object, no target, no animation
   to wait for): walking, standing, falling, swimming. */
extern daPly_c::State data_ov002_0211013c, data_ov002_021101b4, data_ov002_0211067c;
static int Coop_NsFreeState(u32 st) {
    return st == (u32)&data_ov002_0211013c || st == (u32)&daPly_c::ST_WAIT ||
           st == (u32)&data_ov002_021101b4 || st == (u32)&data_ov002_0211067c;
}

/* The truth for frame f (the other player as its owner ran it) against our
   run of it at f: the difference goes onto the player now, and onto the
   later history so it is not counted twice. Its speeds too (from frame
   COOP_NS_VF): a position put back with the wrong speed drifts off again
   every frame (a meeting mid-run: our run of it starts standing). The
   animation too: when ours still plays the one we had at f, it takes the
   owner's (and its frame). A state our run cannot take (a door, a talk:
   an object that answered on its owner's console only) makes it a puppet
   of the truth until the states meet again. */
static void Coop_NsFix(s32 F, const CoopLsOwn *t) {
    daPly_c *q = gPlayers[1];
    CoopLsOwn *h = &sNs.hist[t->f & 15];
    const CoopNsV *tv = &sNs.rxv[t->f & 15];
    CoopNsV *hv = &sNs.hv[t->f & 15];
    dExtAnm2Model_c *body;
    s32 dx, dy, dz, g;
    s32 dh, dvx, dvy, dvz;
    s16 da;
    s16 dm;
    int healed, hold, sp;
    if (h->f != t->f)
        return; /* (frames tagged as s16: equal modulo 65536) */
    if (t->st != h->st && (sNs.stBad++ & 31) == 0)
        Coop_Log(37, t->f, (int)(t->st & 0xffff), (int)(h->st & 0xffff)); /* states differ */
    healed = 0;
    if (t->st != h->st && (u32)q->mState == h->st && Coop_NsFreeState(t->st) && q->mEatingPlayer == 0) {
        /* ours went (or stayed) elsewhere and the owner's is back to a plain
           one: take it, or ours can stay stuck (a hurt that waits for its
           animation, while the corrections play the owner's walk) */
        if (q->ChangeState(*(daPly_c::State *)t->st)) {
            healed = 1;
            if ((sNs.healN++ & 15) == 0)
                Coop_Log(44, t->f, (int)(t->st & 0xffff), (int)(h->st & 0xffff));
        }
    }
    /* two truths in a row (a transition one frame apart is no reason) */
    hold = t->st != h->st && !healed && (u32)q->mState != t->st && q->mEatingPlayer == 0;
    if (!hold)
        sNs.stDiff = 0;
    else if (sNs.stDiff < 255)
        sNs.stDiff++;
    hold = hold && sNs.stDiff >= 2;
    dx = t->x - h->x; dy = t->y - h->y; dz = t->z - h->z;
    da = (s16)(t->ry - h->ry);
    dm = (s16)(t->mouth - h->mouth);
    sp = tv->f == t->f && hv->f == t->f;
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
            Coop_Log(46, t->f, t->mouth, h->mouth);
    }
    if (t->anim != h->anim && (sNs.animN++ & 15) == 0)
        Coop_Log(48, t->f, t->anim, h->anim); /* DESYNC: an animation the owner plays and our run does not */
    if ((dx | dy | dz | da | dm | dh | dvx | dvy | dvz) == 0 && t->anim == h->anim && t->area == h->area &&
        !healed && !hold) {
        sNs.corrOk++;
        return;
    }
    sNs.corrN++;
    if (t->anim != h->anim && (u32)(h->anim << 2) == q->mCharFileBase && t->anim < 0x100) {
        q->SetAnim(t->anim, 0, 0x1000, 0);
        body = q->mModels.mBodyModels[q->GetBodyModelID(q->param1 & 0xff, 0)];
        if (body)
            body->currFrame = (fx32)((u32)t->afr << 8);
    }
    if (hold) {
        /* our run's own motion since f is not the owner's: the player goes
           where the truth is, carried on by its last step, at its speeds */
        const CoopLsOwn *p = &sNs.rxr[(t->f - 1) & 15];
        s32 vx = 0, vy = 0, vz = 0, n = F - 1 - t->f;
        if (p->f == (s16)(t->f - 1)) {
            vx = t->x - p->x; vy = t->y - p->y; vz = t->z - p->z;
            if (Coop_NsAbs(vx) + Coop_NsAbs(vy) + Coop_NsAbs(vz) > (128 << 12))
                vx = vy = vz = 0; /* a warp, not a step */
        }
        dx = t->x + vx * n - q->mPos.x; dz = t->z + vz * n - q->mPos.z; /* (log) */
        q->mPos.x = t->x + vx * n; q->mPos.y = t->y + vy * n; q->mPos.z = t->z + vz * n;
        q->mPrevPos.x = q->mPos.x - vx; q->mPrevPos.y = q->mPos.y - vy; q->mPrevPos.z = q->mPos.z - vz;
        q->mAngle.y = q->mPrevAngle.y = t->ry;
        if (sp) {
            q->mHorzSpeed = tv->h;
            q->mSpeed.x = Coop_NsVx(tv->xz); q->mSpeed.y = tv->y; q->mSpeed.z = Coop_NsVz(tv->xz);
        }
        for (g = t->f + 1; g < F; g++) {
            h = &sNs.hist[g & 15];
            if (h->f == (s16)g) {
                h->x = t->x + vx * (g - t->f); h->y = t->y + vy * (g - t->f); h->z = t->z + vz * (g - t->f);
                h->ry = t->ry;
                h->anim = t->anim;
                h->mouth = (u16)(h->mouth + dm);
                h->area = t->area;
            }
            if (sp && sNs.hv[g & 15].f == (s16)g) {
                sNs.hv[g & 15] = *tv;
                sNs.hv[g & 15].f = (s16)g;
            }
        }
        if ((sNs.holdN++ & 31) == 0)
            Coop_Log(50, t->f, (Coop_NsAbs(dx) + Coop_NsAbs(dz)) >> 12, (int)(t->st & 0xffff));
        return;
    }
    q->mPos.x += dx; q->mPos.y += dy; q->mPos.z += dz;
    q->mPrevPos.x += dx; q->mPrevPos.y += dy; q->mPrevPos.z += dz;
    q->mAngle.y += da; q->mPrevAngle.y += da;
    if (healed && sp) { /* a new state: its speeds as the owner's had them */
        q->mHorzSpeed = tv->h;
        q->mSpeed.x = Coop_NsVx(tv->xz); q->mSpeed.y = tv->y; q->mSpeed.z = Coop_NsVz(tv->xz);
    } else {
        q->mHorzSpeed += dh;
        q->mSpeed.x += dvx; q->mSpeed.y += dvy; q->mSpeed.z += dvz;
    }
    for (g = t->f + 1; g < F; g++) {
        CoopNsV *v = &sNs.hv[g & 15];
        h = &sNs.hist[g & 15];
        if (h->f == (s16)g) {
            h->x += dx; h->y += dy; h->z += dz; h->ry += da;
            h->anim = t->anim;
            if (healed)
                h->st = t->st;
            h->mouth = (u16)(h->mouth + dm);
            h->area = t->area;
        }
        if (v->f == (s16)g) { /* (x, z: >> 8 both sides, the difference stays exact) */
            v->h += dh; v->y += dvy;
            v->xz = (s32)(((u32)(u16)(s16)((Coop_NsVx(v->xz) + dvx) >> 8) << 16) |
                          (u16)(s16)((Coop_NsVz(v->xz) + dvz) >> 8));
        }
    }
    if ((sNs.corrN & 31) == 1)
        Coop_Log(32, t->f, (Coop_NsAbs(dx) + Coop_NsAbs(dz)) >> 12, da);
}
/* Every frame our run has reached and its truth is here, oldest first. */
static void Coop_NsCorrect(s32 F) {
    s32 g;
    if (gPlayers[1] == 0)
        return;
    for (g = sNs.rxDone + 1; g < F; g++) {
        const CoopLsOwn *t = &sNs.rxr[g & 15];
        if (g < F - 15) {
            sNs.rxDone = g; /* too old: dropped */
            continue;
        }
        if (t->f != (s16)g) {
            if ((s16)(sNs.rx.f - (s16)g) <= 0)
                break;    /* not here yet: next time */
            /* lost (a newer one is here, none for g will come): the next
               truth holds g's difference too. Waiting stopped every
               correction until g fell out of the ring (15 frames). */
            sNs.rxDone = g;
            continue;
        }
        if (sNs.rngPeerF[g & 15] == (s16)g && sNs.rngPeer[g & 15] != sNs.rngMine[g & 15]) {
            /* DESYNC: the two worlds drew differently from the random state
               (49: the first frame it happened, then every 64th frame) */
            if (sNs.rngBadF < 0) {
                sNs.rngBadF = g;
                Coop_Log(49, g, sNs.rngMine[g & 15], sNs.rngPeer[g & 15]);
            } else if ((sNs.rngBadN & 63) == 0) {
                Coop_Log(47, g, sNs.rngMine[g & 15], sNs.rngPeer[g & 15]);
            }
            sNs.rngBadN++;
        }
        Coop_NsFix(F, t);
        sNs.rxDone = g;
    }
}

/* The session ends (the other left, never came, or this console leaves the
   level): the next packets say so at once, so the other stops waiting too.
   From here the other player is a puppet of its sent state (Coop_PuppetBehavior). */
static void Coop_DoorsDrop(void);
static void Coop_NsEnd(int why) {
    CoopLs *o = (CoopLs *)(void *)Coop_TxEnemies();
    if (sNs.phase != 0)
        Coop_Log(22, sNs.F, sNs.peerLast, why);
    sNs.phase = 0;
    Coop_DoorsDrop(); /* a door mid-swing for the other player: closed */
    o->sess = 0;
    /* alone from here: the other player is not shown (Coop_PuppetBehavior
       hides it) and its counters no longer add to ours */
    gNumPlayers = 1;
    gNumCoins[1] = 0;
    gNumRedCoins[1] = 0;
    gNumStageStars[1] = 0;
}

/* The link step while the lockstep runs: returns 1 when it handled it. */
void Coop_NativeOrder(daPly_c *local);
static void Coop_NsSpawn(void);
static void Coop_BlobStep(void);
static int Coop_BlobReady(void);
static void Coop_HpSpawn(void);
static void Coop_HpStep(s32 F);
static int Coop_MeetNow(void);
static void Coop_MeetSync(void);
static void Coop_MeetCool(void);
static int Coop_InCourse(void);
void Coop_SetPeerChar(int c);
int Coop_CurStar(void);
static void Coop_CapHookIn(void);
static void Coop_AnsRestore(void);
extern "C" int Coop_NsStep(void) {
    
    s32 F;
    int slot, waited = 0;
    Coop_AnsRestore();
    Coop_CapHookIn();
    Coop_SpreadStep();
    Coop_BlobStep(); /* the level, counters and objects gone, both ways */
    if (!Coop_NativeRunning() && !Coop_MeetNow())
        return 0;
    F = sNs.F;
    if (sNs.rngF == F) { /* whatever the last drawing drew from the random states is undone */
        data_0209e650 = sNs.rngA;
        data_0209d4b8 = sNs.rngB;
        sNs.rngF = -1;
    }
    if (F < 5)
        Coop_Log(33, F, gPlayers[0] != 0, gPlayers[1] != 0); /* start trace */
    {   /* this frame's local input, for frame F + delay */
        CoopLsIn *in = &sNs.loc[(F + COOP_LS_DELAY) & 31];
        in->keys = data_020a1040.keys;
        in->yaw = data_020a1040.inputYaw;
        in->tx = (u8)data_020a1040.touch.x;
        in->ty = (u8)data_020a1040.touch.y;
        /* bit 7: this console's pause menu is open (its player stands still) */
        if (data_0209f498[0].mode != sNs.modeSet)
            sNs.myMode = data_0209f498[0].mode; /* changed in the pause menu */
        in->touch = (u8)((data_020a1040.touch.touch & 1) | ((sNs.myMode & 3) << 1) | (gGamePaused ? 0x80 : 0) |
                         (gPlayers[0] != 0 ? 0x20 | ((gPlayers[0]->mCharacter & 3) << 3) : 0));
        if (sNs.msgWas && !data_0209d660) {
            sNs.msgSeq++; /* a local message box closed: its talker may go on */
            sNs.msgAns = data_0209d684 & 3; /* with its choice, still held after the box */
        }
        sNs.msgWas = data_0209d660;
        in->pad = (u8)((sNs.msgSeq & 0x3f) | sNs.msgAns << 6);
        /* before the other player is here (frame COOP_LS_DELAY) our own runs
           only on this console: it keeps its live input, no gap at a meeting */
        if (F < COOP_LS_DELAY)
            sNs.loc[F & 31] = *in;
    }
    if (!sNs.started && gPlayers[0] != 0) { /* our start state, sent with every packet */
        sNs.sx = gPlayers[0]->mPos.x; sNs.sy = gPlayers[0]->mPos.y; sNs.sz = gPlayers[0]->mPos.z;
        sNs.sry = gPlayers[0]->mAngle.y;
        sNs.sch = (u8)((((dActor_c *)(void *)gPlayers[0])->param1 & 3) | (((Coop_CurStar() + 1) & 15) << 2));
        sNs.segg = Coop_EggOf(gPlayers[0]);
        Coop_GetSync()->dc[6] = (u16)(u32)gPlayers[0]; /* spawned: no entrance snap when the session ends */
        if (sNs.sx == 0 && sNs.sz == 0)
            sNs.sx = 1;
        sNs.started = 1;
    }
    if (gPlayers[0] != 0)
        Coop_NativeOrder(gPlayers[0]); /* here, outside the execute loop */
    if (F > 0)
        sNs.rngMine[(F - 1) & 15] = (u8)data_0209e650; /* 8 bits travel */
    if (F > 0 && gPlayers[0] != 0) {
        Coop_NsTake(&sNs.me, gPlayers[0], F - 1);
        Coop_NsTakeV(&sNs.mv, gPlayers[0], F - 1);
    }
    if (F > 0 && gPlayers[1] != 0) {
        Coop_NsTake(&sNs.hist[(F - 1) & 15], gPlayers[1], F - 1);
        Coop_NsTakeV(&sNs.hv[(F - 1) & 15], gPlayers[1], F - 1);
    }
    if (F % 30 == 0 && gPlayers[1] != 0) {
        int i = (F / 30) & 7;
        int aid;
        for (aid = 0; aid < 2; aid++) {
            daPly_c *q = gPlayers[aid == (int)Coop_GetLocalAid() ? 0 : 1];
            Coop_Log(25, aid, q->mPos.x >> 12, q->mPos.z >> 12);
        }
        sNs.hash[i] = Coop_NsHash();
        if (sNs.dump)
            sNs.dump--;
        sNs.hashF[i] = F;
        sNs.hashOut = sNs.hash[i];
        sNs.hashOutF = F;
    }
    Coop_NsPublish();
    Coop_Tick();
    Coop_NsMerge();
    /* the peer's input for F not here yet: hold the game (the picture stays) */
    if (sNs.peerGone) {
        Coop_NsEnd(1);
        return 0;
    }
    /* At the start the other's counters come too (its blob, Coop_BlobStep):
       both consoles add the same two players' coins from the first frame. */
    while (sNs.peerLast < F || (F == COOP_LS_DELAY && !Coop_BlobReady() && waited < 10)) {
        if (!sNs.peerPaused)
            ++waited; /* its pause holds us as long as it lasts */
        /* a meeting: the other begins within a few frames, or not at all (1 s) */
        if (sNs.peerGone || (!sNs.peerSeen && waited > 60) || waited > 300 || !Coop_IsActive()) {
            Coop_NsEnd(sNs.peerGone ? 1 : 2);
            Coop_MeetCool();
            return 0;
        }
        if (waited % 60 == 0)
            Coop_Log(34, F, sNs.peerLast, waited); /* still waiting */
        SVC_WaitVBlankIntr();
        Coop_NsPublish(); /* from what it holds now */
        Coop_BlobStep();
        Coop_Tick();
        Coop_NsMerge();
    }
    if (waited) {
        sNs.stall++;
        if (waited > sNs.stallMax)
            sNs.stallMax = (u16)waited;
    }
    if ((F & 255) == 255)
        Coop_Log(23, sNs.stall, sNs.stallMax, sNs.desync);
    if ((F & 255) == 255)
        Coop_Log(36, F, sNs.corrOk, sNs.corrN); /* the other player: truths matched, corrected */
    if (F == COOP_LS_DELAY && sNs.peerStarted && ((sNs.psch ^ sNs.sch) >> 2) != 0 && Coop_InCourse()) {
        Coop_NsEnd(6); /* the same course, other stars (other objects): each alone */
        Coop_MeetCool();
        return 0;
    }
    Coop_NsCorrect(F);
    Coop_HpStep(F); /* the other's health: its owner's (blob byte 74) */
    if (F == COOP_LS_DELAY && sNs.peerStarted)
        Coop_NsSpawn();
    if (F == COOP_LS_DELAY)
        Coop_MeetSync(); /* after the spawn: whatever it drew does not matter */
    /* every player's record for frame F, slot by slot */
    for (slot = 0; slot < 2; slot++) {
        const CoopLsIn *in = slot == 0 ? &sNs.loc[F & 31] : &sNs.peer[F & 31];
        PlayerInputRecord *r = &data_020a1154[slot];
        r->frame = F;
        r->keys = in->keys;
        r->inputYaw = in->yaw;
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
        if (slot == 1 && (in->touch & 0x20) && gPlayers[1] != 0 && gPlayers[1]->mCharacter != ((in->touch >> 3) & 3) &&
            F - sPeerCharF > COOP_LS_DELAY + 1) /* (a door here just changed it: these records predate it) */
            Coop_SetPeerChar((in->touch >> 3) & 3);
        /* each player's buttons read through its owner's controller mode */
        data_0209f498[slot].mode = (u8)((in->touch >> 1) & 3);
        if (slot == 0)
            sNs.modeSet = data_0209f498[slot].mode;
    }
    /* The stage's CheckCameraInput starts every player's buttons from zero,
       but not while this console has a message box or its pause menu open:
       CheckInput then ORs this frame's onto the last, and the other player's
       presses would repeat on this console only. Under a session the reset
       is done here (before the stage runs) for every console alike. */
    if (((gGamePaused | data_0209f20c | gVsExitScreenActive) & 0xff) != 0 || data_0209d660 != 0) {
        for (slot = 0; slot < 2; slot++) {
            data_0209f498[slot].pressed = 0;
            data_0209f498[slot].held = 0;
        }
    }
    if (gGamePaused && sNs.slotPaused[0]) {
        /* our player stands still: the pause menu reads the live input (no delay) */
        data_020a1154[0].keys = data_020a1040.keys;
        data_020a1154[0].touch = data_020a1040.touch;
        data_020a1154[0].inputYaw = data_020a1040.inputYaw;
    }
    {   /* every player's state change, by aid: both consoles' logs line up by frame */
        int aid;
        for (aid = 0; aid < 2; aid++) {
            int sl = aid == (int)Coop_GetLocalAid() ? 0 : 1;
            daPly_c *q = gPlayers[sl];
            u32 st = q ? (u32)q->mState : 0;
            if (q != 0 && st != sNs.lastSt[aid]) {
                sNs.lastSt[aid] = st;
                Coop_Log(38, F, aid * 100000 + (int)(st & 0xffff),
                         (int)(data_0209f498[sl].held & 0xffff) * 100 + (q->mObjInMouth ? 1 : 0) * 10 + (q->mMouthHoldTimer > 0));
            }
        }
    }
    {   /* the puppet events (Coop_PlyPublishFx) stand down in a session: mark them
           seen, so none is replayed when the session ends */
        const CoopFx *pf = Coop_PeerFx(1);
        if (pf != 0)
            *Coop_SeenEv(1) = pf->evSeq;
    }
    gNumPlayers = 2;
    sNs.F = F + 1;
    return 1;
}

/* The other player, spawned by the link step at frame COOP_LS_DELAY on every
   console: by then each holds the other's start state (the packet with the
   other's input for that frame carries it). Players stand by aid: aid 0 where
   the host's player started, aid 1 one body to its side, both facing the
   host's way. Each console puts its own player on its aid's spot. */
static void Coop_PeerCounters(void);
static void Coop_VoiceSync(void);
static void Coop_NsSpawn(void) {
    daPly_c *me = gPlayers[0], *q = gPlayers[1];
    Vector3 other;
    Vector3_16 ang;
    if (me == 0)
        return;
    /* a meeting mid-level: each where it stands */
    other.x = sNs.psx; other.y = sNs.psy; other.z = sNs.psz;
    ang.x = ang.z = 0;
    ang.y = sNs.psry;
    if (q != 0) { /* still here from a session before (hidden since): it comes back */
        q->mPos = other;
        q->mPrevPos = other;
        q->mAngle.y = ang.y;
        q->mPrevAngle.y = ang.y;
        q->mSpeed.x = q->mSpeed.y = q->mSpeed.z = 0;
        q->mFlags &= ~0x38;
        q->mAreaId = me->mAreaId;
    } else {   /* its body: the form it wears (sch) and the one it really is (its record) */
        const CoopLsIn *r = &sNs.peer[COOP_LS_DELAY & 31];
        u32 real = (r->touch & 0x20) ? (u32)((r->touch >> 3) & 3) : (u32)(sNs.psch & 3);
        u8 keep = data_0209f254;
        /* the egg carried in is our own Yoshi's: InitResources (run inside
           Spawn) would give it to any Yoshi it creates */
        data_0209f254 = 0;
        gPlayers[1] = (daPly_c *)dActor_c::Spawn(0xbf, (1u << 6) | ((u32)(sNs.psch & 3) << 3) | real, other, &ang, -1, -1);
        data_0209f254 = keep;
    }
    Coop_EggsGive(gPlayers[1], sNs.pegg); /* its owner's egg, here as on its console */
    Coop_HpSpawn(); /* its owner's health, not what an earlier session left in slot 1 */
    Coop_PeerCounters();
    Coop_VoiceSync(); /* its character's voice, here too */
    Coop_Log(26, sNs.F, other.x >> 12, other.z >> 12);
}

/* The update order by aid too: on the guest its own player (created first
   by the level) moves behind the other one in the execute list, once that
   one is alive. Collisions between the two resolve the same way everywhere. */
struct Absorb0204405c { struct L { void func_0204405c(void *); }; };
extern "C" int func_0203b27c(void *list, void *node);
void Coop_NativeOrder(daPly_c *local) {
    
    daPly_c *o = gPlayers[1];
    if (Coop_GetLocalAid() == 0 || o == 0 || o->aliveState != 1 || sNs.ordered == sNs.epoch)
        return;
    sNs.ordered = sNs.epoch;
    func_0203b27c(&fManager_c::m_executeManage, &local->manager.behaviorNode);
    ((Absorb0204405c::L *)&fManager_c::m_executeManage)->func_0204405c(&local->manager.behaviorNode);
    Coop_Log(24, sNs.F, 0, 0);
}

/* Every link step, any mode: a scene is about to be created (the old one is
   gone and the next is queued, dScene_c::SpawnIfNecessary runs next frame).
   Seed the random states there, so whatever the new scene's objects draw at
   their creation is the same on every console. */
extern "C" u16 gNextSceneId;
extern "C" u8 data_02092660;
static void Coop_CapEnemyHook(void);
extern "C" void Coop_NsPreScene(void) {
    if (Coop_IsActive())
        Coop_CapEnemyHook(); /* (before the stage's enemies are made) */
    if (!Coop_Native() || gNextSceneId == 0x187 || data_02092660 != 0)
        return;
    Coop_NsEnd(3); /* this console leaves the level */
    Coop_Log(30, gNextSceneId, (int)(data_0209e650 & 0xffff), 0);
    data_0209e650 = 0x5eed1234;
    data_0209d4b8 = 0x0badcafe;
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
extern "C++" u8 data_0209f274;
extern "C" void MTX_MultVec43(const Vector3 *v, const Matrix4x3 *m, Vector3 *out);
extern "C" s32 Vec3_Dist(const Vector3 *a, const Vector3 *b);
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
static dActor_c *sNsCur;  /* the actor whose update runs (Coop_NsCull) */
static u16 sStarEp;   /* epoch + 1 of the session whose other player took a star */
static s8 sStarRet;   /* gReturnSublevel / gReturnEntranceId at that moment */
static u8 sStarRetE;
static u32 sStarPup;  /* uniqueID of that star, held up here as a picture (Coop_StarPup) */
static u8 sStarPupK, sStarPupOn;
static u16 sStarPupT;
static int Coop_StarOther(daStar_c *s) {
    daPly_c *me = gPlayers[0];
    u8 k;
    if (s->mState != daStar_c::STATE_COLLECT_BEGIN || s->mPlayer == 0 || s->mPlayer != gPlayers[1])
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
/* daPly_c::func_ov002_020c94a4's ExitLevel (end of a star dance, kinds 0/3):
   from the other player after Coop_StarOther in this session, it does not
   take this console out (the dance's return level, written just before, is
   put back). */
void Coop_StarExitLevel(void) {
    if (Coop_NativeRunning() && gPlayers[1] != 0 && sNsCur == gPlayers[1] && sStarEp == (u16)(sNs.epoch + 1)) {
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
    return Coop_NativeRunning() && gPlayers[1] != 0 && sNsCur == gPlayers[1];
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
static int Coop_OtherTalk(dActor_c *a);
static void Coop_CapGate(dActor_c *a);
static int Coop_StarPup(daStar_c *s);
/* The other player, and what its door unlock puts on it (the star, kind 8;
   the key): drawn in any room */
static int Coop_WithOther(dActor_c *a) {
    daPly_c *q = gPlayers[1];
    if (q == 0)
        return 0;
    if (a == (dActor_c *)(void *)q)
        return 1;
    return ((a->actorID == 0xb2 && ((daStar_c *)a)->mKind == daStar_c::KIND_8) || a->actorID == 0x11a) &&
           Vec3_Dist(&a->mPos, &q->mPos) < (400 << 12);
}
static void Coop_AnsRestore(void);
static void Coop_OtherAnswer(dActor_c *a);
static void Coop_BossView(dActor_c *a);
static void Coop_WhompPlayers(dActor_c *a);
extern "C" int Coop_NsCull(dActor_c *a) {
    u32 cam = 0, logic = 0;
    s32 thresh, d = 0x7fffffff;
    int i;
    Coop_AnsRestore();
    if (sStarPup != 0 && a->uniqueID == sStarPup)
        return Coop_StarPup((daStar_c *)a);
    if (a->actorID == 0x10d) /* OBJ_MARIO_CAP: who may take it (Coop_CapGate) */
        Coop_CapGate(a);
    if (a->actorID == 0xa4 || a->actorID == 0xa5) /* BATAN, BATANKING */
        Coop_WhompPlayers(a);
    if (!Coop_NativeRunning())
        return 0;
    if (sCapFix != 0)
        Coop_CapFix(a);
    sNsCur = a;
    if (a->actorID == 0xb2 && Coop_StarOther((daStar_c *)a)) /* ACTOR_STAR */
        return 2;
    /* A player whose console is in its pause menu stands still, on every
       console at the same frame (the flag rides in the lockstep input);
       the world and the other player go on (BeforeBehavior ignores the
       pause under native sync). */
    if (a->actorID == 0xbf && ((daPly_c *)a)->mPlayerNo < 2 && sNs.slotPaused[((daPly_c *)a)->mPlayerNo]) {
        daPly_c *pl = (daPly_c *)a;
        pl->mdCcAcPos_c.Clear();     /* untouchable while paused, and no hit kept for later */
        pl->mAttackClsn.Clear();
        pl->func_ov002_020e444c();   /* its model and shadow still placed for the drawing */
        return 2;
    }
    if (Coop_OtherTalk(a)) /* the other's message: its outcome on its console */
        return 2;
    Coop_OtherAnswer(a); /* a race NPC reads the other's answer */
    thresh = a->mClipDistance;
    if (data_0209f274)
        thresh <<= 1;
    /* the camera's view (drawing only); the other player is drawn in any room
       (retail hides whatever stands in a room not shown: one room, ours) */
    if (a->mAreaId >= 0 && !IsAreaShowing(a->mAreaId) && !Coop_WithOther(a)) {
        cam = 0x38;
        a->mCamSpacePos.x = a->mCamSpacePos.y = a->mCamSpacePos.z = 0x7fffffff;
    } else {
        if (a->mClipRadius != 0) {
            Vector3 sp;
            sp.x = a->mPos.x >> 3;
            sp.y = (a->mPos.y + a->mClipOffsetY) >> 3;
            sp.z = a->mPos.z >> 3;
            MTX_MultVec43(&sp, &gViewMtx, &a->mCamSpacePos);
        }
        if (a->mFlags & 0x10003) {
            int r = gClipper.ClipSphere(a->mCamSpacePos, a->mClipRadius, &a->mClipResult);
            if (r > thresh)
                cam = 0x18;
            else if (r > a->mFarDistance)
                cam = 0x10;
        }
    }
    CamBits(a) = (u8)(cam >> 3);
    /* the logic's view: the nearest player */
    if (a->mFlags & 0x10003) {
        for (i = 0; i < 2; i++) {
            daPly_c *p = gPlayers[i];
            if (p != 0) {
                s32 e = Vec3_Dist(&a->mPos, &p->mPos) >> 3;
                if (e < d)
                    d = e;
            }
        }
        if (d > thresh)
            logic = 0x18;
        else if (d > a->mFarDistance)
            logic = 0x10;
    }
    a->mFlags = (a->mFlags & ~0x38u) | logic;
    if (logic == 0x18 && (a->mFlags & 0x10000))
        return 2;
    Coop_BossView(a);
    if (a->actorID == 353) /* DOOR: whichever player reaches it (Coop_DoorStep) */
        return Coop_DoorStep(a);
    return 1;
}

static void Coop_EggColour(dActor_c *a);
extern "C" u32 Coop_NsRenderFlags(dActor_c *a) {
    Coop_AnsRestore();
    if (a->actorID == 9) /* a Yoshi egg: the red Yoshi's are red */
        Coop_EggColour(a);
    if (!Coop_NativeRunning())
        return a->mFlags;
    if (sNs.rngF != sNs.F) { /* the first draw of the frame: the logic is done */
        sNs.rngF = sNs.F;
        sNs.rngA = data_0209e650;
        sNs.rngB = data_0209d4b8;
        /* the other Yoshi's Behavior wrote its own egg there too (after ours on the host) */
        data_0209f254 = Coop_EggOf(gPlayers[0]);
    }
    return (a->mFlags & ~0x38u) | ((u32)CamBits(a) << 3);
}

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
    if (!Coop_IsActive() || gGameMode == 1 || (Coop_NativeRunning() && sNs.F > COOP_LS_DELAY))
        return 0; /* in a session: the other player runs its real code (VS), from
                     its spawn frame (a hidden one from before stays hidden till then) */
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
    if (Coop_NativeRunning() && sNs.rx.f >= 0) {   /* the lockstep's own copy, by frame */
        p->mPos.x = sNs.rx.x; p->mPos.y = sNs.rx.y; p->mPos.z = sNs.rx.z;
        ry = sNs.rx.ry; aid = sNs.rx.anim; afr = sNs.rx.afr;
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
    p->func_ov002_020e4bb8();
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
void Coop_TalkOpened(daPly_c *p) {
    if (p->mPlayerNo < 2)
        sNs.talkBase[p->mPlayerNo] = sNs.msgNow[p->mPlayerNo];
}
int Coop_TalkWaiting(daPly_c *p) {
    if (!Coop_NativeRunning() || p->mPlayerNo > 1)
        return data_0209d660 != 0;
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
    if (Coop_NativeRunning() && gPlayers[0] != 0 && gPlayers[1] != 0 && point == &gPlayers[1]->mPos)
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
int Coop_MenuHook(int result) {
    result = Coop_MenuNoSolo(result);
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
    for (i = 0; i < 2; i++) {
        daPly_c *p = gPlayers[i];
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
    void func_02010e78(const Vector3_16 *rot, s8 areaID, s16 deathTableID);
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
    ((SpawnArg *)(void *)pos)->func_02010e78(rot, areaID, deathTableID);
    o = (dActor_c *)dBase_c::Spawn(actorID, gCurrentScene, spawnParam, 2);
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
    u8 rx[COOP_BLOB_PARTS * 3];   /* the peer's, being put together */
    u8 rxVer;
    u32 rxHave;
    u8 have[COOP_BLOB_PARTS * 3]; /* the peer's, whole */
    u8 haveVer, haveOk;
    u8 pLevel, pVer, pHeld, pHeldOk, pMeet, pCtl; /* its control part */
    u8 ctlAge;    /* frames since its last control part */
    u16 cool;     /* after a meeting failed: not again for a while (or until the other moves) */
    u8 coolLevel;
    /* gone-table sharing */
    u8 shFirst, shVer, shT, shLevel;
    u32 shPrev[16];  /* the peer's row last seen */
    u32 shPend[16];  /* newly gone over there, applied at the next tick... */
    u32 shOld[16];   /* ...these at this one */
} sBl;
static int Coop_MyLevel(void) {
    if (gPlayers[0] == 0 || gNextSublevel >= 0 || gCurrentSublevel < 0)
        return 0xff; /* not playing a level (menus, star select, leaving) */
    return (u8)gCurrentSublevel;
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
    s16 cur, want; s32 at;        /* the copy's here / its owner's, and the frame either last changed */
    u16 n;
} sHp;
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
/* The meeting (Coop_NsSpawn, frame COOP_LS_DELAY): the copy starts at its
   owner's, else full; never dead (a dying owner's console plays its own death). */
static void Coop_HpSpawn(void) {
    s16 h = 0x880;
    if (gPlayers[1] == 0)
        return;
    if (Coop_BlobReady() && sBl.have[74] != 0)
        h = Coop_HpIn(sBl.have[74]);
    if (h <= 0)
        h = 0x100;
    Coop_Log(70, sNs.F, gPlayerHealth[1], h);
    gPlayerHealth[1] = h;
    sHp.cur = sHp.want = h;
    sHp.at = sNs.F;
}
/* Every session frame: a damage or a heal only this world gave the copy (or
   missed) is undone, once neither side has moved for COOP_HP_HOLD frames
   (a real change happens on both sides at the same lockstep frame; the blob
   only says so ~1-2 s later). Slot 0 is never touched; no kill from here. */
static void Coop_HpStep(s32 F) {
    s16 cur, want;
    if (gPlayers[1] == 0 || F <= COOP_LS_DELAY || !Coop_BlobReady() || sBl.have[74] == 0)
        return;
    cur = gPlayerHealth[1];
    want = Coop_HpIn(sBl.have[74]);
    if (cur != sHp.cur || want != sHp.want) {
        sHp.cur = cur;
        sHp.want = want;
        sHp.at = F;
        return;
    }
    if (cur == want || want <= 0 || F - sHp.at < COOP_HP_HOLD)
        return;
    gPlayerHealth[1] = want;
    sHp.cur = want;
    sHp.at = F;
    if ((sHp.n++ & 7) == 0 || cur <= 0)
        Coop_Log(71, F, cur, want);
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
        dActor_c *a;
        for (a = dActor_c::Next(0); a != 0 && Coop_MyLevel() != 0xff; a = dActor_c::Next(a)) {
            int v;
            u16 rec;
            if (a->mDeathTableID < 0 || a->mDeathTableID >= 512 || a->shouldBeKilled)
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
    return (u16)(sBl.have[COOP_OBJ_AT + i * 2] | sBl.have[COOP_OBJ_AT + i * 2 + 1] << 8);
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
        a = Coop_FindObj(id);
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
static int Coop_BlobOk(void) { /* the peer's current blob is held */
    return sBl.haveOk && sBl.pCtl && sBl.haveVer == sBl.pVer;
}
static int Coop_BlobReady(void) { /* ...and it is for this level */
    return Coop_BlobOk() && sBl.have[0] == (u8)gCurrentSublevel && gCurrentSublevel >= 0;
}
/* In a course, the other plays the same star (other stars: other objects). */
static int Coop_SameStar(void) {
    return !Coop_InCourse() || sBl.have[5] == gCurrentStarId;
}
static u32 Coop_HaveWord(int w) {
    const u8 *d = &sBl.have[10 + w * 4];
    return (u32)d[0] | (u32)d[1] << 8 | (u32)d[2] << 16 | (u32)d[3] << 24;
}
/* This console could start a session now (alone in a level, free). */
static int Coop_BossOn(void);
static int Coop_CanMeet(void) {
    return Coop_Native() && sNs.phase == 0 && Coop_MyLevel() != 0xff && !gGamePaused && !data_0209d660 && !sBl.cool &&
           !Coop_BossOn();
}
static void Coop_MeetCool(void) {
    sBl.cool = 180; /* 3 s */
    sBl.coolLevel = sBl.pLevel;
}
static u32 Coop_BlobCtl(void) {
    int meet = sNs.phase == 0 ? Coop_CanMeet() : sNs.F <= COOP_LS_DELAY;
    return 31u << 3 | (u32)Coop_MyLevel() << 8 | (u32)sBl.meVer << 16 | (u32)sBl.haveVer << 19 |
           (u32)(sBl.haveOk != 0) << 22 | (u32)(meet != 0) << 23;
}

/* Objects gone over there go here: at once what it had made gone before we
   came (or it came), ~1-1.5 s late what goes later (a session runs the same
   kills on both consoles: only a real difference is left by then). */
static void Coop_ShareReset(void) {
    sBl.shFirst = 1;
    sBl.shT = 0;
    MI_CpuClear8(sBl.shPend, sizeof(sBl.shPend));
    MI_CpuClear8(sBl.shOld, sizeof(sBl.shOld));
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
        a = Coop_FindObj(id);
        Coop_Log(59, id, a != 0 ? a->actorID : -1, sNs.phase);
        if (a != 0 && a->actorID != 0x1b) /* a PILE's bit is "its coins given": it stays (Coop_ObjFill) */
            a->MarkForDestruction();
    }
}
static void Coop_ShareStep(void) {
    int w;
    if (!Coop_BlobReady() || !Coop_SameStar() || Coop_MyLevel() == 0xff || sBl.pLevel != (u8)gCurrentSublevel) {
        if (Coop_MyLevel() != 0xff && sBl.pCtl && sBl.pLevel != (u8)gCurrentSublevel && sBl.pLevel != 0xff)
            sBl.shFirst = 1; /* it is elsewhere: when it comes, at once again */
        return;
    }
    Coop_ObjStep(sBl.shFirst); /* object states, the same way */
    if (sBl.shFirst) {
        sBl.shFirst = 0;
        sBl.shVer = sBl.haveVer;
        for (w = 0; w < 16; w++) {
            sBl.shPrev[w] = Coop_HaveWord(w);
            Coop_GoneApply(w, sBl.shPrev[w]);
        }
        return;
    }
    if (sBl.shVer != sBl.haveVer) { /* a new blob: what went over there since */
        sBl.shVer = sBl.haveVer;
        for (w = 0; w < 16; w++) {
            u32 v = Coop_HaveWord(w);
            sBl.shPend[w] |= v & ~sBl.shPrev[w];
            sBl.shPrev[w] = v;
        }
    }
    if (++sBl.shT >= 45) {
        sBl.shT = 0;
        for (w = 0; w < 16; w++) {
            if (sBl.shOld[w])
                Coop_GoneApply(w, sBl.shOld[w] & sBl.shPrev[w]);
            sBl.shOld[w] = sBl.shPend[w];
            sBl.shPend[w] = 0;
        }
    }
}

static void Coop_BlobStep(void) {
    CoopLs *o;
    const CoopLs *p;
    u32 g;
    int idx;
    if (!Coop_Native())
        return;
    o = (CoopLs *)(void *)Coop_TxEnemies();
    p = (const CoopLs *)(const void *)Coop_RxEnemies();
    {
        u8 b[COOP_BLOB_PARTS * 3];
        int i, diff = sBl.meVer == 0;
        Coop_BlobFill(b);
        for (i = 0; i < (int)sizeof(b) && !diff; i++)
            diff = b[i] != sBl.me[i];
        if (diff) {
            MI_CpuCopy8(b, sBl.me, sizeof(b));
            sBl.meVer = (u8)(sBl.meVer % 7 + 1);
        }
    }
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
    if (sBl.ctlAge < 255)
        sBl.ctlAge++;
    if (p->magic != 'L')
        return;
    g = p->echoH;
    idx = (int)((g >> 3) & 31);
    if (idx == 31) {
        sBl.pLevel = (u8)(g >> 8);
        sBl.pVer = (u8)((g >> 16) & 7);
        sBl.pHeld = (u8)((g >> 19) & 7);
        sBl.pHeldOk = (u8)((g >> 22) & 1);
        sBl.pMeet = (u8)((g >> 23) & 1);
        sBl.pCtl = 1;
        sBl.ctlAge = 0;
        if (sBl.pVer != sBl.haveVer)
            sBl.haveOk = 0; /* old: and a 3-bit number comes back */
        if (sBl.pVer != sBl.rxVer)
            sBl.rxHave = 0;
        if (sBl.cool && sBl.pLevel != sBl.coolLevel)
            sBl.cool = 0; /* it moved: a meeting may be tried again */
    } else if (idx < COOP_BLOB_PARTS && (g & 7) != 0) {
        u8 *d = &sBl.rx[idx * 3];
        if ((g & 7) != sBl.rxVer) {
            sBl.rxVer = (u8)(g & 7);
            sBl.rxHave = 0;
        }
        d[0] = (u8)(g >> 8);
        d[1] = (u8)(g >> 16);
        d[2] = (u8)(g >> 24);
        sBl.rxHave |= 1u << idx;
        if (sBl.rxHave == (1u << COOP_BLOB_PARTS) - 1) {
            MI_CpuCopy8(sBl.rx, sBl.have, sizeof(sBl.have));
            sBl.haveVer = sBl.rxVer;
            sBl.haveOk = 1;
            sBl.rxHave = 0;
        }
    }
    Coop_ShareStep();
    {   /* in a session the other's counters are its own console's: a coin
           only our world had (taken by our run of it) does not count for it */
        static u8 sCntVer;
        if (Coop_NativeRunning() && sNs.F > COOP_LS_DELAY && Coop_BlobReady() && sCntVer != sBl.haveVer) {
            sCntVer = sBl.haveVer;
            if (gNumCoins[1] != (short)(sBl.have[1] | sBl.have[2] << 8) || gNumRedCoins[1] != (s8)sBl.have[3])
                Coop_Log(63, gNumCoins[1], sBl.have[1] | sBl.have[2] << 8, gNumRedCoins[1] * 10 + sBl.have[3]);
            Coop_PeerCounters();
        }
    }
}
/* Alone in a level the other is in too: start the session here, now. The
   guest begins first (the other free to meet); the host when it sees the
   guest waiting for it. Returns 1 when a session began. */
static int Coop_MeetNow(void) {
    const CoopLs *p = (const CoopLs *)(const void *)Coop_RxEnemies();
    int lv = Coop_MyLevel();
    if (!Coop_CanMeet() || !sBl.pCtl || sBl.ctlAge > 12 || sBl.pLevel != (u8)lv || !sBl.pMeet || !Coop_PeerLinked())
        return 0;
    if (Coop_InCourse() && (!Coop_BlobReady() || !Coop_SameStar()))
        return 0; /* other stars, other objects: each alone (known first) */
    if (Coop_IsHost() && (p->magic != 'L' || p->sess != 1 || p->epoch != (u8)lv))
        return 0;
    Coop_NsReset();
    Coop_Log(53, lv, Coop_IsHost(), sBl.haveOk);
    return 1;
}
/* At the meeting's first common frame, on both consoles alike. */
static void Coop_MeetSync(void) {
    data_0209e650 = 0x5eed1234; /* the random states: the same from here */
    data_0209d4b8 = 0x0badcafe;
    data_ov002_0210e160 = 0x1234abcd;
    if (Coop_BlobReady()) {
        u32 ev = 0;
        int i, w;
        for (i = 0; i < 4; i++)
            ev |= (u32)sBl.have[6 + i] << (i * 8);
        sEventFlags |= (s32)ev; /* the union, both sides */
        for (w = 0; w < 16; w++)
            Coop_GoneApply(w, Coop_HaveWord(w));
        Coop_ObjApply(0); /* both consoles: the further state of each object */
    }
    Coop_Log(55, gCurrentSublevel, gCurrentStarId, Coop_BlobReady());
}
/* The other player's counters, from its blob (both consoles alike). */
static void Coop_PeerCounters(void) {
    if (!Coop_BlobReady())
        return;
    gNumCoins[1] = (short)(sBl.have[1] | sBl.have[2] << 8);
    gNumRedCoins[1] = (s8)sBl.have[3];
    gNumStageStars[1] = (s8)sBl.have[4];
}
/* The other player's character changed (a character door on its console):
   the same body swap here. SetRealCharacter writes the save's character (put
   back) and loads the voices: in a session, ours and its new one (Coop_VoiceGroup). */
#include "SaveBlock.h"
void Coop_SetPeerChar(int c) {
    daPly_c *q = gPlayers[1];
    u8 mine = gSaveBlock.file.mCharacter;
    q->SetRealCharacter((u32)c);
    gSaveBlock.file.mCharacter = mine;
    if (gPlayers[0] != 0) {
        if (!Coop_NativeRunning())
            gPlayers[0]->PlayCharacterSound();
        gPlayers[0]->func_ov002_020e6350();
    }
    Coop_Log(56, sNs.F, c, 0);
}

/* The red Yoshi's eggs are red-spotted, on every console: the egg model's
   palette with its greens turned to the red Yoshi's red, put in palette VRAM
   once per stage (it is reset at each one), and given to the materials of
   the eggs whose Yoshi wears the red colours (aid 1: Coop_ColorAid). */
#include "daYegg_c.h"
#include "BMD_File.h"
#include "nitro/os/cache.h"
extern u32 sVramPalStart, sVramPalEnd;
unsigned int func_02045a50(const void *src, unsigned int size); /* palette VRAM, from the top */
static struct { BMD_File *file; u32 pid; u32 vram; } sRedPal[4];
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
/* The other player at the meeting (frame COOP_LS_DELAY, every console alike):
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
extern "C" void *LoadFile(int handle);
extern "C" void Deallocate(void *ptr);
extern SharedFilePtr data_ov002_0210e7d8, data_ov002_0210e3a0; /* the two egg models */
static u32 Coop_RedPal(BMD_File *f, u32 pid) {
    const u16 *src;
    u32 sz, i, off;
    SharedFilePtr *h;
    char *raw;
    for (i = 0; i < sRedPalN; i++)
        if (sRedPal[i].file == f && sRedPal[i].pid == pid)
            return sRedPal[i].vram;
    if (sRedPalN >= 4 || pid >= f->numPalettes)
        return 0;
    /* the loaded model is trimmed to its header once its texels and palettes
       are in VRAM: the palette is read again from the ROM file */
    h = data_ov002_0210e7d8.filePtr == f ? &data_ov002_0210e7d8 :
        data_ov002_0210e3a0.filePtr == f ? &data_ov002_0210e3a0 : 0;
    sz = f->palettes[pid].size;
    off = (u32)(f->palettes[pid].data - (char *)f);
    if (h == 0 || sz > sizeof(sRedBuf) || sVramPalStart + ((sz + 0xf) & ~0xfu) > sVramPalEnd)
        return 0;
    raw = (char *)LoadFile(h->fileID);
    if (raw == 0)
        return 0;
    src = (const u16 *)(raw + off);
    for (i = 0; i < sz / 2; i++) {
        u32 c = src[i], r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
        if (g > r + 3 && g > b + 3) { /* a green: the red Yoshi's red */
            u32 nr = g + (g >> 1);
            c = (nr > 31 ? 31 : nr) | r << 5 | b << 10 | (c & 0x8000);
        }
        sRedBuf[i] = (u16)c;
    }
    Deallocate(raw);
    Coop_Log(58, off, sz, sRedBuf[1]); /* the red egg palette */
    DC_FlushRange(sRedBuf, sz);
    sRedPal[sRedPalN].file = f;
    sRedPal[sRedPalN].pid = pid;
    sRedPal[sRedPalN].vram = func_02045a50(sRedBuf, sz);
    return sRedPal[sRedPalN++].vram;
}
struct CoopMatState { u32 textureId, paletteId; u32 pad[6]; u32 texPlttBase; u32 polyAttr, difAmb, speEmi; };
/* the egg's Yoshi wears the red colours (aid 1) */
static int Coop_EggIsRed(daYegg_c *e) {
    return e->mPlayer != 0 && (e->mPlayer->param1 & 0xff) == 3 && Coop_IsActive() &&
           (Coop_ColorAid(e->mPlayer->mPlayerNo) & 3) == 1;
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
        v = red ? Coop_RedPal(f, pid) : 0;
        m[i].texPlttBase = (v != 0 ? v : f->palettes[pid].vramOffset) >> sh;
    }
}

/* ...and its shards are red too. The burst (func_ov002_020edca4, ov002)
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
static Particle::SystemDefinition sRedShard;
static u32 sRedShardData[0x38 / 4]; /* the definition's header record */
static u32 sRedShardRamp[0xc / 4];  /* its colour ramp (flags bit 9) */
static u16 Coop_RedOf(u32 c) { /* a green: the red Yoshi's red (as Coop_RedPal) */
    u32 r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
    if (g > r + 3 && g > b + 3) {
        u32 nr = g + (g >> 1);
        c = (nr > 31 ? 31 : nr) | r << 5 | b << 10 | (c & 0x8000);
    }
    return (u16)c;
}
static Particle::SystemDefinition *Coop_RedShardDef(const Particle::SystemDefinition *g) {
    const u32 *src = (const u32 *)(const void *)g->data;
    u16 *h;
    int i;
    /* rebuilt at each burst: behaviors lives in this stage's particle heap */
    for (i = 0; i < 0x38 / 4; i++)
        sRedShardData[i] = src[i];
    h = (u16 *)(void *)sRedShardData;
    h[0x12 / 2] = Coop_RedOf(h[0x12 / 2]); /* the base colour */
    sRedShard = *g;
    sRedShard.data = (Particle::SystemDefinition::Data *)(void *)sRedShardData;
    if (g->optionalB != 0) {
        src = (const u32 *)g->optionalB;
        for (i = 0; i < 0xc / 4; i++)
            sRedShardRamp[i] = src[i];
        h = (u16 *)(void *)sRedShardRamp;
        h[0] = Coop_RedOf(h[0]); /* startColor */
        h[1] = Coop_RedOf(h[1]); /* endColor */
        sRedShard.optionalB = sRedShardRamp;
    }
    return &sRedShard;
}
static void Coop_EggPendingDestroy(daYegg_c *e) {
    Particle::Manager *m;
    Particle::SystemDefinition *g;
    Particle::System *s;
    int i;
    if (sEggPendOrig != 0)
        sEggPendOrig(e);
    if (gParticleControl == 0 || (m = gParticleControl->mManager) == 0 ||
        m->mNumDefinitions <= kPtclYoshiEggBreakC || !Coop_EggIsRed(e))
        return;
    g = &m->mDefinitions[kPtclYoshiEggBreakC];
    for (s = m->mActiveSystems.head, i = 0; s != 0 && i < 4; s = s->next, i++) {
        if (s->mDefinition == g && s->age == 0 && s->position.x == e->mPos.x >> 3 &&
            s->position.y == e->mPos.y >> 3 && s->position.z == e->mPos.z >> 3) {
            s->mDefinition = Coop_RedShardDef(g);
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
   Colours: row 11 for ours (Coop_FixStarSelIcon keeps it too), 12 for the
   other's. The other's icon (small): the story has none, the big one at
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
static u32 sMmKey[2], sMmSig[2];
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
static void Coop_LoadStoryHeads(void) {
    void *h;
    u16 *s;
    int i, k, t;
    sMmKey[0] = sMmKey[1] = 0; /* (a new VS sheet: drawn again) */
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
        Memory::Deallocate(s);
    }
    Deallocate(h);
}
extern "C" void Coop_FixLifeIconHeads(void) {
    Coop_FixLifeIcon();
    Coop_LoadStoryHeads();
}
/* Each slot's icon, made here in two 32x32 layers at the same place: A, the
   head with what wears its own colours (hair), B, a cap worn from another, in
   that one's colours. Two equal sprites scale alike: nothing slips at 3/4.
   Slot 0: A 0x180 (r4-7 c0-3), B 0x109; slot 1: A 0x10d, B 0x190 (VS-free). */
#define COOP_MM_A(slot) ((slot) ? 0x10d : 0x180)
#define COOP_MM_B(slot) ((slot) ? 0x190 : 0x109)
static u8 sMmPx[2][32 * 32];
static void Coop_MmCompose(int slot, const OamAttr *s, int own) {
    u8 (*px)[32 * 32] = sMmPx;
    volatile u16 *obj = (volatile u16 *)0x06600000;
    int n, k, i, w, h, xx, yy;
    MI_CpuClear8(sMmPx, sizeof(sMmPx));
    for (n = 0; n < 2 && s[n].attr3 != 0xffff; n++)
        ;
    for (k = n; k >= 0; k--) { /* the last entry is the bottom one */
        int t = s[k].attr2 & 0x3ff, layer = (s[k].attr2 >> 12) == 10 + own ? 0 : 1;
        int ax = s[k].attr1 & 0x1ff, ay = s[k].attr0 & 0xff;
        Coop_ObjSize(&s[k], &w, &h);
        if (ax >= 0x100)
            ax -= 0x200;
        if (ay >= 0x80)
            ay -= 0x100;
        for (yy = 0; yy < h; yy++)
            for (xx = 0; xx < w; xx++) {
                int cx = ax + 16 + xx, cy = ay + 16 + yy, m = Coop_MmTile(t + (yy >> 3) * 32 + (xx >> 3)), v;
                if (m < 0 || cx < 0 || cx >= 32 || cy < 0 || cy >= 32)
                    continue;
                v = (sMmStory[m * 16 + (yy & 7) * 2 + ((xx & 7) >> 2)] >> ((xx & 3) * 4)) & 15;
                if (v == 0)
                    continue;
                px[layer][cy * 32 + cx] = (u8)v;
                if (layer == 0)
                    px[1][cy * 32 + cx] = 0; /* (above the cap) */
            }
    }
    for (i = 0; i < 2; i++) {
        int base = i == 0 ? COOP_MM_A(slot) : COOP_MM_B(slot);
        for (yy = 0; yy < 32; yy++)
            for (xx = 0; xx < 32; xx += 4) {
                const u8 *q = &px[i][yy * 32 + xx];
                obj[(base + (yy >> 3) * 32 + (xx >> 3)) * 16 + (yy & 7) * 2 + ((xx & 7) >> 2)] =
                    (u16)(q[0] | q[1] << 4 | q[2] << 8 | q[3] << 12);
            }
    }
}
static u32 Coop_MmSig(int slot) { /* (the VS sheet loaded again over it: its tile r1 c1) */
    volatile u32 *t = (volatile u32 *)(0x06600000 + (COOP_MM_A(slot) + 33) * 32);
    u32 v = 0;
    int k;
    for (k = 0; k < 8; k++)
        v = v * 31 + t[k];
    return v;
}
void Coop_MapPlayerIcon(int slot, int x, int y, int big) {
    daPly_c *p = gPlayers[slot];
    CoopSync *sy = Coop_GetSync();
    /* the character it really is (mCharacter) and the cap it wears (param1) */
    int ch = p->mCharacter & 3, form = p->param1 & 3, aid = Coop_ColorAid(slot) & 3, k, nocap, cap, row, crow;
    int heads;
    OamAttr l[2];
    volatile u16 *sub;
    u32 key;
    if (slot != 0 && Coop_Native() && !Coop_NativeRunning())
        return; /* the other player is elsewhere (hidden here) */
    heads = sy->storyPalOk && sMmStoryOk && slot < 2;
    {   /* (log 62 on a change: what the icon shows) */
        static u8 sMapLast[2];
        u8 v = (u8)(0x80 | ch << 4 | form << 2 | heads);
        if (slot < 2 && sMapLast[slot] != v) {
            sMapLast[slot] = v;
            Coop_Log(62, slot, ch * 10 + form, heads);
        }
    }
    if (ch == 3 || !heads) {
        /* a Yoshi: its VS head in its colour, with the cap it wears (3: none);
           (no story heads loaded: the same for the others) */
        OAM::RenderSub(big ? OAM::MM_VS_PLAYER_ICONS[aid * 4 + form] : OAM::MM_VS_PLAYER_ICONS_S[aid * 4 + form], x, y, -1, 2);
        return;
    }
    /* The story's icon: the head in this slot's row (11: ours, as the life
       icon), a cap worn from another in that one's colours, in this slot's VS
       Yoshi row (free: it is not a Yoshi). */
    nocap = p->HasNoCap() != 0;
    cap = !nocap && form != ch && form != 3 ? form : -1;
    row = slot == 0 ? 11 : 12;
    crow = aid == 0 ? 13 : 10;
    sub = (volatile u16 *)(0x05000600 + row * 32);
    for (k = 0; k < 16; k++)
        sub[k] = sy->storyPal[ch * 16 + k];
    if (cap >= 0) {
        sub = (volatile u16 *)(0x05000600 + crow * 32);
        for (k = 0; k < 16; k++)
            sub[k] = sy->storyPal[cap * 16 + k];
    }
    key = 0x80000000u | (u32)ch << 4 | (u32)form << 2 | (u32)nocap;
    if (sMmKey[slot] != key || sMmSig[slot] != Coop_MmSig(slot)) {
        Coop_MmCompose(slot, OAM::MM_PLAYER_ICONS[nocap ? ch * 4 + 3 : ch * 4 + form], ch);
        sMmKey[slot] = key;
        sMmSig[slot] = Coop_MmSig(slot);
    }
    k = 0;
    if (cap >= 0) { /* B above A */
        l[k].attr0 = 0x00f0; l[k].attr1 = 0x81f0; l[k].attr2 = (u16)(crow << 12 | COOP_MM_B(slot)); l[k].attr3 = 0;
        k++;
    }
    l[k].attr0 = 0x00f0; l[k].attr1 = 0x81f0; l[k].attr2 = (u16)(row << 12 | COOP_MM_A(slot)); l[k].attr3 = 0xffff;
    if (big)
        OAM::RenderSub(l, x, y, -1, 2);
    else
        OAM::Render(1, l, x, y, -1, 2, 0x1555, 0x1555, 0, -1); /* 3/4: 24 px */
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
   (actors are zeroed at birth), pad_146[1] which of its two rooms were showing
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
extern "C" char data_ov100_02148904[]; /* the character change */
extern "C" char data_ov100_021488d4[], data_ov100_021488e4[]; /* unlocking with a star / a key */
extern "C++" unsigned char NumStars(void);
extern "C" u8 data_ov100_021480d0[];   /* by mKeyModelIdx - 1: the character behind the door */
extern "C" unsigned char DecIfAbove0_Byte(unsigned char *);
extern "C" void Vec3_Sub(Vector3 *, const Vector3 *, const Vector3 *); /* (math/CalcLib.h: its Vec3_Dist clashes with ours) */
extern "C" void Vec3_RotateYAndTranslate(Vector3 *, const Vector3 *, short, const Vector3 *);
extern "C" char data_ov100_021488b4[], data_ov100_021488f4[]; /* closed / swinging */
extern "C" s8 data_ov100_02148204[]; /* DoorVariantInfo[19], 16 bytes: starsNeeded +8, keyIndex +9, flagShift +0xa */
extern "C" u8 data_ov100_02148704;   /* the character-intro latch */
extern "C++" Vector3 data_020a0ebc;
extern "C++" void HideArea(int idx);
extern "C++" s8 gCurrentAreaId;
extern "C++" void func_02012694(unsigned int a, const Vector3 *b);
extern daPly_c::State data_ov002_0211022c; /* St_NoControl */
extern SharedFilePtr data_ov002_02110944, data_ov002_02110924; /* the star's pose (under water) */
/* The other player's star (Coop_StarOther): what StateCollectBegin/Hold/Talk
   show of it, nothing else (no sound object, camera, music, message, save,
   particles): on the player, at scale 1 (3 mega), the pose playing, while
   the player is in that dance's no-control state; then it goes (or after
   5 s if the dance never comes, or when the session ends). */
static int Coop_StarPup(daStar_c *s) {
    daPly_c *q = gPlayers[1];
    int on = Coop_NativeRunning() && q != 0 && s->mPlayer == q && q->Unk_020c9e5c(sStarPupK);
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
        s->mAnmModel1.SetAnim((BCA_File *)(q->mIsUnderwater ? data_ov002_02110924 : data_ov002_02110944).filePtr,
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
    const s8 *e = data_ov100_02148204 + (d->param1 << 4);
    if (d->mState == (void *)data_ov100_021488d4)
        gSaveBlock.file.flags1 |= 0x8000u << e[0xa];
    else if (d->mState == (void *)data_ov100_021488e4)
        gSaveBlock.file.flags1 |= 0x100u << e[0xa];
}
/* The other player missed the door's start here (a puppet of its truths,
   Coop_NsFix hold: here it was not walking or waiting when it reached the
   door): its owner has it in no control and our run did not at the same
   frame. Its unlock starts here now (its star or key, the door's save bit),
   later than there. */
static int Coop_DoorLate(daPly_c *pl, int kind) {
    const CoopLsOwn *t = &sNs.rx;
    const CoopLsOwn *h = &sNs.hist[t->f & 15];
    if (t->f < 0 || h->f != t->f || t->st != (u32)&data_ov002_0211022c || h->st == t->st ||
        (u32)pl->mState == t->st)
        return 0;
    if (kind == 0xe)
        pl->mStateArg = 0; /* TryTalkToDoor(0) */
    if (pl->SetNoControlState((u8)kind, -1, 0) == 0)
        return 0;
    Coop_Log(73, sNs.F, 5, kind);
    return 1;
}
/* CalculateRelativePlayerPos for any player: its offset in the door's frame, in mScale */
static void Coop_DoorRel(daDoor_c *d, daPly_c *p) {
    Vector3 v;
    Vec3_Sub(&v, &p->mPos, &d->mPos);
    Vec3_RotateYAndTranslate(&d->mScale, &data_020a0ebc, (short)-d->mAngle.y, &v);
}
/* St_StayClosed_Main would send anyone in front straight through (TryOpenDoor;
   a character door into St_CharChange) */
static int Coop_DoorPlain(daDoor_c *d) {
    const s8 *e = data_ov100_02148204 + (d->param1 << 4);
    u32 f = gSaveBlock.file.flags1;
    if (data_ov100_02148704 != 0)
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
    int c = d->mKeyModelIdx - 1;
    if (c < 0 || c > 2 || pl == 0)
        return;
    d->param1 = (other != 0 && c != pl->mCharacter && other->mCharacter == c) ? 0xd : (u32)(c + 9);
}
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
    d->mModel.Advance();
    if (d->mModel.Finished() != 0) {
        d->mState = data_ov100_021488b4; /* SetState: the closed door has no enter member */
        d->pad_146[0] = 0;
        pl->mAreaId = (s8)(d->mScale.z < 0 ? d->mAngle.x : d->mAngle.z);
        Coop_DoorRooms(d); /* not ChangeArea, nor the camera bits: ours */
        func_02012694(d->param1 == 0x10 ? 7 : 5, &d->mCamSpacePos);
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
            u32 ch = data_ov100_021480d0[d->mKeyModelIdx - 1];
            if (ch == pl->mCharacter) /* retail: the save's, its owner's own player there */
                ch = 3;
            Coop_SetPeerChar((int)ch); /* SetRealCharacter, our save and voices kept */
            sPeerCharF = sNs.F;
        } else {
            d->mTimer = 64; /* (its 2D sound and music fade: ours) */
        }
        func_02012694(d->param1 == 0x10 ? 7 : 5, &d->mCamSpacePos);
    }
    if (DecIfAbove0_Byte(&d->mTimer) == 0) {
        u32 cam = gCamera->mFlags & 0xc00;
        if (d->TryOpenDoor(data_ov100_021488f4, pl) != 0)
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
    const s8 *e = data_ov100_02148204 + (d->param1 << 4);
    u32 f = gSaveBlock.file.flags1;
    if (e[8] >= 0) {
        if ((f & (0x8000u << e[0xa])) != 0 || NumStars() < e[8])
            return 0;
        if (pl->TryTalkToDoor(0) != 0 || Coop_DoorLate(pl, 0xe))
            d->SetState(data_ov100_021488d4, (int)pl);
        return 1;
    }
    if (e[9] < 0 || d->mKeyModelIdx != 0 || (f & (0x100u << e[0xa])) != 0 || (f & (2u << e[9])) == 0)
        return 0;
    if (pl->TryTalkToKeyDoor() != 0 || Coop_DoorLate(pl, 0xb))
        d->SetState(data_ov100_021488e4, (int)pl); /* its enter: PlacePlayer, the key */
    return 1;
}
static int Coop_DoorStep(dActor_c *a) {
    daDoor_c *d = (daDoor_c *)a;
    daPly_c *pl = 0;
    int aid, slot = 0;
    if (((data_0209f20c | gVsExitScreenActive) & 0xff) != 0)
        return 1; /* BeforeBehavior's own gate stops it */
    Coop_DoorFlag(d);
    if (d->pad_146[0] != 0) {
        void *st = d->mState;
        if ((st == (void *)data_ov100_021488f4 || st == (void *)data_ov100_02148904 ||
             st == (void *)data_ov100_021488d4 || st == (void *)data_ov100_021488e4) && gPlayers[1] != 0) {
            Coop_DoorRel(d, gPlayers[1]);
            if (st == (void *)data_ov100_02148904) {
                Coop_DoorChange(d, gPlayers[1]);
            } else if (st == (void *)data_ov100_021488f4) {
                Coop_DoorSwing(d, gPlayers[1]);
            } else if (st == (void *)data_ov100_021488d4) { /* then through (TryOpenDoor) */
                u32 cam = gCamera->mFlags & 0xc00;
                d->St_UnlockingWithStar_Main(gPlayers[1]);
                gCamera->mFlags = (gCamera->mFlags & ~0xc00u) | cam;
            } else { /* then closed, unlocked: through from there */
                d->St_UnlockingWithKey_Main(gPlayers[1]);
            }
            return 2;
        }
        d->pad_146[0] = 0;
    }
    if (!Coop_NativeRunning() || sNs.F <= COOP_LS_DELAY || d->mState != (void *)data_ov100_021488b4 ||
        data_ov100_02148704 != 0)
        return 1; /* alone (the other a hidden puppet): the retail door */
    for (aid = 0; aid < 2; aid++) {
        slot = aid == Coop_GetLocalAid() ? 0 : 1;
        pl = gPlayers[slot];
        if (pl == 0)
            continue;
        Coop_DoorRel(d, pl);
        if (d->IsInFrontOfPlayer(pl) != 0)
            break;
    }
    if (aid == 2)
        return 1; /* nobody: the retail door (from gPlayers[0]) */
    Coop_DoorVariant(d, pl, gPlayers[slot ^ 1]);
    if (slot == 0)
        return 1; /* ours first: the retail door, with its variant */
    if (!Coop_DoorPlain(d)) {
        d->pad_146[1] = (u8)((IsAreaShowing((s8)d->mAngle.x) ? 1 : 0) | (IsAreaShowing((s8)d->mAngle.z) ? 2 : 0));
        if (Coop_DoorUnlock(d, pl)) {
            if (d->mState != (void *)data_ov100_021488b4) {
                d->pad_146[0] = 1;
                Coop_Log(73, sNs.F, 4, pl->mAreaId);
            }
            return 2;
        }
        Coop_DoorVariant(d, gPlayers[0], gPlayers[1]); /* a message: our player's alone, as before */
        return 1;
    }
    {   /* the other player first (and only it, even when it cannot enter: the
           same as its own console, where the door looks at it alone) */
        u32 cam = gCamera->mFlags & 0xc00;
        u8 was = (u8)((IsAreaShowing((s8)d->mAngle.x) ? 1 : 0) | (IsAreaShowing((s8)d->mAngle.z) ? 2 : 0));
        if ((u32)pl->mState == (u32)&data_ov002_0211022c)
            return 2; /* parked in its door (CanEnterDoor's step 0x13): its console's, not again here */
        if (d->TryOpenDoor(d->mKeyModelIdx != 0 ? data_ov100_02148904 : data_ov100_021488f4, pl) != 0) {
            gCamera->mFlags = (gCamera->mFlags & ~0xc00u) | cam;
            d->pad_146[0] = 1;
            d->pad_146[1] = was;
            Coop_Log(73, sNs.F, 1, pl->mAreaId);
        }
    }
    return 2;
}
/* The session ends: a door swinging for the other player (a puppet from now
   on) closes, so the retail swing does not finish it for ours */
static void Coop_DoorsDrop(void) {
    dActor_c *a = 0;
    while ((a = dActor_c::FindWithActorID(353, a)) != 0) {
        daDoor_c *d = (daDoor_c *)a;
        if (d->pad_146[0] == 0)
            continue;
        d->pad_146[0] = 0;
        if (d->mState == (void *)data_ov100_021488f4 || d->mState == (void *)data_ov100_02148904 ||
            d->mState == (void *)data_ov100_021488d4 || d->mState == (void *)data_ov100_021488e4) {
            d->mState = data_ov100_021488b4; /* (the retail ones would finish it on our player) */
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
   the session start steps (data_ov075_0211d8d0: EnterSessionStart, the
   waiting screen 0x8409 with message 0x225 "One moment please...") after a
   20-tick delay, the solo YES for data_ov075_0211d900; Coop_EntryFrame hands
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
extern dScEntry_c::StepSet data_ov075_0211d8d0; /* session start ("One moment please...") */
extern dScEntry_c::StepSet data_ov075_0211d900; /* solo start */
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
/* sEntryGraphCallback's slot 1 (func_02019404, after the scenes' Behavior and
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
   palette slot 0, once. The red Yoshi (colour aid 1) gets it again with its
   greens made red (Coop_RedOf), once per scene, under its fade-in. */
static u32 sStarSelUid;
static void Coop_StarSelFace(void) {
    fBase_c *sc = gCurrentScene;
    u16 *q;
    int i;
    if (sc == 0 || sc->actorID != 4 || sc->aliveState != 1 || sc->uniqueID == sStarSelUid)
        return;
    sStarSelUid = sc->uniqueID;
    if (!Coop_IsActive() || (Coop_ColorAid(0) & 3) != 1 || (gSaveBlock.file.mCharacter & 3) != 3)
        return;
    q = (u16 *)LoadFile(0x0249);
    if (q == 0)
        return;
    for (i = 0; i < 256; i++)
        q[i] = Coop_RedOf(q[i]);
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
    if (s->mPendingSteps == &data_ov075_0211d8d0 || s->mPendingSteps == &data_ov075_0211d900) {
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
        s->mEntObj->func_ov075_02115134();
        s->mEntObj->func_ov075_02115098(GetLocalPlayerId());
    }
    if (s->mStepDelay < 60)
        s->mStepDelay = 60;
    /* Bottom */
    sIntroFace = 0;
    c = Coop_LobbyChar(Coop_IsHost() ? 0 : 1);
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

/* The co-op lobby's link step (func_0203df40 case 3, in place of
   Coop_LobbyLink, which it runs first).
   Arrival: the second figure walks in on both consoles at about the same
   time. Coop_LobbyLink posts the player count (data_020a0f08, which session
   state 1, func_02030dac, seats right after this step) as soon as the guest
   is linked, which on the host is while the guest still loads; here the
   count stays 1 until the guest has been in its own lobby (phase 1) for
   COOP_JOIN_HOLD frames on the host, and on the guest for its first
   COOP_JOIN_HOLD lobby frames (its fade-in), or until the host started.
   "Touch to start" (the recruit step, UpdateRecruit: the start icon's touch
   or START/SELECT, read the next frame from data_020a1154) only once every
   figure stands at its slot: none held back, the seated count the posted
   one, every figure idle (movement state 0, as "YOU ARE"'s hand-up asks) and
   aimed at its slot. A press held through the gate counts only once let go.
   Guest: its lobby draws slot 0 at once in EnterRecruit, in link mode 0
   (func_0203d8a0: data_020a10a4, its own profile); the host's name, which
   Coop_LobbyLink just put in data_020a10fc[0], is drawn over it in the same
   frame (under the scene's fade-in), then again whenever it changes. */
#include "private/mb_views.h"
extern "C" u8 data_020a0f08;
extern "C" u8 data_0209fc50; /* the seated player count */
extern "C" MBUserInfo data_020a10fc[4];
extern dScEntry_c::StepSet data_ov075_0211d888; /* recruit ("Touch to start") */
#define COOP_JOIN_HOLD 30
static dScEntry_c *sJoinScene;
static u8 sJoinT, sJoinOk, sStartGate;
static u16 sJoinWait; /* host: frames the guest is linked (a fallback: 10 s) */
static u32 sSlot0Sum;
extern "C" void Coop_LobbyLinkX(void) {
    dScEntry_c *s;
    const CoopPlayerState *ps;
    int i, hold, block;
    Coop_LobbyLink();
    s = Coop_EntryScene();
    if (s != sJoinScene) { /* a new lobby (or none) */
        sJoinScene = s;
        sJoinT = 0;
        sJoinWait = 0;
        sJoinOk = 0;
        sStartGate = 0;
        sSlot0Sum = 0;
    }
    if (s == 0 || !Coop_IsActive())
        return;
    /* Arrival (two players: COOP_BC_PLAYERS) */
    if (Coop_IsHost()) {
        ps = Coop_GetPeerState(1);
        if (!Coop_PeerLinked() || ps == 0) {
            sJoinT = 0; /* nobody joined, or gone: the count is 1 anyway */
            sJoinWait = 0;
            sJoinOk = 0;
        } else if (!sJoinOk) {
            if ((ps->flags >> 4) == 1 && !(ps->flags & COOP_FLAG_IN_STAGE) && ++sJoinT >= COOP_JOIN_HOLD)
                sJoinOk = 1;
            if (++sJoinWait >= 600) /* its phase never came: let it in anyway */
                sJoinOk = 1;
        }
        hold = Coop_PeerLinked() && !sJoinOk;
    } else {
        if (!sJoinOk && (Coop_LobbyGo() || ++sJoinT >= COOP_JOIN_HOLD))
            sJoinOk = 1;
        hold = !sJoinOk;
    }
    if (hold && data_020a0f08 > 1)
        data_020a0f08 = 1;
    if (s->mEntObj == 0 || !Coop_SameStep(&s->mBehaviorStep, &data_ov075_0211d888.behavior)) {
        sStartGate = 0;
        return;
    }
    /* "Touch to start" */
    block = hold || data_0209fc50 != data_020a0f08;
    for (i = 0; i < 4; i++) {
        UnknownVsPlayer *f = &s->mEntObj->mPlayers[i];
        if (f->mMoveState != UnknownVsPlayer::MOVE_IDLE || f->mTargetPos.x != s->mEntObj->GetStandingX(i))
            block = 1;
    }
    if (block)
        sStartGate = 1;
    else if (sStartGate && !(data_020a1040.keys & 0x0c) && !data_020a1040.touch.touch)
        sStartGate = 0;
    if (sStartGate)
        for (i = 0; i < 4; i++) {
            data_020a1154[i].keys &= ~0x0c;
            data_020a1154[i].touch.touch = 0;
        }
    /* The guest's slot 0: the host's name */
    if (!Coop_IsHost() && !Coop_LobbyGo()) {
        MBUserInfo *u = &data_020a10fc[0];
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
   (data_0209d684, data_0209d660). In a session the other player's box opens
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
extern daPly_c::State data_ov002_0211022c; /* St_NoControl */
extern MipKeyState data_ov085_0213072c;    /* the key carried (StateCarried) */
/* A yes/no NPC whose answer starts something for both players (Koopa the
   Quick RACE_NOKO 188, the racing penguin 259): while it updates, the answer
   it reads (data_0209d684) is the other player's, from the lockstep record,
   at the frame its talk reaches step 3 on both consoles; put back after. */
static u8 sAnsSet, sAnsKeep, sAnsPut;
static u8 sMsgSet, sMsgKeep, sMsgPut;
static dActor_c *sLogic; /* the boss whose update runs (Coop_BossView) */
static void Coop_AnsRestore(void) {
    sLogic = 0;
    if (sMsgSet) {
        sMsgSet = 0;
        if (data_0209d660 == sMsgPut)
            data_0209d660 = sMsgKeep;
    }
    if (!sAnsSet)
        return;
    sAnsSet = 0;
    if (data_0209d684 == sAnsPut)
        data_0209d684 = sAnsKeep;
}
static void Coop_OtherAnswer(dActor_c *a) {
    daPly_c *q = gPlayers[1];
    if (q == 0 || (a->actorID != 188 && a->actorID != 259) || (dActor_c *)q->mTalkActor != a || q->GetTalkState() != 2)
        return;
    sAnsKeep = data_0209d684;
    sAnsPut = sNs.ansNow[1];
    data_0209d684 = sAnsPut;
    sAnsSet = 1;
    Coop_Log(81, sNs.F, 2, sAnsPut);
}
/* ---- bosses (King Whomp, Big Boo and the Boos, Bowser) ----
   While one of them updates, it sees the same world on both consoles:
   - "a message box is open" (data_0209d660, this console's own box) becomes
     its talker's box as the lockstep has it: up from its talk's step 2 until
     its closed-box count moves (Coop_TalkWaiting), for either player;
   - the camera easing it waits on (func_020092c4, the local camera, behind a
     different player on each console) reports "arrived" at once.
   The Whomps' player list (filled once at their InitResources, before the
   session) is refilled every frame by aid. No session starts during a boss
   fight (its music on layer 3): the newcomer's boss would be a fresh one. */
#include "daBtn_c.h"
extern daPly_c::State data_ov002_0211046c; /* St_Talk */
static int Coop_IsBoss(int id) {
    return id == 0xa5 || id == 0xd1 || id == 0xd2 || id == 0xd4 || id == 0x117;
}
static void Coop_BossView(dActor_c *a) {
    int i;
    if (!Coop_IsBoss(a->actorID))
        return;
    sLogic = a;
    for (i = 0; i < 2; i++) {
        daPly_c *p = gPlayers[i];
        if (p == 0 || (dActor_c *)p->mTalkActor != a || (u32)p->mState != (u32)&data_ov002_0211046c)
            continue;
        sMsgKeep = data_0209d660;
        sMsgPut = (u8)(p->mStateStep == 2 && Coop_TalkWaiting(p));
        data_0209d660 = sMsgPut;
        sMsgSet = 1;
        return;
    }
}
static void Coop_WhompPlayers(dActor_c *a) {
    daBtn_c *w = (daBtn_c *)a;
    int me = Coop_GetLocalAid() & 1;
    w->mPlayers[me] = gPlayers[0];
    w->mPlayers[me ^ 1] = Coop_NativeRunning() ? gPlayers[1] : 0;
}
extern "C" char _ZN5Sound22LoadAndSetMusic_Layer3Ej[];
static int Coop_BossOn(void) { /* its first ldr rX, [pc, #n] names sLayer3Music */
    const u32 *f = (const u32 *)(void *)_ZN5Sound22LoadAndSetMusic_Layer3Ej;
    if ((f[0] & 0xffff0000u) != 0xe59f0000u)
        return 0;
    return **(volatile s32 **)((const u8 *)f + 8 + (f[0] & 0xfff)) >= 0;
}
extern "C" void Coop_AfterBehavior(fBase_c *b, u32 vfSuccess) {
    b->fBase_c::AfterBehavior(vfSuccess);
    Coop_AnsRestore();
}
static int Coop_OtherBoxUp(daPly_c *q) {
    return (u32)q->mState == (u32)&data_ov002_0211022c && (q->mStateStep != 0x15 || Coop_TalkWaiting(q));
}
static int Coop_OtherTalk(dActor_c *a) {
    daPly_c *q = gPlayers[1];
    int j, k;
    if (q == 0)
        return 0;
    if (a == q) { /* its no-control message */
        if ((u32)q->mState != (u32)&data_ov002_0211022c)
            return 0;
        if (q->mStateStep == 0x14) { /* OpenNoControlMessage: on its console only */
            Coop_TalkOpened(q);
            q->mStateStep = 0x15;
        }
        if (q->mStateStep != 0x15 || !Coop_TalkWaiting(q))
            return 0; /* WaitNoControlMessage: on with its anim */
        q->mdCcAcPos_c.Clear();
        q->mAttackClsn.Clear();
        q->func_ov002_020e444c();
        return 1;
    }
    if (a->actorID == 182) { /* PL_CLOSET */
        daObjCloset_c *c = (daObjCloset_c *)a;
        daPly_c *t = c->mTalkingPlayer;
        if (t != q)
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
        /* 0 and 6 fall into the answer once their jingle has started */
        if (m->mState != &data_ov085_0213072c || m->mPlayer != q || (k != 0 && k != 1 && k != 2 && k != 3 && k != 6))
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
   clip does not start (func_02051a98). PlayCharacterSound loads this
   console's player's only (func_02011f7c: heap back to level data_0209b484,
   the group, level data_0209b488), so the other's voice was silent unless
   it was the same character. In a session ours is loaded, then the other's
   archives above it, _MG first (alone, its "_M" bank's clips play: the
   jumps, big hurts, falls), each only while the sound heap keeps room for
   the largest character music group, which func_02011ee4 loads later above
   level data_0209b488: that level is moved over them, so those loads keep
   them. Same character: nothing to add (one sound player: one clip at a
   time). The biggest level groups (NCS_GRP_CASTLE, _SAMUI, _CHIBIDEKA,
   _EX_MARIO) leave room for the _MG one alone with most pairs. */
#include "private/watchdog_alarm.h"
struct SndHeap;
extern struct SndHeap *sSndHeap;
extern int data_0209b488;
extern u8 sPlayerVoiceGroup;
void func_02011f7c(void *g);
extern "C" {
int func_0203d974(void);
int func_020518a0(u32 id, struct SndHeap *heap); /* a wave archive by id, once */
s32 NNS_SndHeapSaveState(struct SndHeap *heap);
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
/* daPly_c::PlayCharacterSound's func_02011f7c (any player's: SetRealCharacter). */
void Coop_VoiceGroup(void *g) {
    daPly_c *me = gPlayers[0], *o = gPlayers[1];
    const u32 *l;
    u32 res = 0, n;
    int i, k = 0, s, og;
    int run = Coop_NativeRunning() && me != 0;
    if (run)
        g = (void *)(0x30 + (me->mCharacter & 3)); /* data_ov002_020ff0f0: always ours */
    func_02011f7c(g);
    if (!run || o == 0 || o == me || func_0203d974() != 0)
        return;
    og = 0x30 + (o->mCharacter & 3);
    l = (const u32 *)NNS_SndArcGetGroupInfo(og);
    if (og == (int)g || l == 0)
        return;
    for (i = 0x34; i < 0x38; i++) { /* NCS_GRP_CHARBGM_*: room for the largest */
        n = Coop_GroupNeed(i);
        if (n > res)
            res = n;
    }
    res += 0x100; /* the level record and section NNS_SndHeapSaveState adds */
    for (i = (int)l[0] - 1; i >= 0; i--) {
        if ((l[1 + i * 2] & 0xff) != 2 || (n = Coop_WarNeed(l[2 + i * 2])) == 0)
            continue;
        if (n + res > NNS_SndHeapGetFreeSize(sSndHeap))
            break;
        s = func_0201a9ec(&gWatchdog); /* as func_020134d8 loads a group */
        n = (u32)func_020518a0(l[2 + i * 2], sSndHeap);
        func_0201a9fc(&gWatchdog);
        func_0201a96c(&gWatchdog, s);
        if (n == 0)
            break;
        k++;
    }
    if (k != 0 && (s = NNS_SndHeapSaveState(sSndHeap)) >= 0)
        data_0209b488 = s;
    Coop_Log(84, sNs.F, og * 10 + k, (int)(NNS_SndHeapGetFreeSize(sSndHeap) >> 10));
}
/* A session starts (Coop_NsSpawn): the other's voice, unless ours is not
   loaded (as retail there) or its is already in. */
static void Coop_VoiceSync(void) {
    daPly_c *me = gPlayers[0], *o = gPlayers[1];
    if (me == 0 || o == 0 || sPlayerVoiceGroup != 0x30 + (me->mCharacter & 3) ||
        (o->mCharacter & 3) == (me->mCharacter & 3) || Coop_GroupNeed(0x30 + (o->mCharacter & 3)) == 0)
        return;
    me->PlayCharacterSound();  /* Coop_VoiceGroup: ours, then its */
    me->func_ov002_020e6350(); /* the character music above them again */
}

/* The main menu without "Adventure" (the solo story: item 0). Its button is
   already gone from the screen and from the stylus (mods/unit020b413c.cpp:
   layout y 0x1c0, below the screen; hit box 1 empty), which leaves HOST
   (item 1, the old VS) and JOIN (item 2, the old Rec Room), x 0x40 and 0xc0,
   and the corner button above them (item 7). The d-pad cursor still went
   there: ov007's Cursor_NextState moves 1 -> 0 on right and 2 -> 0 on left,
   its first press from the parked cursor (Cursor_UpdateParked) asks for 0,
   and down from item 7 goes back to the last one. Every frame, right after
   the menu's frame (func_ov007_020b7090, which leaves the request for the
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
   other's caps and not its own. So the dispatchers see a neutral player
   here (a capless Yoshi: retail shows it every list), collecting while
   either player collects, with every character's caps asked for (the
   "unlocked" request bit: the saves may differ); what retail held back is
   decided per player when it touches a cap (Coop_CapGate). */
#include "CapIconMgr.h"
#include "daObjMarioCap_c.h"
void CapIconMgr_SetMapIconShown(dCapIcon_c *icon, int shown);
void CapIconMgr_Dispatch(void);
void CapIconMgr_DispatchNoCap(void);
extern "C" void CapIconMgr_DispatchVs(void);
extern unsigned char gShowTouchScreenArrows;
static u16 Coop_CapCollecting(void) {
    int i;
    for (i = 0; i < 2; i++) {
        daPly_c *p = gPlayers[i];
        if (p != 0 && (i == 0 || Coop_NativeRunning()) && p->IsCollectingCap())
            return 1; /* mCapFlags 1: IsCollectingCap */
    }
    return 0;
}
/* func_ov001_020aaf40 (dScStage_c::Render, every frame) */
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
        for (i = 0; i < 3; i++)
            gCapIconRequestFlags[i] |= 0x10;
        player->mCharacter = 3; /* only read by the dispatchers, put back below */
        player->param1 = 3;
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
/* What retail held back for its one player, per player: the caps of its
   character and of the one it wears, and with no cap every one but its own.
   A player's lost cap is for that player only. */
static int Coop_CapRefused(daPly_c *p, int c) {
    int i;
    for (i = 0; i < 2 && Coop_NativeRunning(); i++) {
        daPly_c *q = gPlayers[i];
        if (q != 0 && q != p && q->mCharacter == c && q->HasNoCap())
            return 1;
    }
    if (p->HasNoCap())
        return c != p->mCharacter;
    return c == p->mCharacter || c == (int)(p->param1 & 0xff);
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
    for (i = 0; i < 2; i++) {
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
void func_ov001_020aaf40(void);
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
    e->func_02005ed8();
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
/* An arm9 function sent elsewhere for good: ldr pc, [pc, #-4] and the
   address. With `tramp`, its first two words (no pc-relative ones) go there
   first, then a jump back past them: the retail body, callable. */
static void Coop_Hook(void *fn, void *to, u32 *tramp) {
    volatile u32 *f = (volatile u32 *)fn;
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
extern daPly_c *data_0209b458, *data_0209b450;
extern "C" int data_0208e37c, data_0208e380;
static daPly_c *Coop_Closest(dActor_c *a, int novanish) {
    int i, flip;
    if (data_0209b458 != 0)
        return data_0209b458;
    data_0208e380 = 0x7fffffff;
    data_0208e37c = (int)0x80000000;
    flip = Coop_NativeRunning() && (Coop_GetLocalAid() & 1);
    for (i = 0; i < 4; i++) {
        daPly_c *p = gPlayers[i < 2 ? i ^ flip : i];
        s32 d;
        if (p == 0 || (novanish && p->mIsVanish))
            continue;
        d = Vec3_Dist(&a->mPos, &p->mPos);
        if (d < data_0208e380) {
            data_0208e380 = d;
            data_0209b458 = p;
        }
        if (d > data_0208e37c) {
            data_0208e37c = d;
            data_0209b450 = p;
        }
    }
    return data_0209b458;
}
extern "C" daPly_c *Coop_ClosestPlayer(dActor_c *a) { return Coop_Closest(a, 0); }
extern "C" daPly_c *Coop_ClosestNonVanish(dActor_c *a) { return Coop_Closest(a, 1); }
extern "C" int func_020092c4(void *cam, Vector3 *out, const Vector3 *target);
static u32 sCamEaseT[4];
extern "C" int Coop_CamEase(void *cam, Vector3 *out, const Vector3 *target) {
    int r = ((int (*)(void *, Vector3 *, const Vector3 *))(void *)sCamEaseT)(cam, out, target);
    return (sLogic != 0 && Coop_NativeRunning()) ? 1 : r;
}
static void Coop_BossHooks(void) {
    Coop_Hook(_ZN8dActor_c13ClosestPlayerEv, (void *)&Coop_ClosestPlayer, 0);
    Coop_Hook(_ZN8dActor_c22ClosestNonVanishPlayerEv, (void *)&Coop_ClosestNonVanish, 0);
    Coop_Hook((void *)&func_020092c4, (void *)&Coop_CamEase, sCamEaseT);
}
static void Coop_CapHookIn(void) {
    fBase_c *sc = (fBase_c *)gCurrentScene;
    volatile u32 *f = (volatile u32 *)(void *)&func_ov001_020aaf40;
    if (!Coop_IsActive() || sc == 0 || sc->actorID != 3 || f[0] == 0xe51ff004u)
        return;
    Coop_Log(85, (int)(u32)f, (int)f[0], (int)(u32)(void *)&Coop_CapTick); /* the hook goes in */
    f[0] = 0xe51ff004u;
    f[1] = (u32)(void *)&Coop_CapTick;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
    Coop_CapEnemyHook();
    Coop_BossHooks();
    {   /* the stage's first frame ran the retail tick for our player alone:
           its own character's caps were set aside (state 2, never looked at
           again); looked at anew, the same way on both consoles */
        int i;
        for (i = 0; i < 3; i++)
            gCapIconRequestFlags[i] &= ~3;
    }
}

/* "YOU ARE" in its figure's voice. EnterPlayerSelectIntro ends with
   func_02012790(0x122): NCS_SE_BTL_YOU_ARE (NCS_SEQARC_SYSTEM, bank
   NCS_BANK_SE_VOICE_YOSSY), the only "YOU ARE" voice in the archive (VS mode
   has Yoshis only; no Mario/Luigi/Wario one, used or not). Instead: the
   voice a character says walking out of its door, NCS_SE_VO_AFTER_CHG
   (NCS_SEQARC_VOICE 0x21 + 0x40 * character: what Coop_DoorSwing and the
   retail door play through PlayCharVoice; 2D here, func_02012174's
   Play2D(1, ...)), for this console's figure (the host's 0, the guest's 1)
   dressed as Mario, Luigi or Wario; a Yoshi keeps 0x122.
   Its clips need the character's two voice wave archives (NCS_WAVE_SE_VOICE_x
   and _x_MG; the banks are resident); the lobby's group (0x2b,
   NCS_GRP_VS_CASTLE) has Yoshi's only. They are loaded above it once per
   lobby, as soon as the figure's character is known (a frame's file read,
   during the lobby, not at "YOU ARE"); the main menu's group load (state
   data_0209b4a8) frees them. While they are in, 0x122 plays at volume 0 (its
   NNSSndSeqParam in the resident seqarc: bank u16, volume u8, ...), put back
   when the lobby is gone or the voice cannot play.
   The guest's arrow: Coop_IntroLink set data_020a0f10 (GetLocalPlayerId)
   back to 0 with the fade to the main menu, and dEntObj_c's Behavior puts
   the arrow over GetLocalPlayerId()'s figure every frame (SetMarkerPosition,
   while mAnimActive): it jumped onto the host's figure for the whole fade.
   Now it goes back to 0 the first frame the lobby is gone (CleanupResources
   drops sEntryGraphCallback in the same call that lets the next scene spawn,
   which can only happen the frame after: the main menu's init, whose sound
   group load needs func_0203d974() == 0, sees it 0). */
extern "C" u8 data_020a0f10;
static const u8 sVoiceWar[3][2] = {{37, 41}, {39, 42}, {38, 43}};
static dScEntry_c *sVoiceScene;
extern "C" void *NNS_SndArcGetSeqArcParam(int kind, int id);
static u8 sVoiceTried, sVoiceSaid, sVoiceMute; /* sVoiceMute: 1 + 0x122's volume, 0 untouched */
static u8 sAidHold;
extern "C" void Coop_IntroAid(void) {
    if (Coop_EntryScene() != 0)
        sAidHold = 1; /* Coop_EntryVoice, once the lobby is gone */
    else
        data_020a0f10 = 0;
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
            data_020a0f10 = 0;
        }
        return;
    }
    if (s != sVoiceScene) {
        sVoiceScene = s;
        sVoiceTried = 0;
        sVoiceSaid = 0;
    }
    c = Coop_LobbyChar(Coop_IsHost() ? 0 : 1);
    ok = c >= 0 && c <= 2;
    if (ok && !sVoiceTried) {
        sVoiceTried = 1;
        for (i = 0; i < 2; i++) {
            int w;
            if ((n = Coop_WarNeed(sVoiceWar[c][i])) == 0 || n + 0x100 > NNS_SndHeapGetFreeSize(sSndHeap))
                continue;
            w = func_0201a9ec(&gWatchdog); /* as func_020134d8 loads a group */
            func_020518a0(sVoiceWar[c][i], sSndHeap);
            func_0201a9fc(&gWatchdog);
            func_0201a96c(&gWatchdog, w);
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
   group to load, and no music). The sound registry (data_0209b53c) keeps
   a sound only while it is asked for again before each frame's sweep
   (func_020132d8, func_020119c8), so asking every frame here loops it, and
   it stops once the guest leaves link mode 2 for the lobby (Coop_GuestWaitLink
   drops to 0 as the scene starts its fade and chime) or the scene is gone
   (dScene_c::BeforeCleanupResources clears the registry). */
int Sound_PlayIfNotActive(int handle, int bank, int id, short arg);
extern "C" int func_0203da3c(void); /* the link mode */
static int sMbBeep;
static void Coop_MbBeep(void) {
    fBase_c *sc = gCurrentScene;
    if (sc == 0 || sc->actorID != 0x168 || func_0203da3c() != 2 || !Coop_IsActive() || Coop_IsHost()) {
        sMbBeep = 0;
        return;
    }
    sMbBeep = Sound_PlayIfNotActive(sMbBeep, 2, 0x11c, 0);
}
