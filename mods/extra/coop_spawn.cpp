/* sm64ds-coop native sync (coop_native.cpp): the state fingerprint's parts
   and its dump, and the spawned actors at a mid-level join. A mods/extra
   file: no retail slot, no budget. No lockstep (COOP_NOLS): no fingerprint,
   no dump, no transfer: the lab's trace only (debug). */
#include "base_types.h"
#include "coop.h"
#include "game/actor/game_actor.h"
#include "game/framework/process_root.h"
#include "game/actors/item/coin.h"
#include "game/actors/object/rolling_iron_ball.h"
#include "game/actors/object/fish.h"
#include "game/actors/object/perched_bird.h"
#include "game/actors/object/butterfly.h"
#include "game/actors/object/water_ring.h"
#include "game/actors/item/yoshi_egg.h"
#include "game/actors/object/jet_stream.h"
#include "game/actors/object/manta_ray.h"
#include "game/actor/profile_ids.h"
#include "game/actors/item/cap.h"
extern "C" int g_actor_rng, s_player_rng, g_minigame_rng;
extern "C" u32 OS_GetInitArenaLo(int id);

#if !COOP_NOLS /* (no lockstep: no fingerprint) */
/* Actors each console has its own way (its camera, the HUD's meter and
   map): out of the spawned part. */
/* the cap in the castle Toad's hand (cap.cpp TYPE_DORMANT, toad.cpp's
   KINOPIO_CAP_TYPE_DORMANT): the Toad's drawing puts it there, a Toad out of
   a console's view leaves it where it was made */
#define COOP_CAP_IN_TOAD_HAND 13
static int coop_spawn_in_toad_hand(dActor_c *a) {
    return a->actor_id_value == PROFILE_OBJ_MARIO_CAP && ((daObjMarioCap_c *)a)->m_type == COOP_CAP_IN_TOAD_HAND;
}
static int coop_spawn_own_view(u32 id) {
    /* (school fish 0x158 too: no collision, nothing reads them; they follow
       the nearest player as each console has it, their draws their own: coop_sync_cull) */
    /* (SOUND_OBJ 0x167 too, FIXES.md SNDOBJ: a music cue, no collision, no
       draw; it lives as the sound engine does, each console's own: its
       init_resources ends the others while g_sub_sound_id is one of its list,
       its Behavior ends it on g_sub_sound_id, g_sub_volume, g_music_volume and
       Sound::play_sub's answer. Castle 2F, a player put by a door: the
       spawned part apart, COOP 20 at +420/+480, in v1.3.2 too) */
    return id == PROFILE_PLAYER || (id >= 332 && id <= 335) || id == 344 || id == 359;
}
/* Level objects the same way: the mirror room's Lakitu (C_JUGEM, its
   state_hover_main puts it where the camera is, mirrored), the mirror's Luigi
   (LUIGI 0xc3: execute_mirror puts it where our player is, mirrored) */
static int coop_spawn_level_view(u32 id) { return id == 235 || id == 195; }
static u32 coop_spawn_pos_v(const dActor_c *a) {
    return ((u32)a->m_pos.x ^ ((u32)a->m_pos.y * 3u) ^ ((u32)a->m_pos.z * 7u)) + a->actor_id_value;
}
/* The fingerprint (coop_sync_hash), in three parts so that a mismatch says
   what differs (coop_sync_merge, log 20):
     bits 24-31  the actors' random state (all 32 bits folded: the per-frame
                 check, 47/49, sees only its low 8)
     bits 12-23  the level objects (death id >= 0), an order-free sum
     bits  0-11  the spawned ones (no death id), the same way
   The players' random state (s_player_rng) is left out: its only
   draws (st_walk_init, st_slide_kick_init, st_dive_init, start_punch_kick_step,
   play_jump_sound, get_egg_wobble; relocs of ov002) pick a voice clip or a Yoshi
   egg's tilt, and a held player (coop_puppet_behavior) or a healed one
   (coop_sync_fix) runs those on one console only. Players are out too
   (puppets). */
static u32 coop_spawn_fold_12(u32 h) { return (h ^ h >> 12 ^ h >> 24) & 0xfffu; }
#if COOP_LOG
/* (debug) what each object put in the last two fingerprints: at a mismatch
   both consoles log the one of its frame (log 206), so the object apart AT
   that frame is named (the dump 60 frames later often found it back) */
#define COOP_SPR_N 320
static struct { s32 f; u16 n; u16 key[COOP_SPR_N]; u16 v[COOP_SPR_N]; } s_spawn_r[2];
static s32 s_spawn_rf = -1;
extern "C" void coop_spawn_ring_f(s32 F) { s_spawn_rf = F; }
#endif
extern "C" u32 coop_spawn_hash(void) {
    u32 r = (u32)g_actor_rng, l = 0, s = 0;
    dActor_c *a;
#if COOP_LOG
    int ri = s_spawn_rf >= 0 ? (s_spawn_rf / 30) & 1 : -1;
    if (ri >= 0) {
        s_spawn_r[ri].f = s_spawn_rf;
        s_spawn_r[ri].n = 0;
    }
#endif
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        u32 pv;
        int key = -1;
        if (a->actor_id_value == PROFILE_PLAYER)
            continue;
        if (a->m_death_table_id >= 0) {
            if (coop_spawn_level_view(a->actor_id_value))
                continue;
            l += pv = coop_spawn_pos_v(a);
            key = a->m_death_table_id & S16_MAX;
        } else if (a->actor_id_value == 9 && ((daYegg_c *)a)->m_state == da_yegg_state_follow_player) {
            /* an egg trailing its Yoshi eases after the player as each console
               has it (a copy, corrected late): there, not where (L20 4P) */
            s += pv = 9u * COOP_HASH_GOLDEN;
            key = 0x8000 | a->actor_id_value;
        } else if (!coop_spawn_own_view(a->actor_id_value) && !coop_spawn_in_toad_hand(a)) {
            s += pv = coop_spawn_pos_v(a);
            key = 0x8000 | a->actor_id_value;
        }
#if COOP_LOG
        if (key >= 0 && ri >= 0 && s_spawn_r[ri].n < COOP_SPR_N) {
            s_spawn_r[ri].key[s_spawn_r[ri].n] = (u16)key;
            s_spawn_r[ri].v[s_spawn_r[ri].n++] = (u16)(pv ^ pv >> 16);
        }
#endif
    }
#if COOP_LOG
    s_spawn_rf = -1;
#endif
    r ^= r >> 16;
    r ^= r >> 8;
    return (r & U8_MAX) << 24 | coop_spawn_fold_12(l) << 12 | coop_spawn_fold_12(s);
}
/* which parts two fingerprints differ in: 1 random state, 2 level objects, 4 spawned */
extern "C" int coop_spawn_parts(u32 x) {
    return (x >> 24 ? 1 : 0) | (x & 0xfff000u ? 2 : 0) | (x & 0xfffu ? 4 : 0);
}
#endif

/* ---- the dump (log 140-144), for the first mismatch of a session ----
   Both consoles, at the same frame (the mismatch's + 60, a fingerprint
   frame, before the stage runs it), every object: tools/coopdump.py diffs
   the two lists and names what differs.
     140 F mismatch-frame parts      (F -1: seen too late here, no dump)
     141 rng-hi rng-lo player-rng-lo
     142 id*1000+actor_id_value pos16 state16   a level object
     143 actor_id_value x z                     a spawned one (units)
     144 level-lines spawned-lines cut   (cut: 1 level, 2 spawned lists cut)
   state16 hashes the object past m_pos, without the words that differ by
   console (camera, its view, heap pointers, actor numbers). At most 400 +
   64 lines, once a session. */
#if COOP_LOG
#if !COOP_NOLS
#define COOP_SP_DUMPD 60
static s32 s_dump_f = -1, s_dump_last = -1, s_dump_hash_frame;
static u8 s_dump_parts;
#endif
static u16 coop_spawn_fold_16(u32 h) { return (u16)(h ^ h >> 16); }
static u32 coop_spawn_size(const dActor_c *a) { /* its heap block's (as coop_transfer_size), else dActor_c's */
    const u8 *p = (const u8 *)a;
    u32 s;
    if (*(const u16 *)(p - 16) != 21828)
        return 212;
    s = *(const u32 *)(p - 12);
    return s > 5120 ? 5120 : s & ~3u;
}
static u16 coop_spawn_state_16(const dActor_c *a, u32 uLo, u32 uHi, u32 heapLo) {
    u32 size = coop_spawn_size(a), off, h = (u32)a->actor_id_value * COOP_HASH_GOLDEN;
    int coin = a->actor_id_value >= PROFILE_COIN && a->actor_id_value <= PROFILE_BLUE_COIN;
    for (off = 104; off + 4 <= size; off += 4) {
        u32 v = *(const u32 *)((const u8 *)a + off);
        if ((off >= 116 && off < 128) || (off >= 196 && off < 204))
            continue; /* its camera-space position, clip result and view bits, carry matrix */
        if (coin && ((off >= 140 && off < 152) || (off >= 216 && off < 376) || (off >= 872 && off < 920)))
            continue; /* a coin's turn and model matrices (coop_transfer_kind) */
        if (off == 176)
            v &= ~(u32)ACTOR_MFLAG_NOT_VISIBLE;
        if ((v >= heapLo && v < COOP_RAM_END) || (v >> 24) == COOP_VRAM_BANK || (v >= uLo && v < uHi))
            continue; /* a heap or VRAM pointer, an actor's number */
        h = h * 31u + v + off;
    }
    return coop_spawn_fold_16(h);
}
#if !COOP_NOLS /* (no lockstep: no desync dump) */
static void coop_spawn_dump(s32 F) {
    dActor_c *a;
    u32 lo = U32_MAX, hi = fBase_c::m_root_unique_id, heapLo = OS_GetInitArenaLo(0);
    int nl = 0, ns = 0, cut = 0;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
        if (a->unique_id != 0 && a->unique_id < lo)
            lo = a->unique_id;
    coop_log(140, F, s_dump_hash_frame, s_dump_parts);
    coop_log(141, (int)((u32)g_actor_rng >> 16), g_actor_rng & U16_MAX, s_player_rng & U16_MAX);
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        if (a->actor_id_value == PROFILE_PLAYER)
            continue;
        if (a->m_death_table_id >= 0) {
            if (coop_spawn_level_view(a->actor_id_value))
                continue;
            if (nl >= 400) {
                cut |= 1;
                continue;
            }
            nl++;
            coop_log(142, a->m_death_table_id * 1000 + a->actor_id_value % 1000, coop_spawn_fold_16(coop_spawn_pos_v(a)),
                     coop_spawn_state_16(a, lo, hi, heapLo));
        } else if (!coop_spawn_own_view(a->actor_id_value) && !coop_spawn_in_toad_hand(a)) {
            if (ns >= 64) {
                cut |= 2;
                continue;
            }
            ns++;
            coop_log(143, a->actor_id_value, a->m_pos.x >> 12, a->m_pos.z >> 12);
        }
    }
    coop_log(144, nl, ns, cut);
}
/* the first mismatch of the session (frame hf), seen at our frame F */
extern "C" void coop_spawn_dump_arm(s32 F, s32 hf, int parts) {
    {   /* 206 hf key value: each object's part of the fingerprint at hf (key: death id, or 0x8000|kind) */
        int ri = (hf / 30) & 1, i;
        if (s_spawn_r[ri].f == hf)
            for (i = 0; i < s_spawn_r[ri].n; i++)
                coop_log(206, hf, s_spawn_r[ri].key[i], s_spawn_r[ri].v[i]);
    }
    s_dump_hash_frame = hf;
    s_dump_parts = (u8)parts;
    s_dump_f = hf + COOP_SP_DUMPD;
    if (s_dump_f <= F) {
        coop_log(140, -1, hf, F);
        s_dump_f = -1;
    }
}
/* every session frame, where the fingerprint is taken */
extern "C" void coop_spawn_dump_step(s32 F) {
    if (F < s_dump_last)
        s_dump_f = -1; /* a new session: an old one's dump is not due */
    s_dump_last = F;
    if (F != s_dump_f)
        return;
    s_dump_f = -1;
    coop_spawn_dump(F);
}
#endif
/* (debug, the lab's cmd 4) the level object of death id did, block by block
   (64 bytes, the dump's words left out), every 5 session frames: 136 F blk h16 */
extern "C" void *s_spawn_trace_player;
void *s_spawn_trace_player;
extern "C" s32 s_lab_trace_f;
extern "C" s32 coop_transfer_end_frame(void); /* (coop_native.cpp: the last transfer's end) */
extern "C" void coop_spawn_trace(s32 F, s32 did) {
    dActor_c *a;
    u32 lo = U32_MAX, hi = fBase_c::m_root_unique_id, heapLo = OS_GetInitArenaLo(0), size, off;
    if (COOP_PROBE && (F == 179 || F == 350 || F == coop_transfer_end_frame() + 1)) { /* (probe) HMC 4P: the rocks, Dorrie and its cap word by word (218 kind<<8|n, off, v) */
        u32 ulo = U32_MAX;
        for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
            if (a->unique_id != 0 && a->unique_id < ulo)
                ulo = a->unique_id;
        coop_log(229, F, 0, 0); /* (the dump's frame) */
        for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
            dActor_c *x;
            int n = 0;
            u32 sz, o;
            if ((a->actor_id_value != PROFILE_GORO_ROCK && a->actor_id_value != PROFILE_DOSSY_CAP && a->actor_id_value != PROFILE_DOSSY) || a->should_be_killed)
                continue;
            for (x = dActor_c::next_after(0); x != a; x = dActor_c::next_after(x))
                if (x->actor_id_value == a->actor_id_value && !x->should_be_killed)
                    n++;
            sz = coop_spawn_size(a);
            for (o = 92; o + 4 <= sz; o += 4) {
                u32 v = *(const u32 *)((const u8 *)a + o);
                if ((o >= 116 && o < 128) || (o >= 196 && o < 204))
                    continue;
                if (((v >= heapLo && v < COOP_RAM_END) || (v >> 24) == COOP_VRAM_BANK || (v >= ulo && v < hi)) &&
                    !(F != 350 && a->actor_id_value == PROFILE_DOSSY))
                    continue; /* (Dorrie at 179: every word) */
                coop_log(218, a->actor_id_value << 8 | n, (int)o, (int)v);
            }
        }
    }
    if (COOP_PROBE && (F == 200 || F == 290)) { /* (probe) every object with no death id: 217 F<<12|kind, n, state */
        u32 ulo = U32_MAX;
        for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
            if (a->unique_id != 0 && a->unique_id < ulo)
                ulo = a->unique_id;
        for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
            dActor_c *x;
            int n = 0;
            if (a->m_death_table_id >= 0 || a->actor_id_value == PROFILE_PLAYER || a->should_be_killed)
                continue;
            for (x = dActor_c::next_after(0); x != a; x = dActor_c::next_after(x))
                if (x->actor_id_value == a->actor_id_value && x->m_death_table_id < 0)
                    n++;
            coop_log(217, F << 12 | a->actor_id_value, n, coop_spawn_state_16(a, ulo, hi, heapLo));
            if (F == 290 && n < 4 && (a->actor_id_value == PROFILE_CH_SCENE || a->actor_id_value == PROFILE_DOOR || a->actor_id_value == PROFILE_STAR || a->actor_id_value == PROFILE_WATERFALL ||
                                      a->actor_id_value == PROFILE_FISH || a->actor_id_value == PROFILE_IRONBALL || a->actor_id_value == PROFILE_KOOPATAIL || a->actor_id_value == PROFILE_KOOPAFIRE ||
                                      a->actor_id_value == PROFILE_STAR_GATE)) {
                u32 sz = coop_spawn_size(a), o;
                for (o = 92; o + 4 <= sz; o += 4) { /* its words (218 kind<<8|n, off, v), the state's filter */
                    u32 v = *(const u32 *)((const u8 *)a + o);
                    if ((o >= 116 && o < 128) || (o >= 196 && o < 204))
                        continue;
                    if ((v >= heapLo && v < COOP_RAM_END) || (v >> 24) == COOP_VRAM_BANK || (v >= ulo && v < hi))
                        continue;
                    coop_log(218, a->actor_id_value << 8 | n, (int)o, (int)v);
                }
            }
        }
    }
    if ((did < 0 && did > -100) || (F % 5 != 0 && !(F >= s_lab_trace_f - 2 && F <= s_lab_trace_f + 18)) || F > 900)
        return;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
        if (a->unique_id != 0 && a->unique_id < lo)
            lo = a->unique_id;
    if (did <= -1000) { /* (debug) the first actor of kind -1000 - did (a spawned one) */
        for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
            if (a->actor_id_value == -1000 - did && !a->should_be_killed)
                break;
    } else if (did <= -100) /* a player, by aid: the one given (coop_sync_step) */
        a = (dActor_c *)s_spawn_trace_player;
    else
        for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
            if (a->m_death_table_id == did && a->actor_id_value != PROFILE_PLAYER)
                break;
    if (a == 0)
        return;
    size = coop_spawn_size(a);
    for (off = 64; off < size; off += 64) {
        u32 h = 0, o;
        for (o = off; o < off + 64 && o + 4 <= size; o += 4) {
            u32 v = *(const u32 *)((const u8 *)a + o);
            if ((o >= 116 && o < 128) || (o >= 196 && o < 204))
                continue;
            if (o == 176)
                v &= ~(u32)ACTOR_MFLAG_NOT_VISIBLE;
            if ((v >= heapLo && v < COOP_RAM_END) || (v >> 24) == COOP_VRAM_BANK || (v >= lo && v < hi))
                continue;
            h = h * 31u + v + o;
        }
        coop_log(136, F, (int)(off >> 6), coop_spawn_fold_16(h));
    }
    if (F == s_lab_trace_f) { /* (probe) every actor's number and kind (players: 0xbf) (231 uid, kind, death id) */
        dActor_c *x;
        for (x = dActor_c::next_after(0); x != 0; x = dActor_c::next_after(x))
            coop_log(231, (int)(x->unique_id & COOP_LOG_LOW24), x->actor_id_value, x->m_death_table_id);
    }
    if (F >= s_lab_trace_f && F <= s_lab_trace_f + 14) /* (probe) every word, raw */
        for (off = 64; off + 4 <= size; off += 4)
            coop_log(139, F, (int)off, (int)*(const u32 *)((const u8 *)a + off));
    if (F == 400) /* an actor's words, one by one (the same filter) */
        for (off = 64; off + 4 <= size; off += 4) {
            u32 v = *(const u32 *)((const u8 *)a + off);
            if ((off >= 116 && off < 128) || (off >= 196 && off < 204))
                continue;
            if ((v >= heapLo && v < COOP_RAM_END) || (v >> 24) == COOP_VRAM_BANK || (v >= lo && v < hi))
                continue;
            coop_log(135, F, (int)off, (int)v);
        }
}
#else
extern "C" void coop_spawn_trace(s32 F, s32 did) {}
#if !COOP_NOLS
extern "C" void coop_spawn_dump_arm(s32 F, s32 hf, int parts) {}
extern "C" void coop_spawn_dump_step(s32 F) {}
#endif
#endif

#if !COOP_NOLS /* (no lockstep: no world transfer, its spawned section with it) */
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
   Entries: actor_id_value, create_param (16), area, behavior, disappear timer, heading,
   position: 22 bytes, 12 a chunk; at most COOP_SP_N (3 chunks). A fish's:
   COOP_SP_FREC bytes, at most COOP_SP_FN. */
#define COOP_SP_N 36
#define COOP_SP_REC 22
typedef struct CoopSpawnRec {
    u16 aid, param, timer;
    s16 ry;
    s8 area;
    u8 beh;
    s32 x, y, z;
} CoopSpawnRec;
static CoopSpawnRec s_spawn[COOP_SP_N];
static u8 s_spawn_n, s_spawn_current;
#define COOP_SP_FN 64
#define COOP_SP_FREC 46
typedef struct CoopSpawnFish {
    u16 param;
    s16 spawner; /* its spawner's death id */
    s8 area;
    u8 state, wander, turnHi;
    s16 ry, turn, target;
    u16 frame, timer;
    s32 x, y, z, horz, vy, maxSp, trig;
} CoopSpawnFish;
static int coop_spawn_free(const dActor_c *a);
static CoopSpawnFish s_spawn_f[COOP_SP_FN];
static u8 s_spawn_fn, s_spawn_f_current;
/* A castle grounds flock's followers (SBIRD 0x157 not leading): spawned by
   their leader, a level object, around it with each console's own random
   state (state_spawn_flock) or on it at take-off (state_launch_flock): purged on
   both, the first one's spawned again on both, whole. COOP_SP_BREC bytes. */
#define COOP_SP_BN 32
#define COOP_SP_BREC 40
typedef struct CoopSpawnBird {
    u16 param;
    s16 leader; /* its leader's death id */
    s8 area;
    u8 state, frame;
    s16 rx, ry, rz;
    s32 x, y, z, fly, horz, vy;
} CoopSpawnBird;
static CoopSpawnBird s_spawn_b[COOP_SP_BN];
static u8 s_spawn_bn, s_spawn_b_current;
/* Butterflies (BUTTERFLY 0x150) a level one spawned: state0's swarm, at
   places each console drew from its own random state, and state4's pair
   near a player: no link to the one that made them. Purged on both, the
   first one's spawned again on both, whole. COOP_SP_TREC bytes. */
#define COOP_SP_TN 32
#define COOP_SP_TREC 68
typedef struct CoopSpawnFly {
    u16 param;
    s8 area;
    u8 state, kind, anim;
    s16 rx, ry, wander;
    u16 flutter;
    s32 x, y, z, hx, hy, hz, px, py, pz, horz, timer, scale, frame;
} CoopSpawnFly;
static CoopSpawnFly s_spawn_t[COOP_SP_TN];
static u8 s_spawn_tn, s_spawn_t_current;
/* Water rings (WATER_RING 0xf4) a spout (WATER_HAKIDASI 0xf5, type 2) or a
   manta (MANTA 0xe2, type 1) made on its own clock: the maker comes whole in
   the transfer (its timer, its pass count, its list of rings), its rings did
   not: each console's rose from its own spawns (Dire, Dire Docks 2P: COOP 20
   at 150-210, till they faded). Purged on both, the first one's made again
   on both, whole, each back in its maker's list at its slot (the order a
   pass counts in) and as its passed ring if it was. COOP_SP_RREC bytes. */
#define COOP_SP_WN 24
#define COOP_SP_RREC 68
typedef struct CoopSpawnRing {
    u16 param;
    s16 maker; /* its maker's death id */
    s8 area;
    u8 flags, slot, opacity; /* flags: 1 passed (fading), 2 its maker's passed ring; slot 0xff: in no list */
    s16 rx, ry, rz, prevPly;
    u16 timer;
    s32 x, y, z, vx, vy, vz, wobble, spin, scaleBase, scale, texSpeed, texFrame;
} CoopSpawnRing;
static CoopSpawnRing s_spawn_w[COOP_SP_WN];
static u8 s_spawn_wn, s_spawn_w_current;
extern daWater_Ring_c::MachineState s_passed_state; /* the ring's passed state */
/* a ring nothing else holds and its maker, a level object; its list (20) and its passed ring */
static dActor_c *coop_spawn_ring_maker(const dActor_c *a, u32 **ids, dActor_c ***hit) {
    const daWater_Ring_c *r = (const daWater_Ring_c *)a;
    dActor_c *m;
    if (a->actor_id_value != PROFILE_WATER_RING || !coop_spawn_free(a))
        return 0;
    m = r->m_spawner;
    if (m == 0 || m->m_death_table_id < 0 || m->should_be_killed)
        return 0;
    if (r->m_ring_type == 2 && m->actor_id_value == PROFILE_WATER_HAKIDASI) {
        *ids = ((daWater_Hakidasi_c *)m)->m_spawned_i_ds;
        *hit = &((daWater_Hakidasi_c *)m)->m_passed_ring;
        return m;
    }
    if (r->m_ring_type == 1 && m->actor_id_value == PROFILE_MANTA) {
        *ids = (u32 *)((daManta_c *)m)->m_ring_i_ds;
        *hit = &((daManta_c *)m)->m_hit_ring;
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
static int coop_spawn_shot(const dActor_c *a) { return (a->actor_id_value == PROFILE_PROPELLER_HEYHO_FIRE || a->actor_id_value == PROFILE_KOOPAFIRE) && coop_spawn_free(a); }
/* a flock's follower nothing else holds, its leader a level object */
static daSBird_c *coop_spawn_flock(dActor_c *a) {
    daSBird_c *b = (daSBird_c *)a, *l;
    if (a->actor_id_value != PROFILE_SBIRD || b->m_is_leader != 0 || !coop_spawn_free(a))
        return 0;
    l = (daSBird_c *)dActor_c::find_with_id(b->m_owner_id);
    return l != 0 && l->actor_id_value == PROFILE_SBIRD && l->m_death_table_id >= 0 ? l : 0;
}
/* a fish of a school (not its spawner), its spawner a level object */
static daFish_c *coop_spawn_school(dActor_c *a) {
    daFish_c *f = (daFish_c *)a, *sp;
    if (a->actor_id_value != PROFILE_FISH || f->m_is_spawner != 0 || !coop_spawn_free(a))
        return 0;
    sp = (daFish_c *)dActor_c::find_with_id(f->m_spawner_id);
    return sp != 0 && sp->actor_id_value == PROFILE_FISH && sp->m_death_table_id >= 0 ? sp : 0;
}
static u16 s_spawn_lost; /* coins past COOP_SP_N (purged, not spawned again) */
static int coop_spawn_free(const dActor_c *a) { /* a spawned actor nothing holds */
    return a->m_death_table_id < 0 && !a->should_be_killed && a->m_eating_player == 0 && !(a->m_flags & (ACTOR_FLAG_IN_MOUTH | MFLAG_YOSHI_MOUTH_B));
}
/* (issue #41) a character's cap resting where a level's respawning one was:
   a taken one (cap.cpp taken) makes it again at its home, a spawned actor.
   The level's first one is dead by then, and the transfer kills it on the
   newcomer too: the cap was only on the consoles that saw it taken. */
#define COOP_SP_CAP_RESPAWNING 4 /* (cap.h TYPE_RESPAWNING) */
static int coop_spawn_cap(const dActor_c *a) {
    return a->actor_id_value == PROFILE_OBJ_MARIO_CAP && coop_spawn_free(a) &&
           ((const daObjMarioCap_c *)a)->m_type == COOP_SP_CAP_RESPAWNING && ((const daObjMarioCap_c *)a)->m_taken == 0;
}
/* a dropped coin (an enemy's, a block's, spawn_coins'): not one paid to a
   player (it follows it), not a level one waiting for its switch */
static int coop_spawn_coin(dActor_c *a) {
    const daCoin_c *c = (const daCoin_c *)a;
    u32 k = a->create_param & 0xf, b;
    if ((a->actor_id_value != PROFILE_COIN && a->actor_id_value != PROFILE_BLUE_COIN) || !coop_spawn_free(a) || c->m_follow_target != 0)
        return 0;
    if (k != 0 && k != 2 && k != 3 && k != 6)
        return 0;
    b = (u32)c->m_behavior_type;
    return b == 0 || b == 2 || b == 3 || b == 4 || b == 6;
}
static void coop_spawn_snap(void) {
    dActor_c *a;
    s_spawn_n = s_spawn_current = 0;
    s_spawn_fn = s_spawn_f_current = 0;
    s_spawn_bn = s_spawn_b_current = 0;
    s_spawn_tn = s_spawn_t_current = 0;
    s_spawn_wn = s_spawn_w_current = 0;
    s_spawn_lost = 0;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        const daCoin_c *c = (const daCoin_c *)a;
        const daFish_c *sp = coop_spawn_school(a);
        const daSBird_c *ld = coop_spawn_flock(a);
        CoopSpawnRec *r;
        u32 *ids;
        dActor_c **hit;
        const dActor_c *mk = coop_spawn_ring_maker(a, &ids, &hit);
        if (mk != 0) {
            const daWater_Ring_c *w = (const daWater_Ring_c *)a;
            CoopSpawnRing *q;
            int i;
            if (s_spawn_wn >= COOP_SP_WN) {
                s_spawn_lost++;
                continue;
            }
            q = &s_spawn_w[s_spawn_wn++];
            q->param = (u16)a->create_param;
            q->maker = (s16)mk->m_death_table_id;
            q->area = a->m_area_id;
            q->flags = (u8)((w->m_state == &s_passed_state) | (*hit == a) << 1);
            q->slot = 255;
            for (i = 0; i < 20; i++)
                if (ids[i] == a->unique_id)
                    q->slot = (u8)i;
            q->opacity = w->m_opacity;
            q->rx = a->m_prev_angle.x; q->ry = a->m_prev_angle.y; q->rz = a->m_prev_angle.z;
            q->prevPly = w->m_prev_player_angle;
            q->timer = w->m_state_timer;
            q->x = a->m_pos.x; q->y = a->m_pos.y; q->z = a->m_pos.z;
            q->vx = a->m_speed.x; q->vy = a->m_speed.y; q->vz = a->m_speed.z;
            q->wobble = w->m_wobble_phase;
            q->spin = w->m_spin_phase;
            q->scaleBase = w->m_scale_base;
            q->scale = a->m_scale.x;
            q->texSpeed = w->m_texture_transformer.speed;
            q->texFrame = w->m_texture_transformer.curr_frame;
            continue;
        }
        if (a->actor_id_value == PROFILE_BUTTERFLY && coop_spawn_free(a)) {
            const daBtfly_c *b = (const daBtfly_c *)a;
            CoopSpawnFly *q;
            if (s_spawn_tn >= COOP_SP_TN) {
                s_spawn_lost++;
                continue;
            }
            q = &s_spawn_t[s_spawn_tn++];
            q->param = (u16)a->create_param;
            q->area = a->m_area_id;
            q->state = (u8)b->m_state;
            q->kind = b->m_kind;
            q->anim = b->m_use_anim_model;
            q->rx = a->m_prev_angle.x; q->ry = a->m_prev_angle.y;
            q->wander = b->m_wander_angle;
            q->flutter = b->m_flutter_phase;
            q->x = a->m_pos.x; q->y = a->m_pos.y; q->z = a->m_pos.z;
            q->hx = b->m_home_pos.x; q->hy = b->m_home_pos.y; q->hz = b->m_home_pos.z;
            q->px = a->m_prev_pos.x; q->py = a->m_prev_pos.y; q->pz = a->m_prev_pos.z;
            q->horz = a->m_horz_speed;
            q->timer = b->m_state_timer;
            q->scale = b->m_scale;
            q->frame = b->m_anm_model.curr_frame;
            continue;
        }
        if (ld != 0) {
            const daSBird_c *b = (const daSBird_c *)a;
            CoopSpawnBird *q;
            if (s_spawn_bn >= COOP_SP_BN) {
                s_spawn_lost++;
                continue;
            }
            q = &s_spawn_b[s_spawn_bn++];
            q->param = (u16)a->create_param;
            q->leader = (s16)ld->m_death_table_id;
            q->area = a->m_area_id;
            q->state = (u8)b->m_state;
            q->frame = (u8)((u32)b->m_anm_model.curr_frame >> 12);
            q->rx = a->m_prev_angle.x; q->ry = a->m_prev_angle.y; q->rz = a->m_angle.z;
            q->x = a->m_pos.x; q->y = a->m_pos.y; q->z = a->m_pos.z;
            q->fly = b->m_fly_speed;
            q->horz = a->m_horz_speed;
            q->vy = a->m_speed.y;
            continue;
        }
        if (sp != 0) {
            const daFish_c *f = (const daFish_c *)a;
            CoopSpawnFish *q;
            if (s_spawn_fn >= COOP_SP_FN) {
                s_spawn_lost++;
                continue;
            }
            q = &s_spawn_f[s_spawn_fn++];
            q->param = (u16)a->create_param;
            q->spawner = (s16)sp->m_death_table_id;
            q->area = a->m_area_id;
            q->state = (u8)f->m_state;
            q->wander = f->m_wander_timer;
            q->ry = a->m_prev_angle.y;
            q->turn = f->m_turn_speed;
            q->target = f->m_target_angle;
            q->frame = (u16)((u32)f->m_anm_model.curr_frame >> 12);
            q->timer = (u16)f->m_state_timer;
            q->x = a->m_pos.x; q->y = a->m_pos.y; q->z = a->m_pos.z;
            q->horz = a->m_horz_speed;
            q->vy = a->m_speed.y;
            q->maxSp = f->m_max_speed;
            q->trig = f->m_trigger_dist;
            continue;
        }
        if (!coop_spawn_coin(a) && !coop_spawn_cap(a))
            continue;
        if (s_spawn_n >= COOP_SP_N) {
            s_spawn_lost++;
            continue;
        }
        r = &s_spawn[s_spawn_n++];
        r->aid = a->actor_id_value;
        r->param = (u16)a->create_param;
        r->area = a->m_area_id;
        r->beh = a->actor_id_value == PROFILE_OBJ_MARIO_CAP ? 0 : (u8)c->m_behavior_type;
        r->timer = a->actor_id_value == PROFILE_OBJ_MARIO_CAP ? 0 : c->m_disappear_timer;
        r->ry = a->m_prev_angle.y;
        r->x = a->m_pos.x;
        r->y = a->m_pos.y;
        r->z = a->m_pos.z;
    }
}
static void coop_spawn_put_32(u8 *o, u32 v) {
    o[0] = (u8)v;
    o[1] = (u8)(v >> 8);
    o[2] = (u8)(v >> 16);
    o[3] = (u8)(v >> 24);
}
static u32 coop_spawn_get_32(const u8 *d) {
    return (u32)d[0] | (u32)d[1] << 8 | (u32)d[2] << 16 | (u32)d[3] << 24;
}
/* the first one: the next section chunk (first: the snapshot and the purge
   flag). Its length; the same bytes are applied on both. */
extern "C" int coop_spawn_fill(u8 *out, int room, int first) {
    int len = 4, n = 0;
    if (first)
        coop_spawn_snap();
    while (s_spawn_current < s_spawn_n && len + COOP_SP_REC <= room) {
        const CoopSpawnRec *r = &s_spawn[s_spawn_current++];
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
        coop_spawn_put_32(o + 10, (u32)r->x);
        coop_spawn_put_32(o + 14, (u32)r->y);
        coop_spawn_put_32(o + 18, (u32)r->z);
        len += COOP_SP_REC;
        n++;
    }
    while (s_spawn_current >= s_spawn_n && s_spawn_f_current < s_spawn_fn && len + COOP_SP_FREC <= room && n < 255) {
        const CoopSpawnFish *q = &s_spawn_f[s_spawn_f_current++];
        u8 *o = out + len;
        o[0] = 88;
        o[1] = 1;
        o[2] = (u8)q->param;
        o[3] = (u8)(q->param >> 8);
        o[4] = (u8)q->area;
        o[5] = q->state;
        o[6] = (u8)q->spawner;
        o[7] = (u8)((u16)q->spawner >> 8);
        o[8] = (u8)q->ry;
        o[9] = (u8)((u16)q->ry >> 8);
        coop_spawn_put_32(o + 10, (u32)q->x);
        coop_spawn_put_32(o + 14, (u32)q->y);
        coop_spawn_put_32(o + 18, (u32)q->z);
        coop_spawn_put_32(o + 22, (u32)q->horz);
        coop_spawn_put_32(o + 26, (u32)q->vy);
        coop_spawn_put_32(o + 30, (u32)q->maxSp);
        coop_spawn_put_32(o + 34, (u32)q->trig);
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
    while (s_spawn_current >= s_spawn_n && s_spawn_f_current >= s_spawn_fn && s_spawn_b_current < s_spawn_bn && len + COOP_SP_BREC <= room && n < 255) {
        const CoopSpawnBird *q = &s_spawn_b[s_spawn_b_current++];
        u8 *o = out + len;
        o[0] = 87;
        o[1] = 1;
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
        coop_spawn_put_32(o + 14, (u32)q->x);
        coop_spawn_put_32(o + 18, (u32)q->y);
        coop_spawn_put_32(o + 22, (u32)q->z);
        coop_spawn_put_32(o + 26, (u32)q->fly);
        coop_spawn_put_32(o + 30, (u32)q->horz);
        coop_spawn_put_32(o + 34, (u32)q->vy);
        o[38] = q->frame;
        o[39] = 0;
        len += COOP_SP_BREC;
        n++;
    }
    while (s_spawn_current >= s_spawn_n && s_spawn_f_current >= s_spawn_fn && s_spawn_b_current >= s_spawn_bn && s_spawn_t_current < s_spawn_tn && len + COOP_SP_TREC <= room &&
           n < 255) {
        const CoopSpawnFly *q = &s_spawn_t[s_spawn_t_current++];
        u8 *o = out + len;
        o[0] = 80;
        o[1] = 1;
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
        coop_spawn_put_32(o + 16, (u32)q->x);
        coop_spawn_put_32(o + 20, (u32)q->y);
        coop_spawn_put_32(o + 24, (u32)q->z);
        coop_spawn_put_32(o + 28, (u32)q->hx);
        coop_spawn_put_32(o + 32, (u32)q->hy);
        coop_spawn_put_32(o + 36, (u32)q->hz);
        coop_spawn_put_32(o + 40, (u32)q->px);
        coop_spawn_put_32(o + 44, (u32)q->py);
        coop_spawn_put_32(o + 48, (u32)q->pz);
        coop_spawn_put_32(o + 52, (u32)q->horz);
        coop_spawn_put_32(o + 56, (u32)q->timer);
        coop_spawn_put_32(o + 60, (u32)q->scale);
        coop_spawn_put_32(o + 64, (u32)q->frame);
        len += COOP_SP_TREC;
        n++;
    }
    while (s_spawn_current >= s_spawn_n && s_spawn_f_current >= s_spawn_fn && s_spawn_b_current >= s_spawn_bn && s_spawn_t_current >= s_spawn_tn && s_spawn_w_current < s_spawn_wn &&
           len + COOP_SP_RREC <= room && n < 255) {
        const CoopSpawnRing *q = &s_spawn_w[s_spawn_w_current++];
        u8 *o = out + len;
        o[0] = 244;
        o[1] = 0;
        o[2] = (u8)q->param;
        o[3] = (u8)(q->param >> 8);
        o[4] = (u8)q->area;
        o[5] = q->flags;
        o[6] = (u8)q->maker;
        o[7] = (u8)((u16)q->maker >> 8);
        o[8] = q->slot;
        o[9] = q->opacity;
        coop_spawn_put_32(o + 10, (u32)q->x);
        coop_spawn_put_32(o + 14, (u32)q->y);
        coop_spawn_put_32(o + 18, (u32)q->z);
        coop_spawn_put_32(o + 22, (u32)q->vx);
        coop_spawn_put_32(o + 26, (u32)q->vy);
        coop_spawn_put_32(o + 30, (u32)q->vz);
        coop_spawn_put_32(o + 34, (u32)(u16)q->rx | (u32)(u16)q->ry << 16);
        coop_spawn_put_32(o + 38, (u32)(u16)q->rz | (u32)(u16)q->prevPly << 16);
        coop_spawn_put_32(o + 42, (u32)q->timer);
        coop_spawn_put_32(o + 46, (u32)q->wobble);
        coop_spawn_put_32(o + 50, (u32)q->spin);
        coop_spawn_put_32(o + 54, (u32)q->scaleBase);
        coop_spawn_put_32(o + 58, (u32)q->scale);
        coop_spawn_put_32(o + 62, (u32)q->texSpeed);
        o[66] = (u8)((u32)q->texFrame >> 12);
        o[67] = (u8)((u32)q->texFrame >> 20);
        len += COOP_SP_RREC;
        n++;
    }
    out[0] = 254; /* death id -2 */
    out[1] = 255;
    out[2] = (u8)(first ? 1 : 0);
    out[3] = (u8)n;
    return len;
}
extern "C" int coop_spawn_left(void) { return s_spawn_current < s_spawn_n || s_spawn_f_current < s_spawn_fn || s_spawn_b_current < s_spawn_bn || s_spawn_t_current < s_spawn_tn || s_spawn_w_current < s_spawn_wn; }
/* both consoles: what neither may keep of its own (see above) */
static void coop_spawn_purge(int *nc, int *nb) {
    dActor_c *a;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        u32 *ids;
        dActor_c **hit;
        if (a->actor_id_value == PROFILE_WATER_HAKIDASI || a->actor_id_value == PROFILE_MANTA) { /* a ring maker: its list made again from the rings made below */
            if (a->m_death_table_id >= 0 && !a->should_be_killed) {
                u32 *l = a->actor_id_value == PROFILE_WATER_HAKIDASI ? ((daWater_Hakidasi_c *)a)->m_spawned_i_ds : (u32 *)((daManta_c *)a)->m_ring_i_ds;
                int i;
                for (i = 0; i < 20; i++)
                    l[i] = 0;
                if (a->actor_id_value == PROFILE_WATER_HAKIDASI)
                    ((daWater_Hakidasi_c *)a)->m_passed_ring = 0;
                else
                    ((daManta_c *)a)->m_hit_ring = 0;
            }
            continue;
        }
        if (coop_spawn_ring_maker(a, &ids, &hit) != 0) { /* WATER_RING */
            ((daWater_Ring_c *)a)->m_spawner = 0; /* (its pass tells no maker meanwhile) */
            a->mark_for_destruction();
            *nb += 10000;
            continue;
        }
        if (a->actor_id_value == PROFILE_IRONBALL) { /* IRONBALL */
            daIbl_c *b = (daIbl_c *)a;
            if (b->m_variant == da_ibl_kind_spawner) {
                b->m_live_balls = 0; /* its balls go here and over there: the same count, the same next one */
                b->m_state_timer = 30;
            } else if (b->m_dispenser != 0 && coop_spawn_free(a)) {
                b->m_dispenser = 0; /* (its count is reset above) */
                a->mark_for_destruction();
                *nb += 100;
            }
        } else if (a->actor_id_value == PROFILE_WATERBOMB) { /* WATERBOMB: a dropped bomb, a cannon's, the pieces (not a dropper) */
            if (*(const s32 *)((const u8 *)a + 968) != 0 && coop_spawn_free(a)) { /* daWbm_c::m_variant */
                a->mark_for_destruction();
                *nb += 1;
            }
        } else if (coop_spawn_coin(a)) {
            a->mark_for_destruction();
            ++*nc;
        } else if (coop_spawn_cap(a)) { /* a respawned cap: the first one's made again below */
            a->mark_for_destruction();
            *nb += 10000;
        } else if (a->actor_id_value == PROFILE_FISH) { /* FISH */
            daFish_c *f = (daFish_c *)a;
            if (f->m_is_spawner != 0) {
                if (a->m_death_table_id >= 0)
                    f->m_num_fish = 0; /* (counted again from the fish made below) */
            } else if (coop_spawn_school(a) != 0) {
                f->m_spawner_id = U32_MAX; /* (its end counts off no spawner: done above) */
                a->mark_for_destruction();
                *nb += 10000;
            }
        } else if (coop_spawn_flock(a) != 0) { /* SBIRD follower */
            ((daSBird_c *)a)->m_owner_id = U32_MAX; /* (gone with no leader to follow meanwhile) */
            a->mark_for_destruction();
            *nb += 10000;
        } else if (coop_spawn_shot(a)) { /* a shot in flight */
            a->mark_for_destruction();
            *nb += 10000;
        } else if (a->actor_id_value == PROFILE_BUTTERFLY && coop_spawn_free(a)) { /* BUTTERFLY a level one made */
            a->mark_for_destruction();
            *nb += 10000;
        } else if ((a->actor_id_value == PROFILE_BUBBLE || a->actor_id_value == 93) && coop_spawn_free(a)) {
            /* a lava fountain's bubble (BUBBLE), an ice block shot (SL_ICEBLOCK_SHOT):
               made by a level object on each console's own clock before the
               meeting; their makers come whole in the transfer, so do they from here */
            a->mark_for_destruction();
            *nb += 10000;
        }
    }
}
/* the level object of a death id and kind (a death id can be shared: the
   first of the list may be another kind's, the list's order each console's) */
static dActor_c *coop_spawn_find_object(s16 id, u16 aid) {
    dActor_c *a;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
        if (a->m_death_table_id == id && a->actor_id_value == aid && !a->should_be_killed)
            return a;
    return 0;
}
static int coop_spawn_fish_make(const u8 *d) {
    FxVec3 pos;
    Vector316 rot;
    daFish_c *f, *sp = (daFish_c *)coop_spawn_find_object((s16)(d[6] | d[7] << 8), 344);
    if (sp == 0 || sp->actor_id_value != PROFILE_FISH || sp->m_is_spawner == 0)
        return 0;
    pos.x = (s32)coop_spawn_get_32(d + 10);
    pos.y = (s32)coop_spawn_get_32(d + 14);
    pos.z = (s32)coop_spawn_get_32(d + 18);
    rot.x = rot.z = 0;
    rot.y = (s16)(d[8] | d[9] << 8);
    f = (daFish_c *)dActor_c::spawn(PROFILE_FISH, (u32)(d[2] | d[3] << 8), pos, &rot, (s8)d[4], -1);
    if (f == 0)
        return 0;
    /* init_from_spawner's, its draws taken from the record */
    f->m_vert_accel = 0;
    f->m_terminal_velocity = -FX32_CONST(30);
    f->m_is_spawner = 0;
    f->m_spawner_id = sp->unique_id;
    f->m_prev_angle.y = rot.y;
    f->m_angle.y = rot.y;
    f->m_prev_pos = pos;
    f->m_state = d[5];
    f->m_horz_speed = (s32)coop_spawn_get_32(d + 22);
    f->m_speed.y = (s32)coop_spawn_get_32(d + 26);
    f->m_max_speed = (s32)coop_spawn_get_32(d + 30);
    f->m_trigger_dist = (s32)coop_spawn_get_32(d + 34);
    f->m_turn_speed = (s16)(d[38] | d[39] << 8);
    f->m_target_angle = (s16)(d[40] | d[41] << 8);
    f->m_state_timer = (s16)(d[42] | d[43] << 8);
    f->m_wander_timer = d[44];
    f->m_anm_model.curr_frame = (fx32)((u32)d[45] << 12);
    sp->m_num_fish++;
    return 1;
}
static int coop_spawn_bird_make(const u8 *d) {
    FxVec3 pos;
    Vector316 rot;
    daSBird_c *b, *l = (daSBird_c *)coop_spawn_find_object((s16)(d[6] | d[7] << 8), 343);
    if (l == 0 || l->actor_id_value != PROFILE_SBIRD || l->m_is_leader == 0)
        return 0;
    pos.x = (s32)coop_spawn_get_32(d + 14);
    pos.y = (s32)coop_spawn_get_32(d + 18);
    pos.z = (s32)coop_spawn_get_32(d + 22);
    rot.x = (s16)(d[8] | d[9] << 8);
    rot.y = (s16)(d[10] | d[11] << 8);
    rot.z = 0;
    b = (daSBird_c *)dActor_c::spawn(PROFILE_SBIRD, (u32)(d[2] | d[3] << 8), pos, &rot, (s8)d[4], -1);
    if (b == 0)
        return 0;
    /* init_resources made it a leader in state 0 and lifted it: a follower
       where and as the first one's was (attach_to_leader) */
    b->m_is_leader = 0;
    b->m_owner_id = l->unique_id;
    b->m_pos = pos;
    b->m_prev_pos = pos;
    b->m_prev_angle.x = rot.x;
    b->m_prev_angle.y = rot.y;
    b->m_angle.y = rot.y;
    b->m_angle.z = (s16)(d[12] | d[13] << 8);
    b->m_state = d[5];
    b->m_fly_speed = (s32)coop_spawn_get_32(d + 26);
    b->m_horz_speed = (s32)coop_spawn_get_32(d + 30);
    b->m_speed.y = (s32)coop_spawn_get_32(d + 34);
    b->m_anm_model.curr_frame = (fx32)((u32)d[38] << 12);
    if (b->m_state == 3)
        b->m_flags &= ~ACTOR_MFLAG_NO_FORCE_THINK; /* (as its take-off left it) */
    return 1;
}
static int coop_spawn_fly_make(const u8 *d) {
    FxVec3 pos;
    Vector316 rot;
    daBtfly_c *b;
    pos.x = (s32)coop_spawn_get_32(d + 16);
    pos.y = (s32)coop_spawn_get_32(d + 20);
    pos.z = (s32)coop_spawn_get_32(d + 24);
    rot.x = (s16)(d[8] | d[9] << 8);
    rot.y = (s16)(d[10] | d[11] << 8);
    rot.z = 0;
    b = (daBtfly_c *)dActor_c::spawn(PROFILE_BUTTERFLY, (u32)(d[2] | d[3] << 8), pos, &rot, (s8)d[4], -1);
    if (b == 0)
        return 0;
    /* init_resources's draws and state, then the first one's */
    b->m_prev_angle.x = rot.x;
    b->m_prev_angle.y = rot.y;
    b->m_angle.y = rot.y;
    b->m_state = d[5];
    b->m_kind = d[6];
    b->m_use_anim_model = d[7];
    b->m_wander_angle = (s16)(d[12] | d[13] << 8);
    b->m_flutter_phase = (u16)(d[14] | d[15] << 8);
    b->m_home_pos.x = (s32)coop_spawn_get_32(d + 28);
    b->m_home_pos.y = (s32)coop_spawn_get_32(d + 32);
    b->m_home_pos.z = (s32)coop_spawn_get_32(d + 36);
    b->m_prev_pos.x = (s32)coop_spawn_get_32(d + 40);
    b->m_prev_pos.y = (s32)coop_spawn_get_32(d + 44);
    b->m_prev_pos.z = (s32)coop_spawn_get_32(d + 48);
    b->m_horz_speed = (s32)coop_spawn_get_32(d + 52);
    b->m_state_timer = (s32)coop_spawn_get_32(d + 56);
    b->m_scale = (s32)coop_spawn_get_32(d + 60);
    b->m_anm_model.curr_frame = (fx32)coop_spawn_get_32(d + 64);
    if (b->m_state >= 6)
        b->m_flags &= ~ACTOR_MFLAG_NO_FORCE_THINK; /* (as state5 left it) */
    if (b->m_state == 7)
        b->set_ranges(FX32_CONST(50), FX32_CONST(50), 0x1000000, FX32_CONST(800)); /* (as update_transform left it) */
    return 1;
}
static int coop_spawn_ring_make(const u8 *d) {
    FxVec3 pos;
    Vector316 rot;
    daWater_Ring_c *w;
    u32 param = (u32)(d[2] | d[3] << 8), a, b;
    dActor_c *m = coop_spawn_find_object((s16)(d[6] | d[7] << 8), (param & U8_MAX) == 2 ? 245 : 226);
    if (m == 0)
        return 0;
    pos.x = (s32)coop_spawn_get_32(d + 10);
    pos.y = (s32)coop_spawn_get_32(d + 14);
    pos.z = (s32)coop_spawn_get_32(d + 18);
    a = coop_spawn_get_32(d + 34);
    b = coop_spawn_get_32(d + 38);
    rot.x = (s16)a;
    rot.y = (s16)(a >> 16);
    rot.z = (s16)b;
    w = (daWater_Ring_c *)dActor_c::spawn(PROFILE_WATER_RING, param, pos, &rot, (s8)d[4], -1);
    if (w == 0)
        return 0;
    /* init_resources's and init_state_active's, then the first one's */
    w->m_spawner = m;
    w->m_prev_pos = pos;
    w->m_prev_angle = rot;
    w->m_angle = rot;
    w->m_speed.x = (s32)coop_spawn_get_32(d + 22);
    w->m_speed.y = (s32)coop_spawn_get_32(d + 26);
    w->m_speed.z = (s32)coop_spawn_get_32(d + 30);
    w->m_prev_player_angle = (s16)(b >> 16);
    w->m_state_timer = (u16)coop_spawn_get_32(d + 42);
    w->m_wobble_phase = (s32)coop_spawn_get_32(d + 46);
    w->m_spin_phase = (s32)coop_spawn_get_32(d + 50);
    w->m_scale_base = (s32)coop_spawn_get_32(d + 54);
    w->m_scale.x = w->m_scale.y = w->m_scale.z = (s32)coop_spawn_get_32(d + 58);
    w->m_texture_transformer.speed = (fx32)coop_spawn_get_32(d + 62);
    w->m_texture_transformer.curr_frame = (fx32)((u32)d[66] << 12 | (u32)d[67] << 20);
    w->m_opacity = d[9];
    if (d[5] & 1)
        w->m_state = &s_passed_state; /* (its init done there: the timer and the maker's ring) */
    if (d[8] < 20) {
        u32 *l = m->actor_id_value == PROFILE_WATER_HAKIDASI ? ((daWater_Hakidasi_c *)m)->m_spawned_i_ds : (u32 *)((daManta_c *)m)->m_ring_i_ds;
        l[d[8]] = w->unique_id;
    }
    if (d[5] & 2) {
        if (m->actor_id_value == PROFILE_WATER_HAKIDASI)
            ((daWater_Hakidasi_c *)m)->m_passed_ring = w;
        else
            ((daManta_c *)m)->m_hit_ring = w;
    }
    return 1;
}
static int coop_spawn_rec_len(const u8 *d) {
    u16 id = (u16)(d[0] | d[1] << 8);
    return id == PROFILE_FISH ? COOP_SP_FREC : id == PROFILE_SBIRD ? COOP_SP_BREC : id == PROFILE_BUTTERFLY ? COOP_SP_TREC : id == PROFILE_WATER_RING ? COOP_SP_RREC : COOP_SP_REC;
}
static int coop_spawn_make(const u8 *d) {
    FxVec3 pos;
    Vector316 rot;
    dActor_c *a;
    daCoin_c *c;
    u16 aid = (u16)(d[0] | d[1] << 8);
    if (aid != PROFILE_COIN && aid != PROFILE_BLUE_COIN && aid != PROFILE_OBJ_MARIO_CAP)
        return 0; /* (only coins and respawned caps come this way) */
    pos.x = (s32)coop_spawn_get_32(d + 10);
    pos.y = (s32)coop_spawn_get_32(d + 14);
    pos.z = (s32)coop_spawn_get_32(d + 18);
    rot.x = rot.z = 0;
    rot.y = (s16)(d[8] | d[9] << 8);
    a = dActor_c::spawn(aid, (u32)(d[2] | d[3] << 8), pos, &rot, (s8)d[4], -1);
    if (a == 0)
        return 0;
    if (aid == PROFILE_OBJ_MARIO_CAP)
        return 1; /* (a cap: as cap.cpp taken makes it again) */
    c = (daCoin_c *)a;
    a->m_prev_angle.y = rot.y;
    c->m_disappear_timer = (u16)(d[6] | d[7] << 8);
    if (d[5] == 4) { /* it rested there: it rests here */
        c->m_behavior_type = 4;
        a->m_speed.x = a->m_speed.y = a->m_speed.z = 0;
        a->m_horz_speed = 0;
        a->m_vert_accel = 0;
    }
    return 1;
}
/* a section record in a chunk being applied (coop_transfer_take_data, both
   consoles at the same frame): its length, -1 if cut */
extern "C" int coop_spawn_take(const u8 *d, int len) {
    int n, i, rl, nc = 0, nb = 0, ns = 0;
    if (len < 4)
        return -1;
    n = d[3];
    for (rl = 4, i = 0; i < n; i++) {
        if (rl + 2 > len)
            return -1;
        rl += coop_spawn_rec_len(d + rl);
    }
    if (rl > len)
        return -1;
    if (d[2] & 1) {
        coop_spawn_purge(&nc, &nb);
        /* the random states too: from the meeting to here each world drew
           for what was its own (its fish), and every draw after follows */
        g_actor_rng = COOP_ACTOR_SEED;
        g_minigame_rng = COOP_MINIGAME_RNG_SEED;
    }
    for (rl = 4, i = 0; i < n; i++) {
        u16 id = (u16)(d[rl] | d[rl + 1] << 8);
        ns += id == PROFILE_FISH   ? coop_spawn_fish_make(d + rl)
              : id == PROFILE_SBIRD ? coop_spawn_bird_make(d + rl)
              : id == PROFILE_BUTTERFLY ? coop_spawn_fly_make(d + rl)
              : id == PROFILE_WATER_RING  ? coop_spawn_ring_make(d + rl)
                            : coop_spawn_make(d + rl);
        rl += coop_spawn_rec_len(d + rl);
    }
    coop_log(145, nc, nb, ns * 1000 + s_spawn_lost); /* coins purged, balls*100+bombs purged, spawned*1000+left out */
    if (ns != n)
        coop_log(149, n, ns, (int)(d[4] | d[5] << 8)); /* records, made, the first one's kind */
    return rl;
}
#endif /* !COOP_NOLS */
