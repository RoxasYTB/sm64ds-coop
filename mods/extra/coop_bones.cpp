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
}
