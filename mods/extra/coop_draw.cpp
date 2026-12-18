/* sm64ds-coop: the draw path's geometry commands, fewer for the same
   picture (a mods/extra file: no retail slot). Rendering only: nothing here
   reads or writes the game's state, so the lockstep is untouched.

   ModelComponents::DrawDisplayList (Render's display-list submitter, every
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
   vector matrix built from Matrix3x3_NormalizeRows's normalized rows) keeps the
   retail sequence. The geometry engine is left in position mode, as retail
   leaves it.

   ModelComponents::BindMaterial (BindMaterial: Render calls it before each
   display list) builds a TEXCOORD material's texture matrix from its SRT:
   a sine, a cosine, 4 products and 2 divisions per draw, for a matrix that
   changes only with the material (a scrolling texture, each frame). Each
   material's last inputs and matrix are kept (sTex, by its record's
   address): the same inputs, the kept words. Rendering only as well.

   Each one has its switch (COOP_OPT_DRAW_DL, COOP_OPT_TEX_MTX: 0, retail's
   function, not hooked). */
#include "types.h"
#include "coop.h"
#include "dExtModel_c.h"
#include "BMD_File.h"
#include "nitro/gx/g3imm.h"
#include "nitro/gx/g3imm_cmd.h"
#include "nitro/fx/fx_trig.h"
#include "nitro/hw/registers.h"
#include "nitro/os/cache.h"
#include "Heap.h"

#ifndef COOP_OPT_DRAW_DL
#define COOP_OPT_DRAW_DL 1 /* DrawDisplayList's short sequence */
#endif
#ifndef COOP_OPT_TEX_MTX
#define COOP_OPT_TEX_MTX 0 /* (18/12 A/B: no gain) BindMaterial's texture matrices kept */
#endif

extern "C" {
void G3_MultMtx33(void *m);
void G3_LoadMtx43(void *m);
void G3_MultMtx43(void *m);
void G3_LoadTexMtxEnv(int *m);
void MTX_Concat33(void *a, void *b, void *dst);
void MTX_Copy33To44_(void *a, void *b);
void Matrix3x3_NormalizeRows(void *src, void *dst); /* a scaled bone's rows, normalized */
void MI_SendGXCommand(unsigned int dma, const void *src, unsigned int size);
}
extern void *gModelRenderMatrix; /* the model's render matrix (4x3) */
extern int gModelRenderScale;   /* the model's render scale */
extern u8 gTexCoordGenMode;    /* the bound material's texgen mode */
extern s16 gTexGenScaleS;   /* its texture's half width */
extern s16 gTexGenScaleT;   /* its texture's half height, negated */

#ifndef COOP_DRAW_VERIFY
#define COOP_DRAW_VERIFY 0 /* 1 (lab): each short sequence's clip and vector
                              matrices read back and compared with retail's (log 271) */
#endif
#if COOP_DRAW_VERIFY
static u32 sDrawN, sDrawBad;
/* the geometry engine idle, its current clip (4x4) and vector (3x3) matrices */
static void Coop_DrawRead(u32 *m) {
    int k;
    while (*(volatile u32 *)0x04000600 & (1u << 27))
        ;
    for (k = 0; k < 16; k++)
        m[k] = ((volatile u32 *)0x04000640)[k];
    for (k = 0; k < 9; k++)
        m[16 + k] = ((volatile u32 *)0x04000680)[k];
}
extern "C" void Coop_DrawVerifyTick(void) {
    static u16 fr;
    if (++fr >= 256) {
        fr = 0;
        Coop_Log(271, (int)sDrawN, (int)sDrawBad, 0);
        sDrawN = 0;
    }
}
#endif

/* DrawDisplayList's records (displayListGroups[index]) */
struct CoopDlPart {
    int count; /* bones */
    u8 *cmd;   /* each one's transform id, 0xff: none */
    u32 dlSize;
    const void *dl;
};
struct CoopDlGroup {
    int count;
    CoopDlPart *parts;
};

#if COOP_LOG
extern "C" u32 gCoopPerfAB; /* (lab, cmd 5: bit 0, retail's sequence for every bone; bit 2, no texture matrix kept) */
#define COOP_DRAW_OFF(b) (gCoopPerfAB & (b))
#else
#define COOP_DRAW_OFF(b) 0
#endif
#define COOP_DRAW_RETAIL(bone) ((bone).scaled || COOP_DRAW_OFF(1))
extern "C" void Coop_DrawDL(ModelComponents *mc, int index, const VecFx32 *scale) {
    s32 M[9];
    s32 N[16];
    const CoopDlGroup *e = &((const CoopDlGroup *)mc->modelFile->displayListGroups)[index];
    const CoopDlPart *part = e->parts;
    void *render = gModelRenderMatrix;
    int rs = gModelRenderScale;
    void *lastMat = 0; /* retail's: kept from part to part */
    int i;

    for (i = 0; i < e->count; i++, part++) {
        const u8 *cmd = part->cmd;
        int j;
        for (j = 0; j < part->count; j++, cmd++) {
            int b = *cmd;
            int fp;
            void *partMtx;
            if (b == 0xff)
                continue;
            fp = mc->modelFile->transformBoneMap[b];
            partMtx = &mc->transforms[fp];
            G3_MtxMode(GX_MTXMODE_POSITION_VECTOR);
            if (COOP_DRAW_RETAIL(mc->bones[fp])) {
                /* retail */
                G3_Identity();
                G3_MultMtx33(render);
                if (mc->bones[fp].scaled) {
                    Matrix3x3_NormalizeRows(partMtx, M);
                    G3_MultMtx33(M);
                    lastMat = M;
                } else {
                    G3_MultMtx33(partMtx);
                    lastMat = partMtx;
                }
                G3_MtxMode(GX_MTXMODE_POSITION);
                G3_LoadMtx43(render);
                if (scale)
                    G3_Scale(scale->x, scale->y, scale->z);
                G3_MultMtx43(partMtx);
            } else {
                G3_LoadMtx43(render);
                if (scale)
                    G3_Scale(scale->x, scale->y, scale->z);
                G3_MultMtx43(partMtx);
                lastMat = partMtx;
                G3_MtxMode(GX_MTXMODE_POSITION);
#if COOP_DRAW_VERIFY
                {
                    u32 a[25], r[25];
                    int k;
                    Coop_DrawRead(a);
                    G3_MtxMode(GX_MTXMODE_POSITION_VECTOR);
                    G3_Identity();
                    G3_MultMtx33(render);
                    G3_MultMtx33(partMtx);
                    G3_MtxMode(GX_MTXMODE_POSITION);
                    G3_LoadMtx43(render);
                    if (scale)
                        G3_Scale(scale->x, scale->y, scale->z);
                    G3_MultMtx43(partMtx);
                    Coop_DrawRead(r);
                    for (k = 0; k < 25; k++)
                        if (a[k] != r[k])
                            break;
                    sDrawN++;
                    if (k < 25)
                        sDrawBad++;
                }
#endif
            }
            G3_Scale(rs, rs, rs);
            G3_StoreMtx(j);
        }

        if (gTexCoordGenMode == 2) {
            int sx, sy;
            MTX_Concat33(lastMat, render, M);
            MTX_Copy33To44_(M, N);
            sx = gTexGenScaleS;
            N[0] = M[0] * sx;
            N[4] = M[3] * sx;
            N[8] = M[6] * sx;
            sy = gTexGenScaleT;
            N[1] = M[1] * sy;
            N[5] = M[4] * sy;
            N[9] = M[7] * sy;
            G3_LoadTexMtxEnv(N);
            G3_StoreMtx(0);
        }

        MI_SendGXCommand(3, part->dl, part->dlSize);
    }
}

/* ---- BindMaterial (BindMaterial) ---- */
/* its runtime material record (0x30 bytes, ModelComponents::materials) */
struct CoopMat {
    u32 textureId;
    u32 paletteId;
    fx32 texScaleS;
    fx32 texScaleT;
    u16 texRotation;
    u16 pad_12;
    fx32 texTransS;
    fx32 texTransT;
    u32 texImageParam;
    u32 texPlttBase;
    u32 polygonAttr;
    u32 difAmb;
    u32 speEmi;
};
/* a material's last TEXCOORD inputs and its matrix's 6 words not 0 */
struct CoopTexSlot {
    const CoopMat *mat; /* 0: free */
    fx32 scaleS, scaleT, transS, transT;
    u16 rot, width, height, pad;
    s32 m[6]; /* r[0].x r[0].y r[1].x r[1].y r[3].x r[3].y */
};
#define COOP_TEX_SLOTS 64 /* (a power of 2) */
static CoopTexSlot *sTex; /* from Coop_ExHeap (none: computed each time) */
static const s16 sTexHalf[8] = {4, 8, 16, 32, 64, 128, 256, 512}; /* (retail's sTextureHalfSizes) */

/* retail's texture matrix, its words not 0 into m */
static void Coop_TexCalc(const CoopMat *mat, int width, int height, s32 *m) {
    s16 sin = FX_SinIdx((u16)(mat->texRotation << 4) >> 4);
    s16 cos = FX_CosIdx((u16)(mat->texRotation << 4) >> 4);
    int sSin = (int)(((s64)mat->texScaleS * sin) >> 12);
    int sCos = (int)(((s64)mat->texScaleS * cos) >> 12);
    int tSin = (int)(((s64)mat->texScaleT * sin) >> 12);
    int tCos = (int)(((s64)mat->texScaleT * cos) >> 12);
    m[0] = sCos;
    m[1] = tSin * -height / width;
    m[2] = sSin * width / height;
    m[3] = tCos;
    m[4] = width * (mat->texScaleS - (sSin + sCos)) * 8 - width * (int)(((s64)mat->texScaleS * mat->texTransS) >> 8);
    m[5] = height * (tSin - tCos - mat->texScaleT + 0x2000) * 8 + height * (int)(((s64)mat->texScaleT * mat->texTransT) >> 8);
}
static void Coop_TexMtx(const CoopMat *mat, const BMD_Texture *tex, s32 *mtx) {
    int width = tex->width, height = tex->height, k;
    s32 m[6];
    CoopTexSlot *t = 0;
    if (sTex != 0 && !COOP_DRAW_OFF(4)) {
        t = &sTex[((u32)mat >> 4 ^ (u32)mat >> 10) & (COOP_TEX_SLOTS - 1)];
        if (t->mat == mat && t->scaleS == mat->texScaleS && t->scaleT == mat->texScaleT &&
            t->transS == mat->texTransS && t->transT == mat->texTransT && t->rot == mat->texRotation &&
            t->width == width && t->height == height) {
            for (k = 0; k < 6; k++)
                m[k] = t->m[k];
        } else {
            Coop_TexCalc(mat, width, height, m);
            t->mat = mat;
            t->scaleS = mat->texScaleS;
            t->scaleT = mat->texScaleT;
            t->transS = mat->texTransS;
            t->transT = mat->texTransT;
            t->rot = mat->texRotation;
            t->width = (u16)width;
            t->height = (u16)height;
            for (k = 0; k < 6; k++)
                t->m[k] = m[k];
        }
    } else {
        Coop_TexCalc(mat, width, height, m);
    }
    for (k = 0; k < 12; k++)
        mtx[k] = 0;
    mtx[0] = m[0];
    mtx[1] = m[1];
    mtx[3] = m[2];
    mtx[4] = m[3];
    mtx[9] = m[4];
    mtx[10] = m[5];
}
/* BindMaterial's body, the matrix from Coop_TexMtx */
extern "C" void Coop_BindMat(ModelComponents *mc, int idx) {
    const CoopMat *mat = &((const CoopMat *)mc->materials)[idx];
    u32 texImageParam;
    REG_POLYGON_ATTR = mat->polygonAttr;
    REG_DIF_AMB = mat->difAmb;
    REG_SPE_EMI = mat->speEmi;
    reg_G3_TEXPLTT_BASE = mat->texPlttBase;
    texImageParam = mat->texImageParam;
    reg_G3_TEXIMAGE_PARAM = texImageParam;
    gTexCoordGenMode = (u8)(texImageParam >> 30);
    switch (gTexCoordGenMode) {
    case GX_TEXGEN_TEXCOORD: {
        s32 mtx[12];
        G3_MtxMode(GX_MTXMODE_TEXTURE);
        Coop_TexMtx(mat, &mc->modelFile->textures[mat->textureId], mtx);
        G3_LoadMtx43(mtx);
        break;
    }
    case GX_TEXGEN_NORMAL:
        gTexGenScaleS = sTexHalf[(texImageParam >> 20) & 7];
        gTexGenScaleT = -sTexHalf[(texImageParam >> 23) & 7];
        G3_TexCoord(mat->texTransS, mat->texTransT);
        break;
    }
}

/* ---- the hooks ---- */
extern "C" mHeap::Heap_t *Coop_ExHeap(void); /* coop_anim.cpp: the ARM7 arena's heap */
extern "C" char _ZN15ModelComponents15DrawDisplayListEiPK7VecFx32[]; /* DrawDisplayList */
extern "C" char _ZN15ModelComponents12BindMaterialEi[];           /* BindMaterial */
static const u32 sDrawWDL[] = {0xe92d4ff0u, 0xe24dd08cu, 0xe1a0a000u, 0xe59a0000u, 0xe1a09002u, 0xe5903010u};
static const u32 sDrawWMat[] = {0xe92d47f0u, 0xe24dd040u, 0xe5903004u, 0xe3a02030u, 0xe0273291u, 0xe5973024u};
/* fn's first words, if they are retail's w: a jump to `to` (ldr pc, [pc, #-4]) */
static void Coop_DrawHook(void *fn, void *to, const u32 *w, int n) {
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
/* every frame (Coop_ActorHooks) */
extern "C" void Coop_DrawTick(void) {
#if COOP_DRAW_VERIFY
    Coop_DrawVerifyTick();
#endif
#if COOP_OPT_DRAW_DL
    Coop_DrawHook(_ZN15ModelComponents15DrawDisplayListEiPK7VecFx32, (void *)&Coop_DrawDL, sDrawWDL, 6);
#endif
#if COOP_OPT_TEX_MTX
    if (sTex == 0) {
        mHeap::Heap_t *x = Coop_ExHeap();
        u32 size = COOP_TEX_SLOTS * sizeof(CoopTexSlot), i;
        u8 *p;
        if (x != 0 && x->VMaxAllocatableSize() >= size + 0x10000 && (p = (u8 *)x->VAllocate(size, 4)) != 0) {
            for (i = 0; i < size; i++)
                p[i] = 0;
            sTex = (CoopTexSlot *)p;
        }
    }
    Coop_DrawHook(_ZN15ModelComponents12BindMaterialEi, (void *)&Coop_BindMat, sDrawWMat, 6);
#endif
}
