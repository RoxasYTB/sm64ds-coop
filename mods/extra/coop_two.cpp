/* sm64ds-coop: the other player on this console (play build). A mods/extra
   file: no retail slot. Under a session both consoles run both players'
   logic bit for bit; what is here only changes what this console draws or
   shows (its own camera, screen brightness, touch-screen arrows). Called
   from mods/d_a_ply_methods.cpp through call-target swaps. */
#include "types.h"
#include "coop.h"
#include "daPly_c.h"
#include "dExtAnmModel_c.h"
#include "dExtAnm2Model_c.h"
#include "BMD_File.h"
#include "BCA_File.h"
#include "dCamera_c.h"
#include "dClipper.h"
#include "nitro/gx/g2.h"
#include "Sound.h"
#if COOP_PERF
extern "C" u16 OS_GetTickLo(void);
#endif

extern daPly_c *gPlayers[];
extern dCamera_c *gCamera;
extern unsigned char gShowTouchScreenArrows;
extern signed char gCurrentSublevel;
extern "C++" s8 gCurrentAreaId;
extern "C++" Matrix4x3 gViewMtx;
extern "C++" dClipper gClipper;
extern "C++" u8 gInCannonView; /* this console's cannon view */
extern "C" {
void MTX_MultVec43(const Vector3 *v, const Matrix4x3 *m, Vector3 *out);
void MTX_Concat43(const Matrix4x3 *a, const Matrix4x3 *b, Matrix4x3 *out);
void MTX_Identity43_(Matrix4x3 *m);
void Matrix4x3_FromScaleRotationTranslation(Matrix4x3 *out, int sa, int sb, int sc, u16 ax, u16 ay, u16 az, int tx, int ty, int tz);
}
/* ModelComponents.cpp's (C++ names): the BCA sampler of one bone and the
   unscaled bone matrix */
struct Ctx;
struct Src;
struct Dst;
void BCA_SampleBone(Ctx *a, Src *b, int c, Dst *elem);
void Matrix4x3_FromRotationTranslation(Matrix4x3 *out, int ax, int ay, int az, int tx, int ty, int tz);

/* coop_native.cpp's CamBits: this console's view of an actor (drawing only),
   written by Coop_NsCull before the actor's update. For the other player
   (profile 0x02, so Coop_NsCull's ClipSphere branch): 0 in view, 2 far, 3 off
   screen (BeforeRender skips it: 0x08 with the profile's 0x02), 7 not drawn. */
static inline u8 &Coop_CamB(daPly_c *p) { return ((u8 *)p)[0xc5]; }

/* ---- The other player's limbs when this console does not draw it ----
   One rig for all five body models (arc0 mario/luigi/wario/yoshi_model.bmd,
   checked in the files; Coop_LimbRig checks it at run time too): 0 root,
   1 skl_root, 2-4 left leg, 5-7 right leg (parent 1), 8 spin (parent 1),
   9-11 left arm, 12-14 right arm, 15 face_1 (parent 8).
   What reads the body's bones (grep of src/ and mods/): the samples of 1
   (root motion), 8 and 15 (UpdateBoneRotations); the matrices of 14 (the
   held object: UpdateBoneMatrices, dActor_c::UpdateCarry, the sign), 15
   (head, Yoshi's head and tongue, the water test, dizzy stars), 8 (wings,
   Jumbo Star particles) and 11 (the wing flight's trail particle); the
   mirror Luigi copies them all, from gPlayers[gLocalPlayerId] (our own).
   Everything else is daPly_c::Render, which draws with these matrices as
   Behavior left them (dExtSimpleModel_c::Render: no update). So the legs,
   and the left arm unless it has wings, only feed this console's drawing.
   Every bone is sampled afresh each frame (BCA_SampleBone rewrites the pose
   and `scaled`), so the next drawn frame, whose Behavior runs it all again
   (its CamBits is written before its update), is whole. */
#define COOP_LIMB_LEGS 0x00fcu /* 2-7 */
#define COOP_LIMB_ARM 0x0e00u  /* 9-11 */
struct CoopBn { s16 idx, f2, f4, f6, parent, child, sibling, fe; }; /* BMD_Bone's head (ModelComponents.cpp's Node) */
static u32 sLimb;               /* the bones the walk in progress leaves out */
static ModelComponents *sLimbMc; /* the model the sampling pass chose them for */
#if COOP_PERF
extern "C" {
u32 gCoopLimbT[2]; /* ticks of the other player's two bone passes: whole, limbs left out */
u16 gCoopLimbN[2]; /* frames of each */
}
static u16 sLimbT0;
static u8 sLimbOn; /* this pass is the other player's body */
#endif
/* every bone of a left-out subtree is left out (no kept bone below one);
   the files that passed kept (sRigOk: a body's bones do not change in a
   stage; emptied at each, Coop_LimbRigReset) */
static const BMD_File *sRigOk[4];
extern "C" void Coop_LimbRigReset(void) { sRigOk[0] = sRigOk[1] = sRigOk[2] = sRigOk[3] = 0; }
static int Coop_LimbRig(const ModelComponents *mc) {
    const BMD_File *f = mc->modelFile;
    const u8 *p;
    u32 i, all = COOP_LIMB_LEGS | COOP_LIMB_ARM;
    if (f == 0 || f->numBones != 16)
        return 0;
    if (f == sRigOk[0] || f == sRigOk[1] || f == sRigOk[2] || f == sRigOk[3])
        return 1;
    p = (const u8 *)f->bones;
    for (i = 0; i < 16; i++, p += sizeof(BMD_Bone)) {
        const CoopBn *n = (const CoopBn *)p;
        u32 par = i + n->parent;
        if (n->idx != (s16)i || par > i)
            return 0;
        if ((all >> par & 1) && !(all >> i & 1))
            return 0;
    }
    sRigOk[3] = sRigOk[2];
    sRigOk[2] = sRigOk[1];
    sRigOk[1] = sRigOk[0];
    sRigOk[0] = f;
    return 1;
}
/* Mirror rooms (Player_RenderMirrorReflection): daPly_c::Render also draws the
   reflection, x mirrored. Its body off screen, its reflection may not be:
   drawn then (CamBits 0), as on its own console. */
static int Coop_MirrorSees(daPly_c *q) {
    Vector3 sp, vp;
    s32 x, thresh;
    if (gCurrentSublevel == 0x2f)
        x = -q->mPos.x;
    else if (gCurrentSublevel == 5 && gCurrentAreaId == 3)
        x = 2 * 0x1086000 - q->mPos.x;
    else
        return 0;
    sp.x = x >> 3;
    sp.y = (q->mPos.y + q->mClipOffsetY) >> 3;
    sp.z = q->mPos.z >> 3;
    MTX_MultVec43(&sp, &gViewMtx, &vp);
    thresh = q->mClipDistance; /* as Coop_NsCull */
    if (gInCannonView)
        thresh <<= 1;
    return gClipper.ClipSphere(vp, q->mClipRadius, 0) <= thresh;
}
/* ---- COOP_OPT_PUPPET: the other player drawn far from the camera ----
   The limbs above feed only daPly_c::Render. Drawn beyond COOP_PUP_LOD
   units of this console's camera (a figure of a few pixels), they are
   sampled every other update of that player and keep the pose of the one
   before in between, the kept bones (root motion, spine, right arm and the
   held object, head) still every frame. Nothing the logic reads changes,
   so the consoles may each choose for their own camera. */
#if COOP_OPT_PUPPET
#if COOP_LOG
extern "C" u32 gCoopPerfAB; /* (lab, cmd 5: 0x100000 = this one off; coop_memo.cpp) */
#define COOP_PUP_ON (!(gCoopPerfAB & 0x100000u))
#else
#define COOP_PUP_ON 1
#endif
static u8 sPupWhole[4]; /* each slot's last update sampled every bone (a left-out one follows only those) */
static int Coop_PupFar(daPly_c *q) {
    Vector3 sp, vp;
    if (!COOP_PUP_ON || gInCannonView) /* (the cannon's view: its own camera) */
        return 0;
    sp.x = q->mPos.x >> 3;
    sp.y = (q->mPos.y + 0x60000) >> 3;
    sp.z = q->mPos.z >> 3;
    MTX_MultVec43(&sp, &gViewMtx, &vp); /* (as Coop_OtherCam: view space, 1/8 units, looking down -z) */
    return -vp.z > ((s32)COOP_PUP_LOD << 9);
}
#endif
/* 0: whole; else the bones to leave out. 1 in bit 31: the other player's
   body (perf timers). */
static u32 Coop_LimbMask(ModelComponents *mc) {
    daPly_c *q = 0;
    int s;
    u8 v;
    if (!Coop_NativeRunning())
        return 0;
    for (s = 1; s < 4 && q == 0; s++) { /* (the other player whose body this is) */
        daPly_c *c = gPlayers[s];
        if (c != 0 && mc == &c->mModels.mBodyModels[c->GetBodyModelID(c->param1 & 0xff, 0)]->data)
            q = c;
    }
    if (q == 0)
        return 0;
    v = Coop_CamB(q); /* 3 off screen, 7 far (not drawn either: Coop_OtherFar) */
#if COOP_OPT_PUPPET
    s = (s - 1) & 3; /* (its slot) */
    if (v == 0) {
        /* drawn: every other update when far (after a whole one only, so
           the limbs it shows are at most one update old) */
        if (sPupWhole[s] && Coop_PupFar(q) && Coop_LimbRig(mc) && !Coop_MirrorSees(q)) {
            sPupWhole[s] = 0;
            return 0x80000000u | (q->mHasWings ? COOP_LIMB_LEGS : COOP_LIMB_LEGS | COOP_LIMB_ARM);
        }
        sPupWhole[s] = 1;
        return 0x80000000u;
    }
    sPupWhole[s] = 0; /* (left out below, or whole but not shown: drawn again, whole first) */
#endif
    if ((v != 3 && v != 7) || !Coop_LimbRig(mc))
        return 0x80000000u;
    if (Coop_MirrorSees(q)) {
        if (v == 3)
            Coop_CamB(q) = 0; /* (far: whole bones, still not drawn) */
        return 0x80000000u;
    }
    return 0x80000000u | (q->mHasWings ? COOP_LIMB_LEGS : COOP_LIMB_LEGS | COOP_LIMB_ARM);
}
/* SampleBoneTree (UpdateBones' walk) without the left-out subtrees; an
   override met on one (bone->anim) still goes on to its siblings, as there */
static void Coop_LimbSample(ModelComponents *mc, BMD_Bone *fb, BCA_File *anim, int frame) {
    for (;;) {
        const CoopBn *n = (const CoopBn *)fb;
        int i = n->idx;
        ModelBone *b = &mc->bones[i];
        if (b->anim != 0) {
            anim = b->anim;
            frame = b->animFrame;
        }
        if (!(sLimb >> i & 1)) {
            BCA_SampleBone((Ctx *)anim, (Src *)&anim->boneTracks[i], frame, (Dst *)b);
            b->scaled |= b[n->parent].scaled;
            if (n->child != 0)
                Coop_LimbSample(mc, fb + n->child, anim, frame);
        }
        if (n->sibling == 0)
            return;
        fb += n->sibling;
    }
}
/* ComposeBoneTree (UpdateVertsUsingBones' walk), the same subtrees left out */
static void Coop_LimbCompose(ModelComponents *mc, BMD_Bone *fb) {
    for (;;) {
        const CoopBn *n = (const CoopBn *)fb;
        int i = n->idx;
        if (!(sLimb >> i & 1)) {
            ModelBone *b = &mc->bones[i];
            Matrix4x3 m;
            if (b->scaled == 0)
                Matrix4x3_FromRotationTranslation(&m, b->rotX, b->rotY, b->rotZ, b->transX, b->transY, b->transZ);
            else
                Matrix4x3_FromScaleRotationTranslation(&m, b->scaleX, b->scaleY, b->scaleZ, b->rotX, b->rotY, b->rotZ, b->transX,
                              b->transY, b->transZ);
            MTX_Concat43(&m, &mc->transforms[i + n->parent], &mc->transforms[i]);
            if (n->child != 0)
                Coop_LimbCompose(mc, fb + n->child);
        }
        if (n->sibling == 0)
            return;
        fb += n->sibling;
    }
}
/* daPly_c::UpdateBoneMatrices's comp->UpdateBonesOnly() */
void Coop_PlyAnimBones(dExtAnmModel_c *m) {
    u32 k = Coop_LimbMask(&m->data);
#if COOP_PERF
    sLimbOn = k != 0;
    sLimbT0 = OS_GetTickLo();
#endif
    sLimb = k & 0xffff;
    sLimbMc = &m->data;
    if (sLimb == 0)
        m->UpdateBonesOnly();
    else
        Coop_LimbSample(&m->data, m->data.modelFile->bones, m->file, (u32)(m->currFrame << 4) >> 16);
}
/* ...and its comp->data.UpdateVertsUsingBones(), with the sampling pass's choice */
#pragma section ITCM begin /* (lab LAB_CACHE 4P profile: I-cache misses per byte, fast_mod_build ITCM) */
void Coop_PlyBoneMtx(ModelComponents *mc) {
    u32 skip = mc == sLimbMc ? sLimb : 0;
    sLimbMc = 0;
    sLimb = skip;
    if (skip == 0) {
        mc->UpdateVertsUsingBones();
    } else {
        MTX_Identity43_(mc->transforms);
        Coop_LimbCompose(mc, mc->modelFile->bones);
    }
    sLimb = 0;
#if COOP_PERF
    if (sLimbOn) { /* (root motion between the two passes included) */
        gCoopLimbT[skip != 0] += (u16)(OS_GetTickLo() - sLimbT0);
        gCoopLimbN[skip != 0]++;
    }
    sLimbOn = 0;
#endif
}
#pragma section ITCM end

/* ---- The other player's teleport (St_Teleport_Main) ----
   Each console runs both players' teleports; the screen's white-out, the
   camera's snap and the touch-screen arrows (with their chime) are this
   console's, for its own player only. The arrows are HUD (d_meter's
   RenderBouncingArrows; the sign's talk reads them for its chime only) and
   already differ per console (the sign and the Bob-omb Buddy set them during
   a talk, which is local). */
static int Coop_TpOther(daPly_c *p) {
    return Coop_NativeRunning() && p != gPlayers[0];
}
void Coop_TpSnap(daPly_c *p) {
    if (!Coop_TpOther(p))
        gCamera->SnapToPlayer();
}
void Coop_TpBright(daPly_c *p) {
    if (!Coop_TpOther(p))
        G2_SetBlendBrightness(0x3f, p->mStateWork);
}
void Coop_TpEnd(daPly_c *p) {
    if (!Coop_TpOther(p)) {
        gShowTouchScreenArrows = 1;
        Sound_PlayBank2_2D(0x24);
    }
}
void Coop_TpArrowsOff(daPly_c *p) {
    if (!Coop_TpOther(p))
        gShowTouchScreenArrows = 0;
}

/* ---- Every player's warp request, the same on every console ----
   A teleport (daWarpkun_c) posts its destination with WarpPlayer(player,
   n); the player's CheckWarpRequest takes it (IsPlayerWarping) and
   St_Teleport_Main clears it (ClearPlayerWarp). Retail keeps it in the link
   settings byte of this console's own player only: WarpPlayer and
   ClearPlayerWarp do nothing for another one, and IsPlayerWarping reads the
   other's byte, which the co-op's link never fills. So the other player's
   copy here never teleported: it stood on the pad while its owner was
   already at the other end, put there two truths later (a held state). Its
   position at frame F was then not the same everywhere, nor the logic
   culling's cameras built from it (Coop_ViewFrame): an object near either
   place ran on one console only (Bob-omb Battlefield, its 4
   pads: COOP 20 at each, part 2, a Bob-omb's position). In a session
   (COOP_FIX_TPSYNC) each slot's request is kept here, posted and cleared
   by whatever runs it, local player or copy, at the same frame on every
   console. A write is seen from the next session frame on, whatever order
   the actors run in (the pad posts it, the player reads it: their order in
   the actor list is each console's). Retail's byte is still written for
   our own player. Hooked at run time (Coop_ActorHooks). */
#include "LinkSettings.h"
#include "nitro/mi/memory.h"
#if COOP_FIX_TPSYNC
extern "C" s32 Coop_DoorFrame(void); /* sNs.F in a session, else -1 (coop_native.cpp) */
extern "C" int Coop_NsHasSlot(int slot);
static struct {
    u8 cur, pend;
    s32 pendF;
} sTpW[COOP_MAX_PLAYERS];
static s8 sTpOn; /* a session's requests are kept (0: none since its end) */
/* the slot's request as seen at frame F (-1: not in a session) */
static int Coop_TpSlot(int player, s32 F) {
    if (F < 0) {
        if (sTpOn) {
            MI_CpuClear8(sTpW, sizeof(sTpW));
            sTpOn = 0;
        }
        return -1;
    }
    sTpOn = 1;
    if ((u32)player >= COOP_MAX_PLAYERS || !Coop_NsHasSlot(player))
        return -1;
    if (sTpW[player].pendF < F || sTpW[player].pendF > F + 1) /* (a write before F: seen now) */
        sTpW[player].cur = sTpW[player].pend;
    return player;
}
static void Coop_TpPut(int s, s32 F, u8 v) {
    sTpW[s].pend = v;
    sTpW[s].pendF = F;
}
extern "C" u8 Coop_TpIsWarping(int player) { /* IsPlayerWarping */
    int s = Coop_TpSlot(player, Coop_DoorFrame());
    if (s >= 0)
        return sTpW[s].cur;
    return (GetLinkByte(player, LINK_BYTE_PLAYER) & LINK_PLAYER_WARP_MASK) >> LINK_PLAYER_WARP_SHIFT;
}
extern "C" void Coop_TpWarp(int player, int destination) { /* WarpPlayer */
    s32 F = Coop_DoorFrame();
    int s = Coop_TpSlot(player, F), v;
    if (s >= 0)
        Coop_TpPut(s, F, (u8)(destination & 7));
    if (player != GetLocalPlayerId())
        return;
    v = GetLinkByte(player, LINK_BYTE_PLAYER);
    SetLinkByte(LINK_BYTE_PLAYER, (u8)((v & ~LINK_PLAYER_WARP_MASK) | (destination << LINK_PLAYER_WARP_SHIFT)));
}
extern "C" void Coop_TpClear(int player) { /* ClearPlayerWarp */
    s32 F = Coop_DoorFrame();
    int s = Coop_TpSlot(player, F), v;
    if (s >= 0)
        Coop_TpPut(s, F, 0);
    if (player != GetLocalPlayerId())
        return;
    v = GetLinkByte(player, LINK_BYTE_PLAYER);
    SetLinkByte(LINK_BYTE_PLAYER, (u8)(v & ~LINK_PLAYER_WARP_MASK));
}
/* a session ends or a slot's player leaves: nothing of it is kept */
extern "C" void Coop_TpDrop(int slot) {
    if ((u32)slot < COOP_MAX_PLAYERS) {
        sTpW[slot].cur = sTpW[slot].pend = 0;
        sTpW[slot].pendF = 0;
    }
}
#endif
