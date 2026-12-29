/* coop_native/clock.inc (G12): the CLOCK actors' phase, the per-actor half
   (coop_world/w_clock.inc: the snapshots and the corrections due).
   dActor_c::before_behavior and after_behavior (mods/game_actor.cpp) come
   through here, in main RAM (the ITCM is full): every actor's update counts
   in its tick (COOP_ACTOR_TICK); while corrections are due, a CLOCK actor
   (a COOP_WCF_TICK profile) ahead of its decider's copy holds a frame, one
   behind runs again right after its update, as w_clock.inc says. Those
   extra updates are its own behavior() once more, each with the random
   stream its decider's copy had at that tick (each of its updates draws
   from a stream seeded by its tick, coop_wclk_rng: the same draws at the
   same tick on every console, whatever its phase did meanwhile), its sounds
   far (its camera-space place out of reach), its
   particles hidden as an update for another player's alone. What an update
   queues once a frame stays queued once: its colliders (dCc_c::refresh_frame
   pushes each onto the frame's list: twice, a loop the collision pass never
   leaves) are taken off again before each, its shadow (init_model) is not
   queued again (s_shadow_models_rendered, as once the shadows are drawn). */
#include "engine/heap/heap_core.h"
#include "engine/heap/memory_api.h"
#include "game/actors/object/sliding_box.h" /* (coop_wclk_box: JRB's box on its ship) */
extern "C" mHeap::Heap_t *g_game_heap; /* (coop_anim.cpp) the actors' heap */
extern "C" void *coop_spare_alloc(u32 size); /* (coop_anim.cpp) the ARM7 arena's heap, else the sound heap's room */
static struct { /* (one place: Thumb's literals) */
    dActor_c *moreA; /* the actor to run again after its update */
    dCc_c *cc0;      /* the frame's collider list before its update (its own go on top) */
#if COOP_DEBUG
    u32 tf;          /* (the lab's) this frame's OS ticks in extra updates */
#endif
    u32 tl;          /* the last frame's start (OS ticks: the fade's hold) */
    u16 ht, htmax;   /* while it holds: this frame's OS ticks in extra updates, their most */
    u16 la;          /* the last frame's s_level_age */
    u8 more;         /* its extra updates */
    u8 hold, hf, hpend; /* the fade in waits (ours: g_coop_fade_hold); its frames; the last frame's CLOCK actors
                           in view out of phase (coop_wclk_unready) */
    u8 hran, hok;       /* an actor ran the last frame (none: the level's first, just made); frames in a row with
                           actors run and none of those out of phase */
    s8 lv;           /* the last frame's level */
    u8 hl;           /* while it holds: its frames past their 2 vblanks with extra updates */
    s32 fe;          /* the gap left of the actor whose extra updates run (its gate's e, less those run and jumped) */
} s_wn;
#if COOP_DEBUG
extern "C" {
u32 g_coop_wclk_tm[3];
u32 g_coop_wclk_hs[7];
}
#define COOP_WCLK_HS(i, n) (g_coop_wclk_hs[i] += (n))
#else
#define COOP_WCLK_HS(i, n) ((void)0)
#endif
static int coop_wclk_gate(dActor_c *a, int r);
static int coop_wclk_exit(dActor_c *a);
static void coop_wclk_runs(dActor_c *a);
static void coop_wclk_cc_back(void);
static void coop_wclk_rng(const dActor_c *a);
static void coop_wclk_rng_cull(const dActor_c *a, int r);
static void coop_wclk_carry(dActor_c *a);
static int coop_wclk_ff(dActor_c *a, s32 e, int n);
static int coop_wclk_bbl_on(dActor_c *a, int r); /* (OV064: LLL's lava bubbles, below) */
static void coop_wclk_box(dActor_c *a);         /* (JRB's sliding box on its rocking ship, below) */
/* (ARM: mods/game_actor.cpp's bl and b land here) dActor_c::before_behavior's
   gate: coop_sync_cull's (3 run, 2 stop, 0 retail's), then a CLOCK actor's
   (coop_wclk_is's test, here in place: every actor comes by), and the
   stream of a CLOCK actor that runs: its tick's. Alone in its level too
   (0: the native sync off there, the link up): the authority's past there
   is what a console that comes later replays (TTC's random band: the
   blocks' and bars' timers). A CLOCK actor's tick bits 16-20 share its CamBits
   byte (COOP_ACTOR_TICK_HI), which coop_sync_cull writes whole: kept */
extern "C" int coop_wclk_cull(dActor_c *a) {
    u8 hi = COOP_ACTOR_TICK_HI(a);
    int r = coop_sync_cull(a);
    u32 id = a->actor_id_value;
    s_wn.hran = 1; /* (the fade's hold: the stage's actors run) */
    if (id < 384 && (g_coop_wclk_bits[id >> 5] >> (id & 31) & 1)) {
        COOP_ACTOR_TICK_HI(a) |= hi & 0xf8;
        if (id == PROFILE_BUBBLE)
            r = coop_wclk_bbl_on(a, r); /* (never stopped by the players' view: below) */
        else if (id == PROFILE_SLIDE_BOX)
            coop_wclk_box(a); /* (under its ship's deck: back above it, below) */
        if (r == 2)
            r = coop_wclk_exit(a); /* (the level-clear screen: it runs on) */
        if (s_wn.hold != 0 && !(CamBits(a) & 1) && s_wn.hpend != 255 && coop_wclk_unready(a))
            s_wn.hpend++; /* (the fade in waits: one in view out of phase) */
        if ((g_coop_wclk_n | g_coop_wclk_cp | g_coop_wclk_bh) != 0)
            r = coop_wclk_gate(a, r);
        if (r != 2)
            coop_wclk_rng_cull(a, r);
    }
    return r;
}
/* dActor_c::after_behavior: its update counted, coop_after_behavior, then
   its extra updates (behind) */
extern "C" void coop_wclk_after_behavior(dActor_c *a, u32 vf_success) {
    if (vf_success != FBASE_PROCESS_SKIPPED && ++COOP_ACTOR_TICK(a) == 0)
        coop_wclk_carry(a);
    coop_after_behavior(a, vf_success);
    if (a == s_wn.moreA && vf_success != FBASE_PROCESS_SKIPPED)
        coop_wclk_runs(a);
}
#pragma push
#pragma thumb on /* (the rest: half the bytes) */
/* The stage's fade in held while the mechanisms in view come into phase
   (decision (c), 26/12: hidden, 1 s more at most). At a level's first frame
   with another player here (on our star in a course: coop_share_pending's
   test), g_coop_fade_hold (coop_pace.cpp's: vblanks, the fade's colour on both
   screens meanwhile) is set; it is let go once no CLOCK actor in this
   console's view is out of its decider's phase (coop_wclk_unready, counted by
   the last frame's gates) two frames in a row with the stage's actors run
   (the level's first frame makes them, their gates run from the next: none
   counted then is no proof; G12 26/12, the user's TTC clip) and every blob
   of the visit is whole (B's coop_share_pending: what went over there gone
   here too), or counted down. The authority sends every CLOCK actor's
   phase in the session's first frames (w_clock.inc's burst). Meanwhile those
   in view have their extra updates first, then the unseen ones, as many as
   COOP_WCLK_HOLD_T of a frame's time allows (coop_wclk_runs), half of it on
   from a second frame that went past its 2 vblanks (a frame stays within 33 ms).
   Its second counts from our session's start here: till then no phase can
   come (a join of 4: ~34 vblanks, the burst from the session's frame 2 on;
   G12 26/12, run26p), so it waits for it 1 s at most first, 2 s in all
   (local vblanks: g_coop_fade_hold's count) */
#define COOP_WCLK_HOLD      60    /* vblanks (1 s) at most, from our session's start here */
#define COOP_WCLK_HOLD_T    7330  /* OS ticks (14 ms): the extra updates' time a frame while it holds (8 ms till l6:
                                     8.4 ms at most a frame, no frame past its 2 vblanks; G12 26/12 l7) */
#define COOP_WCLK_HOLD_LATE 21819 /* OS ticks (2.5 vblanks): a frame past its 2 */
#define COOP_WCLK_HOLD_MORE() coop_share_pending() /* (B, boss_arena.inc: a peer here whose gone bits of this visit are not taken yet) */
static int coop_wclk_others_in(void) { /* another console's player here, by its blob (in a course: on our star) */
    const CoopRuntime *rt = COOP_RT;
    int a, me = coop_get_local_aid() & (COOP_MAX_PLAYERS - 1);
    for (a = 0; rt != 0 && a < COOP_MAX_PLAYERS; a++) {
        const CoopBlobPeer *pb = &s_blob_p[a];
        if (a != me && (rt->connectedMask >> a & 1) && pb->pCtl && pb->pLevel == (u8)g_current_sublevel &&
            (!coop_in_course() || pb->pStar == 0 || pb->pStar - 1 == g_current_star_id)) /* (as coop_same_star: the castle's any) */
            return 1;
    }
    return 0;
}
static void coop_wclk_hold_frame(u32 t) {
    u8 p = s_wn.hpend, ran = s_wn.hran;
    s_wn.hpend = s_wn.hran = 0;
    if (g_current_sublevel != s_wn.lv || s_level_age < s_wn.la) { /* a level's first frame */
        s_wn.lv = g_current_sublevel;
        if (s_wn.hold != 0)
            g_coop_fade_hold = 0; /* (ours of the level before, not let go: its count, 2 s at most, would hold this one's
                                     fade with nothing here to let it go; coop_pace.cpp's put back to 0. G7b's review) */
        s_wn.hold = 0;
        if (s_level_age < 4 && (coop_wclk_others_in() || COOP_WCLK_HOLD_MORE())) {
            g_coop_fade_hold = coop_world_on() ? COOP_WCLK_HOLD : 2 * COOP_WCLK_HOLD;
            s_wn.hold = 1;
            s_wn.hf = s_wn.hok = s_wn.hl = 0;
            s_wn.htmax = COOP_WCLK_HOLD_T;
            COOP_WCLK_HS(0, 1);
        }
    } else if (s_wn.hold != 0) {
        if (g_coop_fade_hold > COOP_WCLK_HOLD) { /* (it waits for our session here: each CLOCK actor in view is out of
                                                    phase then, coop_wclk_unready; none in view lets it go as before) */
            s_wn.hf = 0;
            if (coop_world_on())
                g_coop_fade_hold = COOP_WCLK_HOLD; /* (begun: its second from here) */
        }
        COOP_WCLK_HS(3, 1);
        if (p != 0 || !ran || g_coop_wclk_n != 0)
            s_wn.hok = 0; /* (one out of phase, or no actor ran: the level's first frame, its actors just made; or a
                             correction due, an unseen one's too: their updates due in its time, within its second.
                             BOT-S6's Goomboss 2J s66: Luigi back from his fall, the fade let go with those in his view
                             in phase, his 9 EMM_YUKA and 7 EMM_LOG unseen ~2 100 updates behind had w_clock.inc's 48
                             a frame for the whole level, out of phase 20 s as they came into his view; G12 28/12) */
        else if (s_wn.hok < 255)
            s_wn.hok++;
        if (s_wn.ht != 0 && t - s_wn.tl > COOP_WCLK_HOLD_LATE) { /* (one with extra updates: not a load's) */
            if (s_wn.hl++ != 0)
                s_wn.htmax >>= 1; /* (the first let be: a newcomer in TTC's band, its mechanisms going at its session's
                                     frame 2 as the burst comes, has its frame 3 past 2.5 vblanks, its extra updates
                                     14 ms of it: halved, its hold's whole 2 s caught up half as far, 3 of its blocks
                                     out of phase as shown; G12 27/12, QA's ttcr RANDOM/RANDOM) */
            COOP_WCLK_HS(4, 1);
        }
        if (g_coop_fade_hold == 0 || s_wn.hf >= COOP_WCLK_HOLD / 2 + 2) { /* (counted down: 1 s) */
            COOP_WCLK_HS(2, 1);
            COOP_WCLK_HS(5, p);
            g_coop_fade_hold = s_wn.hold = 0;
        } else if (s_wn.hok >= 2 && !COOP_WCLK_HOLD_MORE()) { /* (two frames in a row: a CLOCK actor made with
                                                                  the others runs a frame after them at most) */
            COOP_WCLK_HS(1, 1);
            g_coop_fade_hold = s_wn.hold = 0;
        } else if (s_wn.hok >= 2) {
            COOP_WCLK_HS(6, 1); /* (in phase in view: held for a blob alone) */
        }
        s_wn.hf++;
    }
    s_wn.la = s_level_age;
    s_wn.tl = t;
    s_wn.ht = 0;
}
extern "C" void coop_wclk_native_frame(void) { /* (classes.inc's coop_world_pkg_frame, after coop_world_frame) */
    s_wn.moreA = 0;
    coop_wclk_hold_frame((u32)OS_GetTick());
#if COOP_DEBUG
    if (s_wn.tf != 0) { /* (the lab's: the last frame's extra updates' time) */
        g_coop_wclk_tm[0] += s_wn.tf;
        if (s_wn.tf > g_coop_wclk_tm[1])
            g_coop_wclk_tm[1] = s_wn.tf;
        g_coop_wclk_tm[2]++;
        s_wn.tf = 0;
    }
#endif
#if COOP_WCLK_COPY == 2
    if (g_next_sublevel >= 0) /* (a level comes: TTC's mechanisms stand at their start till its net looked, TTC's band) */
        g_coop_wclk_bh = (u8)(g_next_sublevel == SUBLEVEL_CLOCK_TOWER);
#endif
    coop_wclk_frame();
}
/* a CLOCK actor's own stream for this update: coop_sync_rng's, seeded by
   its tick in its frame's place (the copies of every console draw the same
   at the same tick: in phase, catching up, or a frame apart at a view's
   edge) */
static void coop_wclk_rng_cull(const dActor_c *a, int r) { /* (coop_wclk_cull's, r 3 or 0) */
    if (r == 3 ? s_rng_own != 0 : a->m_death_table_id >= 0 && COOP_RT != 0 && COOP_RT->active)
        coop_wclk_rng(a);
}
static void coop_wclk_rng(const dActor_c *a) {
    u8 fx = s_fx_hid;
    s32 F = COOP_HOT.F;
    COOP_RNG_BACK();
    s_fx_hid = fx;
    COOP_HOT.F = (s32)coop_wclk_tick(a);
    coop_sync_rng(a);
    COOP_HOT.F = F;
}
#if COOP_WCLK_COPY == 2
/* TTC's band at our arrival (its clock's speed: where the castle clock's
   long hand stood as our player jumped in, a turn every 2.8 s; two players
   who come in apart seldom have the same). Its mechanisms read it as they
   start (the pendulums' swing, the blocks', bars' and hands' timers, the
   belts' and lifts' speeds); the authority's wins (its snapshots' band).
   From TTC's level change on, our CLOCK actors there stand at their start
   (g_coop_wclk_bh 1, coop_wclk_native_frame; coop_wclk_gate); TTC's net
   (w_clock_net.inc, its overlay) lets them go at once with nobody to wait
   for, else once the authority's band came (what their start read of it
   set again: they catch up as any copy behind) or we are the authority. */
#pragma section coop_lv27 begin
/* (TTC's net alone) someone whose band can be TTC's: another player here on
   our star; or, trans, one of a lower aid on its way somewhere (here within
   the authority's tie window, coop_world.cpp's COOP_WAUTH_TIE: it would win) */
extern "C" int coop_wclk_band_others(int trans) {
    const CoopRuntime *rt = COOP_RT;
    int a, me = coop_get_local_aid() & (COOP_MAX_PLAYERS - 1);
    for (a = 0; rt != 0 && a < COOP_MAX_PLAYERS; a++) {
        const CoopBlobPeer *pb = &s_blob_p[a];
        if (a == me || !(rt->connectedMask >> a & 1) || !pb->pCtl)
            continue;
        if (pb->pLevel == (u8)g_current_sublevel && pb->pStar == (u8)((g_current_star_id + 1) & 15))
            return 1;
        if (trans && a < me && pb->pLevel == COOP_NO_LEVEL)
            return 1;
    }
    return 0;
}
#pragma section coop_lv27 end
#endif
/* (G12 29/12, x75: BOT-NAV's JRB 2 2J on l66, the box on the rocking ship's deck at Mario's, on the sea floor under it
   at Luigi's 5 s, the lab's x75e 30 s and on) a newcomer's CLOCK actors catch up each by itself (coop_wclk_runs, up to
   COOP_WCLK_HRUNS a frame while its fade in waits): the ship (KI_FUNE_UP) took its tilt ahead before its box
   (SLIDE_BOX) first fell on the deck, or between two of the box's frames; the deck went past it, no floor under it then
   but the sea's (its slide on there the ship's, in phase; its height the sea floor's, for good). Retail's box never
   goes below its ship's place (the deck at 430 to 610 above it): one there falls again from above the deck */
#define COOP_WCLK_BOX_LIFT (800 * FX32_ONE) /* (above its ship's place: the deck's highest under the box, ~610, and some) */
#pragma section coop_lv08 begin /* (JRB's own overlay, OV016, the box's code's too: no box without it) */
#pragma dont_inline on
static void coop_wclk_box(dActor_c *a) {
    daSlide_Box_c *b = (daSlide_Box_c *)a;
    dActor_c *s = b->m_ship; /* (0 till its first update found it) */
    if (s != 0 && b->m_pos.y < s->m_pos.y)
        b->m_prev_pos.y = b->m_pos.y = s->m_pos.y + COOP_WCLK_BOX_LIFT;
}
#pragma dont_inline reset
#pragma section coop_lv08 end
/* its tick's u16 went round (dActor_c::after_behavior): a CLOCK actor's bits
   16-20 one more (the other actors' tick is 16 bits: their CamBits whole) */
static void coop_wclk_carry(dActor_c *a) {
    if (coop_wclk_is(a->actor_id_value))
        COOP_ACTOR_TICK_HI(a) = (u8)(COOP_ACTOR_TICK_HI(a) + 8);
}
/* (coop_sync_cull stopped it: 2) the level-clear screen (a course's star, its
   return to the castle: daPly_c::update_level_enter_show_key) stops this
   console's world under a session; a CLOCK actor runs on, as on every other
   console, unless the players' view stops it (3, or 2). Stopped at its
   decider's (the level's authority, the first one in), its lag grew while
   that screen stayed and every other copy held as long: the castle's clock
   hands still for the others 3 min (G12 28/12, BOT-S5's TTC 6 4J, l46lean) */
static int coop_wclk_exit(dActor_c *a) {
    if (g_level_clear_screen_active == 0 || COOP_WCLK_STOPPED(a))
        return 2;
    a->m_prev_pos = a->m_pos; /* (coop_sync_cull's tail, which that screen's stop skips) */
    return 3;
}
/* (r: coop_sync_cull's) 3: run it (n more updates after, s_wn.more), 2: hold
   it a frame (ahead). Stopped by the players' view (its decider's copy too)
   while a correction is due: its lag one more, as its decider's; behind, its
   updates due run now, unseen, and none of their colliders stays (it stands
   still this frame). One in this console's view (CamBits) has its updates
   due before the unseen ones' (coop_wclk_fix) */
static int coop_wclk_gate(dActor_c *a, int r) {
    int n;
    s16 e;
#if COOP_WCLK_COPY == 2
    if (g_coop_wclk_bh != 0 && g_current_sublevel == SUBLEVEL_CLOCK_TOWER)
        return 2; /* (TTC's band to come: they stand at their start) */
#endif
    coop_world_lv_clk(a, COOP_LV_CLK_SEE, 0, 0); /* (its level's fast-forward: its state from its last update) */
    if (r != 3) {
        if (r == 2 && g_coop_wclk_n != 0 && COOP_WCLK_STOPPED(a) && (n = coop_wclk_fix(a, &e, 1)) > 0) {
            s_wn.more = (u8)coop_wclk_ff(a, e, n);
            s_wn.cc0 = dCc_c::s_list_head;
            coop_wclk_runs(a);
            coop_wclk_cc_back();
        }
        return r;
    }
    if (g_coop_wclk_cp != 0 && coop_wclk_held(a)) {
        g_coop_wclk_st[4]++;
        return 2; /* (its state is coming: w_clock.inc's copy) */
    }
    if (g_coop_wclk_n == 0)
        return 3;
    n = coop_wclk_fix(a, &e, (CamBits(a) & 1) ? 0 : COOP_WCLK_FIX_SEEN);
    n = coop_wclk_ff(a, e, n);
    if (n < 0) {
        g_coop_wclk_st[4]++;
        return 2;
    }
    if (n > 0) {
        s_wn.moreA = a;
        s_wn.more = (u8)n;
        s_wn.cc0 = dCc_c::s_list_head;
    }
    return 3;
}
static void coop_wclk_cc_back(void) { /* (its colliders, queued by its last update, off the list again) */
    dCc_c *c = dCc_c::s_list_head;
    int k;
    for (k = 0; c != 0 && c != s_wn.cc0 && k < 32; k++) {
        dCc_c *n = c->next;
        c->prev = c->next = 0;
        c = n;
    }
    dCc_c::s_list_head = s_wn.cc0;
    if (s_wn.cc0 != 0)
        s_wn.cc0->prev = 0;
}
/* (its gate, after coop_wclk_fix: e its gap, n its extra updates now) its
   level's fast-forward (CoopLvPkg.clk, HOOKS.md g12-clk: TTC's mechanisms,
   coop_world/w_clock_ff.inc in TTC's overlay): its whole cycles jumped now,
   n within its gap left (s_wn.fe, for coop_wclk_runs) */
static int coop_wclk_ff(dActor_c *a, s32 e, int n) {
    s_wn.fe = e -= coop_world_lv_clk(a, COOP_LV_CLK_GATE, e, n);
    return n > e && e >= 0 ? e : n;
}
/* (G12 28/12, l44, the coordinator's from BOT-S3's LLL: the flame and smoke
   of bubbles, effects 77 and 78, on one console only at a phase's start,
   3.6 to 5.5 s) a lava bubble fountain (daBbl_c, PROFILE_BUBBLE with its
   m_jumps 0) gives a bubble every 180 updates (its dEnemyBase_c::
   m_state_timer down to 0, BBL_FOUNTAIN_WAIT; ov064's execute_fountain at
   0x02118760: the timer at +0x100), the bubble's life 135 (BBL_JUMP_TIME). A
   replay ran each birth of its gap: one every 4 frames at 48 updates a
   frame, all their bubbles alive here at once, none at its decider's (a gap
   of 3 000: 16). In a replay, a birth whose bubble is gone by now at its
   decider's (the gap left after that update at least its life) has its
   timer at 181 first: its update takes it down to the 180 its birth sets,
   no bubble; one of the gap's last 135 updates is born, late by the gap
   left then (one at most a fountain). A level object only (its death table
   id): the placed ones are the fountains (param1's bit 0, m_jumps 0 at
   +0x310), the bubbles they give are born with none. (l45, the 2nd
   package; the coordinator 01:51) Its updates between two births only take
   its timer down: a replay's update first jumps them all (its timer, its
   tick, the gap left), 180 updates of its gap in one, in phase from its
   snapshot on rather than after 48 a frame shared with every CLOCK actor of
   LLL (BOT-S3's l42a: a bubble born at its decider's 3.7 s after Luigi's
   arrival, none at his). (l46, G7a's reading of l45, the coordinator's
   02:5x) A stopped fountain's replay (coop_wclk_gate) ran with its view's
   0x08 (ACTOR_MFLAG_OFF_SCREEN) on: with no retail session (g_session_state
   0) its is_too_far_away_from_player(1500) then ends each update at 1500
   from every player before its timer (lava_bubble.cpp:83), its phase lost
   for good. Its decider ran those updates with the bit off (with its 0x01
   a fountain off the players' view is stopped: no update): each replayed
   update has it off, put back after (COOP_WCLK_STOPPED reads it; the drawing
   reads CamBits), as TTC's belt (w_clock_net.inc) */
#define COOP_WCLK_BBL_T(a)     (*(u16 *)((u8 *)(a) + 0x100))
#define COOP_WCLK_BBL_WAIT     180
#define COOP_WCLK_BBL_LIFE     135
/* (dead 28/12, the coordinator's from BOT-S3's DDD 6 in 4J on l47lean: Yoshi's
   console, come almost 2 min after the level's first, ended on OS_Terminate,
   coop_anim_heap_alloc <- Memory::allocate <- fBase_c::operator new <-
   da_water_ring_c) a replay's births come out new in the actors' heap
   (g_game_heap: 0x3B000 bytes made once at boot, before any actor; every
   actor's block, fBase_c::operator new; a failure there ends the game, its
   flags' 0x4000), all alive at once where its decider's are gone: there the
   jet's and the manta's rings, 0.9 KB each. No replayed update while that
   heap's largest free block is under COOP_WCLK_HEAP_KEEP: the rest of its gap
   runs in the frames after, as its blocks come back (its gap is its tick's:
   coop_wclk_fix's next, nothing lost). Read before its first replayed update
   and every 8th after (G12's: each read walks its whole free list,
   NNS_FndGetAllocatableSizeForExpHeapEx, a heap in pieces in 4J, its CPU
   short): 8 births at most between two, 0.9 KB each in DDD, within its 12 KB */
#define COOP_WCLK_HEAP_KEEP    12288
/* (G12 28/12, BOT-S3's LLL lll.21 on l47h: after Mario's 2nd return, two
   bubbles at his console alone 4.2 s, in view) a replay's birth gave a new
   bubble, g updates (the gap left after that update) younger than its
   decider's: up to 4.5 s alive here after that one was gone, near the
   fountain while that one went its way. It runs those g updates now, as
   WP-S's DDD rings (w_star_rings.inc): each as before_behavior starts it
   (its place its last one), its collider off the frame's list again after
   it (the fountain's own is disabled: never queued), its particles hidden
   as the fountain's replay (s_fx_hid, till COOP_RNG_BACK). The newest actor
   (fBase_c's constructor takes the next unique id), a bubble not run yet
   (its timer at its life): none on a failed spawn. Its timer 180 after an
   update: a birth, or one skipped past its life (g at least its life). In
   OV064, the bank of daBbl_c's code: loaded while a bubble is (no
   resident byte, as dead's Bullies' code there) */
#pragma define_section coop_ov064 ".coop_ov064" ".coop_ov064_bss" RWX
#pragma section coop_ov064 begin
#pragma dont_inline on
/* (G12 28/12, QA's eyed3-l50lean and BOT-S3's l50s/l50q, LLL 2J and 4J: a
   bubble's flame and smoke (77, 78) on one console only, up to 2.4 s, a
   bubble on one only up to 4.2 s, in view of the other; QA's with both in by
   the lab's warp, no return: one just born at the fountain of (500, 0, 4850)
   on Luigi's alone 0.93 s, 1 000 from him) the players' view is the same on
   every console but for the other players' places and camera yaws, which come
   late (a remote player's view is from its puppet): at its edge a fountain
   (its MFLAG_CLIP_BEHAVIOR) ran on one console and stood on the other, no
   update, no birth there; a bubble out of every view and 1 500 from every
   player went at once on one (is_too_far_away_from_player: its OFF_SCREEN)
   and lived on at the other; and a replay gave a bubble the fountain's updates
   since its birth, not the frames (a fountain stops, its bubbles do not).
   LLL's bubbles (its 7 fountains, no other level's) are not the view's: a
   fountain runs every frame and its timer every update, a bubble lives its 135
   updates, the same on every console, its phase the clock's alone (its
   particles none where it is not drawn: coop_fx_hide). Not alone (r 0:
   retail's gate after this), the exit screens as before (coop_wclk_exit) */
static int coop_wclk_bbl_on(dActor_c *a, int r) {
    if (r == 2 && COOP_WCLK_STOPPED(a)) {
        a->m_prev_pos = a->m_pos; /* (coop_sync_cull's tail, which its stop skips) */
        r = 3;
    }
    a->m_flags &= ~ACTOR_MFLAG_OFF_SCREEN;
    return r;
}
static void coop_wclk_bbl_kid(const dActor_c *a, s32 g) {
    dActor_c *b;
    if (COOP_WCLK_BBL_T(a) != COOP_WCLK_BBL_WAIT || g >= COOP_WCLK_BBL_LIFE ||
        (b = dActor_c::find_with_id(fBase_c::m_root_unique_id - 1)) == 0 || b->actor_id_value != PROFILE_BUBBLE ||
        COOP_WCLK_BBL_T(b) != COOP_WCLK_BBL_LIFE)
        return;
    while (g-- > 0 && !b->should_be_killed) {
        b->m_prev_pos = b->m_pos;
        g_closest_player_cache = 0; /* (its own closest player, not the last one's) */
        b->behavior();
        coop_wclk_cc_back();
    }
    g_closest_player_cache = 0;
}
#pragma dont_inline reset
#pragma section coop_ov064 end
static void coop_wclk_runs(dActor_c *a) {
    FxVec3 cs = a->m_cam_space_pos;
    int n = s_wn.more;
    u8 shad = s_shadow_models_rendered;
    u32 t0 = (u32)OS_GetTick();
    int k = 0; /* (its replayed updates here: the actors' heap read at the 1st and every 8th, below) */
    s_wn.moreA = 0;
    s_shadow_models_rendered = 1;
    s_wn.fe -= coop_world_lv_clk(a, COOP_LV_CLK_SEE, s_wn.fe, n); /* (its update just run: its level's fast-forward
                                                                      may jump its whole cycles, the rest replayed) */
    if (n > s_wn.fe)
        n = s_wn.fe;
    while (n-- > 0 && !a->should_be_killed) {
        u32 off = 0;
        if (s_wn.hold != 0 && s_wn.ht + ((u32)OS_GetTick() - t0) >= s_wn.htmax)
            break; /* (the fade in waits: this frame's time for them spent) */
        if ((k++ & 7) == 0 && g_game_heap->v_max_allocatable_size() < COOP_WCLK_HEAP_KEEP) {
            g_coop_wclk_st[17]++; /* (the lab's: G7a's, a level's own run under it would never catch up) */
            break; /* (the actors' heap short: above) */
        }
        coop_wclk_cc_back();
        a->m_prev_pos = a->m_pos;
        a->m_cam_space_pos.x = a->m_cam_space_pos.y = a->m_cam_space_pos.z = S32_MAX; /* (its sounds: unheard) */
        g_closest_player_cache = 0;
        coop_fx_hide(a, 0);
        if (a->m_death_table_id >= 0) {
            if (a->actor_id_value == PROFILE_BUBBLE) {
                u32 m = COOP_WCLK_BBL_T(a) - 1u, k; /* (its updates before its next birth, all at once: its timer
                                                       down in them, nothing else; the last of its gap left to run) */
                if (m >= (u32)s_wn.fe)
                    m = (u32)s_wn.fe - 1u;
                COOP_WCLK_BBL_T(a) = (u16)(COOP_WCLK_BBL_T(a) - m);
                k = COOP_ACTOR_TICK(a) + m;
                COOP_ACTOR_TICK(a) = (u16)k;
                if (k >> 16)
                    COOP_ACTOR_TICK_HI(a) = (u8)(COOP_ACTOR_TICK_HI(a) + 8); /* (its tick's bits 16-20) */
                s_wn.fe -= (s32)m;
                if (s_wn.fe > COOP_WCLK_BBL_LIFE && COOP_WCLK_BBL_T(a) == 1)
                    COOP_WCLK_BBL_T(a) = COOP_WCLK_BBL_WAIT + 1; /* (a birth whose bubble is gone by now at its
                                                                   decider's: down to the timer its birth sets, no bubble) */
                off = a->m_flags & ACTOR_MFLAG_OFF_SCREEN; /* (on screen, as its decider ran it) */
                a->m_flags &= ~ACTOR_MFLAG_OFF_SCREEN;
            }
            coop_wclk_rng(a); /* (its tick's stream: its decider's copy drew from it at this tick) */
        }
        a->behavior();
        if (a->actor_id_value == PROFILE_BUBBLE)
            coop_wclk_bbl_kid(a, s_wn.fe - 1); /* (its bubble born now, if any: its updates due) */
        a->m_flags |= off;
        COOP_RNG_BACK();
        if (++COOP_ACTOR_TICK(a) == 0)
            COOP_ACTOR_TICK_HI(a) = (u8)(COOP_ACTOR_TICK_HI(a) + 8); /* (its tick's bits 16-20) */
        g_coop_wclk_st[5]++;
        s_wn.fe -= 1 + coop_world_lv_clk(a, COOP_LV_CLK_SEE, s_wn.fe - 1, n);
        if (n > s_wn.fe)
            n = s_wn.fe;
    }
    s_shadow_models_rendered = shad;
    a->m_cam_space_pos = cs;
    t0 = (u32)OS_GetTick() - t0;
    if (s_wn.hold != 0)
        s_wn.ht = (u16)(s_wn.ht + t0);
#if COOP_DEBUG
    s_wn.tf += t0;
#endif
}
#if COOP_WCLK_COPY
/* (w_clock.inc's copy, out and in) a block while a CLOCK actor's state goes
   out or comes: the ARM7 arena's or the sound heap's room, else the actors'
   heap with 8 KB left (0: no copy this time, asked again) */
extern "C" void *coop_wclk_buf(u32 size) {
    void *p = coop_spare_alloc(size);
    if (p == 0 && g_game_heap != 0 && g_game_heap->v_max_allocatable_size() >= size + 8192)
        p = g_game_heap->v_allocate(size, 4);
    return p;
}
extern "C" void coop_wclk_buf_free(void *p) {
    if (p != 0)
        Memory::deallocate(p, Memory::root_heap_ptr); /* (coop_anim_heap_free: back to the heap it came from) */
}
#endif
#pragma pop
