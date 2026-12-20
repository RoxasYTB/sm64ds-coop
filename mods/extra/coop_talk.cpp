/* sm64ds-coop: NPC talks under native sync, the same on both consoles. A
   mods/extra file: no retail slot.

   ---- the other player's talk, started here too ----
   A talk starts in the NPC's update (daPly_c::StartTalk: a walk or a wait,
   A or B pressed in its talk cylinder). The other player held here (a
   puppet, Coop_NsFix) runs no state of its own, so here the NPC never talked
   and never did what it does after (a cannon, a star, a fight). Its owner's
   truth decides: in St_Talk the truth's spare bits name the one talked to
   (Coop_TkId: death-table id + 1, 10 bits: state-timer bits 8-13 and step
   bits 4-7, Coop_NsTakeV). A truth whose player began a talk lately (a truth
   not in a talk within COOP_TK_FRESH frames, its box not closed yet) that
   ours does not have puts ours in the same talk at once, at step 0 with the
   same NPC (Coop_TkTruth), and the NPC's next update starts it: its talk
   cylinder is shown the player (Coop_TkPoke), King Bob-omb's nearest player
   is that one. Ours is then some frames behind; the first box's close (the
   talker's record, Coop_TalkWaiting) puts both back on the same frame: its
   wait counts from the record of the truth's frame (Coop_TkBase), so a box
   closed before ours opened still counts. What the talk gives (the cannon,
   Toad's star, the fight, the star after it) comes after a close: the same
   frame on both. NPCs: Bob-omb Buddy 181, KANBAN 183 and TATEFUDA 184
   signs, Toad 185, King Bob-omb 189 (coop_native.cpp sNsOwn). Log 130 F
   actorID death-id.

   ---- the cannon scene (Bob-omb Buddy, state 2) ----
   Its steps 1 and 3 wait on the camera's pan (PanCameraToShutter,
   PanCameraBack), each console's own camera: other lengths, so the next
   message opened on other frames. The talker's console pans and, arrived,
   bumps its closed-box count (Coop_TkBump, the record's pad byte, as a box
   close); every console ends the step when that count moves, the shutter
   opening at the same frame everywhere. Till then the step is parked for
   the update (TK_PARK, put back after: Coop_TkAfter). Log 131 F step (the
   talker's console arrived), 132 F step talker-slot (the step ended).

   ---- the camera ----
   While an NPC updates for the other player's talk here (the Buddy's scene,
   King Bob-omb's talks), whatever it does to our camera is undone after its
   update: where the camera looks and stands, its hold bit (SetFlag_3, 8) and
   the cannon view SetFlag_3 clears. Shakes stay. */
#include "types.h"
#include "coop.h"
#include "daPly_c.h"
#include "dActor_c.h"
#include "dCamera_c.h"
#include "dCc_c.h"
#include "daRedBombhei_c.h"
#include "daKinopio_c.h"
#include "daObjKanban_c.h"
#include "daObjTatefuda_c.h"
#include "daBombking_c.h"
#include "daObjCannonShutter_c.h"
#include "daKpa_c.h"

extern daPly_c *gPlayers[];
extern dCamera_c *gCamera;
extern daPly_c::State St_Talk; /* St_Talk */
extern daPly_c::State St_NoControl; /* St_NoControl */
extern daPly_c *gClosestPlayerCache;             /* ClosestPlayer's answer, this actor */
extern "C++" u8 gInCannonView;              /* this console's cannon view */
dActor_c *Coop_FindObj(int id);             /* (mods/wbt_context.cpp) */
extern "C" {
void Coop_TkBump(void);     /* a closed box more in our record (coop_native.cpp) */
int Coop_TkMsgNow(int slot); /* a slot's closed-box count this frame, from the records */
s32 Coop_DoorFrame(void);    /* sNs.F once the other player runs here, else -1 */
}

#define TK_BUDDY  181 /* RED_BOMBHEI */
#define TK_KANBAN 183
#define TK_SIGN   184 /* TATEFUDA */
#define TK_TOAD   185 /* KINOPIO */
#define TK_KING   189 /* BOMBKING */
#define TK_PARK   0x80 /* a Buddy scene step no case runs (parked till the record moves) */
#define COOP_TK_FRESH 8

static int Coop_TkTalking(const daPly_c *p) { return (u32)p->mState == (u32)&St_Talk; }

/* The truth's name for the one it talks to: death-table id + 1, 0 = none. */
extern "C" u32 Coop_TkId(const daPly_c *p) {
    const dActor_c *a = (const dActor_c *)(const void *)p->mTalkActor;
    if (a == 0 || a->mDeathTableID < 0 || a->mDeathTableID >= 0x3ff || a->actorID == 0xbf)
        return 0;
    return (u32)a->mDeathTableID + 1;
}

/* The NPC can start a talk with q now (idle, or King Bob-omb's own). */
static int Coop_TkReady(dActor_c *a, daPly_c *q) {
    switch (a->actorID) {
    case TK_BUDDY:
        return ((daRedBombhei_c *)a)->mState == 0;
    case TK_KANBAN:
        return ((daObjKanban_c *)a)->mTalkingPlayer == 0;
    case TK_SIGN:
        return ((daObjTatefuda_c *)a)->mState == daObjTatefuda_c::STATE_IDLE;
    case TK_TOAD:
        return ((daKinopio_c *)a)->mState == 0;
    case TK_KING:
        return ((daBombking_c *)a)->mIntroTalked == 0 || ((daBombking_c *)a)->mTalkingPlayer == q;
    }
    return 0;
}

/* by the player's slot (mPlayerNo): */
static s32 sTkFreeFs[4] = {-0x10000, -0x10000, -0x10000, -0x10000}; /* the owner's last truth not in a talk */
static s32 sTkLastFs[4];
static u8 sTkArms[4];              /* 1 + the record count the forced talk's first box waits from */
static dActor_c *sTkArmAs[4];
/* Coop_NsFix, every truth with its speeds (tm, step: Coop_NsTakeV's), before
   its hold: 1 = our run of the other player was put in the owner's talk.
   base: the other's closed-box count in the record of frame tf. */
#define TK_KOOPA 0x117
extern "C" int Coop_TkMeet(daPly_c *c, u32 st);
extern "C" int Coop_TkTruth(daPly_c *q, u32 st, u16 tm, u8 step, s32 tf, u8 base) {
    dActor_c *a;
    Vector3 pos;
    u32 id;
    int sl = q->mPlayerNo & 3;
#define sTkFreeF sTkFreeFs[sl]
#define sTkLastF sTkLastFs[sl]
#define sTkArm sTkArms[sl]
#define sTkArmA sTkArmAs[sl]
    if (tf < sTkLastF)
        sTkFreeF = -0x10000; /* a new session */
    sTkLastF = tf;
    if (st != (u32)&St_Talk) {
        sTkFreeF = tf;
        if (!Coop_TkTalking(q))
            sTkArm = 0;
        return 0;
    }
    /* Bowser's intro talk, met before he came here (a newcomer: the transfer
       brought him after its meeting, Coop_TkMeet found none): ours enters it
       now, still at step 0 (Coop_TkStep then takes his box's step), or the
       copy stays out of it and his talk's end parts (L36 4P) */
    if (!Coop_TkTalking(q) && (step & 15) <= 2 && q->mEatingPlayer == 0) {
        id = ((tm >> 8) & 0x3fu) | (u32)(step >> 4) << 6;
        a = dActor_c::FindWithActorID(TK_KOOPA, 0);
        if (a != 0 && (id == 0 || (int)id - 1 == a->mDeathTableID) && Coop_TkMeet(q, st))
            return 1;
    }
    /* (a talk met mid-way, or its box already up long: not started again here) */
    if (Coop_TkTalking(q) || tf - sTkFreeF > COOP_TK_FRESH || (step & 15) > 2 || q->mEatingPlayer != 0)
        return 0;
    id = ((tm >> 8) & 0x3fu) | (u32)(step >> 4) << 6;
    if (id == 0)
        return 0;
    a = Coop_FindObj((int)id - 1);
    if (a == 0 || !Coop_TkReady(a, q))
        return 0;
    pos = q->mPos;
    if ((u32)q->mState == (u32)&St_NoControl && q->mNoCtrlKind != 0x11)
        q->mIsNoControl = 0; /* (ChangeState leaves it only for a walk or a swim) */
    q->mPreClsnPos = pos;    /* (St_Talk_Init puts the player there) */
    q->mStateStep = 0;
    q->ChangeState(St_Talk);
    if (!Coop_TkTalking(q))
        return 0;
    q->mPos = pos;
    q->mTalkActor = a;       /* as StartTalk */
    q->mStateStep = 0;
    sTkArm = (u8)(1 + (base & 0x3f));
    sTkArmA = a;
    Coop_Log(130, tf, a->actorID, (int)id - 1);
    return 1;
#undef sTkFreeF
#undef sTkLastF
#undef sTkArm
#undef sTkArmA
}
/* ---- Bowser's intro talk (RunIntroTalk) ----
   His first update's StartTalk(b_ 1) takes the player nearest, before the
   meeting: each console's own (the copies are not there yet), so each froze
   its own player and the copies spawned out of the talk (St_Talk is no free
   state: Coop_NsSpawn). At the meeting a copy whose owner's truth is in that
   talk, still at step 0, enters it too: every player frozen on every
   console, as alone. His message then goes to his target (ClosestPlayer, the
   same everywhere), its box on the target's console, its close the same frame
   everywhere (Coop_TalkWaiting); the others, still at step 0, are let go once
   his talk is over (mTalkStep 3: Coop_TkKoopaFree, each frame's start, the
   same frame on every console). His defeat talk starts again from mTalkStep
   0 with his target alone. */
extern "C" int Coop_TkMeet(daPly_c *c, u32 st) {
    dActor_c *a;
    Vector3 pos;
    /* (no truth speeds before COOP_NS_VF, so no talk id: the level's
       Bowser, in his intro talk. Ours may not be in it: a newcomer whose
       Bowser came after its player's landing; the transfer brings his) */
    if (st != (u32)&St_Talk || Coop_TkTalking(c))
        return 0;
    a = dActor_c::FindWithActorID(TK_KOOPA, 0);
    if (a == 0 || ((daKpa_c *)a)->mTalkStep >= 3)
        return 0;
    pos = c->mPos;
    c->mPreClsnPos = pos; /* (St_Talk_Init puts the player there) */
    c->mStateStep = 0;
    c->ChangeState(St_Talk);
    if (!Coop_TkTalking(c))
        return 0;
    c->mPos = pos;
    c->mTalkActor = a; /* as StartTalk */
    c->mStateStep = 0;
    Coop_Log(134, c->mPlayerNo, a->actorID, a->mDeathTableID); /* log 134 slot actorID death-id */
    return 1;
}
/* A copy met in his talk at step 0 whose owner has his box open (his
   target, a newcomer meeting the others mid-box: here his message went out
   before the transfer brought him): at the box's step too, its close
   counted from the owner's record of the truth's frame (Coop_TkTruth's
   base), so it ends on the frame it ends everywhere. Coop_NsFix, every
   truth with its speeds. */
extern "C" void Coop_TkSetBase(int slot, u8 b);
extern "C" void Coop_TkStep(daPly_c *q, u32 st, u8 step, u8 base) {
    dActor_c *a;
    if (st != (u32)&St_Talk || (step & 15) != 2 || !Coop_TkTalking(q) || q->mStateStep != 0)
        return;
    a = (dActor_c *)(void *)q->mTalkActor;
    if (a == 0 || a->actorID != TK_KOOPA || ((daKpa_c *)a)->mTalkStep != 2)
        return;
    q->mStateArg = 0; /* (RunIntroTalk's ShowMessage: d 0, e 0) */
    q->mStateStep = 2;
    Coop_TkSetBase(q->mPlayerNo, (u8)(base & 0x3f));
    Coop_Log(138, q->mPlayerNo, a->actorID, base & 0x3f); /* log 138 slot actorID base */
}
extern daPly_c::State St_Walk; /* St_Walk: a talk's own end (St_Talk_Main step 6) */
extern "C" u8 gActivePlayerSlot;
extern "C" void Coop_TkKoopaFree(void) {
    int i;
    for (i = 0; i < 4; i++) {
        daPly_c *p = gPlayers[i];
        dActor_c *a;
        u8 slot;
        if (p == 0 || !Coop_TkTalking(p) || p->mStateStep != 0)
            continue;
        a = (dActor_c *)(void *)p->mTalkActor;
        if (a == 0 || a->actorID != TK_KOOPA || ((daKpa_c *)a)->mTalkStep < 3)
            continue;
        slot = gActivePlayerSlot;
        gActivePlayerSlot = p->mPlayerNo;
        p->ChangeState(St_Walk);
        gActivePlayerSlot = slot;
        Coop_Log(137, i, a->actorID, 0); /* log 137 slot actorID */
    }
}

/* Coop_TalkOpened: the count a talker's box waits to move from (now: this
   frame's record), the forced talk's first one counted from its owner's. */
extern "C" u8 Coop_TkBase(daPly_c *p, u8 now) {
    int sl = p->mPlayerNo & 3;
    u8 b = sTkArms[sl];
    if (b == 0 || sl == 0 || p != gPlayers[sl])
        return now;
    sTkArms[sl] = 0;
    return (dActor_c *)(void *)p->mTalkActor == sTkArmAs[sl] ? (u8)(b - 1) : now;
}

/* its talk cylinder met q (dCc_c::Process's talk bit), read by its idle */
static void Coop_TkPoke(dCc_c *c, daPly_c *q) {
    c->hitFlags |= 0x8000000;
    c->otherOwner = q->uniqueID;
}

/* What Coop_TkAfter puts back after the NPC's update. */
static dCamera_c *sTkCam; /* the camera guarded (0: none) */
static s32 sTkLook[3], sTkPos[3]; /* (plain words: a static Vector3 registers a destructor) */
static u32 sTkHold;
static u8 sTkView;
static daRedBombhei_c *sTkPark;
static u8 sTkParkStep;
static void Coop_TkGuard(void) {
    dCamera_c *c = gCamera;
    if (c == 0 || sTkCam != 0)
        return;
    sTkCam = c;
    sTkLook[0] = c->lookAt.x; sTkLook[1] = c->lookAt.y; sTkLook[2] = c->lookAt.z;
    sTkPos[0] = c->pos.x; sTkPos[1] = c->pos.y; sTkPos[2] = c->pos.z;
    sTkHold = c->mFlags & 8;
    sTkView = gInCannonView;
}
/* (Coop_AnsSlow, right after the NPC's update) */
extern "C" void Coop_TkAfter(void) {
    dCamera_c *c = sTkCam;
    if (c != 0) {
        sTkCam = 0;
        c->lookAt.x = sTkLook[0]; c->lookAt.y = sTkLook[1]; c->lookAt.z = sTkLook[2];
        c->pos.x = sTkPos[0]; c->pos.y = sTkPos[1]; c->pos.z = sTkPos[2];
        c->mFlags = (c->mFlags & ~8u) | sTkHold;
        gInCannonView = sTkView;
    }
    if (sTkPark != 0) {
        if (sTkPark->mCutsceneStep == TK_PARK)
            sTkPark->mCutsceneStep = sTkParkStep;
        sTkPark = 0;
    }
}

/* The Buddy's cannon scene (state 2). */
static daRedBombhei_c *sTkCs; /* the scene whose steps the count below times */
static u8 sTkBase, sTkSent;
static int Coop_TkBuddy(daRedBombhei_c *b, daPly_c *q, int start) {
    daPly_c *t = b->mTalkPlayer;
    int local, now, step, r = 0;
    if (start && b->mState == 0) {
        Coop_TkPoke(&b->mdCcAc_c, q);
        return 0;
    }
    if (b->mState != 2 || t == 0 || (t != gPlayers[0] && t != q))
        return 0;
    local = t == gPlayers[0];
    now = Coop_TkMsgNow(local ? 0 : t->mPlayerNo);
    if (!local) {
        Coop_TkGuard(); /* its scene's camera is its talker's console's */
        r = 1;
    }
    step = b->mCutsceneStep;
    if (step == 0) {
        sTkCs = 0;
        if (t->GetTalkState() == 2) { /* the update starts the scene now (the box closed: same frame on both) */
            sTkCs = b;
            sTkBase = (u8)now;
            sTkSent = 0;
        }
        return r;
    }
    if (!((step == 1 && b->mShutterID != 0) || step == 3))
        return r;
    if (sTkCs != b) { /* (met mid-scene) */
        sTkCs = b;
        sTkBase = (u8)now;
        sTkSent = 0;
    }
    if (local && !sTkSent) {
        int done;
        if (step == 1)
            done = dActor_c::FindWithID(b->mShutterID) != 0 && b->PanCameraToShutter();
        else
            done = b->PanCameraBack();
        if (done) { /* arrived here: the step ends on every console when the record says so */
            Coop_TkBump();
            sTkSent = 1;
            Coop_Log(131, Coop_DoorFrame(), step, 0);
        }
    }
    /* (its talk over: no count will come, e.g. a scene its console did not
       run: the step ends at once instead of waiting for good) */
    if (now != sTkBase || t->GetTalkState() == -1) {
        sTkBase = (u8)now;
        sTkSent = 0;
        if (step == 1) { /* step 1's end, as its update does it */
            daObjCannonShutter_c *sh = (daObjCannonShutter_c *)dActor_c::FindWithID(b->mShutterID);
            if (sh == 0)
                return r;
            sh->StartOpening();
        }
        b->mCutsceneStep = (u8)(step + 1);
        Coop_Log(132, Coop_DoorFrame(), step, local ? 0 : t->mPlayerNo);
        return r;
    }
    sTkPark = b;
    sTkParkStep = (u8)step;
    b->mCutsceneStep = TK_PARK;
    return 1;
}

/* Coop_NsOwnRun, before the update of an actor of ours (in a session):
   1 = Coop_TkAfter after it. */
extern "C" int Coop_TkNpc(dActor_c *a) {
    daPly_c *q = 0;
    int talk, start, sl;
    for (sl = 1; sl < 4 && q == 0; sl++) { /* the other player in this NPC's talk (else the first one here) */
        daPly_c *c = gPlayers[sl];
        if (c != 0 && ((dActor_c *)(void *)c->mTalkActor == a ||
                       (a->actorID == TK_BUDDY && ((daRedBombhei_c *)a)->mTalkPlayer == c) ||
                       (a->actorID == TK_KING && ((daBombking_c *)a)->mTalkingPlayer == c)))
            q = c;
    }
    for (sl = 1; sl < 4 && q == 0; sl++)
        q = gPlayers[sl];
    if (q == 0)
        return 0;
    talk = Coop_TkTalking(q) && (dActor_c *)(void *)q->mTalkActor == a;
    start = talk && q->mStateStep == 0; /* in its talk, the NPC not yet (Coop_TkTruth) */
    switch (a->actorID) {
    case TK_BUDDY:
        return Coop_TkBuddy((daRedBombhei_c *)a, q, start);
    case TK_KANBAN:
        if (start && ((daObjKanban_c *)a)->mTalkingPlayer == 0)
            Coop_TkPoke(&((daObjKanban_c *)a)->mdCcAcPos_c, q);
        return 0;
    case TK_SIGN:
        if (start && ((daObjTatefuda_c *)a)->mState == daObjTatefuda_c::STATE_IDLE)
            Coop_TkPoke(&((daObjTatefuda_c *)a)->mdCcAc_c, q);
        return 0;
    case TK_TOAD:
        if (start && ((daKinopio_c *)a)->mState == 0)
            Coop_TkPoke(&((daKinopio_c *)a)->mCollider, q);
        return 0;
    case TK_KING: {
        daBombking_c *k = (daBombking_c *)a;
        if (start && k->mIntroTalked == 0)
            gClosestPlayerCache = q; /* its nearest player: the one its owner's console found */
        if (k->mTalkingPlayer != q)
            return 0;
        Coop_TkGuard(); /* its talks hold the camera on their talker's console only */
        return 1;
    }
    }
    return 0;
}

/* ---- a box opened on the wrong player (daPly_c::ShowMessage's body) ----
   An actor that froze a player in its talk (StartTalk: St_Talk step 0, or 3
   held between two boxes) opens its box on a player of its own choice: the
   key Boo of the Luigi boss level (daTrs_c) froze the player nearest when its
   intro began (mTalkPlayer) and speaks to the player nearest when its box
   opens (mClosestPlayer); with another player come nearer meanwhile, that one
   got the box, the talker stayed frozen and the Boo waited for its talk's end
   for good (issue #23; its re-talks and its defeat talk alike). Alone, both
   are the same player. Here the box goes to the frozen talker (of two, the
   lowest aid: the same choice on every console), unless the one asked is in
   that talk itself (Bowser's intro: every player frozen, his target too).
   The key Boo's Yoshi messages are empty in every bank: Mario's instead. */
static int Coop_TkSlotAid(int s) { return s == 0 ? Coop_GetLocalAid() : Coop_PuppetToAid(s); }
extern "C" int Coop_ShowMessage(daPly_c *p, fBase_c *a, unsigned int msg, const Vector3 *v,
                                unsigned char d, unsigned char e) {
#if COOP_FIX_TALKER
    if (Coop_IsActive() && !(Coop_TkTalking(p) && p->mTalkActor == a)) {
        daPly_c *t = 0;
        int i, ta = 99;
        for (i = 0; i < 4; i++) {
            daPly_c *q = gPlayers[i];
            int qa;
            if (q == 0 || q == p || !Coop_TkTalking(q) || q->mTalkActor != a ||
                (q->mStateStep != 0 && q->mStateStep != 3))
                continue;
            qa = Coop_TkSlotAid(i);
            if (qa < ta)
                t = q, ta = qa;
        }
        if (t != 0) {
            Coop_Log(274, t->mPlayerNo, ((dActor_c *)a)->actorID, (int)msg); /* log 274 slot actorID msg */
            p = t;
        }
    }
#endif
#if COOP_FIX_YOSHIMSG
    if (((dActor_c *)a)->actorID == 0xd2 && (msg == 222 || msg == 226))
        msg -= 3; /* (sKeyBooIntroMessages[3], sKeyBooTalkMessages[3]: Mario's at [0]) */
#endif
    if (p->ShowMessage2(*a, msg, v, d, e)) {
        p->mStateWork = 1;
        return 1;
    }
    return 0;
}
