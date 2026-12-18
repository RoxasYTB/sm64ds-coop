/* sm64ds-coop: the other player's head and pose on this console. A mods/extra
   file (no retail slot).
   Bone 15 (face_1, the head) and bone 8 (spin, the spine) are the animation's
   pose plus mHeadRot / mSpineRot as mHeadRotMode says (UpdateBoneRotations,
   in Behavior). The state that runs writes them: the walk's lean
   (TiltBodyWalking), the butt slide's, the shell's, the talk's look at its
   partner, Lakitu's, Yoshi's tongue aim, and St_CameraZoom's look at the
   camera (LookAtCamera). All of it follows from both consoles' inputs but
   the last one's pitch, 0x4000 - gCamera->mAngleX for the local player only:
   that camera is its owner's, its pitch the sum of its owner's stick ny
   since the look began (dCamera_c::CameraZoomState_Main), which our records
   carry.
   The face is a texture pattern (mTexSeqBody[param1], one file per
   animation: SetAnim restarts it, AdvanceAnims steps it). */
#include "types.h"
#include "coop.h"
#include "daPly_c.h"
#include "dExtAnmModel_c.h"
#include "dExtAnm2Model_c.h"
#include "dExtAnmTexPat_c.h"
#include "private/controller_input.h"
#include "private/player_input_record.h"

extern daPly_c *gPlayers[];
extern ControllerInput gControllerInputs[];
extern daPly_c::State St_CameraZoom; /* St_CameraZoom */

/* ---- St_CameraZoom's head pitch, for the other player ----
   The owner's camera turns behind its player first (ny not read), then adds
   FX_MUL(ny, 0x200) a frame, clamped to +-0x1c00, after the players' update.
   Here the look starts at pitch 0 (where that turn eases it) and adds the
   other player's ny from its first frame. */
static s16 sZoomPitchs[4]; /* (per slot: any other player) */
static s16 sZoomNys[4];
static s32 sZoomFs[4] = {-2, -2, -2, -2}; /* the lockstep frame of the last look */
static void Coop_ZoomPitch(daPly_c *p) {
    int sl = p->mPlayerNo & 3;
    s32 f = gPlayerInputRecords[sl].frame;
#define sZoomPitch sZoomPitchs[sl]
#define sZoomNy sZoomNys[sl]
#define sZoomF sZoomFs[sl]
    if (f == sZoomF + 1) {
        s32 a = sZoomPitch + FX_MUL(sZoomNy, 0x200);
        if (a < -0x1c00)
            a = -0x1c00;
        if (a > 0x1c00)
            a = 0x1c00;
        sZoomPitch = (s16)a;
    } else if (f != sZoomF) {
        sZoomPitch = 0; /* a new look */
    }
    sZoomF = f;
    sZoomNy = gControllerInputs[sl].ny;
    p->mHeadRot[2] = (s16)FX_MUL(0x4000 - sZoomPitch, 0xc00); /* LookAtCamera's */
#undef sZoomPitch
#undef sZoomNy
#undef sZoomF
}
/* St_CameraZoom_Main's TryEnterEndingFromZoom() (the castle's look at the sun):
   it still reads the retail pitch (the other player never warps us), then
   the other player's head gets its owner's. */
extern "C" void Coop_ZoomLook(daPly_c *p) {
    p->TryEnterEndingFromZoom();
    if (Coop_NativeRunning() && p != gPlayers[0] && (p->mPlayerNo & 3) != 0)
        Coop_ZoomPitch(p);
}

/* frame (20.12) `lag` frames on, when the animation is that long; else as is */
static fx32 Coop_FrameOn(dExtFrameCtrl_c *c, u32 afr, s32 lag) {
    u32 fr = afr << 8;
    if (lag > 0 && lag < 16) {
        u32 on = fr + (u32)lag * 0x1000;
        if ((on >> 12) < c->GetFrameCount())
            fr = on;
    }
    return (fx32)fr;
}
/* The animation taken from the truth: its body and face at the owner's
   frame now (frame f's plus `lag` frames). */
static void Coop_AnimAt(daPly_c *p, u16 anim, u16 afr, s32 lag, int flags) {
    dExtAnm2Model_c *body;
    dExtAnmTexPat_c *face = &p->mModels.mTexSeqBody[p->param1 & 3];
    p->SetAnim(anim, flags, 0x1000, 0);
    body = p->mModels.mBodyModels[p->GetBodyModelID(p->param1 & 0xff, 0)];
    if (body)
        body->currFrame = Coop_FrameOn(body, afr, lag);
    face->currFrame = Coop_FrameOn(face, 0, lag);
}

/* ---- The wait's idles (St_Wait_Main), met at another step ----
   Its 900 frames to the look around (0xd), then 1800 to the sleep, run from
   the wait's start: after a meeting mid-wait ours started later. Each
   animation the truth shows is the step St_Wait_Main sets with it; ours
   takes the step, so it plays the owner's sequence instead of putting its
   own animation back every frame. Returns SetAnim's flags. */
static int Coop_WaitStep(daPly_c *q, u16 anim, s32 lag) {
    u8 s = q->mStateStep;
    switch (anim) {
    case 0x47: /* the owner still stands: ours waits for its look around */
        q->mStateStep = 0;
        if (q->mStateTimer < 900)
            q->mStateTimer = 900;
        return 0;
    case 0xd:
        q->mStateStep = 1;
        q->mStateTimer = (u16)(1800 - lag);
        return 0x40000000;
    case 0xc:
        q->mStateStep = 2;
        if (s != 1 && s != 2)
            q->mStateTimer = 900; /* (its own sleep not before the owner's) */
        return 0;
    case 0xa:
        q->mStateStep = 3;
        q->mSleepStage = 1;
        return 0x40000000;
    case 9:
        q->mStateStep = 4;
        q->mSleepStage = 2;
        q->mStateArg = 1;
        q->mSleepBubbleScale.x = q->mSleepBubbleScale.y = q->mSleepBubbleScale.z = 0;
        return 0;
    case 8:
    case 0xb:
    case 0x97:
        q->mStateStep = 9;
        q->mSleepStage = 0;
        return 0x40000000;
    case 0x95:
        q->mStateStep = 5;
        return 0x40000000;
    case 0x96:
        q->mStateStep = 6;
        return 0;
    case 0xe:
        q->mStateStep = 7;
        return 0x40000000;
    case 0xf:
        q->mStateStep = 8;
        return 0;
    }
    return 0;
}

/* Coop_NsFix: the owner plays `anim` (the truth for frame f, state st) where
   our run of it still played its own at f. `lag`: frames since f. */
void Coop_AnimAdopt(daPly_c *q, u32 st, u16 anim, u16 afr, s32 lag) {
    int flags = 0;
    if (st == (u32)&daPly_c::ST_WAIT && q->mState == &daPly_c::ST_WAIT)
        flags = Coop_WaitStep(q, anim, lag);
    Coop_AnimAt(q, anim, afr, lag, flags);
}

/* Coop_PuppetBehavior, held (no logic of its own): the owner's animation at
   its frame now, the face stepped as AdvanceAnims does, and the bones as
   that animation has them. What ours had added to the head and spine is
   its own state's (a walk's lean, frozen), not the owner's: dropped. The
   owner's look at its camera is the one added back. */
void Coop_HeadHeld(daPly_c *p, u32 st, u16 aid, u16 afr, s32 lag) {
    dExtAnm2Model_c *body;
    if ((u32)(aid << 2) != p->mCharFileBase && aid < 0x100)
        Coop_AnimAt(p, aid, afr, lag, 0);
    else
        p->AdvanceAnims(); /* (the body's frame is put back below) */
    body = p->mModels.mBodyModels[p->GetBodyModelID(p->param1 & 0xff, 0)];
    if (body)
        body->currFrame = Coop_FrameOn(body, afr, lag);
    p->ResetHeadAndSpineRot();
    if (st == (u32)&St_CameraZoom) {
        p->LookAtCamera();
        Coop_ZoomPitch(p);
    }
}
