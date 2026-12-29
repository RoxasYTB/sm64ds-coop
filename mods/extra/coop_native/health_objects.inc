/* coop_native.cpp's part: health, the objects' states, silver stars, the control part. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- Health, owner-authoritative ----
   g_player_health is by m_player_no: [0] ours, [1] our run of the other. Each
   console's own is the truth for its copy over there: it rides in blob byte
   74 as 1 + health / 16 (0: none yet; health moves by 0x80/0x100), once it
   has held still 20 frames (the regen at the water's surface would renew
   the blob as fast as it can travel). */
#define COOP_HP_HOLD 150 /* frames both must hold still, differing, before the copy takes its owner's */
static struct {
    s16 seen; s32 seenAt; u8 out; /* ours: last value, since when, as sent */
} s_health; /* (each copy's: its CoopBlobPeer, hpCur..) */
static u8 coop_health_out(void) {
    s16 h = g_player_health[0];
    if (h != s_health.seen) {
        s_health.seen = h;
        s_health.seenAt = g_global_timer;
    } else if (s_health.out == 0 || g_global_timer - s_health.seenAt >= 20) {
        s_health.out = (u8)(1 + ((u16)h >> 4)); /* 0..0x880: 1..0x89 */
    }
    return s_health.out;
}
static s16 coop_health_in(u8 v) { return (s16)((s32)(v - 1) << 4); }
/* The meeting (coop_sync_spawn, frame COOP_LS_MEET): the copy starts at its
   owner's, else full; never dead (a dying owner's console plays its own death). */
static void coop_health_spawn(int slot) { /* (the blob: coop_blob_1's) */
    s16 h = 2176;
    CoopBlobPeer *pb = coop_blob_1();
    if (g_players[slot] == 0)
        return;
    if (coop_blob_ready() && pb->have[74] != 0)
        h = coop_health_in(pb->have[74]);
    if (h <= 0)
        h = 256;
    coop_log(70, s_sync.F, g_player_health[slot], h);
    g_player_health[slot] = h;
    pb->hpCur = pb->hpWant = h;
    pb->hpAt = s_sync.F;
}
/* Every session frame: a damage or a heal only this world gave the copy (or
   missed) is undone, once neither side has moved for COOP_HP_HOLD frames
   (a real change happens on both sides at the same lockstep frame; the blob
   only says so ~1-2 s later). Slot 0 is never touched; no kill from here. */
static void coop_health_step_of(int slot, s32 F) { /* (the blob: coop_blob_1's) */
    s16 cur, want;
    CoopBlobPeer *pb = coop_blob_1();
    if (g_players[slot] == 0 || F <= COOP_LS_MEET || !coop_blob_ready() || pb->have[74] == 0)
        return;
    cur = g_player_health[slot];
    want = coop_health_in(pb->have[74]);
    if (cur != pb->hpCur || want != pb->hpWant) {
        pb->hpCur = cur;
        pb->hpWant = want;
        pb->hpAt = F;
        return;
    }
    if (cur == want || want <= 0 || (u32)(F - pb->hpAt) < COOP_HP_HOLD)
        return; /* (unsigned: a hold begun before a member's join, the session's frame back to 0 since, is over) */
    g_player_health[slot] = want;
    pb->hpCur = want;
    pb->hpAt = F;
    if ((pb->hpN++ & 7) == 0 || cur <= 0)
        coop_log(71, F, cur, want);
}
static void coop_health_step(s32 F) {
    int k;
    if (!s_four) {
        coop_health_step_of(1, F);
        return;
    }
    for (k = 0; k < s_sync.nm; k++) {
        coop_blob_for(s_sync.m[k].aid);
        coop_health_step_of(s_sync.m[k].slot, F);
    }
    coop_blob_for(-1);
}

/* Object states the death table does not hold: how far a post or a
   signpost is pounded, the Chain Chomp broken out. Blob bytes 75..92: COOP_OBJ_N records of a
   u16, the object's death id (9 bits) | its state (7 bits, 0: none) << 9,
   sorted by id, the lowest kept. A state only goes up during a visit: the
   other's is applied here when it is further (never its side effects: no
   coins, no cutscene), at the meeting at once, later only once it has
   stayed one tick (a session runs the same pounds on both consoles). */
#include "game/actors/object/stump.h"
#include "game/actors/object/chain_chomp_fence.h"
#include "game/actors/enemy/chain_chomp.h"
#include "game/actors/enemy/spindrift.h" /* (boss_arena.inc's coop_gone_apply) */
#include "game/actors/object/sign_post.h"
#define COOP_OBJ_AT 75
#define COOP_OBJ_N 9
#define COOP_OBJ_ID          0x1ff /* a record: the death id, its state above */
#define COOP_OBJ_STATE_SHIFT 9
static struct {
    u16 mine[COOP_OBJ_N]; /* ours, scanned every 8 frames */
    u16 prev[COOP_OBJ_N]; /* the other's, at the last tick */
    u8 scanT, t, full;
} s_object;
/* The chomp's own post: the one PILE it spawns (no death id), m_busy set. */
static daObjPile_c *coop_chomp_stump(void) {
    dActor_c *a;
    for (a = dActor_c::find_with_actor_id(PROFILE_PILE, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_PILE, a))
        if (((daObjPile_c *)a)->m_busy && !a->should_be_killed)
            return (daObjPile_c *)a;
    return 0;
}
static int coop_pile_pounds(const daObjPile_c *p) {
    return p == 0 || p->m_steps_left >= 3 ? 0 : 3 - p->m_steps_left;
}
/* Sink a post to `pounds` (1..3) as Sink does, without its coins (given
   over there) or its KINOKO_TAG notice (the tags are in the death table). */
static void coop_pile_sink(daObjPile_c *p, int pounds) {
    int left = pounds >= 3 ? 0 : 3 - pounds;
    if (p == 0 || left >= p->m_steps_left)
        return;
    p->m_pos.y -= (p->m_steps_left - left) * FX32_CONST(60);
    p->m_steps_left = (u8)left;
    p->update_model_pos_and_rot_y();
    p->update_clsn_pos_and_rot();
    if (left == 0)
        p->track_in_death_table(); /* no coins from it here either */
}
/* A signpost's pounds, 1..2, while it stands where it was (not hidden,
   carried, thrown or breaking). It stands back up by itself once off screen
   with every player far (Behavior): then it is 0 again, on that console. */
static int coop_sign_pounds(const daObjTatefuda_c *s) {
    if (s->m_hidden || s->m_break_timer || (u32)s->m_state > daObjTatefuda_c::STATE_TALK || s->m_pounds_left >= 2)
        return 0;
    return 2 - s->m_pounds_left;
}
/* Sink it to `pounds` as on_ground_pounded does, without its sound. Not one
   that would stand back up at once here (off screen, every player far): that
   is also the one that just did, the other's record not caught up yet. */
static void coop_sign_sink(daObjTatefuda_c *s, int pounds) {
    int left = pounds >= 2 ? 0 : 2 - pounds;
    if (s->m_hidden || s->m_break_timer || s->m_state != daObjTatefuda_c::STATE_IDLE || left >= s->m_pounds_left)
        return;
    if ((s->m_flags & 8) && s->dist_to_c_player() > FX32_CONST(2000))
        return;
    s->m_pos.y -= (s->m_pounds_left - left) * FX32_CONST(45);
    s->m_pounds_left = (u8)left;
    s->update_model_pos_and_rot_y();
    s->update_clsn_pos_and_rot();
    s->m_respawn_delay = 30;
}
/* An object's state, 0 when it is as it spawned. */
static int coop_object_state(dActor_c *a) {
    switch (a->actor_id_value) {
    case 27: /* PILE: pounds, 1..3 (the chomp's own goes with its fence) */
        return ((daObjPile_c *)a)->m_busy ? 0 : coop_pile_pounds((daObjPile_c *)a);
    case 41: /* WANWAN_SHUTTER: its chomp's post pounds, 7 once the chomp broke out */
        if (((daObjWanwanShutter_c *)a)->m_disabled)
            return 7;
        return coop_pile_pounds(coop_chomp_stump());
    case 184: /* TATEFUDA: a signpost's pounds, 1..2 */
        return coop_sign_pounds((daObjTatefuda_c *)a);
    }
    return 0;
}
/* Bring an object to state v (further than its own). */
static void coop_object_set(dActor_c *a, int v) {
    switch (a->actor_id_value) {
    case 27:
        if (!((daObjPile_c *)a)->m_busy)
            coop_pile_sink((daObjPile_c *)a, v);
        return;
    case 41: {
        daObjWanwanShutter_c *f = (daObjWanwanShutter_c *)a;
        daWanwan_c *w = (daWanwan_c *)dActor_c::find_with_actor_id(PROFILE_WANWAN, 0);
        if (w != 0 && w->should_be_killed)
            w = 0;
        if (v != 7 || (w != 0 && w->m_state == 3)) {
            /* not out over there (the last pound is capped by the caller), or
               ours breaks out now: its cutscene ends it here */
            coop_pile_sink(coop_chomp_stump(), v & 3);
            return;
        }
        if (w != 0)
            w->mark_for_destruction(); /* gone over there: no release cutscene here */
        if (!f->m_disabled) {
            f->m_disabled = 1; /* Break() without its sound, particles and dust */
            if (f->m_mesh_collider.is_enabled())
                f->m_mesh_collider.disable();
        }
        coop_pile_sink(coop_chomp_stump(), 3);
        return;
    }
    case 184:
        coop_sign_sink((daObjTatefuda_c *)a, v);
        return;
    }
}
static void coop_object_fill(u8 *b) {
    int i;
    if (s_object.scanT == 0) {
        u16 r[COOP_OBJ_N + 1];
        int n = 0, j;
        dActor_c *a = coop_my_level() != COOP_NO_LEVEL ? dActor_c::next_after(0) : 0; /* the loop changes no level */
        for (; a != 0; a = dActor_c::next_after(a)) {
            int v;
            u16 rec;
            u32 id = a->actor_id_value; /* (first: its line holds should_be_killed too, m_death_table_id's misses) */
            if ((id != PROFILE_PILE && id != PROFILE_WANWAN_SHUTTER && id != PROFILE_TATEFUDA) || a->should_be_killed ||
                a->m_death_table_id < 0 || a->m_death_table_id >= 512)
                continue;
            v = coop_object_state(a);
            if (v == 0)
                continue;
            rec = (u16)(a->m_death_table_id | v << COOP_OBJ_STATE_SHIFT);
            for (j = n; j > 0 && (r[j - 1] & COOP_OBJ_ID) > (rec & COOP_OBJ_ID); j--)
                r[j] = r[j - 1];
            r[j] = rec;
            if (n < COOP_OBJ_N)
                n++;
            else if (!s_object.full) {
                s_object.full = 1;
                coop_log(65, r[COOP_OBJ_N] & COOP_OBJ_ID, r[COOP_OBJ_N] >> COOP_OBJ_STATE_SHIFT, a->actor_id_value); /* full: the highest id left out */
            }
        }
        if (n < COOP_OBJ_N)
            s_object.full = 0;
        for (i = 0; i < COOP_OBJ_N; i++)
            s_object.mine[i] = i < n ? r[i] : 0;
    }
    s_object.scanT = (u8)((s_object.scanT + 1) & 7);
    for (i = 0; i < COOP_OBJ_N; i++) {
        b[COOP_OBJ_AT + i * 2] = (u8)s_object.mine[i];
        b[COOP_OBJ_AT + i * 2 + 1] = (u8)(s_object.mine[i] >> 8);
    }
}
static u16 coop_object_rec(int i) {
    return (u16)(coop_blob_1()->have[COOP_OBJ_AT + i * 2] | coop_blob_1()->have[COOP_OBJ_AT + i * 2 + 1] << 8);
}
/* Many ids at once (a meeting, a blob tick): from the 4th lookup of a batch
   one walk fills an id table instead of a coop_find_object walk each. The same
   answer: the first live one in list order; one marked since (this batch's
   own kills) goes to coop_find_object, a spawn since (the root id moved) walks
   again. A batch starts with s_by_id_n = 0 (coop_share_step, coop_meet_sync): a
   table never outlives it (deletions free its actors between frames). */
/* (in the DTCM, include/coop.h: zero-wait, and its 2 KB of main RAM given back to
   the heap. The stack's lowest point is 2,448 bytes above its end (sync_state.inc's
   map), and each batch fills it before it reads it: between batches it holds nothing) */
typedef dActor_c *CoopById[512];
#define s_by_id (*(CoopById *)COOP_DTCM_BYID)
typedef char CoopByIdFits[sizeof(CoopById) == COOP_DTCM_BYID_SIZE ? 1 : -1];
static u32 s_by_id_u; /* fBase_c::m_root_unique_id at the walk */
static int s_by_id_n; /* lookups this batch */
static dActor_c *coop_object_by_id(int id) {
    dActor_c *a;
    if (++s_by_id_n < 4 || (u32)id >= 512)
        return coop_find_object(id);
    if (s_by_id_n == 4 || s_by_id_u != fBase_c::m_root_unique_id) {
        MI_CpuClear32(s_by_id, sizeof(s_by_id));
        s_by_id_u = fBase_c::m_root_unique_id;
        for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
            if ((u32)a->m_death_table_id < 512 && a->actor_id_value != PROFILE_PLAYER && !a->should_be_killed && s_by_id[a->m_death_table_id] == 0)
                s_by_id[a->m_death_table_id] = a; /* the first in list order, as coop_find_object */
    }
    a = s_by_id[id];
    return a != 0 && a->should_be_killed ? coop_find_object(id) : a;
}
/* The other's records here; with `prev`, only what it already had at the
   last tick (and not further than it was then). */
static void coop_object_apply(const u16 *prev) {
    int i, k;
    for (i = 0; i < COOP_OBJ_N; i++) {
        u16 rec = coop_object_rec(i);
        int id = rec & COOP_OBJ_ID, v = rec >> COOP_OBJ_STATE_SHIFT;
        dActor_c *a;
        if (v == 0)
            continue;
        if (prev != 0) {
            for (k = 0; k < COOP_OBJ_N && (prev[k] == 0 || (prev[k] & COOP_OBJ_ID) != id); k++)
                ;
            if (k == COOP_OBJ_N)
                continue;
            if ((prev[k] >> 9) < v)
                v = prev[k] >> 9;
        }
        a = coop_object_by_id(id);
        if (a == 0)
            continue;
        if (a->actor_id_value == PROFILE_WANWAN_SHUTTER && v == 3)
            v = 2; /* the chomp's last pound starts its cutscene: that one is the player's own */
        if (coop_object_state(a) >= v)
            continue;
        coop_log(64, id, a->actor_id_value, v * 10 + coop_object_state(a));
        coop_object_set(a, v);
    }
}
/* From coop_share_step, the peer's blob held and in our level. */
static void coop_object_step(int first) {
    int i;
    if (first)
        coop_object_apply(0);
    else if (++s_object.t >= 45)
        coop_object_apply(s_object.prev);
    else
        return;
    s_object.t = 0;
    for (i = 0; i < COOP_OBJ_N; i++)
        s_object.prev[i] = coop_object_rec(i);
}

/* Silver stars an actor spawns have no death id (-1): taking one sets no
   gone bit. A level-object silver star has its own (gone bits do it), and so
   do a Goomba's and a block's (the carrier dies or breaks: gone over there,
   nothing spawns here), but a Jango (its star, held or dropped) and a
   daWanwan2_c (its chain end's) stay: one taken over there is still carried
   here. So each such star is keyed by its carrier's death id (the nearest
   carrier when it spawns: a Jango spawns its star where it stands, so
   only on its spot; a daWanwan2_c at its short chain's end, param 0, 1500
   units at most) and, once
   in its collect states, sets the carrier's mirror bit 511 - id in the death
   table row (the levels hold far fewer than 256 objects: no real id there),
   which the blob shares like any gone bit. A star whose carrier's bit is set
   and that is not being taken here goes; a Jango is left empty-handed (as
   over there after it dropped it; a daWanwan2_c latches on its own).
   A player's dropped silver star (param 0x10, over its head) is nobody's:
   keyed to a Klepto flying by, it went as soon as that Klepto's star was
   taken, and taking it back took Klepto's star away (issue #40). */
#include "game/actors/enemy/klepto_condor.h"
#define COOP_SLV_N 8
static struct { u32 uid; s16 src; } s_silver[COOP_SLV_N];
static int coop_silver_bit(int src, int set) {
    u32 *row = coop_gone_row();
    int b = 511 - src;
    if (set)
        row[b >> 5] |= 1u << (b & 31);
    return (int)((row[b >> 5] >> (b & 31)) & 1);
}
static void coop_silver_tag(dActor_c *o) {
    dActor_c *a, *best = 0;
    u32 bd = U32_MAX;
    int i, k = 0;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        u32 d;
        if ((a->actor_id_value != PROFILE_JANGO && a->actor_id_value != PROFILE_WANWAN2) || a->m_death_table_id < 0 || a->m_death_table_id >= 256)
            continue; /* JANGO, WANWAN2 */
        if (a->actor_id_value == PROFILE_WANWAN2 && o->create_param != 0)
            continue; /* its chain end's star has param 0 */
        d = (u32)coop_sync_abs((a->m_pos.x - o->m_pos.x) >> 12) + (u32)coop_sync_abs((a->m_pos.y - o->m_pos.y) >> 12) +
            (u32)coop_sync_abs((a->m_pos.z - o->m_pos.z) >> 12);
        if (a->actor_id_value == PROFILE_JANGO && d > 8)
            continue; /* a Jango's star spawns on its own position */
        if (d < bd) {
            bd = d;
            best = a;
        }
    }
    if (best == 0 || bd > 1500)
        return; /* none near: not a carrier's (a Yoshi egg's, say) */
    for (i = 0; i < COOP_SLV_N; i++)
        if (s_silver[i].uid == 0 || dActor_c::find_with_id(s_silver[i].uid) == 0) {
            k = i;
            break;
        }
    s_silver[k].uid = o->unique_id;
    s_silver[k].src = best->m_death_table_id;
    coop_log(68, best->m_death_table_id, best->actor_id_value, (int)bd);
}
static void coop_silver_step(void) {
    int i;
    for (i = 0; i < COOP_SLV_N; i++) {
        daStar_c *s;
        dActor_c *c;
        s32 st;
        if (s_silver[i].uid == 0)
            continue;
        s = (daStar_c *)dActor_c::find_with_id(s_silver[i].uid);
        if (s == 0 || s->actor_id_value != PROFILE_SILVER_STAR) {
            s_silver[i].uid = 0; /* gone (a new level: its ids are new too) */
            continue;
        }
        if (s->should_be_killed)
            continue;
        st = s->m_state;
        if (st == daStar_c::STATE_COLLECT_BEGIN || st == daStar_c::STATE_COLLECT_HOLD ||
            st == daStar_c::STATE_COLLECT_TALK || st == daStar_c::STATE_SPIN_AND_END) {
            if (!coop_silver_bit(s_silver[i].src, 0)) {
                coop_silver_bit(s_silver[i].src, 1);
                coop_log(69, s_silver[i].src, 1, st);
            }
            continue;
        }
        if (!coop_silver_bit(s_silver[i].src, 0))
            continue;
        c = coop_find_object(s_silver[i].src); /* taken over there: here it goes too */
        if (c != 0 && c->actor_id_value == PROFILE_JANGO && ((daJango_c *)c)->m_held_actor_id == (s32)s->unique_id) {
            ((daJango_c *)c)->m_held_actor_id = 0; /* no release sound, no circling */
            ((daJango_c *)c)->m_carried_item = 0; /* CARRIES_NO_STAR, as after its drop */
        }
        coop_log(69, s_silver[i].src, 0, st);
        s->mark_for_destruction();
        s_silver[i].uid = 0;
    }
}

static void coop_blob_fill(u8 *b) {
    u32 *row = coop_gone_row();
    int i;
    coop_silver_step(); /* before the row goes out: a star taken here is in it */
    b[0] = (u8)coop_my_level();
    b[1] = (u8)g_num_coins[0];
    b[2] = (u8)((u16)g_num_coins[0] >> 8);
    b[3] = (u8)g_num_red_coins[0];
    b[4] = (u8)g_num_stage_stars[0];
    b[5] = g_current_star_id;
    for (i = 0; i < 4; i++)
        b[6 + i] = (u8)((u32)s_event_flags >> (i * 8));
    for (i = 0; i < 64; i++)
        b[10 + i] = (u8)(row[i >> 2] >> ((i & 3) * 8));
    b[74] = coop_health_out();
    coop_object_fill(b); /* b[75..92] */
}
/* The other's control part (echoH part 31, or a whole blob's). A held blob
   stays good through its newer versions (coins, health: the newer comes
   whole in a packet or two), not through a level change of the other's. */
static void coop_blob_control_in(CoopBlobPeer *pb, u32 g) {
    u8 lv = (u8)(g >> 8);
    if (pb->pCtl && lv != pb->pLevel)
        pb->haveOk = 0; /* it left, or came: its blob from before is not this visit's */
    pb->pLevel = lv;
    pb->pVer = (u8)((g >> 16) & 7);
    pb->pHeld = (u8)((g >> 19) & 7);
    pb->pHeldOk = (u8)((g >> 22) & 1);
    pb->pMeet = (u8)((g >> 23) & 1);
    pb->pStar = (u8)((g >> 24) & 15);
    pb->pNextA = (u8)((g >> 28) & 7);
    pb->pBossGo = (u8)(g >> 31);
    pb->pDdd = (u8)(g & 7); /* (x172) */
    pb->pCtl = 1;
    pb->ctlAge = 0;
    if (pb->pVer != pb->rxVer)
        pb->rxHave = 0;
    if (s_blob.cool && pb->pLevel != s_blob.coolLevel)
        s_blob.cool = 0; /* it moved: a meeting may be tried again */
}
/* the whole blob the wireless interrupt took (coop_on_port_recv_x) */
static void coop_blob_take(void) {
    CoopBlobPacket k;
    OSIntrMode e;
    if (!s_blob_packet_new)
        return;
    e = OS_DisableInterrupts();
    coop_copy(&s_blob_packet, &k, sizeof(k));
    s_blob_packet_new = 0;
    OS_RestoreInterrupts(e);
    coop_blob_control_in(coop_blob_1(), k.ctl);
    coop_copy(k.d, coop_blob_1()->have, sizeof(coop_blob_1()->have));
    coop_blob_1()->haveVer = k.ver;
    coop_blob_1()->haveOk = 1;
}
static int coop_blob_ok(void) { /* a whole blob of the other's is held (maybe a version old) */
    return coop_blob_1()->haveOk && coop_blob_1()->pCtl;
}
/* ...and it is for this level. The one a packet just brought counts at once:
   at the meeting's frame (coop_meet_sync) the packet that gave the other's
   input for it gave its blob too (frames 0..MF: no transfer in the bulk),
   so both consoles agree to apply them. */
static int coop_blob_ready(void) {
    if (s_four && s_blob_current == 0 && s_sync.phase != 0 && s_sync.nm > 0) { /* (a session's: every member's) */
        int k, ok = 1;
        for (k = 0; k < s_sync.nm && ok; k++) {
            coop_blob_for(s_sync.m[k].aid);
            ok = coop_blob_ready();
        }
        coop_blob_for(-1);
        return ok;
    }
    coop_blob_take();
    return coop_blob_ok() && coop_blob_1()->have[0] == (u8)g_current_sublevel && g_current_sublevel >= 0;
}
/* In a course, the other plays the same star (other stars: other objects). */
static int coop_same_star(void) {
#if COOP_NOLS
    const CoopBlobPeer *pb = coop_blob_1();
    if (coop_in_course() && pb->pCtl && pb->ctlAge <= 30 && pb->pStar != 0)
        return pb->pStar - 1 == g_current_star_id; /* (its control part first: coop_star_of) */
#endif
    return !coop_in_course() || coop_blob_1()->have[5] == g_current_star_id;
}
static u32 coop_have_word(int w) {
    const u8 *d = &coop_blob_1()->have[10 + w * 4];
    return (u32)d[0] | (u32)d[1] << 8 | (u32)d[2] << 16 | (u32)d[3] << 24;
}
/* Our player still in its level entrance (st_level_enter, the fall or the
   pipe in): no copy of it could follow it there (a held copy, placed from
   its truths: what the world does with it differs between consoles, the
   rooms' culling, a boss's intro, a coin), so the session waits till it
   stands in the level. */
extern daPly_c::MachineState st_level_enter; /* st_level_enter */
static int coop_entering(void) {
    daPly_c *p = g_players[0];
    return p != 0 && p->is_state_entering_level();
}
/* This console could start a session now (alone in a level, free). */
static int coop_boss_on(void);
#if !COOP_NOLS || COOP_LOG /* (boss_arena.inc) */
static int coop_boss_fight(void);
#endif
/* (no lockstep: a box open, a boss's music, an arena's fight begun stop no
   meeting. Each was the world transfer's: the newcomer's world was put over
   by the source's, a box's talker or a boss's fight in it lost. With none,
   each console's player and boss go on as they were; the boss's package
   brings its copies together. Kept, they cut the world for a whole fight:
   Wiggler's intro opens as the players land in his room, his music after it,
   no frame free to meet (B2); in an arena, a pair taking a third whose intro
   had opened waited for it, broke at F 90 and could meet no more, its own
   intro open by then: two sessions in one level (B4, level 49). The talk
   open at the meeting waits for its own box: coop_sync_reset. Our player in
   its level entrance neither: no copy is placed from its truths, its records
   place it, the fall or the pipe in too. Kept, a console met at its level's
   first frame and its entrance began the next: its start broke (log 240 n 0),
   the others waited for it 45 frames, all cooled 180 (level 49 in 4P: each
   alone 7 s).) */
static int coop_can_meet(void) {
    /* (B 29/12, x120, QA's LOTCHECK 9.1) no lockstep: our pause menu open stops no meeting either. A session's pause
       stands our player still, untouchable, the world on behind the menu (actor_fixes.inc, before_behavior); a newcomer
       waited for our menu's close, each alone: in Bowser's arena, our player not on its screen 8 s, both sessions' net
       caught at 10 s (QA's boss-pause, 2 out of 2) */
    return coop_native() && s_sync.phase == 0 && coop_my_level() != COOP_NO_LEVEL && !s_blob.cool &&
           coop_my_level() != s_no_room_level && !coop_intro_due()
#if !COOP_NOLS
           && !g_game_paused && !coop_entering() && !g_msg_box_open && !coop_boss_on() && !coop_boss_fight()
#endif
        ;
}
#if COOP_LOG
/* (log 169 why 1) which of coop_can_meet's tests fail: 1 not native, 2 no
   level, 4 paused, 8 a message box, 16 cool, 32 a boss (layer 3 music),
   64 no room here, 128 entering, 256 a boss fight begun here (ours or
   another's), 512 the opening; + phase * 1000 */
static int coop_can_meet_why(void) {
    return (coop_native() ? 0 : 1) | (coop_my_level() != COOP_NO_LEVEL ? 0 : 2) | (g_game_paused ? 4 : 0) | (g_msg_box_open ? 8 : 0) |
           (s_blob.cool ? 16 : 0) | (coop_boss_on() ? 32 : 0) | (coop_my_level() != s_no_room_level ? 0 : 64) | (coop_entering() ? 128 : 0) |
           (coop_boss_fight() ? 256 : 0) | (coop_intro_due() ? 512 : 0) | s_sync.phase * 1000;
}
#endif
static u32 coop_boss_control(void);
static void coop_meet_cool(void) {
    s_blob.cool = 180; /* 3 s */
    s_blob.coolLevel = coop_blob_1()->pLevel;
}
#if COOP_NOLS
static u8 s_ddd_out; /* (x172) our control part's bits 0-2: DDD's package frame's (below), read in no other level */
#endif
static u32 coop_blob_control(void) {
    int meet = s_sync.phase == 0 ? coop_can_meet() : s_sync.F <= COOP_LS_MEET;
    return 31u << 3 | (u32)coop_my_level() << 8 | (u32)s_blob.meVer << 16 | (u32)coop_blob_1()->haveVer << 19 |
           (u32)(coop_blob_1()->haveOk != 0) << 22 | (u32)(meet != 0) << 23 |
           (u32)((g_current_star_id + 1) & 15) << 24 | (u32)coop_boss_control() << 28
#if COOP_NOLS
           | s_ddd_out /* (x172: bits 0-2, free in part 31) */
#endif
           ;
}
#if COOP_NOLS
/* (x172, coordinator 29/12) Dire, Dire Docks' sub. Its actors (the sub, its shutter, the Bill Blaster on its deck, the
   poles that rise once it left) read file_flags & 0x204 (Bowser in the Fire Sea beaten) in their init alone, and so
   does the minimap (minimap.cpp's DDD tiles). Those flags reach every console of the room as soon as one has them
   (coop_flags.cpp): one who stayed in DDD keeps the sub it loaded before the victory, one who comes in after it makes
   the poles. Two docks. The one who comes takes the level as it is: those actors, and the minimap made after them,
   read the state that its level's authority loaded (else the one all its members there say, else ours), told in our
   control part's bits 0-2 (part 31's: a data part's version field there, never read; out of DDD they mean nothing,
   its level not 18). Our own flags are back at the next frame (coop_lv18_ddd_frame, DDD's Skeeters' package frame:
   the minimap, a dBase_c, is made last). */
#define COOP_DDD_FLAGS 0x204u /* (OBJ_WL_SUBMARINE_SAVE_FLAGS, the readable decomp's submarine.cpp) */
#define COOP_DDD_POLES 89     /* (g_profile_wl_polelift's id, dock_pole.cpp; profile_ids.h has no name for it): 89 to 91,
                                 PROFILE_WL_SUBMARINE 90, PROFILE_WL_KOOPA_SHUTTER 91 */
#define COOP_DDD_SUB 1        /* the sub there */
#define COOP_DDD_SAID 2       /* (bit 0 said: in DDD, those actors made) */
#define COOP_DDD_AUTH 4       /* (said by its level's authority) */
extern "C" int coop_world_am_authority(void);
#pragma section coop_lv18 begin
static u8 s_ddd_mine, s_ddd_pick, s_ddd_hold; /* (DDD's overlay bss: 0 at each load) our bits; 0 ours, 1 no sub, 2 the sub */
static u16 s_ddd_old;                          /* our own flags & COOP_DDD_FLAGS while held */
/* the state DDD's members on our star loaded: its authority's, else the one they all say; -1 none (ours) */
static int coop_lv18_ddd_theirs(void) {
    const CoopRuntime *rt = COOP_RT;
    int a, me = coop_get_local_aid() & (COOP_MAX_PLAYERS - 1), r = -1;
    for (a = 0; rt != 0 && a < COOP_MAX_PLAYERS; a++) {
        const CoopBlobPeer *pb = &s_blob_p[a];
        int s = pb->pDdd & COOP_DDD_SUB;
        if (a == me || !(rt->connectedMask >> a & 1) || !pb->pCtl || pb->ctlAge > 30 || pb->pLevel != SUBLEVEL_WATER_LAND ||
            pb->pStar - 1 != g_current_star_id || !(pb->pDdd & COOP_DDD_SAID))
            continue;
        if (pb->pDdd & COOP_DDD_AUTH)
            return s;
        r = r < 0 || r == s ? s : 2; /* (2: two of them differ) */
    }
    return r > 1 ? -1 : r;
}
/* (coop_before_init) one of them before its init: the state picked at the first, held for each */
extern "C" void coop_lv18_ddd_init(dActor_c *a) {
    u32 *f = &g_save_block.file.file_flags;
    u16 p = a->actor_id_value;
    if (p != PROFILE_BK_KILLER_DAI && (u16)(p - COOP_DDD_POLES) >= 3u)
        return;
    if (s_ddd_mine == 0) {
        int s = coop_lv18_ddd_theirs();
        s_ddd_pick = (u8)(s + 1);
        s_ddd_mine = (u8)(COOP_DDD_SAID | (s >= 0 ? s : (*f & COOP_DDD_FLAGS) == 0));
    }
    if (s_ddd_pick != 0 && !s_ddd_hold) {
        s_ddd_old = (u16)(*f & COOP_DDD_FLAGS);
        s_ddd_hold = 1;
        *f = s_ddd_pick == 2 ? *f & ~COOP_DDD_FLAGS : *f | COOP_DDD_FLAGS;
    }
}
/* (DDD's package frame, each frame before our record: coop_cannon.cpp's coop_lv18_mnb) our own flags back, our bits */
extern "C" void coop_lv18_ddd_frame(void) {
    if (s_ddd_hold) {
        s_ddd_hold = 0;
        g_save_block.file.file_flags = (g_save_block.file.file_flags & ~COOP_DDD_FLAGS) | s_ddd_old;
    }
    s_ddd_out = (u8)(s_ddd_mine == 0 ? 0 : s_ddd_mine | (coop_world_am_authority() ? COOP_DDD_AUTH : 0));
}
#pragma section coop_lv18 end
#endif
