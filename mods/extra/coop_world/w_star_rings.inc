/* coop_world/w_star_rings.inc: WP-S's water rings, in the overlay of a level
   that has their launchers (CORE-API.md §10): w_star.inc includes it inside
   that level's section, and puts its frame and its level_in in that level's
   CoopLvPkg, with
     COOP_WPR(n)     its names (coop_lvNN_n),
     COOP_WPR_MANTA  1: the level has a manta ray (DDD), 0: jets only.
   A launcher (the manta, a jet) counts the rings passed in a row: at 5, its
   star. Its count is the authority's. Our player's pass plays here as retail
   does (a prediction) and goes out (PASS: the launcher, the ring's slot in its
   list). The authority counts it on its launcher as retail does (the first
   ring anywhere in the list, then each one the next slot; else the row is
   broken), and its count goes out at each change (COUNT: the count, the row's
   slot, the ring passed, by whom). Each console makes its launchers' counts
   the authority's; another's ring passes here too (its fade), with its jingle
   and its number. The star: the authority's launcher puts it, its BORN brings
   it everywhere, at its place; a launcher of another console at 5 waits for it
   (its own star only if none came in COOP_WPR_STAR_WAIT frames: the authority
   gone). Its cinematic is the last counted ring's passer's (the camera rule,
   user 26/12: its launcher's mark at 5, the context of its BORN's star). The
   authority rules once it knows every member (coop_wps_auth: a
   console arriving takes itself for it until then, and rules nothing); our
   passes out by then are its own counts. Its counts go out (COUNT, by nobody)
   to a console arriving, when the authority is handed over (our passes still
   out go to the new one), and when another one's count came to it once it had
   ruled (two authorities, a moment). An authority that has ruled nothing yet
   plays the counts that come as the others do.
   A ring is named by its launcher's wid and its slot in that launcher's list
   (the lists are the same where the launchers run in phase: G12's clock), not
   by a DYN wid.
   Nothing const here (CodeWarrior puts it in .rodata, resident), no switch
   (its table too). Its BSS is cleared at each load of the overlay; a new
   stage in the same overlay clears it too (our player's unique_id). */
#ifndef COOP_WPS_C_RING /* (once; its headers: w_star.inc's, out of the sections) */
#define COOP_WPS_C_RING 0x23 /* the rings: arg[1] its op (COOP_WPR_*), arg[2] the ring's slot (0xff: none), arg[3] the
                                count, arg[4] the row's slot, arg[5] by aid (0xff: nobody), arg[6..7] the launcher's wid */
#define COOP_WPR_PASS  0
#define COOP_WPR_COUNT 1
#define COOP_WPR_GOAL  5   /* (RAY_RING_GOAL, WATER_HAKIDASI_RINGS_NEEDED) */
#define COOP_WPR_DONE  10  /* (RAY_STAR_SPAWNED, WATER_HAKIDASI_RINGS_DONE: its star out) */
#define COOP_WPR_SLOTS 20  /* (RAY_RING_SLOTS, SPAWNED_RING_NUM) */
#define COOP_WPR_STAR_WAIT 150 /* frames a launcher of ours at 5 waits for the authority's star */
#define COOP_WPR_NONE 0xff
typedef struct CoopWprView { /* a launcher's fields (the manta's, a jet's) */
    s32 *count, *read, *delay, *ids;
    dActor_c **hit;
    s32 star, jet;
} CoopWprView;
#endif

static struct {
    u32 plyId;                /* our player's unique_id: another one, another stage */
    CoopWpa a;                /* (w_star.inc: the authority as we see it) */
    u32 spId[2];              /* the launchers (unique_id) */
    s8 spCount[2], spRead[2]; /* their count, their row's slot a frame ago */
    u8 slot[2], by[2], pend[2]; /* (the authority) our pass to tell: its ring's slot, by whom; our pass out, its COUNT not here yet */
    u8 age[2];                /* (the authority) frames to tell our pass with its count as it stands */
    u8 spForced;              /* (bits) */
    u8 cine[2];               /* the camera rule: the last counted ring's passer, aid + 1 (0: none known); its star's
                                 cinematic that player's (its launcher's mark at 5, its BORN's context) */
} COOP_WPR(s);
#if COOP_WPR_BANK
/* (dead 28/12, l53) its code, from here to its end, in OV090, bank 4's second, DDD's (the manta ray's own,
   manta_ray.o; stage_scene.cpp s_level_actor_banks: loaded and dropped with DDD's overlay; tools/fast_mod_build.py
   OV_SECTIONS), not in DDD's overlay: its room in the level slot. Code only: its data, above, stays in DDD's */
#pragma section coop_lv18 end
#pragma define_section coop_ov090 ".coop_ov090" ".coop_ov090_bss" RWX
#pragma section coop_ov090 begin
#endif

/* 1: a is a launcher with rings, its fields in v */
static int COOP_WPR(view)(dActor_c *a, CoopWprView *v) {
#if COOP_WPR_MANTA
    if (a->actor_id_value == PROFILE_MANTA) {
        daManta_c *m = (daManta_c *)a;
        v->count = &m->m_ring_count;
        v->read = &m->m_ring_read;
        v->delay = &m->m_star_delay;
        v->ids = m->m_ring_i_ds;
        v->hit = &m->m_hit_ring;
        v->star = m->mStarID;
        v->jet = 0;
        return 1;
    }
#endif
    if (a->actor_id_value == PROFILE_WATER_HAKIDASI && ((daWater_Hakidasi_c *)a)->m_no_rings == 0) {
        daWater_Hakidasi_c *h = (daWater_Hakidasi_c *)a;
        v->count = &h->m_rings_passed;
        v->read = &h->m_matched_slot;
        v->delay = &h->m_reward_timer;
        v->ids = (s32 *)h->m_spawned_i_ds;
        v->hit = &h->m_passed_ring;
        v->star = h->mStarID;
        v->jet = 1;
        return 1;
    }
    return 0;
}
static int COOP_WPR(k)(const dActor_c *a) { /* a's index among the launchers (-1: no room) */
    int k;
    for (k = 0; k < 2; k++)
        if (COOP_WPR(s).spId[k] == a->unique_id)
            return k;
    for (k = 0; k < 2; k++)
        if (COOP_WPR(s).spId[k] == 0) {
            COOP_WPR(s).spId[k] = a->unique_id;
            return k;
        }
    return -1;
}
/* the live ring in that slot of v's list, still to pass (0: none) */
static daWater_Ring_c *COOP_WPR(at)(const CoopWprView *v, u32 slot) {
    dActor_c *r;
    if (slot >= COOP_WPR_SLOTS || v->ids[slot] == 0 || (r = dActor_c::find_with_id((u32)v->ids[slot])) == 0 ||
        r->actor_id_value != PROFILE_WATER_RING || r->should_be_killed)
        return 0;
    return ((daWater_Ring_c *)r)->m_state == &s_active_state ? (daWater_Ring_c *)r : 0;
}
/* retail's count of ring r passed (manta_ray.cpp, jet_stream.cpp: the first one anywhere in the list, then each one
   the next slot; else the row broken), its jingle and its number */
static void COOP_WPR(step)(dActor_c *a, CoopWprView *v, const dActor_c *r) {
    s32 i = 0;
    if (*v->count >= COOP_WPR_GOAL)
        return;
    if (*v->count == 0) {
        while (i < COOP_WPR_SLOTS && (u32)v->ids[i] != r->unique_id)
            i++;
    } else if ((i = *v->read + 1) >= COOP_WPR_SLOTS)
        i = 0;
    if (i < COOP_WPR_SLOTS && (u32)v->ids[i] == r->unique_id) {
        *v->read = i;
        (*v->count)++;
        sound_play_bank2_2_d(NCS_SE_SYS_SECRETPOINT); /* (the manta's RAY_COLLECT_JINGLE too) */
        a->spawn_number(r->m_pos, (u32)*v->count, false, 0, 0);
        return;
    }
    *v->count = 0;
    *v->read = 0;
}
/* another's ring r passed here: its fade; with no launcher (its own pass's: water_ring.cpp's init_state_passed),
   ours counts nothing of it, and it is not ours (COOP_WPR(ring_frame)) */
static void COOP_WPR(pass)(daWater_Ring_c *r) {
    r->m_spawner = 0;
    r->m_texture_transformer.speed = FX32_CONST(4);
    r->set_state(&s_passed_state);
}
static void COOP_WPR(out)(dActor_c *a, const CoopWprView *v, u32 op, u32 slot, u32 by) {
    CoopWorldEv e;
    if (op == COOP_WPR_COUNT)
        COOP_WPR(s).a.ruled = 1;
    MI_CpuClear8(e.arg, sizeof(e.arg));
    e.arg[0] = COOP_WPS_C_RING;
    e.arg[1] = (u8)op;
    e.arg[2] = (u8)slot;
    e.arg[3] = (u8)*v->count;
    e.arg[4] = (u8)*v->read;
    e.arg[5] = (u8)by;
    coop_wps_put16(e.arg + 6, coop_world_wid(a));
    if (coop_wps_send(&e, COOP_WID_NONE))
        WST(11);
}
/* (the authority) launcher k's count out, with the pass of ours waiting to be told */
static void COOP_WPR(tell)(dActor_c *a, const CoopWprView *v, int k) {
    COOP_WPR(out)(a, v, COOP_WPR_COUNT, COOP_WPR(s).slot[k], COOP_WPR(s).by[k]);
    if (COOP_WPR(s).by[k] != COOP_WPR_NONE)
        COOP_WPR(s).cine[k] = (u8)(COOP_WPR(s).by[k] + 1);
    COOP_WPR(s).slot[k] = COOP_WPR(s).by[k] = COOP_WPR_NONE;
    COOP_WPR(s).age[k] = 0;
    COOP_WPR(s).spCount[k] = (s8)*v->count;
    COOP_WPR(s).spRead[k] = (s8)*v->read;
}

/* ---- each frame, before the stage runs ---- */
static void COOP_WPR(ring_frame)(daWater_Ring_c *r) { /* our player's pass: told, or out to the authority */
    dActor_c *a = r->m_spawner;
    CoopWprView v;
    u32 slot = 0;
    int k;
    if (r->m_state != &s_passed_state || a == 0)
        return;
    r->m_spawner = 0; /* (ours, seen: a puppet never passes one here; its launcher had it, init_state_passed) */
    if (!coop_world_on() || !COOP_WPR(view)(a, &v) || (k = COOP_WPR(k)(a)) < 0)
        return;
    while (slot < COOP_WPR_SLOTS && (u32)v.ids[slot] != r->unique_id)
        slot++;
    if (slot == COOP_WPR_SLOTS)
        return; /* (out of its launcher's list: nothing to count) */
    if (COOP_WPR(s).a.sure) { /* (with our count: at its change, or in 2 frames as it stands) */
        COOP_WPR(s).slot[k] = (u8)slot;
        COOP_WPR(s).by[k] = (u8)coop_world_me();
        COOP_WPR(s).age[k] = 2;
        return;
    }
    COOP_WPR(s).pend[k] = (u8)slot;
    COOP_WPR(out)(a, &v, COOP_WPR_PASS, slot, (u32)coop_world_me());
}
static void COOP_WPR(spawner_frame)(dActor_c *a) {
    CoopWprView v;
    int k;
    s32 n;
    if (!COOP_WPR(view)(a, &v) || (k = COOP_WPR(k)(a)) < 0)
        return;
    n = *v.count;
#ifdef COOP_ACTOR_CINE
    /* the camera rule: at 5 (its star in 30 frames, its update's), the last ring's passer's mark */
    COOP_ACTOR_CINE(a) = (u8)((COOP_ACTOR_CINE(a) & COOP_CINE_HOLD) | (n == COOP_WPR_GOAL && coop_world_on() ? COOP_WPR(s).cine[k] : 0));
#endif
    if (COOP_WPR(s).spCount[k] == COOP_WPR_GOAL && n == COOP_WPR_DONE && !(COOP_WPR(s).spForced >> k & 1)) {
        FxVec3 p = a->m_pos; /* (its star out here: everywhere, at its place: the manta's, the jet's 100 below) */
        if (v.jet)
            p.y -= FX32_CONST(100);
        coop_wps_born_out(COOP_WPS_C_BORN, (v.star & 15) | 0x40, &p);
    }
    if (COOP_WPR(s).a.sure) {
        if (COOP_WPR(s).age[k] != 0)
            COOP_WPR(s).age[k]--;
        if (n != COOP_WPR(s).spCount[k] || *v.read != COOP_WPR(s).spRead[k] || (COOP_WPR(s).slot[k] != COOP_WPR_NONE && COOP_WPR(s).age[k] == 0))
            COOP_WPR(tell)(a, &v, k);
        return;
    }
    if (n == COOP_WPR_GOAL && COOP_WPR(s).spCount[k] != COOP_WPR_GOAL && coop_world_on())
        *v.delay = -COOP_WPR_STAR_WAIT; /* (the authority's star: its BORN; ours only if none comes) */
    COOP_WPR(s).spCount[k] = (s8)n;
    COOP_WPR(s).spRead[k] = (s8)*v.read;
}
/* a ring star's BORN: the launcher of that star gives none any more (it, 0: none here) */
static dActor_c *COOP_WPR(done)(u32 id) {
    dActor_c *a, *sp = 0;
    CoopWprView v;
    int k;
    for (k = 0; k < 2; k++)
        if (COOP_WPR(s).spId[k] != 0 && (a = dActor_c::find_with_id(COOP_WPR(s).spId[k])) != 0 && COOP_WPR(view)(a, &v) &&
            (u32)(v.star & 15) == id) {
            *v.count = COOP_WPR_DONE;
            COOP_WPR(s).spCount[k] = COOP_WPR_DONE;
            COOP_WPR(s).spForced |= (u8)(1u << k);
            sp = a;
        }
    return sp;
}
static void COOP_WPR(frame)(void) {
    daPly_c *me = g_players[0];
    dActor_c *a, *sp[2];
    CoopWprView v;
    int n = 0, k;
    u32 r;
    if (me == 0)
        return;
    if (me->unique_id != COOP_WPR(s).plyId) {
        MI_CpuClear8(&COOP_WPR(s), sizeof(COOP_WPR(s)));
        MI_CpuFill8(COOP_WPR(s).slot, COOP_WPR_NONE, 6); /* (slot, by, pend) */
        COOP_WPR(s).a.auth = COOP_WPR_NONE;
        COOP_WPR(s).plyId = me->unique_id;
    }
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) { /* (the rings first: our pass told with its count) */
        u16 p = a->actor_id_value;
        if (p == PROFILE_WATER_RING)
            COOP_WPR(ring_frame)((daWater_Ring_c *)a);
        else if ((p == PROFILE_WATER_HAKIDASI || (COOP_WPR_MANTA && p == PROFILE_MANTA)) && n < 2)
            sp[n++] = a;
    }
    for (k = 0; k < n; k++)
        COOP_WPR(spawner_frame)(sp[k]);
    r = coop_wps_auth(&COOP_WPR(s).a);
    for (k = 0; k < 2; k++) {
        if (COOP_WPR(s).spId[k] == 0 || (a = dActor_c::find_with_id(COOP_WPR(s).spId[k])) == 0 || !COOP_WPR(view)(a, &v))
            continue;
        if (COOP_WPR(s).pend[k] != COOP_WPR_NONE) {
            if (r & COOP_WPA_LOST) /* (our pass out to the one gone: to the new one) */
                COOP_WPR(out)(a, &v, COOP_WPR_PASS, COOP_WPR(s).pend[k], (u32)coop_world_me());
            else if (r & COOP_WPA_SURE) { /* (our pass nobody counted: ours, told with our count) */
                COOP_WPR(s).slot[k] = COOP_WPR(s).pend[k];
                COOP_WPR(s).by[k] = (u8)coop_world_me();
                COOP_WPR(s).age[k] = 1;
            }
            if (r & (COOP_WPA_OFF | COOP_WPA_SURE))
                COOP_WPR(s).pend[k] = COOP_WPR_NONE;
        }
        if (r & COOP_WPA_SYNC)
            COOP_WPR(out)(a, &v, COOP_WPR_COUNT, COOP_WPR_NONE, COOP_WPR_NONE);
    }
}

/* ---- a COOP_WEV_LEVEL ---- */
static void COOP_WPR(ring_in)(const CoopWorldEv *e) {
    dActor_c *a = coop_world_find((CoopWid)coop_wps_get16(e->arg + 6)), *h;
    daWater_Ring_c *r;
    CoopWprView v;
    u32 slot = e->arg[2], by = e->arg[5];
    s32 n = e->arg[3];
    int k;
    if (a == 0 || !COOP_WPR(view)(a, &v) || (k = COOP_WPR(k)(a)) < 0) {
        WST(13);
        return;
    }
    r = COOP_WPR(at)(&v, slot);
    if (e->arg[1] == COOP_WPR_PASS) {
        if (!COOP_WPR(s).a.sure)
            return;
        if ((h = *v.hit) != 0) { /* (a pass of our player's, not counted yet: first, as our launcher would) */
            *v.hit = 0;
            COOP_WPR(step)(a, &v, h);
            if (COOP_WPR(s).slot[k] != COOP_WPR_NONE)
                COOP_WPR(tell)(a, &v, k);
        }
        if (r != 0) {
            COOP_WPR(pass)(r);
            COOP_WPR(step)(a, &v, r);
        }
        if (r != 0)
            COOP_WPR(s).cine[k] = (u8)(e->from + 1);
        COOP_WPR(out)(a, &v, COOP_WPR_COUNT, r != 0 ? slot : COOP_WPR_NONE, e->from); /* (r gone: its count as it stands) */
        COOP_WPR(s).spCount[k] = (s8)*v.count;
        COOP_WPR(s).spRead[k] = (s8)*v.read;
        WST(12);
        return;
    }
    if (!coop_wps_auth_in(&COOP_WPR(s).a))
        return; /* (another one ruled as the authority too, a moment: our counts again, once it knows) */
    if (by == (u32)coop_world_me())
        COOP_WPR(s).pend[k] = COOP_WPR_NONE;
    else if (r != 0) {
        COOP_WPR(pass)(r);
        if (n > *v.count && n <= COOP_WPR_GOAL) { /* (another's pass counted: its jingle, its number) */
            sound_play_bank2_2_d(NCS_SE_SYS_SECRETPOINT);
            a->spawn_number(r->m_pos, (u32)n, false, 0, 0);
        }
    }
    if (by != COOP_WPR_NONE)
        COOP_WPR(s).cine[k] = (u8)(by + 1);
    if (n > COOP_WPR_GOAL) { /* (its star out there: its BORN brings it) */
        *v.count = COOP_WPR_DONE;
        COOP_WPR(s).spForced |= (u8)(1u << k);
    } else {
        *v.count = n;
        *v.read = e->arg[4] < COOP_WPR_SLOTS ? e->arg[4] : 0;
    }
    WST(12);
}
/* WP-S's keys: its rings; a ring star's BORN, after w_star.inc's: put here at its place, or (BORN_OLD, put by
   w_star.inc as it stands) its launcher done */
static int COOP_WPR(level_in)(const CoopWorldEv *e) {
    u32 c = e->arg[0], param = e->arg[1];
    if (c == COOP_WPS_C_RING) {
        COOP_WPR(ring_in)(e);
        return 1;
    }
    if ((c == COOP_WPS_C_BORN || c == COOP_WPS_C_BORN_OLD) && (param & 0xf0) == 0x40) {
        dActor_c *sp = COOP_WPR(done)(param & 15);
        FxVec3 p;
        if (c == COOP_WPS_C_BORN && coop_wps_taken_of(param & 15) == 0 && coop_wps_star_near(param & 15, 0) == 0) {
            u8 kc = g_coop_cine_ctx;
            int k;
            coop_wps_get_pos(e->arg + 2, &p);
            if (sp != 0 && (k = COOP_WPR(k)(sp)) >= 0 && COOP_WPR(s).cine[k] != 0)
                g_coop_cine_ctx = COOP_WPR(s).cine[k]; /* (the camera rule: its last ring's passer's, not its sender's) */
            if (dActor_c::spawn(PROFILE_STAR, param, p, sp != 0 ? &sp->m_angle : 0, sp != 0 ? sp->m_area_id : -1, -1) != 0)
                WST(10);
            g_coop_cine_ctx = kc;
        }
    }
    return 0;
}
/* (CoopLvPkg.clk, HOOKS.md g12-clk: SEE only; BOT-S3's DDD 6 in 4J on l45lean, after two arrivals: rings at the
   newcomer's alone for 6.5 s, off every screen, the manta's trail and 15 of the jet's stacked at its mouth, three a
   frame) at a member's coming G12 replays a launcher's gap (the manta, a jet: CLOCK actors), its 240 updates a frame,
   its rings' births in them, not its rings' own updates: each came out new, at the launcher's place then. A ring born
   in a replayed update, e updates before the gap's end (SEE's e), gets them now (its own update, run as G12 runs a
   launcher's), or goes if e is past its life (WATER_RING_ACTIVE_FRAMES: gone by now over there), as G12 drops a lava
   bubble born too long ago (clock.inc). A birth: the launcher's timer at its interval (set at the birth only, after
   its update's decrement: RAY_RING_INTERVAL, WATER_HAKIDASI_RING_SPAWN_INTERVAL), its list's newest ring new (its
   timer still at its life: not run yet) */
#define COOP_WPR_LIFE 200
extern daPly_c *g_closest_player_cache; /* (0 before each update: closest_player's answer, its actor's) */
static s32 COOP_WPR(clk)(dActor_c *a, int op, s32 e, int n) {
    s32 *ids, *w, iv, k;
    u16 *t;
    dActor_c *r, **hit;
    (void)n;
    if (e <= 0 || op > COOP_LV_CLK_GATE)
        return 0;
#if COOP_WPR_MANTA
    if (a->actor_id_value == PROFILE_MANTA) {
        daManta_c *m = (daManta_c *)a;
        t = &m->m_state_timer;
        ids = m->m_ring_i_ds;
        w = &m->m_ring_write;
        hit = &m->m_hit_ring;
        iv = 39;
    } else
#endif
        if (a->actor_id_value == PROFILE_WATER_HAKIDASI) {
        daWater_Hakidasi_c *h = (daWater_Hakidasi_c *)a;
        t = &h->m_state_timer;
        ids = (s32 *)h->m_spawned_i_ds;
        w = &h->m_spawned_head;
        hit = &h->m_passed_ring;
        iv = 80;
    } else
        return 0;
    if (op == COOP_LV_CLK_GATE && e >= COOP_WPR_LIFE) {
        /* (WP-K 29/12, x46: BOT-NAV's DDD 7 in 4J on l64lean, Yoshi's console come last: one of the manta's rings at
           its alone 3.7 s, off its screen, in Luigi's view) the rings out at a gap's replay are its own phase's, made
           in its level's first frames before the authority's phase came: theirs at their decider's were gone e
           updates ago, past a ring's life, and the replay ages only its own births. Gone here too, each slot empty
           and the passed one with them; the births of the gap's last COOP_WPR_LIFE updates come as above */
        for (k = 0; k < COOP_WPR_SLOTS; k++)
            if (ids[k] != 0 && (r = dActor_c::find_with_id((u32)ids[k])) != 0 && r->actor_id_value == PROFILE_WATER_RING) {
                r->mark_for_destruction();
                ids[k] = 0;
            }
        *hit = 0;
    }
    if (*t == 1 && e - (op == COOP_LV_CLK_SEE) >= COOP_WPR_LIFE) {
        /* (dead's, the coordinator's 05:24: BOT-S3's DDD 6 in 4J on l47lean, the 4th's heap full at its coming, a
           jet's ring's new failing; each frame's births of a replay, gone at once since, still a block each till the
           next frame's DELETE: up to 10 a frame at 240 updates) its next update's birth (its timer down to 0 then),
           its ring e - 1 updates before the gap's end, gone by then at its decider's: not born at all here. Its timer
           as that birth sets it (its update takes it down to its interval: no birth), its list's slot as that birth
           moves it, empty (0, retail's, as at its start), as G12 a lava bubble's birth past its life. Its timer and
           list serve its births alone (manta_ray.cpp, jet_stream.cpp: read nowhere else): one with none to give
           (its 5 passed, its star out; a jet without rings) the same. At SEE (after an update) the next one's ring
           is e - 1 updates before the gap's end, another update now (or e, its next frame's own: the gap the same
           then, its GATE's); at GATE (before its own update, e its gap after it) e: a frame where G12's budget gave
           it no update more (n 0: no SEE) has its own update's birth seen there. Its last update's ring not aged at
           its SEE (none came: n 0) is aged at its next GATE, e its gap still (its decider's ring e updates older),
           while it has not run (its timer at its life: its collider not in this frame's list yet) */
        *t = (u16)(iv + 1);
        ids[*w] = 0;
        if (++*w >= COOP_WPR_SLOTS)
            *w = 0;
        return 0;
    }
    if (*t != iv)
        return 0;
    r = dActor_c::find_with_id((u32)ids[(*w + COOP_WPR_SLOTS - 1) % COOP_WPR_SLOTS]);
    if (r == 0 || r->actor_id_value != PROFILE_WATER_RING || ((daWater_Ring_c *)r)->m_state_timer != COOP_WPR_LIFE)
        return 0; /* (no ring of this update: its spawn failed) */
    if (e >= COOP_WPR_LIFE)
        r->mark_for_destruction();
    else
        while (e-- > 0 && !r->should_be_killed) {
            g_closest_player_cache = 0;
            r->behavior();
            ((daWater_Ring_c *)r)->md_cc_ac_pos_c.unlink(); /* (G7a: each update queues its collider again, never off
                                                                the list: twice in a frame, a loop the collision pass
                                                                never leaves. New, at the list's head: off it, the list as
                                                                before; this frame's pass without it, its own update's
                                                                next frame queues it once) */
        }
    g_closest_player_cache = 0; /* (its rings' closest player, horz_angle_to_c_player's, not the launcher's: at GATE
                                   its own update comes next, its before_behavior's reset passed) */
    return 0;
}
#if COOP_WPR_BANK
#pragma section coop_ov090 end
#pragma section coop_lv18 begin
#endif
