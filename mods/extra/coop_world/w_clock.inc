/* coop_world/w_clock.inc (G12): the CLOCK actors' phase (include/coop_world.h,
   COOP_WCF_TICK; their per-actor half: coop_native/clock.inc).
   Each copy of such an actor counts its updates (its tick, COOP_ACTOR_TICK):
   the copies of two consoles are in phase when their ticks are the same at the
   same session frame. Its decider (the level authority: these have no owner)
   sends how far its tick is behind its session frame (lag = F - tick), with
   that frame's low byte and the level's band (g_level_entry_band: TTC's
   speed, WDW's water; WP-W's values). Here, a copy whose lag is larger (it
   came later, or it stood out of every player's view here a while longer) is
   updated again in the same frames, COOP_WCLK_RUNS at most a frame, till both
   lags match; one whose lag is smaller holds a frame. Then both run the same
   updates at the same frames: retail's own code, its randomness drawn by its
   tick (coop_native/clock.inc's coop_wclk_rng), its stops out of the players' view the same on every
   console (coop_view_r: every player's view, puppets' too; a copy behind
   catches up while stopped, unseen). A gap too long
   to replay (past COOP_WCLK_COPY_AT) is G2's net's: the whole state from its
   decider, below. */
#define COOP_WCLK_FIX    32   /* corrections due at once (s_wc.shift's bits: 32 at most; a newcomer's burst, below) */
#define COOP_WCLK_RUNS   48   /* an actor's extra updates a frame */
#define COOP_WCLK_BUDGET 96   /* every actor's a frame: the ones in this console's view first (coop_wclk_fix). 48 till l78:
                                 TTC's unseen ones 11.7 s out of phase after 4 minutes away (x222) */
#define COOP_WCLK_HRUNS  240  /* an actor in view's a frame while the fade in waits (g_coop_fade_hold): as many as
                                 coop_native/clock.inc's time for them allows (COOP_WCLK_HOLD_T) */
#define COOP_WCLK_TRANS  60   /* frames (2 s): a snapshot older than this, or of another session frame's count, is dropped */
#define COOP_WCLK_AHEAD  30   /* frames: or newer than our F by more (a member's clock a few frames behind its authority's: 5 seen in 4P) */
#define COOP_WCLK_FAR    7200 /* frames (4 min): a gap past this is not replayed (but in a level without the net: coop_wclk_take) */
#define COOP_WCLK_FF_FAR 30000 /* frames (16 min): or past this, one its level's package fast-forwards (CoopLvPkg.clk:
                                  its whole cycles jumped; TTC's mechanisms, w_clock_ff.inc), not copied till then */
#define COOP_WCLK_BAND_WAIT 300 /* frames (10 s): TTC's band not come by then, ours (w_clock_net.inc's TTC wait) */
#define COOP_WCLK_BURST  64   /* frames (2 s): a session's first (a member came), from its frame 2 on: every CLOCK actor's
                                 snapshot out, the nearest to another player first, twice (coop_wclk_burst): the
                                 newcomer's fade in waits for those in its view (coop_native/clock.inc), 1 s at most */
#define COOP_WCLK_BURST_N 3   /* snapshots a frame meanwhile (of a record's COOP_WSNAPS 4: one left for the scan's) */
#define COOP_WCLK_ASK    0xa5 /* (a COOP_WID_STREAM record, G12 26/12 l7) a newcomer's CLOCK actors in its view whose phase
                                 has not come, while its fade in waits: its byte 1 their first death table id / 8, then
                                 their bits from there; the burst sends those first (coop_wclk_ask_out, coop_wclk_ask_in) */
/* the lab's counters: 0 snapshots put, 1 taken, 2 dropped (too old, another
   session's), 3 corrections set, 4 frames held, 5 extra updates, 6 bands
   taken, 7 the largest gap seen (frames), 8 taken in phase (same tick at the
   same frame), 9 taken out of phase, 10 copies asked, 11 copies taken, 12
   copies sent (as the decider), 13 copy records sent, 14 frames TTC's
   mechanisms stood at our last arrival (its band's wait), 15 their starts set
   again (its band), 16 bands come once they ran (their states asked), 17
   replays cut short by the actors' heap (its largest free block under
   coop_native/clock.inc's COOP_WCLK_HEAP_KEEP: a level whose own run keeps it
   under that would never catch up, its sweep's to see) */
extern "C" {
u32 g_coop_wclk_st[18];
u8 g_coop_wclk_n;  /* corrections due (each CLOCK actor's gate reads it: 0, nothing to look up) */
u8 g_coop_wclk_cp; /* 1: a copy here stands still while its state comes (coop_wclk_held) */
u8 g_coop_wclk_bh; /* TTC's band at our arrival: 1 our CLOCK actors there stand at their start (from the level change
                      on, coop_native/clock.inc) till TTC's net lets them go (w_clock_net.inc), 2 the authority's came:
                      what their start read of it set again first, 0 they run */
}
static void coop_world_pkg_clock_ev(dActor_c *a, const CoopWorldEv *e); /* (classes.inc, HOOKS.md g12-clock-ev) a
                 COOP_WEV_STATE / COOP_WEV_CLASS about a CLOCK actor that is not G12's (G6's 0xf0, 0xf1) */
static CoopWid coop_world_pkg_floor(void); /* (classes.inc, G6's: what our player stands on, once a frame: s_wc.rid1. Declared
                                              here, out of the levels' sections: first declared in one of them, its code
                                              would go to that level's overlay, though the resident code calls it) */
struct CoopWClkFix {
    u16 wid, lag; /* its decider's lag (F - tick) */
};
#if COOP_WCLK_COPY /* (G2's net, below) */
#define COOP_WCLK_COPY_AT 3600 /* frames (2 min): a gap past this is copied (2 words a frame: ~3 min for TTC's 57), not replayed (48 a frame) */
#define COOP_WCLK_EV_COPY 0x40 /* (COOP_WEV_CLASS arg[0]) its decider: send its state */
#define COOP_WCLK_EV_DONE 0x41 /* (COOP_WEV_CLASS arg[0]) its state is in here */
#define COOP_WCLK_OFS     0x5c /* copied from m_pos on */
#define COOP_WCLK_CW      2    /* words a record */
#define COOP_WCLK_MAXW    336  /* words at most past m_pos (a 0x5a0-byte actor: ONIMASU's 0x594 fits) */
#define COOP_WCLK_ASKW    333  /* (G12 28/12, l44) words at most past m_pos of one our copy asks for (coop_wclk_copyable):
                                  ONIMASU's 334 left out, its gap replayed. Its 167 records, one at most a frame in the
                                  room a world block of 46 bytes leaves, never all came in SSL (BOT-S3's l41c, back
                                  2 min on: one box held there 50 s by a copy begun again and again, the two others out
                                  of phase as long, their turn after it); MAXW kept for the nets' overlays */
#define COOP_WCLK_CHDR    6    /* a record's bytes before its words: wid, Tc, its first word / CW, its words' skip bits
                                  (bits 0-1) and Tc's bits 16-20 (2-6) */
#define COOP_WCLK_COPYS   ((COOP_WCLK_MAXW + COOP_WCLK_CW - 1) / COOP_WCLK_CW)
struct CoopWClkOut {
    u32 *buf;              /* its nw words at Tc, then their skip bits */
    u16 wid, Tc, nw, next; /* its actor, its tick then, its words, the next record */
    s32 t0;
    u8 rounds, mask;       /* its rounds sent, the members taking it (each one's COPY in, its DONE out) */
    u8 TcHi;               /* Tc's bits 16-20 */
};
struct CoopWClkIn {
    u16 wid, Tc, nc, lag; /* the copy we take: its actor, its decider's tick, its records, its decider's lag */
    u8 st, lagOk;         /* 0 none, 1 asked, 2 taking (it stands still), 3 all in, our player on it (in once off it,
                             w_clock_net.inc); its lag known (a snapshot meanwhile) */
    u8 TcHi;              /* Tc's bits 16-20 */
    u8 memb;              /* the members at our last frame (coop_wclk_frame, x173: one gone meanwhile; the pad before t) */
    s32 t;                /* when it was asked, or its last record */
    u32 got[(COOP_WCLK_COPYS + 31) / 32]; /* its records come (their words kept aside till all are in: w_clock_net.inc) */
};
#endif
static struct { /* (one place: Thumb's literals) */
    CoopWClkFix fix[COOP_WCLK_FIX];
    s32 lastF;
    u32 shift; /* the corrections that are coop_wclk_shift's (bit k: fix[k]; its decider keeps those) */
    u32 seen;  /* those whose actor was in this console's view at its last gate (bit k: fix[k]) */
    u8 runs, bandT, scan, wantN;
    s8 level;
    u8 vruns;          /* this frame's extra updates of actors in this console's view */
    u16 vneed, vlast;  /* their updates due this frame (at most COOP_WCLK_RUNS each), the last frame's */
    u16 rid1;          /* what our player stands on, + 1 (0: the level's ground, none), kept while it is in the air:
                          a jump from it is still on it (G7b's review of cc59293). Its level's net's each frame
                          (w_clock_net.inc, the levels with CLOCK mechanisms; 0 in the others), from G6's floor (none in
                          the air); its replay waits meanwhile (coop_wclk_fix), its copy too */
    u32 took[COOP_WID_DIDS / 32]; /* level objects whose decider's phase came (coop_wclk_take): the fade's hold */
    u32 sent[COOP_WID_DIDS / 32]; /* (their decider) those whose snapshot went out in this round of the session's burst */
    u32 ask[COOP_WID_DIDS / 32];  /* a newcomer's: those in its view without their phase; the authority's: those asked */
    u8 bn, bround;                /* (the burst) this frame's snapshots, its round (0 the first, 1 the second, 2 done) */
    u8 askAt;                     /* (a newcomer) the byte of ask its next record begins at or after */
    u16 bw[COOP_WCLK_BURST_N];    /* their actors, their bytes: in our record once built (coop_wclk_burst_out), sent */
    u8 bd[COOP_WCLK_BURST_N][COOP_WCLK_LEN];
#if COOP_WCLK_COPY
    u16 needN;
    u32 heapLo, uLo, uHi;           /* this console's pointers' and actors' numbers' bands (coop_wclk_bands) */
    u32 need[COOP_WID_DIDS / 32];   /* level objects whose gap asks for a copy */
    CoopWClkOut out;
    CoopWClkIn in;
#if COOP_WCLK_COPY == 2
    s32 netF; /* the last frame its level's net ran (w_clock_net.inc in that overlay) */
#endif
#endif
} s_wc;
static void coop_wclk_burst_out(const u8 *d, int room); /* (the record's stream, below: the burst's that went in) */
#if COOP_WCLK_COPY != 1
static void coop_wclk_ask_in(int aid, const u8 *d, int len); /* (a newcomer's asks: the burst's order, below) */
#endif

#if COOP_WCLK_COPY == 2
extern s8 g_next_sublevel; /* (stage_scene.cpp: the level a change goes to, -1 none) */
#endif
/* TTC's band tables (its mechanisms' starts; TTC's actors' overlays), their types as retail's: WP-W's TTC part
   (coop_wpw_band_in, w_wpw.inc) reads them through these declarations (coordinator 26/12 09:55, a3da714) */
struct CoopTtcLift { /* clockwork_moving_cube.cpp's LiftMotion */
    s32 vert_speed;
    u16 move_timer;
};
extern u8 s_ttc_rotating_solid_initial_delays[4];
extern const s16 s_ttc_pendulum_initial_accels[4];
extern const int s_ct_mecha04_belt_speeds[4];
extern const s16 s_ttc_moving_bar_delays[4];
extern const CoopTtcLift s_ct_mecha08_lift_motions[4][2];
extern const s16 s_ct_mecha10_step_timers[2][4];
#define COOP_TTC_STOPPED 1 /* (G12's TTC declarations, here: WP-W's w_wpw.inc, 4dd3cda, then takes them, not its own) */
/* a gap of 21-bit ticks (COOP_WCLK_TICK_BITS), signed */
#define COOP_WCLK_E(x) ((s32)((u32)(x) << (32 - COOP_WCLK_TICK_BITS)) >> (32 - COOP_WCLK_TICK_BITS))
static void coop_wclk_tick_set(dActor_c *a, u32 t) { /* (its CamBits kept) */
    COOP_ACTOR_TICK(a) = (u16)t;
    COOP_ACTOR_TICK_HI(a) = (u8)((COOP_ACTOR_TICK_HI(a) & 7) | (t >> 16 & 31) << 3);
}
extern unsigned char g_level_entry_band; /* (declared whatever COOP_WPW_BAND says, b355ac9; WP-W's band functions read it) */
#ifndef COOP_WPW_BAND /* (WP-W's coop_wpw_band_out / coop_wpw_band_in, include/coop_world.h: until then, the band alone) */
static u8 coop_wpw_band_out(void) { return g_level_entry_band; }
static void coop_wpw_band_in(u8 b) { g_level_entry_band = b; }
#endif

static void coop_wclk_drop(int k) {
    int l = --g_coop_wclk_n;
    u32 b = s_wc.shift >> l & 1, v = s_wc.seen >> l & 1;
    s_wc.fix[k] = s_wc.fix[l];
    s_wc.shift = (s_wc.shift & ~(1u << k | 1u << l)) | (k != l ? b << k : 0);
    s_wc.seen = (s_wc.seen & ~(1u << k | 1u << l)) | (k != l ? v << k : 0);
}
/* its correction's place (g_coop_wclk_n: none) */
static int coop_wclk_find(CoopWid w) {
    int k;
    for (k = 0; k < g_coop_wclk_n && s_wc.fix[k].wid != w; k++)
        ;
    return k;
}
/* its correction (k: its place, g_coop_wclk_n a new one): its decider's lag;
   seen: its actor in this console's view. All in use, one in view takes the
   place of one unseen (not a shift: its decider keeps those), whose next
   snapshot sets it again: a newcomer's view first (its fade in waits) */
static void coop_wclk_set(int k, CoopWid w, u32 lag, int seen) {
    if (k == g_coop_wclk_n) {
        if (k == COOP_WCLK_FIX) {
            u32 m = ~(s_wc.seen | s_wc.shift);
            CoopWid o = w;
            if (seen && m != 0) {
                for (k = 0; !(m >> k & 1); k++)
                    ;
                o = s_wc.fix[k].wid;
                s_wc.fix[k].wid = w;
                s_wc.fix[k].lag = (u16)lag;
                s_wc.seen |= 1u << k;
                g_coop_wclk_st[3]++;
            }
            if (o < COOP_WID_DIDS)
                s_wc.took[o >> 5] &= ~(1u << (o & 31)); /* (full: its next snapshot; not in phase till then) */
            return;
        }
        g_coop_wclk_n++;
        s_wc.fix[k].wid = w;
        s_wc.shift &= ~(1u << k);
        s_wc.seen = seen ? s_wc.seen | 1u << k : s_wc.seen & ~(1u << k);
        g_coop_wclk_st[3]++;
    }
    s_wc.fix[k].lag = (u16)lag;
}

#if COOP_WCLK_COPY
/* ---- G2's net: a CLOCK actor's whole state from its decider (INVENTAIRE G2:
   a slow copy of its blocks, never a hold of the game). A gap past
   COOP_WCLK_COPY_AT (a member came here minutes after the authority) is too
   long to replay: our copy asks for the state (COOP_WEV_CLASS
   COOP_WCLK_EV_COPY, the nearest one first); its decider takes it at its
   tick then (Tc: every word from m_pos on, its pointers and actors'
   numbers marked, as late_arrival's transfer had it) and sends it in the
   records' room left, COOP_WCLK_CW words a record, round after round; our
   copy stands still meanwhile and keeps them aside (a block from where the
   sender's comes, coop_wclk_buf); with all of them in, it takes the plain words
   at once (its own pointers and numbers stay), its tick is Tc and its
   replay brings it to now; one stopped before (its decider gone, its
   records late, a session at F 0 again, a level's coming) leaves it as it
   was (G12 27/12, WP-L's R3).
   Here its resident half (its state, the gaps that ask for it, its held
   actor); its code in coop_world/w_clock_net.inc, resident (COOP_WCLK_COPY
   1) or in the overlays of its levels (2). ---- */
extern "C" u32 OS_GetInitArenaLo(int id);
extern "C" char _ZTV10dBgW_KcMbg[]; /* (a dBgActor_c's mesh collider's vtable, at +0x124) */
extern "C" void *coop_wclk_buf(u32 size); /* (coop_native/clock.inc) a block while a state goes out or comes (0: none) */
extern "C" void coop_wclk_buf_free(void *p);
static void coop_wclk_need(CoopWid w) {
    if (w < COOP_WID_DIDS && !(s_wc.need[w >> 5] >> (w & 31) & 1)) {
        s_wc.need[w >> 5] |= 1u << (w & 31);
        s_wc.needN++;
    }
}
static void coop_wclk_out_end(void) {
    coop_wclk_buf_free(s_wc.out.buf);
    s_wc.out.buf = 0;
}
/* (coop_native/clock.inc's gate, g_coop_wclk_cp) 1: its state is coming, it stands still */
extern "C" int coop_wclk_held(const dActor_c *a) {
    return s_wc.in.st == 2 && coop_world_wid(a) == s_wc.in.wid;
}

/* a copy can take it: its heap block within COOP_WCLK_ASKW words past m_pos.
   A larger one (RR's and BitS's DORIFU, SSL's ONIMASU)
   replays its gap instead: its decider would never answer, and the net, one
   copy at a time, would ask it again and again */
static int coop_wclk_copyable(const dActor_c *a) {
    const u8 *p = (const u8 *)a;
    return *(const u16 *)(p - 16) == 21828 && (*(const u32 *)(p - 12) & ~3u) <= COOP_WCLK_OFS + 4 * COOP_WCLK_ASKW;
}
/* (WP-W, after band_in: what its start did not set again) its state from its decider */
extern "C" void coop_wclk_copy(const dActor_c *a) { /* (one at tick 0 has not run: its start set again is its state) */
    if (coop_wclk_tick(a) != 0 && coop_wclk_copyable(a))
        coop_wclk_need(coop_world_wid(a));
}
#if COOP_WCLK_COPY == 2 /* (its code in its levels' overlays: the end of this file) */
#define COOP_WCLK_NET_ON ((u32)(s_w.s.F - s_wc.netF) < 3u) /* (its level's net ran a frame ago) */
static int coop_wclk_stream_out(u8 *d, int room) { coop_wclk_burst_out(d, room); return 0; }
static void coop_wclk_stream_in(int aid, const u8 *d, int len, s16 f) { (void)f; coop_wclk_ask_in(aid, d, len); }
#define COOP_WCLK_EVENT coop_world_pkg_clock_ev /* (its level's net's class hands the others on too) */
#else /* (resident: every level) */
#define COOP_WCLK_NET_ON 1
#include "coop_world/w_clock_net.inc"
#define COOP_WCLK_EVENT coop_wclk_event
#endif
#else /* (no net: the phase alone) */
static int coop_wclk_stream_out(u8 *d, int room) { coop_wclk_burst_out(d, room); return 0; }
static void coop_wclk_stream_in(int aid, const u8 *d, int len, s16 f) { (void)f; coop_wclk_ask_in(aid, d, len); }
extern "C" int coop_wclk_held(const dActor_c *a) { (void)a; return 0; }
extern "C" void coop_wclk_copy(const dActor_c *a) { (void)a; }
#define COOP_WCLK_EVENT coop_world_pkg_clock_ev
#endif

/* a CLOCK snapshot: its lag (F - tick, 21 bits: its bits 16-20 in d[3]'s
   2-6), F's low byte, the band (d[3]'s bits 0-1: g_level_entry_band's 0-3),
   d[3]'s bit 7: one of G6's lifts that waits at its start here (coop_wclk_take) */
static void coop_wclk_put(const dActor_c *a, u8 *d) {
    u32 F = (u32)s_w.s.F, L = F - coop_wclk_tick(a), b;
    s32 since;
    int k = coop_wclk_find(coop_world_wid(a));
    if (k < g_coop_wclk_n) /* (a correction on its way here, a shift: the phase it keeps) */
        L -= (u32)(s32)(s16)(u16)(L - s_wc.fix[k].lag);
    coop_w_put16(d, L);
    d[2] = (u8)F;
    b = (coop_wpw_band_out() & 3) | (L >> 16 & 31) << 2;
    if (coop_wride_go_st((dActor_c *)a, &since, 0) > 0)
        b |= 0x80;
    d[3] = (u8)b;
    g_coop_wclk_st[0]++;
}
#include "game/actors/platform/rotating_up_down_platform.h" /* (coop_wclk_take: a rotating lift's loop, WP-L x37) */
static void coop_wclk_take(dActor_c *a, const u8 *d, s32 age) {
    s32 F = s_w.s.F, tr = (s8)(u8)((u32)F - d[2]), e;
    CoopWid w = coop_world_wid(a);
    u32 lag = coop_w_get16(d) | (u32)(d[3] >> 2 & 31) << 16, b = d[3] & 3;
    int k;
    s32 ff, since;
    (void)age;
    if (F < 0 || tr < -COOP_WCLK_AHEAD || tr > COOP_WCLK_TRANS || w == COOP_WID_NONE) {
        g_coop_wclk_st[2]++;
        return;
    }
    g_coop_wclk_st[1]++;
    if (w < COOP_WID_DIDS) {
        s_wc.took[w >> 5] |= 1u << (w & 31); /* (its phase came: the fade's hold, coop_wclk_unready) */
        s_wc.ask[w >> 5] &= ~(1u << (w & 31));
    }
    if (COOP_WCLK_STOPPED(a))
        lag += tr; /* (the players' view stops it here, its decider's copy too: its tick then, not tr updates on) */
    if (b != coop_wpw_band_out() && s_wc.bandT == 0) { /* (WP-W: what depends on it) */
        coop_wpw_band_in((u8)b);
        s_wc.bandT = 60;
        g_coop_wclk_st[6]++;
    }
#if COOP_WCLK_COPY
    if (s_wc.in.st != 0 && s_wc.in.wid == w) { /* (its state is on its way: its lag for after) */
        s_wc.in.lag = (u16)lag;
        s_wc.in.lagOk = 1;
        return;
    }
#endif
    e = COOP_WCLK_E((u32)F - coop_wclk_tick(a) - lag); /* (21 bits: a gap of 18 min and more is no smaller one) */
    if (e > 0 && a->actor_id_value == PROFILE_UPDOWN_LIFT) {
        /* (WP-L 29/12, x37, BOT-NAV's l64 wf1 2J: Luigi back in WF after a death, Mario there 2 min more, the tower's
           two lifts half a loop off Mario's 15 and 19 s; l65 bob 4J: Yoshi's 572 below the others' 5 s) a rotating lift
           (daObjRotateUpdownLift_c) is a pure function of its tick: its loop of 10 waypoints, 5 units an update, snapped
           at each (no rng, no player; a Mega player's kill alone stops one), its pitch 180 degrees on a loop. Its whole
           state is the same 2 loops on: 928 updates in WF (BATTAN's path, m_variant 1: 464 a loop, every waypoint's
           change on both consoles, WP-L's cas17 reads on l64lean), 704 in the others (352: the same corners, its climbs
           420 units, not 700; the game's own fixed point, which gives WF's 464, gives those at any yaw). Its whole 2
           loops of a gap jumped here, its tick on, its state as it is: neither the net's copy past COOP_WCLK_COPY_AT
           (one at a time, each lift standing still meanwhile, the other at its own phase: WF's) nor minutes replayed at
           48 updates a frame behind those in view (BoB's, unseen, as its reads suggest); the rest, under 2 loops,
           replayed (the fade's hold: 240 a frame in view) */
        u32 p = ((const daObjRotateUpdownLift_c *)a)->m_variant ? 928u : 704u, t = coop_wclk_tick(a);
        while ((u32)e >= p) {
            e -= (s32)p;
            t += p;
        }
        coop_wclk_tick_set(a, t);
    }
    g_coop_wclk_st[e == 0 ? 8 : 9]++;
    if ((u32)coop_w_abs(e) > g_coop_wclk_st[7])
        g_coop_wclk_st[7] = (u32)coop_w_abs(e);
    k = coop_wclk_find(w);
    if (e != 0 && (d[3] & 0x80) && !(k < g_coop_wclk_n && (s_wc.shift >> k & 1)) && coop_wride_go_st(a, &since, 0) > 0) {
        /* (G6's, waiting at its start there and here, whatever its tick: its wait's updates leave it as it is; its
           decider's phase at once, neither its whole state nor a replay. A copy stood still while its state came, its
           passenger here counted its wait meanwhile, then it ran the copy's time at once: RR's carpet ~2000 on under a
           newcomer, G7a's p3v. A replay under a passenger: a donut block's count. Its decider's on its way or at its
           end (a one-way DP_LIFT settled), its state or its replay as before; a departure's shift on its way here
           (coop_wride_go_shift before its first update: BK_LIFT01's m_move) kept, G7b) */
        coop_wclk_tick_set(a, (u32)F - lag);
        e = 0; /* (in phase now: the in-phase way below, its correction dropped) */
    }
    ff = e > 0 && coop_world_lv_clk(a, COOP_LV_CLK_CAN, 0, 0) ? COOP_WCLK_FF_FAR : 0; /* (its level's fast-forward's: up to this) */
#if COOP_WCLK_COPY
    if (!COOP_WCLK_NET_ON || !coop_wclk_copyable(a)) {
        if (s_w.inLvl >= 3 && F >= 3)
            ff = COOP_WCLK_FF_FAR;
        /* (G12 28/12, the coordinator's, from B's reading of BOT-S1's BoB: a player back in a level 340 s after his
           death, its bridge's lifts 250 apart from his first frame there to the end) a level without the net, from its
           3rd frame and the session's 3rd on (a net's level: its net ran by then, coop_world_pkg_frame): a gap past
           COOP_WCLK_FAR is replayed all the same, up to COOP_WCLK_FF_FAR (16 min: coop_wclk_fix's gap fits in its s16),
           nothing else would ever bring it in. (l44) One the net cannot copy, in a net's level too (SSL's Tox Boxes) */
    } else if (e > (ff != 0 ? ff : COOP_WCLK_COPY_AT) || e < -COOP_WCLK_COPY_AT) {
        if (k < g_coop_wclk_n)
            coop_wclk_drop(k);
        coop_wclk_need(w); /* (too long to replay: its state) */
        return;
    }
#else
    ff = COOP_WCLK_FF_FAR; /* (no net in any level: the same) */
#endif
    if (e == 0 || e > (ff != 0 ? ff : COOP_WCLK_FAR)) {
        if (k < g_coop_wclk_n)
            coop_wclk_drop(k);
        return;
    }
    coop_wclk_set(k, w, lag, !(COOP_ACTOR_TICK_HI(a) & 1) || a->actor_id_value == PROFILE_BUBBLE);
    /* (its CamBits' bit 0: out of this console's view. An LLL fountain, far
       as it may be, as one in view: its correction, all of it at its next
       gate (coop_wclk_fix), is not left out when all of their places are in
       use) */
}
/* (coop_native/clock.inc: a CLOCK actor about to run while corrections are
   due) -1: hold it this frame, n > 0: n more updates after this one, 0: run
   it as it is; *err: how far behind it is (frames, its decider's copy). stop
   1: the players' view stops it this frame (its decider's copy too: its lag
   one more), its updates due run unseen all the same; COOP_WCLK_FIX_SEEN: it
   runs in this console's view. The frame's COOP_WCLK_BUDGET goes to those in
   view first: an unseen one has what the last frame's in view wanted, less
   what they had this frame, left out (one coming into the view: served from
   its next frame on, its first from what is left) */
extern "C" int coop_wclk_fix(const dActor_c *a, s16 *err, int stop) {
    CoopWid w = coop_world_wid(a);
    s32 e, n;
    int k;
    *err = 0;
    if ((k = coop_wclk_find(w)) == g_coop_wclk_n)
        return 0;
    s_wc.seen = stop == COOP_WCLK_FIX_SEEN ? s_wc.seen | 1u << k : s_wc.seen & ~(1u << k);
    s_wc.fix[k].lag = (u16)(s_wc.fix[k].lag + (stop == 1));
    e = (s16)(u16)((u32)s_w.s.F - COOP_ACTOR_TICK(a) - s_wc.fix[k].lag);
    *err = (s16)e;
    if (e == 0 || s_w.s.F < 0 || (coop_world_decides(a) && !(s_wc.shift >> k & 1))) {
        coop_wclk_drop(k); /* (its decider's phase is the phase: a shift alone moves its state there) */
        return 0;
    }
    if (e < 0)
        return -1;
    if (a->actor_id_value == PROFILE_BUBBLE)
        return e < COOP_WCLK_RUNS ? e : COOP_WCLK_RUNS;
    /* (G12 28/12, BOT-S3's l55i lll.1 in 2J, Luigi back in LLL: its 7 fountains
       came into Mario's phase 4.2 s after the session's start, all in the same
       frame, once the CLOCK actors in Luigi's view had had their 524 updates each
       from the frame's budget; their bubbles at their own times meanwhile, on
       one console only. A fountain's replay jumps its timer from one birth to
       the next (coop_native/clock.inc's coop_wclk_runs): a few updates for its
       whole gap, a bubble's at most. So its gap at once, as soon as its phase
       comes, out of the budget that the others share: COOP_WCLK_RUNS turns a
       frame, 8 640 updates of its gap, all of LLL's (a gap past COOP_WCLK_COPY_AT
       is copied there); the volcano's two, without the net, replay up to
       COOP_WCLK_FF_FAR in a few frames rather than one long one (G7b's review) */
    if (s_wc.rid1 == (u16)(w + 1))
        return 0; /* (our player on it, or jumping from it: as it is, its gap kept for once it is off. Its updates due at
                     once, the fade's hold's too, would take it its way from under our player: the pyramid's lift, our
                     player back on it 60 s on, its decider's long down (G6's go: a gap of 1 987), went down 3 350
                     units in 0.3 s, our player left in the air: 4 of its health; WP-L's PB, G12 27/12) */
    if (g_coop_fade_hold != 0 && (stop == COOP_WCLK_FIX_SEEN || s_wc.vlast == 0)) {
        /* (the fade in waits: in view, what the frame's time allows; the unseen ones too once those in view
           had theirs: nothing is seen yet, and the corrections' places come free for the burst's next ones) */
        if (stop == COOP_WCLK_FIX_SEEN)
            s_wc.vneed = (u16)(s_wc.vneed + (e < COOP_WCLK_RUNS ? e : COOP_WCLK_RUNS));
        return e < COOP_WCLK_HRUNS ? e : COOP_WCLK_HRUNS;
    }
    n = COOP_WCLK_BUDGET - s_wc.runs;
    if (stop != COOP_WCLK_FIX_SEEN && s_wc.vlast > s_wc.vruns)
        n -= s_wc.vlast - s_wc.vruns;
    if (n > COOP_WCLK_RUNS)
        n = COOP_WCLK_RUNS;
    if (n > e)
        n = e;
    if (n < 0)
        n = 0;
    if (stop == COOP_WCLK_FIX_SEEN) {
        s_wc.vneed = (u16)(s_wc.vneed + (e < COOP_WCLK_RUNS ? e : COOP_WCLK_RUNS));
        s_wc.vruns = (u8)(s_wc.vruns + n);
    }
    s_wc.runs = (u8)(s_wc.runs + n);
    return n;
}
/* (coop_native/clock.inc, while the fade in waits) 1: a CLOCK actor in this
   console's view not in its decider's phase yet: the session or its
   authority not known yet, its snapshot not come, its correction due, or its
   state on its way (G2's net). 0 too while we decide its phase */
extern "C" int coop_wclk_unready(const dActor_c *a) {
    CoopWid w = coop_world_wid(a);
    if (!s_w.on || s_w.authMask == 0xff)
        return 1;
    if (coop_world_am_authority() || w == COOP_WID_NONE)
        return 0;
    if (coop_wclk_find(w) < g_coop_wclk_n)
        return 1;
    if (w >= COOP_WID_DIDS)
        return 0;
#if COOP_WCLK_COPY
    if ((s_wc.need[w >> 5] >> (w & 31) & 1) || (s_wc.in.st != 0 && s_wc.in.wid == w))
        return 1;
#endif
    if (s_wc.took[w >> 5] >> (w & 31) & 1)
        return 0;
    s_wc.ask[w >> 5] |= 1u << (w & 31); /* (in our view: asked for first, coop_wclk_ask_out) */
    return 1;
}
/* (G6, HOOKS.md g12-shift) a's state n updates on from its tick's (n < 0: |n|
   behind), its tick its decider's still: a correction (the gate runs the n
   updates now, COOP_WCLK_RUNS a frame, or holds it |n| frames), kept by its
   decider too; 0: not a CLOCK actor here, |n| past COOP_WCLK_SHIFT_MAX, or no
   place (again next frame) */
extern "C" int coop_wclk_shift(dActor_c *a, int n) {
    CoopWid w = coop_world_wid(a);
    int k;
    if (n == 0 || n > COOP_WCLK_SHIFT_MAX || n < -COOP_WCLK_SHIFT_MAX || w == COOP_WID_NONE || s_w.s.F < 0 ||
        !coop_wclk_is(a->actor_id_value))
        return 0;
    if ((k = coop_wclk_find(w)) == g_coop_wclk_n) {
        if (k == COOP_WCLK_FIX)
            return 0;
        coop_wclk_set(k, w, (u32)s_w.s.F - COOP_ACTOR_TICK(a), 0); /* (in phase as far as we know: our lag its decider's) */
    }
    s_wc.shift |= 1u << k;
    coop_wclk_tick_set(a, coop_wclk_tick(a) - (u32)n);
    return 1;
}
/* (CoopWorldClass.want, coop_w_scan with a place free: COOP_WCF_ALWAYS,
   so the far ones too) a CLOCK actor's snapshot now? Its lag only changes
   when one copy stood still and the other ran: once every 256 frames (8 s)
   each, staggered by its id (the scan comes by every few frames), every 64
   while a member is new here (its first 20 s), at each pass of the scan in
   its first 4 s; 2 a frame at most (the others' places), none while nobody
   else is here. A session's first frames (a member came: the session begins
   again, F from 0) are the newcomer's fade in, which waits for the phase of
   each one in its view: the burst's (coop_wclk_burst). A member back in the
   level (after a death, or out and in again) has no burst, the session going
   on: its fade in waits 1 s at most, and a phase sent once every 64 frames
   came up to 2 s late (BoB's bridge lift at another height 1.2 s, BOT-S1,
   l41lean); every 8 its first 4 s, it comes in a pass of the scan */
static u32 coop_w_dist2(const dActor_c *a, int aid); /* (coop_world.cpp, after its classes) */
static u32 coop_wclk_others(void) { /* 0: nobody else here, 7: a member in its first 128 frames here (4 s), 63: its first
                                       600 (20 s), 255: others */
    u32 m = 0, l;
    int k;
    for (k = 0; k < 4; k++)
        if (k != (s_w.s.me & 3) && coop_w_has(k)) {
            l = s_w.inL[k] < 128 ? 7 : s_w.inL[k] < 600 ? 63 : 255;
            if (m == 0 || l < m)
                m = l;
        }
    return m;
}
static int coop_wclk_want(const dActor_c *a) {
    u32 F = (u32)s_w.s.F, m = coop_wclk_others();
    CoopWid w;
    if (s_wc.wantN >= 2 || m == 0)
        return 0;
    w = coop_world_wid(a);
    if ((F - 2 < COOP_WCLK_BURST - 2 && w < COOP_WID_DIDS) || ((F + w * 37) & m) >= 6)
        return 0; /* (the burst's: coop_wclk_burst; else its window) */
    s_wc.wantN++;
    return 1;
}
/* (the authority, coop_wclk_frame) the burst: from the session's frame 2 on
   (the newcomer's pick of us as the authority made: our first record came
   before), each frame the COOP_WCLK_BURST_N level CLOCK actors nearest to
   another player not sent yet in this round, first in our record
   (coop_world_snap_now: the scan's picks one place on), the nearest first.
   Sent once in it: a record full of events (a newcomer's owners told, 4 bytes
   each) has no room for some, left out (coop_world_out), and those go again
   next frame (coop_wclk_burst_out). TTC's 57: ~19 frames a round. Then a
   second round: one taken before the newcomer's pick, or while its
   corrections were all in use */
static void coop_wclk_burst(void) {
    u32 F = (u32)s_w.s.F, best[COOP_WCLK_BURST_N];
    dActor_c *a, *pick[COOP_WCLK_BURST_N];
    int n = 0, i, k, me = s_w.s.me & 3;
    s_wc.bn = 0;
    if (F - 2 >= COOP_WCLK_BURST - 2 || s_wc.bround >= 2 || coop_wclk_others() == 0 || !coop_world_am_authority())
        return;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        CoopWid w;
        u32 d = 0xffffffffu;
        if (a->should_be_killed || !coop_wclk_is(a->actor_id_value) || (w = coop_world_wid(a)) >= COOP_WID_DIDS ||
            (s_wc.sent[w >> 5] >> (w & 31) & 1))
            continue;
        for (k = 0; k < 4; k++)
            if (k != me && coop_w_has(k)) {
                u32 dk = coop_w_dist2(a, k);
                if (dk < d)
                    d = dk;
            }
        d = d >> 1 | (s_wc.ask[w >> 5] >> (w & 31) & 1 ? 0 : 0x80000000u); /* (a newcomer's asked ones first) */
        for (i = n; i > 0 && best[i - 1] > d; i--)
            if (i < COOP_WCLK_BURST_N) {
                best[i] = best[i - 1];
                pick[i] = pick[i - 1];
            }
        if (i < COOP_WCLK_BURST_N) {
            best[i] = d;
            pick[i] = a;
            if (n < COOP_WCLK_BURST_N)
                n++;
        }
    }
    if (n == 0) { /* (every one sent: the next round, or done; its asks from now on) */
        if (++s_wc.bround == 1) {
            MI_CpuClear8(s_wc.sent, sizeof(s_wc.sent));
            MI_CpuClear8(s_wc.ask, sizeof(s_wc.ask));
        }
        return;
    }
    while (n-- > 0) { /* (the farthest first: coop_world_snap_now puts each first) */
        CoopWid w = coop_world_wid(pick[n]);
        coop_wclk_put(pick[n], s_wc.bd[s_wc.bn]);
        if (coop_world_snap_now(w, s_wc.bd[s_wc.bn], COOP_WCLK_LEN))
            s_wc.bw[s_wc.bn++] = w;
    }
}
/* (coop_wclk_stream_out: classes.inc's coop_world_pkg_stream_out, our
   record's build) the burst's snapshots in it: sent. d is the stream's place
   in the record's block, after its events and snapshots (COOP_WHDR on,
   coop_world_out), room the bytes left */
static void coop_wclk_burst_out(const u8 *d, int room) {
    const u8 *b = d - (COOP_WORLD_BLK - room), *p;
    int i, j;
    for (i = 0; i < s_wc.bn; i++)
        for (p = b + COOP_WHDR; p + 3 + COOP_WCLK_LEN <= d; p++) {
            CoopWid w = s_wc.bw[i];
            if (coop_w_get16(p) != w || p[2] != COOP_WCLK_LEN)
                continue;
            for (j = 0; j < COOP_WCLK_LEN && p[3 + j] == s_wc.bd[i][j]; j++)
                ;
            if (j == COOP_WCLK_LEN) {
                s_wc.sent[w >> 5] |= 1u << (w & 31);
                break;
            }
        }
}
#if COOP_WCLK_COPY != 1 /* (the resident net's stream records are its own: no asks with it) */
/* (a newcomer, coop_wclk_frame, while its fade in waits: coop_wclk_unready
   set them) the CLOCK actors in its view whose phase has not come: from
   askAt on, the first bytes of ask with a bit and those after, as many as a
   record takes, first in our record (coop_world_snap_now), each frame of the
   burst till they came (a lost one is asked again) */
static void coop_wclk_ask_out(void) {
    u8 b[COOP_WSNAP_MAX];
    const u8 *m = (const u8 *)s_wc.ask;
    int i, j, n = 0;
    if ((u32)s_w.s.F >= COOP_WCLK_BURST || coop_world_am_authority())
        return;
    for (i = 0; i < COOP_WID_DIDS / 8 && m[(s_wc.askAt + i) % (COOP_WID_DIDS / 8)] == 0; i++)
        ;
    if (i == COOP_WID_DIDS / 8)
        return;
    i = (s_wc.askAt + i) % (COOP_WID_DIDS / 8);
    b[0] = COOP_WCLK_ASK;
    b[1] = (u8)i;
    for (j = 0; j < COOP_WSNAP_MAX - 2 && i + j < COOP_WID_DIDS / 8; j++)
        if ((b[2 + j] = m[i + j]) != 0)
            n = j + 1;
    s_wc.askAt = (u8)((i + n) % (COOP_WID_DIDS / 8));
    coop_world_snap_now(COOP_WID_STREAM, b, 2 + n);
}
/* (classes.inc's coop_world_pkg_stream_in) a newcomer's asks: the
   authority's burst sends those first (this round's; the second round's
   from its asks then) */
static void coop_wclk_ask_in(int aid, const u8 *d, int len) {
    u8 *m = (u8 *)s_wc.ask;
    int j;
    (void)aid;
    if (len < 3 || d[0] != COOP_WCLK_ASK || d[1] >= COOP_WID_DIDS / 8 || !coop_world_am_authority())
        return;
    for (j = 2; j < len && d[1] + j - 2 < COOP_WID_DIDS / 8; j++)
        m[d[1] + j - 2] |= d[j];
}
#else
static void coop_wclk_ask_out(void) {}
#endif
/* the CLOCK profiles, one class for them all (classes.inc's coop_world_pkg_class,
   HOOKS.md g12-class): their bits, w the word (numbers: not in the decomp's enum) */
#define COOP_WCLK_PROFILES(X, w) \
    X(PROFILE_CT_MECHA01, w) X(PROFILE_CT_MECHA02, w) X(PROFILE_CT_MECHA03, w) X(PROFILE_CT_MECHA04L, w) \
    X(PROFILE_CT_MECHA04S, w) X(PROFILE_CT_MECHA05, w) X(PROFILE_CT_MECHA06, w) X(PROFILE_CT_MECHA07, w) \
    X(PROFILE_CT_MECHA08A, w) X(PROFILE_CT_MECHA08B, w) X(PROFILE_CT_MECHA09, w) X(PROFILE_CT_MECHA10, w) \
    X(PROFILE_CT_MECHA11, w) X(121 /* CT_MECHA12L */, w) X(PROFILE_CT_MECHA12S, w) X(PROFILE_PATH_LIFT, w) \
    X(PROFILE_UPDOWN_LIFT, w) X(PROFILE_HS_UPDOWN_LIFT, w) X(89 /* WL_POLELIFT */, w) X(PROFILE_DP_BROCK, w) \
    X(PROFILE_EWM_ICE_BLOCK, w) X(174 /* EMM_LOG */, w) X(PROFILE_EMM_YUKA, w) X(PROFILE_BK_UKISIMA, w) \
    X(PROFILE_BK_ROTEBAR, w) X(PROFILE_BK_DOSSUNBAR_L, w) X(PROFILE_BK_DOSSUNBAR_S, w) \
    X(PROFILE_BK_TRANSBAR, w) X(PROFILE_FL_LONDON, w) X(PROFILE_FL_UKIYUKA, w) X(PROFILE_FL_UKIYUKA_L, w) \
    X(PROFILE_FL_SEESAW, w) X(PROFILE_FL_KOMA_D, w) X(PROFILE_FL_KOMA_U, w) X(PROFILE_FL_UKI_KI, w) \
    X(PROFILE_FM_BATTAN, w) X(PROFILE_WC_UKISIMA, w) X(PROFILE_WC_OBJ04, w) X(PROFILE_RC_DORIFU, w) \
    X(PROFILE_RC_RIFT01, w) X(PROFILE_RC_HANE, w) X(PROFILE_RC_BURANKO, w) X(PROFILE_RC_KAITEN, w) \
    X(PROFILE_RC_GURUGURU, w) X(134 /* KM1_DORIFU */, w) X(PROFILE_KM1_UKISHIMA, w) X(PROFILE_KM1_KURUMA, w) \
    X(PROFILE_KM1_KURUMAJIKU, w) X(PROFILE_KM1_DERU, w) X(PROFILE_KM2_AMI_BOU, w) X(PROFILE_KM2_UKISHIMA, w) \
    X(PROFILE_KM2_RIFUT02, w) X(PROFILE_KM2_RIFUT01, w) X(PROFILE_KM2_NOBIRU, w) X(PROFILE_KM3_KURUMA, w) \
    X(PROFILE_KM3_KURUMAJIKU, w) X(PROFILE_KM3_DORIFU, w) X(PROFILE_KM3_DERU01, w) X(PROFILE_KM3_DERU02, w) \
    X(156 /* KM3_KAITENDAI */, w) X(PROFILE_DOSUN, w) X(PROFILE_DONKAKU, w) X(PROFILE_DONGURU, w) \
    X(PROFILE_BUBBLE, w) X(PROFILE_SHARK, w) X(PROFILE_MANTA, w) X(PROFILE_OBJ_VOLCANO_CANNON, w) \
    X(PROFILE_WATER_HAKIDASI, w) X(PROFILE_WATER_TATUMAKI, w) X(PROFILE_WATER_SUIKOMI, w) \
    X(PROFILE_BIRIKYU, w) X(PROFILE_CLOCK_SHORT, w) X(PROFILE_CLOCK_LONG, w) \
    X(PROFILE_CLOCK_HURIKO, w) X(PROFILE_ONIMASU, w) X(PROFILE_SLIDE_BOX, w) \
    X(PROFILE_OBJ_SHELL, w) X(PROFILE_OBJ_FLAMETHROWER, w) X(PROFILE_FL_PUZZLE, w) \
    /* (G7a 27/12, SYNC-PLAN step 0: the launchers of HMC's rocks, JRB's rising ship; the TORNADO out, SSL's own
       class with its nearest player's console deciding: w_g7a_lv.inc; 28/12: the iron balls' spawners out, their
       balls born shared, w_g7a_lv.inc: one console's spawner makes them; B 28/12: SL's ice block shooter out, its shots
       born shared, w_b4_lv.inc's SL line; SL's snowman breath out, each console's blowing at its nearest player (its
       puffs random: nothing in it to put in phase; its talk over on both, the blown one's puppet in its reach here, no
       puff here for 8 s, its gate the one hold of it: BOT-S4's sl.1) */ \
    X(PROFILE_GORO_ROCK, w) X(PROFILE_KI_FUNE_UP, w) \
    /* (G6's: still till a passenger, its start the passenger's console's) */ \
    X(PROFILE_RC_TIKUWA, w) X(PROFILE_BK_LIFT01, w) X(PROFILE_RC_CARPET, w) X(PROFILE_DP_LIFT, w) X(PROFILE_KM2_AGARU, w) \
    /* (B 28/12, l47) SL's bridge penguin: its round nine fixed steps (s_pg_dfdr_patrol_steps: so far at so fast along \
       their heading, bridge_penguin.cpp), counted in its own updates, no random draw, no gravity, no hit (md_cc_ac_c \
       cleared each frame): its place its update count's. Its authority's place alone (d67ccb9) still let each copy \
       step on its own between two snapshots (438 apart for 1.2 s in 2J, l45): its tick in phase here. A replayed \
       update's steps are unheard (play_bank3_sound_at at its m_cam_space_pos, out of reach) */ \
    X(PROFILE_PENGUIN_DEFENDER, w)
#define COOP_WCLK_B(p, w) | ((p) >> 5 == (w) ? 1u << ((p) & 31) : 0u)
#define COOP_WCLK_W(w) (0u COOP_WCLK_PROFILES(COOP_WCLK_B, w))
extern "C" const u32 g_coop_wclk_bits[12] = {COOP_WCLK_W(0), COOP_WCLK_W(1), COOP_WCLK_W(2), COOP_WCLK_W(3), COOP_WCLK_W(4),
                                              COOP_WCLK_W(5), COOP_WCLK_W(6), COOP_WCLK_W(7), COOP_WCLK_W(8), COOP_WCLK_W(9),
                                              COOP_WCLK_W(10), COOP_WCLK_W(11)};
extern "C" int coop_wclk_is(u32 id) { return id < 384 && (g_coop_wclk_bits[id >> 5] >> (id & 31) & 1); }
static const CoopWorldClass s_wclk_class = {0, COOP_WCLK_LEN, COOP_WCF_TICK | COOP_WCF_ALWAYS, coop_wclk_put, coop_wclk_take, COOP_WCLK_EVENT, coop_wclk_want};
#if COOP_WCLK_COPY == 2
static const CoopWorldClass *coop_world_lv_class(u16 profile); /* (classes.inc) */
/* (classes.inc's coop_world_pkg_class) a CLOCK profile's class: its level's
   net's while that overlay is here (the same, with the net's event), else ours */
static const CoopWorldClass *coop_wclk_class(u16 profile) {
    const CoopWorldClass *c = coop_world_lv_class(profile);
    return c != 0 ? c : &s_wclk_class;
}
#else
#define coop_wclk_class(p) (&s_wclk_class)
#endif
/* each frame, after coop_world_frame (coop_native/clock.inc) */
extern "C" void coop_wclk_frame(void) {
    if (!s_w.on || s_w.s.level != s_wc.level || s_w.s.F < 0 || s_w.s.F < s_wc.lastF) { /* (another level, session: lags of another count) */
        g_coop_wclk_n = 0;
        s_wc.shift = s_wc.seen = 0;
        s_wc.rid1 = 0; /* (another level's: none here till our player lands) */
        s_wc.level = s_w.s.level;
        MI_CpuClear8(s_wc.took, sizeof(s_wc.took));
        MI_CpuClear8(s_wc.sent, sizeof(s_wc.sent));
        MI_CpuClear8(s_wc.ask, sizeof(s_wc.ask));
        s_wc.bn = s_wc.bround = s_wc.askAt = 0;
#if COOP_WCLK_COPY
        MI_CpuClear8(s_wc.need, sizeof(s_wc.need));
        s_wc.needN = 0;
        s_wc.in.st = 0;
        g_coop_wclk_cp = 0;
        if (s_wc.out.buf != 0)
            coop_wclk_out_end();
#if COOP_WCLK_COPY == 2
        s_wc.netF = -64;
#endif
#endif
    }
    s_wc.lastF = s_w.s.F;
#if COOP_WCLK_COPY
    /* (G12 29/12, x173, WP-C's review) a member gone while we ask for a copy or take it, at 3-4: its decider's
       records may come no more (one who left: its objects the authority's, coop_w_members; the authority picked
       again), and net_frame let it stand still till 90 frames after its last record (3 s: a belt of TTC, a carpet
       of RR past COPY_AT). Asked again once the authority is known (one that left it: nobody answers before):
       any member gone, a copy stopped halfway is clean (its words kept aside till all are in, w_clock_net.inc),
       the next one asked of its decider of now */
    if (s_w.authMask != 0xff) {
        if ((u8)(s_wc.in.st - 1) < 2 && (s_wc.in.memb & ~s_w.s.mask & 15) != 0)
            s_wc.in.t = s_w.s.F - 241; /* (past net_frame's 240 and 90: in_end there, its block back, asked again) */
        s_wc.in.memb = (u8)s_w.s.mask;
    }
#endif
    if (s_w.on) {
        coop_wclk_burst();
        coop_wclk_ask_out();
    }
    s_wc.runs = s_wc.wantN = s_wc.vruns = 0;
    s_wc.vlast = s_wc.vneed;
    s_wc.vneed = 0;
    if (s_wc.bandT != 0)
        s_wc.bandT--;
    if (g_coop_wclk_n != 0) { /* (one a frame: a correction whose actor is gone) */
        int k = s_wc.scan++ % g_coop_wclk_n;
        if (coop_world_find(s_wc.fix[k].wid) == 0)
            coop_wclk_drop(k);
    }
#if COOP_WCLK_COPY == 1
    coop_wclk_net_frame();
#endif
}
#if COOP_WCLK_COPY == 2
/* G2's net in the overlays of the levels that have it (CORE-API.md §10), its
   code once in each: the levels whose mechanisms a late member meets (their
   lines in coop_world/lv_pkgs.inc, the same list) */
#define COOP_WCN_LV 07
#define COOP_WCN_NUM 7
#pragma section coop_lv07 begin
#include "coop_world/w_clock_per.inc" /* (30/12, x219: its mechanisms' whole rounds jumped) */
#define COOP_WCN_CLK coop_lv07_wclk_per_clk
#include "coop_world/w_clock_net.inc"
#pragma section coop_lv07 end
#undef COOP_WCN_LV
#undef COOP_WCN_NUM
#define COOP_WCN_LV 14
#define COOP_WCN_NUM 14
#pragma section coop_lv14 begin
#include "coop_world/w_clock_net.inc"
#pragma section coop_lv14 end
#undef COOP_WCN_LV
#undef COOP_WCN_NUM
#define COOP_WCN_LV 16
#define COOP_WCN_NUM 16
#pragma section coop_lv16 begin
#include "coop_world/w_clock_per.inc" /* (30/12, x219: its mechanisms' whole rounds jumped) */
#define COOP_WCN_CLK coop_lv16_wclk_per_clk
#include "coop_world/w_clock_net.inc"
#pragma section coop_lv16 end
#undef COOP_WCN_LV
#undef COOP_WCN_NUM
#define COOP_WCN_LV 17
#define COOP_WCN_NUM 17
#pragma section coop_lv17 begin
#include "coop_world/w_clock_net.inc"
#pragma section coop_lv17 end
#undef COOP_WCN_LV
#undef COOP_WCN_NUM
#define COOP_WCN_LV 18
#define COOP_WCN_NUM 18
#pragma section coop_lv18 begin
#include "coop_world/w_clock_net.inc"
#pragma section coop_lv18 end
#undef COOP_WCN_LV
#undef COOP_WCN_NUM
#define COOP_WCN_LV 21
#define COOP_WCN_NUM 21
#pragma section coop_lv21 begin
#include "coop_world/w_clock_net.inc"
#pragma section coop_lv21 end
#undef COOP_WCN_LV
#undef COOP_WCN_NUM
#define COOP_WCN_LV 27
#define COOP_WCN_NUM 27
#pragma section coop_lv27 begin
#include "coop_world/w_clock_net.inc"
#pragma section coop_lv27 end
#undef COOP_WCN_LV
#undef COOP_WCN_NUM
#define COOP_WCN_LV 28
#define COOP_WCN_NUM 28
#pragma section coop_lv28 begin
#include "coop_world/w_clock_per.inc" /* (30/12, x219) */
#include "coop_world/w_clock_rr.inc" /* (G12 27/12: RR's turntables and flamethrowers jumped, its package's clk) */
#define COOP_WCN_CLK coop_lv28_wclk_rr_clk
#include "coop_world/w_clock_net.inc"
#pragma section coop_lv28 end
#undef COOP_WCN_LV
#undef COOP_WCN_NUM
#define COOP_WCN_LV 35
#define COOP_WCN_NUM 35
#pragma section coop_lv35 begin
#include "coop_world/w_clock_per.inc" /* (30/12, x219: its mechanisms' whole rounds jumped) */
#define COOP_WCN_CLK coop_lv35_wclk_per_clk
#include "coop_world/w_clock_net.inc"
#pragma section coop_lv35 end
#undef COOP_WCN_LV
#undef COOP_WCN_NUM
#define COOP_WCN_LV 37
#define COOP_WCN_NUM 37
#pragma section coop_lv37 begin
#include "coop_world/w_clock_per.inc" /* (30/12, x219) */
#define COOP_WCN_CLK coop_lv37_wclk_per_clk
#include "coop_world/w_clock_net.inc"
#pragma section coop_lv37 end
#undef COOP_WCN_LV
#undef COOP_WCN_NUM
#define COOP_WCN_LV 39
#define COOP_WCN_NUM 39
#pragma section coop_lv39 begin
#include "coop_world/w_clock_per.inc" /* (30/12, x219) */
#define COOP_WCN_CLK coop_lv39_wclk_per_clk
#include "coop_world/w_clock_net.inc"
#pragma section coop_lv39 end
#undef COOP_WCN_LV
#undef COOP_WCN_NUM
#endif
/* (G12 26/12 l7) the fast-forward of TTC's mechanisms over a long gap, in TTC's overlay (its package coop_lv27_wclk_ff) */
#pragma section coop_lv27 begin
#include "coop_world/w_clock_ff.inc"
#pragma section coop_lv27 end
