/* sm64ds-coop: the actor list's lookups by index. A mods/extra file: no
   retail slot.

   dActor_c::FindWithID (by uniqueID) and FindWithActorID (the next of an
   actor ID) walk the global actor list (sActorList, every dActor_c's
   mActorListNode, in creation order), two cache lines a node (the node,
   its owner's id): ~200 nodes, ~18,000 cycles a call on a real DS (main
   RAM line fills), a few percent of every frame in a busy level (lab
   LAB_CACHE profile: 3-4 % of the DS's time in Hazy Maze Cave). Here an
   index answers them, the same answers:
     - a hash of uniqueID -> node (ids are never reused: one node each);
     - per actor ID, the nodes in list order (a node only ever joins at the
       list's end, LinkedList_PushBack, and leaves anywhere, LinkedList_Remove: each
       ID's chain keeps the list's relative order).
   The two list functions are taken over (the same list work, then the
   index's, for sActorList alone); the index is built from the list when
   they are hooked (actors may exist by then) and whenever it overflowed
   (COOP_AI_N nodes) once the list is short enough again. A lookup the
   index cannot answer (no index, an `after` of another ID) walks the list
   as retail. */
#include "types.h"
#include "dActor_c.h"
#include "fListNode.h"
#include "nitro/os/cache.h"
#include "nitro/os/system.h"

struct CoopAiList {
    fLiNdBa_c *first;
    fLiNdBa_c *last;
};
extern CoopAiList sActorList; /* mods/d_actor.cpp's ActorList */

#define COOP_AI_N 512   /* nodes indexed at most */
#define COOP_AI_H 1024  /* hash slots (a power of 2, twice the nodes) */
#define COOP_AI_IDS 0x200
struct CoopAi {
    u32 uid;
    fLiNdBa_c *node;
    s16 nx, pv; /* the same actor ID's next / previous (pool index, -1 none) */
    u16 id;
};
static CoopAi sAi[COOP_AI_N];
static s16 sAiH[COOP_AI_H];  /* pool index + 1, 0 empty */
static s16 sAiHd[COOP_AI_IDS], sAiTl[COOP_AI_IDS];
static s16 sAiFree;          /* the free pool entries' chain (through nx) */
static u8 sAiOn;             /* the index holds every node of the list */
static u16 sAiN;

static inline u32 Coop_AiHash(u32 uid) { return (uid * 0x9e3779b1u) >> 22; } /* (10 bits) */

static void Coop_AiClear(void) {
    int i;
    for (i = 0; i < COOP_AI_H; i++)
        sAiH[i] = 0;
    for (i = 0; i < COOP_AI_IDS; i++)
        sAiHd[i] = sAiTl[i] = -1;
    for (i = 0; i < COOP_AI_N; i++)
        sAi[i].nx = (s16)(i + 1 < COOP_AI_N ? i + 1 : -1);
    sAiFree = 0;
    sAiN = 0;
}
/* 0: no room (the index is then off) */
static int Coop_AiAdd(fLiNdBa_c *n) {
    fBase_c *o = n->owner;
    u32 uid = o->uniqueID, h = Coop_AiHash(uid), id = (u16)o->actorID;
    s16 k = sAiFree;
    CoopAi *e;
    if (k < 0 || id >= COOP_AI_IDS)
        return 0;
    e = &sAi[k];
    sAiFree = e->nx;
    e->uid = uid;
    e->node = n;
    e->id = (u16)id;
    e->nx = -1;
    e->pv = sAiTl[id];
    if (sAiTl[id] >= 0)
        sAi[sAiTl[id]].nx = k;
    else
        sAiHd[id] = k;
    sAiTl[id] = k;
    while (sAiH[h] != 0)
        h = (h + 1) & (COOP_AI_H - 1);
    sAiH[h] = (s16)(k + 1);
    sAiN++;
    return 1;
}
static int Coop_AiSlot(u32 uid) { /* its hash slot, -1 none */
    u32 h = Coop_AiHash(uid);
    s16 v;
    while ((v = sAiH[h]) != 0) {
        if (sAi[v - 1].uid == uid)
            return (int)h;
        h = (h + 1) & (COOP_AI_H - 1);
    }
    return -1;
}
static void Coop_AiDel(fLiNdBa_c *n) {
    int h = Coop_AiSlot(n->owner->uniqueID), j;
    s16 k;
    CoopAi *e;
    if (h < 0 || sAi[sAiH[h] - 1].node != n) { /* (not ours: the index no longer holds the list) */
        sAiOn = 0;
        return;
    }
    k = (s16)(sAiH[h] - 1);
    e = &sAi[k];
    if (e->pv >= 0)
        sAi[e->pv].nx = e->nx;
    else
        sAiHd[e->id] = e->nx;
    if (e->nx >= 0)
        sAi[e->nx].pv = e->pv;
    else
        sAiTl[e->id] = e->pv;
    e->nx = sAiFree;
    sAiFree = k;
    sAiN--;
    /* the slot out, the probe chain after it moved back (linear probing) */
    sAiH[h] = 0;
    for (j = (h + 1) & (COOP_AI_H - 1); sAiH[j] != 0; j = (j + 1) & (COOP_AI_H - 1)) {
        u32 home = Coop_AiHash(sAi[sAiH[j] - 1].uid);
        /* it may sit at h when its home is not in (h, j] (cyclically) */
        if (((j - (int)home) & (COOP_AI_H - 1)) >= ((j - h) & (COOP_AI_H - 1))) {
            sAiH[h] = sAiH[j];
            sAiH[j] = 0;
            h = j;
        }
    }
}
static void Coop_AiBuild(void) {
    fLiNdBa_c *n;
    Coop_AiClear();
    sAiOn = 1;
    for (n = sActorList.first; n != 0; n = n->next)
        if (!Coop_AiAdd(n)) {
            sAiOn = 0;
            return;
        }
}

/* LinkedList_PushBack: append to a list (any list) */
struct CoopAiL {
    fLiNdBa_c *head;
    fLiNdBa_c *tail;
};
static int Coop_AiAppend(CoopAiL *l, fLiNdBa_c *n) {
    fLiNdBa_c *old;
    if (n == 0)
        return 0;
    old = l->tail;
    if (old != 0) {
        old->next = n;
        n->prev = l->tail;
    } else {
        l->head = n;
    }
    l->tail = n;
    if (l == (CoopAiL *)(void *)&sActorList && sAiOn && !Coop_AiAdd(n))
        sAiOn = 0;
    return 1;
}
/* LinkedList_Remove: take out of a list (any list) */
static int Coop_AiRemove(CoopAiL *l, fLiNdBa_c *n) {
    if (n == 0)
        return 0;
    if (l == (CoopAiL *)(void *)&sActorList && sAiOn)
        Coop_AiDel(n);
    if (n->prev != 0) {
        n->prev->next = n->next;
    } else {
        if (n == l->head)
            l->head = n->next;
    }
    if (n->next != 0) {
        n->next->prev = n->prev;
    } else {
        if (n == l->tail)
            l->tail = n->prev;
    }
    n->prev = 0;
    n->next = 0;
    return 1;
}

/* dActor_c::FindWithID */
static dActor_c *Coop_AiFindId(u32 id) {
    fLiNdBa_c *n;
    if (sAiOn) {
        int h = Coop_AiSlot(id);
        return h < 0 ? 0 : (dActor_c *)sAi[sAiH[h] - 1].node->owner;
    }
    for (n = sActorList.first; n != 0; n = n->next)
        if (n->owner->uniqueID == id)
            return (dActor_c *)n->owner;
    return 0;
}
/* dActor_c::FindWithActorID */
static dActor_c *Coop_AiFindKind(u32 actorID, dActor_c *after) {
    fLiNdBa_c *n;
    if (sAiOn && actorID < COOP_AI_IDS) {
        s16 k;
        if (after == 0) {
            k = sAiHd[actorID];
            return k < 0 ? 0 : (dActor_c *)sAi[k].node->owner;
        }
        if ((u32)after->actorID == actorID) {
            int h = Coop_AiSlot(after->uniqueID);
            if (h >= 0 && sAi[sAiH[h] - 1].node == &after->mActorListNode) {
                k = sAi[sAiH[h] - 1].nx;
                return k < 0 ? 0 : (dActor_c *)sAi[k].node->owner;
            }
        }
    }
    for (n = after != 0 ? after->mActorListNode.next : sActorList.first; n != 0; n = n->next)
        if ((u32)n->owner->actorID == actorID)
            return (dActor_c *)n->owner;
    return 0;
}

extern "C" int LinkedList_PushBack(void *l, void *n);
extern "C" int LinkedList_Remove(void *l, void *n);
extern "C" char _ZN8dActor_c10FindWithIDEj[], _ZN8dActor_c15FindWithActorIDEjPS_[];
static void Coop_AiPatch(void *fn, void *to) {
    volatile u32 *f = (volatile u32 *)fn;
    f[0] = 0xe51ff004u; /* ldr pc, [pc, #-4] */
    f[1] = (u32)to;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
/* every frame (Coop_ActorHooks): the hooks once, the index again after an overflow */
extern "C" void Coop_AiTick(void) {
    static u8 hooked;
    if (!hooked) {
        OSIntrMode e = OS_DisableInterrupts();
        hooked = 1;
        Coop_AiBuild(); /* (the list as it is, before the first append through ours) */
        Coop_AiPatch((void *)&LinkedList_PushBack, (void *)&Coop_AiAppend);
        Coop_AiPatch((void *)&LinkedList_Remove, (void *)&Coop_AiRemove);
        Coop_AiPatch((void *)_ZN8dActor_c10FindWithIDEj, (void *)&Coop_AiFindId);
        Coop_AiPatch((void *)_ZN8dActor_c15FindWithActorIDEjPS_, (void *)&Coop_AiFindKind);
        OS_RestoreInterrupts(e);
        return;
    }
    static u8 wait;
    if (!sAiOn && ++wait >= 32) { /* (an overflow: again once the list is short enough) */
        int n = 0;
        wait = 0;
        fLiNdBa_c *x;
        for (x = sActorList.first; x != 0 && n < COOP_AI_N - 64; x = x->next)
            n++;
        if (x == 0)
            Coop_AiBuild();
    }
}
