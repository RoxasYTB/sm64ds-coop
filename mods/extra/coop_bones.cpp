/* sm64ds-coop: the bone-tree walks of every animated model, the same
   answers in fewer instructions. A mods/extra file: no retail slot.

   Each animated model, every frame it is updated or drawn, runs
   ModelComponents::UpdateBones (SampleBoneTree's walk: the BCA sampler
   BCA_SampleBone per bone, which calls its 3 + 3 + 3 track interpolators)
   and UpdateVertsUsingBones (ComposeBoneTree's walk: a rotation matrix,
   Matrix4x3_FromRotationTranslation, and MTX_Concat43 per bone). In a 4-player session each
   console runs every player's and every enemy's (lab LAB_CACHE profile,
   4P Hazy Maze Cave: the five functions ~5 % of a frame). Here the walks
   take the sampler and the matrix in line: per bone 10 calls fewer, with
   their 5th argument through the stack and their saved registers.

   Exact: the same arithmetic as the C each one stands for (tangosdev
   src/system/model/BCA_SampleBone.cpp, src/engine/model/ModelComponents.cpp), the same
   reads, the same writes, the same bone order (the sibling call was the
   walk's last statement: a loop here, with the same anim and frame handed
   on). Nothing here touches the divider, the square root unit, the RNG,
   sounds or the actor list: integer products and table reads only. */
#include "types.h"
#include "coop.h"
#include "BCA_File.h"
#include "BMD_File.h"
#include "dExtModel_c.h"
#include "math/Matrix.h"
#include "math/MtxStack.h"
#include "nitro/fx/fx.h"
#include "nitro/fx/fx_trig.h"
#include "nitro/os/cache.h"

extern "C" const u8 sBcaTrackKeyStride[3]; /* the track interpolator's spacing table (1 << shift) */
extern "C" const u8 sBcaAngleKeyStride[3]; /* the angle interpolator's */
extern "C" void Matrix4x3_FromScaleRotationTranslation(Matrix4x3 *out, int sa, int sb, int sc, u16 ax, u16 ay, u16 az, int tx, int ty,
                              int tz); /* Matrix4x3_FromScaleRotationTranslation */

/* COOP_DEBUG builds: lab command 5 (gCoopPerfAB, perf/cpu's coop_memo.cpp)
   turns each one back to the retail path while the game runs (A/B on one
   saved state): 0x10 BONE_TREE, 0x20 BCA_FUSE, 0x40 ROT_TR. The release
   has the shortcuts on, fixed. */
#if COOP_DEBUG
extern "C" u32 gCoopPerfAB;
static u8 sBoBcaOn = 1, sBoRotOn = 1; /* (the walks' inline sampler, rotation) */
#define COOP_BO_BCA_ON sBoBcaOn
#define COOP_BO_ROT_ON sBoRotOn
struct Ctx;
struct Src;
struct Dst;
void BCA_SampleBone(Ctx *a, Src *b, int c, Dst *elem); /* BCA_SampleBone */
void Matrix4x3_FromRotationTranslation(Matrix4x3 *out, int ax, int ay, int az, int tx, int ty, int tz); /* Matrix4x3_FromRotationTranslation */
#else
#define COOP_BO_BCA_ON 1
#define COOP_BO_ROT_ON 1
#endif

/* the BMD file bone's walk links (ModelComponents.cpp's Node prefix) */
struct CoopBoneNode {
    s16 index;  /* f0: this bone */
    s16 f2, f4, f6;
    s16 parent; /* f8: the parent, relative to this bone */
    s16 child;  /* fa: the first child, in file bones from this one */
    s16 next;   /* fc: the next sibling, the same */
};

#if COOP_OPT_BCA_FUSE || COOP_OPT_BONE_TREE
/* BCA_InterpolateTrack (BCA_InterpolateTrack), as it is */
static inline int Coop_BcaTrack(int v, int idx, int shift, int flag, const int *tbl) {
    int base, t, lo, hi, rem;
    if (flag == 0)
        return tbl[0];
    if (shift == 0)
        return tbl[idx];
    base = ((v - 1) >> shift) << shift;
    t = idx >> shift;
    if (idx >= base)
        return tbl[t + (idx - base)];
    lo = tbl[t];
    hi = tbl[t + 1];
    rem = idx - (t << shift);
    if (rem != 0)
        return (lo * (sBcaTrackKeyStride[shift] - rem) + hi * rem) >> shift;
    return lo;
}
/* BCA_InterpolateAngle (BCA_InterpolateAngle), as it is */
static inline unsigned short Coop_BcaAngle(int a0, int a1, int shift, int a3, const short *tbl) {
    int i, rounded, d;
    short lo, hi, srange, sfrac;
    if (a3 == 0)
        return ((const unsigned short *)tbl)[0];
    if (shift == 0)
        return ((const unsigned short *)tbl)[a1];
    i = a1 >> shift;
    rounded = ((a0 - 1) >> shift) << shift;
    if (a1 >= rounded)
        return ((const unsigned short *)tbl)[i + (a1 - rounded)];
    lo = tbl[i];
    hi = tbl[i + 1];
    sfrac = (short)(a1 - (i << shift));
    srange = (short)(sBcaAngleKeyStride[shift] - sfrac);
    if (sfrac == 0)
        return (unsigned short)lo;
    d = lo - hi;
    if (d < 0)
        d = -d;
    if (d >= 0x800) {
        if (lo > hi)
            hi = (short)(hi + 0x1000);
        else
            lo = (short)(lo + 0x1000);
        return (unsigned short)((unsigned short)((hi * sfrac + lo * srange) >> shift) & 0xfff);
    }
    return (unsigned short)((lo * srange + hi * sfrac) >> shift);
}
/* BCA_SampleBone (BCA_SampleBone): one bone's pose at a frame, in the order
   it writes (scaled, the 3 scales, the 3 angles, the 3 translations) */
static inline void Coop_BcaBone(const BCA_File *f, const BCA_BoneTrack *s, int frame, ModelBone *d) {
    int v = f->numFrames;
    u16 sc;
    d->scaled = 0;
    sc = (u16)(s->scale[0].index | s->scale[1].index | s->scale[2].index | s->scale[0].animated |
               s->scale[1].animated | s->scale[2].animated);
    d->scaled = sc;
    if (sc == 0) {
        d->scaleX = 0x1000;
        d->scaleY = 0x1000;
        d->scaleZ = 0x1000;
    } else {
        d->scaleX = Coop_BcaTrack(v, frame, s->scale[0].shift, s->scale[0].animated, f->scaleValues + s->scale[0].index);
        d->scaleY = Coop_BcaTrack(v, frame, s->scale[1].shift, s->scale[1].animated, f->scaleValues + s->scale[1].index);
        d->scaleZ = Coop_BcaTrack(v, frame, s->scale[2].shift, s->scale[2].animated, f->scaleValues + s->scale[2].index);
    }
    d->rotX = (u16)(Coop_BcaAngle(v, frame, s->rotation[0].shift, s->rotation[0].animated,
                                  f->rotationValues + s->rotation[0].index) << 4);
    d->rotY = (u16)(Coop_BcaAngle(v, frame, s->rotation[1].shift, s->rotation[1].animated,
                                  f->rotationValues + s->rotation[1].index) << 4);
    d->rotZ = (u16)(Coop_BcaAngle(v, frame, s->rotation[2].shift, s->rotation[2].animated,
                                  f->rotationValues + s->rotation[2].index) << 4);
    d->transX = Coop_BcaTrack(v, frame, s->translation[0].shift, s->translation[0].animated,
                              f->translationValues + s->translation[0].index);
    d->transY = Coop_BcaTrack(v, frame, s->translation[1].shift, s->translation[1].animated,
                              f->translationValues + s->translation[1].index);
    d->transZ = Coop_BcaTrack(v, frame, s->translation[2].shift, s->translation[2].animated,
                              f->translationValues + s->translation[2].index);
}
#endif

#if COOP_OPT_BCA_FUSE
/* the sampler's other callers (Model_StepAnims, the blend, ...) */
extern "C" void Coop_BcaSample(const BCA_File *f, const BCA_BoneTrack *s, int frame, ModelBone *d) {
    Coop_BcaBone(f, s, frame, d);
}
#endif

#if COOP_OPT_BONE_TREE || COOP_OPT_ROT_TR
/* Matrix4x3_FromRotationTranslation (Matrix4x3_FromRotationTranslation), as it is. Table
   index 0 is sine 0, cosine 1.0 (checked at the hook: sBoneRot0); then
   the products it makes with them are exact, (0x1000 * c) >> 12 == c and
   FX_MUL(b, 0) == 0: an x angle of index 0 leaves 5 of its 10 products,
   three angles of index 0 the identity's rotation. */
static int sBoneRot0; /* FX_SinCosTable_[0] == 0 and [1] == 0x1000 */
static inline void Coop_BoneRot(Matrix4x3 *out, int ax, int ay, int az, int tx, int ty, int tz) {
    if (sBoneRot0 && ((ax | ay | az) >> 4) == 0) {
        out->m[0] = 0x1000;
        out->m[1] = 0;
        out->m[2] = 0;
        out->m[3] = 0;
        out->m[4] = 0x1000;
        out->m[5] = 0;
        out->m[6] = 0;
        out->m[7] = 0;
        out->m[8] = 0x1000;
    } else if (sBoneRot0 && (ax >> 4) == 0) { /* a0 = 0, a1 = 0x1000: p00 = p01 = 0, p11 = c1, p10 = c0 */
        int b0 = FX_SinIdx(ay >> 4), b1 = FX_CosIdx(ay >> 4);
        int c0 = FX_SinIdx(az >> 4), c1 = FX_CosIdx(az >> 4);
        out->m[0] = (int)(((s64)b1 * c1) >> 12);
        out->m[1] = (int)(((s64)b1 * c0) >> 12);
        out->m[2] = -b0;
        out->m[3] = -c0;
        out->m[4] = c1;
        out->m[5] = 0;
        out->m[6] = FX_MUL(b0, c1);
        out->m[7] = FX_MUL(b0, c0);
        out->m[8] = b1;
    } else {
        int a0 = FX_SinIdx(ax >> 4), a1 = FX_CosIdx(ax >> 4);
        int b0 = FX_SinIdx(ay >> 4), b1 = FX_CosIdx(ay >> 4);
        int c0 = FX_SinIdx(az >> 4), c1 = FX_CosIdx(az >> 4);
        int p00 = (int)(((s64)a0 * c0) >> 12);
        int p11 = (int)(((s64)a1 * c1) >> 12);
        int p01 = (int)(((s64)a0 * c1) >> 12);
        int p10 = (int)(((s64)a1 * c0) >> 12);
        out->m[0] = (int)(((s64)b1 * c1) >> 12);
        out->m[1] = (int)(((s64)b1 * c0) >> 12);
        out->m[2] = -b0;
        out->m[3] = FX_MUL(b0, p01) - p10;
        out->m[4] = p11 + FX_MUL(b0, p00);
        out->m[5] = (int)(((s64)b1 * a0) >> 12);
        out->m[6] = p00 + FX_MUL(b0, p11);
        out->m[7] = FX_MUL(b0, p10) - p01;
        out->m[8] = (int)(((s64)b1 * a1) >> 12);
    }
    out->m[9] = tx;
    out->m[10] = ty;
    out->m[11] = tz;
}
#endif
#if COOP_OPT_ROT_TR
/* its other callers (coop_two.cpp's limb walk, ...) */
extern "C" void Coop_BoneRotFn(Matrix4x3 *out, int ax, int ay, int az, int tx, int ty, int tz) {
    Coop_BoneRot(out, ax, ay, az, tx, ty, tz);
}
#endif

#if COOP_OPT_BONE_TREE
/* ModelComponents::SampleBoneTree (SampleBoneTree) */
extern "C" void Coop_BoneSampleTree(ModelComponents *mc, BMD_Bone *fileBone, BCA_File *file, int frame) {
    ModelBone *bones = mc->bones;
    for (;;) {
        const CoopBoneNode *n = (const CoopBoneNode *)fileBone;
        ModelBone *bone = &bones[n->index];
        if (bone->anim != 0) { /* an override: it and its frame for the rest of this walk */
            file = bone->anim;
            frame = bone->animFrame;
        }
#if COOP_DEBUG
        if (!COOP_BO_BCA_ON)
            BCA_SampleBone((Ctx *)file, (Src *)&file->boneTracks[n->index], frame, (Dst *)bone);
        else
#endif
            Coop_BcaBone(file, &file->boneTracks[n->index], frame, bone);
        bone->scaled |= bone[n->parent].scaled;
        if (n->child != 0)
            Coop_BoneSampleTree(mc, fileBone + n->child, file, frame);
        if (n->next == 0)
            return;
        fileBone += n->next;
    }
}

static inline int Coop_BoneIsId(const Matrix4x3 *p) {
    const fx32 *m = p->m;
    return m[0] == 0x1000 && m[4] == 0x1000 && m[8] == 0x1000 && (m[1] | m[2] | m[3] | m[5] | m[6] | m[7] | m[9] | m[10] | m[11]) == 0;
}
/* ModelComponents::ComposeBoneTree (ComposeBoneTree). The root bone's parent
   is itself (parent offset 0): UpdateVertsUsingBones has just set it to the
   identity, and MTX_Concat43(m, I, out) gives m word for word (each product
   by 0x1000 shifted back, plus a zero translation): then m is copied. */
extern "C" void Coop_BoneComposeTree(ModelComponents *mc, BMD_Bone *fileBone) {
    for (;;) {
        const CoopBoneNode *n = (const CoopBoneNode *)fileBone;
        int a = n->index;
        const ModelBone *bone = &mc->bones[a];
        Matrix4x3 m;
#if COOP_DEBUG
        if (bone->scaled == 0 && !COOP_BO_ROT_ON)
            Matrix4x3_FromRotationTranslation(&m, bone->rotX, bone->rotY, bone->rotZ, bone->transX, bone->transY, bone->transZ);
        else
#endif
        if (bone->scaled == 0)
            Coop_BoneRot(&m, bone->rotX, bone->rotY, bone->rotZ, bone->transX, bone->transY, bone->transZ);
        else
            Matrix4x3_FromScaleRotationTranslation(&m, bone->scaleX, bone->scaleY, bone->scaleZ, bone->rotX, bone->rotY, bone->rotZ,
                          bone->transX, bone->transY, bone->transZ);
        if (n->parent == 0 && Coop_BoneIsId(&mc->transforms[a]))
            mc->transforms[a] = m;
        else
            MTX_Concat43(&m, &mc->transforms[a + n->parent], &mc->transforms[a]);
        if (n->child != 0)
            Coop_BoneComposeTree(mc, fileBone + n->child);
        if (n->next == 0)
            return;
        fileBone += n->next;
    }
}
#endif

/* ---- the hooks: ldr pc, [pc, #-4] over the first two words (main RAM and
   ITCM code, always there: no overlay to wait for). A function already sent
   elsewhere (0xe51ff004) is left alone. */
static void Coop_BoneHook(void *fn, void *to, const u32 *w, int n) {
    volatile u32 *f = (volatile u32 *)fn;
    int i;
    if (f[0] == 0xe51ff004u)
        return;
    for (i = 0; i < n; i++)
        if (f[i] != w[i])
            return;
    f[0] = 0xe51ff004u;
    f[1] = (u32)to;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
extern "C" char _Z14BCA_SampleBoneP3CtxP3SrciP3Dst[];                          /* BCA_SampleBone (ITCM) */
extern "C" char _ZN15ModelComponents14SampleBoneTreeEP8BMD_BoneP8BCA_Filei[]; /* SampleBoneTree */
extern "C" char _ZN15ModelComponents15ComposeBoneTreeEP8BMD_Bone[];              /* ComposeBoneTree */
extern "C" char _Z33Matrix4x3_FromRotationTranslationP9Matrix4x3iiiiii[];                         /* Matrix4x3_FromRotationTranslation */
/* the sampler's first words (its build: no branch among them) */
static const u32 sBoWSample[] = {0xe92d41f0u, 0xe24dd008u, 0xe1a08000u, 0xe1d840b2u};
#if COOP_DEBUG
/* a hook that can be taken off again: the two words it covers kept */
struct CoopBoHk {
    u32 w[2];
    u8 saved;
};
static CoopBoHk sBoHk[4];
static void Coop_BoneSet(CoopBoHk *h, void *fn, void *to, const u32 *w, int n, int want) {
    volatile u32 *f = (volatile u32 *)fn;
    if (want) {
        int i;
        if (f[0] == 0xe51ff004u)
            return;
        for (i = 0; i < n; i++)
            if (f[i] != w[i])
                return;
        h->w[0] = f[0];
        h->w[1] = f[1];
        h->saved = 1;
        Coop_BoneHook(fn, to, w, n);
    } else if (h->saved && f[0] == 0xe51ff004u && f[1] == (u32)to) {
        f[0] = h->w[0];
        f[1] = h->w[1];
        DC_FlushRange((const void *)f, 8);
        IC_InvalidateRange((void *)f, 8);
    }
}
#define COOP_BO_SET(k, fn, to, w, n, bit) Coop_BoneSet(&sBoHk[k], (void *)(fn), (void *)(to), (w), (n), !(gCoopPerfAB & (bit)))
#else
#define COOP_BO_SET(k, fn, to, w, n, bit) Coop_BoneHook((void *)(fn), (void *)(to), (w), (n))
#endif
/* every frame (Coop_ActorHooks); a hooked function is left as it is */
extern "C" void Coop_BonesTick(void) {
#if COOP_DEBUG
    sBoBcaOn = !(gCoopPerfAB & 0x20);
    sBoRotOn = !(gCoopPerfAB & 0x40);
#endif
#if COOP_OPT_BCA_FUSE
    COOP_BO_SET(0, _Z14BCA_SampleBoneP3CtxP3SrciP3Dst, &Coop_BcaSample, sBoWSample,
                sizeof(sBoWSample) / sizeof(sBoWSample[0]), 0x20);
#endif
#if COOP_OPT_BONE_TREE || COOP_OPT_ROT_TR
    sBoneRot0 = FX_SinCosTable_[0] == 0 && FX_SinCosTable_[1] == 0x1000;
#endif
#if COOP_OPT_ROT_TR
    COOP_BO_SET(1, _Z33Matrix4x3_FromRotationTranslationP9Matrix4x3iiiiii, &Coop_BoneRotFn, 0, 0, 0x40);
#endif
#if COOP_OPT_BONE_TREE
    COOP_BO_SET(2, _ZN15ModelComponents14SampleBoneTreeEP8BMD_BoneP8BCA_Filei, &Coop_BoneSampleTree, 0, 0, 0x10);
    COOP_BO_SET(3, _ZN15ModelComponents15ComposeBoneTreeEP8BMD_Bone, &Coop_BoneComposeTree, 0, 0, 0x10);
#endif
}
