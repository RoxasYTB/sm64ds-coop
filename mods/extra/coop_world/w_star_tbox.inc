/* coop_world/w_star_tbox.inc: WP-S's treasure chests (TREASURE_BOX: Jolly
   Roger Bay's cave, its ship, Dire, Dire Docks), in the overlay of a level
   that has them (CORE-API.md §10): w_star.inc includes it inside that level's
   section, with COOP_WPT(n) its names (coop_lvNN_t_n), and puts its frame and
   its level_in in that level's CoopLvPkg.
   The chests open in their order, the level's: one console rules, the
   authority. Our player's touch plays here as retail does (a prediction) and
   goes out (TOUCH; never a HIT: coop_wps_meet). The authority plays each touch
   on its own copy, in the order they reach it, and its verdict goes out
   (VERDICT: the chests open after it, the one touched, wrong or not, by whom).
   Each console makes its chests the verdict's: opened (their sounds, the last
   one's star 45 frames later, as retail), closed; a wrong one's buzzer. A chest
   our player touched, its verdict not here yet, stays as we played it. Our
   player is shocked by its wrong touch here (retail), or by a verdict that
   says wrong a touch we played right (with retail's buzzer and 90 frames).
   The authority rules once it knows every member (coop_wps_auth: a console
   arriving takes itself for it until then, and rules nothing); our touches
   out by then are its own verdicts. Its chests go out (SYNC: opened as they
   stand, no sound; the last one's star if it is still to come) to a console
   arriving, when the authority is handed over (our touches still out go to
   the new one), and when another one's verdict came to it once it had ruled
   (two authorities, a moment). An authority that has ruled nothing yet plays
   what comes as the others do (then its chests to everyone, if they changed).
   Nothing const here, no switch. */
#ifndef COOP_WPS_C_TBOX /* (once; its headers: w_star.inc's, out of the sections) */
#define COOP_WPS_C_TBOX 0x27 /* the chests: arg[1] its op (COOP_WPT_*), arg[2] the chest's order, arg[3] the chests
                                open after it (bit order - 1), arg[4] by aid, arg[5] 1: wrong (SYNC: the last chest's
                                frames to its star, 0: none to come) */
#define COOP_WPT_TOUCH   0
#define COOP_WPT_VERDICT 1
#define COOP_WPT_SYNC    2
#define COOP_WPT_CLOSED  0 /* (treasure_chest.cpp's TBOX_STATE_*) */
#define COOP_WPT_OPENING 1
#define COOP_WPT_OPEN    2
#define COOP_WPT_WRONG_FRAMES 90 /* (OBJ_TBOX_WRONG_ORDER_FRAMES: its buzzer 2 frames on) */
#define COOP_WPT_STAR_FRAMES  45 /* (OBJ_TBOX_STAR_DELAY_FRAMES: the last chest open, its star) */
#define COOP_WPT_CLIP 0x1        /* (treasure_chest.cpp's MFLAG_CLIP_BEHAVIOR) */
#define COOP_WPT_N 8
#define COOP_WPT_NONE 0xff
#define COOP_WPT_ICON_POWER 2 /* (game_actor.cpp's STAR_MARKER_POWER_STAR: a star not taken when its marker was set) */
extern dActor_c *g_star_markers[]; /* (stage_scene.cpp: the map's star marks, each its actor) */
extern u8 g_star_marker_types[];    /* (their kinds) */
int is_star_collected_in_cur_level(int star_idx); /* (stage_scene.cpp) */
#endif

static struct {
    u32 plyId;            /* our player's unique_id: another one, another stage */
    CoopWpa a;            /* (w_star.inc: the authority as we see it) */
    u8 st[COOP_WPT_N];    /* each chest's state a frame ago (by its order - 1; 0xff: not seen yet) */
    u8 tm[COOP_WPT_N];    /* its timer a frame ago (at most 255) */
    u8 pend, shocked;     /* our touches waiting for their verdict; those of them our player was shocked by here */
    u8 forced, star;      /* chests a verdict changed this frame (not our touch); (a SYNC being played) the last
                             chest's frames to its star */
} COOP_WPT(s);

static daObjTbox_c *COOP_WPT(nth)(u32 order, int *n) { /* the chest of that order (0: none), *n the chests */
    dActor_c *a;
    daObjTbox_c *b = 0;
    *n = 0;
    for (a = dActor_c::find_with_actor_id(PROFILE_TREASURE_BOX, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_TREASURE_BOX, a)) {
        (*n)++;
        if (((daObjTbox_c *)a)->m_order == order)
            b = (daObjTbox_c *)a;
    }
    return b;
}
static u32 COOP_WPT(mask)(void) { /* the chests open here (opening or open) */
    dActor_c *a;
    u32 m = 0, k;
    for (a = dActor_c::find_with_actor_id(PROFILE_TREASURE_BOX, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_TREASURE_BOX, a))
        if ((k = ((daObjTbox_c *)a)->m_order - 1) < COOP_WPT_N && ((daObjTbox_c *)a)->m_state != COOP_WPT_CLOSED)
            m |= 1u << k;
    return m;
}
static void COOP_WPT(out)(u32 op, u32 order, u32 by, u32 wrong) {
    CoopWorldEv e;
    if (op != COOP_WPT_TOUCH)
        COOP_WPT(s).a.ruled = 1;
    MI_CpuClear8(e.arg, sizeof(e.arg));
    e.arg[0] = COOP_WPS_C_TBOX;
    e.arg[1] = (u8)op;
    e.arg[2] = (u8)order;
    e.arg[3] = (u8)COOP_WPT(mask)();
    e.arg[4] = (u8)by;
    e.arg[5] = (u8)wrong;
    coop_wps_send(&e, COOP_WID_NONE);
}
/* b opened here by a verdict (quiet: as it stands, its animation done, no sound; the last one's star only if a
   SYNC says it is still to come) */
static void COOP_WPT(open)(daObjTbox_c *b, int n, int quiet) {
    daPly_c *me = g_players[0];
    COOP_WPT(s).forced |= (u8)(1u << (b->m_order - 1));
    if (quiet) {
        b->m_is_last_chest = b->m_order == n && COOP_WPT(s).star != 0;
        b->set_state(COOP_WPT_OPEN);
        b->m_anm_model.curr_frame = (s32)(b->m_anm_model.get_frame_count() - 1) << 12;
        if (b->m_is_last_chest) {
            b->m_state_timer = COOP_WPT(s).star;
            b->m_flags &= ~COOP_WPT_CLIP; /* (as retail's last chest: its open state runs, to its star) */
        } else if (b->m_order == n && b->m_tracked_star_id >= 0 && g_star_markers[b->m_tracked_star_id] == b)
            b->untrack_star(b->m_tracked_star_id); /* (WP-S 28/12, QA's JRB 1) its star out there already, or taken: its
                mark went there with it (untrack_and_spawn_star, its star's own, gone at its take); kept here, it blinked
                on our map after the take (a chest with no star: its id 0, unset, another's slot) */
        return;
    }
    b->m_is_last_chest = b->m_order == n; /* (its star 45 frames after, as retail) */
    if (b->m_is_last_chest) {
        COOP_ACTOR_CINE(b) = (u8)((COOP_ACTOR_CINE(b) & ~7) | g_coop_cine_ctx); /* (its toucher's: its star's cinematic its own) */
        b->spawn_sound_obj(0);
    } else
        sound_play_bank2_2_d(NCS_SE_SYS_CORRECT_CHIME);
    play_bank3_sound_at_position(me != 0 && me->m_is_underwater ? NCS_SE_SCT_BOXOPEN_WATER : NCS_SE_SCT_BOXOPEN, &b->m_cam_space_pos);
    b->set_state(COOP_WPT_OPENING);
}
/* every chest made mask's (keep: our touches waiting for their verdict), quiet as COOP_WPT(open): the chests changed */
static u32 COOP_WPT(apply)(u32 mask, u32 keep, int quiet) {
    dActor_c *a;
    int n;
    u32 k, ch = 0;
    COOP_WPT(nth)(0, &n);
    for (a = dActor_c::find_with_actor_id(PROFILE_TREASURE_BOX, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_TREASURE_BOX, a)) {
        daObjTbox_c *b = (daObjTbox_c *)a;
        if ((k = b->m_order - 1) >= COOP_WPT_N || (keep >> k & 1))
            continue;
        if ((mask >> k & 1) && b->m_state == COOP_WPT_CLOSED) {
            COOP_WPT(open)(b, n, quiet);
            ch |= 1u << k;
        } else if (!(mask >> k & 1) && b->m_state != COOP_WPT_CLOSED) {
            COOP_WPT(s).forced |= (u8)(1u << k);
            b->set_state(COOP_WPT_CLOSED);
            ch |= 1u << k;
        }
    }
    return ch;
}
/* the authority: by's touch of the chest of that order, played on our copy as retail does, its verdict out */
static void COOP_WPT(rule)(u32 order, u32 by) {
    int n;
    daObjTbox_c *b = COOP_WPT(nth)(order, &n);
    u32 wrong = 0, m, c = 1;
    if (b == 0)
        return;
    if (b->m_state == COOP_WPT_CLOSED) {
        for (m = COOP_WPT(mask)(); m != 0; m &= m - 1)
            c++;
        if (c == order)
            COOP_WPT(open)(b, n, 0); /* (retail's open_count + 1 == m_order) */
        else {
            wrong = 1;
            COOP_WPT(apply)(0, 0, 1); /* (all closed, as retail) */
            sound_play_bank2_2_d(NCS_SE_SYS_BUZZER); /* (another's wrong touch: its buzzer here too) */
        }
    }
    COOP_WPT(out)(COOP_WPT_VERDICT, order, by, wrong);
}
/* our player's touch here (retail's: right or wrong, played already) */
static void COOP_WPT(touched)(u32 order, u32 wrong) {
    u32 me = (u32)coop_world_me(), bit = 1u << (order - 1);
    if (COOP_WPT(s).a.sure) {
        COOP_WPT(out)(COOP_WPT_VERDICT, order, me, wrong); /* (ours is the verdict) */
        return;
    }
    COOP_WPT(s).pend |= (u8)bit;
    if (wrong)
        COOP_WPT(s).shocked |= (u8)bit;
    else
        COOP_WPT(s).shocked &= (u8)~bit;
    COOP_WPT(out)(COOP_WPT_TOUCH, order, me, wrong);
}
/* the authority's chests out as they stand (its last one's star still to come: its frames) */
static void COOP_WPT(sync)(void) {
    int n;
    daObjTbox_c *b;
    u32 f = 0;
    COOP_WPT(nth)(0, &n);
    if ((b = COOP_WPT(nth)((u32)n, &n)) != 0 && b->m_is_last_chest && b->m_state != COOP_WPT_CLOSED) {
        f = b->m_state_timer;
        if (b->m_state == COOP_WPT_OPENING) /* (the rest of its opening, then its 45 frames) */
            f = COOP_WPT_STAR_FRAMES + (u32)(b->m_anm_model.get_frame_count() - 1 - (b->m_anm_model.curr_frame >> 12));
    }
    COOP_WPT(out)(COOP_WPT_SYNC, 0, (u32)coop_world_me(), f < 255 ? f : 255);
}

/* ---- each frame, before the stage runs ---- */
static void COOP_WPT(frame)(void) {
    daPly_c *me = g_players[0];
    dActor_c *a;
    u32 r, k;
    if (me == 0)
        return;
    if (me->unique_id != COOP_WPT(s).plyId) {
        MI_CpuClear8(&COOP_WPT(s), sizeof(COOP_WPT(s)));
        MI_CpuFill8(COOP_WPT(s).st, COOP_WPT_NONE, sizeof(COOP_WPT(s).st));
        COOP_WPT(s).a.auth = COOP_WPT_NONE;
        COOP_WPT(s).plyId = me->unique_id;
    }
    for (a = dActor_c::find_with_actor_id(PROFILE_TREASURE_BOX, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_TREASURE_BOX, a)) {
        daObjTbox_c *b = (daObjTbox_c *)a;
        u32 s = (u32)b->m_state, t = b->m_state_timer;
        /* (WP-S 28/12, QA's JRB 1 in 2J and 4J, l54/l55lean: the star's mark blinking on the bay's maps after its take
           in the ship) its star taken over there, never out of this chest here: its mark goes once its bit is in our
           save (the save's words), as at its taker's. One taken before we came stays retail's (its kind collected) */
        if (b->m_tracked_star_id >= 0 && g_star_markers[b->m_tracked_star_id] == b &&
            g_star_marker_types[b->m_tracked_star_id] == COOP_WPT_ICON_POWER && is_star_collected_in_cur_level(b->mStarID))
            b->untrack_star(b->m_tracked_star_id);
        if ((k = b->m_order - 1) >= COOP_WPT_N)
            continue;
        if (COOP_WPT(s).st[k] != COOP_WPT_NONE && !(COOP_WPT(s).forced >> k & 1) && coop_world_on()) {
            if (COOP_WPT(s).st[k] == COOP_WPT_CLOSED && s == COOP_WPT_OPENING)
                COOP_WPT(touched)(k + 1, 0); /* (only our player meets a chest here: no HIT of theirs plays) */
            else if (s == COOP_WPT_CLOSED && t == COOP_WPT_WRONG_FRAMES && COOP_WPT(s).tm[k] != COOP_WPT_WRONG_FRAMES)
                COOP_WPT(touched)(k + 1, 1); /* (its 90 frames just set: a chest not running keeps them) */
        }
        COOP_WPT(s).st[k] = (u8)s;
        COOP_WPT(s).tm[k] = (u8)(t < 255 ? t : 255);
    }
    COOP_WPT(s).forced = 0;
    r = coop_wps_auth(&COOP_WPT(s).a);
    if (r & COOP_WPA_OFF)
        COOP_WPT(s).pend = 0;
    if (r & (COOP_WPA_LOST | COOP_WPA_SURE)) { /* (our touches waiting: to the new authority; or ours, the verdicts) */
        for (k = 0; k < COOP_WPT_N; k++)
            if (COOP_WPT(s).pend >> k & 1)
                COOP_WPT(out)(r & COOP_WPA_SURE ? COOP_WPT_VERDICT : COOP_WPT_TOUCH, k + 1, (u32)coop_world_me(), COOP_WPT(s).shocked >> k & 1);
        if (r & COOP_WPA_SURE)
            COOP_WPT(s).pend = COOP_WPT(s).shocked = 0;
    }
    if (r & COOP_WPA_SYNC)
        COOP_WPT(sync)();
}
/* a COOP_WEV_LEVEL: 1 it was the chests' */
static int COOP_WPT(in)(const CoopWorldEv *e) {
    daPly_c *me = g_players[0];
    u32 op = e->arg[1], order = e->arg[2], mask = e->arg[3], by = e->arg[4], wrong = e->arg[5], bit, cool = 0, ch;
    int n;
    daObjTbox_c *b;
    if (e->arg[0] != COOP_WPS_C_TBOX)
        return 0;
    if (me == 0 || order > COOP_WPT_N)
        return 1;
    if (op == COOP_WPT_TOUCH) {
        if (order != 0 && COOP_WPT(s).a.sure)
            COOP_WPT(rule)(order, by);
        return 1;
    }
    if (!coop_wps_auth_in(&COOP_WPT(s).a))
        return 1; /* (another one ruled as the authority too, a moment: our chests again, once it knows) */
    if (op == COOP_WPT_SYNC) {
        COOP_WPT(s).star = (u8)wrong;
        ch = COOP_WPT(apply)(mask, COOP_WPT(s).pend, 1);
        COOP_WPT(s).star = 0;
    } else {
        bit = order != 0 ? 1u << (order - 1) : 0;
        if (by == (u32)coop_world_me() && (COOP_WPT(s).pend & bit)) {
            COOP_WPT(s).pend &= (u8)~bit;
            if ((cool = wrong && !(COOP_WPT(s).shocked & bit)) != 0)
                me->shock(me->m_is_metal ? 0 : 1); /* (a touch we played right: the verdict's shock) */
            COOP_WPT(s).shocked &= (u8)~bit;
        } else if (wrong && by != (u32)coop_world_me())
            sound_play_bank2_2_d(NCS_SE_SYS_BUZZER); /* (another's wrong touch) */
        g_coop_cine_ctx = (u8)((by & 3) + 1); /* (its toucher's cinematic, not the authority's) */
        ch = COOP_WPT(apply)(mask, COOP_WPT(s).pend, 0);
        g_coop_cine_ctx = (u8)(e->from + 1);
        if (cool && (b = COOP_WPT(nth)(order, &n)) != 0) {
            b->m_state_timer = COOP_WPT_WRONG_FRAMES; /* (its buzzer 2 frames on, its 90 frames: retail's) */
            COOP_WPT(s).forced |= (u8)bit;
        }
    }
    if (ch != 0 && COOP_WPT(s).a.sure)
        COOP_WPT(s).a.syncT = 1; /* (ours, with it: everyone's) */
    return 1;
}
/* (WP-C, coordinator 27/12 19:19, B's NÉ) the bubble a chest gives a player under water (treasure_chest.cpp's
   update_opening: OBJ_ABUKU, param 0, at its reveal, its call site writing in it): made by one console, its maker's
   decider (the chest's), the others' copy made at its place (MAKE; their own born dead, DEAD). With its wid a player's
   touch goes out (a HIT) and pops it on every console, as it pops it here (a puppet marks nothing, cc.inc); the
   decider's DESPAWN is the net. The copy the core makes (made 1; the decider's own: its call site wrote it): up at
   the call site's half a unit a frame. */
static void COOP_WPT(abuku_born)(dActor_c *a, dActor_c *parent, int made) {
    (void)parent;
    if (made == 1)
        a->m_speed.y = FX32_CONST(0.5);
}
static struct {
    CoopWorldDyn line;
    u16 end; /* (the next line's profile, 0: the table's end, coop_wdyn_in reads no more of it) */
} COOP_WPT(dyn) = {{PROFILE_OBJ_ABUKU, COOP_WDF_MAKE | COOP_WDF_DEAD, 0, 0, COOP_WPT(abuku_born), 0, 0xffff, 0, 0, 0, 0, 0}, 0};
static CoopLvTab COOP_WPT(tab) = {&COOP_WPT(dyn).line};
