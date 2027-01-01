/* sm64ds-coop: the players' animation files kept loaded. A mods/extra file
   (no retail slot).
   daPly_c::set_anim releases the old BCA and loads the new one; outside VS
   nothing else holds them, so every animation change frees a file and
   LZ-decompresses another (~0.6 ms, ~5 ms for Y/L/W_wait, for each player
   on both consoles). SharedFileRef::release now ends in coop_file_free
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
#include "engine/heap/heap_expanding.h"
#include "nnsys/fnd/nns_foundation.h"
#include "nitro/os/os_cache_ops.h"
#include "nitro/os/os_cpu_mode.h"
#include "nitro/mi/mi_memory_ops.h"
#include "nitro/hw/memory_map.h"
#if COOP_NOLS
#include "nitro/fs/fs_file_handle.h"
#include "engine/file/archive_table.h"
#include "engine/file/file_system.h"
#endif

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
                                 again, coop_anim_heap_alloc: every one goes through it */

struct CoopAnimEntry {
    SharedFileRef *f;
    void *ptr;
    u32 size;
    u32 used; /* s_anim_clock when last seen held */
    u16 id;
    u8 busy;
};
static CoopAnimEntry s_anim[COOP_AN_N];
static int s_anim_n;
static u32 s_anim_clock;
static u32 s_anim_map[32], s_anim_map_lo; /* the table's handles, a bit per 8 bytes from s_anim_map_lo */
static u8 s_anim_map_stats;              /* 0 not built, 1 the map, 2 a plain scan */
static u8 s_anim_hooked, s_anim_pre_done, s_anim_pre_i;
#if COOP_LOG
static u32 s_anim_kept, s_anim_hit, s_anim_out, s_anim_flush, s_anim_shed;
static u16 s_anim_log_frame, s_anim_room_min = 65535;
static u16 s_anim_no[3], s_anim_no_id; /* (log 115) a player file not kept: not the root heap, too big, no room */
#endif

static SharedFileRef *coop_anim_tab(int i) {
    return i < 196 ? g_player_anim_files[i] : g_player_char_anim_files[i - 196];
}
/* still the handle we keep: the same file, the same block, held */
static int coop_anim_ok(const CoopAnimEntry *e) {
    const SharedFileRef *f = e->f;
    return f->file_ptr == e->ptr && f->fileID == e->id && f->num_refs != 0;
}
static int coop_anim_let_go(void) {
    return g_next_scene_id != 391 || g_scene_alive == 0;
}
static void coop_anim_free(void *p) {
    Memory::deallocate(p, Memory::root_heap_ptr);
}
/* the root heap's largest free block stays over COOP_AN_ROOM */
static int coop_anim_room(void) {
    u32 r = Memory::root_heap_ptr->v_max_allocatable_size();
#if COOP_LOG
    if ((r >> 10) < s_anim_room_min)
        s_anim_room_min = (u16)(r >> 10);
#endif
    return r >= COOP_AN_ROOM;
}
/* hands entry i's reference back (the last one frees the file) and drops it */
static void coop_anim_drop(int i) {
    CoopAnimEntry *e = &s_anim[i];
    if (!coop_anim_ok(e)) {
        /* the handle was reset under us (its overlay reloaded): the block is
           ours alone. Still its block, at 0 holders: the one coop_file_free is
           given now, which frees or keeps it. */
        if (e->f->file_ptr != e->ptr)
            coop_anim_free(e->ptr);
    } else if (--e->f->num_refs == 0) {
        g_last_used_file_id = e->id;
        coop_anim_free(e->ptr);
        e->f->file_ptr = 0;
    }
    s_anim[i] = s_anim[--s_anim_n];
}
extern "C" void coop_anim_flush(void) {
#if COOP_LOG
    if (s_anim_n != 0)
        s_anim_flush++;
#endif
    while (s_anim_n != 0)
        coop_anim_drop(s_anim_n - 1);
}
/* every unused kept file (and stale entry) let go; how many */
static int coop_anim_shed(void) {
    int i, n = 0;
    unsigned int id = g_last_used_file_id; /* (the file being loaded keeps its name) */
    for (i = s_anim_n - 1; i >= 0; i--)
        if (!coop_anim_ok(&s_anim[i]) || s_anim[i].f->num_refs == 1) {
            coop_anim_drop(i);
            n++;
        }
    g_last_used_file_id = id;
#if COOP_LOG
    if (n != 0)
        s_anim_shed++;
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
static u32 s_gap_a[COOP_GAP_N], s_gap_z[COOP_GAP_N]; /* the blocks: start, size (0: none) */
static int coop_gap_over(u32 a, u32 z) { /* an overlay there */
    int i;
    for (i = 0; i < 12; i++) {
        const OverlaySlot *o = &g_loaded_overlays[i];
        if (o->id != -1 && (u32)o->start < a + z && a < (u32)o->start + (u32)o->size)
            return 1;
    }
    return 0;
}
static void coop_gap_purge(void) { /* (the ones an overlay came over) */
    int i;
    for (i = 0; i < COOP_GAP_N; i++)
        if (s_gap_z[i] != 0 && coop_gap_over(s_gap_a[i], s_gap_z[i])) {
            coop_log(189, (int)(s_gap_a[i] & COOP_LOG_LOW24), (int)s_gap_z[i], 0);
            s_gap_z[i] = 0;
        }
}
static int coop_gap_find(u32 p) {
    int i;
    for (i = 0; i < COOP_GAP_N; i++)
        if (s_gap_z[i] != 0 && s_gap_a[i] == p)
            return i;
    return -1;
}
/* [a, b): the end of the overlay or block before, to the next one's start */
static u32 coop_gap_next(u32 a, u32 lim) {
    int i;
    for (i = 0; i < 12; i++)
        if (g_loaded_overlays[i].id != -1 && (u32)g_loaded_overlays[i].start >= a && (u32)g_loaded_overlays[i].start < lim)
            lim = (u32)g_loaded_overlays[i].start;
    for (i = 0; i < COOP_GAP_N; i++)
        if (s_gap_z[i] != 0 && s_gap_a[i] >= a && s_gap_a[i] < lim)
            lim = s_gap_a[i];
    return lim;
}
extern "C" void *coop_gap_alloc(u32 size, int align) {
    u32 lim = OS_GetInitArenaLo(0), best = 0, bestN = U32_MAX, al, big = 0, bigP = 0;
    int i, k, slot = -1;
    coop_gap_purge();
    for (i = 0; i < COOP_GAP_N; i++)
        if (s_gap_z[i] == 0)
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
            if (s_gap_z[k - 12] == 0)
                continue;
            a = s_gap_a[k - 12] + s_gap_z[k - 12];
        }
        a = (a + 32 + al - 1) & ~(al - 1);
        if (a < HW_MAIN_MEM || a >= lim)
            continue;
        b = coop_gap_next(a - 32, lim);
        if (b < a + 32 || coop_gap_over(a, 32))
            continue;
        n = b - 32 - a;
        for (w = (const u32 *)a; w < (const u32 *)(a + (n < size ? n : size)) && *w == COOP_GAP_POISON; w++)
            ;
        if (n > big)
            big = n, bigP = (u32)w - a; /* (log 192: the biggest hole, how much of it clean) */
        if (n < size || n >= bestN || w < (const u32 *)(a + size) || coop_gap_over(a, size))
            continue;
        best = a, bestN = n;
    }
    if (best == 0) {
        coop_log(192, (int)size, (int)big, (int)bigP);
        return 0;
    }
    s_gap_a[slot] = best;
    s_gap_z[slot] = size;
    coop_log(190, (int)(best & COOP_LOG_LOW24), (int)size, (int)(bestN >> 10));
    return (void *)best;
}
/* 1: ours, given back */
extern "C" int coop_gap_free(void *p) {
    int i = p != 0 ? coop_gap_find((u32)p) : -1;
    if (i < 0)
        return 0;
    if (!coop_gap_over(s_gap_a[i], s_gap_z[i]))
        MI_CpuFill32(p, COOP_GAP_POISON, s_gap_z[i]);
    s_gap_z[i] = 0;
    return 1;
}
#if !COOP_NOLS /* (no lockstep: the world transfer's only, late_arrival.inc) */
/* still ours, nothing over it */
extern "C" int coop_gap_ok(const void *p) {
    int i = coop_gap_find((u32)p);
    return i >= 0 && !coop_gap_over(s_gap_a[i], s_gap_z[i]);
}
#endif
static int coop_gap_has(const void *p) {
    int i;
    for (i = 0; i < COOP_GAP_N; i++)
        if (s_gap_z[i] != 0 && (u32)p - s_gap_a[i] < s_gap_z[i])
            return 1;
    return 0;
}
/* Heap_t::allocate(u32, int), the same but for one more try on the root heap,
   then where retail would stop: a root block from the ARM7 arena's heap, then
   from the sound heap's spare room in a stage (both below), then from the actors' heap (fragments
   of the root's free room add up to more than the biggest one: 4 players in
   Bob-omb Battlefield, the skybox's 35 KB, 34 KB in one block; the actors'
   heap has ~57 KB of one block before the actors come), keeping
   COOP_AN_GAMEKEEP there for them, else a hole between the overlays (an
   actor's few hundred bytes too). Each block goes back to the heap it lies
   in (coop_anim_heap_of), whichever heap it is freed through. 191: none */
#define COOP_AN_GAMEKEEP 0x800 /* (an actor that finds no room after: a hole, as for the root) */
/* The ARM7's main-RAM arena (OS_ARENA_MAIN_SUBPRIV, 0x023d80e0..0x023ff000 on
   retail, ~156 KB): the retail ARM7 takes nothing from it (all zero through a
   4-player session, wireless and sound on). Above COOP_EX_KEEP (left to the
   ARM7 in case), it becomes a heap of ours: where the root's allocations go
   once the root is full, before the actors' heap and the holes. 194: made.
   Unless a word of it is not zero: a loader lives there (nds-bootstrap in DS
   mode puts its card engine, its menu and its cheats in it; a flashcard's
   kernel too: issues #20 #32), and its free words between are its buffers */
#define COOP_EX_KEEP 0x2000
extern "C" unsigned int OS_GetArenaLo(int id);
extern "C" unsigned int OS_GetArenaHi(int id);
static HeapBase *s_ex_heap;
static u8 s_ex_tried;
static u16 s_ex_n; /* root allocations it took (195 every 64th) */
extern "C" HeapBase *coop_ex_heap(void) { return s_ex_heap; } /* (IRQ-safe: never makes it) */
#define COOP_MAIN_MEM_MASK (HW_MAIN_MEM_END - HW_MAIN_MEM - 1) /* (an address in the 4 MB) */
/* the arena 1 room it takes: within the last 240 KB, below the shared page */
#define COOP_EX_LO_MIN (HW_MAIN_MEM_END - 0x3c000u)
#define COOP_EX_HI_MAX (HW_MAIN_MEM_END - 0x1000u)
static void coop_ex_heap_in(void) { /* (the main loop's first frame: NNS heap calls are not for an IRQ) */
    u32 lo, hi, a;
    if (s_ex_tried)
        return;
    s_ex_tried = 1;
    lo = HW_MAIN_MEM | (OS_GetArenaLo(1) & COOP_MAIN_MEM_MASK); /* (the table's 0x027... mirror: the cached 4 MB) */
    hi = HW_MAIN_MEM | (OS_GetArenaHi(1) & COOP_MAIN_MEM_MASK);
    lo = (lo + COOP_EX_KEEP + 31) & ~31u;
    hi &= ~31u;
    for (a = lo; a < hi; a += sizeof(u32))
        if (*(volatile u32 *)a != 0)
            hi = lo; /* (a loader's: none of it) */
    if (lo >= COOP_EX_LO_MIN && hi <= COOP_EX_HI_MAX && hi > lo + 32768u)
        s_ex_heap = mHeap::Heap_t::create_root_heap((void *)lo, hi - lo);
    coop_log(194, (int)(lo & COOP_LOG_LOW24), (int)(hi - lo), s_ex_heap != 0);
}
/* The sound heap's spare room in a stage: where the root's allocations go
   after the ARM7 arena's heap, short or none (issue #51: a loader in the
   arena, Hazy Maze Cave with 2 players ~50 KB short, 191 on a white screen).
   The sound heap (1 MB, sound_init_archive) holds the resident groups, the
   stage's group above them (level s_heap_state_before_voices), the player's
   voices above that (sound_load_voice_group: again on a character change,
   the castle's doors), its power-up music above those (level
   s_heap_state_after_voices, sound_load_group_above_voices: again on each
   cap), the others' voices where there is room, below the music (voice.inc).
   Retail's download-play child makes a heap of its free room, loading no
   more sound (create_heap_in_sound_memory). In a stage, the room above the
   most the voices and a music can take there is the same until the next
   scene's group: a heap of ours, from the frame heap's tail (sound loads take
   its head; the saved levels keep our tail). Made when the root, its kept
   files and the ARM7 arena's heap are short; given back as soon as it is
   empty (a stage frees what it took by its end, before the next scene's
   group: the root as it was, castle grounds, Hazy Maze Cave and back). With
   no ARM7 arena's heap, the others' voices leave it COOP_SX_WANT
   (coop_sx_keep). 197: made (address, size, KB from the head) or none; 198:
   given back */
#define COOP_SX_VOICES 0x37100 /* the most above the stage's group: Mario's voices (CHAR_MARIO 178,592 bytes in
                                  sound_data.sdat), Wario's music (CHARBGM_WARIO 46,560), 3 levels of 64, a margin */
#define COOP_SX_MUSIC 0xb800   /* the most above the voices' level: Wario's music, its level */
#define COOP_SX_GAP 0x400      /* above the sound heap's head */
#define COOP_SX_MIN 0x4000     /* less room: no heap */
#define COOP_SX_WANT2 0x18000  /* the room the others' voices leave it with 2 consoles (Hazy Maze Cave: ~117 KB over */
#define COOP_SX_WANT4 0x24000  /* the root, the rest in the actors' heap), with 3 or 4 (Rainbow Ride ~139 KB) */
#define COOP_SX_SMALL 0x10000  /* less room above the voices' and the music's most (the castle's group, Tiny-Huge
                                  Island's, Cool, Cool Mountain's; their actors' heap ~130 KB free): no room left */
struct SndHeap;
extern struct SndHeap *s_snd_heap;     /* (sound_player.cpp) its first word: the frame heap */
extern int s_heap_state_before_voices; /* the level above the stage's group */
extern int s_heap_state_after_voices;  /* the level above the voices */
static HeapBase *s_sx_heap; /* the root's spill */
static u32 s_sx_lo, s_sx_end; /* its block, the frame heap's tail: from lo, the tail before */
#if COOP_NOLS /* no world transfer, so no heap for its tables (coop_sy_alloc): never one made */
#define s_sy_heap ((HeapBase *)0)
#else
static HeapBase *s_sy_heap; /* the world transfer's tables (coop_sy_alloc) */
static u32 s_sy_lo, s_sy_end; /* its block, the frame heap's tail */
#endif
static u8 s_sx_late; /* the spill's empty while the tables' was below it: its room back after theirs */
static NNSiFndFrmHeapHead *coop_sx_frame(void) {
    NNSiFndHeapHead *h = s_snd_heap != 0 ? *(NNSiFndHeapHead **)s_snd_heap : 0;
    return h != 0 ? (NNSiFndFrmHeapHead *)(h + 1) : 0;
}
/* every saved level of the frame heap whose tail is from: to */
static void coop_sx_levels(NNSiFndFrmHeapHead *f, u32 from, u32 to) {
    NNSiFndFrmHeapState *s;
    for (s = f->pState; s != 0; s = s->pPrevState)
        if ((u32)s->tailAllocator == from)
            s->tailAllocator = (void *)to;
}
/* the saved level's record (its tail: where that level's loads end), 0: none */
static NNSiFndFrmHeapState *coop_sx_state(NNSiFndFrmHeapHead *f, int level) {
    NNSiFndFrmHeapState *s;
    for (s = f->pState; s != 0 && s->tagName != (u32)level; s = s->pPrevState)
        ;
    return s;
}
static int coop_sx_empty(HeapBase *x) {
    return ((NNSiFndExpHeapHead *)(((ExpandableHeap *)x)->allocator + 1))->mbUsedList.head == 0;
}
/* the frame heap's tail from lo up as a heap of ours (*end: the tail before), 0: none */
static HeapBase *coop_sx_carve(NNSiFndFrmHeapHead *f, u32 lo, u32 *end) {
    u32 hi = (u32)f->tailAllocator & ~31u;
    HeapBase *x = 0;
    OSIntrMode m = OS_DisableInterrupts();
    *end = (u32)f->tailAllocator;
    if (NNS_FndAllocFromFrmHeapEx((NNSFndHeapHandle)((NNSiFndHeapHead *)f - 1), hi - lo, -32) == (void *)lo) {
        coop_sx_levels(f, *end, lo);
        if ((x = mHeap::Heap_t::create_root_heap((void *)lo, hi - lo)) == 0) {
            f->tailAllocator = (void *)*end;
            coop_sx_levels(f, lo, *end);
        }
    } else
        f->tailAllocator = (void *)*end; /* (no room after all: as it was) */
    OS_RestoreInterrupts(m);
    return x;
}
/* that heap gone, the tail back from lo to end if nothing was carved below it since: 1 */
static int coop_sx_uncarve(HeapBase *x, u32 lo, u32 end) {
    NNSiFndFrmHeapHead *f = coop_sx_frame();
    int back = 0;
    OSIntrMode m;
    x->destroy();
    m = OS_DisableInterrupts();
    if (f != 0 && (u32)f->tailAllocator == lo) {
        f->tailAllocator = (void *)end;
        coop_sx_levels(f, lo, end);
        back = 1;
    }
    OS_RestoreInterrupts(m);
    return back;
}
static void coop_sx_heap_in(void) {
    NNSiFndFrmHeapHead *f = coop_sx_frame();
    NNSiFndFrmHeapState *s;
    u32 lo, hi;
    if (f == 0 || s_sy_heap != 0 || g_current_scene == 0 || g_current_scene->actor_id_value != 3)
        return; /* (a stage's only; none below the tables') */
    if ((s = coop_sx_state(f, s_heap_state_before_voices)) == 0)
        return;
    lo = (u32)s + COOP_SX_VOICES;
    if ((s = coop_sx_state(f, s_heap_state_after_voices)) == 0)
        s = (NNSiFndFrmHeapState *)f->headAllocator; /* (none yet: the music above the head) */
    if (lo < (u32)s + COOP_SX_MUSIC)
        lo = (u32)s + COOP_SX_MUSIC;
    if (lo < (u32)f->headAllocator + COOP_SX_GAP)
        lo = (u32)f->headAllocator + COOP_SX_GAP;
    lo = (lo + 31) & ~31u;
    hi = (u32)f->tailAllocator & ~31u;
    if (hi < lo + COOP_SX_MIN) {
        coop_log(197, (int)(hi - (u32)f->headAllocator), 0, 0);
        return;
    }
    s_sx_heap = coop_sx_carve(f, lo, &s_sx_end);
    s_sx_lo = lo;
    coop_log(197, (int)(lo & COOP_LOG_LOW24), (int)(hi - lo), (int)((lo - (u32)f->headAllocator) >> 10));
}
static void coop_sx_heap_out(void) {
    if (!coop_sx_uncarve(s_sx_heap, s_sx_lo, s_sx_end))
        s_sx_late = 1; /* (the tables' below: after them) */
    s_sx_heap = 0;
    coop_log(198, (int)(s_sx_lo & COOP_LOG_LOW24), (int)(s_sx_end - s_sx_lo), s_sx_late);
}
static void *coop_sx_alloc(u32 size, int align) {
    void *p;
    if (s_sx_heap == 0)
        coop_sx_heap_in();
    if (s_sx_heap == 0)
        return 0;
    if ((p = s_sx_heap->v_allocate(size, align)) == 0 && coop_sx_empty(s_sx_heap))
        coop_sx_heap_out(); /* (made too small for it) */
    return p;
}
#if !COOP_NOLS /* (no lockstep: the world transfer's only, its one caller coop_spare_alloc_late below) */
/* The world transfer's tables (late_arrival.inc) when the ARM7 arena's heap
   and the spill's are short (4 players in Hazy Maze Cave with a loader: ~28
   KB, ~32 KB in the actors' heap that must keep its own): the rest of the
   sound heap's room, the voices' and music's margin above its head, for the
   few seconds of an arrival; given back with them. A sound read meanwhile does
   not fit (a cap's power-up music: silent), no spill heap is made below. 205:
   made (address, size, asked) or none; 220: given back */
static void coop_sy_heap_out(void) {
    u32 end = s_sx_late && s_sy_end == s_sx_lo ? s_sx_end : s_sy_end;
    if (coop_sx_uncarve(s_sy_heap, s_sy_lo, end) && end == s_sx_end)
        s_sx_late = 0;
    s_sy_heap = 0;
    coop_log(220, (int)(s_sy_lo & COOP_LOG_LOW24), (int)(end - s_sy_lo), 0);
}
static void *coop_sy_alloc(u32 size) {
    NNSiFndFrmHeapHead *f = coop_sx_frame();
    void *p;
    u32 lo;
    if (s_sy_heap == 0) {
        if (f == 0 || g_current_scene == 0 || g_current_scene->actor_id_value != 3)
            return 0;
        lo = ((u32)f->headAllocator + COOP_SX_GAP + 31) & ~31u;
        if (((u32)f->tailAllocator & ~31u) < lo + size + 256) { /* (the heap's head, the block's) */
            coop_log(205, 0, (int)((u32)f->tailAllocator - lo), (int)size);
            return 0;
        }
        s_sy_heap = coop_sx_carve(f, lo, &s_sy_end);
        s_sy_lo = lo;
        coop_log(205, (int)(lo & COOP_LOG_LOW24), (int)(s_sy_end - lo), (int)size);
        if (s_sy_heap == 0)
            return 0;
    }
    if ((p = s_sy_heap->v_allocate(size, 4)) == 0 && coop_sx_empty(s_sy_heap))
        coop_sy_heap_out();
    return p;
}
#endif
/* The sound heap's room above its head the others' voices leave (voice.inc,
   on top of the music's), consoles in play: with no ARM7 arena's heap and
   this one not made, in a stage, COOP_SX_WANT2 / 4 from its tail (all there
   is above the voices' and the music's most where the stage's group is big:
   Hazy Maze Cave, Tall, Tall Mountain), none where that is small. */
extern "C" u32 coop_sx_keep(int consoles) {
    NNSiFndFrmHeapHead *f = coop_sx_frame();
    NNSiFndFrmHeapState *s;
    u32 top, want = consoles > 2 ? COOP_SX_WANT4 : COOP_SX_WANT2;
    if (s_ex_heap != 0 || s_sx_heap != 0 || f == 0 || g_current_scene == 0 || g_current_scene->actor_id_value != 3 ||
        (s = coop_sx_state(f, s_heap_state_before_voices)) == 0)
        return 0;
    top = (u32)s + COOP_SX_VOICES;
    if ((u32)f->tailAllocator < top + COOP_SX_SMALL)
        return 0;
    top = (u32)f->tailAllocator - top;
    return top < want ? top : want;
}
/* a block of ours off the root (the world transfer's tables): the ARM7 arena's
   heap, else the sound heap's room; freed through the root (coop_anim_heap_free) */
extern "C" void *coop_spare_alloc(u32 size) {
    void *p = s_ex_heap != 0 ? s_ex_heap->v_allocate(size, 4) : 0;
    return p != 0 ? p : coop_sx_alloc(size, 4);
}
#if !COOP_NOLS /* (no lockstep: the world transfer's only, late_arrival.inc) */
/* the same, the last: the sound heap's margin (coop_sy_alloc) */
extern "C" void *coop_spare_alloc_late(u32 size) {
    return coop_sy_alloc(size);
}
#endif
static HeapBase *coop_anim_heap_of(HeapBase *h, const void *p) {
    HeapBase *g = g_game_heap, *x = s_ex_heap;
    if (x != 0 && h != x && (u32)p - (u32)x->heapStart < x->heap_size)
        return x;
    if ((x = s_sx_heap) != 0 && h != x && (u32)p - (u32)x->heapStart < x->heap_size)
        return x;
    if ((x = s_sy_heap) != 0 && h != x && (u32)p - (u32)x->heapStart < x->heap_size)
        return x;
    if (g != 0 && h != g && (u32)p - (u32)g->heapStart < g->heap_size &&
        (h == Memory::root_heap_ptr || (u32)p - (u32)h->heapStart >= h->heap_size))
        return g; /* (the root's own blocks are never in it; a heap carved from it keeps its own) */
    return h;
}
#if COOP_DEBUG && COOP_NOLS
/* (the lab, tools/heapsweep.py: in this scene, the least largest free block of the spill (the
   ARM7 arena's heap or the sound heap's room) and of the actors' heap, each read right after a
   root block went there; the blocks that went to each, then to the holes between the overlays) */
static u32 s_fb_uid; /* (the scene's unique_id: a new stage can take the old one's block) */
static u32 s_fb_least[2];
static u16 s_fb_n[3];
static void coop_fb_note(HeapBase *x, int k) {
    u32 f, uid = g_current_scene != 0 ? g_current_scene->unique_id : 0;
    if (s_fb_uid != uid) {
        s_fb_uid = uid;
        s_fb_least[0] = s_fb_least[1] = U32_MAX;
        s_fb_n[0] = s_fb_n[1] = s_fb_n[2] = 0;
    }
    s_fb_n[k]++;
    if (x != 0 && (f = x->v_max_allocatable_size()) < s_fb_least[k])
        s_fb_least[k] = f;
}
#define COOP_FB_NOTE(x, k) coop_fb_note(x, k)
#else
#define COOP_FB_NOTE(x, k) ((void)0)
#endif
#if COOP_NOLS
/* The root full while a level loads, no ARM7 arena's heap (a loader there): the 2D and the
   language's archives go now, 80 KB at the root's top, not once the level is up (coop_txt_out
   below). The credits in Hazy Maze Cave: their music leaves the sound heap no room, the cake's
   picture (42 KB, twice) found none. Not while a file of theirs is open or being copied out
   (s_arc_live: until unload_auto_mounted_archive, each read's end). 1: one of them was in */
static u8 s_arc_live;
static int coop_txt_shed(void);
#else
#define coop_txt_shed() 0
#endif
static void *coop_anim_heap_alloc(HeapBase *h, u32 size, int align) {
    void *p = h->v_allocate(size, align);
    if (p == 0 && h == Memory::root_heap_ptr && coop_anim_shed() != 0)
        p = h->v_allocate(size, align);
    if (p == 0 && (h->flags & 0x4000)) {
        HeapBase *g = g_game_heap, *x;
        if (h == Memory::root_heap_ptr && (x = coop_ex_heap()) != 0 &&
            (p = x->v_allocate(size, align)) != 0) {
            if ((s_ex_n++ & 63) == 0)
                coop_log(195, (int)size, (int)h->v_max_allocatable_size(), (int)x->v_max_allocatable_size());
            COOP_FB_NOTE(x, 0);
        } else if (h == Memory::root_heap_ptr && coop_txt_shed() && (p = h->v_allocate(size, align)) != 0) {
            ;
        } else if (h == Memory::root_heap_ptr && (p = coop_sx_alloc(size, align)) != 0) {
            if ((s_ex_n++ & 63) == 0) /* (the sound heap's room: its largest block negative) */
                coop_log(195, (int)size, (int)h->v_max_allocatable_size(), -(int)s_sx_heap->v_max_allocatable_size());
            COOP_FB_NOTE(s_sx_heap, 0);
        } else if (h == Memory::root_heap_ptr && g != 0 && g->v_max_allocatable_size() >= size + COOP_AN_GAMEKEEP &&
            (p = g->v_allocate(size, align)) != 0) {
            coop_log(193, (int)size, (int)h->v_max_allocatable_size(), (int)g->v_max_allocatable_size());
            COOP_FB_NOTE(g, 1);
        } else if ((p = coop_gap_alloc(size, align)) == 0) {
            coop_log(191, (int)size, (int)h->v_max_allocatable_size(), h == Memory::root_heap_ptr);
            OS_Terminate();
        } else
            COOP_FB_NOTE(0, 2);
    }
    return p;
}
static void coop_anim_heap_free(HeapBase *h, void *p) { /* Heap_t::deallocate */
    if (coop_gap_free(p))
        return;
    h = coop_anim_heap_of(h, p);
    h->v_deallocate(p);
    if (h == s_sx_heap && coop_sx_empty(h))
        coop_sx_heap_out(); /* (the last block from the sound heap's room) */
#if !COOP_NOLS
    else if (h == s_sy_heap && coop_sx_empty(h))
        coop_sy_heap_out();
#endif
}
static int coop_anim_heap_size(HeapBase *h, void *p) { /* Heap_t::size_of_block */
    int i = p != 0 ? coop_gap_find((u32)p) : -1, size;
    if (i >= 0)
        return (int)s_gap_z[i];
    size = (int)coop_anim_heap_of(h, p)->v_sizeof(p);
    if (size == -1 && (h->flags & 0x4000))
        OS_Terminate();
    return size;
}
static u32 coop_anim_heap_re(HeapBase *h, void *p, u32 size) { /* Heap_t::reallocate: ours shrink in place */
    int i = p != 0 ? coop_gap_find((u32)p) : -1;
    if (i < 0)
        return coop_anim_heap_of(h, p)->v_reallocate(p, size);
    size = (size + 31) & ~31u;
    if (size > s_gap_z[i])
        return 0;
    if (size < s_gap_z[i] && !coop_gap_over(s_gap_a[i], s_gap_z[i]))
        MI_CpuFill32((void *)(s_gap_a[i] + size), COOP_GAP_POISON, s_gap_z[i] - size);
    s_gap_z[i] = size;
    return size;
}
#if COOP_NOLS
/* An archived file whose archive is not mounted (ar1 out of the castle: the blue coin;
   en1...). Retail mounts the whole archive for it (get_archived_file_data, open_game_file:
   load_archive), then unmounts it once the file is copied out (unload_auto_mounted_archive):
   43 KB of the default heap for a 1.2 KB file, the root's first overflow in Rainbow Ride
   with 4 players. The file alone instead, read off the card at its place in the NARC
   (FS_OpenFileDirect, as the overlays' table is read), into a block at the heap's tail
   where the archive went; unload_auto_mounted_archive frees it. Any failure: retail's mount. */
extern "C" {
unsigned char *get_archived_file_data(unsigned int val);
int open_game_file(FSFile *file, unsigned int id);
void unload_auto_mounted_archive(void);
void unload_archive(int i);
int load_archive(int idx);
FSFileID make_rom_file_id(int arg);
void *NNS_FndGetArchiveFileByIndex(struct ArchiveHandle *arc, u32 index);
int NNS_FndOpenArchiveFileByIndex(FSFile *file, struct ArchiveHandle *arc, u32 index);
}
#define COOP_ARC_HEAD 16          /* a NARC's header, then its 3 chunks (magic, size): BTAF (the file count at +8,
                                     then each file's (start, end) from +12), BTNF (the names), GMIF (the bytes, from +8) */
#define COOP_ARC_GMIF 0x46494D47u /* 'GMIF' */
#define COOP_ARC_TAIL 16          /* (the archive's own alignment, from the tail: mount_archive_from_path) */
static void *s_arc_one; /* the file read alone, until unload_auto_mounted_archive */
static HeapBase *s_arc_one_heap;
static ArchiveListEntry *coop_arc_entry(u32 id, int *k) {
    int i;
    for (i = 0; i < ARCHIVE_TABLE_COUNT; i++)
        if (g_archive_table[i].first_file_id <= id && id < g_archive_table[i].end_file_id) {
            *k = i;
            return &g_archive_table[i];
        }
    return 0;
}
static int coop_arc_read(FSFile *f, u32 at, u32 *w, int n) {
    return FS_SeekFile(f, (s32)at, FS_SEEK_SET) && FS_ReadFile(f, w, n * 4) == n * 4;
}
/* the file `index` of the NARC at `path`, opened alone in the card's archive (0: not found) */
static int coop_arc_open_one(FSFile *f, const char *path, u32 index) {
    FSFile n;
    u32 w[3], se[2], at = 0;
    int k, ok = 0;
    FS_InitFile(&n);
    if (!FS_OpenFile(&n, path))
        return 0;
    w[1] = COOP_ARC_HEAD;
    for (k = 0; k < 3; k++) { /* (each chunk's head: at += the size before it) */
        at += w[1];
        if (!coop_arc_read(&n, at, w, 3) ||
            (k == 0 && (index >= (w[2] & 0xffff) || !coop_arc_read(&n, at + 12 + index * 8, se, 2))))
            break;
    }
    if (k == 3 && w[0] == COOP_ARC_GMIF && se[0] <= se[1] && at + 8 + se[1] <= FS_GetLength(&n)) {
        FS_InitFile(f);
        ok = FS_OpenFileDirect(f, n.arc, n.prop.file.top + at + 8 + se[0], n.prop.file.top + at + 8 + se[1], (u32)-1);
    }
    FS_CloseFile(&n);
    return ok;
}
static unsigned char *coop_arc_data(unsigned int val) { /* get_archived_file_data */
    ArchiveListEntry *e;
    FSFile f;
    HeapBase *h;
    void *p;
    u32 size;
    int i;
    if (val < ARCHIVED_FILE_ID_FIRST)
        return 0;
    if ((e = coop_arc_entry(val, &i)) == 0) {
        OS_Terminate();
        return 0;
    }
    if (e->archive == 0 && s_arc_one == 0 && coop_arc_open_one(&f, e->path, val - e->first_file_id)) {
        size = FS_GetLength(&f);
        h = Memory::default_heap_ptr;
        p = size != 0 ? Memory::allocate(size, -COOP_ARC_TAIL, h) : 0;
        if (p != 0) {
            DC_FlushRange(p, size);
            if (FS_ReadFile(&f, p, (s32)size) == (s32)size) {
                FS_CloseFile(&f);
                s_arc_one = p;
                s_arc_one_heap = h;
                return (unsigned char *)p;
            }
            Memory::deallocate(p, h);
        }
        FS_CloseFile(&f);
    }
    if (e->archive == 0) {
        if (load_archive(i))
            g_auto_mounted_archive = (signed char)i;
        if (e->archive == 0) {
            OS_Terminate();
            return 0;
        }
    }
    s_arc_live = 1;
    return (unsigned char *)NNS_FndGetArchiveFileByIndex(e->archive, val - e->first_file_id);
}
static int coop_arc_open(FSFile *file, unsigned int id) { /* open_game_file */
    ArchiveListEntry *e;
    int i, result = 0;
    FS_InitFile(file);
    if (id < ARCHIVED_FILE_ID_FIRST) {
        FSFileID arg;
        arg = make_rom_file_id((int)id);
        result = myFS_OpenFileFast(file, arg);
    } else if ((e = coop_arc_entry(id, &i)) != 0) {
        if (e->archive == 0 && coop_arc_open_one(file, e->path, id - e->first_file_id))
            return 1;
        if (e->archive == 0) {
            if (load_archive(i) != 0)
                g_auto_mounted_archive = (signed char)i;
            if (e->archive == 0) {
                OS_Terminate();
                return 0;
            }
        }
        FS_InitFile(file);
        s_arc_live = 1;
        result = NNS_FndOpenArchiveFileByIndex(file, e->archive, id - e->first_file_id);
    }
    if (result == 0)
        OS_Terminate();
    return result;
}
static void coop_arc_unload(void) { /* unload_auto_mounted_archive */
    s_arc_live = 0;
    if (s_arc_one != 0) {
        Memory::deallocate(s_arc_one, s_arc_one_heap);
        s_arc_one = 0;
    }
    if (g_auto_mounted_archive < 0)
        return;
    unload_archive(g_auto_mounted_archive);
    g_auto_mounted_archive = -1;
}
/* A file read whole into a new block (read_open_file_to_new_block: load_file, load_file_by_id). Retail reads it
   into a block at the heap's tail, then, one that is not compressed, copies it into a second of its own size.
   The credits' cake (42 KB) at each of their levels: 84 KB, the second over what Rainbow Ride leaves with a loader
   in the ARM7 arena, the 2D archives gone (coop_txt_shed). With no room in one block for the copy, the first is
   the file's: nothing copied. */
extern "C" {
void *read_open_file_to_new_block(FSFile *file, int flush);
int is_lz77_tagged(const void *a);
void decompress_lz16(void *src, void *dst);
}
#define COOP_FILE_LEAST 8 /* (a shorter one: retail stops) */
static void *coop_file_read_new(FSFile *file, int flush) {
    u32 size = FS_GetLength(file);
    u32 *raw;
    void *p;
    if (size <= COOP_FILE_LEAST)
        OS_Terminate();
    p = raw = (u32 *)Memory::allocate(size, -4);
    DC_FlushRange(raw, size);
    if (myFS_ReadFile(file, raw, (int)size) != (int)size)
        return 0;
    if (is_lz77_tagged(raw)) {
        size = get_lz_decompressed_size(raw + 1);
        p = Memory::allocate(size);
        decompress_lz16(raw + 1, p);
    } else if (Memory::default_heap_ptr->v_max_allocatable_size() >= size) {
        p = Memory::allocate(size);
        MI_CpuCopy8(raw, p, size);
    }
    if (p != raw)
        Memory::deallocate(raw);
    FS_CloseFile(file);
    unload_auto_mounted_archive();
    if (flush)
        DC_StoreRange(p, size);
    return p;
}
/* The 2D archive and the language's (c2d, ce?: load_text_narcs) stay mounted from the first
   level to the menu: 80 KB at the root heap's top, right where a full level runs out. Once a
   level is up (its 2D screens, HUD and font read in its init: g_stage_resources_ready) they
   go. Every later reader copies its file out (the pause menu's controls page, game over, the
   credits, coop_hud_retail): it gets that file alone (coop_arc_data); the error screen reads
   its fonts without the heap (coop_error.cpp). The next level's load_text_narcs mounts them
   again, at the top: the level below has gone by then. */
extern "C" s32 g_stage_resources_ready;
static u32 s_txt_uid; /* (the stage scene they went in: its unique_id) */
static int coop_txt_unload(void) {
    int i, n = 0;
    for (i = ARCHIVE_C2D; i < ARCHIVE_TABLE_COUNT; i++)
        if (i != ARCHIVE_AR1 && i != g_auto_mounted_archive && g_archive_table[i].archive != 0) { /* (ar1: the castle's, in the actors' heap) */
            unload_archive(i);
            n = 1;
        }
    return n;
}
static int coop_txt_shed(void) {
    return s_arc_live == 0 && g_current_scene != 0 && g_current_scene->actor_id_value == 3 && coop_is_active() && coop_txt_unload();
}
static void coop_txt_out(void) {
    if (g_current_scene == 0 || g_current_scene->actor_id_value != 3 || g_stage_resources_ready == 0 ||
        s_txt_uid == g_current_scene->unique_id || !coop_is_active())
        return;
    s_txt_uid = g_current_scene->unique_id;
    coop_txt_unload();
}
#endif
static void coop_anim_patch(char *fn, void *to) {
    volatile u32 *f = (volatile u32 *)(void *)fn;
    if (f[0] == COOP_ARM_LDR_PC_NEXT)
        return;
    f[0] = COOP_ARM_LDR_PC_NEXT; /* ldr pc, [pc, #-4] */
    f[1] = (u32)to;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
static void coop_anim_hook_in(void) {
    s_anim_hooked = 1;
    coop_anim_patch(_ZN5mHeap6Heap_t10deallocateEPv, (void *)&coop_anim_heap_free); /* (the free first: none of ours yet) */
    coop_anim_patch(_ZN5mHeap6Heap_t10reallocateEPvj, (void *)&coop_anim_heap_re);
    coop_anim_patch(_ZN5mHeap6Heap_t13size_of_blockEPv, (void *)&coop_anim_heap_size);
    coop_anim_patch(_ZN5mHeap6Heap_t8allocateEji, (void *)&coop_anim_heap_alloc);
#if COOP_NOLS
    coop_anim_patch((char *)(void *)&unload_auto_mounted_archive, (void *)&coop_arc_unload); /* (the free first) */
    coop_anim_patch((char *)(void *)&open_game_file, (void *)&coop_arc_open);
    coop_anim_patch((char *)(void *)&get_archived_file_data, (void *)&coop_arc_data);
    coop_anim_patch((char *)(void *)&read_open_file_to_new_block, (void *)&coop_file_read_new);
#endif
}
static void coop_anim_map_in(void) {
    u32 lo = U32_MAX, hi = 0, a;
    int i;
    s_anim_map_stats = 2;
    for (i = 0; i < COOP_AN_T; i++) {
        a = (u32)coop_anim_tab(i);
        if (a < lo)
            lo = a;
        if (a > hi)
            hi = a;
    }
    if (hi - lo >= sizeof(s_anim_map) * 64)
        return;
    for (i = 0; i < 32; i++)
        s_anim_map[i] = 0;
    for (i = 0; i < COOP_AN_T; i++) {
        a = (u32)coop_anim_tab(i) - lo;
        if (a & 7)
            return;
        s_anim_map[a >> 8] |= 1u << ((a >> 3) & 31);
    }
    s_anim_map_lo = lo;
    s_anim_map_stats = 1;
}
static int coop_anim_is_player(const SharedFileRef *f) {
    u32 a;
    int i;
    if (g_current_scene == 0 || g_current_scene->actor_id_value != 3 ||
        (u32)f - (u32)OV002_TEXT_START >= (u32)OV002_BSS_END - (u32)OV002_TEXT_START)
        return 0; /* the stage only: ov002 (the players') is loaded */
    if (s_anim_map_stats == 0)
        coop_anim_map_in();
    if (s_anim_map_stats == 1) {
        a = (u32)f - s_anim_map_lo;
        return a < sizeof(s_anim_map) * 64 && (a & 7) == 0 && (s_anim_map[a >> 8] >> ((a >> 3) & 31) & 1);
    }
    for (i = 0; i < COOP_AN_T; i++)
        if (coop_anim_tab(i) == f)
            return 1;
    return 0;
}
/* SharedFileRef::release, its last holder gone (num_refs 0) */
extern "C" void coop_file_free(SharedFileRef *f) {
    int i, why = -1;
    u32 size, idle;
    if (coop_anim_let_go()) {
        coop_anim_flush();
    } else if (f->file_ptr != 0 && coop_anim_is_player(f)) {
        if (Memory::default_heap_ptr != Memory::root_heap_ptr || coop_gap_has(f->file_ptr))
            why = 0;
        else if ((size = Memory::root_heap_ptr->size_of_block(f->file_ptr)) > COOP_AN_MAX)
            why = 1;
        else {
            if (!s_anim_hooked)
                coop_anim_hook_in();
            for (;;) {
                int old = -1;
                idle = 0;
                for (i = 0; i < s_anim_n; i++) {
                    CoopAnimEntry *e = &s_anim[i];
                    if (!coop_anim_ok(e) || e->f == f) { /* stale (or this handle's old block) */
                        coop_anim_drop(i);
                        i = -1;
                        idle = 0;
                        old = -1;
                        continue;
                    }
                    if (e->f->num_refs == 1) {
                        idle += e->size;
                        if (old < 0 || e->used - s_anim[old].used > 0x80000000u)
                            old = i;
                    }
                }
                if (s_anim_n < COOP_AN_N && idle + size <= COOP_AN_BYTES) {
                    if (!coop_anim_room())
                        why = 2; /* the heap too full: not this one, the kept ones stay (dropping
                                    them one by one seldom makes a fragmented heap's block big again) */
                    break;
                }
                if (old < 0) {
                    why = 2; /* all held, or the heap too full */
                    break;
                }
                coop_anim_drop(old);
#if COOP_LOG
                s_anim_out++;
#endif
            }
            if (why < 0) {
                CoopAnimEntry *e = &s_anim[s_anim_n++];
                e->f = f;
                e->ptr = f->file_ptr;
                e->size = size;
                e->used = ++s_anim_clock;
                e->id = f->fileID;
                e->busy = 0;
                f->num_refs = 1; /* ours */
#if COOP_LOG
                s_anim_kept++;
#endif
                return;
            }
        }
    }
#if COOP_LOG
    if (why >= 0) {
        s_anim_no[why]++;
        s_anim_no_id = (u16)f->fileID;
    }
#endif
    f->free_file();
}
/* One file a frame: wait, walk, run of each player's character not read
   ahead yet in this scene (a level load, a session start, a new character). */
static const u8 s_anim_pre_a[3] = {71, 72, 63};
static void coop_anim_preload(void) {
    int k, c;
    if (Memory::default_heap_ptr != Memory::root_heap_ptr || g_current_scene == 0 || g_current_scene->actor_id_value != 3)
        return;
    for (k = 0; k < 4; k++) { /* (every player slot: 2 to 4 players) */
        if (g_players[k] == 0)
            continue;
        c = g_players[k]->create_param & 3;
        if ((s_anim_pre_done >> c) & 1)
            continue;
        while (s_anim_pre_i < 3) {
            SharedFileRef *f = coop_anim_tab(s_anim_pre_a[s_anim_pre_i++] * 4 + c);
            if (f->num_refs == 0) {
                if (s_anim_n >= COOP_AN_N - 4 || !coop_anim_room()) {
                    s_anim_pre_done = 15; /* no room: none in this scene */
                    return;
                }
                if (dExtFrameCtrl_c::load_file(*f) != 0)
                    f->release(); /* -> coop_file_free: kept */
                return;
            }
        }
        s_anim_pre_i = 0;
        s_anim_pre_done |= (u8)(1 << c);
    }
}
/* every frame, before the scene spawn (coop_actor_hooks) */
extern "C" void coop_anim_tick(void) {
    int i;
    if (!s_anim_hooked)
        coop_anim_hook_in(); /* (from the first frame: a full heap anywhere) */
    if (!s_ex_tried)
        coop_ex_heap_in();
#if COOP_NOLS
    coop_txt_out();
#endif
    if (coop_anim_let_go()) {
        if (s_anim_n != 0)
            coop_anim_flush();
        s_anim_pre_done = s_anim_pre_i = 0;
    } else {
        s_anim_clock++;
        for (i = 0; i < s_anim_n; i++) {
            CoopAnimEntry *e = &s_anim[i];
            int held = coop_anim_ok(e) && e->f->num_refs > 1;
            if (held)
                e->used = s_anim_clock;
#if COOP_LOG
            if (held && !e->busy)
                s_anim_hit++;
#endif
            e->busy = (u8)held;
        }
        if (s_anim_pre_done != 15)
            coop_anim_preload();
    }
#if COOP_LOG
    if (++s_anim_log_frame >= 256) { /* over 256 frames: kept, taken again, pushed out, flushes;
                                now kept/bytes/root heap's largest free KB */
        u32 b = 0;
        s_anim_log_frame = 0;
        for (i = 0; i < s_anim_n; i++)
            b += s_anim[i].size;
        coop_log(54, (int)s_anim_kept, (int)s_anim_hit, (int)(s_anim_out * 1000 + s_anim_flush));
        coop_log(57, s_anim_n, (int)b, Memory::root_heap_ptr != 0 ? (int)(Memory::root_heap_ptr->v_max_allocatable_size() >> 10) : -1);
        if ((s_anim_no[0] | s_anim_no[1] | s_anim_no[2]) != 0 || s_anim_shed != 0) {
            coop_log(115, s_anim_no[0], s_anim_no[1], s_anim_no[2]);
            coop_log(116, s_anim_no_id, (int)s_anim_shed, s_anim_room_min);
        }
        s_anim_kept = s_anim_hit = s_anim_out = s_anim_flush = s_anim_shed = 0;
        s_anim_no[0] = s_anim_no[1] = s_anim_no[2] = 0;
        s_anim_room_min = 65535;
    }
#endif
}

#include "game/scene/versus_entry_object.h"
#define COOP_LOBBY_FILES 16 /* (coop_lobby_file) */
extern void *g_mb_segment_buffer;
/* The lobby figures' 16 files (M/L/W body, heads, waits, Luigi's head BTP,
   coop_lobby_mario_x below) and their table: on the root heap, they
   outlived the lobby (80 KB in every level). Released once the ENTRY scene
   is gone, so nothing draws them any more. */
extern "C" void coop_lobby_drop(void) {
    CoopSync *sy = coop_get_sync();
    CoopLobby *l = sy->lobby;
    SharedFileRef *m;
    int i;
    sy->lobby = 0;
    if (l == 0)
        return;
    m = (SharedFileRef *)l->fp;
    for (i = 0; i < COOP_LOBBY_FILES; i++)
        if (m[i].file_ptr != 0)
            m[i].release();
    ::operator delete[](l);
}
/* A scene about to be created, the old one gone (coop_sync_pre_scene,
   g_scene_alive 0: dScene_c::after_cleanup_resources): the
   lobby's files go now, before the next scene's init. Its first frame was
   too late: the main menu after "YOU ARE" takes 257 KB in one block at its
   init, which the French game's heap no longer had with them (a white
   screen, log 191). */
extern "C" void coop_lobby_drop_old(void) {
    if (g_mb_segment_buffer != 0 && coop_get_sync()->lobby != 0) {
        coop_lobby_drop();
        coop_log(196, (int)Memory::root_heap_ptr->v_max_allocatable_size(), 0, 0);
    }
}

/* The co-op lobby (scene ENTRY, 6) shows each player as the character saved
   in the host's file (arc0 body + head, and the unused per-character lobby
   waits) in place of the lobby's Yoshi, from coop_tick, every lobby frame.
   A player whose own file lost that character's cap (coop_lobby_cap) gets
   its capless head (the one daPly_c draws then: no texture sequence, Luigi's
   BTP is the cap head's). Files: per character M, L, W: body, head, wait,
   wait_end; Luigi's head BTP; M, L, W's capless heads. (code, not a table: a
   mod's .rodata does not survive the link) The dressing's code is in the lobby scene's
   overlay (ov075, tools/fast_mod_build.py OV_SECTIONS): only an ENTRY scene with its
   figures runs it; the files' release (coop_lobby_drop) stays resident. */
#pragma define_section coop_rmui ".coop_rmui" ".coop_rmui_bss" RWX
#pragma section coop_rmui begin
static u16 coop_lobby_file(u32 i) {
    switch (i) {
    case 0: return 0x8083; case 1: return 0x8081; case 2: return 1283; case 3: return 1284;
    case 4: return 0x8080; case 5: return 0x807e; case 6: return 1260; case 7: return 1261;
    case 8: return 0x80ba; case 9: return 0x80b8; case 10: return 1363; case 11: return 1364;
    case 13: return 0x8082; case 14: return 0x807f; case 15: return 0x80b9; /* (player_states.cpp *_HEAD_NOCAP_BMD) */
    default: return 32805; /* L_tx_headtrans.btp: Luigi's head shows its frame 0 */
    }
}
#pragma section coop_rmui end
extern "C" int coop_lobby_char(int slot);
/* A figure as character c (3: the lobby's own Yoshi), capless (nc) or not.
   Once a scene a figure is the lobby's Yoshi (VsEntryPlayer::init); a figure
   is dressed again only when its look changes (the rooms' preview swaps
   them as the guest moves through the list, rooms.inc), a Yoshi made again
   as init made it, its colour the one init gave its seat. */
struct EntAnimSlot { /* (versus_entry_object.cpp) */
    u16 fileID;
    u8 num_refs;
    BCAFile *file;
};
extern ModelFileRef s_ent_obj_yoshi_model, s_ent_obj_yoshi_head_model;
extern AnimationFileRef s_ent_obj_y_head_eat_anim;
extern TexPatternFileRef s_ent_obj_y_tx_wait_tex_seq;
extern EntAnimSlot *s_wait_anims_by_player[];
static u8 s_dress_look[4];     /* each figure's look + 1 (c | nc << 2): 0 the lobby's Yoshi */
static s32 s_dress_yoshi_colour[4];
static u32 s_dress_scene;      /* the lobby they are of: its scene's unique_id */
#pragma section coop_rmui begin
extern "C" void coop_lobby_dress(CoopLobby *l, VsEntryPlayer *f, int p, int c, int nc) {
    SharedFileRef *m = (SharedFileRef *)l->fp;
    BMDFile *head;
    u32 i, k;
    int look = c == 3 ? 0 : (c | nc << 2) + 1;
    /* a new lobby: its figures are Yoshis. Told by the scene's number, not
       its address: the lobby after a Save & Quit (HOST or JOIN again) is
       made where the last one was, and its Yoshis kept the last one's
       looks, so a figure whose look had not changed stayed a Yoshi (the
       host's figures, the hovered room's host on a guest: issue #56) */
    if (s_dress_scene != g_current_scene->unique_id) {
        s_dress_scene = g_current_scene->unique_id;
        for (i = 0; i < 4; i++)
            s_dress_look[i] = 0;
    }
    if (s_dress_look[p] == look)
        return;
    if (s_dress_look[p] == 0)
        s_dress_yoshi_colour[p] = f->m_material_color; /* (its seat's, set by init) */
    s_dress_look[p] = (u8)look;
    if (c == 3) { /* the lobby's Yoshi again (VsEntryPlayer::init) */
        f->m_model.set_file((BMDFile *)s_ent_obj_yoshi_model.file_ptr, 1, 1);
        f->m_material_color = s_dress_yoshi_colour[p];
        f->m_animation.set_file((BMDFile *)s_ent_obj_yoshi_head_model.file_ptr, 1, 1);
        f->m_animation.set_anim((BCAFile *)s_ent_obj_y_head_eat_anim.file_ptr, ANIM_LOOP, FX32_ONE, 0);
        dExtAnmTexPat_c::prepare(*(BMDFile *)s_ent_obj_yoshi_head_model.file_ptr, *(BTPFile *)s_ent_obj_y_tx_wait_tex_seq.file_ptr);
        f->m_texture_sequence.set_file(*(BTPFile *)s_ent_obj_y_tx_wait_tex_seq.file_ptr, ANIM_LOOP, FX32_ONE, 0);
        f->m_model.set_anim(*s_wait_anims_by_player[p]->file, 0, ANIM_LOOP, FX32_ONE, 0);
        return;
    }
    k = (u32)c * 4;
    i = nc ? 13 + (u32)c : k + 1; /* the head */
    head = (BMDFile *)m[i].file_ptr;
    ((BMDFile *)m[k].file_ptr)->num_materials = (u16)l->nmat[k]; /* real counts while */
    head->num_materials = (u16)l->nmat[i]; /* set_file builds */
    f->m_animation.set_file(head, 1, 1); /* the head, where the Yoshi's was */
    if (c == 1 && !nc)
        f->m_texture_sequence.set_file(*(BTPFile *)m[12].file_ptr, 0, 0, 0); /* Luigi: held on frame 0 */
    else {
        f->m_texture_sequence.file = (BTPFile *)l->btp; /* no Yoshi eyes */
        f->m_texture_sequence.curr_frame = 0;
    }
    f->m_model.set_file((BMDFile *)m[k].file_ptr, 1, 1);
    f->m_model.set_anim(*(BCAFile *)m[k + 2].file_ptr, 0, 0, 4096, 0);
    f->m_model.data.model_file->num_materials = 0; /* the lobby paints its Yoshi colour into */
    f->m_animation.data.model_file->num_materials = 0; /* every material it counts: none */
}
#pragma section coop_rmui end
extern "C" int coop_rooms_preview(int p, int *c, int *nc); /* (coop_native/rooms.inc) */
extern "C" int coop_lobby_cap(int slot, int c); /* coop_four.cpp: 1 capless, 0 not, -1 not known yet */
static void coop_lobby_mario_up(dEntObj_c *e); /* (ov075) */
extern "C" void coop_lobby_mario_x(void) {
    u8 *sc = (u8 *)g_current_scene;
    dEntObj_c *e;
    if (sc == 0 || *(u16 *)(sc + 12) != 6 || (e = *(dEntObj_c **)(sc + 80)) == 0) {
        if (g_mb_segment_buffer != 0)
            coop_lobby_drop(); /* its files (80 KB on the root heap) go */
        return;
    }
    if (g_mb_segment_buffer != 0)
        coop_lobby_mario_up(e); /* (an ENTRY scene alive with its figures: coop_entry_frame) */
}
#pragma section coop_rmui begin
static void coop_lobby_mario_up(dEntObj_c *e) {
    SharedFileRef *m;
    CoopSync *sy;
    CoopLobby *l;
    VsEntryPlayer *f;
    u32 i;
    int p, c, nc;
    sy = coop_get_sync();
    if (sy->lobby == 0) {
        l = (CoopLobby *)::operator new[](sizeof(CoopLobby));
        if (l == 0)
            return;
        for (i = 0; i < sizeof(CoopLobby) / 4; i++)
            ((u32 *)l)[i] = 0;
        l->btp[0] = 65535; /* the empty eye sequence: any frame the counter reaches */
        sy->lobby = l;
        m = (SharedFileRef *)l->fp;
        for (i = 0; i < COOP_LOBBY_FILES; i++) {
            m[i].init_handle(coop_lobby_file(i));
            if (i == 12)
                dExtAnmTexPat_c::load_file(m[i]);
            else if (i < 12 && (i & 3) >= 2)
                dExtFrameCtrl_c::load_file(m[i]);
            else
                dExtSimpleModel_c::load_file(m[i]);
        }
        for (i = 0; i < COOP_LOBBY_FILES; i++)
            if (m[i].file_ptr == 0) {
                l->done[0] = l->done[1] = l->done[2] = l->done[3] = 1; /* (missing: the Yoshis stay) */
                return;
            }
        dExtAnmTexPat_c::prepare(*(BMDFile *)m[5].file_ptr, *(BTPFile *)m[12].file_ptr);
        for (i = 0; i < COOP_LOBBY_FILES; i++)
            if (i != 12)
                l->nmat[i] = ((BMDFile *)m[i].file_ptr)->num_materials;
    }
    l = sy->lobby;
    for (p = 0; p < 4; p++) {
        f = &e->m_players[p];
        if (l->done[p] || f->m_model.data.model_file == 0 || f->m_animation.data.model_file == 0)
            continue;
        if (coop_rooms_preview(p, &c, &nc)) { /* the room hovered (1.3.8, rooms.inc): its line-up, a figure re-dressed at once */
            coop_lobby_dress(l, f, p, c, nc);
            continue;
        }
        c = coop_lobby_char(p);
        if (c < 0)
            continue; /* not known yet */
        nc = c == 3 ? 0 : coop_lobby_cap(p, c);
        if (nc < 0)
            continue; /* its cap not known yet */
        coop_lobby_dress(l, f, p, c, nc);
        l->done[p] = 1;
    }
}
#pragma section coop_rmui end
