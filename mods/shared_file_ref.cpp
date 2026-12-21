//cpp
/* arm9/SharedFileRef -- the shared file handle, its card loader, and the
 * per-format load_file wrappers built on it.
 *
 * A SharedFileRef is an eight-byte handle to one file that several actors
 * share: the first load_file reads the file in, later ones only count
 * references, and the last Release frees it. Each format's load_file
 * (dExtSimpleModel_c, dExtAnmTexPat_c, dExtFrameCtrl_c, dBgW_Kc) loads through the handle
 * and rebases the file's internal offsets the first time it arrives. Those
 * four are members of other classes, but the cartridge emits them in this
 * run, so they live here.
 *
 * The constructors and destructors are the handle kinds' own (coined class
 * names, see include/SharedFileRef.h). Each derived one is the shape mwcc
 * gives an empty body over a base: push {r4, lr} / mov r4, r0 / bl <base> /
 * mov r0, r4 -- the constructor returns `this` and enters the base's C2, the
 * destructor enters its D2. The file ID rides in r1 untouched down to
 * init_handle. mwcc emits all four variants of each; the ones the cartridge
 * does not carry are deadstripped compiler output in the manifest.
 *
 * Layout: +0x0 u16 fileID, +0x2 u8 num_refs, +0x4 void *file_ptr, as
 * include/SharedFileRef.h declares it. Every member below reads it.
 *
 * mwccarm's default deferred codegen emits .text in reverse source order, so
 * the definitions run from the highest address down. Do not reorder.
 */

#include "base_types.h"
#include "engine/file/shared_file_ref.h"
#include "engine/model/model_simple.h"
#include "engine/model/model_texture_pattern.h"
#include "engine/collision/terrain_mesh.h"

#define FILE_ALLOC_ALIGN  32

namespace Memory {
void *allocate(u32 size);
void *allocate(u32 size, int align);
void deallocate(void *ptr);
} // namespace Memory

#include "nitro/os/os_cache_ops.h"
#include "nitro/mi/mi_memory_ops.h"
#include "nitro/os/os_cpu_mode.h"
#include "nitro/fs/fs_file_handle.h"

extern "C" {
/* The last file ID any handle touched: every entry point stores it first,
   so a crash mid-load names the file. */
extern unsigned int g_last_used_file_id;

unsigned int get_asset_file_id(unsigned int);
unsigned char *get_archived_file_data(unsigned int val);
int is_lz77_tagged(const void *a);
unsigned int get_lz_decompressed_size(const void *p);
void decompress_lz16(void *src, void *dst);
int open_game_file(void *buf, unsigned int x);
void unload_auto_mounted_archive(void);
int myFS_ReadFile(void *a, void *b, int c);
}

unsigned int trim_model_file(void *file);

SharedFileRef::SharedFileRef(unsigned int id) {
    init_handle(id);
}

/* Publishes the file ID, like every entry point; freeing is Release's job. */
SharedFileRef::~SharedFileRef() {
    g_last_used_file_id = fileID;
}

/* Stamps a fresh handle: no file, no holders, and the FAT file ID that
   get_asset_file_id resolves from the overlay-0 file ID. */
void SharedFileRef::init_handle(unsigned int id) {
    file_ptr = 0;
    num_refs = 0;
    fileID = get_asset_file_id(id);
}

/* Resolve fileID to its bytes, either already resident in the overlay-file
   table or streamed from the card, decompress them if they are LZ-tagged,
   and stash and return the buffer. */
void *SharedFileRef::load() {
    g_last_used_file_id = fileID;
    unsigned char *p = get_archived_file_data(fileID);
    if (p != 0) {
        unsigned int size;
        void *mem;
        if (is_lz77_tagged(p)) {
            unsigned char *q = p + 4;
            size = get_lz_decompressed_size(q);
            mem = Memory::allocate(size);
            decompress_lz16(q, mem);
        } else {
            FSFile obj;
            open_game_file(&obj, fileID);
            size = FS_GetLength(&obj);
            FS_CloseFile(&obj);
            mem = Memory::allocate(size, FILE_ALLOC_ALIGN);
            MI_CpuCopy8(p, mem, size);
        }
        unload_auto_mounted_archive();
        DC_StoreRange(mem, size);
        file_ptr = mem;
        return file_ptr;
    }

    FSFile game_file;
    void *cp;
    unsigned int csize;
    unsigned char *raw;
    int fsize;

    open_game_file(&game_file, fileID);
    fsize = FS_GetLength(&game_file);
    if (fsize <= 8)
        OS_Terminate();
    raw = (unsigned char *)Memory::allocate(fsize, FILE_ALLOC_ALIGN);
    DC_FlushRange(raw, fsize);
    int r = myFS_ReadFile(&game_file, raw, fsize);
    if (r != fsize)
        return 0;
    FS_CloseFile(&game_file);
    unload_auto_mounted_archive();
    if (is_lz77_tagged(raw) != 0) {
        unsigned int t;
        cp = raw + 4;
        t = get_lz_decompressed_size(cp);
        csize = fsize - 4;
        fsize = t;
        void *compressed = Memory::allocate(csize);
        MI_CpuCopy8(cp, compressed, csize);
        Memory::deallocate(raw);
        raw = (unsigned char *)Memory::allocate(fsize);
        decompress_lz16(compressed, raw);
        Memory::deallocate(compressed);
    }
    DC_StoreRange(raw, fsize);
    file_ptr = raw;
    return file_ptr;
}

/* Frees the file once the last holder lets go. */
void SharedFileRef::free_file() {
    g_last_used_file_id = fileID;
    Memory::deallocate(file_ptr);
    file_ptr = 0;
}

/* Takes one reference and hands back the file. The first taker loads it;
   at 255 holders the count would wrap, so the call is refused instead. */
extern "C" void *coop_load_file(SharedFileRef *f);
void *SharedFileRef::load_file() {
    g_last_used_file_id = fileID;

    if (num_refs == 0) {
        if (!coop_load_file(this)) /* sm64ds-coop: Load + note it (anim pointer <-> file id) */
            return 0;
    }

    if (num_refs >= 255) {
        return 0;
    }

    num_refs += 1;
    return file_ptr;
}

/* Hands one reference back and frees the file when it was the last. */
extern "C" void coop_file_free(SharedFileRef *f); /* sm64ds-coop: free_file, or a player animation kept (mods/extra/coop_anim.cpp) */
void SharedFileRef::release() {
    g_last_used_file_id = fileID;

    if (num_refs == 0)
        return;

    num_refs -= 1;

    if (num_refs != 0)
        return;

    coop_file_free(this);
}

CollisionFileRef::CollisionFileRef(unsigned int id) : SharedFileRef(id) {}

CollisionFileRef::~CollisionFileRef() {}

/* Loads a KCL collision file; the first holder rebases its offsets. */
KCLFile *dBgW_Kc::load_file(SharedFileRef &ptr) {
    u8 refs;
    KCLFile *file;

    ptr.load_file();
    refs = ptr.num_refs;
    file = (KCLFile *)ptr.file_ptr;
    if (refs == 1 && file != 0) {
        update_file_offsets(*file);
    }
    return file;
}

ModelFileRef::ModelFileRef(unsigned int id) : SharedFileRef(id) {}

ModelFileRef::~ModelFileRef() {}

/* Gives the model file back the heap space past its real size. */
void SharedFileRef::reallocate_model_file() {
    trim_model_file(file_ptr);
}

/* Loads a BMD model. The first holder rebases its offsets, registers it in
   the common model data array, and trims its allocation to the real size. */
BMDFile *dExtSimpleModel_c::load_file(SharedFileRef &ptr) {
    BMDFile *file_ptr;
    ptr.load_file();
    file_ptr = (BMDFile *)ptr.file_ptr;
    if (ptr.num_refs == 1 && file_ptr != 0) {
        update_file_offsets(*file_ptr);
        add_to_common_model_data_arr(*file_ptr);
        ptr.reallocate_model_file();
    }
    return file_ptr;
}

ModelFileRefA::ModelFileRefA(unsigned int id) : ModelFileRef(id) {}

ModelFileRefA::~ModelFileRefA() {}

/* Loads a BMD through the handle and gives it to a dExtModel_c. If set_file
   refuses it, the reference is handed back. */
int SharedFileRef::set_model_file_of(dExtModel_c *model, int arg) {
    int result = 0;
    if (model) {
        BMDFile *file = dExtSimpleModel_c::load_file(*this);
        if (file) {
            result = model->set_file(file, arg, -1);
            if (!result) {
                release();
            }
        }
    }
    return result;
}

AnimationFileRef::AnimationFileRef(unsigned int id) : SharedFileRef(id) {}

AnimationFileRef::~AnimationFileRef() {}

/* Loads a BCA animation; the first holder rebases its offsets. */
BCAFile *dExtFrameCtrl_c::load_file(SharedFileRef &ptr) {
    u8 refs;
    BCAFile *file;

    ptr.load_file();
    refs = ptr.num_refs;
    file = (BCAFile *)ptr.file_ptr;
    if (refs == 1 && file != 0) {
        update_file_offsets(*file);
    }
    return file;
}

TexPatternFileRef::TexPatternFileRef(unsigned int id) : SharedFileRef(id) {}

TexPatternFileRef::~TexPatternFileRef() {}

/* Loads a BTP texture animation; the first holder rebases its offsets. */
BTPFile *dExtAnmTexPat_c::load_file(SharedFileRef &ptr) {
    BTPFile *file_ptr;
    ptr.load_file();
    file_ptr = (BTPFile *)ptr.file_ptr;
    if (ptr.num_refs == 1 && file_ptr != 0) {
        update_file_offsets(*file_ptr);
    }
    return file_ptr;
}

ModelFileRefB::ModelFileRefB(unsigned int id) : ModelFileRef(id) {}

ModelFileRefB::~ModelFileRefB() {}

/* A BMD load_file that rebases the file but, unlike dExtSimpleModel_c::load_file, neither
   registers it in the common model data array nor trims its allocation. */
void *SharedFileRef::load_bmd_rebased() {
    BMDFile *loaded;
    load_file();
    loaded = (BMDFile *)file_ptr;
    if (num_refs == 1 && loaded != 0) {
        dExtSimpleModel_c::update_file_offsets(*loaded);
    }
    return loaded;
}
