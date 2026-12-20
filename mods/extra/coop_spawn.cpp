/* sm64ds-coop native sync (coop_native.cpp): the state fingerprint's parts
   and its dump, and the spawned actors at a mid-level join. A mods/extra
   file: no retail slot, no budget. */
#include "types.h"
#include "coop.h"
#include "dActor_c.h"
#include "fBase_c.h"
#include "daCoin_c.h"
#include "daIbl_c.h"
#include "daFish_c.h"
#include "daSBird_c.h"
#include "daBtfly_c.h"
#include "daWater_Ring_c.h"
#include "daYegg_c.h"
#include "daWater_Hakidasi_c.h"
#include "daManta_c.h"
extern "C" int gActorRng, sPlayerRng, gMinigameRng;
extern "C" u32 OS_GetInitArenaLo(int id);

/* Actors each console has its own way (its camera, the HUD's meter and
   map): out of the spawned part. */
static int Coop_SpOwnView(u32 id) {
    /* (school fish 0x158 too: no collision, nothing reads them; they follow
       the nearest player as each console has it, their draws their own: Coop_NsCull) */
    /* (SOUND_OBJ 0x167 too, COOP_FIX_SNDOBJ: a music cue, no collision, no
       draw; it lives as the sound engine does, each console's own: its
       InitResources ends the others while gSubSoundID is one of its list,
       its Behavior ends it on gSubSoundID, gSubVolume, gMusicVolume and
       Sound::PlaySub's answer. Castle 2F, a player put by a door: the
       spawned part apart, COOP 20 at +420/+480, in v1.3.2 too) */
    return id == 0xbf || (id >= 0x14c && id <= 0x14f) || id == 0x158 || (COOP_FIX_SNDOBJ && id == 0x167);
}
/* Level objects the same way: the mirror room's Lakitu (C_JUGEM, its
   StateHoverMain puts it where the camera is, mirrored), the mirror's Luigi
   (LUIGI 0xc3: ExecuteMirror puts it where our player is, mirrored) */
static int Coop_SpLvView(u32 id) { return id == 0xeb || (COOP_FIX_MIRLUIGI && id == 0xc3); }
static u32 Coop_SpPosV(const dActor_c *a) {
    return ((u32)a->mPos.x ^ ((u32)a->mPos.y * 3u) ^ ((u32)a->mPos.z * 7u)) + a->actorID;
}
/* The fingerprint (Coop_NsHash), in three parts so that a mismatch says
   what differs (Coop_NsMerge, log 20):
     bits 24-31  the actors' random state (all 32 bits folded: the per-frame
                 check, 47/49, sees only its low 8)
     bits 12-23  the level objects (death id >= 0), an order-free sum
     bits  0-11  the spawned ones (no death id), the same way
   The players' random state (sPlayerRng) is left out: its only
   draws (St_Walk_Init, St_SlideKick_Init, St_Dive_Init, StartPunchKickStep,
   PlayJumpSound, GetEggWobble; relocs of ov002) pick a voice clip or a Yoshi
   egg's tilt, and a held player (Coop_PuppetBehavior) or a healed one
   (Coop_NsFix) runs those on one console only. Players are out too
   (puppets). */
static u32 Coop_SpFold12(u32 h) { return (h ^ h >> 12 ^ h >> 24) & 0xfffu; }
#if COOP_LOG
/* (debug) what each object put in the last two fingerprints: at a mismatch
   both consoles log the one of its frame (log 206), so the object apart AT
   that frame is named (the dump 60 frames later often found it back) */
#define COOP_SPR_N 320
static struct { s32 f; u16 n; u16 key[COOP_SPR_N]; u16 v[COOP_SPR_N]; } sSpR[2];
static s32 sSpRF = -1;
extern "C" void Coop_SpRingF(s32 F) { sSpRF = F; }
#endif
extern "C" u32 Coop_SpHash(void) {
    u32 r = (u32)gActorRng, l = 0, s = 0;
    dActor_c *a;
#if COOP_LOG
    int ri = sSpRF >= 0 ? (sSpRF / 30) & 1 : -1;
    if (ri >= 0) {
        sSpR[ri].f = sSpRF;
        sSpR[ri].n = 0;
    }
#endif
    for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a)) {
        u32 pv;
        int key = -1;
        if (a->actorID == 0xbf)
            continue;
        if (a->mDeathTableID >= 0) {
            if (Coop_SpLvView(a->actorID))
                continue;
            l += pv = Coop_SpPosV(a);
            key = a->mDeathTableID & 0x7fff;
        } else if (a->actorID == 9 && ((daYegg_c *)a)->mState == daYegg_STATE_FOLLOW_PLAYER) {
            /* an egg trailing its Yoshi eases after the player as each console
               has it (a copy, corrected late): there, not where (L20 4P) */
            s += pv = 9u * 0x9e3779b1u;
            key = 0x8000 | a->actorID;
        } else if (!Coop_SpOwnView(a->actorID)) {
            s += pv = Coop_SpPosV(a);
            key = 0x8000 | a->actorID;
        }
#if COOP_LOG
        if (key >= 0 && ri >= 0 && sSpR[ri].n < COOP_SPR_N) {
            sSpR[ri].key[sSpR[ri].n] = (u16)key;
            sSpR[ri].v[sSpR[ri].n++] = (u16)(pv ^ pv >> 16);
        }
#endif
    }
#if COOP_LOG
    sSpRF = -1;
#endif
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
    Coop_Log(141, (int)((u32)gActorRng >> 16), gActorRng & 0xffff, sPlayerRng & 0xffff);
    for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a)) {
        if (a->actorID == 0xbf)
            continue;
        if (a->mDeathTableID >= 0) {
            if (Coop_SpLvView(a->actorID))
                continue;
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
    {   /* 206 hf key value: each object's part of the fingerprint at hf (key: death id, or 0x8000|kind) */
        int ri = (hf / 30) & 1, i;
        if (sSpR[ri].f == hf)
            for (i = 0; i < sSpR[ri].n; i++)
                Coop_Log(206, hf, sSpR[ri].key[i], sSpR[ri].v[i]);
    }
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
/* (debug, the lab's cmd 4) the level object of death id did, block by block
   (64 bytes, the dump's words left out), every 5 session frames: 136 F blk h16 */
extern "C" void *sSpTrPly;
void *sSpTrPly;
extern "C" s32 sLabTrF;
extern "C" s32 Coop_WxEndFrame(void); /* (coop_native.cpp: the last transfer's end) */
extern "C" void Coop_SpTrace(s32 F, s32 did) {
    dActor_c *a;
    u32 lo = 0xffffffffu, hi = fBase_c::m_rootUniqueID, heapLo = OS_GetInitArenaLo(0), size, off;
    if (COOP_PROBE && (F == 179 || F == 350 || F == Coop_WxEndFrame() + 1)) { /* (probe) HMC 4P: the rocks, Dorrie and its cap word by word (218 kind<<8|n, off, v) */
        u32 ulo = 0xffffffffu;
        for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a))
            if (a->uniqueID != 0 && a->uniqueID < ulo)
                ulo = a->uniqueID;
        Coop_Log(229, F, 0, 0); /* (the dump's frame) */
        for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a)) {
            dActor_c *x;
            int n = 0;
            u32 sz, o;
            if ((a->actorID != 0xdd && a->actorID != 0xa9 && a->actorID != 0xa8) || a->shouldBeKilled)
                continue;
            for (x = dActor_c::Next(0); x != a; x = dActor_c::Next(x))
                if (x->actorID == a->actorID && !x->shouldBeKilled)
                    n++;
            sz = Coop_SpSize(a);
            for (o = 0x5c; o + 4 <= sz; o += 4) {
                u32 v = *(const u32 *)((const u8 *)a + o);
                if ((o >= 0x74 && o < 0x80) || (o >= 0xc4 && o < 0xcc))
                    continue;
                if (((v >= heapLo && v < 0x02800000u) || (v >> 24) == 0x06 || (v >= ulo && v < hi)) &&
                    !(F != 350 && a->actorID == 0xa8))
                    continue; /* (Dorrie at 179: every word) */
                Coop_Log(218, a->actorID << 8 | n, (int)o, (int)v);
            }
        }
    }
    if (COOP_PROBE && (F == 200 || F == 290)) { /* (probe) every object with no death id: 217 F<<12|kind, n, state */
        u32 ulo = 0xffffffffu;
        for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a))
            if (a->uniqueID != 0 && a->uniqueID < ulo)
                ulo = a->uniqueID;
        for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a)) {
            dActor_c *x;
            int n = 0;
            if (a->mDeathTableID >= 0 || a->actorID == 0xbf || a->shouldBeKilled)
                continue;
            for (x = dActor_c::Next(0); x != a; x = dActor_c::Next(x))
                if (x->actorID == a->actorID && x->mDeathTableID < 0)
                    n++;
            Coop_Log(217, F << 12 | a->actorID, n, Coop_SpState16(a, ulo, hi, heapLo));
            if (F == 290 && n < 4 && (a->actorID == 0x15d || a->actorID == 0x161 || a->actorID == 0xb2 || a->actorID == 0xc5 ||
                                      a->actorID == 0x158 || a->actorID == 0xdc || a->actorID == 0x116 || a->actorID == 0x118 ||
                                      a->actorID == 0x162)) {
                u32 sz = Coop_SpSize(a), o;
                for (o = 0x5c; o + 4 <= sz; o += 4) { /* its words (218 kind<<8|n, off, v), the state's filter */
                    u32 v = *(const u32 *)((const u8 *)a + o);
                    if ((o >= 0x74 && o < 0x80) || (o >= 0xc4 && o < 0xcc))
                        continue;
                    if ((v >= heapLo && v < 0x02800000u) || (v >> 24) == 0x06 || (v >= ulo && v < hi))
                        continue;
                    Coop_Log(218, a->actorID << 8 | n, (int)o, (int)v);
                }
            }
        }
    }
    if ((did < 0 && did > -100) || (F % 5 != 0 && !(F >= sLabTrF - 2 && F <= sLabTrF + 18)) || F > 900)
        return;
    for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a))
        if (a->uniqueID != 0 && a->uniqueID < lo)
            lo = a->uniqueID;
    if (did <= -1000) { /* (debug) the first actor of kind -1000 - did (a spawned one) */
        for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a))
            if (a->actorID == -1000 - did && !a->shouldBeKilled)
                break;
    } else if (did <= -100) /* a player, by aid: the one given (Coop_NsStep) */
        a = (dActor_c *)sSpTrPly;
    else
        for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a))
            if (a->mDeathTableID == did && a->actorID != 0xbf)
                break;
    if (a == 0)
        return;
    size = Coop_SpSize(a);
    for (off = 0x40; off < size; off += 0x40) {
        u32 h = 0, o;
        for (o = off; o < off + 0x40 && o + 4 <= size; o += 4) {
            u32 v = *(const u32 *)((const u8 *)a + o);
            if ((o >= 0x74 && o < 0x80) || (o >= 0xc4 && o < 0xcc))
                continue;
            if (o == 0xb0)
                v &= ~0x38u;
            if ((v >= heapLo && v < 0x02800000u) || (v >> 24) == 0x06 || (v >= lo && v < hi))
                continue;
            h = h * 31u + v + o;
        }
        Coop_Log(136, F, (int)(off >> 6), Coop_SpFold16(h));
    }
    if (F == sLabTrF) { /* (probe) every actor's number and kind (players: 0xbf) (231 uid, kind, death id) */
        dActor_c *x;
        for (x = dActor_c::Next(0); x != 0; x = dActor_c::Next(x))
            Coop_Log(231, (int)(x->uniqueID & 0xffffff), x->actorID, x->mDeathTableID);
    }
    if (F >= sLabTrF && F <= sLabTrF + 14) /* (probe) every word, raw */
        for (off = 0x40; off + 4 <= size; off += 4)
            Coop_Log(139, F, (int)off, (int)*(const u32 *)((const u8 *)a + off));
    if (F == 400) /* an actor's words, one by one (the same filter) */
        for (off = 0x40; off + 4 <= size; off += 4) {
            u32 v = *(const u32 *)((const u8 *)a + off);
            if ((off >= 0x74 && off < 0x80) || (off >= 0xc4 && off < 0xcc))
                continue;
            if ((v >= heapLo && v < 0x02800000u) || (v >> 24) == 0x06 || (v >= lo && v < hi))
                continue;
            Coop_Log(135, F, (int)off, (int)v);
        }
}
#else
extern "C" void Coop_SpTrace(s32 F, s32 did) {}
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
   - the fish a school spawner made (each console spawned its own, around
     its own player, from its own random state): purged on both, and the
     first one's spawned again on both with their whole state, the spawner
     by death id, its count made from them.
   Entries: actorID, param1 (16), area, behavior, disappear timer, heading,
   position: 22 bytes, 12 a chunk; at most COOP_SP_N (3 chunks). A fish's:
   COOP_SP_FREC bytes, at most COOP_SP_FN. */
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
#define COOP_SP_FN 64
#define COOP_SP_FREC 46
typedef struct CoopSpFish {
    u16 param;
    s16 spawner; /* its spawner's death id */
    s8 area;
    u8 state, wander, turnHi;
    s16 ry, turn, target;
    u16 frame, timer;
    s32 x, y, z, horz, vy, maxSp, trig;
} CoopSpFish;
static int Coop_SpFree(const dActor_c *a);
static CoopSpFish sSpF[COOP_SP_FN];
static u8 sSpFN, sSpFCur;
/* A castle grounds flock's followers (SBIRD 0x157 not leading): spawned by
   their leader, a level object, around it with each console's own random
   state (StateSpawnFlock) or on it at take-off (StateLaunchFlock): purged on
   both, the first one's spawned again on both, whole. COOP_SP_BREC bytes. */
#define COOP_SP_BN 32
#define COOP_SP_BREC 40
typedef struct CoopSpBird {
    u16 param;
    s16 leader; /* its leader's death id */
    s8 area;
    u8 state, frame;
    s16 rx, ry, rz;
    s32 x, y, z, fly, horz, vy;
} CoopSpBird;
static CoopSpBird sSpB[COOP_SP_BN];
static u8 sSpBN, sSpBCur;
/* Butterflies (BUTTERFLY 0x150) a level one spawned: State0's swarm, at
   places each console drew from its own random state, and State4's pair
   near a player: no link to the one that made them. Purged on both, the
   first one's spawned again on both, whole. COOP_SP_TREC bytes. */
#define COOP_SP_TN 32
#define COOP_SP_TREC 68
typedef struct CoopSpFly {
    u16 param;
    s8 area;
    u8 state, kind, anim;
    s16 rx, ry, wander;
    u16 flutter;
    s32 x, y, z, hx, hy, hz, px, py, pz, horz, timer, scale, frame;
} CoopSpFly;
static CoopSpFly sSpT[COOP_SP_TN];
static u8 sSpTN, sSpTCur;
/* Water rings (WATER_RING 0xf4) a spout (WATER_HAKIDASI 0xf5, type 2) or a
   manta (MANTA 0xe2, type 1) made on its own clock: the maker comes whole in
   the transfer (its timer, its pass count, its list of rings), its rings did
   not: each console's rose from its own spawns (Dire, Dire Docks 2P: COOP 20
   at 150-210, till they faded). Purged on both, the first one's made again
   on both, whole, each back in its maker's list at its slot (the order a
   pass counts in) and as its passed ring if it was. COOP_SP_RREC bytes. */
#define COOP_SP_WN 24
#define COOP_SP_RREC 68
typedef struct CoopSpRing {
    u16 param;
    s16 maker; /* its maker's death id */
    s8 area;
    u8 flags, slot, opacity; /* flags: 1 passed (fading), 2 its maker's passed ring; slot 0xff: in no list */
    s16 rx, ry, rz, prevPly;
    u16 timer;
    s32 x, y, z, vx, vy, vz, wobble, spin, scaleBase, scale, texSpeed, texFrame;
} CoopSpRing;
static CoopSpRing sSpW[COOP_SP_WN];
static u8 sSpWN, sSpWCur;
extern daWater_Ring_c::State sPassedState; /* the ring's passed state */
/* a ring nothing else holds and its maker, a level object; its list (20) and its passed ring */
static dActor_c *Coop_SpRingMaker(const dActor_c *a, u32 **ids, dActor_c ***hit) {
    const daWater_Ring_c *r = (const daWater_Ring_c *)a;
    dActor_c *m;
    if (a->actorID != 0xf4 || !Coop_SpFree(a))
        return 0;
    m = r->mSpawner;
    if (m == 0 || m->mDeathTableID < 0 || m->shouldBeKilled)
        return 0;
    if (r->mRingType == 2 && m->actorID == 0xf5) {
        *ids = ((daWater_Hakidasi_c *)m)->mSpawnedIDs;
        *hit = &((daWater_Hakidasi_c *)m)->mPassedRing;
        return m;
    }
    if (r->mRingType == 1 && m->actorID == 0xe2) {
        *ids = (u32 *)((daManta_c *)m)->mRingIDs;
        *hit = &((daManta_c *)m)->mHitRing;
        return m;
    }
    return 0;
}
/* Shots in flight (PROPELLER_HEYHO_FIRE 0xe9: a Snufit's, a Fly Guy's),
   made by their shooter on its own clock: the newcomer's shooter comes whole
   in the transfer, its shots did not (Hazy Maze Cave 4P: one on the first
   one alone, COOP 20). Purged on both like the bubbles below; made again
   from a snapshot they would come back after their burst (the section is
   applied ~20 frames after it is made: two shots fired again, L33 4P).
   Bowser's flames (KOOPAFIRE 0x118) the same way: his breath came whole in
   the transfer, its flames did not (Bowser in the Sky battle 4P, COOP 20). */
static int Coop_SpShot(const dActor_c *a) { return (a->actorID == 0xe9 || a->actorID == 0x118) && Coop_SpFree(a); }
/* a flock's follower nothing else holds, its leader a level object */
static daSBird_c *Coop_SpFlock(dActor_c *a) {
    daSBird_c *b = (daSBird_c *)a, *l;
    if (a->actorID != 0x157 || b->mIsLeader != 0 || !Coop_SpFree(a))
        return 0;
    l = (daSBird_c *)dActor_c::FindWithID(b->mOwnerID);
    return l != 0 && l->actorID == 0x157 && l->mDeathTableID >= 0 ? l : 0;
}
/* a fish of a school (not its spawner), its spawner a level object */
static daFish_c *Coop_SpSchool(dActor_c *a) {
    daFish_c *f = (daFish_c *)a, *sp;
    if (a->actorID != 0x158 || f->mIsSpawner != 0 || !Coop_SpFree(a))
        return 0;
    sp = (daFish_c *)dActor_c::FindWithID(f->mSpawnerID);
    return sp != 0 && sp->actorID == 0x158 && sp->mDeathTableID >= 0 ? sp : 0;
}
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
    sSpFN = sSpFCur = 0;
    sSpBN = sSpBCur = 0;
    sSpTN = sSpTCur = 0;
    sSpWN = sSpWCur = 0;
    sSpLost = 0;
    for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a)) {
        const daCoin_c *c = (const daCoin_c *)a;
        const daFish_c *sp = Coop_SpSchool(a);
        const daSBird_c *ld = Coop_SpFlock(a);
        CoopSpRec *r;
        u32 *ids;
        dActor_c **hit;
        const dActor_c *mk = Coop_SpRingMaker(a, &ids, &hit);
        if (mk != 0) {
            const daWater_Ring_c *w = (const daWater_Ring_c *)a;
            CoopSpRing *q;
            int i;
            if (sSpWN >= COOP_SP_WN) {
                sSpLost++;
                continue;
            }
            q = &sSpW[sSpWN++];
            q->param = (u16)a->param1;
            q->maker = (s16)mk->mDeathTableID;
            q->area = a->mAreaId;
            q->flags = (u8)((w->mState == &sPassedState) | (*hit == a) << 1);
            q->slot = 0xff;
            for (i = 0; i < 20; i++)
                if (ids[i] == a->uniqueID)
                    q->slot = (u8)i;
            q->opacity = w->mOpacity;
            q->rx = a->mPrevAngle.x; q->ry = a->mPrevAngle.y; q->rz = a->mPrevAngle.z;
            q->prevPly = w->mPrevPlayerAngle;
            q->timer = w->mStateTimer;
            q->x = a->mPos.x; q->y = a->mPos.y; q->z = a->mPos.z;
            q->vx = a->mSpeed.x; q->vy = a->mSpeed.y; q->vz = a->mSpeed.z;
            q->wobble = w->mWobblePhase;
            q->spin = w->mSpinPhase;
            q->scaleBase = w->mScaleBase;
            q->scale = a->mScale.x;
            q->texSpeed = w->mTextureTransformer.speed;
            q->texFrame = w->mTextureTransformer.currFrame;
            continue;
        }
        if (a->actorID == 0x150 && Coop_SpFree(a)) {
            const daBtfly_c *b = (const daBtfly_c *)a;
            CoopSpFly *q;
            if (sSpTN >= COOP_SP_TN) {
                sSpLost++;
                continue;
            }
            q = &sSpT[sSpTN++];
            q->param = (u16)a->param1;
            q->area = a->mAreaId;
            q->state = (u8)b->mState;
            q->kind = b->mKind;
            q->anim = b->mUseAnimModel;
            q->rx = a->mPrevAngle.x; q->ry = a->mPrevAngle.y;
            q->wander = b->mWanderAngle;
            q->flutter = b->mFlutterPhase;
            q->x = a->mPos.x; q->y = a->mPos.y; q->z = a->mPos.z;
            q->hx = b->mHomePos.x; q->hy = b->mHomePos.y; q->hz = b->mHomePos.z;
            q->px = a->mPrevPos.x; q->py = a->mPrevPos.y; q->pz = a->mPrevPos.z;
            q->horz = a->mHorzSpeed;
            q->timer = b->mStateTimer;
            q->scale = b->mScale;
            q->frame = b->mAnmModel.currFrame;
            continue;
        }
        if (ld != 0) {
            const daSBird_c *b = (const daSBird_c *)a;
            CoopSpBird *q;
            if (sSpBN >= COOP_SP_BN) {
                sSpLost++;
                continue;
            }
            q = &sSpB[sSpBN++];
            q->param = (u16)a->param1;
            q->leader = (s16)ld->mDeathTableID;
            q->area = a->mAreaId;
            q->state = (u8)b->mState;
            q->frame = (u8)((u32)b->mAnmModel.currFrame >> 12);
            q->rx = a->mPrevAngle.x; q->ry = a->mPrevAngle.y; q->rz = a->mAngle.z;
            q->x = a->mPos.x; q->y = a->mPos.y; q->z = a->mPos.z;
            q->fly = b->mFlySpeed;
            q->horz = a->mHorzSpeed;
            q->vy = a->mSpeed.y;
            continue;
        }
        if (sp != 0) {
            const daFish_c *f = (const daFish_c *)a;
            CoopSpFish *q;
            if (sSpFN >= COOP_SP_FN) {
                sSpLost++;
                continue;
            }
            q = &sSpF[sSpFN++];
            q->param = (u16)a->param1;
            q->spawner = (s16)sp->mDeathTableID;
            q->area = a->mAreaId;
            q->state = (u8)f->mState;
            q->wander = f->mWanderTimer;
            q->ry = a->mPrevAngle.y;
            q->turn = f->mTurnSpeed;
            q->target = f->mTargetAngle;
            q->frame = (u16)((u32)f->mAnmModel.currFrame >> 12);
            q->timer = (u16)f->mStateTimer;
            q->x = a->mPos.x; q->y = a->mPos.y; q->z = a->mPos.z;
            q->horz = a->mHorzSpeed;
            q->vy = a->mSpeed.y;
            q->maxSp = f->mMaxSpeed;
            q->trig = f->mTriggerDist;
            continue;
        }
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
    while (sSpCur >= sSpN && sSpFCur < sSpFN && len + COOP_SP_FREC <= room && n < 255) {
        const CoopSpFish *q = &sSpF[sSpFCur++];
        u8 *o = out + len;
        o[0] = 0x58;
        o[1] = 0x01;
        o[2] = (u8)q->param;
        o[3] = (u8)(q->param >> 8);
        o[4] = (u8)q->area;
        o[5] = q->state;
        o[6] = (u8)q->spawner;
        o[7] = (u8)((u16)q->spawner >> 8);
        o[8] = (u8)q->ry;
        o[9] = (u8)((u16)q->ry >> 8);
        Coop_SpPut32(o + 10, (u32)q->x);
        Coop_SpPut32(o + 14, (u32)q->y);
        Coop_SpPut32(o + 18, (u32)q->z);
        Coop_SpPut32(o + 22, (u32)q->horz);
        Coop_SpPut32(o + 26, (u32)q->vy);
        Coop_SpPut32(o + 30, (u32)q->maxSp);
        Coop_SpPut32(o + 34, (u32)q->trig);
        o[38] = (u8)q->turn;
        o[39] = (u8)((u16)q->turn >> 8);
        o[40] = (u8)q->target;
        o[41] = (u8)((u16)q->target >> 8);
        o[42] = (u8)q->timer;
        o[43] = (u8)(q->timer >> 8);
        o[44] = q->wander;
        o[45] = (u8)q->frame;
        len += COOP_SP_FREC;
        n++;
    }
    while (sSpCur >= sSpN && sSpFCur >= sSpFN && sSpBCur < sSpBN && len + COOP_SP_BREC <= room && n < 255) {
        const CoopSpBird *q = &sSpB[sSpBCur++];
        u8 *o = out + len;
        o[0] = 0x57;
        o[1] = 0x01;
        o[2] = (u8)q->param;
        o[3] = (u8)(q->param >> 8);
        o[4] = (u8)q->area;
        o[5] = q->state;
        o[6] = (u8)q->leader;
        o[7] = (u8)((u16)q->leader >> 8);
        o[8] = (u8)q->rx;
        o[9] = (u8)((u16)q->rx >> 8);
        o[10] = (u8)q->ry;
        o[11] = (u8)((u16)q->ry >> 8);
        o[12] = (u8)q->rz;
        o[13] = (u8)((u16)q->rz >> 8);
        Coop_SpPut32(o + 14, (u32)q->x);
        Coop_SpPut32(o + 18, (u32)q->y);
        Coop_SpPut32(o + 22, (u32)q->z);
        Coop_SpPut32(o + 26, (u32)q->fly);
        Coop_SpPut32(o + 30, (u32)q->horz);
        Coop_SpPut32(o + 34, (u32)q->vy);
        o[38] = q->frame;
        o[39] = 0;
        len += COOP_SP_BREC;
        n++;
    }
    while (sSpCur >= sSpN && sSpFCur >= sSpFN && sSpBCur >= sSpBN && sSpTCur < sSpTN && len + COOP_SP_TREC <= room &&
           n < 255) {
        const CoopSpFly *q = &sSpT[sSpTCur++];
        u8 *o = out + len;
        o[0] = 0x50;
        o[1] = 0x01;
        o[2] = (u8)q->param;
        o[3] = (u8)(q->param >> 8);
        o[4] = (u8)q->area;
        o[5] = q->state;
        o[6] = q->kind;
        o[7] = q->anim;
        o[8] = (u8)q->rx;
        o[9] = (u8)((u16)q->rx >> 8);
        o[10] = (u8)q->ry;
        o[11] = (u8)((u16)q->ry >> 8);
        o[12] = (u8)q->wander;
        o[13] = (u8)((u16)q->wander >> 8);
        o[14] = (u8)q->flutter;
        o[15] = (u8)(q->flutter >> 8);
        Coop_SpPut32(o + 16, (u32)q->x);
        Coop_SpPut32(o + 20, (u32)q->y);
        Coop_SpPut32(o + 24, (u32)q->z);
        Coop_SpPut32(o + 28, (u32)q->hx);
        Coop_SpPut32(o + 32, (u32)q->hy);
        Coop_SpPut32(o + 36, (u32)q->hz);
        Coop_SpPut32(o + 40, (u32)q->px);
        Coop_SpPut32(o + 44, (u32)q->py);
        Coop_SpPut32(o + 48, (u32)q->pz);
        Coop_SpPut32(o + 52, (u32)q->horz);
        Coop_SpPut32(o + 56, (u32)q->timer);
        Coop_SpPut32(o + 60, (u32)q->scale);
        Coop_SpPut32(o + 64, (u32)q->frame);
        len += COOP_SP_TREC;
        n++;
    }
    while (sSpCur >= sSpN && sSpFCur >= sSpFN && sSpBCur >= sSpBN && sSpTCur >= sSpTN && sSpWCur < sSpWN &&
           len + COOP_SP_RREC <= room && n < 255) {
        const CoopSpRing *q = &sSpW[sSpWCur++];
        u8 *o = out + len;
        o[0] = 0xf4;
        o[1] = 0x00;
        o[2] = (u8)q->param;
        o[3] = (u8)(q->param >> 8);
        o[4] = (u8)q->area;
        o[5] = q->flags;
        o[6] = (u8)q->maker;
        o[7] = (u8)((u16)q->maker >> 8);
        o[8] = q->slot;
        o[9] = q->opacity;
        Coop_SpPut32(o + 10, (u32)q->x);
        Coop_SpPut32(o + 14, (u32)q->y);
        Coop_SpPut32(o + 18, (u32)q->z);
        Coop_SpPut32(o + 22, (u32)q->vx);
        Coop_SpPut32(o + 26, (u32)q->vy);
        Coop_SpPut32(o + 30, (u32)q->vz);
        Coop_SpPut32(o + 34, (u32)(u16)q->rx | (u32)(u16)q->ry << 16);
        Coop_SpPut32(o + 38, (u32)(u16)q->rz | (u32)(u16)q->prevPly << 16);
        Coop_SpPut32(o + 42, (u32)q->timer);
        Coop_SpPut32(o + 46, (u32)q->wobble);
        Coop_SpPut32(o + 50, (u32)q->spin);
        Coop_SpPut32(o + 54, (u32)q->scaleBase);
        Coop_SpPut32(o + 58, (u32)q->scale);
        Coop_SpPut32(o + 62, (u32)q->texSpeed);
        o[66] = (u8)((u32)q->texFrame >> 12);
        o[67] = (u8)((u32)q->texFrame >> 20);
        len += COOP_SP_RREC;
        n++;
    }
    out[0] = 0xfe; /* death id -2 */
    out[1] = 0xff;
    out[2] = (u8)(first ? 1 : 0);
    out[3] = (u8)n;
    return len;
}
extern "C" int Coop_SpLeft(void) { return sSpCur < sSpN || sSpFCur < sSpFN || sSpBCur < sSpBN || sSpTCur < sSpTN || sSpWCur < sSpWN; }
/* both consoles: what neither may keep of its own (see above) */
static void Coop_SpPurge(int *nc, int *nb) {
    dActor_c *a;
    for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a)) {
        u32 *ids;
        dActor_c **hit;
        if (a->actorID == 0xf5 || a->actorID == 0xe2) { /* a ring maker: its list made again from the rings made below */
            if (a->mDeathTableID >= 0 && !a->shouldBeKilled) {
                u32 *l = a->actorID == 0xf5 ? ((daWater_Hakidasi_c *)a)->mSpawnedIDs : (u32 *)((daManta_c *)a)->mRingIDs;
                int i;
                for (i = 0; i < 20; i++)
                    l[i] = 0;
                if (a->actorID == 0xf5)
                    ((daWater_Hakidasi_c *)a)->mPassedRing = 0;
                else
                    ((daManta_c *)a)->mHitRing = 0;
            }
            continue;
        }
        if (Coop_SpRingMaker(a, &ids, &hit) != 0) { /* WATER_RING */
            ((daWater_Ring_c *)a)->mSpawner = 0; /* (its pass tells no maker meanwhile) */
            a->MarkForDestruction();
            *nb += 10000;
            continue;
        }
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
        } else if (a->actorID == 0x158) { /* FISH */
            daFish_c *f = (daFish_c *)a;
            if (f->mIsSpawner != 0) {
                if (a->mDeathTableID >= 0)
                    f->mNumFish = 0; /* (counted again from the fish made below) */
            } else if (Coop_SpSchool(a) != 0) {
                f->mSpawnerID = 0xffffffffu; /* (its end counts off no spawner: done above) */
                a->MarkForDestruction();
                *nb += 10000;
            }
        } else if (Coop_SpFlock(a) != 0) { /* SBIRD follower */
            ((daSBird_c *)a)->mOwnerID = 0xffffffffu; /* (gone with no leader to follow meanwhile) */
            a->MarkForDestruction();
            *nb += 10000;
        } else if (Coop_SpShot(a)) { /* a shot in flight */
            a->MarkForDestruction();
            *nb += 10000;
        } else if (a->actorID == 0x150 && Coop_SpFree(a)) { /* BUTTERFLY a level one made */
            a->MarkForDestruction();
            *nb += 10000;
        } else if ((a->actorID == 0xd6 || a->actorID == 0x5d) && Coop_SpFree(a)) {
            /* a lava fountain's bubble (BUBBLE), an ice block shot (SL_ICEBLOCK_SHOT):
               made by a level object on each console's own clock before the
               meeting; their makers come whole in the transfer, so do they from here */
            a->MarkForDestruction();
            *nb += 10000;
        }
    }
}
/* the level object of a death id and kind (a death id can be shared: the
   first of the list may be another kind's, the list's order each console's) */
static dActor_c *Coop_SpFindObj(s16 id, u16 aid) {
    dActor_c *a;
    for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a))
        if (a->mDeathTableID == id && a->actorID == aid && !a->shouldBeKilled)
            return a;
    return 0;
}
static int Coop_SpFishMake(const u8 *d) {
    Vector3 pos;
    Vector3_16 rot;
    daFish_c *f, *sp = (daFish_c *)Coop_SpFindObj((s16)(d[6] | d[7] << 8), 0x158);
    if (sp == 0 || sp->actorID != 0x158 || sp->mIsSpawner == 0)
        return 0;
    pos.x = (s32)Coop_SpGet32(d + 10);
    pos.y = (s32)Coop_SpGet32(d + 14);
    pos.z = (s32)Coop_SpGet32(d + 18);
    rot.x = rot.z = 0;
    rot.y = (s16)(d[8] | d[9] << 8);
    f = (daFish_c *)dActor_c::Spawn(0x158, (u32)(d[2] | d[3] << 8), pos, &rot, (s8)d[4], -1);
    if (f == 0)
        return 0;
    /* InitFromSpawner's, its draws taken from the record */
    f->mVertAccel = 0;
    f->mTerminalVelocity = -0x1e000;
    f->mIsSpawner = 0;
    f->mSpawnerID = sp->uniqueID;
    f->mPrevAngle.y = rot.y;
    f->mAngle.y = rot.y;
    f->mPrevPos = pos;
    f->mState = d[5];
    f->mHorzSpeed = (s32)Coop_SpGet32(d + 22);
    f->mSpeed.y = (s32)Coop_SpGet32(d + 26);
    f->mMaxSpeed = (s32)Coop_SpGet32(d + 30);
    f->mTriggerDist = (s32)Coop_SpGet32(d + 34);
    f->mTurnSpeed = (s16)(d[38] | d[39] << 8);
    f->mTargetAngle = (s16)(d[40] | d[41] << 8);
    f->mStateTimer = (s16)(d[42] | d[43] << 8);
    f->mWanderTimer = d[44];
    f->mAnmModel.currFrame = (fx32)((u32)d[45] << 12);
    sp->mNumFish++;
    return 1;
}
static int Coop_SpBirdMake(const u8 *d) {
    Vector3 pos;
    Vector3_16 rot;
    daSBird_c *b, *l = (daSBird_c *)Coop_SpFindObj((s16)(d[6] | d[7] << 8), 0x157);
    if (l == 0 || l->actorID != 0x157 || l->mIsLeader == 0)
        return 0;
    pos.x = (s32)Coop_SpGet32(d + 14);
    pos.y = (s32)Coop_SpGet32(d + 18);
    pos.z = (s32)Coop_SpGet32(d + 22);
    rot.x = (s16)(d[8] | d[9] << 8);
    rot.y = (s16)(d[10] | d[11] << 8);
    rot.z = 0;
    b = (daSBird_c *)dActor_c::Spawn(0x157, (u32)(d[2] | d[3] << 8), pos, &rot, (s8)d[4], -1);
    if (b == 0)
        return 0;
    /* InitResources made it a leader in state 0 and lifted it: a follower
       where and as the first one's was (AttachToLeader) */
    b->mIsLeader = 0;
    b->mOwnerID = l->uniqueID;
    b->mPos = pos;
    b->mPrevPos = pos;
    b->mPrevAngle.x = rot.x;
    b->mPrevAngle.y = rot.y;
    b->mAngle.y = rot.y;
    b->mAngle.z = (s16)(d[12] | d[13] << 8);
    b->mState = d[5];
    b->mFlySpeed = (s32)Coop_SpGet32(d + 26);
    b->mHorzSpeed = (s32)Coop_SpGet32(d + 30);
    b->mSpeed.y = (s32)Coop_SpGet32(d + 34);
    b->mAnmModel.currFrame = (fx32)((u32)d[38] << 12);
    if (b->mState == 3)
        b->mFlags &= ~0x10000; /* (as its take-off left it) */
    return 1;
}
static int Coop_SpFlyMake(const u8 *d) {
    Vector3 pos;
    Vector3_16 rot;
    daBtfly_c *b;
    pos.x = (s32)Coop_SpGet32(d + 16);
    pos.y = (s32)Coop_SpGet32(d + 20);
    pos.z = (s32)Coop_SpGet32(d + 24);
    rot.x = (s16)(d[8] | d[9] << 8);
    rot.y = (s16)(d[10] | d[11] << 8);
    rot.z = 0;
    b = (daBtfly_c *)dActor_c::Spawn(0x150, (u32)(d[2] | d[3] << 8), pos, &rot, (s8)d[4], -1);
    if (b == 0)
        return 0;
    /* InitResources's draws and state, then the first one's */
    b->mPrevAngle.x = rot.x;
    b->mPrevAngle.y = rot.y;
    b->mAngle.y = rot.y;
    b->mState = d[5];
    b->mKind = d[6];
    b->mUseAnimModel = d[7];
    b->mWanderAngle = (s16)(d[12] | d[13] << 8);
    b->mFlutterPhase = (u16)(d[14] | d[15] << 8);
    b->mHomePos.x = (s32)Coop_SpGet32(d + 28);
    b->mHomePos.y = (s32)Coop_SpGet32(d + 32);
    b->mHomePos.z = (s32)Coop_SpGet32(d + 36);
    b->mPrevPos.x = (s32)Coop_SpGet32(d + 40);
    b->mPrevPos.y = (s32)Coop_SpGet32(d + 44);
    b->mPrevPos.z = (s32)Coop_SpGet32(d + 48);
    b->mHorzSpeed = (s32)Coop_SpGet32(d + 52);
    b->mStateTimer = (s32)Coop_SpGet32(d + 56);
    b->mScale = (s32)Coop_SpGet32(d + 60);
    b->mAnmModel.currFrame = (fx32)Coop_SpGet32(d + 64);
    if (b->mState >= 6)
        b->mFlags &= ~0x10000; /* (as State5 left it) */
    if (b->mState == 7)
        b->SetRanges(0x32000, 0x32000, 0x1000000, 0x320000); /* (as State6 left it) */
    return 1;
}
static int Coop_SpRingMake(const u8 *d) {
    Vector3 pos;
    Vector3_16 rot;
    daWater_Ring_c *w;
    u32 param = (u32)(d[2] | d[3] << 8), a, b;
    dActor_c *m = Coop_SpFindObj((s16)(d[6] | d[7] << 8), (param & 0xff) == 2 ? 0xf5 : 0xe2);
    if (m == 0)
        return 0;
    pos.x = (s32)Coop_SpGet32(d + 10);
    pos.y = (s32)Coop_SpGet32(d + 14);
    pos.z = (s32)Coop_SpGet32(d + 18);
    a = Coop_SpGet32(d + 34);
    b = Coop_SpGet32(d + 38);
    rot.x = (s16)a;
    rot.y = (s16)(a >> 16);
    rot.z = (s16)b;
    w = (daWater_Ring_c *)dActor_c::Spawn(0xf4, param, pos, &rot, (s8)d[4], -1);
    if (w == 0)
        return 0;
    /* InitResources's and InitStateActive's, then the first one's */
    w->mSpawner = m;
    w->mPrevPos = pos;
    w->mPrevAngle = rot;
    w->mAngle = rot;
    w->mSpeed.x = (s32)Coop_SpGet32(d + 22);
    w->mSpeed.y = (s32)Coop_SpGet32(d + 26);
    w->mSpeed.z = (s32)Coop_SpGet32(d + 30);
    w->mPrevPlayerAngle = (s16)(b >> 16);
    w->mStateTimer = (u16)Coop_SpGet32(d + 42);
    w->mWobblePhase = (s32)Coop_SpGet32(d + 46);
    w->mSpinPhase = (s32)Coop_SpGet32(d + 50);
    w->mScaleBase = (s32)Coop_SpGet32(d + 54);
    w->mScale.x = w->mScale.y = w->mScale.z = (s32)Coop_SpGet32(d + 58);
    w->mTextureTransformer.speed = (fx32)Coop_SpGet32(d + 62);
    w->mTextureTransformer.currFrame = (fx32)((u32)d[66] << 12 | (u32)d[67] << 20);
    w->mOpacity = d[9];
    if (d[5] & 1)
        w->mState = &sPassedState; /* (its init done there: the timer and the maker's ring) */
    if (d[8] < 20) {
        u32 *l = m->actorID == 0xf5 ? ((daWater_Hakidasi_c *)m)->mSpawnedIDs : (u32 *)((daManta_c *)m)->mRingIDs;
        l[d[8]] = w->uniqueID;
    }
    if (d[5] & 2) {
        if (m->actorID == 0xf5)
            ((daWater_Hakidasi_c *)m)->mPassedRing = w;
        else
            ((daManta_c *)m)->mHitRing = w;
    }
    return 1;
}
static int Coop_SpRecLen(const u8 *d) {
    u16 id = (u16)(d[0] | d[1] << 8);
    return id == 0x158 ? COOP_SP_FREC : id == 0x157 ? COOP_SP_BREC : id == 0x150 ? COOP_SP_TREC : id == 0xf4 ? COOP_SP_RREC : COOP_SP_REC;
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
    for (rl = 4, i = 0; i < n; i++) {
        if (rl + 2 > len)
            return -1;
        rl += Coop_SpRecLen(d + rl);
    }
    if (rl > len)
        return -1;
    if (d[2] & 1) {
        Coop_SpPurge(&nc, &nb);
        /* the random states too: from the meeting to here each world drew
           for what was its own (its fish), and every draw after follows */
        gActorRng = 0x5eed1234;
        gMinigameRng = 0x0badcafe;
    }
    for (rl = 4, i = 0; i < n; i++) {
        u16 id = (u16)(d[rl] | d[rl + 1] << 8);
        ns += id == 0x158   ? Coop_SpFishMake(d + rl)
              : id == 0x157 ? Coop_SpBirdMake(d + rl)
              : id == 0x150 ? Coop_SpFlyMake(d + rl)
              : id == 0xf4  ? Coop_SpRingMake(d + rl)
                            : Coop_SpMake(d + rl);
        rl += Coop_SpRecLen(d + rl);
    }
    Coop_Log(145, nc, nb, ns * 1000 + sSpLost); /* coins purged, balls*100+bombs purged, spawned*1000+left out */
    if (ns != n)
        Coop_Log(149, n, ns, (int)(d[4] | d[5] << 8)); /* records, made, the first one's kind */
    return rl;
}
