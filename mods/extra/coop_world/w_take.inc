/* coop_world.cpp's part: the takes of shared objects (CORE-API.md §11.7: coop_world_take, COOP_WEV_TAKE).
   Included by classes.inc (one translation unit). Generic: WP-K's caps first, B's group 9 (coins,
   mushrooms) to build on it.
   - coop_world_take(a): our player's collect code, for a shared object it is about to take: 1, take it
     now; 0, not now.
   - A free take (no other player within COOP_WTAKE_NEAR of the object here) is taken now and goes out
     (COOP_WEV_TAKE arg[0] 0, arg[1] our aid), the authority's own too: the authority writes it down.
   - A disputed one is not taken: our ask goes out once (arg[0] 0, arg[1] COOP_WTAKE_ASK). The authority's
     verdict (arg[0] 1, arg[1] the aid that takes it) gives the object to the first take it hears of, a free
     one or an ask; it answers every ask, and a free take only when another came first. While the verdict
     for us holds (COOP_WTAKE_HOLD frames) coop_world_take gives 1; a lost ask gives 0 as long. Our asks and
     verdicts: COOP_WTAKE_MINE objects at once (two disputed in a row: a line of coins, two players on it).
   - A take that cannot go out (the queue full) is not taken: asked again at the next touch.
   - Every take and verdict about an object here goes to its class's event (CoopWorldClass.event, our
     verdicts too; not the asks, the authority's alone: coop_world_take_in): the class takes it on our verdict
     even if our player has left it (a cap puts our player's touch back), and does what another's take means
     to its copy. The core removes no copy itself.
   - The authority's book: the last COOP_WTAKE_BOOK takes, each with the unique_id of its copy there; an
     object made again (a respawning cap: a new actor, the same wid) is a new take. Emptied at a new level.
   - A level object with no line in the book whose death table bit is set here was taken before: under a
     former authority (a new one starts with no book), or out of the book. No one gets it: an ask has the
     verdict COOP_WTAKE_ASK, written down so, and every console takes that verdict as the object's KILL
     (coop_world_gone_in: a copy still alive somewhere, a console back in the level, goes). A free take of it
     stands (not undone, as below).
   - Not done (§11.7): a free take that loses a race (another's ask got there first) is not undone. Both
     see each other within COOP_WTAKE_NEAR unless a puppet is more than ~500 units behind.
   - Not done: a new authority, with no book, gives again what the former one gave if its own copy is not
     dead yet (that take still on its way here when the ask comes). */
#include "game/stage/area_ids.h"
#define COOP_WTAKE_NEAR (600 << 12)     /* another player this near the object: the authority decides */
#define COOP_WTAKE_HOLD 60              /* frames an ask waits for its verdict, a verdict holds */
#define COOP_WTAKE_BOOK 8               /* (a power of 2) */
#define COOP_WTAKE_MINE 4
#define COOP_WTAKE_ASK  0xff            /* (arg[1] of an ask: no one has it yet; of a verdict: no one, it is dead) */
#define COOP_WTAKE_MOUTH 0x60000        /* (MFLAG_YOSHI_MOUTH_A | MFLAG_YOSHI_MOUTH_B: on a tongue, in a mouth) */
unsigned int death_table_get_bit(int id); /* (stage_scene.cpp: this level's row) */
typedef struct CoopWTake {
    u32 uid;     /* its copy's unique_id at the authority (0: none there) */
    CoopWid w;
    u8 aid, on;
} CoopWTake;
typedef struct CoopWTakeMine {
    CoopWid w;
    u8 t, won; /* its frames left (0: a free line); 1 ours (the verdict, our free take), 0 asked or lost */
} CoopWTakeMine;
static struct {
    CoopWTake book[COOP_WTAKE_BOOK];
    CoopWTakeMine mine[COOP_WTAKE_MINE]; /* our asks and the verdicts for us, while their frames run */
} s_wt; /* (one struct: one clear at a new level) */
static u8 s_wtake_bn;
static s8 s_wtake_lvl;
/* our line for w (0: none); mk: a new one if none, the free line or the one nearest its end */
static CoopWTakeMine *coop_wtake_mine(CoopWid w, int mk) {
    CoopWTakeMine *m = 0;
    int k;
    for (k = 0; k < COOP_WTAKE_MINE; k++) {
        CoopWTakeMine *q = &s_wt.mine[k];
        if (q->t != 0 && q->w == w)
            return q;
        if (mk && (m == 0 || q->t < m->t))
            m = q;
    }
    if (m != 0)
        m->w = w;
    return m;
}
/* a take or a verdict about an object here: a coin's, a 1-up's, a silver star's is mods/coin.cpp's
   coop_take_in (in their overlay: on_turn_into_egg for its taker, as Yoshi's mouth); any other object's goes
   to its class's event (WP-K's caps: w_cap.inc) */
extern "C" int coop_take_in(dActor_c *a, int aid); /* (mods/coin.cpp) */
extern s8 num_red_coins(void); /* (d_s_stage_methods: every player's red coins here) */
extern "C" int coop_wps_red_hud(void); /* (w_star.inc: the HUD's red coins, the set's when more) */
extern short g_num_coins[]; /* (stage_scene.cpp: each player's coins, by its player number) */
static const CoopWorldEv *s_wtake_e; /* (WP-S 29/12) the take playing (coop_wtake_class): coop_take_in's, coop_wps_red_next (its red
                                        coin's number, arg[4]; x192: the coin into our set) */
/* our coins once our take of a stands (its event's arg[2-3]): a coin's 1, 2 or 5 more (yellow, red, blue);
   0xffff for what is not a coin */
static u32 coop_wtake_cnt(const dActor_c *a) {
    u32 k = a != 0 ? (u32)(a->actor_id_value - PROFILE_COIN) : 3u;
    return k < 3u ? (u32)(u16)(g_num_coins[0] + 1 + k + (k & 2)) : 0xffffu;
}
static void coop_wtake_class(const CoopWorldEv *e) {
    dActor_c *a = coop_world_find(e->wid);
    const CoopWorldClass *c;
    u32 sl;
    /* another's take of a coin, free or its verdict (an ask is not here): its taker's (arg[1]) coins after it
       (arg[2-3]: a free take's sender's; a verdict's, its asker's, 0xffff when another's take came first and
       told them, nk2 27/12: G12's coins row 2.3-2.8 s after a disputed take; 0xffff too for what is not a coin),
       now, as its blob sets them later (31 parts: up to 2.5 s, sc3 27/12), the coin here or not. Read off the
       coin here before, one gone or never made here (an enemy's, born on some consoles only) left its taker's
       count to the blob, held up to 5 s by a star's settle (COOP_STARS_SETTLE): BOT-S3's SSL 2 4J on l59q,
       Luigi's 4th coin 3.2 s behind on the two consoles of four that had no copy of it. A set, not an add: a
       take heard after its blob gives the blob's number again, never one more (num_coins, all players' coins,
       makes the 100 coins' star at our own take). Its red coins wait for the blob. No 100 coins' star here
       (WP-S: the taker's BORN comes after this event; coop_wps_h100 at the blob). Slot 0 is ours: our own
       collect counts it */
    if (e->arg[1] < 4 && *(const u16 *)(e->arg + 2) != 0xffff && (sl = s_w.s.slot[e->arg[1]]) - 1 < 3u)
        g_num_coins[sl] = (short)*(const u16 *)(e->arg + 2);
    if (a == 0 || (e->arg[1] == coop_world_me() && (a->m_flags & COOP_WTAKE_MOUTH)))
        return; /* (WP-K 29/12, x98) ours, on our Yoshi's tongue or in its mouth (licked while our ask waited for this
                   verdict): its swallow pays it, as the base game's (coop_world_egg). Paid here, on_turn_into_egg killed
                   it under the mouth's pointer (kill_and_track_in_death_table: no actor's end clears m_obj_in_mouth),
                   and the swallow paid it again out of a freed actor */
    s_wtake_e = e; /* (coop_take_in's: coop_wps_red_next) */
    if (coop_take_in(a, e->arg[1]))
        return;
    c = coop_world_class(a->actor_id_value);
    if (c != 0 && c->event != 0)
        c->event(a, e);
}
static void coop_wtake_ev(CoopWorldEv *e, CoopWid w, int verdict, int aid) {
    u32 sl;
    MI_CpuClear8(e, sizeof(*e));
    e->type = COOP_WEV_TAKE;
    e->wid = w;
    e->arg[0] = (u8)verdict;
    e->arg[1] = (u8)aid;
    *(u16 *)(e->arg + 2) = (u16)coop_wtake_cnt(coop_world_find(w)); /* (our coins after a take of ours, coop_wtake_class's:
                                                    a local event, arg + 2 at 6, aligned) */
    sl = (u32)coop_wps_red_hud() + 1; /* (WP-S 29/12) a red coin's number here, collect_red_coin's after it (never past 8: a 9
                                      stops the game, w_star.inc): the one shown at the others with the take (coop_take_in), not
                                      one from their counts (its blob before its take there: its count one past). (x190) The
                                      HUD's count, not num_red_coins(): the others' counters come on their blobs, held in a
                                      session's first COOP_COIN_KEEP frames while ours of their coins is ahead (TTM 2J, x178:
                                      Mario's 8 at Luigi's 0 for 10.9 s, his HUD at 8 from the set) */
    e->arg[4] = (u8)(sl > 8 ? 8 : sl);
}
/* a verdict (heard, or ours as the authority) */
static void coop_wtake_verdict(const CoopWorldEv *e) {
    int won = e->arg[1] == coop_world_me();
    CoopWTakeMine *m = coop_wtake_mine(e->wid, won); /* (another's: only if we asked) */
    if (m != 0) {
        m->t = COOP_WTAKE_HOLD; /* (won: taken now; lost: nothing as long) */
        m->won = (u8)won;
    }
    if (e->arg[1] == COOP_WTAKE_ASK)
        coop_world_gone_in((int)e->wid); /* (dead at the authority: here too, as its KILL) */
    g_coop_cine_ctx = 0; /* (WP-S: its payout is its taker's own action, not its sender's: a star it makes is its cinematic) */
    coop_wtake_class(e);
}
/* the authority: aid takes w (ask: it waits for the answer; cnt: its coins after it). The first take stands:
   its aid (-1: ours could not go out, not now) */
static int coop_wtake_decide(CoopWid w, int aid, int ask, u32 cnt) {
    dActor_c *a = coop_world_find(w);
    u32 uid = a != 0 ? a->unique_id : 0;
    CoopWTake *b = 0;
    CoopWorldEv v;
    int k, me = coop_world_me(), fresh = 0;
    for (k = 1; k <= COOP_WTAKE_BOOK && b == 0; k++) { /* (the latest first: with no copy here, w alone) */
        CoopWTake *q = &s_wt.book[(s_wtake_bn - k) & (COOP_WTAKE_BOOK - 1)];
        if (q->on && q->w == w && (a == 0 || q->uid == uid))
            b = q;
    }
    if (b == 0) {
        if (!ask && aid == me) {
            coop_wtake_ev(&v, w, 0, aid); /* (our free take goes out as a guest's does) */
            if (!coop_world_send(&v))
                return -1;
        }
        b = &s_wt.book[s_wtake_bn];
        s_wtake_bn = (u8)((s_wtake_bn + 1) & (COOP_WTAKE_BOOK - 1));
        b->uid = uid;
        b->w = w;
        b->aid = (u8)(w < COOP_WID_DIDS && death_table_get_bit(w) ? COOP_WTAKE_ASK : aid); /* (dead here: given
                   before, no one gets it) */
        b->on = 1;
        if (!ask)
            return aid;
        fresh = 1;
    } else if (b->aid == aid && !ask)
        return aid;
    coop_wtake_ev(&v, w, 1, b->aid);
    *(u16 *)(v.arg + 2) = (u16)(fresh ? cnt : 0xffff); /* (its asker's coins: it takes it; else another's take
                                                         came first, it told them) */
    if (!coop_world_send(&v) && b->aid == me) {
        b->on = (u8)!fresh; /* (our own ask's verdict: as if not heard yet) */
        return -1;
    }
    coop_wtake_verdict(&v);
    return b->aid;
}
extern "C" int coop_world_take(dActor_c *a) {
    CoopWid w = coop_world_wid(a);
    CoopWorldEv e;
    CoopWTakeMine *m;
    int aid, me = coop_world_me(), near = 0;
    if (!coop_world_on() || w == COOP_WID_NONE)
        return 1; /* (not shared: as retail) */
    m = coop_wtake_mine(w, 0);
    if (m != 0)
        return m->won; /* (ours, the next touches too, with nothing more sent; asked or lost: nothing as long) */
    for (aid = (a->m_flags & COOP_WTAKE_MOUTH) ? 4 : 0; aid < 4 && !near; aid++) { /* (x99: on our Yoshi's tongue or in
        its mouth, coop_wtake_frame's: its take free, the others not looked at; WP-Y puts no coin in a copy's mouth) */
        daPly_c *p = aid == me ? 0 : coop_world_player(aid);
        if (p != 0) {
            s32 dx = p->m_pos.x - a->m_pos.x, dy = p->m_pos.y - a->m_pos.y, dz = p->m_pos.z - a->m_pos.z;
            near = dx < COOP_WTAKE_NEAR && dx > -COOP_WTAKE_NEAR && dy < COOP_WTAKE_NEAR && dy > -COOP_WTAKE_NEAR &&
                   dz < COOP_WTAKE_NEAR && dz > -COOP_WTAKE_NEAR;
        }
    }
    if (coop_world_am_authority()) {
        aid = coop_wtake_decide(w, me, near, coop_wtake_cnt(a));
        if (aid < 0)
            return 0; /* (the queue full: again at the next touch) */
        near = aid != me;
    } else {
        coop_wtake_ev(&e, w, 0, near ? COOP_WTAKE_ASK : me);
        if (!coop_world_send(&e))
            return 0; /* (the queue full: again at the next touch, a free take too) */
    }
    m = coop_wtake_mine(w, 1);
    m->t = COOP_WTAKE_HOLD;
    m->won = (u8)!near; /* (asked, or lost here: nothing as long) */
    return !near;
}
/* a COOP_WEV_TAKE (coop_world_pkg_play) */
static void coop_world_take_in(const CoopWorldEv *e) {
    if (e->arg[0] == 1) {
        coop_wtake_verdict(e);
        return;
    }
    if (e->arg[1] != COOP_WTAKE_ASK)
        coop_wtake_class(e); /* (another's free take; an ask is for the authority only) */
    if (coop_world_am_authority())
        coop_wtake_decide(e->wid, e->from, e->arg[1] == COOP_WTAKE_ASK, *(const u16 *)(e->arg + 2));
}
/* each frame (coop_world_pkg_frame) */
static void coop_wtake_frame(void) {
    int k;
    dActor_c *x = g_players[0] != 0 ? g_players[0]->m_obj_in_mouth : 0;
    for (k = 0; k < COOP_WTAKE_MINE; k++)
        if (s_wt.mine[k].t != 0)
            s_wt.mine[k].t--;
    if (s_wtake_lvl != g_current_sublevel) {
        s_wtake_lvl = g_current_sublevel;
        MI_CpuClear8(&s_wt, sizeof(s_wt));
    }
    /* (WP-K 29/12, x99) a coin our Yoshi's tongue took: its take out now, free (an ask's verdict could not take it
       back from the mouth). The tongue's catch (check_tongue_hit, take_into_mouth) and the swallow that pays it
       (player_turn_mouthful_into_egg, coop_world_egg) never went through coop_world_take, and WP-Y leaves coins to
       the takes (coop_wpy_skip): the others' copy stood where it was till its KILL, some 0.6 s, went with no
       sparkle, and its taker's coins came with its blob, up to 2.5 s on. Now they end it as any take of another's
       (coop_take_in: its sparkle, a red one's number), its taker's count with it. Each frame it is in the mouth: our
       line (COOP_WTAKE_HOLD frames) sends it once; the swallow comes 8 frames after the tongue's return */
    if (x != 0 && (u32)(x->actor_id_value - PROFILE_COIN) < 3u)
        coop_world_take(x);
}
/* (WP-K, 28/12) a born coin's snapshot (classes.inc's COIN and BLUE_COIN lines): the common position one, then its
   horizontal speed (units a frame). spawn_coins gives each coin of a burst its own course and speed once made (a
   Spindrift's three: 10 to 33 units a frame); the copy is made with the course (coop_wdyn_make, its PLACE) and no
   speed, and the snapshot its maker puts with it (coop_wdyn_tell, before the coin ever ran: its step 0) brought none.
   The copy went up and down at its birth place while its maker's flew out: SL's Spindrift coins 305 to 443 apart for
   1.3 to 6.0 s (WP-S, l45lean), 615 apart, drawn on both screens, in 4P (l44). Its rise is each console's own: 36
   units a frame at its init, the same everywhere.
   Bit 7 (a coin's speed is 110 at most): the water still met (BGCH_DETECT_WATER, till StepProc's splash). The copy
   is put where its maker's is, three quarters of the way: one put under the surface before its own step met it
   never splashed, and the big splash was on its maker's screen only (BOT-S4's SL 1 2J s4zb 081842 and s4zg 092450,
   l50lean and l51: a Spindrift's coin in the icy water, the 221 on Mario's console, 0.5 and 0.7 s; its copy 36 away
   on Luigi's). Its maker's in the water and ours not yet: its big splash here, once (the water no longer met, as
   StepProc leaves it). Its sound and its slow sinking are not played here (room: the copy sinks as its maker's
   snapshots put it).
   (x35, the coordinator 29/12) Bits 0-6 at 0x7f, no coin's speed: its maker's at rest (BEHAVIOR_RESTING, state_rest:
   its timers alone). One come to rest on a slope stays there; its copy, made later with its own rise from its birth
   place, bounced and slid on down, each snapshot put it back three quarters of the way and its own bounce took it
   down again: BoB's by brick C at rest at y 305 on a 24-degree slope, its copies at the slope's foot (y 15), 800 away
   for 1.77 s on the three others' consoles (BOT-NAV's bob.4 4J 075525, l69). Here too then, at rest on its place
   (three puts: 63/64 of the gap, all of it past 400) */
#include "game/actors/item/coin.h"
#include "engine/particle/particle_engine.h"
#define COOP_WCOIN_DRY(a) \
    ((u32)(((const daCoin_c *)(a))->m_with_mesh_clsn.m_raycast_line.m_detect_flags & BGCH_DETECT_WATER) << 6)
#define COOP_WCOIN_REST 0x7f
#define COOP_WCOIN_RESTING 4 /* (coin.cpp's BEHAVIOR_RESTING: s_coin_states[4], state_rest) */
static void coop_wcoin_put(const dActor_c *a, u8 *d) {
    u32 v = (u32)(a->m_horz_speed >> 12);
    if (((const daCoin_c *)a)->m_behavior_type == COOP_WCOIN_RESTING)
        v = COOP_WCOIN_REST;
    d[COOP_WSNAP_POS] = (u8)(v | COOP_WCOIN_DRY(a));
    coop_world_put_pos(a, d);
}
static void coop_wcoin_take(dActor_c *a, const u8 *d, s32 age) {
    u32 v = d[COOP_WSNAP_POS], n = 1;
    a->m_horz_speed = (s32)((v << 25) >> 13); /* (bit 7 out) */
    if ((v & COOP_WCOIN_REST) == COOP_WCOIN_REST) { /* (x35) its maker's at rest */
        ((daCoin_c *)a)->m_behavior_type = COOP_WCOIN_RESTING;
        a->m_horz_speed = 0;
        n = 3;
    }
    while (n-- != 0)
        coop_world_take_pos(a, d, age);
    if (COOP_WCOIN_DRY(a) > v) { /* (ours 0x80, its maker's below: in the water) */
        ParticleFx::EffectSystem::new_big_splash(a->m_pos.x, a->m_pos.y, a->m_pos.z);
        ((daCoin_c *)a)->m_with_mesh_clsn.stop_detecting_water();
    }
}
