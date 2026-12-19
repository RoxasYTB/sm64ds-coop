/* sm64ds-coop: star gates under native sync, and the star count a door asks
   of the other player. A mods/extra file: no retail slot. The plain, star,
   key and character doors (daDoor_c) are in coop_native.cpp (Coop_DoorStep).

   ---- Star gates (daStarGate_c, STAR_GATE 354, ov100) ----
   The retail gate serves this console's player only
   (CalculateRelativePlayerPos), so the other player's walk through it on its
   console (TryEnterStarDoor: no control kind 0xa) left it shut here, the
   player a puppet walking through it. As for the doors, a waiting gate now
   takes whichever player is in front of it first, by aid, on every console
   alike. For the other player its unlock (St_Unlocking: TryTalkToDoor(1),
   the star, its "unlocked" message, a talk whose box is its console's) and
   its opening run here, less this console's view: the camera hold bit
   (SetFlag_3), the camera behind our player, ChangeArea and the music fade
   the end waits for (its console's: the end does not wait here). The
   decision is its console's: its star count (Coop_DoorStars, from its
   truths), its character for "is Mario" (retail: its save's), the save bit
   (both saves alike: mods/extra/coop_flags.cpp). Its messages ("N stars",
   "only Mario") stay its console's. pad_115[0] is 1 while the gate opens
   for gPlayers[1] (actors are zeroed at birth), 2 while it unlocks for it
   (bits 4-5: the slot - 1, the 4-player mode's 2 and 3);
   pad_115[1] which of its two rooms were showing before. Returns 1 to run
   the retail Behavior (this console's player), 2 when the gate was run here.
   Log 73: F, 11 opened / 12 done / 13 dropped / 14 unlock, the area. */
#include "types.h"
#include "coop.h"
#include "daPly_c.h"
#include "daStarGate_c.h"
#include "daDoor_c.h"
#include "dCamera_c.h"
#include "SaveBlock.h"
#include "math/Approach.h"

extern daPly_c *gPlayers[];
extern dCamera_c *gCamera;
extern daStarGateInfo sStarGateInfos[];
extern "C++" unsigned char NumStars(void);
extern "C++" u8 IsAreaShowing(int areaId);
extern "C++" void HideArea(int idx);
extern "C++" s8 gCurrentAreaId;
extern "C++" Vector3 gZeroVector3;
extern "C++" void PlayBank3SoundAtPosition(unsigned int a, const Vector3 *b);
extern "C" {
void Vec3_Sub(Vector3 *, const Vector3 *, const Vector3 *);
void Vec3_RotateYAndTranslate(Vector3 *, const Vector3 *, short, const Vector3 *);
unsigned char DecIfAbove0_Byte(unsigned char *);
extern u8 gLevelClearScreenActive, gVsExitScreenActive;
s32 Coop_DoorFrame(void); /* sNs.F once the other player runs here, else -1 (coop_native.cpp) */
int Coop_DoorStars(int slot); /* the other player's star count (coop_native.cpp) */
int Coop_DoorHeld(int slot);  /* the other player held: its state is not its owner's (coop_native.cpp) */
int Coop_NsHasSlot(int slot); /* that slot's player is in the session (coop_native.cpp) */
}

/* Our star count for the truths' spare byte (Coop_NsPublish), counted again
   every 32 frames */
static u8 sStarsOut;
static s32 sStarsAt = -0x10000;
extern "C" u8 Coop_StarsOut(s32 F) {
    if (F - sStarsAt >= 32 || F < sStarsAt) {
        sStarsOut = NumStars();
        sStarsAt = F;
    }
    return sStarsOut;
}

/* CalculateRelativePlayerPos for any player */
static void Coop_GateRel(daStarGate_c *g, daPly_c *p) {
    Vector3 v;
    Vec3_Sub(&v, &p->mPos, &g->mPos);
    Vec3_RotateYAndTranslate(&g->mScale, &gZeroVector3, (short)-g->mAngle.y, &v);
}
static u8 Coop_GateShown(daStarGate_c *g) {
    return (u8)((IsAreaShowing((s8)g->mAngle.x) ? 1 : 0) | (IsAreaShowing((s8)g->mAngle.z) ? 2 : 0));
}
/* The rooms the other player's opening showed and this console did not: hidden again */
static void Coop_GateRooms(daStarGate_c *g) {
    s8 ax = (s8)g->mAngle.x, az = (s8)g->mAngle.z;
    if (!(g->pad_115[1] & 1) && ax != gCurrentAreaId)
        HideArea(ax);
    if (!(g->pad_115[1] & 2) && az != gCurrentAreaId)
        HideArea(az);
}
/* TryOpenDoor for the other player, without its camera hold bit nor the
   touch-screen delay here */
static int Coop_GateOpen(daStarGate_c *g, daPly_c *pl, s32 F) {
    u32 cam = gCamera->mFlags;
    if (pl->TryEnterStarDoor(g->mPos, (s16)(g->mScale.z < 0 ? g->mAngle.y : g->mAngle.y + 0x8000)) == 0)
        return 0;
    g->ChangeState(&daStarGate_c::ST_OPEN_CLOSE, pl);
    gCamera->mFlags = cam;
    g->pad_115[0] = (u8)(1 | ((pl->mPlayerNo - 1) & 3) << 4);
    Coop_Log(73, F, 11, pl->mAreaId);
    return 1;
}
/* St_OpenClose_Main for the other player: what its console runs, less this
   console's view */
static void Coop_GateSwing(daStarGate_c *g, daPly_c *pl, s32 F) {
    Vector3 v;
#if COOP_FIX_DOORMSG
    daDoor_c::FadeOutKuppaMsgBgm(); /* (our player's message music, when the gate left it for this: music only) */
#endif
    if (ApproachLinear(g->mHorzSpeed, g->mTerminalVelocity, 0x8000) != 0) {
        if (g->mTerminalVelocity != 0) {
            if (g->mCloseDoorTimer == 0) {
                g->mCloseDoorTimer = 28;
            } else if (DecIfAbove0_Byte(&g->mCloseDoorTimer) == 0) {
                g->mTerminalVelocity = 0;
                PlayBank3SoundAtPosition(0x4f, &g->mCamSpacePos);
            } /* (at 8 not GoBehindPlayer: the camera follows our player) */
        } else {
            g->ChangeState(&daStarGate_c::ST_WAIT, pl);
            g->pad_115[0] = 0;
            pl->mAreaId = (s8)(g->mScale.z < 0 ? g->mAngle.x : g->mAngle.z);
            Coop_GateRooms(g); /* not ChangeArea: ours */
            Coop_Log(73, F, 12, pl->mAreaId);
        }
    }
    v.x = g->mHorzSpeed; /* (sStarGateLocalSpeed: y and z stay 0) */
    v.y = 0;
    v.z = 0;
    Vec3_RotateYAndTranslate(&g->mSpeed, &gZeroVector3, g->mAngle.y, &v);
}
extern "C" int Coop_GateStep(dActor_c *a) {
    daStarGate_c *g = (daStarGate_c *)a;
    const daStarGateInfo *e;
    daPly_c *pl = 0, *q = gPlayers[1 + ((g->pad_115[0] >> 4) & 3)];
    s32 F = Coop_DoorFrame();
    int aid, slot = 0, special, enough, mario, busy;
    if (((gLevelClearScreenActive | gVsExitScreenActive) & 0xff) != 0)
        return 1; /* BeforeBehavior's own gate stops it */
    if (g->pad_115[0] != 0) {
        if (q != 0 && F >= 0) {
            Coop_GateRel(g, q);
            if ((g->pad_115[0] & 15) == 1 && g->mState == &daStarGate_c::ST_OPEN_CLOSE) {
                Coop_GateSwing(g, q, F);
                return 2;
            }
            if ((g->pad_115[0] & 15) == 2 && g->mState == &daStarGate_c::ST_UNLOCKING) {
                if (!q->IsOpeningDoorWithStar()) { /* St_Unlocking_Main */
                    gSaveBlock.file.flags1 |= 0x8000u << sStarGateInfos[g->param1].saveFlag;
                    Coop_GateOpen(g, q, F);
                }
                return 2;
            }
        }
        g->pad_115[0] = 0;
    }
    if (F < 0)
        return 1; /* alone: the retail gate */
    /* busy with our player: the retail gate. Its message to our player
       (ST_TALKING_TO_PLAYER, then ST_STAY_CLOSED till the message's music
       fades) is this console's alone: elsewhere the gate waits, and serves
       whoever comes (COOP_FIX_DOORMSG), so here too. Nothing for the other
       one: the retail state for ours goes on (1). */
    busy = g->mState != &daStarGate_c::ST_WAIT;
    if (busy && !(COOP_FIX_DOORMSG && (g->mState == &daStarGate_c::ST_TALKING_TO_PLAYER ||
                                       g->mState == &daStarGate_c::ST_STAY_CLOSED)))
        return 1;
    for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
        int me = Coop_GetLocalAid();
        slot = aid == me ? 0 : aid < me ? aid + 1 : aid;
        pl = gPlayers[slot];
        if (pl == 0 || !Coop_NsHasSlot(slot))
            continue;
        Coop_GateRel(g, pl);
        if (g->IsInFrontOfPlayer(pl))
            break;
    }
    if (aid == COOP_MAX_PLAYERS || slot == 0)
        return 1; /* nobody, or ours first: the retail gate (CalculateRelativePlayerPos again) */
    if (Coop_DoorHeld(slot))
        return busy ? 1 : 2; /* its state here is not its owner's: no decision from it */
    /* St_Wait_Main for the other player, from its console's view */
    e = &sStarGateInfos[g->param1];
    special = e->numStars == 0x50;
    enough = Coop_DoorStars(slot) >= e->numStars;
    mario = pl->mCharacter == 0;
    g->pad_115[1] = Coop_GateShown(g);
    if (!(gSaveBlock.file.flags1 & (0x8000u << e->saveFlag)) &&
        (!special || (g->mScale.z > 0 && (!enough || !mario)))) {
        if (!(mario && !special && enough))
            return busy ? 1 : 2; /* its message: its console's */
        if (pl->TryTalkToDoor(1) != 0) {
            g->ChangeState(&daStarGate_c::ST_UNLOCKING, pl); /* (OpenBigDoor) */
            g->pad_115[0] = (u8)(2 | (slot - 1) << 4);
            Coop_Log(73, F, 14, pl->mAreaId);
            return 2;
        }
    }
    if (!Coop_GateOpen(g, pl, F) && busy)
        return 1;
    return 2;
}
/* The session ends: a gate opening for the other player (a puppet from now
   on) closes, so the retail one does not finish it for ours */
extern "C" void Coop_GatesDropSlot(s32 F, int slot);
extern "C" void Coop_GatesDrop(s32 F) {
    Coop_GatesDropSlot(F, 0);
}
/* (slot 0: every other player's) */
extern "C" void Coop_GatesDropSlot(s32 F, int slot) {
    dActor_c *a = 0;
    while ((a = dActor_c::FindWithActorID(354, a)) != 0) {
        daStarGate_c *g = (daStarGate_c *)a;
        if (g->pad_115[0] == 0 || (slot != 0 && 1 + ((g->pad_115[0] >> 4) & 3) != slot))
            continue;
        g->pad_115[0] = 0;
        if (g->mState == &daStarGate_c::ST_OPEN_CLOSE || g->mState == &daStarGate_c::ST_UNLOCKING) {
            g->ChangeState(&daStarGate_c::ST_WAIT, gPlayers[0]);
            g->mHorzSpeed = 0;
            g->mTerminalVelocity = 0;
            g->mCloseDoorTimer = 0;
            g->mSpeed.x = g->mSpeed.y = g->mSpeed.z = 0;
            Coop_GateRooms(g);
        }
        Coop_Log(73, F, 13, 0);
    }
}
