/* sm64ds-coop: the players' animation files kept loaded. A mods/extra file
   (no retail slot).
   daPly_c::SetAnim releases the old BCA and loads the new one; outside VS
   nothing else holds them, so every animation change frees a file and
   LZ-decompresses another (~0.6 ms, ~5 ms for Y/L/W_wait, for each player
   on both consoles). SharedFilePtr::Release now ends in Coop_FileFree
   instead of func_02017c24: a player animation file whose last holder lets
   go is kept, with one reference of its own, so its next LoadFile only
   counts it (1 -> 2; the offsets were rebased by its first load and are not
   rebased again). The bytes are the file's, decompressed once, as a fresh
   load would give: a pure cache, nothing a frame computes changes.
     - The player's files: the handles of data_ov002_020ff480 (anims 0-48)
       AND of data_ov002_020ff790 right after it (anims 49-183: wait, walk,
       run...). SetAnim indexes the two as one table, anim * 4 + character.
     - Bounded: COOP_AN_N files, COOP_AN_BYTES kept while unused, and only
       while the root heap keeps a free block of COOP_AN_ROOM; the one
       unused longest goes first.
     - Only from the root heap (the default heap when it is released, the
       heap retail would free it to); freed there explicitly.
     - Heap_t::Allocate is hooked: a root allocation that fails first lets
       every unused kept file go, then tries again (retail's fail-fast after).
     - Read ahead, one file a frame: wait, walk and run of each player's
       character (the other's too), the first frames it is seen in a scene.
     - Let go (every kept reference handed back, so the last holder frees
       as retail does) as soon as a scene change is asked (gNextSceneId)
       or no scene is alive (data_02092660), before the stage's actors go
       and the next scene loads. A handle reset under it (its overlay
       reloaded) leaves the block to it alone: freed. */
#include "types.h"
#include "coop.h"
#include "fBase_c.h"
#include "SharedFilePtr.h"
#include "dExtFrameCtrl_c.h"
#include "Memory.h"
#include "Heap.h"
#include "nitro/os/cache.h"
#include "nitro/os/system.h"

extern SharedFilePtr *const data_ov002_020ff480[196];
extern SharedFilePtr *const data_ov002_020ff790[540]; /* (AnimFile) the same table's rest */
extern "C" char OV002_TEXT_START[], OV002_BSS_END[];
extern "C" unsigned int gLastUsedFileID;
extern "C" u16 gNextSceneId;
extern "C" u8 data_02092660;
extern "C" char _ZN5mHeap6Heap_t8AllocateEji[];
extern fBase_c *gCurrentScene;
extern fBase_c *gPlayers[]; /* (daPly_c) only param1 read */

#define COOP_AN_T 736        /* 184 anims * 4 characters */
#define COOP_AN_N 48
#define COOP_AN_BYTES 0x18000 /* unused files kept, at most (a wait animation is ~8.6 KB) */
#define COOP_AN_MAX 0x3000    /* a bigger file is not kept */
#define COOP_AN_ROOM 0x10000  /* the root heap's largest free block, kept above this */

struct CoopAnEnt {
    SharedFilePtr *f;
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
#if COOP_PERF
static u32 sAnKept, sAnHit, sAnOut, sAnFlush, sAnShed;
static u16 sAnLogFr, sAnRoomMin = 0xffff;
static u16 sAnNo[3], sAnNoId; /* (log 115) a player file not kept: not the root heap, too big, no room */
#endif

static SharedFilePtr *Coop_AnTab(int i) {
    return i < 196 ? data_ov002_020ff480[i] : data_ov002_020ff790[i - 196];
}
/* still the handle we keep: the same file, the same block, held */
static int Coop_AnOk(const CoopAnEnt *e) {
    const SharedFilePtr *f = e->f;
    return f->filePtr == e->ptr && f->fileID == e->id && f->numRefs != 0;
}
static int Coop_AnLetGo(void) {
    return gNextSceneId != 0x187 || data_02092660 == 0;
}
static void Coop_AnFree(void *p) {
    Memory::Deallocate(p, Memory::rootHeapPtr);
}
/* the root heap's largest free block stays over COOP_AN_ROOM */
static int Coop_AnRoom(void) {
    u32 r = Memory::rootHeapPtr->VMaxAllocatableSize();
#if COOP_PERF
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
        if (e->f->filePtr != e->ptr)
            Coop_AnFree(e->ptr);
    } else if (--e->f->numRefs == 0) {
        gLastUsedFileID = e->id;
        Coop_AnFree(e->ptr);
        e->f->filePtr = 0;
    }
    sAn[i] = sAn[--sAnN];
}
extern "C" void Coop_AnimFlush(void) {
#if COOP_PERF
    if (sAnN != 0)
        sAnFlush++;
#endif
    while (sAnN != 0)
        Coop_AnDrop(sAnN - 1);
}
/* every unused kept file (and stale entry) let go; how many */
static int Coop_AnShed(void) {
    int i, n = 0;
    unsigned int id = gLastUsedFileID; /* (the file being loaded keeps its name) */
    for (i = sAnN - 1; i >= 0; i--)
        if (!Coop_AnOk(&sAn[i]) || sAn[i].f->numRefs == 1) {
            Coop_AnDrop(i);
            n++;
        }
    gLastUsedFileID = id;
#if COOP_PERF
    if (n != 0)
        sAnShed++;
#endif
    return n;
}
/* Heap_t::Allocate(u32, int), the same but for one more try on the root heap */
static void *Coop_AnHeapAlloc(Heap *h, u32 size, int align) {
    void *p = h->VAllocate(size, align);
    if (p == 0 && h == Memory::rootHeapPtr && Coop_AnShed() != 0)
        p = h->VAllocate(size, align);
    if (p == 0 && (h->flags & 0x4000))
        OS_Terminate();
    return p;
}
static void Coop_AnHookIn(void) {
    volatile u32 *f = (volatile u32 *)(void *)_ZN5mHeap6Heap_t8AllocateEji;
    sAnHooked = 1;
    if (f[0] == 0xe51ff004u)
        return;
    f[0] = 0xe51ff004u; /* ldr pc, [pc, #-4] */
    f[1] = (u32)(void *)&Coop_AnHeapAlloc;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
static void Coop_AnMapIn(void) {
    u32 lo = 0xffffffffu, hi = 0, a;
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
static int Coop_AnIsPly(const SharedFilePtr *f) {
    u32 a;
    int i;
    if (gCurrentScene == 0 || gCurrentScene->actorID != 3 ||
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
/* SharedFilePtr::Release, its last holder gone (numRefs 0) */
extern "C" void Coop_FileFree(SharedFilePtr *f) {
    int i, why = -1;
    u32 size, idle;
    if (Coop_AnLetGo()) {
        Coop_AnimFlush();
    } else if (f->filePtr != 0 && Coop_AnIsPly(f)) {
        if (Memory::defaultHeapPtr != Memory::rootHeapPtr)
            why = 0;
        else if ((size = Memory::rootHeapPtr->Sizeof(f->filePtr)) > COOP_AN_MAX)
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
                    if (e->f->numRefs == 1) {
                        idle += e->size;
                        if (old < 0 || e->used - sAn[old].used > 0x80000000u)
                            old = i;
                    }
                }
                if (sAnN < COOP_AN_N && idle + size <= COOP_AN_BYTES && Coop_AnRoom())
                    break;
                if (old < 0) {
                    why = 2; /* all held, or the heap too full */
                    break;
                }
                Coop_AnDrop(old);
#if COOP_PERF
                sAnOut++;
#endif
            }
            if (why < 0) {
                CoopAnEnt *e = &sAn[sAnN++];
                e->f = f;
                e->ptr = f->filePtr;
                e->size = size;
                e->used = ++sAnClock;
                e->id = f->fileID;
                e->busy = 0;
                f->numRefs = 1; /* ours */
#if COOP_PERF
                sAnKept++;
#endif
                return;
            }
        }
    }
#if COOP_PERF
    if (why >= 0) {
        sAnNo[why]++;
        sAnNoId = (u16)f->fileID;
    }
#endif
    f->func_02017c24();
}
/* One file a frame: wait, walk, run of each player's character not read
   ahead yet in this scene (a level load, a session start, a new character). */
static const u8 sAnPreA[3] = {0x47, 0x48, 0x3f};
static void Coop_AnPreload(void) {
    int k, c;
    if (Memory::defaultHeapPtr != Memory::rootHeapPtr || gCurrentScene == 0 || gCurrentScene->actorID != 3)
        return;
    for (k = 0; k < 2; k++) {
        if (gPlayers[k] == 0)
            continue;
        c = gPlayers[k]->param1 & 3;
        if ((sAnPreDone >> c) & 1)
            continue;
        while (sAnPreI < 3) {
            SharedFilePtr *f = Coop_AnTab(sAnPreA[sAnPreI++] * 4 + c);
            if (f->numRefs == 0) {
                if (sAnN >= COOP_AN_N - 4 || !Coop_AnRoom()) {
                    sAnPreDone = 0xf; /* no room: none in this scene */
                    return;
                }
                if (dExtFrameCtrl_c::LoadFile(*f) != 0)
                    f->Release(); /* -> Coop_FileFree: kept */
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
    if (Coop_AnLetGo()) {
        if (sAnN != 0)
            Coop_AnimFlush();
        sAnPreDone = sAnPreI = 0;
    } else {
        sAnClock++;
        for (i = 0; i < sAnN; i++) {
            CoopAnEnt *e = &sAn[i];
            int held = Coop_AnOk(e) && e->f->numRefs > 1;
            if (held)
                e->used = sAnClock;
#if COOP_PERF
            if (held && !e->busy)
                sAnHit++;
#endif
            e->busy = (u8)held;
        }
        if (sAnPreDone != 0xf)
            Coop_AnPreload();
    }
#if COOP_PERF
    if (++sAnLogFr >= 256) { /* over 256 frames: kept, taken again, pushed out, flushes;
                                now kept/bytes/root heap's largest free KB */
        u32 b = 0;
        sAnLogFr = 0;
        for (i = 0; i < sAnN; i++)
            b += sAn[i].size;
        Coop_Log(54, (int)sAnKept, (int)sAnHit, (int)(sAnOut * 1000 + sAnFlush));
        Coop_Log(57, sAnN, (int)b, Memory::rootHeapPtr != 0 ? (int)(Memory::rootHeapPtr->VMaxAllocatableSize() >> 10) : -1);
        if ((sAnNo[0] | sAnNo[1] | sAnNo[2]) != 0 || sAnShed != 0) {
            Coop_Log(115, sAnNo[0], sAnNo[1], sAnNo[2]);
            Coop_Log(116, sAnNoId, (int)sAnShed, sAnRoomMin);
        }
        sAnKept = sAnHit = sAnOut = sAnFlush = sAnShed = 0;
        sAnNo[0] = sAnNo[1] = sAnNo[2] = 0;
        sAnRoomMin = 0xffff;
    }
#endif
}
