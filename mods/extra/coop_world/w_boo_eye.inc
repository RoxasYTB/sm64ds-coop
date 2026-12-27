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
   more there (G12's scanner, e2 27/12 23:47: "only EYEKUN_BEAM"). So within B3_EYE_REACH of a puppet
   it ends there too (its life to 1: its own update bursts it, no hurt), about where its retail
   cylinders meet that player's (35 + 40 apart, aimed 75 over its feet); our own player's, retail's. */
#define B3_EYE_T(e) (&(e)->m_shot_timer) /* [0] its shot timer, [1] its blink's step (m_sub_state) */

/* each frame of a session: a copy holds its timer (no blink of its own: 85 or 84 after its update, never 83,
   so one that becomes the decider in the middle of the blink it was told does not tell it again); ours tells
   its blink as it begins (start_eye_anim sets the timer: told, one less; its shot sets it again, at rest) */
static void B3P(eyes)(void) {
    dActor_c *a;
    if (!coop_world_on())
        return;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        daEykn_c *e = (daEykn_c *)a;
        u8 *t = B3_EYE_T(e);
        u32 k = (u32)(a->actor_id_value - PROFILE_EYEKUN);
        if (k == PROFILE_EYEKUN_BEAM - PROFILE_EYEKUN) { /* (a beam: by a puppet, it ends) */
            for (k = 3; k != 0; k--) /* (the puppets' slots) */
                if (g_players[k] != 0 && vec3_dist(&g_players[k]->m_pos, &a->m_pos) >> 12 < B3_EYE_REACH)
                    ((daEyBm_c *)a)->m_life_timer = 1;
            continue;
        }
        if (k > 1u)
            continue; /* (a Mr. I, Big Mr. I) */
        if (!coop_world_decides(a))
            t[0] = B3_EYE_SHOT_DELAY + 2;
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
    if (ev->type != COOP_WEV_LEVEL || ev->arg[0] != B3_LV_EYE_BLINK)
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
