/* WP-B4, level 49's alone (SUBLEVEL_EX_WARIO, Chief Chilly's arena): Chief Chilly and the arena's
   ice, their code and data in that level's overlay (OV057: #pragma section coop_lv49, CORE-API.md
   section 10), no resident byte. Reached only while it is loaded: through its CoopLvPkg (their
   classes, its frame) and the calls of chief_chilly.cpp and chilly_arena_ice.cpp (OV073, the
   actor bank of that level alone). It calls the resident part (w_b4.inc) freely. Nothing const
   here (CodeWarrior's .rodata is resident), no switch (its table too).
   A console that comes during the fight has a fresh Chief Chilly, his intro not begun (it opens as
   its player lands): while a console here may be fighting him, his intro waits (no box, no music)
   for the authority's snapshot, then he is where the fight is (his state, HP, edge, waypoint, hops,
   place; the fight's music) with no intro at all; beaten there, he goes as he does at his end (his
   key out, as on every console) with no talk. The authority's intro not over: ours, as before.
   His end is the console's whose player beat him (the camera rule, WP-S): the authority names that
   player (an edge hit of its own, or the B4_CHIT 1 it took) in his B4_CSTATE and his snapshot; on
   every other console he goes at once as he lands (no talk, our player free), his camera steps and
   his key's undone there (COOP_ACTOR_CINE, coop_native/cine.inc). */
extern CoopLvPkg coop_lv49_b4;
extern "C" void sound_set_range7(void);
/* (the section: declared in coop_world.h) */
#pragma section coop_lv49 begin
/* Chief Chilly's states, by index (the snapshot's) */
static daKing_Donketu_c::MachineState *s_b4_cst[B4C_N] = {
    &s_king_donketu_intro_talk_state, &s_intro_talk_end_state, &s_king_donketu_chase_state,
    &s_turn_to_spawn_state, &s_hit_reaction_state, &s_knocked_off_edge_state, &s_first_waypoint_hop_state,
    &s_waypoint_hop_state, &s_leap_to_spawn_state, &s_jump_end_state, &s_edge_wobble_state,
    &s_defeat_fall_state, &s_defeat_cutscene1_state, &s_defeat_cutscene2_state, &s_defeat_cutscene3_state,
    &s_defeat_state
};

/* a console that came (bss: 0 at each load; a new stage here: our player's id) */
#define B4C_HOLD_MEET 300 /* frames his intro waits at most, a console here, till we meet it */
#define B4C_HOLD_SNAP 90  /* ...met, till a snapshot of the authority's (none: ours plays; one seen: we wait for its fight) */
#define B4C_HOLD_CALM 30  /* frames a hold goes on, its reason gone, before it ends (a meeting's gaps: the peers'
                             flags while a session forms, a provisional authority) */
static struct {
    u32 ply;      /* our player's unique_id (another: another stage, all again) */
    u32 broke;    /* the arena's ice broken here, coop_b4_ice_bit's: told to a console that came (sunk, gone) */
    u16 hold;     /* frames his intro waited */
    u8 intro;     /* 1: his intro ours (begun, or let go: never skipped then) */
    u8 seen;      /* 1: the authority's snapshot taken */
    u8 beaten;    /* 1: beaten here (his fall on): told to a console that came */
    u8 trig;      /* the player whose hit beat him, aid + 1 (0: none yet): his mark (the camera rule) */
    u8 told;      /* (the authority) ...told to the member s_b4.gen counts */
    u8 gen;
    u8 calm;      /* frames held since its reason went */
    u8 iced;      /* (the authority) its broken ice told to that member */
} s_b4c;

/* ======== Chief Chilly (daKing_Donketu_c) ======== */
static int coop_b4_cidx(const void *s) {
    int k;
    for (k = 0; k < B4C_N; k++)
        if (s_b4_cst[k] == s)
            return k;
    return -1;
}
/* a state each console plays with its own player (the talks), or the unknown */
static int coop_b4_ctalk(int k) {
    return k < 0 || k == B4C_INTRO || k == B4C_INTRO_END || k >= B4C_CUT1;
}
/* 1: off the edge or at it, from a hit (HP); 2: back from the edge; 3: beaten at the edge */
static int coop_b4_cdec(const void *from, const void *to) {
    if (from == &s_hit_reaction_state && (to == &s_knocked_off_edge_state || to == &s_edge_wobble_state))
        return 1;
    if (from == &s_edge_wobble_state && to == &s_leap_to_spawn_state)
        return 2;
    if (from == &s_edge_wobble_state && to == &s_defeat_fall_state)
        return 3;
    return 0;
}
/* (WP-S's camera rule) his mark: s_b4c.trig, whose cinematic his end is (coop_native/cine.inc: his key
   takes it as it comes out) */
static void coop_b4_cmark(daKing_Donketu_c *k) {
    COOP_ACTOR_CINE(k) = (u8)((COOP_ACTOR_CINE(k) & ~7) | s_b4c.trig);
}
/* the state byte (B4_CSTATE's [1], the snapshot's [10]): its index | hits << 4 | back from the edge << 6;
   beaten (B4C_FALL on: no hits), the player who beat him instead: aid << 4 | 0x80 */
static u8 coop_b4_cbyte(int s, int hits, int back) {
    u32 b = (u32)s | (u32)(back & 1) << 6;
    if (s >= B4C_FALL && s_b4c.trig != 0)
        return (u8)(b | (u32)(s_b4c.trig - 1) << 4 | 0x80);
    return (u8)(b | (u32)(hits & 3) << 4);
}
/* a state byte in: its hits; the player who beat him there (0x80), his mark here */
static u8 coop_b4_cbyte_in(daKing_Donketu_c *k, u32 b) {
    if (!(b & 0x80))
        return (u8)((b >> 4) & 3);
    s_b4c.trig = (u8)(((b >> 4) & 3) + 1);
    coop_b4_cmark(k);
    return 0;
}
static int coop_b4_cset_t(daKing_Donketu_c *k, daKing_Donketu_c::MachineState *p);
/* a state put by an event or a snapshot (not held, its enter played) */
static void coop_b4_cset(daKing_Donketu_c *k, int s) {
    daPly_c *keep = g_closest_player_cache;
    g_closest_player_cache = 0;
    s_b4.bypass = 1;
    coop_b4_cset_t(k, s_b4_cst[s]);
    s_b4.bypass = 0;
    g_closest_player_cache = keep;
}
static void coop_b4_chilly_out(daKing_Donketu_c *k, int code, int kind) {
    u8 arg[8];
    arg[0] = (u8)code;
    arg[1] = (u8)kind; /* (no F: a B4_CHIT 0's age is the link's way, COOP_B4_AGE) */
    arg[2] = (u8)((u16)k->m_prev_angle.y >> 8);
    arg[3] = (u8)((u32)k->m_horz_speed >> 12);
    coop_w_put16(arg + 4, (u32)(k->m_pos.x >> 12));
    coop_w_put16(arg + 6, (u32)(k->m_pos.z >> 12));
    coop_b4_send(s_b4.wid, arg, kind ? 12 : 4);
}
/* (the authority) its decisive change out: the state, the HP, back from the edge, where */
static void coop_b4_cstate_out(daKing_Donketu_c *k, int dec) {
    u8 arg[8];
    int s = coop_b4_cidx(k->m_state);
    if (s < 0)
        return;
    arg[0] = B4_CSTATE;
    arg[1] = coop_b4_cbyte(s, k->m_hits_remaining, dec == 2 ? 1 : k->m_edge_recovered);
    coop_b4_put_xyz(s == B4C_WOBBLE ? &k->m_edge_pos : &k->m_pos, arg + 2);
    coop_b4_send(s_b4.wid, arg, 7);
}
/* chief_chilly_change_state: retail's, and in a session the decisive ones the authority's alone */
static int coop_b4_cset_t(daKing_Donketu_c *k, daKing_Donketu_c::MachineState *p) {
    int dec = 0, r;
    if (!s_b4.bypass && s_w.on && coop_world_wid(k) != COOP_WID_NONE)
        dec = coop_b4_cdec(k->m_state, p);
    if (dec != 0 && !coop_world_am_authority()) {
        B4_ST(11);
        if (dec == 1) { /* (update_hit_reaction took one: the authority's to take; he waits at the edge) */
            k->m_hits_remaining++;
            k->m_horz_speed = 0;
            k->m_speed.x = 0;
            k->m_speed.z = 0;
        } else if (dec == 2) {
            k->m_hits_remaining = 0; /* (update_edge_wobble's 1: the authority's to give) */
        } else if (s_b4.ask == 0) { /* (our player's hit at the edge: the authority's to take) */
            coop_b4_chilly_out(k, B4_CHIT, 1);
            s_b4.ask = 20;
        }
        return 1;
    }
    if (dec == 3) { /* (beaten here, the authority: by our player, unless the B4_CHIT 1 taken names another) */
        if (s_b4c.trig == 0)
            s_b4c.trig = (u8)(coop_world_me() + 1);
        coop_b4_cmark(k);
    }
    /* (landed, his end another player's: its talk theirs; his dead anim, his end at once, our player free) */
    if (p == &s_defeat_cutscene1_state && s_w.on && COOP_CINE_QUIET(k)) {
        (k->*(p->enter))();
        p = &s_defeat_state;
        B4_ST(19);
    }
    k->m_state = p;
    if (coop_b4_cidx(p) >= B4C_FALL) {
        s_b4c.beaten = 1;
        if (!s_w.on) { /* (x95) beaten with no session here: his id kept (coop_b4_shared's in one), for the tell */
            s_b4.wid = coop_world_wid(k);
            s_b4.prof = PROFILE_KING_DONKETU;
        }
    }
    r = p->enter == 0 ? 1 : (k->*(p->enter))();
    if (dec != 0)
        coop_b4_cstate_out(k, dec);
    return r;
}
/* (the talker in his intro) 1: it waits, a console here may be fighting him (the authority's word
   puts him where the fight is: coop_b4_ccatch) */
static int coop_b4_chilly_hold(daPly_c *me) {
    int k, why = 0;
    if (s_b4c.intro)
        return 0;
    if (g_coop_boss_hold) { /* (the arena's own wait, issue #12: no boss talk begins while a player is on its way or the
                               session forms, the same frames on every console) nothing decided yet, nothing counted. A
                               console that came first saw no one here, took his intro for its own and kept it, while the
                               authority picked as the session formed was another (the lowest aid within COOP_WAUTH_TIE
                               frames): his talk on both, his fight begun on one while the other still talked (G12 27/12,
                               2.9 s). Decided as the arena lets go, as Bowser's (coop_b1_no_talk) */
        s_b4c.calm = 0;
        return 1;
    }
    if (me->get_talk_state() == PLAYER_TALK_NONE && (s_b4c.hold < B4C_HOLD_MEET + B4C_HOLD_SNAP || (s_w.on && s_b4c.seen))) {
        if (s_w.on)
            /* met: his intro is the authority's player's alone, unless we are the authority for good (G7a 27/12,
               the coordinator's 18:03, as Bowser's: G12 saw him 1755 apart, 3.0 s, his talk on one console while he
               already ran on another). Here no talk, no camera, no music; his place and his look the authority's
               (coop_b4_chilly_take); his fight at once with its state (coop_b4_ccatch). With no snapshot of his
               there in B4C_HOLD_MEET + B4C_HOLD_SNAP frames (his actor not made there), ours plays as before; one
               seen, we wait for it as long as it takes (WP-B4's review). A pick made before every member's frames
               in the level are known (not coop_world_auth_final yet) holds every console, the authority so far
               too, till it is final: the member longest here is the authority then */
            why = !coop_world_am_authority() || !coop_world_auth_final();
        else if (s_b4c.hold < B4C_HOLD_MEET)
            for (k = 1; k < 4; k++)
                if (coop_is_peer_in_stage(k, SUBLEVEL_EX_WARIO, 0))
                    why = 1;
        if (why)
            s_b4c.calm = 0;
        else if (s_b4c.hold != 0 && !s_b4c.seen && !(s_w.on && coop_world_am_authority()) && s_b4c.calm < B4C_HOLD_CALM) {
            s_b4c.calm++;
            why = 1; /* (held, its reason gone a few frames: a gap while the session forms) */
        }
    }
    if (why) {
        s_b4c.hold++;
        B4_ST(17);
        return 1;
    }
    s_b4c.intro = 1; /* (ours from now: none here, we are the authority, or its intro is not over) */
    return 0;
}
/* (a console that came) his intro not begun here: the authority's state s at once. 1: beaten there,
   his end now (no talk, his key out); 2: the fight's state, the caller puts it; 0: not ours to skip
   (the authority's intro not over, or ours begun) */
static int coop_b4_ccatch(daKing_Donketu_c *k, int s) {
    daPly_c *me = g_players[0];
    if (s_b4c.intro || coop_b4_cidx(k->m_state) != B4C_INTRO || s < B4C_CHASE || s >= B4C_N
        || (me != 0 && me->get_talk_state() != PLAYER_TALK_NONE))
        return 0;
    s_b4c.intro = 1;
    B4_ST(16);
    if (s >= B4C_FALL) {
        coop_b4_cset(k, B4C_DEFEAT);
        return 1;
    }
    Audio::load_and_set_music_layer3(NCS_BGM_BOSS); /* (update_intro_talk_end's, as his intro ends) */
    sound_set_range7();
    return 2;
}
/* handle_hit (from the chase), and our player's doing out: B4_CHIT 0, B4_CBUMP */
static void coop_b4_chilly_hit(daKing_Donketu_c *k) {
    daPly_c *me = g_players[0], *keep = g_closest_player_cache;
    void *s0 = k->m_state;
    s16 c0 = k->m_prev_angle.y;
    u8 ph0 = k->m_phase;
    s32 r;
    if (me != 0 && k->md_cc_ac_pos_c.other_owner == me->unique_id)
        g_closest_player_cache = me; /* (knocked away from its hitter: our player) */
    r = k->handle_hit();
    g_closest_player_cache = keep;
    if (k->m_state == &s_hit_reaction_state && s0 != &s_hit_reaction_state) {
        coop_b4_chilly_out(k, B4_CHIT, 0);
        s_b4.lock = COOP_B4_LOCK;
    } else if (r == 0 && k->m_phase == B4C_BRAKE_AFTER_HIT && ph0 != B4C_BRAKE_AFTER_HIT
               && k->m_prev_angle.y == (s16)(c0 + 0x8000)) {
        coop_b4_chilly_out(k, B4_CBUMP, 0);
        s_b4.lock = COOP_B4_LOCK;
    }
}
/* (chief_chilly.cpp's intro talk and defeat: their closest_player, the player of their three start_talk)
   our own player, always: each console talks with its own, never with a puppet (G7a's guard: its
   start_talk would do nothing, his talk would wait); alone, retail's closest is ours too. The rest of
   his frame as well: the cache is this actor's, before_behavior */
static daPly_c *coop_b4_chilly_talker_h(daKing_Donketu_c *k) {
    if (k->m_state == &s_king_donketu_intro_talk_state && g_players[0] != 0 && coop_b4_chilly_hold(g_players[0]))
        return 0; /* (update_intro_talk waits: no box, no camera, no music) */
    if (g_players[0] != 0) {
        g_closest_player_cache = g_players[0];
        return g_players[0];
    }
    return k->closest_player();
}
/* (his behavior: its handle_hit, while he chases or turns) */
static void coop_b4_chilly_hit_h(daKing_Donketu_c *k) {
    if (s_w.on && coop_world_wid(k) != COOP_WID_NONE)
        coop_b4_chilly_hit(k);
    else
        k->handle_hit();
}
/* (his behavior's end: its update_model_and_shadow) kept for the authority's snapshot (the lab's look:
   alone too) */
static void coop_b4_chilly_post_h(daKing_Donketu_c *k) {
    coop_b4_shared(k);
    B4_DBG(3, coop_b4_cidx(k->m_state));
    B4_DBG(4, k->m_hits_remaining | k->m_edge_recovered << 4 | COOP_ACTOR_CINE(k) << 8);
    k->update_model_and_shadow();
}

/* the snapshot: x, y, z, angle >> 8, course >> 8, speed, speed y, state | hits << 4 | back << 6,
   timer, phase | waypoint << 2 | hops << 5 */
static void coop_b4_chilly_put(const dActor_c *a, u8 *d) {
    daKing_Donketu_c *k = (daKing_Donketu_c *)a;
    int s = coop_b4_cidx(k->m_state), j = k->m_jump_count;
    coop_b4_put_xyz(&k->m_pos, d);
    d[6] = (u8)((u16)k->m_angle.y >> 8);
    d[7] = (u8)((u16)k->m_prev_angle.y >> 8);
    d[8] = coop_b4_s8(k->m_horz_speed >> 12);
    d[9] = coop_b4_s8(k->m_speed.y >> 12);
    d[10] = coop_b4_cbyte(s < 0 ? 15 : s, k->m_hits_remaining, k->m_edge_recovered);
    d[11] = (u8)(k->m_state_timer > 255 ? 255 : k->m_state_timer);
    d[12] = (u8)((k->m_phase & 3) | (k->m_waypoint_cursor & 7) << 2 | (j > 7 ? 7 : j < 0 ? 0 : j) << 5);
}
/* the snapshot's state s put here, with what goes with it (not held, its enter played) */
static void coop_b4_cput(daKing_Donketu_c *k, const u8 *d, int s) {
    k->m_hits_remaining = coop_b4_cbyte_in(k, d[10]);
    k->m_edge_recovered = (u8)((d[10] >> 6) & 1);
    k->m_waypoint_cursor = (u8)((d[12] >> 2) & 7);
    k->m_jump_count = d[12] >> 5;
    coop_b4_get_xyz(d, &k->m_pos);
    k->m_prev_pos = k->m_pos;
    if (s == B4C_WOBBLE)
        k->m_ground_miss_pos = k->m_pos;
    coop_b4_cset(k, s);
    k->m_state_timer = d[11];
    if (s == B4C_CHASE)
        k->m_phase = (u8)(d[12] & 3);
    s_b4.mis = 0;
    B4_ST(3);
}
static void coop_b4_chilly_take(dActor_c *a, const u8 *d, s32 age) {
    daKing_Donketu_c *k = (daKing_Donketu_c *)a;
    int s = d[10] & 15, cur = coop_b4_cidx(k->m_state), r;
    s32 hs = (s32)(s8)d[8] << 12, vy = (s32)(s8)d[9] << 12;
    s16 c = (s16)(d[7] << 8 | 0x80), ang = (s16)(d[6] << 8 | 0x80);
    u8 hits = coop_b4_cbyte_in(k, d[10]); /* (beaten there: his mark here at once) */
    B4_ST(1);
    s_b4c.seen = 1;
    if (cur == B4C_INTRO && (r = coop_b4_ccatch(k, s)) != 0) {
        if (r == 2) { /* (where the fight is, at once: his heading and speed too) */
            coop_b4_cput(k, d, s);
            coop_b4_ease_rest(k, ang, c, hs, vy);
        }
        return;
    }
    if (cur == B4C_INTRO && !s_b4c.intro && s <= B4C_INTRO_END) { /* (his intro held here, the authority's on: where he
                                                                       stands there, his look at its player) */
        coop_b4_get_xyz(d, &k->m_pos);
        k->m_prev_pos = k->m_pos;
        k->m_angle.y = ang;
        k->m_prev_angle.y = c;
        return;
    }
    if (coop_b4_ctalk(cur) || coop_b4_ctalk(s) || cur >= B4C_FALL)
        return; /* (the talks are each console's; beaten here: his own way to the end) */
    if (s_b4.lock) {
        if (s != cur || coop_b4_adiff(k->m_prev_angle.y, c) > 0x2000) {
            B4_ST(15);
            return;
        }
        s_b4.lock = 0;
        B4_ST(13);
    }
    k->m_hits_remaining = hits; /* (his HP: the authority's) */
    if (s != cur) {
        B4_ST(15);
        if (++s_b4.mis < COOP_B4_MIS)
            return;
        coop_b4_cput(k, d, s); /* (its state, after a few: a change we did not see) */
        return;
    }
    s_b4.mis = 0;
    k->m_edge_recovered = (u8)((d[10] >> 6) & 1);
    coop_b4_ease(k, d, c, hs, age);
    coop_b4_ease_rest(k, ang, c, hs, vy);
}
/* an arena ice's bit: B by its spawn index 0-7 (Chief Chilly's 8 waypoints), C 8-15, A 16 */
static int coop_b4_ice_bit(const daObjEwbIce_c *ice) {
    return ice->m_variant == 0 ? 16 : (ice->m_variant == 2 ? 8 : 0) + (ice->m_spawn_index & 7);
}
/* (the authority's tell, its B4_ICE on him) the pieces sunk there and gone: here as well, at once
   (a piece still sinking there has its own B4_ICE; the arena, A, never goes) */
static void coop_b4_ice_gone(u32 m) {
    dActor_c *a;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        daObjEwbIce_c *ice = (daObjEwbIce_c *)a;
        int bit;
        if ((a->actor_id_value != PROFILE_EWB_ICE_B && a->actor_id_value != PROFILE_EWB_ICE_C)
            || ice->m_state != &s_ewb_ice_report_state || !((m >> (bit = coop_b4_ice_bit(ice))) & 1))
            continue;
        s_b4c.broke |= 1u << bit;
        a->mark_for_destruction();
        B4_ST(10);
    }
}
/* Chief Chilly's event: another console's answer, a hit at the edge (the authority), its ruling
   (no switch: its table would be .rodata, resident) */
static void coop_b4_chilly_in(daKing_Donketu_c *k, const CoopWorldEv *e) {
    int cur = coop_b4_cidx(k->m_state), s, r, hits;
    s16 c = (s16)(e->arg[2] << 8 | 0x80);
    s32 now, d;
    FxVec3 p;
    if (e->arg[0] == B4_ICE) {
        coop_b4_ice_gone((u32)e->arg[1] | (u32)e->arg[2] << 8 | (u32)e->arg[3] << 16);
        return;
    }
    if (e->arg[0] == B4_CSTATE) {
        s = e->arg[1] & 15;
        hits = coop_b4_cbyte_in(k, e->arg[1]); /* (beaten there: his mark here, before his end) */
        r = cur == B4C_INTRO ? coop_b4_ccatch(k, s) : 0; /* (a console that came: his intro skipped) */
        if (r == 1) { /* (beaten there: his end) */
            B4_ST(8);
            return;
        }
        if (r == 0 && (s >= B4C_N || coop_b4_ctalk(cur) || cur == s || cur >= B4C_FALL)) {
            B4_ST(6); /* (his talk first here: the snapshots after; his fall on here, his own end: the tell's
                         B4C_DEFEAT has no place, it put him at the origin) */
            return;
        }
        k->m_hits_remaining = hits;
        k->m_edge_recovered = (u8)((e->arg[1] >> 6) & 1);
        coop_b4_get_xyz(e->arg + 2, &p);
        k->m_pos = p;
        k->m_prev_pos = p;
        if (s == B4C_WOBBLE)
            k->m_ground_miss_pos = p;
        coop_b4_cset(k, s);
        s_b4.lock = 0;
        s_b4.mis = 0;
        B4_ST(8);
        return;
    }
    if (e->arg[0] == B4_CHIT) {
        if (e->arg[1] & 1) { /* (a hit at the edge: beaten if he still is there, the authority says) */
            if (coop_world_am_authority() && cur == B4C_WOBBLE) {
                play_bank3_sound_at_position(0x16b, &k->m_cam_space_pos);
                s_b4c.trig = (u8)(e->from + 1); /* (its player beat him: his end its cinematic) */
                coop_b4_cset_t(k, &s_defeat_fall_state);
                B4_ST(5);
            } else {
                B4_ST(6);
            }
            return;
        }
        if ((cur != B4C_CHASE && cur != B4C_TURN) || k->m_hit_cooldown != 0) {
            B4_ST(6); /* (retail's: hit only while he chases or turns, not twice in 16 frames) */
            return;
        }
        k->m_hit_cooldown = 16;
        play_bank3_sound_at_position(0x16b, &k->m_cam_space_pos);
        k->spawn_hit_particles(k);
        coop_b4_cset(k, B4C_HIT);
        d = coop_b4_slide((s32)e->arg[3] << 12, FX32_ONE, COOP_B4_AGE, &now);
        coop_b4_put_at(k, coop_b4_g16(e->arg + 4) << 12 | 0x800, coop_b4_g16(e->arg + 6) << 12 | 0x800, c, d);
        k->m_prev_angle.y = c;
        k->m_horz_speed = now;
    } else if (e->arg[0] == B4_CBUMP) {
        daPly_c *h = coop_world_player(e->from);
        if (h != 0) /* (its player was hurt there, whatever ours does here: handle_hit's burst, at its copy) */
            ParticleFx::EffectSystem::new_simple(PTCL_CHIEF_CHILLY_HIT_PLAYER, h->m_pos.x, h->m_pos.y, h->m_pos.z);
        if (cur != B4C_CHASE && cur != B4C_TURN) {
            B4_ST(6);
            return;
        }
        k->m_prev_angle.y = c;
        play_bank3_sound_at_position(0x16a, &k->m_cam_space_pos);
        coop_b4_cset(k, B4C_CHASE);
        k->m_blend_anm_model.set_anim(*(BCAFile *)g_king_ice_donketu_hit_animation_file.file_ptr, 4,
                                      ANIM_PLAY_ONCE, FX32_ONE, 0);
        k->m_blend_anm_model.speed = FX32_ONE;
        k->m_phase = B4C_BRAKE_AFTER_HIT;
        k->m_state_param = FX32_CONST(2);
        k->m_state_timer = 30;
    } else {
        return;
    }
    s_b4.mis = 0;
    B4_ST(5);
}

/* ======== the arena's ice (daObjEwbIce_c) ======== */
static void coop_b4_ice_break(daObjEwbIce_c *ice) {
    int bit = coop_b4_ice_bit(ice);
    s_b4c.broke |= 1u << bit;
    if (ice->m_variant != 0)
        ice->set_state(&s_ewb_ice_sink_state);
    else
        ice->set_state(&s_ewb_ice_arena_state);
    B4_DBGOR(7, 1 << bit);
}
/* (chilly_arena_ice.cpp's on_stood_on: its set_state) Chief Chilly landed on this piece: it breaks where
   the level authority decides (B4_ICE out), the others on its event */
static int coop_b4_ice_break_h(daObjEwbIce_c *ice, DaObjEwbIceState *st) {
    CoopWid w = s_w.on ? coop_world_wid(ice) : COOP_WID_NONE;
    u8 arg[8];
    (void)st; /* (the same as coop_b4_ice_break's: the sink, or the arena's fall for A) */
    if (w != COOP_WID_NONE && !coop_world_am_authority()) {
        B4_ST(11); /* (the authority's ice: its B4_ICE) */
        return 1;
    }
    coop_b4_ice_break(ice);
    if (w != COOP_WID_NONE) {
        MI_CpuClear8(arg, sizeof(arg));
        arg[0] = B4_ICE;
        coop_b4_send(w, arg, 9);
    }
    return 1;
}
static void coop_b4_ice_event(dActor_c *a, const CoopWorldEv *e) {
    daObjEwbIce_c *ice = (daObjEwbIce_c *)a;
    if (e->type != COOP_WEV_CLASS || e->arg[0] != B4_ICE || ice->m_state != &s_ewb_ice_report_state)
        return;
    coop_b4_ice_break(ice);
    B4_ST(10);
}

/* Chief Chilly's class event: another console's answer, the authority's ruling */
static void coop_b4_chilly_event(dActor_c *a, const CoopWorldEv *e) {
    if (e->type != COOP_WEV_CLASS)
        return;
    s_b4.hot = COOP_B4_HOT;
    coop_b4_chilly_in((daKing_Donketu_c *)a, e);
}
/* (the authority, s_b4.tell: a member came a second ago) Chief Chilly beaten here (B4_CSTATE, his
   end: what a console that came after his fall plays), the arena's ice that broke, its event again
   (where it broke already, it finds nothing to do). 1: the queue was full, the rest next frame */
static u8 s_b4_ice_gen, s_b4_ice_told; /* (bss: 0 at each load) the member it is for, the events out */
static int coop_b4_tell_ice(void) {
    dActor_c *a;
    u8 arg[8];
    int n = 0;
    u32 live = 0;
    if (s_b4_ice_gen != s_b4.gen) {
        s_b4_ice_gen = s_b4.gen;
        s_b4_ice_told = 0;
        s_b4c.told = 0;
        s_b4c.iced = 0;
    }
    if (s_b4c.beaten && !s_b4c.told && s_b4.wid != COOP_WID_NONE && s_b4.prof == PROFILE_KING_DONKETU) {
        MI_CpuClear8(arg, sizeof(arg));
        arg[0] = B4_CSTATE;
        arg[1] = coop_b4_cbyte(B4C_DEFEAT, 0, 0); /* (who beat him too: his end that player's cinematic there) */
        if (!coop_b4_send(s_b4.wid, arg, 7))
            return 1;
        s_b4c.told = 1;
    }
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        CoopWid w;
        if ((a->actor_id_value != PROFILE_EWB_ICE_A && a->actor_id_value != PROFILE_EWB_ICE_B
             && a->actor_id_value != PROFILE_EWB_ICE_C)
            || ((daObjEwbIce_c *)a)->m_state == &s_ewb_ice_report_state)
            continue;
        live |= 1u << coop_b4_ice_bit((daObjEwbIce_c *)a); /* (broken, still here: sinking, 400 frames) */
        w = coop_world_wid(a);
        if (w == COOP_WID_NONE || n++ < s_b4_ice_told)
            continue;
        MI_CpuClear8(arg, sizeof(arg));
        arg[0] = B4_ICE;
        if (!coop_b4_send(w, arg, 9))
            return 1;
        s_b4_ice_told++;
    }
    live = s_b4c.broke & ~live; /* (the pieces sunk here and gone: no actor above to send theirs; one still
                                    sinking sinks there too, from its own B4_ICE, not gone at once: WP-B4) */
    if (live != 0 && !s_b4c.iced && s_b4.wid != COOP_WID_NONE && s_b4.prof == PROFILE_KING_DONKETU) {
        MI_CpuClear8(arg, sizeof(arg));
        arg[0] = B4_ICE;
        arg[1] = (u8)live;
        arg[2] = (u8)(live >> 8);
        arg[3] = (u8)(live >> 16);
        if (!coop_b4_send(s_b4.wid, arg, 9))
            return 1;
        s_b4c.iced = 1;
    }
    s_b4_ice_told = 0;
    return 0;
}

/* their classes: the level authority's (Chief Chilly: his snapshot first in its record, this
   level's frame), the ice's events */
static CoopWorldClass s_b4_ex_cls[4] = {
    {PROFILE_KING_DONKETU, COOP_B4_CSNAP, COOP_WCF_ALWAYS, coop_b4_chilly_put, coop_b4_chilly_take, coop_b4_chilly_event, coop_b4_want},
    {PROFILE_EWB_ICE_A, 0, 0, 0, 0, coop_b4_ice_event, 0},
    {PROFILE_EWB_ICE_B, 0, 0, 0, 0, coop_b4_ice_event, 0},
    {PROFILE_EWB_ICE_C, 0, 0, 0, 0, coop_b4_ice_event, 0},
};
static const CoopWorldClass *coop_lv49_b4_cls(u16 profile) {
    int k;
    for (k = 0; k < 4; k++)
        if (s_b4_ex_cls[k].profile == profile)
            return &s_b4_ex_cls[k];
    return 0;
}
/* each frame, after w_b4.inc's (its countdowns): a new stage here, what to tell a console that came,
   Chief Chilly's snapshot */
static void coop_lv49_b4_frame(void) {
    dActor_c *a;
    u8 d[COOP_WSNAP_MAX];
    if (g_players[0] != 0 && g_players[0]->unique_id != s_b4c.ply) { /* (a new stage in this overlay: all again) */
        MI_CpuClear8(&s_b4c, sizeof(s_b4c));
        s_b4c.ply = g_players[0]->unique_id;
    }
    if (s_b4.tell != 0 && (!s_w.on || !coop_world_am_authority() || !coop_b4_tell_ice()))
        s_b4.tell = 0;
    a = coop_b4_snap_due();
    if (a == 0 || a->actor_id_value != PROFILE_KING_DONKETU)
        return;
    coop_b4_chilly_put(a, d);
    coop_b4_snap_out(d, COOP_B4_CSNAP);
}
CoopLvPkg coop_lv49_b4 = {COOP_LV_MAGIC, SUBLEVEL_EX_WARIO, {0, 0, 0}, coop_lv49_b4_cls, coop_lv49_b4_frame, 0, 0, 0, 0, 0};

/* the ARM entry points of chief_chilly.cpp and chilly_arena_ice.cpp (OV073, ARM: their calls and asm b
   land here), on to the Thumb bodies */
#pragma push /* (HOOKS.md thumb: an ARM zone, the state before it back after) */
#pragma thumb off
#pragma dont_inline on
extern "C" daPly_c *coop_b4_chilly_talker_a(daKing_Donketu_c *k) { return coop_b4_chilly_talker_h(k); }
extern "C" void coop_b4_chilly_hit_a(daKing_Donketu_c *k) { coop_b4_chilly_hit_h(k); }
extern "C" void coop_b4_chilly_post_a(daKing_Donketu_c *k) { coop_b4_chilly_post_h(k); }
extern "C" int coop_b4_chilly_change(daKing_Donketu_c *k, daKing_Donketu_c::MachineState *p) { return coop_b4_cset_t(k, p); }
extern "C" int coop_b4_ice_break_a(daObjEwbIce_c *ice, DaObjEwbIceState *st) { return coop_b4_ice_break_h(ice, st); }
#pragma dont_inline reset
#pragma pop
#pragma section coop_lv49 end
