/* sm64ds-coop: results kept from one frame to the next where retail
   computes the same thing again (a mods/extra file: no retail slot). Each
   memo is keyed on every input word of a pure function, so a hit hands back
   the very words the function would write: the game's state is the same bit
   for bit, with or without the memo (lockstep untouched).

   dBgW_KcMbg::Transform (a moving mesh's collider, every frame of every
   platform, elevator, rotating floor...) inverts three matrices with
   MTX_Inverse43: the previous frame's matrix (invMat), the new rotation
   (invRotMat) and the new scaled matrix (invScaledMat). A mesh at rest asks
   for the same three inverses frame after frame, and a moving one of scale
   1.0 asks for the inverse of last frame's matrix, which last frame's third
   inverse already computed (the scaled matrix is the matrix then). The three
   calls in Transform's body go to Coop_MbgInvMat / Coop_MbgInvRot /
   Coop_MbgInvScaled instead: each looks for its input among the mesh's
   last three inputs (its slot in sMbgInv, by the mesh's address) and copies
   the kept result, else runs MTX_Inverse43 and keeps both.

   MTX_Inverse43 reads only its 12 input words and writes its 12 output
   words and the hardware divider: FX_InvAsync(det), the divider's last
   state, which a reader of a division started before the call would see. A
   hit starts that same division again (det kept with the result), so the
   divider ends as retail leaves it. A singular matrix (no inverse: the call
   returns -1, leaves the output and the divider) is never kept. */
#include "types.h"
#include "coop.h"
#include "Heap.h"
#include "dBgW_KcMbg.h"
#include "nitro/fx/fx_mtx43.h"
#include "nitro/os/cache.h"
#include "nitro/fx/fx_cp.h"
#include "nitro/hw/registers.h"

extern "C" mHeap::Heap_t *Coop_ExHeap(void); /* coop_anim.cpp: the ARM7 arena's heap */

extern "C" char _ZN10dBgW_KcMbg9TransformERK9Matrix4x3s[]; /* dBgW_KcMbg::Transform */
extern "C" char _ZN10dBgW_KcMbg9Virtual08Ev[];              /* the function after it */

enum { COOP_MBG_INV_MAT, COOP_MBG_INV_ROT, COOP_MBG_INV_SCALED, COOP_MBG_INV_N };
#define COOP_MBG_SLOTS 32 /* meshes kept at once (a power of 2) */

struct CoopInvEntry {
    s32 in[12];
    s32 out[12];
    s32 det; /* the divider's denominator (FX_InvAsync) */
};
struct CoopInvSlot {
    const dBgW_KcMbg *mesh; /* 0: free */
    u32 valid;              /* bit k: entry k holds an input and its inverse */
    CoopInvEntry e[COOP_MBG_INV_N];
};
#if COOP_LOG
/* (lab, cmd 5) bit 0: coop_draw.cpp's short sequence off, bit 1: this memo
   off, bit 8: log 272 (F, the state's hash) every 30 frames. The same saved
   state run with and without: the cost of each, and the same hashes */
extern "C" u32 gCoopPerfAB;
u32 gCoopPerfAB;
#define COOP_PERF_OFF(b) (gCoopPerfAB & (b))
#else
#define COOP_PERF_OFF(b) 0
#endif
#ifndef COOP_OPT_MBG_MEMO
#define COOP_OPT_MBG_MEMO 1 /* 0: Transform's three calls left to MTX_Inverse43 (not patched) */
#endif
#ifndef COOP_MEMO_VERIFY
#define COOP_MEMO_VERIFY 0 /* 1 (lab): every hit computed again and compared, log 270 every 256 frames */
#endif
#if COOP_LOG
static u32 sMbgHit, sMbgMiss, sMbgBad; /* (log 270) */
#endif
static CoopInvSlot *sMbgInv; /* COOP_MBG_SLOTS of them, from Coop_ExHeap (none: no memo) */
static u8 sMbgPatched;       /* 1 Transform's calls go here, 2 not this body (left alone) */

static inline int Coop_Same12(const s32 *a, const s32 *b) {
    int i;
    for (i = 0; i < 12; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}
static inline void Coop_Copy12(s32 *dst, const s32 *src) {
    int i;
    for (i = 0; i < 12; i++)
        dst[i] = src[i];
}
static CoopInvSlot *Coop_MbgSlot(const dBgW_KcMbg *mesh) {
    CoopInvSlot *s = &sMbgInv[((u32)mesh >> 3 ^ (u32)mesh >> 9) & (COOP_MBG_SLOTS - 1)];
    if (s->mesh != mesh) {
        s->mesh = mesh;
        s->valid = 0;
    }
    return s;
}
/* MTX_Inverse43(src, dst) for entry `self` of the mesh; `also`: the other
   entry whose input may be this one (-1 none) */
static void Coop_MbgHit(const s32 *src, const CoopInvEntry *kept) {
#if COOP_MEMO_VERIFY
    s32 in[12], out[12];
    int i;
    for (i = 0; i < 12; i++)
        in[i] = src[i];
    if (MTX_Inverse43((const MtxFx43 *)in, (MtxFx43 *)out) != 0 || !Coop_Same12(out, kept->out) ||
        *(volatile s32 *)REG_DIV_DENOM_ADDR != kept->det)
        sMbgBad++;
#else
    (void)src;
#endif
    FX_InvAsync(kept->det); /* (the divider as retail's call leaves it) */
#if COOP_LOG
    sMbgHit++;
#endif
}
static int Coop_MbgInv(const dBgW_KcMbg *mesh, int self, int also, const s32 *src, s32 *dst) {
    CoopInvSlot *s;
    int r;
    if (sMbgInv == 0 || COOP_PERF_OFF(2))
        return MTX_Inverse43((const MtxFx43 *)src, (MtxFx43 *)dst);
    s = Coop_MbgSlot(mesh);
    if ((s->valid >> self & 1) && Coop_Same12(src, s->e[self].in)) {
        Coop_MbgHit(src, &s->e[self]);
        Coop_Copy12(dst, s->e[self].out);
        return 0;
    }
    if (also >= 0 && (s->valid >> also & 1) && Coop_Same12(src, s->e[also].in)) {
        Coop_MbgHit(src, &s->e[also]);
        Coop_Copy12(s->e[self].in, src);
        Coop_Copy12(dst, s->e[also].out);
        Coop_Copy12(s->e[self].out, dst);
        s->e[self].det = s->e[also].det;
        s->valid |= 1u << self;
        return 0;
    }
#if COOP_LOG
    sMbgMiss++;
#endif
    Coop_Copy12(s->e[self].in, src); /* (src may be dst: kept before) */
    r = MTX_Inverse43((const MtxFx43 *)src, (MtxFx43 *)dst);
    if (r == 0) {
        Coop_Copy12(s->e[self].out, dst);
        s->e[self].det = *(volatile s32 *)REG_DIV_DENOM_ADDR;
        s->valid |= 1u << self;
    } else {
        s->valid &= ~(1u << self);
    }
    return r;
}
#define COOP_OFS(f) ((u32) & ((dBgW_KcMbg *)0)->f)
/* the three calls, by the field they invert in place (dst gives the mesh) */
extern "C" int Coop_MbgInvMat(const s32 *src, s32 *dst) {
    const dBgW_KcMbg *m = (const dBgW_KcMbg *)((const u8 *)dst - COOP_OFS(invMat));
    return Coop_MbgInv(m, COOP_MBG_INV_MAT, COOP_MBG_INV_SCALED, src, dst);
}
extern "C" int Coop_MbgInvRot(const s32 *src, s32 *dst) {
    const dBgW_KcMbg *m = (const dBgW_KcMbg *)((const u8 *)dst - COOP_OFS(invRotMat));
    return Coop_MbgInv(m, COOP_MBG_INV_ROT, -1, src, dst);
}
extern "C" int Coop_MbgInvScaled(const s32 *src, s32 *dst) {
    const dBgW_KcMbg *m = (const dBgW_KcMbg *)((const u8 *)dst - COOP_OFS(invScaledMat));
    return Coop_MbgInv(m, COOP_MBG_INV_SCALED, COOP_MBG_INV_MAT, src, dst);
}

/* ARM BL (cond AL) at `at`: its target, 0 if not a BL */
static u32 Coop_BlTarget(u32 at, u32 w) {
    if ((w & 0xff000000u) != 0xeb000000u)
        return 0;
    return at + 8 + ((u32)((s32)(w << 8) >> 6));
}
static u32 Coop_Bl(u32 at, u32 to) {
    return 0xeb000000u | (((to - (at + 8)) >> 2) & 0xffffffu);
}
/* Transform's body, up to the next function: exactly three BLs to
   MTX_Inverse43 (invMat, invRotMat, invScaledMat, in that order), each after
   the copy into the field it inverts; any other shape is left alone */
static void Coop_MbgPatch(void) {
    volatile u32 *f = (volatile u32 *)_ZN10dBgW_KcMbg9TransformERK9Matrix4x3s;
    u32 start = (u32)f, end = (u32)_ZN10dBgW_KcMbg9Virtual08Ev, at[3];
    static void *const to[3] = {(void *)&Coop_MbgInvMat, (void *)&Coop_MbgInvRot, (void *)&Coop_MbgInvScaled};
    int n = 0, i;
    if (end <= start || end - start > 0x400) {
        sMbgPatched = 2;
        return;
    }
    for (i = 0; start + 4 * i < end; i++) {
        u32 a = start + 4 * i, t = Coop_BlTarget(a, f[i]);
        if (t == (u32)&MTX_Inverse43) {
            if (n == 3) {
                sMbgPatched = 2;
                return;
            }
            at[n++] = a;
        } else if (t == (u32)&Coop_MbgInvMat || t == (u32)&Coop_MbgInvRot || t == (u32)&Coop_MbgInvScaled) {
            sMbgPatched = 1; /* (done already) */
            return;
        }
    }
    if (n != 3) {
        sMbgPatched = 2;
        return;
    }
    for (i = 0; i < 3; i++) {
        volatile u32 *w = (volatile u32 *)at[i];
        *w = Coop_Bl(at[i], (u32)to[i]);
        DC_FlushRange((const void *)w, 4);
        IC_InvalidateRange((void *)w, 4);
    }
    sMbgPatched = 1;
}

/* every frame (Coop_ActorHooks): the memo's room once the ARM7 arena's heap
   is there, then the patch */
extern "C" void Coop_MemoTick(void) {
#if COOP_LOG
    static u16 fr;
    if (++fr >= 256) {
        fr = 0;
        Coop_Log(270, (int)sMbgHit, (int)sMbgMiss, (int)sMbgBad * 10 + sMbgPatched);
        sMbgHit = sMbgMiss = 0;
    }
#endif
#if COOP_OPT_MBG_MEMO
    if (sMbgPatched != 0)
        return;
    if (sMbgInv == 0) {
        mHeap::Heap_t *x = Coop_ExHeap();
        u32 size = COOP_MBG_SLOTS * sizeof(CoopInvSlot);
        u8 *p;
        u32 i;
        if (x == 0 || x->VMaxAllocatableSize() < size + 0x10000)
            return; /* (later: the heap made, room in it) */
        p = (u8 *)x->VAllocate(size, 4);
        if (p == 0)
            return;
        for (i = 0; i < size; i++)
            p[i] = 0;
        sMbgInv = (CoopInvSlot *)p;
    }
    Coop_MbgPatch();
#endif
}
