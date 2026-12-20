/* sm64ds-coop: the players' animation files kept loaded. A mods/extra file
   (no retail slot).
   daPly_c::set_anim releases the old BCA and loads the new one; outside VS
   nothing else holds them, so every animation change frees a file and
   LZ-decompresses another (~0.6 ms, ~5 ms for Y/L/W_wait, for each player
   on both consoles). SharedFileRef::release now ends in Coop_FileFree
   instead of free_file: a player animation file whose last holder lets
   go is kept, with one reference of its own, so its next load_file only
   counts it (1 -> 2; the offsets were rebased by its first load and are not
   rebased again). The bytes are the file's, decompressed once, as a fresh
   load would give: a pure cache, nothing a frame computes changes.
     - The player's files: the handles of g_player_anim_files (anims 0-48)
       AND of g_player_char_anim_files right after it (anims 49-183: wait, walk,
       run...). set_anim indexes the two as one table, anim * 4 + character.
     - Bounded: COOP_AN_N files, COOP_AN_BYTES kept while unused, and only
       while the root heap keeps a free block of COOP_AN_ROOM; the one
       unused longest goes first.
     - Only from the root heap (the default heap when it is released, the
       heap retail would free it to); freed there explicitly.
     - Heap_t::allocate is hooked: a root allocation that fails first lets
       every unused kept file go, then tries again (retail's fail-fast after).
     - Read ahead, one file a frame: wait, walk and run of each player's
       character (the other's too), the first frames it is seen in a scene.
     - Let go (every kept reference handed back, so the last holder frees
       as retail does) as soon as a scene change is asked (g_next_scene_id)
       or no scene is alive (g_scene_alive), before the stage's actors go
       and the next scene loads. A handle reset under it (its overlay
       reloaded) leaves the block to it alone: freed. */
#include "base_types.h"
#include "coop.h"
#include "game/framework/process_root.h"
#include "engine/file/shared_file_ref.h"
#include "engine/animation/frame_control.h"
#include "engine/heap/memory_api.h"
#include "engine/heap/heap_core.h"
#include "nitro/os/os_cache_ops.h"
#include "nitro/os/os_cpu_mode.h"
#include "nitro/mi/mi_memory_ops.h"
#include "nitro/hw/memory_map.h"

extern SharedFileRef *const g_player_anim_files[196];
extern SharedFileRef *const g_player_char_anim_files[540]; /* (AnimationFileRef) the same table's rest */
extern "C" char OV002_TEXT_START[], OV002_BSS_END[];
extern "C" unsigned int g_last_used_file_id;
extern "C" u16 g_next_scene_id;
extern "C" u8 g_scene_alive;
extern "C" char _ZN5mHeap6Heap_t8allocateEji[];
extern "C" char _ZN5mHeap6Heap_t10deallocateEPv[];
extern "C" char _ZN5mHeap6Heap_t10reallocateEPvj[];
extern "C" char _ZN5mHeap6Heap_t13size_of_blockEPv[];
extern "C" mHeap::Heap_t *g_game_heap; /* the actors' heap, carved from the root once */
extern fBase_c *g_current_scene;
extern fBase_c *g_players[]; /* (daPly_c) only create_param read */

#define COOP_AN_T 736        /* 184 anims * 4 characters */
#define COOP_AN_N 48
#define COOP_AN_BYTES 0x18000 /* unused files kept, at most (a wait animation is ~8.6 KB) */
#define COOP_AN_MAX 0x3000    /* a bigger file is not kept */
#define COOP_AN_ROOM 0x10000  /* the root heap's largest free block, kept above this. Less (16 or
                                 32 KB tried) lets the read-ahead keep ~17 KB at a level's start; the
                                 level's own allocations come after, and a join's transfer tables
                                 (20-27 KB of one block, log 155) found 18-21 KB: no transfer, the
                                 players unseen (178). Flushing gave nothing back (files in use, the
                                 heap fragmented). A failed allocation sheds the kept files and tries
                                 again, Coop_AnHeapAlloc: every one goes through it */

struct CoopAnEnt {
    SharedFileRef *f;
    void *ptr;
    u32 size;
    u32 used; /* sAnClock when last seen held */
    u16 id;
    u8 busy;
};
static CoopAnEnt sAn[COOP_AN_N];
static int sAnN;
static u32 sAnClock;
static u32 sAnMap[32], sAnMapLo; /* the table's handles, a bit per 8 bytes from sAnMapLo */
static u8 sAnMapSt;              /* 0 not built, 1 the map, 2 a plain scan */
static u8 sAnHooked, sAnPreDone, sAnPreI;
#if COOP_LOG
static u32 sAnKept, sAnHit, sAnOut, sAnFlush, sAnShed;
static u16 sAnLogFr, sAnRoomMin = 65535;
static u16 sAnNo[3], sAnNoId; /* (log 115) a player file not kept: not the root heap, too big, no room */
#endif

static SharedFileRef *Coop_AnTab(int i) {
    return i < 196 ? g_player_anim_files[i] : g_player_char_anim_files[i - 196];
}
/* still the handle we keep: the same file, the same block, held */
static int Coop_AnOk(const CoopAnEnt *e) {
    const SharedFileRef *f = e->f;
    return f->file_ptr == e->ptr && f->fileID == e->id && f->num_refs != 0;
}
static int Coop_AnLetGo(void) {
    return g_next_scene_id != 391 || g_scene_alive == 0;
}
static void Coop_AnFree(void *p) {
    Memory::deallocate(p, Memory::root_heap_ptr);
}
/* the root heap's largest free block stays over COOP_AN_ROOM */
static int Coop_AnRoom(void) {
    u32 r = Memory::root_heap_ptr->v_max_allocatable_size();
#if COOP_LOG
    if ((r >> 10) < sAnRoomMin)
        sAnRoomMin = (u16)(r >> 10);
#endif
    return r >= COOP_AN_ROOM;
}
/* hands entry i's reference back (the last one frees the file) and drops it */
static void Coop_AnDrop(int i) {
    CoopAnEnt *e = &sAn[i];
    if (!Coop_AnOk(e)) {
        /* the handle was reset under us (its overlay reloaded): the block is
           ours alone. Still its block, at 0 holders: the one Coop_FileFree is
           given now, which frees or keeps it. */
        if (e->f->file_ptr != e->ptr)
            Coop_AnFree(e->ptr);
    } else if (--e->f->num_refs == 0) {
        g_last_used_file_id = e->id;
        Coop_AnFree(e->ptr);
        e->f->file_ptr = 0;
    }
    sAn[i] = sAn[--sAnN];
}
extern "C" void Coop_AnimFlush(void) {
#if COOP_LOG
    if (sAnN != 0)
        sAnFlush++;
#endif
    while (sAnN != 0)
        Coop_AnDrop(sAnN - 1);
}
/* every unused kept file (and stale entry) let go; how many */
static int Coop_AnShed(void) {
    int i, n = 0;
    unsigned int id = g_last_used_file_id; /* (the file being loaded keeps its name) */
    for (i = sAnN - 1; i >= 0; i--)
        if (!Coop_AnOk(&sAn[i]) || sAn[i].f->num_refs == 1) {
            Coop_AnDrop(i);
            n++;
        }
    g_last_used_file_id = id;
#if COOP_LOG
    if (n != 0)
        sAnShed++;
#endif
    return n;
}
/* ---- the overlay holes: what retail would stop at (OS_Terminate: a heap
   full, Bob-omb Battlefield with 4 players, ~21 KB left, its skybox) taken in
   the RAM between the loaded overlays instead (~55 KB there).
   Only where unload_overlay left its 0xe6000010 all through (nothing since),
   given back poisoned the same. A level's overlays change only between two
   stages, the old one's files freed by then; a block an overlay came over
   (load_overlay names its slot first) is forgotten, never written (log 189).
   Heap_t::deallocate and Reallocate hooked too: ours never reach a heap. */
struct OverlaySlot { /* FileLoader.cpp */
    int id, start, size;
};
extern struct OverlaySlot g_loaded_overlays[12];
extern "C" u32 OS_GetInitArenaLo(int id);
#define COOP_GAP_N 12
#define COOP_GAP_POISON 0xe6000010u
static u32 sGapA[COOP_GAP_N], sGapZ[COOP_GAP_N]; /* the blocks: start, size (0: none) */
static int Coop_GapOver(u32 a, u32 z) { /* an overlay there */
    int i;
    for (i = 0; i < 12; i++) {
        const OverlaySlot *o = &g_loaded_overlays[i];
        if (o->id != -1 && (u32)o->start < a + z && a < (u32)o->start + (u32)o->size)
            return 1;
    }
    return 0;
}
static void Coop_GapPurge(void) { /* (the ones an overlay came over) */
    int i;
    for (i = 0; i < COOP_GAP_N; i++)
        if (sGapZ[i] != 0 && Coop_GapOver(sGapA[i], sGapZ[i])) {
            Coop_Log(189, (int)(sGapA[i] & 0xffffff), (int)sGapZ[i], 0);
            sGapZ[i] = 0;
        }
}
static int Coop_GapFind(u32 p) {
    int i;
    for (i = 0; i < COOP_GAP_N; i++)
        if (sGapZ[i] != 0 && sGapA[i] == p)
            return i;
    return -1;
}
/* [a, b): the end of the overlay or block before, to the next one's start */
static u32 Coop_GapNext(u32 a, u32 lim) {
    int i;
    for (i = 0; i < 12; i++)
        if (g_loaded_overlays[i].id != -1 && (u32)g_loaded_overlays[i].start >= a && (u32)g_loaded_overlays[i].start < lim)
            lim = (u32)g_loaded_overlays[i].start;
    for (i = 0; i < COOP_GAP_N; i++)
        if (sGapZ[i] != 0 && sGapA[i] >= a && sGapA[i] < lim)
            lim = sGapA[i];
    return lim;
}
extern "C" void *Coop_GapAlloc(u32 size, int align) {
    u32 lim = OS_GetInitArenaLo(0), best = 0, bestN = U32_MAX, al, big = 0, bigP = 0;
    int i, k, slot = -1;
    Coop_GapPurge();
    for (i = 0; i < COOP_GAP_N; i++)
        if (sGapZ[i] == 0)
            slot = i;
    if (slot < 0 || size == 0)
        return 0;
    al = (u32)(align < 0 ? -align : align);
    al = al < 32 ? 32 : al; /* (a cache line apart from all else) */
    size = (size + 31) & ~31u;
    for (k = 0; k < 12 + COOP_GAP_N; k++) { /* after each overlay, after each block */
        u32 a, b, n;
        const u32 *w;
        if (k < 12) {
            if (g_loaded_overlays[k].id == -1)
                continue;
            a = (u32)g_loaded_overlays[k].start + (u32)g_loaded_overlays[k].size;
        } else {
            if (sGapZ[k - 12] == 0)
                continue;
            a = sGapA[k - 12] + sGapZ[k - 12];
        }
        a = (a + 32 + al - 1) & ~(al - 1);
        if (a < HW_MAIN_MEM || a >= lim)
            continue;
        b = Coop_GapNext(a - 32, lim);
        if (b < a + 32 || Coop_GapOver(a, 32))
            continue;
        n = b - 32 - a;
        for (w = (const u32 *)a; w < (const u32 *)(a + (n < size ? n : size)) && *w == COOP_GAP_POISON; w++)
            ;
        if (n > big)
            big = n, bigP = (u32)w - a; /* (log 192: the biggest hole, how much of it clean) */
        if (n < size || n >= bestN || w < (const u32 *)(a + size) || Coop_GapOver(a, size))
            continue;
        best = a, bestN = n;
    }
    if (best == 0) {
        Coop_Log(192, (int)size, (int)big, (int)bigP);
        return 0;
    }
    sGapA[slot] = best;
    sGapZ[slot] = size;
    Coop_Log(190, (int)(best & 0xffffff), (int)size, (int)(bestN >> 10));
    return (void *)best;
}
/* 1: ours, given back */
extern "C" int Coop_GapFree(void *p) {
    int i = p != 0 ? Coop_GapFind((u32)p) : -1;
    if (i < 0)
        return 0;
    if (!Coop_GapOver(sGapA[i], sGapZ[i]))
        MI_CpuFill32(p, COOP_GAP_POISON, sGapZ[i]);
    sGapZ[i] = 0;
    return 1;
}
/* still ours, nothing over it */
extern "C" int Coop_GapOk(const void *p) {
    int i = Coop_GapFind((u32)p);
    return i >= 0 && !Coop_GapOver(sGapA[i], sGapZ[i]);
}
static int Coop_GapHas(const void *p) {
    int i;
    for (i = 0; i < COOP_GAP_N; i++)
        if (sGapZ[i] != 0 && (u32)p - sGapA[i] < sGapZ[i])
            return 1;
    return 0;
}
/* Heap_t::allocate(u32, int), the same but for one more try on the root heap,
   then where retail would stop: a root block from the actors' heap (fragments
   of the root's free room add up to more than the biggest one: 4 players in
   Bob-omb Battlefield, the skybox's 35 KB, 34 KB in one block; the actors'
   heap has ~57 KB of one block before the actors come), keeping
   COOP_AN_GAMEKEEP there for them, else a hole between the overlays (an
   actor's few hundred bytes too). Each block goes back to the heap it lies
   in (Coop_AnHeapOf), whichever heap it is freed through. 191: none */
#define COOP_AN_GAMEKEEP 0x800 /* (an actor that finds no room after: a hole, as for the root) */
/* The ARM7's main-RAM arena (OS_ARENA_MAIN_SUBPRIV, 0x023d80e0..0x023ff000 on
   retail, ~156 KB): the retail ARM7 takes nothing from it (all zero through a
   4-player session, wireless and sound on). Above COOP_EX_KEEP (left to the
   ARM7 in case), it becomes a heap of ours: where the root's allocations go
   once the root is full, before the actors' heap and the holes. 194: made */
#define COOP_EX_KEEP 0x2000
extern "C" unsigned int OS_GetArenaLo(int id);
extern "C" unsigned int OS_GetArenaHi(int id);
static HeapBase *sExHeap;
static u8 sExTried;
static u16 sExN; /* root allocations it took (195 every 64th) */
extern "C" HeapBase *Coop_ExHeap(void) { return sExHeap; } /* (IRQ-safe: never makes it) */
static void Coop_ExHeapIn(void) { /* (the main loop's first frame: NNS heap calls are not for an IRQ) */
    u32 lo, hi;
    if (sExTried)
        return;
    sExTried = 1;
    lo = HW_MAIN_MEM | (OS_GetArenaLo(1) & 0x3fffffu); /* (the table's 0x027... mirror: the cached 4 MB) */
    hi = HW_MAIN_MEM | (OS_GetArenaHi(1) & 0x3fffffu);
    lo = (lo + COOP_EX_KEEP + 31) & ~31u;
    hi &= ~31u;
    if (lo >= 0x023c4000u && hi <= 0x023ff000u && hi > lo + 32768u)
        sExHeap = mHeap::Heap_t::create_root_heap((void *)lo, hi - lo);
    Coop_Log(194, (int)(lo & 0xffffff), (int)(hi - lo), sExHeap != 0);
}
extern "C" int Coop_LzShed(void); /* coop_memo.cpp: its kept file copies let go (their count) */
static HeapBase *Coop_AnHeapOf(HeapBase *h, const void *p) {
    HeapBase *g = g_game_heap, *x = sExHeap;
    if (x != 0 && h != x && (u32)p - (u32)x->heapStart < x->heap_size)
        return x;
    if (g != 0 && h != g && (u32)p - (u32)g->heapStart < g->heap_size &&
        (h == Memory::root_heap_ptr || (u32)p - (u32)h->heapStart >= h->heap_size))
        return g; /* (the root's own blocks are never in it; a heap carved from it keeps its own) */
    return h;
}
static void *Coop_AnHeapAlloc(HeapBase *h, u32 size, int align) {
    void *p = h->v_allocate(size, align);
    if (p == 0 && h == Memory::root_heap_ptr && Coop_AnShed() != 0)
        p = h->v_allocate(size, align);
    if (p == 0 && (h->flags & 0x4000)) {
        HeapBase *g = g_game_heap, *x;
        if (h == Memory::root_heap_ptr && (x = Coop_ExHeap()) != 0 &&
            ((p = x->v_allocate(size, align)) != 0 || (Coop_LzShed() != 0 && (p = x->v_allocate(size, align)) != 0))) {
            if ((sExN++ & 63) == 0)
                Coop_Log(195, (int)size, (int)h->v_max_allocatable_size(), (int)x->v_max_allocatable_size());
        } else if (h == Memory::root_heap_ptr && g != 0 && g->v_max_allocatable_size() >= size + COOP_AN_GAMEKEEP &&
            (p = g->v_allocate(size, align)) != 0)
            Coop_Log(193, (int)size, (int)h->v_max_allocatable_size(), (int)g->v_max_allocatable_size());
        else if ((p = Coop_GapAlloc(size, align)) == 0) {
            Coop_Log(191, (int)size, (int)h->v_max_allocatable_size(), h == Memory::root_heap_ptr);
            OS_Terminate();
        }
    }
    return p;
}
static void Coop_AnHeapFree(HeapBase *h, void *p) { /* Heap_t::deallocate */
    if (!Coop_GapFree(p))
        Coop_AnHeapOf(h, p)->v_deallocate(p);
}
static int Coop_AnHeapSz(HeapBase *h, void *p) { /* Heap_t::size_of_block */
    int i = p != 0 ? Coop_GapFind((u32)p) : -1, size;
    if (i >= 0)
        return (int)sGapZ[i];
    size = (int)Coop_AnHeapOf(h, p)->v_sizeof(p);
    if (size == -1 && (h->flags & 0x4000))
        OS_Terminate();
    return size;
}
static u32 Coop_AnHeapRe(HeapBase *h, void *p, u32 size) { /* Heap_t::reallocate: ours shrink in place */
    int i = p != 0 ? Coop_GapFind((u32)p) : -1;
    if (i < 0)
        return Coop_AnHeapOf(h, p)->v_reallocate(p, size);
    size = (size + 31) & ~31u;
    if (size > sGapZ[i])
        return 0;
    if (size < sGapZ[i] && !Coop_GapOver(sGapA[i], sGapZ[i]))
        MI_CpuFill32((void *)(sGapA[i] + size), COOP_GAP_POISON, sGapZ[i] - size);
    sGapZ[i] = size;
    return size;
}
static void Coop_AnPatch(char *fn, void *to) {
    volatile u32 *f = (volatile u32 *)(void *)fn;
    if (f[0] == 0xe51ff004u)
        return;
    f[0] = 0xe51ff004u; /* ldr pc, [pc, #-4] */
    f[1] = (u32)to;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
static void Coop_AnHookIn(void) {
    sAnHooked = 1;
    Coop_AnPatch(_ZN5mHeap6Heap_t10deallocateEPv, (void *)&Coop_AnHeapFree); /* (the free first: none of ours yet) */
    Coop_AnPatch(_ZN5mHeap6Heap_t10reallocateEPvj, (void *)&Coop_AnHeapRe);
    Coop_AnPatch(_ZN5mHeap6Heap_t13size_of_blockEPv, (void *)&Coop_AnHeapSz);
    Coop_AnPatch(_ZN5mHeap6Heap_t8allocateEji, (void *)&Coop_AnHeapAlloc);
}
static void Coop_AnMapIn(void) {
    u32 lo = U32_MAX, hi = 0, a;
    int i;
    sAnMapSt = 2;
    for (i = 0; i < COOP_AN_T; i++) {
        a = (u32)Coop_AnTab(i);
        if (a < lo)
            lo = a;
        if (a > hi)
            hi = a;
    }
    if (hi - lo >= sizeof(sAnMap) * 64)
        return;
    for (i = 0; i < 32; i++)
        sAnMap[i] = 0;
    for (i = 0; i < COOP_AN_T; i++) {
        a = (u32)Coop_AnTab(i) - lo;
        if (a & 7)
            return;
        sAnMap[a >> 8] |= 1u << ((a >> 3) & 31);
    }
    sAnMapLo = lo;
    sAnMapSt = 1;
}
static int Coop_AnIsPly(const SharedFileRef *f) {
    u32 a;
    int i;
    if (g_current_scene == 0 || g_current_scene->actor_id_value != 3 ||
        (u32)f - (u32)OV002_TEXT_START >= (u32)OV002_BSS_END - (u32)OV002_TEXT_START)
        return 0; /* the stage only: ov002 (the players') is loaded */
    if (sAnMapSt == 0)
        Coop_AnMapIn();
    if (sAnMapSt == 1) {
        a = (u32)f - sAnMapLo;
        return a < sizeof(sAnMap) * 64 && (a & 7) == 0 && (sAnMap[a >> 8] >> ((a >> 3) & 31) & 1);
    }
    for (i = 0; i < COOP_AN_T; i++)
        if (Coop_AnTab(i) == f)
            return 1;
    return 0;
}
/* SharedFileRef::release, its last holder gone (num_refs 0) */
extern "C" void Coop_FileFree(SharedFileRef *f) {
    int i, why = -1;
    u32 size, idle;
    if (Coop_AnLetGo()) {
        Coop_AnimFlush();
    } else if (f->file_ptr != 0 && Coop_AnIsPly(f)) {
        if (Memory::default_heap_ptr != Memory::root_heap_ptr || Coop_GapHas(f->file_ptr))
            why = 0;
        else if ((size = Memory::root_heap_ptr->size_of_block(f->file_ptr)) > COOP_AN_MAX)
            why = 1;
        else {
            if (!sAnHooked)
                Coop_AnHookIn();
            for (;;) {
                int old = -1;
                idle = 0;
                for (i = 0; i < sAnN; i++) {
                    CoopAnEnt *e = &sAn[i];
                    if (!Coop_AnOk(e) || e->f == f) { /* stale (or this handle's old block) */
                        Coop_AnDrop(i);
                        i = -1;
                        idle = 0;
                        old = -1;
                        continue;
                    }
                    if (e->f->num_refs == 1) {
                        idle += e->size;
                        if (old < 0 || e->used - sAn[old].used > 0x80000000u)
                            old = i;
                    }
                }
                if (sAnN < COOP_AN_N && idle + size <= COOP_AN_BYTES) {
                    if (!Coop_AnRoom())
                        why = 2; /* the heap too full: not this one, the kept ones stay (dropping
                                    them one by one seldom makes a fragmented heap's block big again) */
                    break;
                }
                if (old < 0) {
                    why = 2; /* all held, or the heap too full */
                    break;
                }
                Coop_AnDrop(old);
#if COOP_LOG
                sAnOut++;
#endif
            }
            if (why < 0) {
                CoopAnEnt *e = &sAn[sAnN++];
                e->f = f;
                e->ptr = f->file_ptr;
                e->size = size;
                e->used = ++sAnClock;
                e->id = f->fileID;
                e->busy = 0;
                f->num_refs = 1; /* ours */
#if COOP_LOG
                sAnKept++;
#endif
                return;
            }
        }
    }
#if COOP_LOG
    if (why >= 0) {
        sAnNo[why]++;
        sAnNoId = (u16)f->fileID;
    }
#endif
    f->free_file();
}
/* One file a frame: wait, walk, run of each player's character not read
   ahead yet in this scene (a level load, a session start, a new character). */
static const u8 sAnPreA[3] = {71, 72, 63};
static void Coop_AnPreload(void) {
    int k, c;
    if (Memory::default_heap_ptr != Memory::root_heap_ptr || g_current_scene == 0 || g_current_scene->actor_id_value != 3)
        return;
    for (k = 0; k < 4; k++) { /* (every player slot: 2 to 4 players) */
        if (g_players[k] == 0)
            continue;
        c = g_players[k]->create_param & 3;
        if ((sAnPreDone >> c) & 1)
            continue;
        while (sAnPreI < 3) {
            SharedFileRef *f = Coop_AnTab(sAnPreA[sAnPreI++] * 4 + c);
            if (f->num_refs == 0) {
                if (sAnN >= COOP_AN_N - 4 || !Coop_AnRoom()) {
                    sAnPreDone = 15; /* no room: none in this scene */
                    return;
                }
                if (dExtFrameCtrl_c::load_file(*f) != 0)
                    f->release(); /* -> Coop_FileFree: kept */
                return;
            }
        }
        sAnPreI = 0;
        sAnPreDone |= (u8)(1 << c);
    }
}
/* every frame, before the scene spawn (Coop_ActorHooks) */
extern "C" void Coop_AnimTick(void) {
    int i;
    if (!sAnHooked)
        Coop_AnHookIn(); /* (from the first frame: a full heap anywhere) */
    if (!sExTried)
        Coop_ExHeapIn();
    if (Coop_AnLetGo()) {
        if (sAnN != 0)
            Coop_AnimFlush();
        sAnPreDone = sAnPreI = 0;
    } else {
        sAnClock++;
        for (i = 0; i < sAnN; i++) {
            CoopAnEnt *e = &sAn[i];
            int held = Coop_AnOk(e) && e->f->num_refs > 1;
            if (held)
                e->used = sAnClock;
#if COOP_LOG
            if (held && !e->busy)
                sAnHit++;
#endif
            e->busy = (u8)held;
        }
        if (sAnPreDone != 15)
            Coop_AnPreload();
    }
#if COOP_LOG
    if (++sAnLogFr >= 256) { /* over 256 frames: kept, taken again, pushed out, flushes;
                                now kept/bytes/root heap's largest free KB */
        u32 b = 0;
        sAnLogFr = 0;
        for (i = 0; i < sAnN; i++)
            b += sAn[i].size;
        Coop_Log(54, (int)sAnKept, (int)sAnHit, (int)(sAnOut * 1000 + sAnFlush));
        Coop_Log(57, sAnN, (int)b, Memory::root_heap_ptr != 0 ? (int)(Memory::root_heap_ptr->v_max_allocatable_size() >> 10) : -1);
        if ((sAnNo[0] | sAnNo[1] | sAnNo[2]) != 0 || sAnShed != 0) {
            Coop_Log(115, sAnNo[0], sAnNo[1], sAnNo[2]);
            Coop_Log(116, sAnNoId, (int)sAnShed, sAnRoomMin);
        }
        sAnKept = sAnHit = sAnOut = sAnFlush = sAnShed = 0;
        sAnNo[0] = sAnNo[1] = sAnNo[2] = 0;
        sAnRoomMin = 65535;
    }
#endif
}

/* The lobby figures' 13 files (M/L/W body, head, waits, Luigi's head BTP,
   wbt_context.cpp Coop_LobbyMario) and their table: on the root heap, they
   outlived the lobby (80 KB in every level). Released once the ENTRY scene
   is gone, so nothing draws them any more. */
extern "C" void Coop_LobbyDrop(void) {
    CoopSync *sy = Coop_GetSync();
    CoopLobby *l = sy->lobby;
    SharedFileRef *m;
    int i;
    sy->lobby = 0;
    if (l == 0)
        return;
    m = (SharedFileRef *)l->fp;
    for (i = 0; i < 13; i++)
        if (m[i].file_ptr != 0)
            m[i].release();
    ::operator delete[](l);
}
