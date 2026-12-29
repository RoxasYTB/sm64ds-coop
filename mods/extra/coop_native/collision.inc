/* coop_native.cpp's part: the actor-vs-actor touch pass (dCc_c::process). Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* dCc_c::process, the actor-vs-actor touch pass (run in the stage's draw):
   every pair of live colliders. The same pairs in the same order with the
   same results; a pair whose centres are farther apart on x or z than the
   two radii is dropped before the square root (its horizontal distance is
   at least that), and the puppet-touch filter (coop_collision_skip) only runs where
   it can say yes, outside native sync. */
#include "engine/collision/hitbox.h"
#include "engine/model/model_shadow.h"
extern "C" int coop_collision_skip(u32 a, u32 b);
void d_cc_c_start_player_climb(u32 id, dCc_c *self);
#include "engine/math/calc.h"
#include "nitro/fx/fx_coprocessor.h"
/* Two bodies at one spot: retail pushes the list's second +x, the first -x.
   Two players' colliders are listed in another order on each console
   (each its own first, at a session's start), so each owner pushed its own
   player the same way and the two left together: the way apart goes by aid
   here, the same on every console (coop_collision_tie). */
static int coop_player_aid(u32 uid) {
    dActor_c *a = (dActor_c *)dActor_c::find_with_id(uid);
    CoopSyncMember *pm;
    int slot;
    if (a == 0 || a->actor_id_value != PROFILE_PLAYER)
        return -1;
    slot = ((daPly_c *)a)->m_player_no;
    if (slot == 0)
        return coop_get_local_aid();
    pm = coop_sync_member_of(slot);
    return pm != 0 ? pm->aid : -1;
}
/* By "the lower aid -x" alone, three or four players at one spot all went
   -x but the highest: the pushes overwrite one another in the list's order,
   and each player's last pair, with a higher aid, sent it -x. Those then
   pushed themselves off one another's late copies, together (THI's small
   island, entrance 4, 4P 26/12, QA tx4t: three players 550 off it, into the
   water). Each player has its own way now, aid a toward +x, +z, -x, -z
   (s_tie_x, s_tie_z): the pair's separation is u(other's aid) - u(head's),
   at length 1 (adjacent aids: 1/sqrt 2 on both axes; opposite ones: the
   other's own way). With a player's pushes added up (coop_collision_add),
   each goes its own way. An object, or out of a session: +x, retail's. */
static const s8 s_tie_x[4] = {1, 0, -1, 0}, s_tie_z[4] = {0, 1, 0, -1};
static void coop_collision_tie(u32 head, u32 other, FxVec3 *s) {
    int ah, ao, k;
    s->x = FX32_ONE;
    s->z = 0;
    if (!coop_native_running() || head == 0 || other == 0)
        return;
    ah = coop_player_aid(head);
    ao = coop_player_aid(other);
    if (ah < 0 || ao < 0 || ah == ao)
        return;
    ah &= 3;
    ao &= 3;
    k = ((ao - ah) & 1) ? 2896 : 2048; /* (FX32 1/sqrt 2; 1/2: u(ao) - u(ah) is 2 u(ao)) */
    s->x = (s_tie_x[ao] - s_tie_x[ah]) * k;
    s->z = (s_tie_z[ao] - s_tie_z[ah]) * k;
}
#if COOP_NOLS
/* Two players' bodies (ours, a puppet's): retail's pushes overwrite one
   another in the list's order, so a player between two others went with
   the first, pushed off the last one only, and with the late copies the two
   could leave together. Theirs add up, at most COOP_PUSH_MAX a frame on
   each axis (one pair's own most, half its two radii): a player goes off
   all the players it touches. */
#define COOP_PUSH_MAX FX32_CONST(40)
static int coop_collision_players(u32 a, u32 b) {
    int k, n = 0;
    if (a == 0 || b == 0)
        return 0;
    for (k = 0; k < 4; k++)
        if (g_players[k] != 0 && (g_players[k]->unique_id == a || g_players[k]->unique_id == b))
            n++;
    return n == 2;
}
static void coop_collision_add(FxVec3 *p, const FxVec3 *keep) {
    fx32 x = p->x + keep->x, z = p->z + keep->z;
    p->x = x > COOP_PUSH_MAX ? COOP_PUSH_MAX : x < -COOP_PUSH_MAX ? -COOP_PUSH_MAX : x;
    p->z = z > COOP_PUSH_MAX ? COOP_PUSH_MAX : z < -COOP_PUSH_MAX ? -COOP_PUSH_MAX : z;
}
#endif
/* The players' colliders, in aid order at the list's head (native sync):
   each console links its own player's first (the actors' order), and with
   three bodies touching the pushes overwrite one another in list order, so
   each console moved them otherwise (4P: copies corrected every frame). */
static void coop_collision_canon(void) {
    dCc_c *pl[12], *c, *nx;
    u32 uid[4];
    int aid[12], ua[4], n = 0, i, j, s, a;
    for (s = 0; s < 4; s++) {
        CoopSyncMember *pm = s != 0 ? coop_sync_member_of(s) : 0;
        uid[s] = g_players[s] != 0 ? g_players[s]->unique_id : 0;
        ua[s] = s == 0 ? coop_get_local_aid() : pm != 0 ? pm->aid : -1;
    }
    for (c = dCc_c::s_list_head; c != 0 && n < 12; c = nx) {
        u32 o = c->get_owner_id();
        nx = c->next;
        for (s = 0, a = -1; s < 4; s++)
            if (o != 0 && o == uid[s])
                a = ua[s];
        if (a < 0)
            continue;
        if (c->prev)
            c->prev->next = c->next;
        else
            dCc_c::s_list_head = c->next;
        if (c->next)
            c->next->prev = c->prev;
        c->prev = c->next = 0;
        for (j = n; j > 0 && aid[j - 1] > a; j--) { /* (stable: one player's own colliders keep their order) */
            pl[j] = pl[j - 1];
            aid[j] = aid[j - 1];
        }
        pl[j] = c;
        aid[j] = a;
        n++;
    }
    for (i = n - 1; i >= 0; i--) {
        pl[i]->next = dCc_c::s_list_head;
        if (dCc_c::s_list_head)
            dCc_c::s_list_head->prev = pl[i];
        dCc_c::s_list_head = pl[i];
    }
}
/* A touching pair (retail's dCc_c::process after its rejects): hit flags,
   owners, pushbacks. 1 when a climb was started (d_cc_c_start_player_climb: the player
   may have moved). */
/* a collider's owner for the two classes there are (dCcAc_c, dCcAcPos_c: at 0x30), else 0 */
extern "C" char _ZN7dCcAc_c12get_owner_idEv[], _ZN10dCcAcPos_c12get_owner_idEv[];
#define COOP_CC_OWNER_OFS 48
static dActor_c *coop_mips_cc_owner(dCc_c *c) {
    void *f = (*(void ***)c)[3];
    if (f == (void *)_ZN7dCcAc_c12get_owner_idEv || f == (void *)_ZN10dCcAcPos_c12get_owner_idEv)
        return *(dActor_c **)((u8 *)c + COOP_CC_OWNER_OFS);
    return 0;
}
static int coop_collision_touch(dCc_c *head, dCc_c *other, u32 ownerID, u32 oid, u32 shared_flags, FxVec3 &separation,
                        fx32 vertical_overlap, fx32 horizontal_distance, fx32 overlap) {
    int r = 0, m = 3; /* (m: bit 0 head may be pushed and climbed, bit 1 other) */
#if COOP_NOLS
    FxVec3 keepA, keepB;
    int pp; /* (two players' bodies: their pushes add up) */
#endif
    if (coop_mips_refuse(head, other))
        return r; /* (a rabbit and a player of another character: no touch) */
#if COOP_NOLS
    /* no lockstep: who may mark whom, our player's meetings out, as the
       core's own pass does (coop_world/cc.inc): a puppet marks no object
       here, nor pushes one */
    m = coop_cc_mark(head, other, ownerID, oid, shared_flags);
    keepA = head->pushback;
    keepB = other->pushback;
    pp = coop_collision_players(ownerID, oid);
    if (shared_flags & DCC_TOUCH) {
        overlap -= FX32_CONST(80); /* (hitbox.cpp's) */
        if (overlap < 0)
            return r;
    }
#else
    head->hit_flags = other->flags;
    other->hit_flags = head->flags;
    head->other_owner = oid;
    other->other_owner = ownerID;
    if (shared_flags & DCC_TOUCH) {
        head->hit_flags |= DCC_TOUCHED;
        overlap -= FX32_CONST(80); /* (hitbox.cpp's) */
        other->hit_flags |= DCC_TOUCHED;
        if (overlap < 0)
            return r;
    }
#endif
    {
        u32 flags = head->flags;
        if (flags & 2)
            return r;
        u32 other_flags = other->flags;
        if (other_flags & 2)
            return r;
#if COOP_NOLS
        if (pp) { /* (this pair's push alone, the others' added after) */
            head->pushback.x = head->pushback.z = 0;
            other->pushback.x = other->pushback.z = 0;
        }
#endif
        if (flags & 4) {
            if (other_flags & 4) {
                if (separation.y < 0) {
                    fx32 h = vertical_overlap >> 1;
                    head->pushback.y = h;
                    other->pushback.y = -h;
                } else {
                    fx32 h = vertical_overlap >> 1;
                    head->pushback.y = -h;
                    other->pushback.y = h;
                }
                other->pushback.x = 0;
                other->pushback.z = 0;
            } else {
                if (separation.y < 0)
                    other->pushback.y = -vertical_overlap;
                else
                    other->pushback.y = vertical_overlap;
                if (head->flags & 8) {
                    fx32 radius = head->radius;
                    fx32 adj = overlap - (radius - (((radius << 1) + radius) >> 3));
                    if (adj < 0)
                        overlap = 0;
                    else
                        overlap = FX_Div(adj, horizontal_distance);
                    if (m & 1) {
                        d_cc_c_start_player_climb(head->other_owner, head);
                        r = 1;
                    }
                } else
                    overlap = FX_Div(overlap, horizontal_distance);
                other->pushback.x = FX_MUL(separation.x, overlap);
                other->pushback.z = FX_MUL(separation.z, overlap);
            }
            head->pushback.x = 0;
            head->pushback.z = 0;
        } else if (other_flags & 4) {
            if (separation.y < 0)
                head->pushback.y = vertical_overlap;
            else
                head->pushback.y = -vertical_overlap;
            if (other->flags & 8) {
                fx32 radius = head->radius;
                fx32 adj = overlap - (radius - (((radius << 1) + radius) >> 3));
                if (adj < 0)
                    overlap = 0;
                else
                    overlap = FX_Div(adj, horizontal_distance);
                if (m & 2) {
                    d_cc_c_start_player_climb(other->other_owner, other);
                    r = 1;
                }
            } else
                overlap = FX_Div(overlap, horizontal_distance);
            head->pushback.x = -FX_MUL(separation.x, overlap);
            head->pushback.z = -FX_MUL(separation.z, overlap);
            other->pushback.x = 0;
            other->pushback.z = 0;
        } else if (!(flags & DCC_NO_VERTICAL_PUSHBACK) && !(other_flags & DCC_NO_VERTICAL_PUSHBACK)) {
            if (separation.y < 0) {
                fx32 h = vertical_overlap >> 1;
                head->pushback.y = h;
                other->pushback.y = -h;
            } else {
                fx32 h = vertical_overlap >> 1;
                head->pushback.y = -h;
                other->pushback.y = h;
            }
            fx32 ratio = FX_Div(overlap, horizontal_distance) >> 1;
            head->pushback.x = -FX_MUL(separation.x, ratio);
            head->pushback.z = -FX_MUL(separation.z, ratio);
            other->pushback.x = FX_MUL(separation.x, ratio);
            other->pushback.z = FX_MUL(separation.z, ratio);
        }
    }
#if COOP_NOLS
    if (!(m & 1))
        head->pushback = keepA;
    else if (pp)
        coop_collision_add(&head->pushback, &keepA);
    if (!(m & 2))
        other->pushback = keepB;
    else if (pp)
        coop_collision_add(&other->pushback, &keepB);
#endif
    return r;
}
/* The colliders as one compact snapshot, read by the pair rejects (most
   pairs stop at the flags, nearly all the rest at the box): retail reads
   each other collider (flags, then its owner's position: two cache lines
   in two actors) for every head, ~n*n/2 line fills a frame once a level's
   actors no longer fit the 4 KB data cache. Nothing in the loop writes
   these fields, a climb (d_cc_c_start_player_climb) may move a player: snapshot again
   after one. More than COOP_CC_N colliders: the list walk as before (nothing written past
   COOP_CC_N; g_coop_cc_full counts those frames in the debug builds, the lab reads it).
   (dead, l67) 192 -> 152, room for 140 others: s_collision_l is never cleared, so its
   highest entry is the most others the gather ever wrote. Read in the labs of 29/12
   03:18-03:45 (BOT-NAV, QA, G12): 103 at most, Bob-omb Battlefield 3J (4J: BoB 91, Dire Dire
   Docks 64, Tall Tall Mountain and Wet-Dry World 59, LLL 46, HMC 43, JRB 41; WF 2J 54): 36 % above. */
#define COOP_CC_N 152
struct CoopCollisionF { u32 f, v; fx32 y, h; };
#define s_collision_f ((CoopCollisionF *)COOP_DTCM_COLLISION) /* (DTCM: the n*n/2 flag tests never miss) */
typedef char CoopCollisionFFits[COOP_CC_N * sizeof(CoopCollisionF) <= 3072 ? 1 : -1];
/* the next j >= q whose flags meet the head's (hd) and whose height overlaps
   it (both rejects of the pair loop, in the DTCM), or e */
#pragma section ITCM begin /* hot: every collider pair, every frame (fast_mod_build ITCM) */
static const CoopCollisionF *coop_collision_scan(const CoopCollisionF *q, const CoopCollisionF *e, const CoopCollisionF *hd) {
    u32 hf = hd->f, hv = hd->v;
    fx32 hy = hd->y, hh = hd->h;
    for (; q < e; q++)
        if ((hf & q->v) | (hv & q->f)) {
            fx32 sy = q->y - hy;
            if ((sy < 0 ? q->h + sy : hh - sy) > 0)
                break;
        }
    return q;
}
#pragma section ITCM end
static struct CoopCollisionG { fx32 x, z, r; u32 o; } s_collision_g[COOP_CC_N]; /* (y and h: s_collision_f's, the DTCM) */
static dCc_c *s_collision_l[COOP_CC_N];
#if COOP_DEBUG
extern "C" u32 g_coop_cc_full;
u32 g_coop_cc_full; /* (lab: read in RAM) the frames past COOP_CC_N, the list walk's */
#endif
#if !COOP_OPT_CC_NOSHIFT || COOP_LOG
static u32 s_collision_o[COOP_CC_N]; /* (the owners coop_collision_gather_shift read) */
#endif
/* get_pos and get_owner_id without the virtual call for the two collider
   classes there are (dCcAc_c: its owner's m_pos; dCcAcPos_c: its own pos at
   0x34; both: the owner's (0x30) unique_id), any other through its vtable */
extern "C" char _ZN7dCcAc_c7get_posEv[], _ZN10dCcAcPos_c7get_posEv[];
extern "C" char _ZN7dCcAc_c12get_owner_idEv[], _ZN10dCcAcPos_c12get_owner_idEv[];
static inline const FxVec3 *coop_collision_pos(dCc_c *c) {
    void *f = (*(void ***)c)[2];
    if (f == (void *)_ZN7dCcAc_c7get_posEv)
        return &(*(dActor_c **)((u8 *)c + 48))->m_pos;
    if (f == (void *)_ZN10dCcAcPos_c7get_posEv)
        return (const FxVec3 *)((u8 *)c + 52);
    return &c->get_pos();
}
static inline u32 coop_collision_own(dCc_c *c) {
    void *f = (*(void ***)c)[3];
    if (f == (void *)_ZN7dCcAc_c12get_owner_idEv || f == (void *)_ZN10dCcAcPos_c12get_owner_idEv)
        return (*(dActor_c **)((u8 *)c + 48))->unique_id;
    return c->get_owner_id();
}
#pragma section ITCM begin /* (dead, ITCM: hot code, out of main RAM: no heap; of the 2,560 usable bytes, B's 1,152 in lean (1,088 in release), this lot's 1,280, 128 left): each collider, each frame (the gather, the snap) */
static void coop_collision_put(int i, dCc_c *c, u32 o) {
    const FxVec3 *p = coop_collision_pos(c);
    s_collision_f[i].f = c->flags;
    s_collision_f[i].v = c->vuln_flags;
    s_collision_f[i].y = p->y;
    s_collision_f[i].h = c->height;
    s_collision_g[i].x = p->x;
    s_collision_g[i].z = p->z;
    s_collision_g[i].r = c->radius;
    s_collision_g[i].o = o;
}
#pragma section ITCM end
static void coop_collision_snap(int i, int n) {
    for (; i < n; i++)
        coop_collision_put(i, s_collision_l[i], coop_collision_own(s_collision_l[i]));
}
/* The list into s_collision_l as coop_collision_canon then the walk would leave it (native
   sync: the players' colliders first, by aid, stable, at most 12; the rest
   in list order), each owner read once (s_collision_o), the list itself untouched;
   -1 when it holds more than COOP_CC_N (the list walk: coop_collision_canon). */
#if !COOP_OPT_CC_NOSHIFT || COOP_LOG
static int coop_collision_gather_shift(void) {
    dCc_c *pl[12], *c;
    u32 po[12], uid[4];
    int aid[12], ua[4], np = 0, no = 0, s, j, a, canon = coop_native_running();
    if (canon)
        for (s = 0; s < 4; s++) {
            CoopSyncMember *pm = s != 0 ? coop_sync_member_of(s) : 0;
            uid[s] = g_players[s] != 0 ? g_players[s]->unique_id : 0;
            ua[s] = s == 0 ? coop_get_local_aid() : pm != 0 ? pm->aid : -1;
        }
    for (c = dCc_c::s_list_head; c != 0; c = c->next) {
        u32 o;
        if (np + no >= COOP_CC_N)
            return -1;
        o = coop_collision_own(c);
        a = -1;
        if (canon && np < 12)
            for (s = 0; s < 4; s++)
                if (o != 0 && o == uid[s])
                    a = ua[s];
        if (a < 0) { /* (its snapshot now, the collider's lines just read) */
            s_collision_l[no] = c;
            s_collision_o[no] = o;
            coop_collision_put(no, c, o);
            no++;
            continue;
        }
        for (j = np; j > 0 && aid[j - 1] > a; j--) {
            pl[j] = pl[j - 1];
            po[j] = po[j - 1];
            aid[j] = aid[j - 1];
        }
        pl[j] = c;
        po[j] = o;
        aid[j] = a;
        np++;
    }
    if (np != 0) {
        for (j = no - 1; j >= 0; j--) {
            s_collision_l[j + np] = s_collision_l[j];
            s_collision_o[j + np] = s_collision_o[j];
            s_collision_f[j + np] = s_collision_f[j];
            s_collision_g[j + np] = s_collision_g[j];
        }
        for (j = 0; j < np; j++) {
            s_collision_l[j] = pl[j];
            s_collision_o[j] = po[j];
            coop_collision_put(j, pl[j], po[j]);
        }
    }
    return np + no;
}
#endif
#if COOP_OPT_CC_NOSHIFT
#if COOP_LOG
extern "C" u32 g_coop_perf_ab; /* (lab, cmd 5: bit 0x200000, this one off; frame.inc) */
#define COOP_AB_CC_SHIFT 0x200000 /* g_coop_perf_ab (the lab's): this one off */
#define COOP_CC_NOSHIFT_ON (!(g_coop_perf_ab & COOP_AB_CC_SHIFT))
#else
#define COOP_CC_NOSHIFT_ON 1
#endif
/* The same order without the move (COOP_OPT_CC_NOSHIFT): the others from
   index 12 on as the list has them, the players (at most 12, by aid,
   stable) at 12 - np .. 11, just below; *start = 12 - np, the first index
   the pass walks. More others than COOP_CC_N - 12: -1, the list walk (as
   the gather above past COOP_CC_N). */
#pragma section ITCM begin /* (each frame: the list walked once, coop_collision_put) */
static int coop_collision_gather(int *start) {
    dCc_c *pl[12], *c;
    u32 po[12], uid[4];
    int aid[12], ua[4], np = 0, no = 12, s, j, a, canon;
#if COOP_LOG
    if (!COOP_CC_NOSHIFT_ON) {
        *start = 0;
        return coop_collision_gather_shift();
    }
#endif
    canon = coop_native_running();
    if (canon)
        for (s = 0; s < 4; s++) {
            CoopSyncMember *pm = s != 0 ? coop_sync_member_of(s) : 0;
            uid[s] = g_players[s] != 0 ? g_players[s]->unique_id : 0;
            ua[s] = s == 0 ? coop_get_local_aid() : pm != 0 ? pm->aid : -1;
        }
    for (c = dCc_c::s_list_head; c != 0; c = c->next) {
        u32 o = coop_collision_own(c);
        a = -1;
        if (canon && np < 12)
            for (s = 0; s < 4; s++)
                if (o != 0 && o == uid[s])
                    a = ua[s];
        if (a < 0) { /* (its snapshot now, the collider's lines just read) */
            if (no >= COOP_CC_N)
                return -1;
            s_collision_l[no] = c;
            coop_collision_put(no, c, o);
            no++;
            continue;
        }
        for (j = np; j > 0 && aid[j - 1] > a; j--) {
            pl[j] = pl[j - 1];
            po[j] = po[j - 1];
            aid[j] = aid[j - 1];
        }
        pl[j] = c;
        po[j] = o;
        aid[j] = a;
        np++;
    }
    *start = 12 - np;
    for (j = 0; j < np; j++) {
        s_collision_l[12 - np + j] = pl[j];
        coop_collision_put(12 - np + j, pl[j], po[j]);
    }
    return no;
}
#pragma section ITCM end
#else
static int coop_collision_gather(int *start) {
    *start = 0;
    return coop_collision_gather_shift();
}
#endif
static void coop_collision_process(void) {
    u32 ownerID, shared_flags, oid;
    fx32 vertical_overlap, horizontal_distance, overlap, reach;
    FxVec3 *position, separation;
    dCc_c *head, *other;
#if COOP_NATIVE && COOP_OPT_NATIVE_DIRECT
    const int skip = 0; /* (coop_collision_skip: 0 whenever COOP_NATIVE, its coop_on() is) */
#else
    int skip = !coop_native();
#endif
    int n = 0, i, j, i0;
#if COOP_PERF
    u16 t0 = OS_GetTickLo();
#endif
    n = coop_collision_gather(&i0); /* (with the first snapshot) */
    if (n >= 0) {
        for (i = i0; i < n; i++) {
            u32 hf = s_collision_f[i].f, hv = s_collision_f[i].v;
            fx32 hx = s_collision_g[i].x, hy = s_collision_f[i].y, hz = s_collision_g[i].z, hh = s_collision_f[i].h, hr = s_collision_g[i].r + 2;
            ownerID = s_collision_g[i].o;
            const CoopCollisionF *q, *qe = &s_collision_f[n];
            for (q = &s_collision_f[i]; (q = coop_collision_scan(q + 1, qe, &s_collision_f[i])) < qe;) { /* (the flag and height rejects: coop_collision_scan) */
                const CoopCollisionG *g;
                shared_flags = (hf & q->v) | (hv & q->f);
                j = q - s_collision_f;
                g = &s_collision_g[j];
                separation.y = q->y - hy;
                if (separation.y < 0)
                    vertical_overlap = q->h + separation.y;
                else
                    vertical_overlap = hh - separation.y;
                if (vertical_overlap <= 0)
                    continue;
                separation.x = g->x - hx;
                separation.z = g->z - hz;
                reach = hr + g->r;
                if (separation.x > reach || -separation.x > reach || separation.z > reach || -separation.z > reach)
                    continue;
                oid = g->o;
                if ((ownerID != 0 && ownerID == oid) || (skip && coop_collision_skip(ownerID, oid)))
                    continue;
                horizontal_distance = vec3_horz_len(&separation);
                if (horizontal_distance == 0) {
                    horizontal_distance = FX32_CONST(1);
                    coop_collision_tie(ownerID, oid, &separation);
                }
                overlap = hr - 2 + g->r - horizontal_distance;
#if COOP_DEBUG
                if (coop_native_running() && s_sync.F < 240 && (s_sync.F & 3) == 0 && coop_player_aid(ownerID) >= 0 && coop_player_aid(oid) >= 0)
                    coop_log(223, s_sync.F * 100 + coop_player_aid(ownerID) * 10 + coop_player_aid(oid), horizontal_distance >> 6, overlap >> 6);
#endif
                if (overlap <= 0)
                    continue;
                if (coop_collision_touch(s_collision_l[i], s_collision_l[j], ownerID, oid, shared_flags, separation, vertical_overlap,
                                 horizontal_distance, overlap)) {
                    coop_collision_snap(i0, n);
                    hf = s_collision_f[i].f;
                    hv = s_collision_f[i].v;
                    hx = s_collision_g[i].x;
                    hy = s_collision_f[i].y;
                    hz = s_collision_g[i].z;
                    hh = s_collision_f[i].h;
                    hr = s_collision_g[i].r + 2;
                }
            }
            s_collision_l[i]->prev = 0;
            s_collision_l[i]->next = 0;
        }
        dCc_c::s_list_head = 0;
#if COOP_NOLS
        coop_cc_after(); /* (the others' hits, after the pass: coop_world/cc.inc) */
#endif
#if COOP_PERF
        s_perf_collision += (u16)(OS_GetTickLo() - t0);
#endif
        return;
    }
#if COOP_DEBUG
    g_coop_cc_full++;
#endif
    if (coop_native_running())
        coop_collision_canon();
    head = dCc_c::s_list_head;
    while (head != 0) {
        position = &head->get_pos();
        ownerID = head->get_owner_id();
        for (other = head->next; other != 0; other = other->next) {
            shared_flags = (head->flags & other->vuln_flags) | (head->vuln_flags & other->flags);
            if (shared_flags == 0)
                continue;
            FxVec3 &other_position = other->get_pos();
            separation.y = other_position.y - position->y;
            if (separation.y < 0)
                vertical_overlap = other->height + separation.y;
            else
                vertical_overlap = head->height - separation.y;
            if (vertical_overlap <= 0)
                continue;
            separation.x = other_position.x - position->x;
            separation.z = other_position.z - position->z;
            reach = head->radius + other->radius + 2;
            if (separation.x > reach || -separation.x > reach || separation.z > reach || -separation.z > reach)
                continue; /* overlap <= 0 below, without the square root */
            oid = other->get_owner_id(); /* after the pure geometric rejects: most pairs stop there */
            if ((ownerID != 0 && ownerID == oid) || (skip && coop_collision_skip(ownerID, oid)))
                continue;
            horizontal_distance = vec3_horz_len(&separation);
            if (horizontal_distance == 0) {
                horizontal_distance = FX32_CONST(1);
                coop_collision_tie(ownerID, oid, &separation);
            }
            overlap = head->radius + other->radius - horizontal_distance;
#if COOP_DEBUG
            if (coop_native_running() && s_sync.F < 240 && (s_sync.F & 3) == 0 && coop_player_aid(ownerID) >= 0 && coop_player_aid(oid) >= 0)
                coop_log(223, s_sync.F * 100 + coop_player_aid(ownerID) * 10 + coop_player_aid(oid), horizontal_distance >> 6, overlap >> 6);
#endif
            if (overlap <= 0)
                continue;
            coop_collision_touch(head, other, ownerID, oid, shared_flags, separation, vertical_overlap, horizontal_distance,
                         overlap);
        }
        {
            dCc_c *next = head->next;
            head->prev = 0;
            head->next = 0;
            head = next;
            dCc_c::s_list_head = head;
        }
    }
#if COOP_NOLS
    coop_cc_after();
#endif
#if COOP_PERF
    s_perf_collision += (u16)(OS_GetTickLo() - t0);
#endif
}
/* the hook's way in (hooks.inc): dCc_c::process is one word with no lockstep (mods/hitbox.cpp: b coop_cc_process),
   and coop_hook writes two for a Thumb target (ldr pc, then the address): the second was the first of
   d_cc_c_start_player_climb, and the first climb jumped through r12 (26/12, WF: a frozen console). ARM, the hook
   is one B again (tools/arm_only.txt). In ITCM: the main RAM's layout behind it does not move. */
#pragma section ITCM begin
#pragma push
#pragma thumb off
extern "C" asm void coop_collision_process_a(void) {
    ldr     pc, =coop_collision_process
}
#pragma pop
#pragma section ITCM end
