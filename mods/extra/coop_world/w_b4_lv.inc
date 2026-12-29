/* WP-B4, the boss Bullies' own, each in its level's overlay (#pragma section coop_lvNN, CORE-API.md
   section 10): the Big Bully and its three LLL's (SUBLEVEL_FIRE_LAND, coop_lv14), the Chill Bully
   SL's (SUBLEVEL_SNOW_LAND, coop_lv19). Reached only while that level is loaded, through its
   CoopLvPkg (its class, its frame). What every level with Bullies runs stays resident (w_b4.inc:
   our player's doing and a fall out, their answers played), and is called from here freely.
   Nothing const here (CodeWarrior's .rodata is resident), no switch (its table too).
   A console that comes during the fight has a fresh copy: the authority's snapshot puts it where
   the fight is (the Big Bully down from the sky at once, its three gone, no jingle); one that comes
   after it is told the boss is beaten (B4_DIE, how 2): its copy is gone at once, no star of its
   own (the star still out there comes to it from WP-S: COOP_WPS_C_BORN_OLD), its star marker let
   go as retail's death lets it go. */
extern CoopLvPkg coop_lv14_b4, coop_lv19_b4, coop_lv42_b4;
#define COOP_B4_BB_THREE 3 /* (big_bully.cpp's BDONKETU_NUM_BULLIES) its three beaten: it falls from the sky */
#define COOP_B4_BB_DOWN  4 /* (BDONKETU_BOSS_PHASE) landed: it fights */

/* (dead, l45) the Big Bully's code in OV064, the Bullies' bank, LLL's (stage_scene.cpp s_level_actor_banks:
   loaded and dropped with LLL's overlay; tools/fast_mod_build.py OV_SECTIONS), not in LLL's overlay: its
   room in the level slot. Code only: its data (s_lv14_b4_cls, s_lv14_b4_gen and _told, the package) in LLL's */
#pragma section coop_lv14 begin
static u8 s_lv14_b4_mis[2], s_lv14_b4_turn; /* (bss, x128) each Big Bully's s_b4.mis (by s_lv14_b4_w's index, below),
                                               and whose snapshot when both fight (1: the other's) */
#pragma section coop_lv14 end
#pragma section coop_ov064 begin
/* ======== the Big Bully (daBDonketu_c) and its three ======== */
/* the Big Bully's k here, still on its feet (0: gone, or falling already) */
static daOts_c *coop_lv14_b4_minion_find(daOts_c *boss, int k) {
    dActor_c *a;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        daOts_c *o = (daOts_c *)a, *b = 0;
        if (a->actor_id_value != PROFILE_DONKETU || ((daDonketu_c *)a)->m_big_bully_id != (s32)boss->unique_id
            || a->should_be_killed || o->m_death_state != 0 || o->tail().m_state >= daOts_c::STATE_DYING)
            continue;
        if (coop_b4_minion(o, &b) == k && b == boss)
            return o;
    }
    return 0;
}
/* its three still on their feet here gone at once, as they are on the authority's (no coin: none
   sank here) */
static void coop_lv14_b4_minions_gone(daOts_c *boss) {
    int k;
    for (k = 1; k <= 3; k++) {
        daOts_c *m = coop_lv14_b4_minion_find(boss, k);
        if (m != 0)
            m->tail().m_state = daOts_c::STATE_REMOVE;
    }
    s_b4.mdead = 0xe;
}
/* a console that came: the authority's Big Bully is down and fighting (its snapshots come only
   then), ours still waits for its three here: down at once where it is, no fall, no jingle */
static void coop_lv14_b4_down(daBDonketu_c *b, const u8 *d) {
    coop_lv14_b4_minions_gone(b);
    b->m_num_bullies_killed = COOP_B4_BB_DOWN;
    b->m_secret_sound_counter = 0;
    b->m_speed.y = 0;
    coop_b4_get_xyz(d, &b->m_pos);
    b->m_prev_pos = b->m_pos;
    s_lv14_b4_mis[1] = COOP_B4_MIS - 1; /* (the snapshot's state at once: coop_b4_ots_take, just after; x128: the
                                           one with three's own count) */
    B4_ST(16);
}
static void coop_lv14_b4_take(dActor_c *a, const u8 *d, s32 age) {
    daBDonketu_c *b = (daBDonketu_c *)a;
    if ((d[10] & 7) >= daOts_c::STATE_DYING) {
        /* (dying there: its event; for a console that came, what it is told then.) Ours sinking too, its event
           here early or late: its sink's frame and place, so its smoke, its poof and its star come out with its
           decider's (l50q 4J: 0.8 s apart on two consoles, QA's effects 18, 275, 294); ours deeper waits there
           for its decider's (its frame's 5 down given back), never back up out of the lava */
        if ((d[10] & 7) == daOts_c::STATE_DYING && b->tail().m_state == daOts_c::STATE_DYING && !a->should_be_killed) {
            FxVec3 p;
            coop_b4_get_xyz(d, &p);
            p.y -= FX32_CONST(5) * age;
            b->tail().m_home_pos.x = p.x;
            b->tail().m_home_pos.z = p.z;
            if (p.y > a->m_pos.y + FX32_CONST(5))
                p.y = a->m_pos.y + FX32_CONST(5);
            a->m_pos = p;
            a->m_prev_pos = p;
            b->m_state_timer = (u16)(d[11] + age);
        }
        return;
    }
    if (b->m_num_bullies_killed < COOP_B4_BB_THREE)
        coop_lv14_b4_down(b, d);
    else if (b->m_num_bullies_killed < COOP_B4_BB_DOWN)
        return; /* (falling from the sky here: it lands its own way, the snapshots after) */
    coop_b4_ots_take((daOts_c *)a, d, age, &s_lv14_b4_mis[b->m_num_bullies_killed != 0xff], 1); /* (x128: its own count,
        the two's snapshots in turn: a shared one, the other's in its state, reset it at each) */
}
/* the Big Bully's event about one of its three (on its id): that one here, if still on its feet */
static void coop_lv14_b4_minion_in(daOts_c *boss, const CoopWorldEv *e) {
    daOts_c *m = coop_lv14_b4_minion_find(boss, e->arg[0] & 3);
    if (m == 0) {
        B4_ST(6); /* (fallen here too, or gone) */
        return;
    }
    if ((e->arg[0] & 0xfc) == B4_MDIE) {
        s_b4.mdead |= (u8)(1u << (e->arg[0] & 3));
        if (e->arg[1] & 2) { /* (a newcomer's: it fell long ago, counted at once) */
            m->tail().m_state = daOts_c::STATE_REMOVE;
            if (((daBDonketu_c *)boss)->m_num_bullies_killed < COOP_B4_BB_THREE)
                ((daBDonketu_c *)boss)->m_num_bullies_killed++;
        } else {
            coop_b4_die_in(m, e);
        }
        B4_ST(8);
        return;
    }
    if (!coop_b4_knock_in(m, e)) {
        B4_ST(6);
        return;
    }
    B4_ST(5);
}
static void coop_lv14_b4_event(dActor_c *a, const CoopWorldEv *e) {
    daBDonketu_c *b = (daBDonketu_c *)a;
    if (e->type != COOP_WEV_CLASS)
        return;
    s_b4.hot = COOP_B4_HOT;
    if ((e->arg[0] & 3) != 0 && ((e->arg[0] & 0xfc) == B4_MKNOCK || (e->arg[0] & 0xfc) == B4_MDIE)) {
        coop_lv14_b4_minion_in(b, e);
        return;
    }
    if (e->arg[0] == B4_DIE && (e->arg[1] & 3) == 2) { /* (beaten before we came: gone, its three too) */
        if (b->m_death_state != 0 || b->tail().m_state >= daOts_c::STATE_DYING || b->should_be_killed)
            return;
        if (b->m_num_bullies_killed != 0xff) /* (big_bully.cpp's BDONKETU_ALL_BULLIES_DONE: the one on its own, no
                                                three of its own: the other's three left as they are here) */
            coop_lv14_b4_minions_gone(b);
        b->untrack_star(b->m_track_star_id);
        b->mark_for_destruction();
        s_b4.gone = 1;
        B4_ST(18);
        return;
    }
    if (b->m_num_bullies_killed < COOP_B4_BB_DOWN) {
        B4_ST(6); /* (not down here yet: nothing of its own to play) */
        return;
    }
    coop_b4_bully_in(b, e, 0);
    s_lv14_b4_mis[b->m_num_bullies_killed != 0xff] = 0; /* (x128: its count anew, as coop_b4_bully_in's s_b4.mis) */
}
#pragma section coop_ov064 end
#pragma section coop_lv14 begin
static CoopWorldClass s_lv14_b4_cls = {PROFILE_BOSS_DONKETU, COOP_B4_BSNAP, COOP_WCF_ALWAYS, coop_b4_bully_put,
                                        coop_lv14_b4_take, coop_lv14_b4_event, coop_b4_want};
static const CoopWorldClass *coop_lv14_b4_cls(u16 profile) { return profile == PROFILE_BOSS_DONKETU ? &s_lv14_b4_cls : 0; }
/* (the authority, s_b4.tell: a member came a second ago) each Big Bully beaten here (gone, or sinking), the three
   that fell (each one's event again: where it fell already, it finds nothing to do). LLL has two, both there for
   every star (ov022's list: the one on its own, star 1, and the one with three, star 2): s_b4's boss was the last
   one whose code ran and its gone either's, so a member back after the first one sank, while the second fought,
   had that live one gone on every screen but the authority's, the beaten one up again on that member's, the three
   not told (WP-C's night review, 29/12). 1: the queue was full, the rest next frame */
static u8 s_lv14_b4_gen, s_lv14_b4_told; /* (bss: 0 at each load) the member it is for, the events out (bits 6, 7:
                                            each Big Bully's end) */
static u16 s_lv14_b4_w[2]; /* (bss) each Big Bully's id + 1 (0: not seen yet): [0] the one on its own, [1] the other */
#pragma section coop_lv14 end
#pragma section coop_ov064 begin /* (OV064 too: above) */
static int coop_lv14_b4_tell(void) {
    dActor_c *a;
    daOts_c *o;
    u8 arg[8];
    int n = 0, k;
    if (s_lv14_b4_gen != s_b4.gen) {
        s_lv14_b4_gen = s_b4.gen;
        s_lv14_b4_told = 0;
    }
    MI_CpuClear8(arg, sizeof(arg));
    arg[1] = 2;
    for (k = 0; k < 2; k++) {
        if (s_lv14_b4_w[k] == 0 || (s_lv14_b4_told & (0x40 << k)))
            continue;
        o = (daOts_c *)coop_world_find((CoopWid)(s_lv14_b4_w[k] - 1));
        if (o != 0 && !o->should_be_killed && o->m_death_state == 0 && o->tail().m_state < daOts_c::STATE_DYING)
            continue; /* (on its feet here) */
        arg[0] = B4_DIE;
        if (!coop_b4_send((CoopWid)(s_lv14_b4_w[k] - 1), arg, 7))
            return 1;
        s_lv14_b4_told |= (u8)(0x40 << k);
    }
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        CoopWid w;
        if (a->actor_id_value != PROFILE_BOSS_DONKETU || ((daBDonketu_c *)a)->m_num_bullies_killed >= COOP_B4_BB_DOWN
            || (w = coop_world_wid(a)) == COOP_WID_NONE)
            continue;
        for (k = 1; k <= 3; k++) {
            if (!((s_b4.mdead >> k) & 1) || n++ < (s_lv14_b4_told & 15))
                continue;
            arg[0] = (u8)(B4_MDIE | k);
            if (!coop_b4_send(w, arg, 7))
                return 1;
            s_lv14_b4_told++;
        }
    }
    return 0;
}
#define COOP_LV14_B4_NEAR FX32_CONST(1500) /* (bully_base.cpp's is_too_far_away_from_player: its code runs nearer) */
extern "C" int g_closest_player_dist; /* (closest_player's distance: its last answer's) */
/* (x128) the other Big Bully than a, if it fights too: down (the one on its own always is), not gone, a player
   near it (its code running there); 0: none */
static dActor_c *coop_lv14_b4_other(dActor_c *a) {
    int k = ((daBDonketu_c *)a)->m_num_bullies_killed == 0xff; /* (the other's index) */
    daPly_c *keep = g_closest_player_cache;
    dActor_c *o;
    if (s_lv14_b4_w[k] == 0 || (o = coop_world_find((CoopWid)(s_lv14_b4_w[k] - 1))) == 0 || o == a ||
        o->actor_id_value != PROFILE_BOSS_DONKETU || o->should_be_killed ||
        ((daBDonketu_c *)o)->m_num_bullies_killed < COOP_B4_BB_DOWN)
        return 0;
    g_closest_player_cache = 0; /* (its own nearest player, not the cache's) */
    o->closest_player();
    g_closest_player_cache = keep;
    return g_closest_player_dist < COOP_LV14_B4_NEAR ? o : 0;
}
/* each frame, after w_b4.inc's (its countdowns): what to tell a console that came, the Big Bully's
   snapshot once it is down. (x128) Both fighting at once (two teams, 4 players): in turn. s_b4's boss is the
   last whose code ran, the one with three (after the other in the update order): the one on its own had
   none once the other's code ran, even before that one came down (its three still up: no snapshot at all),
   each screen's copy of it its own, chasing its own player there, its pushes from elsewhere jumps */
static void coop_lv14_b4_frame(void) {
    dActor_c *a, *o;
    u8 d[COOP_WSNAP_MAX];
    coop_lv14_eyes(); /* (WP-B3: LLL's two Mr. I's shots, their decider's, w_boo_eye.inc: no package of its own here) */
    if (s_lv14_b4_w[0] == 0 || s_lv14_b4_w[1] == 0) /* (both from the load on: its first frame) each one's id, the tell's */
        for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
            CoopWid w;
            if (a->actor_id_value == PROFILE_BOSS_DONKETU && (w = coop_world_wid(a)) != COOP_WID_NONE)
                s_lv14_b4_w[((daBDonketu_c *)a)->m_num_bullies_killed != 0xff] = (u16)(w + 1);
        }
    if (s_b4.tell != 0 && (!s_w.on || !coop_world_am_authority() || !coop_lv14_b4_tell()))
        s_b4.tell = 0;
    a = coop_b4_snap_due();
    if (a == 0 || a->actor_id_value != PROFILE_BOSS_DONKETU)
        return;
    o = coop_lv14_b4_other(a);
    if (o != 0 && (((daBDonketu_c *)a)->m_num_bullies_killed < COOP_B4_BB_DOWN || (s_lv14_b4_turn ^= 1) != 0)) {
        coop_b4_bully_put(o, d); /* (its own state changes not hurried: s_b4.hot is a's) */
        coop_world_snap_now(coop_world_wid(o), d, COOP_B4_BSNAP);
        return;
    }
    if (((daBDonketu_c *)a)->m_num_bullies_killed < COOP_B4_BB_DOWN)
        return;
    coop_b4_bully_put(a, d);
    coop_b4_snap_out(d, COOP_B4_BSNAP);
}
#pragma section coop_ov064 end
#pragma section coop_lv14 begin
CoopLvPkg coop_lv14_b4 = {COOP_LV_MAGIC, SUBLEVEL_FIRE_LAND, {0, 0, 0}, coop_lv14_b4_cls, coop_lv14_b4_frame, 0,
                          coop_lv14_eye_in /* (WP-B3: a Mr. I's blink, w_boo_eye.inc) */, 0, 0, 0};
#pragma section coop_lv14 end

#pragma section coop_lv19 begin
/* ======== the Chill Bully (daIDonketu_c) ======== */
static void coop_lv19_b4_take(dActor_c *a, const u8 *d, s32 age) { coop_b4_ots_take((daOts_c *)a, d, age, &s_b4.mis, 1); }
static void coop_lv19_b4_event(dActor_c *a, const CoopWorldEv *e) {
    daOts_c *o = (daOts_c *)a;
    if (e->type != COOP_WEV_CLASS)
        return;
    s_b4.hot = COOP_B4_HOT;
    if (e->arg[0] == B4_DIE && (e->arg[1] & 3) == 2) { /* (beaten before we came: gone) */
        if (o->m_death_state != 0 || o->tail().m_state >= daOts_c::STATE_DYING || o->should_be_killed)
            return;
        o->untrack_star(((daIDonketu_c *)o)->m_star_slot);
        o->mark_for_destruction();
        s_b4.gone = 1;
        B4_ST(18);
        return;
    }
    coop_b4_bully_in(o, e, 0);
}
static CoopWorldClass s_lv19_b4_cls = {PROFILE_ICE_DONKETU, COOP_B4_BSNAP, COOP_WCF_ALWAYS, coop_b4_bully_put,
                                        coop_lv19_b4_take, coop_lv19_b4_event, coop_b4_want};
static const CoopWorldClass *coop_lv19_b4_cls(u16 profile) { return profile == PROFILE_ICE_DONKETU ? &s_lv19_b4_cls : 0; }
static u8 s_lv19_b4_gen, s_lv19_b4_told; /* (bss: 0 at each load) the member it is for, its end told */
/* each frame, after w_b4.inc's: the boss beaten, to a console that came; its snapshot */
static void coop_lv19_b4_frame(void) {
    dActor_c *a;
    u8 d[COOP_WSNAP_MAX];
    coop_lv19_g7a_frame(); /* (G7a: the snowman's talk, w_g7a_lv.inc) */
    if (s_b4.tell != 0) {
        if (s_lv19_b4_gen != s_b4.gen) {
            s_lv19_b4_gen = s_b4.gen;
            s_lv19_b4_told = 0;
        }
        if (s_w.on && coop_world_am_authority() && s_b4.gone && !s_lv19_b4_told && s_b4.wid != COOP_WID_NONE
            && s_b4.prof == PROFILE_ICE_DONKETU) {
            MI_CpuClear8(d, 8);
            d[0] = B4_DIE;
            d[1] = 2;
            if (!coop_b4_send(s_b4.wid, d, 7))
                return; /* (the queue full: next frame) */
            s_lv19_b4_told = 1;
        }
        s_b4.tell = 0;
    }
    a = coop_b4_snap_due();
    if (a == 0 && s_w.on && coop_world_am_authority() && (u32)s_w.s.F - 2 < COOP_WARRIVE && !(s_w.s.F & 15) &&
        s_b4.wid != COOP_WID_NONE)
        a = coop_world_find(s_b4.wid); /* (B 28/12) a member's arrival, ours far from every player, its code not run
            here: its place to the newcomer all the same, every 16 frames of B's window (coop_w_scan), the core's scan
            never sends it (coop_b4_want). A newcomer's at its start meanwhile, 233-309 off, 7-11 s (BOT-S4's sl.1,
            l41lean and l42lean) */
    if (a == 0 || a->actor_id_value != PROFILE_ICE_DONKETU)
        return;
    coop_b4_bully_put(a, d);
    coop_b4_snap_out(d, COOP_B4_BSNAP);
}
/* (B 28/12) SL's ice block shooter (PROFILE_SL_ICEBLOCK, sliding_ice.cpp): a shot down its lane every 20 frames, each
   console its own, its CLOCK catch-up making them where it came in view: on one screen alone, up to 4 s (BOT-S4's
   sl.1, l42lean: 48 times). Out of the CLOCK list now (w_clock.inc): its decider's makes them (no class: nobody's
   claim, the level's authority; AUTH as well with no wid), the others' none (ONE: its call site tests nothing), and
   the core makes their copy at its place (MAKE,
   PLACE), sliding the same lane by its own code (no class line: no snapshot spent).
   (B 28/12) Its copy where its maker's is: their word comes the event queue's frames late (11 in 4J, the copies
   495 behind for their whole slide, BOT-S4's sl.1 on l61), their place the one of its word. Its maker's level clock
   at its birth now rides in its param's high half (none of its code reads its param; the core tells it whole),
   its copy that many frames down its lane and its wait as many shorter (each console's level clock its
   authority's, within the link's frames; one less: the copy's first run, this frame). Its course is its init's
   own, -90 degrees (sliding_ice.cpp, whatever its shooter's): -x */
static void coop_lv19_shot_born(dActor_c *a, dActor_c *parent, int made) {
    u32 n;
    s32 dx;
    (void)parent;
    if (!made) {
        a->create_param = (a->create_param & 0xffffu) | (u32)s_w.clock << 16;
        return;
    }
    n = (u32)(u16)((u32)s_w.clock - (a->create_param >> 16)) - 1u;
    if (n >= 90u)
        return; /* (none to make up, or a clock not yet its authority's) */
    dx = (s32)n * a->m_horz_speed;
    a->m_pos.x -= dx;
    a->m_prev_pos.x -= dx;
    ((daObjSlIceBlock_c *)a)->m_delay_timer -= (u16)n; /* (its init's 100) */
}
static CoopWorldDyn s_lv19_b_dyn[] = {
    {93 /* SL_ICEBLOCK_SHOT */, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE | COOP_WDF_AUTH, 0, 0, coop_lv19_shot_born, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
static CoopLvTab s_lv19_b_tab = {s_lv19_b_dyn};
CoopLvPkg coop_lv19_b4 = {COOP_LV_MAGIC, SUBLEVEL_SNOW_LAND, {0, 0, 0}, coop_lv19_b4_cls, coop_lv19_b4_frame, 0,
                          coop_lv19_g7a_level_in, 0, 0, 0, 0, &s_lv19_b_tab}; /* (G7a's key 0x58: the snowman; B's tab) */
#pragma section coop_lv19 end

#pragma section coop_lv06 begin
/* ======== 6 BoB: its two rolling iron balls (IRONBALL, variant 1: free_roll) ======== */
/* (B4 28/12, DESYNC 324: BoB's star 7 in 2J, BOT-S1's s1u) The level's own two (param 0x0f01, death ids 5 and 6)
   had no class: each console rolled its own from its own load (a member back after a death: his at their start),
   told nothing, two places 297-840 apart for up to 29.6 s, drawn on a screen in one of those. Their place, speed
   and heading now come from the level's authority alone, at the scan's turn as for any class. Flags 0: never handed
   over, so the spawners, which this class covers too, stay the authority's, and it alone makes their balls
   (w_g7a_lv.inc). The spawners and their born balls (path_slope, then roll_off) get nothing: want, and take for a
   born ball's first snapshot (coop_wdyn_tell). The heading goes in m_angle.y's bytes: a ball's turn is its
   m_prev_angle.y (a wall's bounce, rolling_iron_ball.cpp:418-475) and it never reads m_angle. The speed goes into
   m_speed, which its roll goes on from. Its line: WP-W's BoB package's cls (w_wpw.inc) */
static int coop_lv06_b4_ibl_want(const dActor_c *a) { return ((const daIbl_c *)a)->m_variant == da_ibl_kind_free_roll; }
static void coop_lv06_b4_ibl_put(const dActor_c *a, u8 *d) {
    coop_world_put_pos(a, d);
    coop_w_put16(d + 6, (u16)a->m_prev_angle.y);
}
static void coop_lv06_b4_ibl_take(dActor_c *a, const u8 *d, s32 age) {
    s16 ry = a->m_angle.y;
    if (!coop_lv06_b4_ibl_want(a))
        return;
    coop_world_take_pos(a, d, age);
    a->m_prev_angle.y = a->m_angle.y;
    a->m_angle.y = ry;
    a->m_speed.x = (s32)(s8)d[8] << 12;
    a->m_speed.y = (s32)(s8)d[9] << 12;
    a->m_speed.z = (s32)(s8)d[10] << 12;
    a->m_horz_speed = vec3_horz_len(&a->m_speed);
}
static CoopWorldClass s_lv06_b4_ibl = {PROFILE_IRONBALL, COOP_WSNAP_POS, 0, coop_lv06_b4_ibl_put, coop_lv06_b4_ibl_take, 0,
                                       coop_lv06_b4_ibl_want};
static const CoopWorldClass *coop_lv06_b4_ibl_cls(u16 profile) { return profile == PROFILE_IRONBALL ? &s_lv06_b4_ibl : 0; }
#pragma section coop_lv06 end

#pragma section coop_lv42 begin
/* ======== 42 the Secret of Battle Fort (VS_CROSS): its iron balls, born shared ======== */
/* (B4 28/12, BOT-S6's s56 fort.ck-2p 080135 on l50lean, 2J) Its spawners' balls (IRONBALL, no did: each one born)
   had no line here: each console's spawners rolled their own, from its own nearest player and its own count, so
   their balls went round the fort at other places of the way (71 lasting episodes in 140, one 2,260 apart for 5.9 s
   on Luigi's screen). G7a's way for BoB and THI's (w_g7a_lv.inc's COOP_G7A_IBL_LINE, _BORN and _COME, written out
   word for word: a change there is one here too): the authority's spawners make them (AUTH), the others' none (ONE),
   the core makes each copy at its place on its course (PLACE), with its spawner's param at its init (born); at a
   member's arrival every console ends its spawners' rolling balls, the authority's make the next ones, shared.
   (B4 28/12, BOT-S6's s75 fort.ck-2p 115509 on l53lean, 2J) Its two spawners stand on their paths' first nodes
   (versus_crossroads.cpp: (-2850, 0, 1000) and (1000, 0, 2850), paths 0 and 1), so the decider's ball, born there,
   skips that node at its init (rolling_iron_ball.cpp:594-597) and heads for the next; the core's copy, put where
   that ball was a frame on, does not: it turned back for the node behind it, round it by the wall, then on, 300-400
   behind the decider's all the way round (its effects 15, 293 and 294 at its end late with it, 7 lasting episodes).
   The copy's path now the decider's ball's: from the first node, for the second */
static void coop_lv42_b4_ibl(dActor_c *a, dActor_c *parent, int made) {
    daIbl_c *b = (daIbl_c *)a;
    if (!made) {
        if (parent != 0)
            a->create_param = parent->create_param;
    } else if (b->m_path_node_index == 0) {
        b->m_prev_node_pos = b->m_next_node_pos; /* (its init's next: the first node) */
        b->m_path_node_index = 1;
        b->m_path_ptr.get_node(b->m_next_node_pos, 1);
    }
}
static CoopWorldDyn s_lv42_b4_dyn[] = {
    {PROFILE_IRONBALL, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE | COOP_WDF_AUTH, 0, 0, coop_lv42_b4_ibl, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
static CoopLvTab s_lv42_b4_tab = {s_lv42_b4_dyn};
static u32 s_lv42_b4_mem; /* (its bss: 0 at each load) the members last frame (0: no session) */
static void coop_lv42_b4_frame(void) {
    u32 m = coop_world_on() ? coop_world_members() : 0;
    dActor_c *a = 0;
    if (m & ~s_lv42_b4_mem & ~(1u << coop_world_me()))
        while ((a = dActor_c::find_with_actor_id(PROFILE_IRONBALL, a)) != 0)
            if (((daIbl_c *)a)->m_variant > da_ibl_kind_free_roll && !a->should_be_killed) /* (a spawner's ball) */
                a->mark_for_destruction();
    s_lv42_b4_mem = m;
}
CoopLvPkg coop_lv42_b4 = {COOP_LV_MAGIC, SUBLEVEL_VS_CROSS, {0, 0, 0}, 0, coop_lv42_b4_frame, 0, 0, 0, 0, 0, 0,
                          &s_lv42_b4_tab};
#pragma section coop_lv42 end
