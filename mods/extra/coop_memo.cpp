/* sm64ds-coop: results kept from one frame to the next where retail
   computes the same thing again (a mods/extra file: no retail slot). Each
   memo is keyed on every input word of a pure function, so a hit hands back
   the very words the function would write: the game's state is the same bit
   for bit, with or without the memo (lockstep untouched).

   dBgW_KcMbg::transform (a moving mesh's collider, every frame of every
   platform, elevator, rotating floor...) inverts three matrices with
   MTX_Inverse43: the previous frame's matrix (inv_mat), the new rotation
   (inv_rot_mat) and the new scaled matrix (inv_scaled_mat). A mesh at rest asks
   for the same three inverses frame after frame, and a moving one of scale
   1.0 asks for the inverse of last frame's matrix, which last frame's third
   inverse already computed (the scaled matrix is the matrix then). The three
   calls in Transform's body go to coop_moving_mesh_inverse_mat / coop_moving_mesh_inverse_rotation /
   coop_moving_mesh_inverse_scaled instead: each looks for its input among the mesh's
   last three inputs (its slot in s_moving_mesh_inverse, by the mesh's address) and copies
   the kept result, else runs MTX_Inverse43 and keeps both.

   MTX_Inverse43 reads only its 12 input words and writes its 12 output
   words and the hardware divider: FX_InvAsync(det), the divider's last
   state, which a reader of a division started before the call would see. A
   hit starts that same division again (det kept with the result), so the
   divider ends as retail leaves it. A singular matrix (no inverse: the call
   returns -1, leaves the output and the divider) is never kept. */
#include "base_types.h"
#include "coop.h"
#include "engine/heap/heap_core.h"
#include "engine/collision/terrain_mesh_moving.h"
#include "nitro/fx/fx_matrix43.h"
#include "nitro/os/os_cache_ops.h"
#include "nitro/fx/fx_coprocessor.h"
#include "nitro/hw/io_registers.h"
#include "engine/file/shared_file_ref.h"
#include "nitro/mi/mi_memory_ops.h"
#include "nitro/os/os_cpu_mode.h"
#include "nitro/fs/fs_file_handle.h"

extern "C" mHeap::Heap_t *coop_ex_heap(void); /* coop_anim.cpp: the ARM7 arena's heap */

extern "C" char _ZN10dBgW_KcMbg9transformERK6Mat4x3s[]; /* dBgW_KcMbg::transform */
extern "C" char _ZN10dBgW_KcMbg11unused_hookEv[];              /* the function after it */

enum { COOP_MBG_INV_MAT, COOP_MBG_INV_ROT, COOP_MBG_INV_SCALED, COOP_MBG_INV_N };
#define COOP_MBG_SLOTS 32 /* meshes kept at once (a power of 2) */

struct CoopInverseEntry {
    s32 in[12];
    s32 out[12];
    s32 det; /* the divider's denominator (FX_InvAsync) */
};
struct CoopInverseSlot {
    const dBgW_KcMbg *mesh; /* 0: free */
    u32 valid;              /* bit k: entry k holds an input and its inverse */
    CoopInverseEntry e[COOP_MBG_INV_N];
};
#if COOP_LOG
/* (lab, cmd 5) bit 0: coop_draw.cpp's short sequence off, bit 1: this memo
   off, bit 2: coop_draw.cpp's texture matrices off, bit 3: the kept file
   copies off, bit 8: log 272 (F, the state's hash) every 30 frames. The same saved
   state run with and without: the cost of each, and the same hashes */
extern "C" u32 g_coop_perf_ab;
u32 g_coop_perf_ab;
#define COOP_PERF_OFF(b) (g_coop_perf_ab & (b))
#else
#define COOP_PERF_OFF(b) 0
#endif
#ifndef COOP_OPT_MBG_MEMO
#define COOP_OPT_MBG_MEMO 0 /* (18/12 A/B: a loss) 0: Transform's three calls left to MTX_Inverse43 (not patched) */
#endif
#ifndef COOP_MEMO_VERIFY
#define COOP_MEMO_VERIFY 0 /* 1 (lab): every hit computed again and compared, log 270 every 256 frames */
#endif
#if COOP_LOG
static u32 s_moving_mesh_hit, s_moving_mesh_miss, s_moving_mesh_bad; /* (log 270) */
#endif
static CoopInverseSlot *s_moving_mesh_inverse; /* COOP_MBG_SLOTS of them, from coop_ex_heap (none: no memo) */
static u8 s_moving_mesh_patched;       /* 1 Transform's calls go here, 2 not this body (left alone) */

static inline int coop_same_12(const s32 *a, const s32 *b) {
    int i;
    for (i = 0; i < 12; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}
static inline void coop_copy_12(s32 *dst, const s32 *src) {
    int i;
    for (i = 0; i < 12; i++)
        dst[i] = src[i];
}
static CoopInverseSlot *coop_moving_mesh_slot(const dBgW_KcMbg *mesh) {
    CoopInverseSlot *s = &s_moving_mesh_inverse[((u32)mesh >> 3 ^ (u32)mesh >> 9) & (COOP_MBG_SLOTS - 1)];
    if (s->mesh != mesh) {
        s->mesh = mesh;
        s->valid = 0;
    }
    return s;
}
/* MTX_Inverse43(src, dst) for entry `self` of the mesh; `also`: the other
   entry whose input may be this one (-1 none) */
static void coop_moving_mesh_hit(const s32 *src, const CoopInverseEntry *kept) {
#if COOP_MEMO_VERIFY
    s32 in[12], out[12];
    int i;
    for (i = 0; i < 12; i++)
        in[i] = src[i];
    if (MTX_Inverse43((const MtxFx43 *)in, (MtxFx43 *)out) != 0 || !coop_same_12(out, kept->out) ||
        *(volatile s32 *)REG_DIV_DENOM_ADDR != kept->det)
        s_moving_mesh_bad++;
#else
    (void)src;
#endif
    FX_InvAsync(kept->det); /* (the divider as retail's call leaves it) */
#if COOP_LOG
    s_moving_mesh_hit++;
#endif
}
static int coop_moving_mesh_inverse(const dBgW_KcMbg *mesh, int self, int also, const s32 *src, s32 *dst) {
    CoopInverseSlot *s;
    int r;
    if (s_moving_mesh_inverse == 0 || COOP_PERF_OFF(2))
        return MTX_Inverse43((const MtxFx43 *)src, (MtxFx43 *)dst);
    s = coop_moving_mesh_slot(mesh);
    if ((s->valid >> self & 1) && coop_same_12(src, s->e[self].in)) {
        coop_moving_mesh_hit(src, &s->e[self]);
        coop_copy_12(dst, s->e[self].out);
        return 0;
    }
    if (also >= 0 && (s->valid >> also & 1) && coop_same_12(src, s->e[also].in)) {
        coop_moving_mesh_hit(src, &s->e[also]);
        coop_copy_12(s->e[self].in, src);
        coop_copy_12(dst, s->e[also].out);
        coop_copy_12(s->e[self].out, dst);
        s->e[self].det = s->e[also].det;
        s->valid |= 1u << self;
        return 0;
    }
#if COOP_LOG
    s_moving_mesh_miss++;
#endif
    coop_copy_12(s->e[self].in, src); /* (src may be dst: kept before) */
    r = MTX_Inverse43((const MtxFx43 *)src, (MtxFx43 *)dst);
    if (r == 0) {
        coop_copy_12(s->e[self].out, dst);
        s->e[self].det = *(volatile s32 *)REG_DIV_DENOM_ADDR;
        s->valid |= 1u << self;
    } else {
        s->valid &= ~(1u << self);
    }
    return r;
}
#define COOP_OFS(f) ((u32) & ((dBgW_KcMbg *)0)->f)
/* the three calls, by the field they invert in place (dst gives the mesh) */
extern "C" int coop_moving_mesh_inverse_mat(const s32 *src, s32 *dst) {
    const dBgW_KcMbg *m = (const dBgW_KcMbg *)((const u8 *)dst - COOP_OFS(inv_mat));
    return coop_moving_mesh_inverse(m, COOP_MBG_INV_MAT, COOP_MBG_INV_SCALED, src, dst);
}
extern "C" int coop_moving_mesh_inverse_rotation(const s32 *src, s32 *dst) {
    const dBgW_KcMbg *m = (const dBgW_KcMbg *)((const u8 *)dst - COOP_OFS(inv_rot_mat));
    return coop_moving_mesh_inverse(m, COOP_MBG_INV_ROT, -1, src, dst);
}
extern "C" int coop_moving_mesh_inverse_scaled(const s32 *src, s32 *dst) {
    const dBgW_KcMbg *m = (const dBgW_KcMbg *)((const u8 *)dst - COOP_OFS(inv_scaled_mat));
    return coop_moving_mesh_inverse(m, COOP_MBG_INV_SCALED, COOP_MBG_INV_MAT, src, dst);
}

/* ARM BL (cond AL) at `at`: its target, 0 if not a BL */
static u32 coop_blob_target(u32 at, u32 w) {
    if ((w & COOP_ARM_OP_MASK) != COOP_ARM_BL)
        return 0;
    return at + 8 + ((u32)((s32)(w << 8) >> 6));
}
static u32 coop_blob(u32 at, u32 to) {
    return COOP_ARM_BL | (((to - (at + 8)) >> 2) & COOP_ARM_BRANCH_OFFSET);
}
/* Transform's body, up to the next function: exactly three BLs to
   MTX_Inverse43 (inv_mat, inv_rot_mat, inv_scaled_mat, in that order), each after
   the copy into the field it inverts; any other shape is left alone */
static void coop_moving_mesh_patch(void) {
    volatile u32 *f = (volatile u32 *)_ZN10dBgW_KcMbg9transformERK6Mat4x3s;
    u32 start = (u32)f, end = (u32)_ZN10dBgW_KcMbg11unused_hookEv, at[3];
    static void *const to[3] = {(void *)&coop_moving_mesh_inverse_mat, (void *)&coop_moving_mesh_inverse_rotation, (void *)&coop_moving_mesh_inverse_scaled};
    int n = 0, i;
    if (end <= start || end - start > 1024) {
        s_moving_mesh_patched = 2;
        return;
    }
    for (i = 0; start + 4 * i < end; i++) {
        u32 a = start + 4 * i, t = coop_blob_target(a, f[i]);
        if (t == (u32)&MTX_Inverse43) {
            if (n == 3) {
                s_moving_mesh_patched = 2;
                return;
            }
            at[n++] = a;
        } else if (t == (u32)&coop_moving_mesh_inverse_mat || t == (u32)&coop_moving_mesh_inverse_rotation || t == (u32)&coop_moving_mesh_inverse_scaled) {
            s_moving_mesh_patched = 1; /* (done already) */
            return;
        }
    }
    if (n != 3) {
        s_moving_mesh_patched = 2;
        return;
    }
    for (i = 0; i < 3; i++) {
        volatile u32 *w = (volatile u32 *)at[i];
        *w = coop_blob(at[i], (u32)to[i]);
        DC_FlushRange((const void *)w, 4);
        IC_InvalidateRange((void *)w, 4);
    }
    s_moving_mesh_patched = 1;
}

/* ---- SharedFileRef::load: a file's decompressed bytes kept (COOP_OPT_LZ_FILE) ----
   Every model, animation, texture... of an actor comes through Load when
   its first holder takes it, and goes when the last one lets go: an object
   spawned again (a coin's sparkle, a bullet, a respawned enemy) or a player
   animation coop_anim.cpp does not keep (over COOP_AN_MAX) is decompressed
   again, LZ16 at each load. A FAT file ID is one ROM file: its decompressed
   bytes are the same at every load. coop_file_load is Load's body, the same
   calls in the same order (the root heap's blocks as retail's, the card
   read as retail's), but for decompress_lz16(src, dst): the kept bytes of
   that file ID copied, else decompressed and kept. decompress_lz16 writes
   dst only (no divider, no square root, no RNG). The kept copies live in
   coop_ex_heap, at most COOP_LZ_BYTES, and only while it keeps COOP_LZ_ROOM
   free for the root's overflow (coop_anim_heap_alloc sheds them first). */
#ifndef COOP_OPT_LZ_FILE
#define COOP_OPT_LZ_FILE 0 /* (18/12 A/B: no gain standing) */
#endif
#define COOP_LZ_BYTES 0xc000 /* kept bytes, at most */
#define COOP_LZ_MAX 0x6000   /* a bigger file is not kept */
#define COOP_LZ_ROOM 0x18000 /* coop_ex_heap's largest free block left after a copy */
namespace Memory {
void *allocate(u32 size);
void *allocate(u32 size, int align);
void deallocate(void *ptr);
} // namespace Memory
extern "C" {
extern unsigned int g_last_used_file_id;
unsigned char *get_archived_file_data(unsigned int id); /* the file in a mounted archive, or 0 */
int is_lz77_tagged(const void *a);              /* LZ77-tagged */
unsigned int get_lz_decompressed_size(const void *p);     /* the LZ header's size */
void decompress_lz16(void *src, void *dst);
int open_game_file(void *file, unsigned int id); /* FS_OpenFileFast */
void unload_auto_mounted_archive(void);
int myFS_ReadFile(void *file, void *dst, int size);
}
struct CoopLzEntry {
    CoopLzEntry *next;
    u32 id, size, used;
    /* the bytes follow */
};
static CoopLzEntry *s_lz;
static u32 s_lz_bytes, s_lz_clock;
#if COOP_LOG
static u32 s_lz_hit, s_lz_miss; /* (log 273) */
#endif
/* every kept copy let go (the root's overflow needs the room): the count */
extern "C" int coop_lz_shed(void) {
    mHeap::Heap_t *x = coop_ex_heap();
    int n = 0;
    while (s_lz != 0) {
        CoopLzEntry *e = s_lz;
        s_lz = e->next;
        x->v_deallocate(e);
        n++;
    }
    s_lz_bytes = 0;
    return n;
}
static void coop_lz_drop(mHeap::Heap_t *x) { /* the copy unused longest */
    CoopLzEntry **pp, **old = 0;
    for (pp = &s_lz; *pp != 0; pp = &(*pp)->next)
        if (old == 0 || (*pp)->used < (*old)->used)
            old = pp;
    if (old != 0) {
        CoopLzEntry *e = *old;
        *old = e->next;
        s_lz_bytes -= e->size;
        x->v_deallocate(e);
    }
}
/* decompress_lz16(src, dst) for file `id` of `size` bytes */
static void coop_lz_load(u32 id, u32 size, void *src, void *dst) {
    mHeap::Heap_t *x = coop_ex_heap();
    CoopLzEntry *e;
    if (x == 0 || COOP_PERF_OFF(8)) {
        decompress_lz16(src, dst);
        return;
    }
    s_lz_clock++;
    for (e = s_lz; e != 0; e = e->next)
        if (e->id == id && e->size == size) {
            e->used = s_lz_clock;
            MI_CpuCopy8(e + 1, dst, size);
#if COOP_LOG
            s_lz_hit++;
#endif
            return;
        }
#if COOP_LOG
    s_lz_miss++;
#endif
    decompress_lz16(src, dst);
    if (size > COOP_LZ_MAX)
        return;
    while (s_lz != 0 && s_lz_bytes + size > COOP_LZ_BYTES)
        coop_lz_drop(x);
    if (x->v_max_allocatable_size() < size + sizeof(CoopLzEntry) + COOP_LZ_ROOM)
        return;
    e = (CoopLzEntry *)x->v_allocate(size + sizeof(CoopLzEntry), 4);
    if (e == 0)
        return;
    e->id = id;
    e->size = size;
    e->used = s_lz_clock;
    MI_CpuCopy8(dst, e + 1, size);
    e->next = s_lz;
    s_lz = e;
    s_lz_bytes += size;
}
/* SharedFileRef::load, retail's body (SharedFileRef.cpp) with coop_lz_load */
extern "C" void *coop_file_load(SharedFileRef *f) {
    unsigned char *p;
    g_last_used_file_id = f->fileID;
    p = get_archived_file_data(f->fileID);
    if (p != 0) {
        unsigned int size;
        void *mem;
        if (is_lz77_tagged(p)) {
            unsigned char *q = p + 4;
            size = get_lz_decompressed_size(q);
            mem = Memory::allocate(size);
            coop_lz_load(f->fileID, size, q, mem);
        } else {
            FSFile obj;
            open_game_file(&obj, f->fileID);
            size = FS_GetLength(&obj);
            FS_CloseFile(&obj);
            mem = Memory::allocate(size, 32);
            MI_CpuCopy8(p, mem, size);
        }
        unload_auto_mounted_archive();
        DC_StoreRange(mem, size);
        f->file_ptr = mem;
        return f->file_ptr;
    }
    {
        FSFile obj2;
        void *cp;
        unsigned int csize;
        unsigned char *raw;
        int fsize;
        open_game_file(&obj2, f->fileID);
        fsize = FS_GetLength(&obj2);
        if (fsize <= 8)
            OS_Terminate();
        raw = (unsigned char *)Memory::allocate(fsize, 32);
        DC_FlushRange(raw, fsize);
        if (myFS_ReadFile(&obj2, raw, fsize) != fsize)
            return 0;
        FS_CloseFile(&obj2);
        unload_auto_mounted_archive();
        if (is_lz77_tagged(raw) != 0) {
            unsigned int t;
            void *compressed;
            cp = raw + 4;
            t = get_lz_decompressed_size(cp);
            csize = fsize - 4;
            fsize = t;
            compressed = Memory::allocate(csize);
            MI_CpuCopy8(cp, compressed, csize);
            Memory::deallocate(raw);
            raw = (unsigned char *)Memory::allocate(fsize);
            coop_lz_load(f->fileID, fsize, compressed, raw);
            Memory::deallocate(compressed);
        }
        DC_StoreRange(raw, fsize);
        f->file_ptr = raw;
        return f->file_ptr;
    }
}
extern "C" char _ZN13SharedFileRef4loadEv[];
static const u32 s_lz_w_load[] = {0xe92d43f0u, 0xe24dd08cu, 0xe1a04000u, 0xe1d410b0u, 0xe59f019cu, 0xe5801000u};
static void coop_lz_hook(void) {
    volatile u32 *f = (volatile u32 *)_ZN13SharedFileRef4loadEv;
    int i;
    if (f[0] == COOP_ARM_LDR_PC_NEXT)
        return;
    for (i = 0; i < 6; i++)
        if (f[i] != s_lz_w_load[i])
            return;
    f[0] = COOP_ARM_LDR_PC_NEXT; /* ldr pc, [pc, #-4] */
    f[1] = (u32)&coop_file_load;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}

/* every frame (coop_actor_hooks): the memo's room once the ARM7 arena's heap
   is there, then the patch */
extern "C" void coop_memo_tick(void) {
#if COOP_LOG
    static u16 fr;
    if (++fr >= 256) {
        fr = 0;
        coop_log(270, (int)s_moving_mesh_hit, (int)s_moving_mesh_miss, (int)s_moving_mesh_bad * 10 + s_moving_mesh_patched);
        s_moving_mesh_hit = s_moving_mesh_miss = 0;
        coop_log(273, (int)s_lz_hit, (int)s_lz_miss, (int)s_lz_bytes);
        s_lz_hit = s_lz_miss = 0;
    }
#endif
#if COOP_OPT_LZ_FILE
    if (coop_ex_heap() != 0)
        coop_lz_hook(); /* (coop_lz_load's copies want the heap) */
#endif
#if COOP_OPT_MBG_MEMO
    if (s_moving_mesh_patched != 0)
        return;
    if (s_moving_mesh_inverse == 0) {
        mHeap::Heap_t *x = coop_ex_heap();
        u32 size = COOP_MBG_SLOTS * sizeof(CoopInverseSlot);
        u8 *p;
        u32 i;
        if (x == 0 || x->v_max_allocatable_size() < size + COOP_HEAP_SPARE)
            return; /* (later: the heap made, room in it) */
        p = (u8 *)x->v_allocate(size, 4);
        if (p == 0)
            return;
        for (i = 0; i < size; i++)
            p[i] = 0;
        s_moving_mesh_inverse = (CoopInverseSlot *)p;
    }
    coop_moving_mesh_patch();
#endif
}
