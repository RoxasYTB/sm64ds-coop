/* sm64ds-coop: the actor list's lookups by index. A mods/extra file: no
   retail slot.

   dActor_c::find_with_id (by unique_id) and find_with_actor_id (the next of an
   actor ID) walk the global actor list (s_actor_list, every dActor_c's
   m_actor_list_node, in creation order), two cache lines a node (the node,
   its owner's id): ~200 nodes, ~18,000 cycles a call on a real DS (main
   RAM line fills), a few percent of every frame in a busy level (lab
   LAB_CACHE profile: 3-4 % of the DS's time in Hazy Maze Cave). Here an
   index answers them, the same answers:
     - a hash of unique_id -> node (ids are never reused: one node each);
     - per actor ID, the nodes in list order (a node only ever joins at the
       list's end, linked_list_push_back, and leaves anywhere, linked_list_remove: each
       ID's chain keeps the list's relative order).
   The two list functions are taken over (the same list work, then the
   index's, for s_actor_list alone); the index is built from the list when
   they are hooked (actors may exist by then) and whenever it overflowed
   (COOP_AI_N nodes) once the list is short enough again. A lookup the
   index cannot answer (no index, an `after` of another ID) walks the list
   as retail. */
#include "base_types.h"
#include "coop.h"
#include "coop_names.h"
#include "game/actor/game_actor.h"
#include "game/actor/profile_ids.h"
#include "game/framework/process_tree_node.h"
#include "nitro/os/os_cache_ops.h"
#include "nitro/os/os_cpu_mode.h"

struct CoopActorIndexList {
    FLiNdBaC *first;
    FLiNdBaC *last;
};
extern CoopActorIndexList s_actor_list; /* mods/d_actor.cpp's ActorList */

#define COOP_AI_N 352   /* nodes indexed at most (dead 28/12: was 512, then 384; the most seen 261, DDD 6 in 4J, in
                           WP-B4's inventory of every level; past it the list walk, as retail, until it is short
                           again, below 288: 261 still indexed; the least that keeps the crash screen's room, below) */
#define COOP_AI_HBITS 9 /* hash slots, 1 << 9 (was 1024): the most nodes, 0.69 full; 261, the most seen, half */
#define COOP_AI_H (1 << COOP_AI_HBITS)
#define COOP_AI_IDS PROFILE_COUNT /* (an actor ID is its profile's, below PROFILE_COUNT: actor_core.cpp,
   actor_id_value = m_tmp_ct_prof_name; was 0x200, 484 resident bytes more) */
struct CoopActorIndex {
    u32 uid;
    FLiNdBaC *node;
    s16 nx, pv; /* the same actor ID's next (pool index, -1: the last) / previous (the first's: the last) */
    u16 id;
};
/* one block: the crash screen's room (coop_actor_index_room), all of it lent at a crash */
static struct {
    CoopActorIndex pool[COOP_AI_N];
    s16 h[COOP_AI_H]; /* pool index + 1, 0 empty */
    s16 hd[COOP_AI_IDS]; /* each actor ID's first (-1 none), its last the first's pv (dead 28/12: no table of lasts) */
} s_actor_index_all;
#define s_actor_index    s_actor_index_all.pool
#define s_actor_index_h  s_actor_index_all.h
#define s_actor_index_hd s_actor_index_all.hd
/* (coop_crash.cpp's COOP_CR_MEM_BYTES, 7,424, from its 8-aligned start: a smaller room and no crash screen at all) */
typedef char CoopActorIndexRoomFits[sizeof(s_actor_index_all) >= 7424 + 8 ? 1 : -1];
static s16 s_actor_index_free;          /* the free pool entries' chain (through nx) */
static u8 s_actor_index_on;             /* the index holds every node of the list */
static u16 s_actor_index_n;

/* The crash screen's room (coop_crash.cpp): the index's block, lent from a
   crash or a freeze on (its map and stacks there; the game's threads then
   held, none indexes again), the index off before (the lookups walk the list). */
extern "C" void *coop_actor_index_room(u32 *bytes) {
    *bytes = sizeof(s_actor_index_all);
    return &s_actor_index_all;
}
extern "C" void coop_actor_index_lend(void) { s_actor_index_on = 0; }

static inline u32 coop_actor_index_hash(u32 uid) { return (uid * COOP_HASH_GOLDEN) >> (32 - COOP_AI_HBITS); }

static void coop_actor_index_clear(void) {
    int i;
    for (i = 0; i < COOP_AI_H; i++)
        s_actor_index_h[i] = 0;
    for (i = 0; i < COOP_AI_IDS; i++)
        s_actor_index_hd[i] = -1;
    for (i = 0; i < COOP_AI_N; i++)
        s_actor_index[i].nx = (s16)(i + 1 < COOP_AI_N ? i + 1 : -1);
    s_actor_index_free = 0;
    s_actor_index_n = 0;
}
/* 0: no room (the index is then off) */
static int coop_actor_index_add(FLiNdBaC *n) {
    fBase_c *o = n->owner;
    u32 uid = o->unique_id, h = coop_actor_index_hash(uid), id = (u16)o->actor_id_value;
    s16 k = s_actor_index_free, f;
    CoopActorIndex *e;
    if (k < 0 || id >= COOP_AI_IDS)
        return 0;
    e = &s_actor_index[k];
    s_actor_index_free = e->nx;
    e->uid = uid;
    e->node = n;
    e->id = (u16)id;
    e->nx = -1;
    if ((f = s_actor_index_hd[id]) < 0) { /* its ID's first: its own last */
        s_actor_index_hd[id] = k;
        e->pv = k;
    } else { /* after the last (the first's pv), the last now */
        e->pv = s_actor_index[f].pv;
        s_actor_index[e->pv].nx = k;
        s_actor_index[f].pv = k;
    }
    while (s_actor_index_h[h] != 0)
        h = (h + 1) & (COOP_AI_H - 1);
    s_actor_index_h[h] = (s16)(k + 1);
    s_actor_index_n++;
    return 1;
}
static int coop_actor_index_slot(u32 uid) { /* its hash slot, -1 none */
    u32 h = coop_actor_index_hash(uid);
    s16 v;
    while ((v = s_actor_index_h[h]) != 0) {
        if (s_actor_index[v - 1].uid == uid)
            return (int)h;
        h = (h + 1) & (COOP_AI_H - 1);
    }
    return -1;
}
static void coop_actor_index_delete(FLiNdBaC *n) {
    int h = coop_actor_index_slot(n->owner->unique_id), j;
    s16 k;
    CoopActorIndex *e;
    if (h < 0 || s_actor_index[s_actor_index_h[h] - 1].node != n) { /* (not ours: the index no longer holds the list) */
        s_actor_index_on = 0;
        return;
    }
    k = (s16)(s_actor_index_h[h] - 1);
    e = &s_actor_index[k];
    j = s_actor_index_hd[e->id];
    if (j == k) { /* its ID's first: the next one first, the last kept */
        if ((s_actor_index_hd[e->id] = e->nx) >= 0)
            s_actor_index[e->nx].pv = e->pv;
    } else {
        s_actor_index[e->pv].nx = e->nx;
        s_actor_index[e->nx >= 0 ? e->nx : j].pv = e->pv; /* (the last: the first's pv) */
    }
    e->nx = s_actor_index_free;
    s_actor_index_free = k;
    s_actor_index_n--;
    /* the slot out, the probe chain after it moved back (linear probing) */
    s_actor_index_h[h] = 0;
    for (j = (h + 1) & (COOP_AI_H - 1); s_actor_index_h[j] != 0; j = (j + 1) & (COOP_AI_H - 1)) {
        u32 home = coop_actor_index_hash(s_actor_index[s_actor_index_h[j] - 1].uid);
        /* it may sit at h when its home is not in (h, j] (cyclically) */
        if (((j - (int)home) & (COOP_AI_H - 1)) >= ((j - h) & (COOP_AI_H - 1))) {
            s_actor_index_h[h] = s_actor_index_h[j];
            s_actor_index_h[j] = 0;
            h = j;
        }
    }
}
static void coop_actor_index_build(void) {
    FLiNdBaC *n;
    coop_actor_index_clear();
    s_actor_index_on = 1;
    for (n = s_actor_list.first; n != 0; n = n->next)
        if (!coop_actor_index_add(n)) {
            s_actor_index_on = 0;
            return;
        }
}

/* linked_list_push_back: append to a list (any list) */
struct CoopActorIndexL {
    FLiNdBaC *head;
    FLiNdBaC *tail;
};
static int coop_actor_index_append(CoopActorIndexL *l, FLiNdBaC *n) {
    FLiNdBaC *old;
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
    if (l == (CoopActorIndexL *)(void *)&s_actor_list && s_actor_index_on && !coop_actor_index_add(n))
        s_actor_index_on = 0;
    return 1;
}
/* linked_list_remove: take out of a list (any list) */
static int coop_actor_index_remove(CoopActorIndexL *l, FLiNdBaC *n) {
    if (n == 0)
        return 0;
    if (l == (CoopActorIndexL *)(void *)&s_actor_list && s_actor_index_on)
        coop_actor_index_delete(n);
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

/* dActor_c::find_with_id */
static dActor_c *coop_actor_index_find_id(u32 id) {
    FLiNdBaC *n;
    if (s_actor_index_on) {
        int h = coop_actor_index_slot(id);
        return h < 0 ? 0 : (dActor_c *)s_actor_index[s_actor_index_h[h] - 1].node->owner;
    }
    for (n = s_actor_list.first; n != 0; n = n->next)
        if (n->owner->unique_id == id)
            return (dActor_c *)n->owner;
    return 0;
}
/* dActor_c::find_with_actor_id */
static dActor_c *coop_actor_index_find_kind(u32 actor_id_value, dActor_c *after) {
    FLiNdBaC *n;
    if (s_actor_index_on && actor_id_value < COOP_AI_IDS) {
        s16 k;
        if (after == 0) {
            k = s_actor_index_hd[actor_id_value];
            return k < 0 ? 0 : (dActor_c *)s_actor_index[k].node->owner;
        }
        if ((u32)after->actor_id_value == actor_id_value) {
            int h = coop_actor_index_slot(after->unique_id);
            if (h >= 0 && s_actor_index[s_actor_index_h[h] - 1].node == &after->m_actor_list_node) {
                k = s_actor_index[s_actor_index_h[h] - 1].nx;
                return k < 0 ? 0 : (dActor_c *)s_actor_index[k].node->owner;
            }
        }
    }
    for (n = after != 0 ? after->m_actor_list_node.next : s_actor_list.first; n != 0; n = n->next)
        if ((u32)n->owner->actor_id_value == actor_id_value)
            return (dActor_c *)n->owner;
    return 0;
}

extern "C" int linked_list_push_back(void *l, void *n);
extern "C" int linked_list_remove(void *l, void *n);
extern "C" char _ZN8dActor_c12find_with_idEj[], _ZN8dActor_c18find_with_actor_idEjPS_[];
static void coop_actor_index_patch(void *fn, void *to) {
    volatile u32 *f = (volatile u32 *)fn;
    f[0] = COOP_ARM_LDR_PC_NEXT; /* ldr pc, [pc, #-4] */
    f[1] = (u32)to;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
/* every frame (coop_actor_hooks): the hooks once, the index again after an overflow */
extern "C" void coop_actor_index_tick(void) {
    static u8 hooked;
    if (!hooked) {
        OSIntrMode e = OS_DisableInterrupts();
        hooked = 1;
        coop_actor_index_build(); /* (the list as it is, before the first append through ours) */
        coop_actor_index_patch((void *)&linked_list_push_back, (void *)&coop_actor_index_append);
        coop_actor_index_patch((void *)&linked_list_remove, (void *)&coop_actor_index_remove);
        coop_actor_index_patch((void *)_ZN8dActor_c12find_with_idEj, (void *)&coop_actor_index_find_id);
        coop_actor_index_patch((void *)_ZN8dActor_c18find_with_actor_idEjPS_, (void *)&coop_actor_index_find_kind);
        OS_RestoreInterrupts(e);
        return;
    }
    static u8 wait;
    if (!s_actor_index_on && ++wait >= 32) { /* (an overflow: again once the list is short enough) */
        int n = 0;
        wait = 0;
        FLiNdBaC *x;
        for (x = s_actor_list.first; x != 0 && n < COOP_AI_N - 64; x = x->next)
            n++;
        if (x == 0)
            coop_actor_index_build();
    }
}
