/* sm64ds-coop: the bone-tree walks of every animated model, the same
   answers in fewer instructions. A mods/extra file: no retail slot.

   Each animated model, every frame it is updated or drawn, runs
   ModelParts::update_bones (sample_bone_tree's walk: the BCA sampler
   bca_sample_bone per bone, which calls its 3 + 3 + 3 track interpolators)
   and update_verts_using_bones (compose_bone_tree's walk: a rotation matrix,
   matrix4_x3_from_rotation_translation, and MTX_Concat43 per bone). In a 4-player session each
   console runs every player's and every enemy's (lab LAB_CACHE profile,
   4P Hazy Maze Cave: the five functions ~5 % of a frame). Here the walks
   take the sampler and the matrix in line: per bone 10 calls fewer, with
   their 5th argument through the stack and their saved registers.

   Exact: the same arithmetic as the C each one stands for (tangosdev
   src/system/model/bca_sample_bone.cpp, src/engine/model/ModelParts.cpp), the same
   reads, the same writes, the same bone order (the sibling call was the
   walk's last statement: a loop here, with the same anim and frame handed
   on). Nothing here touches the divider, the square root unit, the RNG,
   sounds or the actor list: integer products and table reads only. */
#include "base_types.h"
#include "coop.h"
#include "engine/animation/bone_anim_file.h"
#include "engine/model/model_file.h"
#include "engine/model/model_base.h"
#include "engine/math/matrix_types.h"
#include "engine/math/matrix_stack.h"
#include "nitro/fx/fx_types.h"
#include "nitro/fx/fx_trigonometry.h"
#include "nitro/os/os_cache_ops.h"

extern "C" const u8 s_bca_track_key_stride[3]; /* the track interpolator's spacing table (1 << shift) */
extern "C" const u8 s_bca_angle_key_stride[3]; /* the angle interpolator's */
extern "C" void matrix4_x3_from_scale_rotation_translation(Mat4x3 *out, int sa, int sb, int sc, u16 ax, u16 ay, u16 az, int tx, int ty,
                              int tz); /* matrix4_x3_from_scale_rotation_translation */

/* COOP_DEBUG builds: lab command 5 (g_coop_perf_ab, perf/cpu's coop_memo.cpp)
   turns each one back to the retail path while the game runs (A/B on one
   saved state): 0x10 BONE_TREE, 0x20 BCA_FUSE, 0x40 ROT_TR. The release
   has the shortcuts on, fixed. */
#if COOP_DEBUG
extern "C" u32 g_coop_perf_ab;
static u8 s_bones_bca_on = 1, s_bones_rotation_on = 1; /* (the walks' inline sampler, rotation) */
#define COOP_BO_BCA_ON s_bones_bca_on
#define COOP_BO_ROT_ON s_bones_rotation_on
struct BcaHeaderView;
struct BcaTrackView;
struct JointPose;
void bca_sample_bone(BcaHeaderView *a, BcaTrackView *b, int c, JointPose *elem); /* bca_sample_bone */
void matrix4_x3_from_rotation_translation(Mat4x3 *out, int ax, int ay, int az, int tx, int ty, int tz); /* matrix4_x3_from_rotation_translation */
#else
#define COOP_BO_BCA_ON 1
#define COOP_BO_ROT_ON 1
#endif

/* the BMD file bone's walk links (ModelParts.cpp's Node prefix) */
struct CoopBoneNode {
    s16 index;  /* f0: this bone */
    s16 f2, f4, f6;
    s16 parent; /* f8: the parent, relative to this bone */
    s16 child;  /* fa: the first child, in file bones from this one */
    s16 next;   /* fc: the next sibling, the same */
};

#if COOP_OPT_BCA_FUSE || COOP_OPT_BONE_TREE
/* bca_interpolate_track (bca_interpolate_track), as it is */
static inline int coop_bca_track(int v, int idx, int shift, int flag, const int *tbl) {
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
        return (lo * (s_bca_track_key_stride[shift] - rem) + hi * rem) >> shift;
    return lo;
}
#define COOP_BONES_TURN 4096 /* a BCA angle key's full turn */
/* bca_interpolate_angle (bca_interpolate_angle), as it is */
static inline unsigned short coop_bca_angle(int a0, int a1, int shift, int a3, const short *tbl) {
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
    srange = (short)(s_bca_angle_key_stride[shift] - sfrac);
    if (sfrac == 0)
        return (unsigned short)lo;
    d = lo - hi;
    if (d < 0)
        d = -d;
    if (d >= COOP_BONES_TURN / 2) { /* (the short way round) */
        if (lo > hi)
            hi = (short)(hi + COOP_BONES_TURN);
        else
            lo = (short)(lo + COOP_BONES_TURN);
        return (unsigned short)((unsigned short)((hi * sfrac + lo * srange) >> shift) & (COOP_BONES_TURN - 1));
    }
    return (unsigned short)((lo * srange + hi * sfrac) >> shift);
}
/* bca_sample_bone (bca_sample_bone): one bone's pose at a frame, in the order
   it writes (scaled, the 3 scales, the 3 angles, the 3 translations) */
static inline void coop_bca_bone(const BCAFile *f, const BCABoneTrack *s, int frame, ModelJoint *d) {
    int v = f->num_frames;
    u16 sc;
    d->scaled = 0;
    sc = (u16)(s->scale[0].index | s->scale[1].index | s->scale[2].index | s->scale[0].animated |
               s->scale[1].animated | s->scale[2].animated);
    d->scaled = sc;
    if (sc == 0) {
        d->scale_x = FX32_CONST(1);
        d->scale_y = FX32_CONST(1);
        d->scale_z = FX32_CONST(1);
    } else {
        d->scale_x = coop_bca_track(v, frame, s->scale[0].shift, s->scale[0].animated, f->scale_values + s->scale[0].index);
        d->scale_y = coop_bca_track(v, frame, s->scale[1].shift, s->scale[1].animated, f->scale_values + s->scale[1].index);
        d->scale_z = coop_bca_track(v, frame, s->scale[2].shift, s->scale[2].animated, f->scale_values + s->scale[2].index);
    }
    d->rot_x = (u16)(coop_bca_angle(v, frame, s->rotation[0].shift, s->rotation[0].animated,
                                  f->rotation_values + s->rotation[0].index) << 4);
    d->rot_y = (u16)(coop_bca_angle(v, frame, s->rotation[1].shift, s->rotation[1].animated,
                                  f->rotation_values + s->rotation[1].index) << 4);
    d->rot_z = (u16)(coop_bca_angle(v, frame, s->rotation[2].shift, s->rotation[2].animated,
                                  f->rotation_values + s->rotation[2].index) << 4);
    d->trans_x = coop_bca_track(v, frame, s->translation[0].shift, s->translation[0].animated,
                              f->translation_values + s->translation[0].index);
    d->trans_y = coop_bca_track(v, frame, s->translation[1].shift, s->translation[1].animated,
                              f->translation_values + s->translation[1].index);
    d->trans_z = coop_bca_track(v, frame, s->translation[2].shift, s->translation[2].animated,
                              f->translation_values + s->translation[2].index);
}
#endif

#if COOP_OPT_BCA_FUSE
/* the sampler's other callers (model_step_anims, the blend, ...) */
extern "C" void coop_bca_sample(const BCAFile *f, const BCABoneTrack *s, int frame, ModelJoint *d) {
    coop_bca_bone(f, s, frame, d);
}
#endif

#if COOP_OPT_BONE_TREE || COOP_OPT_ROT_TR
/* matrix4_x3_from_rotation_translation (matrix4_x3_from_rotation_translation), as it is. Table
   index 0 is sine 0, cosine 1.0 (checked at the hook: s_bone_rotation_0); then
   the products it makes with them are exact, (0x1000 * c) >> 12 == c and
   FX_MUL(b, 0) == 0: an x angle of index 0 leaves 5 of its 10 products,
   three angles of index 0 the identity's rotation. */
static int s_bone_rotation_0; /* FX_SinCosTable_[0] == 0 and [1] == 0x1000 */
static inline void coop_bone_rotation(Mat4x3 *out, int ax, int ay, int az, int tx, int ty, int tz) {
    if (s_bone_rotation_0 && ((ax | ay | az) >> 4) == 0) {
        out->m[0] = 4096;
        out->m[1] = 0;
        out->m[2] = 0;
        out->m[3] = 0;
        out->m[4] = 4096;
        out->m[5] = 0;
        out->m[6] = 0;
        out->m[7] = 0;
        out->m[8] = 4096;
    } else if (s_bone_rotation_0 && (ax >> 4) == 0) { /* a0 = 0, a1 = 0x1000: p00 = p01 = 0, p11 = c1, p10 = c0 */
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
extern "C" void coop_bone_rotation_fn(Mat4x3 *out, int ax, int ay, int az, int tx, int ty, int tz) {
    coop_bone_rotation(out, ax, ay, az, tx, ty, tz);
}
#endif

#if COOP_OPT_BONE_TREE
/* ModelParts::sample_bone_tree (sample_bone_tree) */
extern "C" void coop_bone_sample_tree(ModelParts *mc, BMDBone *file_bone, BCAFile *file, int frame) {
    ModelJoint *bones = mc->bones;
    for (;;) {
        const CoopBoneNode *n = (const CoopBoneNode *)file_bone;
        ModelJoint *bone = &bones[n->index];
        if (bone->anim != 0) { /* an override: it and its frame for the rest of this walk */
            file = bone->anim;
            frame = bone->anim_frame;
        }
#if COOP_DEBUG
        if (!COOP_BO_BCA_ON)
            bca_sample_bone((BcaHeaderView *)file, (BcaTrackView *)&file->bone_tracks[n->index], frame, (JointPose *)bone);
        else
#endif
            coop_bca_bone(file, &file->bone_tracks[n->index], frame, bone);
        bone->scaled |= bone[n->parent].scaled;
        if (n->child != 0)
            coop_bone_sample_tree(mc, file_bone + n->child, file, frame);
        if (n->next == 0)
            return;
        file_bone += n->next;
    }
}

static inline int coop_bone_is_id(const Mat4x3 *p) {
    const fx32 *m = p->m;
    return m[0] == 4096 && m[4] == 4096 && m[8] == 4096 && (m[1] | m[2] | m[3] | m[5] | m[6] | m[7] | m[9] | m[10] | m[11]) == 0;
}
/* ModelParts::compose_bone_tree (compose_bone_tree). The root bone's parent
   is itself (parent offset 0): update_verts_using_bones has just set it to the
   identity, and MTX_Concat43(m, I, out) gives m word for word (each product
   by 0x1000 shifted back, plus a zero translation): then m is copied. */
extern "C" void coop_bone_compose_tree(ModelParts *mc, BMDBone *file_bone) {
    for (;;) {
        const CoopBoneNode *n = (const CoopBoneNode *)file_bone;
        int a = n->index;
        const ModelJoint *bone = &mc->bones[a];
        Mat4x3 m;
#if COOP_DEBUG
        if (bone->scaled == 0 && !COOP_BO_ROT_ON)
            matrix4_x3_from_rotation_translation(&m, bone->rot_x, bone->rot_y, bone->rot_z, bone->trans_x, bone->trans_y, bone->trans_z);
        else
#endif
        if (bone->scaled == 0)
            coop_bone_rotation(&m, bone->rot_x, bone->rot_y, bone->rot_z, bone->trans_x, bone->trans_y, bone->trans_z);
        else
            matrix4_x3_from_scale_rotation_translation(&m, bone->scale_x, bone->scale_y, bone->scale_z, bone->rot_x, bone->rot_y, bone->rot_z,
                          bone->trans_x, bone->trans_y, bone->trans_z);
        if (n->parent == 0 && coop_bone_is_id(&mc->transforms[a]))
            mc->transforms[a] = m;
        else
            MTX_Concat43(&m, &mc->transforms[a + n->parent], &mc->transforms[a]);
        if (n->child != 0)
            coop_bone_compose_tree(mc, file_bone + n->child);
        if (n->next == 0)
            return;
        file_bone += n->next;
    }
}
#endif

/* ---- the hooks: ldr pc, [pc, #-4] over the first two words (main RAM and
   ITCM code, always there: no overlay to wait for). A function already sent
   elsewhere (0xe51ff004) is left alone. */
static void coop_bone_hook(void *fn, void *to, const u32 *w, int n) {
    volatile u32 *f = (volatile u32 *)fn;
    int i;
    if (f[0] == COOP_ARM_LDR_PC_NEXT)
        return;
    for (i = 0; i < n; i++)
        if (f[i] != w[i])
            return;
    f[0] = COOP_ARM_LDR_PC_NEXT;
    f[1] = (u32)to;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
extern "C" char _Z15bca_sample_boneP13BcaHeaderViewP12BcaTrackViewiP9JointPose[];                          /* bca_sample_bone (ITCM) */
extern "C" char _ZN10ModelParts16sample_bone_treeEP7BMDBoneP7BCAFilei[]; /* sample_bone_tree */
extern "C" char _ZN10ModelParts17compose_bone_treeEP7BMDBone[];              /* compose_bone_tree */
extern "C" char _Z36matrix4_x3_from_rotation_translationP6Mat4x3iiiiii[];                         /* matrix4_x3_from_rotation_translation */
/* the sampler's first words (its build: no branch among them) */
static const u32 s_bones_w_sample[] = {0xe92d41f0u, 0xe24dd008u, 0xe1a08000u, 0xe1d840b2u};
#if COOP_DEBUG
/* a hook that can be taken off again: the two words it covers kept */
struct CoopBonesHook {
    u32 w[2];
    u8 saved;
};
static CoopBonesHook s_bones_hook[4];
static void coop_bone_set(CoopBonesHook *h, void *fn, void *to, const u32 *w, int n, int want) {
    volatile u32 *f = (volatile u32 *)fn;
    if (want) {
        int i;
        if (f[0] == COOP_ARM_LDR_PC_NEXT)
            return;
        for (i = 0; i < n; i++)
            if (f[i] != w[i])
                return;
        h->w[0] = f[0];
        h->w[1] = f[1];
        h->saved = 1;
        coop_bone_hook(fn, to, w, n);
    } else if (h->saved && f[0] == COOP_ARM_LDR_PC_NEXT && f[1] == (u32)to) {
        f[0] = h->w[0];
        f[1] = h->w[1];
        DC_FlushRange((const void *)f, 8);
        IC_InvalidateRange((void *)f, 8);
    }
}
#define COOP_BO_SET(k, fn, to, w, n, bit) coop_bone_set(&s_bones_hook[k], (void *)(fn), (void *)(to), (w), (n), !(g_coop_perf_ab & (bit)))
#else
#define COOP_BO_SET(k, fn, to, w, n, bit) coop_bone_hook((void *)(fn), (void *)(to), (w), (n))
#endif
#define COOP_AB_BONES_BCA      0x20 /* g_coop_perf_ab (the lab's): these off */
#define COOP_AB_BONES_ROTATION 0x40
/* every frame (coop_actor_hooks); a hooked function is left as it is */
extern "C" void coop_bones_tick(void) {
#if COOP_DEBUG
    s_bones_bca_on = !(g_coop_perf_ab & COOP_AB_BONES_BCA);
    s_bones_rotation_on = !(g_coop_perf_ab & COOP_AB_BONES_ROTATION);
#endif
#if COOP_OPT_BCA_FUSE
    COOP_BO_SET(0, _Z15bca_sample_boneP13BcaHeaderViewP12BcaTrackViewiP9JointPose, &coop_bca_sample, s_bones_w_sample,
                sizeof(s_bones_w_sample) / sizeof(s_bones_w_sample[0]), 32);
#endif
#if COOP_OPT_BONE_TREE || COOP_OPT_ROT_TR
    s_bone_rotation_0 = FX_SinCosTable_[0] == 0 && FX_SinCosTable_[1] == 4096;
#endif
#if COOP_OPT_ROT_TR
    COOP_BO_SET(1, _Z36matrix4_x3_from_rotation_translationP6Mat4x3iiiiii, &coop_bone_rotation_fn, 0, 0, 64);
#endif
#if COOP_OPT_BONE_TREE
    COOP_BO_SET(2, _ZN10ModelParts16sample_bone_treeEP7BMDBoneP7BCAFilei, &coop_bone_sample_tree, 0, 0, 16);
    COOP_BO_SET(3, _ZN10ModelParts17compose_bone_treeEP7BMDBone, &coop_bone_compose_tree, 0, 0, 16);
#endif
}
