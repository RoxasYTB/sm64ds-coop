/* sm64ds-coop: the draw path's geometry commands, fewer for the same
   picture (a mods/extra file: no retail slot). Rendering only: nothing here
   reads or writes the game's state, so the lockstep is untouched.

   ModelParts::draw_display_list (Render's display-list submitter, every
   bone of every model drawn) builds each bone's two matrices this way:

       MTX_MODE   position & vector
       IDENTITY                          pos = vec = I
       MULT_3x3   render                 pos = vec = R33
       MULT_3x3   bone                   pos = vec = B33 x R33
       MTX_MODE   position
       LOAD_4x3   render                 pos = R
       SCALE      scale (if any)         pos = S x R
       MULT_4x3   bone                   pos = B x S x R
       SCALE      renderScale            pos = s x B x S x R
       STORE      j                      (both matrices)

   The vector matrix only ever lights normals through its 3x3 block, and
   the 3x3 block of B x R is B33 x R33 (a 4x3 matrix's last column is 0).
   SCALE leaves the vector matrix alone, even in position & vector mode. So
   for a bone without scale (whose vector matrix is the bone's own rows) the
   same two matrices come from

       MTX_MODE   position & vector
       LOAD_4x3   render                 pos = vec = R
       SCALE      scale (if any)         pos = S x R
       MULT_4x3   bone                   pos = B x S x R,  vec33 = B33 x R33
       SCALE      renderScale            pos = s x B x S x R
       STORE      j

   21 command words and about 90 geometry-engine cycles fewer per bone, two
   G3_MultMtx33 calls fewer on the CPU. The products are the same sums of
   the same terms (the added terms are 0, and x I is exact in fixed point),
   so the stored matrices are the same bit for bit. A scaled bone (its
   vector matrix built from matrix3_x3_normalize_rows's normalized rows) keeps the
   retail sequence. The geometry engine is left in position mode, as retail
   leaves it.

   Its switch: COOP_OPT_DRAW_DL (0: retail's function, not hooked). The
   texture-matrix memo (COOP_OPT_TEX_MTX) was measured and dropped (no gain,
   docs/perf-cpu.md). */
#pragma define_section ITCM ".itcm" ".itcm.bss" abs32 RWX
#include "base_types.h"
#include "coop.h"
#include "engine/model/model_base.h"
#include "engine/model/model_file.h"
#include "nitro/gx/gx_3d_immediate.h"
#include "nitro/gx/gx_3d_immediate_commands.h"
#include "nitro/hw/io_registers.h"
#include "nitro/os/os_cache_ops.h"

#ifndef COOP_OPT_DRAW_DL
#define COOP_OPT_DRAW_DL 1 /* draw_display_list's short sequence */
#endif

extern "C" {
void G3_MultMtx33(void *m);
void G3_LoadMtx43(void *m);
void G3_MultMtx43(void *m);
void G3_LoadTexMtxEnv(int *m);
void MTX_Concat33(void *a, void *b, void *dst);
void MTX_Copy33To44_(void *a, void *b);
void matrix3_x3_normalize_rows(void *src, void *dst); /* a scaled bone's rows, normalized */
void MI_SendGXCommand(unsigned int dma, const void *src, unsigned int size);
}
extern void *g_model_render_matrix; /* the model's render matrix (4x3) */
extern int g_model_render_scale;   /* the model's render scale */
extern u8 g_tex_coord_gen_mode;    /* the bound material's texgen mode */
extern s16 g_tex_gen_scale_s;   /* its texture's half width */
extern s16 g_tex_gen_scale_t;   /* its texture's half height, negated */

#ifndef COOP_DRAW_VERIFY
#define COOP_DRAW_VERIFY 0 /* 1 (lab): each short sequence's clip and vector
                              matrices read back and compared with retail's (log 271) */
#endif
#if COOP_DRAW_VERIFY
static u32 s_draw_n, s_draw_bad;
/* the geometry engine idle, its current clip (4x4) and vector (3x3) matrices */
static void coop_draw_read(u32 *m) {
    int k;
    while (REG_GXSTAT & REG_G3X_GXSTAT_B_MASK)
        ;
    for (k = 0; k < 16; k++)
        m[k] = ((volatile u32 *)REG_CLIPMTX_RESULT_ADDR)[k];
    for (k = 0; k < 9; k++)
        m[16 + k] = ((volatile u32 *)REG_VECMTX_RESULT_ADDR)[k];
}
extern "C" void coop_draw_verify_tick(void) {
    static u16 fr;
    if (++fr >= 256) {
        fr = 0;
        coop_log(271, (int)s_draw_n, (int)s_draw_bad, 0);
        s_draw_n = 0;
    }
}
#endif

/* draw_display_list's records (display_list_groups[index]) */
struct CoopDisplayListPart {
    int count; /* bones */
    u8 *cmd;   /* each one's transform id, 0xff: none */
    u32 dl_size;
    const void *dl;
};
struct CoopDisplayListGroup {
    int count;
    CoopDisplayListPart *parts;
};

#if COOP_LOG
extern "C" u32 g_coop_perf_ab; /* (lab, cmd 5: bit 0, retail's sequence for every bone; bit 2, no texture matrix kept) */
#define COOP_DRAW_OFF(b) (g_coop_perf_ab & (b))
#else
#define COOP_DRAW_OFF(b) 0
#endif
#define COOP_DRAW_RETAIL(bone) ((bone).scaled || COOP_DRAW_OFF(1))
#pragma section ITCM begin /* (dead, ITCM: hot code, out of main RAM: no heap; of the 2,560 usable bytes, B's 1,152 in lean (1,088 in release), this lot's 1,280, 128 left): every display list drawn */
extern "C" void coop_draw_display_list(ModelParts *mc, int index, const VecFx32 *scale) {
    s32 M[9];
    s32 N[16];
    const CoopDisplayListGroup *e = &((const CoopDisplayListGroup *)mc->model_file->display_list_groups)[index];
    const CoopDisplayListPart *part = e->parts;
    void *render = g_model_render_matrix;
    int rs = g_model_render_scale;
    void *last_mat = 0; /* retail's: kept from part to part */
    int i;

    for (i = 0; i < e->count; i++, part++) {
        const u8 *cmd = part->cmd;
        int j;
        for (j = 0; j < part->count; j++, cmd++) {
            int b = *cmd;
            int fp;
            void *part_mtx;
            if (b == 255)
                continue;
            fp = mc->model_file->transform_bone_map[b];
            part_mtx = &mc->transforms[fp];
            G3_MtxMode(GX_MTXMODE_POSITION_VECTOR);
            if (COOP_DRAW_RETAIL(mc->bones[fp])) {
                /* retail */
                G3_Identity();
                G3_MultMtx33(render);
                if (mc->bones[fp].scaled) {
                    matrix3_x3_normalize_rows(part_mtx, M);
                    G3_MultMtx33(M);
                    last_mat = M;
                } else {
                    G3_MultMtx33(part_mtx);
                    last_mat = part_mtx;
                }
                G3_MtxMode(GX_MTXMODE_POSITION);
                G3_LoadMtx43(render);
                if (scale)
                    G3_Scale(scale->x, scale->y, scale->z);
                G3_MultMtx43(part_mtx);
            } else {
                G3_LoadMtx43(render);
                if (scale)
                    G3_Scale(scale->x, scale->y, scale->z);
                G3_MultMtx43(part_mtx);
                last_mat = part_mtx;
                G3_MtxMode(GX_MTXMODE_POSITION);
#if COOP_DRAW_VERIFY
                {
                    u32 a[25], r[25];
                    int k;
                    coop_draw_read(a);
                    G3_MtxMode(GX_MTXMODE_POSITION_VECTOR);
                    G3_Identity();
                    G3_MultMtx33(render);
                    G3_MultMtx33(part_mtx);
                    G3_MtxMode(GX_MTXMODE_POSITION);
                    G3_LoadMtx43(render);
                    if (scale)
                        G3_Scale(scale->x, scale->y, scale->z);
                    G3_MultMtx43(part_mtx);
                    coop_draw_read(r);
                    for (k = 0; k < 25; k++)
                        if (a[k] != r[k])
                            break;
                    s_draw_n++;
                    if (k < 25)
                        s_draw_bad++;
                }
#endif
            }
            G3_Scale(rs, rs, rs);
            G3_StoreMtx(j);
        }

        if (g_tex_coord_gen_mode == 2) {
            int sx, sy;
            MTX_Concat33(last_mat, render, M);
            MTX_Copy33To44_(M, N);
            sx = g_tex_gen_scale_s;
            N[0] = M[0] * sx;
            N[4] = M[3] * sx;
            N[8] = M[6] * sx;
            sy = g_tex_gen_scale_t;
            N[1] = M[1] * sy;
            N[5] = M[4] * sy;
            N[9] = M[7] * sy;
            G3_LoadTexMtxEnv(N);
            G3_StoreMtx(0);
        }

        MI_SendGXCommand(3, part->dl, part->dl_size);
    }
}
#pragma section ITCM end

/* ---- the hooks ---- */
extern "C" char _ZN10ModelParts17draw_display_listEiPK7VecFx32[]; /* draw_display_list */
static const u32 s_draw_wdl[] = {COOP_ARM_PUSH_R4_R11_LR, 0xe24dd08cu, 0xe1a0a000u, 0xe59a0000u, 0xe1a09002u, 0xe5903010u};
/* fn's first words, if they are retail's w: a jump to `to` (ldr pc, [pc, #-4]) */
static void coop_draw_hook(void *fn, void *to, const u32 *w, int n) {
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
/* every frame (coop_actor_hooks) */
extern "C" void coop_draw_tick(void) {
#if COOP_DRAW_VERIFY
    coop_draw_verify_tick();
#endif
#if COOP_OPT_DRAW_DL
    coop_draw_hook(_ZN10ModelParts17draw_display_listEiPK7VecFx32, (void *)&coop_draw_display_list, s_draw_wdl, 6);
#endif
}
