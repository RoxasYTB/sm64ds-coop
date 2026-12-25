/* WP-B4, level 49's alone (SUBLEVEL_EX_WARIO, Chief Chilly's arena): Chief Chilly and the arena's
   ice, their code and data in that level's overlay (OV057: #pragma section coop_lv49, CORE-API.md
   section 10), no resident byte. Reached only while it is loaded: through its CoopLvPkg (their
   classes, its frame) and the calls of chief_chilly.cpp and chilly_arena_ice.cpp (OV073, the
   actor bank of that level alone). It calls the resident part (w_b4.inc) freely. Nothing const
   here (CodeWarrior's .rodata is resident). */
extern CoopLvPkg coop_lv49_b4;
#pragma define_section coop_lv49 ".coop_lv49" ".coop_lv49_bss" RWX
#pragma section coop_lv49 begin
/* Chief Chilly's states, by index (the snapshot's) */
static daKing_Donketu_c::MachineState *s_b4_cst[B4C_N] = {
    &s_king_donketu_intro_talk_state, &s_intro_talk_end_state, &s_king_donketu_chase_state,
    &s_turn_to_spawn_state, &s_hit_reaction_state, &s_knocked_off_edge_state, &s_first_waypoint_hop_state,
    &s_waypoint_hop_state, &s_leap_to_spawn_state, &s_jump_end_state, &s_edge_wobble_state,
    &s_defeat_fall_state, &s_defeat_cutscene1_state, &s_defeat_cutscene2_state, &s_defeat_cutscene3_state,
    &s_defeat_state
};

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
    arg[1] = (u8)(kind | (u32)(s_w.s.F & 0x7f) << 1);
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
    arg[1] = (u8)(s | (k->m_hits_remaining & 3) << 4 | (dec == 2 ? 1 : k->m_edge_recovered & 1) << 6);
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
    k->m_state = p;
    r = p->enter == 0 ? 1 : (k->*(p->enter))();
    if (dec != 0)
        coop_b4_cstate_out(k, dec);
    return r;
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
/* (chief_chilly.cpp's intro talk and defeat: their closest_player) in a session, our own player: each
   console talks with its own (the rest of his frame too: the cache is this actor's, before_behavior) */
static daPly_c *coop_b4_chilly_talker_h(daKing_Donketu_c *k) {
    if (s_w.on && coop_world_wid(k) != COOP_WID_NONE && g_players[0] != 0) {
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
/* (his behavior's end: its update_model_and_shadow) kept for the authority's snapshot */
static void coop_b4_chilly_post_h(daKing_Donketu_c *k) {
    if (coop_b4_shared(k)) {
        B4_DBG(3, coop_b4_cidx(k->m_state));
        B4_DBG(4, k->m_hits_remaining | k->m_edge_recovered << 4);
    }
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
    d[10] = (u8)((s < 0 ? 15 : s) | (k->m_hits_remaining & 3) << 4 | (k->m_edge_recovered & 1) << 6);
    d[11] = (u8)(k->m_state_timer > 255 ? 255 : k->m_state_timer);
    d[12] = (u8)((k->m_phase & 3) | (k->m_waypoint_cursor & 7) << 2 | (j > 7 ? 7 : j < 0 ? 0 : j) << 5);
}
static void coop_b4_chilly_take(dActor_c *a, const u8 *d, s32 age) {
    daKing_Donketu_c *k = (daKing_Donketu_c *)a;
    int s = d[10] & 15, cur = coop_b4_cidx(k->m_state);
    s32 hs = (s32)(s8)d[8] << 12, vy = (s32)(s8)d[9] << 12;
    s16 c = (s16)(d[7] << 8 | 0x80), ang = (s16)(d[6] << 8 | 0x80);
    B4_ST(1);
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
    k->m_hits_remaining = (u8)((d[10] >> 4) & 3); /* (his HP: the authority's) */
    if (s != cur) {
        B4_ST(15);
        if (++s_b4.mis < COOP_B4_MIS)
            return;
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
        return;
    }
    s_b4.mis = 0;
    k->m_edge_recovered = (u8)((d[10] >> 6) & 1);
    coop_b4_ease(k, d, c, hs, age);
    coop_b4_ease_rest(k, ang, c, hs, vy);
}
/* Chief Chilly's event: another console's answer, a hit at the edge (the authority), its ruling */
static void coop_b4_chilly_in(daKing_Donketu_c *k, const CoopWorldEv *e) {
    int cur = coop_b4_cidx(k->m_state), s;
    s16 c = (s16)(e->arg[2] << 8 | 0x80);
    s32 now, d;
    FxVec3 p;
    switch (e->arg[0]) {
    case B4_CHIT:
        if (e->arg[1] & 1) { /* (a hit at the edge: beaten if he still is there, the authority says) */
            if (coop_world_am_authority() && cur == B4C_WOBBLE) {
                play_bank3_sound_at_position(0x16b, &k->m_cam_space_pos);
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
        d = coop_b4_slide((s32)e->arg[3] << 12, FX32_ONE, coop_b4_age(e->arg[1] >> 1) - 1, &now);
        coop_b4_put_at(k, coop_b4_g16(e->arg + 4) << 12 | 0x800, coop_b4_g16(e->arg + 6) << 12 | 0x800, c, d);
        k->m_prev_angle.y = c;
        k->m_horz_speed = now;
        break;
    case B4_CBUMP:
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
        break;
    case B4_CSTATE:
        s = e->arg[1] & 15;
        if (s >= B4C_N || coop_b4_ctalk(cur) || cur == s || (cur >= B4C_FALL && s < B4C_FALL)) {
            B4_ST(6); /* (his talk first here: the snapshots after) */
            return;
        }
        k->m_hits_remaining = (u8)((e->arg[1] >> 4) & 3);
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
    default:
        return;
    }
    s_b4.mis = 0;
    B4_ST(5);
}

/* ======== the arena's ice (daObjEwbIce_c) ======== */
static void coop_b4_ice_break(daObjEwbIce_c *ice) {
    int bit = ice->m_variant == 0 ? 16 : (ice->m_variant == 2 ? 8 : 0) + (ice->m_spawn_index & 7);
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
/* (the authority, s_b4.tell: a member came a second ago) the arena's ice that broke, its event again
   (where it broke already, it finds nothing to do). 1: the queue was full, the rest next frame */
static u8 s_b4_ice_gen, s_b4_ice_told; /* (bss: 0 at each load) the member it is for, the events out */
static int coop_b4_tell_ice(void) {
    dActor_c *a;
    u8 arg[8];
    int n = 0;
    if (s_b4_ice_gen != s_b4.gen) {
        s_b4_ice_gen = s_b4.gen;
        s_b4_ice_told = 0;
    }
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        CoopWid w;
        if ((a->actor_id_value != PROFILE_EWB_ICE_A && a->actor_id_value != PROFILE_EWB_ICE_B
             && a->actor_id_value != PROFILE_EWB_ICE_C)
            || ((daObjEwbIce_c *)a)->m_state == &s_ewb_ice_report_state)
            continue;
        w = coop_world_wid(a);
        if (w == COOP_WID_NONE || n++ < s_b4_ice_told)
            continue;
        MI_CpuClear8(arg, sizeof(arg));
        arg[0] = B4_ICE;
        if (!coop_b4_send(w, arg, 9))
            return 1;
        s_b4_ice_told++;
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
static const CoopWorldClass *coop_lv49_cls(u16 profile) {
    int k;
    for (k = 0; k < 4; k++)
        if (s_b4_ex_cls[k].profile == profile)
            return &s_b4_ex_cls[k];
    return 0;
}
/* each frame, after w_b4.inc's (its countdowns): the ice to tell, Chief Chilly's snapshot */
static void coop_lv49_frame(void) {
    dActor_c *a;
    u8 d[COOP_WSNAP_MAX];
    if (s_b4.tell != 0 && (!s_w.on || !coop_world_am_authority() || !coop_b4_tell_ice()))
        s_b4.tell = 0;
    a = coop_b4_snap_due();
    if (a == 0 || a->actor_id_value != PROFILE_KING_DONKETU)
        return;
    coop_b4_chilly_put(a, d);
    coop_b4_snap_out(d, COOP_B4_CSNAP);
}
CoopLvPkg coop_lv49_b4 = {COOP_LV_MAGIC, SUBLEVEL_EX_WARIO, {0, 0, 0}, coop_lv49_cls, coop_lv49_frame, 0, 0, 0, 0, 0};

/* the ARM entry points of chief_chilly.cpp and chilly_arena_ice.cpp (OV073, ARM: their calls and asm b
   land here), on to the Thumb bodies */
#pragma thumb off
#pragma dont_inline on
extern "C" daPly_c *coop_b4_chilly_talker_a(daKing_Donketu_c *k) { return coop_b4_chilly_talker_h(k); }
extern "C" void coop_b4_chilly_hit_a(daKing_Donketu_c *k) { coop_b4_chilly_hit_h(k); }
extern "C" void coop_b4_chilly_post_a(daKing_Donketu_c *k) { coop_b4_chilly_post_h(k); }
extern "C" int coop_b4_chilly_change(daKing_Donketu_c *k, daKing_Donketu_c::MachineState *p) { return coop_b4_cset_t(k, p); }
extern "C" int coop_b4_ice_break_a(daObjEwbIce_c *ice, DaObjEwbIceState *st) { return coop_b4_ice_break_h(ice, st); }
#pragma dont_inline reset
#pragma thumb on
#pragma section coop_lv49 end
