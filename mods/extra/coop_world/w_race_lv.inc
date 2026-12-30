/* coop_world/w_race.inc's level part (WP-R), one copy in each race's level overlay (CORE-API.md §10):
   included inside #pragma section coop_lvNN with
     WR_NS     its namespace (each copy its own names)    WR_PKG   its CoopLvPkg (coop_world/lv_pkgs.inc)
     WR_LEVEL  its SUBLEVEL_*                             WR_NK    Koopa the Quick and his flag (ov062)
     WR_PG     the racing penguin (ov019), the slider manager            WR_PSS   the slide's star
   Its bss is 0 at each load of the overlay; the race's state (s_wr) and the helpers the copies share are
   resident (w_race.inc). Nothing const here: CodeWarrior puts const data in .rodata, resident. */
namespace WR_NS {

static u32 s_members; /* the session's members last frame (one new: told again) */
#if WR_PG
static u32 s_sld_id;    /* the slider manager playing its jingle (unique_id) */
static u16 s_sld_timer; /* ...its kill timer then */
#endif

#if WR_NK
/* ---- Koopa the Quick (PROFILE_RACE_NOKO) and his flag (PROFILE_RACE_FLAG) ---- */
static u32 s_w_nk[4] = {0xe92d4010u, 0xe1a04000u, 0xe594038cu, 0xe59f1070u};   /* daRNk_c::behavior */
static u32 s_w_flag[4] = {0xe92d4010u, 0xe24dd008u, 0xe1a04000u, 0xe5d4016eu}; /* daRFlag_c::behavior */
static u32 s_t_nk[5], s_t_flag[5]; /* their retail bodies (coop_wr_hook) */
static daRFlag_c *coop_wr_flag(daRNk_c *k) {
    dActor_c *f = k->m_flag_id != 0 ? dActor_c::find_with_id((u32)k->m_flag_id) : 0;
    if (f == 0)
        f = dActor_c::find_with_actor_id(PROFILE_RACE_FLAG, 0);
    return (daRFlag_c *)f;
}
static int coop_wr_nk_racing(const daRNk_c *k) {
    return k->m_state == daRNk_c::STATE_RACE && k->m_step >= COOP_WR_NK_RUN;
}
/* a START played on our Koopa: as his RACE_STEP_WAIT_TALK_END ends, the launcher his player */
static void coop_wr_nk_start(daRNk_c *k, daPly_c *me) {
    daPly_c *p = coop_world_player(s_wr.launcher);
    daRFlag_c *f = coop_wr_flag(k);
    s32 since = (u16)((u16)coop_world_clock() - s_wr.startClk); /* (in u16, as it travels) */
    k->m_player = p != 0 ? p : me;
    if (f != 0) {
        k->m_flag_id = (s32)f->unique_id;
        f->m_has_touched_flag = s_wr.shared ? 1 : 0;
    }
    k->m_state = daRNk_c::STATE_RACE;
    k->m_step = COOP_WR_NK_RUN;
    k->m_state_timer = 0;
    k->m_is_talking_to_mario = 0;
    k->m_anm_model.set_anim((BCAFile *)g_r_nk_nokonoko_walk_st_animation_file.file_ptr, 0x40000000, FX32_ONE, 0);
    Audio::load_and_set_music_layer2(0x41); /* (MUSIC_RACE) */
    k->m_is_racing = 1;
    play_bank3_sound_at_position(0x4d, &k->m_cam_space_pos); /* (SFX4_D) */
    g_show_race_timer = 1;
    g_race_timer.reset_timer();
    g_race_timer.start_timer();
    if (since > 0 && since < 30 * 60 * 10)
        coop_race_since((u32)since); /* (a START played late: our timer from the race's start) */
    s_wr.applied = 1;
    s_wr.meDone = 0;
    WRST(3);
    coop_log(542, s_wr.launcher, since, k->m_cur_path_pt);
}
/* a race over before we came: our Koopa where its result leaves him (his chats) */
static void coop_wr_nk_done(daRNk_c *k, daPly_c *me) {
    daRFlag_c *f = coop_wr_flag(k);
    if (f != 0)
        f->m_has_touched_flag = 1;
    k->m_player = me;
    k->m_state = daRNk_c::STATE_POST_RACE_TALK;
    k->m_step = COOP_WR_NK_IDLE;
    k->m_state_timer = 0;
    k->m_has_finished = 1;
    k->m_is_racing = 0;
    k->m_player_won = s_wr.result == 1;
    s_wr.applied = 1;
    coop_log(543, s_wr.result, 0, 0);
}
/* his end here, from the decider's snapshot: as retail's PATH_DONE */
static void coop_wr_nk_end(daRNk_c *k) {
    daRFlag_c *f = coop_wr_flag(k);
    k->m_state = daRNk_c::STATE_PULL_UP;
    k->m_step = 0;
    if (g_race_timer.m_is_running)
        g_race_timer.stop_timer();
    k->m_player_won = s_wr.shared; /* (the decider's RESULT has the last word) */
    if (f != 0)
        f->m_has_touched_flag = 1;
    WRST(12);
}
#if WR_DROP
/* (B 28/12, DESYNC.md 221) another's race with no result, its launcher's level begun anew (a death, a door: its own
   copy told our START back, COOP_WR_C_DROP): over here too, as there. Koopa where he was made (on_create's place,
   path, state and idle), his music and our timer off; the race state clean at the next follow (its id gone).
   (WP-C 28/12, BoB's too) his own fields, all past m_state, from t = &k->m_state at short offsets: in Thumb a
   field more than 124 bytes into k is a literal and a load each (228 bytes a copy: BoB's overlay without the
   room). Never inlined, so t stays a base and its offsets stay short.
   (B 29/12, x195, WP-L's review of x193) waiting or running only, as the penguin's: past his run the race ends as it
   is. In his end's talk (POST_RACE_TALK, from his start_talk to his result message up: RESULT_END, its RESULT) its
   player is held there (st_talk), and Koopa waiting again never lets go (start_talk refused past its TURN step,
   player_states.cpp:6239-6242): that player and its level held for good */
#define WR_NK_OFS(m) ((u32) & ((daRNk_c *)0)->m - (u32) & ((daRNk_c *)0)->m_state)
#define WR_NK_AT(ty, m) (*(ty *)(t + WR_NK_OFS(m)))
#pragma dont_inline on
static void coop_wr_nk_drop(daRNk_c *k, u8 *t) {
    s32 x, y, z;
    if (WR_NK_AT(s32, m_state) != daRNk_c::STATE_WAIT_FOR_PLAYER &&
        (WR_NK_AT(s32, m_state) != daRNk_c::STATE_RACE || WR_NK_AT(u8, m_step) < COOP_WR_NK_RUN))
        return;
    if (WR_NK_AT(u8, m_is_racing))
        Audio::stop_loaded_music_layer2();
    x = WR_NK_AT(s32, m_spawn_pos.x);
    y = WR_NK_AT(s32, m_spawn_pos.y);
    z = WR_NK_AT(s32, m_spawn_pos.z);
    k->m_pos.x = x;
    k->m_pos.y = y;
    k->m_pos.z = z;
    WR_NK_AT(s32, m_prev_path_pt.x) = x;
    WR_NK_AT(s32, m_prev_path_pt.y) = y;
    WR_NK_AT(s32, m_prev_path_pt.z) = z;
    WR_NK_AT(s32, m_cur_path_pt) = 0;
    WR_NK_AT(PathRef, m_path_ptr).get_node(WR_NK_AT(FxVec3, m_path_target), 0);
    k->m_horz_speed = 0;
    WR_NK_AT(s32, m_state) = daRNk_c::STATE_WAIT_FOR_PLAYER;
    WR_NK_AT(u8, m_step) = 0;
    k->m_state_timer = 0;
    WR_NK_AT(u8, m_has_finished) = 0;
    WR_NK_AT(u8, m_is_racing) = 0;
    k->m_anm_model.set_anim((BCAFile *)gda_r_nk_nokonoko_wait1_animation_file.file_ptr, 0, FX32_ONE, 0);
    g_show_race_timer = 0;
    g_race_timer.stop_timer();
    s_wr.id = 0;
}
#pragma dont_inline reset
#undef WR_NK_AT
#undef WR_NK_OFS
#endif
static void coop_wr_nk_pre(daRNk_c *k) {
    daPly_c *me = coop_wr_me();
    int dec;
    coop_wr_follow(k, 1);
    dec = coop_world_decides(k);
    if (k->m_player != 0 && k->m_player != me && (!coop_wr_is_player(k->m_player) || coop_world_aid_of(k->m_player) < 0))
        k->m_player = me; /* (its player gone: ours from now) */
    switch (k->m_state) {
    case daRNk_c::STATE_WAIT_FOR_PLAYER:
        if (s_wr.launched && !s_wr.applied && s_wr.launcher != coop_world_me() &&
            !(me != 0 && (dActor_c *)me->m_talk_actor == (dActor_c *)k && me->get_talk_state() != PLAYER_TALK_NONE)) {
            if (s_wr.result != 0xff)
                coop_wr_nk_done(k, me);
            else
                coop_wr_nk_start(k, me);
            return;
        }
        if (coop_wr_busy()) {
            if (k->m_state_timer == 0)
                k->m_state_timer = 1; /* (no talk: it is someone else's now) */
            return;
        }
        g_closest_player_cache = me; /* (only our player talks to it here) */
        break;
    case daRNk_c::STATE_OFFER_RACE:
        if (k->m_step == COOP_WR_NK_TALK && (!dec || (s_wr.launched && s_wr.launcher != coop_world_me()))) {
            s_wr.choiceKeep = g_msg_choice_result;
            s_wr.choiceSet = 1;
            if (g_msg_choice_result == 1)
                WRST(13);
            g_msg_choice_result = 2; /* (R_NK_CHOICE_NO: another player has it) */
        }
        break;
    case daRNk_c::STATE_POST_RACE_TALK:
        if (dec)
            break;
        k->m_player = me; /* (its chats are ours here; its result, the decider's) */
        if (s_wr.result != 0xff) {
            if (k->m_step < COOP_WR_NK_IDLE) {
                k->m_step = COOP_WR_NK_IDLE;
                k->m_player_won = s_wr.result == 1;
            }
        } else if (k->m_state_timer < 2)
            k->m_state_timer = 2; /* (no result talk here) */
        if (k->m_is_racing && (s_wr.result != 0xff || (me != 0 && vec3_dist(&k->m_pos, &me->m_pos) < COOP_WR_NK_CHAT))) {
            Audio::stop_loaded_music_layer2(); /* (as his first talk does: the race over, or our player at him) */
            k->m_is_racing = 0;
            k->m_has_finished = 1;
        }
        break;
    default:
        break;
    }
}
static u8 s_nk_land; /* (x226) frames since a landing's dust of his here: 45 down to 0 */
static void coop_wr_nk_post(daRNk_c *k) {
    u8 st = (u8)k->m_state, sp = k->m_step, me = (u8)coop_world_me();
    int dec = coop_world_decides(k);
    if (s_wr.choiceSet) {
        g_msg_choice_result = s_wr.choiceKeep;
        s_wr.choiceSet = 0;
    }
    if (s_wr.st == daRNk_c::STATE_WAIT_FOR_PLAYER && st == daRNk_c::STATE_OFFER_RACE && !coop_wr_busy() &&
        k->m_player != 0 && k->m_player->create_param == PLAYER_CHAR_MARIO) {
        coop_world_claim(s_wr.wid); /* (Mario talks to him: ours. He races Mario only: another player's chat
                                       claims nothing, or it could turn down Mario's yes at the same moment) */
        WRST(18);
    }
    if (st == daRNk_c::STATE_RACE && sp >= COOP_WR_NK_RUN && !s_wr.launched && dec) {
        /* our player said yes: the race is ours, from our timer's start (0 at a yes here). A race run alone
           (retail's: no session) when a session comes: its frames so far back on the clock, or its START at
           the session's start and a newcomer's timer from there (wrb2, 27/12: 2P, 272 and 1076 frames short) */
        u32 ran = g_race_timer.m_is_running ? (u32)g_race_timer.get_time() / 17506 : 0; /* (race_timer.inc's TPF) */
        coop_wr_race_new(me, (u16)((u32)coop_world_clock() - ran));
        s_wr.applied = 1;
        coop_wr_send_clk(COOP_WR_C_START, me, s_wr.startClk);
        coop_log(544, me, s_wr.startClk, (s32)ran);
    }
    if (dec && s_wr.launched && s_wr.st == daRNk_c::STATE_RACE && st >= daRNk_c::STATE_PULL_UP)
        /* (x114) his end here: the race's frames, ours (stopped by his end just now) or, our player first, since
           its start. The others' own end came one frame apart from screen to screen (bob2 4J, l67: 0'49"77 and
           0'49"74) */
        coop_wr_send_clk(COOP_WR_C_END, me, (u16)(s_wr.meDone ? (u32)coop_world_clock() - s_wr.startClk
                                                              : (u32)g_race_timer.get_time() / 17506));
    if (dec && st == daRNk_c::STATE_POST_RACE_TALK && sp >= COOP_WR_NK_RESULT_END && !s_wr.resultOut && s_wr.launched) {
        u8 won = k->m_player_won != 0;
        s_wr.result = won;
        s_wr.resultOut = 1;
        coop_wr_send(COOP_WR_C_RESULT, &won, 1); /* (his result message is up: final) */
        WRST(6);
        coop_log(545, won, k->m_has_player_used_cannon, 0);
    }
    if (dec && s_wr.st == daRNk_c::STATE_POST_RACE_TALK && s_wr.sp == COOP_WR_NK_RESULT_END && sp == COOP_WR_NK_IDLE &&
        k->m_player_won && !s_wr.starOut) {
        FxVec3 p = k->m_pos;
        p.y += 100 << 12; /* (STAR_SPAWN_HEIGHT: where retail just put it) */
        coop_wr_star_out((u8)((k->mStarID & 15) | 0x40), &p);
    }
    /* (x226, 30/12) his landing's dust told: a copy put on his run by a late snapshot had no jump, so none (at Mario's
       alone 0.73 s, Luigi in the level 30 s into the race, l79) */
    if (s_nk_land != 0)
        s_nk_land--;
    if (s_wr.st == daRNk_c::STATE_RACE && st == daRNk_c::STATE_RACE && s_wr.sp == COOP_WR_NK_JUMP && sp == COOP_WR_NK_RUN) {
        s_nk_land = 45;
        if (dec && s_wr.launched)
            coop_wr_send(COOP_WR_C_LAND, 0, 0);
    }
    s_wr.st = st;
    s_wr.sp = sp;
}
static int coop_wr_nk_behavior(daRNk_c *k) {
    int r;
    if (!coop_world_on()) {
        daPly_c *me = g_players[0];
        /* (WP-C's talker survey, 29/12) any other is no player now: a launcher's puppet his player here (coop_wr_nk_start)
           whose console left in his race (2P: a fall, a death, its console off) is a body parked below the level, never
           run (actor_fixes.inc:1635-1640). He waited for it at the end for good (koopa_the_quick.cpp:569-582,
           AFTER_RACE_STEP_WAIT's distance): no result, no star, no chat with us for the visit */
        if (me != 0 && k->m_player != 0 && k->m_player != me)
            k->m_player = me;
        return ((int (*)(daRNk_c *))COOP_WR_BODY(s_t_nk))(k);
    }
    coop_wr_nk_pre(k);
    r = ((int (*)(daRNk_c *))COOP_WR_BODY(s_t_nk))(k);
    coop_wr_nk_post(k);
    return r;
}
/* the flag: our own player at it (a puppet's touch is its console's TOUCH);
   then its retail body with no touch to see (its jingle's end, its model) */
static int coop_wr_flag_behavior(daRFlag_c *f) {
    if (coop_world_on()) {
        daPly_c *me = coop_wr_me();
        dActor_c *r = s_wr.kind == 1 ? dActor_c::find_with_id(s_wr.id) : 0;
        daRNk_c *k = (daRNk_c *)r;
        if (me != 0 && k != 0 && f->md_cc_ac_c.other_owner == me->unique_id && !s_wr.meDone && coop_wr_nk_racing(k)) {
            if (!s_wr.shared)
                s_wr.touchClk = (u16)coop_world_clock(); /* (x191: ours the first, its time on every screen) */
            s_wr.meDone = 1;
            s_wr.shared = 1;
            f->m_has_touched_flag = 1;
            /* stopped here at once, at the first's time, as the level's frame does: with the session gone right
               after, nothing else would (the retail flag is touched already) */
            coop_race_since((u16)(s_wr.touchClk - s_wr.startClk));
            g_race_timer.stop_timer();
            f->m_victory_timer = 1;
            Audio::play_sub(NCS_BGM_GOAL, SOUND_VOLUME_DUCKED, SOUND_VOLUME_MAX, 107 << 12, 0);
            coop_wr_send_clk(COOP_WR_C_TOUCH, (u8)coop_world_me(), (u16)coop_world_clock());
            WRST(4);
            coop_log(546, coop_world_me(), coop_world_clock(), k->m_cur_path_pt);
        }
        f->md_cc_ac_c.other_owner = 0; /* (retail's own test: not under a session) */
    }
    return ((int (*)(daRFlag_c *))COOP_WR_BODY(s_t_flag))(f);
}
static void coop_wr_nk_put(const dActor_c *a, u8 *d) {
    const daRNk_c *k = (const daRNk_c *)a;
    s32 v = k->m_horz_speed >> 12;
    coop_world_put_pos(a, d);
    d[11] = (u8)((k->m_state & 15) | (k->m_step << 4));
    d[12] = (u8)k->m_cur_path_pt;
    d[13] = (u8)(v < 0 ? 0 : v > 255 ? 255 : v);
    d[14] = (u8)((k->m_player_won ? 1 : 0) | (s_wr.shared ? 2 : 0) | (s_wr.launched ? 4 : 0));
    d[15] = s_wr.launcher;
}
static int coop_wr_nk_want(const dActor_c *a) {
    return ((const daRNk_c *)a)->m_state != daRNk_c::STATE_WAIT_FOR_PLAYER || (coop_world_clock() & 63) == 0;
}
/* (x148) his race launched there (its snapshot's bit), not told here: its START lost to a newcomer (one told once, at
   its start or as the member came in: BoB 2 2J, BOT-S1's s1snd.5 on the l69, Luigi in 30 s into the race, the level's
   music 23 s, the race's and his timer never, till Mario was at the flag). Asked again, its decider's retell
   (coop_wr_retell: START, its clock, TOUCH, RESULT): his race from its start's clock here, its music, our timer at its
   frames since; at our first such snapshot, then every 16 till told */
static u8 s_nk_ask, s_nk_step; /* (his step in our last snapshot of him: x208) */
static void coop_wr_nk_take(dActor_c *a, const u8 *d, s32 age) {
    daRNk_c *k = (daRNk_c *)a;
    u8 st = d[11] & 15, pt = d[12];
    coop_wr_follow(a, 1);
    s_wr.rst = st;
    WRST(11);
    if ((d[14] & 4) && !s_wr.launched && (s_nk_ask++ & 15) == 0)
        coop_wr_send(COOP_WR_C_ASK, 0, 0);
    if (k->m_state == daRNk_c::STATE_RACE && st == daRNk_c::STATE_RACE && s_wr.applied) {
        coop_world_take_pos(a, d, age);
        k->m_prev_angle.y = k->m_angle.y; /* (his facing: behavior sets m_angle from it) */
        if (pt != (u8)k->m_cur_path_pt && pt < k->m_num_path_pts) {
            k->m_cur_path_pt = pt;
            k->m_path_ptr.get_node(k->m_path_target, pt);
            if (pt > 0)
                k->m_path_ptr.get_node(k->m_prev_path_pt, pt - 1);
            else
                k->m_prev_path_pt = k->m_pos;
        }
        k->m_horz_speed = (s32)d[13] << 12;
        /* (30/12, x208: BoB 2 2J, his landing's dust at one console alone, 0.5 s) his jump there, once each: ours took
           his next path point from this snapshot, its jump passed over. In it now, it lands here as there */
        if ((d[11] >> 4) == COOP_WR_NK_JUMP && s_nk_step != COOP_WR_NK_JUMP && k->m_step == COOP_WR_NK_RUN)
            k->begin_jump();
        s_nk_step = (u8)(d[11] >> 4);
    } else if (k->m_state == daRNk_c::STATE_RACE && st >= daRNk_c::STATE_PULL_UP && s_wr.applied) {
        coop_wr_nk_end(k); /* (there on the decider's screen) */
        coop_wr_take_place(a, d, age);
    } else if (k->m_state >= daRNk_c::STATE_PULL_UP && st >= daRNk_c::STATE_PULL_UP)
        coop_wr_take_place(a, d, age);
}
static void coop_wr_nk_event(dActor_c *a, const CoopWorldEv *e) {
    daRNk_c *k = (daRNk_c *)a;
    daRFlag_c *f;
    u8 me = (u8)coop_world_me();
    coop_wr_follow(a, 1);
    WRST(2);
    switch (e->arg[0]) {
    case COOP_WR_C_START:
        if (s_wr.launched && s_wr.launcher == e->arg[1])
            break; /* (told again) */
#if WR_DROP
        if (e->arg[1] == me) { /* (B 28/12) ours told back and we have none: our level began anew (a death, a door), our
                                  race gone with it; over for the others too (coop_wr_nk_drop) */
            coop_wr_send(COOP_WR_C_DROP, 0, 0);
            break;
        }
#endif
        if (s_wr.launched && s_wr.launcher == me && coop_wr_nk_racing(k))
            break; /* (two races at once: ours holds where it runs) */
        coop_wr_race_new(e->arg[1], (u16)coop_w_get16(e->arg + 2));
        s_wr.applied = 0;
        if (coop_world_owner(s_wr.wid) == me) {
            coop_world_give(s_wr.wid, e->arg[1]); /* (our claim crossed its race: back to its launcher) */
            WRST(19);
        }
        coop_log(547, e->arg[1], s_wr.startClk, k->m_state);
        break;
    case COOP_WR_C_TOUCH:
        WRST(5);
        if (!s_wr.shared)
            s_wr.touchClk = coop_w_get16(e->arg + 2); /* (x191: the first's, or told again) */
        s_wr.shared = 1;
        f = coop_wr_flag(k);
        if (f != 0 && f->m_has_touched_flag == 0)
            f->m_has_touched_flag = 1;
        if (coop_world_decides(k) && s_wr.result == 0xff && k->m_state >= daRNk_c::STATE_PULL_UP &&
            !(k->m_state == daRNk_c::STATE_POST_RACE_TALK && k->m_step > 2))
            k->m_player_won = 1; /* (there before him on its screen, here before his result) */
        coop_log(548, e->arg[1], (s32)coop_w_get16(e->arg + 2), k->m_state);
        break;
    case COOP_WR_C_RESULT:
        WRST(7);
        s_wr.result = e->arg[1] ? 1 : 0;
        if (!coop_world_decides(k))
            k->m_player_won = s_wr.result;
        coop_log(549, s_wr.result, k->m_state, k->m_step);
        break;
    case COOP_WR_C_END:
        /* (x114) his end on the decider's screen, our player not there first: our time his there, on every screen
           (not in our pause: its stop is the pause menu's there, and our timer stopped since stays as it is).
           (x140) Its count first, while ours runs (coop_race_since), then its stop: the time from that count, as a
           session's end keeps it (coop_race_to_clock). Its time alone went back to our own count there: Luigi's
           0'49"97 his 0'49"87 once Mario left (WP-L's review, bob2 2J l69s4) */
        if (!s_wr.meDone && s_wr.applied && !coop_world_decides(k) && !g_game_paused) {
            coop_race_since((u32)coop_w_get16(e->arg + 2));
            g_race_timer.stop_timer();
        }
        break;
#if WR_DROP
    case COOP_WR_C_DROP:
        if (s_wr.launched && s_wr.launcher == e->from && s_wr.result == 0xff)
            coop_wr_nk_drop(k, (u8 *)&k->m_state);
        break;
#endif
    case COOP_WR_C_LAND:
        if (s_nk_land == 0 && k->m_state == daRNk_c::STATE_RACE && k->m_step == COOP_WR_NK_RUN) {
            s_nk_land = 45;
            ParticleFx::EffectSystem::new_simple(178 /* PTCL_LANDING_DUST */, k->m_pos.x, k->m_pos.y + 0x28000, k->m_pos.z);
        }
        break;
    case COOP_WR_C_ASK:
        coop_wr_retell(); /* (x148: ours to tell, its decider's alone) */
        break;
    case COOP_WR_C_STAR:
        coop_wr_star_in(a, e);
        break;
    }
}
/* the level clock come to the authority's at once (coop_world_in's snap, past 30 frames): a START played here
   before it, its catch-up again. A newcomer's: its decider's retell comes in its first records, its authority
   picked once they are in, its clock the authority's with the next one; the START played in between counted on
   its own clock (k7wprq2, 27/12: no catch-up, its timer 502 frames short; G7b's reserve: or a false one) */
static u16 s_nk_clk; /* (the level clock last frame) */
static u8 s_nk_clk_ok;
static void coop_wr_nk_clock(void) {
    u16 c = (u16)coop_world_clock();
    s32 d = (s16)(u16)(c - s_nk_clk), since;
    u8 ok = s_nk_clk_ok;
    s_nk_clk = c;
    s_nk_clk_ok = 1;
    if (!ok || (d >= -29 && d <= 31) || s_wr.kind != 1 || !s_wr.applied ||
        s_wr.launcher == coop_world_me() || !g_race_timer.m_is_running)
        return; /* (a frame's step: 1, or 0 and 2 easing; a snap's: 1 and over 30 either way) */
    since = (u16)(c - s_wr.startClk);
    if (since > 0 && since < 30 * 60 * 10)
        coop_race_since((u32)since);
    WRST(22);
    coop_log(552, since, d, s_wr.startClk);
}
static CoopWorldClass s_cls_nk = {PROFILE_RACE_NOKO, 16, COOP_WCF_ALWAYS, coop_wr_nk_put, coop_wr_nk_take, coop_wr_nk_event,
                                  coop_wr_nk_want};
#endif /* WR_NK */

#if WR_PG
/* ---- the racing penguin (PROFILE_PENGUIN_RACER, CCM's slide) ---- */
static u32 s_w_pg[4] = {0xe92d4010u, 0xe1a04000u, 0, 0xe2840f49u}; /* daPgRcer_c::behavior (its bl: any) */
static u32 s_t_pg[5];
static int coop_wr_pg_racing(const daPgRcer_c *p) { return p->m_action == COOP_WR_PG_RACE; }
/* its race's marks cleared (a new penguin's are 0), then its state st: a START played here (its race), or (x193) its
   race dropped (its wait). Not inlined: its far fields' base made once */
#pragma dont_inline on
static void coop_wr_pg_clean(daPgRcer_c *p, s32 st) {
    p->m_penguin_finished = 0;
    p->m_player_cheated = 0;
    p->m_penguin_won = 0;
    p->m_penguin_checkpoints = 0;
    p->m_player_checkpoints = 0;
    p->m_fall_accum = 0;
    p->set_state(st);
}
#pragma dont_inline reset
static void coop_wr_pg_start(daPgRcer_c *p, daPly_c *me) {
    daPly_c *q = coop_world_player(s_wr.launcher);
    p->m_talk_player = q != 0 ? q : me;
    coop_wr_pg_clean(p, COOP_WR_PG_RACE); /* (init_state_race: its dive, as after its countdown) */
    play_bank3_sound_at(NCS_SE_SCT_READY_GO_SHOT, &p->m_cam_space_pos);
    s_wr.applied = 1;
    s_wr.meDone = 0;
    WRST(3);
    coop_log(542, s_wr.launcher, coop_world_clock() - (s32)s_wr.startClk, 100 + p->m_path_node_index);
}
static void coop_wr_pg_done(daPgRcer_c *p, daPly_c *me) {
    p->m_talk_player = me;
    p->m_penguin_finished = 1;
    p->m_penguin_won = s_wr.result != 1;
    p->set_state(COOP_WR_PG_FINAL_TEXT);
    p->m_action_step = COOP_WR_PG_DONE;
    s_wr.applied = 1;
    coop_log(543, s_wr.result, 1, 0);
}
static void coop_wr_pg_pre(daPgRcer_c *p) {
    daPly_c *me = coop_wr_me();
    int dec;
    coop_wr_follow(p, 2);
    dec = coop_world_decides(p);
    if (p->m_talk_player != 0 && p->m_talk_player != me &&
        (!coop_wr_is_player(p->m_talk_player) || coop_world_aid_of(p->m_talk_player) < 0))
        p->m_talk_player = me;
    switch (p->m_action) {
    case COOP_WR_PG_WAIT:
        if (s_wr.launched && !s_wr.applied && s_wr.launcher != coop_world_me() &&
            !(me != 0 && (dActor_c *)me->m_talk_actor == (dActor_c *)p && me->get_talk_state() != PLAYER_TALK_NONE)) {
            if (s_wr.result != 0xff)
                coop_wr_pg_done(p, me);
            else
                coop_wr_pg_start(p, me);
            return;
        }
        if (coop_wr_busy()) {
            p->m_talk_wait_timer = 2; /* (no talk: it is someone else's now) */
            return;
        }
        g_closest_player_cache = me;
        break;
    case COOP_WR_PG_INIT_TEXT:
        if (p->m_action_step == 1 && (!dec || (s_wr.launched && s_wr.launcher != coop_world_me()))) {
            s_wr.choiceKeep = g_msg_choice_result;
            s_wr.choiceSet = 1;
            if (g_msg_choice_result == 1)
                WRST(13);
            g_msg_choice_result = 2; /* (PG_RCER_CHOICE_NO) */
        }
        break;
    case COOP_WR_PG_FINAL_TEXT:
        if (!dec && p->m_action_step < COOP_WR_PG_DONE)
            p->m_action_step = COOP_WR_PG_DONE; /* (its result talk is the decider's: it stands here) */
        break;
    default:
        break;
    }
}
/* our player's own run beside it (not its launcher's): the goal, the shortcut, a fall (check_fall_cheat's count) */
static void coop_wr_pg_mine(daPgRcer_c *p, daPly_c *me) {
    if (me == 0 || s_wr.meDone || !coop_wr_pg_racing(p) || p->m_penguin_finished)
        return;
    if (vec3_dist(&s_race_talk_pos, &me->m_pos) < (640 << 12))
        s_wr.meCheat = 1;
    if (me->m_is_airborne) {
        if (me->m_speed.y <= me->m_terminal_velocity) {
            s32 d = me->m_speed.y < 0 ? -me->m_speed.y : me->m_speed.y;
            s_wr.fall += d;
            if (s_wr.fall > (2000 << 12))
                s_wr.meCheat = 1;
        }
    } else
        s_wr.fall = 0;
    if (vec3_dist(&s_race_goal_pos, &me->m_pos) < (400 << 12)) {
        s_wr.meDone = 1;
        if (!s_wr.meCheat) {
            s_wr.shared = 1;
            coop_wr_send_clk(COOP_WR_C_TOUCH, (u8)coop_world_me(), (u16)coop_world_clock());
            WRST(4);
        }
        coop_log(546, coop_world_me(), coop_world_clock(), 100 + s_wr.meCheat);
    }
}
static void coop_wr_pg_post(daPgRcer_c *p) {
    u8 st = (u8)p->m_action, sp = p->m_action_step, me = (u8)coop_world_me();
    int dec = coop_world_decides(p);
    daPly_c *pm = coop_wr_me();
    if (s_wr.choiceSet) {
        g_msg_choice_result = s_wr.choiceKeep;
        s_wr.choiceSet = 0;
    }
    if (s_wr.st == COOP_WR_PG_WAIT && st == COOP_WR_PG_INIT_TEXT && !coop_wr_busy()) {
        coop_world_claim(s_wr.wid);
        WRST(18);
    }
    if (st == COOP_WR_PG_RACE && !s_wr.launched && dec) {
        coop_wr_race_new(me, (u16)coop_world_clock());
        s_wr.applied = 1;
        coop_wr_send_clk(COOP_WR_C_START, me, s_wr.startClk);
        coop_log(544, me, s_wr.startClk, 1);
    }
    if (p->m_talk_player != pm)
        coop_wr_pg_mine(p, pm); /* (its launcher's own run is its retail check) */
    if (dec && st == COOP_WR_PG_FINAL_TEXT && sp >= 2 && !s_wr.resultOut && s_wr.launched) {
        u8 won = p->m_penguin_won == 0;
        s_wr.result = won;
        s_wr.resultOut = 1;
        coop_wr_send(COOP_WR_C_RESULT, &won, 1);
        WRST(6);
        coop_log(545, won, p->m_player_cheated, 1);
    }
    if (dec && s_wr.st == COOP_WR_PG_FINAL_TEXT && s_wr.sp == 2 && sp == 3 && !p->m_penguin_won && !s_wr.starOut)
        coop_wr_star_out((u8)(((p->create_param >> 8) & 15) | 0x40), &p->m_pos);
    s_wr.st = st;
    s_wr.sp = sp;
}
static int coop_wr_pg_behavior(daPgRcer_c *p) {
    int r;
    if (!coop_world_on()) {
        /* (as Koopa's above) its launcher's parked body (coop_wr_pg_start) no talker: its final text waited at the
           slide's end for that body to come near (racing_penguin.cpp:562-570) */
        if (g_players[0] != 0 && p->m_talk_player != 0 && p->m_talk_player != g_players[0])
            p->m_talk_player = g_players[0];
        return ((int (*)(daPgRcer_c *))COOP_WR_BODY(s_t_pg))(p);
    }
    coop_wr_pg_pre(p);
    r = ((int (*)(daPgRcer_c *))COOP_WR_BODY(s_t_pg))(p);
    coop_wr_pg_post(p);
    return r;
}
static void coop_wr_pg_put(const dActor_c *a, u8 *d) {
    const daPgRcer_c *p = (const daPgRcer_c *)a;
    s32 v = p->m_horz_speed >> 12;
    coop_world_put_pos(a, d);
    d[11] = (u8)((p->m_action & 15) | (p->m_action_step << 4));
    d[12] = (u8)p->m_path_node_index;
    d[13] = (u8)(v < 0 ? 0 : v > 255 ? 255 : v);
    d[14] = (u8)((p->m_penguin_finished ? 1 : 0) | (p->m_player_finished ? 2 : 0) | (p->m_player_cheated ? 4 : 0) |
                 (p->m_penguin_won ? 8 : 0) | (s_wr.launched ? 16 : 0));
    d[15] = p->m_penguin_checkpoints;
}
static int coop_wr_pg_want(const dActor_c *a) {
    return ((const daPgRcer_c *)a)->m_action != COOP_WR_PG_WAIT || (coop_world_clock() & 63) == 0;
}
/* (x187) its race launched there, not told here: x148's ask (coop_wr_nk_take's), the penguin's. A newcomer in its
   race (CCM's slide) had no race of it, as Koopa's (B's review of x148) */
static u8 s_pg_ask;
static void coop_wr_pg_take(dActor_c *a, const u8 *d, s32 age) {
    daPgRcer_c *p = (daPgRcer_c *)a;
    u8 st = d[11] & 15, idx = d[12];
    coop_wr_follow(a, 2);
    s_wr.rst = st;
    WRST(11);
    if ((d[14] & 16) && !s_wr.launched && (s_pg_ask++ & 15) == 0)
        coop_wr_send(COOP_WR_C_ASK, 0, 0);
    if (p->m_action == COOP_WR_PG_RACE && st == COOP_WR_PG_RACE && s_wr.applied) {
        coop_world_take_pos(a, d, age);
        if (idx != (u8)p->m_path_node_index && idx > 0 && idx < p->m_path.count_points()) {
            FxVec3 n;
            p->m_path_node_index = idx;
            p->m_path.get_node(n, idx);
            p->m_path_dist = vec3_dist(&p->m_pos, &n);
            p->m_target_ang_y = vec3_horz_angle(&p->m_pos, &n);
        }
        p->m_horz_speed = (s32)d[13] << 12;
        p->m_penguin_checkpoints = d[15];
        if (d[14] & 2)
            p->m_player_finished = 1;
    } else if (p->m_action == COOP_WR_PG_RACE && st >= COOP_WR_PG_FINISH && s_wr.applied) {
        p->m_penguin_finished = 1;
        p->m_penguin_won = (d[14] & 8) != 0;
        p->set_state(COOP_WR_PG_FINISH); /* (there on the decider's screen) */
        coop_wr_take_place(a, d, age);
        WRST(12);
    } else if (p->m_action >= COOP_WR_PG_FINISH && st >= COOP_WR_PG_FINISH)
        coop_wr_take_place(a, d, age);
}
static void coop_wr_pg_event(dActor_c *a, const CoopWorldEv *e) {
    daPgRcer_c *p = (daPgRcer_c *)a;
    u8 me = (u8)coop_world_me();
    coop_wr_follow(a, 2);
    WRST(2);
    switch (e->arg[0]) {
    case COOP_WR_C_START:
        if (s_wr.launched && s_wr.launcher == e->arg[1])
            break;
#if WR_DROP
        if (e->arg[1] == me) {
            coop_wr_send(COOP_WR_C_DROP, 0, 0); /* (x193, as Koopa's) ours told back and we have none: our level began anew */
            break;
        }
#endif
        if (s_wr.launched && s_wr.launcher == me && coop_wr_pg_racing(p))
            break;
        coop_wr_race_new(e->arg[1], (u16)coop_w_get16(e->arg + 2));
        s_wr.applied = 0;
        if (coop_world_owner(s_wr.wid) == me) {
            coop_world_give(s_wr.wid, e->arg[1]);
            WRST(19);
        }
        coop_log(547, e->arg[1], s_wr.startClk, 100 + p->m_action);
        break;
#if WR_DROP
    case COOP_WR_C_DROP:
        /* (x193, B's review of x187) its launcher's race gone there (its level begun anew), still on here: over here too,
           as Koopa's (coop_wr_nk_drop). The penguin where init_resources put it (its path's first node, the next one
           ahead), waiting, its marks clean; the race state clean at the next follow (its id gone). Waiting or racing
           only: past its run the race ends as it is (its talk dropped, its player held: st_talk waits for a message) */
        if (s_wr.launched && s_wr.launcher == e->from && s_wr.result == 0xff &&
            (p->m_action == COOP_WR_PG_WAIT || coop_wr_pg_racing(p))) {
            p->m_path_node_index = 0;
            p->m_path.get_node(p->m_pos, 0);
            p->advance_path_node();
            coop_wr_pg_clean(p, COOP_WR_PG_WAIT);
            s_wr.id = 0;
        }
        break;
#endif
    case COOP_WR_C_TOUCH:
        WRST(5);
        s_wr.shared = 1;
        if (coop_world_decides(p) && s_wr.result == 0xff) {
            if (!p->m_penguin_finished)
                p->m_player_finished = 1; /* (another player at the goal first: as its launcher would be) */
            else if (!(p->m_action == COOP_WR_PG_FINAL_TEXT && p->m_action_step >= 2))
                p->m_penguin_won = 0; /* (there before it on its screen, here before its result) */
        }
        coop_log(548, e->arg[1], (s32)coop_w_get16(e->arg + 2), 100 + p->m_action);
        break;
    case COOP_WR_C_RESULT:
        WRST(7);
        s_wr.result = e->arg[1] ? 1 : 0;
        if (!coop_world_decides(p))
            p->m_penguin_won = s_wr.result != 1;
        coop_log(549, s_wr.result, 100 + p->m_action, p->m_action_step);
        break;
    case COOP_WR_C_ASK:
        coop_wr_retell(); /* (x187: ours to tell, its decider's alone) */
        break;
    case COOP_WR_C_STAR:
        coop_wr_star_in(a, e);
        break;
    }
}
static CoopWorldClass s_cls_pg = {PROFILE_PENGUIN_RACER, 16, COOP_WCF_ALWAYS, coop_wr_pg_put, coop_wr_pg_take, coop_wr_pg_event,
                                  coop_wr_pg_want};
/* (WP-C, the coordinator 27/12 22:16; DESYNC.md: CCM's slide, a BLUE_COIN 3000 from its copies 11.5 s, 4P) the slide's
   blue coin at its top (did 77, param 0x45: behaviour 5, coin.cpp's state_launch_near_player) waits for the closest
   player within 600, then flies off at that one's speed (20..40, doubled here), hopping at each landing, its heading
   turned by the walls, killed with its death bit 450 frames on: each console's at its own time, at its own player's
   speed. Its flight from its decider (the level's authority: no owner, no claim) to every console, near it or not
   (COOP_WCF_ALWAYS: the copies 3000 apart), as long as it flies: its place (the walkers' snapshot, 3/4 of the gap or
   at once), its heading, its speeds, its frames left, a copy not gone yet gone as it. Waiting, none goes out; dead,
   its KILL. Out: the place's 11 bytes, d[6] its heading instead of its spin; d[11] m_horz_speed >> 4; d[13] the
   frames left, bit 15 gone; d[15] m_speed.y in units. */
struct CoopWrCoinBits { u8 active : 1; u8 sound : 1; u8 bounces : 3; u8 floor : 3; }; /* (coin.cpp's CoinFlagBits) */
#define COOP_WR_BC_GONE(c) (((CoopWrCoinBits *)&(c)->m_coin_flags)->bounces != 0)
static void coop_wr_bc_put(const dActor_c *a, u8 *d) {
    daCoin_c *c = (daCoin_c *)a;
    s32 v = a->m_speed.y >> 12;
    coop_world_put_pos(a, d);
    coop_w_put16(d + 6, (u16)a->m_prev_angle.y);
    coop_w_put16(d + 11, (u32)(a->m_horz_speed >> 4));
    coop_w_put16(d + 13, (c->m_disappear_timer & 0x7fff) | (COOP_WR_BC_GONE(c) ? 0x8000 : 0));
    d[15] = (u8)(s8)(v > 127 ? 127 : v < -127 ? -127 : v);
}
static void coop_wr_bc_take(dActor_c *a, const u8 *d, s32 age) {
    daCoin_c *c = (daCoin_c *)a;
    s16 spin = a->m_angle.y;
    u32 t = coop_w_get16(d + 13);
    s32 left = (s32)(t & 0x7fff) - age;
    coop_world_take_pos(a, d, age);
    a->m_angle.y = spin; /* (d[6]: its heading) */
    a->m_prev_angle.y = (s16)coop_w_get16(d + 6);
    a->m_horz_speed = (s32)coop_w_get16(d + 11) << 4;
    a->m_speed.y = (s32)(s8)d[15] << 12;
    if ((t & 0x8000) && !COOP_WR_BC_GONE(c)) { /* (gone there, not yet here: gone as there) */
        ((CoopWrCoinBits *)&c->m_coin_flags)->bounces = 1;
        c->m_with_mesh_clsn.set_lim_mov_flag();
    }
    c->m_disappear_timer = (u16)(left > 2 ? left : 2);
}
static int coop_wr_bc_want(const dActor_c *a) {
    const daCoin_c *c = (const daCoin_c *)a;
    return c->m_behavior_type == 5 && COOP_WR_BC_GONE(c);
}
static CoopWorldClass s_cls_bc = {PROFILE_BLUE_COIN, 16, COOP_WCF_ALWAYS, coop_wr_bc_put, coop_wr_bc_take, 0,
                                  coop_wr_bc_want};
/* the slider manager: its jingle ends here too when another console's KILL takes it */
static void coop_wr_slider(void) {
    daSldMng_c *m = s_sld_id != 0 ? (daSldMng_c *)dActor_c::find_with_id(s_sld_id) : 0;
    if (s_sld_id != 0 && (m == 0 || m->should_be_killed)) {
        if (s_sld_timer > 1) { /* (gone before its own end: its music back) */
            Audio::play_sub(NCS_BGM_NAZO, SOUND_VOLUME_MAX, 0, (s32)(21.4 * 4096), false);
            WRST(21);
        }
        s_sld_id = 0;
        return;
    }
    if (m == 0) {
        m = (daSldMng_c *)dActor_c::find_with_actor_id(PROFILE_SLIDER_MANAGER, 0);
        if (m == 0 || m->m_state != 1)
            return;
        s_sld_id = m->unique_id;
    }
    s_sld_timer = m->m_kill_timer;
}
#endif /* WR_PG */

#if WR_NK || WR_PG
static const CoopWorldClass *coop_wr_cls(u16 profile) {
#if WR_NK
    if (profile == PROFILE_RACE_NOKO)
        return &s_cls_nk;
#endif
#if WR_PG
    if (profile == PROFILE_PENGUIN_RACER)
        return &s_cls_pg;
    if (profile == PROFILE_BLUE_COIN)
        return &s_cls_bc; /* (WP-C: the slide's blue coin) */
#endif
    return 0;
}
#endif

#if WR_PSS
/* the slide's star from another console (COOP_WEV_LEVEL, key COOP_WR_K_SLIDE): ours too, once */
static int coop_wr_level_in(const CoopWorldEv *e) {
    FxVec3 p;
    if (e->arg[0] < 0x38 || e->arg[0] >= 0x40)
        return 0;
    if (e->arg[0] != COOP_WR_K_SLIDE)
        return 1;
    WRST(2);
    if (coop_wr_star_live(e->arg[1])) {
        WRST(10);
        return 1;
    }
    coop_wr_get_xyz(e->arg + 2, &p);
    dActor_c::spawn(PROFILE_STAR, e->arg[1], p, 0, -1, -1);
    WRST(15);
    coop_log(551, p.x >> 12, p.y >> 12, p.z >> 12);
    return 1;
}
#endif

/* each frame (its level's overlay loaded): the hooks, a member come in told again, the lab's probe */
static void coop_wr_frame(void) {
    u32 mem;
#if WR_NK
    coop_wr_hook(_ZN7daRNk_c8behaviorEv, (void *)&coop_wr_nk_behavior, s_w_nk, s_t_nk);
    coop_wr_hook(_ZN9daRFlag_c8behaviorEv, (void *)&coop_wr_flag_behavior, s_w_flag, s_t_flag);
    coop_wr_nk_clock(); /* (before the session's test: the clock read every frame) */
#endif
#if WR_PG
    coop_wr_hook(_ZN10daPgRcer_c8behaviorEv, (void *)&coop_wr_pg_behavior, s_w_pg, s_t_pg);
#endif
    if (!coop_world_on()) {
        s_members = 0;
        return;
    }
#if WR_NK
    /* (x191) Koopa's race is the team's: the first player at the flag stops every timer, ours too, at his time, the same
       on every screen (BOT-S1's x148 run: Mario's 0'51"85, Luigi's on to Koopa's 1'13"68). Ours, running yet: not in
       our pause (its end starts it again, stopped here the frame after), nor once Koopa's end stopped it (END) */
    if (s_wr.shared && s_wr.applied && g_race_timer.m_is_running) {
        coop_race_since((u16)(s_wr.touchClk - s_wr.startClk));
        g_race_timer.stop_timer();
    }
#endif
#if WR_PG
    coop_wr_slider();
#endif
    mem = coop_world_members();
    if ((mem & ~s_members) != 0) {
#if WR_NK || WR_PG
        coop_wr_retell(); /* (a member came in: the race told again) */
#endif
#if WR_PSS
        daStar_c *st = coop_wr_star_live(COOP_WR_SLIDE_PARAM); /* (a member came in: the slide's star out here, its too) */
        if (st != 0) {
            coop_wr_slide_send(&st->m_pos);
            WRST(20);
        }
#endif
    }
    s_members = mem;
#if COOP_LOG
    coop_wr_probe();
#endif
}

} /* namespace WR_NS */

#if !WR_NO_PKG
CoopLvPkg WR_PKG = {COOP_LV_MAGIC, WR_LEVEL, {0, 0, 0},
#if WR_NK || WR_PG
                    WR_NS::coop_wr_cls,
#else
                    0,
#endif
                    WR_NS::coop_wr_frame, 0,
#if WR_PSS
                    WR_NS::coop_wr_level_in,
#else
                    0,
#endif
                    0, 0, 0};
#endif

#undef WR_NO_PKG
#undef WR_NS
#undef WR_PKG
#undef WR_LEVEL
#undef WR_NK
#undef WR_PG
#undef WR_PSS
#undef WR_DROP
