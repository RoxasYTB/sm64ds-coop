/* coop_world/w_star.inc: WP-S, the stars and the red coins with no lockstep
   (1.4). A part of classes.inc (coop_world.cpp, Thumb). What only a few
   levels have (secret coins, water rings, star switches) is w_star_lvl.inc's.

   What one console's player does to them is that console's; the others play
   it from its event:
   - red coins (daCoin_c::collect_red_coin: mods/coin.cpp calls here).
     Each console keeps the set of the level's red coins taken, whoever took
     them (our player, the others' events, the HITs our run of their puppets
     plays). Their star comes out where that set reaches 8 (the marker, 120
     above, as retail), on every console, never twice. A coin two players
     took before either knew stays the lowest aid's: the other gives its
     count back (its blob tells the rest, issue #52's way). A player's count
     is its own console's: here, its slot is its blob's (~50 frames on the
     way, longer as it changes again: 2-3.5 s for each coin, BOT-S6 s40), and
     its event's count at once.
   - stars. Our player's touch of one goes out as no HIT (coop_wps_meet): a
     puppet never takes one here. Ours taken goes out. Theirs taken goes here
     as coop_star_other had it in 1.3.9: gone, in that player's hands for its
     dance, our world let go; only its collector dances and leaves. One taken
     before it came out here (or before we knew it) goes as it comes.
   - the 100 coins' star: BORN, once (its event bit), where it came out.
   A console arriving in the level gets the set, the stars taken and the
   stars with no id still out, from each console there.

   The events: COOP_WEV_LEVEL keys 0x20-0x2f (coop_world_level_in, played
   even where no object is alive), COOP_WEV_CLASS with the same codes when
   they are about an object everywhere (a star's own id, a switch). */
#include "game/actors/item/coin.h"
#include "game/actors/item/power_star.h"
#include "game/actors/item/star_marker.h"
#include "game/stage/stage_events.h"
#include "game/stage/area_ids.h" /* (COURSE_KOOPA1: the courses with a coin record) */
#include "engine/save/save_file.h"
#include "game/game_mode.h"

extern int give_red_coins(int i, int amt);
extern s8 num_red_coins(void);
void collect_star_in_cur_level(int star_id);
extern "C" {
extern s8 g_num_red_coins[];
extern s8 g_num_stage_stars[];
extern short g_num_coins[];
extern unsigned char g_game_mode;
int sublevel_to_level(int);
int coop_hud_coins(void); /* (coop_native/title.inc: the HUD's coins, the team's) */
void coop_wps_star_other(daStar_c *s, daPly_c *q, u8 k); /* (players.inc) gone here, in q's hands for its dance */
}

#define COOP_WPS_C_RED   0x20 /* red coins taken: arg[1..6] three of the set's entries (wid | its star << 9 | by aid << 12,
                                 0xffff: none), arg[7] 1: sent to a console arriving (the coins go there), else its
                                 sender's count << 1 (its g_num_red_coins[0], after this coin) */
#define COOP_WPS_C_TAKEN 0x21 /* a star taken: arg[1] its key (coop_wps_key) | old 0x20 | by its own wid 0x40,
                                 arg[2] its kind (a silver star's: its taker's count after it, its number) | its talk
                                 kind << 4 (COOP_WPS_SHELL: a silver star taken on a shell, no dance), arg[3..5] x, z,
                                 y / 128,
                                 arg[6] the team's coins at the take (coop_hud_coins, 255 at most), its course's coin
                                 record (not old's: none) */
#define COOP_WPS_C_BORN  0x25 /* a star with no id out: arg[1] its param, arg[2..7] x, z, y (units) */
#define COOP_WPS_C_BORN_OLD 0x26 /* one out there before we came: the same, put as it stands (no cutscene) */
/* (0x22 secret coins, 0x24 star switches: w_star_lvl.inc; 0x23 water rings: w_star_rings.inc, their levels' overlays) */

#define COOP_WPS_REDS   16
#define COOP_WPS_TAKENS 8
#ifndef COOP_WPS_RED_STAR
#define COOP_WPS_RED_STAR 8       /* red coins a star (a lab build may lower it: tools' red7 variant) */
#endif
#define COOP_WPS_RED_SETTLE 150   /* frames: num_red_coins() at 8 with our set short of it, the star all the same */
#define COOP_WPS_RESEND_WAIT 30   /* frames from a new member to our level's state out to it */
#define COOP_WPS_FLY_WAIT 150     /* frames at most a star of ours on its way holds that back (a rise, a flight, a landing: 134) */
#define COOP_WPS_STAR_NEAR 2000   /* units */
#define COOP_WPS_SHELL 15 /* (WP-S 29/12, x133) the talk kind of a silver star taken on a shell (state_spin_and_end: no
                             dance; doors.inc's coop_star_puppet, the same value). A star's own are 0 to 3 */
#define COOP_WPS_STAR_GET_ANIM 0x6f /* the create_param of the retail's get-anim star (power_star.cpp STAR_PARAM_GET_ANIM) */
#define COOP_WPS_NEAR2(r) ((r) * (r))

struct CoopWpsTaken { u8 idf, kind, aid, age; s8 x, z, y; u8 coins; }; /* (idf: arg[1]'s, old aside; x, z, y / 128;
                                                                         coins: ours, the team's at the take, arg[6]) */
static struct {
    u32 plyId;              /* our player's unique_id: another one, another stage (everything starts over) */
    u32 mask;               /* the members our level's state went to */
    u32 sent;               /* the star of ours that went out (unique_id) */
    u32 hundred;            /* the 100 coins' star seen here (unique_id) */
    u16 red[COOP_WPS_REDS]; /* the set: wid | its star << 9 | its keeper's aid << 12 (ours: our count has it) */
    CoopWpsTaken taken[COOP_WPS_TAKENS];
    u8 nRed, nTaken, resend, cursor, resendT, redLong;
    u8 silT;                /* 7 - the last silver star's taker's aid + 1 (0: none heard of here): the Star Sphere's star's cinematic */
    u8 hold;                /* frames a star of ours on its way has held our state back (COOP_WPS_FLY_WAIT) */
} s_wps;
#if COOP_LOG
/* lab counters (debug builds with the journal, /api/mem at the xMAP's address):
   0 red coins of ours out 1 red coins in (new) 2 two takes: we gave ours back 3 two takes: theirs given back
   4 red stars out (the set at 8) 5 red stars out (num_red_coins() settled) 6 stars taken out 7 stars taken in (played)
   8 stars taken in, not here (kept) 9 BORN out 10 BORN in (put out) 11 rings out 12 rings in (played)
   13 rings in, none near 14 switches out | in << 8 15 events not sent (queue full) */
extern "C" u32 g_coop_wps_st[16];
u32 g_coop_wps_st[16];
#define WST(i) (g_coop_wps_st[i]++)
#define WSTN(i, n) (g_coop_wps_st[i] += (n))
#else
#define WST(i) ((void)0)
#define WSTN(i, n) ((void)0)
#endif

/* 1: every other member's record has come here: an authority picked now is
   picked knowing them all (coop_w_pick_auth), not a console arriving that
   takes itself for it (the level packages' rulings: w_star_tbox.inc,
   w_star_rings.inc) */
static int coop_wps_known(void) {
    u32 m = coop_world_members() & ~(1u << coop_world_me());
    int a;
    for (a = 0; a < 4; a++)
        if ((m >> a & 1) && coop_world_char_of(a) < 0)
            return 0;
    return 1;
}
/* ---- a level package's authority (w_star_tbox.inc, w_star_rings.inc) ----
   It rules once it knows every member (sure); it sends its state to a member
   arriving, when the authority is handed to it, and again a while after
   another one's ruling came to it once it had ruled (two of them, a moment).
   Each frame, what the package does now (COOP_WPA_*). */
#define COOP_WPA_OFF  1 /* no session: what waits for a ruling is dropped */
#define COOP_WPA_LOST 2 /* the authority another's now: ours waiting for a ruling go to it */
#define COOP_WPA_SURE 4 /* we rule from now on: ours waiting are ours to rule */
#define COOP_WPA_SYNC 8 /* our state out now */
typedef struct CoopWpa {
    u32 members;          /* the other members a frame ago */
    u8 auth, sure, ruled; /* the authority a frame ago (0xff: none); 1: we rule; 1: a ruling of ours out since */
    u8 syncT;             /* frames to our state out */
} CoopWpa;
static u32 coop_wps_auth(CoopWpa *s) {
    u32 m, au, r = 0;
    if (!coop_world_on()) {
        MI_CpuClear8(s, sizeof(*s));
        s->auth = 0xff;
        return COOP_WPA_OFF;
    }
    m = coop_world_members() & ~(1u << coop_world_me());
    if ((au = coop_world_authority()) != s->auth) {
        s->auth = (u8)au;
        if (!coop_world_am_authority()) {
            s->sure = s->ruled = 0;
            r = COOP_WPA_LOST;
        }
    }
    if (coop_world_am_authority() && !s->sure && coop_wps_known()) {
        s->sure = 1; /* (a member arriving, or the authority handed to us: ours stand, everyone's) */
        s->syncT = COOP_WPS_RESEND_WAIT;
        r |= COOP_WPA_SURE;
    }
    if ((m & ~s->members) && s->sure)
        s->syncT = COOP_WPS_RESEND_WAIT;
    s->members = m;
    if (s->syncT != 0 && --s->syncT == 0 && s->sure && m != 0)
        r |= COOP_WPA_SYNC;
    return r;
}
/* another console's ruling come: 1 play it (0: ours stand, we ruled: our state out again in a while) */
static int coop_wps_auth_in(CoopWpa *s) {
    if (!s->sure || !s->ruled)
        return 1;
    s->syncT = COOP_WPS_RESEND_WAIT;
    return 0;
}

/* out to every member: about object on (its class's event) or the level's
   (COOP_WEV_LEVEL); 0: not sent (the queue full) */
static int coop_wps_send(CoopWorldEv *e, CoopWid on) {
    e->type = on != COOP_WID_NONE ? COOP_WEV_CLASS : COOP_WEV_LEVEL;
    e->wid = on;
    if (coop_world_send(e))
        return 1;
    WST(15);
    return 0;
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
static int coop_wps_born_out(u32 code, u32 param, const FxVec3 *p);
extern "C" void coop_world_dyn_retell(dActor_c *a); /* (w_dyn.inc) */

#include "coop_world/w_star_lvl.inc"

/* ---- red coins ---- */
/* a star's key: its id | silver 0x10 | the 100 coins' 0x80 (its id is 0, as another's) */
static u32 coop_wps_key(const dActor_c *s) {
    return (((const daStar_c *)s)->mStarID & 15) | (s->actor_id_value == PROFILE_SILVER_STAR ? 0x10 : 0) |
           (s->create_param == 0x20 && s->actor_id_value == PROFILE_STAR ? 0x80 : 0);
}
static CoopWpsTaken *coop_wps_taken_of(u32 key) { /* a star with no id taken here or over there */
    CoopWpsTaken *t;
    for (t = s_wps.taken; t < s_wps.taken + s_wps.nTaken; t++)
        if ((t->idf & 0xdf) == key)
            return t;
    return 0;
}
static int coop_wps_star_kind_ok(const daStar_c *s) {
    return s->m_kind != daStar_c::KIND_OPEN_ANIM && s->m_kind != daStar_c::KIND_GET_ANIM;
}
/* a star of key (coop_wps_key) here with no id of its own, out and in
   nobody's hands: the nearest within COOP_WPS_STAR_NEAR of p (0: any) */
static daStar_c *coop_wps_star_near(u32 key, const FxVec3 *p) {
    dActor_c *b;
    daStar_c *s = 0;
    s32 bd = COOP_WPS_NEAR2(COOP_WPS_STAR_NEAR), d = 0;
    u16 prof = key & 0x10 ? PROFILE_SILVER_STAR : PROFILE_STAR;
    for (b = dActor_c::find_with_actor_id(prof, 0); b != 0; b = dActor_c::find_with_actor_id(prof, b))
        if (coop_wps_key(b) == (key & 0x9f) && !b->should_be_killed && coop_world_wid(b) == COOP_WID_NONE &&
            coop_wps_star_kind_ok((daStar_c *)b) && ((daStar_c *)b)->m_player == 0 &&
            (p == 0 || (d = coop_wps_dist2(&b->m_pos, p->x, p->z)) < bd)) {
            bd = d;
            s = (daStar_c *)b;
        }
    return s;
}
/* the set at 8 (or our count, settled), its star not out nor taken: out
   where retail puts it after the 8th coin (collect_red_coin): its marker's
   (find_star_marker), 120 above, flying there; area: the coin's (-1: not
   known) */
static void coop_wps_red_check(u32 filter, s8 area) {
    dActor_c *a;
    daStarBase_c *marker;
    daStar_c *star;
    FxVec3 pos;
    int k, n = 0;
    if (filter == 0 || filter > 7)
        return;
    for (a = dActor_c::find_with_actor_id(PROFILE_STARBASE, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_STARBASE, a))
        if (((daStarBase_c *)a)->mStarID == filter && ((daStarBase_c *)a)->m_state == 0)
            break;
    if ((marker = (daStarBase_c *)a) == 0 || marker->m_bits.spawned)
        return;
    for (k = 0; k < s_wps.nRed; k++)
        n += ((s_wps.red[k] >> 9) & 7) == filter;
    if (n < COOP_WPS_RED_STAR && (s_wps.redLong < COOP_WPS_RED_SETTLE || n == 0))
        return; /* (settled: a set we have a coin of only; a free marker of another star is not the red coins' star) */
    if (coop_wps_taken_of(filter) == 0 && coop_wps_star_near(filter, 0) == 0) {
        u8 kc = g_coop_cine_ctx, t = 0;
        for (k = 0; k < s_wps.nRed; k++)
            if (((s_wps.red[k] >> 9) & 7) == filter)
                t = (u8)((s_wps.red[k] >> 12 & 3) + 1); /* (the set's last coin's taker: its cinematic) */
        pos = marker->m_pos;
        pos.y += FX32_CONST(120);
        g_coop_cine_ctx = t;
        star = (daStar_c *)dActor_c::spawn(PROFILE_STAR, filter | 0x40, pos, 0, marker->m_area_id, -1);
        g_coop_cine_ctx = kc;
        if (star == 0)
            return;
        if (area != star->m_area_id)
            star->m_area_id = -1;
        star->add_star_marker();
        star->m_star_flags |= daStar_c::FLAG_COIN_REWARD;
        star->m_marker_id = marker->unique_id;
        WST(n >= COOP_WPS_RED_STAR ? 4 : 5);
        coop_wps_born_out(COOP_WPS_C_BORN_OLD, filter | 0x40, &pos); /* (WP-S 28/12, BOT-NAV's bitfs.1 on l61) */
    }
    marker->m_bits.spawned = 1; /* (out now, or taken already, or out: never again) */
}
/* the set's entry v (wid | its star << 9 | by aid << 12) taken (mine: by our
   player). Two takers of one coin: the lowest aid keeps it, on every console
   alike; we give ours back when we lose (our counters: our blob tells the
   others). Its index in the set (-1: no room). */
static int coop_wps_red_out(int k, u32 old);
static int coop_wps_red_note(u32 v, int mine) {
    u16 *r;
    u32 me = (u32)coop_world_me(), aid = v >> 12 & 3, ra, keep;
    for (r = s_wps.red; r < s_wps.red + s_wps.nRed; r++)
        if (((*r ^ v) & 0x1ff) == 0)
            break;
    if (r == s_wps.red + s_wps.nRed) {
        if (s_wps.nRed >= COOP_WPS_REDS)
            return -1;
        s_wps.nRed++;
        *r = (u16)(v & 0x3fff);
        if (!mine)
            WST(1);
        return r - s_wps.red;
    }
    ra = *r >> 12 & 3;
    keep = aid < ra ? aid : ra;
    if (keep != me && (mine || ra == me)) { /* (our count has it: given back) */
        if (g_num_red_coins[0] > 0)
            g_num_red_coins[0]--;
        g_num_coins[0] = (short)(g_num_coins[0] >= 2 ? g_num_coins[0] - 2 : 0);
        WST(2);
    }
#if COOP_LOG
    else if (keep == me && aid != ra)
        WST(3); /* (theirs: its console gives it back, from our event) */
#endif
    *r = (u16)((*r & 0xfff) | keep << 12);
    /* (30/12, x206) given back: our count goes out again. The others had it from our take, one coin more, till our next
       blob: 4.2 s, red coins and coins (the Metal Cap's cave 2J, both players on the 8 coins) */
    if (!mine && ra == me && keep != me)
        coop_wps_red_out(r - s_wps.red, (u32)g_num_red_coins[0] << 1);
    return r - s_wps.red;
}
/* the set's entries from k out, three an event (old: to a console arriving) */
static int coop_wps_red_out(int k, u32 old) {
    CoopWorldEv e;
    int j;
    e.arg[0] = COOP_WPS_C_RED;
    for (j = 0; j < 3; j++, k++)
        coop_wps_put16(e.arg + 1 + 2 * j, k < s_wps.nRed ? s_wps.red[k] : 0xffff);
    e.arg[7] = (u8)old;
    return coop_wps_send(&e, COOP_WID_NONE);
}
static void coop_wps_red_in(const CoopWorldEv *e) {
    int j;
    u32 sl = s_w.s.slot[e->from & 3];
    if (!(e->arg[7] & 1) && sl - 1 < 3u) {
        s8 n = (s8)(e->arg[7] >> 1);
        if (n < g_num_red_coins[sl] && g_num_coins[sl] >= 2)
            g_num_coins[sl] -= 2; /* (x206: one given back, its 2 coins with it) */
        g_num_red_coins[sl] = n; /* its sender's count, now: a set, as its blob's later */
    }
    for (j = 0; j < 3; j++) {
        u32 v = (u16)coop_wps_get16(e->arg + 1 + 2 * j);
        dActor_c *c;
        if (v == 0xffff)
            continue;
        coop_wps_red_note(v, 0);
        if ((e->arg[7] & 1) && (c = coop_world_find((CoopWid)(v & 0x1ff))) != 0 && c->actor_id_value == PROFILE_RED_COIN && !c->should_be_killed)
            ((daCoin_c *)c)->kill_and_track_in_death_table(); /* (taken before we came) */
        coop_wps_red_check(v >> 9 & 7, -1);
    }
}
/* (mods/coin.cpp: collect_red_coin's give_red_coins) red coin c taken by
   player: counted, into the set (ours out, its entry first: taken over there
   too, the lowest aid's console keeps it), its star if the set is at 8 */
extern "C" void coop_wps_red_count(daCoin_c *c, daPly_c *player) {
    CoopWid w = coop_world_wid(c);
    int mine = player == g_players[0], aid = mine ? coop_world_me() : coop_world_aid_of(player), k;
    give_red_coins(player->m_player_no, 1);
    if (!coop_world_on() || w == COOP_WID_NONE || aid < 0)
        return;
    k = coop_wps_red_note(w | (u32)c->m_spawn_filter << 9 | (u32)aid << 12, mine);
    if (mine && k >= 0 && coop_wps_red_out(k, (u32)g_num_red_coins[0] << 1)) /* (our count: after a give-back too) */
        WST(0);
    coop_wps_red_check(c->m_spawn_filter, c->m_area_id);
}
/* (mods/coin.cpp: collect_red_coin's star at the 8th) in a session, the set's (coop_wps_red_check) */
extern "C" int coop_wps_red_n(void) { return coop_world_on() ? 0 : num_red_coins(); }
/* (mods/coin.cpp: collect_red_coin's number and sound, coop_take_in's number for another's take) the number a red
   coin shows, never past 8: its btp has 9 frames (0-8), a 9 stops the game (btp_apply_frame's OS_Terminate, BOT-NAV's
   cx9 after a lab warp). In a session the count can be one past for a while: a coin two players took (till the
   loser gives it back), a taker's count heard before its take, a coin taken here that was gone elsewhere before an
   arrival heard of it */
static inline u32 coop_wps_red_cap(int n) { return n > 8 ? 8u : (u32)n; } /* (inline: G7b, 4 o less) */
extern "C" u32 coop_wps_red_shown(void) { return coop_wps_red_cap(coop_wps_red_hud()); } /* (x190: the HUD's, w_take.inc) */
/* (WP-S 29/12: coop_take_in's alone, in another's take of a red coin playing here: its taker's number, arg[4], w_take.inc)
   x192 (BOT-NAV's bob6 4J on l69): that coin, gone from our screen now, goes into the set now with its taker, so our HUD
   counts it and the 8th's star comes out as that coin goes, as at its taker's. Its taker's RED word (coop_wps_red_out,
   11 o) travels behind its TAKE in the world's queue: 29 o of events a block, every other block, the queue on only once
   every member acked it. At the 8th (the 7th's words still unacked, the star's after it) it came 134 to 151 vblanks after
   the coin went at the three others (the lab at 8.5 vbl/s), their HUD at 7 till then, the star with it. The word still
   comes: the same entry, nothing more (two takers: the lowest aid's, red_note's). Ours: our own collect's
   (coop_wps_red_count); no aid (0xff): nothing */
extern "C" u32 coop_wps_red_next(void) {
    const CoopWorldEv *e = s_wtake_e;
    daCoin_c *c = (daCoin_c *)coop_world_find(e->wid);
    if (e->arg[1] < 4) {
        coop_wps_red_note(e->wid | (u32)c->m_spawn_filter << 9 | (u32)e->arg[1] << 12, 0);
        coop_wps_red_check(c->m_spawn_filter, c->m_area_id);
    }
    return e->arg[4];
}
/* (mods/power_meter.cpp: render_red_coins) the HUD's red coins: num_red_coins(), or our set's when more (the level's
   red coins every member took, emptied at a stage's change only). A session's end (coop_sync_end) parks the others'
   counts (g_num_players 1) till the next one starts: our own alone there (B 28/12, QA's Secret Aquarium 4J, BOT-S6's
   s69: Wario's 8 gone some 3 s as Mario left with the star). In a session the two agree, but for a coin two took
   (num_red_coins() one past till its give-back) */
extern "C" int coop_wps_red_hud(void) {
    int n = num_red_coins();
    return n > s_wps.nRed ? n : s_wps.nRed;
}
/* the 100 coins' star when another member's coins brought the total there: no give_coins here for them (mods/coin.cpp's
   coop_take_in counts none: a member's count is its blob's, coop_native/boss_arena.inc), so no spawn_hundred_coin_star.
   Two members, each at its own coin within a blob's way (~45 frames) of the other's: each one saw 99, none came out.
   The authority's alone, as soon as a blob brings the count: over p, the member whose blob it was (its coins the last
   counted here), in no member's cinematic (mark 7, cine.inc: quiet here; its BORN too, its sender's mark); its own
   tests (bit 31, a course, 100 together). One out at its taker's already: its BORN, an event (a few frames), came
   before its count (a blob), bit 31 here. (p's own cinematic, p's mark in the BORN: 64 bytes more, past the budget) */
void spawn_hundred_coin_star(char *raw); /* (mods/coin.cpp) */
extern "C" void coop_wps_h100(daPly_c *p) {
    if (coop_world_am_authority() && coop_world_auth_final()) {
        g_coop_cine_ctx = 7; /* (no member's: quiet on every console) */
        spawn_hundred_coin_star((char *)p);
        g_coop_cine_ctx = 0;
    }
}

/* ---- stars ---- */
/* our player's collider met t: a star's meeting goes out as no HIT (its take is our event) */
static int coop_wps_meet(const dActor_c *t) { /* (a chest: its order is the authority's, w_star_tbox.inc) */
    return t->actor_id_value == PROFILE_STAR || t->actor_id_value == PROFILE_SILVER_STAR || t->actor_id_value == PROFILE_TREASURE_BOX;
}
/* star idf (arg[1]'s, old 0x20 aside) taken by aid at p: its entry (0: no room). A silver star's taker (idf's
   0x10), ours (coop_wps_taken_out) or another's (coop_wps_taken_in), is the Star Sphere's star's cinematic's */
static CoopWpsTaken *coop_wps_taken_note(u32 idf, u32 kind, u32 aid, const FxVec3 *p) {
    CoopWpsTaken *t;
    s32 x = p->x >> 19, z = p->z >> 19; /* (/128) */
    if ((s32)(idf << 27) < 0) /* (idf's 0x10: half the bytes) */
        s_wps.silT = (u8)(6 - aid); /* (7 - (aid + 1): our own aid's is ours, cine.inc) */
    for (t = s_wps.taken; t < s_wps.taken + s_wps.nTaken; t++)
        if (((t->idf ^ idf) & 0xdf) == 0 && ((idf & 0x40) || (t->x - x) * (t->x - x) + (t->z - z) * (t->z - z) < 25))
            return t; /* (the same one: 640 units) */
    if (s_wps.nTaken >= COOP_WPS_TAKENS)
        return 0;
    s_wps.nTaken++;
    t->idf = (u8)idf;
    t->kind = (u8)kind;
    t->aid = (u8)aid;
    t->age = 0;
    t->x = (s8)x;
    t->z = (s8)z;
    t->y = (s8)(p->y >> 19);
    return t;
}
static int coop_wps_taken_ev(const CoopWpsTaken *t, u32 old, CoopWid on) {
    CoopWorldEv e;
    e.arg[0] = COOP_WPS_C_TAKEN;
    e.arg[1] = (u8)(t->idf | old);
    e.arg[2] = t->kind;
    e.arg[3] = (u8)t->x;
    e.arg[4] = (u8)t->z;
    e.arg[5] = (u8)t->y;
    e.arg[6] = t->coins; /* (our take's: its course's coin record, coop_wps_taken_in; old's, none) */
    e.arg[7] = 0;
    return coop_wps_send(&e, on);
}
/* (B 28/12, d8: the user) the course's coin record to n if higher, as retail's at its taker (power_star.cpp): a course
   with a record only (from COURSE_KOOPA1 on none, the castle none), not in VS mode */
static void coop_wps_record(u32 n) {
    int lvl = sublevel_to_level(g_current_sublevel);
    if (g_game_mode != GAME_MODE_VS && (u32)lvl < COURSE_KOOPA1)
        SaveImage::set_coin_record_if_higher(lvl, (u8)n);
}
/* our player took s: out (by its own id when it has one: it lives there). Its record (d8, the user): the team's coins,
   read here once, set here at once and out in arg[6] for every console there, a silver star's aside. Retail's at its
   collect's end, its own coins (power_star.cpp, at its retail size), are never more: its taker still in its dance */
static void coop_wps_taken_out(daStar_c *s) {
    CoopWid w = coop_world_wid(s);
    u32 idf = coop_wps_key(s) | (w != COOP_WID_NONE ? 0x40 : 0), n = (u32)coop_hud_coins();
    CoopWpsTaken *t;
    u32 k = (idf & 0x10 ? (u32)g_num_stage_stars[g_players[0]->m_player_no] + 1 : s->m_kind & 15) |
            (s->m_state == daStar_c::STATE_SPIN_AND_END ? COOP_WPS_SHELL : s->pick_talk_state() & 15) << 4;
    if (n > 255)
        n = 255;
    s_wps.sent = s->unique_id;
    if (!(idf & 0x10))
        coop_wps_record(n);
    t = coop_wps_taken_note(idf, k, (u32)coop_world_me(), &s->m_pos);
    if (t != 0) {
        t->kind = (u8)k; /* (WP-S 29/12, x197: the 5 silver stars of a set have one key, its id's, and one entry by their
                            wid, their first's; each take after it went out with that one's number and talk kind: at the
                            others its number 1 again at its dance's end, its count to its blob 2 to 5 s later, x115's,
                            and a take on a shell a dance's, nothing seen, x133's. WP-S's 3 consoles on l70) */
        t->coins = (u8)n;
        if (coop_wps_taken_ev(t, 0, w))
            WST(6);
    }
}
/* s taken by aid's player on its console (old: before we knew, its dance over) */
static void coop_wps_star_gone(daStar_c *s, int aid, u32 kind, int old) {
    daPly_c *q = coop_world_player(aid);
    daStarBase_c *b;
    if (s->should_be_killed || s->m_player != 0)
        return; /* (ours too, both before either knew: both keep it, both dance) */
    WST(7);
    if (s->actor_id_value != PROFILE_SILVER_STAR) {
        if (g_game_mode != 1 && s->mStarID < 8 && s->m_home_state != daStar_c::STATE_WAIT_MARKER)
            collect_star_in_cur_level(s->mStarID); /* (the save: as the collector's) */
        /* (WP-S 29/12, the coordinator: BOT-NAV's l63b, Sunshine and the Fort, its box whole on Luigi's screen till the
           end) the Star Sphere's star (kind's KIND_SILVER_STARS, its taker's m_kind): its glass box breaks here at its take
           as at its taker's in that frame (check_pickup, a touch or Yoshi's tongue: the box's collect, its glass, shards
           300-302, hidden); one taken before we knew, hidden with nothing; one not shown here yet, never shown (its
           flags as its collect leaves them: held, hidden) */
        if ((kind & 15) == daStar_c::KIND_SILVER_STARS && (b = (daStarBase_c *)dActor_c::find_with_id(s->m_marker_id)) != 0) {
            if (!old && b->m_bits.visible)
                b->collect();
            b->m_flags = 1; /* (hold) */
        }
    } else
        s->m_talk_step = (u8)kind; /* (its number at its dance's end, coop_star_puppet: kind's low 4 bits) */
    /* (a silver star: no count here, its taker's blob brings it, from its give there (state_collect_talk): the Star
       Sphere's star comes out here as it does there, its mark (coop_wps_star_frame) in place since this event. A count
       here at the event came after that frame's marks: the star out unmarked, every console's camera taken). Its take
       here (WP-S 29/12, the coordinator: BOT-NAV's l63b Sunshine, 270 277 278 and its number at its taker's only) as a
       star's, in q's hands for its dance (coop_star_puppet, its sparkles 277 278; its trail 270 and its number there
       too, its taker's count after it), with no sound, count nor freeze here */
    if (!old && q != 0) {
        coop_wps_star_other(s, q, (u8)(kind >> 4));
        return;
    }
    s->m_bits.visible = 0;
    s->untrack_star(s->m_marker_slot);
    s->kill_and_track_in_death_table();
}
/* (WP-S 28/12, the coordinator: its fall in a pit) the silver star a hurt drops, our copy of another's (made: its
   dyn.inc line's): a free marker of its own, as its maker's has (drop_star's seek_new_marker; gate 1: no number; none
   free, none, as there), so its own fall in a pit puts it back on a marker (return_to_home) and not out, its maker's
   snapshots then on its maker's. And (WP-S 28/12, BOT-S6's s83 on l58) the star off its maker's count here at once,
   as there (drop_star's give_vs_stars -1): its blob brings it ~2 s later, and no blob comes in for 150 frames after
   a change of the silver stars counted here (coop_peer_counters): ours taking it within those 2 s counted it twice
   for 5 s (the HUD's silver stars; at a 5th, the sphere's star out here alone). Its blob's count after: the same (a
   set). Its SPAWN later than that blob (a long loss): one too few here till its next blob. One told again to a member
   new here (coop_world_dyn_retell, no maker: p 0): its marker, no count's change */
static void coop_wps_sdrop_born(dActor_c *a, dActor_c *p, int made) {
    if (made) {
        if (p != 0) {
            s8 *c = &g_num_stage_stars[((daPly_c *)p)->m_player_no];
            if (*c > 0)
                --*c;
        }
        /* (WP-S 29/12, x4: BoB 3 2J, a hurt Mario's three drops by the tree, each one's number on his screen only,
           1.8 s) and its number over its maker's puppet, its count after it, as drop_star's seek_new_marker(this, 0)
           shows it there (gate 0: STAR_NUMBER_DELAY_FRAMES on); none for one told again to a member new here */
        ((daStar_c *)a)->seek_new_marker((daPly_c *)p, p == 0);
    }
}
/* (WP-S 29/12, x73) a silver star that bounces off on its own (param 0x10: a Goomba's, Klepto's drop, an egg's), our
   copy of its maker's (made: its dyn.inc line's): a free marker of its own, as its maker's has (link_random_free_marker,
   retail's: a free one, none alive on it; the Goomba's here is, its star born dead), so its own fall in a pit puts it
   back home (return_to_home) and not out. None free, none: its draw's division by 0 gives index 0, its list's 0 (G7b's
   reading of _u32_div_f), where seek_new_marker would relink; its draw of g_actor_rng here harmless (the draws that must
   match go through coop_world_rng_in) */
static void coop_wps_sbounce_born(dActor_c *a, dActor_c *p, int made) {
    (void)p;
    if (made)
        ((daStar_c *)a)->link_random_free_marker();
}
/* (WP-S 29/12, x78: TTC 7 2J on l66, its silver stars at two places up to 47 s, 11,340 apart, on both screens and
   their maps) a silver star bouncing on its own (state_bounce: TTC 7's five, param 0x17, and x73's dropped ones) lands
   away from its closest player or toward its farthest (on_bounce_land), each console its own way from there. Its
   snapshot (its nearest player's console's, the level's own too): its place and step (coop_world_put_pos'), its
   heading (m_prev_angle.y, its bounces' way) in its angle's place; its spin (m_angle.y, update_model_matrix's) each
   console's own. One not bouncing (at home, on its way to a marker, taken) sends none */
static void coop_wps_sput(const dActor_c *a, u8 *d) {
    coop_world_put_pos(a, d);
    coop_w_put16(d + 6, (u16)a->m_prev_angle.y);
}
static void coop_wps_stake(dActor_c *a, const u8 *d, s32 age) {
    s16 spin = a->m_angle.y;
    coop_world_take_pos(a, d, age);
    a->m_prev_angle.y = (s16)coop_w_get16(d + 6);
    a->m_angle.y = spin;
}
static int coop_wps_swant(const dActor_c *a) { return ((const daStar_c *)a)->m_state == daStar_c::STATE_BOUNCE; }
static void coop_wps_taken_in(dActor_c *a, const CoopWorldEv *e) {
    u32 idf = e->arg[1];
    FxVec3 p;
    daStar_c *s;
    daPly_c *q;
    p.x = (s32)(s8)e->arg[3] << 19;
    p.z = (s32)(s8)e->arg[4] << 19;
    p.y = (s32)(s8)e->arg[5] << 19;
    coop_wps_taken_note(idf & 0xdf, e->arg[2], e->from, &p);
    /* (a star's take as it came, a silver star's aside: its taker's record here too, the team's coins at the take,
       d8. Its star here or not yet: the record is the course's) */
    if (!(idf & 0x30))
        coop_wps_record(e->arg[6]);
    if (idf & 0x40)
        s = a != 0 && coop_wps_meet(a) ? (daStar_c *)a : 0;
    else
        s = coop_wps_star_near(idf, &p); /* (no id: the nearest) */
    if (s == 0 || s->m_player != 0) {
        WST(8); /* (not out here yet: it goes as it comes. Or in someone's hands: ours, both took it before either knew,
                   both keep it; its taker's, this event again: its copy then gone at once, one at a time) */
        /* (WP-S 29/12, BOT-NAV's l64 WF 7 2J, x34: each screen had the star over its own player's head alone, the
           other one dancing with none) its taker's dance here with a star in its hands all the same, as its console
           shows it: a copy, the retail's get-anim star (no collision, star id, marker nor death table; out of our
           stars' events: coop_wps_star_kind_ok), in q's hands as one taken over there (coop_wps_star_other,
           coop_star_puppet: gone at its dance's end; one at a time). A silver star's: none (its number at its end) */
        if (!(idf & 0x30) && (q = coop_world_player(e->from)) != 0 &&
            (s = (daStar_c *)dActor_c::spawn(PROFILE_STAR, COOP_WPS_STAR_GET_ANIM, q->m_pos, 0, q->m_area_id, -1)) != 0)
            coop_wps_star_other(s, q, (u8)(e->arg[2] >> 4));
        return;
    }
    coop_wps_star_gone(s, e->from, e->arg[2], (idf & 0x20) != 0);
}
/* each frame, each star: ours taken goes out; one taken over there before it came out here goes. The Star Sphere's
   star (KIND_SILVER_STARS, not a switch's), its coming out not begun (m_appear_timer 0 till then): it comes out at
   the 5th silver star with the last silver star's taker's cinematic (s_wps.silT; the camera rule, cine.inc). Each
   console counts all players' silver stars: unmarked, it took every console's camera. Its first frame's mark it keeps
   (one changed on the way left its hold on our world: frozen); none heard of here, nobody's (7: a console come after
   the five). Two players' last two within the way's delay: the later one each console heard of is the other's (no
   cinematic then, never two).
   A star taken over there goes here while its entry is under 255 frames old: its copy here, late, into its taker's
   hands for its dance. One with its key later on is another one, given again, the take long over: it comes out (CCM's
   mother penguin, her baby brought back again by a player who came back into the level while another one stayed
   there: her star went at once, nothing after her words, on every console; G5). The red coins' and the 100 coins'
   stars never come out again all the same (coop_wps_red_check, coop_wps_born_in: the entry, whatever its age); the
   100 coins' one a console arriving puts out goes as before, at any age (its own count past 100 again) */
static void coop_wps_star_frame(daStar_c *s) {
    s32 st = s->m_state;
    CoopWpsTaken *t;
    if (!coop_wps_star_kind_ok(s))
        return;
    if (s->m_kind == daStar_c::KIND_SILVER_STARS &&
        ((s->m_star_flags & daStar_c::FLAG_SWITCH_STAR) | s->m_appear_timer | (u32)s->m_player) == 0)
        COOP_ACTOR_CINE(s) = (u8)(7 - s_wps.silT); /* (no hold nor near of its own before it. In someone's hands, none: one
                                                       taken over there before it came out here keeps its mark there, x134) */
    if (s->m_player != 0) {
        if (s->m_player == g_players[0] && s->unique_id != s_wps.sent &&
            ((st >= daStar_c::STATE_COLLECT_BEGIN && st <= daStar_c::STATE_COLLECT_TALK) || st == daStar_c::STATE_SAVE_MESSAGE ||
             st == daStar_c::STATE_SPIN_AND_END))
            coop_wps_taken_out(s);
        return;
    }
    /* (WP-S 29/12, x93: a star taken in the air spun on each screen at its own angle, 3 to 157 degrees apart, the
       one each console's had since it came out there) out, in nobody's hands, its spin (update_model_matrix's 16.875
       degrees a frame, m_angle.y nothing else's) from the level's clock: in its taker's hands the same on each */
    s->m_angle.y = (s16)(s_w.clock * 0xc00);
    if (coop_world_wid(s) == COOP_WID_NONE && !s->should_be_killed &&
        (t = coop_wps_taken_of(coop_wps_key(s))) != 0 && t->aid != (u8)coop_world_me() && (t->age != 255 || (t->idf & 0x80)) &&
        coop_wps_dist2(&s->m_pos, t->x << 19, t->z << 19) < COOP_WPS_NEAR2(COOP_WPS_STAR_NEAR))
        coop_wps_star_gone(s, t->aid, t->kind, t->age == 255); /* (its dance over by now: no picture) */
}

/* ---- the stars with no id that come out on one console only (BORN) ----
   the 100 coins' (its total crossed 100 there), a ring star (5 rings there),
   and to a console arriving, every one still out (COOP_WPS_C_BORN_OLD) */
static int coop_wps_born_out(u32 code, u32 param, const FxVec3 *p) {
    CoopWorldEv e;
    e.arg[0] = (u8)code;
    e.arg[1] = (u8)param;
    coop_wps_put_pos(e.arg + 2, p);
    if (!coop_wps_send(&e, COOP_WID_NONE))
        return 0;
    WST(9);
    return 1;
}
static void coop_wps_born_in(const CoopWorldEv *e) {
    u32 param = e->arg[1], id = param & 15, key = param == 0x20 ? 0x80 : id;
    FxVec3 p;
    daStar_c *s, *held;
    int old = e->arg[0] == COOP_WPS_C_BORN_OLD && param != 0x20;
    if (!old && param != 0x20)
        return; /* (a ring star: its level's package puts it, as its spawner does: w_star_rings.inc) */
    /* (WP-S 29/12, G5's R2 on WP-H's x72) one dropped there (its launch to its marker, 0x40: a Klepto's, falling
       off its claws, JANGO_STAR_PARAM_DROP) is out here too while our Klepto still has its own in its claws
       (KIND_HELD, 0x50): its word heard late (a loss of 0.4 s and more), ours held kept that one out, and once
       ours let go (w_jng_star.inc: no star falls) none was left here till the level's end */
    if (coop_wps_taken_of(key) != 0 || ((held = coop_wps_star_near(key, 0)) != 0 && !((param & 0x40) && held->m_kind == daStar_c::KIND_HELD)))
        return;
    coop_wps_get_pos(e->arg + 2, &p);
    /* (out there before we came: as it stands, no cutscene; a red coins' one, its marker done by the set) */
    s = (daStar_c *)dActor_c::spawn(PROFILE_STAR, old ? id : param, p, 0, -1, -1);
    if (s == 0)
        return;
    s->add_star_marker();
    /* (30/12, x204, jrb.2 2J on l73lean) the moray's, off its tail there before we came: our level made again, our
       moray had its own on its tail once more (48 s, ours alone). It goes; its unique id gone, the moray's behavior
       swims on without */
    if (held != 0 && g_current_sublevel == SUBLEVEL_KAIZOKU_IRIE)
        held->mark_for_destruction();
    if (param == 0x20) { /* the 100 coins' (spawn_hundred_coin_star): its bit, so ours never comes. Not read
                            first: a console arriving has it, the meeting's union of the blobs (coop_meet_sync,
                            its frame 3) brought it from the one the star is out on, before our state (frame 30) */
        Event::set_bit(31);
        s_wps.hundred = s->unique_id;
    }
    WST(10);
}

/* ---- an event: the level's (COOP_WEV_LEVEL, a 0: coop_world_level_in) or
   about object a (COOP_WEV_CLASS, its class's: STAR, SILVER_STAR,
   STAR_SWITCH; a COOP_WEV_STATE is no one's here) ---- */
static void coop_wps_ev(dActor_c *a, const CoopWorldEv *e) {
    if (e->type == COOP_WEV_STATE)
        return;
    switch (e->arg[0]) {
    case COOP_WPS_C_RED:
        coop_wps_red_in(e);
        break;
    case COOP_WPS_C_TAKEN:
        coop_wps_taken_in(a, e);
        break;
    case COOP_WPS_C_BORN:
    case COOP_WPS_C_BORN_OLD:
        coop_wps_born_in(e);
        break;
    default:
        coop_wps_lvl_ev(a, e);
        break;
    }
}

/* ---- a console arriving: our level's state, three events a frame: the
   stars taken, the stars with no id still out, the red coins taken, then
   w_star_lvl.inc's ---- */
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
    int sent, c, ok;
    for (sent = 0; sent < 3; sent++) {
        c = s_wps.cursor;
        ok = 1;
        if (c < s_wps.nTaken) {
            if (!(s_wps.taken[c].idf & 0x40)) /* (one with its own id: dead there by its death table) */
                ok = coop_wps_taken_ev(&s_wps.taken[c], 0x20, COOP_WID_NONE);
        } else if ((c -= s_wps.nTaken) < 4) {
            daStar_c *o = coop_wps_out_nth(c);
            if (o != 0) {
                if (o->m_state <= daStar_c::STATE_LAND && ++s_wps.hold < COOP_WPS_FLY_WAIT)
                    return; /* (WP-S x69) still on its way (its launch, rise, flight to its marker, landing): told
                        once it stops, where it stays. Told mid-flight, it was made there as it stood (a placed one),
                        up in its arc for good: BOT-NAV's sl.2 4J on l66, Luigi back in the course as the Chill Bully
                        fell, none of his own (B4_DIE how 2), his star 4 s in the air. Held at most COOP_WPS_FLY_WAIT
                        frames (one in an area not shown here stands still: retail's before_behavior); its count
                        from 0 at each round's start and after each one told (G7b: one refused at the end, the
                        queue full, told the next frame) */
                ok = coop_wps_born_out(COOP_WPS_C_BORN_OLD,
                                       o->create_param == 0x20 ? 0x20 : (o->mStarID & 15) | ((o->create_param & 0xf0) == 0x40 ? 0x40 : 0), &o->m_pos);
            } else
                s_wps.cursor = (u8)(s_wps.nTaken + 3); /* (no more out) */
        } else if ((c -= 4) * 3 < s_wps.nRed)
            ok = coop_wps_red_out(c * 3, 1);
        else if ((ok = coop_wps_lvl_resend(c - (s_wps.nRed + 2) / 3)) < 0) {
            s_wps.resend = 0;
            return;
        }
        if (!ok)
            return; /* (the queue full: again next frame) */
        s_wps.cursor++;
        s_wps.hold = 0;
    }
}

#if COOP_DEBUG
/* (the lab's, debug builds only: the camera rule's proof, read every frame by its watch, hot=) what our
   console showed and let our player do at the end of the last frame: [0] g_global_timer [1] the level clock
   [2] g_next_actor_update_mask [3] the camera's flags [4..6] its look [7..9] its place [10] its focus actor
   [11] our player's state [12] its no-control kind | its input's held keys << 16 [13] its stick's magnitude
   [14] the Chain Chomp: state | step << 8 | timer << 16 (0xffffffff: none) [15] its mark | chain broken << 8 |
   its gate's disabled << 16 | its post's steps left << 24 [16] the newest star (the last in the actor list):
   state | camera step << 16 (0xffffffff: none) [17..19] its place [20] its mark | unique id << 8 */
#include "game/camera/camera.h"
#include "engine/task/frame_counters.h"
#include "engine/input/controller_state.h"
#include "game/actors/enemy/chain_chomp.h"
#include "game/actors/object/chain_chomp_fence.h"
#include "game/actors/object/stump.h"
extern dCamera_c *g_camera;
extern unsigned int g_next_actor_update_mask;
extern PadInputState g_controller_inputs[];
extern "C" u32 g_coop_cine_dbg[24];
u32 g_coop_cine_dbg[24];
static void coop_wps_cine_dbg(daPly_c *me) {
    u32 *d = g_coop_cine_dbg;
    dCamera_c *c = g_camera;
    daWanwan_c *w = (daWanwan_c *)dActor_c::find_with_actor_id(PROFILE_WANWAN, 0);
    dActor_c *s, *t = 0;
    for (s = dActor_c::find_with_actor_id(PROFILE_STAR, 0); s != 0; s = dActor_c::find_with_actor_id(PROFILE_STAR, s))
        if (!s->should_be_killed)
            t = s;
    d[0] = (u32)g_global_timer;
    d[1] = (u32)coop_world_clock();
    d[2] = g_next_actor_update_mask;
    if (c != 0) {
        d[3] = c->m_flags;
        d[4] = (u32)c->lookAt.x; d[5] = (u32)c->lookAt.y; d[6] = (u32)c->lookAt.z;
        d[7] = (u32)c->pos.x; d[8] = (u32)c->pos.y; d[9] = (u32)c->pos.z;
        d[10] = (u32)c->m_focus_actor;
    }
    d[11] = (u32)me->m_state;
    d[12] = me->m_no_ctrl_kind | (u32)g_controller_inputs[0].held << 16;
    d[13] = (u32)(u16)g_controller_inputs[0].mag;
    d[14] = 0xffffffffu;
    d[15] = 0;
    if (w != 0 && !w->should_be_killed) {
        daObjWanwanShutter_c *f = (daObjWanwanShutter_c *)dActor_c::find_with_id(w->m_fence_unique_id);
        daObjPile_c *p = (daObjPile_c *)dActor_c::find_with_id(w->m_stump_unique_id);
        d[14] = (u32)(u8)w->m_state | (u32)w->m_release_step << 8 | (u32)w->m_action_timer << 16;
        d[15] = COOP_ACTOR_CINE(w) | (u32)w->m_chain_broken << 8 | (u32)(f != 0 ? f->m_disabled : 0xff) << 16 |
                (u32)(p != 0 ? p->m_steps_left : 0xff) << 24;
    }
    d[16] = 0xffffffffu;
    d[17] = d[18] = d[19] = d[20] = 0;
    if (t != 0) {
        d[16] = (u32)(u16)((daStar_c *)t)->m_state | (u32)((daStar_c *)t)->m_cam_seq << 16;
        d[17] = (u32)t->m_pos.x; d[18] = (u32)t->m_pos.y; d[19] = (u32)t->m_pos.z;
        d[20] = COOP_ACTOR_CINE(t) | (u32)t->unique_id << 8;
    }
}
#endif
/* ---- each frame, before the stage runs (coop_world_pkg_frame) ---- */
#ifndef COOP_WPS_TEST
#define COOP_WPS_TEST 0 /* 1 (a lab test build only: the tools' tst variant): g_coop_wps_test, at the end */
#endif
#if COOP_WPS_TEST
static void coop_wps_test_frame(void);
#endif
extern "C" void coop_wps_frame(void) {
    daPly_c *me = g_players[0];
    dActor_c *a;
    u32 m;
    int k;
    if (me == 0)
        return;
    if (me->unique_id != s_wps.plyId) { /* another stage: everything starts over */
        MI_CpuClear8(&s_wps, sizeof(s_wps));
        s_wps.plyId = me->unique_id;
        coop_wps_lvl_clear();
    }
#if COOP_WPS_TEST
    coop_wps_test_frame();
#endif
#if COOP_DEBUG
    coop_wps_cine_dbg(me);
#endif
    /* (WP-S 29/12, x165, WP-C's found: before the session's test) our count at 8 for COOP_WPS_RED_SETTLE frames, the
       set's star out if none is. A member gone at 2 players, our 8th coin taken before its parked counters came back
       here (coop_sync_end, then their fold) counted ours alone (coop_wps_red_n: num_red_coins out of a session), and
       its fold's 8 waited here for a session that was over: no star till the level's exit. Alone ever, the set is
       empty and red_check gives up (n 0); the marker's spawned bit and the taken list keep a second star out */
    if (num_red_coins() < COOP_WPS_RED_STAR)
        s_wps.redLong = 0;
    else if (s_wps.redLong < 255 && ++s_wps.redLong == COOP_WPS_RED_SETTLE) /* (the set short of 8: a coin with no id) */
        for (k = 1; k <= 7; k++)
            coop_wps_red_check((u32)k, -1);
    if (!coop_world_on()) {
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
        s_wps.hold = 0;
        for (a = dActor_c::find_with_actor_id(PROFILE_SILVER_STAR, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_SILVER_STAR, a))
            if (COOP_WID_IS_DYN((CoopWid)a->m_death_table_id) && !a->should_be_killed)
                coop_world_dyn_retell(a); /* (a hurt's star, ours or a copy: WP-S 28/12, WP-H's st12 on l61) */
    }
    if (s_wps.resend)
        coop_wps_resend_step();
    for (k = 0; k < s_wps.nTaken; k++)
        if (s_wps.taken[k].age < 255)
            s_wps.taken[k].age++;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        if (a->actor_id_value == PROFILE_STAR || a->actor_id_value == PROFILE_SILVER_STAR) {
            coop_wps_star_frame((daStar_c *)a);
            if (a->create_param == 0x20 && a->actor_id_value == PROFILE_STAR && a->unique_id != s_wps.hundred && !a->should_be_killed &&
                coop_world_wid(a) == COOP_WID_NONE) {
                s_wps.hundred = a->unique_id; /* (the 100 coins' star, out here first) */
                coop_wps_born_out(COOP_WPS_C_BORN, 0x20, &a->m_pos);
            }
        } else
            coop_wps_lvl_actor(a);
    }
    coop_wps_lvl_frame_end();
}

/* ---- the levels' own parts, in their overlays (CORE-API.md §10; coop_world/lv_pkgs.inc: coop_lvNN_wps):
   the water rings in Dire, Dire Docks (their spawners, the manta ray and the jet, are in no other level, any
   star: the lab's scan, ringscan2.py), the treasure chests in Jolly Roger Bay's cave, its ship and Dire, Dire
   Docks (the decomp's course data: objscan.py) ---- */
#include "game/stage/area_ids.h"
#include "game/actors/object/water_ring.h"
#include "game/actors/object/manta_ray.h"
#include "game/actors/object/jet_stream.h"
#include "game/actors/object/treasure_chest.h"
#include "game/actors/object/lava_puzzle_piece.h"
#include "game/actors/object/lava_puzzle_manager.h"
#include "audio/sound_player.h"
#include "audio/sound_ids.h"
extern daWater_Ring_c::MachineState s_passed_state;
extern daWater_Ring_c::MachineState s_active_state;
extern void play_bank3_sound_at_position(unsigned int id, const FxVec3 *v); /* (as mods/coin.cpp has it) */
/* Jolly Roger Bay: its four chests */
#define COOP_WPT(n) coop_lv08_t_##n
#pragma section coop_lv08 begin
#include "coop_world/w_star_tbox.inc"
CoopLvPkg coop_lv08_wps = {COOP_LV_MAGIC, SUBLEVEL_KAIZOKU_IRIE, {0, 0, 0}, 0, coop_lv08_t_frame, 0, coop_lv08_t_in, 0, 0, 0,
                           0, &coop_lv08_t_tab};
#pragma section coop_lv08 end
#undef COOP_WPT
/* its ship: one chest */
#define COOP_WPT(n) coop_lv09_t_##n
#pragma section coop_lv09 begin
#include "coop_world/w_star_tbox.inc"
CoopLvPkg coop_lv09_wps = {COOP_LV_MAGIC, SUBLEVEL_KAIZOKU_SHIP, {0, 0, 0}, 0, coop_lv09_t_frame, 0, coop_lv09_t_in, 0, 0, 0,
                           0, &coop_lv09_t_tab};
#pragma section coop_lv09 end
#undef COOP_WPT
/* Dire, Dire Docks: its manta ray and its jet, its three chests */
#define COOP_WPR(n) coop_lv18_##n
#define COOP_WPT(n) coop_lv18_t_##n
#define COOP_WPR_MANTA 1
#define COOP_WPR_BANK 1 /* (dead 28/12) its rings' code in OV090, the manta ray's bank (w_star_rings.inc) */
#pragma section coop_lv18 begin
#include "coop_world/w_star_rings.inc"
#include "coop_world/w_star_tbox.inc"
static void coop_lv18_both_frame(void) {
    coop_lv18_frame();
    coop_lv18_t_frame();
}
static int coop_lv18_both_in(const CoopWorldEv *e) {
    return coop_lv18_t_in(e) || coop_lv18_level_in(e);
}
CoopLvPkg coop_lv18_wps = {COOP_LV_MAGIC, SUBLEVEL_WATER_LAND, {0, 0, 0}, 0, coop_lv18_both_frame, 0, coop_lv18_both_in, 0, 0, 0,
                           coop_lv18_clk, &coop_lv18_t_tab};
#pragma section coop_lv18 end
#undef COOP_WPR
#undef COOP_WPT
#undef COOP_WPR_MANTA
#undef COOP_WPR_BANK

/* Lethal Lava Land: its puzzle's reward, its pieces' hold (w_star_puzzle.inc) */
#define COOP_WPZ(n) coop_lv14_z_##n
#pragma section coop_lv14 begin
#include "coop_world/w_star_puzzle.inc"
CoopLvPkg coop_lv14_wps = {COOP_LV_MAGIC, SUBLEVEL_FIRE_LAND, {0, 0, 0}, 0, coop_lv14_z_frame, 0, coop_lv14_z_in, 0, 0, 0,
                           coop_lv14_z_clk /* (its pieces' whole cycles jumped, WP-L) */};
#pragma section coop_lv14 end
#undef COOP_WPZ

#if COOP_WPS_TEST
/* ---- g_coop_wps_test (a lab test build only, never lean or release): code | n << 8, written by the lab
   (cmd 6), played once here by our player, then 0. Not a teleport: our player does not move, and what it
   does goes out as in a game. A help for the sync's logic, not its proof (the bot's own input is):
     1 the jet's ring passed (its state, as check_player_pass: its launcher counts it, m_hit_ring), 2 the
       manta's: n 0 the next one (the row's next slot; the oldest one at 0), n > 0 the n-th live one after it
     3 the chest of order n touched (as update_closed: in front of it, its timer at 0)
     4 the blue coin switch pressed (as on_stood_on: a ground pound)
     5 Lethal Lava Land's puzzle: n 1 its reward at our pieces' next wrap (as its manager gives it, a player
       within 1000: kept till then), n 2 our coins of it gone (as our player's take: no coin counted), n 3 a
       piece touched (as its stood_on by our player) ---- */
extern "C" volatile u32 g_coop_wps_test;
volatile u32 g_coop_wps_test = 0;
static void coop_wps_test_ring(dActor_c *a, s32 *ids, s32 count, s32 read, s32 write, u32 n) {
    s32 k, i;
    dActor_c *r;
    for (k = 0; k < COOP_WPR_SLOTS; k++) {
        i = (count == 0 ? write + k : read + 1 + k) % COOP_WPR_SLOTS;
        if (ids[i] == 0 || (r = dActor_c::find_with_id((u32)ids[i])) == 0 || r->actor_id_value != PROFILE_WATER_RING ||
            r->should_be_killed || ((daWater_Ring_c *)r)->m_state != &s_active_state || ((daWater_Ring_c *)r)->m_spawner != a) {
            if (count != 0 && n == 0)
                return; /* (the row's next one not out yet) */
            continue;
        }
        if (n-- != 0)
            continue;
        ((daWater_Ring_c *)r)->m_texture_transformer.speed = FX32_CONST(4);
        ((daWater_Ring_c *)r)->set_state(&s_passed_state);
        return;
    }
}
static void coop_wps_test_chest(daPly_c *me, u32 order) {
    dActor_c *a;
    daObjTbox_c *b = 0;
    int open = 0, n = 0;
    for (a = dActor_c::find_with_actor_id(PROFILE_TREASURE_BOX, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_TREASURE_BOX, a)) {
        n++;
        if (((daObjTbox_c *)a)->m_order == order)
            b = (daObjTbox_c *)a;
        else if (((daObjTbox_c *)a)->m_state != COOP_WPT_CLOSED)
            open++;
    }
    if (b == 0 || b->m_state != COOP_WPT_CLOSED || b->m_state_timer != 0)
        return;
    if (open + 1 == (int)order) {
        if (n == (int)order) {
            b->spawn_sound_obj(0);
            b->m_is_last_chest = 1;
        } else
            sound_play_bank2_2_d(NCS_SE_SYS_CORRECT_CHIME);
        play_bank3_sound_at_position(me->m_is_underwater ? NCS_SE_SCT_BOXOPEN_WATER : NCS_SE_SCT_BOXOPEN, &b->m_cam_space_pos);
        b->set_state(COOP_WPT_OPENING);
        return;
    }
    b->m_state_timer = COOP_WPT_WRONG_FRAMES;
    me->shock(me->m_is_metal ? 0 : 1);
    for (a = dActor_c::find_with_actor_id(PROFILE_TREASURE_BOX, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_TREASURE_BOX, a))
        if (a != b)
            ((daObjTbox_c *)a)->set_state(COOP_WPT_CLOSED);
}
static void coop_wps_test_frame(void) {
    u32 t = g_coop_wps_test, n = t >> 8;
    daPly_c *me = g_players[0];
    dActor_c *a;
    if (t == 0 || me == 0)
        return;
    g_coop_wps_test = 0;
    if ((t & 0xff) == 1) {
        for (a = dActor_c::find_with_actor_id(PROFILE_WATER_HAKIDASI, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_WATER_HAKIDASI, a))
            if (((daWater_Hakidasi_c *)a)->m_no_rings == 0) {
                daWater_Hakidasi_c *h = (daWater_Hakidasi_c *)a;
                coop_wps_test_ring(a, (s32 *)h->m_spawned_i_ds, h->m_rings_passed, h->m_matched_slot, h->m_spawned_head, n);
                break;
            }
    } else if ((t & 0xff) == 2) {
        if ((a = dActor_c::find_with_actor_id(PROFILE_MANTA, 0)) != 0)
            coop_wps_test_ring(a, ((daManta_c *)a)->m_ring_i_ds, ((daManta_c *)a)->m_ring_count, ((daManta_c *)a)->m_ring_read,
                               ((daManta_c *)a)->m_ring_write, n);
    } else if ((t & 0xff) == 3)
        coop_wps_test_chest(me, n);
    else if ((t & 0xff) == 4) {
        daObjBC_Switch_c *w = coop_wps_bc();
        if (w != 0 && !w->m_pressed)
            w->m_pressed = 1;
    } else if ((t & 0xff) == 5 && (a = dActor_c::find_with_actor_id(PROFILE_FL_COIN, 0)) != 0) {
        daObjFl_Coin_c *m = (daObjFl_Coin_c *)a;
        daObjFl_Puzzle_c *q = (daObjFl_Puzzle_c *)dActor_c::find_with_actor_id(PROFILE_FL_PUZZLE, 0);
        if (n == 1 && q != 0 && m->m_phase == 0) {
            if (q->m_step_index == 0 && q->m_step_timer == 1 && q->m_state == PIECE_STATE_WAIT)
                m->m_phase = 1; /* (the wrap's frame: the pieces let out their coins in this stage) */
            else
                g_coop_wps_test = t; /* (till our wrap) */
        } else if (n == 2) {
            for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a))
                if (a->actor_id_value == PROFILE_COIN && ((daCoin_c *)a)->m_puzzle_manager_id == (s32)m->unique_id)
                    a->mark_for_destruction();
        } else if (n == 3 && q != 0)
            q->m_had_clsn = 1;
    }
}
#endif
