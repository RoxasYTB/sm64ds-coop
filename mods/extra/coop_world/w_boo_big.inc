/* coop_world/w_boo_big.inc (WP-B3): Big Boo's and King Boo's class (BOSS_TERESA), in the overlay of each level
   that has them: Big Boo's Haunt (its three Big Boos), King Boo's arena (King Boo: B3_WITH_KING 1 there only).
   w_boo.inc includes it in each one's section, after w_boo_word.inc; B3P(name) names its functions for that
   section (nothing const: CORE-API.md §10).
   - The level authority decides it (ALWAYS): its place while it moves, its state and hit points (d[9]:
     hp | state << 2; King Boo's: + his side of the mirror, + his relocation's second half). The lowest hit
     points hold (a hit the authority took and we did not).
   - Its defeat on any console is everyone's (B3_KEY_BIG_DOWN, one way): out from its level's frame (right
     after the core's, before the stage: its defeat lasts, its death anim first), in by its event: its last
     hit played here, or (its fight over before we came) what it leaves, at once.
   - King Boo: the authority's leads, ours follows its phase (below). */
static int B3P(big_moves)(const daTrs_c *t, int st) {
#if B3_WITH_KING
    if (t->m_variant == B3_KING)
        return st == B3_BIG_CHASE || st == B3_KING_ATTACK;
#endif
    return st == B3_BIG_CHASE || st == B3_BIG_APPROACH;
}
static int B3P(big_want)(const dActor_c *a) {
    const daTrs_c *t = (const daTrs_c *)a;
    return t->m_variant >= B3_BIG_FIRST && t->m_state != B3_TRS_INACTIVE && !B3P(down)(t);
}
static void B3P(big_put)(const dActor_c *a, u8 *d) {
    const daTrs_c *t = (const daTrs_c *)a;
    coop_world_put_pos(a, d);
    d[9] = (u8)((t->m_hit_points & 3) | (t->m_state & 15) << 2);
#if B3_WITH_KING
    if (t->m_boo_flags.mirrored)
        d[9] |= B3_D9_MIRRORED;
    if (t->m_state == B3_KING_RELOCATE && t->m_target_opacity != 0)
        d[9] |= B3_D9_BACK;
#endif
}

#if B3_WITH_KING
/* ---- King Boo (variant 15) ----
   The authority's King Boo leads; ours follows its phase. While a session runs ours attacks and relocates
   only as the authority's does (their timers held here: B3P(king_frame)); it goes when the authority's goes
   and comes back where the authority's came back (unseen till then); its side of the mirror, its place and
   its hit points are the authority's. The camera rule (user 26/12, WP-S's COOP_ACTOR_CINE): a cinematic is
   its trigger's alone, the others keep their camera and controls and see what it does. His intro: the first
   console whose own player comes to him and begins its talk (G7a: start_talk on a puppet does nothing, so a
   puppet that walked in first is not its talker here) says so (B3_KEY_KING_TALK); a console whose talk has
   not begun then has his intro quiet (its trigger's puppet his talker: no talk, no camera, no box) till his
   fight begins (B3_KEY_KING_IN, or the authority's past its intro): skipped, as for a member who came in
   the middle of the fight. His defeat (his camera, his talk, his key's fall): his last hitter's console's
   (cc.inc names it, B3_KEY_BIG_DOWN's arg[2] too), with our player his nearest there (COOP_CINE_NEAR on its
   own console, cine.inc); elsewhere his talk waits, unseen (that player's puppet his nearest: its start_talk
   does nothing), till it ends there (B3_KEY_KING_OVER, that player gone, or B3_KING_TALK_MAX frames), and the
   key falls then, as there (QA l37: 0.8 to 1.4 s before when it ended at once). Its key: below (B3P(king_key)). */
static u8 B3P(kd9), B3P(kok), B3P(key_sent), B3P(key_by), B3P(kdown); /* the authority's last d[9]; 1: one came;
                       key: ours out; 1 + the aid who took it; his defeat: its player, aid + 1 (bss: 0 at each entry) */
static void B3P(king_shrink)(daTrs_c *t, int hp) { /* its hit points the authority's (update_key_boo_hit's shrink) */
    if (hp > 0 && hp < t->m_hit_points) {
        t->m_clsn_scale -= (s32)(t->m_hit_points - hp) * B3_HIT_SHRINK;
        t->m_hit_points = (u8)hp;
        B3ST(14);
    }
}
static void B3P(king_at)(daTrs_c *t, const u8 *d) { /* the authority's place, side and facing, at once */
    t->m_pos.x = (s32)(s16)coop_w_get16(d) << 12;
    t->m_pos.y = (s32)(s16)coop_w_get16(d + 2) << 12;
    t->m_pos.z = (s32)(s16)coop_w_get16(d + 4) << 12;
    t->m_angle.y = t->m_prev_angle.y = (s16)coop_w_get16(d + 6);
    t->m_boo_flags.mirrored = (d[9] & B3_D9_MIRRORED) != 0;
}
/* its intro over (update_key_boo_intro's last step), no talk, no box: its fight from now (d: the authority's) */
static void B3P(king_skip)(daTrs_c *t, const u8 *d) {
    COOP_ACTOR_CINE(t) = 0; /* (his intro's player done: his fight's hits name theirs, cc.inc) */
    t->m_state = B3_KING_CHASE;
    t->m_sub_state = 0;
    t->m_state_timer = 0;
    t->m_opacity = t->m_target_opacity = B3_OPACITY_FULL;
    t->m_boo_flags.visible = 1;
    t->md_cc_ac_pos_c.flags &= ~DCC_DISABLED;
    t->m_attack_timer = B3_KING_ATTACK_FRAMES; /* (no random draw here: its jitter's middle) */
    t->m_next_relocate_timer = B3_KING_RELOCATE_FRAMES;
    if (d != 0) {
        B3P(king_at)(t, d);
        B3P(king_shrink)(t, d[9] & 3);
    }
    Audio::load_and_set_music_layer3(B3_BGM_BOSS);
    sound_set_range6();
    B3ST(9);
}
/* it goes (update_key_boo_chase's relocation start): its fade at retail's step, 30 frames on, as the authority's,
   a link's delay behind it (B3_KING_HOLD here faded it at once, about 1 s before the authority's: his vanish
   effects on one screen 1.2 s, G12 on l47lean, B3's k3 05:33:27); B3P(king_frame)'s hold keeps it gone after */
static void B3P(king_out)(daTrs_c *t) {
    t->m_state = B3_KING_RELOCATE;
    t->m_state_timer = 0;
    t->md_cc_ac_pos_c.flags |= DCC_DISABLED;
    t->m_target_opacity = 0;
    t->m_horz_speed = 0;
    t->stop();
    t->m_relocate_timer = B3_KING_OUT_FRAMES;
    play_bank3_sound_at_position(B3_SE_KING_WARP_IN, &t->m_cam_space_pos);
}
/* (the snapshot's first step for King Boo) 1: its place and points as a Big Boo's next */
static int B3P(king_take)(daTrs_c *t, const u8 *d, int st) {
    int ours = t->m_state;
    B3P(kd9) = d[9];
    B3P(kok) = 1;
    if (st == B3_TRS_INACTIVE || st == B3_KING_INTRO || st == B3_KING_TALK || ours == B3_TRS_INACTIVE)
        return 0; /* (his intro there, or his defeat's talk: each its own; ours not set up yet: next frame) */
    if (ours == B3_KING_INTRO && t->m_sub_state < B3_KING_TALKING) {
        B3P(king_skip)(t, d); /* (the fight begun there: a member who came, or our intro waiting) */
        return 0;
    }
    if (ours == B3_KING_INTRO || ours == B3_KING_TALK)
        return 0; /* (a talk with our player here: its end comes as alone) */
    if (ours == B3_KING_RELOCATE) {
        if (t->m_target_opacity == 0 && t->m_opacity == 0 && (st != B3_KING_RELOCATE || (d[9] & B3_D9_BACK))) {
            B3P(king_at)(t, d); /* (unseen: where the authority's came back, update_key_boo_relocate's next step) */
            t->m_target_opacity = B3_OPACITY_FULL;
            t->m_particle0 = t->m_particle1 = 0;
            t->m_relocate_timer = B3_KING_WARP_FRAMES;
            play_bank3_sound_at_position(B3_SE_KING_WARP_OUT, &t->m_cam_space_pos);
        }
        return 0;
    }
    if (st == B3_KING_RELOCATE && !(d[9] & B3_D9_BACK) && B3P(big_moves)(t, ours)) {
        B3P(king_shrink)(t, d[9] & 3);
        B3P(king_out)(t); /* (the authority's went: ours with it) */
        return 0;
    }
    if (st == B3_KING_ATTACK && ours == B3_KING_CHASE)
        t->m_attack_timer = 0; /* (its attack at its next update, as there) */
    if (B3P(big_moves)(t, ours) && B3P(big_moves)(t, st) && t->m_boo_flags.mirrored != ((d[9] & B3_D9_MIRRORED) != 0))
        t->m_boo_flags.mirrored ^= 1; /* (the other side of the mirror: its place follows) */
    return 1;
}
/* his intro's place out, once WAIT_MIRROR_FADE has set it by our talker (a quiet console's King Boo waits at
   INTRO_STEP_START_TALK where he was: 398 from ours for his intro's 4 s, G12 on l42lean k1 and k2; then his fight
   began at the authority's place, ours sliding there if the authority was quiet) */
static int B3P(king_at_send)(const daTrs_c *t) {
    CoopWorldEv e;
    u16 x = (u16)(t->m_pos.x >> 12), z = (u16)(t->m_pos.z >> 12);
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_STATE;
    e.wid = coop_world_wid(t);
    e.arg[0] = B3_KEY_KING_AT;
    e.arg[1] = (u8)x;
    e.arg[2] = (u8)(x >> 8);
    e.arg[3] = (u8)z;
    e.arg[4] = (u8)(z >> 8);
    return e.wid == COOP_WID_NONE || coop_world_send(&e);
}
/* (its level's frame, before its update) */
static void B3P(king_frame)(daTrs_c *t) {
    daPly_c *me = g_players[0], *p;
    int st = (B3P(kd9) >> 2) & 15, c = COOP_ACTOR_CINE(t) & 7;
    if ((B3F(t) & B3F_SKIP) && t->m_state == B3_KING_INTRO) {
        B3F(t) &= ~B3F_SKIP; /* (a member's fight begun while ours was being set up) */
        if (t->m_sub_state < B3_KING_TALKING)
            B3P(king_skip)(t, 0);
    }
    if (t->m_state != B3_TRS_INACTIVE && t->m_state != B3_KING_INTRO && !(B3F(t) & B3F_INTRO) &&
        B3P(send)(coop_world_wid(t), B3_KEY_KING_IN, (u8)coop_world_me(), 0))
        B3F(t) |= B3F_INTRO; /* (its intro over here: for those whose intro waits) */
    if (t->m_state == B3_KING_INTRO) {
        p = c != 0 ? coop_world_player(c - 1) : me; /* his intro's talker: ours, or (a member's talk begun) its puppet */
        if (p == 0) {
            COOP_ACTOR_CINE(t) = 0; /* (its trigger gone before his fight: our own intro) */
            p = me;
        }
        if ((t->m_sub_state == B3_KING_INTRO_WAIT || t->m_sub_state == B3_KING_INTRO_TALK) && p != 0 && t->m_talk_player != p)
            t->m_talk_player = p; /* (ours when it comes, a puppet in first or not; its puppet's start_talk does nothing) */
        if (t->m_sub_state >= B3_KING_TALKING && !COOP_CINE_QUIET(t) && !(B3F(t) & B3F_TALK) &&
            B3P(send)(coop_world_wid(t), B3_KEY_KING_TALK, (u8)coop_world_me(), 0))
            B3F(t) |= B3F_TALK; /* (our talk begun: his intro ours, the others' quiet) */
        if (t->m_sub_state >= B3_KING_PLACED && !COOP_CINE_QUIET(t) && !(B3F(t) & B3F_AT) && B3P(king_at_send)(t))
            B3F(t) |= B3F_AT; /* (his place by our talker: the quiet ones' his there too, unseen) */
    }
    if (B3P(down)(t) || (t->m_state == B3_BIG_HIT && t->m_hit_points == 1 && t->m_state_timer == 0)) {
        /* (and his last hit's start, before his update takes its point: his death flies where his nearest faces at
            its step 0, update_during_death, so his last hitter his nearest from there, NEAR, its way one on every
            console and its end one place: his defeat's ghosts (147, 148) and his key from it. Each console's own
            nearest put them apart: 147 on one screen alone 1.0 to 1.7 s, his key 100 to 200 apart in its fall,
            QA's kb2h and kb2w on l48lean, 06:3x) */
        if (B3P(kdown) == 0) /* (whose, as his defeat began here, its aid + 1: kept, a member's body meeting him since
                                names that member, cc.inc, and our own attack clears it, not his defeat's player) */
            B3P(kdown) = (u8)(COOP_CINE_QUIET(t) ? (COOP_ACTOR_CINE(t) & 7) : coop_world_me() + 1);
        if (B3P(kdown) == coop_world_me() + 1)
            COOP_ACTOR_CINE(t) = (u8)((coop_world_me() + 1) | COOP_CINE_NEAR); /* (his defeat ours: in his update our
                                    player his nearest, his death camera and his talk ours even with a puppet nearer) */
        else
            COOP_ACTOR_CINE(t) = (u8)((COOP_ACTOR_CINE(t) & ~7) | B3P(kdown) | COOP_CINE_NEAR); /* (another's: his talk
                                    not here even once our punch on him dying has cleared it, its HOLD kept; in his
                                    update that player his nearest, its puppet here: its start_talk does nothing) */
        if (t->m_state == B3_KING_DEFEATED && !(B3F(t) & B3F_OVER) &&
            B3P(send)(coop_world_wid(t), B3_KEY_KING_OVER, (u8)coop_world_me(), 0))
            B3F(t) |= B3F_OVER; /* (his talk over here: the others' ends, their keys fall with ours) */
    }
    if (t->m_state == B3_KING_TALK && t->m_sub_state == 0 && COOP_CINE_QUIET(t) &&
        ((B3F(t) & B3F_OVER) || coop_world_player(B3P(kdown) - 1) == 0 || t->m_state_timer >= B3_KING_TALK_MAX)) {
        t->m_state = B3_KING_DEFEATED; /* (his defeat's talk: his last hitter's console's; its end here with its end
                                           there: its word, that player gone, or too long) */
        t->m_state_timer = 0;
        Audio::stop_loaded_music_layer3();
        sound_set_range0();
        t->m_boo_flags.cam_held = 0; /* (its camera's hold: cine.inc gave it back) */
    }
    if (coop_world_on() && !coop_world_decides(t) && B3P(kok)) { /* its attacks and relocations: the authority's */
        if (t->m_state == B3_KING_CHASE) { /* (no hit here before his fight is on there: it would not land there) */
            if (st == B3_TRS_INACTIVE || st == B3_KING_INTRO)
                t->md_cc_ac_pos_c.flags |= DCC_DISABLED;
            else
                t->md_cc_ac_pos_c.flags &= ~DCC_DISABLED;
        }
        if (t->m_attack_timer < B3_KING_HOLD && st != B3_KING_ATTACK)
            t->m_attack_timer = B3_KING_HOLD;
        if (t->m_next_relocate_timer < B3_KING_HOLD)
            t->m_next_relocate_timer = B3_KING_HOLD;
        if (t->m_state == B3_KING_RELOCATE && t->m_target_opacity == 0 && t->m_relocate_timer < B3_KING_HOLD)
            t->m_relocate_timer = B3_KING_HOLD; /* (gone: back where the authority's comes back, B3P(king_take)) */
    }
}
/* (its level's frame, a session on or not) his key (OBJ_KEY, the one Bowser drops: w_b1_body.inc's way): our
   player's take out (COOP_WEV_LEVEL: he is gone once it falls), a member's here carried away by its puppet,
   and gone with it (its taker left, or the session ended: the taker's level changed with the key) */
static void B3P(king_key)(void) {
    daPly_c *me = g_players[0], *p;
    daObjKey_c *k = (daObjKey_c *)dActor_c::find_with_actor_id(PROFILE_OBJ_KEY, 0);
    CoopWorldEv e;
    if (k == 0 || !B3_LIVE(k) || me == 0)
        return;
    if (!coop_world_on()) { /* (alone again: a key a member took, gone with it, is nobody's here) */
        if (B3P(key_by) && k->m_player != me)
            coop_sync_kill(k); /* (in a player's hands or mouth here: once let go) */
        return;
    }
    if (!B3P(key_sent) && !B3P(key_by) && k->m_anim_id == B3_KEY_CARRY && k->m_player == me) {
        MI_CpuClear8(&e, sizeof(e));
        e.type = COOP_WEV_LEVEL;
        e.wid = COOP_WID_NONE;
        e.arg[0] = B3_LV_KING_KEY;
        e.arg[1] = (u8)coop_world_me();
        if (coop_world_send(&e))
            B3P(key_sent) = 1; /* (our player took it) */
        COOP_ACTOR_CINE(k) &= (u8)~7; /* (its collection's cinematic ours) */
        return;
    }
    if (!B3P(key_by) || (p = coop_world_player(B3P(key_by) - 1)) == me)
        return;
    if (p == 0) { /* (taken by one gone since, or carried by its puppet and its taker gone with it, as the key
                     takes its player out: nobody's here. 3P/4P: the session stays on for the others, so the
                     solo case above never takes it away) */
        coop_sync_kill(k); /* (in a player's hands or mouth here: once let go) */
        return;
    }
    if (k->m_anim_id != 0)
        return; /* (carried already) */
    k->set_collect_anim(B3_KEY_CARRY); /* (a member's: it goes with its puppet, start_collect's carry) */
    k->m_player = p;
    k->m_pos = p->m_pos;
    k->m_angle.y = p->m_angle.y;
    k->m_flags &= ~B3_KEY_HIDDEN;
}
/* (its level's frame, alone: a session over in it) our player his intro's talker (his cinematics ours again:
   cine.inc clears his mark out of a session) */
static void B3P(king_alone)(daTrs_c *t) {
    if (t->m_state == B3_KING_INTRO && (t->m_sub_state == B3_KING_INTRO_WAIT || t->m_sub_state == B3_KING_INTRO_TALK))
        t->m_talk_player = g_players[0];
}
/* (each frame of a session) his fireballs (FPAKUN_BALL, born shared: w_boo.inc's s_lv47_dyn). One burns the
   player it meets on that player's console only (a puppet marks no object here, cc.inc: its update's hit by a
   player), and goes there with its burst (disappear_poof_dust_at: 295 and 296) and its sound; elsewhere it flew on
   through that player's puppet, to its range's end or its decider's DESPAWN (QA's kb2w on l49lean, 06:57:34: 295
   on Luigi's screen alone 0.73 s, a ball fewer there for a read). As the Mr. I's beams (w_boo_eye.inc's
   B3_LV_EYE_END): a ball of ours gone short of its range's end, last seen near our player, burnt it (or met a wall
   there, the same everywhere) and says so by its wid; elsewhere its copy bursts there as here, and goes */
#define B3_FB_N 6      /* (balls followed at once: his attacks leave 5 at most) */
#define B3_FB_GONE 224 /* units (B3_EYE_GONE's) */
static B3Beam B3P(fb)[B3_FB_N]; /* (last frame's: id its wid, life what is left of its range less a step; bss: 0 at each entry) */
static void B3P(balls)(void) {
    daPly_c *me = g_players[0];
    B3Beam *m, *f;
    dActor_c *a;
    FxVec3 q;
    CoopWorldEv e;
    for (m = B3P(fb); m < B3P(fb) + B3_FB_N; m++) {
        if (m->id == 0 || ((a = coop_world_find((CoopWid)m->id)) != 0 && !a->should_be_killed))
            continue;
        q.x = (s32)m->p[0] << 12;
        q.y = (s32)m->p[1] << 12;
        q.z = (s32)m->p[2] << 12;
        if ((s16)m->life > 0 && me != 0 && vec3_dist(&me->m_pos, &q) >> 12 < B3_FB_GONE) {
            MI_CpuClear8(&e, sizeof(e));
            e.type = COOP_WEV_LEVEL;
            e.wid = COOP_WID_NONE;
            e.arg[0] = B3_LV_FIRE_END;
            coop_w_put16(e.arg + 1, m->id);
            coop_world_send(&e);
        }
        m->id = 0;
    }
    for (a = 0; (a = dActor_c::find_with_actor_id(PROFILE_FPAKUN_BALL, a)) != 0;) {
        const daFPknBall_c *b = (const daFPknBall_c *)a;
        u32 w = coop_world_wid(a);
        if (a->should_be_killed || !COOP_WID_IS_DYN(w))
            continue;
        for (m = B3P(fb), f = 0; m < B3P(fb) + B3_FB_N && m->id != w; m++)
            if (m->id == 0 && f == 0)
                f = m;
        if (m == B3P(fb) + B3_FB_N && (m = f) == 0)
            continue; /* (all followed: this one not) */
        m->id = w;
        m->p[0] = (s16)(a->m_pos.x >> 12); /* (before its update: its last step to come, 20 a frame) */
        m->p[1] = (s16)(a->m_pos.y >> 12);
        m->p[2] = (s16)(a->m_pos.z >> 12);
        m->life = (u16)((b->m_max_distance - b->m_distance_flown - a->m_horz_speed) >> 12); /* (<= 0: its range's end
                                                                                          its next step) */
    }
}
static int B3P(level_in)(const CoopWorldEv *e) { /* (COOP_WEV_LEVEL) a member's player took his key; his fireball
                                                   burst on a member's player */
    if (e->arg[0] == B3_LV_FIRE_END) {
        u32 w = coop_w_get16(e->arg + 1), i;
        dActor_c *a = coop_world_find((CoopWid)w);
        for (i = 0; i < B3_FB_N; i++)
            if (B3P(fb)[i].id == w)
                B3P(fb)[i].id = 0; /* (its going not told back) */
        if (a != 0 && a->actor_id_value == PROFILE_FPAKUN_BALL && !a->should_be_killed) {
            FxVec3 p = a->m_pos; /* (its update's burst at a player: its place 80 up, its side of the mirror) */
            if (((const daFPknBall_c *)a)->m_mirrored)
                p.x = -p.x;
            p.y += FX32_CONST(80);
            a->disappear_poof_dust_at(p);
            play_bank3_sound_at_position(B3_SE_KING_FIRE_OUT, &a->m_cam_space_pos);
            a->mark_for_destruction();
        }
        return 1;
    }
    if (e->arg[0] != B3_LV_KING_KEY)
        return 0;
    if (!B3P(key_by))
        B3P(key_by) = (u8)(e->from + 1);
    return 1;
}
#endif

static void B3P(big_take)(dActor_c *a, const u8 *d, s32 age) {
    daTrs_c *t = (daTrs_c *)a;
    int hp = d[9] & 3, st = (d[9] >> 2) & 15;
    if (t->m_variant < B3_BIG_FIRST || B3P(down)(t))
        return;
#if B3_WITH_KING
    if (t->m_variant == B3_KING && !B3P(king_take)(t, d, st))
        return;
#endif
    if (B3P(big_moves)(t, t->m_state) && B3P(big_moves)(t, st)) {
        u8 b[COOP_WSNAP_POS];
        MI_CpuCopy8(d, b, COOP_WSNAP_POS);
        b[9] = 0;
        coop_world_take_pos(a, b, age);
        if (t->m_boo_flags.follow_heading)
            t->m_prev_angle.y = t->m_angle.y;
        B3ST(13);
    }
    /* a hit the authority took and we did not: its points (the lowest holds) */
    if (hp > 0 && hp < t->m_hit_points && t->m_state != B3_BIG_HIT) {
#if B3_WITH_KING
        if (t->m_variant == B3_KING) { /* (his hit's start there: ours plays it, update_key_boo_hit's point and
                                          shrink, his knockback our nearest's way; he goes when it ends, and comes
                                          back where the authority's comes back: B3P(king_take). Going at once came
                                          back where the authority's was hit, to go again: k1 l45lean, 2.1 s) */
            if (B3P(big_moves)(t, t->m_state)) {
                B3P(king_shrink)(t, hp + 1);
                t->m_state = B3_BIG_HIT;
                t->m_state_timer = 0;
                play_bank3_sound_at_position(B3_SE_KING_DAMAGE, &t->m_cam_space_pos);
            } else
                B3P(king_shrink)(t, hp);
            return;
        }
#endif
        t->m_clsn_scale -= (s32)(t->m_hit_points - hp) * B3_HIT_SHRINK;
        t->m_hit_points = (u8)hp;
        B3ST(14);
    }
}
static void B3P(big_leave)(daTrs_c *t) { /* gone, with its star's icon (its fight over before we came) */
    if (t->m_spawned_actor_id != 0) {
        dActor_c *i = dActor_c::find_with_id(t->m_spawned_actor_id);
        if (i != 0) {
            if (i->actor_id_value == PROFILE_ICON_TERESA) /* (its map mark first: g_star_markers kept it, gone) */
                i->untrack_star(((daTrsIcon_c *)i)->m_track_star_id);
            i->mark_for_destruction();
        }
    }
    t->mark_for_destruction();
}
static void B3P(big_pre)(daTrs_c *t) { /* (its level's frame) our defeat out */
    if (t->m_variant < B3_BIG_FIRST || (B3F(t) & B3F_SENT) || !B3P(down)(t))
        return;
    if (B3P(say)(t, B3_KEY_BIG_DOWN)) {
        B3F(t) |= B3F_SENT;
        B3ST(5);
    }
}
static void B3P(big_event)(dActor_c *a, const CoopWorldEv *e) { /* a member's defeat in */
    daTrs_c *t = coop_wboo_trs(a);
    if (t == 0 || e->type != COOP_WEV_STATE || t->m_variant < B3_BIG_FIRST)
        return;
#if B3_WITH_KING
    if (e->arg[0] == B3_KEY_KING_OVER) { /* his defeat's talk over on a member's console: ours ends (B3P(king_frame)) */
        B3F(t) |= B3F_OVER;
        return;
    }
    if (e->arg[0] == B3_KEY_KING_AT) { /* his intro's place on its talk's console: ours there while quiet (unseen:
                                          not faded in yet), his fight begins there (B3P(king_skip)) */
        if (t->m_variant == B3_KING && t->m_state == B3_KING_INTRO && t->m_sub_state < B3_KING_TALKING) {
            t->m_pos.x = (s32)(s16)coop_w_get16(e->arg + 1) << 12;
            t->m_pos.z = (s32)(s16)coop_w_get16(e->arg + 3) << 12;
        }
        return;
    }
    if (e->arg[0] == B3_KEY_KING_TALK) { /* a member's talk begun: his intro its, ours quiet if not begun */
        if (t->m_variant != B3_KING ||
            !(t->m_state == B3_TRS_INACTIVE || (t->m_state == B3_KING_INTRO && t->m_sub_state < B3_KING_TALKING)))
            return;
        COOP_ACTOR_CINE(t) = (u8)(((e->arg[1] & 3) + 1) | COOP_CINE_NEAR);
        if (t->m_state == B3_KING_INTRO && t->m_sub_state != 0 && coop_world_player(e->arg[1] & 3) != 0)
            t->m_talk_player = coop_world_player(e->arg[1] & 3); /* (before his update: our talk not begun there) */
        return;
    }
    if (e->arg[0] == B3_KEY_KING_IN) { /* a member's intro over: ours skipped if his talk has not begun */
        if (t->m_variant != B3_KING)
            return;
        if (t->m_state == B3_TRS_INACTIVE)
            B3F(t) |= B3F_SKIP; /* (not set up yet: B3P(king_frame), once in his intro) */
        else if (t->m_state == B3_KING_INTRO && t->m_sub_state < B3_KING_TALKING)
            B3P(king_skip)(t, 0);
        return;
    }
#endif
    if (e->arg[0] != B3_KEY_BIG_DOWN || (B3F(t) & B3F_SENT))
        return;
    B3F(t) |= B3F_SENT; /* (its defeat known: not sent again from here) */
    B3P(note)(coop_world_wid(t), B3_KEY_BIG_DOWN);
    B3ST(6);
    if (B3P(down)(t))
        return;
    if ((e->arg[2] & B3_RESYNC) || t->m_state == B3_TRS_INACTIVE
#if B3_WITH_KING
        || (t->m_variant == B3_KING && t->m_state == B3_KING_INTRO && t->m_sub_state < B3_KING_TALKING)
#endif
    ) { /* (its fight over before we came, or before its intro here: at once) */
        if (t->m_variant == B3_KING)
            B3P(big_leave)(t);
        else
            B3F(t) |= B3F_RSY; /* (the manor's: its staircase or its trap first, coop_lv12_big, this frame) */
        return;
    }
    B3P(cine)(t, e); /* (his defeat, his star or key: his last hitter's cinematic) */
#if B3_WITH_KING
    if (t->m_variant == B3_KING)
        B3P(kdown) = (u8)(COOP_CINE_QUIET(t) ? (COOP_ACTOR_CINE(t) & 7) : coop_world_me() + 1); /* (whose: its word's,
                                    B3P(king_frame) keeps it) */
#endif
    t->m_state = B3_BIG_HIT; /* its last hit, as here: update_big_boo_hit takes the last point */
    t->m_state_timer = 0;
    t->m_hit_points = 1;
    t->m_boo_flags.hit_by_param3_player = 0;
}
