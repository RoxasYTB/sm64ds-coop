/* coop_world/w_star.inc: WP-S, the stars and the level's counters with no
   lockstep (1.4). A part of classes.inc (coop_world.cpp, Thumb).

   What one console's player does to them is that console's: a red coin
   taken, a secret coin or a water ring passed, a star switch pressed, a star
   taken. The others play it from its event:
   - red coins (daCoin_c::collect_red_coin: mods/coin.cpp branches here).
     Each console keeps the set of the level's red coins taken, whoever took
     them (our player, the others' events, the HITs our run of their puppets
     plays). Their star comes out where that set reaches 8 (the marker, 120
     above, as retail), on every console, never twice. A coin two players
     took before either knew (both counted it) stays the lowest aid's: the
     other gives its count back (its blob tells the rest, issue #52's way).
   - stars. A puppet never takes one here: its marks on a star go (its own
     console took it there, its event comes). Ours taken goes out. Theirs
     taken goes here as coop_star_other had it in 1.3.9: gone, in that
     player's hands for its dance, our world let go; only its collector
     dances and leaves. One taken before it came out here (or before we
     knew it) goes as it comes.
   - secret coins: a replayed pass never plays on a collider already off
     (the leader's, counted twice).
   - water rings (DDD's manta ray, JRB's jet): our player's pass goes out,
     the others pass the same ring (the nearest live one where it was); the
     star they give comes out everywhere (BORN), once.
   - star switches: our press goes out, the others press theirs.
   - the 100 coins' star: BORN, once (its event bit), where it came out.
   A console arriving in the level gets the set, the stars taken and the
   secret coins passed from each console there.

   The events: COOP_WEV_LEVEL keys 0x20-0x2f (coop_world_level_in, played
   even where no object is alive), COOP_WEV_CLASS with the same codes when
   they are about an object everywhere (a star's own id, a switch). */
#include "game/actors/item/coin.h"
#include "game/actors/item/power_star.h"
#include "game/actors/item/star_marker.h"
#include "game/actors/trigger/secret_spot.h"
#include "game/actors/object/water_ring.h"
#include "game/actors/object/manta_ray.h"
#include "game/actors/object/jet_stream.h"
#include "game/actors/object/star_switch.h"
#include "game/stage/stage_events.h"
#include "audio/sound_player.h"
#include "audio/sound_ids.h"

extern void give_coins(int idx, int amount);
extern int give_red_coins(int i, int amt);
extern s8 num_red_coins(void);
void collect_star_in_cur_level(int star_id);
extern "C" s32 num_vs_stars_obtained(void);
extern "C" {
extern s8 g_num_red_coins[];
extern s8 g_num_stage_stars[];
extern short g_num_coins[];
extern signed char g_current_sublevel;
extern unsigned char g_game_mode;
void coop_wps_star_other(daStar_c *s, daPly_c *q, u8 k); /* (players.inc) gone here, in q's hands for its dance */
}
extern daWater_Ring_c::MachineState s_passed_state;
extern daWater_Ring_c::MachineState s_active_state;

#define COOP_WPS_C_RED   0x20 /* a red coin taken: arg[1] its star (spawn filter), arg[2..3] its wid, arg[4] by aid */
#define COOP_WPS_C_TAKEN 0x21 /* a star taken: arg[1] mStarID | silver 0x10 | old 0x20 | by its own wid 0x40, arg[2] its kind | its talk kind << 4,
                                 arg[3..4] x, arg[5..6] z (units), arg[7] y / 16 */
#define COOP_WPS_C_SCOIN 0x22 /* secret coins passed: arg[1] the leader's count, arg[2..3], arg[4..5], arg[6..7] wids (none: 0xffff) */
#define COOP_WPS_C_RING  0x23 /* a water ring passed: arg[1] its type, arg[2..3] x, arg[4..5] z, arg[6..7] y (units) */
#define COOP_WPS_C_PRESS 0x24 /* a star switch pressed (the event's wid: the switch) */
#define COOP_WPS_C_BORN  0x25 /* a star with no id out: arg[1] its param, arg[2..3] x, arg[4..5] z, arg[6..7] y (units) */
#define COOP_WPS_C_BORN_OLD 0x26 /* one out there before we came: the same, put as it stands (KIND_PLACED, no cutscene) */

#define COOP_WPS_REDS   16
#define COOP_WPS_TAKENS 8
#define COOP_WPS_SCS    8
#define COOP_WPS_SEEN   16
#define COOP_WPS_SWS    4
#define COOP_WPS_SPAWNERS 2
#ifndef COOP_WPS_RED_STAR
#define COOP_WPS_RED_STAR 8       /* red coins a star (a lab build may lower it: tools' red7 variant) */
#endif
#define COOP_WPS_RED_SETTLE 150   /* frames: num_red_coins() at 8 with our set short of it, the star all the same */
#define COOP_WPS_RESEND_WAIT 30   /* frames from a new member to our level's state out to it */
#define COOP_WPS_STAR_NEAR (2000 << 12)
#define COOP_WPS_RING_NEAR (400 << 12)

struct CoopWpsRed { u16 wid; u8 filter, aid, mine, pad; };
struct CoopWpsTaken { u8 id, kind, aid, flags; s16 x, z; s8 y16, pad; u16 age; };
struct CoopWpsSpawner { u32 id; s32 count; u8 forced, pad[3]; };
static struct {
    u32 plyId;              /* our player's unique_id: another one, another stage (everything starts over) */
    u32 mask;               /* the members our level's state went to */
    u8 nRed, nTaken, nSc, scCount;
    u8 resend, cursor, repN, ringN;
    u16 resendT, redLong;
    u8 bornN, pad;
    CoopWpsRed red[COOP_WPS_REDS];
    CoopWpsTaken taken[COOP_WPS_TAKENS];
    u16 sc[COOP_WPS_SCS];   /* secret coins gone (passed: their wids) */
    u16 scSeen[COOP_WPS_SCS];
    u32 rep[8];             /* stars of ours sent (unique_id) */
    u32 ring[16];           /* rings passed here, ours sent or theirs played (unique_id) */
    u32 swId[COOP_WPS_SWS];
    s8 swSt[COOP_WPS_SWS];
    u8 swForced[COOP_WPS_SWS];
    CoopWpsSpawner sp[COOP_WPS_SPAWNERS]; /* the manta's, the jet's: their count a frame ago */
    u32 born[4];            /* stars with no id we put out from a BORN (unique_id) */
    u32 seen[COOP_WPS_SEEN];/* the 100 coins' stars seen last frame (unique_id): a new one of ours goes out (BORN) */
} s_wps;
/* lab counters (COOP_DEBUG, /api/mem at the xMAP's address):
   0 red coins of ours out 1 red coin events in (new) 2 two takes: we gave ours back 3 two takes: theirs given back
   4 red stars out (the set at 8) 5 red stars out (num_red_coins() settled) 6 stars taken out 7 stars taken in (played)
   8 stars taken in, not here (kept) 9 a puppet's marks on a star dropped 10 replayed passes on a secret coin off dropped
   11 rings out 12 rings in (played) 13 rings in, none near 14 switches out | in << 8 15 events not sent (queue full) */
extern "C" u32 g_coop_wps_st[16];
u32 g_coop_wps_st[16];
#define WST(i) (g_coop_wps_st[i]++)

static int coop_wps_in_session(void) { return coop_world_on(); }

/* out to every member: about object on (its class's event) or the level's
   (COOP_WEV_LEVEL); 0: not sent (the queue full) */
static int coop_wps_send(CoopWorldEv *e, CoopWid on) {
    e->type = on != COOP_WID_NONE ? COOP_WEV_CLASS : COOP_WEV_LEVEL;
    e->wid = on;
    if (!coop_world_send(e)) {
        WST(15);
        return 0;
    }
    return 1;
}
static void coop_wps_put16(u8 *d, s32 v) { d[0] = (u8)v; d[1] = (u8)(v >> 8); }
static s32 coop_wps_get16(const u8 *d) { return (s16)(d[0] | d[1] << 8); }
static void coop_wps_put_pos(u8 *d, const FxVec3 *p) { /* x, z, y (units) */
    coop_wps_put16(d, p->x >> 12);
    coop_wps_put16(d + 2, p->z >> 12);
    coop_wps_put16(d + 4, p->y >> 12);
}
static void coop_wps_get_pos(const u8 *d, FxVec3 *p) {
    p->x = coop_wps_get16(d) << 12;
    p->z = coop_wps_get16(d + 2) << 12;
    p->y = coop_wps_get16(d + 4) << 12;
}
static s32 coop_wps_dist2(const FxVec3 *a, s32 x, s32 z) { /* (units squared, x and z: fx32) */
    s32 dx = (a->x - x) >> 12, dz = (a->z - z) >> 12;
    return dx * dx + dz * dz;
}
static int coop_wps_has(const u32 *l, int n, u32 id) {
    int k;
    for (k = 0; k < n; k++)
        if (l[k] == id)
            return 1;
    return 0;
}

/* ---- red coins ---- */
static daStarBase_c *coop_wps_red_marker(u8 filter) { /* (daCoin_c::find_star_marker) */
    dActor_c *a;
    for (a = dActor_c::find_with_actor_id(PROFILE_STARBASE, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_STARBASE, a))
        if (((daStarBase_c *)a)->mStarID == filter && ((daStarBase_c *)a)->m_state == 0)
            return (daStarBase_c *)a;
    return 0;
}
static int coop_wps_red_count(u8 filter) {
    int k, n = 0;
    for (k = 0; k < s_wps.nRed; k++)
        n += s_wps.red[k].filter == filter;
    return n;
}
static CoopWpsTaken *coop_wps_taken_of(u8 id, int silver) { /* a star with no id taken here or over there */
    int k;
    for (k = 0; k < s_wps.nTaken; k++)
        if (s_wps.taken[k].id == id && ((s_wps.taken[k].flags & 0x10) != 0) == silver && !(s_wps.taken[k].flags & 0x40))
            return &s_wps.taken[k];
    return 0;
}
static daStar_c *coop_wps_star_live(u8 id) { /* a red coins' star here (no id) */
    dActor_c *a;
    for (a = dActor_c::find_with_actor_id(PROFILE_STAR, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_STAR, a))
        if (((daStar_c *)a)->mStarID == id && coop_world_wid(a) == COOP_WID_NONE && !a->should_be_killed)
            return (daStar_c *)a;
    return 0;
}
/* the star where retail puts it after the 8th coin (collect_red_coin): its
   marker's, 120 above, flying there; area: the coin's (-1: not known) */
static int coop_wps_red_spawn(daStarBase_c *marker, u8 filter, s8 area) {
    FxVec3 pos = marker->m_pos;
    daStar_c *star;
    pos.y += FX32_CONST(120);
    star = (daStar_c *)dActor_c::spawn(PROFILE_STAR, filter | 0x40, pos, 0, marker->m_area_id, -1);
    if (star == 0)
        return 0;
    if (area != star->m_area_id)
        star->m_area_id = -1;
    star->add_star_marker();
    star->m_star_flags |= daStar_c::FLAG_COIN_REWARD;
    star->m_marker_id = marker->unique_id;
    marker->m_bits.spawned = 1;
    return 1;
}
/* the set at 8 (or our count, settled), its star not out nor taken: out */
static void coop_wps_red_check(u8 filter, s8 area) {
    daStarBase_c *marker;
    int n;
    if (filter == 0 || filter > 7 || (marker = coop_wps_red_marker(filter)) == 0 || marker->m_bits.spawned)
        return;
    n = coop_wps_red_count(filter);
    if (n < COOP_WPS_RED_STAR && (num_red_coins() < COOP_WPS_RED_STAR || s_wps.redLong < COOP_WPS_RED_SETTLE))
        return;
    if (coop_wps_taken_of(filter, 0) != 0 || coop_wps_star_live(filter) != 0) {
        marker->m_bits.spawned = 1; /* (taken already, or out: never again) */
        return;
    }
    if (!coop_wps_red_spawn(marker, filter, area))
        return;
    WST(n >= COOP_WPS_RED_STAR ? 4 : 5);
    coop_log(460, n, filter, num_red_coins());
}
/* coin w (star filter) taken by aid (mine: our player). Two takers of one
   coin: the lowest aid keeps it, on every console alike; we give ours back
   when we lose (our counters: our blob tells the others). 1: a new one. */
static int coop_wps_red_note(u8 filter, CoopWid w, u8 aid, int mine) {
    CoopWpsRed *r = 0;
    int k;
    u8 me = (u8)coop_world_me();
    for (k = 0; k < s_wps.nRed; k++)
        if (s_wps.red[k].wid == w)
            r = &s_wps.red[k];
    if (r == 0) {
        if (s_wps.nRed >= COOP_WPS_REDS)
            return 0;
        r = &s_wps.red[s_wps.nRed++];
        r->wid = w;
        r->filter = filter;
        r->aid = aid;
        r->mine = (u8)mine;
        return 1;
    }
    if (mine == r->mine && (mine || aid == r->aid))
        return 0; /* (the same take again) */
    if (r->mine || mine) { /* ours and another's */
        u8 other = mine ? r->aid : aid;
        if (other < me) {
            if (g_num_red_coins[0] > 0)
                g_num_red_coins[0]--;
            g_num_coins[0] = (short)(g_num_coins[0] >= 2 ? g_num_coins[0] - 2 : 0);
            r->mine = 0;
            r->aid = other;
            WST(2);
            coop_log(461, w, other, g_num_red_coins[0]);
        } else {
            r->mine = 1;
            r->aid = me;
            WST(3);
        }
        return 0;
    }
    if (aid < r->aid)
        r->aid = aid; /* (two others: the lowest keeps it, its console knows) */
    return 0;
}
static void coop_wps_red_out(u8 filter, CoopWid w, u8 aid) {
    CoopWorldEv e;
    e.arg[0] = COOP_WPS_C_RED;
    e.arg[1] = filter;
    coop_wps_put16(e.arg + 2, w);
    e.arg[4] = aid;
    e.arg[5] = e.arg[6] = e.arg[7] = 0;
    coop_wps_send(&e, COOP_WID_NONE);
}
/* daCoin_c::collect_red_coin, retail's, with the set (mods/coin.cpp branches
   to coop_wps_red_coin, ARM, which calls this) */
static void coop_wps_red_take(daCoin_c *c, daPly_c *player) {
    FxVec3 pos;
    u8 filter;
    CoopWid w = coop_world_wid(c);
    int on = coop_wps_in_session();
    c->m_disappear_timer = 0;
    c->kill_and_track_in_death_table();
    if (player->m_is_underwater != 0)
        Audio::play_bank3(NCS_SE_SCT_COIN_WATER, c->m_cam_space_pos);
    else
        Audio::play_bank3(NCS_SE_SCT_COIN_OUTDOOR, c->m_cam_space_pos);
    filter = c->m_spawn_filter;
    if (filter != 0 && filter <= 7) {
        give_red_coins(player->m_player_no, 1);
        pos = c->m_pos;
        pos.y += FX32_CONST(100);
        c->spawn_number(pos, num_red_coins(), 0, 0, 0);
        sound_play_bank2_2_d(num_red_coins() + NCS_SE_SYS_REDCOIN);
        if (w != COOP_WID_NONE) {
            int mine = player == g_players[0];
            if (coop_wps_red_note(filter, w, (u8)(mine ? coop_world_me() : coop_world_aid_of(player)), mine) && mine && on) {
                coop_wps_red_out(filter, w, (u8)coop_world_me());
                WST(0);
            }
        }
    }
    give_coins(player->m_player_no, 2);
    player->heal(2 * 256); /* (COIN_RED_VALUE * COIN_HEAL_PER_COIN) */
    if (!on) { /* alone: retail's star at the 8th */
        daStarBase_c *marker;
        if (num_red_coins() == COOP_WPS_RED_STAR && (marker = c->find_star_marker()) != 0)
            coop_wps_red_spawn(marker, c->m_spawn_filter, c->m_area_id);
        return;
    }
    coop_wps_red_check(filter, c->m_area_id);
}
#pragma thumb off
extern "C" void coop_wps_red_coin(daCoin_c *c, daPly_c *player) { coop_wps_red_take(c, player); } /* (ARM: coin.cpp's b) */
#pragma thumb on

/* ---- stars ---- */
static int coop_wps_collecting(const daStar_c *s) {
    s32 st = s->m_state;
    return (st >= daStar_c::STATE_COLLECT_BEGIN && st <= daStar_c::STATE_COLLECT_TALK) || st == daStar_c::STATE_SAVE_MESSAGE ||
           st == daStar_c::STATE_SPIN_AND_END;
}
static int coop_wps_star_kind_ok(const daStar_c *s) {
    return s->m_kind != daStar_c::KIND_OPEN_ANIM && s->m_kind != daStar_c::KIND_GET_ANIM;
}
static void coop_wps_taken_note(u8 id, u8 kind, u8 aid, u8 flags, const FxVec3 *p) {
    CoopWpsTaken *t;
    int k;
    for (k = 0; k < s_wps.nTaken; k++)
        if (s_wps.taken[k].id == id && (s_wps.taken[k].flags & 0x50) == (flags & 0x50) && (flags & 0x40 || coop_wps_dist2(p, s_wps.taken[k].x << 12, s_wps.taken[k].z << 12) < 600 * 600))
            return;
    if (s_wps.nTaken >= COOP_WPS_TAKENS)
        return;
    t = &s_wps.taken[s_wps.nTaken++];
    t->id = id;
    t->kind = kind;
    t->aid = aid;
    t->flags = flags;
    t->x = (s16)(p->x >> 12);
    t->z = (s16)(p->z >> 12);
    t->y16 = (s8)(p->y >> 16);
    t->age = 0;
}
static void coop_wps_taken_ev(CoopWorldEv *e, u8 id, u8 kind, u8 flags, s16 x, s16 z, s8 y16) {
    e->arg[0] = COOP_WPS_C_TAKEN;
    e->arg[1] = (u8)((id & 15) | flags);
    e->arg[2] = kind;
    coop_wps_put16(e->arg + 3, x);
    coop_wps_put16(e->arg + 5, z);
    e->arg[7] = (u8)y16;
}
/* our player took s: out (by its own id when it has one: it lives there) */
static void coop_wps_taken_out(daStar_c *s) {
    CoopWorldEv e;
    CoopWid w = coop_world_wid(s);
    u8 flags = (u8)((s->actor_id_value == PROFILE_SILVER_STAR ? 0x10 : 0) | (w != COOP_WID_NONE ? 0x40 : 0));
    u8 kind = (u8)((s->m_kind & 15) | (s->pick_talk_state() & 15) << 4);
    coop_wps_taken_note(s->mStarID, kind, (u8)coop_world_me(), flags, &s->m_pos);
    coop_wps_taken_ev(&e, s->mStarID, kind, flags, (s16)(s->m_pos.x >> 12), (s16)(s->m_pos.z >> 12), (s8)(s->m_pos.y >> 16));
    if (coop_wps_send(&e, w))
        WST(6);
    coop_log(462, s->mStarID, flags, kind);
}
/* s taken by aid's player on its console (old: before we knew, its dance over) */
static void coop_wps_star_gone(daStar_c *s, int aid, u8 kind, int old) {
    daPly_c *q = coop_world_player(aid);
    if (s->should_be_killed || s->m_player != 0) {
        if (s->m_player != 0 && s->m_player == g_players[0])
            coop_log(465, s->mStarID, aid, s->m_state); /* (ours too, both before either knew: both keep it, both dance) */
        return;
    }
    if (s->actor_id_value == PROFILE_SILVER_STAR) {
        if (!old && q != 0 && q->m_player_no < 4)
            g_num_stage_stars[q->m_player_no]++; /* (as its HIT played here did: its blob tells it after) */
        s->m_bits.visible = 0;
        s->untrack_star(s->m_marker_slot);
        s->kill_and_track_in_death_table();
        WST(7);
        return;
    }
    if (g_game_mode != 1 && s->mStarID < 8 && s->m_home_state != daStar_c::STATE_WAIT_MARKER)
        collect_star_in_cur_level(s->mStarID); /* (the save: as the collector's) */
    if (old || q == 0) {
        s->m_bits.visible = 0;
        s->untrack_star(s->m_marker_slot);
        s->kill_and_track_in_death_table();
    } else
        coop_wps_star_other(s, q, (u8)(kind >> 4));
    WST(7);
}
static daStar_c *coop_wps_star_find(u8 id, int silver, s32 x, s32 z) { /* the nearest live one with no id */
    dActor_c *a;
    daStar_c *best = 0;
    s32 bd = COOP_WPS_STAR_NEAR >> 12, d;
    bd *= bd;
    for (a = dActor_c::find_with_actor_id(silver ? PROFILE_SILVER_STAR : PROFILE_STAR, 0); a != 0;
         a = dActor_c::find_with_actor_id(silver ? PROFILE_SILVER_STAR : PROFILE_STAR, a)) {
        daStar_c *s = (daStar_c *)a;
        if (s->mStarID != id || a->should_be_killed || coop_world_wid(a) != COOP_WID_NONE || !coop_wps_star_kind_ok(s) || s->m_player != 0)
            continue;
        if ((d = coop_wps_dist2(&a->m_pos, x, z)) < bd) {
            bd = d;
            best = s;
        }
    }
    return best;
}
static void coop_wps_taken_in(dActor_c *a, const CoopWorldEv *e) {
    u8 id = e->arg[1] & 15, flags = e->arg[1] & 0x70;
    FxVec3 p;
    daStar_c *s = 0;
    p.x = coop_wps_get16(e->arg + 3) << 12;
    p.z = coop_wps_get16(e->arg + 5) << 12;
    p.y = (s32)(s8)e->arg[7] << 16;
    coop_wps_taken_note(id, e->arg[2], e->from, (u8)(flags & 0x50), &p);
    if (flags & 0x40) {
        if (a != 0 && (a->actor_id_value == PROFILE_STAR || a->actor_id_value == PROFILE_SILVER_STAR))
            s = (daStar_c *)a;
    } else
        s = coop_wps_star_find(id, (flags & 0x10) != 0, p.x, p.z);
    if (s == 0) {
        WST(8); /* (not out here yet: it goes as it comes) */
        return;
    }
    coop_wps_star_gone(s, e->from, e->arg[2], (flags & 0x20) != 0);
}
/* each frame, each star: a puppet's marks go; ours taken goes out; one taken
   over there before it came out here goes */
static void coop_wps_star_frame(daStar_c *s) {
    dActor_c *o;
    if (s->md_cc_c.other_owner != 0 && (o = dActor_c::find_with_id(s->md_cc_c.other_owner)) != 0 && coop_world_is_puppet(o)) {
        s->md_cc_c.other_owner = 0;
        s->md_cc_c.hit_flags = 0;
        WST(9);
    }
    if (!coop_wps_star_kind_ok(s))
        return;
    if (s->m_player != 0 && s->m_player == g_players[0]) {
        if (coop_wps_collecting(s) && !coop_wps_has(s_wps.rep, 8, s->unique_id)) {
            s_wps.rep[s_wps.repN++ & 7] = s->unique_id;
            coop_wps_taken_out(s);
        }
        return;
    }
    if (s->m_player == 0 && coop_world_wid(s) == COOP_WID_NONE && !s->should_be_killed) {
        CoopWpsTaken *t = coop_wps_taken_of(s->mStarID, s->actor_id_value == PROFILE_SILVER_STAR);
        if (t != 0 && t->aid != (u8)coop_world_me() && coop_wps_dist2(&s->m_pos, t->x << 12, t->z << 12) < (COOP_WPS_STAR_NEAR >> 12) * (COOP_WPS_STAR_NEAR >> 12))
            coop_wps_star_gone(s, t->aid, t->kind, t->age > 300); /* (its dance over by now: no picture) */
    }
}

/* ---- the stars with no id that come out on one console only (BORN) ----
   the 100 coins' (its total crossed 100 there), a ring star (5 rings there),
   and to a console arriving, every one still out (COOP_WPS_C_BORN_OLD) */
static int coop_wps_born_out(u8 code, u8 param, const FxVec3 *p) {
    CoopWorldEv e;
    e.arg[0] = code;
    e.arg[1] = param;
    coop_wps_put_pos(e.arg + 2, p);
    if (!coop_wps_send(&e, COOP_WID_NONE))
        return 0;
    coop_log(463, code * 256 + param, p->x >> 12, p->z >> 12);
    return 1;
}
static void coop_wps_born_in(const CoopWorldEv *e) {
    u8 param = e->arg[1], id = param & 15;
    FxVec3 p;
    daStar_c *s;
    dActor_c *sp = 0;
    int k, old = e->arg[0] == COOP_WPS_C_BORN_OLD && param != 0x20;
    if (coop_wps_taken_of(id, 0) != 0 || coop_wps_star_live(id) != 0)
        return;
    coop_wps_get_pos(e->arg + 2, &p);
    if (param == 0x20) { /* the 100 coins' (spawn_hundred_coin_star): its bit, so ours never comes */
        if (Event::get_bit(31))
            return;
        Event::set_bit(31);
    } else if ((param & 0xf0) == 0x40) {
        for (k = 0; k < COOP_WPS_SPAWNERS; k++) { /* our ring spawner gives none any more */
            dActor_c *a = s_wps.sp[k].id != 0 ? dActor_c::find_with_id(s_wps.sp[k].id) : 0;
            if (a == 0)
                continue;
            sp = a;
            if (a->actor_id_value == PROFILE_MANTA)
                ((daManta_c *)a)->m_ring_count = 10; /* (RAY_STAR_SPAWNED) */
            else
                ((daWater_Hakidasi_c *)a)->m_rings_passed = 6; /* (past WATER_HAKIDASI_RINGS_NEEDED: done) */
            s_wps.sp[k].forced = 1;
        }
    }
    if (old) { /* (out there before we came: as it stands, no cutscene) */
        daStarBase_c *m = (param & 0xf0) == 0x40 ? coop_wps_red_marker(id) : 0;
        s = (daStar_c *)dActor_c::spawn(PROFILE_STAR, id, p, 0, -1, -1);
        if (s != 0 && m != 0) {
            s->m_bits.coin_reward = 1;
            s->m_marker_id = m->unique_id;
            m->m_bits.spawned = 1;
        }
    } else /* (a ring star: as its spawner puts it, turned as ours) */
        s = (daStar_c *)dActor_c::spawn(PROFILE_STAR, param, p, sp != 0 ? &sp->m_angle : 0, sp != 0 ? sp->m_area_id : -1, -1);
    if (s == 0)
        return;
    if (param == 0x20 || old)
        s->add_star_marker();
    s_wps.born[s_wps.bornN++ & 3] = s->unique_id;
    coop_log(464, param + old * 256, p.x >> 12, p.z >> 12);
}

/* ---- secret coins ---- */
static void coop_wps_scoin_frame(daSCoin_c *c, u8 *alive) {
    CoopWid w = coop_world_wid(c);
    int k;
    if ((c->md_cc_ac_c.flags & DCC_DISABLED) && c->md_cc_ac_c.other_owner != 0) {
        c->md_cc_ac_c.other_owner = 0; /* (a replayed pass on a collider off: the leader's, taken already) */
        c->md_cc_ac_c.hit_flags = 0;
        WST(10);
    }
    if (c->m_group_role == 1 && c->m_collected_count > s_wps.scCount && c->m_collected_count <= 5)
        s_wps.scCount = c->m_collected_count;
    if (w == COOP_WID_NONE)
        return;
    for (k = 0; k < COOP_WPS_SCS && s_wps.scSeen[k] != w && s_wps.scSeen[k] != COOP_WID_NONE; k++)
        ;
    if (k == COOP_WPS_SCS)
        return;
    s_wps.scSeen[k] = w;
    if (!(c->md_cc_ac_c.flags & DCC_DISABLED) && !c->should_be_killed)
        alive[k] = 1;
}
static void coop_wps_scoin_gone(CoopWid w) {
    int k;
    for (k = 0; k < s_wps.nSc; k++)
        if (s_wps.sc[k] == w)
            return;
    if (s_wps.nSc < COOP_WPS_SCS)
        s_wps.sc[s_wps.nSc++] = w;
}
static void coop_wps_scoin_in(const CoopWorldEv *e) { /* what a console there had passed: passed here */
    int k;
    for (k = 0; k < 3; k++) {
        CoopWid w = (CoopWid)(e->arg[2 + 2 * k] | e->arg[3 + 2 * k] << 8);
        daSCoin_c *c = w != COOP_WID_NONE ? (daSCoin_c *)coop_world_find(w) : 0;
        if (c == 0 || c->actor_id_value != PROFILE_SECRET_COIN || (c->md_cc_ac_c.flags & DCC_DISABLED))
            continue;
        coop_wps_scoin_gone(w);
        c->md_cc_ac_c.flags |= DCC_DISABLED;
        if (c->m_group_role != 1)
            c->mark_for_destruction();
    }
    if (e->arg[1] != 0 && e->arg[1] < 5) { /* the leader's count */
        dActor_c *a;
        for (a = dActor_c::find_with_actor_id(PROFILE_SECRET_COIN, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_SECRET_COIN, a))
            if (((daSCoin_c *)a)->m_group_role == 1 && ((daSCoin_c *)a)->m_collected_count < e->arg[1])
                ((daSCoin_c *)a)->m_collected_count = e->arg[1];
    }
}

/* ---- water rings ---- */
static void coop_wps_ring_frame(daWater_Ring_c *r) {
    CoopWorldEv e;
    if (r->m_state != &s_passed_state || coop_wps_has(s_wps.ring, 16, r->unique_id))
        return;
    s_wps.ring[s_wps.ringN++ & 15] = r->unique_id; /* ours: a puppet never passes one here */
    e.arg[0] = COOP_WPS_C_RING;
    e.arg[1] = (u8)r->m_ring_type;
    coop_wps_put_pos(e.arg + 2, &r->m_pos);
    if (coop_wps_send(&e, COOP_WID_NONE))
        WST(11);
}
static void coop_wps_ring_in(const CoopWorldEv *e) {
    FxVec3 p;
    dActor_c *a;
    daWater_Ring_c *best = 0;
    s32 bd = (COOP_WPS_RING_NEAR >> 12) * (COOP_WPS_RING_NEAR >> 12), d;
    coop_wps_get_pos(e->arg + 2, &p);
    for (a = dActor_c::find_with_actor_id(PROFILE_WATER_RING, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_WATER_RING, a)) {
        daWater_Ring_c *r = (daWater_Ring_c *)a;
        s32 dy = (a->m_pos.y - p.y) >> 12;
        if (r->m_state != &s_active_state || r->m_ring_type != e->arg[1] || a->should_be_killed)
            continue;
        if ((d = coop_wps_dist2(&a->m_pos, p.x, p.z) + dy * dy) < bd) {
            bd = d;
            best = r;
        }
    }
    if (best == 0) {
        WST(13);
        return;
    }
    s_wps.ring[s_wps.ringN++ & 15] = best->unique_id;
    best->set_state(&s_passed_state); /* (its spawner counts it: m_hit_ring, m_passed_ring) */
    WST(12);
}
/* the manta's and the jet's count: its star out here from our count (not a
   BORN's) goes out where it came (its spawner's place: the manta's, the
   jet's 100 below) */
static void coop_wps_spawner_frame(dActor_c *a) {
    CoopWpsSpawner *sp = 0;
    s32 n, done, id;
    int k;
    for (k = 0; k < COOP_WPS_SPAWNERS; k++)
        if (s_wps.sp[k].id == a->unique_id || s_wps.sp[k].id == 0) {
            sp = &s_wps.sp[k];
            break;
        }
    if (sp == 0)
        return;
    if (sp->id != a->unique_id) {
        sp->id = a->unique_id;
        sp->forced = 0;
        sp->count = 0;
    }
    if (a->actor_id_value == PROFILE_MANTA) {
        n = ((daManta_c *)a)->m_ring_count;
        done = 10;
        id = ((daManta_c *)a)->mStarID;
    } else {
        n = ((daWater_Hakidasi_c *)a)->m_rings_passed;
        done = 6;
        id = ((daWater_Hakidasi_c *)a)->mStarID;
    }
    if (sp->count == 5 && n == done && !sp->forced) {
        FxVec3 p = a->m_pos;
        if (a->actor_id_value != PROFILE_MANTA)
            p.y -= FX32_CONST(100);
        coop_wps_born_out(COOP_WPS_C_BORN, (u8)((id & 15) | 0x40), &p);
    }
    sp->count = n;
}

/* ---- star switches ---- */
static void coop_wps_switch_frame(daObjSwitch_c *w) {
    int k, f = -1;
    for (k = 0; k < COOP_WPS_SWS; k++) {
        if (s_wps.swId[k] == w->unique_id)
            break;
        if (s_wps.swId[k] == 0 && f < 0)
            f = k;
    }
    if (k == COOP_WPS_SWS) {
        if (f < 0)
            return;
        k = f;
        s_wps.swId[k] = w->unique_id;
        s_wps.swSt[k] = (s8)w->m_state;
        s_wps.swForced[k] = 0;
        return;
    }
    if (s_wps.swSt[k] == 0 && w->m_state == 1) { /* (SWITCH_STATE_IDLE to _PRESSED) */
        if (!s_wps.swForced[k]) {
            CoopWorldEv e;
            CoopWid id = coop_world_wid(w);
            e.arg[0] = COOP_WPS_C_PRESS;
            e.arg[1] = e.arg[2] = e.arg[3] = e.arg[4] = e.arg[5] = e.arg[6] = e.arg[7] = 0;
            if (id != COOP_WID_NONE && coop_wps_send(&e, id))
                g_coop_wps_st[14]++;
        }
        s_wps.swForced[k] = 0;
    }
    s_wps.swSt[k] = (s8)w->m_state;
}
static void coop_wps_press_in(dActor_c *a) {
    daObjSwitch_c *w = (daObjSwitch_c *)a;
    int k;
    if (a == 0 || a->actor_id_value != PROFILE_STAR_SWITCH || w->m_state != 0)
        return;
    for (k = 0; k < COOP_WPS_SWS; k++)
        if (s_wps.swId[k] == a->unique_id)
            s_wps.swForced[k] = 1;
    w->set_state(1); /* (on_ground_pounded's) */
    g_coop_wps_st[14] += 1 << 8;
}

/* ---- an event: the level's (COOP_WEV_LEVEL, a 0) or about object a (its class's: STAR, SILVER_STAR, STAR_SWITCH) ---- */
static void coop_wps_ev(dActor_c *a, const CoopWorldEv *e) {
    switch (e->arg[0]) {
    case COOP_WPS_C_RED: {
        CoopWid w = (CoopWid)(e->arg[2] | e->arg[3] << 8);
        if (coop_wps_red_note(e->arg[1], w, e->arg[4], 0))
            WST(1);
        coop_wps_red_check(e->arg[1], -1);
        break;
    }
    case COOP_WPS_C_TAKEN:
        coop_wps_taken_in(a, e);
        break;
    case COOP_WPS_C_SCOIN:
        coop_wps_scoin_in(e);
        break;
    case COOP_WPS_C_RING:
        coop_wps_ring_in(e);
        break;
    case COOP_WPS_C_PRESS:
        coop_wps_press_in(a);
        break;
    case COOP_WPS_C_BORN:
    case COOP_WPS_C_BORN_OLD:
        coop_wps_born_in(e);
        break;
    }
}
static void coop_wps_event(dActor_c *a, const CoopWorldEv *e) {
    if (e->type == COOP_WEV_CLASS)
        coop_wps_ev(a, e);
}
static void coop_wps_level_in(const CoopWorldEv *e) { coop_wps_ev(0, e); }

/* ---- a console arriving: our level's state, a few events a frame ----
   the stars taken, the stars with no id still out, the red coins taken, the
   secret coins passed */
static daStar_c *coop_wps_out_nth(int n) { /* our n-th star with no id still out (and in nobody's hands) */
    dActor_c *a;
    for (a = dActor_c::find_with_actor_id(PROFILE_STAR, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_STAR, a)) {
        daStar_c *s = (daStar_c *)a;
        if (coop_world_wid(a) != COOP_WID_NONE || a->should_be_killed || s->m_player != 0 || !coop_wps_star_kind_ok(s) || !s->m_bits.visible)
            continue;
        if (n-- == 0)
            return s;
    }
    return 0;
}
static void coop_wps_resend_step(void) {
    int sent = 0;
    CoopWorldEv e;
    while (sent < 3) {
        int c = s_wps.cursor, nb = s_wps.nTaken;
        daStar_c *o;
        if (c < nb) {
            CoopWpsTaken *t = &s_wps.taken[c];
            if (!(t->flags & 0x40)) { /* (one with its own id: dead there by its death table) */
                coop_wps_taken_ev(&e, t->id, t->kind, (u8)(t->flags | 0x20), t->x, t->z, t->y16);
                if (!coop_wps_send(&e, COOP_WID_NONE))
                    return;
            }
        } else if (c - nb < 8 && (o = coop_wps_out_nth(c - nb)) != 0) {
            u8 param = (u8)(o->create_param == 0x20 ? 0x20 : (o->mStarID & 15) | ((o->create_param & 0xf0) == 0x40 ? 0x40 : 0));
            if (!coop_wps_born_out(COOP_WPS_C_BORN_OLD, param, &o->m_pos))
                return;
        } else if (c - nb < 8) {
            s_wps.cursor = (u8)(nb + 8); /* (no more out) */
            continue;
        } else if (c - nb - 8 < s_wps.nRed) {
            CoopWpsRed *r = &s_wps.red[c - nb - 8];
            e.arg[0] = COOP_WPS_C_RED;
            e.arg[1] = r->filter;
            coop_wps_put16(e.arg + 2, r->wid);
            e.arg[4] = r->mine ? (u8)coop_world_me() : r->aid;
            e.arg[5] = e.arg[6] = e.arg[7] = 0;
            if (!coop_wps_send(&e, COOP_WID_NONE))
                return;
        } else if (c - nb - 8 - s_wps.nRed < (s_wps.nSc + 2) / 3) {
            int k, b = (c - nb - 8 - s_wps.nRed) * 3;
            e.arg[0] = COOP_WPS_C_SCOIN;
            e.arg[1] = s_wps.scCount;
            for (k = 0; k < 3; k++)
                coop_wps_put16(e.arg + 2 + 2 * k, b + k < s_wps.nSc ? s_wps.sc[b + k] : COOP_WID_NONE);
            if (!coop_wps_send(&e, COOP_WID_NONE))
                return;
        } else {
            s_wps.resend = 0;
            return;
        }
        s_wps.cursor++;
        sent++;
    }
}

/* ---- each frame, before the stage runs (frame.inc; coop_world_pkg_frame when the core has it) ---- */
extern "C" void coop_wps_frame(void) {
    daPly_c *me = g_players[0];
    dActor_c *a;
    u8 alive[COOP_WPS_SCS];
    u32 was[COOP_WPS_SEEN];
    u32 m;
    int k, nSeen = 0;
    if (me == 0)
        return;
    if (me->unique_id != s_wps.plyId) { /* another stage: everything starts over */
        MI_CpuClear8(&s_wps, sizeof(s_wps));
        s_wps.plyId = me->unique_id;
        for (k = 0; k < COOP_WPS_SCS; k++)
            s_wps.scSeen[k] = COOP_WID_NONE;
    }
    if (!coop_wps_in_session()) {
        s_wps.mask = 0; /* (the next session's members get our state) */
        return;
    }
    m = coop_world_members() & ~(1u << coop_world_me());
    if (m & ~s_wps.mask) {
        s_wps.resendT = COOP_WPS_RESEND_WAIT;
        s_wps.resend = 0;
    }
    s_wps.mask = m;
    if (s_wps.resendT != 0 && --s_wps.resendT == 0) {
        s_wps.resend = 1;
        s_wps.cursor = 0;
    }
    if (s_wps.resend)
        coop_wps_resend_step();
    s_wps.redLong = num_red_coins() >= COOP_WPS_RED_STAR ? (u16)(s_wps.redLong < 0xffff ? s_wps.redLong + 1 : s_wps.redLong) : 0;
    if (s_wps.redLong == COOP_WPS_RED_SETTLE) /* (the set short of 8: a coin taken elsewhere, the course's other part) */
        for (k = 1; k <= 7; k++)
            coop_wps_red_check((u8)k, -1);
    for (k = 0; k < s_wps.nTaken; k++)
        if (s_wps.taken[k].age < 0xffff)
            s_wps.taken[k].age++;
    MI_CpuClear8(alive, sizeof(alive));
    MI_CpuCopy8(s_wps.seen, was, sizeof(was));
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        switch (a->actor_id_value) {
        case PROFILE_STAR:
        case PROFILE_SILVER_STAR:
            coop_wps_star_frame((daStar_c *)a);
            if (a->create_param == 0x20 && a->actor_id_value == PROFILE_STAR && coop_world_wid(a) == COOP_WID_NONE && nSeen < COOP_WPS_SEEN) {
                if (!coop_wps_has(was, COOP_WPS_SEEN, a->unique_id) && !coop_wps_has(s_wps.born, 4, a->unique_id) && !a->should_be_killed)
                    coop_wps_born_out(COOP_WPS_C_BORN, 0x20, &a->m_pos); /* (the 100 coins' star, out here first) */
                s_wps.seen[nSeen++] = a->unique_id;
            }
            break;
        case PROFILE_SECRET_COIN:
            coop_wps_scoin_frame((daSCoin_c *)a, alive);
            break;
        case PROFILE_WATER_RING:
            coop_wps_ring_frame((daWater_Ring_c *)a);
            break;
        case PROFILE_MANTA:
        case PROFILE_WATER_HAKIDASI:
            coop_wps_spawner_frame(a);
            break;
        case PROFILE_STAR_SWITCH:
            coop_wps_switch_frame((daObjSwitch_c *)a);
            break;
        }
    }
    for (k = nSeen; k < COOP_WPS_SEEN; k++)
        s_wps.seen[k] = 0;
    for (k = 0; k < COOP_WPS_SCS && s_wps.scSeen[k] != COOP_WID_NONE; k++)
        if (!alive[k])
            coop_wps_scoin_gone(s_wps.scSeen[k]);
}
