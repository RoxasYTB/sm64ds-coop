/* coop_world/w_star_puzzle.inc: WP-S's puzzle in Lethal Lava Land (FL_PUZZLE,
   its 14 pieces, and FL_COIN, their manager), in that level's overlay
   (CORE-API.md §10): w_star.inc includes it inside coop_lv14's section, with
   COOP_WPZ(n) its names (coop_lv14_z_n), and puts its frame and its level_in
   in coop_lv14_wps.
   Retail (lava_puzzle_manager.cpp): each piece runs its script, 26 steps of
   25 counted updates, out and back; here its phase Q = step index * 25 + step
   timer (0 to 650: retail's step 25 is index 0), every piece home from Q 650
   to 49 (steps 25 and 0 wait for all). Its step timer counts only while the
   manager has no live coin. Once a player stood on a piece (its m_had_clsn),
   the script's wrap gives the reward, a player within 1000: each piece lets
   out one coin, and the pieces hold (Q 1) until the last coin is gone (taken,
   or its time out), then go on. The pieces never stop out of view (no
   CLIP_BEHAVIOR): G12's CLOCK actors (w_clock.inc's list), in phase on every
   console but for the reward's hold, the authority's (HOOKS.md wps-puzzle):
    - a touch is its player's console's alone (G6: a puppet calls no stood_on):
      ours goes out (TOUCH, once from each console: one taken here too) and
      the other copies take it (a piece's m_had_clsn), so the reward comes at
      the same wrap everywhere, its toucher still here or not;
    - a console whose copy gives the reward plays it (a prediction) and asks
      the authority (REQ); its ruling (GO) gives it on every console: our
      pieces set back to Q 1 if they are home (a pure set: nothing moves
      there; else at their next wrap), the manager's phase 1, the coins the
      authority's (WP-K's born coins, dyn.inc: the pieces are CLOCK actors
      with no owner, their decider the authority, which makes the coins and
      links and counts them; the others' are its copies, linked and counted
      here once our pieces hold: COOP_WPZ(link)), and one coin more in the
      manager's count, the hold's own (no console's pieces go on before the
      authority's);
    - a console holding asks again every 64 frames (REQ: the authority gone,
      or not sure yet, its ruling lost);
    - the authority departs once that coin is all its count has (its own
      coins out, then gone, as retail): DEP, with its first piece's phase and tick now
      (an authority gone with coins still out: the new one counted their
      copies, so it departs once they are gone too);
      on every console the count goes to 0 (coins left stay) and the
      manager's phase to 2 (retail has none: no reward again, no piece lets
      out a coin), and from then on each piece stays set to the authority's
      phase at its own tick (coop_wclk_shift: more updates, or a hold; none
      while G12 copies a state here). A member arriving gets the state (GO;
      DEP with the phase and tick then, to a member departed too): G12's
      replay of its pieces keeps that setting, a copy of their state makes
      it so. Before any reward, a
      member arriving gets the authority's phase too (REF): set to it the
      same way, from the GO on till the DEP not. Alone (no session): our
      hold's own coin out, retail's hold.
   Nothing const here, no switch. */
#ifndef COOP_WPS_C_PUZ /* (once; its headers: w_star.inc's, out of the sections) */
#define COOP_WPS_C_PUZ 0x29 /* the puzzle: arg[1] its op (COOP_WPZ_*), arg[2..3] the sender's first piece's phase,
                               arg[4..5] its tick (COOP_ACTOR_TICK) */
#define COOP_WPZ_REF   0 /* (sent: the authority's phase, no reward yet; our state 0: no reward) */
#define COOP_WPZ_GO    1 /* (our state too: the reward given, our pieces not home yet) */
#define COOP_WPZ_HELD  2 /* (our pieces hold; sent: a GO) */
#define COOP_WPZ_DEP   3
#define COOP_WPZ_REQ   4
#define COOP_WPZ_TOUCH 5
#define COOP_WPZ_STEP  25  /* counted updates a step (WAIT and MOVE alike) */
#define COOP_WPZ_CYCLE 650 /* 26 steps (every one of the 14 scripts: ov064's s_fl_puzzle_step_scripts) */
#define COOP_WPZ_BIAS  (52 * COOP_WPZ_CYCLE) /* (past 32768 + 650: a phase plus a ticks' difference, signed, plus it, >= 0) */
#endif

static struct {
    u32 mgr;    /* the manager's unique_id: another one, another stage */
    CoopWpa a;  /* (w_star.inc: the authority as we see it) */
    u8 st;      /* 0, COOP_WPZ_GO, _HELD, _DEP */
    u8 touched; /* 1: our TOUCH out (a touch here: ours, or theirs taken) */
    u8 ref;     /* 1: our pieces set to the authority's phase (its REF or its DEP taken; not from our GO to its DEP) */
    u16 refP;   /* the authority's first piece's phase then, */
    u16 refT;   /* its tick then */
} COOP_WPZ(s);

static s32 COOP_WPZ(p)(const daObjFl_Puzzle_c *q) { return q->m_step_index * COOP_WPZ_STEP + q->m_step_timer; }
static daObjFl_Puzzle_c *COOP_WPZ(next)(daObjFl_Puzzle_c *q) {
    return (daObjFl_Puzzle_c *)dActor_c::find_with_actor_id(PROFILE_FL_PUZZLE, q);
}
static void COOP_WPZ(out)(u32 op) {
    CoopWorldEv e;
    daObjFl_Puzzle_c *q = COOP_WPZ(next)(0);
    if (op < COOP_WPZ_REQ)
        COOP_WPZ(s).a.ruled = 1; /* (our state: a ruling) */
    MI_CpuClear8(e.arg, sizeof(e.arg));
    e.arg[0] = COOP_WPS_C_PUZ;
    e.arg[1] = (u8)op;
    if (q != 0) {
        coop_wps_put16(e.arg + 2, COOP_WPZ(p)(q));
        coop_wps_put16(e.arg + 4, COOP_ACTOR_TICK(q));
    }
    coop_wps_send(&e, COOP_WID_NONE);
}
/* the reward on our copy (once): our pieces back to Q 1 if they are home (else again next frame), the manager's
   phase 1 (each piece lets out its coin at its next update, as retail), the hold's own coin */
static void COOP_WPZ(go)(daObjFl_Coin_c *m) {
    daObjFl_Puzzle_c *q = COOP_WPZ(next)(0);
    if (COOP_WPZ(s).st == 0) {
        COOP_WPZ(s).st = COOP_WPZ_GO;
        COOP_WPZ(s).ref = 0; /* (the authority's phase holds too: its DEP brings it again) */
    }
    if (COOP_WPZ(s).st != COOP_WPZ_GO || q == 0 || (u32)(COOP_WPZ(p)(q) - 1) >= 2 * COOP_WPZ_STEP - 1)
        return; /* (held already, or gone on; or some piece out, or at its last frame out: later) */
    for (; q != 0; q = COOP_WPZ(next)(q)) {
        q->m_step_index = 0;
        q->m_step_timer = 1;
        q->m_step_active = 1;
    }
    m->m_phase = 1;
    m->m_live_coin_count++;
    COOP_WPZ(s).st = COOP_WPZ_HELD;
}
/* the departure on our copy: the count at 0, the manager's phase 2 (no reward again, no coin: retail's
   daObjFl_Coin_c::behavior and state_wait read 0 and 1 only) */
static void COOP_WPZ(dep)(daObjFl_Coin_c *m) {
    COOP_WPZ(s).st = COOP_WPZ_DEP;
    m->m_phase = 2;
    m->m_live_coin_count = 0;
}
/* each piece set to the authority's phase at its own tick (G12: n more updates, COOP_WCLK_RUNS a frame, or a hold
   of |n| frames; the quicker way, in time), COOP_WCLK_SHIFT_MAX at most a frame. Each frame: a shift moves the tick back at
   once (its updates come after), so a piece reads n 0 from then on, or the rest; one G12 had no place for, or n
   0 (coop_wclk_shift's: nothing), is set next frame. The ticks' difference is signed (ours a frame or two behind
   the authority's at its DEP: the sessions' frames, 3 apart at most), and a piece in phase takes the reference
   (the same line): that difference stays small, a 16-bit tick's wrap never in it. */
static void COOP_WPZ(fix)(void) {
    daObjFl_Puzzle_c *q;
    s32 n;
    u32 Q;
    if (!COOP_WPZ(s).ref || g_coop_wclk_cp)
        return; /* (a state copied here: G12's) */
    for (q = COOP_WPZ(next)(0); q != 0; q = COOP_WPZ(next)(q)) {
        Q = (u32)COOP_WPZ(p)(q);
        n = (s32)((COOP_WPZ(s).refP + (s16)(COOP_ACTOR_TICK(q) - COOP_WPZ(s).refT) + COOP_WPZ_BIAS - Q) % COOP_WPZ_CYCLE);
        if (n > COOP_WPZ_CYCLE / 2)
            n -= COOP_WPZ_CYCLE;
        if (n == 0) {
            COOP_WPZ(s).refP = (u16)Q;
            COOP_WPZ(s).refT = COOP_ACTOR_TICK(q);
        }
        if ((n < -COOP_WCLK_SHIFT_MAX || (n < 0 && g_coop_fade_hold != 0)) && (COOP_WPZ(s).st != 0 || !COOP_WPZ(s).touched))
            n += COOP_WPZ_CYCLE; /* (a piece ahead whose wait would be past COOP_WCLK_SHIFT_MAX frames goes on round its
                                    cycle: COOP_WCLK_RUNS a frame shared by every CLOCK actor (COOP_WCLK_BUDGET), its 14
                                    pieces one after the other, k x (650 - |n|) / 48 frames for k in view, a wait |n| for
                                    all at once: the even point ~130 for 12; up to it, a wait as before. Always on while
                                    our fade in waits, behind it, its corrections due holding it, as coop_wclk_hold_frame
                                    does. Not a wait of up to 325 frames in view: BOT-NAV's LLL 4J l62, Yoshi in last, 7
                                    pieces a cell off 7.4 s; DDD 6 4J, still in LLL, one 9.2 s. G12 28/12, G7b's
                                    threshold) */
        if (n > COOP_WCLK_SHIFT_MAX)
            n = COOP_WCLK_SHIFT_MAX; /* (the rest next frame: its tick set back at once, a piece reads only what is left) */
        else if (n < -COOP_WCLK_SHIFT_MAX)
            n >>= 2; /* (WP-S's guard: a piece touched, no reward yet (st 0), waits as before, a quarter of |n| now; a round
                        would pass its home before the authority's, our copy giving the reward first, our pieces home
                        till its GO, up to 650 updates on, the reward no longer at the same time everywhere) */
        coop_wclk_shift(q, (int)n);
    }
}
/* the authority's coins here (dyn.inc's COIN line: a copy at its place, over the piece that let it out there),
   linked to our manager and counted, as retail's spawn_coin does with its own, once our pieces hold. A piece's
   collision is off with no player within 384 of it (dBgActor_c::is_clsn_in_range, its clip radius): only the
   manager's link gives a coin over it its floor (daCoin_c::state_bounce), so a copy without it fell into the lava
   (B's reading of DESYNC 285, LLL 3 in 4J on l44lean: Mario's coins of the reward at his alone, 6.7 s). Its end
   takes it out of the count (cleanup_resources, never under 0), our DEP sets it at 0, and an authority come later
   departs once these are gone too, as retail. The authority's own one untold (no wid: its birth found the births'
   ring full, w_dyn.inc's 8, its 14 in a frame; BOT-S3's LLL 1 in 4J on l49: 6 at Mario's alone, 6.8 s) is born again
   for the core (its word at its place then, its birth's jump again there), one try a frame once the ring is full
   (B 28/12: never one with its wid, nor one going) */
static void COOP_WPZ(link)(daObjFl_Coin_c *m) {
    dActor_c *c = 0;
    daObjFl_Puzzle_c *q;
    int t = COOP_WPZ(s).a.sure;
    while ((c = dActor_c::find_with_actor_id(PROFILE_COIN, c)) != 0) {
        if ((c->create_param & 0xf) != 2)
            continue; /* (not a piece's, OBJ_FL_COIN_PIECE_COIN_PARAM) */
        if (((daCoin_c *)c)->m_puzzle_manager_id != 0) { /* (linked: ours, or done) */
            if (t && c->m_death_table_id == -1 && !c->should_be_killed) { /* (-1: no wid, a born one's < -1 too) */
                coop_world_dyn_new(c, c->create_param, COOP_WID_NONE); /* (its maker for born only: none, COIN's) */
                t = c->m_death_table_id != -1;
            }
            continue;
        }
        for (q = COOP_WPZ(next)(0); q != 0; q = COOP_WPZ(next)(q))
            if ((u32)(c->m_pos.x - q->m_pos.x + FX32_CONST(240)) < (u32)FX32_CONST(480) &&
                (u32)(c->m_pos.z - q->m_pos.z + FX32_CONST(240)) < (u32)FX32_CONST(480)) { /* (over it: half a cell) */
                ((daCoin_c *)c)->m_puzzle_manager_id = (s32)m->unique_id;
                m->m_live_coin_count++;
                break;
            }
    }
}
static void COOP_WPZ(frame)(void) {
    daObjFl_Coin_c *m = (daObjFl_Coin_c *)dActor_c::find_with_actor_id(PROFILE_FL_COIN, 0);
    daObjFl_Puzzle_c *q;
    u32 r;
    if (m == 0)
        return;
    if (m->unique_id != COOP_WPZ(s).mgr) {
        MI_CpuClear8(&COOP_WPZ(s), sizeof(COOP_WPZ(s))); /* (its authority 0: the first frame's LOST, if any, is
                                                           nothing here) */
        COOP_WPZ(s).mgr = m->unique_id;
    }
    r = coop_wps_auth(&COOP_WPZ(s).a);
    if (r & COOP_WPA_OFF) { /* (alone: retail's, our hold our own coins') */
        if (COOP_WPZ(s).st == COOP_WPZ_HELD) {
            m->m_live_coin_count--; /* (the hold's own: 1 at least while we hold) */
            COOP_WPZ(s).st = COOP_WPZ_DEP;
        }
        COOP_WPZ(s).ref = 0;
        return;
    }
    COOP_WPZ(fix)();
    if (!COOP_WPZ(s).touched && (m->m_piece_flags & FLCOIN_FLAG_PLAYER_TOUCHED)) {
        COOP_WPZ(s).touched = 1; /* (our player's: G6) */
        COOP_WPZ(out)(COOP_WPZ_TOUCH);
    }
    if (COOP_WPZ(s).st == 0 && m->m_phase == 1) { /* (our copy gave it: ours if we rule, else asked) */
        COOP_WPZ(go)(m);
        COOP_WPZ(out)(COOP_WPZ(s).a.sure ? COOP_WPZ_GO : COOP_WPZ_REQ);
    } else if (COOP_WPZ(s).st == COOP_WPZ_GO)
        COOP_WPZ(go)(m); /* (a GO come while some piece was out: at its wrap) */
    else if (COOP_WPZ(s).st == COOP_WPZ_HELD && COOP_WPZ(s).a.sure && m->m_live_coin_count <= 1 &&
             (q = COOP_WPZ(next)(0)) != 0 && !q->m_can_spawn_coin) {
        COOP_WPZ(dep)(m); /* (our coins gone, the hold's own left: once our pieces let theirs out, at their first update
                             since the hold, a frame without it (a cutscene's) no departure) */
        COOP_WPZ(out)(COOP_WPZ_DEP);
    }
    if (COOP_WPZ(s).st == COOP_WPZ_HELD) {
        COOP_WPZ(link)(m);
        if (!COOP_WPZ(s).a.sure && (coop_world_clock() & 63) == 0)
            COOP_WPZ(out)(COOP_WPZ_REQ); /* (again: the authority gone, or not sure yet) */
    }
    if (r & (COOP_WPA_SURE | COOP_WPA_SYNC))
        COOP_WPZ(out)(COOP_WPZ(s).st); /* (ours now; or a member arriving: our phase (REF), our GO, our DEP) */
}
/* a COOP_WEV_LEVEL: 1 ours */
static int COOP_WPZ(in)(const CoopWorldEv *e) {
    daObjFl_Coin_c *m;
    daObjFl_Puzzle_c *q;
    u32 op = e->arg[1];
    if (e->arg[0] != COOP_WPS_C_PUZ)
        return 0;
    if ((m = (daObjFl_Coin_c *)dActor_c::find_with_actor_id(PROFILE_FL_COIN, 0)) == 0)
        return 1; /* (our frame ran first: our state is this manager's) */
    if (op == COOP_WPZ_TOUCH) {
        if ((q = COOP_WPZ(next)(0)) != 0)
            q->m_had_clsn = 1; /* (ours goes out too, once: one more TOUCH from each console) */
    } else if (op == COOP_WPZ_REQ) {
        if (COOP_WPZ(s).a.sure) { /* (the authority's to rule: given now if not yet) */
            COOP_WPZ(go)(m);
            COOP_WPZ(out)(COOP_WPZ(s).st);
        }
    } else if (coop_wps_auth_in(&COOP_WPZ(s).a)) {
        if (op - COOP_WPZ_GO < 2)
            COOP_WPZ(go)(m); /* (GO, HELD: nothing once ours is held or gone on) */
        else if (op == COOP_WPZ_DEP || COOP_WPZ(s).st == 0) { /* (a REF: while no reward here; a DEP again: its phase
                                                                 now, the same setting; or ours alone, set now) */
            if (op == COOP_WPZ_DEP)
                COOP_WPZ(dep)(m);
            COOP_WPZ(s).refP = (u16)coop_wps_get16(e->arg + 2);
            COOP_WPZ(s).refT = (u16)coop_wps_get16(e->arg + 4);
            COOP_WPZ(s).ref = 1;
        }
    }
    return 1;
}
/* (CoopLvPkg.clk, HOOKS.md g12-clk; WP-L 28/12, BOT-S3's LLL in 2J and 4J: pieces a cell off at a member's arrival,
   3 to 61 s) a member come to LLL, or back in it, more than COOP_WCLK_COPY_AT (2 min) after its pieces: each piece
   waited for the net's copy of its state, one at a time (~4.5 s each), a cell off meanwhile (wplpzl2 on l45lean, 2J:
   back 148 s on, 5 pieces of 14 still off a minute later; back 234 s on, the last one in phase 55 s on; back 66 s on,
   replayed in the fade: in phase at once). Out of the reward's hold a piece is a pure function of its tick, and 650
   updates take it out and home again (its script's whole cycle, COOP_WPZ_CYCLE): its gap's whole cycles are jumped at
   its gate (its tick on, nothing else of it changes), the rest (under 650) replayed in the fade, its 240 a frame. A
   hold's phase (the coins' wait) stays fix()'s, from the authority's REF or DEP, as with a replay */
static s32 COOP_WPZ(clk)(dActor_c *a, int op, s32 e, int n) {
    (void)n;
    if (a->actor_id_value != PROFILE_FL_PUZZLE || op == COOP_LV_CLK_SEE)
        return 0;
    if (op == COOP_LV_CLK_CAN)
        return 1; /* (a gap up to COOP_WCLK_FF_FAR replayed with its jumps, not copied) */
    if (e < COOP_WPZ_CYCLE)
        return 0;
    e -= (u32)e % COOP_WPZ_CYCLE;
    coop_wclk_tick_set(a, coop_wclk_tick(a) + (u32)e);
    return e;
}
