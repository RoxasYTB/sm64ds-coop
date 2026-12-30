/* coop_native.cpp's part: a boss arena's fight waits for the players on their way (issue #12). Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- A boss arena's fight waits for the players on their way (issue #12) ----
   In the six boss arenas (Bowser's three, Goomboss, King Boo, Chief Chilly)
   the boss starts its fight with his intro talk (daPly_c::start_talk(b_ 1):
   the box, then the layer 3 music). From then on that console could meet no
   one (coop_can_meet: a box, a boss), so two players who went in half a second
   apart each fought their own boss. Now the intro waits (start_talk refused,
   the boss asks again each frame) while another player is on its way: in
   this arena with its boss not let go, on its way into it (its control part
   names the arena it goes to), or still in the level we came from (it may
   follow, COOP_BOSS_FOLLOW). At most COOP_BOSS_WAIT frames after we came.
   The meeting then forms before any boss moved, and the fight runs once, in
   the session, on every console. Alone that is our own choice; in a session
   it must be the same frame everywhere: each member's record asks it (bit
   0x4000 of the keys, never with the repair's 0x8000) while it wants it, or
   while its session is young or its world transfer runs, and the boss waits
   while any member's record of the frame asks (frames and records only).
   Once let go (s_boss_go) it never waits again in this visit: a player who
   comes after the fight began plays its own fight, as before (no meeting
   in the middle of a fight: the boss's state, the camera's and the music's
   would have to be copied). Logs 270 (held: F, members' ask, why). */
#define COOP_BOSS_WAIT 300   /* frames after our arrival (10 s) */
#define COOP_BOSS_FOLLOW 240 /* ...for one still in the level we came from (8 s: the next one through the pipe) */
#define COOP_BOSS_SETTLE (COOP_WX_MF + 4) /* a session's first frames: asked anyway */
static int coop_arena_of(int lv) {
    switch (lv) {
    case 36: return 1; /* Bowser in the Dark World's fight */
    case 38: return 2; /* ...the Fire Sea's */
    case 40: return 3; /* ...the Sky's */
    case 45: return 4; /* Goomboss */
    case 47: return 5; /* King Boo */
    case 49: return 6; /* Chief Chilly */
    }
    return 0;
}
static u32 coop_boss_control(void) { /* bits 28-30: the arena our level change goes to; 31: our arena's fight begun */
    int lv = coop_my_level();
    u32 c = g_next_sublevel >= 0 ? (u32)coop_arena_of(g_next_sublevel) : 0;
    if (lv != COOP_NO_LEVEL && coop_arena_of(lv) && s_boss_begun)
        c |= 8;
    return c;
}
static int coop_boss_want(void) {
    const CoopRuntime *rt = COOP_RT;
    int lv = coop_my_level(), ar = coop_arena_of(lv), a, me = coop_get_local_aid() & (COOP_MAX_PLAYERS - 1);
    if (s_boss_go || lv == COOP_NO_LEVEL || ar == 0 || s_level_age > COOP_BOSS_WAIT || rt == 0 || !coop_native())
        return 0;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopBlobPeer *pb = &s_blob_p[a];
        if (a == me || !(rt->connectedMask & (1u << a)) || !pb->pCtl || (coop_native_running() && coop_sync_has_aid(a)))
            continue;
        if (pb->pLevel == (u8)lv && !pb->pBossGo)
            return 1; /* here, its fight not begun: we meet first */
        if (pb->pLevel == COOP_NO_LEVEL && pb->pNextA == ar)
            return 2; /* on its way in */
        if (pb->pLevel == s_boss_prev && s_boss_prev != COOP_NO_LEVEL && s_level_age < COOP_BOSS_FOLLOW)
            return 3; /* where we came from: it may follow */
    }
    return 0;
}
#if !COOP_NOLS || COOP_LOG /* (dead, l48) with no lockstep coop_can_meet asks it no more: its journal's why alone */
/* A fight begun in this arena, ours or another's there (no session with
   it: coop_can_meet): no meeting then. A newcomer to a session in the middle
   of a fight (the 4-player start over) had its own boss's intro open its box
   before the start over's frame, never began, the session broke (log 22
   why 2) with the others in their intro: the boss's state is not copied. */
static int coop_boss_fight(void) {
    const CoopRuntime *rt = COOP_RT;
    int lv = coop_my_level(), a, me = coop_get_local_aid() & (COOP_MAX_PLAYERS - 1);
    if (lv == COOP_NO_LEVEL || !coop_arena_of(lv))
        return 0;
    if (s_boss_begun)
        return 1;
    for (a = 0; rt != 0 && a < COOP_MAX_PLAYERS; a++)
        if (a != me && (rt->connectedMask & (1u << a)) && s_blob_p[a].pCtl && s_blob_p[a].pLevel == (u8)lv && s_blob_p[a].pBossGo)
            return 1;
    return 0;
}
#endif
/* every frame, before the session's step (coop_sync_step) */
static void coop_boss_step(void) {
    int lv = coop_my_level();
    if (s_boss_go && lv != COOP_NO_LEVEL && coop_arena_of(lv) && (g_msg_box_open || coop_boss_on()))
        s_boss_begun = 1; /* (King Boo's begins once a player comes near: let go long before) */
    s_boss_w = (u8)coop_boss_want();
    if (lv != COOP_NO_LEVEL)
        s_boss_last = (u8)lv;
    if (coop_native_running())
        return; /* (the session's frame decides: coop_boss_session) */
    g_coop_boss_hold = (u8)(s_boss_w != 0);
    if (!s_boss_w && lv != COOP_NO_LEVEL && coop_arena_of(lv) && !coop_entering() && !s_boss_go) {
        s_boss_go = 1;
        coop_log(270, -1, 0, s_level_age);
    }
}
/* the session's frame F: held while any member's record asks (the same on all) */
static int coop_boss_ask(s32 F) { /* our record's ask, filed for frame F + delay */
    return coop_arena_of(g_current_sublevel) && !s_boss_go && (s_boss_w || F < COOP_BOSS_SETTLE || coop_transfer_flag_now());
}
static void coop_boss_session(s32 F, int ask) {
    int h;
    if (!coop_arena_of(g_current_sublevel)) {
        g_coop_boss_hold = 0;
        return;
    }
    h = F < COOP_LS_MEET ? !s_boss_go : ask; /* (before the meeting each its own world, the transfer after) */
    if (h != g_coop_boss_hold || (h && (F & 31) == 0))
        coop_log(270, F, h * 10 + ask, s_boss_w * 10 + s_boss_go);
    g_coop_boss_hold = (u8)h;
    if (!h && F >= COOP_LS_MEET)
        s_boss_go = 1;
}

/* Objects gone over there go here: at once what it had made gone before we
   came (or it came), ~1-1.5 s late what goes later (a session runs the same
   kills on both consoles: only a real difference is left by then). */
static void coop_share_reset(void) {
    int a;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        CoopBlobPeer *pb = &s_blob_p[a];
        pb->shFirst = 1;
        pb->shT = 0;
        MI_CpuClear8(pb->shPend, sizeof(pb->shPend));
        MI_CpuClear8(pb->shOld, sizeof(pb->shOld));
    }
}
static void coop_gone_apply(int w, u32 bits) {
    u32 *row = coop_gone_row();
    int i;
    bits &= ~row[w];
    for (i = 0; bits != 0; i++, bits >>= 1) {
        dActor_c *a;
        int id = w * 32 + i;
        if (!(bits & 1))
            continue;
        row[w] |= 1u << i; /* not spawned again here */
#if COOP_NOLS
        coop_nols_gone_mark(w, 1u << i); /* (another's: not ours to send) */
#endif
        a = coop_object_by_id(id);
        coop_log(59, id, a != 0 ? a->actor_id_value : -1, s_sync.phase);
        if (a != 0 && (a->actor_id_value == PROFILE_ONEUPKINOKO || a->actor_id_value == PROFILE_SCALEUP_KINOKO) && ((da1up_c *)a)->m_mushroom_type == 9 && !a->should_be_killed) {
            /* a mushroom spawner (its first update makes its three mushrooms
               and kills it): ran there, not yet here (out of this camera
               alone). It makes them here too, then goes; the kill's alone
               left them on the other console only (Tiny-Huge Island's 1-ups) */
            ((da1up_c *)a)->update_spawner();
            continue;
        }
#if COOP_NOLS
        if (a != 0 && s_nols_g.late && a->actor_id_value == PROFILE_HUWAHUWA && !a->should_be_killed) {
            /* a Spindrift killed over there in our session, its replayed hit missed here (jumped_on_by_player:
               the puppet's fall and height over our copy, theirs up to 617 apart), its KILL due (nols.inc): its
               own death, its puff and sound, its coins the level's authority's (dyn.inc's COIN line, AUTH: here
               if we are it, the killer's refused then). Not the share's passes: deaths of before, met in the
               level (G7b) (WP-K, BOT-S4's sl.1, l42lean) */
            ((daHuwa_c *)a)->kill_with_coins();
            continue;
        }
#endif
        if (a != 0 && a->actor_id_value != PROFILE_PILE && /* a PILE's bit is "its coins given": it stays (coop_object_fill) */
#if COOP_NOLS
            /* (B 28/12) nor a coin star's ground base: its bit is "its star taken", it stays (power_star.cpp's
               collect, nols.inc's coop_world_gone_in), a member come in after the take too */
            (a->actor_id_value != PROFILE_STARBASE || ((daStarBase_c *)a)->m_state != 0) &&
#endif
            ((u32)(a->actor_id_value - PROFILE_STAR) > 1 || ((daStar_c *)a)->m_player == 0 ||
             ((daStar_c *)a)->m_player != g_players[0]))
            /* (nor a star or a silver star in our player's hands, WP-S: its bit is its copy's over there, put in our
               puppet's hands at our take's event (coop_wps_star_other; a silver one killed then). Back here, 60 frames
               on as its KILL or about 100 as its blob (coop_share_step's two rounds), it took the star from our dance:
               one that leaves us in the level never ran its finish_collection, our world left frozen for its cutscene,
               event bit 30 on; Bob-omb Battlefield's 7th gone from Mario's hands before the fade. Its dance's end
               kills it, as in retail. A silver star's pose and its 5 frames after end near those 60: the same race) */
            coop_sync_kill(a);
    }
}
#define COOP_BLOB_HOLD 240    /* frames (8 s, 5 rounds of its parts): our blob new at a round's start only (coop_blob_step) */
static void coop_share_step(void) {
    CoopBlobPeer *pb = coop_blob_1(); /* (B 28/12: once, not at each use) */
    int w;
    s_by_id_n = 0; /* a new coop_object_by_id batch */
    if (!coop_blob_ready() || !coop_same_star() || coop_my_level() == COOP_NO_LEVEL || pb->pLevel != (u8)g_current_sublevel) {
        if (coop_my_level() != COOP_NO_LEVEL && pb->pCtl && pb->pLevel != (u8)g_current_sublevel && pb->pLevel != COOP_NO_LEVEL)
            pb->shFirst = 1; /* it is elsewhere: when it comes, at once again */
        return;
    }
    coop_object_step(pb->shFirst); /* object states, the same way */
    if (pb->shFirst) {
        pb->shFirst = 0;
        pb->shVer = pb->haveVer;
        for (w = 0; w < 16; w++) {
            pb->shPrev[w] = coop_have_word(w);
            coop_gone_apply(w, pb->shPrev[w]);
        }
        return;
    }
    if (pb->shVer != pb->haveVer) { /* a new blob: what went over there since */
        u32 *q = pb->shPend;
        /* (B 28/12) a session's first COOP_BLOB_HOLD frames: at this frame's tick, not two rounds on. What went there
           before we met has no KILL (its bit rose out of a session), and the meeting's blob may be older than it:
           TTM's slide in 4J, its coins 33 and 34 taken at Mario's as both came in, 5.73 s at Luigi's by the two
           rounds (BOT-S4's s4zl, l56). A death of the session plays here from its HIT: its bit rises at its end
           over there, a round or more before its blob is here */
        if (s_sync.phase != 0 && (u32)s_sync.F < COOP_BLOB_HOLD) {
            q = pb->shOld;
            pb->shT = 44;
        }
        pb->shVer = pb->haveVer;
        for (w = 0; w < 16; w++) {
            u32 v = coop_have_word(w);
            q[w] |= v & ~pb->shPrev[w];
            pb->shPrev[w] = v;
        }
    }
    if (++pb->shT >= 45) {
        pb->shT = 0;
        for (w = 0; w < 16; w++) {
            if (pb->shOld[w])
                coop_gone_apply(w, pb->shOld[w] & pb->shPrev[w]);
            pb->shOld[w] = pb->shPend[w];
            pb->shPend[w] = 0;
        }
    }
}

/* a peer's gone bits not taken yet this visit (G12's fade hold at a level's
   entry: an object gone over there, spawned here until its blob is whole,
   about 1 s): one heard now in our level, on our star, its first pass to come */
extern "C" int coop_share_pending(void) {
    int a;
    if (coop_my_level() == COOP_NO_LEVEL)
        return 0;
    for (a = 0; a < COOP_MAX_PLAYERS; a++) {
        const CoopBlobPeer *pb = &s_blob_p[a];
        if (a != coop_get_local_aid() && pb->shFirst && pb->pCtl && pb->ctlAge <= 30 && pb->pLevel == (u8)g_current_sublevel &&
            (!coop_in_course() || pb->pStar == 0 || pb->pStar - 1 == g_current_star_id))
            return 1;
    }
    return 0;
}
#pragma section coop_lv26 begin
/* (B 29/12, x19) another console's player in our level on our star, by its control part (fresh): the Wiggler's call
   held till our session with it is on (w_b2.inc's coop_lv26_b2_frame_with; THI's room, its overlay: in it) */
extern "C" int coop_b2_peer_here(void) {
    const CoopRuntime *rt = COOP_RT;
    int a, me = coop_get_local_aid() & (COOP_MAX_PLAYERS - 1);
    for (a = 0; rt != 0 && a < COOP_MAX_PLAYERS; a++) {
        const CoopBlobPeer *pb = &s_blob_p[a];
        if (a != me && (rt->connectedMask >> a & 1) && pb->pCtl && pb->ctlAge <= 30 && pb->pLevel == (u8)g_current_sublevel &&
            (pb->pStar == 0 || pb->pStar - 1 == g_current_star_id))
            return 1;
    }
    return 0;
}
#pragma section coop_lv26 end

/* A control part or a blob part of another console's (its record's echoH). */
static void coop_blob_recv(CoopBlobPeer *pb, const CoopLinkStep *p) {
    u32 g;
    int idx;
    if (pb->ctlAge < 255)
        pb->ctlAge++;
    if (pb == coop_blob_1())
        coop_blob_take(); /* (the 2-player mode's whole blobs) */
    if (p->magic != 'L')
        return;
    g = p->echoH;
    idx = (int)((g >> 3) & 31);
    if (idx == 31) {
        coop_blob_control_in(pb, g);
    } else if (idx < COOP_BLOB_PARTS && (g & 7) != 0) {
        u8 *d = &pb->rx[idx * 3];
        if ((g & 7) != pb->rxVer) {
            pb->rxVer = (u8)(g & 7);
            pb->rxHave = 0;
        }
        d[0] = (u8)(g >> 8);
        d[1] = (u8)(g >> 16);
        d[2] = (u8)(g >> 24);
        pb->rxHave |= 1u << idx;
        if (pb->rxHave == (1u << COOP_BLOB_PARTS) - 1) {
            coop_copy(pb->rx, pb->have, sizeof(pb->have));
            pb->haveVer = pb->rxVer;
            pb->haveOk = 1;
            pb->rxHave = 0;
        }
    }
}
extern "C" void coop_flags_step(void); /* mods/extra/coop_flags.cpp */
#define COOP_STARS_SETTLE 150 /* frames (5 s): far past a blob's ~50 frames on the way, its newer one has come */
#define COOP_COIN_KEEP 400 /* frames of a session (13 s, WP-S x44): COOP_BLOB_HOLD, then two of 4J's slowest rounds (76) */
extern "C" s32 num_vs_stars_obtained(void); /* (stage_scene.cpp: the silver stars of every player in the level) */
#if COOP_NOLS
extern "C" void coop_world_row_hold(u8 *row, const u8 *sent); /* (coop_world.cpp: its 255, COOP_BLOB_HOLD + 15) */
typedef char CoopWorldRowHoldF[COOP_BLOB_HOLD + 15 == 255 ? 1 : -1];
#endif
static void coop_blob_step(void) {
    CoopLinkStep *o;
    const CoopLinkStep *p;
    u32 g;
    int idx;
    if (!coop_native())
        return;
    if (!coop_native_running())
        s_four = (u8)(coop_four() != 0); /* (a session keeps the mode it began in) */
    coop_flags_step(); /* the save's trigger words, both ways in a session */
    /* Our exit is queued (a star, a death, a level door: the last frame's
       logic): the session ends here, not after the fade and the teardown
       (coop_sync_pre_scene); this frame's packet says sess 0 and the other stops
       at once instead of holding for us. (coop_sync_step's first call: no
       game logic runs in its hold, so its calls never find it new.) */
    if (g_next_sublevel >= 0 && coop_native_running()) {
        COOP_RNG_BACK();
        coop_sync_end(3);
    }
    o = (CoopLinkStep *)(void *)coop_send_enemies();
    p = (const CoopLinkStep *)(const void *)coop_recv_enemies();
    {
        u8 b[COOP_BLOB_PARTS * 3];
        int i, diff = s_blob.meVer == 0;
        coop_blob_fill(b);
#if COOP_NOLS
        coop_world_row_hold(b + 10, s_blob.me + 10); /* (WP-S 29/12) our death row as last sent while events of ours wait
                                                        for a member, in a session's first frames (coop_world.cpp) */
#endif
        for (i = 0; i < (int)sizeof(b) && !diff; i++)
            diff = b[i] != s_blob.me[i];
        /* (B 28/12) a session's first COOP_BLOB_HOLD frames (F from 0: a member came), a new one only at a round's
           start: each new one reset the parts put together there (coop_blob_recv), so a newcomer never had one whole
           while a coin went every second (TTM's slide, its coins taken before it came there 3-5 s on: BOT-S4, WP-K) */
        if (diff && (s_blob.part == 0 || s_sync.phase == 0 || (u32)s_sync.F >= COOP_BLOB_HOLD)) {
            coop_copy(b, s_blob.me, sizeof(b));
            s_blob.meVer = (u8)(s_blob.meVer % 7 + 1);
        }
    }
    /* the whole of it for the bulk room (coop_send_echo / coop_send_tail) */
    s_blob_send.magic = 'B';
    s_blob_send.ver = s_blob.meVer;
    s_blob_send.ctl = coop_blob_control();
    coop_copy(s_blob.me, s_blob_send.d, sizeof(s_blob_send.d));
    s_blob_send.sum = coop_blob_sum(&s_blob_send);
#if COOP_PERF
    coop_radio_perf();
#endif
    /* one control part in 3: whatever rate the other receives at, both kinds come */
    if (++s_blob.tick >= 3)
        s_blob.tick = 0;
    if (s_blob.tick == 0) {
        g = coop_blob_control();
    } else {
        const u8 *d = &s_blob.me[s_blob.part * 3];
        g = s_blob.meVer | (u32)s_blob.part << 3 | ((u32)d[0] | (u32)d[1] << 8 | (u32)d[2] << 16) << 8;
        s_blob.part = (u8)((s_blob.part + 1) % COOP_BLOB_PARTS);
    }
    o->magic = 'L';
    o->echoH = g;
    if (s_blob.cool)
        s_blob.cool--;
    if (coop_four()) { /* every other console's, from its relayed record */
        int a;
        for (a = 0; a < COOP_MAX_PLAYERS; a++)
            if (a != coop_get_local_aid()) {
                if (COOP_RT->connectedMask >> a & 1)
                    coop_blob_recv(&s_blob_p[a], coop_recv_4_link_step(a));
                else /* (off the link: its last record, relayed as "left", is no one's visit now. Read on, its gone
                        bits went on applying at each entry of its level on its star, e.g. its red coins gone for
                        good there, the star out of reach till power-off) */
                    s_blob_p[a].pCtl = s_blob_p[a].haveOk = 0;
            }
    } else {
        coop_blob_recv(coop_blob_1(), p);
        if (p->magic != 'L')
            return; /* (nothing of the other's yet) */
    }
    if (s_four) { /* (each console's blob in turn) */
        int a;
        for (a = 0; a < COOP_MAX_PLAYERS; a++)
            if (a != coop_get_local_aid()) {
                coop_blob_for(a);
                coop_share_step();
            }
        coop_blob_for(-1);
    } else {
        coop_share_step();
    }
    {   /* in a session the other's counters are its own console's: a coin
           only our world had (taken by our run of it) does not count for it.
           Not within COOP_STARS_SETTLE frames of a change to the silver star
           count here: a blob made over there before that change (a star
           taken or dropped by both runs of a player) can still come whole
           just after it, and gave that player's count from before. A silver
           star taken next was then counted twice (its 5th frame skipped:
           coop_silver_end), or once too few (the star appeared on one console
           only). The blob next to it is the newer one. The wait is counted
           here, not on the session's frame: F starts from 0 at each arrival,
           and with the change long ago (or never: 0) its first 150 frames
           waited too. A death's return gave every member's counters 0 for
           5 s (each console's end, a leave's, zeroed them: BOT-S6, BOT-S1, l41).
           At a session's start the counters are taken again from the first
           whole blob, whatever its version (none is 0): an unchanged one
           (its player idle) came back with the version taken before. */
        static u8 s_count_ver;
        static s8 s_stars_seen; /* (all players' silver stars) */
        static u8 s_stars_wait; /* (calls to go) */
        int k, nk = s_four ? s_sync.nm : 1, settled;
        s8 n = (s8)num_vs_stars_obtained();
        if (n != s_stars_seen) {
            s_stars_seen = n;
            s_stars_wait = COOP_STARS_SETTLE;
        }
        settled = s_stars_wait == 0;
        if (!settled)
            s_stars_wait--;
        for (k = 0; k < nk && coop_native_running(); k++) {
            int slot = s_four ? s_sync.m[k].slot : 1;
            u8 *cv = s_four ? &s_blob_p[s_sync.m[k].aid & (COOP_MAX_PLAYERS - 1)].cntVer : &s_count_ver;
            CoopBlobPeer *pb;
            if (s_four)
                coop_blob_for(s_sync.m[k].aid);
            pb = coop_blob_1();
            /* (WP-S 29/12, x44: BoB 4 4J on l64s4, Yoshi's coins 2.5 s behind at console 0, 5 s after he came; 2J too,
               Mario's first coin back to 0 at Luigi's for 1.9 s) in a session's first COOP_COIN_KEEP frames, a blob of
               its whose coins are below its count here (its take's event: coop_wtake_class) waits: one made before that
               take, still on its way (over there a new one only at a round's start in its first COOP_BLOB_HOLD frames),
               its next one has it. After them, as before (a fall of its own: a red coin given back) */
            if (s_sync.F <= COOP_LS_MEET)
                *cv = 0;
            else if (settled && coop_blob_ready() && *cv != pb->haveVer &&
                     ((u32)s_sync.F >= COOP_COIN_KEEP || (u32)(pb->have[1] | pb->have[2] << 8) >= (u32)(u16)g_num_coins[slot])) {
                *cv = pb->haveVer;
                if (g_num_coins[slot] != (short)(pb->have[1] | pb->have[2] << 8) || g_num_red_coins[slot] != (s8)pb->have[3])
                    coop_log(63, g_num_coins[slot], pb->have[1] | pb->have[2] << 8, g_num_red_coins[slot] * 10 + pb->have[3]);
                coop_peer_counters(slot);
#if COOP_NOLS
                coop_wps_h100(g_players[slot]); /* (WP-S: its coins the last counted here: the 100 coins' star, if no taker's came out) */
#endif
            }
        }
        coop_blob_for(-1);
    }
}
/* Alone in a level the other is in too: start the session here, now. The
   guest begins first (the other free to meet); the host when it sees the
   guest waiting for it. Returns 1 when a session began. */
static int coop_meet_now_4(void);
static int coop_meet_now(void) {
    const CoopLinkStep *p = (const CoopLinkStep *)(const void *)coop_recv_enemies();
    int lv = coop_my_level();
    if (coop_four())
        return coop_meet_now_4();
#if COOP_DEBUG
    {   /* (debug) why no meeting yet, every 120 frames (238 bits ctlAge|pLevel<<8 sess|epoch<<8|magic<<16) */
        static u16 s_mn_t;
        if (coop_native() && lv != COOP_NO_LEVEL && g_players[0] != 0 && ++s_mn_t >= 120) {
            s_mn_t = 0;
            coop_log(238, coop_can_meet() | (coop_blob_1()->pCtl != 0) << 1 | (coop_blob_1()->pMeet != 0) << 2 | (coop_peer_linked() != 0) << 3 |
                              (coop_in_course() != 0) << 4 | (coop_blob_ready() != 0) << 5 | (coop_same_star() != 0) << 6 | coop_is_host() << 7 | lv << 8,
                     coop_blob_1()->ctlAge | coop_blob_1()->pLevel << 8, p->sess | p->epoch << 8 | (p->magic == 'L') << 16);
#if COOP_LOG
            coop_log(239, coop_can_meet_why(), s_sync.nm, s_sync.F);
#endif
        }
    }
#endif
    if (!coop_can_meet() || !coop_blob_1()->pCtl || coop_blob_1()->ctlAge > 12 || coop_blob_1()->pLevel != (u8)lv || !coop_blob_1()->pMeet || !coop_peer_linked())
        return 0;
    if (coop_in_course() && (!coop_blob_ready() || !coop_same_star()))
        return 0; /* other stars, other objects: each alone (known first) */
    if (coop_is_host() && (p->magic != 'L' || p->sess != 1 || p->epoch != (u8)lv))
        return 0;
    coop_sync_reset();
    coop_log(53, lv, coop_is_host(), coop_blob_1()->haveOk);
    return 1;
}
