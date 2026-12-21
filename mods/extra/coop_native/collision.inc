/* coop_native.cpp's part: the actor-vs-actor touch pass (dCc_c::process). Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* dCc_c::process, the actor-vs-actor touch pass (run in the stage's draw):
   every pair of live colliders. The same pairs in the same order with the
   same results; a pair whose centres are farther apart on x or z than the
   two radii is dropped before the square root (its horizontal distance is
   at least that), and the puppet-touch filter (Coop_CcSkip) only runs where
   it can say yes, outside native sync. */
#include "engine/collision/hitbox.h"
#include "engine/model/model_shadow.h"
extern "C" int Coop_CcSkip(u32 a, u32 b);
void d_cc_c_start_player_climb(u32 id, dCc_c *self);
#include "engine/math/calc.h"
#include "nitro/fx/fx_coprocessor.h"
/* Two bodies at one spot: retail pushes the list's second +x, the first -x.
   Two players' colliders are listed in another order on each console
   (each its own first, at a session's start), so each owner pushed its own
   player the same way and the two left together: the side goes by aid
   here, the same on every console (the lower aid -x). */
static int Coop_PlayerAid(u32 uid) {
    dActor_c *a = (dActor_c *)dActor_c::find_with_id(uid);
    CoopNsMem *pm;
    int slot;
    if (a == 0 || a->actor_id_value != PROFILE_PLAYER)
        return -1;
    slot = ((daPly_c *)a)->m_player_no;
    if (slot == 0)
        return Coop_GetLocalAid();
    pm = Coop_NsMemOf(slot);
    return pm != 0 ? pm->aid : -1;
}
static fx32 Coop_CcTie(u32 head, u32 other) {
    int ah, ao;
    if (!Coop_NativeRunning() || head == 0 || other == 0)
        return 4096;
    ah = Coop_PlayerAid(head);
    ao = Coop_PlayerAid(other);
    return (ah >= 0 && ao >= 0 && ah > ao) ? -4096 : 4096;
}
/* The players' colliders, in aid order at the list's head (native sync):
   each console links its own player's first (the actors' order), and with
   three bodies touching the pushes overwrite one another in list order, so
   each console moved them otherwise (4P: copies corrected every frame). */
static void Coop_CcCanon(void) {
    dCc_c *pl[12], *c, *nx;
    u32 uid[4];
    int aid[12], ua[4], n = 0, i, j, s, a;
    for (s = 0; s < 4; s++) {
        CoopNsMem *pm = s != 0 ? Coop_NsMemOf(s) : 0;
        uid[s] = g_players[s] != 0 ? g_players[s]->unique_id : 0;
        ua[s] = s == 0 ? Coop_GetLocalAid() : pm != 0 ? pm->aid : -1;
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
static int Coop_CcTouch(dCc_c *head, dCc_c *other, u32 ownerID, u32 oid, u32 shared_flags, FxVec3 &separation,
                        fx32 vertical_overlap, fx32 horizontal_distance, fx32 overlap) {
    int r = 0;
    head->hit_flags = other->flags;
    other->hit_flags = head->flags;
    head->other_owner = oid;
    other->other_owner = ownerID;
    if (shared_flags & DCC_TOUCH) {
        head->hit_flags |= DCC_TOUCHED;
        overlap -= 0x50000;
        other->hit_flags |= DCC_TOUCHED;
        if (overlap < 0)
            return r;
    }
    {
        u32 flags = head->flags;
        if (flags & 2)
            return r;
        u32 other_flags = other->flags;
        if (other_flags & 2)
            return r;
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
                    d_cc_c_start_player_climb(head->other_owner, head);
                        r = 1;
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
                d_cc_c_start_player_climb(other->other_owner, other);
                    r = 1;
            } else
                overlap = FX_Div(overlap, horizontal_distance);
            head->pushback.x = -FX_MUL(separation.x, overlap);
            head->pushback.z = -FX_MUL(separation.z, overlap);
            other->pushback.x = 0;
            other->pushback.z = 0;
        } else if (!(flags & 0x10000000) && !(other_flags & DCC_NO_VERTICAL_PUSHBACK)) {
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
    return r;
}
/* The colliders as one compact snapshot, read by the pair rejects (most
   pairs stop at the flags, nearly all the rest at the box): retail reads
   each other collider (flags, then its owner's position: two cache lines
   in two actors) for every head, ~n*n/2 line fills a frame once a level's
   actors no longer fit the 4 KB data cache. Nothing in the loop writes
   these fields, a climb (d_cc_c_start_player_climb) may move a player: snapshot again
   after one. More than COOP_CC_N colliders: the list walk as before. */
#define COOP_CC_N 192
struct CoopCcF { u32 f, v; fx32 y, h; };
#define sCcF ((CoopCcF *)0x023c0400) /* (DTCM: the n*n/2 flag tests never miss) */
typedef char CoopCcF_fits[COOP_CC_N * sizeof(CoopCcF) <= 3072 ? 1 : -1];
/* the next j >= q whose flags meet the head's (hd) and whose height overlaps
   it (both rejects of the pair loop, in the DTCM), or e */
#pragma section ITCM begin /* hot: every collider pair, every frame (fast_mod_build ITCM) */
static const CoopCcF *Coop_CcScan(const CoopCcF *q, const CoopCcF *e, const CoopCcF *hd) {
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
static struct CoopCcG { fx32 x, y, z, h, r; u32 o; } sCcG[COOP_CC_N];
static dCc_c *sCcL[COOP_CC_N];
#if !COOP_OPT_CC_NOSHIFT || COOP_LOG
static u32 sCcO[COOP_CC_N]; /* (the owners Coop_CcGatherShift read) */
#endif
/* get_pos and get_owner_id without the virtual call for the two collider
   classes there are (dCcAc_c: its owner's m_pos; dCcAcPos_c: its own pos at
   0x34; both: the owner's (0x30) unique_id), any other through its vtable */
extern "C" char _ZN7dCcAc_c7get_posEv[], _ZN10dCcAcPos_c7get_posEv[];
extern "C" char _ZN7dCcAc_c12get_owner_idEv[], _ZN10dCcAcPos_c12get_owner_idEv[];
static inline const FxVec3 *Coop_CcPos(dCc_c *c) {
    void *f = (*(void ***)c)[2];
    if (f == (void *)_ZN7dCcAc_c7get_posEv)
        return &(*(dActor_c **)((u8 *)c + 48))->m_pos;
    if (f == (void *)_ZN10dCcAcPos_c7get_posEv)
        return (const FxVec3 *)((u8 *)c + 52);
    return &c->get_pos();
}
static inline u32 Coop_CcOwn(dCc_c *c) {
    void *f = (*(void ***)c)[3];
    if (f == (void *)_ZN7dCcAc_c12get_owner_idEv || f == (void *)_ZN10dCcAcPos_c12get_owner_idEv)
        return (*(dActor_c **)((u8 *)c + 48))->unique_id;
    return c->get_owner_id();
}
static void Coop_CcPut(int i, dCc_c *c, u32 o) {
    const FxVec3 *p = Coop_CcPos(c);
    sCcF[i].f = c->flags;
    sCcF[i].v = c->vuln_flags;
    sCcF[i].y = p->y;
    sCcF[i].h = c->height;
    sCcG[i].x = p->x;
    sCcG[i].y = p->y;
    sCcG[i].z = p->z;
    sCcG[i].h = c->height;
    sCcG[i].r = c->radius;
    sCcG[i].o = o;
}
static void Coop_CcSnap(int i, int n) {
    for (; i < n; i++)
        Coop_CcPut(i, sCcL[i], Coop_CcOwn(sCcL[i]));
}
/* The list into sCcL as Coop_CcCanon then the walk would leave it (native
   sync: the players' colliders first, by aid, stable, at most 12; the rest
   in list order), each owner read once (sCcO), the list itself untouched;
   -1 when it holds more than COOP_CC_N (the list walk: Coop_CcCanon). */
#if !COOP_OPT_CC_NOSHIFT || COOP_LOG
static int Coop_CcGatherShift(void) {
    dCc_c *pl[12], *c;
    u32 po[12], uid[4];
    int aid[12], ua[4], np = 0, no = 0, s, j, a, canon = Coop_NativeRunning();
    if (canon)
        for (s = 0; s < 4; s++) {
            CoopNsMem *pm = s != 0 ? Coop_NsMemOf(s) : 0;
            uid[s] = g_players[s] != 0 ? g_players[s]->unique_id : 0;
            ua[s] = s == 0 ? Coop_GetLocalAid() : pm != 0 ? pm->aid : -1;
        }
    for (c = dCc_c::s_list_head; c != 0; c = c->next) {
        u32 o;
        if (np + no >= COOP_CC_N)
            return -1;
        o = Coop_CcOwn(c);
        a = -1;
        if (canon && np < 12)
            for (s = 0; s < 4; s++)
                if (o != 0 && o == uid[s])
                    a = ua[s];
        if (a < 0) { /* (its snapshot now, the collider's lines just read) */
            sCcL[no] = c;
            sCcO[no] = o;
            Coop_CcPut(no, c, o);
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
            sCcL[j + np] = sCcL[j];
            sCcO[j + np] = sCcO[j];
            sCcF[j + np] = sCcF[j];
            sCcG[j + np] = sCcG[j];
        }
        for (j = 0; j < np; j++) {
            sCcL[j] = pl[j];
            sCcO[j] = po[j];
            Coop_CcPut(j, pl[j], po[j]);
        }
    }
    return np + no;
}
#endif
#if COOP_OPT_CC_NOSHIFT
#if COOP_LOG
extern "C" u32 gCoopPerfAB; /* (lab, cmd 5: bit 0x200000, this one off; coop_memo.cpp) */
#define COOP_CC_NOSHIFT_ON (!(gCoopPerfAB & 0x200000))
#else
#define COOP_CC_NOSHIFT_ON 1
#endif
/* The same order without the move (COOP_OPT_CC_NOSHIFT): the others from
   index 12 on as the list has them, the players (at most 12, by aid,
   stable) at 12 - np .. 11, just below; *start = 12 - np, the first index
   the pass walks. More others than COOP_CC_N - 12: -1, the list walk (as
   the gather above past COOP_CC_N). */
static int Coop_CcGather(int *start) {
    dCc_c *pl[12], *c;
    u32 po[12], uid[4];
    int aid[12], ua[4], np = 0, no = 12, s, j, a, canon;
#if COOP_LOG
    if (!COOP_CC_NOSHIFT_ON) {
        *start = 0;
        return Coop_CcGatherShift();
    }
#endif
    canon = Coop_NativeRunning();
    if (canon)
        for (s = 0; s < 4; s++) {
            CoopNsMem *pm = s != 0 ? Coop_NsMemOf(s) : 0;
            uid[s] = g_players[s] != 0 ? g_players[s]->unique_id : 0;
            ua[s] = s == 0 ? Coop_GetLocalAid() : pm != 0 ? pm->aid : -1;
        }
    for (c = dCc_c::s_list_head; c != 0; c = c->next) {
        u32 o = Coop_CcOwn(c);
        a = -1;
        if (canon && np < 12)
            for (s = 0; s < 4; s++)
                if (o != 0 && o == uid[s])
                    a = ua[s];
        if (a < 0) { /* (its snapshot now, the collider's lines just read) */
            if (no >= COOP_CC_N)
                return -1;
            sCcL[no] = c;
            Coop_CcPut(no, c, o);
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
        sCcL[12 - np + j] = pl[j];
        Coop_CcPut(12 - np + j, pl[j], po[j]);
    }
    return no;
}
#else
static int Coop_CcGather(int *start) {
    *start = 0;
    return Coop_CcGatherShift();
}
#endif
#if COOP_OPT_CC_HORZSQ
#if COOP_LOG
extern "C" u32 gCoopPerfAB; /* (lab, cmd 5: bit 0x400, this one off; coop_actors.cpp) */
#define COOP_CC_SQ_ON (!(gCoopPerfAB & 0x400))
#else
#define COOP_CC_SQ_ON 1
#endif
/* 1: vec3_horz_len(sep) >= R for sure, i.e. overlap = R - it <= 0, from the
   square alone: cstd::sqrt(s) is (floor(sqrt(4s)) + 1) >> 1, and that is
   >= R (R >= 1) exactly when 4s >= (2R - 1)^2. Only for R < 2^27, after
   the box test (|x|, |z| <= R + 2): 4s < 2^58, nothing wraps, the same
   s32 root retail takes. Else 0: the root as before. */
static inline int Coop_CcApart(const FxVec3 &sep, fx32 R) {
    u64 s, k;
    if (!COOP_CC_SQ_ON || R < 1 || R >= 0x8000000)
        return 0;
    s = (u64)((s64)sep.x * sep.x + (s64)sep.z * sep.z);
    k = (u64)(2 * R - 1);
    return (s << 2) >= k * k;
}
#if COOP_DEBUG
/* (log 223's pairs still take the root: the log line as it was) */
static inline int Coop_CcLogged(u32 a, u32 b) {
    return Coop_NativeRunning() && sNs.F < 240 && (sNs.F & 3) == 0 && Coop_PlayerAid(a) >= 0 && Coop_PlayerAid(b) >= 0;
}
#else
#define Coop_CcLogged(a, b) 0
#endif
#endif
static void Coop_CcProcess(void) {
    u32 ownerID, shared_flags, oid;
    fx32 vertical_overlap, horizontal_distance, overlap, reach;
    FxVec3 *position, separation;
    dCc_c *head, *other;
#if COOP_NATIVE && COOP_OPT_NATIVE_DIRECT
    const int skip = 0; /* (Coop_CcSkip: 0 whenever COOP_NATIVE, its Coop_On() is) */
#else
    int skip = !Coop_Native();
#endif
    int n = 0, i, j, i0;
#if COOP_PERF
    u16 t0 = OS_GetTickLo();
#endif
    n = Coop_CcGather(&i0); /* (with the first snapshot) */
    if (n >= 0) {
        for (i = i0; i < n; i++) {
            u32 hf = sCcF[i].f, hv = sCcF[i].v;
            fx32 hx = sCcG[i].x, hy = sCcG[i].y, hz = sCcG[i].z, hh = sCcG[i].h, hr = sCcG[i].r + 2;
            ownerID = sCcG[i].o;
            const CoopCcF *q, *qe = &sCcF[n];
            for (q = &sCcF[i]; (q = Coop_CcScan(q + 1, qe, &sCcF[i])) < qe;) { /* (the flag and height rejects: Coop_CcScan) */
                const CoopCcG *g;
                shared_flags = (hf & q->v) | (hv & q->f);
                j = q - sCcF;
                g = &sCcG[j];
                separation.y = g->y - hy;
                if (separation.y < 0)
                    vertical_overlap = g->h + separation.y;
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
                if ((ownerID != 0 && ownerID == oid) || (skip && Coop_CcSkip(ownerID, oid)))
                    continue;
#if COOP_OPT_CC_HORZSQ
                if (Coop_CcApart(separation, reach - 2) && !Coop_CcLogged(ownerID, oid))
                    continue; /* (overlap <= 0 below) */
#endif
                horizontal_distance = vec3_horz_len(&separation);
                if (horizontal_distance == 0) {
                    horizontal_distance = FX32_CONST(1);
                    separation.x = Coop_CcTie(ownerID, oid);
                }
                overlap = hr - 2 + g->r - horizontal_distance;
#if COOP_DEBUG
                if (Coop_NativeRunning() && sNs.F < 240 && (sNs.F & 3) == 0 && Coop_PlayerAid(ownerID) >= 0 && Coop_PlayerAid(oid) >= 0)
                    Coop_Log(223, sNs.F * 100 + Coop_PlayerAid(ownerID) * 10 + Coop_PlayerAid(oid), horizontal_distance >> 6, overlap >> 6);
#endif
                if (overlap <= 0)
                    continue;
                if (Coop_CcTouch(sCcL[i], sCcL[j], ownerID, oid, shared_flags, separation, vertical_overlap,
                                 horizontal_distance, overlap)) {
                    Coop_CcSnap(i0, n);
                    hf = sCcF[i].f;
                    hv = sCcF[i].v;
                    hx = sCcG[i].x;
                    hy = sCcG[i].y;
                    hz = sCcG[i].z;
                    hh = sCcG[i].h;
                    hr = sCcG[i].r + 2;
                }
            }
            sCcL[i]->prev = 0;
            sCcL[i]->next = 0;
        }
        dCc_c::s_list_head = 0;
#if COOP_PERF
        sPfCc += (u16)(OS_GetTickLo() - t0);
#endif
        return;
    }
    if (Coop_NativeRunning())
        Coop_CcCanon();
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
            if ((ownerID != 0 && ownerID == oid) || (skip && Coop_CcSkip(ownerID, oid)))
                continue;
#if COOP_OPT_CC_HORZSQ
            if (Coop_CcApart(separation, reach - 2) && !Coop_CcLogged(ownerID, oid))
                continue; /* (overlap <= 0 below) */
#endif
            horizontal_distance = vec3_horz_len(&separation);
            if (horizontal_distance == 0) {
                horizontal_distance = FX32_CONST(1);
                separation.x = Coop_CcTie(ownerID, oid);
            }
            overlap = head->radius + other->radius - horizontal_distance;
#if COOP_DEBUG
            if (Coop_NativeRunning() && sNs.F < 240 && (sNs.F & 3) == 0 && Coop_PlayerAid(ownerID) >= 0 && Coop_PlayerAid(oid) >= 0)
                Coop_Log(223, sNs.F * 100 + Coop_PlayerAid(ownerID) * 10 + Coop_PlayerAid(oid), horizontal_distance >> 6, overlap >> 6);
#endif
            if (overlap <= 0)
                continue;
            Coop_CcTouch(head, other, ownerID, oid, shared_flags, separation, vertical_overlap, horizontal_distance,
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
#if COOP_PERF
    sPfCc += (u16)(OS_GetTickLo() - t0);
#endif
}
