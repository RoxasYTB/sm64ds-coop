/* coop_world/w_boo_eye.inc (WP-B3, 27/12): a Mr. I's shots (EYEKUN), and Big Mr. I's (EYEKUN_BOSS), their
   decider's on every console. Included by w_boo.inc in the section of each level with one (B3P(n): that
   level's names): Big Boo's Haunt (three and Big Mr. I), Lethal Lava Land (two), Luigi's course (one).

   Each console ran its own Mr. I: it turns on the spot and sees a player only within 2.2 degrees of its
   facing (look_for_player), then turns to it, and its shot timer runs down while it stands still; at zero
   it blinks twice (start_eye_anim, update_eye_anim) and shoots at the blink's end (st_attack_main: its
   beam, EYEKUN_BEAM, and its sound). Its facing, its target and its timer were each console's own (G7a's
   class streams no facing: its turns would add up to a dizzy fall), so a beam came on one console alone
   (DESYNC.md, LLL 2P, 21:34: 2.0 s at 364 from Luigi, none on Mario's screen).
   Now the console that decides a Mr. I (its class's: the nearest player's for one, the authority's for
   Big Mr. I) tells each blink as it begins (B3_LV_EYE_BLINK, a COOP_WEV_LEVEL on its wid: at that player,
   its facing; the core hands it to the level's packages' level_in: nothing resident); on the others it never begins
   one of its own (its timer held), and blinks by that word: in its attack, at that player, facing that
   way (its turn not counted as one: m_turn_ref_angle_y too). At the blink's end its own update shoots,
   as retail's: its beam and its sound on every console, a link's delay apart. What it hurts: each
   console's own player, as before (daEyBm_c::hurt_player). A beam bursts on that player only (a
   puppet marks no object here, cc.inc): elsewhere it flew through the puppet for its whole life, 4 s
   more there (G12's scanner, e2 27/12 23:47: "only EYEKUN_BEAM"). Ending it by a puppet (f5c091e) was
   wrong both ways, the puppet a link behind its player (l43lean e1a, 28/12 02:08: ends 156 and 183 vbl
   apart, one on Luigi's screen alone 1.6 s): a beam Luigi dodged burst on his puppet, one that hit him
   flew past it. Now the console whose player it met says so: a beam of ours gone with life left (not its
   end of life) whose last place was within B3_EYE_GONE of our player burst on it (or on a wall there,
   the same everywhere), and its place and life go out (B3_LV_EYE_END); elsewhere the beam nearest that
   place, of about that life, ends (its life to 1: its own update bursts it, no hurt). A Yoshi that
   swallows one: the same. */
#define B3_EYE_T(e) (&(e)->m_shot_timer) /* [0] its shot timer, [1] its blink's step (m_sub_state) */
#define B3_BM_N 6 /* (beams followed at once: a level's Mr. I's, a few each) */
static B3Beam B3P(bm)[B3_BM_N]; /* (our beams last frame; bss: 0 at each entry) */
/* last frame's beams gone since: one that burst by our player, its place out */
static void B3P(beams_gone)(void) {
    daPly_c *me = g_players[0];
    B3Beam *m;
    dActor_c *b;
    FxVec3 p;
    CoopWorldEv ev;
    for (m = B3P(bm); m < B3P(bm) + B3_BM_N; m++) {
        if (m->id == 0 || ((b = dActor_c::find_with_id(m->id)) != 0 && !b->should_be_killed))
            continue;
        p.x = (s32)m->p[0] << 12;
        p.y = (s32)m->p[1] << 12;
        p.z = (s32)m->p[2] << 12;
        if (m->life > 1 && me != 0 && vec3_dist(&me->m_pos, &p) >> 12 < B3_EYE_GONE) {
            MI_CpuClear8(&ev, sizeof(ev));
            ev.type = COOP_WEV_LEVEL;
            ev.wid = COOP_WID_NONE;
            ev.arg[0] = B3_LV_EYE_END;
            coop_w_put16(ev.arg + 1, (u32)(u16)m->p[0]);
            coop_w_put16(ev.arg + 3, (u32)(u16)m->p[1]);
            coop_w_put16(ev.arg + 5, (u32)(u16)m->p[2]);
            ev.arg[7] = (u8)m->life; /* (150 at most) */
            coop_world_send(&ev);
        }
        m->id = 0;
    }
}
static void B3P(beam_seen)(const daEyBm_c *b) { /* (a beam now: its slot) */
    B3Beam *m, *f = 0;
    for (m = B3P(bm); m < B3P(bm) + B3_BM_N; m++) {
        if (m->id == b->unique_id) {
            f = m;
            break;
        }
        if (m->id == 0 && f == 0)
            f = m;
    }
    if (f == 0)
        return; /* (all followed: this one not) */
    f->id = b->unique_id;
    f->p[0] = (s16)(b->m_pos.x >> 12);
    f->p[1] = (s16)(b->m_pos.y >> 12);
    f->p[2] = (s16)(b->m_pos.z >> 12);
    f->life = b->m_life_timer;
}

/* each frame of a session: a copy holds its timer (no blink of its own: 85 or 84 after its update, never 83,
   so one that becomes the decider in the middle of the blink it was told does not tell it again); ours tells
   its blink as it begins (start_eye_anim sets the timer: told, one less; its shot sets it again, at rest) */
static void B3P(eyes)(void) {
    dActor_c *a;
    if (!coop_world_on())
        return;
    B3P(beams_gone)();
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        daEykn_c *e = (daEykn_c *)a;
        u8 *t = B3_EYE_T(e);
        u32 k = (u32)(a->actor_id_value - PROFILE_EYEKUN);
        if (k == PROFILE_EYEKUN_BEAM - PROFILE_EYEKUN) { /* (a beam: followed) */
            if (!a->should_be_killed)
                B3P(beam_seen)((const daEyBm_c *)a);
            continue;
        }
        if (k > 1u)
            continue; /* (a Mr. I, Big Mr. I) */
        if (!coop_world_decides(a) || (e->m_target != 0 && g_player_health[e->m_target->m_player_no] < 0x100))
            t[0] = B3_EYE_SHOT_DELAY + 2; /* (its target dead too: QA's eyed on l49lean, 06:54:42, a shot on Luigi's
               screen alone at his body as it closed; on Mario's its copy, nobody near it, slept in its blink) */
        else if (t[0] == B3_EYE_SHOT_DELAY && t[1] != 0 && e->mStateID == B3_EYE_ATTACK) {
            CoopWorldEv ev; /* (its arg[4..7] not read) */
            ev.type = COOP_WEV_LEVEL;
            ev.wid = coop_world_wid(a);
            ev.arg[0] = B3_LV_EYE_BLINK;
            ev.arg[1] = (u8)coop_world_aid_of(e->m_target); /* (none: 0xff, a player nowhere: nobody plays it) */
            *(u16 *)&ev.arg[2] = (u16)a->m_angle.y; /* (arg[2..3], aligned: the event's u16 wid before them) */
            coop_world_send(&ev);
            t[0] = B3_EYE_SHOT_DELAY - 1; /* (an unshared one's: about no object, nobody plays it) */
        }
    }
}
/* a member's Mr. I begins its blink (a COOP_WEV_LEVEL on its wid: the level's packages' level_in, in turn):
   ours blinks, at that player, its way */
static int B3P(eye_in)(const CoopWorldEv *ev) {
    daEykn_c *e;
    daPly_c *p;
    if (ev->type != COOP_WEV_LEVEL)
        return 0;
    if (ev->arg[0] == B3_LV_EYE_END) { /* a beam burst on a member's player: ours nearest that place, of about its life, ends */
        dActor_c *a = 0, *n = 0;
        FxVec3 q;
        u32 d, best = B3_EYE_NEAR;
        q.x = (s32)(s16)coop_w_get16(ev->arg + 1) << 12;
        q.y = (s32)(s16)coop_w_get16(ev->arg + 3) << 12;
        q.z = (s32)(s16)coop_w_get16(ev->arg + 5) << 12;
        while ((a = dActor_c::find_with_actor_id(PROFILE_EYEKUN_BEAM, a)) != 0)
            if (!a->should_be_killed &&
                (u32)(ev->arg[7] + B3_EYE_YOUNG - ((daEyBm_c *)a)->m_life_timer) <= B3_EYE_YOUNG + B3_EYE_OLD &&
                (d = (u32)(vec3_dist(&a->m_pos, &q) >> 12)) < best) {
                best = d;
                n = a;
            }
        if (n != 0) {
            ((daEyBm_c *)n)->m_life_timer = 1; /* (its update bursts it: no hurt, its burst seen) */
            B3P(beam_seen)((const daEyBm_c *)n); /* (its life 1 followed: its going not told back) */
        }
        return 1;
    }
    if (ev->arg[0] != B3_LV_EYE_BLINK)
        return 0;
    e = (daEykn_c *)coop_world_find(ev->wid);
    if (e != 0 && e->actor_id_value >> 1 == PROFILE_EYEKUN >> 1 && e->mStateID != B3_EYE_DIE &&
        (p = coop_world_player(ev->arg[1])) != 0) { /* (a Mr. I or Big Mr. I (262, 263; 264 its beam), alive) */
        u16 y = *(const u16 *)&ev->arg[2];
        e->set_state(B3_EYE_ATTACK); /* (st_attack_init: its timers, its eye at rest) */
        e->m_target = p;
        e->m_turn_ref_angle_y = (s16)y;
        e->m_angle.y = (s16)y;
        e->start_eye_anim(); /* (its blink begun: BLINK_STEP_CLOSE_1, from the rest set_state left) */
    } /* (only its decider tells: a word to one that decides too, as a claim moves, blinks it once more) */
    return 1;
}
