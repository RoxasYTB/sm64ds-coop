/* coop_world.cpp's part (classes.inc includes it): WP-G, the enemies that
   grab a player, with no lockstep (include/coop_world.h).

   A Chuckya (HOLHEI) lifts a player, spins with it and throws it: retail
   gives a player held by an object no way out of st_grabbed but its
   grabber's be_thrown (no mash out, no Exit course: can_pause is 0 for a
   player off the ground). So every grab must end, on every console:
    - the victim's console decides (rule V): its own copy of the Chuckya
      grabs its own player, at once, as retail; the grab goes out
      (COOP_WG_GRAB, a COOP_WEV_CLASS on the Chuckya) and the Chuckya is the
      victim's (claimed) while it holds it. Every other console puts its
      copy in its lift, the victim's puppet in its hands by its truth, and
      keeps its copy spinning till the victim's throw comes (COOP_WG_THROW,
      its angle): it throws then, the way the victim's did;
    - its retail state machine ends the grab on the victim's console, and
      nothing of ours may stop it there: no snapshot, no event changes a copy
      that holds our own player (the core keeps it alive too: a KILL waits
      while our player is in its hands, coop_player_has);
    - the net (each frame, our player in st_grabbed by an object): its
      grabber gone (its unique_id finds it no more, its death bit set: a KILL
      taken), or a Chuckya that holds us no more (another state, another
      player in m_held), or held longer than retail ever does (COOP_WG_MAX),
      or its death on another console (COOP_WG_DEAD, sent there) releases
      our player at once (be_thrown, as the Chuckya's own throw) and logs it;
    - our player out of its grab by something else (a hit: st_grabbed keeps
      the vulnerable flags) leaves no stale grab: the Chuckya's m_held and
      our m_grabbed_by_actor are cleared (else its throw would come later,
      from wherever we are, and nothing else could grab us), and the others
      let their copy's spin go (COOP_WG_END).
   A copy on another console never holds the puppet (m_held 0 there): the
   puppet's own console decides its throw (G7a refuses be_thrown on a puppet
   anyway), and a pointer to a puppet would dangle once its member leaves.
   A member that leaves (or its grab that never ends there) lets our copy's
   spin go: it throws empty-handed, as the victim's console's does then.

   A player that grabs a Chuckya from behind and throws it is G5's grab
   token (COOP_WH_*, codes 0xf0 and up: coop_world_held_event), when it is
   in the build.

   The others (Heave-Ho, Bubba, Klepto, Ukiki, Fwoosh) never hold a player's
   state: Heave-Ho knocks the player back (knock_back), Bubba eats it (die),
   Klepto and Ukiki take its cap and hurt it, Fwoosh blows it away
   (blow_away) and its cap off: each state ends by itself. Each victim's
   console decides with its own copy (the core's HIT replays the meeting on
   the others' copies with the puppet, whose effect functions do nothing:
   coop_ply_vulnerable, G7a's guards; its cap: WP-K's cap_loss.inc). Their
   place comes from the nearest player's console (snapshots). */
#include "game/actors/enemy/chuckya.h"

extern "C" {
extern daPly_c::MachineState st_grabbed;
}
struct HolheiState;
extern HolheiState s_lift_state, s_lift_loop_state, s_throw_state, s_grabbed_state, s_holhei_thrown_state, s_walk_state;
unsigned int death_table_get_bit(int id); /* (retail, stage_scene.cpp: this level's death bit of id, 0 for id < 0; as coop_actors.cpp) */

#ifndef PROFILE_BAKUBAKU
#define PROFILE_BAKUBAKU 228 /* (Bubba: g_profile_bakubaku's id, 0xe4; not in profile_ids.h) */
#endif
#ifndef FBASE_STATE_ALIVE
#define FBASE_STATE_ALIVE 1 /* (process_root.h's) */
#endif

#define COOP_WG_MAX 120  /* frames: retail's longest Chuckya grab is ~103 (lift 32, loop 20-51, its throw's frame 20) */
#define COOP_WG_HOLD 150 /* frames another console's copy spins at most, waiting for its victim's throw */
#define COOP_WG_N 4      /* the others' grabs followed at once (one a victim) */
#define COOP_WG_SPIN 0x500 /* DEG(7.03): a Chuckya's spin a frame in its loop (st_lift_loop_main) */
/* the class's codes (COOP_WEV_CLASS arg[0]) */
#define COOP_WG_GRAB 1  /* its victim's console: it grabbed our player; arg[1..2] its angle */
#define COOP_WG_THROW 2 /* its throw begins (its victim flies at the throw's frame 20); arg[1..2] its angle */
#define COOP_WG_END 3   /* our player out of its hands with no throw; arg[1] how (COOP_WG_HOW_*) */
#define COOP_WG_DEAD 4  /* it died here, a member's player in its hands there */
/* how a grab ended with no throw (log 381, COOP_WG_END) */
#define COOP_WG_HOW_GONE 1   /* its grabber gone (or its death bit set) */
#define COOP_WG_HOW_NOHOLD 2 /* the Chuckya holds us no more (another state, another one in its hands) */
#define COOP_WG_HOW_LONG 3   /* held past COOP_WG_MAX */
#define COOP_WG_HOW_DEAD 4   /* it died on another console */
#define COOP_WG_HOW_OUT 5    /* our player out of st_grabbed by something else (a hit) */

#if COOP_DEBUG
/* lab counters: 0 GRAB out 1 THROW out 2 END out 3 DEAD out 4 GRAB in (a copy in its lift) 5 THROW in
   (a copy's throw) 6 END in 7 DEAD in (our grab let go by it) 8 let go: grabber gone 9 let go: too long
   10 let go: holds us no more 11 out by something else (stale grab cleared) 12 frames a copy's spin held
   13 GRAB in left (ours or a player's in its hands) 14 another grabber's (not a Chuckya) gone 15 longest grab */
u16 g_coop_wpg_st[16];
#define WGST(i) (g_coop_wpg_st[i]++)
#else
#define WGST(i) ((void)0)
#endif

/* our player's grab (its console decides) */
static struct {
    dActor_c *by;    /* its grabber (0: none) */
    u32 uid;         /* ...its unique_id: a pointer alone could be a new actor's */
    u16 prof;        /* ...its profile (read once: a grabber gone may be freed memory) */
    CoopWid w;
    u16 n;           /* frames held */
    s16 ang;         /* its angle, the last frame it was alive */
    u8 sent, thrown; /* GRAB out (claimed); THROW out */
} s_wgv;
/* the others' grabs, as their victims' consoles said (our copy spins till the throw) */
static struct CoopWgR {
    CoopWid w;
    u8 aid, on, thrown, seen; /* seen: our copy alive since the GRAB */
    u16 n;
} s_wgr[COOP_WG_N];

/* its death bit set here (a KILL applied, or its own death) */
#define coop_wg_dead_bit(w) ((w) < COOP_WID_DIDS && death_table_get_bit((int)(w)) != 0)
static void coop_wg_send(CoopWid w, int code, s32 v) {
    CoopWorldEv e;
    if (w == COOP_WID_NONE)
        return;
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_CLASS;
    e.wid = w;
    e.arg[0] = (u8)code;
    e.arg[1] = (u8)v;
    e.arg[2] = (u8)(v >> 8);
    coop_world_send(&e);
}
/* a Chuckya's grab states: 1 lift, 2 its loop, 3 its throw, 4 in a player's hands, 5 thrown by one, 0 the rest */
static int coop_wg_st(const daHolhei_c *h) {
    const HolheiState *s = h->m_state;
    return s == &s_lift_state ? 1 : s == &s_lift_loop_state ? 2 : s == &s_throw_state ? 3 :
           s == &s_grabbed_state ? 4 : s == &s_holhei_thrown_state ? 5 : 0;
}

/* ---- the victim's console: our player ---- */
/* let our player go now (a grab that cannot end by itself): thrown as the Chuckya throws */
static void coop_wg_let_go(daPly_c *p, int alive, int how) {
    dActor_c *g = s_wgv.by;
    if (alive && s_wgv.prof == PROFILE_HOLHEI && ((daHolhei_c *)g)->m_held == p)
        ((daHolhei_c *)g)->m_held = 0; /* (its throw would come later, from wherever we are) */
    p->m_grabbed_by_actor = 0; /* (first: be_thrown reads its grabber's kind through it, maybe freed) */
    p->be_thrown(FX32_CONST(40), FX32_CONST(80), s_wgv.ang); /* (st_thrown) */
    coop_log(381, s_w.s.F, how, s_wgv.n);
    if (s_wgv.sent)
        coop_wg_send(s_wgv.w, COOP_WG_END, how);
    s_wgv.by = 0;
}
static void coop_wg_victim(void) {
    daPly_c *p = g_players[0];
    dActor_c *g = p != 0 ? p->m_grabbed_by_actor : 0;
    if (p != 0 && g != 0 && p->m_state == &st_grabbed) {
        int alive;
        if (g != s_wgv.by) { /* a new grab (its grabber set this frame: alive) */
            s_wgv.by = 0;
            if (g->actor_id_value == PROFILE_PLAYER)
                return; /* (a player's grab: its mash ends it, G7b's) */
            s_wgv.by = g;
            s_wgv.uid = g->unique_id;
            s_wgv.prof = g->actor_id_value;
            s_wgv.w = coop_world_wid(g);
            s_wgv.n = 0;
            s_wgv.ang = g->m_angle.y;
            s_wgv.sent = s_wgv.thrown = 0;
            coop_log(380, s_w.s.F, s_wgv.w, s_wgv.prof);
        }
        s_wgv.n++;
#if COOP_DEBUG
        if (s_wgv.n > g_coop_wpg_st[15])
            g_coop_wpg_st[15] = s_wgv.n;
#endif
        alive = dActor_c::find_with_id(s_wgv.uid) == g && !g->should_be_killed &&
                g->alive_state == FBASE_STATE_ALIVE; /* (a dying one is still listed, its behavior off) */
        if (!alive || coop_wg_dead_bit(s_wgv.w)) {
            if (s_wgv.prof == PROFILE_HOLHEI)
                WGST(8);
            else
                WGST(14);
            coop_wg_let_go(p, alive, COOP_WG_HOW_GONE);
            return;
        }
        s_wgv.ang = g->m_angle.y;
        if (g->actor_id_value != PROFILE_HOLHEI)
            return; /* (King Bob-omb: the boss package's; only its going is ours to watch) */
        {
            daHolhei_c *h = (daHolhei_c *)g;
            int st = coop_wg_st(h);
            if (h->m_held != p || st < 1 || st > 3) {
                WGST(10);
                coop_wg_let_go(p, 1, COOP_WG_HOW_NOHOLD);
                return;
            }
            if (s_wgv.n > COOP_WG_MAX) {
                WGST(9);
                coop_wg_let_go(p, 1, COOP_WG_HOW_LONG);
                return;
            }
            if (!s_wgv.sent) {
                s_wgv.sent = 1;
                coop_world_claim(s_wgv.w); /* (ours while it holds us: its place from us) */
                coop_wg_send(s_wgv.w, COOP_WG_GRAB, (u16)h->m_prev_angle.y);
                WGST(0);
            }
            if (st == 3 && !s_wgv.thrown) {
                s_wgv.thrown = 1;
                coop_wg_send(s_wgv.w, COOP_WG_THROW, (u16)h->m_prev_angle.y);
                WGST(1);
            }
        }
        return;
    }
    if (s_wgv.by == 0)
        return;
    /* out of its grab: by its throw (be_thrown cleared m_grabbed_by_actor), or by something else */
    if (p != 0 && p->m_grabbed_by_actor == s_wgv.by) {
        dActor_c *b = s_wgv.by;
        if (dActor_c::find_with_id(s_wgv.uid) == b && s_wgv.prof == PROFILE_HOLHEI &&
            ((daHolhei_c *)b)->m_held == p)
            ((daHolhei_c *)b)->m_held = 0;
        p->m_grabbed_by_actor = 0;
        WGST(11);
        coop_log(381, s_w.s.F, COOP_WG_HOW_OUT, s_wgv.n);
        if (s_wgv.sent && !s_wgv.thrown) {
            coop_wg_send(s_wgv.w, COOP_WG_END, COOP_WG_HOW_OUT);
            WGST(2);
        }
    }
    s_wgv.by = 0;
}

/* ---- the others' grabs ---- */
/* (dead, l69) the Chuckya's class code (its event and its take with coop_wg_r, its put) in OV062, its bank's
   (chuckya.cpp; stage_scene.cpp s_level_actor_banks, bank 0 at 1), loaded and dropped with every Chuckya: the core
   calls a class only with one of its objects here (coop_w_snap_in, its events, dyn.inc's put), so OV062 is in.
   Code only (tools/fast_mod_build.py OV_SECTIONS): s_wgr and s_wgv stay resident */
#pragma define_section coop_ov062 ".coop_ov062" ".coop_ov062_bss" RWX
#pragma section coop_ov062 begin
static struct CoopWgR *coop_wg_r(CoopWid w, int aid, int make) {
    int k, free = -1;
    for (k = 0; k < COOP_WG_N; k++) {
        if (s_wgr[k].on && s_wgr[k].w == w && s_wgr[k].aid == aid)
            return &s_wgr[k];
        if (!s_wgr[k].on && free < 0)
            free = k;
    }
    if (!make)
        return 0;
    if (free < 0)
        free = 0; /* (full: the oldest goes) */
    s_wgr[free].w = w;
    s_wgr[free].aid = (u8)aid;
    s_wgr[free].on = 1;
    s_wgr[free].thrown = s_wgr[free].seen = 0;
    s_wgr[free].n = 0;
    return &s_wgr[free];
}
#pragma section coop_ov062 end
/* (x227, 30/12) aid's puppet, its player struggling in a's hands there (King Bob-omb's too, w_b2.inc): posed by a's
   hand here as its owner's is by its own a's (update_grabbed_pose), with no shadow. Without, drawn standing at its
   place, its heading its owner's m_angle.y, the one it was taken at, while a swings it round. Each frame: undone at
   the next one's start (coop_wg_frame_others). By its animation, not a's state: its throw is its owner's */
#define coop_wg_pose(q, a) \
    if ((q)->m_char_file_base == (PLAYER_ANIM_STRUGGLE << 2)) { \
        (q)->m_grabbed_by_actor = (a); \
        (q)->m_hide_shadow = 1; \
    }
static void coop_wg_frame_others(void) {
    int k;
    for (k = 1; k < 4; k++) {
        daPly_c *q = g_players[k];
        dActor_c *g;
        if (q != 0 && (g = q->m_grabbed_by_actor) != 0 && g != g_players[0] && g != g_players[1] && g != g_players[2] &&
            g != g_players[3]) { /* (compared only: it may be gone) */
            q->m_grabbed_by_actor = 0;
            q->m_hide_shadow = 0;
        }
    }
    for (k = 0; k < COOP_WG_N; k++) {
        struct CoopWgR *r = &s_wgr[k];
        dActor_c *a;
        if (!r->on)
            continue;
        a = coop_world_find(r->w);
        if (a == 0 || a->actor_id_value != PROFILE_HOLHEI) {
            if (r->seen && coop_wg_dead_bit(r->w) && ((coop_world_members() >> r->aid) & 1)) {
                coop_wg_send(r->w, COOP_WG_DEAD, 0); /* (its victim's console lets it go now) */
                WGST(3);
            }
            r->on = 0;
            continue;
        }
        r->seen = 1;
        if (!((coop_world_members() >> r->aid) & 1) || ++r->n > COOP_WG_HOLD) {
            r->on = 0; /* (its victim gone, or its throw never came: our copy goes on alone) */
            continue;
        }
        {
            daHolhei_c *h = (daHolhei_c *)a;
            daPly_c *q = coop_world_player(r->aid);
            if (q != 0 && q != g_players[0])
                coop_wg_pose(q, a)
            if (!r->thrown && h->m_held == 0 && h->m_state == &s_lift_loop_state && h->m_state_timer <= 1) { /* (our own grab's spin: its own, the two at once, COOP_WG_GRAB) */
                h->m_state_timer = 2; /* (spinning till its victim's throw comes) */
                WGST(12);
            }
        }
    }
}
/* a COOP_WEV_CLASS about a Chuckya */
#pragma section coop_ov062 begin
static void coop_wg_holhei_event(dActor_c *a, const CoopWorldEv *e) {
    daHolhei_c *h = (daHolhei_c *)a;
    daPly_c *me = g_players[0];
    s16 ang = (s16)(e->arg[1] | e->arg[2] << 8);
    struct CoopWgR *r;
    int st, mine;
#if defined(COOP_WH_GRAB)
    if (e->arg[0] >= 0xf0) {
        (void)coop_world_held_event(a, e); /* (G5: a player grabs it, throws it) */
        return;
    }
#endif
    if (e->type != COOP_WEV_CLASS)
        return;
    st = coop_wg_st(h);
    mine = me != 0 && h->m_held == me; /* (our player in its hands, or carrying it: ours decides) */
    switch (e->arg[0]) {
    case COOP_WG_GRAB:
        r = coop_wg_r(e->wid, e->from, 1);
        r->thrown = 0;
        r->n = 0;
        coop_log(382, s_w.s.F, e->wid, e->from * 10 + st);
        if (mine || st >= 4) {
            WGST(13); /* (two grabs at once: each console's own copy ends its own) */
            return;
        }
        r->seen = 1;
        h->m_held = 0;
        h->m_horz_speed = 0;
        h->m_prev_angle.y = h->m_angle.y = ang;
        if (st == 0)
            h->change_state(&s_lift_state);
        WGST(4);
        return;
    case COOP_WG_THROW:
        r = coop_wg_r(e->wid, e->from, 0);
        if (r != 0)
            r->thrown = 1;
        coop_log(383, s_w.s.F, e->wid, e->from * 10 + st);
        if (mine || st < 1 || st > 3)
            return;
        h->m_prev_angle.y = h->m_angle.y = ang;
        if (st != 3)
            h->change_state(&s_throw_state);
        WGST(5);
        return;
    case COOP_WG_END:
        r = coop_wg_r(e->wid, e->from, 0);
        if (r != 0)
            r->on = 0; /* (no throw will come: its spin ends by itself) */
        coop_log(384, s_w.s.F, e->wid, e->from * 10 + e->arg[1]);
        WGST(6);
        return;
    case COOP_WG_DEAD:
        coop_log(384, s_w.s.F, e->wid, e->from * 10 + 9);
        if (me != 0 && s_wgv.by == a && me->m_state == &st_grabbed && me->m_grabbed_by_actor == a) {
            WGST(7);
            coop_wg_let_go(me, 1, COOP_WG_HOW_DEAD);
            a->poof_dust();
            a->kill_and_track_in_death_table(); /* (dead there: ours goes as well, no grab again first) */
        }
        return;
    }
}
#pragma section coop_ov062 end

/* ---- snapshots ---- */
/* the walkers' place (coop_world_take_pos), its heading kept: these actors move by m_prev_angle,
   which behavior() copies into m_angle each frame */
static void coop_wg_take_pos(dActor_c *a, const u8 *d, s32 age) {
    if (a->m_flags & (ACTOR_FLAG_HELD | ACTOR_FLAG_CARRIED))
        return; /* (in a player's hands: the holder's) */
#if defined(COOP_WH_GRAB)
    if (coop_world_held_by(coop_world_wid(a)) >= 0)
        return; /* (held, as the grab token says (w_held.inc), its puppet's hands not there yet. Thrown, it runs off
            on its own legs at once, its decider's places taken (a thrown thing's 300 frames, COOP_WH_FLY, are for what
            lands). Not by ACTOR_FLAG_THROWN either: the thief Ukiki's code never clears it, and its give-back is a
            throw (drop_actor of a NOT_THROWABLE one: st_throw). A copy thrown by its holder's puppet (dc20441) took
            none of its decider's places again and went its own way: off the truth from 3 s after the throw (228 at
            most) up to the run's end, 13.8 s later, unseen there (BOT-S4's s4zi 101637, l51) */
#else
    if (a->m_flags & ACTOR_FLAG_THROWN)
        return; /* (thrown by one: the holder's) */
#endif
    coop_world_take_pos(a, d, age);
    a->m_prev_angle.y = a->m_angle.y;
}
/* a Chuckya's: its place and its grab state (12 bytes) */
#pragma section coop_ov062 begin
static void coop_wg_holhei_put(const dActor_c *a, u8 *d) {
    coop_world_put_pos(a, d);
    d[11] = (u8)coop_wg_st((const daHolhei_c *)a);
}
static void coop_wg_holhei_take(dActor_c *a, const u8 *d, s32 age) {
    daHolhei_c *h = (daHolhei_c *)a;
    int st = coop_wg_st(h);
    s16 ang;
    if (g_players[0] != 0 && h->m_held == g_players[0])
        return; /* (our player in its hands: our copy ends our grab, as it is) */
    if (st >= 4 || (a->m_flags & (ACTOR_FLAG_HELD | ACTOR_FLAG_CARRIED)))
        return; /* (in a player's hands, or thrown by one) */
#if defined(COOP_WH_GRAB)
    if (coop_world_held_pinned(coop_world_wid(a)) >= 0)
        return;
#endif
    coop_world_take_pos(a, d, age);
    h->m_prev_pos_x = a->m_pos.x; /* (its edge stop's own copy of its place) */
    h->m_prev_pos_y = a->m_pos.y;
    h->m_prev_pos_z = a->m_pos.z;
    if (st != 0 && d[11] < st)
        return; /* (taken before its victim's throw, ours begun: its place only, the throw's angle kept) */
    ang = (s16)(d[6] | d[7] << 8);
    if (st == 2 && d[11] == 2)
        ang = (s16)(ang + COOP_WG_SPIN * age); /* (both spinning: where its spin is now) */
    h->m_prev_angle.y = h->m_angle.y = ang;
    if (h->m_state == &s_walk_state)
        h->m_target_ang_y = ang; /* (its heading, not our own walk's pick) */
}
#pragma section coop_ov062 end

static s8 s_wg_level = -2; /* the level s_wgv and s_wgr are of (their wids are its death ids) */
static void coop_wg_frame(void) {
    if (!s_w.on || s_w.s.level != s_wg_level) {
        s_wg_level = s_w.s.level;
        s_wgv.by = 0;
        MI_CpuClear8(s_wgr, sizeof(s_wgr));
        return;
    }
    coop_wg_victim();
    coop_wg_frame_others();
}
/* the package's class lines (classes.inc, WP-G's block) */
#define COOP_WCLASS_WPG_WALKER(p) {(p), COOP_WSNAP_POS, COOP_WCF_NEAREST | COOP_WCF_CLAIM, coop_world_put_pos, coop_wg_take_pos, 0}
/* the Klepto (JANGO): its place sent even with no other player within COOP_WNEAR. After a theft only the victim's
   copy holds the cap (each console's Klepto carries its local player's, WP-K), and update_circle_state pitches a
   Klepto holding nothing at its spawn's height (y -400 in THI tiny), one holding something at its path node's (200):
   with no snapshot, the witness's copy dived ~650 under the victim's for up to 1.2 s at a time (a4 26/12, the witness
   at entry 5, 3000-3250 off). It flies high and is seen from afar; one actor a level. */
#define COOP_WCLASS_WPG_FLYER(p) {(p), COOP_WSNAP_POS, COOP_WCF_NEAREST | COOP_WCF_CLAIM | COOP_WCF_ALWAYS, coop_world_put_pos, coop_wg_take_pos, 0}
#define COOP_WCLASS_WPG_HOLHEI {PROFILE_HOLHEI, COOP_WSNAP_POS + 1, COOP_WCF_NEAREST | COOP_WCF_CLAIM, coop_wg_holhei_put, coop_wg_holhei_take, coop_wg_holhei_event}
