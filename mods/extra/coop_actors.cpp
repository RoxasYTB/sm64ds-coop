/* sm64ds-coop: actor CPU, the same results for less work. A mods/extra file:
   no retail slot, the relocatable link places it (tools/fast_mod_build.py).
   Every path here leaves the world bit for bit as the code it stands for
   (lockstep: both consoles must still compute the same); what it leaves out
   is work whose answer is already known. */
#pragma define_section ITCM ".itcm" ".itcm.bss" abs32 RWX
#include "types.h"
#include "coop.h"
#include "common.h"
#include "nitro/fx/fx.h"
#include "nitro/os/cache.h"
#include "math/CalcLib.h"
#include "math/MtxStack.h"
#include "daCoin_c.h"
#include "da1up_c.h"
#include "daBombking_c.h"
#include "daPly_c.h"
#include "dBgCh_Lin.h"
#include "dBgCh_SphCrr.h"
#include "dBgCh_Gnd.h"
#include "dBgW.h"
#include "Sound.h"

extern "C" fx32 Coop_CoinMag(const VecFx32 *camSpace);
extern unsigned char gGameMode;
extern signed char gCurrentSublevel;
extern u32 sActorDeathTable[3][16];        /* d_s_stage_methods.cpp's (a global symbol) */
extern const signed char data_02075264[];  /* GetLevelPart's table */
typedef void (daCoin_c::*CoopCoinFn)();
extern CoopCoinFn data_ov002_0210dc70[9];  /* mods/d_a_coin.cpp's handlers, by mBehaviorType */

#if COOP_PERF
static u32 sAcCoinMain, sAcCoinSlow, sAcCoinRay; /* coins past the ITCM path, slow ones; ProbeFloor rays */
static u32 sAcFarCut, sAcFarSqrt;                /* collider pre-tests: answered without the root, with it */
static u32 sAcShCut1up, sAcShCutKing;            /* shadow probes left out */
static u16 sAcLogFr;
#endif

/* ---- the coin (log 75) ----
   daCoin_c::Behavior is `b Coop_CoinBehavior` (mods/d_a_coin.cpp). Most coins
   are the placed ones idling: StateIdle (behavior 1 or 7), active, no launch
   sound due, not in a mouth, untouched, not blue, not VS, not collected. For
   them every step of Behavior but four is known to do nothing:
     launch sound (bit 1 clear), blue area (not blue), KillIfCollected (bit
     clear: 0), CheckInYoshiMouth (0xe0000 clear: mEatingPlayer = 0, its
     mFlags store a no-op), CheckPlayerHit (otherOwner 0: 0), StateIdle
     (LinkToBlock done or not red, then active: return);
   what is left runs in the same order: the spin, mEatingPlayer, ProbeFloor
   (on view and FLOOR_UNPROBED: its own two tests), the model and the
   collider tail. mFlags is read once: nothing in between writes it.
   mEatingPlayer is stored once: ProbeFloor neither reads nor writes it.
   ITCM takes the yellow coin off view (the most of them), the rest
   Coop_CoinMain. Yellow (mCoinType 0): LinkToBlock returns, no brick, and
   not blue (InitResources, mCoinType's one writer, sets 0 for an actorID
   other than 0x121 / 0x122). */
unsigned int DeathTable_GetBit(int id);
static inline int Coop_CoinIdle(const daCoin_c *c, u32 fl) {
    s32 bt = c->mBehaviorType, id = c->mDeathTableID;
    return (bt == 1 || bt == 7) && (c->mCoinFlags & 3) == 1 && (fl & 0xe0000) == 0 &&
           c->mdCc_c.otherOwner == 0 && c->actorID != 0x122 && (c->mCoinType != 1 || c->mBlockScanned) &&
           gGameMode != 1 && /* DeathTable_GetBit(id) == 0, inline: */
           (id < 0 || (sActorDeathTable[data_02075264[gCurrentSublevel]][id >> 5] & (1u << (id & 0x1f))) == 0);
}
static s32 Coop_CoinMain(daCoin_c *c);
static s32 Coop_CoinOff(daCoin_c *c);
#pragma section ITCM begin /* hot: every coin, every frame (fast_mod_build ITCM) */
extern "C" s32 Coop_CoinBehavior(daCoin_c *c) {
    u32 fl = c->mFlags;
    s32 bt = c->mBehaviorType;
    if ((fl & 8) == 0 || (fl & 0xe0000) != 0 || (bt != 1 && bt != 7) || (c->mCoinFlags & 3) != 1 ||
        c->mdCc_c.otherOwner != 0 || c->mCoinType != 0 || gGameMode == 1 ||
        DeathTable_GetBit(c->mDeathTableID) != 0)
        return Coop_CoinMain(c);
    c->mAngle.y += 0xc00;
    c->mEatingPlayer = 0;
    return Coop_CoinOff(c);
}
#pragma section ITCM end
static s32 Coop_CoinOff(daCoin_c *c) { /* off view: ProbeFloor returned, the collider near a player */
    c->mdCc_c.Clear();
    if (c->mNoClsnTimer == 0 && Coop_CoinMag(&c->mCamSpacePos) < 0x64000 &&
        (c->mCoinType != 1 || c->mInBrickBlock == 0))
        c->mdCc_c.Update();
    return 1;
}
static s32 Coop_CoinSlow(daCoin_c *c);
static s32 Coop_CoinMain(daCoin_c *c) {
    u32 fl = c->mFlags;
#if COOP_PERF
    sAcCoinMain++;
#endif
    if (!Coop_CoinIdle(c, fl))
        return Coop_CoinSlow(c);
    c->mAngle.y += 0xc00;
    c->mEatingPlayer = 0;
    if (fl & 8)
        return Coop_CoinOff(c);
    if ((c->mCoinFlags >> 5) == 7) { /* FLOOR_UNPROBED */
#if COOP_PERF
        sAcCoinRay++;
#endif
        c->ProbeFloor();
    }
    c->UpdateModelMatrix();
    c->mdCc_c.Clear();
    if (c->mNoClsnTimer == 0 && (c->mCoinType != 1 || c->mInBrickBlock == 0))
        c->mdCc_c.Update();
    return 1;
}
/* mods/d_a_coin.cpp's Behavior as it was, word for word */
static s32 Coop_CoinSlow(daCoin_c *c) {
#if COOP_PERF
    sAcCoinSlow++;
#endif
    if ((unsigned int)(c->mCoinFlags << 0x1e) >> 0x1f) {
        c->mCoinFlags &= ~2;
        Sound::PlayBank3(0x30, c->mCamSpacePos);
    }
    if (c->actorID == 0x122) {
        if ((unsigned int)(c->mCoinFlags << 0x1f) >> 0x1f)
            c->mAreaId = -1;
    }
    if (c->KillIfCollected() != 0)
        return 1;
    c->mAngle.y += 0xc00;
    if (c->CheckInYoshiMouth() != 0) {
        c->UpdateModelMatrix();
        c->mdCc_c.Clear();
        return 1;
    }
    c->ProbeFloor();
    c->mEatingPlayer = 0;
    if (c->CheckPlayerHit() != 0)
        return 1;
    (c->*data_ov002_0210dc70[c->mBehaviorType])();
    if (gGameMode != 1 && (c->mFlags & 8) != 0) {
        c->mdCc_c.Clear();
        if (c->mNoClsnTimer == 0 && Coop_CoinMag(&c->mCamSpacePos) < 0x64000) {
            if (c->mCoinType != 1 || c->mInBrickBlock == 0)
                c->mdCc_c.Update();
        }
    } else {
        c->UpdateModelMatrix();
        c->mdCc_c.Clear();
        if (c->mNoClsnTimer == 0) {
            if (c->mCoinType != 1 || c->mInBrickBlock == 0)
                c->mdCc_c.Update();
        }
    }
    return 1;
}

/* ---- the collider scans (log 76) ----
   dBgCh_Lin / dBgCh_SphCrr / dBgCh_Gnd's DetectClsn walk the 23 actor
   colliders and skip one whose owner's sphere is out of reach,
   Vec3_Dist(a, b) > r (a 64-bit square and the hardware root). One axis
   alone farther than r answers it: |d| >= r + 1 gives 4 * sq >= (2r + 2)^2,
   a root of at least 2r + 2, a distance of at least r + 1. Only while every
   axis is under 2^29, where Vec3_Dist's square, shift and s32 result cannot
   wrap; else it is asked. The scans are src's, copied with the test put in. */
static inline int Coop_AcNear(s32 d) { return (u32)d + 0x1fffffffu < 0x3fffffffu; } /* |d| < 2^29 */
static int Coop_AcFar(const Vector3 *a, const Vector3 *b, s32 r) {
    s32 dx = (s32)((u32)a->x - (u32)b->x), dy = (s32)((u32)a->y - (u32)b->y);
    s32 dz = (s32)((u32)a->z - (u32)b->z); /* (Vec3_Dist's own s32 differences) */
    if (Coop_AcNear(dx) && Coop_AcNear(dy) && Coop_AcNear(dz) &&
        (dx > r || -dx > r || dy > r || -dy > r || dz > r || -dz > r)) {
#if COOP_PERF
        sAcFarCut++;
#endif
        return 1;
    }
#if COOP_PERF
    sAcFarSqrt++;
#endif
    return Vec3_Dist(a, b) > r;
}
static int Coop_AcHorzFar(const Vector3 *a, const Vector3 *b, s32 r) { /* Vec3_HorzDist's, the same way */
    s32 dx = (s32)((u32)a->x - (u32)b->x), dz = (s32)((u32)a->z - (u32)b->z);
    if (Coop_AcNear(dx) && Coop_AcNear(dz) && (dx > r || -dx > r || dz > r || -dz > r)) {
#if COOP_PERF
        sAcFarCut++;
#endif
        return 1;
    }
#if COOP_PERF
    sAcFarSqrt++;
#endif
    return Vec3_HorzDist(a, b) > r;
}
/* the owner's clip sphere (centre into p, radius returned), as every scan reads it */
static int Coop_AcClip(dBgW *o, dActor_c *owner, Vector3 *p) {
    int clipDist;
    p->x = owner->mPos.x;
    p->y = owner->mPos.y;
    p->z = owner->mPos.z;
    clipDist = o->GetClipRadius();
    if (clipDist == -0x1000) {
        int clipOffsetY = owner->mClipOffsetY;
        int clipRadius = owner->mClipRadius;
        p->y += clipOffsetY;
        clipDist = clipRadius << 3;
    } else {
        p->y += o->GetClipOffsetY();
    }
    return clipDist;
}
static int Coop_LinScan(dBgCh_Lin *q, int result) { /* slots 1..23 */
    Vector3 *base = &q->mBoundSphere.centre;
    int reach = q->mBoundSphere.radius;
    int i;
    for (i = 1; i < 24; i++) {
        dBgW *o = gActiveMeshColliders[i];
        dActor_c *owner;
        if (o == 0)
            continue;
        owner = o->GetActor();
        if (q->IsOwnedBy(owner))
            continue;
        if (owner != 0 && (owner->mFlags & 2) != 0) {
            Vector3 ownerPos;
            int clipDist = Coop_AcClip(o, owner, &ownerPos);
            if (Coop_AcFar(base, &ownerPos, clipDist + reach))
                continue;
        }
        if (o->DetectClsn(*q) != 0) {
            q->dBgPi::SetCollider(i, o->GetActorUniqueID(), o->GetActor(), o);
            result = 1;
        }
    }
    return result;
}
static bool Coop_LinClsn(dBgCh_Lin *q) { /* dBgCh_Lin::DetectClsn */
    int result = 0;
    dBgW *e = gActiveMeshColliders[0];
    if (e != 0 && !q->IsOwnedBy(e->GetActor()) && e->DetectClsn(*q) != 0) {
        q->dBgPi::SetCollider(0, e->GetActorUniqueID(), e->GetActor(), e);
        result = 1;
    }
    return Coop_LinScan(q, result) != 0;
}
static int Coop_LinClsnX0(dBgCh_Lin *q) { /* dBgCh_Lin::DetectClsnExceptSlot0 */
    return Coop_LinScan(q, 0);
}
static void Coop_SphHit(dBgCh_SphCrr *q, int i, dBgW *o, int hits) {
    q->dBgPi::SetCollider(i, o->GetActorUniqueID(), o->GetActor(), o);
    if (hits & 1)
        q->SetFloorCollider(i, o->GetActorUniqueID(), o->GetActor(), o);
    if (hits & 2)
        q->SetWallCollider(i, o->GetActorUniqueID(), o->GetActor(), o);
    if (hits & 4)
        q->SetUnderCollider(i, o->GetActorUniqueID(), o->GetActor(), o);
}
static int Coop_SphScan(dBgCh_SphCrr *q, int result) { /* slots 1..23, then the displacement */
    Vector3 *centre = &((dM3dGSph &)*q).centre;
    int reach = ((dM3dGSph &)*q).radius + 0x1000;
    int i;
    for (i = 1; i < 24; i++) {
        dBgW *o = gActiveMeshColliders[i];
        dActor_c *owner;
        int hits;
        if (o == 0)
            continue;
        owner = o->GetActor();
        if (q->IsOwnedBy(owner))
            continue;
        if (owner != 0 && (owner->mFlags & 2) != 0) {
            Vector3 ownerPos;
            int clipDist = Coop_AcClip(o, owner, &ownerPos);
            if (Coop_AcFar(centre, &ownerPos, clipDist + reach))
                continue;
        }
        hits = o->DetectClsn(*q);
        if (hits != 0) {
            Coop_SphHit(q, i, o, hits);
            result = 1;
        }
    }
    q->UpdateDisplacement();
    return result;
}
static int Coop_SphClsn(dBgCh_SphCrr *q) { /* dBgCh_SphCrr::DetectClsn */
    int result = 0;
    dBgW *e = gActiveMeshColliders[0];
    if (e != 0 && !q->IsOwnedBy(e->GetActor())) {
        int hits = e->DetectClsn(*q);
        if (hits != 0) {
            Coop_SphHit(q, 0, e, hits);
            result = 1;
        }
    }
    return Coop_SphScan(q, result);
}
static int Coop_SphClsnX0(dBgCh_SphCrr *q) { /* dBgCh_SphCrr::DetectClsnExceptSlot0 */
    return Coop_SphScan(q, 0);
}
static int Coop_GndClsn(dBgCh_Gnd *q) { /* dBgCh_Gnd::DetectClsn */
    int ret = 0, i;
    dBgW *o;
    q->ResetResult();
    o = gActiveMeshColliders[0];
    if (o != 0 && !q->IsOwnedBy(o->GetActor()) && o->DetectClsn(*q) != 0) {
        q->dBgPi::SetCollider(0, o->GetActorUniqueID(), o->GetActor(), o);
        ret = 1;
    }
    for (i = 1; i < 24; i++) {
        dActor_c *owner;
        o = gActiveMeshColliders[i];
        if (o == 0)
            continue;
        owner = o->GetActor();
        if (q->IsOwnedBy(owner))
            continue;
        if (owner != 0 && (owner->mFlags & 2) != 0) {
            Vector3 ownerPos;
            int clipDist = Coop_AcClip(o, owner, &ownerPos);
            if (q->pos.y < ownerPos.y - clipDist)
                continue;
            if (Coop_AcHorzFar(&q->pos, &ownerPos, clipDist))
                continue;
        }
        if (o->DetectClsn(*q) != 0) {
            q->dBgPi::SetCollider(i, o->GetActorUniqueID(), o->GetActor(), o);
            ret = 1;
        }
    }
    return ret;
}

/* ---- shadow-only ground probes (log 77) ----
   A dBgCh_Gnd probe whose only use is the radius and depth handed to
   DropShadowRadHeight, which returns at once while mFlags has 0x10 (beyond
   the far distance: no drop shadow). Then the probe is left out; it writes
   only its own stack query (the KCL scratch, data_020a0cec / data_020a0d0c,
   is filled before every read). The rest of each body is src's. */
extern "C" void Coop_1upPose(da1up_c *u) { /* da1up_c::UpdateModelAndShadow */
    int depth, radius;
    Vector3 v2, v1;
    if ((unsigned)(u->mMushroomType - 0xb) <= 1) {
        Matrix4x3_FromRotationY(&u->mModel.mat4x3, u->mAngle.y);
        u->mModel.mat4x3.t.x = u->mPos.x >> 3;
        u->mModel.mat4x3.t.y = u->mPos.y >> 3;
        u->mModel.mat4x3.t.z = u->mPos.z >> 3;
    } else {
        Vec3_Asr(&v1, &u->mPos, 3);
        Matrix4x3_FromTranslation(&u->mModel.mat4x3, v1.x, v1.y, v1.z);
    }
    if (u->mShown == 0)
        return;
    if (u->mFlags & 0x10) {
#if COOP_PERF
        sAcShCut1up++;
#endif
        return;
    }
    if ((unsigned)(u->mMushroomType - 0xb) <= 1) {
        radius = 0x50000;
        depth = 0x50000;
    } else if (!u->mWithMeshClsn.IsOnGround()) {
        dBgCh_Gnd rg;
        v2.x = u->mPos.x;
        v2.y = u->mPos.y + 0x28000;
        v2.z = u->mPos.z;
        rg.SetObjAndPos(v2, 0);
        depth = v2.y;
        if (rg.DetectClsn())
            depth = rg.clsnY;
        depth = u->mPos.y - depth;
        if (depth <= 0x1000)
            depth = 0x1000;
        radius = (u->mdCcAc_c.radius - 0xa000) * 2 - FX_MUL(depth, 0x180);
        if (radius < 0xa000)
            radius = 0xa000;
        depth += 0x3c000;
    } else {
        depth = 0x3c000;
        radius = (u->mdCcAc_c.radius - 0xa000) * 2;
    }
    u->DropShadowRadHeight(u->mShadowModel, u->mModel.mat4x3, radius, depth, 0xf);
}
extern "C" void Coop_KingShadow(daBombking_c *k) { /* daBombking_c::UpdateShadow */
    int h = k->mPos.y, ip, scale;
    int beyond = (k->mFlags & 0x10) != 0; /* (h only sizes the shadow; mShadowMtx is from mPos) */
    if (!beyond && k->mWithMeshClsn.IsOnGround() == 0) {
        dBgCh_Gnd rg;
        rg.SetObjAndPos(k->mPos, 0);
        if (rg.DetectClsn() != 0)
            h = rg.clsnY;
    }
    if ((k->mFlags & 0x4000) != 0) {
        daPly_c *p = k->mHeldActor;
        if (p != 0)
            h = p->mPos.y;
    }
    ip = k->mPos.y - h;
    if (ip <= 0x1000)
        ip = 0x1000;
    scale = 0x15e000 - FX_MUL(ip, 0x180);
    if (scale < 0xa000)
        scale = 0xa000;
    k->mShadowMtx = IDENTITY_MATRIX4X3;
    k->mShadowMtx.t.x = k->mPos.x >> 3;
    k->mShadowMtx.t.y = k->mPos.y >> 3;
    k->mShadowMtx.t.z = k->mPos.z >> 3;
    if (beyond) {
#if COOP_PERF
        if (k->mWithMeshClsn.IsOnGround() == 0)
            sAcShCutKing++;
#endif
        return;
    }
    k->DropShadowRadHeight(k->mShadowModel, k->mShadowMtx, scale, ip + 0x28000, 0xf);
}

/* ---- the hooks ----
   ldr pc, [pc, #-4] and the address over the first two words, once the
   leading words are the retail ones: an overlay's slot holds another
   overlay's code while that one is in (and its load puts the retail words
   back: put in again the next frame). The words compared hold no branch
   (the relocatable link moves its target; a literal's offset stays). A
   function already sent elsewhere (0xe51ff004) is left alone. */
extern "C" char _ZN9dBgCh_Lin10DetectClsnEv[], _ZN9dBgCh_Lin21DetectClsnExceptSlot0Ev[];
extern "C" char _ZN12dBgCh_SphCrr10DetectClsnEv[], _ZN12dBgCh_SphCrr21DetectClsnExceptSlot0Ev[];
extern "C" char _ZN9dBgCh_Gnd10DetectClsnEv[];
extern "C" char _ZN7da1up_c20UpdateModelAndShadowEv[]; /* ov002 */
extern "C" char _ZN12daBombking_c12UpdateShadowEv[];   /* ov078 */
static const u32 sAcWLin[] = {0xe92d4ff0u, 0xe24dd01cu, 0xe59f11d8u, 0xe1a0a000u, 0xe5915000u};
static const u32 sAcWLinX0[] = {0xe92d4ff0u, 0xe24dd01cu, 0xe1a0a000u, 0xe28a0064u};
static const u32 sAcWSph[] = {0xe92d4ff0u, 0xe24dd01cu, 0xe59f1318u, 0xe1a09000u, 0xe5914000u};
static const u32 sAcWSphX0[] = {0xe92d4ff0u, 0xe24dd01cu, 0xe1a09000u, 0xe5990048u};
static const u32 sAcWGnd[] = {0xe92d4ff0u, 0xe24dd01cu, 0xe3a01000u, 0xe1a0a000u, 0xe58d1004u};
static const u32 sAcW1up[] = {0xe92d4070u, 0xe24dd070u, 0xe1a05000u, 0xe5950384u, 0xe240000bu, 0xe3500001u};
static const u32 sAcWKing[] = {0xe92d41f0u, 0xe24dd058u, 0xe1a04000u, 0xe2840e11u, 0xe5945060u};
static void Coop_AcHook(void *fn, void *to, const u32 *w, int n) {
    volatile u32 *f = (volatile u32 *)fn;
    int i;
    if (f[0] == 0xe51ff004u)
        return;
    for (i = 0; i < n; i++)
        if (f[i] != w[i])
            return;
    f[0] = 0xe51ff004u; /* ldr pc, [pc, #-4] */
    f[1] = (u32)to;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
#define COOP_AC_HOOK(fn, to, w) Coop_AcHook((void *)(fn), (void *)&(to), (w), sizeof(w) / sizeof((w)[0]))
/* every frame (Coop_CapHookIn) */
extern "C" void Coop_AnimTick(void); /* coop_anim.cpp: the kept animation files */
extern "C" void Coop_ActorHooks(void) {
    Coop_AnimTick();
    COOP_AC_HOOK(_ZN9dBgCh_Lin10DetectClsnEv, Coop_LinClsn, sAcWLin);
    COOP_AC_HOOK(_ZN9dBgCh_Lin21DetectClsnExceptSlot0Ev, Coop_LinClsnX0, sAcWLinX0);
    COOP_AC_HOOK(_ZN12dBgCh_SphCrr10DetectClsnEv, Coop_SphClsn, sAcWSph);
    COOP_AC_HOOK(_ZN12dBgCh_SphCrr21DetectClsnExceptSlot0Ev, Coop_SphClsnX0, sAcWSphX0);
    COOP_AC_HOOK(_ZN9dBgCh_Gnd10DetectClsnEv, Coop_GndClsn, sAcWGnd);
    COOP_AC_HOOK(_ZN7da1up_c20UpdateModelAndShadowEv, Coop_1upPose, sAcW1up);
    COOP_AC_HOOK(_ZN12daBombking_c12UpdateShadowEv, Coop_KingShadow, sAcWKing);
#if COOP_PERF
    if (++sAcLogFr >= 256) { /* totals over 256 frames */
        sAcLogFr = 0;
        Coop_Log(75, (int)(sAcCoinMain % 1000000), (int)(sAcCoinSlow % 1000000), (int)(sAcCoinRay % 1000000));
        Coop_Log(76, (int)(sAcFarCut % 1000000), (int)(sAcFarSqrt % 1000000), 0);
        Coop_Log(77, (int)(sAcShCut1up % 1000000), (int)(sAcShCutKing % 1000000), 0);
        sAcCoinMain = sAcCoinSlow = sAcCoinRay = 0;
        sAcFarCut = sAcFarSqrt = 0;
        sAcShCut1up = sAcShCutKing = 0;
    }
#endif
}
