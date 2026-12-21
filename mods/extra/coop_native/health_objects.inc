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
} sHp; /* (each copy's: its CoopBlPeer, hpCur..) */
static u8 Coop_HpOut(void) {
    s16 h = g_player_health[0];
    if (h != sHp.seen) {
        sHp.seen = h;
        sHp.seenAt = g_global_timer;
    } else if (sHp.out == 0 || g_global_timer - sHp.seenAt >= 20) {
        sHp.out = (u8)(1 + ((u16)h >> 4)); /* 0..0x880: 1..0x89 */
    }
    return sHp.out;
}
static s16 Coop_HpIn(u8 v) { return (s16)((s32)(v - 1) << 4); }
/* The meeting (Coop_NsSpawn, frame COOP_LS_MEET): the copy starts at its
   owner's, else full; never dead (a dying owner's console plays its own death). */
static void Coop_HpSpawn(int slot) { /* (the blob: Coop_Bl1's) */
    s16 h = 2176;
    CoopBlPeer *pb = Coop_Bl1();
    if (g_players[slot] == 0)
        return;
    if (Coop_BlobReady() && pb->have[74] != 0)
        h = Coop_HpIn(pb->have[74]);
    if (h <= 0)
        h = 256;
    Coop_Log(70, sNs.F, g_player_health[slot], h);
    g_player_health[slot] = h;
    pb->hpCur = pb->hpWant = h;
    pb->hpAt = sNs.F;
}
/* Every session frame: a damage or a heal only this world gave the copy (or
   missed) is undone, once neither side has moved for COOP_HP_HOLD frames
   (a real change happens on both sides at the same lockstep frame; the blob
   only says so ~1-2 s later). Slot 0 is never touched; no kill from here. */
static void Coop_HpStepOf(int slot, s32 F) { /* (the blob: Coop_Bl1's) */
    s16 cur, want;
    CoopBlPeer *pb = Coop_Bl1();
    if (g_players[slot] == 0 || F <= COOP_LS_MEET || !Coop_BlobReady() || pb->have[74] == 0)
        return;
    cur = g_player_health[slot];
    want = Coop_HpIn(pb->have[74]);
    if (cur != pb->hpCur || want != pb->hpWant) {
        pb->hpCur = cur;
        pb->hpWant = want;
        pb->hpAt = F;
        return;
    }
    if (cur == want || want <= 0 || F - pb->hpAt < COOP_HP_HOLD)
        return;
    g_player_health[slot] = want;
    pb->hpCur = want;
    pb->hpAt = F;
    if ((pb->hpN++ & 7) == 0 || cur <= 0)
        Coop_Log(71, F, cur, want);
}
static void Coop_HpStep(s32 F) {
    int k;
    if (!sFour) {
        Coop_HpStepOf(1, F);
        return;
    }
    for (k = 0; k < sNs.nm; k++) {
        Coop_BlFor(sNs.m[k].aid);
        Coop_HpStepOf(sNs.m[k].slot, F);
    }
    Coop_BlFor(-1);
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
#include "game/actors/object/sign_post.h"
#define COOP_OBJ_AT 75
#define COOP_OBJ_N 9
static struct {
    u16 mine[COOP_OBJ_N]; /* ours, scanned every 8 frames */
    u16 prev[COOP_OBJ_N]; /* the other's, at the last tick */
    u8 scanT, t, full;
} sObj;
/* The chomp's own post: the one PILE it spawns (no death id), m_busy set. */
static daObjPile_c *Coop_ChompStump(void) {
    dActor_c *a;
    for (a = dActor_c::find_with_actor_id(PROFILE_PILE, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_PILE, a))
        if (((daObjPile_c *)a)->m_busy && !a->should_be_killed)
            return (daObjPile_c *)a;
    return 0;
}
static int Coop_PilePounds(const daObjPile_c *p) {
    return p == 0 || p->m_steps_left >= 3 ? 0 : 3 - p->m_steps_left;
}
/* Sink a post to `pounds` (1..3) as Sink does, without its coins (given
   over there) or its KINOKO_TAG notice (the tags are in the death table). */
static void Coop_PileSink(daObjPile_c *p, int pounds) {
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
static int Coop_SignPounds(const daObjTatefuda_c *s) {
    if (s->m_hidden || s->m_break_timer || (u32)s->m_state > daObjTatefuda_c::STATE_TALK || s->m_pounds_left >= 2)
        return 0;
    return 2 - s->m_pounds_left;
}
/* Sink it to `pounds` as on_ground_pounded does, without its sound. Not one
   that would stand back up at once here (off screen, every player far): that
   is also the one that just did, the other's record not caught up yet. */
static void Coop_SignSink(daObjTatefuda_c *s, int pounds) {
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
static int Coop_ObjState(dActor_c *a) {
    switch (a->actor_id_value) {
    case 27: /* PILE: pounds, 1..3 (the chomp's own goes with its fence) */
        return ((daObjPile_c *)a)->m_busy ? 0 : Coop_PilePounds((daObjPile_c *)a);
    case 41: /* WANWAN_SHUTTER: its chomp's post pounds, 7 once the chomp broke out */
        if (((daObjWanwanShutter_c *)a)->m_disabled)
            return 7;
        return Coop_PilePounds(Coop_ChompStump());
    case 184: /* TATEFUDA: a signpost's pounds, 1..2 */
        return Coop_SignPounds((daObjTatefuda_c *)a);
    }
    return 0;
}
/* Bring an object to state v (further than its own). */
static void Coop_ObjSet(dActor_c *a, int v) {
    switch (a->actor_id_value) {
    case 27:
        if (!((daObjPile_c *)a)->m_busy)
            Coop_PileSink((daObjPile_c *)a, v);
        return;
    case 41: {
        daObjWanwanShutter_c *f = (daObjWanwanShutter_c *)a;
        daWanwan_c *w = (daWanwan_c *)dActor_c::find_with_actor_id(PROFILE_WANWAN, 0);
        if (w != 0 && w->should_be_killed)
            w = 0;
        if (v != 7 || (w != 0 && w->m_state == 3)) {
            /* not out over there (the last pound is capped by the caller), or
               ours breaks out now: its cutscene ends it here */
            Coop_PileSink(Coop_ChompStump(), v & 3);
            return;
        }
        if (w != 0)
            w->mark_for_destruction(); /* gone over there: no release cutscene here */
        if (!f->m_disabled) {
            f->m_disabled = 1; /* Break() without its sound, particles and dust */
            if (f->m_mesh_collider.is_enabled())
                f->m_mesh_collider.disable();
        }
        Coop_PileSink(Coop_ChompStump(), 3);
        return;
    }
    case 184:
        Coop_SignSink((daObjTatefuda_c *)a, v);
        return;
    }
}
static void Coop_ObjFill(u8 *b) {
    int i;
    if (sObj.scanT == 0) {
        u16 r[COOP_OBJ_N + 1];
        int n = 0, j;
        dActor_c *a = Coop_MyLevel() != COOP_NO_LEVEL ? dActor_c::next_after(0) : 0; /* the loop changes no level */
        for (; a != 0; a = dActor_c::next_after(a)) {
            int v;
            u16 rec;
            u32 id = a->actor_id_value; /* (first: its line holds should_be_killed too, m_death_table_id's misses) */
            if ((id != PROFILE_PILE && id != PROFILE_WANWAN_SHUTTER && id != PROFILE_TATEFUDA) || a->should_be_killed ||
                a->m_death_table_id < 0 || a->m_death_table_id >= 512)
                continue;
            v = Coop_ObjState(a);
            if (v == 0)
                continue;
            rec = (u16)(a->m_death_table_id | v << 9);
            for (j = n; j > 0 && (r[j - 1] & 0x1ff) > (rec & 0x1ff); j--)
                r[j] = r[j - 1];
            r[j] = rec;
            if (n < COOP_OBJ_N)
                n++;
            else if (!sObj.full) {
                sObj.full = 1;
                Coop_Log(65, r[COOP_OBJ_N] & 0x1ff, r[COOP_OBJ_N] >> 9, a->actor_id_value); /* full: the highest id left out */
            }
        }
        if (n < COOP_OBJ_N)
            sObj.full = 0;
        for (i = 0; i < COOP_OBJ_N; i++)
            sObj.mine[i] = i < n ? r[i] : 0;
    }
    sObj.scanT = (u8)((sObj.scanT + 1) & 7);
    for (i = 0; i < COOP_OBJ_N; i++) {
        b[COOP_OBJ_AT + i * 2] = (u8)sObj.mine[i];
        b[COOP_OBJ_AT + i * 2 + 1] = (u8)(sObj.mine[i] >> 8);
    }
}
static u16 Coop_ObjRec(int i) {
    return (u16)(Coop_Bl1()->have[COOP_OBJ_AT + i * 2] | Coop_Bl1()->have[COOP_OBJ_AT + i * 2 + 1] << 8);
}
/* Many ids at once (a meeting, a blob tick): from the 4th lookup of a batch
   one walk fills an id table instead of a Coop_FindObj walk each. The same
   answer: the first live one in list order; one marked since (this batch's
   own kills) goes to Coop_FindObj, a spawn since (the root id moved) walks
   again. A batch starts with sByIdN = 0 (Coop_ShareStep, Coop_MeetSync): a
   table never outlives it (deletions free its actors between frames). */
static dActor_c *sById[512];
static u32 sByIdU; /* fBase_c::m_root_unique_id at the walk */
static int sByIdN; /* lookups this batch */
static dActor_c *Coop_ObjById(int id) {
    dActor_c *a;
    if (++sByIdN < 4 || (u32)id >= 512)
        return Coop_FindObj(id);
    if (sByIdN == 4 || sByIdU != fBase_c::m_root_unique_id) {
        MI_CpuClear32(sById, sizeof(sById));
        sByIdU = fBase_c::m_root_unique_id;
        for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
            if ((u32)a->m_death_table_id < 512 && a->actor_id_value != PROFILE_PLAYER && !a->should_be_killed && sById[a->m_death_table_id] == 0)
                sById[a->m_death_table_id] = a; /* the first in list order, as Coop_FindObj */
    }
    a = sById[id];
    return a != 0 && a->should_be_killed ? Coop_FindObj(id) : a;
}
/* The other's records here; with `prev`, only what it already had at the
   last tick (and not further than it was then). */
static void Coop_ObjApply(const u16 *prev) {
    int i, k;
    for (i = 0; i < COOP_OBJ_N; i++) {
        u16 rec = Coop_ObjRec(i);
        int id = rec & 0x1ff, v = rec >> 9;
        dActor_c *a;
        if (v == 0)
            continue;
        if (prev != 0) {
            for (k = 0; k < COOP_OBJ_N && (prev[k] == 0 || (prev[k] & 0x1ff) != id); k++)
                ;
            if (k == COOP_OBJ_N)
                continue;
            if ((prev[k] >> 9) < v)
                v = prev[k] >> 9;
        }
        a = Coop_ObjById(id);
        if (a == 0)
            continue;
        if (a->actor_id_value == PROFILE_WANWAN_SHUTTER && v == 3)
            v = 2; /* the chomp's last pound starts its cutscene: that one is the player's own */
        if (Coop_ObjState(a) >= v)
            continue;
        Coop_Log(64, id, a->actor_id_value, v * 10 + Coop_ObjState(a));
        Coop_ObjSet(a, v);
    }
}
/* From Coop_ShareStep, the peer's blob held and in our level. */
static void Coop_ObjStep(int first) {
    int i;
    if (first)
        Coop_ObjApply(0);
    else if (++sObj.t >= 45)
        Coop_ObjApply(sObj.prev);
    else
        return;
    sObj.t = 0;
    for (i = 0; i < COOP_OBJ_N; i++)
        sObj.prev[i] = Coop_ObjRec(i);
}

/* Silver stars an actor spawns have no death id (-1): taking one sets no
   gone bit. A level-object silver star has its own (gone bits do it), and so
   do a Goomba's and a block's (the carrier dies or breaks: gone over there,
   nothing spawns here), but a Jango (its star, held or dropped) and a
   daWanwan2_c (its chain end's) stay: one taken over there is still carried
   here. So each such star is keyed by its carrier's death id (the nearest
   carrier, 1500 units at most, when it spawns: a Jango spawns its star
   where it stands, a daWanwan2_c at its short chain's end) and, once
   in its collect states, sets the carrier's mirror bit 511 - id in the death
   table row (the levels hold far fewer than 256 objects: no real id there),
   which the blob shares like any gone bit. A star whose carrier's bit is set
   and that is not being taken here goes; a Jango is left empty-handed (as
   over there after it dropped it; a daWanwan2_c latches on its own). */
#include "game/actors/enemy/klepto_condor.h"
#define COOP_SLV_N 8
static struct { u32 uid; s16 src; } sSlv[COOP_SLV_N];
static int Coop_SlvBit(int src, int set) {
    u32 *row = Coop_GoneRow();
    int b = 511 - src;
    if (set)
        row[b >> 5] |= 1u << (b & 31);
    return (int)((row[b >> 5] >> (b & 31)) & 1);
}
static void Coop_SilverTag(dActor_c *o) {
    dActor_c *a, *best = 0;
    u32 bd = U32_MAX;
    int i, k = 0;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        u32 d;
        if ((a->actor_id_value != PROFILE_JANGO && a->actor_id_value != PROFILE_WANWAN2) || a->m_death_table_id < 0 || a->m_death_table_id >= 256)
            continue; /* JANGO, WANWAN2 */
        d = (u32)Coop_NsAbs((a->m_pos.x - o->m_pos.x) >> 12) + (u32)Coop_NsAbs((a->m_pos.y - o->m_pos.y) >> 12) +
            (u32)Coop_NsAbs((a->m_pos.z - o->m_pos.z) >> 12);
        if (d < bd) {
            bd = d;
            best = a;
        }
    }
    if (best == 0 || bd > 1500)
        return; /* none near: not a carrier's (a Yoshi egg's, say) */
    for (i = 0; i < COOP_SLV_N; i++)
        if (sSlv[i].uid == 0 || dActor_c::find_with_id(sSlv[i].uid) == 0) {
            k = i;
            break;
        }
    sSlv[k].uid = o->unique_id;
    sSlv[k].src = best->m_death_table_id;
    Coop_Log(68, best->m_death_table_id, best->actor_id_value, (int)bd);
}
static void Coop_SilverStep(void) {
    int i;
    for (i = 0; i < COOP_SLV_N; i++) {
        daStar_c *s;
        dActor_c *c;
        s32 st;
        if (sSlv[i].uid == 0)
            continue;
        s = (daStar_c *)dActor_c::find_with_id(sSlv[i].uid);
        if (s == 0 || s->actor_id_value != PROFILE_SILVER_STAR) {
            sSlv[i].uid = 0; /* gone (a new level: its ids are new too) */
            continue;
        }
        if (s->should_be_killed)
            continue;
        st = s->m_state;
        if (st == daStar_c::STATE_COLLECT_BEGIN || st == daStar_c::STATE_COLLECT_HOLD ||
            st == daStar_c::STATE_COLLECT_TALK || st == daStar_c::STATE_SPIN_AND_END) {
            if (!Coop_SlvBit(sSlv[i].src, 0)) {
                Coop_SlvBit(sSlv[i].src, 1);
                Coop_Log(69, sSlv[i].src, 1, st);
            }
            continue;
        }
        if (!Coop_SlvBit(sSlv[i].src, 0))
            continue;
        c = Coop_FindObj(sSlv[i].src); /* taken over there: here it goes too */
        if (c != 0 && c->actor_id_value == PROFILE_JANGO && ((daJango_c *)c)->m_held_actor_id == (s32)s->unique_id) {
            ((daJango_c *)c)->m_held_actor_id = 0; /* no release sound, no circling */
            ((daJango_c *)c)->m_carried_item = 0; /* CARRIES_NO_STAR, as after its drop */
        }
        Coop_Log(69, sSlv[i].src, 0, st);
        s->mark_for_destruction();
        sSlv[i].uid = 0;
    }
}

static void Coop_BlobFill(u8 *b) {
    u32 *row = Coop_GoneRow();
    int i;
    Coop_SilverStep(); /* before the row goes out: a star taken here is in it */
    b[0] = (u8)Coop_MyLevel();
    b[1] = (u8)g_num_coins[0];
    b[2] = (u8)((u16)g_num_coins[0] >> 8);
    b[3] = (u8)g_num_red_coins[0];
    b[4] = (u8)g_num_stage_stars[0];
    b[5] = g_current_star_id;
    for (i = 0; i < 4; i++)
        b[6 + i] = (u8)((u32)s_event_flags >> (i * 8));
    for (i = 0; i < 64; i++)
        b[10 + i] = (u8)(row[i >> 2] >> ((i & 3) * 8));
    b[74] = Coop_HpOut();
    Coop_ObjFill(b); /* b[75..92] */
}
/* The other's control part (echoH part 31, or a whole blob's). A held blob
   stays good through its newer versions (coins, health: the newer comes
   whole in a packet or two), not through a level change of the other's. */
static void Coop_BlobCtlIn(CoopBlPeer *pb, u32 g) {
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
    pb->pCtl = 1;
    pb->ctlAge = 0;
    if (pb->pVer != pb->rxVer)
        pb->rxHave = 0;
    if (sBl.cool && pb->pLevel != sBl.coolLevel)
        sBl.cool = 0; /* it moved: a meeting may be tried again */
}
/* the whole blob the wireless interrupt took (Coop_OnPortRecvX) */
static void Coop_BlobTake(void) {
    CoopBlobPk k;
    OSIntrMode e;
    if (!sBlPkNew)
        return;
    e = OS_DisableInterrupts();
    Coop_Cpy(&sBlPk, &k, sizeof(k));
    sBlPkNew = 0;
    OS_RestoreInterrupts(e);
    Coop_BlobCtlIn(Coop_Bl1(), k.ctl);
    Coop_Cpy(k.d, Coop_Bl1()->have, sizeof(Coop_Bl1()->have));
    Coop_Bl1()->haveVer = k.ver;
    Coop_Bl1()->haveOk = 1;
}
static int Coop_BlobOk(void) { /* a whole blob of the other's is held (maybe a version old) */
    return Coop_Bl1()->haveOk && Coop_Bl1()->pCtl;
}
/* ...and it is for this level. The one a packet just brought counts at once:
   at the meeting's frame (Coop_MeetSync) the packet that gave the other's
   input for it gave its blob too (frames 0..MF: no transfer in the bulk),
   so both consoles agree to apply them. */
static int Coop_BlobReady(void) {
    if (sFour && sBlCur == 0 && sNs.phase != 0 && sNs.nm > 0) { /* (a session's: every member's) */
        int k, ok = 1;
        for (k = 0; k < sNs.nm && ok; k++) {
            Coop_BlFor(sNs.m[k].aid);
            ok = Coop_BlobReady();
        }
        Coop_BlFor(-1);
        return ok;
    }
    Coop_BlobTake();
    return Coop_BlobOk() && Coop_Bl1()->have[0] == (u8)g_current_sublevel && g_current_sublevel >= 0;
}
/* In a course, the other plays the same star (other stars: other objects). */
static int Coop_SameStar(void) {
    return !Coop_InCourse() || Coop_Bl1()->have[5] == g_current_star_id;
}
static u32 Coop_HaveWord(int w) {
    const u8 *d = &Coop_Bl1()->have[10 + w * 4];
    return (u32)d[0] | (u32)d[1] << 8 | (u32)d[2] << 16 | (u32)d[3] << 24;
}
/* Our player still in its level entrance (st_level_enter, the fall or the
   pipe in): no copy of it could follow it there (a held copy, placed from
   its truths: what the world does with it differs between consoles, the
   rooms' culling, a boss's intro, a coin), so the session waits till it
   stands in the level. */
extern daPly_c::MachineState st_level_enter; /* st_level_enter */
static int Coop_Entering(void) {
    daPly_c *p = g_players[0];
    return p != 0 && p->is_state_entering_level();
}
/* This console could start a session now (alone in a level, free). */
static int Coop_BossOn(void);
static int Coop_BossFight(void);
static int Coop_CanMeet(void) {
    return Coop_Native() && sNs.phase == 0 && Coop_MyLevel() != COOP_NO_LEVEL && !g_game_paused && !g_msg_box_open && !sBl.cool &&
           !Coop_BossOn() && Coop_MyLevel() != sNoRoomLv && !Coop_Entering() && !Coop_BossFight();
}
#if COOP_LOG
/* (log 169 why 1) which of Coop_CanMeet's tests fail: 1 not native, 2 no
   level, 4 paused, 8 a message box, 16 cool, 32 a boss (layer 3 music),
   64 no room here, 128 entering, 256 a boss fight begun here (ours or
   another's); + phase * 1000 */
static int Coop_CanMeetWhy(void) {
    return (Coop_Native() ? 0 : 1) | (Coop_MyLevel() != COOP_NO_LEVEL ? 0 : 2) | (g_game_paused ? 4 : 0) | (g_msg_box_open ? 8 : 0) |
           (sBl.cool ? 16 : 0) | (Coop_BossOn() ? 32 : 0) | (Coop_MyLevel() != sNoRoomLv ? 0 : 64) | (Coop_Entering() ? 128 : 0) |
           (Coop_BossFight() ? 256 : 0) | sNs.phase * 1000;
}
#endif
static u32 Coop_BossCtl(void);
static void Coop_MeetCool(void) {
    sBl.cool = 180; /* 3 s */
    sBl.coolLevel = Coop_Bl1()->pLevel;
}
static u32 Coop_BlobCtl(void) {
    int meet = sNs.phase == 0 ? Coop_CanMeet() : sNs.F <= COOP_LS_MEET;
    return 31u << 3 | (u32)Coop_MyLevel() << 8 | (u32)sBl.meVer << 16 | (u32)Coop_Bl1()->haveVer << 19 |
           (u32)(Coop_Bl1()->haveOk != 0) << 22 | (u32)(meet != 0) << 23 |
           (u32)((g_current_star_id + 1) & 15) << 24 | (u32)Coop_BossCtl() << 28;
}
