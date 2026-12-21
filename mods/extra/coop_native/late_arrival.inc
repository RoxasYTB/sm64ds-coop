/* coop_native.cpp's part: a late arrival: the world of the console that was there first, its tables and blocks. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- Late arrival: the world of the console that was there first ----
   A session that starts when one console has been in the level for a while
   would run two different worlds (the enemies moved over there). At the
   session's first common frame (COOP_LS_MEET) both hold, and the newcomer's
   level objects (death-table ids) take the state of the other's: the
   newcomer sends a fingerprint of each of its objects (per 64-byte block of
   the object, from m_pos on), the other sends back the blocks that differ,
   and the newcomer writes them in. Only plain values travel: a word that
   points into the heap or VRAM (a model, a list link, another actor) on
   either console is left as it is here; a word holding another actor's
   unique_id (each console numbers its actors itself) travels as the
   newcomer's number for that actor.
   Each packet carries 296 bytes of it: the player state's particle area
   (96, unused in native sync) and the packet's bulk room (200: the child's
   tail, the parent's players[1], which only echoed the child's own state).
   While it runs, a frame sends two packets with a chunk each (the frame's
   and a second one, coop_pace.cpp; a hold one a vblank), with selective
   acknowledgements: a lost chunk is sent again, the others are kept. Its tables live in the heap for the
   hold only. A transfer that fails ends the session (each plays alone). */
dActor_c *Coop_FindObj(int id);
extern "C" u32 OS_GetInitArenaLo(int id);
extern "C" void *g_mb_segment_buffer; /* the link runtime (coop_rt.h) */
#include "coop_rt.h"
#include "nitro/wm/wm_internal_views.h"
#include "nitro/wm/wm_types.h"
#include "engine/heap/memory_api.h"
#define COOP_WX_OFS 0x5c
#define COOP_WX_BLK 64
#define COOP_WX_HDR 24
#define COOP_WX_EM 96 /* em[] + one[] */
#define COOP_WX_DATA (COOP_WX_EM - COOP_WX_HDR + COOP_BULK)
/* chunks in flight: 16 (the host sends two chunks a frame: 16 cover the round
   trip and the apply's delay); 4-player mode 32: its chunks are 152 bytes, and
   one object goes whole at one frame only if all its chunks are held at once
   (Dorrie, 70 blocks, about 20 of them there: by 16 cut in two, run a frame
   with half of it its own, COOP 20 every L13 4P arrival, log 209) */
#define COOP_WX_WMAX 32
static int sWxWin = 16;
#define COOP_WX_WIN sWxWin
#define COOP_WX_R (COOP_WX_WIN + 1)
#define COOP_WX_RR COOP_WX_WIN /* the other's chunks held until both apply them (>= WIN) */
#define COOP_WX_RAW (COOP_WX_DATA + 96) /* first one: a chunk as its own values (they pack longer) */
#define COOP_WX_MAXA 400
/* Both in a level under 150 frames have the same world only when they came
   within this many frames of each other: the level runs from its load, alone
   (a follower comes 2-5 frames after). Farther apart: a transfer. */
#define COOP_WX_SAME 15

#define COOP_WX_MAXB 6144 /* fingerprinted blocks */
#define COOP_WX_MAXU 640
#define COOP_WX_KILL 32   /* newcomer's level objects the first one has no more: sent to go (block 0xff) */
#define COOP_WX_MAKE 8    /* first one's level objects the newcomer never had: made there (block 0xfe) */
#define COOP_WX_RESEND 8 /* packets after which an unacknowledged chunk goes again (two a frame: 4 frames, past the round trip) */
#define COOP_WX_GONE 0x027ffffcu /* an actor only the first one has: a heap-looking word, kept as it is */
#define COOP_WX_MF (COOP_LS_MEET + 2) /* the frame both index their level objects */
#define COOP_WX_K 16     /* death ids fingerprinted per frame from there (the fingerprints' stream never waits for them).
                            48 cost 51-74 % of a frame on a DS (log 201: a meeting's and a repair's frames lost a vblank each) */
#define COOP_WX_NCMD 6
typedef struct CoopWx {
    u8 magic, epoch;
    u16 age;    /* frames this console had been in the level when the session began */
    u8 role, flags; /* flags: 1 my stream's total is known */
    u16 seq;    /* the chunk this packet carries (0xffff: none) */
    u16 total;  /* chunks in my stream (flags & 1) */
    u16 ack;    /* chunks of the other's stream held: all below this */
    u16 sack;   /* and bit i: chunk ack + 1 + i */
    u16 len;
    s16 cmdLast;               /* first one: the frame of cmd[NCMD - 1] (its inputs' last) */
    u8 cmd[COOP_WX_NCMD];      /* ...at each of these frames both apply its chunks below this (low 8 bits) */
    u8 data[COOP_WX_DATA];
} CoopWx;
typedef char CoopWxFits[sizeof(CoopWx) == COOP_WX_EM + COOP_BULK ? 1 : -1];
typedef char CoopWxEm[sizeof(((CoopPlayerState *)0)->em) + sizeof(((CoopPlayerState *)0)->one) == COOP_WX_EM ? 1 : -1];
typedef char CoopWxBulk[sizeof(CoopPlayerState) == COOP_BULK ? 1 : -1];
/* The transfer's tables (heap, for its time only), one block sized at the
   indexing to what this level has and this role uses (at most the MAX
   above): the arrays follow the struct in it. */
typedef struct CoopWxMem {
    dActor_c **idx; /* this console's level objects by death id (frame MF) */
    u32 *idxU;      /* ...their uniqueIDs (still that actor?), death ids, kinds */
    s16 *idxD;
    u16 *idxK;
    u16 *fOff;      /* ...their blocks' fingerprints: fp[fOff..] */
    u8 *fN;         /* ...how many (0: none taken) */
    u16 *fp;
    u32 *uid;       /* this console's actors' uniqueIDs, in order */
    u32 *mapS, *mapD; /* first one (role 4): its unique_id -> the newcomer's */
    u32 *dirty;     /* first one: bit g, fingerprinted block g (fOff[i] + b) goes */
    u8 *raw;        /* first one: chunk k as our values (applied here at the same frame), COOP_WX_RW */
    u8 *chunk;      /* chunk k as made (k % R): sent again as it was, COOP_WX_CH */
    u8 *rxc;        /* the other's chunks, taken in order, COOP_WX_RX */
    u16 clen[COOP_WX_WMAX + 1], rawl[COOP_WX_WMAX + 1];
    u16 rxl[COOP_WX_WMAX];
} CoopWxMem;
/* (the chunk buffers at the chunk's real size: 4-player mode 152 bytes, not 272) */
#define COOP_WX_CH(r) (sWxM->chunk + (u32)(r) * (u32)sWxRoom)
#define COOP_WX_RX(r) (sWxM->rxc + (u32)(r) * (u32)sWxRoom)
#define COOP_WX_RW(r) (sWxM->raw + (u32)(r) * (u32)sWxRawRoom)
static struct {
    u8 on, role, done, fail, txFin, rxFin, inDone, tab; /* tab: 1 indexed, 2 all fingerprinted */
    u16 age, peerAge;
    u16 txAck, txSack, genN, txTotal;
    u16 nApp;              /* chunks applied (both, at the frames the first one's records say) */
    u16 manDone;           /* first one: the newcomer's chunks taken */
    u16 cs[COOP_WX_WMAX + 1];     /* chunk k's first record: cs[k % R] */
    u16 sentAt[COOP_WX_WMAX + 1]; /* chunk k last went out at packet count sentAt (0xffff: not yet) */
    u8 cut[COOP_WX_WMAX + 1];     /* first one: chunk k ends inside an object (its next blocks in k + 1) */
    u16 okAck, okScan;     /* first one: acknowledged chunks up to an object's end; the next to look at */
    u16 rxNext, rxTotal;
    u32 rxHeld;            /* bit i: chunk rxNext + i of the other's stream held */
    u16 idle, t, sends, recvs, nApplied, nMap;
    u16 nChg, nIdx, nUid, nFp, fpCur;
    s32 pcmdLast;          /* newcomer: the last frame whose apply count it holds */
    u8 cmd[32], pcmd[32];  /* by frame & 31: first one's apply counts, the newcomer's copy */
    u32 bytes;
    u8 spOut;              /* first one: the spawned actors' section begun (coop_spawn.cpp) */
    u8 full;               /* a table was full: 1 objects, 2 actor numbers, 4 fingerprints */
    u16 nLost, nNew;       /* first one: blocks the full queue dropped, newcomer's objects it lacks */
    u16 chgPk;             /* first one: the queue's fullest (log 176) */
    u8 nKill;              /* first one: those it sends to go (gone here, out of the death table) */
    s16 killId[COOP_WX_KILL];
    u16 killKind[COOP_WX_KILL];
    u8 nMake;              /* first one: its level objects the newcomer lacks (idx), made there */
    u16 makeI[COOP_WX_MAKE];
    u32 seen[(COOP_WX_MAXA + 31) / 32]; /* first one: idx[i] in the newcomer's fingerprints */
    /* the 4-player mode: role 4 a member who has the world already (it
       applies the source's chunks with them, its actors' numbers its own) */
    u8 sAid, nAid, rcv, rHas;    /* the source's aid, the newcomer's; who takes our stream; whose acks came */
    u16 rAck[COOP_MAX_PLAYERS], rSack[COOP_MAX_PLAYERS]; /* each one's acks of our stream */
    u16 m_next, mTotal;           /* role 4: the newcomer's stream (its numbers), as rxNext / rxTotal */
    u32 m_held;
    u8 mFin, mapDone;            /* role 4: all of it, the map sorted by the newcomer's numbers */
} sWx;
static int sWxRoom = COOP_WX_DATA; /* a chunk's bytes (4-player mode: COOP_WX4_DATA) */
static int sWxRawRoom = COOP_WX_RAW; /* ...as our own values (they pack longer) */
static CoopWxMem *sWxM;
static u16 sWxCapA, sWxCapB, sWxCapC, sWxCapU, sWxCapM; /* its tables' lengths */
static u32 sWxSz;
static u8 sNoRoomLv = COOP_NO_LEVEL; /* the level whose transfer had no room: no meeting there till we leave */
/* 4-player mode: the transfer we wait for has lost its source (it ended,
   e.g. no room for its tables): no world will come, no 5 s hold for it */
static int Coop_WxSrcGone(void) {
    int k;
    if (!sFour || !sWx.on || sWx.done || (sWx.role != 2 && sWx.role != 4))
        return 0;
    for (k = 0; k < sNs.nm; k++)
        if (sNs.m[k].aid == sWx.sAid && (sNs.m[k].endF >= 0 || sNs.m[k].gone || sNs.m[k].lost))
            return 1;
    return 0;
}
static CoopWx sWxTx, sWxIn; /* ours, the other's (Coop_WxMerge's copy) */
#define COOP_WX_Q 8 /* the other's parts as they came (wireless interrupt): up to two a frame, merged once */
static CoopWx sWxQ[COOP_WX_Q];
static u8 sWxQA[COOP_WX_Q]; /* (4-player mode: whose) */
static volatile u8 sWxQw, sWxQr;
static u8 sWxForB;     /* Coop_WxBuildB: the busy radio is the frame's packet, this part goes after it */
static s32 sWxBk = -1; /* the chunk the second packet took, and its sentAt: put back if it did not go */
static u16 sWxBAt;
static u8 sWxBulk; /* sWxTx goes past the particle area: the bulk room carries it */
static u32 sWxHeapLo;
/* a pointer of this console's (heap, VRAM): word-aligned; two s16 halves
   (a pair of angles, 0x02yyxxxx) are mostly not and are plain values */
static inline int Coop_WxLocal(u32 v) {
    return (v & 3) == 0 && ((v >= sWxHeapLo && v < 0x02800000u) || (v >> 24) == 6);
}
static u32 Coop_WxSize(const dActor_c *a) {
    const u8 *p = (const u8 *)a;
    u32 s;
    if (*(const u16 *)(p - 16) != 21828) /* 'UD': a used expanded-heap block */
        return 0;
    s = *(const u32 *)(p - 12);
    return s > 5120 ? 5120 : s & ~3u;
}
extern "C" char _ZTV10dBgW_KcMbg[]; /* (mods/wbt_context.cpp Coop_IsBg: a dBgActor_c's vtable at +0x124) */
/* 0: never (the camera's view of it, per console; a coin's spin), 1: always
   (dActor_c's plain values), 2: unless it looks like a pointer on either
   console (a unique_id: the newcomer's number) */
static inline int Coop_WxKind(const dActor_c *a, u32 off) {
    if (off < COOP_WX_OFS || (off >= 116 && off < 128) || (off >= 196 && off < 200))
        return 0;
    if (a->actor_id_value >= PROFILE_COIN && a->actor_id_value <= PROFILE_BLUE_COIN && /* coins: their turn, its two model matrices */
        ((off >= 140 && off < 152) || (off >= 216 && off < 376) || (off >= 872 && off < 920)))
        return 0;
    if (off < 208 && !(off >= 200 && off < 204))
        return 1;
    if (off >= 296 && off < 316 && *(const u32 *)((const u8 *)a + 292) == (u32)_ZTV10dBgW_KcMbg)
        return 0; /* a dBgActor_c's mesh collider (+0x124) registration: owner, its unique_id,
                     clip, slot_idx (+0x138, its g_active_mesh_colliders entry): each console's own
                     table (a copied slot index cleared another object's entry or left an
                     enabled-looking collider out of the table: walked through, issue #6b) */
    if (a->actor_id_value == PROFILE_HANACHAN && ((off >= 972 && off < 1144) || (off >= 1784 && off < 1800)))
        return 1; /* the Wiggler's segments (positions, scales, s16 angles, spacings, timers): plain,
                     an angle pair can look like a heap pointer (0x02yyxxxx) and stay ours (L26) */
    if (a->actor_id_value == PROFILE_DOSSY && (off == 228 || (off >= 4480 && off < 4492) || (off >= 4500 && off < 4536) ||
                               (off >= 336 && off < 3920 && ((off - 336) & 0x1ff) >= 504)))
        return 1; /* Dorrie's s16 fields (head, ring angle, its platforms' rotations), home and ring (L13) */
#if COOP_FIX_FLPUZZLE
    if (a->actor_id_value == PROFILE_FL_PUZZLE && off >= 808 && off < 828)
        return 1; /* a Lethal Lava Land puzzle piece's script step, shake, and its step timer (u16), state
                     and kind in one word: kind 6's word 0x0601tttt looked like VRAM at every 4th tick,
                     stayed the newcomer's (its slides 5 frames off) or became 0 there (kind 0, L14) */
#endif
    return 2;
}
static int Coop_WxNBlk(u32 size) {
    return size > COOP_WX_OFS ? (int)((size - COOP_WX_OFS + COOP_WX_BLK - 1) / COOP_WX_BLK) : 0;
}
#define COOP_WX_UBM 8192 /* uid[]'s band as bits, when it is no wider (uid[] as it is: the same answers, no search) */
static u32 sWxUidBm[COOP_WX_UBM / 32];
static u8 sWxUidBmOn;
static void Coop_WxUidBmMake(void) {
    int i;
    sWxUidBmOn = 0;
    if (sWx.nUid == 0 || sWxM->uid[sWx.nUid - 1] - sWxM->uid[0] >= COOP_WX_UBM)
        return;
    MI_CpuClear8(sWxUidBm, sizeof(sWxUidBm));
    for (i = 0; i < sWx.nUid; i++) {
        u32 d = sWxM->uid[i] - sWxM->uid[0];
        sWxUidBm[d >> 5] |= 1u << (d & 31);
    }
    sWxUidBmOn = 1;
}
static int Coop_WxIsUid(u32 v) {
    int lo = 0, hi = sWx.nUid - 1;
    /* uid[] is sorted and uniqueIDs sit in a narrow band: small ints and
       positions fall outside it, without the search */
    if (sWxM == 0 || v == 0 || hi < 0 || v < sWxM->uid[0] || v > sWxM->uid[hi])
        return 0;
    if (sWxUidBmOn) {
        u32 d = v - sWxM->uid[0];
        return (sWxUidBm[d >> 5] >> (d & 31)) & 1;
    }
    while (lo <= hi) {
        int m = (lo + hi) >> 1;
        u32 x = sWxM->uid[m];
        if (x == v)
            return 1;
        if (x < v)
            lo = m + 1;
        else
            hi = m - 1;
    }
    return 0;
}
/* first one: its unique_id as the newcomer numbers that actor */
static u32 Coop_WxMapUid(u32 v) {
    int lo = 0, hi = sWx.nMap - 1;
    while (lo <= hi) {
        int m = (lo + hi) >> 1;
        u32 x = sWxM->mapS[m];
        if (x == v)
            return sWxM->mapD[m];
        if (x < v)
            lo = m + 1;
        else
            hi = m - 1;
    }
    return COOP_WX_GONE;
}
static u32 Coop_WxHashRange(const dActor_c *a, u32 size, u32 from, u32 to) {
    u32 h = (u32)a->actor_id_value * COOP_HASH_GOLDEN, off;
    for (off = from; off < to && off + 4 <= size; off += 4) {
        int k = Coop_WxKind(a, off);
        u32 v = *(const u32 *)((const u8 *)a + off);
        if (k == 0)
            continue;
        if (off == 176)
            v &= ~0x38u; /* m_flags' culling bits: from the camera before the session */
        if (k == 2 && (Coop_WxLocal(v) || Coop_WxIsUid(v)))
            continue; /* (a unique_id: numbered on each console, compared by the data) */
        h = h * 31u + v + off;
    }
    return h;
}
static u16 Coop_WxBlkHash(const dActor_c *a, u32 size, int b) {
    u32 o = COOP_WX_OFS + (u32)b * COOP_WX_BLK, h = Coop_WxHashRange(a, size, o, o + COOP_WX_BLK);
    return (u16)(h ^ h >> 16);
}
/* Its id in the transfer: a level object's death id; a spawned actor the
   level made alike on both consoles but each from its own random state
   (the courtyard's three Boos, their yaw drawn at the first frame): one
   past COOP_WX_SPID, its rank among those of its kind by number (made in
   the same order on both), from COOP_WX_SPID (below the level's: indexed
   and fingerprinted at the first frame, Coop_WxFpStep). -1: not sent. */
#define COOP_WX_SPID (-0x4000)
/* spawned actors the transfer copies, by kind and rank (unique_id order): Boos
   (TERESA 0xd1), a Pokey's body parts (SANBO_BODY 0xf1, its head SANBO a level
   object: the head alone copied, its parts ran apart again, L16 4P repairs
   every 150 frames), Dorrie's cap (DOSSY_CAP 0xa9), Wet-Dry World's water
   (WC_MIZU 0x65: its wave phase, from its own load, and g_water_height from it),
   the butterflies a level's butterfly makes at its first frame (BUTTERFLY 0x150:
   each console's flew its own way before the meeting, and one near a player
   turns into a 1-up, Tiny-Huge Island), the mushrooms a spawner or a
   butterfly makes (ONEUPKINOKO 0x114, SCALEUP_KINOKO 0x115), the rocks a
   rolling-rock spawner makes on its random clock (GORO_ROCK 0xdd: each
   console's rolled before the meeting; those the newcomer lacks are made
   there, Coop_WxManStep), the Spinies a Lakitu throws (TOGEZO 0x104, from
   JUGEM 0x109, Sunshine Isles, issue #15: the newcomer had none of the
   first one's, so its Lakitu's count_spinies() < 4 threw on another clock
   and the first one's Spinies drew from the shared random state alone
   (st_walk_init), COOP 20 every 150 frames, the throw period; made there
   as the rocks are; COOP_FIX_SPINY). The Lakitu's own state (its throw
   timer, state, throw animation's frame, bob) is in its body, copied with
   it; its target is the closest player each frame, it draws nothing. */
static int Coop_WxMakeKind(u32 k) { /* (its ranks made where they lack) */
    return k == 221 || (COOP_FIX_SPINY && k == 260);
}
static int Coop_WxSpKind(const dActor_c *a) {
    return (a->actor_id_value == PROFILE_TERESA || a->actor_id_value == PROFILE_SANBO_BODY || a->actor_id_value == PROFILE_DOSSY_CAP || a->actor_id_value == PROFILE_WC_MIZU ||
            a->actor_id_value == PROFILE_BUTTERFLY || a->actor_id_value == PROFILE_ONEUPKINOKO || a->actor_id_value == PROFILE_SCALEUP_KINOKO || a->actor_id_value == PROFILE_GORO_ROCK ||
            (COOP_FIX_SPINY && a->actor_id_value == PROFILE_TOGEZO)) && a->m_death_table_id < 0 && !a->should_be_killed && a->m_eating_player == 0 &&
           !(a->m_flags & (ACTOR_FLAG_IN_MOUTH | MFLAG_YOSHI_MOUTH_B));
}
/* A Pokey's body part goes by its head (a level object: its death id) and
   its place under it, not by number: the heads made their parts when a
   player first came near, each console in its own order (Shifting Sand
   Land 2P: parts copied onto another Pokey's, COOP 20 every repair).
   A part off any head (falling): after those, by number. */
#include "game/actors/enemy/pokey.h"
static u32 Coop_WxSanboKey(const dActor_c *a) {
    const daSanbo_c *s = (const daSanbo_c *)a;
    int k = 0;
    while (s != 0 && s->actor_id_value == PROFILE_SANBO_BODY && k < 16) {
        s = s->m_prev_segment;
        k++;
    }
    if (s != 0 && s->actor_id_value == PROFILE_SANBO && s->m_death_table_id >= 0 && k < 16)
        return (u32)s->m_death_table_id << 8 | (u32)k;
    return 0xff000000u | (a->unique_id & 0xffffffu);
}
#if COOP_FIX_SANBOKILL
/* A body part removed here leaves its Pokey's chain as unlink_segment does
   (retail's knock-offs: the part above points past it, the one below hangs
   from the one above), only where the links still name it (a part already
   knocked off kept its own two). Its own pointers stay: it may run a last
   frame before it goes. */
static void Coop_SanboCut(dActor_c *a) {
    daSanbo_c *s = (daSanbo_c *)a, *p, *n;
    if (a->actor_id_value != PROFILE_SANBO_BODY || a->should_be_killed)
        return;
    p = s->m_prev_segment;
    n = s->m_next_segment;
    if (p != 0 && p->m_next_segment == s)
        p->m_next_segment = n;
    if (n != 0 && n->m_prev_segment == s)
        n->m_prev_segment = p;
}
#endif
/* the part (or head) it hangs from, alive, else 0 */
static const dActor_c *Coop_WxSanboPrev(const dActor_c *a) {
    const daSanbo_c *p = ((const daSanbo_c *)a)->m_prev_segment;
    if (p == 0 || p->should_be_killed || (p->actor_id_value != PROFILE_SANBO && p->actor_id_value != PROFILE_SANBO_BODY))
        return 0;
    return p;
}
/* its make's param: the one above it by its transfer id (here its number) */
#define COOP_WX_STOK 0xf4000000u
static s16 Coop_WxDid(const dActor_c *a) {
    const dActor_c *x;
    int n = 0;
    if (a->m_death_table_id >= 0)
        return a->m_death_table_id;
    if (!Coop_WxSpKind(a))
        return -1;
    if (a->actor_id_value == PROFILE_SANBO_BODY) {
        u32 ka = Coop_WxSanboKey(a);
        for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
            if (x->actor_id_value == PROFILE_SANBO_BODY && x != a && Coop_WxSpKind(x) && Coop_WxSanboKey(x) < ka)
                n++;
        return (s16)(COOP_WX_SPID + n);
    }
    for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
        if (x->actor_id_value == a->actor_id_value && x->unique_id < a->unique_id && Coop_WxSpKind(x))
            n++;
    return (s16)(COOP_WX_SPID + n);
}
static int Coop_WxLevelObj(const dActor_c *a) {
    return a->actor_id_value != PROFILE_PLAYER && !a->should_be_killed && Coop_WxDid(a) != -1;
}
#include "engine/heap/heap_core.h"
extern "C" void Coop_AnimFlush(void); /* coop_anim.cpp */
/* No room in the root heap (Bob-omb Battlefield: ~21 KB at most, the host's
   tables ~19 KB + the margin): the tables go in a hole between the loaded
   overlays (Coop_GapAlloc, coop_anim.cpp). An overlay that comes over it: the
   transfer stops at once (Coop_WxGapCheck, each entry), nothing written there. */
extern "C" void *Coop_GapAlloc(u32 size, int align);
extern "C" mHeap::Heap_t *g_game_heap;
extern "C" mHeap::Heap_t *Coop_ExHeap(void); /* mods/extra/coop_anim.cpp: the ARM7 arena's heap */
extern "C" int Coop_GapFree(void *p);
extern "C" int Coop_GapOk(const void *p);
static u8 sWxGap; /* (sWxM a hole's, not the heap's) */
/* a block of ours back to the heap it came from */
static void Coop_WxGive(void *p) {
    mHeap::Heap_t *ex = Coop_ExHeap();
    if (p == 0)
        return;
    if (ex != 0 && (u32)p - (u32)ex->heapStart < ex->heap_size)
        ex->v_deallocate(p);
    else if (g_game_heap != 0 && (u32)p - (u32)g_game_heap->heapStart < g_game_heap->heap_size)
        g_game_heap->v_deallocate(p);
    else
        Memory::deallocate(p, Memory::root_heap_ptr);
}
#if COOP_FIX_WXSPLIT
static u8 *sWxM2; /* (the tables' second block: its index tables, sWxM the chunk buffers) */
/* z bytes in the first heap with room: the ARM7 arena's, the actors' (a
   margin left), the root (its margin); never Memory::allocate blind */
static void *Coop_WxTake(u32 z) {
    mHeap::Heap_t *ex = Coop_ExHeap();
    void *p;
    if (ex != 0 && ex->v_max_allocatable_size() >= z && (p = ex->v_allocate(z, 4)) != 0)
        return p;
    if (g_game_heap != 0 && g_game_heap->v_max_allocatable_size() >= z + 4096 &&
        (p = g_game_heap->v_allocate(z, 4)) != 0)
        return p;
    if (Memory::root_heap_ptr->v_max_allocatable_size() >= z + 8192)
        return Memory::allocate(z, 4, Memory::root_heap_ptr);
    return 0;
}
#endif
static void Coop_WxFree(void) {
    if (sWxM != 0 && sWxGap)
        Coop_GapFree(sWxM);
    else
        Coop_WxGive(sWxM);
#if COOP_FIX_WXSPLIT
    Coop_WxGive(sWxM2);
    sWxM2 = 0;
#endif
    sWxM = 0;
    sWxGap = 0;
}
static void Coop_WxEnd(int fail);
static void Coop_WxGapCheck(void) {
    if (!sWxGap || sWxM == 0 || Coop_GapOk(sWxM))
        return;
    Coop_Log(188, (int)((u32)sWxM & 0xffffff), (int)sWxSz, 0);
    sWxM = 0; /* (an overlay's now: untouched) */
    sWxGap = 0;
    if (sWx.on && !sWx.done)
        Coop_WxEnd(1);
}
/* at the hold: this console's level objects by death id, and its actors' numbers */
static int Coop_WxIndex(void) {
    dActor_c *x;
    mHeap::Heap_t *ex;
    int i;
    if (sWxM == 0) {
        /* Never Memory::allocate blind: a heap stops the game (OS_Terminate,
           both consoles frozen at the meeting) when it cannot, and the short
           form takes the current heap (in a level: the level's own, nearly
           full). The root heap, named; room asked first,
           the kept animation files let go if short (coop_anim.cpp); still short:
           no transfer (95), each alone as before. 155: KB free before, after, need */
        u32 nA = 0, nB = 0, nU = 0, src = sWx.role == 1, need, r0, r;
        for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x)) { /* (the loop below, counted) */
            u32 z;
            if (x->unique_id != 0)
                nU++;
            if (!Coop_WxLevelObj(x) || (z = Coop_WxSize(x)) == 0)
                continue;
            nA++;
            if ((z = (u32)Coop_WxNBlk(z)) <= 255)
                nB += z;
        }
        sWxCapU = (u16)(nU < COOP_WX_MAXU ? nU : COOP_WX_MAXU);
        sWxCapA = (u16)(nA < COOP_WX_MAXA ? nA : COOP_WX_MAXA);
        sWxCapB = sWx.role == 4 ? 0 : (u16)(nB < COOP_WX_MAXB ? nB : COOP_WX_MAXB);
        sWxCapM = sWx.role == 2 ? 0 : sWxCapA; /* (a map: the first one, role 4) */
        sWxCapC = !src ? 0 : (u16)((sWxCapB + 31) / 32); /* (words of the dirty bits: every block can go, none lost) */
        sWxRoom = sFour ? COOP_WX4_DATA : COOP_WX_DATA; sWxWin = sFour ? COOP_WX_WMAX : 16;
        sWxRawRoom = sWxRoom + (COOP_WX_RAW - COOP_WX_DATA);
        sWxSz = sizeof(CoopWxMem) + (u32)sWxRoom * (COOP_WX_R + COOP_WX_RR) + (src ? COOP_WX_R * (u32)sWxRawRoom : 0) +
                sWxCapA * (u32)(sizeof(dActor_c *) + 4 + 2 + 2 + 2 + 1) + sWxCapB * 2u + sWxCapU * 4u +
                sWxCapM * 8u + sWxCapC * 4u + 4;
        sWxSz = (sWxSz + 3) & ~3u;
        need = sWxSz + 8192;
        r0 = r = Memory::root_heap_ptr->v_max_allocatable_size();
        if ((ex = Coop_ExHeap()) != 0 && ex->v_max_allocatable_size() >= sWxSz &&
            (sWxM = (CoopWxMem *)ex->v_allocate(sWxSz, 4)) != 0) {
            /* (the ARM7 arena's heap first: the root stays the game's) */
            Coop_Log(187, (int)((u32)sWxM & 0xffffff), (int)sWxSz, -1);
        } else if (r < need && g_game_heap != 0 && g_game_heap->v_max_allocatable_size() >= sWxSz + 4096 &&
            (sWxM = (CoopWxMem *)g_game_heap->v_allocate(sWxSz, 4)) != 0) {
            /* (the actors' heap: ~54 KB free in Bob-omb Battlefield with every
               actor there; freed through the root, Coop_AnHeapFree finds its heap) */
            Coop_Log(187, (int)((u32)sWxM & 0xffffff), (int)sWxSz, (int)(r >> 10));
        } else if (r < need && (sWxM = (CoopWxMem *)Coop_GapAlloc(sWxSz, 4)) != 0) {
            sWxGap = 1;
            Coop_Log(187, (int)((u32)sWxM & 0xffffff), (int)sWxSz, (int)(r >> 10));
        }
        if (sWxM == 0 && r < need) {
            Coop_AnimFlush();
            r = Memory::root_heap_ptr->v_max_allocatable_size();
        }
#if COOP_FIX_WXSPLIT
        if (sWxM == 0 && r < need) { /* (whole nowhere: the buffers, then the tables, each where it fits) */
            u32 zA = sizeof(CoopWxMem) + (u32)sWxRoom * (COOP_WX_R + COOP_WX_RR) + (src ? COOP_WX_R * (u32)sWxRawRoom : 0);
            u8 *a, *b = 0;
            zA = (zA + 3) & ~3u;
            if ((a = (u8 *)Coop_WxTake(zA)) != 0 && (b = (u8 *)Coop_WxTake(sWxSz - zA + 4)) == 0)
                Coop_WxGive(a);
            if (b != 0) {
                sWxM = (CoopWxMem *)a;
                sWxM2 = b;
            }
            Coop_Log(275, (int)((u32)a & 0xffffff), (int)((u32)b & 0xffffff), (int)zA);
        }
#endif
        Coop_Log(155, (int)(r0 >> 10), (int)(r >> 10), (int)(need >> 10));
        Coop_Log(158, (int)nA, (int)nB, (int)nU);
        if (sWxM == 0 && r >= need)
            sWxM = (CoopWxMem *)Memory::allocate(sWxSz, 4, Memory::root_heap_ptr);
        if (sWxM != 0) { /* the arrays after the struct: 4-byte ones, 2-byte, then bytes */
            u8 *p = (u8 *)(sWxM + 1);
            sWxM->chunk = p, p += (u32)sWxRoom * COOP_WX_R;
            sWxM->rxc = p, p += (u32)sWxRoom * COOP_WX_RR;
            sWxM->raw = p;
            p += src ? COOP_WX_R * (u32)sWxRawRoom : 0;
#if COOP_FIX_WXSPLIT
            if (sWxM2 != 0)
                p = sWxM2;
#endif
            sWxM->idx = (dActor_c **)p, p += sWxCapA * sizeof(dActor_c *);
            sWxM->idxU = (u32 *)p, p += sWxCapA * 4u;
            sWxM->uid = (u32 *)p, p += sWxCapU * 4u;
            sWxM->mapS = (u32 *)p, p += sWxCapM * 4u;
            sWxM->mapD = (u32 *)p, p += sWxCapM * 4u;
            sWxM->dirty = (u32 *)p, p += sWxCapC * 4u;
            sWxM->idxD = (s16 *)p, p += sWxCapA * 2u;
            sWxM->idxK = (u16 *)p, p += sWxCapA * 2u;
            sWxM->fOff = (u16 *)p, p += sWxCapA * 2u;
            sWxM->fp = (u16 *)p, p += sWxCapB * 2u;
            sWxM->fN = p;
            if (sWxCapC != 0)
                MI_CpuClear8(sWxM->dirty, sWxCapC * 4u);
        }
    }
    if (sWxM == 0)
        return 0;
    sWx.nIdx = sWx.nUid = 0;
    for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x)) {
        u32 u = x->unique_id;
        if (sWx.nUid < sWxCapU && u != 0) {
            for (i = sWx.nUid; i > 0 && sWxM->uid[i - 1] > u; i--)
                sWxM->uid[i] = sWxM->uid[i - 1];
            sWxM->uid[i] = u;
            sWx.nUid++;
        } else if (u != 0) {
            sWx.full |= 2; /* (its number would travel as a plain value: log 146) */
        }
        if (!Coop_WxLevelObj(x) || Coop_WxSize(x) == 0)
            continue;
        if (sWx.nIdx >= sWxCapA) {
            sWx.full |= 1; /* left out of the transfer */
            continue;
        }
        {
            s16 d = Coop_WxDid(x);
            for (i = sWx.nIdx; i > 0 && sWxM->idxD[i - 1] > d; i--) {
                sWxM->idx[i] = sWxM->idx[i - 1];
                sWxM->idxD[i] = sWxM->idxD[i - 1];
            }
            sWxM->idx[i] = x;
            sWxM->idxD[i] = d;
        }
        sWx.nIdx++;
    }
    for (i = 0; i < sWx.nIdx; i++) {
        /* its kind, and its rank among those of its death id and kind
           (unique_id order) in bits 12-15: a death id is shared by what an
           object makes at its creation (an UPDOWN_LIFT's watcher and its two
           lifts, BoB: the first of them was paired with the first over
           there, the lifts never copied, apart for 270 frames) */
        int j, r = 0;
        for (j = i - 1; j >= 0 && sWxM->idxD[j] == sWxM->idxD[i]; j--)
            r += sWxM->idx[j]->actor_id_value == sWxM->idx[i]->actor_id_value && sWxM->idx[j]->unique_id < sWxM->idx[i]->unique_id;
        for (j = i + 1; j < sWx.nIdx && sWxM->idxD[j] == sWxM->idxD[i]; j++)
            r += sWxM->idx[j]->actor_id_value == sWxM->idx[i]->actor_id_value && sWxM->idx[j]->unique_id < sWxM->idx[i]->unique_id;
        sWxM->idxU[i] = sWxM->idx[i]->unique_id;
        sWxM->idxK[i] = (u16)(sWxM->idx[i]->actor_id_value | (r > 15 ? 15 : r) << 12);
        sWxM->fN[i] = 0;
    }
    Coop_WxUidBmMake();
    return 1;
}
/* the level object with this death id and kind: its place in idx[] (-1:
   none; a binary search, on the ids kept at the indexing: the actor may be
   gone since) */
static int Coop_WxFindI(s16 id, u16 kind) {
    int lo = 0, hi = sWx.nIdx - 1, m;
    while (lo <= hi) {
        m = (lo + hi) >> 1;
        if (sWxM->idxD[m] == id) {
            while (m > 0 && sWxM->idxD[m - 1] == id)
                m--; /* (a shared id: the one of this kind) */
            for (; m < sWx.nIdx && sWxM->idxD[m] == id; m++)
                if (sWxM->idxK[m] == kind)
                    return m;
            return -1;
        }
        if (sWxM->idxD[m] < id)
            lo = m + 1;
        else
            hi = m - 1;
    }
    return -1;
}
/* idx[i] is still the actor it was (the two play on while the world goes) */
static int Coop_WxAlive(int i) {
    dActor_c *a = sWxM->idx[i];
    return Coop_WxSize(a) != 0 && a->unique_id == sWxM->idxU[i] && !a->should_be_killed;
}
/* Coop_WxAlive and still in the actor list, for a write or a kill: a dead
   one's heap block, merged into the free one before it, keeps its 'UD' and
   its number (L13 4P: a fallen rock indexed at the repair's start, written
   on three consoles of four, the star rock on the fourth: COOP 20). One
   search per actor and chunk (sWxLvI: the last one found, per TakeData). */
static int sWxLvI = -1;
static int Coop_WxIdxLive(int i) {
    if (!Coop_WxAlive(i))
        return 0;
    if (i == sWxLvI)
        return 1;
    if (dActor_c::find_with_id(sWxM->idxU[i]) != sWxM->idx[i])
        return 0;
    sWxLvI = i;
    return 1;
}
#define COOP_WX_MK 8
static dActor_c *sWxMkA[COOP_WX_MK]; /* the ones made here this transfer (not indexed: their blocks follow) */
static u32 sWxMkU[COOP_WX_MK];
static s16 sWxMkId[COOP_WX_MK];
static u16 sWxMkK[COOP_WX_MK];
static u8 sWxMkN;
static dActor_c *sWxLtA; /* the late rock being packed (Coop_WxFillLate) (0: the next to find) */
static u32 sWxLtU, sWxLtLast; /* its unique_id; the last one packed */
static s16 sWxLtB;            /* its next block (-1: its make) */
static u8 sWxLtDone;
static void Coop_WxReset(void) {
    sNsMrgAll = 1;
    Coop_WxFree();
    MI_CpuClear8(&sWx, sizeof(sWx));
    sWxMkN = 0;
    sWxLtA = 0;
    sWxLtLast = 0;
    sWxLtDone = 0;
    sWx.on = 1;
    sWx.age = sLvAge;
    sWx.sentAt[0] = 65535;
    sWx.pcmdLast = COOP_LS_MEET - 1;
    sWxBulk = 0;
    {
        OSIntrMode e = OS_DisableInterrupts();
        sWxQr = sWxQw; /* nothing of an old session read as this one's */
        OS_RestoreInterrupts(e);
    }
    sWxBk = -1;
    if (sWxHeapLo == 0)
        sWxHeapLo = OS_GetInitArenaLo(0);
    sWxRoom = sFour ? COOP_WX4_DATA : COOP_WX_DATA; sWxWin = sFour ? COOP_WX_WMAX : 16;
    sWxRawRoom = sWxRoom + (COOP_WX_RAW - COOP_WX_DATA);
    if (sFour) { /* the host's plan says who has the world */
        static const u8 kRole[4] = {3, 1, 2, 4};
        const CoopPlan *pl = Coop_Plan4();
        int k;
        sWx.role = kRole[sNsRole & 3];
        sWx.sAid = sWx.nAid = 255;
        for (k = 0; k < COOP_MAX_PLAYERS; k++) {
            u8 v = pl->pl[k];
            if ((v >> 3) != sNsGen)
                continue;
            if ((v & 7) == 1)
                sWx.sAid = (u8)k;
            else if ((v & 7) == 2)
                sWx.nAid = (u8)k;
        }
        for (k = 0; k < sNs.nm; k++) /* (the source's stream and the newcomer's: every other member takes them) */
            sWx.rcv |= (u8)(1u << sNs.m[k].aid);
        Coop_Log(93, sWx.role, sWx.sAid, sWx.nAid * 100 + sWx.rcv);
        if (sWx.role == 3 || sWx.sAid == 255 || sWx.nAid == 255) {
            sWx.role = 3; /* the same fresh level: nothing to send */
            sWx.done = 1;
        }
    }
}
/* Both consoles, at the same frames: index the level objects at frame MF,
   then fingerprint them by death id, COOP_WX_K ids a frame (each object at
   the frame its id says, the same frame on both: two objects with the same
   fingerprint then are the same, and stay so). */
static void Coop_WxFpStep(s32 F) {
    s32 lo, hi;
#if COOP_PERF
    u32 t0 = OS_GetTickLo(), t1;
#endif
    if (!sWx.on || sWx.done || sWx.role == 3 || F < sWxMF || sWx.tab == 2)
        return;
    if (sWx.tab == 0) {
        int ok = Coop_WxIndex();
#if COOP_PERF
        t1 = OS_GetTickLo();
        sPfIx += (u16)(t1 - t0);
        t0 = t1;
#endif
        if (!ok) {
            sWx.done = sWx.fail = 2; /* no room for the tables: as before the transfer, each alone */
            Coop_Log(95, 0, (int)sWxSz, sWx.role * 10 + 2);
            return;
        }
        sWx.tab = 1;
        if (sWx.role == 4) { /* (it has the world: no fingerprints, the index for the chunks) */
            sWx.tab = 2;
            return;
        }
    }
    lo = (F - sWxMF) * COOP_WX_K;
    hi = lo + COOP_WX_K;
    for (; sWx.fpCur < sWx.nIdx && sWxM->idxD[sWx.fpCur] < hi; sWx.fpCur++) {
        int i = sWx.fpCur, b, n;
        dActor_c *a = sWxM->idx[i];
        u32 size;
        if (!Coop_WxAlive(i))
            continue; /* (an id whose frame went by before the tables, a role known late: taken
                         now, not left out; a fingerprint of another frame than the other's) */
        size = Coop_WxSize(a);
        n = Coop_WxNBlk(size);
        if (n > 255 || sWx.nFp + n > sWxCapB) {
            sWx.full |= 4; /* not compared: never sent */
            continue;
        }
        sWxM->fOff[i] = sWx.nFp;
        for (b = 0; b < n; b++)
            sWxM->fp[sWx.nFp + b] = Coop_WxBlkHash(a, size, b);
        sWx.nFp = (u16)(sWx.nFp + n);
        sWxM->fN[i] = (u8)n;
    }
    if (sWx.fpCur >= sWx.nIdx)
        sWx.tab = 2;
#if COOP_PERF
    sPfFp += (u16)(OS_GetTickLo() - t0);
#endif
}
/* the newcomer's stream: its objects' fingerprints, records c.. (those taken) */
/* a manifest record: death id (2), kind (2), blocks (1), uniqueID (4), then the
   blocks' fingerprints (2 each) or, COOP_OPT_WX_MANH, one hash of them (4) */
#define COOP_WX_MAN_HEAD 9
#define COOP_WX_MAN_FP   2
#define COOP_WX_MAN_HASH 4
#define COOP_FNV_BASIS 0x811c9dc5u
#define COOP_FNV_PRIME 0x01000193u
#if COOP_LOG
#define COOP_WX_MANH_ON (COOP_OPT_WX_MANH ^ (int)((gCoopPerfAB >> 25) & 1)) /* (lab cmd 5 bit 0x2000000 flips it, every console at once, out of a transfer) */
#else
#define COOP_WX_MANH_ON COOP_OPT_WX_MANH
#endif
/* an object's n block fingerprints as one hash (FNV-1a over their bytes):
   the manifest's record and the source's compare (COOP_OPT_WX_MANH) */
static u32 Coop_WxManHash(const u16 *fp, int n) {
    u32 h = COOP_FNV_BASIS;
    int b;
    for (b = 0; b < n; b++) {
        h = (h ^ (u32)(fp[b] & 0xff)) * COOP_FNV_PRIME;
        h = (h ^ (u32)(fp[b] >> 8)) * COOP_FNV_PRIME;
    }
    return h;
}
#define COOP_WX_MANREC_FP(n) (COOP_WX_MAN_HEAD + COOP_WX_MAN_FP * (n))
#define COOP_WX_MANREC(n) (COOP_WX_MANH_ON ? COOP_WX_MAN_HEAD + COOP_WX_MAN_HASH : COOP_WX_MANREC_FP(n))
static int Coop_WxFillMan(u16 c, u8 *out, u16 *end) {
    int len = 0;
    for (; c < sWx.fpCur; c++) {
        int n = sWxM->fN[c], b;
        u32 u = sWxM->idxU[c];
        if (n == 0)
            continue;
        if (COOP_WX_MANH_ON && COOP_WX_MANREC_FP(n) > sWxRoom) { /* (as one fingerprint a block: an object
                                      whose record would not fit a chunk alone is not compared, never sent) */
            sWx.full |= 4;
            continue;
        }
        if (len + COOP_WX_MANREC(n) > sWxRoom) {
            if (len == 0) { /* (one alone past a chunk: 4-player mode, a big actor, not compared) */
                sWx.full |= 4;
                continue;
            }
            break;
        }
        out[len++] = (u8)sWxM->idxD[c];
        out[len++] = (u8)(sWxM->idxD[c] >> 8);
        out[len++] = (u8)sWxM->idxK[c];
        out[len++] = (u8)(sWxM->idxK[c] >> 8);
        out[len++] = (u8)n;
        out[len++] = (u8)u;
        out[len++] = (u8)(u >> 8);
        out[len++] = (u8)(u >> 16);
        out[len++] = (u8)(u >> 24);
        if (COOP_WX_MANH_ON) {
            u32 h = Coop_WxManHash(&sWxM->fp[sWxM->fOff[c]], n);
            out[len++] = (u8)h;
            out[len++] = (u8)(h >> 8);
            out[len++] = (u8)(h >> 16);
            out[len++] = (u8)(h >> 24);
        } else {
            for (b = 0; b < n; b++) {
                u16 h = sWxM->fp[sWxM->fOff[c] + b];
                out[len++] = (u8)h;
                out[len++] = (u8)(h >> 8);
            }
        }
    }
    *end = c;
    return len;
}
/* first one: block b of idx[i] goes */
/* The stream, once all the newcomer's fingerprints are in (Coop_WxGen waits
   for that): items 0..nKill-1 the kill records, then nMake make records,
   then fingerprinted block g at item nKill + nMake + g if its dirty bit is set (in the indexes' order: fOff
   grows with i). Nothing can overflow (the old ring dropped blocks). */
static void Coop_WxPush(int i, int b) {
    u32 g;
    if (b == 255)
        return; /* (a kill: item i of killId[], counted by the caller) */
    g = (u32)sWxM->fOff[i] + (u32)b;
    if (g >= sWx.nFp || g >= (u32)sWxCapC * 32u) {
        sWx.nLost++;
        return;
    }
    if (!((sWxM->dirty[g >> 5] >> (g & 31)) & 1)) {
        sWxM->dirty[g >> 5] |= 1u << (g & 31);
        sWx.chgPk++; /* (blocks to send, log 176) */
    }
}
/* a record: death id, kind, block, which words, then each word in 1..4
   bytes (its sign-extended low bytes), 2 bits of length each */
/* An animation goes as its file: an animated model's BCA pointer (+0x60, a
   dExtAnm2Model_c's second one +0x64 too) is a heap address on each console,
   sent as COOP_WX_FTOK | its FAT id (Coop_FileId) and taken back as this
   console's copy of the file (Coop_FilePtr): else two consoles playing
   different animations of an object (Bowser's) stayed apart for good. */
#include "engine/animation/bone_anim_file.h"
#include "engine/file/shared_file_ref.h"
#include "nitro/os/os_cache_ops.h"
#include "engine/model/model_simple.h"
int Coop_Models(dActor_c *a, dExtSimpleModel_c **out); /* mods/wbt_context.cpp */
int Coop_FileId(const void *ptr);
void *Coop_FilePtr(int id);
/* The loaded files' table (CoopSync, 128) is full in a big level (Bowser's
   arena: 120 held): every file a load takes is noted here too, 384 of them
   (Coop_LoadFile sent to Coop_LoadFileX once, Coop_CapHookIn). */
#define COOP_FILES_N 384
static SharedFileRef *sFiles[COOP_FILES_N];
static u32 sLfTramp[4];
extern "C" void *Coop_LoadFile(SharedFileRef *f);
extern "C" void *Coop_LoadFileX(SharedFileRef *f) {
    void *p = ((void *(*)(SharedFileRef *))(void *)sLfTramp)(f);
    int i, j = -1;
    if (p == 0)
        return p; /* (any time, any overlay's: Bowser's handles sit where the lobby's (ov075) were, and a
                     level's load before Coop_IsActive; an entry is checked when read, Coop_WxFileOk) */
    for (i = 0; i < COOP_FILES_N; i++) {
        SharedFileRef *e = sFiles[i];
        if (e == f)
            return p;
        if (j < 0 && (e == 0 || e->num_refs == 0 || e->file_ptr == 0))
            j = i;
    }
    if (j >= 0)
        sFiles[j] = f;
    return p;
}
static void Coop_LoadFileHook(void) {
    volatile u32 *f = (volatile u32 *)(void *)&Coop_LoadFile;
    if (sLfTramp[0] != 0)
        return;
#if COOP_PERF
    if (f[0] != 0xe51ff004u)
        return; /* (the profile's hook first, ours chained after it: coop_prof.cpp) */
#endif
    sLfTramp[0] = f[0];
    sLfTramp[1] = f[1];
    sLfTramp[2] = 0xe51ff004u; /* (an ldr pc, [pc, #-4] pair moved runs the same) */
    sLfTramp[3] = (u32)f + 8;
    DC_FlushRange(sLfTramp, 16);
    IC_InvalidateRange(sLfTramp, 16);
    f[1] = (u32)(void *)&Coop_LoadFileX;
    f[0] = 0xe51ff004u;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}
/* an entry still a loaded file (its handle's overlay may be gone: its words anything) */
static int Coop_WxFileOk(const SharedFileRef *e) {
    const u8 *q;
    if (e == 0 || e->num_refs == 0 || (u32)e->file_ptr < sWxHeapLo || (u32)e->file_ptr >= HW_MAIN_MEM_END || ((u32)e->file_ptr & 3))
        return 0;
    q = (const u8 *)e->file_ptr;
    return *(const u16 *)(q - 16) == 21828; /* ('UD': a used expanded-heap block) */
}
static int Coop_WxFileId(const void *ptr) {
    int i = Coop_FileId(ptr);
    if (i != 0 || ptr == 0)
        return i;
    for (i = 0; i < COOP_FILES_N; i++) {
        SharedFileRef *e = sFiles[i];
        if (e != 0 && e->file_ptr == ptr && Coop_WxFileOk(e))
            return e->fileID;
    }
    return 0;
}
static void *Coop_WxFilePtr(int id) {
    void *p = Coop_FilePtr(id);
    int i;
    for (i = 0; p == 0 && i < COOP_FILES_N; i++) {
        SharedFileRef *e = sFiles[i];
        if (e != 0 && e->fileID == id && Coop_WxFileOk(e))
            p = e->file_ptr;
    }
    return p;
}
extern "C" char _ZTV17dExtSimpleModel_c[];
extern "C" char _ZTV15dExtAnm2Model_c[];
#define COOP_WX_FTOK 0xf7000000u
/* A pointer to a player (a Goomba's m_closest_player 0x438, any enemy's
   target): each console's daPly_c is its own heap block, so the pointer goes
   as COOP_WX_PTOK | the player's aid and comes back as this console's player
   of that aid. Kept as ours, the newcomer's Goomba chased another player
   than everyone else's till its next choose_target (L8 2P, COOP 20 after a
   rejoin). */
#define COOP_WX_PTOK 0xf6000000u
static int Coop_WxPlyAid(u32 v) {
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *q = g_players[sNs.scan[i]];
        if (q != 0 && (u32)q == v && Coop_SesPly(sNs.scan[i]) != 0)
            return i;
    }
    return -1;
}
/* its animated models (offsets) a block from o touches the playback of; two: bit k, a second file */
static dActor_c *sAmA; /* (Coop_WxTakeData: the last actor's models, found once for its blocks) */
static dExtSimpleModel_c *sAmMs[2];
static int sAmN;
static int Coop_WxAnimMods(dActor_c *a, u32 o, u32 *mo, u8 *two) {
    dExtSimpleModel_c *ms[2];
    int j, nm = 0, n = 0;
    if (o + COOP_WX_BLK > 212 + 84) {
        if (a != sAmA) {
            sAmN = Coop_Models(a, sAmMs);
            sAmA = a;
        }
        n = sAmN;
        ms[0] = sAmMs[0];
        ms[1] = sAmMs[1];
    }
    *two = 0;
    for (j = 0; j < n; j++)
        if (*(u32 *)ms[j] != (u32)_ZTV17dExtSimpleModel_c) {
            if (*(u32 *)ms[j] == (u32)_ZTV15dExtAnm2Model_c)
                *two |= (u8)(1u << nm);
            mo[nm++] = (u32)((u8 *)ms[j] - (u8 *)a);
        }
    return nm;
}
static int Coop_WxIsFile(const u32 *mo, int nm, u8 two, u32 off) {
    int k;
    for (k = 0; k < nm; k++)
        if (off == mo[k] + 96 || (((two >> k) & 1) && off == mo[k] + 100))
            return 1;
    return 0;
}
/* A late rock's records (Coop_WxFillLate) go by its rank when packed, past
   COOP_WX_SPID + COOP_WX_LATE: an index's id is a rank at the index's frame,
   and the rock that had it then may be gone (fallen) or another one. */
#define COOP_WX_LATE 32
static u8 sWxPkLate;
static int Coop_WxIsLate(s16 id, u16 aid) {
    return (aid & 0xfff) == 221 && id >= COOP_WX_SPID + COOP_WX_LATE && id < COOP_WX_SPID + 64;
}
static int Coop_WxPack(u8 *out, const dActor_c *a, u16 kind, int blk, u16 mask, const u32 *w, int n, int room) {
    u8 tag[4] = {0, 0, 0, 0}, body[64];
    int bl = 0, i, len = 0, need;
    for (i = 0; i < n; i++) {
        s32 v = (s32)w[i];
        int nb = v == (s8)v ? 1 : v == (s16)v ? 2 : v == ((s32)((u32)v << 8) >> 8) ? 3 : 4, j;
        tag[i >> 2] |= (u8)((nb - 1) << ((i & 3) * 2));
        for (j = 0; j < nb; j++)
            body[bl++] = (u8)((u32)v >> (j * 8));
    }
    need = 7 + ((n + 3) >> 2) + bl;
    if (need > room)
        return -1;
    {
        s16 d = Coop_WxDid(a);
        if (sWxPkLate && d >= COOP_WX_SPID && d < COOP_WX_SPID + COOP_WX_LATE)
            d += COOP_WX_LATE; /* (a late rock: its rank now, never an index's) */
        out[len++] = (u8)d;
        out[len++] = (u8)(d >> 8);
    }
    out[len++] = (u8)kind; /* (with its rank: idxK) */
    out[len++] = (u8)(kind >> 8);
    out[len++] = (u8)blk;
    out[len++] = (u8)mask;
    out[len++] = (u8)(mask >> 8);
    Coop_Cpy(tag, out + len, (u32)((n + 3) >> 2));
    len += (n + 3) >> 2;
    Coop_Cpy(body, out + len, (u32)bl);
    return len + bl;
}
/* the first one's stream: the blocks the newcomer's differ in, records c..;
   raw: the same records with our own values (our uniqueIDs) */
/* Rolling rocks made by their spawner while the transfer runs (after the
   first one's indexing): the newcomer's spawner, apart till the transfer,
   made none then. At the stream's end (before the spawned actors' section)
   each goes whole: a make (no-op where it is) and all its blocks, applied on
   every console at one frame (one found by its kind and rank where it is not
   indexed: Coop_WxObj). L13 4P: a rock rolling on three consoles of four,
   COOP 20 at the next fingerprint. */
static dActor_c *Coop_WxObj(s16 id, u16 kind) {
    dActor_c *x;
    int n = 0;
    for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
        if (x->actor_id_value == (kind & 0xfff) && !x->should_be_killed && Coop_WxDid(x) == id && n++ == (kind >> 12))
            return x;
    return 0;
}
static int Coop_WxLateRock(const dActor_c *a) {
    s16 id;
    int i;
    if (a->actor_id_value != PROFILE_GORO_ROCK || !Coop_WxSpKind(a))
        return 0;
    id = Coop_WxDid(a);
    i = Coop_WxFindI(id, 221);
    return !(i >= 0 && sWxM->idx[i] == a && Coop_WxAlive(i));
}
/* a block's words as FillData packs them: w the newcomer's, wr ours */
static int Coop_WxBlkWords(dActor_c *a, u32 size, u32 o, u32 *w, u32 *wr, u16 *maskOut) {
    u32 fmo[2], off;
    u8 ftwo;
    u16 mask = 0;
    int fnm = Coop_WxAnimMods(a, o, fmo, &ftwo), i, n = 0, pa;
    for (i = 0; i < 16; i++) {
        u32 v;
        int k;
        off = o + (u32)i * 4;
        if (off + 4 > size)
            break;
        k = Coop_WxKind(a, off);
        v = *(const u32 *)((const u8 *)a + off);
        if (fnm != 0 && v != 0 && Coop_WxIsFile(fmo, fnm, ftwo, off)) {
            int id = Coop_WxFileId((const void *)v);
            if (id != 0) {
                wr[n] = COOP_WX_FTOK | (u32)id;
                mask |= (u16)(1u << i);
                w[n++] = COOP_WX_FTOK | (u32)id;
            }
            continue;
        }
        if (k == 2 && Coop_WxLocal(v) && (pa = Coop_WxPlyAid(v)) >= 0) {
            wr[n] = COOP_WX_PTOK | (u32)pa; /* (both streams: each takes its own player back) */
            mask |= (u16)(1u << i);
            w[n++] = COOP_WX_PTOK | (u32)pa;
            continue;
        }
        if (k == 0 || v == 0 || (k == 2 && Coop_WxLocal(v)))
            continue;
        wr[n] = v;
        if (k == 2 && Coop_WxIsUid(v))
            v = Coop_WxMapUid(v);
        mask |= (u16)(1u << i);
        w[n++] = v;
    }
    *maskOut = mask;
    return n;
}
static int Coop_WxFillLate(u8 *out, u8 *raw, u16 *rawLen, u8 *cut) {
    int len = 0, rl = 0;
    *cut = 0;
    sAmA = 0;
    sWxPkLate = 1;
    while (!sWxLtDone) {
        dActor_c *a = sWxLtA;
        u32 size;
        int nb;
        if (a != 0 && (Coop_WxSize(a) == 0 || a->unique_id != sWxLtU || a->should_be_killed ||
                       (COOP_FIX_WXDEAD && dActor_c::find_with_id(sWxLtU) != a))) {
            sWxLtLast = sWxLtU; /* (gone meanwhile: its records so far are no-ops there) */
            sWxLtA = a = 0;
        }
        if (a == 0) { /* the next late rock, by unique_id */
            dActor_c *x, *best = 0;
            for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
                if (x->unique_id > sWxLtLast && (best == 0 || x->unique_id < best->unique_id) && Coop_WxLateRock(x))
                    best = x;
            if (best == 0) {
                sWxLtDone = 1;
                break;
            }
            sWxLtA = a = best;
            sWxLtU = best->unique_id;
            sWxLtB = -1;
        }
        size = Coop_WxSize(a);
        nb = Coop_WxNBlk(size);
        if (sWxLtB < 0) {
            u32 mw[6];
            int ml;
            mw[0] = a->create_param;
            mw[1] = (u32)a->m_pos.x;
            mw[2] = (u32)a->m_pos.y;
            mw[3] = (u32)a->m_pos.z;
            mw[4] = (u32)(u16)a->m_angle.x | (u32)(u16)a->m_angle.y << 16;
            mw[5] = (u32)(u16)a->m_angle.z | (u32)(u8)a->m_area_id << 16;
            ml = Coop_WxPack(out + len, a, 221, 254, 63, mw, 6, sWxRoom - len);
            if (ml < 0 || rl + ml > sWxRawRoom)
                break;
            Coop_Cpy(out + len, raw + rl, (u32)ml);
            len += ml;
            rl += ml;
            sWxLtB = 0;
            Coop_Log(230, (int)(sWxLtU & U16_MAX), Coop_WxDid(a), nb);
        }
        while (sWxLtB < nb) {
            u32 w[16], wr[16];
            u16 mask;
            int n = Coop_WxBlkWords(a, size, COOP_WX_OFS + (u32)sWxLtB * COOP_WX_BLK, w, wr, &mask), l1, l2 = -1;
            l1 = Coop_WxPack(out + len, a, 221, sWxLtB, mask, w, n, sWxRoom - len);
            if (l1 >= 0)
                l2 = Coop_WxPack(raw + rl, a, 221, sWxLtB, mask, wr, n, sWxRawRoom - rl);
            if (l1 < 0 || l2 < 0) {
                *cut = 1; /* (its next blocks in the next chunk: applied with them) */
                break;
            }
            len += l1;
            rl += l2;
            sWxLtB++;
        }
        if (sWxLtB < nb)
            break;
        sWxLtLast = sWxLtU;
        sWxLtA = 0;
    }
    sWxPkLate = 0;
    *rawLen = (u16)rl;
    return len;
}
static int Coop_WxFillData(u16 c, u8 *out, u8 *raw, u16 *rawLen, u16 *end, u8 *cut) {
    int len = 0, rl = 0, ci = 0, lastAi = -1, lastBlk = 0;
    sAmA = 0; /* (Coop_WxAnimMods: found again) */
#if COOP_FIX_WXDEAD
    sWxLvI = -1; /* (Coop_WxIdxLive: found again, this chunk) */
#endif
    int oC = -1, oLen = 0, oRl = 0, oAi = -1, oBlk = 0; /* where the object being packed began in this chunk */
    for (; c < sWx.nChg; c++) {
        int ai, blk;
        dActor_c *a;
        if (c < sWx.nKill) {
            ai = c;
            blk = 255;
        } else if (c < sWx.nKill + sWx.nMake) {
            /* make: what the newcomer needs to make it as ours is (kind, death
               id, then param, position, angles, area) */
            u32 mw[6];
            int ml;
            ai = sWx.makeI[c - sWx.nKill];
            if (!(COOP_FIX_WXDEAD ? Coop_WxIdxLive(ai) : Coop_WxAlive(ai)))
                continue;
            a = sWxM->idx[ai];
            mw[0] = a->create_param;
            if (a->actor_id_value == PROFILE_SANBO_BODY) {
                const dActor_c *pv = Coop_WxSanboPrev(a);
                s16 pid = pv != 0 ? Coop_WxDid(pv) : -1;
                if (pid == -1)
                    continue;
                mw[0] = COOP_WX_STOK | (u32)(pv->actor_id_value & U8_MAX) << 16 | (u16)pid;
            }
            mw[1] = (u32)a->m_pos.x;
            mw[2] = (u32)a->m_pos.y;
            mw[3] = (u32)a->m_pos.z;
            mw[4] = (u32)(u16)a->m_angle.x | (u32)(u16)a->m_angle.y << 16;
            mw[5] = (u32)(u16)a->m_angle.z | (u32)(u8)a->m_area_id << 16;
            ml = Coop_WxPack(out + len, a, sWxM->idxK[ai], 254, 63, mw, 6, sWxRoom - len);
#if COOP_DEBUG
            Coop_Log(224, sWxM->idxD[ai], sWxM->idxK[ai], ml);
#endif
            if (ml < 0 || rl + ml > sWxRawRoom)
                break;
            Coop_Cpy(out + len, raw + rl, (u32)ml);
            len += ml;
            rl += ml;
            lastAi = -1;
            continue;
        } else {
            u32 g = (u32)c - sWx.nKill - sWx.nMake;
            if ((g & 31) == 0 && g + 32 <= sWx.nFp && sWxM->dirty[g >> 5] == 0) {
                c = (u16)(c + 31); /* (32 clean blocks) */
                continue;
            }
            if (!((sWxM->dirty[g >> 5] >> (g & 31)) & 1))
                continue;
            while (ci < sWx.nIdx && (sWxM->fN[ci] == 0 || g >= (u32)sWxM->fOff[ci] + sWxM->fN[ci]))
                ci++;
            if (ci >= sWx.nIdx || g < sWxM->fOff[ci])
                continue;
            ai = ci;
            blk = (int)(g - sWxM->fOff[ci]);
        }
        u32 size, o = COOP_WX_OFS + (u32)blk * COOP_WX_BLK, off;
        u32 w[16], wr[16];
        u16 mask = 0;
        int n = 0, i, l1, l2 = 0, pa;
        if (blk == 255) { /* kill ai: the newcomer's object goes (a record of no words) */
            u8 r[7];
            r[0] = (u8)sWx.killId[ai];
            r[1] = (u8)(sWx.killId[ai] >> 8);
            r[2] = (u8)sWx.killKind[ai];
            r[3] = (u8)(sWx.killKind[ai] >> 8);
            r[4] = 255;
            r[5] = r[6] = 0;
            if (len + 7 > sWxRoom || rl + 7 > sWxRawRoom)
                break;
            Coop_Cpy(r, out + len, 7);
            Coop_Cpy(r, raw + rl, 7);
            len += 7;
            rl += 7;
            continue;
        }
        a = sWxM->idx[ai];
        if (!(COOP_FIX_WXDEAD ? Coop_WxIdxLive(ai) : Coop_WxAlive(ai)))
            continue; /* gone meanwhile (the gone rows take it there) */
        size = Coop_WxSize(a);
        {
            u32 fmo[2];
            u8 ftwo;
            int fnm = Coop_WxAnimMods(a, o, fmo, &ftwo);
        for (i = 0; i < 16; i++) {
            u32 v;
            int k;
            off = o + (u32)i * 4;
            if (off + 4 > size)
                break;
            k = Coop_WxKind(a, off);
            v = *(const u32 *)((const u8 *)a + off);
            if (fnm != 0 && v != 0 && Coop_WxIsFile(fmo, fnm, ftwo, off)) {
                int id = Coop_WxFileId((const void *)v);
                if (id != 0) { /* (both streams: the first one takes its own file back) */
                    wr[n] = COOP_WX_FTOK | (u32)id;
                    mask |= (u16)(1u << i);
                    w[n++] = COOP_WX_FTOK | (u32)id;
                }
                continue;
            }
            if (k == 2 && Coop_WxLocal(v) && (pa = Coop_WxPlyAid(v)) >= 0) {
                wr[n] = COOP_WX_PTOK | (u32)pa; /* (both streams: each takes its own player back) */
                mask |= (u16)(1u << i);
                w[n++] = COOP_WX_PTOK | (u32)pa;
                continue;
            }
            if (k == 0 || v == 0 || (k == 2 && Coop_WxLocal(v)))
                continue; /* (what the newcomer would not take) */
            wr[n] = v;
            if (k == 2 && Coop_WxIsUid(v))
                v = Coop_WxMapUid(v);
            mask |= (u16)(1u << i);
            w[n++] = v;
        }
        }
        if (ai != lastAi) { /* an object begins */
            oC = c;
            oLen = len;
            oRl = rl;
            oAi = lastAi;
            oBlk = lastBlk;
        }
        l1 = Coop_WxPack(out + len, a, sWxM->idxK[ai], blk, mask, w, n, sWxRoom - len);
        if (l1 >= 0)
            l2 = Coop_WxPack(raw + rl, a, sWxM->idxK[ai], blk, mask, wr, n, sWxRawRoom - rl);
        if (l1 < 0 || l2 < 0) {
            /* the chunk ends at an object's end: the next chunk takes this one
               whole (one that fills more than a chunk alone goes on over the
               next ones, its frame held for its last: Coop_NsCapture) */
            if (ai == lastAi && oC >= 0 && oLen > 0) {
                c = (u16)oC;
                len = oLen;
                rl = oRl;
                lastAi = oAi;
                lastBlk = oBlk;
            }
            break;
        }
        len += l1;
        rl += l2;
        lastAi = ai;
        lastBlk = blk;
    }
    *rawLen = (u16)rl;
    *end = c;
    *cut = (u8)(lastAi >= 0 && lastBlk + 1 < sWxM->fN[lastAi]); /* (an object's blocks all go: Coop_WxTakeMan) */
    return len;
}
/* a level object of ours with this death id and kind (any, indexed or not) */
static int Coop_WxHasObj(s16 id, u16 kind) {
    dActor_c *x;
    int n = 0;
    for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
        if (x->actor_id_value == (kind & 0xfff) && !x->should_be_killed && Coop_WxDid(x) == id && n++ == (kind >> 12))
            return 1; /* (kind's rank r: an r + 1th of them) */
    return 0;
}
/* the first one reads the newcomer's fingerprints (once its own are all taken) */
static void Coop_WxTakeMan(const u8 *d, int len) {
    while (len >= COOP_WX_MAN_HEAD) {
        s16 id = (s16)(d[0] | d[1] << 8);
        u16 aid = (u16)(d[2] | d[3] << 8);
        u32 u = (u32)d[5] | (u32)d[6] << 8 | (u32)d[7] << 16 | (u32)d[8] << 24;
        int n = d[4], b, i, diff = 0;
        if (COOP_WX_MANREC(n) > len)
            break;
        i = Coop_WxFindI(id, aid);
        if (i >= 0 && sWx.nMap < sWxCapM) {
            sWxM->mapS[sWx.nMap] = sWxM->idxU[i]; /* (sorted once all are here) */
            sWxM->mapD[sWx.nMap++] = u;
        }
        if (i >= 0) {
            sWx.seen[i >> 5] |= 1u << (i & 31);
        } else {
            /* the newcomer has it, we have no more (gone with no death table
               bit: a block broken, a cap taken): it goes there too */
            if (sWx.nKill < COOP_WX_KILL && !Coop_WxHasObj(id, aid)) {
                sWx.killId[sWx.nKill] = id;
                sWx.killKind[sWx.nKill] = aid;
                Coop_WxPush(sWx.nKill++, 255);
            }
            if (sWx.nNew++ < 6)
                Coop_Log(147, 1, id, aid);
        }
        if (i >= 0 && sWxM->fN[i] != 0 && Coop_WxAlive(i)) {
            int mine = sWxM->fN[i];
            /* any object goes whole: what it is at one frame, all of it. The
               blocks were compared at the frame of its id, the values go at a
               later one: a block alike then may differ by then (a platform's
               timer-driven heading, the two a few frames apart: Shifting Sand
               Land's blocks and Grindels), far from the camera (0x10) too */
            if (COOP_WX_MANH_ON) {
                const u8 *hp = d + COOP_WX_MAN_HEAD;
                diff = n != mine ||
                       Coop_WxManHash(&sWxM->fp[sWxM->fOff[i]], mine) != ((u32)hp[0] | (u32)hp[1] << 8 | (u32)hp[2] << 16 | (u32)hp[3] << 24);
            } else {
                for (b = 0; b < mine; b++)
                    if (n != mine || sWxM->fp[sWxM->fOff[i] + b] != (u16)(d[COOP_WX_MAN_HEAD + COOP_WX_MAN_FP * b] | d[COOP_WX_MAN_HEAD + 1 + COOP_WX_MAN_FP * b] << 8))
                        diff++;
            }
            for (b = 0; diff && b < mine; b++)
                Coop_WxPush(i, b);
#if COOP_DEBUG
            if (id == sLabTrDid)
                Coop_Log(207, sNs.F, diff, mine * 100 + n); /* (traced) its fingerprints compared: blocks apart, ours*100+its */
#endif
        }
#if COOP_DEBUG
        else if (id == sLabTrDid)
            Coop_Log(207, sNs.F, -1, i);
#endif
        d += COOP_WX_MANREC(n);
        len -= COOP_WX_MANREC(n);
    }
}
/* write a chunk's blocks in (the newcomer: the first one's; the first one:
   its own as they were, the same frame) */
extern "C" int Coop_SpTake(const u8 *d, int len);
/* An animated model's playback (dExtFrameCtrl_c at +0x50: frame count +0x54,
   frame +0x58) goes with its animation file (+0x60, a heap pointer: each
   console's own, never sent). The other's count and frame over our file
   played frames past its end (a Koopa's polygons all over): the count only
   when ours is the same animation's, the frame only within ours. */
struct dExtSimpleModel_c;
static int Coop_WxAnimKeep(const u32 *mo, int nm, u32 off, u32 src, const u8 *a) {
    int k;
    for (k = 0; k < nm; k++) {
        u32 m = mo[k];
        if (off == m + 84) {
            u32 cur = *(const u32 *)(a + off);
            return (src & ANIM_FRAME_COUNT_MASK) != (cur & ANIM_FRAME_COUNT_MASK);
        }
        if (off == m + 88) {
            u32 n = *(const u32 *)(a + m + 84) & ANIM_FRAME_COUNT_MASK;
            return (s32)src < 0 || (src >> 12) >= n;
        }
    }
    return 0;
}
/* A level object fit to be made on another console from its kind, param,
   position and angles: not a player, nor one each console has its own way */
static int Coop_WxMakeOk(const dActor_c *a) {
    return a->actor_id_value != PROFILE_PLAYER && a->actor_id_value != PROFILE_C_JUGEM && a->actor_id_value < 512;
}
/* The world's source's player here (its copy) */
static daPly_c *Coop_WxSrcPly(void) {
    int k;
    for (k = 0; k < sNs.nm; k++)
        if (!sFour || sNs.m[k].aid == sWx.sAid)
            return g_players[sNs.m[k].slot];
    return 0;
}
/* Make one of the first one's level objects here, with its death id. Its
   init runs now (run_create), seeing the players as the source's load saw
   them: its player alone, its character the save's (a character's Bob-omb
   Buddy is made only when the closest player is another, closest_player over
   g_players[0..g_num_players)); everything put back right after. */
static dActor_c *Coop_WxMkFind(s16 id, u16 kind) {
    int i;
    for (i = 0; i < sWxMkN; i++)
        if (sWxMkId[i] == id && sWxMkK[i] == kind && Coop_WxSize(sWxMkA[i]) != 0 &&
            sWxMkA[i]->unique_id == sWxMkU[i] && !sWxMkA[i]->should_be_killed)
            return sWxMkA[i];
    return 0;
}
static void Coop_WxMake(s16 id, u16 kind, const u32 *v) {
    FxVec3 pos;
    Vector316 rot;
    dActor_c *a;
    daPly_c *src = Coop_WxSrcPly(), *p0 = g_players[0];
    u8 np = g_num_players, ch = g_save_block.file.m_character;
    pos.x = (s32)v[1];
    pos.y = (s32)v[2];
    pos.z = (s32)v[3];
    rot.x = (s16)v[4];
    rot.y = (s16)(v[4] >> 16);
    rot.z = (s16)v[5];
    if (src != 0) {
        g_players[0] = src;
        g_num_players = 1;
        g_save_block.file.m_character = src->m_character;
    }
    a = dActor_c::spawn(kind & 0xfff, v[0], pos, &rot, (s8)(u8)(v[5] >> 16), id >= 0 ? id : -1); /* (a rank: none) */
    g_players[0] = p0;
    g_num_players = np;
    g_save_block.file.m_character = ch;
    if (a != 0 && !a->should_be_killed) {
        a->m_prev_pos = a->m_pos = pos; /* (an init that put it on the ground: the source's is where it is now) */
        a->m_angle = a->m_prev_angle = rot;
        if (sWxMkN < COOP_WX_MK) {
            sWxMkA[sWxMkN] = a;
            sWxMkU[sWxMkN] = a->unique_id;
            sWxMkId[sWxMkN] = id;
            sWxMkK[sWxMkN++] = kind;
        }
    }
    Coop_Log(204, id, kind, a == 0 ? -1 : a->should_be_killed ? 0 : 1); /* made: death id, kind, 1 alive (0 its init said no) */
}
/* the actor a block record goes to: the indexed one, else one made here
   this transfer, else a rolling rock by its kind and rank (Coop_WxFillLate) */
static dActor_c *Coop_WxTarget(int ai, s16 id, u16 aid) {
    dActor_c *m;
    if (Coop_WxIsLate(id, aid)) { /* made here this transfer, else the one of that rank now */
        if (sWxMkN != 0 && (m = Coop_WxMkFind(id, aid)) != 0)
            return m;
        return Coop_WxObj((s16)(id - COOP_WX_LATE), aid);
    }
    if (ai >= 0 && Coop_WxIdxLive(ai))
        return sWxM->idx[ai];
    if (sWxMkN != 0 && (m = Coop_WxMkFind(id, aid)) != 0)
        return m;
    if ((Coop_WxMakeKind(aid & 0xfff) || (aid & 0xfff) == 241) && id >= COOP_WX_SPID && id < COOP_WX_SPID + 64)
        return Coop_WxObj(id, aid);
    return 0;
}
static void Coop_WxTakeData(const u8 *d, int len) {
    sAmA = 0; /* (its models looked for again: a chunk's actors may be new ones) */
    sWxLvI = -1;
    while (len >= 4) {
        s16 id = (s16)(d[0] | d[1] << 8);
        u16 aid = (u16)(d[2] | d[3] << 8);
        int blk, i, n = 0, ai;
        dActor_c *a0;
        u16 mask;
        u32 vals[16];
        int rl, bl = 0, t = 0;
        if (id == -2) { /* the spawned actors' section (coop_spawn.cpp), after every block */
#if COOP_PERF
            u32 pk0 = OS_GetTickLo();
            rl = Coop_SpTake(d, len);
            sPfK[0] += OS_GetTickLo() - pk0;
#else
            rl = Coop_SpTake(d, len);
#endif
            if (rl < 0)
                break;
            sWx.bytes += rl;
            d += rl;
            len -= rl;
            continue;
        }
        if (len < 7)
            break;
        blk = d[4];
        mask = (u16)(d[5] | d[6] << 8);
        for (i = 0; i < 16; i++)
            n += (mask >> i) & 1;
        if (7 + ((n + 3) >> 2) > len)
            break;
        for (i = 0; i < n; i++)
            bl += ((d[7 + (i >> 2)] >> ((i & 3) * 2)) & 3) + 1;
        rl = 7 + ((n + 3) >> 2) + bl;
        if (rl > len)
            break;
        {   /* the packed words back to 32 bits (sign-extended) */
            const u8 *b = d + 7 + ((n + 3) >> 2);
            for (i = 0; i < n; i++) {
                int nb = ((d[7 + (i >> 2)] >> ((i & 3) * 2)) & 3) + 1, j;
                u32 v = 0;
                for (j = 0; j < nb; j++)
                    v |= (u32)b[j] << (j * 8);
                if (nb < 4)
                    v = (u32)((s32)(v << (32 - nb * 8)) >> (32 - nb * 8));
                vals[i] = v;
                b += nb;
            }
        }
        ai = Coop_WxFindI(id, aid);
        if (blk == 254) { /* the first one's that we lack: made here (no-op where it is) */
#if COOP_DEBUG
            Coop_Log(225, id, aid, n * 10 + Coop_WxHasObj(id, aid));
#endif
            dActor_c *pv = 0;
            if (n == 6 && (aid & 0xfff) == 241 && (vals[0] & 0xff000000u) == COOP_WX_STOK && id >= COOP_WX_SPID &&
                id < COOP_WX_SPID + 64 && !Coop_WxHasObj(id, aid)) {
                s16 pid = (s16)(vals[0] & U16_MAX);
                u16 pk = (u16)(vals[0] >> 16 & U8_MAX);
                pv = Coop_WxTarget(Coop_WxFindI(pid, pk), pid, pk);
                if (pv != 0 && !pv->should_be_killed && (pv->actor_id_value == PROFILE_SANBO || pv->actor_id_value == PROFILE_SANBO_BODY)) {
                    vals[0] = pv->unique_id; /* (its init finds the one above by number) */
                    Coop_WxMake(id, aid, vals);
                    if (sWxMkN != 0 && sWxMkA[sWxMkN - 1]->actor_id_value == PROFILE_SANBO_BODY && sWxMkId[sWxMkN - 1] == id &&
                        ((daSanbo_c *)pv)->m_next_segment == 0)
                        ((daSanbo_c *)pv)->m_next_segment = (daSanbo_c *)sWxMkA[sWxMkN - 1];
                }
            } else if (n == 6 && (id >= 0 || (Coop_WxMakeKind(aid & 0xfff) && id >= COOP_WX_SPID && id < COOP_WX_SPID + 64)) &&
                !Coop_WxHasObj(Coop_WxIsLate(id, aid) ? (s16)(id - COOP_WX_LATE) : id, aid)) {
#if COOP_PERF
                u32 pk0 = OS_GetTickLo();
                Coop_WxMake(id, aid, vals);
                sPfK[1] += OS_GetTickLo() - pk0;
#else
                Coop_WxMake(id, aid, vals);
#endif
            }
        } else if (blk == 255) { /* the first one has it no more: it goes (no-op there) */
            if (ai >= 0 && Coop_WxIdxLive(ai)) {
                Coop_Log(159, id, aid, sWx.role);
                Coop_SyncKill(sWxM->idx[ai]);
            }
        } else if ((a0 = Coop_WxTarget(ai, id, aid)) != 0) {
            dActor_c *a = a0;
#if COOP_DEBUG
            int nW251 = 0;
#endif
#if COOP_PERF
            u32 pk0 = OS_GetTickLo();
            sPfK[3]++;
#endif
#if COOP_DEBUG
            if (id == sLabTrDid)
                Coop_Log(208, sNs.F, blk, mask); /* (traced) a block of it written */
#endif
            u32 size = Coop_WxSize(a), o = COOP_WX_OFS + (u32)blk * COOP_WX_BLK, mo[2], sv[16];
            void *nf[2] = {0, 0};
            u8 two;
            int nm = Coop_WxAnimMods(a, o, mo, &two), k2;
            for (i = 0; i < 16; i++)
                sv[i] = (mask & (1u << i)) ? vals[t++] : 0;
            for (k2 = 0; k2 < nm; k2++) { /* a model's animation file in this block: ours of it */
                u32 fo = mo[k2] + 96;
                if (fo >= o && fo < o + COOP_WX_BLK && (sv[(fo - o) >> 2] & 0xff000000u) == COOP_WX_FTOK) {
                    void *f = Coop_WxFilePtr((int)(sv[(fo - o) >> 2] & U16_MAX));
                    if (f != 0 && f != *(void **)((u8 *)a + fo))
                        nf[k2] = f; /* (another animation: its count and frame as the first one's) */
                }
            }
#if COOP_PERF
            u32 pk1 = OS_GetTickLo();
            sPfB[0] += pk1 - pk0;
#endif
            for (i = 0; i < 16; i++) {
                u32 off = o + (u32)i * 4, src = sv[i], *dst;
                int k = Coop_WxKind(a, off), keep = 0;
                if (off + 4 > size || k == 0)
                    continue;
                dst = (u32 *)((u8 *)a + off);
                if (nm != 0 && Coop_WxIsFile(mo, nm, two, off)) {
                    if ((src & 0xff000000u) == COOP_WX_FTOK) {
                        void *f = Coop_WxFilePtr((int)(src & U16_MAX));
                        if (f != 0)
                            *dst = (u32)f;
                    }
                    continue; /* (no file id: ours stays) */
                }
                if (k == 2 && (src & 0xfffffffcu) == COOP_WX_PTOK) { /* a player: ours of its aid */
                    daPly_c *q = g_players[sNs.scan[src & 3]];
                    if (q != 0 && Coop_SesPly(sNs.scan[src & 3]) != 0)
                        *dst = (u32)q;
                    continue;
                }
                if (k == 2 && sWx.role == 4)
                    src = Coop_WxUnmap(src); /* (the newcomer's numbers: ours) */
                if (src == *dst)
                    continue; /* (written or not, the same: the tests below only choose that) */
                if (k == 2 && (Coop_WxLocal(src) || Coop_WxLocal(*dst)))
                    continue;
#if COOP_PERF
                sPfB[3] += k == 2 && *dst != 0;
#endif
                if (k == 2 && *dst != 0 && Coop_WxIsUid(src) && !Coop_WxIsUid(*dst))
                    continue; /* one of our actors' numbers, over a plain value here: not a reference */
                for (k2 = 0; k2 < nm; k2++)
                    if (nf[k2] != 0 && (off == mo[k2] + 84 || off == mo[k2] + 88))
                        keep = -1; /* (the new animation's: taken) */
                if (keep == 0 && nm != 0 && Coop_WxAnimKeep(mo, nm, off, src, (const u8 *)a))
                    continue; /* (another animation's count or frame) */
#if COOP_DEBUG
                if (id == sLabTrDid && (off == 96 || off == 888 || off == 108))
                    Coop_Log(215, (int)off | sNs.F << 12, (int)*dst, (int)src);
                if (id == sLabTrDid)
                    sTrDump = 3; /* (probe: its words after this apply and the next frames, Coop_TrY) */
#endif
                *dst = src;
#if COOP_DEBUG
                nW251++;
#endif
#if COOP_PERF
                sPfB[2]++;
#endif
            }
#if COOP_PERF
            sPfB[1] += OS_GetTickLo() - pk1;
#endif
            for (k2 = 0; k2 < nm; k2++) { /* a new file whose count was in the block before: its own */
                u32 *cnt = (u32 *)((u8 *)a + mo[k2] + 84), *fr = cnt + 1;
                u32 nfr;
                if (nf[k2] == 0 || mo[k2] + 84 >= o)
                    continue;
                nfr = ((const BCAFile *)nf[k2])->num_frames;
                *cnt = (*cnt & ANIM_FLAG_MASK) | nfr;
                if ((u32)*fr >> 12 >= nfr)
                    *fr = 0;
            }
#if COOP_DEBUG
            if ((aid & 0xfff) == 221 && id < 0) /* (debug) a rolling rock's block: frame*10+role, its number, block*1000+words written, branch */
                Coop_Log(251, sNs.F * 10 + sWx.role, (int)(a->unique_id & U16_MAX), blk * 1000 + nW251);
#endif
            sWx.bytes += rl;
            sWx.nApplied++;
#if COOP_PERF
            sPfK[2] += OS_GetTickLo() - pk0;
#endif
        }
#if COOP_DEBUG
        else if (blk != 255 && blk != 254 && (aid & 0xfff) == 221 && id < 0)
            Coop_Log(252, sNs.F * 10 + sWx.role, id, blk); /* (debug) a rock's block with no target here */
#endif
        d += rl;
        len -= rl;
    }
}
static u8 *Coop_WxOut(void) {
    CoopPlayerState *st = Coop_GetLocalState();
    return st != 0 ? (u8 *)(void *)st->em : 0; /* em[], one[]: 96 bytes */
}
static void Coop_WxClear(void) { /* nothing of an old session read as this one's */
    sWxEndF = -1000;
    u8 *o = Coop_WxOut();
    if (o != 0)
        o[0] = 0;
    sWxTx.magic = 0;
    sWxBulk = 0;
    sWx.on = 0;
    Coop_WxFree();
}
#include "nitro/fx/fx_vector.h"
#include "engine/math/calc.h"
/* an off-screen coin still collides near the camera (retail: 800 units, in
   its view space): under native sync the camera is each console's own, the
   coin's collider would join the list on one console only; the nearer
   player stands for it, the same on both */
static fx32 Coop_CoinMagLive(const dActor_c *a);
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
