/* w_b1.inc's: one copy of his sync a fight (B1_LV: 36, 38, 40; 0: the three, resident), in its own
   namespace; no #include here. */
#if COOP_DEBUG /* (the lab's: /api/mem at the xMAP's address, this copy's) */
/* 0 events out 1 events in 2 states forced 3 states taken (ours ran the same) 4 ours undone
   5 mine hits out 6 mine hits in 7 grabs out 8 grabs in 9 releases out 10 releases in
   11 asks out 12 his state | step << 8 | hold state << 16 | health << 24 (his last behavior)
   13 his epoch | we decide << 8 | ours ahead << 16 | snapshots off << 24 14 his timer | talk step << 16 |
   step counter << 24 15 his behaviors in a session 16 his last change's lag here (his decider's
   timer in the snapshot + its age: frames from his decider's change to ours) | the longest << 16
   17 the lags' sum 18 their count 19 the last snapshot's age | the oldest << 16
   20 coop_b1_hooks' calls sent here (bit 0 bowser_loop, 1 check_hit_mine, 2 rearm, 3 spawn_fireball,
   4 spawn_shockwave) 21 records out (a newcomer's: his fires and floor fireballs out before its ask) | made
   here << 16 22 ours gone as his decider's (told) | records again (each one twice) << 16 */
u32 g_coop_b1_st[23];
#endif

static struct {
    u32 uid;            /* his unique id (0: none here) */
    s32 f;              /* our frames with him */
    u8  on;             /* a session runs: he is shared */
    u8  dec;            /* we decided him in his last behavior */
    u8  ep;             /* his epoch (the last of his decider's we took, or ours) */
    u8  snapEp;         /* the epoch of our last snapshot put first (coop_world_snap_now) */
    u8  pred;           /* his changes we ran on our own since */
    u8  mism;           /* his snapshots with another state at the same epoch */
    u8  snapNew;
    u8  seen;           /* a snapshot of his decider's taken in this session */
    u8  snap[COOP_B1_SNAP];
    u8  holder;         /* the aid whose player holds his tail (COOP_AID_NONE) */
    u8  pend;           /* another's grab while one held him (COOP_AID_NONE) */
    u8  weHold;         /* our player holds his tail: we claimed him */
    u8  relSent;
    u8  lostN;          /* frames another owned him while ours held him */
    s16 pupYaw;         /* the holding puppet's yaw at our last frame */
    s32 giveAt;         /* the frame we give him back (0: none) */
    u8  mineHit;        /* check_hit_mine went off here, this behavior */
    u16 mineId;
    u8  introSent, introHeld, introNext, introMask;
    u8  camWaitF;       /* frames his intro's camera was held back (COOP_B1_CAM_WAIT) */
    u8  camSeen;        /* while it was (coop_b1_cam_wait): 1 another player's state seen in his level, or the host's plan
                           moving; 2 another console's session running in his level */
    s32 introF;         /* the frame his decider's own intro talk ended */
    u8  askSent, talkGiven, endDone, keySent, keyBy; /* (keyBy: 1 + the aid who took his key) */
    u8  keep;           /* 1 + act_dead's step held over his behavior (0: none) */
#if B1_SKY
    u8  grand;          /* the Grand Star's take (COOP_B1_END_*: coop_b1_end; kept over a session's end) */
    u8  flyF, flyers;   /* frames ours waits for its flight; the others ready for it (coop_b1_fly_ready) */
#endif
    u16 pieceSent;      /* the Sky's pieces sent (by variant) */
    u16 pieceUp;        /* the Sky's pieces seen up here (by variant, kept over a session's end) */
    u16 pieceWait;      /* the Sky's pieces fallen at his decider's before our first snapshot of him, up here: their
                           falls asked of his decider's console (COOP_B1_PIECE_ASK, coop_b1_settle) */
    u8  pieceAsk;       /* our first snapshot of him taken (what fell before it: asked then) */
    u8  mineAsk;        /* ...his mines' states asked then (coop_b1_mines_in) */
    s32 pieceF;         /* the frame we asked */
    u8  joinAsk;        /* our first snapshot of him in his fight taken */
    u8  joinWait;       /* ...in his fire attack: its frame asked of his decider's console (COOP_B1_EV_JOIN), his
                           state held off here for the answer */
    u8  joinEp;         /* ...the epoch asked about */
    s32 joinF;          /* ...the frame we asked */
    u8  joinAsked;      /* ...asked, no answer yet */
    u8  tellIn;         /* ...answered: his decider's records of what was out before our join made here from tellInF on
                           (coop_b1_tell_in); his epoch then, and the last of his own fires of it out (coop_b1_join_n) */
    u8  joinE;
    s16 joinN;
    s32 tellInF;
    u8  tellCyc;        /* (his decider) a newcomer's ask: a record of each of his fires and floor fireballs out before
                           it, to its aid (tellE, tellN, tellBall, till tellEnd), each one told it once (COOP_B1_TOLD
                           << aid), till none is left (coop_b1_tell_out); each one twice (tellRep: a block lost) */
    u8  tellRep;
    u8  tellRec[COOP_B1_REC];
    u8  lastRec[COOP_B1_REC]; /* (a newcomer) its last record from him (the same again: made already) */
    u8  tellE[COOP_MAX_PLAYERS];
    u8  tellBall[COOP_MAX_PLAYERS]; /* ...his floor fireballs' next number then */
    s16 tellN[COOP_MAX_PLAYERS];
    s32 tellEnd[COOP_MAX_PLAYERS];
#if B1_SKY
    u8  starAsk;        /* our Grand Star born at its hover after his end (coop_b1_prize_at): 1 its flight asked with
                           the pieces, 2 its first part here (COOP_B1_EV_STAR, coop_b1_star_in) */
    u8  starA[7];       /* ...that part */
#endif
    s32 onF;            /* our frames in this session */
    s32 putF;           /* the frame of our last snapshot of him */
    s32 askF;
    int rng;            /* his own random number */
    daPly_c *tgt;       /* his target after his last behavior (his decider's): his fire's scatter aims at it (coop_b1_fire) */
    u8  fireEp, fireN;  /* his fires of his own (coop_b1_fire_id): the epoch of the last one, their count in it */
    u8  at[5];          /* coop_b1_hooks' calls: their words in their callers */
#if B1_FS || B1_SKY
    u8  nball;          /* the number of his next floor fireball (his decider's count, COOP_B1_EV_SPIT's) */
    struct {
        u32 id;         /* its unique id (0: none) */
        s16 p[3];       /* its place before its update (units); told gone, the sender's (COOP_B1_EV_BALL) */
        u8  n;          /* its number (sent after p: COOP_B1_EV_BALL) */
        u8  told;       /* (his decider) its record out to newcomer aid: bit aid (coop_b1_tell_out) */
        s16 life;       /* what is left of its range less a step (units; COOP_B1_BALL_TOLD: told gone) */
    } ball[COOP_B1_BALLS]; /* his floor fireballs last frame (coop_b1_ball_tag, coop_b1_balls) */
    u8  made[COOP_B1_MADE], madeOk, madeN; /* the numbers of his last floor fireballs had here (coop_b1_ball_had) */
#endif
#if COOP_DEBUG
    u8  age;            /* (the lab's) his last snapshot's age */
#endif
    u8  camPl[COOP_MAX_PLAYERS]; /* the plan's numbers as his intro's camera was first held back (coop_b1_look) */
} s_b1;
#if COOP_DEBUG
/* (the lab's) his decider's change taken here: frames since it changed there */
static void coop_b1_lag(void) {
    u32 lag = (u32)(s_b1.snap[14] & 15) + s_b1.age, hi = g_coop_b1_st[16] >> 16;
    g_coop_b1_st[16] = lag | (lag > hi ? lag : hi) << 16;
    g_coop_b1_st[17] += lag;
    g_coop_b1_st[18]++;
}
#endif

static u32 coop_b1_get16(const u8 *d) { return (u32)(d[0] | d[1] << 8); }
static int coop_b1_is_sky(const daKpa_c *k) { /* (his snapshot's byte 15: the Sky's pieces, else his key's taker) */
#if B1_LV == 0
    return k->m_variant_id == COOP_B1_SKY;
#else
    (void)k;
    return B1_SKY;
#endif
}
static void coop_b1_put16(u8 *d, u32 v) { d[0] = (u8)v; d[1] = (u8)(v >> 8); }
static int coop_b1_seed(u8 e) { return (int)((u32)(e + 1) * 0x6c078965u ^ 0x3a5c1f27u); }
static u8 coop_b1_next(u8 e, int aid) { return (u8)(((e + 4) & 0xfc) | (aid & 3)); }
static void coop_b1_reset(u32 uid) {
    u16 up = uid == s_b1.uid ? s_b1.pieceUp : 0;
    /* his key's taker, kept for the same Bowser: a session gone (its taker left), the next one's newcomers are
       told (his snapshot's d[15]), so none has a second key born (coop_b1_ended) */
    u8 kb = uid != s_b1.uid ? 0 : s_b1.keyBy ? s_b1.keyBy : s_b1.keySent ? (u8)(coop_world_me() + 1) : 0;
#if B1_SKY
    u8 gr = uid == s_b1.uid ? s_b1.grand : 0; /* (the Grand Star's take: its others gone into their endings, ours yet
                                                 to come) */
#endif
    MI_CpuClear8(&s_b1, sizeof(s_b1));
    s_b1.uid = uid;
    s_b1.pieceUp = up;
    s_b1.keyBy = kb;
#if B1_SKY
    s_b1.grand = gr;
#endif
    s_b1.holder = s_b1.pend = COOP_AID_NONE;
}
static int coop_b1_level(void) {
#if B1_LV
    return g_current_sublevel == B1_LV;
#else
    int lv = g_current_sublevel;
    return lv == SUBLEVEL_KOOPA1_BOSS || lv == SUBLEVEL_KOOPA2_BOSS || lv == SUBLEVEL_KOOPA3_BOSS;
#endif
}
/* Bowser here (0: none, or not his fight's sublevel) */
static daKpa_c *coop_b1_bowser(void) {
    dActor_c *a;
    if (!coop_b1_level())
        return 0;
    if (s_b1.uid != 0) {
        a = dActor_c::find_with_id(s_b1.uid);
        if (a != 0 && a->actor_id_value == PROFILE_KOOPA)
            return (daKpa_c *)a;
    }
    a = dActor_c::find_with_actor_id(PROFILE_KOOPA, 0);
    if (a == 0)
        return 0;
    if (a->unique_id != s_b1.uid)
        coop_b1_reset(a->unique_id);
    return (daKpa_c *)a;
}
static daKpaTail_c *coop_b1_tail(const daKpa_c *k) {
    dActor_c *t = dActor_c::find_with_id((u32)k->m_tail_unique_id);
    return t != 0 && t->actor_id_value == PROFILE_KOOPATAIL ? (daKpaTail_c *)t : 0;
}
/* a mine's id on every console: its death id, else its place among the mines */
static u16 coop_b1_mine_id(daKirai_c *m) {
    CoopWid w = coop_world_wid(m);
    dActor_c *a = 0;
    int n = 0;
    if (w != COOP_WID_NONE)
        return w;
    while ((a = dActor_c::find_with_actor_id(PROFILE_KIRAI, a)) != 0 && a != m)
        n++;
    return (u16)(0x8000 | n);
}
static daKirai_c *coop_b1_mine(u32 id) {
    dActor_c *a = 0;
    u32 n = 0;
    if (id < COOP_WID_DIDS) {
        a = coop_world_find((CoopWid)id);
        return a != 0 && a->actor_id_value == PROFILE_KIRAI ? (daKirai_c *)a : 0;
    }
    while ((a = dActor_c::find_with_actor_id(PROFILE_KIRAI, a)) != 0)
        if (n++ == (id & 0xff))
            return (daKirai_c *)a;
    return 0;
}
static void coop_b1_heroes_are(int by, int mask); /* (the Sky's: the ending's heroes, with coop_b1_end) */
static void coop_b1_send(const daKpa_c *k, u8 code, const u8 *p, int n) {
    CoopWorldEv e;
    int i;
    e.type = COOP_WEV_CLASS;
    e.from = 0;
    e.wid = coop_world_wid(k);
    if (e.wid == COOP_WID_NONE)
        return;
    e.arg[0] = code;
    for (i = 1; i < 8; i++)
        e.arg[i] = i - 1 < n ? p[i - 1] : 0;
    coop_world_send(&e);
    B1_ST(0);
}
/* (his decider, newcomer aid's COOP_B1_MINES_ASK) his mines' states here: bit n his n-th mine spent (on every console
   the same order, his level's) */
static void coop_b1_mines_tell(const daKpa_c *k, int aid) {
    dActor_c *a = 0;
    u8 p[2];
    int n;
    p[0] = (u8)aid;
    p[1] = 0;
    for (n = 0; n < COOP_B1_MINES && (a = dActor_c::find_with_actor_id(PROFILE_KIRAI, a)) != 0; n++)
        if (((daKirai_c *)a)->m_state_index != COOP_B1_MINE_ARMED)
            p[1] |= (u8)(1u << n);
    coop_b1_send(k, COOP_B1_EV_MINES, p, 2);
}
/* (a newcomer) his decider's answer: his mines as there. Ours were all armed at our level's load, his spent ones
   (blown up by his hits, none back yet: the authority's, once all are spent) there on our screen alone: BOT-S6's
   s97 on l66, the Sky in 2P, one there 40 s on the screen of a player back in his fight (x66) */
static void coop_b1_mines_in(u32 spent) {
    dActor_c *a = 0;
    int n;
    for (n = 0; n < COOP_B1_MINES && (a = dActor_c::find_with_actor_id(PROFILE_KIRAI, a)) != 0; n++, spent >>= 1) {
        daKirai_c *m = (daKirai_c *)a;
        if ((spent & 1) && m->m_state_index == COOP_B1_MINE_ARMED)
            m->disarm(); /* (with no blast: his was) */
        else if (!(spent & 1) && m->m_state_index == COOP_B1_MINE_SPENT)
            m->rearm();
    }
}
/* the state his intro talk's end starts his fight with (run_intro_talk's) */
static u8 coop_b1_fight_start(const daKpa_c *k) {
    return k->m_variant_id == COOP_B1_FIRE_SEA ? COOP_B1_JUMP : COOP_B1_IDLE;
}
/* every other member's intro talk is over (or his decider waited long enough) */
static int coop_b1_intro_over(void) {
    u32 others = coop_world_members() & ~(1u << coop_world_me()) & 15;
    return (s_b1.introMask & others) == others || (s_b1.introHeld && s_b1.f - s_b1.introF > COOP_B1_INTRO_WAIT_F);
}
#if B1_FS
/* (the Fire Sea's only) his ARENA_TILT from his decider: the floor flat again when his tilt here is cut
   short (act_tilt_lava_platform's end), the floor it tilts when it starts here (as his jumps' landings set it) */
static void coop_b1_tilt(daKpa_c *k, int from, int S) {
    dActor_c *a = dActor_c::find_with_actor_id(PROFILE_KOOPA2BG, 0);
    daKpa2Bg_c *g = (daKpa2Bg_c *)a;
    if (g == 0)
        return;
    if (S == COOP_B1_TILT) {
        k->m_arena_bg_unique_id = g->unique_id;
    } else if (from == COOP_B1_TILT) {
        g->m_angle_x_speed = g->m_angle_y_speed = g->m_angle_z_speed = 0;
        g->m_angle.x = g->m_angle.y = g->m_angle.z = 0;
    }
}
#endif
#if B1_SKY
/* (the Sky's only) the piece of his floor of variant v falls (COOP_B1_EV_PIECE) */
static void coop_b1_piece_in(int v) {
    dActor_c *a = 0;
    if (v < 16)
        s_b1.pieceSent |= (u16)(1u << v); /* (the others' already: not sent from here) */
    while ((a = dActor_c::find_with_actor_id(PROFILE_KOOPA3BG, a)) != 0) {
        daKpa3Bg_c *g = (daKpa3Bg_c *)a;
        if (g->m_variant == v && g->m_state == COOP_B1_PIECE_CHECK)
            g->m_state = COOP_B1_PIECE_FALL;
    }
}
/* the Sky's pieces fallen here (by variant): seen up here once, not up now (falling or gone) */
static u32 coop_b1_fallen(void) {
    dActor_c *a = 0;
    u32 up = 0;
    while ((a = dActor_c::find_with_actor_id(PROFILE_KOOPA3BG, a)) != 0) {
        const daKpa3Bg_c *g = (const daKpa3Bg_c *)a;
        if (g->m_variant < 10 && (g->m_state == COOP_B1_PIECE_START || g->m_state == COOP_B1_PIECE_CHECK))
            up |= 1u << g->m_variant;
    }
    s_b1.pieceUp |= (u16)up;
    return s_b1.pieceUp & ~up;
}
/* (a newcomer) the pieces of ours in m we asked about: gone if p < 0 (they fell long ago at his decider's), else
   where his decider's are, at their fall's frame p (state_fall's place and speed after p frames of it; ours fallen
   meanwhile put back up first) */
static void coop_b1_settle(u32 m, int p) {
    dActor_c *a = 0;
    m &= s_b1.pieceWait;
    if (m == 0)
        return;
    s_b1.pieceWait &= (u16)~m;
    s_b1.pieceSent |= (u16)m; /* (not sent from here: coop_b1_pieces) */
    while ((a = dActor_c::find_with_actor_id(PROFILE_KOOPA3BG, a)) != 0) {
        daKpa3Bg_c *g = (daKpa3Bg_c *)a;
        s32 s = 0;
        int i, q = g->m_state == COOP_B1_PIECE_FALL ? g->m_phase : 0;
        if (!((m >> g->m_variant) & 1) || a->should_be_killed)
            continue;
        if (p < 0) {
            a->mark_for_destruction();
            continue;
        }
        for (i = 0; i < p || i < q; i++) {
            s = i < COOP_B1_PIECE_RISE ? FX32_CONST(8) : s > -FX32_CONST(26) ? s - FX32_CONST(4) : -FX32_CONST(30);
            if (i < p) {
                g->m_pos.y += s;
                g->m_speed.y = s;
            }
            if (i < q)
                g->m_pos.y -= s;
        }
        g->m_phase = (u16)p;
        g->m_state = COOP_B1_PIECE_FALL;
    }
}
/* (his decider, a newcomer's COOP_B1_PIECE_ASK) the pieces falling here and their fall's frames, three an event; the
   last event's bit 0: the others that fell here are gone (coop_b1_told) */
static void coop_b1_tell(const daKpa_c *k) {
    dActor_c *a = 0;
    u8 p[7];
    int n = 0;
    MI_CpuClear8(p, sizeof(p));
    for (;;) {
        const daKpa3Bg_c *g = (const daKpa3Bg_c *)(a = dActor_c::find_with_actor_id(PROFILE_KOOPA3BG, a));
        if (a != 0 && (g->m_state != COOP_B1_PIECE_FALL || a->should_be_killed))
            continue;
        if (a != 0)
            coop_b1_put16(p + 1 + 2 * n++, g->m_variant | (u32)(g->m_phase + 1) << 4);
        if (n == 3 || a == 0) {
            p[0] = (u8)(COOP_B1_PIECE_TOLD | (a == 0));
            coop_b1_send(k, COOP_B1_EV_PIECE, p, 7);
            if (a == 0)
                return;
            MI_CpuClear8(p, sizeof(p));
            n = 0;
        }
    }
}
/* (his decider, a newcomer's COOP_B1_PIECE_ASK) our Grand Star in its flight (its wait, its rise, its bounce): two
   events (COOP_B1_EV_STAR). None at its hover (the newcomer's is there), none not born */
static void coop_b1_star_tell(const daKpa_c *k) {
    const daObjKey_c *o = (const daObjKey_c *)dActor_c::find_with_actor_id(PROFILE_LAST_STAR, 0);
    u8 p[7];
    if (o == 0 || o->m_step < COOP_B1_STAR_FLY || o->m_step >= COOP_B1_STAR_WAIT)
        return;
    p[0] = (u8)(o->m_step << 1 | (o->m_bounce_count != 0) << 3);
    p[1] = (u8)(o->m_state_timer > 255 ? 255 : o->m_state_timer);
    coop_b1_put16(p + 2, (u32)(o->m_pos.x >> 12));
    coop_b1_put16(p + 4, (u32)(o->m_pos.z >> 12));
    p[6] = (u8)(o->m_speed.y >> 12);
    coop_b1_send(k, COOP_B1_EV_STAR, p, 7);
    p[0] = 1;
    coop_b1_put16(p + 1, (u32)(o->m_pos.y >> 12));
    coop_b1_put16(p + 3, (u32)(o->m_horz_speed >> 4));
    coop_b1_put16(p + 5, (u16)o->m_prev_angle.y);
    coop_b1_send(k, COOP_B1_EV_STAR, p, 7);
}
/* (a newcomer after his end) his decider's Grand Star in its flight (COOP_B1_EV_STAR): ours, put at its hover at its
   birth (coop_b1_prize_at), at his decider's star's place in its flight's step with its wait and speeds, its hitbox
   off; its flight's camera steps quiet here (its mark: coop_b1_star_cine). As l65 (at its hover) with no answer, a
   late one (COOP_B1_PIECE_WAIT), or ours taken or gone meanwhile. (l65's hover alone: ours waited there up to 7 s
   before his decider's, still in its wait at his place or in its flight to the middle) */
static void coop_b1_star_in(const u8 *p) {
    daObjKey_c *o;
    const u8 *a = s_b1.starA;
    if (!(p[0] & 1)) {
        if (s_b1.starAsk == 1) {
            MI_CpuCopy8(p, s_b1.starA, 7);
            s_b1.starAsk = 2;
        }
        return;
    }
    if (s_b1.starAsk != 2 || s_b1.f - s_b1.pieceF > COOP_B1_PIECE_WAIT ||
        (o = (daObjKey_c *)dActor_c::find_with_actor_id(PROFILE_LAST_STAR, 0)) == 0 || o->m_step != COOP_B1_STAR_WAIT ||
        o->m_anim_id != 0 || o->should_be_killed)
        return;
    s_b1.starAsk = 0;
    o->m_step = (u8)((a[0] >> 1) & 3);
    o->m_bounce_count = (u8)((a[0] >> 3) & 1);
    o->m_state_timer = a[1];
    o->m_pos.x = (s32)(s16)coop_b1_get16(a + 2) << 12;
    o->m_pos.y = (s32)(s16)coop_b1_get16(p + 1) << 12;
    o->m_pos.z = (s32)(s16)coop_b1_get16(a + 4) << 12;
    o->m_speed.y = (s32)(s8)a[6] << 12;
    o->m_horz_speed = (s32)coop_b1_get16(p + 3) << 4;
    o->m_prev_angle.y = (s16)coop_b1_get16(p + 5);
    o->m_vert_accel = o->m_step == COOP_B1_STAR_FLY ? 0 : COOP_B1_STAR_GRAVITY;
    o->md_cc_ac_pos_c.flags |= COOP_B1_STAR_HIT_OFF;
}
/* (a newcomer) his decider's console's answer to our ask (COOP_B1_PIECE_TOLD) */
static void coop_b1_told(const u8 *arg) {
    int i;
    for (i = 2; i < 8; i += 2) {
        u32 w = coop_b1_get16(arg + i);
        if (w != 0)
            coop_b1_settle(1u << (w & 15), (int)(w >> 4) - 1);
    }
    if (arg[1] & 1)
        coop_b1_settle(COOP_B1_PIECES, -1); /* (the rest we asked about: gone there) */
}
#endif

/* ---- the camera rule (user 26/12, LAB-RULES): his intro and his end are his decider's player's cinematics ----
   His intro's trigger is his decider (the authority when it starts), his end's the one who came to his talk (his
   decider then: COOP_B1_EV_ASK). On any other console, a newcomer's too: his intro camera never starts (let go
   here, out of his update, if it had, before the session; on his decider too, should his intro end before its
   camera's: his tail taken by another meanwhile), no talk begins (coop_b1_no_talk), its player keeps
   its camera and its controls; and his updates, in his intro and from his defeat on, run quiet under that
   player's mark (coop_native/cine.inc, WP-S: our camera as they found it; a key born in them that player's
   cinematic, coop_cine_born: its fall's camera hidden here). The Sky's star (PROFILE_LAST_STAR, daObjKey_c's
   kind 7, its camera over its flight to the middle) is marked at its birth (coop_b1_star_cine: coop_cine_born
   marks a star's and a key's profiles only). A player's own pick of the key or the star is its own (its
   no-control state: its update, not the actor's). */
#ifdef COOP_ACTOR_CINE
#define B1_CINE_GET(a)    (COOP_ACTOR_CINE(a) & 7)
#define B1_CINE_SET(a, v) (COOP_ACTOR_CINE(a) = (u8)((COOP_ACTOR_CINE(a) & COOP_CINE_HOLD) | (v)))
#else
#define B1_CINE_GET(a)    0
#define B1_CINE_SET(a, v) ((void)0)
#endif
/* another player in our level: its console's newest state says so (before any session of ours) */
static int coop_b1_peer_here(void) {
    int s;
    for (s = 1; s < COOP_MAX_PLAYERS; s++) /* (the others' player slots) */
        if (coop_is_peer_in_stage(s, (u8)g_current_sublevel, 0))
            return 1;
    return 0;
}
extern "C" const CoopPlan *coop_plan_4(void); /* (coop_four.cpp) the host's plan: its own, a child's newest from it */
/* 1: the host's plan gives us a session with another console: a number is given to two consoles or more in one level,
   or to the newcomers of a session running there (four_sessions.inc); ours of the level we left goes while we load
   (our level none). The others' states come too late for it with 3 or 4 players: a child's reaches another child in
   slices through the host's relay, ~20 frames (lab, l7 key k7b1b: two children saw nobody in 8 frames, his intro
   camera theirs 10 frames, l8), and the plan had theirs at clock 5-7 */
static int coop_b1_planned(void) {
    const CoopPlan *pl = coop_plan_4();
    int a, me = coop_get_local_aid() & (COOP_MAX_PLAYERS - 1);
    u8 g = (u8)(pl->pl[me] >> 3);
    if (g == 0)
        return 0;
    for (a = 0; a < COOP_MAX_PLAYERS; a++)
        if (a != me && (u8)(pl->pl[a] >> 3) == g)
            return 1;
    return 0;
}
extern "C" const CoopLinkStep *coop_recv_4_link_step(int aid); /* (coop_four.cpp) a console's newest record */
/* While his intro's camera is held back, others coming into his level: 1 the host's plan moves (a number given to
   another console since, or a session there taking newcomers: frOld), 2 another console runs a session here (its
   newest record says so: the host's own, each child's in every host packet, a frame or two old; one let go, "left").
   The host sees a console come when it does, late at times, its number then late (lab, b1f11 27/12, l10f2lean, 4P
   warped together into the Sky's arena: the 4th seen 12 frames after the others, its number at clock 16 while two
   ran theirs there from clock 5, its look over at 10, his intro camera its 12 frames); and a console come once the
   others' numbers were given sees the plan stand still, their states not here yet: their session running, it does */
static int coop_b1_look(void) {
    const CoopPlan *pl = coop_plan_4();
    int a, me = coop_get_local_aid() & (COOP_MAX_PLAYERS - 1), mv = pl->frOld != 0;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopLinkStep *r = coop_recv_4_link_step(a);
        u8 g = (u8)(pl->pl[a] >> 3);
        if (s_b1.camWaitF == 0)
            s_b1.camPl[a] = g; /* (its first frame held back: the numbers it began with) */
        else if (a != me && g != 0 && g != s_b1.camPl[a])
            mv |= 1;
        if (a != me && r->magic == 'L' && COOP_SESS(r->sess) == 1 && r->epoch == (u8)g_current_sublevel)
            mv |= 2;
    }
    return mv;
}
/* (co-op, no session in his level yet: others may be coming in with ours, 26/12 15:14 in the lab: his intro camera
   begun on both consoles at his first frame, 5 frames before their session) his intro camera held back. For
   COOP_B1_CAM_LOOK_F frames it looks for another player in his level: none, it begins (ours alone, or the first to
   come: his decider when the others come; 26/12 15:37 in the lab, alone, the whole wait showed our own camera
   through the level's star wipe, then a cut); one, it waits for the session, at most COOP_B1_CAM_WAIT_F frames
   (ours alone then: his intro as retail's, a little late); the host's plan moving while it looks counts as one seen.
   A session the host's plan gave us with another console holds it too, up to COOP_B1_CAM_FINAL_F frames, and so
   does another console's session seen running in his level while it waits (ours to come: kept, should theirs start
   over meanwhile). In the session it begins on his decider's console only, its authority final (coop_b1_cine) */
static void coop_b1_cam_wait(daKpa_c *k) {
    int plan;
    if (k->m_state != COOP_B1_INTRO_WAIT && k->m_state != COOP_B1_INTRO) {
        if (k->m_cutscene_step == COOP_B1_CAM_WAIT)
            k->m_cutscene_step = COOP_B1_CAM_RELEASE;
        return;
    }
    if (s_b1.camWaitF < COOP_B1_CAM_WAIT_F && coop_is_active())
        s_b1.camSeen |= (u8)(coop_b1_look() | coop_b1_peer_here()); /* (both: the plan's first numbers kept) */
    plan = coop_is_active() && (coop_b1_planned() || (s_b1.camSeen & 2));
    if (!coop_is_active() || s_b1.camWaitF >= (plan ? COOP_B1_CAM_FINAL_F : COOP_B1_CAM_WAIT_F) ||
        (!plan && !s_b1.camSeen && s_b1.camWaitF >= COOP_B1_CAM_LOOK_F)) {
        s_b1.camWaitF = COOP_B1_CAM_BEGUN;
        if (k->m_cutscene_step == COOP_B1_CAM_WAIT)
            k->m_cutscene_step = COOP_B1_CAM_START;
        return;
    }
    if (k->m_cutscene_step == COOP_B1_CAM_START || k->m_cutscene_step == COOP_B1_CAM_WAIT) {
        k->m_cutscene_step = COOP_B1_CAM_WAIT;
        s_b1.camWaitF++;
    }
}
static void coop_b1_cine(daKpa_c *k) {
    int intro = k->m_state == COOP_B1_INTRO_WAIT || k->m_state == COOP_B1_INTRO;
    int dec = coop_world_decides(k);
    u32 mark = 0;
    if (k->m_cutscene_step == COOP_B1_CAM_WAIT &&
        (!intro || coop_world_auth_final() || ++s_b1.camWaitF >= COOP_B1_CAM_FINAL_F))
        k->m_cutscene_step = intro && dec ? COOP_B1_CAM_START : COOP_B1_CAM_RELEASE; /* (held back: begun on his decider's only) */
    if (k->m_cutscene_step != COOP_B1_CAM_START && k->m_cutscene_step != COOP_B1_CAM_RELEASE &&
        k->m_cutscene_step != COOP_B1_CAM_WAIT && (!intro || !dec)) {
        /* his intro camera begun here and not ours to end: begun before the session, or our decision gone, or his
           intro left before its end (his tail taken by another player while ours talks: retail has no such way out,
           its one player held by the talk): let go, as its end does */
        if (g_camera != 0)
            g_camera->m_flags &= ~(u32)CAMERA_FLAG_SCRIPT_HOLD;
        k->m_cutscene_step = COOP_B1_CAM_RELEASE;
    }
    if ((intro || k->m_state == COOP_B1_DEFEATED) && !dec) {
        u8 o = coop_world_owner(coop_world_wid(k));
        mark = (u32)(o == COOP_AID_NONE ? coop_world_authority() : o) + 1;
        if (intro && k->m_cutscene_step != COOP_B1_CAM_WAIT)
            k->m_cutscene_step = COOP_B1_CAM_RELEASE; /* (never to begin here) */
#ifdef COOP_CINE_NEAR
        if (intro)
            mark |= COOP_CINE_NEAR; /* (his nearest player in his updates: its puppet) */
#endif
    }
    B1_CINE_SET(k, mark);
    (void)mark;
}
#if B1_SKY
/* the Sky's star just born here for another console's player (his end, coop_b1_dead_follow, coop_b1_ended):
   that player's cinematic, as his */
static void coop_b1_star_cine(const daKpa_c *k) {
    dActor_c *a = 0;
    u32 t = (u32)B1_CINE_GET(k);
    if (t == 0)
        return;
    while ((a = dActor_c::find_with_actor_id(PROFILE_LAST_STAR, a)) != 0)
        if (B1_CINE_GET(a) == 0)
            B1_CINE_SET(a, t);
}
#endif
/* ---- his state, his decider's ---- */
/* his decider's state S of epoch E, here from its step 0 */
static void coop_b1_force(daKpa_c *k, int S, u8 E) {
    int from = k->m_state;
    if (from == COOP_B1_INTRO_WAIT || from == COOP_B1_INTRO) { /* (his fight began: our intro over, its camera let go) */
        k->m_talk_step = COOP_B1_TALK_OVER;
        k->m_cutscene_step = COOP_B1_CAM_RELEASE;
        k->update_intro_camera();
    }
#if B1_FS
    if ((from == COOP_B1_TILT) != (S == COOP_B1_TILT))
        coop_b1_tilt(k, from, S);
#endif
    if (!s_b1.pred && S != COOP_B1_RECOVER && S != COOP_B1_THROWN && S != COOP_B1_HURT_HOP &&
        (((from == COOP_B1_JUMP || from == COOP_B1_QUICK_JUMP) && k->m_step < 2) || (from == COOP_B1_RECOVER && k->m_step < 3))) {
        k->spawn_boss_landing_dust_here(1); /* his landing, his decider's: ours in his jump still, never down (in the air,
            frames behind, or put in it from its start by another epoch just before), has none of its own (bowser_land's,
            act_big_jump's): BOT-S6's s58, the Fire Sea's tilt, 27 for 2.3 s on his decider's console alone; x58, the Sky
            in 4P, a decider gone, 27 on the new one's alone 0.77 s; s99 on l66, 27 and its ring (281) 3.3 s at his
            decider's alone after a return. (Not a jump of our own guess, pred: a landing there too, ours) */
        play_bank3_sound_at(NCS_SE_SCT_KPP_LAND, &k->m_cam_space_pos); /* and its thud (bowser_land's), else heard at
            his decider's alone (G7b's) */
        if (from == COOP_B1_JUMP)
            k->spawn_shockwave(); /* (act_big_jump's ring at its landing, each console's own) */
    }
    k->m_state = S;
    k->m_step = 0;
    k->m_timer = 0;
    if (S == COOP_B1_FIREBALLS || S == COOP_B1_FIRE_BREATH || S == COOP_B1_ANIM_CHAIN)
        k->m_fire_timer = 0; /* (as the Sky's picker sets it) */
    s_b1.ep = E;
    s_b1.pred = 0;
    s_b1.mism = 0;
    s_b1.rng = coop_b1_seed(E);
    B1_ST(2);
}
/* his fire attacks: a newcomer's from his decider's frame (coop_b1_join_in) */
static int coop_b1_fire_attack(int S) { return S == COOP_B1_FIRE_BREATH || S == COOP_B1_FIREBALLS || S == COOP_B1_ANIM_CHAIN; }
/* the last of his own fires out by now in his attack, by their numbers (coop_b1_fire_id): his breath's row, his sky
   spit's rank (-1 none yet; 255 all, or none in his state) */
static s16 coop_b1_join_n(daKpa_c *k) {
    int r;
    if (k->m_state == COOP_B1_FIRE_BREATH)
        return (s16)((k->m_fire_timer + COOP_B1_FIRE_PERIOD - 1) / COOP_B1_FIRE_PERIOD);
    if (k->m_state != COOP_B1_ANIM_CHAIN)
        return 255;
    r = k->get_mouth_fire_row();
    if (r >= 0)
        return (s16)r;
    return (s16)((u32)k->m_anm_model.file == (u32)s_koopa_animation_files[COOP_B1_ANIM_FIRE_ED]->file_ptr ? 255 : -1);
}
/* a fire's first (root: one of his own fires' numbers, epoch << 8 | n, | COOP_B1_ROOT_TAG; else one of before the
   session) out at his epoch e's fire n (coop_b1_join_n) */
static int coop_b1_old(u32 root, u8 e, s16 n) {
    s8 d = (s8)(((root >> 8) & 0xfc) - (e & 0xfc));
    return !(root & COOP_B1_ROOT_TAG) || d < 0 || (d == 0 && (s16)(root & 0xff) <= n);
}
/* (his decider, newcomer aid's COOP_B1_EV_JOIN) his epoch; in his fire attack, its frame here: its step, its timers,
   his animation, its frame and speed (none out of one: no answer) */
static void coop_b1_join_tell(const daKpa_c *k, int aid) {
    u8 p[7];
    int i = 0;
    MI_CpuClear8(p, sizeof(p));
    p[0] = (u8)(COOP_B1_JOIN_TOLD | (aid & 3) << 1);
    p[1] = s_b1.ep;
    if (coop_b1_fire_attack(k->m_state)) {
        for (; i < COOP_B1_ANIMS && (u32)k->m_anm_model.file != (u32)s_koopa_animation_files[i]->file_ptr; i++)
            ;
        if (i == COOP_B1_ANIMS)
            return;
        p[2] = (u8)((k->m_step & 15) | (k->m_fireball_shots & 3) << 4 | (k->m_anm_model.num_frames_and_flags & ANIM_FLAG_MASK) >> 24);
        p[3] = (u8)(k->m_fire_timer > 255 ? 255 : k->m_fire_timer);
        p[4] = (u8)i;
        p[5] = (u8)(k->m_anm_model.curr_frame >> 12);
        p[6] = (u8)(k->m_anim_speed >> 8);
    }
    coop_b1_send(k, COOP_B1_EV_JOIN, p, 7);
}
/* (a newcomer) his decider's answer: his fire attack here from his decider's frame, not from its start (a breath's
   rows, a sky spit's fires and their seeds from there on, as his decider's: coop_b1_fire_id). Forced from its start as
   l65 did if another epoch came first (his attack over there), or no answer in time (coop_b1_follow). (From its start,
   l65: his breath's first row came 2 s after the force here, his decider's breath at its end or over). Then his decider's
   records of his fires and floor fireballs out before (coop_b1_tell_in); none after no answer */
static void coop_b1_join_in(daKpa_c *k, const u8 *p) {
    int S = s_b1.snap[12] & 31, fa = coop_b1_fire_attack(S), at = p[1] == s_b1.snap[11];
    if (!s_b1.joinAsked || s_b1.f - s_b1.joinF > COOP_B1_TELL_F ||
        (fa && at && (!s_b1.joinWait || p[1] != s_b1.joinEp || p[4] >= COOP_B1_ANIMS || k->m_hold_state != COOP_B1_HOLD_NONE ||
                      k->m_state == COOP_B1_DEFEATED)))
        return; /* (his fire attack now, ours not put at its frame: ours from its start, its own fires, l65's) */
    s_b1.joinAsked = 0;
    s_b1.tellIn = 1; /* his records taken, another epoch first or not: his attack's frame went with them, the fires of his
        sky spit out before and his floor fireballs none on our screen till they burnt out (BOT-S6's s98 on l66, the Sky
        in 4P: Wario back with no fire on its floor, 5 s; x59) */
    s_b1.tellInF = s_b1.f;
    s_b1.joinE = p[1];
    s_b1.joinN = 255;
    if (!at && (s8)((p[1] & 0xfc) - (s_b1.snap[11] & 0xfc)) > 0)
        s_b1.joinN = -1; /* (his answer from an epoch none of his snapshots showed us yet: his state there ours from its
            start when one does, its fires our own, his records those of the epochs before. 255 there undid each of
            ours at its birth for 8 s, none of his attack on our screen) */
    MI_CpuClear8(s_b1.lastRec, COOP_B1_REC);
    if (!fa || !at)
        return;
    s_b1.joinWait = 0;
    coop_b1_force(k, S, p[1]);
    k->m_step = (u8)(p[2] & 15);
    k->m_fireball_shots = (u8)((p[2] >> 4) & 3);
    k->m_fire_timer = p[3];
    k->m_timer = (u16)(1 + p[5]); /* (past its first frame: act_spit_fire_onto_floor draws its shots there) */
    k->init_animation(p[4], (int)((u32)(p[2] & 0xc0) << 24)); /* (its flags: played once or looped) */
    k->m_anm_model.curr_frame = (fx32)p[5] << 12;
    k->m_anim_speed = (fx32)p[6] << 8;
    s_b1.fireEp = p[1];
    s_b1.fireN = (u8)((p[3] + COOP_B1_FIRE_PERIOD - 1) / COOP_B1_FIRE_PERIOD); /* (his sky spit's fires so far) */
    s_b1.joinN = coop_b1_join_n(k);
}
/* his defeat on another console: its talk's steps (st, done: its end) */
static void coop_b1_dead_follow(daKpa_c *k, int st, int done) {
    if (k->m_step == COOP_B1_DEAD_WAIT && st >= COOP_B1_DEAD_TALK && st != COOP_B1_DEAD_HOLD) { /* (its player came) */
        k->m_step = (u8)(st >= COOP_B1_DEAD_FINAL ? COOP_B1_DEAD_FINAL : COOP_B1_DEAD_TALK);
        k->m_step_counter = 1;
        k->m_talk_step = 0;
    }
    if ((k->m_step != COOP_B1_DEAD_TALK && k->m_step != COOP_B1_DEAD_FINAL) || k->m_step_counter > 1 || s_b1.endDone)
        return;
    if (!done && st != COOP_B1_DEAD_TALK + 1 && st != COOP_B1_DEAD_FINAL + 1)
        return;
    s_b1.endDone = 1; /* its talk's end (dead_default_stage_ending's, dead_final_stage_ending's): here */
    Audio::stop_loaded_music_layer1(MUSIC_FADE_FRAMES);
    if (k->m_step == COOP_B1_DEAD_TALK)
        Audio::change_music_volume(SOUND_VOLUME_MAX, FX32_CONST(7.1333));
    else {
        k->spawn_collectable(); /* (the Sky's star, where his decider's came out) */
#if B1_SKY
        coop_b1_star_cine(k);
#endif
    }
    k->m_step_counter = 2;
    k->m_talk_step++;
    k->init_animation(COOP_B1_ANIM_DEAD_ED, ANIM_PLAY_ONCE);
}
/* a newcomer's key or star just born (coop_b1_ended) where his decider's is: born at his place, the middle's after
   his end (dead_hide), the key flew up and down there, at another place than his decider's (it falls where he
   was), and the star flew its flight there (its camera's and its wait's 1.2 s, its rise and its bounce) when
   theirs waited at its hover: a newcomer looked for it elsewhere (BOT-S6's s94 on l62, a decoy back from its
   death: 283 1.3 s, Wario's alone). The key at his decider's key's place (his snapshot's after his end:
   coop_b1_put) with its speed up; the star at its hover (his place is its birth's, theirs: theirs flew to the middle
   from his), its flight over (no camera taken, its hitbox on), as key.cpp's FLY_STEP_BOUNCE leaves it, then in his
   decider's star's flight if it was in it (coop_b1_star_in) */
static void coop_b1_prize_at(const daKpa_c *k, const u8 *d) {
    daObjKey_c *o;
#if B1_SKY
    if (coop_b1_is_sky(k)) {
        if ((o = (daObjKey_c *)dActor_c::find_with_actor_id(PROFILE_LAST_STAR, 0)) == 0)
            return;
        o->m_pos.y = o->m_home_pos.y + COOP_B1_STAR_HOVER;
        o->m_speed.y = 0;
        o->m_vert_accel = 0;
        o->m_step = COOP_B1_STAR_WAIT;
        o->md_cc_ac_pos_c.flags &= ~COOP_B1_STAR_HIT_OFF;
        s_b1.starAsk = 1; /* (his decider's in its flight: ours there, coop_b1_star_in) */
        return;
    }
#endif
#if B1_KEY
    if ((o = (daObjKey_c *)dActor_c::find_with_actor_id(PROFILE_OBJ_KEY, 0)) == 0)
        return;
    o->m_pos.x = o->m_prev_pos.x = (s32)(s16)coop_b1_get16(d) << 12; /* (no sweep from the middle: its floor's
                                                                          check from where it was) */
    o->m_pos.y = o->m_prev_pos.y = ((s32)(s16)coop_b1_get16(d + 2) + 1) << 12; /* (a unit over its floor) */
    o->m_pos.z = o->m_prev_pos.z = (s32)(s16)coop_b1_get16(d + 4) << 12;
    o->m_speed.y = (s32)(s8)d[9] << 12; /* (his decider's key's in its rise, its fall or its bounce: ours goes on as that
        one does; at rest 0. l65's 0: ours fell from rest where theirs rose or fell on) */
#endif
    (void)k;
    (void)d;
}
/* a newcomer after his end (his decider's talk over before we came, our copy of him fresh): his end here at once,
   hidden as his end leaves him (dead_hide), no talk; his key comes out only if nobody took it, the Sky's star
   always (each console's own), where his decider's are (coop_b1_prize_at) */
static void coop_b1_ended(daKpa_c *k, const u8 *d) {
    daKpaTail_c *t;
    coop_world_take_pos(k, d, 2);
    k->m_talk_step = COOP_B1_TALK_OVER;
    k->m_cutscene_step = COOP_B1_CAM_RELEASE;
    k->update_intro_camera();
    k->m_state = COOP_B1_DEFEATED;
    k->m_step = (u8)(k->m_variant_id == COOP_B1_SKY ? COOP_B1_DEAD_FINAL + 1 : COOP_B1_DEAD_TALK + 1);
    k->m_step_counter = 2;
    k->m_health = 0;
    k->dead_hide();
    s_b1.endDone = 1;
    s_b1.ep = d[11];
    Audio::stop_loaded_music_layer1(MUSIC_FADE_FRAMES);
#if B1_KEY
    if (!coop_b1_is_sky(k) && (d[15] & 7))
        s_b1.keyBy = (u8)(d[15] & 7);
#endif
    if (!s_b1.keyBy) {
        k->spawn_collectable(); /* (born in his update: our mark's, coop_b1_cine) */
#if B1_SKY
        coop_b1_star_cine(k);
#endif
        coop_b1_prize_at(k, d);
    }
#if B1_KEY
    if (!coop_b1_is_sky(k) && (d[13] & 15) == COOP_B1_DEAD_TALK + 1) { /* his hidden body at his decider's height and
        heading (coop_b1_put), not his key's: at the key's in its rise, 418 under theirs, BOT-S6's s98 on l66, the Fire Sea
        in 4P, 25 s (x10) */
        k->m_pos.y = (s32)(s16)coop_b1_get16(d + 6) << 12;
        k->m_angle.y = k->m_prev_angle.y = (s16)(d[8] | d[10] << 8);
    }
#endif
    if ((t = coop_b1_tail(k)) != 0)
        t->daKpaTail_c::behavior(); /* (his tail behind him once: off our screen at his start, it ran no more, 1,777 from
                                       theirs there) */
    B1_ST(2);
}
static void coop_b1_hold(daKpa_c *k, daKpaTail_c *t, int aid);
/* a snapshot of his decider's, before his behavior */
static void coop_b1_follow(daKpa_c *k) {
    const u8 *d = s_b1.snap;
    int S, H, st, hp;
    if (!s_b1.snapNew)
        return;
    s_b1.snapNew = 0;
    if (!s_b1.mineAsk) { /* (our first snapshot of him: his mines' states asked) */
        u8 q = COOP_B1_MINES_ASK;
        s_b1.mineAsk = 1;
        coop_b1_send(k, COOP_B1_EV_MINES, &q, 1);
    }
    S = d[12] & 31;
    H = (d[12] >> 5) & 3;
    st = d[13] & 15;
    hp = (d[13] >> 4) & 3;
    if (k->m_health > hp)
        k->m_health = (s8)hp; /* (it only goes down: a newcomer's) */
#if B1_SKY
    if (coop_b1_is_sky(k)) {
        u32 m = ((u32)(d[14] >> 4) | (u32)(d[15] & 63) << 4) & ~coop_b1_fallen() & ~(u32)s_b1.pieceWait, v;
        if (!s_b1.pieceAsk) {
            s_b1.pieceAsk = 1;
            if (m != 0 || (S == COOP_B1_DEFEATED && (d[12] >> 7))) { /* (fallen there before we came: his decider's
                    console asked where they are, falling or gone. Put to fall from their start here, they fell again on
                    our screen alone, 10 s those gone there, 8 s and up to 960 above theirs those falling there: BOT-S6's
                    s77, the Sky in 4P, a decoy back from its death. After his end, his star's flight too: coop_b1_star_in) */
                u8 q = COOP_B1_PIECE_ASK;
                s_b1.pieceWait = (u16)m;
                s_b1.pieceF = s_b1.f;
                coop_b1_send(k, COOP_B1_EV_PIECE, &q, 1);
                m = 0;
            }
        }
        for (v = 0; m != 0; v++, m >>= 1)
            if (m & 1)
                coop_b1_piece_in((int)v); /* (fallen at his decider's since: its event lost or late) */
    }
#endif
#if B1_KEY
    if (!coop_b1_is_sky(k) && !s_b1.keyBy && (d[15] & 7))
        s_b1.keyBy = (u8)(d[15] & 7); /* (taken before we came: coop_b1_key_frame) */
#endif
    if (S == COOP_B1_DEFEATED && (d[12] >> 7) && (k->m_state == COOP_B1_INTRO_WAIT || k->m_state == COOP_B1_INTRO)) {
        coop_b1_ended(k, d); /* (we came after his end) */
        return;
    }
    if (k->m_hold_state != COOP_B1_HOLD_HELD &&
        !(k->m_state == COOP_B1_DEFEATED && k->m_step >= COOP_B1_DEAD_TALK) && !(S == COOP_B1_DEFEATED && st >= COOP_B1_DEAD_TALK))
        coop_world_take_pos(k, d, (k->m_with_mesh_clsn.m_flags & (BGCH_ACTR_ON_GROUND | BGCH_ACTR_JUST_HIT_GROUND)) ==
                                          BGCH_ACTR_ON_GROUND ? 2 : 0); /* (held: in its puppet's hands; his end:
            in place; his intro too, his decider's place and angle: G7a 27/12, G12's Dark World 255 apart 5.5 s. In the
            air, thrown, hopping or dying, his decider's place as it was, not two frames on: ours flies on its own
            speed; put two frames of his throw ahead of it, 120-210 on, it came down short of the edge his flew over,
            its stand-up's footfalls and its bounces' dust on our console alone, BOT-S6's s55, 177 and 178. The frame
            after a landing too: two frames of his decider's fall put ours under the floor, on it again the next frame,
            its bounce undone and its throw over at its first landing where his bounced on 500 to a mine, s58) */
    if (k->m_state == COOP_B1_DEFEATED) {
        if (S == COOP_B1_DEFEATED)
            coop_b1_dead_follow(k, st, d[12] >> 7);
        s_b1.ep = d[11];
        return; /* (his defeat is for good) */
    }
    if (k->m_hold_state != COOP_B1_HOLD_NONE || H != COOP_B1_HOLD_NONE) { /* (held, let go: the grab's events) */
        if (H == COOP_B1_HOLD_HELD && k->m_hold_state == COOP_B1_HOLD_NONE && !s_b1.weHold && ++s_b1.mism > COOP_B1_MISM) {
            s_b1.mism = 0; /* (taken before we came: his holder is his decider, #76) */
            coop_b1_hold(k, coop_b1_tail(k), coop_world_owner(coop_world_wid(k)));
        }
        return;
    }
    k->m_bounce_on_land = (u8)(d[15] >> 7); /* (his decider's: coop_b1_put) */
    if (S == COOP_B1_INTRO_WAIT || S == COOP_B1_INTRO) {
        s_b1.joinAsk = 1; /* (his fight seen from its start) */
        if (k->m_state == COOP_B1_INTRO_WAIT || k->m_state == COOP_B1_INTRO) {
            if (S == COOP_B1_INTRO && k->m_state == COOP_B1_INTRO_WAIT) {
                k->m_state = COOP_B1_INTRO; /* his decider's talk began: his walk here too, from its step, with no talk
                                               (coop_b1_no_talk: start_talk refused at its end; G7a 27/12) */
                k->m_step = (u8)st;
                k->m_timer = 0;
            }
            s_b1.ep = d[11];
            s_b1.pred = 0;
            s_b1.mism = 0;
        }
        return;
    }
    if (!s_b1.joinAsk) { /* (our first snapshot of him in his fight: a newcomer's. His fire attack held for its frame) */
        u8 q = 0;
        s_b1.joinAsk = s_b1.joinAsked = 1;
        s_b1.joinWait = (u8)(coop_b1_fire_attack(S) && k->m_state != S && d[11] != s_b1.ep);
        s_b1.joinEp = d[11];
        s_b1.joinF = s_b1.f;
        coop_b1_send(k, COOP_B1_EV_JOIN, &q, 1);
    }
    if (s_b1.joinWait) {
        if (d[11] == s_b1.joinEp && s_b1.f - s_b1.joinF <= COOP_B1_JOIN_WAIT)
            return; /* (his attack's frame asked: coop_b1_join_in) */
        s_b1.joinWait = 0;
    }
    if (d[11] != s_b1.ep) {
        if (k->m_state == S) { /* ours ran the same */
            s_b1.ep = d[11];
            s_b1.pred = 0;
            s_b1.mism = 0;
            B1_ST(3);
        } else {
            coop_b1_force(k, S, d[11]);
        }
        B1_LAG();
    } else if (k->m_state != S) {
        if (++s_b1.mism > (s_b1.pred ? COOP_B1_MISM_PRED : COOP_B1_MISM))
            coop_b1_force(k, S, d[11]);
    } else {
        s_b1.mism = 0;
    }
    if (S == COOP_B1_WALK && k->m_state == S && d[11] == s_b1.ep && st > COOP_B1_WALK_GAIT && k->m_step <= COOP_B1_WALK_GAIT) {
        k->m_step = (u8)st; /* his walk's stop: his decider's, here now (coop_b1_post) */
        k->m_anm_model.curr_frame = 0;
        k->m_step_counter = 0;
    }
}
/* before his behavior (a session) */
static void coop_b1_pre(daKpa_c *k) {
    int dec = coop_world_decides(k), me = coop_world_me();
    if (dec && !s_b1.dec) { /* ours from now: an epoch of ours */
        s_b1.ep = coop_b1_next(s_b1.ep, me);
        s_b1.pred = 0;
        s_b1.mism = 0;
        if (k->m_state == COOP_B1_DEFEATED && k->m_step == COOP_B1_DEAD_WAIT)
            s_b1.talkGiven = 0; /* (WP-C 29/12) his talk given to one gone before it began here (none of its DEAD_TALK
                snapshots came): ours to give again. Kept, the others' asks went unheard, 3 and 4 players: beaten
                on the ground at theirs, no talk, till our own player came to him (dead_wait_for_mario) */
    }
    s_b1.dec = (u8)dec;
    if (!dec) {
        coop_b1_follow(k);
        if (k->m_state == COOP_B1_DEFEATED && (k->m_step == COOP_B1_DEAD_TALK || k->m_step == COOP_B1_DEAD_FINAL) &&
            k->m_step_counter <= 1) {
            s_b1.keep = (u8)(k->m_step + 1); /* (his talk is another console's player's: none here) */
            k->m_step = COOP_B1_DEAD_HOLD;
        }
        return;
    }
    if (k->m_state == COOP_B1_INTRO && k->m_talk_step >= COOP_B1_TALK_OVER && !s_b1.introHeld) {
        s_b1.introHeld = 1; /* (held here over his decider's start, ours now: its decider gone) */
        s_b1.introNext = coop_b1_fight_start(k);
        s_b1.introF = s_b1.f;
    }
    if (s_b1.introHeld && k->m_state == COOP_B1_INTRO && coop_b1_intro_over()) {
        s_b1.introHeld = 0; /* the fight begins */
        k->m_state = s_b1.introNext;
        k->m_step = 0;
        k->m_timer = 0;
        s_b1.ep = coop_b1_next(s_b1.ep, me);
        s_b1.rng = coop_b1_seed(s_b1.ep);
    }
    if (s_b1.weHold && !s_b1.relSent && (k->m_hold_state == COOP_B1_HOLD_NOW || k->m_hold_state == COOP_B1_HOLD_AFTER)) {
        u8 p[4]; /* our player let go of his tail: his launch's swing and angle (thrown_dropped_update's) */
        coop_b1_put16(p, (u32)(u16)k->m_swing_speed);
        coop_b1_put16(p + 2, (u16)k->m_angle.y);
        coop_b1_send(k, k->m_hold_state == COOP_B1_HOLD_NOW ? COOP_B1_EV_REL_NOW : COOP_B1_EV_REL_AFTER, p, 4);
        B1_ST(9);
        s_b1.relSent = 1;
        s_b1.snapEp = (u8)~s_b1.ep; /* (his launch's place out at once too: coop_b1_frame) */
    }
}
/* after bowser_loop (a session): s0, st0, t0, h0 his state, step, timer and hold state before it */
#if B1_SKY
static void coop_b1_pieces(const daKpa_c *k);
#endif
static void coop_b1_post(daKpa_c *k, int s0, u8 st0, u16 t0, int h0) {
    int s1, me = coop_world_me();
    if (s_b1.keep) {
        k->m_step = (u8)(s_b1.keep - 1);
        s_b1.keep = 0;
    }
    if (h0 != COOP_B1_HOLD_NONE) /* held, or let go this frame: no touch of the floor from before his hold. A hold runs
        no collision, so a grab on his landing frame kept that frame's flag over it, and act_thrown's first frame puffed
        his bounce's dust (177) and its thud where he was let go. Each console's grab its own frame: on one console only
        (end2-t1 01:12:31, x55) */
        k->m_with_mesh_clsn.m_flags &= ~(u32)BGCH_ACTR_JUST_HIT_GROUND;
    s1 = k->m_state;
    if (s_b1.dec) {
        if (s0 == COOP_B1_INTRO && (s1 == COOP_B1_IDLE || s1 == COOP_B1_JUMP) && !coop_b1_intro_over()) {
            s_b1.introNext = (u8)s1; /* our intro talk is over: the fight waits for the others' */
            s_b1.introHeld = 1;
            s_b1.introF = s_b1.f;
            k->m_state = s1 = COOP_B1_INTRO;
            k->m_step = st0;
            k->m_timer = (u16)(t0 + 1);
        }
        if (s1 != s0) {
            s_b1.ep = coop_b1_next(s_b1.ep, me);
            s_b1.rng = coop_b1_seed(s_b1.ep);
        }
        if (s_b1.mineHit) {
            u8 p[5];
            coop_b1_put16(p, s_b1.mineId);
            p[2] = (u8)(k->m_health < 0 ? 0 : k->m_health);
            p[3] = (u8)s1;
            p[4] = s_b1.ep;
            coop_b1_send(k, COOP_B1_EV_MINE, p, 5);
            B1_ST(5);
        }
        if (s_b1.weHold && s0 == COOP_B1_THROWN && s1 != COOP_B1_THROWN && k->m_hold_state == COOP_B1_HOLD_NONE && s_b1.giveAt == 0)
            s_b1.giveAt = s_b1.f + COOP_B1_GIVE; /* landed: his decider again soon */
    } else if (s1 == COOP_B1_WALK && s0 == s1 && st0 <= COOP_B1_WALK_GAIT && k->m_step > COOP_B1_WALK_GAIT &&
               (s_b1.snap[12] & 31) == s1 && (s_b1.snap[13] & 15) <= COOP_B1_WALK_GAIT && s_b1.snap[11] == s_b1.ep) {
        /* his walk's stop is his decider's: his slow gait ends once he faces his target there (act_walk_to_mario: within
           45 degrees at a stride's end), his target's place on each console its own (one's player, a puppet on the
           other's). Ours stopped on its own 1.7 to 5 s before his decider's, which walked on, and stood till his
           snapshots sent it back to its walk's start (COOP_B1_MISM_PRED): his steps' dust on one screen only (BOT-S6's
           l65, the Sky and the Fire Sea, x47: 178 1.2 s). So ours strides on, a stride at a time, till his snapshot's
           step is his stop (then at once: coop_b1_follow) */
        k->m_step = st0;
        B1_ST(4);
    } else if (s1 != s0 && h0 == COOP_B1_HOLD_NONE && k->m_hold_state == COOP_B1_HOLD_NONE) {
        if (s0 == COOP_B1_IDLE || s1 == COOP_B1_HURT_HOP || s1 == COOP_B1_DEFEATED ||
            (s0 == COOP_B1_INTRO && (s1 == COOP_B1_IDLE || s1 == COOP_B1_JUMP))) {
            k->m_state = s0; /* his choices, his hits and his fight's start are his decider's */
            k->m_step = st0;
            k->m_timer = (u16)(t0 + 1);
            B1_ST(4);
        } else { /* what follows on its own: ours too, its rolls as his decider's will be */
            s_b1.pred++;
            s_b1.rng = coop_b1_seed((u8)(((s_b1.ep + 4 * s_b1.pred) & 0xfc) | (s_b1.ep & 3)));
        }
    }
    s_b1.mineHit = 0;
    if (!s_b1.dec && k->m_state == COOP_B1_DEFEATED && st0 == COOP_B1_DEAD_WAIT && k->m_step != COOP_B1_DEAD_WAIT) {
        k->m_step = COOP_B1_DEAD_WAIT; /* our player came: his talk is his decider's to give */
        k->m_step_counter = 0;
        if (!s_b1.askSent || s_b1.f - s_b1.askF > COOP_B1_ASK_AGAIN) {
            coop_b1_send(k, COOP_B1_EV_ASK, 0, 0);
            B1_ST(11);
            s_b1.askSent = 1;
            s_b1.askF = s_b1.f;
        }
    }
#if B1_LV == 0
    if (k->m_variant_id == COOP_B1_SKY)
        coop_b1_pieces(k);
#elif B1_SKY
    coop_b1_pieces(k);
#endif
}
#if B1_SKY
/* the Sky's floor: a piece he lands on falls at his decider's only (the others' touch cleared); a fall
   here that no event or snapshot brought is sent from here, decider or not (it fell at his decider's last
   frame before his decider changed: a grab's claim) */
static void coop_b1_pieces(const daKpa_c *k) {
    dActor_c *a = 0;
    while ((a = dActor_c::find_with_actor_id(PROFILE_KOOPA3BG, a)) != 0) {
        daKpa3Bg_c *g = (daKpa3Bg_c *)a;
        if (!s_b1.dec)
            g->m_touched_koopa = 0;
        if (g->m_state == COOP_B1_PIECE_FALL && !g->m_active && g->m_variant < 16 && !((s_b1.pieceSent >> g->m_variant) & 1)) {
            u8 v = g->m_variant;
            s_b1.pieceSent |= (u16)(1u << v);
            coop_b1_send(k, COOP_B1_EV_PIECE, &v, 1);
        }
    }
}
#endif

/* his intro talk: none on another console than his decider's (the camera rule, coop_b1_cine), a newcomer's
   too; its start refused there (start_talk) while it has not begun (one begun before the session runs to its
   end, and his decider's fight waits for it: COOP_B1_EV_INTRO) */
static int coop_b1_no_talk(const daKpa_c *k) {
    return (k->m_state == COOP_B1_INTRO_WAIT || k->m_state == COOP_B1_INTRO) && k->m_talk_step == COOP_B1_TALK_START &&
           !coop_world_decides(k);
}
#if COOP_DEBUG
/* (the lab's) his state after his behavior, a session or not (BOT-S6's s83, 2P: alone after the other's death, his
   defeat at a mine there went unseen, the lab reading the session's last frame: its bot tried his tail 30 s under
   his body lying for his talk) */
static void coop_b1_dbg(const daKpa_c *k) {
    g_coop_b1_st[12] = (u32)(k->m_state & 0xff) | (u32)k->m_step << 8 | (u32)(k->m_hold_state & 0xff) << 16 | (u32)(u8)k->m_health << 24;
    g_coop_b1_st[13] = (u32)s_b1.ep | (u32)s_b1.dec << 8 | (u32)s_b1.pred << 16 | (u32)s_b1.mism << 24;
    g_coop_b1_st[14] = (u32)k->m_timer | (u32)k->m_talk_step << 16 | (u32)(k->m_step_counter > 255 ? 255 : k->m_step_counter) << 24;
}
#endif
/* bowser_loop, as daKpa_c::behavior calls it (its call sent here): his sync around it (the retail
   behavior picked the closest player before: his decider's here, or ours in his talks) */
static void coop_b1_loop(daKpa_c *k) {
    int rng, s0, h0;
    u8 st0, hold;
    u16 t0;
    daPly_c *p = 0;
    if (!s_b1.on || k->unique_id != s_b1.uid) {
        k->bowser_loop();
#if COOP_DEBUG
        coop_b1_dbg(k);
#endif
        return;
    }
    coop_b1_pre(k);
    if (k->m_state == COOP_B1_INTRO_WAIT || k->m_state == COOP_B1_INTRO || k->m_state == COOP_B1_DEFEATED)
        p = g_players[0];
    else if (!s_b1.dec)
        p = coop_world_player(s_b1.snap[13] >> 6);
    if (p != 0) {
        k->m_target_player = p;
        k->m_angle_to_target = vec3_horz_angle(&k->m_pos, &p->m_pos);
        k->m_dist_to_target = vec3_horz_dist(&k->m_pos, &p->m_pos);
    }
    s0 = k->m_state;
    st0 = s_b1.keep ? (u8)(s_b1.keep - 1) : k->m_step;
    t0 = k->m_timer;
    h0 = k->m_hold_state;
    rng = g_actor_rng.value; /* (his own rolls) */
    g_actor_rng.value = s_b1.rng;
    hold = g_coop_boss_hold;
    if (coop_b1_no_talk(k))
        g_coop_boss_hold = 1; /* (his talk refused this frame: start_talk) */
    k->bowser_loop();
    g_coop_boss_hold = hold;
    s_b1.rng = g_actor_rng.value;
    g_actor_rng.value = rng;
    s_b1.tgt = k->m_target_player;
    coop_b1_post(k, s0, st0, t0, h0);
#if COOP_DEBUG
    coop_b1_dbg(k);
    B1_ST(15);
#endif
}
/* check_hit_mine, as act_thrown calls it (its call sent here): his decider's */
static int coop_b1_hit_mine(daKpa_c *k) {
    if (s_b1.on && k->unique_id == s_b1.uid && !coop_world_decides(k))
        return 0; /* (COOP_B1_EV_MINE) */
    if (!k->check_hit_mine())
        return 0;
    if (s_b1.on) { /* (the mine it set off: still the closest) */
        s_b1.mineHit = 1;
        s_b1.mineId = coop_b1_mine_id((daKirai_c *)k->closest_with_actor_id(PROFILE_KIRAI));
    }
    return 1;
}
/* daKirai_c::rearm, as state_spent calls it (its call sent here; it picks a mine by the camera): the authority's */
static void coop_b1_rearm(daKirai_c *m) {
    daKpa_c *k;
    u8 p[2];
    if (coop_world_on() && !coop_world_am_authority())
        return; /* (COOP_B1_EV_REARM) */
    m->rearm();
    if (!coop_world_on() || (k = coop_b1_bowser()) == 0)
        return;
    coop_b1_put16(p, coop_b1_mine_id(m));
    coop_b1_send(k, COOP_B1_EV_REARM, p, 2);
}
/* his fire's number in its seed (coop_b1_fire): the same on every console, and one fire's alone. A child's draws
   at its birth came from its parent's seed: a flight's or a bounce's phase, a fall's or a toss's heading (never
   changed after). His own fires (a spray of his breath, a grow of his spit into the sky) drew nothing of theirs:
   at his epoch as his rolls' seed has it (coop_b1_post), and a spray's row of his breath it came out at
   (get_mouth_fire_row: his animation's frame, the same for one spray on every console; coop_b1_kids) or a grow's
   rank in his attack, kept in their padding from their first behavior. (A number from their kind alone gave every spray's
   fall the same heading and coin. A spray's rank in his attack: one row more or less on a console gave all the
   next ones there another seed, another size, their flames there 2 to 4 s longer or shorter, BOT-S6's s93 on
   l62: 156, 157 and 159 at Luigi's alone 3.8 s) */
static u32 coop_b1_fire_id(daKpaFire_c *f) {
    u16 *id = (u16 *)f->pad_37a;
    u8 e, n;
    if (f->m_variant == COOP_B1_FIRE_FALL || f->m_variant == COOP_B1_FIRE_TOSS)
        return (u16)f->m_prev_angle.y;
    if (f->m_variant != COOP_B1_FIRE_GROW && f->m_variant != COOP_B1_FIRE_SPRAY)
        return f->m_phase_offset; /* (his mouth fire and a scatter draw nothing that lasts: 0) */
    if (f->m_tick_count == 0) {
        e = (u8)(((s_b1.ep + 4 * s_b1.pred) & 0xfc) | (s_b1.ep & 3));
        if (f->m_variant == COOP_B1_FIRE_SPRAY)
            n = (u8)f->m_sound_id; /* (its row: its first behavior came a frame later, his animation on) */
        else {
            if (e != s_b1.fireEp) {
                s_b1.fireEp = e;
                s_b1.fireN = 0;
            }
            n = ++s_b1.fireN;
        }
        *id = (u16)(e << 8 | n);
    }
    return *id;
}
/* a fire's first (coop_b1_old): his own fire's number; a child's, its parent's (coop_b1_kids) */
static u32 coop_b1_root(const daKpaFire_c *f) {
    if (f->m_variant == COOP_B1_FIRE_GROW || f->m_variant == COOP_B1_FIRE_SPRAY)
        return *(const u16 *)f->pad_37a | COOP_B1_ROOT_TAG;
    return (u32)f->m_sound_id & ~COOP_B1_TOLD_ALL;
}
/* its draws' number as coop_b1_fire_id has it (read only) */
static u32 coop_b1_key(const daKpaFire_c *f) {
    if (f->m_variant == COOP_B1_FIRE_GROW || f->m_variant == COOP_B1_FIRE_SPRAY)
        return *(const u16 *)f->pad_37a;
    if (f->m_variant == COOP_B1_FIRE_FALL || f->m_variant == COOP_B1_FIRE_TOSS)
        return (u16)f->m_prev_angle.y;
    return f->m_phase_offset;
}
/* (a newcomer, a fire's first behavior) his decider's to make here: one of his own out before our join, its copy his
   decider's record (or gone there). (The others: their parents' children here, his told) */
static int coop_b1_told(const daKpaFire_c *f, u32 id) {
    return s_b1.tellIn && !s_b1.dec && s_b1.f - s_b1.tellInF <= COOP_B1_TELL_F &&
           (f->m_variant == COOP_B1_FIRE_GROW || f->m_variant == COOP_B1_FIRE_SPRAY) &&
           coop_b1_old(id | COOP_B1_ROOT_TAG, s_b1.joinE, s_b1.joinN);
}
/* its children born in its behavior (unique ids from u0): its first's number, its told marks; his mouth fire's
   sprays, his breath's row they came out at (coop_b1_fire_id) */
static void coop_b1_kids(const daKpaFire_c *f, u32 u0) {
    daKpa_c *k;
    u32 r;
    if (f->m_variant != COOP_B1_FIRE_MOUTH)
        r = coop_b1_root(f) | ((u32)f->m_sound_id & COOP_B1_TOLD_ALL);
    else
        r = (k = coop_b1_bowser()) != 0 ? (u8)k->get_mouth_fire_row() : 0;
    for (; u0 != fBase_c::m_root_unique_id; u0++) {
        dActor_c *c = dActor_c::find_with_id(u0);
        if (c != 0 && c->actor_id_value == PROFILE_KOOPAFIRE) {
            ((daKpaFire_c *)c)->m_sound_id = (s32)r;
            c->m_flags &= ~(u32)ACTOR_MFLAG_CLIP_RENDER; /* (from its first frame: coop_b1_fire) */
        }
    }
}
/* his fire's behavior (daKpaFire_c, its vtable's: coop_b1_hooks). Its draws were each console's own: its flight,
   its splits, its bounces, its falls, its coins (g_actor_rng), and its scatter aimed at each console's closest
   player (G12's Sky: 580 apart, on one side only 1.9 s). In a session they come from its own seed: its number
   (coop_b1_fire_id), its kind and its age; its closest player is his target, his decider's: the scatter's aim,
   and a burnt-out fire's cap for a Yoshi (G7a 27/12, the coordinator's 17:42: overlay only).
   Its flames are particles only (its render nothing, its shadow drawn in its update): retail's draws them on any
   screen, its profile's one clip flag (CLIP_RENDER) stopping a render with nothing in it. Here that flag gave it
   the session's view (coop_sync_cull): out of a camera's reach (3 072 at two) its update there started no
   particle (coop_fx_hide), its fire alive, a burning one 72 to 152 from its flame on the other screen (BOT-S6's
   l65 Sky, x7: 156/157 on one side only 3.2 to 3.5 s). So it goes: every fire's flames on every screen, as retail's */
static s32 coop_b1_fire(dActor_c *a) {
    daKpaFire_c *f = (daKpaFire_c *)a;
    int was;
    u32 id, u0;
    s32 r;
    a->m_flags &= ~(u32)ACTOR_MFLAG_CLIP_RENDER;
    if (!s_b1.on)
        return f->daKpaFire_c::behavior(); /* (retail's: a call by its name, not through the vtable) */
    id = coop_b1_fire_id(f);
    if (f->m_tick_count == 0 && coop_b1_told(f, id)) {
        f->mark_for_destruction(); /* (its copy his decider's record: coop_b1_tell_in) */
        B1_STA(22, 1);
        return 1;
    }
    was = coop_world_rng_in(coop_world_seed(id | (u32)f->m_variant << 16, (u32)f->m_tick_count));
    if (s_b1.tgt != 0) /* (before_behavior cleared it; its two closest_player calls: a scatter's aim and a burnt-out
                          fire's Yoshi test, his target's on every console: B1's review) */
        g_closest_player_cache = s_b1.tgt;
    u0 = fBase_c::m_root_unique_id;
    r = f->daKpaFire_c::behavior();
    coop_world_rng_out(was);
    if (fBase_c::m_root_unique_id != u0)
        coop_b1_kids(f, u0);
    return r;
}
#if B1_FS || B1_SKY
/* his floor fireball n had here already (by its spit or a record); else marked so */
static int coop_b1_ball_had(u8 n) {
    int i;
    for (i = 0; i < COOP_B1_MADE; i++)
        if (((s_b1.madeOk >> i) & 1) && s_b1.made[i] == n)
            return 1;
    s_b1.made[s_b1.madeN] = n;
    s_b1.madeOk |= (u8)(1u << s_b1.madeN);
    s_b1.madeN = (u8)((s_b1.madeN + 1) & (COOP_B1_MADE - 1));
    return 0;
}
/* his floor fireball a spawned here (0: none), his decider's number n: followed from now on (coop_b1_balls), the
   others' of the same number the same ball (COOP_B1_EV_BALL) */
static void coop_b1_ball_tag(const dActor_c *a, u8 n) {
    int i;
    s_b1.nball = (u8)(n + 1); /* (his decider's next, ours if he goes to us) */
    for (i = 0; a != 0 && i < COOP_B1_BALLS; i++)
        if (s_b1.ball[i].id == 0) {
            s_b1.ball[i].id = a->unique_id;
            s_b1.ball[i].n = n;
            s_b1.ball[i].life = 0; /* (its place and range from its first frame on: coop_b1_balls) */
            return;
        }
}
/* act_spit_fire_onto_floor's call of spawn_fireball (sent here: coop_b1_hooks): his decider's fireball, told to
   the others with its number (COOP_B1_EV_SPIT); a copy spits none of its own. Each console spat at its own animation's frame
   (KPA_FLOOR_FIRE_FRAME) as it followed his decider's state, a fireball lost or one more (G12's BitS 4P: one
   console's alone 3.0 s, 35 to 64 from a player) */
static dActor_c *coop_b1_spit(daKpa_c *k, const FxVec3 *pos, const Vector316 *dir, fx32 hs, fx32 ts, u32 cp) {
    int on = s_b1.on && k->unique_id == s_b1.uid;
    dActor_c *a;
    if (on) {
        u8 p[3];
        if (!s_b1.dec)
            return 0; /* (its call keeps nothing of it) */
        coop_b1_put16(p, (u16)dir->y);
        p[2] = s_b1.nball;
        coop_b1_send(k, COOP_B1_EV_SPIT, p, 3);
    }
    a = k->spawn_fireball(*pos, dir, hs, ts, cp);
    if (on)
        coop_b1_ball_tag(a, s_b1.nball);
    return a;
}
/* his decider's floor fireball here (COOP_B1_EV_SPIT): from his mouth, as act_spit_fire_onto_floor puts it, at
   his decider's heading, of his number n */
static void coop_b1_spit_in(daKpa_c *k, s16 yaw, u8 n) {
    FxVec3 pos = k->m_pos;
    Vector316 dir = k->m_angle;
    if (coop_b1_ball_had(n))
        return; /* (made from his decider's record already: coop_b1_tell_in) */
    dir.y = yaw;
    pos.x += FX_SinIdx((u16)yaw >> 4) * COOP_B1_MOUTH;
    pos.y += COOP_B1_MOUTH_Y;
    pos.z += FX_CosIdx((u16)yaw >> 4) * COOP_B1_MOUTH;
    dir.x = COOP_B1_SPIT_PITCH;
    coop_b1_ball_tag(k->spawn_fireball(pos, &dir, COOP_B1_SPIT_SPEED, COOP_B1_SPIT_TARGET, 0), n);
}
/* (each frame of a session) his floor fireballs (FPAKUN_BALL): one burns the player it meets on that player's
   console only (a puppet marks no object: cc.inc) and goes there with its burst (disappear_poof_dust_at: 295,
   296); elsewhere it flew on through that player's puppet to its range's end, 3 s more, its trail and sparks
   there alone (BOT-S6's s58, the Fire Sea's FPAKUN_BALL, 160, 161). As King Boo's (w_boo_big.inc): one of ours
   gone short of its range's end says where it was and its number (COOP_B1_EV_BALL): near our player it burnt it,
   elsewhere a wall or its floor gone took it here alone (BOT-S6's s93 on l62: the Sky's 295, 296 at Luigi's
   alone 1.4 s, both players 1,400 away, Mario's ball flying on there); one a member said gone (coop_b1_ball_in)
   goes here, at the next frame, with the burst it had there; one at its range's end goes on every console by
   itself; one a player jumped over flies on everywhere */
static void coop_b1_balls(const daKpa_c *k) {
    int i, t = coop_world_aid_of(s_b1.tgt);
    u8 m = (u8)(t < 0 ? 0 : (t + 1) | COOP_CINE_NEAR); /* his target, his decider's (coop_b1_loop): each one's closest
        player in its update (coop_native/cine.inc). Each console's own closest steered it, a player's own or a puppet a
        few frames behind: two players about as far, two ways, 750 to 840 apart 1.2 to 1.9 s (BOT-S6's s98, s99 on l66,
        the Fire Sea in 2P and 4P; x8). As his fires' scatter (coop_b1_fire) */
    for (i = 0; i < COOP_B1_BALLS; i++) {
        daFPknBall_c *b;
        FxVec3 q;
        if (s_b1.ball[i].id == 0)
            continue;
        b = (daFPknBall_c *)dActor_c::find_with_id(s_b1.ball[i].id);
        if (b != 0 && b->should_be_killed)
            b = 0;
        if (b != 0 && s_b1.ball[i].life != COOP_B1_BALL_TOLD) {
            B1_CINE_SET(b, m);
            s_b1.ball[i].p[0] = (s16)(b->m_pos.x >> 12);
            s_b1.ball[i].p[1] = (s16)(b->m_pos.y >> 12);
            s_b1.ball[i].p[2] = (s16)(b->m_pos.z >> 12);
            s_b1.ball[i].life = (s16)((b->m_max_distance - b->m_distance_flown - b->m_horz_speed) >> 12); /* (<= 0:
                                                                                  its range's end its next step) */
            continue;
        }
        q.x = (s32)s_b1.ball[i].p[0] << 12;
        q.y = (s32)s_b1.ball[i].p[1] << 12;
        q.z = (s32)s_b1.ball[i].p[2] << 12;
        if (b != 0) { /* (told gone: its burst at the burnt player's, as his console's update put it, 80 up) */
            q.y += FX32_CONST(80);
            b->disappear_poof_dust_at(q);
            b->mark_for_destruction();
        } else if (s_b1.ball[i].life > 0)
            coop_b1_send(k, COOP_B1_EV_BALL, (const u8 *)s_b1.ball[i].p, 7); /* (its s16s in coop_b1_get16's order,
                                                                                then its number) */
        s_b1.ball[i].id = 0;
    }
}
/* a member's floor fireball of his gone short of its range's end there (COOP_B1_EV_BALL: its player burnt, or a
   wall or its floor gone there alone): ours of its number bursts there as it did and goes, not told back. Not the nearest: ours flies two lags ahead of the member's at his decider's, the
   spit's next one nearer past a lag of 4 to 5 frames, and, ours gone already (it burnt ours too), its neighbour
   went in its place (G7b's). It goes at our next coop_b1_balls, after one update of its own: told with its spit
   (the sender's player at his mouth), ours went before its first, no trail nor sparks here, the sender's there
   0.5 to 0.7 s; and it bursts at the sender's place, not ours further on (BOT-S6's s69, the Fire Sea in 4P: 160,
   161 at Luigi's and Yoshi's alone, 295, 296 up to 1.2 s) */
static void coop_b1_ball_in(const u8 *p) {
    FxVec3 q;
    int i;
    q.x = (s32)(s16)coop_b1_get16(p) << 12;
    q.y = (s32)(s16)coop_b1_get16(p + 2) << 12;
    q.z = (s32)(s16)coop_b1_get16(p + 4) << 12;
    for (i = 0; i < COOP_B1_BALLS; i++) {
        dActor_c *n;
        if (s_b1.ball[i].id == 0 || s_b1.ball[i].n != p[6] || (n = dActor_c::find_with_id(s_b1.ball[i].id)) == 0 ||
            n->should_be_killed || (u32)vec3_dist(&n->m_pos, &q) >= (u32)COOP_B1_BALL_NEAR << 12)
            continue;
        MI_CpuCopy8(p, s_b1.ball[i].p, 6);
        s_b1.ball[i].life = COOP_B1_BALL_TOLD;
        return;
    }
}
#endif
/* ---- a newcomer's fires and floor fireballs out before its join: his decider's records to it (a level package's
   stream, classes.inc's coop_world_lv_stream_out), each one twice (the second one the same: a block lost),
   COOP_B1_REC bytes: 0 its kind (0 a floor fireball) | sub << 3 | its newcomer's aid << 5 | its frames' bit 8 << 7,
   1 its frames (a fireball: its number), 2-3 x, 4-6 y (1/256), 7-8 z (units), 9-10 its draws' number (coop_b1_key;
   a fireball: its heading), 11-12 its heading (a fall's, a toss's: its size; a fireball: its frames), 13 its speed
   up (a fall's, a toss's on its floor: COOP_B1_LANDED; a flight's: its first, at most 15 | its speed on's step << 4;
   a fireball: 12-13 its range flown). The rest as its frames have it: a spray's pitch from its row, a spray's and a
   grow's size, a flight's size by its kind ---- */
static void coop_b1_put_pos(u8 *d, const FxVec3 *p) {
    u32 y = (u32)(p->y >> 4);
    coop_b1_put16(d + 2, (u32)(p->x >> 12));
    d[4] = (u8)y;
    d[5] = (u8)(y >> 8);
    d[6] = (u8)(y >> 16);
    coop_b1_put16(d + 7, (u32)(p->z >> 12));
}
/* (his decider) a fire as good made again elsewhere: not in its first frame, nor in the frame its floor stops it
   or bounces it (its copy a frame off there) */
static int coop_b1_ready(daKpaFire_c *f) {
    return f->m_tick_count != 0 && (f->m_landed != 0 || (f->m_vert_accel != 0 && !f->m_with_mesh_clsn.is_on_ground()));
}
/* (his decider) newcomer aid's ask (COOP_B1_EV_JOIN): his epoch and last fire now (coop_b1_join_n), his next floor
   fireball; a record of each one out before to it */
static void coop_b1_tell_start(daKpa_c *k, int aid) {
    dActor_c *a = 0;
    int i;
    if (aid < 0 || aid >= COOP_MAX_PLAYERS)
        return;
    s_b1.tellE[aid] = s_b1.ep;
    s_b1.tellN[aid] = coop_b1_join_n(k);
    s_b1.tellEnd[aid] = s_b1.f + COOP_B1_TELL_F;
#if B1_FS || B1_SKY
    while ((a = dActor_c::find_with_actor_id(PROFILE_FPAKUN_BALL, a)) != 0) {
        for (i = 0; i < COOP_B1_BALLS && s_b1.ball[i].id != a->unique_id; i++)
            ;
        if (i == COOP_B1_BALLS && !a->should_be_killed)
            coop_b1_ball_tag(a, s_b1.nball); /* one from his time alone (spat out of a session: no number) his spit's
                now, told: missed on the newcomer's screen 5 s and more (BOT-S6's s99 on l66, the Fire Sea in 2P, 2
                there, 3 at his decider's; the Sky in 4P, 1 at the three back, 2 at his decider's; x10) */
    }
    s_b1.tellBall[aid] = s_b1.nball;
    for (i = 0; i < COOP_B1_BALLS; i++)
        s_b1.ball[i].told &= (u8)~(1u << aid);
#endif
    (void)i;
    s_b1.tellCyc = 1;
    while ((a = dActor_c::find_with_actor_id(PROFILE_KOOPAFIRE, a)) != 0)
        ((daKpaFire_c *)a)->m_sound_id &= ~(COOP_B1_TOLD << aid);
}
/* (his decider) a record of one of his fires or floor fireballs out before newcomer o's ask, not told it yet (0:
   none now, -1: none left) */
static int coop_b1_tell_one(u8 *d, int o) {
    dActor_c *a = 0;
    u32 m = COOP_B1_TOLD << o;
    int left = 0;
#if B1_FS || B1_SKY
    int i;
    for (i = 0; i < COOP_B1_BALLS; i++) {
        daFPknBall_c *b;
        if (s_b1.ball[i].id == 0 || ((s_b1.ball[i].told >> o) & 1) || s_b1.ball[i].life == COOP_B1_BALL_TOLD ||
            (s8)(s_b1.ball[i].n - s_b1.tellBall[o]) >= 0 || (b = (daFPknBall_c *)dActor_c::find_with_id(s_b1.ball[i].id)) == 0 ||
            b->should_be_killed)
            continue;
        s_b1.ball[i].told |= (u8)(1u << o);
        d[0] = (u8)(o << 5);
        d[1] = s_b1.ball[i].n;
        coop_b1_put_pos(d, &b->m_pos);
        coop_b1_put16(d + 9, (u16)b->m_prev_angle.y);
        d[11] = (u8)(b->m_state_timer > 255 ? 255 : b->m_state_timer);
        coop_b1_put16(d + 12, (u32)(b->m_distance_flown >> 12));
        return COOP_B1_REC;
    }
#endif
    while ((a = dActor_c::find_with_actor_id(PROFILE_KOOPAFIRE, a)) != 0) {
        daKpaFire_c *f = (daKpaFire_c *)a;
        int v = f->m_variant, s0;
        if (f->should_be_killed || v == COOP_B1_FIRE_MOUTH || v == COOP_B1_FIRE_SCATTER || ((u32)f->m_sound_id & m) ||
            !coop_b1_old(coop_b1_root(f), s_b1.tellE[o], s_b1.tellN[o]))
            continue;
        if (!coop_b1_ready(f)) {
            left = 1; /* (next frame) */
            continue;
        }
        f->m_sound_id |= (s32)m;
        d[0] = (u8)(v | f->m_sub_variant << 3 | o << 5 | ((f->m_frame_count >> 8) & 1) << 7);
        d[1] = (u8)f->m_frame_count;
        coop_b1_put_pos(d, &f->m_pos);
        coop_b1_put16(d + 9, coop_b1_key(f));
        coop_b1_put16(d + 11, v == COOP_B1_FIRE_FALL || v == COOP_B1_FIRE_TOSS ? (u32)f->m_fire_scale : (u16)f->m_prev_angle.y);
        d[13] = (u8)(f->m_speed.y >> 12);
        if (f->m_landed != 0)
            d[13] = COOP_B1_LANDED;
        else if (v == COOP_B1_FIRE_FLIGHT) { /* (its speed up from its first, its terminal one's frames on alike) */
            s0 = (f->m_speed.y >> 12) + f->m_frame_count;
            d[13] = (u8)((s0 > 15 ? 15 : s0) | (f->m_horz_speed / (f->m_sub_variant ? COOP_B1_FLIGHT_STEP1 : COOP_B1_FLIGHT_STEP0)) << 4);
        }
        return COOP_B1_REC;
    }
    return left ? 0 : -1;
}
/* (his decider; the package's stream_out) the next record to a newcomer, each one twice */
static int coop_b1_tell_out(u8 *d, int room) {
    daKpa_c *k;
    int o, r;
    if (!s_b1.tellCyc || !s_b1.on || room < COOP_B1_REC || (k = coop_b1_bowser()) == 0)
        return 0;
    if (s_b1.tellRep) {
        s_b1.tellRep = 0;
        MI_CpuCopy8(s_b1.tellRec, d, COOP_B1_REC);
        return COOP_B1_REC;
    }
    s_b1.tellCyc = 0;
    if (!coop_world_decides(k))
        return 0;
    for (o = 0; o < COOP_MAX_PLAYERS; o++) {
        if (s_b1.tellEnd[o] == 0)
            continue;
        if (s_b1.f - s_b1.tellEnd[o] > 0 || (r = coop_b1_tell_one(d, o)) < 0) {
            s_b1.tellEnd[o] = 0; /* (its time over, or all told) */
            continue;
        }
        s_b1.tellCyc = 1; /* (his snapshot every other block meanwhile: coop_b1_want) */
        if (r > 0) {
            MI_CpuCopy8(d, s_b1.tellRec, COOP_B1_REC);
            s_b1.tellRep = 1;
            B1_STA(21, 1);
            return r;
        }
    }
    return 0;
}
/* (a newcomer; the package's stream_in) his decider's record to us: the fire or the floor fireball made here as it is
   there, if not made already */
static void coop_b1_tell_in(int aid, const u8 *d, int len, s16 fr) {
    daKpa_c *k = coop_b1_bowser();
    daKpaFire_c *f;
    FxVec3 p;
    Vector316 r;
    int v = d[0] & 7, n = d[1] | (d[0] >> 7) << 8, was, i;
    (void)aid;
    (void)fr;
    if (len < COOP_B1_REC || k == 0 || !s_b1.on || !s_b1.tellIn || s_b1.dec || ((d[0] >> 5) & 3) != coop_world_me() ||
        s_b1.f - s_b1.tellInF > COOP_B1_TELL_F)
        return;
    for (i = 0; i < COOP_B1_REC && d[i] == s_b1.lastRec[i]; i++)
        ;
    if (i == COOP_B1_REC) {
        B1_STA(22, 0x10000);
        return; /* (its second time) */
    }
    MI_CpuCopy8(d, s_b1.lastRec, COOP_B1_REC);
    p.x = (s32)(s16)coop_b1_get16(d + 2) << 12;
    p.y = (s32)((u32)d[4] << 8 | (u32)d[5] << 16 | (u32)d[6] << 24) >> 4;
    p.z = (s32)(s16)coop_b1_get16(d + 7) << 12;
    r.x = r.y = r.z = 0;
    if (v == 0) {
#if B1_FS || B1_SKY
        daFPknBall_c *b;
        u8 nb = s_b1.nball;
        if (coop_b1_ball_had(d[1]))
            return;
        r = k->m_angle;
        r.x = COOP_B1_SPIT_PITCH;
        r.y = (s16)coop_b1_get16(d + 9);
        b = (daFPknBall_c *)k->spawn_fireball(p, &r, COOP_B1_SPIT_SPEED, COOP_B1_SPIT_TARGET, 0);
        if (b == 0)
            return;
        b->m_state_timer = d[11];
        b->m_horz_speed = COOP_B1_SPIT_SPEED - COOP_B1_BALL_SLOW * d[11]; /* (approach_linear's, to its target speed) */
        if (b->m_horz_speed < COOP_B1_SPIT_TARGET)
            b->m_horz_speed = COOP_B1_SPIT_TARGET;
        b->m_distance_flown = (s32)coop_b1_get16(d + 12) << 12;
        coop_b1_ball_tag(b, d[1]);
        s_b1.nball = nb; /* (his decider's next: his spits') */
        B1_STA(21, 0x10000);
#endif
        return;
    }
    if (v == COOP_B1_FIRE_MOUTH || v == COOP_B1_FIRE_SCATTER)
        return;
    was = coop_world_rng_in(coop_world_seed(coop_b1_get16(d + 9) | (u32)v << 16, (u32)n)); /* (its init's rolls: none of
                                                                                              ours, all set below) */
    f = (daKpaFire_c *)dActor_c::spawn(PROFILE_KOOPAFIRE, (u32)(((d[0] >> 3) & 3) << 4 | v), p, &r, k->m_area_id, -1);
    coop_world_rng_out(was);
    if (f == 0)
        return;
    B1_STA(21, 0x10000);
    f->m_tick_count = n;
    f->m_frame_count = (u16)n;
    f->m_speed.y = (s32)(s8)d[13] << 12;
    if (v == COOP_B1_FIRE_FALL || v == COOP_B1_FIRE_TOSS) {
        f->m_prev_angle.y = (s16)coop_b1_get16(d + 9);
        f->m_fire_scale = (s32)coop_b1_get16(d + 11);
        if (d[13] == COOP_B1_LANDED) {
            f->m_landed = 1;
            f->m_speed.y = f->m_horz_speed = f->m_vert_accel = 0;
        }
        return;
    }
    f->m_prev_angle.y = (s16)coop_b1_get16(d + 11);
    if (v == COOP_B1_FIRE_GROW || v == COOP_B1_FIRE_SPRAY)
        *(u16 *)f->pad_37a = (u16)coop_b1_get16(d + 9);
    else
        f->m_phase_offset = (u16)coop_b1_get16(d + 9);
    if (v == COOP_B1_FIRE_GROW)
        f->m_fire_scale = FX32_CONST(2) + COOP_B1_GROW_STEP * n;
    else if (v == COOP_B1_FIRE_SPRAY) { /* (its pitch from its row's, down a step a frame to its last: update_spray) */
        int row = d[9] == COOP_B1_ROW_WRAP || d[9] > COOP_B1_ROW_LAST ? 0 : d[9];
        s16 a0 = (s16)(s_mouth_pose_rows[row * 5 + 4] + COOP_B1_MOUTH_PITCH);
        for (i = 0; i < n && a0 > COOP_B1_SPRAY_LOW; i++)
            a0 -= COOP_B1_SPRAY_DIP;
        f->m_prev_angle.x = a0;
        f->m_speed.y = 0;
        f->m_fire_scale = FX32_CONST(2) + COOP_B1_SPRAY_GROW * (n < COOP_B1_SPRAY_GROWN ? n : COOP_B1_SPRAY_GROWN);
    } else if (v == COOP_B1_FIRE_FLIGHT) {
        s32 s = (d[13] & 15) - n, t = f->m_sub_variant ? COOP_B1_FLIGHT_LOW1 : COOP_B1_FLIGHT_LOW0;
        f->m_speed.y = (s < t ? t : s) << 12;
        f->m_horz_speed = (d[13] >> 4) * (f->m_sub_variant ? COOP_B1_FLIGHT_STEP1 : COOP_B1_FLIGHT_STEP0);
        f->m_fire_scale = f->m_sub_variant ? FX32_CONST(8) : FX32_CONST(5);
    } else {
        f->m_fire_scale = FX32_CONST(5); /* (a bounce: its scatter's) */
        f->m_kpa_unique_id = (s32)k->unique_id;
    }
}
#if B1_SKY
/* act_jump_onto_stage's call of spawn_shockwave (sent here: coop_b1_hooks): his decider's ring, told to the others
   with his place (COOP_B1_EV_RING); a copy makes none of its own. His landing back on his floor asks each console's
   own floor under him (a piece of it: he jumps again, no ring; else a ring), and the answers were not the same
   everywhere (BOT-S6's s55: the ring at Mario's console alone 3.0 s, its shock there too; at Luigi's, his decider's,
   he had come down on a piece) */
static void coop_b1_ring(daKpa_c *k) {
    if (s_b1.on && k->unique_id == s_b1.uid) {
        u8 p[6];
        if (!s_b1.dec)
            return;
        coop_b1_put16(p, (u32)(k->m_pos.x >> 12));
        coop_b1_put16(p + 2, (u32)(k->m_pos.y >> 12));
        coop_b1_put16(p + 4, (u32)(k->m_pos.z >> 12));
        coop_b1_send(k, COOP_B1_EV_RING, p, 6);
    }
    k->spawn_shockwave();
}
/* his decider's ring here (COOP_B1_EV_RING): spawn_shockwave's, at his decider's place (ours may be up: a copy that
   came down on a piece jumps again) */
static void coop_b1_ring_in(daKpa_c *k, const u8 *a) {
    FxVec3 was = k->m_pos;
    k->m_pos.x = (s32)(s16)coop_b1_get16(a) << 12;
    k->m_pos.y = (s32)(s16)coop_b1_get16(a + 2) << 12;
    k->m_pos.z = (s32)(s16)coop_b1_get16(a + 4) << 12;
    k->spawn_shockwave();
    k->m_pos = was;
}
#endif
#pragma push
#pragma thumb off /* (called by his overlay's ARM code: a BL, no change of state; tools/arm_only.txt) */
static void coop_b1_loop_a(daKpa_c *k) { coop_b1_loop(k); }
static int coop_b1_hit_mine_a(daKpa_c *k) { return coop_b1_hit_mine(k); }
static void coop_b1_rearm_a(daKirai_c *m) { coop_b1_rearm(m); }
#if B1_FS || B1_SKY
static dActor_c *coop_b1_spit_a(daKpa_c *k, const FxVec3 *pos, const Vector316 *dir, fx32 hs, fx32 ts, u32 cp) {
    return coop_b1_spit(k, pos, dir, hs, ts, cp);
}
#endif
#if B1_SKY
static void coop_b1_ring_a(daKpa_c *k) { coop_b1_ring(k); }
#endif
#pragma pop
/* the BL to from in fn (its only call in his overlay) a BL to to (its word's place kept in s_b1.at[i]) */
static void coop_b1_bl(int i, const char *fn, const char *from, void (*to)()) {
    volatile u32 *w = (volatile u32 *)fn;
    u32 n;
    for (n = s_b1.at[i]; n < 160; n++) {
        u32 v = w[n], at = (u32)&w[n] + 8, t = at + (u32)((s32)(v << 8) >> 6);
        if ((v & 0x0f000000) != 0x0b000000 || v >> 28 == 0xf || (t != (u32)from && t != (u32)to))
            continue;
        s_b1.at[i] = (u8)n;
        if (t == (u32)to)
            return; /* (ours already) */
        w[n] = (v & 0xff000000) | (((u32)to - at) >> 2 & 0xffffff);
        DC_FlushRange((const void *)&w[n], 4);
        IC_InvalidateRange((void *)&w[n], 4);
#if COOP_DEBUG
        g_coop_b1_st[20] |= 1u << i;
#endif
        return;
    }
    s_b1.at[i] = 0;
}
/* (his overlay, ov060, is loaded while he is here: its code is new at each load) */
static void coop_b1_hooks(void) {
    coop_b1_bl(0, _ZN7daKpa_c8behaviorEv, _ZN7daKpa_c11bowser_loopEv, (void (*)())&coop_b1_loop_a);
    coop_b1_bl(1, _ZN7daKpa_c10act_thrownEv, _ZN7daKpa_c14check_hit_mineEv, (void (*)())&coop_b1_hit_mine_a);
    coop_b1_bl(2, _ZN9daKirai_c11state_spentEv, _ZN9daKirai_c5rearmEv, (void (*)())&coop_b1_rearm_a);
#if B1_FS || B1_SKY
    coop_b1_bl(3, _ZN7daKpa_c24act_spit_fire_onto_floorEv, _ZN8dActor_c14spawn_fireballERK6FxVec3PK9Vector316iij,
               (void (*)())&coop_b1_spit_a);
#endif
#if B1_SKY
    coop_b1_bl(4, _ZN7daKpa_c19act_jump_onto_stageEv, _ZN7daKpa_c15spawn_shockwaveEv, (void (*)())&coop_b1_ring_a);
#endif
    if (_ZTV11daKpaFire_c[COOP_B1_FIRE_SLOT] != coop_b1_fire) /* (his fire's vtable: retail's again at each load;
                                                                   nothing kept of it: s_b1 is cleared for a new Bowser) */
        _ZTV11daKpaFire_c[COOP_B1_FIRE_SLOT] = coop_b1_fire;
}

/* ---- his class ---- */
static void coop_b1_put(const dActor_c *a, u8 *d) {
    const daKpa_c *k = (const daKpa_c *)a;
    int aid = coop_world_aid_of(k->m_target_player), hp = k->m_health, done = 0;
#if B1_KEY
    const dActor_c *o;
    int hid = !coop_b1_is_sky(k) && k->m_state == COOP_B1_DEFEATED && k->m_step == COOP_B1_DEAD_TALK + 1;
    if (hid && (o = dActor_c::find_with_actor_id(PROFILE_OBJ_KEY, 0)) != 0)
        a = o; /* (hidden: his key's place for a newcomer, coop_b1_prize_at; never taken elsewhere after his end) */
#endif
    coop_world_put_pos(a, d);
#if B1_KEY
    if (hid) { /* ...and his own height and heading (coop_b1_ended), in its heading and its side speeds */
        coop_b1_put16(d + 6, (u32)(k->m_pos.y >> 12));
        d[8] = (u8)k->m_angle.y;
        d[10] = (u8)((u16)k->m_angle.y >> 8);
    }
#endif
    if (aid < 0)
        aid = coop_world_me();
    if (hp < 0)
        hp = 0;
    if (hp > 3)
        hp = 3;
    if (k->m_state == COOP_B1_DEFEATED)
        done = ((k->m_step == COOP_B1_DEAD_TALK || k->m_step == COOP_B1_DEAD_FINAL) && k->m_step_counter >= 2) ||
               k->m_step == COOP_B1_DEAD_TALK + 1 || k->m_step == COOP_B1_DEAD_FINAL + 1;
    d[11] = s_b1.ep;
    d[12] = (u8)((k->m_state & 31) | (k->m_hold_state & 3) << 5 | done << 7);
    d[13] = (u8)((k->m_step & 15) | hp << 4 | (aid & 3) << 6);
    d[14] = (u8)(k->m_timer > 15 ? 15 : k->m_timer);
    d[15] = 0;
#if B1_SKY
    if (coop_b1_is_sky(k)) {
        u32 m = coop_b1_fallen();
        d[14] |= (u8)((m & 15) << 4);
        d[15] = (u8)((m >> 4) & 63);
    }
#endif
#if B1_KEY
    if (!coop_b1_is_sky(k))
        d[15] = (u8)(s_b1.keyBy ? s_b1.keyBy : s_b1.keySent ? coop_world_me() + 1 : 0); /* 1 + his key's taker (0: none) */
#endif
    d[15] |= (u8)(k->m_bounce_on_land << 7); /* his bounce on landing (on_tail_released's, off where a throw ends): off on
        one console where the other's bounced on, the hop of the mine he meets next falls once there and never ends
        (act_hit_mine counts three), sliding him on over the floor to its edge, BOT-S6's s58: 5,500 across the Sky */
    s_b1.putF = s_b1.f;
}
static void coop_b1_take(dActor_c *a, const u8 *d, s32 age) {
    (void)a;
    (void)age;
#if COOP_DEBUG
    {
        u32 g = age < 0 ? 0 : age > 255 ? 255 : (u32)age, hi = g_coop_b1_st[19] >> 16;
        s_b1.age = (u8)g;
        g_coop_b1_st[19] = g | (g > hi ? g : hi) << 16;
    }
#endif
    MI_CpuCopy8(d, s_b1.snap, COOP_B1_SNAP);
    s_b1.snapNew = 1; /* (his behavior takes it: coop_b1_follow) */
    s_b1.seen = 1;
}
static int coop_b1_want_now(const dActor_c *a) { /* (after his end: every COOP_B1_ENDED_EVERY frames, for a newcomer) */
    const daKpa_c *k = (const daKpa_c *)a;
    return !(k->m_state == COOP_B1_DEFEATED && (k->m_step == COOP_B1_DEAD_TALK + 1 || k->m_step == COOP_B1_DEAD_FINAL + 1)) ||
           s_b1.f - s_b1.putF >= COOP_B1_ENDED_EVERY;
}
/* (the scan's) every other block his decider's records' meanwhile (coop_b1_tell_out: none fits beside his snapshot) */
static int coop_b1_want(const dActor_c *a) { return coop_b1_want_now(a) && !(s_b1.tellCyc && (s_b1.f & 1)); }
/* aid's player holds his tail here */
static void coop_b1_hold(daKpa_c *k, daKpaTail_c *t, int aid) {
    daPly_c *p = coop_world_player(aid);
    if (p == 0 || t == 0 || p == g_players[0] || k->m_state == COOP_B1_DEFEATED)
        return;
    t->m_state = COOP_B1_TAIL_HOLD;
    t->m_held_player = p;
    t->m_hold_countdown = COOP_B1_HOLD_FRAMES;
    t->m_timer = 0;
    t->m_flags &= ~ACTOR_FLAG_THROWN;
    k->set_tangible(0);
    k->m_hold_state = COOP_B1_HOLD_HELD;
    k->m_grabbed_player = p;
    k->m_hold_step = 0;
    p->m_held_obj = t; /* (its truth's hands: the tail's own checks) */
    s_b1.holder = (u8)aid;
    s_b1.pend = COOP_AID_NONE;
    s_b1.pupYaw = p->m_angle.y;
}
/* a puppet's hold of his tail ends here with no release from its owner (it left): he drops */
static void coop_b1_drop(daKpa_c *k, daKpaTail_c *t) {
    if (t != 0 && t->m_state == COOP_B1_TAIL_HOLD && t->m_held_player != g_players[0]) {
        if (t->m_held_player != 0 && t->m_held_player->m_held_obj == t)
            t->m_held_player->m_held_obj = 0;
        t->m_state = COOP_B1_TAIL_COOL;
        t->m_timer = 0;
        t->m_held_player = 0;
        if (k->m_hold_state == COOP_B1_HOLD_HELD) {
            k->on_tail_released();
            k->m_hold_state = COOP_B1_HOLD_AFTER;
        }
    }
    s_b1.holder = COOP_AID_NONE;
}
static void coop_b1_event(dActor_c *a, const CoopWorldEv *e) {
    daKpa_c *k = (daKpa_c *)a;
    daKpaTail_c *t = coop_b1_tail(k);
    int from = e->from & 3;
    if (e->type != COOP_WEV_CLASS)
        return;
    B1_ST(1);
    switch (e->arg[0]) {
    case COOP_B1_EV_GRAB:
        B1_ST(8);
        if ((s_b1.weHold && !s_b1.relSent) || (s_b1.holder != COOP_AID_NONE && s_b1.holder != from && !s_b1.weHold))
            s_b1.pend = (u8)from; /* (one holds him: the owner's ruling says, coop_b1_frame) */
        else {
            s_b1.weHold = 0; /* (let go here, not given back yet: another's already, #76) */
            s_b1.giveAt = 0;
            coop_b1_hold(k, t, from);
        }
        break;
    case COOP_B1_EV_REL_NOW:
    case COOP_B1_EV_REL_AFTER: {
        daPly_c *p = coop_world_player(from);
        s32 sw, yaw;
        if (s_b1.holder != from || k->m_hold_state != COOP_B1_HOLD_HELD)
            break;
        B1_ST(10);
        sw = (s16)coop_b1_get16(e->arg + 1);
        yaw = (s16)coop_b1_get16(e->arg + 3);
        if (t != 0) { /* (the tail's act_holding, its holder's) */
            t->m_state = COOP_B1_TAIL_COOL;
            t->m_timer = 0;
            t->m_held_player = 0;
        }
        if (p != 0 && t != 0 && p->m_held_obj == t)
            p->m_held_obj = 0;
        if (p != 0 && k->m_grabbed_player == p) { /* his launch's place, its holder's: his last hold (held_update) with
            its yaw and swing on our puppet, not our puppet's own, frames late at his swing's 22 degrees a frame (ours
            set off from elsewhere on his circle) */
            s16 y = p->m_angle.y, v = p->m_angle_y_speed;
            p->m_angle.y = (s16)yaw;
            p->m_angle_y_speed = (s16)sw;
            k->held_update();
            p->m_angle.y = y;
            p->m_angle_y_speed = v;
        }
        k->on_tail_released();
        k->m_swing_speed = sw;
        k->m_angle.y = (s16)yaw;
        k->m_angle.x = (s16)-(sw < 0 ? -sw : sw);
        k->m_hold_state = e->arg[0] == COOP_B1_EV_REL_NOW ? COOP_B1_HOLD_NOW : COOP_B1_HOLD_AFTER;
        s_b1.holder = COOP_AID_NONE;
        break;
    }
    case COOP_B1_EV_MINE: {
        daKirai_c *m = coop_b1_mine(coop_b1_get16(e->arg + 1));
        B1_ST(6);
        if (m != 0 && m->m_state_index == COOP_B1_MINE_ARMED)
            m->explode();
        if (coop_world_decides(k))
            break;
        k->m_health = (s8)e->arg[3];
        if (k->m_hold_state != COOP_B1_HOLD_NONE) { /* (his launch, if still to come here: past) */
            k->m_hold_state = COOP_B1_HOLD_NONE;
            k->m_hold_step = 0;
            k->m_angle.x = 0;
            k->set_tangible(1);
        }
        if (k->m_state != e->arg[4])
            coop_b1_force(k, e->arg[4], e->arg[5]);
        else
            s_b1.ep = e->arg[5];
        break;
    }
    case COOP_B1_EV_INTRO:
        s_b1.introMask |= (u8)(1u << from);
        break;
    case COOP_B1_EV_ASK:
        if (coop_world_decides(k) && k->m_state == COOP_B1_DEFEATED && k->m_step == COOP_B1_DEAD_WAIT && !s_b1.talkGiven) {
            s_b1.talkGiven = 1; /* his talk is the one who came first's */
            coop_world_give(coop_world_wid(k), (u8)from);
        }
        break;
#if B1_KEY
    case COOP_B1_EV_KEY:
        if (!s_b1.keyBy)
            s_b1.keyBy = (u8)(from + 1);
        break;
#endif
#if B1_SKY
    case COOP_B1_EV_PIECE:
        if (e->arg[1] == COOP_B1_PIECE_ASK) {
            if (coop_world_decides(k)) {
                coop_b1_tell(k);
                coop_b1_star_tell(k);
            }
        } else if (e->arg[1] & COOP_B1_PIECE_TOLD)
            coop_b1_told(e->arg);
        else
            coop_b1_piece_in(e->arg[1]);
        break;
#endif
    case COOP_B1_EV_JOIN:
        if (e->arg[1] & COOP_B1_JOIN_TOLD) {
            if ((e->arg[1] >> 1) == coop_world_me())
                coop_b1_join_in(k, e->arg + 1); /* (ours) */
        } else if (coop_world_decides(k)) {
            coop_b1_join_tell(k, from);
            coop_b1_tell_start(k, from);
        }
        break;
    case COOP_B1_EV_REARM: {
        daKirai_c *m = coop_b1_mine(coop_b1_get16(e->arg + 1));
        if (m != 0 && m->m_state_index == COOP_B1_MINE_SPENT)
            m->rearm();
        break;
    }
    case COOP_B1_EV_MINES:
        if (e->arg[1] == COOP_B1_MINES_ASK) {
            if (coop_world_decides(k))
                coop_b1_mines_tell(k, from);
        } else if (e->arg[1] == coop_world_me())
            coop_b1_mines_in(e->arg[2]);
        break;
#if B1_FS || B1_SKY
    case COOP_B1_EV_SPIT:
        coop_b1_spit_in(k, (s16)coop_b1_get16(e->arg + 1), e->arg[3]);
        break;
    case COOP_B1_EV_BALL:
        coop_b1_ball_in(e->arg + 1);
        break;
#endif
#if B1_SKY
    case COOP_B1_EV_RING:
        coop_b1_ring_in(k, e->arg + 1);
        break;
    case COOP_B1_EV_END:
        if (e->arg[2]) {
            s_b1.flyers |= 1 << (e->from & 3);
            break;
        }
        s_b1.grand |= COOP_B1_END_TOLD; /* (ours at its first frame free: coop_b1_end) */
        coop_b1_heroes_are(e->from & 3, e->arg[1]);
        break;
    case COOP_B1_EV_STAR:
        coop_b1_star_in(e->arg + 1);
        break;
#endif
    }
}
/* our player's meeting with his body: not sent (it only hurts the one who meets him, there) */
static int coop_b1_meet(dCc_c *cc, dActor_c *t, CoopWid w, u32 flags, int kind) {
    (void)cc;
    (void)w;
    (void)flags;
    return kind != 2 && t != 0 && t->actor_id_value == PROFILE_KOOPA;
}

/* ---- each frame (coop_world_pkg_frame: before the records, before the stage) ---- */
/* our player let go of his tail by losing the race for it (another's grab holds) */
static void coop_b1_lost(daKpa_c *k, daKpaTail_c *t, int to) {
    daPly_c *p = g_players[0];
    s_b1.weHold = 0;
    s_b1.lostN = 0;
    s_b1.giveAt = 0;
    s_b1.holder = COOP_AID_NONE;
    if (p != 0 && p->m_held_obj == t) {
        u8 slot = g_active_player_slot;
        p->m_held_obj = 0;
        g_active_player_slot = p->m_player_no;
        p->change_state(st_walk);
        g_active_player_slot = slot;
    }
    k->m_grabbed_player = 0;
    k->m_hold_state = COOP_B1_HOLD_NONE;
    if (to != COOP_AID_NONE)
        coop_b1_hold(k, t, to);
}
static void coop_b1_tail_frame(daKpa_c *k, daKpaTail_c *t, int me) {
    CoopWid w = coop_world_wid(k);
    u8 o = coop_world_owner(w);
    if (t->m_state == COOP_B1_TAIL_HOLD && t->m_held_player == g_players[0] && (!s_b1.weHold || s_b1.relSent)) {
        u8 p = (u8)me; /* our player took his tail (its act_free, our last frame): ours until he lands. Again at once
            too, our last throw of him not given back yet (relSent): untold, the others saw him lie there, #76 */
        k->m_hold_step = 0; /* (let go of and taken again before his throw's end: his hold's start, as the others') */
        s_b1.weHold = 1;
        s_b1.relSent = 0;
        s_b1.giveAt = 0;
        s_b1.lostN = 0;
        s_b1.holder = (u8)me;
        coop_world_claim(w);
        coop_b1_send(k, COOP_B1_EV_GRAB, &p, 1);
        B1_ST(7);
        return;
    }
    if (s_b1.weHold) {
        if (o != COOP_AID_NONE && o != me && !s_b1.relSent) {
            if (++s_b1.lostN > COOP_B1_LOST)
                coop_b1_lost(k, t, s_b1.pend == o ? o : COOP_AID_NONE);
        } else if (s_b1.relSent && !s_b1.dec) { /* our throw of him before the race lost was seen: never his decider
            here, so never given back (giveAt), ours held for good, the others' grabs pending only and ours not sent till
            his fight's end (WP-C's review) */
            if (++s_b1.lostN > COOP_B1_LOST) {
                s_b1.weHold = 0;
                s_b1.lostN = 0;
                s_b1.giveAt = 0;
                s_b1.holder = COOP_AID_NONE;
            }
        } else {
            s_b1.lostN = 0;
        }
        if (s_b1.giveAt != 0 && s_b1.f >= s_b1.giveAt) {
            if (!coop_world_am_authority())
                coop_world_give(w, coop_world_authority());
            s_b1.weHold = 0;
            s_b1.giveAt = 0;
            s_b1.holder = COOP_AID_NONE;
        }
        return;
    }
    if (s_b1.pend != COOP_AID_NONE && s_b1.pend == o && s_b1.holder != o && k->m_hold_state == COOP_B1_HOLD_HELD) {
        if (++s_b1.lostN > COOP_B1_LOST) { /* (two grabs at once: the owner's holds) */
            s_b1.lostN = 0;
            coop_b1_hold(k, t, o);
        }
    }
    if (s_b1.holder != COOP_AID_NONE && !((coop_world_members() >> s_b1.holder) & 1)) {
        coop_b1_drop(k, t); /* (its holder left) */
        return;
    }
    if (s_b1.holder != COOP_AID_NONE && t->m_state == COOP_B1_TAIL_HOLD) {
        daPly_c *p = coop_world_player(s_b1.holder);
        if (p != 0 && t->m_held_player == p) { /* a puppet holds it: its owner's release only */
            s16 y = p->m_angle.y;
            int v = k->m_swing_speed;
            t->m_hold_countdown = COOP_B1_HOLD_FRAMES;
            p->m_held_obj = t;
            v += ((s16)(y - s_b1.pupYaw) - v) >> 2; /* (his swing's tilt: held_update. Evened out: a frame with no record
                of his turned him 0, the next one twice as far, his tilt up and down with it, #76) */
            p->m_angle_y_speed = (s16)(v > COOP_B1_SWING ? COOP_B1_SWING : v < -COOP_B1_SWING ? -COOP_B1_SWING : v);
            s_b1.pupYaw = y;
        }
    }
}
#if B1_KEY
static void coop_b1_key_frame(daKpa_c *k) {
    daObjKey_c *key;
    daPly_c *p;
#if B1_LV == 0
    if (k->m_variant_id == COOP_B1_SKY)
        return;
#endif
    if (k->m_state != COOP_B1_DEFEATED)
        return;
    key = (daObjKey_c *)dActor_c::find_with_actor_id(PROFILE_OBJ_KEY, 0);
    if (key == 0)
        return;
    if (!s_b1.keySent && !s_b1.keyBy && key->m_anim_id == COOP_B1_KEY_CARRY && key->m_player == g_players[0]) {
        u8 kind = 0; /* our player took it */
        s_b1.keySent = 1;
        coop_b1_send(k, COOP_B1_EV_KEY, &kind, 1);
        return;
    }
    if (!s_b1.keyBy || key->m_anim_id != 0 || (p = coop_world_player(s_b1.keyBy - 1)) == g_players[0])
        return;
    if (p == 0) {
        coop_sync_kill(key); /* (taken by one gone since: ours came out after, nobody's; in a player's hands
                                or mouth here, once let go) */
        return;
    }
    key->set_collect_anim(COOP_B1_KEY_CARRY); /* another's: it goes with its puppet (start_collect's carry) */
    key->m_player = p;
    key->m_pos = p->m_pos;
    key->m_angle.y = p->m_angle.y;
    key->m_flags &= ~COOP_B1_KEY_HIDDEN;
}
#endif
/* the mines' icon on the minimap (issue #64). Co-op's VS icon sheet (power_meter.cpp's dMeter_c::init_resources)
   has no mine: its tiles 0x114.. are blank, and the castle key co-op draws into that sheet (coop_native/icons.inc,
   coop_key_icon: the bright one at 0x116) showed in their place, a key at each mine. Its tiles blank here (the VS
   sheet: a probe word of its middle tile, never the key's), the story sheet's mine goes in, in VS palette row 15
   (its gold ramp, its blue), and its sprite is drawn in that row; with the story sheet (no co-op) in its own row
   14, retail. (No castle key in these levels: its rabbit is the castle grounds'. The next level's meter loads
   the sheet anew.) */
static u32 s_b1_mine_uid; /* the Bowser its tiles went in for */
static u16 s_b1_mine_sig; /* the probe word they put there (0: not yet) */
static u8 s_b1_mine_n;    /* their loads for him */
static u32 coop_b1_mine_colour(u32 c) { /* the story row 14's colour c in VS row 15 */
    return (c < 8 ? COOP_B1_MINE_MAP_LO >> (c * 4) : COOP_B1_MINE_MAP_HI >> ((c - 8) * 4)) & 15;
}
static void coop_b1_mine_icon(const daKpa_c *k) {
    volatile u16 *obj = (volatile u16 *)HW_DB_OBJ_VRAM;
    void *h;
    u16 *s = 0;
    int i, w, n;
    if (k->unique_id != s_b1_mine_uid) {
        s_b1_mine_uid = k->unique_id;
        s_b1_mine_n = 0;
    }
    if (obj[COOP_B1_MINE_PROBE] == 0 && s_b1_mine_n < COOP_B1_MINE_LOADS) {
        s_b1_mine_n++;
        h = load_file(COOP_B1_MINE_SHEET);
        if (h != 0)
            s = (u16 *)Memory::allocate(COOP_B1_MINE_SHEET_SZ);
        if (s != 0) {
            decompress_lz16(h, s);
            for (i = 0; i < 16; i++) { /* its 4x4 tiles */
                int t = COOP_B1_MINE_TILE + (i >> 2) * 32 + (i & 3);
                for (w = 0; w < 16; w++) {
                    u32 v = s[(t - COOP_B1_MINE_SHEET_T0) * 16 + w], o = 0;
                    for (n = 0; n < 16; n += 4)
                        o |= coop_b1_mine_colour((v >> n) & 15) << n;
                    obj[t * 16 + w] = (u16)o;
                }
            }
            Memory::deallocate(s);
            s_b1_mine_sig = obj[COOP_B1_MINE_PROBE];
        }
        if (h != 0)
            deallocate(h);
    }
    g_oam::g_mm_spike_bomb.attr2 =
        (u16)(s_b1_mine_sig != 0 && obj[COOP_B1_MINE_PROBE] == s_b1_mine_sig ? COOP_B1_MINE_ATTR2_VS : COOP_B1_MINE_ATTR2);
}
#if B1_SKY
/* The Grand Star (#63, the user's decision of 28/12): its take by one is the ending of every player in his arena,
   each on its own console, alone in it (mode 2: no level) to its THE END; one elsewhere plays on. Our player's take
   (collect_last_key: st_ending_fly, the star gone, KEY_EVENT) is told at once (COOP_B1_EV_END, on his wid: the
   members who have him); on hearing it each console's player takes its own copy the taker's way, once that copy
   is at its hover (its flight's camera and the world held still are its player's at his decider's: let go there,
   coop_b1_star_cine) and the player free: ours hidden in a Yoshi's mouth comes out (its eater's ending would take it
   to the castle, coop_follow_eater), as coop_native's coop_mouth_out lets one out; ours dying, fallen off, in a
   talk, a door or its entrance (coop_eat_refused) waits, our copy of the star gone meanwhile (a death leaves his
   level: no ending, as for one elsewhere). Each save then its own, the star once. */
/* the ending's heroes (the castle's scene, w_fin.inc: rt->fin): by's take, mask's aids; two takes at once: the first
   aid's, the same on every console */
static void coop_b1_heroes_are(int by, int mask) {
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
    int was = rt->fin;
    if ((was & 0x80) && (was >> 4 & 3) < by)
        by = was >> 4 & 3;
    rt->fin = (u8)(0x80 | by << 4 | ((was | mask) & 15) | 1 << coop_world_me());
}
/* The flight begins together. Each player falls to the arena's middle first (st_ending_fly): the star's taker from
   where it took it, in the air, the others from the floor, 1 to 2 s before it; kept to the castle, then on (the
   flight's sparkles, the white fade, the lines on one side alone: BOT-S6's x6 on l65). His landing's animation
   over, each tells it and waits, standing, for the ending's others (one gone, or who cannot end, not for long). */
static void coop_b1_fly_ready(daKpa_c *k, daPly_c *p) {
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    dExtFrameCtrl_c *m = p->m_models.m_body_models[p->get_body_model_id(p->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    int others = rt->fin & rt->connectedMask & 15 & ~(1 << coop_world_me());
    if (p->m_state_phase != 0 || p->m_state_work == 0)
        return; /* (in the air still; gone) */
    if (s_b1.flyF == 0) {
        u8 ready[2];
        if (m->curr_frame < (s32)((m->get_frame_count() - 2) << 12))
            return;
        ready[0] = 0;
        ready[1] = 1;
        coop_b1_send(k, COOP_B1_EV_END, ready, 2);
        p->set_anim(PLAYER_ANIM_WAIT, 0, FX32_ONE, 0);
    }
    if (++s_b1.flyF > COOP_B1_FLY_LAG && ((s_b1.flyers & others) == others || s_b1.flyF > COOP_B1_FLY_WAIT)) {
        p->set_anim(PLAYER_ANIM_LAEND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0); /* (over: he goes on) */
        m->curr_frame = (s32)(m->get_frame_count() << 12) - 1;
    }
}
/* ...and they fly side by side: the flight is at the same place for each (the arena's middle, then one path), all four drawn
   in one another, on every console. Player 1 is drawn there, the others beside and behind him in their order: the same
   picture everywhere, all from our own player's place on the path once it is off the ground (each console's copies fly it
   a few frames late: one was a body higher, each saw himself ahead of the others; a held copy has its owner's state, not
   its phase), body from body: a copy's moves in its animation, ours with its place, that motion taken out of it
   (m_root_motion_mode: a copy jumped twice as high). Their places are not touched, only what is drawn: just before it
   (fBase_c::before_render), by a vtable of this package's (the players of the arena go with it), a copy of theirs but for
   that one */
#define COOP_B1_VT        40 /* daPly_c's vtable, its slots copied (its own are its first) */
#define COOP_B1_VT_BEFORE 10 /* fBase_c::before_render */
typedef int (*CoopB1Before)(daPly_c *);
static struct {
    CoopB1Before before;
    void *vt[COOP_B1_VT];
} s_b1Fly;
static s8 s_b1_beside[COOP_MAX_PLAYERS][2] = {{0, 0}, {65, -55}, {-65, -55}, {0, -110}}; /* (aside, ahead of the first, in twos) */
#define COOP_B1_BODY(p) ((p)->m_models.m_body_models[(p)->get_body_model_id((p)->create_param & PLAYER_PARAM_CHAR_MASK, 0)])
static int coop_b1_fly_drawn(daPly_c *p) {
    const CoopRuntime *rt = (const CoopRuntime *)g_mb_segment_buffer;
    daPly_c *of = g_players[0]; /* (whose place it is drawn from) */
    int r = s_b1Fly.before(p), a, k = 0;
    FxVec3 at, off, his, its;
    Vector316 turn;
    s32 up;
    for (a = 0; a < COOP_MAX_PLAYERS && coop_world_player(a) != p; a++)
        k += rt->fin >> a & 1;
    if (r == 0 || a >= COOP_MAX_PLAYERS || !(rt->fin & 0x80) || (u32)p->m_state != (u32)&st_ending_fly)
        return r;
    if ((u32)of->m_state != (u32)&st_ending_fly || of->m_state_phase == 0)
        of = p;
    at = p->m_pos;
    turn = p->m_angle;
    up = p->m_model_offset_y;
    off.x = s_b1_beside[k][0] * FX32_CONST(2);
    off.y = 0;
    off.z = s_b1_beside[k][1] * FX32_CONST(2);
    vec3_rotate_y_and_translate(&p->m_pos, &of->m_pos, of->m_angle.y, &off);
    p->m_angle = of->m_angle;
    p->m_model_offset_y = of->m_model_offset_y;
    p->update_player_matrices();
    MTX_MultVec43(&COOP_B1_BODY(of)->data.transforms[1].t, &COOP_B1_BODY(p)->mat4x3, &his); /* (1: the bone its files move) */
    MTX_MultVec43(&COOP_B1_BODY(p)->data.transforms[1].t, &COOP_B1_BODY(p)->mat4x3, &its);
    p->m_pos.x += (his.x - its.x) << 3;
    p->m_pos.y += (his.y - its.y) << 3;
    p->m_pos.z += (his.z - its.z) << 3;
    p->update_player_matrices();
    p->m_pos = at;
    p->m_angle = turn;
    p->m_model_offset_y = up;
    return r;
}
static void coop_b1_fly_beside(void) {
    int i, k;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        void **v;
        if (g_players[i] == 0 || (v = *(void ***)(void *)g_players[i]) == s_b1Fly.vt)
            continue;
        if (s_b1Fly.before == 0) {
            for (k = 0; k < COOP_B1_VT; k++)
                s_b1Fly.vt[k] = v[k];
            s_b1Fly.before = (CoopB1Before)v[COOP_B1_VT_BEFORE];
            s_b1Fly.vt[COOP_B1_VT_BEFORE] = (void *)&coop_b1_fly_drawn;
        }
        *(void ***)(void *)g_players[i] = s_b1Fly.vt;
    }
}
static void coop_b1_end(daKpa_c *k) {
    daPly_c *p = g_players[0], *e;
    daObjKey_c *s;
    if (p == 0)
        return;
    if (s_b1.grand == 0 && g_mb_segment_buffer != 0)
        ((CoopRuntime *)g_mb_segment_buffer)->fin = 0; /* (an ending before) */
    if ((u32)p->m_state == (u32)&st_ending_fly) {
        if (!(s_b1.grand & COOP_B1_END_SENT)) {
            s_b1.grand |= COOP_B1_END_SENT;
            if (coop_world_on()) {
                u8 a, mask = 0;
                for (a = 0; a < COOP_MAX_PLAYERS; a++)
                    if (coop_world_player(a) != 0)
                        mask |= 1 << a;
                coop_b1_heroes_are(coop_world_me(), mask);
                coop_b1_send(k, COOP_B1_EV_END, &mask, 1);
            }
        }
        if (coop_world_on()) {
            /* the flight's script has an order for Mario (retail's taker always is): where our player is not, it would
               make one of its own, standing in the arena's middle all the flight. An id no actor has: none made
               (spawn_script_player), until the next level's reset */
            if (g_kuppa_script_player_i_ds[PLAYER_CHAR_MARIO] == 0)
                g_kuppa_script_player_i_ds[PLAYER_CHAR_MARIO] = 0xffffffff;
            coop_b1_fly_ready(k, p);
            coop_b1_fly_beside();
        }
        return;
    }
    if (!(s_b1.grand & COOP_B1_END_TOLD))
        return;
    s = (daObjKey_c *)dActor_c::find_with_actor_id(PROFILE_LAST_STAR, 0);
    if (s != 0 ? s->m_step != COOP_B1_STAR_WAIT : !(s_b1.grand & COOP_B1_END_GONE))
        return; /* (not born here yet, or in its flight) */
    e = p->m_eating_player;
    if ((u32)p->m_state == (u32)&st_in_yoshi_mouth) {
        if (p->m_state_step != PLAYER_MOUTH_STEP_HIDDEN || e == 0 || (u32)e->m_state == (u32)&st_yoshi_power)
            return; /* (on its tongue, spat out, an egg, its eater's mouth at work: once out, or hidden) */
        if (e->m_obj_in_mouth == (dActor_c *)p)
            e->clear_mouth_object(); /* (coop_mouth_empty's) */
        e->m_state_flags &= ~2;
        e->m_mouth_hold_timer = 0;
        p->m_flags &= ~COOP_B1_MOUTH_FLAGS;
        p->m_eating_player = 0; /* (st_in_yoshi_mouth's cleanup at the change: its collision, its opacity) */
    } else if (coop_eat_refused(p) || p->m_pos.y < k->m_home_pos.y - COOP_B1_END_LOW) {
        if (s != 0) {
            coop_sync_kill(s);
            s_b1.grand |= COOP_B1_END_GONE;
        }
        return;
    }
    s_b1.grand = COOP_B1_END_SENT;
    if (s != 0)
        s->collect_last_key(*p);
    else {
        p->start_ending_fly();
        Event::set_bit(EVENT_COLLECTING_STAR); /* (collect_last_key's KEY_EVENT) */
    }
}
/* The ending's flight, Mario's for every character (every character reaches the Sky since 28/12): the player
   animation table's lines for ED_FLY_START and ED_FLY (anim * 4 + character, at the table's end in ov002) give
   Luigi, Wario and Yoshi two of Yoshi's ending poses (his look at the camera, his turn), so their take-off waited
   for a frame 90 they never reach (jumbo_star_cutscene_taking_off): they stood at the arena's middle with their
   wings while Mario flew. Mario's files for them (their bones are his: most of the table's lines share one file),
   once no player holds one of the two lines; the castle grounds' package puts retail's back (coop_b1_unfly: the
   ending's Yoshi plays his poses from them). */
static void coop_b1_fly(void) {
    SharedFileRef **s = COOP_B1_FLY_LINE(PLAYER_ANIM_ED_FLY_START), **f = COOP_B1_FLY_LINE(PLAYER_ANIM_ED_FLY);
    int i;
    if (s[1] == s[0])
        return; /* (done: ov002 stays loaded from one level to the next) */
    for (i = 0; i < COOP_MAX_PLAYERS; i++)
        if (COOP_B1_FLY_HELD(g_players[i]))
            return;
    for (i = 1; i < COOP_B1_FLY_CHARS; i++) {
        s[i] = s[0];
        f[i] = f[0];
    }
}
#endif
static void coop_b1_frame(void) {
    daKpa_c *k = coop_b1_bowser();
    daKpaTail_c *t;
#if B1_SKY
    coop_b1_fly(); /* (alone too, Bowser there or not) */
#endif
    if (k == 0)
        return;
    coop_b1_mine_icon(k); /* (issue #64) */
    coop_b1_hooks();
    s_b1.f++;
#if B1_SKY
    if (coop_b1_is_sky(k))
        coop_b1_end(k); /* (in a session or out of one: its others gone into their endings) */
#endif
    if (!coop_world_on()) {
        if (s_b1.on) { /* (alone again: his retail code) */
            coop_b1_drop(k, coop_b1_tail(k));
            if (k->m_state == COOP_B1_INTRO && k->m_talk_step >= COOP_B1_TALK_OVER) {
                k->m_state = s_b1.introHeld ? s_b1.introNext : coop_b1_fight_start(k); /* (his intro held here over the others':
                                                                                         his fight now, nothing else starts it) */
                k->m_step = 0;
                k->m_timer = 0;
            }
            coop_b1_reset(s_b1.uid);
            B1_CINE_SET(k, 0); /* (his updates ours again) */
        }
        coop_b1_cam_wait(k);
        return;
    }
    s_b1.on = 1;
    s_b1.onF++;
    coop_b1_cine(k);
#if B1_SKY
    if (coop_b1_is_sky(k)) {
        coop_b1_fallen(); /* (the pieces seen up: his snapshot's mask, whoever decides him later) */
        if (s_b1.pieceWait != 0 && s_b1.f - s_b1.pieceF > COOP_B1_PIECE_WAIT)
            coop_b1_settle(COOP_B1_PIECES, -1); /* (no answer: gone all the same) */
    }
#endif
    t = coop_b1_tail(k);
    if (t != 0)
        coop_b1_tail_frame(k, t, coop_world_me());
#if B1_KEY
    coop_b1_key_frame(k);
#endif
#if B1_FS || B1_SKY
    coop_b1_balls(k);
#endif
    if (s_b1.ep != s_b1.snapEp && coop_world_decides(k) && coop_b1_want_now(k)) {
        u8 d[COOP_B1_SNAP]; /* his change out at once, first (the scan's turn may be frames away) */
        coop_b1_put(k, d);
        if (coop_world_snap_now(coop_world_wid(k), d, COOP_B1_SNAP))
            s_b1.snapEp = s_b1.ep;
    }
    if (!s_b1.introSent && k->m_state != COOP_B1_DEFEATED && (k->m_talk_step >= COOP_B1_TALK_OVER || coop_b1_no_talk(k))) {
        s_b1.introSent = 1; /* our intro talk is over, or none here (his decider's: coop_b1_cine) */
        coop_b1_send(k, COOP_B1_EV_INTRO, 0, 0);
    }
}
/* his class (the core asks for it each time: coop_world_lv_class) */
static CoopWorldClass s_b1_cls = {PROFILE_KOOPA, COOP_B1_SNAP, COOP_WCF_ALWAYS, coop_b1_put, coop_b1_take, coop_b1_event, coop_b1_want};
static const CoopWorldClass *coop_b1_cls(u16 profile) {
    return profile == PROFILE_KOOPA ? &s_b1_cls : 0;
}
