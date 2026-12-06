/* sm64ds-coop native sync (coop_native.cpp): the state fingerprint's parts
   and its dump, and the spawned actors at a mid-level join. A mods/extra
   file: no retail slot, no budget. */
#include "types.h"
#include "coop.h"
#include "dActor_c.h"
#include "fBase_c.h"
#include "daCoin_c.h"
#include "daIbl_c.h"
extern "C" int data_0209e650, data_ov002_0210e160;
extern "C" u32 OS_GetInitArenaLo(int id);

/* Actors each console has its own way (its camera, the HUD's meter and
   map): out of the spawned part. */
static int Coop_SpOwnView(u32 id) {
    return id == 0xbf || (id >= 0x14c && id <= 0x14f);
}
static u32 Coop_SpPosV(const dActor_c *a) {
    return ((u32)a->mPos.x ^ ((u32)a->mPos.y * 3u) ^ ((u32)a->mPos.z * 7u)) + a->actorID;
}
/* The fingerprint (Coop_NsHash), in three parts so that a mismatch says
   what differs (Coop_NsMerge, log 20):
     bits 24-31  the actors' random state (all 32 bits folded: the per-frame
                 check, 47/49, sees only its low 8)
     bits 12-23  the level objects (death id >= 0), an order-free sum
     bits  0-11  the spawned ones (no death id), the same way
   The players' random state (data_ov002_0210e160) is left out: its only
   draws (St_Walk_Init, St_SlideKick_Init, St_Dive_Init, StartPunchKickStep,
   PlayJumpSound, GetEggWobble; relocs of ov002) pick a voice clip or a Yoshi
   egg's tilt, and a held player (Coop_PuppetBehavior) or a healed one
   (Coop_NsFix) runs those on one console only. Players are out too
   (puppets). */
static u32 Coop_SpFold12(u32 h) { return (h ^ h >> 12 ^ h >> 24) & 0xfffu; }
extern "C" u32 Coop_SpHash(void) {
    u32 r = (u32)data_0209e650, l = 0, s = 0;
    dActor_c *a;
    for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a)) {
        if (a->actorID == 0xbf)
            continue;
        if (a->mDeathTableID >= 0)
            l += Coop_SpPosV(a);
        else if (!Coop_SpOwnView(a->actorID))
            s += Coop_SpPosV(a);
    }
    r ^= r >> 16;
    r ^= r >> 8;
    return (r & 0xffu) << 24 | Coop_SpFold12(l) << 12 | Coop_SpFold12(s);
}
/* which parts two fingerprints differ in: 1 random state, 2 level objects, 4 spawned */
extern "C" int Coop_SpParts(u32 x) {
    return (x >> 24 ? 1 : 0) | (x & 0xfff000u ? 2 : 0) | (x & 0xfffu ? 4 : 0);
}

/* ---- the dump (log 140-144), for the first mismatch of a session ----
   Both consoles, at the same frame (the mismatch's + 60, a fingerprint
   frame, before the stage runs it), every object: tools/coopdump.py diffs
   the two lists and names what differs.
     140 F mismatch-frame parts      (F -1: seen too late here, no dump)
     141 rng-hi rng-lo player-rng-lo
     142 id*1000+actorID pos16 state16   a level object
     143 actorID x z                     a spawned one (units)
     144 level-lines spawned-lines cut   (cut: 1 level, 2 spawned lists cut)
   state16 hashes the object past mPos, without the words that differ by
   console (camera, its view, heap pointers, actor numbers). At most 400 +
   64 lines, once a session. */
#if COOP_LOG
#define COOP_SP_DUMPD 60
static s32 sDmpF = -1, sDmpLast = -1, sDmpHf;
static u8 sDmpParts;
static u16 Coop_SpFold16(u32 h) { return (u16)(h ^ h >> 16); }
static u32 Coop_SpSize(const dActor_c *a) { /* its heap block's (as Coop_WxSize), else dActor_c's */
    const u8 *p = (const u8 *)a;
    u32 s;
    if (*(const u16 *)(p - 16) != 0x5544)
        return 0xd4;
    s = *(const u32 *)(p - 12);
    return s > 0x1400 ? 0x1400 : s & ~3u;
}
static u16 Coop_SpState16(const dActor_c *a, u32 uLo, u32 uHi, u32 heapLo) {
    u32 size = Coop_SpSize(a), off, h = (u32)a->actorID * 0x9e3779b1u;
    int coin = a->actorID >= 0x120 && a->actorID <= 0x122;
    for (off = 0x68; off + 4 <= size; off += 4) {
        u32 v = *(const u32 *)((const u8 *)a + off);
        if ((off >= 0x74 && off < 0x80) || (off >= 0xc4 && off < 0xcc))
            continue; /* its camera-space position, clip result and view bits, carry matrix */
        if (coin && ((off >= 0x8c && off < 0x98) || (off >= 0xd8 && off < 0x178) || (off >= 0x368 && off < 0x398)))
            continue; /* a coin's turn and model matrices (Coop_WxKind) */
        if (off == 0xb0)
            v &= ~0x38u;
        if ((v >= heapLo && v < 0x02800000u) || (v >> 24) == 0x06 || (v >= uLo && v < uHi))
            continue; /* a heap or VRAM pointer, an actor's number */
        h = h * 31u + v + off;
    }
    return Coop_SpFold16(h);
}
static void Coop_SpDump(s32 F) {
    dActor_c *a;
    u32 lo = 0xffffffffu, hi = fBase_c::m_rootUniqueID, heapLo = OS_GetInitArenaLo(0);
    int nl = 0, ns = 0, cut = 0;
    for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a))
        if (a->uniqueID != 0 && a->uniqueID < lo)
            lo = a->uniqueID;
    Coop_Log(140, F, sDmpHf, sDmpParts);
    Coop_Log(141, (int)((u32)data_0209e650 >> 16), data_0209e650 & 0xffff, data_ov002_0210e160 & 0xffff);
    for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a)) {
        if (a->actorID == 0xbf)
            continue;
        if (a->mDeathTableID >= 0) {
            if (nl >= 400) {
                cut |= 1;
                continue;
            }
            nl++;
            Coop_Log(142, a->mDeathTableID * 1000 + a->actorID % 1000, Coop_SpFold16(Coop_SpPosV(a)),
                     Coop_SpState16(a, lo, hi, heapLo));
        } else if (!Coop_SpOwnView(a->actorID)) {
            if (ns >= 64) {
                cut |= 2;
                continue;
            }
            ns++;
            Coop_Log(143, a->actorID, a->mPos.x >> 12, a->mPos.z >> 12);
        }
    }
    Coop_Log(144, nl, ns, cut);
}
/* the first mismatch of the session (frame hf), seen at our frame F */
extern "C" void Coop_SpDumpArm(s32 F, s32 hf, int parts) {
    sDmpHf = hf;
    sDmpParts = (u8)parts;
    sDmpF = hf + COOP_SP_DUMPD;
    if (sDmpF <= F) {
        Coop_Log(140, -1, hf, F);
        sDmpF = -1;
    }
}
/* every session frame, where the fingerprint is taken */
extern "C" void Coop_SpDumpStep(s32 F) {
    if (F < sDmpLast)
        sDmpF = -1; /* a new session: an old one's dump is not due */
    sDmpLast = F;
    if (F != sDmpF)
        return;
    sDmpF = -1;
    Coop_SpDump(F);
}
#else
extern "C" void Coop_SpDumpArm(s32 F, s32 hf, int parts) {}
extern "C" void Coop_SpDumpStep(s32 F) {}
#endif

/* ---- Spawned actors at a mid-level join ----
   The transfer (Coop_Wx*) copies level objects by death id; what was
   spawned since the level began has none, and the newcomer's differ from
   the first one's. The first one's stream ends with a section (death id -2)
   that both consoles apply at the same frame, after every block:
   - the purge: on each console, its dropped coins, the iron balls a spawner
     made (and the spawners' counts and timers, reset alike), the dropped
     water bombs and their pieces. No other actor holds these (a ball's only
     link is its spawner's count, cut first); one in a mouth stays.
   - the dropped coins of the first one (snapshot when the section is made),
     spawned again from their records on both: the same coins in the same
     state everywhere (a resting one rests, a moving one hops again).
   Entries: actorID, param1 (16), area, behavior, disappear timer, heading,
   position: 22 bytes, 12 a chunk; at most COOP_SP_N (3 chunks). */
#define COOP_SP_N 36
#define COOP_SP_REC 22
typedef struct CoopSpRec {
    u16 aid, param, timer;
    s16 ry;
    s8 area;
    u8 beh;
    s32 x, y, z;
} CoopSpRec;
static CoopSpRec sSp[COOP_SP_N];
static u8 sSpN, sSpCur;
static u16 sSpLost; /* coins past COOP_SP_N (purged, not spawned again) */
static int Coop_SpFree(const dActor_c *a) { /* a spawned actor nothing holds */
    return a->mDeathTableID < 0 && !a->shouldBeKilled && a->mEatingPlayer == 0 && !(a->mFlags & 0x60000);
}
/* a dropped coin (an enemy's, a block's, SpawnCoins'): not one paid to a
   player (it follows it), not a level one waiting for its switch */
static int Coop_SpCoin(dActor_c *a) {
    const daCoin_c *c = (const daCoin_c *)a;
    u32 k = a->param1 & 0xf, b;
    if ((a->actorID != 0x120 && a->actorID != 0x122) || !Coop_SpFree(a) || c->mFollowTarget != 0)
        return 0;
    if (k != 0 && k != 2 && k != 3 && k != 6)
        return 0;
    b = (u32)c->mBehaviorType;
    return b == 0 || b == 2 || b == 3 || b == 4 || b == 6;
}
static void Coop_SpSnap(void) {
    dActor_c *a;
    sSpN = sSpCur = 0;
    sSpLost = 0;
    for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a)) {
        const daCoin_c *c = (const daCoin_c *)a;
        CoopSpRec *r;
        if (!Coop_SpCoin(a))
            continue;
        if (sSpN >= COOP_SP_N) {
            sSpLost++;
            continue;
        }
        r = &sSp[sSpN++];
        r->aid = a->actorID;
        r->param = (u16)a->param1;
        r->area = a->mAreaId;
        r->beh = (u8)c->mBehaviorType;
        r->timer = c->mDisappearTimer;
        r->ry = a->mPrevAngle.y;
        r->x = a->mPos.x;
        r->y = a->mPos.y;
        r->z = a->mPos.z;
    }
}
static void Coop_SpPut32(u8 *o, u32 v) {
    o[0] = (u8)v;
    o[1] = (u8)(v >> 8);
    o[2] = (u8)(v >> 16);
    o[3] = (u8)(v >> 24);
}
static u32 Coop_SpGet32(const u8 *d) {
    return (u32)d[0] | (u32)d[1] << 8 | (u32)d[2] << 16 | (u32)d[3] << 24;
}
/* the first one: the next section chunk (first: the snapshot and the purge
   flag). Its length; the same bytes are applied on both. */
extern "C" int Coop_SpFill(u8 *out, int room, int first) {
    int len = 4, n = 0;
    if (first)
        Coop_SpSnap();
    while (sSpCur < sSpN && len + COOP_SP_REC <= room) {
        const CoopSpRec *r = &sSp[sSpCur++];
        u8 *o = out + len;
        o[0] = (u8)r->aid;
        o[1] = (u8)(r->aid >> 8);
        o[2] = (u8)r->param;
        o[3] = (u8)(r->param >> 8);
        o[4] = (u8)r->area;
        o[5] = r->beh;
        o[6] = (u8)r->timer;
        o[7] = (u8)(r->timer >> 8);
        o[8] = (u8)r->ry;
        o[9] = (u8)((u16)r->ry >> 8);
        Coop_SpPut32(o + 10, (u32)r->x);
        Coop_SpPut32(o + 14, (u32)r->y);
        Coop_SpPut32(o + 18, (u32)r->z);
        len += COOP_SP_REC;
        n++;
    }
    out[0] = 0xfe; /* death id -2 */
    out[1] = 0xff;
    out[2] = (u8)(first ? 1 : 0);
    out[3] = (u8)n;
    return len;
}
extern "C" int Coop_SpLeft(void) { return sSpCur < sSpN; }
/* both consoles: what neither may keep of its own (see above) */
static void Coop_SpPurge(int *nc, int *nb) {
    dActor_c *a;
    for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a)) {
        if (a->actorID == 0xdc) { /* IRONBALL */
            daIbl_c *b = (daIbl_c *)a;
            if (b->mVariant == daIbl_KIND_SPAWNER) {
                b->mLiveBalls = 0; /* its balls go here and over there: the same count, the same next one */
                b->mStateTimer = 30;
            } else if (b->mDispenser != 0 && Coop_SpFree(a)) {
                b->mDispenser = 0; /* (its count is reset above) */
                a->MarkForDestruction();
                *nb += 100;
            }
        } else if (a->actorID == 0xd0) { /* WATERBOMB: a dropped bomb, a cannon's, the pieces (not a dropper) */
            if (*(const s32 *)((const u8 *)a + 0x3c8) != 0 && Coop_SpFree(a)) { /* daWbm_c::mVariant */
                a->MarkForDestruction();
                *nb += 1;
            }
        } else if (Coop_SpCoin(a)) {
            a->MarkForDestruction();
            ++*nc;
        }
    }
}
static int Coop_SpMake(const u8 *d) {
    Vector3 pos;
    Vector3_16 rot;
    dActor_c *a;
    daCoin_c *c;
    u16 aid = (u16)(d[0] | d[1] << 8);
    if (aid != 0x120 && aid != 0x122)
        return 0; /* (only coins come this way) */
    pos.x = (s32)Coop_SpGet32(d + 10);
    pos.y = (s32)Coop_SpGet32(d + 14);
    pos.z = (s32)Coop_SpGet32(d + 18);
    rot.x = rot.z = 0;
    rot.y = (s16)(d[8] | d[9] << 8);
    a = dActor_c::Spawn(aid, (u32)(d[2] | d[3] << 8), pos, &rot, (s8)d[4], -1);
    if (a == 0)
        return 0;
    c = (daCoin_c *)a;
    a->mPrevAngle.y = rot.y;
    c->mDisappearTimer = (u16)(d[6] | d[7] << 8);
    if (d[5] == 4) { /* it rested there: it rests here */
        c->mBehaviorType = 4;
        a->mSpeed.x = a->mSpeed.y = a->mSpeed.z = 0;
        a->mHorzSpeed = 0;
        a->mVertAccel = 0;
    }
    return 1;
}
/* a section record in a chunk being applied (Coop_WxTakeData, both
   consoles at the same frame): its length, -1 if cut */
extern "C" int Coop_SpTake(const u8 *d, int len) {
    int n, i, rl, nc = 0, nb = 0, ns = 0;
    if (len < 4)
        return -1;
    n = d[3];
    rl = 4 + n * COOP_SP_REC;
    if (rl > len)
        return -1;
    if (d[2] & 1)
        Coop_SpPurge(&nc, &nb);
    for (i = 0; i < n; i++)
        ns += Coop_SpMake(d + 4 + i * COOP_SP_REC);
    Coop_Log(145, nc, nb, ns * 1000 + sSpLost); /* coins purged, balls*100+bombs purged, spawned*1000+left out */
    return rl;
}
